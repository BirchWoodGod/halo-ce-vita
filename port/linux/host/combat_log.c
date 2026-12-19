/*
COMBAT_LOG.C

A dedicated server's combat log (combat_log.h). Each player slot keeps its
last shots, the hits it dealt and took, and its last aim; a kill is written
with what led to it, and each player's minute and hit reports once a
minute. It writes nothing to the game.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#if defined(HALO_SERVER) || defined(COMBAT_LOG_TEST)

#include "combat_log.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* ---------- constants */

enum
{
	/* a player's last trigger pulls and aims kept */
	SHOTS_KEPT = 64,
	AIMS_KEPT = 16,
	/* the players whose hits on a player's life are kept */
	ATTACKERS_KEPT = 8,
	/* a second of ticks: the fire rate's window */
	RATE_TICKS = COMBAT_LOG_TICKS_PER_SECOND,
	/* a run of fire: shots no further apart than this */
	BURST_GAP_TICKS = 3 * COMBAT_LOG_TICKS_PER_SECOND / 2,
	/* a kill's shots looked for back from its first hit */
	FIRST_SHOT_TICKS = 3 * COMBAT_LOG_TICKS_PER_SECOND,
	/* a weapon fired this recently is the one a hit or a kill was by */
	WEAPON_TICKS = 10 * COMBAT_LOG_TICKS_PER_SECOND,
	/* the aims looked at before a kill: the largest turn in a tick, and the
	turn over them all */
	AIM_TICKS = 5,
	/* each player's minute */
	MINUTE_SECONDS = 60,
	/* the refusals' reasons counted apart */
	REASONS_KEPT = 16,
	/* a hit without a line of sight: a line a player a second at most */
	SIGHT_LINE_SECONDS = 1,
};

/* ---------- structures */

struct shot
{
	long tick;
	long weapon;
	int projectiles;
};

struct aim
{
	long tick;
	float i, j, k;
};

struct attacker
{
	int slot;
	long first_hit;
	long last_hit;
	int hits;
	int headshots;
	float amount;
};

struct minute
{
	int kills;
	int deaths;
	int shots;
	int projectiles;
	int hits;
	int headshot_kills;
	int timed_kills;
	double time_to_kill;
	/* the most a second's pulls were of the weapon's rate, and the weapon */
	float fire_rate;
	char fire_rate_weapon[COMBAT_LOG_TAG_SIZE];
};

/* a machine's hit reports (over a minute, or a game) */
struct report_counts
{
	int reports;
	int accepted;
	int refused;
	/* reported hits dealt, and the headshots of them */
	int hits;
	int headshots;
	/* without a line of sight: taken (logged) and refused */
	int sight_taken;
	int sight_refused;
	struct
	{
		char const *name;
		int count;
	} reasons[REASONS_KEPT];
	int reason_count;
};

struct slot
{
	int present;
	struct combat_log_player player;
	struct shot shots[SHOTS_KEPT];
	int shot_next, shot_count;
	struct aim aims[AIMS_KEPT];
	int aim_next, aim_count;
	/* the hits taken this life */
	struct attacker attackers[ATTACKERS_KEPT];
	int attacker_count;
	/* the weapon last fired, and when */
	struct combat_log_weapon weapon;
	long weapon_tick;
	/* the blow that killed them, this tick */
	struct combat_log_hit killing_hit;
	long killing_tick;
	int killing_set;
	struct minute minute;
	/* their hit reports this minute and this game */
	struct report_counts minute_reports;
	struct report_counts game_reports;
	/* the last line of a hit without a line of sight, and those since */
	long long sight_line;
	int sight_more;
	/* their totals (the scoreboard) */
	struct combat_log_score score;
	int scored;
};

/* ---------- globals */

static struct
{
	struct combat_log_settings settings;
	int configured;
	combat_log_sink sink;
	void *context;
	long long now;
	long tick;
	long long minute_start;
	char map[COMBAT_LOG_TAG_SIZE];
	char game_type[COMBAT_LOG_TAG_SIZE];
	long game;
	struct slot slots[COMBAT_LOG_SLOTS];
} combat;

static char const *const kind_names[NUMBER_OF_COMBAT_LOG_KINDS] =
{
	"other", "bullet", "projectile", "melee", "grenade", "explosion", "vehicle", "fall"
};

static char const *const client_names[NUMBER_OF_COMBAT_LOG_CLIENTS] =
{
	"unknown", "delta", "legacy", "custom_edition", "bot"
};

/* ---------- private code */

static struct slot *slot_get(
	int slot)
{
	return slot >= 0 && slot < COMBAT_LOG_SLOTS ? &combat.slots[slot] : NULL;
}

static void forget_life(
	struct slot *slot)
{
	slot->attacker_count = 0;
	slot->killing_set = 0;
}

static void forget_slot(
	struct slot *slot)
{
	memset(slot, 0, sizeof(*slot));
}

/* a line, as built in a buffer: appends what fits; the line is dropped
when anything does not */
struct line
{
	char text[COMBAT_LOG_LINE_SIZE];
	int length;
	int overflow;
};

static void line_add(
	struct line *line,
	char const *format,
	...)
{
	va_list arguments;
	int written;

	if (line->overflow)
		return;
	va_start(arguments, format);
	written = vsnprintf(line->text + line->length, sizeof(line->text) - (size_t)line->length, format, arguments);
	va_end(arguments);
	if (written < 0 || written >= (int)sizeof(line->text) - line->length)
		line->overflow = 1;
	else
		line->length += written;
}

static void line_string(
	struct line *line,
	char const *text)
{
	char quoted[COMBAT_LOG_TAG_SIZE * 6 + 3];

	if (combat_log_json_string(text ? text : "", quoted, (int)sizeof(quoted)) < 0)
		line->overflow = 1;
	else
		line_add(line, "%s", quoted);
}

/* a number as JSON, null when there is none (has 0) or it is not one */
static void line_optional(
	struct line *line,
	int has,
	double value,
	int decimals)
{
	if (!has || !(value == value) || value > 1e12 || value < -1e12)
		line_add(line, "null");
	else
		line_add(line, "%.*f", decimals, value);
}

static void line_number(
	struct line *line,
	double value,
	int decimals)
{
	line_optional(line, 1, value, decimals);
}

/* the start of a line: its event, the time and the game's tick */
static void line_begin(
	struct line *line,
	char const *event)
{
	time_t when = (time_t)combat.now;
	struct tm *parts = gmtime(&when);
	char stamp[32] = "";

	line->length = 0;
	line->overflow = 0;
	line->text[0] = 0;
	if (parts)
		strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%SZ", parts);
	line_add(line, "{\"event\": \"%s\", \"time\": \"%s\", \"game\": %ld, \"tick\": %ld", event, stamp, combat.game,
		combat.tick);
}

static void line_end(
	struct line *line)
{
	line_add(line, "}");
	if (!line->overflow && combat.sink)
		combat.sink(combat.context, line->text, line->length);
}

/* a player as JSON: their slot (less than 0: in no game now) and who they
are */
static void line_who(
	struct line *line,
	char const *key,
	int index,
	struct combat_log_player const *player)
{
	line_add(line, ", \"%s\": ", key);
	if (!player)
	{
		line_add(line, "null");
		return;
	}
	if (index >= 0)
		line_add(line, "{\"slot\": %d, \"id\": ", index);
	else
		line_add(line, "{\"slot\": null, \"id\": ");
	if (player->id[0])
		line_string(line, player->id);
	else
		line_add(line, "null");
	line_add(line, ", \"name\": ");
	line_string(line, player->name);
	line_add(line, ", \"machine\": %d, \"team\": %d, \"client\": \"%s\", \"hwid\": ", player->machine,
		player->team, combat_log_client_name(player->client));
	if (player->hardware_id[0])
		line_string(line, player->hardware_id);
	else
		line_add(line, "null");
	line_add(line, ", \"address\": ");
	if (player->address[0])
		line_string(line, player->address);
	else
		line_add(line, "null");
	line_add(line, "}");
}

static void line_player(
	struct line *line,
	char const *key,
	int index)
{
	struct slot *slot = slot_get(index);

	line_who(line, key, index, slot && slot->present ? &slot->player : NULL);
}

/* a machine's hit reports as JSON */
static void line_reports(
	struct line *line,
	struct report_counts const *counts)
{
	int index;

	line_add(line, ", \"reports\": %d, \"accepted\": %d, \"refused\": %d, \"reasons\": {", counts->reports,
		counts->accepted, counts->refused);
	for (index = 0; index < counts->reason_count; index++)
	{
		line_add(line, "%s", index ? ", " : "");
		line_string(line, counts->reasons[index].name);
		line_add(line, ": %d", counts->reasons[index].count);
	}
	line_add(line, "}, \"hits\": %d, \"headshots\": %d, \"headshot_share\": ", counts->hits, counts->headshots);
	line_optional(line, counts->hits > 0, counts->hits > 0 ? (double)counts->headshots / counts->hits : 0.0, 3);
	line_add(line, ", \"no_sight_taken\": %d, \"no_sight_refused\": %d", counts->sight_taken, counts->sight_refused);
}

static void count_reason(
	struct report_counts *counts,
	char const *reason)
{
	int index;

	for (index = 0; index < counts->reason_count; index++)
	{
		if (!strcmp(counts->reasons[index].name, reason))
		{
			counts->reasons[index].count++;
			return;
		}
	}
	if (counts->reason_count < REASONS_KEPT)
	{
		counts->reasons[counts->reason_count].name = reason;
		counts->reasons[counts->reason_count].count = 1;
		counts->reason_count++;
	}
}

/* a player's reports over a span ("minute", "game"), if any */
static void write_reports(
	int index,
	char const *span,
	struct report_counts const *counts)
{
	struct line line;

	if (!counts->reports)
		return;
	line_begin(&line, "reports");
	line_player(&line, "player", index);
	line_add(&line, ", \"span\": \"%s\"", span);
	line_reports(&line, counts);
	line_end(&line);
}

/* the angle between two directions, degrees (0 for one of no length) */
static float angle_between(
	float ai, float aj, float ak,
	float bi, float bj, float bk)
{
	double a = sqrt((double)ai * ai + (double)aj * aj + (double)ak * ak);
	double b = sqrt((double)bi * bi + (double)bj * bj + (double)bk * bk);
	double cosine;

	if (a <= 1e-6 || b <= 1e-6)
		return 0.0f;
	cosine = ((double)ai * bi + (double)aj * bj + (double)ak * bk) / (a * b);
	if (cosine > 1.0)
		cosine = 1.0;
	if (cosine < -1.0)
		cosine = -1.0;
	return (float)(acos(cosine) * 180.0 / 3.14159265358979323846);
}

/* the aim's largest turn in one tick over the last ticks before now, and
its turn over them all, degrees (0: no aims) */
static void aim_turns(
	struct slot const *slot,
	long ticks,
	float *largest,
	float *total)
{
	int index;
	struct aim const *newer = NULL;
	struct aim const *oldest = NULL;

	*largest = 0.0f;
	*total = 0.0f;
	for (index = 0; index < slot->aim_count; index++)
	{
		struct aim const *aim = &slot->aims[(slot->aim_next - 1 - index + AIMS_KEPT) % AIMS_KEPT];

		if (combat.tick - aim->tick > ticks)
			break;
		if (newer)
		{
			long gap = newer->tick - aim->tick;
			float turn = angle_between(aim->i, aim->j, aim->k, newer->i, newer->j, newer->k);

			if (gap < 1)
				gap = 1;
			if (turn / (float)gap > *largest)
				*largest = turn / (float)gap;
		}
		newer = aim;
		oldest = aim;
	}
	if (oldest && slot->aim_count)
	{
		struct aim const *last = &slot->aims[(slot->aim_next - 1 + AIMS_KEPT) % AIMS_KEPT];

		*total = angle_between(oldest->i, oldest->j, oldest->k, last->i, last->j, last->k);
	}
}

/* the trigger pulls of a weapon in the second up to now */
static int pulls_in_second(
	struct slot const *slot,
	long weapon)
{
	int index, count = 0;

	for (index = 0; index < slot->shot_count; index++)
	{
		struct shot const *shot = &slot->shots[(slot->shot_next - 1 - index + SHOTS_KEPT) % SHOTS_KEPT];

		if (combat.tick - shot->tick >= RATE_TICKS)
			break;
		if (shot->weapon == weapon)
			count++;
	}
	return count;
}

/* the first shot of the run of fire that came to a tick: the earliest
shot no further than BURST_GAP_TICKS from the next, back from the last at
or before it, within FIRST_SHOT_TICKS; NONE (-1) for none */
static long first_shot_of_run(
	struct slot const *slot,
	long tick)
{
	int index;
	long first = -1;

	for (index = 0; index < slot->shot_count; index++)
	{
		struct shot const *shot = &slot->shots[(slot->shot_next - 1 - index + SHOTS_KEPT) % SHOTS_KEPT];

		if (shot->tick > tick)
			continue;
		if (first < 0)
		{
			if (tick - shot->tick > FIRST_SHOT_TICKS)
				break;
		}
		else if (first - shot->tick > BURST_GAP_TICKS)
		{
			break;
		}
		first = shot->tick;
	}
	return first;
}

static int is_shot_kind(
	int kind)
{
	return kind == _combat_log_kind_bullet || kind == _combat_log_kind_projectile;
}

/* each player's minute, written (those who did anything) and begun again */
static void write_minutes(
	void)
{
	int index;

	for (index = 0; index < COMBAT_LOG_SLOTS; index++)
	{
		struct slot *slot = &combat.slots[index];
		struct minute *minute = &slot->minute;
		struct line line;

		if (slot->present)
		{
			write_reports(index, "minute", &slot->minute_reports);
		}
		memset(&slot->minute_reports, 0, sizeof(slot->minute_reports));
		if (!slot->present || (!minute->kills && !minute->deaths && !minute->shots && !minute->hits))
		{
			memset(minute, 0, sizeof(*minute));
			continue;
		}
		line_begin(&line, "minute");
		line_player(&line, "player", index);
		line_add(&line, ", \"kills\": %d, \"deaths\": %d, \"shots\": %d, \"projectiles\": %d, \"hits\": %d, "
			"\"accuracy\": ", minute->kills, minute->deaths, minute->shots, minute->projectiles, minute->hits);
		line_optional(&line, minute->projectiles > 0, minute->projectiles > 0 ? (double)minute->hits / minute->projectiles : 0.0, 3);
		line_add(&line, ", \"headshot_kills\": %d, \"headshot_ratio\": ", minute->headshot_kills);
		line_optional(&line, minute->kills > 0, minute->kills > 0 ? (double)minute->headshot_kills / minute->kills : 0.0, 3);
		line_add(&line, ", \"time_to_kill\": ");
		line_optional(&line, minute->timed_kills > 0, minute->timed_kills > 0 ? minute->time_to_kill / minute->timed_kills : 0.0, 2);
		line_add(&line, ", \"fire_rate\": ");
		line_optional(&line, minute->fire_rate > 0.0f, minute->fire_rate, 2);
		line_add(&line, ", \"fire_rate_weapon\": ");
		if (minute->fire_rate_weapon[0])
			line_string(&line, minute->fire_rate_weapon);
		else
			line_add(&line, "null");
		line_end(&line);
		memset(minute, 0, sizeof(*minute));
	}
}

/* ---------- public code */

void combat_log_default_settings(
	struct combat_log_settings *settings)
{
	memset(settings, 0, sizeof(*settings));
	settings->enabled = 1;
}

void combat_log_configure(
	struct combat_log_settings const *settings)
{
	combat.settings = *settings;
	combat.configured = 1;
}

struct combat_log_settings const *combat_log_settings_get(
	void)
{
	if (!combat.configured)
	{
		combat_log_default_settings(&combat.settings);
		combat.configured = 1;
	}
	return &combat.settings;
}

void combat_log_set_sink(
	combat_log_sink sink,
	void *context)
{
	combat.sink = sink;
	combat.context = context;
}

void combat_log_set_time(
	long long now,
	long tick)
{
	combat.now = now;
	combat.tick = tick;
}

void combat_log_game(
	char const *map,
	char const *game_type)
{
	struct line line;
	int index;

	(void)combat_log_settings_get();
	for (index = 0; index < COMBAT_LOG_SLOTS; index++)
		forget_slot(&combat.slots[index]);
	snprintf(combat.map, sizeof(combat.map), "%s", map ? map : "");
	snprintf(combat.game_type, sizeof(combat.game_type), "%s", game_type ? game_type : "");
	combat.game++;
	combat.minute_start = combat.now;
	line_begin(&line, "game");
	line_add(&line, ", \"map\": ");
	line_string(&line, combat.map);
	line_add(&line, ", \"game_type\": ");
	line_string(&line, combat.game_type);
	line_end(&line);
}

void combat_log_game_end(
	void)
{
	struct line line;
	int index;

	write_minutes();
	combat.minute_start = combat.now;
	for (index = 0; index < COMBAT_LOG_SLOTS; index++)
	{
		if (combat.slots[index].present)
			write_reports(index, "game", &combat.slots[index].game_reports);
	}
	/* the scoreboard: everyone in the game at its end, the bots too, a line
	each */
	for (index = 0; index < COMBAT_LOG_SLOTS; index++)
	{
		struct slot *slot = &combat.slots[index];

		if (!slot->present)
			continue;
		line_begin(&line, "score");
		line_add(&line, ", \"map\": ");
		line_string(&line, combat.map);
		line_add(&line, ", \"game_type\": ");
		line_string(&line, combat.game_type);
		line_player(&line, "player", index);
		line_add(&line, ", \"kills\": %d, \"deaths\": %d, \"assists\": %d, \"betrayals\": %d, \"suicides\": %d",
			slot->score.kills, slot->score.deaths, slot->score.assists, slot->score.betrayals, slot->score.suicides);
		line_end(&line);
	}
	for (index = 0; index < COMBAT_LOG_SLOTS; index++)
		memset(&combat.slots[index].game_reports, 0, sizeof(combat.slots[index].game_reports));
}

void combat_log_join(
	int index,
	struct combat_log_player const *player)
{
	struct line line;

	line_begin(&line, "join");
	line_who(&line, "player", slot_get(index) ? index : -1, player);
	line_end(&line);
}

void combat_log_rename(
	int index,
	struct combat_log_player const *player,
	char const *old_name)
{
	struct line line;

	line_begin(&line, "rename");
	line_who(&line, "player", slot_get(index) ? index : -1, player);
	line_add(&line, ", \"old_name\": ");
	line_string(&line, old_name ? old_name : "");
	line_end(&line);
}

void combat_log_leave(
	int index,
	struct combat_log_player const *player)
{
	struct slot *slot = slot_get(index);
	struct line line;

	line_begin(&line, "leave");
	line_who(&line, "player", slot ? index : -1, player);
	if (slot && slot->present)
		line_reports(&line, &slot->game_reports);
	line_end(&line);
}

void combat_log_evidence(
	int index,
	int machine,
	char const *why,
	int kinds,
	char const *const *names,
	unsigned long const *counts)
{
	struct line line;
	unsigned long total = 0;
	int kind;

	for (kind = 0; kind < kinds; kind++)
		total += counts[kind];
	if (!total)
		return;
	line_begin(&line, "evidence");
	line_add(&line, ", \"machine\": %d", machine);
	line_player(&line, "player", index);
	line_add(&line, ", \"why\": ");
	line_string(&line, why ? why : "");
	line_add(&line, ", \"counts\": {");
	for (kind = 0; kind < kinds; kind++)
	{
		line_add(&line, "%s", kind ? ", " : "");
		line_string(&line, names[kind] ? names[kind] : "?");
		line_add(&line, ": %lu", counts[kind]);
	}
	line_add(&line, "}, \"total\": %lu", total);
	line_end(&line);
}

void combat_log_score(
	int index,
	struct combat_log_score const *score)
{
	struct slot *slot = slot_get(index);

	if (!slot || !slot->present || !score)
		return;
	slot->score = *score;
	slot->scored = 1;
}

void combat_log_report(
	int index,
	int machine,
	char const *damage_name,
	int target,
	int accepted,
	char const *refusal,
	int sight,
	float sight_distance)
{
	struct slot *slot = slot_get(index);
	struct report_counts *spans[2];
	int span;

	if (!slot || !slot->present)
		return;
	spans[0] = &slot->minute_reports;
	spans[1] = &slot->game_reports;
	for (span = 0; span < 2; span++)
	{
		spans[span]->reports++;
		if (accepted)
			spans[span]->accepted++;
		else
		{
			spans[span]->refused++;
			count_reason(spans[span], refusal ? refusal : "other");
		}
		if (sight == 1)
			spans[span]->sight_taken++;
		else if (sight == 0)
			spans[span]->sight_refused++;
	}
	/* (a hit without a line of sight: its line, a second a player at most) */
	if (sight == 0 || sight == 1)
	{
		if (slot->sight_line && combat.now - slot->sight_line < SIGHT_LINE_SECONDS)
			slot->sight_more++;
		else
		{
			struct line line;

			line_begin(&line, "no_sight");
			line_player(&line, "player", index);
			line_add(&line, ", \"machine\": %d", machine);
			line_player(&line, "target", target);
			line_add(&line, ", \"damage\": ");
			line_string(&line, damage_name ? damage_name : "");
			line_add(&line, ", \"distance\": ");
			line_optional(&line, sight_distance >= 0.0f, sight_distance, 2);
			line_add(&line, ", \"verdict\": \"%s\", \"more\": %d", sight ? "taken" : "refused", slot->sight_more);
			line_end(&line);
			slot->sight_line = combat.now ? combat.now : 1;
			slot->sight_more = 0;
		}
	}
}

void combat_log_player_seen(
	int index,
	struct combat_log_player const *player,
	int new_life)
{
	struct slot *slot = slot_get(index);

	if (!slot)
		return;
	if (!slot->present)
	{
		forget_slot(slot);
		slot->present = 1;
	}
	slot->player = *player;
	if (new_life)
	{
		forget_life(slot);
		slot->aim_count = 0;
	}
}

void combat_log_player_gone(
	int index)
{
	struct slot *slot = slot_get(index);

	if (slot && slot->present)
		forget_slot(slot);
}

void combat_log_aim(
	int index,
	float i,
	float j,
	float k)
{
	struct slot *slot = slot_get(index);
	struct aim *aim;

	if (!slot || !slot->present)
		return;
	/* (one a tick: the last one of it) */
	if (slot->aim_count && slot->aims[(slot->aim_next - 1 + AIMS_KEPT) % AIMS_KEPT].tick == combat.tick)
		aim = &slot->aims[(slot->aim_next - 1 + AIMS_KEPT) % AIMS_KEPT];
	else
	{
		aim = &slot->aims[slot->aim_next];
		slot->aim_next = (slot->aim_next + 1) % AIMS_KEPT;
		if (slot->aim_count < AIMS_KEPT)
			slot->aim_count++;
	}
	aim->tick = combat.tick;
	aim->i = i;
	aim->j = j;
	aim->k = k;
}

void combat_log_shot(
	int index,
	struct combat_log_weapon const *weapon,
	int projectiles)
{
	struct slot *slot = slot_get(index);
	struct shot *shot;
	int pulls;

	if (!slot || !slot->present || !weapon)
		return;
	shot = &slot->shots[slot->shot_next];
	slot->shot_next = (slot->shot_next + 1) % SHOTS_KEPT;
	if (slot->shot_count < SHOTS_KEPT)
		slot->shot_count++;
	shot->tick = combat.tick;
	shot->weapon = weapon->id;
	shot->projectiles = projectiles > 0 ? projectiles : 1;
	slot->weapon = *weapon;
	slot->weapon_tick = combat.tick;
	slot->minute.shots++;
	slot->minute.projectiles += shot->projectiles;
	/* (the second's pulls against the weapon's rate) */
	pulls = pulls_in_second(slot, weapon->id);
	if (weapon->rate > 0.0f)
	{
		float ratio = (float)pulls / weapon->rate;

		if (ratio > slot->minute.fire_rate)
		{
			slot->minute.fire_rate = ratio;
			snprintf(slot->minute.fire_rate_weapon, sizeof(slot->minute.fire_rate_weapon), "%s", weapon->name);
		}
	}
}

void combat_log_hit(
	struct combat_log_hit const *hit)
{
	struct slot *victim = slot_get(hit->victim);
	struct slot *attacker = slot_get(hit->attacker);
	int index;

	if (!victim || !victim->present)
		return;
	if (hit->killing)
	{
		victim->killing_hit = *hit;
		victim->killing_tick = combat.tick;
		victim->killing_set = 1;
	}
	if (!attacker || !attacker->present || hit->attacker == hit->victim)
		return;
	/* (a client's own reported hits, and their headshots) */
	if (hit->reported)
	{
		attacker->minute_reports.hits++;
		attacker->game_reports.hits++;
		attacker->minute_reports.headshots += hit->headshot ? 1 : 0;
		attacker->game_reports.headshots += hit->headshot ? 1 : 0;
	}
	/* (the hits on this life, by attacker) */
	for (index = 0; index < victim->attacker_count && victim->attackers[index].slot != hit->attacker; index++)
		;
	if (index == victim->attacker_count)
	{
		if (index == ATTACKERS_KEPT)
		{
			/* (the one who hit last longest ago gives way) */
			int oldest = 0, other;

			for (other = 1; other < ATTACKERS_KEPT; other++)
			{
				if (victim->attackers[other].last_hit < victim->attackers[oldest].last_hit)
					oldest = other;
			}
			index = oldest;
		}
		else
		{
			victim->attacker_count++;
		}
		memset(&victim->attackers[index], 0, sizeof(victim->attackers[index]));
		victim->attackers[index].slot = hit->attacker;
		victim->attackers[index].first_hit = combat.tick;
	}
	victim->attackers[index].last_hit = combat.tick;
	victim->attackers[index].hits++;
	victim->attackers[index].headshots += hit->headshot ? 1 : 0;
	victim->attackers[index].amount += hit->amount;
	/* (a hit: a shot's, not a blow's, an explosion's or a vehicle's) */
	if (!is_shot_kind(hit->kind) || hit->area)
		return;
	attacker->minute.hits++;
}

void combat_log_kill(
	struct combat_log_kill const *kill)
{
	struct slot *victim = slot_get(kill->victim);
	struct slot *killer = slot_get(kill->killer);
	struct combat_log_hit const *blow = NULL;
	struct attacker const *attacker = NULL;
	struct combat_log_weapon const *weapon = NULL;
	struct line line;
	long first_shot = -1;
	int shots = 0;
	float largest_turn = 0.0f, turn = 0.0f;
	double time_to_kill = -1.0, since_first_shot = -1.0, least_time = -1.0;
	int index;
	int suicide = kill->killer == kill->victim;

	if (!victim || !victim->present)
		return;
	if (victim->killing_set && victim->killing_tick == combat.tick)
		blow = &victim->killing_hit;
	victim->minute.deaths++;
	if (killer && killer->present && !suicide)
	{
		for (index = 0; index < victim->attacker_count; index++)
		{
			if (victim->attackers[index].slot == kill->killer)
				attacker = &victim->attackers[index];
		}
		if (killer->weapon_tick && combat.tick - killer->weapon_tick <= WEAPON_TICKS)
			weapon = &killer->weapon;
		if (attacker)
		{
			time_to_kill = (double)(combat.tick - attacker->first_hit) / COMBAT_LOG_TICKS_PER_SECOND;
			first_shot = first_shot_of_run(killer, attacker->first_hit);
		}
		else if (blow)
		{
			first_shot = first_shot_of_run(killer, combat.tick);
		}
		if (first_shot >= 0)
		{
			since_first_shot = (double)(combat.tick - first_shot) / COMBAT_LOG_TICKS_PER_SECOND;
			for (index = 0; index < killer->shot_count; index++)
			{
				struct shot const *shot = &killer->shots[(killer->shot_next - 1 - index + SHOTS_KEPT) % SHOTS_KEPT];

				if (shot->tick < first_shot)
					break;
				shots++;
			}
		}
		aim_turns(killer, AIM_TICKS, &largest_turn, &turn);
		/* (the least time the weapon needs for the hits it dealt this life:
		a pull a projectile's worth of them, at its rate) */
		if (attacker && weapon && weapon->rate > 0.0f)
		{
			int projectiles = weapon->projectiles > 0 ? weapon->projectiles : 1;
			int pulls = (attacker->hits + projectiles - 1) / projectiles;

			if (pulls >= 2)
				least_time = (double)(pulls - 1) / weapon->rate;
		}
		if (!kill->friendly)
		{
			killer->minute.kills++;
			if (blow && blow->headshot)
				killer->minute.headshot_kills++;
			if (time_to_kill >= 0.0)
			{
				killer->minute.timed_kills++;
				killer->minute.time_to_kill += time_to_kill;
			}
		}
	}
	line_begin(&line, "kill");
	line_player(&line, "killer", suicide || !killer || !killer->present ? -1 : kill->killer);
	line_player(&line, "victim", kill->victim);
	line_add(&line, ", \"weapon\": ");
	if (weapon)
		line_string(&line, weapon->name);
	else
		line_add(&line, "null");
	line_add(&line, ", \"damage\": ");
	if (blow)
		line_string(&line, blow->damage_name);
	else
		line_add(&line, "null");
	line_add(&line, ", \"kind\": \"%s\", \"area\": %s, \"headshot\": %s, \"reported\": %s",
		combat_log_kind_name(blow ? blow->kind : _combat_log_kind_other), blow && blow->area ? "true" : "false",
		blow && blow->headshot ? "true" : "false", blow && blow->reported ? "true" : "false");
	line_add(&line, ", \"distance\": ");
	line_optional(&line, blow && blow->distance >= 0.0f, blow ? blow->distance : 0.0, 2);
	line_add(&line, ", \"time_to_kill\": ");
	line_optional(&line, time_to_kill >= 0.0, time_to_kill, 2);
	line_add(&line, ", \"since_first_shot\": ");
	line_optional(&line, since_first_shot >= 0.0, since_first_shot, 2);
	line_add(&line, ", \"shots\": %d, \"hits\": %d, \"headshots\": %d, \"damage_dealt\": ", shots,
		attacker ? attacker->hits : 0, attacker ? attacker->headshots : 0);
	line_number(&line, attacker ? attacker->amount : 0.0, 3);
	line_add(&line, ", \"weapon_rate\": ");
	line_optional(&line, weapon && weapon->rate > 0.0f, weapon ? weapon->rate : 0.0, 2);
	line_add(&line, ", \"least_time\": ");
	line_optional(&line, least_time >= 0.0, least_time, 2);
	line_add(&line, ", \"aim\": {\"largest_turn\": ");
	line_number(&line, largest_turn, 1);
	line_add(&line, ", \"turn\": ");
	line_number(&line, turn, 1);
	line_add(&line, ", \"error\": ");
	line_optional(&line, kill->aim_error >= 0.0f, kill->aim_error, 1);
	line_add(&line, "}, \"friendly\": %s, \"suicide\": %s", kill->friendly ? "true" : "false",
		suicide ? "true" : "false");
	line_end(&line);
	forget_life(victim);
}

void combat_log_refused(
	int machine,
	char const *kind,
	unsigned long count)
{
	struct line line;
	int index, first = -1;

	if (!count)
		return;
	for (index = 0; index < COMBAT_LOG_SLOTS && first < 0; index++)
	{
		if (combat.slots[index].present && combat.slots[index].player.machine == machine)
			first = index;
	}
	line_begin(&line, "refused");
	line_add(&line, ", \"machine\": %d", machine);
	line_player(&line, "player", first);
	line_add(&line, ", \"kind\": ");
	line_string(&line, kind);
	line_add(&line, ", \"count\": %lu", count);
	line_end(&line);
}

void combat_log_update(
	void)
{
	if (combat.minute_start && combat.now - combat.minute_start >= MINUTE_SECONDS)
	{
		write_minutes();
		combat.minute_start = combat.now;
	}
	else if (!combat.minute_start)
	{
		combat.minute_start = combat.now;
	}
}

char const *combat_log_kind_name(
	int kind)
{
	return kind >= 0 && kind < NUMBER_OF_COMBAT_LOG_KINDS ? kind_names[kind] : "other";
}

char const *combat_log_client_name(
	int client)
{
	return client >= 0 && client < NUMBER_OF_COMBAT_LOG_CLIENTS ? client_names[client] : "unknown";
}

int combat_log_json_string(
	char const *text,
	char *out,
	int size)
{
	static char const hex[] = "0123456789abcdef";
	int length = 0;
	unsigned char const *cursor;

	if (size < 3)
		return -1;
	out[length++] = '"';
	for (cursor = (unsigned char const *)text; *cursor; cursor++)
	{
		char escaped[8];
		int count;

		if (*cursor == '"' || *cursor == '\\')
		{
			escaped[0] = '\\';
			escaped[1] = (char)*cursor;
			count = 2;
		}
		else if (*cursor < 0x20 || *cursor >= 0x7F)
		{
			/* (control characters, and anything not ASCII: a name's or a
			tag's, which should be neither) */
			escaped[0] = '\\';
			escaped[1] = 'u';
			escaped[2] = '0';
			escaped[3] = '0';
			escaped[4] = hex[*cursor >> 4];
			escaped[5] = hex[*cursor & 15];
			count = 6;
		}
		else
		{
			escaped[0] = (char)*cursor;
			count = 1;
		}
		if (length + count + 2 > size)
			return -1;
		memcpy(out + length, escaped, (size_t)count);
		length += count;
	}
	out[length++] = '"';
	out[length] = 0;
	return length;
}

#endif
