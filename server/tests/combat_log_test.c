/*
COMBAT_LOG_TEST.C

Tests of the dedicated server's combat log (port/common/server/host/combat_log.c)
and its file (server/platform/combat_log_file.c): the kill and minute
lines and what they say, a game played fairly flagging nothing, each
suspicion rule firing on the play it is for (and its line limited), a bot
never flagged, JSON strings, and the file's turning over by day and size,
its days kept and its mode. Built and run by tools/test_server_combat.py
(with AddressSanitizer and UndefinedBehaviorSanitizer where the compiler
has them); exits nonzero on a failure.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../../port/linux/host/combat_log.h"
#include "../../port/linux/host/combat_log_file.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int failures;
static int checks;

#define CHECK(condition) \
	do \
	{ \
		checks++; \
		if (!(condition)) \
		{ \
			printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
			failures++; \
		} \
	} while (0)

/* ---------- what the unit wrote */

enum
{
	LINES_KEPT = 512,
	SUSPECTS_KEPT = 64,
};

static char lines[LINES_KEPT][COMBAT_LOG_LINE_SIZE];
static int line_count;
static struct combat_log_suspect suspects[SUSPECTS_KEPT];
static int suspect_count;

static void sink(void *context, char const *line, int length)
{
	(void)context;
	CHECK(length == (int)strlen(line));
	if (line_count < LINES_KEPT)
		snprintf(lines[line_count++], COMBAT_LOG_LINE_SIZE, "%s", line);
}

static void suspect_sink(void *context, struct combat_log_suspect const *suspect)
{
	(void)context;
	if (suspect_count < SUSPECTS_KEPT)
		suspects[suspect_count++] = *suspect;
}

static void forget_output(void)
{
	line_count = 0;
	suspect_count = 0;
}

/* the last line of an event, NULL for none */
static char const *last_line(char const *event)
{
	char key[64];
	int index;

	snprintf(key, sizeof(key), "{\"event\": \"%s\"", event);
	for (index = line_count - 1; index >= 0; index--)
	{
		if (!strncmp(lines[index], key, strlen(key)))
			return lines[index];
	}
	return NULL;
}

static int count_lines(char const *event)
{
	char key[64];
	int index, count = 0;

	snprintf(key, sizeof(key), "{\"event\": \"%s\"", event);
	for (index = 0; index < line_count; index++)
		count += !strncmp(lines[index], key, strlen(key));
	return count;
}

static int count_suspects(int rule, int slot)
{
	int index, count = 0;

	for (index = 0; index < suspect_count; index++)
		count += suspects[index].rule == rule && suspects[index].slot == slot;
	return count;
}

/* a line's whole structure: balanced braces and quotes */
static int well_formed(char const *line)
{
	int depth = 0, quoted = 0;
	char const *cursor;

	if (line[0] != '{')
		return 0;
	for (cursor = line; *cursor; cursor++)
	{
		if (quoted)
		{
			if (*cursor == '\\' && cursor[1])
				cursor++;
			else if (*cursor == '"')
				quoted = 0;
		}
		else if (*cursor == '"')
			quoted = 1;
		else if (*cursor == '{' || *cursor == '[')
			depth++;
		else if (*cursor == '}' || *cursor == ']')
		{
			if (--depth < 0)
				return 0;
		}
	}
	return depth == 0 && !quoted && cursor[-1] == '}';
}

/* ---------- a game */

static long long clock_now = 1797555600; /* 2026-12-18, 01:00 UTC */
static long tick_now;

static void at(long tick)
{
	tick_now = tick;
	combat_log_set_time(clock_now + tick / COMBAT_LOG_TICKS_PER_SECOND, tick_now);
}

static void player(int slot, char const *name, int client)
{
	struct combat_log_player who;

	memset(&who, 0, sizeof(who));
	snprintf(who.name, sizeof(who.name), "%s", name);
	who.machine = slot + 1;
	who.team = slot & 1;
	who.client = client;
	snprintf(who.hardware_id, sizeof(who.hardware_id), "%032x", slot + 1);
	snprintf(who.address, sizeof(who.address), "203.0.113.%d", slot + 10);
	combat_log_player_seen(slot, &who, 1);
}

static struct combat_log_weapon const assault_rifle = { 101, "weapons\\assault rifle\\assault rifle", 15.0f, 1, 300.0f };
static struct combat_log_weapon const pistol = { 102, "weapons\\pistol\\pistol", 5.0f, 1, 400.0f };
static struct combat_log_weapon const shotgun = { 103, "weapons\\shotgun\\shotgun", 1.5f, 15, 20.0f };

static void hit(int attacker, int victim, int headshot, float amount, float most, float distance, int killing)
{
	struct combat_log_hit h;

	memset(&h, 0, sizeof(h));
	h.attacker = attacker;
	h.victim = victim;
	h.damage_id = 900;
	snprintf(h.damage_name, sizeof(h.damage_name), "weapons\\pistol\\bullet");
	h.kind = _combat_log_kind_bullet;
	h.headshot = headshot;
	h.amount = amount;
	h.most = most;
	h.distance = distance;
	h.killing = killing;
	combat_log_hit(&h);
}

static void kill(int killer, int victim, float aim_error)
{
	struct combat_log_kill k;

	memset(&k, 0, sizeof(k));
	k.killer = killer;
	k.victim = victim;
	k.aim_error = aim_error;
	combat_log_kill(&k);
}

static void new_game(struct combat_log_settings const *settings)
{
	combat_log_configure(settings);
	combat_log_set_sinks(sink, suspect_sink, NULL);
	at(0);
	combat_log_game("bloodgulch", "slayer");
	player(0, "Alpha", _combat_log_client_delta);
	player(1, "Bravo", _combat_log_client_legacy);
	player(2, "Bot \"C\"", _combat_log_client_bot);
	player(3, "Delta", _combat_log_client_custom_edition);
}

/* a pistol kill as the game deals one: a shot each fifth of a second, a
hit each (the aim moving a few degrees a tick), the fifth kills */
static void fair_pistol_kill(int killer, int victim, long start)
{
	int shot;
	long tick;

	for (tick = start; tick <= start + 4 * 6; tick++)
	{
		at(tick);
		combat_log_aim(killer, 1.0f, 0.02f * (float)(tick - start), 0.0f);
		if ((tick - start) % 6)
			continue;
		shot = (int)((tick - start) / 6);
		combat_log_shot(killer, &pistol, 1);
		hit(killer, victim, shot == 4, 0.25f, 2.0f, 30.0f, shot == 4);
	}
	kill(killer, victim, 2.0f);
	combat_log_player_seen(victim, &(struct combat_log_player){ "x", victim + 1, 0, 0, "", "", "" }, 1);
}

static void test_fair_game(void)
{
	struct combat_log_settings settings;
	char const *line;
	int round;

	combat_log_default_settings(&settings);
	forget_output();
	new_game(&settings);
	CHECK(count_lines("game") == 1);
	line = last_line("game");
	CHECK(line && strstr(line, "\"map\": \"bloodgulch\"") && strstr(line, "\"game_type\": \"slayer\""));
	/* (player 1's name and who they are come back as they were seen) */
	player(1, "Bravo", _combat_log_client_legacy);
	fair_pistol_kill(0, 1, 30);
	line = last_line("kill");
	CHECK(line != NULL);
	if (line)
	{
		CHECK(well_formed(line));
		CHECK(strstr(line, "\"killer\": {\"slot\": 0, \"id\": null, \"name\": \"Alpha\", \"machine\": 1") != NULL);
		CHECK(strstr(line, "\"client\": \"delta\"") != NULL);
		CHECK(strstr(line, "\"victim\": {\"slot\": 1, \"id\": null, \"name\": \"Bravo\"") != NULL);
		CHECK(strstr(line, "\"client\": \"legacy\"") != NULL);
		CHECK(strstr(line, "\"hwid\": \"00000000000000000000000000000001\"") != NULL);
		CHECK(strstr(line, "\"address\": \"203.0.113.10\"") != NULL);
		CHECK(strstr(line, "\"weapon\": \"weapons\\\\pistol\\\\pistol\"") != NULL);
		CHECK(strstr(line, "\"damage\": \"weapons\\\\pistol\\\\bullet\"") != NULL);
		CHECK(strstr(line, "\"kind\": \"bullet\"") != NULL);
		CHECK(strstr(line, "\"headshot\": true") != NULL);
		CHECK(strstr(line, "\"distance\": 30.00") != NULL);
		/* (the first hit at tick 30, the kill at 54: 0.8 s; five shots, five
		hits; the pistol needs 4 pulls at 5 a second for them) */
		CHECK(strstr(line, "\"time_to_kill\": 0.80") != NULL);
		CHECK(strstr(line, "\"since_first_shot\": 0.80") != NULL);
		CHECK(strstr(line, "\"shots\": 5, \"hits\": 5, \"headshots\": 1, \"damage_dealt\": 1.250") != NULL);
		CHECK(strstr(line, "\"least_time\": 0.80") != NULL);
		CHECK(strstr(line, "\"error\": 2.0") != NULL);
		CHECK(strstr(line, "\"friendly\": false, \"suicide\": false") != NULL);
	}
	/* (a minute of them: nothing flagged) */
	for (round = 0; round < 24; round++)
		fair_pistol_kill(round & 1, (round & 1) ^ 1, 60 + round * 45);
	CHECK(suspect_count == 0);
	/* each player's minute, once it is up */
	forget_output();
	at(60 * COMBAT_LOG_TICKS_PER_SECOND + 1);
	combat_log_update();
	at(65 * COMBAT_LOG_TICKS_PER_SECOND);
	combat_log_update();
	CHECK(count_lines("minute") == 2);
	line = last_line("minute");
	CHECK(line && well_formed(line));
	CHECK(line && strstr(line, "\"accuracy\": 1.000") && strstr(line, "\"headshot_ratio\": 1.000"));
	CHECK(line && strstr(line, "\"time_to_kill\": 0.80"));
	/* (the pistol fired at its rate: a second's pulls are its rate's 1.0 to
	1.2) */
	CHECK(line && strstr(line, "\"fire_rate_weapon\": \"weapons\\\\pistol\\\\pistol\""));
	forget_output();
	at(130 * COMBAT_LOG_TICKS_PER_SECOND);
	combat_log_update();
	CHECK(count_lines("minute") == 0);
	/* a suicide, a death to the world */
	forget_output();
	kill(1, 1, -1.0f);
	CHECK(last_line("kill") && strstr(last_line("kill"), "\"suicide\": true") &&
		strstr(last_line("kill"), "\"killer\": null"));
	kill(-1, 0, -1.0f);
	CHECK(count_lines("kill") == 2 && suspect_count == 0);
	/* an assault rifle held down: 15 a second is its rate */
	forget_output();
	{
		long tick;

		for (tick = 5000; tick < 5000 + 90; tick += 2)
		{
			at(tick);
			combat_log_shot(0, &assault_rifle, 1);
			hit(0, 1, 0, 0.05f, 0.5f, 20.0f, 0);
		}
	}
	CHECK(suspect_count == 0);
	/* a shotgun's pellets: fifteen hits of one pull */
	forget_output();
	at(6000);
	combat_log_shot(0, &shotgun, 15);
	{
		int pellet;

		for (pellet = 0; pellet < 15; pellet++)
			hit(0, 1, 0, 0.05f, 0.5f, 3.0f, 0);
	}
	CHECK(suspect_count == 0);
}

static void test_rules(void)
{
	struct combat_log_settings settings;
	long tick;
	int index;

	combat_log_default_settings(&settings);
	settings.actions[_combat_log_rule_damage] = _combat_log_action_ban;

	/* fire rate: the pistol pulled every tick */
	forget_output();
	new_game(&settings);
	for (tick = 100; tick < 130; tick++)
	{
		at(tick);
		combat_log_shot(0, &pistol, 1);
	}
	CHECK(count_suspects(_combat_log_rule_fire_rate, 0) == 1);
	CHECK(count_lines("suspect") == 1);
	CHECK(last_line("suspect") && well_formed(last_line("suspect")) &&
		strstr(last_line("suspect"), "\"rule\": \"fire_rate\"") && strstr(last_line("suspect"), "\"action\": \"none\""));
	/* (and again within ten seconds: counted, no line, until the next) */
	for (tick = 130; tick < 160; tick++)
	{
		at(tick);
		combat_log_shot(0, &pistol, 1);
	}
	CHECK(count_suspects(_combat_log_rule_fire_rate, 0) == 1);
	at(160 + 11 * COMBAT_LOG_TICKS_PER_SECOND);
	for (index = 0; index < 10; index++)
		combat_log_shot(0, &pistol, 1);
	CHECK(count_suspects(_combat_log_rule_fire_rate, 0) == 2);
	CHECK(last_line("suspect") && !strstr(last_line("suspect"), "\"more\": 0"));

	/* hits with no projectiles to match: a burst of reports */
	forget_output();
	new_game(&settings);
	at(300);
	combat_log_shot(1, &pistol, 1);
	for (index = 0; index < 8; index++)
		hit(1, 0, 0, 0.2f, 2.0f, 20.0f, 0);
	CHECK(count_suspects(_combat_log_rule_fire_rate, 1) == 1);

	/* one projectile on a vehicle's riders, a hit each: one hit, no flag */
	forget_output();
	new_game(&settings);
	for (index = 0; index < 4; index++)
	{
		int rider;

		at(500 + index * 30);
		combat_log_shot(1, &pistol, 1);
		for (rider = 0; rider < 3; rider++)
		{
			struct combat_log_hit h;

			memset(&h, 0, sizeof(h));
			h.attacker = 1;
			h.victim = rider == 1 ? 2 : rider == 2 ? 3 : 0;
			h.damage_id = 900;
			snprintf(h.damage_name, sizeof(h.damage_name), "weapons\\pistol\\bullet");
			h.kind = _combat_log_kind_bullet;
			h.amount = 0.2f;
			h.most = 2.0f;
			h.distance = 20.0f;
			h.same_impact = rider > 0;
			combat_log_hit(&h);
		}
	}
	CHECK(count_suspects(_combat_log_rule_fire_rate, 1) == 0);

	/* damage past what one hit can, with its action */
	forget_output();
	new_game(&settings);
	at(400);
	combat_log_shot(1, &pistol, 1);
	hit(1, 0, 0, 5.0f, 1.0f, 20.0f, 1);
	CHECK(count_suspects(_combat_log_rule_damage, 1) == 1);
	CHECK(suspect_count && suspects[0].action == _combat_log_action_ban);
	/* (a headshot that kills outright is the game's own) */
	forget_output();
	at(420);
	combat_log_shot(1, &pistol, 1);
	hit(1, 3, 1, 5.0f, 1.0f, 20.0f, 1);
	CHECK(count_suspects(_combat_log_rule_damage, 1) == 0);

	/* a kill with no shot seen */
	forget_output();
	new_game(&settings);
	at(500);
	hit(1, 0, 0, 1.0f, 2.0f, 20.0f, 1);
	kill(1, 0, 3.0f);
	CHECK(count_suspects(_combat_log_rule_no_shots, 1) == 1);
	CHECK(last_line("kill") && strstr(last_line("kill"), "\"shots\": 0"));

	/* ... nor one whose shot the server saw only after the first hit */
	forget_output();
	new_game(&settings);
	at(510);
	hit(1, 0, 0, 1.0f, 2.0f, 20.0f, 0);
	at(512);
	combat_log_shot(1, &assault_rifle, 1);
	at(515);
	hit(1, 0, 0, 1.0f, 2.0f, 20.0f, 1);
	kill(1, 0, 3.0f);
	CHECK(count_suspects(_combat_log_rule_no_shots, 1) == 0);

	/* ... but not one whose first shots were pushed out of the kept ones
	(a long fight: the first hit long ago, many shots since) */
	forget_output();
	new_game(&settings);
	at(520);
	combat_log_shot(1, &assault_rifle, 1);
	at(530);
	hit(1, 0, 0, 1.0f, 2.0f, 20.0f, 0);
	{
		int shot;

		for (shot = 0; shot < 80; shot++)
		{
			at(540 + shot * 3);
			combat_log_shot(1, &assault_rifle, 1);
		}
	}
	hit(1, 0, 0, 1.0f, 2.0f, 20.0f, 1);
	kill(1, 0, 3.0f);
	CHECK(count_suspects(_combat_log_rule_no_shots, 1) == 0);

	/* a kill from beyond the weapon's range */
	forget_output();
	new_game(&settings);
	at(600);
	combat_log_shot(0, &shotgun, 15);
	hit(0, 1, 0, 1.0f, 2.0f, 200.0f, 1);
	kill(0, 1, 1.0f);
	CHECK(count_suspects(_combat_log_rule_distance, 0) == 1);

	/* kills faster than the weapon, three in five minutes */
	forget_output();
	new_game(&settings);
	for (index = 0; index < 3; index++)
	{
		int shot;

		at(1000 + index * 300);
		for (shot = 0; shot < 5; shot++)
		{
			combat_log_shot(0, &pistol, 1);
			hit(0, 1, shot == 4, 0.25f, 2.0f, 20.0f, shot == 4);
		}
		kill(0, 1, 1.0f);
		player(1, "Bravo", _combat_log_client_legacy);
		CHECK(count_suspects(_combat_log_rule_fast_kills, 0) == (index == 2));
	}

	/* a snap onto the head */
	forget_output();
	new_game(&settings);
	for (tick = 2000; tick < 2010; tick++)
	{
		at(tick);
		combat_log_aim(0, tick < 2008 ? 1.0f : 0.0f, tick < 2008 ? 0.0f : 1.0f, 0.0f);
	}
	combat_log_shot(0, &pistol, 1);
	hit(0, 1, 1, 1.0f, 2.0f, 20.0f, 1);
	kill(0, 1, 1.0f);
	CHECK(count_suspects(_combat_log_rule_aim_snap, 0) == 1);
	CHECK(last_line("kill") && strstr(last_line("kill"), "\"largest_turn\": 90.0"));
	/* (the same turn, a body shot: none) */
	forget_output();
	player(1, "Bravo", _combat_log_client_legacy);
	for (tick = 3000; tick < 3010; tick++)
	{
		at(tick);
		combat_log_aim(0, tick < 3008 ? 1.0f : 0.0f, tick < 3008 ? 0.0f : 1.0f, 0.0f);
	}
	combat_log_shot(0, &pistol, 1);
	hit(0, 1, 0, 1.0f, 2.0f, 20.0f, 1);
	kill(0, 1, 1.0f);
	CHECK(count_suspects(_combat_log_rule_aim_snap, 0) == 0);

	/* a bot: never flagged */
	forget_output();
	new_game(&settings);
	for (tick = 100; tick < 130; tick++)
	{
		at(tick);
		combat_log_shot(2, &pistol, 1);
	}
	at(140);
	hit(2, 0, 0, 5.0f, 1.0f, 20.0f, 1);
	kill(2, 0, 1.0f);
	CHECK(suspect_count == 0);

	/* the flags off: no rule looked at */
	settings.flags = 0;
	forget_output();
	new_game(&settings);
	at(500);
	hit(1, 0, 0, 9.0f, 1.0f, 900.0f, 1);
	kill(1, 0, 1.0f);
	CHECK(suspect_count == 0 && count_lines("kill") == 1);
	/* ... and a threshold of 0 turns its rule off */
	combat_log_default_settings(&settings);
	settings.no_shots = 0;
	forget_output();
	new_game(&settings);
	at(500);
	hit(1, 0, 0, 1.0f, 2.0f, 20.0f, 1);
	kill(1, 0, 1.0f);
	CHECK(count_suspects(_combat_log_rule_no_shots, 1) == 0);
}

static void test_refused_and_names(void)
{
	struct combat_log_settings settings;
	char out[64];

	combat_log_default_settings(&settings);
	forget_output();
	new_game(&settings);
	combat_log_refused(2, "hit_report", 3);
	CHECK(last_line("refused") && strstr(last_line("refused"), "\"machine\": 2") &&
		strstr(last_line("refused"), "\"name\": \"Bravo\"") && strstr(last_line("refused"), "\"count\": 3"));
	/* (a name with a quote and a control character, as JSON) */
	CHECK(combat_log_json_string("Bot \"C\"\n\x01", out, (int)sizeof(out)) > 0);
	CHECK(!strcmp(out, "\"Bot \\\"C\\\"\\u000a\\u0001\""));
	CHECK(combat_log_json_string("toolong", out, 5) == -1);
	CHECK(combat_log_json_string("", out, 3) == 2 && !strcmp(out, "\"\""));
	CHECK(!strcmp(combat_log_rule_name(_combat_log_rule_aim_snap), "aim_snap"));
	CHECK(!strcmp(combat_log_client_name(99), "unknown"));
	/* (out-of-range slots are let be) */
	combat_log_player_seen(-1, NULL, 0);
	combat_log_aim(COMBAT_LOG_SLOTS, 0, 0, 0);
	combat_log_shot(500, &pistol, 1);
	hit(-1, 900, 0, 1.0f, 1.0f, 1.0f, 1);
	kill(-5, -5, 0.0f);
}

static void test_reports_and_players(void)
{
	struct combat_log_settings settings;
	struct combat_log_player who;
	struct combat_log_score score = { 7, 2, 1, 0, 1 };
	char const *names[3] = { "movement", "hit_report", "line_of_sight_taken" };
	unsigned long counts[3] = { 0, 4, 2 };
	char const *line;
	int index;

	combat_log_default_settings(&settings);
	forget_output();
	new_game(&settings);
	/* join, rename and leave, on the player's id */
	memset(&who, 0, sizeof(who));
	snprintf(who.name, sizeof(who.name), "BOT_SERVER");
	snprintf(who.id, sizeof(who.id), "5f00-17");
	snprintf(who.address, sizeof(who.address), "198.51.100.9");
	who.machine = 9;
	who.client = _combat_log_client_legacy;
	combat_log_player_seen(9, &who, 1);
	combat_log_join(9, &who);
	line = last_line("join");
	CHECK(line && well_formed(line) && strstr(line, "\"id\": \"5f00-17\"") && strstr(line, "\"name\": \"BOT_SERVER\"") &&
		strstr(line, "\"address\": \"198.51.100.9\""));
	snprintf(who.name, sizeof(who.name), "Player");
	combat_log_player_seen(9, &who, 0);
	combat_log_rename(9, &who, "BOT_SERVER");
	line = last_line("rename");
	CHECK(line && well_formed(line) && strstr(line, "\"old_name\": \"BOT_SERVER\"") && strstr(line, "\"id\": \"5f00-17\""));
	/* a burst of reports: most refused (the rate), the rest headshots */
	at(3000);
	for (index = 0; index < 30; index++)
	{
		int taken = index % 4 == 0;

		combat_log_report(9, 9, "weapons\\pistol\\bullet", 0, taken, taken ? NULL : "rate", 2, 20.0f);
		if (taken)
		{
			combat_log_shot(9, &pistol, 1);
			{
				struct combat_log_hit h;

				memset(&h, 0, sizeof(h));
				h.attacker = 9;
				h.victim = 1;
				h.kind = _combat_log_kind_bullet;
				h.headshot = 1;
				h.amount = 0.3f;
				h.most = 2.0f;
				h.distance = 20.0f;
				h.reported = 1;
				combat_log_hit(&h);
			}
		}
	}
	CHECK(count_suspects(_combat_log_rule_refused_share, 9) == 1);
	CHECK(last_line("suspect") && strstr(last_line("suspect"), "hit reports refused"));
	/* (one without a line of sight, from far: its line and the flag) */
	combat_log_report(9, 9, "weapons\\pistol\\bullet", 0, 1, NULL, 1, 64.0f);
	line = last_line("no_sight");
	CHECK(line && well_formed(line) && strstr(line, "\"verdict\": \"taken\"") && strstr(line, "\"distance\": 64.00") &&
		strstr(line, "\"target\": {\"slot\": 0"));
	CHECK(count_suspects(_combat_log_rule_no_sight, 9) == 1);
	combat_log_report(9, 9, "weapons\\pistol\\bullet", 0, 1, NULL, 1, 10.0f);
	CHECK(count_lines("no_sight") == 1);
	/* the minute: its reports line, the headshot share (8 of 8: fewer
	than 20, no flag), then 20 more headshots */
	at(3000 + 61 * COMBAT_LOG_TICKS_PER_SECOND);
	combat_log_update();
	line = last_line("reports");
	CHECK(line && well_formed(line) && strstr(line, "\"span\": \"minute\"") && strstr(line, "\"reports\": 32") &&
		strstr(line, "\"refused\": 22") && strstr(line, "\"reasons\": {\"rate\": 22}") &&
		strstr(line, "\"headshot_share\": 1.000") && strstr(line, "\"no_sight_taken\": 2"));
	CHECK(count_suspects(_combat_log_rule_headshot_share, 9) == 0);
	for (index = 0; index < 20; index++)
	{
		struct combat_log_hit h;

		memset(&h, 0, sizeof(h));
		h.attacker = 9;
		h.victim = 1;
		h.kind = _combat_log_kind_bullet;
		h.headshot = 1;
		h.reported = 1;
		h.amount = 0.1f;
		h.most = 2.0f;
		combat_log_hit(&h);
	}
	at(3000 + 122 * COMBAT_LOG_TICKS_PER_SECOND);
	combat_log_update();
	CHECK(count_suspects(_combat_log_rule_headshot_share, 9) == 1);
	/* kills per minute: 16 */
	for (index = 0; index < 16; index++)
	{
		at(8000 + index * 30);
		kill(9, 1, -1.0f);
		player(1, "Bravo", _combat_log_client_legacy);
	}
	CHECK(count_suspects(_combat_log_rule_kills_per_minute, 9) == 1);
	/* evidence, the scoreboard, a leave */
	combat_log_evidence(9, 9, "game_end", 3, names, counts);
	line = last_line("evidence");
	CHECK(line && well_formed(line) && strstr(line, "\"hit_report\": 4") && strstr(line, "\"total\": 6") &&
		strstr(line, "\"why\": \"game_end\""));
	counts[1] = counts[2] = 0;
	forget_output();
	combat_log_evidence(9, 9, "leave", 3, names, counts);
	CHECK(count_lines("evidence") == 0);
	combat_log_score(9, &score);
	combat_log_score(2, &score);
	combat_log_game_end();
	CHECK(count_lines("score") == 5);
	line = last_line("score");
	CHECK(line && well_formed(line) && strstr(line, "\"name\": \"Player\"") &&
		strstr(line, "\"kills\": 7, \"deaths\": 2, \"assists\": 1"));
	{
		int found = 0;

		for (index = 0; index < line_count; index++)
			found += !strncmp(lines[index], "{\"event\": \"score\",", 18) && strstr(lines[index], "\"client\": \"bot\"") &&
				strstr(lines[index], "\"kills\": 7");
		CHECK(found == 1);
	}
	CHECK(last_line("reports") && strstr(last_line("reports"), "\"span\": \"game\""));
	combat_log_leave(9, &who);
	line = last_line("leave");
	CHECK(line && well_formed(line) && strstr(line, "\"id\": \"5f00-17\""));
	combat_log_leave(-1, &who);
	CHECK(last_line("leave") && strstr(last_line("leave"), "\"slot\": null"));
}

/* ---------- the file */

static int file_count(char const *folder, char const *prefix)
{
	DIR *directory = opendir(folder);
	struct dirent *entry;
	int count = 0;

	if (!directory)
		return -1;
	while ((entry = readdir(directory)) != NULL)
		count += !strncmp(entry->d_name, prefix, strlen(prefix));
	closedir(directory);
	return count;
}

static int file_exists(char const *folder, char const *name)
{
	char path[1024];
	struct stat information;

	snprintf(path, sizeof(path), "%s/%s", folder, name);
	return stat(path, &information) == 0;
}

static void test_file(char const *folder)
{
	char path[1024];
	struct stat information;
	FILE *old;
	int index;

	/* (an old day's file to remove, and one to keep) */
	snprintf(path, sizeof(path), "%s/combat-2026-08-01.log", folder);
	old = fopen(path, "w");
	CHECK(old != NULL);
	if (old)
		fclose(old);
	snprintf(path, sizeof(path), "%s/combat-2026-12-01.3.log", folder);
	old = fopen(path, "w");
	if (old)
		fclose(old);
	snprintf(path, sizeof(path), "%s/combat-notes.txt", folder);
	old = fopen(path, "w");
	if (old)
		fclose(old);
	combat_log_file_set_clock(1797555600); /* 2026-12-18, 01:00 UTC */
	combat_log_file_configure(folder, 90, 200);
	CHECK(!file_exists(folder, "combat-2026-08-01.log"));
	CHECK(file_exists(folder, "combat-2026-12-01.3.log"));
	CHECK(file_exists(folder, "combat-notes.txt"));
	CHECK(combat_log_file_write("{\"event\": \"one\"}", 16));
	snprintf(path, sizeof(path), "%s/combat.log", folder);
	CHECK(stat(path, &information) == 0 && (information.st_mode & 0777) == 0600);
	CHECK(information.st_size == 17);
	/* past its size: turned over to the day's next name */
	for (index = 0; index < 20; index++)
		CHECK(combat_log_file_write("{\"event\": \"line of twenty\"}", 27));
	CHECK(file_exists(folder, "combat-2026-12-18.log"));
	CHECK(file_exists(folder, "combat-2026-12-18.1.log"));
	CHECK(stat(path, &information) == 0 && information.st_size <= 200 + 28);
	/* the next day: turned over, and the next day's lines in combat.log */
	combat_log_file_set_clock(1797555600 + 86400);
	CHECK(combat_log_file_write("{\"event\": \"tomorrow\"}", 21));
	CHECK(stat(path, &information) == 0 && information.st_size == 22);
	CHECK(file_count(folder, "combat-2026-12-18") >= 3);
	/* 90 days on: the 12-18 files removed when the day's file opens */
	combat_log_file_set_clock(1797555600 + 91LL * 86400);
	CHECK(combat_log_file_write("{\"event\": \"later\"}", 18));
	CHECK(file_count(folder, "combat-2026-12-18") == 0);
	CHECK(file_count(folder, "combat-2026-12-19") == 1);
	CHECK(!file_exists(folder, "combat-2026-12-01.3.log"));
	/* a restart on a later day: the file left from before turned over */
	combat_log_file_close();
	combat_log_file_set_clock(1797555600 + 93LL * 86400);
	{
		/* (its time as it was written: two days before) */
		struct timespec times[2];

		times[0].tv_sec = times[1].tv_sec = (time_t)(1797555600 + 91LL * 86400 + 60);
		times[0].tv_nsec = times[1].tv_nsec = 0;
		utimensat(AT_FDCWD, path, times, 0);
	}
	combat_log_file_configure(folder, 90, 200);
	CHECK(combat_log_file_write("{\"event\": \"restart\"}", 20));
	CHECK(file_exists(folder, "combat-2027-03-19.log"));
	CHECK(stat(path, &information) == 0 && information.st_size == 21);
	/* none removed with 0 days */
	combat_log_file_configure(folder, 0, 0);
	combat_log_file_set_clock(1797555600 + 900LL * 86400);
	CHECK(combat_log_file_write("{\"event\": \"far later\"}", 22));
	CHECK(file_exists(folder, "combat-2027-03-19.log"));
	CHECK(combat_log_file_dropped() == 0);
	/* a folder that cannot be written: dropped and counted */
	combat_log_file_configure("/nonexistent-combat-log-folder", 90, 0);
	CHECK(!combat_log_file_write("{}", 2));
	CHECK(combat_log_file_dropped() == 1);
	combat_log_file_close();
}

int main(int argc, char **argv)
{
	char folder[1024] = "/tmp/combat_log_testXXXXXX";

	if (argc > 1)
	{
		snprintf(folder, sizeof(folder), "%s", argv[1]);
		mkdir(folder, 0700);
	}
	else if (!mkdtemp(folder))
	{
		printf("FAIL no temporary folder\n");
		return 1;
	}
	test_fair_game();
	test_rules();
	test_refused_and_names();
	test_reports_and_players();
	test_file(folder);
	printf("%d checks, %d failures\n", checks, failures);
	return failures ? 1 : 0;
}
