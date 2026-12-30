/*
H2_TERRITORIES.C

Halo 2's Territories (port), on a Halo 2 level: the map's territories are
held by the players who take them, and a side scores a second of time for
each territory it holds each second, to the variant's score to win.

- The territories: the scenario's netgame flags of type 10, territory i
  those of identifier i (the variant's count of them in play: 0 to count-1).
  A territory's first flag is its middle; the others make it a cylinder: its
  radius their farthest on the ground (1 at least), its floor and top their
  lowest below and highest above the middle (0.1 and 0.9 at least, the top
  0.8 over its highest).
- A living player stands in the territory around his unit's origin. In a
  neutral one he takes it after the variant's control time inside; in one
  an enemy holds he undoes the enemy's hold after its contest time (the
  territory then neutral, to be taken again) - unless the holding player
  himself stands in it, which keeps the time at 0. Each player's time is
  his own; out of the territory it falls three ticks a tick, and it starts
  again from 0 in another territory or when the territory changes hands.
- A holder who quits leaves the territory neutral.
- Checked against Kirk's Halo 2 decompilation (Halo 2: kirklandsig/halo2-decompiled,
  src/ paths; credit KirkLazarus and contributors): the shape and the
  times match game_rules/hill_and_territories.cpp:139-143 (radius 1 at
  least, 0.1 below, 0.9 above, the top 0.8 over the highest, time falling
  3 ticks a tick), :1175 territories_update_players @0x2bfc40, :1626
  territories_update_holders @0x2bff80 and :1582 territories_update_scores
  @0x2c0a90. The built-in variant's times below are MCC's, not the code's
  defaults.
- The built-in variant is MCC's "3 Plots": a team game, 300 s to win (5
  minutes), 3 territories, 3 s contest time, 5 s control time, 10 s respawn,
  5 s suicide penalty; free for all plays the same rules. The Xbox's is the
  same: its first Territories preset is 3 Plots, and the Xbox disc's
  mainmenu.map (tools/h2_variant_presets.py) gives it 300 s, 5 s suicide
  penalty and 3 s contest over Territories' defaults of 3 territories, 5 s
  control and 10 s respawn (presets over defaults:
  game_variant_settings_add_presets @0x149f88). The code's 5 s contest time
  is Land Grab's and the defaults', not 3 Plots'.

Built on King of the Hill: a Territories game type is a King variant with
Territories' magic and settings in the variant's bytes past King's one
switch (struct territories_variant here; zeros in every other King variant),
its engine King's with these callbacks over it (territories_engine_get, the
hooks in game_engine.c); on a Halo CE map it is King. The scores are ticks,
as King's (its time strings and score to win in minutes). Each territory has
a nav point (grey, or its holder's colour); a player in one is told how far
he has taken it.

Host authoritative: only the host (a local game's machine, a network game's
host) moves the territories and scores; its clients take the holders, each
player's territory and progress and the scores from the game type's state it
sends (territories_write_network_state, in King's place) and check every
value before taking it.

HALO_TERRITORIES_LOG=1 logs the holders, scores and each player's progress
once a second, on a host and on a client (what it has from the host).
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/game_engine_king.h"
#include "game/players.h"
#include "interface/hud_messaging.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "text/unicode.h"
#include "units/units.h"

#include "h2_cache.h"
#include "h2_territories.h"
#include "h3_results.h"
#include "lang.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- the platform's and the game's */

void platform_log(char const *format, ...);
#include "h2_medals.h"
boolean network_game_distributed_client(void);
byte distributed_player_to_byte(long player_index);
long distributed_player_from_byte(byte player_index);
boolean h2_rules_level(void);
boolean h3_level_direct_loaded(void);
void game_engine_play_h2_announcement(char const *h2_name);
/* h2_hud.c's: Halo 2's multiplayer events, the count read for the level */
void h2_hud_mp_event_named(int kind, int event, long cause_player_index, long effect_player_index, wchar_t const *name);
long h2_hud_mp_event_count(void);
long h2_sound_vessel(char const *h2_name);

/* ---------- constants */

enum
{
	H2T_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	/* (a player in no territory; a territory with no holder, on the wire) */
	H2T_NONE = 0xFF,
	/* a player's progress as Halo 2 keeps it (0 to 63) */
	H2T_PROGRESS_FULL = 63,
	/* how fast a player's time falls out of the territory, a tick */
	H2T_DECAY = 3,
	/* a territory's flags read */
	H2T_FLAGS_PER_TERRITORY = 8,
	H2T_NETWORK_STATE_VERSION = 1,
	/* the state messages (player->state_message): past the game's and King's */
	_territories_message_taking = 0x60,
	_territories_message_contesting,
	_territories_message_held,
};

/* the game's scores (ticks) no state may pass: 1000 hours */
#define H2T_MAXIMUM_SCORE (1000L * 3600L * TICKS_PER_SECOND)

/* ---------- structures */

/* a Territories game type's settings, in the variant's bytes where King's
are (game_engine.h's union game_engine_variant: King's one switch first) */
enum
{
	/* 'TERR' */
	TERRITORIES_VARIANT_MAGIC = 0x52524554,
	TERRITORIES_VARIANT_VERSION = 1,
};

struct territories_variant
{
	boolean moving_hill;
	/* TERRITORIES_VARIANT_VERSION, the territories in play (1 to
	MAXIMUM_TERRITORIES) and the magic */
	byte version;
	byte territory_count;
	byte reserved;
	unsigned long magic;
	/* seconds to undo an enemy's control of a territory, and to take a
	neutral one (1 to 600 each) */
	short contest_seconds;
	short control_seconds;
};

typedef char verify_territories_variant_size[
	sizeof(struct territories_variant) == 12 && sizeof(struct territories_variant) <= sizeof(union game_engine_variant) ?
	1 : -1];

struct h2_territory
{
	boolean present;
	short flag_count;
	real_point3d center;
	real radius;
	real below;
	real above;
};

struct h2_territory_player
{
	/* ticks spent undoing an enemy's hold, taking a neutral territory */
	long contest;
	long control;
	/* the territory stood in, the one last left (H2T_NONE: none) */
	byte territory;
	byte previous;
	/* the progress shown, 0 to H2T_PROGRESS_FULL */
	byte progress;
};

/* Territories' state on the wire, where King's would be */
struct territories_network_state
{
	byte version;
	byte count;
	byte pad[2];
	/* each territory's holder (distributed_player_to_byte) */
	byte holders[MAXIMUM_TERRITORIES];
	/* each player's territory and progress, by absolute index */
	byte territory[H2T_PLAYERS];
	byte progress[H2T_PLAYERS];
	/* ticks: each player's (absolute index), each team's */
	long player_score[H2T_PLAYERS];
	long team_score[H2T_PLAYERS];
};

typedef char verify_territories_network_state_size[
	sizeof(struct territories_network_state) == 4 + MAXIMUM_TERRITORIES + 2 * H2T_PLAYERS + 8 * H2T_PLAYERS ? 1 : -1];
typedef char verify_territories_network_state_fits[
	sizeof(struct territories_network_state) <= GAME_ENGINE_MAXIMUM_NETWORK_STATE_SIZE ? 1 : -1];

static struct
{
	struct game_engine engine;
	/* the level's (h2_territories_map_loaded) */
	char map_name[64];
	struct h2_territory territories[MAXIMUM_TERRITORIES];
	/* the game's: the territories in play (0 to count-1, those the map
	has), the times in ticks */
	long count;
	long contest_ticks;
	long control_ticks;
	long holders[MAXIMUM_TERRITORIES];
	struct h2_territory_player players[H2T_PLAYERS];
	long player_score[H2T_PLAYERS];
	long team_score[H2T_PLAYERS];
	/* (a game with no territory: said once; an announcer line the level has
	no sound for, each once) */
	boolean none_logged;
	unsigned long silent_logged;
} h2t;

/* ---------- the variant */

boolean territories_variant(
	struct game_variant const *variant)
{
	struct territories_variant settings;

	if (!variant || variant->game_engine_index != game_engine_king)
		return FALSE;
	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	return settings.magic == TERRITORIES_VARIANT_MAGIC && settings.version != 0;
}

void territories_variant_clamp(
	struct game_variant *variant)
{
	struct territories_variant settings;

	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	settings.moving_hill = FALSE;
	settings.version = TERRITORIES_VARIANT_VERSION;
	settings.territory_count = (byte)PIN(settings.territory_count, 1, MAXIMUM_TERRITORIES);
	settings.reserved = 0;
	settings.contest_seconds = (short)PIN(settings.contest_seconds, 1, 600);
	settings.control_seconds = (short)PIN(settings.control_seconds, 1, 600);
	memcpy(&variant->game_engine_variant, &settings, sizeof(settings));
}

static struct game_variant *build_game_variant_territories_teams(
	struct game_variant *variant,
	boolean teams)
{
	struct game_variant result;
	struct territories_variant settings;

	csmemset(&result, 0, sizeof(result));
	ustrncpy(result.human_readable_game_description, L"Territories",
		NUMBEROF(result.human_readable_game_description) - 1);
	result.game_engine_index = game_engine_king;
	SET_FLAG(result.universal_variant.flags, _game_variant_draw_object_in_motion_sensor_bit, TRUE);
	SET_FLAG(result.universal_variant.flags, _game_variant_allow_friendly_navpoints_bit, TRUE);
	result.universal_variant.teams = teams;
	/* (the nav points: game_engine.c's _radar_nav_point) */
	result.universal_variant.goal_radar = 1;
	result.universal_variant.health = 1.0f;
	/* MCC's 3 Plots: 300 s to win, 10 s respawn, 5 s suicide penalty */
	result.universal_variant.score_to_win = 300 / 60;
	result.universal_variant.respawn_time = 10 * TICKS_PER_SECOND;
	result.universal_variant.suicide_penalty = 5 * TICKS_PER_SECOND;
	/* (Team King's: the map's Warthogs) */
	result.universal_variant.vehicle_set = 2;
	csmemset(&settings, 0, sizeof(settings));
	settings.version = TERRITORIES_VARIANT_VERSION;
	settings.magic = TERRITORIES_VARIANT_MAGIC;
	settings.territory_count = 3;
	settings.contest_seconds = 3;
	settings.control_seconds = 5;
	memcpy(&result.game_engine_variant, &settings, sizeof(settings));
	/* (the game's own: playlist_profile.c's default bit) */
	result.flags = 1;
	*variant = result;
	return variant;
}

struct game_variant *build_game_variant_territories(
	struct game_variant *variant)
{
	return build_game_variant_territories_teams(variant, TRUE);
}

struct game_variant *build_game_variant_ffa_territories(
	struct game_variant *variant)
{
	return build_game_variant_territories_teams(variant, FALSE);
}

/* ---------- the level's territories */

static short h2t_read16(unsigned char const *p)
{
	return (short)((unsigned short)p[0] | ((unsigned short)p[1] << 8));
}

static real h2t_readf(unsigned char const *p)
{
	unsigned long bits = (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) |
		((unsigned long)p[3] << 24);
	real value;

	memcpy(&value, &bits, sizeof(value));
	return value;
}

void h2_territories_map_cleared(
	void)
{
	csmemset(h2t.territories, 0, sizeof(h2t.territories));
	h2t.map_name[0] = 0;
}

void h2_territories_map_loaded(
	struct h2_cache *cache,
	char const *map_name)
{
	struct h2_cache_tag scenario;
	long flag_count = 0, made = 0, t, k;
	unsigned long flags = 0;

	h2_territories_map_cleared();
	if (!cache || !h2_cache_tag_get(cache, h2_cache_scenario_tag(cache), &scenario) ||
		!h2_cache_block(cache, scenario.address + 0x118, 0x20, &flag_count, &flags) || flag_count <= 0)
	{
		return;
	}
	snprintf(h2t.map_name, sizeof(h2t.map_name), "%s", map_name ? map_name : "");
	if (flag_count > 256)
		flag_count = 256;
	for (t = 0; t < MAXIMUM_TERRITORIES; t++)
	{
		struct h2_territory *territory = &h2t.territories[t];

		for (k = 0; k < flag_count && territory->flag_count < H2T_FLAGS_PER_TERRITORY; k++)
		{
			unsigned char const *h = h2_cache_at(cache, flags + 0x20 * k, 0x20);
			real_point3d point;

			/* (Halo 2's netgame flag: its point, facing, type @0x10, team
			@0x12, identifier @0x14) */
			if (!h || h2t_read16(h + 0x10) != 10 || h2t_read16(h + 0x14) != t)
				continue;
			point.x = h2t_readf(h);
			point.y = h2t_readf(h + 4);
			point.z = h2t_readf(h + 8);
			if (!(point.x == point.x && point.y == point.y && point.z == point.z))
				continue;
			if (!territory->present)
			{
				territory->present = TRUE;
				territory->center = point;
				territory->radius = 1.0f;
				territory->below = 0.1f;
				territory->above = 0.9f;
			}
			else
			{
				real dx = point.x - territory->center.x, dy = point.y - territory->center.y;

				territory->radius = MAX(territory->radius, (real)sqrt(dx * dx + dy * dy));
				territory->below = MAX(territory->below, territory->center.z - point.z);
				territory->above = MAX(territory->above, point.z - territory->center.z + 0.8f);
			}
			territory->flag_count++;
		}
		if (territory->present)
		{
			made++;
			platform_log("territories: %s territory %ld at (%.2f %.2f %.2f): %d flags, radius %.2f, %.2f below to %.2f above",
				h2t.map_name, t, territory->center.x, territory->center.y, territory->center.z, (int)territory->flag_count,
				territory->radius, territory->below, territory->above);
		}
	}
	platform_log("territories: %s has %ld territories", h2t.map_name, made);
}

/* (h3_gametypes.c) a level's territories given as they are: a Halo 3 level's,
each one's middle, radius and height below and above it, as its map places
them */
void h2_territories_level_set(
	char const *map_name,
	long count,
	real_point3d const *centers,
	real const *radii,
	real const *below,
	real const *above)
{
	long t;

	h2_territories_map_cleared();
	snprintf(h2t.map_name, sizeof(h2t.map_name), "%s", map_name ? map_name : "");
	for (t = 0; t < count && t < MAXIMUM_TERRITORIES; t++)
	{
		struct h2_territory *territory = &h2t.territories[t];

		territory->present = TRUE;
		territory->flag_count = 1;
		territory->center = centers[t];
		territory->radius = MAX(radii[t], 1.0f);
		territory->below = MAX(below[t], 0.1f);
		territory->above = MAX(above[t], 0.9f);
		platform_log("territories: %s territory %ld at (%.2f %.2f %.2f): radius %.2f, %.2f below to %.2f above", h2t.map_name, t,
			territory->center.x, territory->center.y, territory->center.z, territory->radius, territory->below, territory->above);
	}
}

/* (h3_gametypes.c) a Territories variant's count of territories and times */
void territories_variant_set(
	struct game_variant *variant,
	long territory_count,
	long contest_seconds,
	long control_seconds)
{
	struct territories_variant settings;

	if (!territories_variant(variant))
		return;
	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	settings.territory_count = (byte)PIN(territory_count, 1, MAXIMUM_TERRITORIES);
	settings.contest_seconds = (short)PIN(contest_seconds, 1, 600);
	settings.control_seconds = (short)PIN(control_seconds, 1, 600);
	memcpy(&variant->game_engine_variant, &settings, sizeof(settings));
}

/* ---------- the players */

static boolean h2t_host(void)
{
	return !network_game_distributed_client();
}

boolean territories_active(
	void)
{
	return game_engine != NULL && game_engine == &h2t.engine;
}

static boolean h2t_in_play(long territory)
{
	return territory >= 0 && territory < h2t.count && h2t.territories[territory].present;
}

static long h2t_absolute(long player_index)
{
	long absolute_index = player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	return absolute_index >= 0 && absolute_index < H2T_PLAYERS ? absolute_index : NONE;
}

static long h2t_team(struct player_datum const *player)
{
	return player->team_index >= 0 && player->team_index < H2T_PLAYERS ? player->team_index : NONE;
}

/* the player's living unit's origin (FALSE: none) */
static boolean h2t_living(struct player_datum const *player, real_point3d *origin)
{
	struct object_datum *object;

	if (player->unit_index == NONE || !(object = object_try_and_get(player->unit_index)) ||
		TEST_FLAG(object->object.damage_flags, _object_dead_bit))
	{
		return FALSE;
	}
	object_get_origin(player->unit_index, origin);
	return TRUE;
}

/* two players on one side: a team's, or (free for all) the same player */
static boolean h2t_same_side(long a, long b)
{
	struct player_datum *pa, *pb;

	if (a == NONE || b == NONE)
		return FALSE;
	if (a == b)
		return TRUE;
	if (!game_engine_has_teams() || !(pa = player_try_and_get(a)) || !(pb = player_try_and_get(b)))
		return FALSE;
	return pa->team_index == pb->team_index;
}

static void h2t_reset_player(struct h2_territory_player *entry)
{
	entry->contest = 0;
	entry->control = 0;
	entry->progress = 0;
}

/* the territory a point is in (the last one that has it), NONE none */
static long h2t_territory_at(real_point3d const *point)
{
	long found = NONE, t;

	for (t = 0; t < h2t.count; t++)
	{
		struct h2_territory const *territory = &h2t.territories[t];
		real dx, dy;

		if (!h2t_in_play(t))
			continue;
		dx = point->x - territory->center.x;
		dy = point->y - territory->center.y;
		if (dx * dx + dy * dy < territory->radius * territory->radius &&
			territory->above > point->z - territory->center.z &&
			territory->below > territory->center.z - point->z)
		{
			found = t;
		}
	}
	return found;
}

/* ---------- what everyone is told */

/* Halo 2's announcer line (sound\dialog\multiplayer\games\...), queued;
one the level has no sound for logged once */
static void h2t_announce(long line)
{
	static char const *const names[] =
	{
		"dialog\\multiplayer\\games\\names\\territories",
		"dialog\\multiplayer\\games\\territories\\territory_controlled",
		"dialog\\multiplayer\\games\\territories\\territory_lost",
		"dialog\\multiplayer\\games\\territories\\land_grab",
	};

	if (line < 0 || line >= (long)NUMBEROF(names))
		return;
	if (h2_sound_vessel(names[line]) == NONE)
	{
		if (!(h2t.silent_logged & (1UL << line)))
			platform_log("territories: no announcer sound %s (the level has none, or no sound is loaded)", names[line]);
		h2t.silent_logged |= 1UL << line;
		return;
	}
	game_engine_play_h2_announcement(names[line]);
}

static void h2t_tell(long player_index, wchar_t const *text)
{
	struct player_datum *player = player_try_and_get(player_index);

	if (player && player->local_player_index != NONE)
		hud_print_message(player->local_player_index, text);
}

static void h2t_side_name(long player_index, wchar_t *name, long count)
{
	struct player_datum *player = player_try_and_get(player_index);

	if (!player)
		usnprintf(name, count, L"?");
	else if (game_engine_has_teams())
		usnprintf(name, count, L"%s", player->team_index == 0 ? TW(L"Red team") : TW(L"Blue team"));
	else
		usnprintf(name, count, L"%s", player->name);
	name[count - 1] = 0;
}

static boolean h2t_side_holds_all(long player_index)
{
	long t, held = 0;

	for (t = 0; t < h2t.count; t++)
	{
		if (!h2t_in_play(t))
			continue;
		if (!h2t_same_side(h2t.holders[t], player_index))
			return FALSE;
		held++;
	}
	return held > 1;
}

/* a territory changed hands, on any machine (the host as it changes it, a
client as the host's state says so): the local players told, the announcer
(Halo 2's multiplayer globals' territories events: "territory controlled"
to everyone, "territory lost" to the side that lost it, "land grab" when a
side holds every one) */
static void h2t_holder_changed(long territory, long previous, long holder)
{
	struct data_iterator iterator;
	boolean lost_heard = FALSE;
	wchar_t text[96];
	wchar_t side[48];

	/* Halo 2's own lines (h2_hud.c: the multiplayer globals' territories
	events from the player's map, each to its audience with its announcer
	line): the side that held it "You lost #territory_name" (2 a free for
	all's effect player, 5 a team's effect team), then the taker's "You
	control #territory_name" / "#cause_player took #territory_name" /
	"#cause_team controls #territory_name" (1, 4) - or, holding every one,
	"#cause_player controls all territories!" (3, 6). The territory's name
	is not in the map's flags (no name on Halo 2's netgame flags): its
	number, "Territory N", stands in */
	if (h2_rules_level() && h2_hud_mp_event_count() > 0)
	{
		boolean teams = game_engine_has_teams();
		wchar_t name[32];

		usnprintf(name, NUMBEROF(name), L"Territory %d", (int)territory + 1);
		name[NUMBEROF(name) - 1] = 0;
		if (previous != NONE && !h2t_same_side(previous, holder))
			h2_hud_mp_event_named(7, teams ? 5 : 2, NONE, previous, name);
		if (holder != NONE)
			h2_hud_mp_event_named(7, h2t_side_holds_all(holder) ? (teams ? 6 : 3) : (teams ? 4 : 1), holder, NONE, name);
		return;
	}
	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
	{
		long player_index = iterator.datum_index;

		if (previous != NONE && h2t_same_side(previous, player_index) && !h2t_same_side(holder, player_index))
		{
			usnprintf(text, NUMBEROF(text), TW(L"Territory %d lost"), (int)territory + 1);
			text[NUMBEROF(text) - 1] = 0;
			h2t_tell(player_index, text);
			if (player_get(player_index)->local_player_index != NONE)
				lost_heard = TRUE;
		}
		if (holder != NONE)
		{
			if (h2t_same_side(holder, player_index))
			{
				if (game_engine_has_teams())
					usnprintf(text, NUMBEROF(text), TW(L"Your team controls territory %d"), (int)territory + 1);
				else
					usnprintf(text, NUMBEROF(text), TW(L"You control territory %d"), (int)territory + 1);
			}
			else
			{
				h2t_side_name(holder, side, NUMBEROF(side));
				usnprintf(text, NUMBEROF(text), TW(L"%s controls territory %d"), side, (int)territory + 1);
			}
			text[NUMBEROF(text) - 1] = 0;
			h2t_tell(player_index, text);
		}
	}
	if (lost_heard)
		h2t_announce(2);
	if (holder != NONE)
		h2t_announce(h2t_side_holds_all(holder) ? 3 : 1);
}

/* the host: a territory's new holder (NONE: neutral) */
static void h2t_set_holder(long territory, long holder, char const *why)
{
	long previous = h2t.holders[territory];
	struct player_datum *player;
	char name[16];
	long length = 0;

	if (previous == holder)
		return;
	h2t.holders[territory] = holder;
	name[0] = 0;
	if (holder != NONE && (player = player_try_and_get(holder)) != NULL)
	{
		for (length = 0; length < 12 && player->name[length]; length++)
			name[length] = player->name[length] >= 0x20 && player->name[length] < 0x7F ? (char)player->name[length] : '?';
		name[length] = 0;
	}
	platform_log("territories: territory %ld %s (%s) at tick %ld", territory,
		holder == NONE ? "neutral" : "taken", holder == NONE ? why : name, (long)game_time_get());
	h2t_holder_changed(territory, previous, holder);
	/* (the report's taken and lost) */
	h2_medals_territory_changed(previous, holder);
	/* (a Halo 3 level's results: the territory's taker captured it) */
	if (holder != NONE && h3_level_direct_loaded())
		h3_results_add(holder, _h3_results_territories_captures, 1);
}

/* the host: each living player's territory, and his time falling out of
one (territories_update_players) */
static void h2t_update_players(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute_index = h2t_absolute(iterator.datum_index);
		struct h2_territory_player *entry;
		real_point3d origin;
		long inside;

		if (absolute_index == NONE)
			continue;
		entry = &h2t.players[absolute_index];
		if (!h2t_living(player, &origin))
		{
			entry->previous = H2T_NONE;
			if (entry->territory != H2T_NONE)
			{
				entry->territory = H2T_NONE;
				h2t_reset_player(entry);
			}
			continue;
		}
		inside = h2t_territory_at(&origin);
		if (inside != NONE)
		{
			if (entry->territory != inside)
			{
				entry->territory = (byte)inside;
				/* (back in the one just left: its time kept) */
				if (entry->previous != inside)
					h2t_reset_player(entry);
				entry->previous = H2T_NONE;
			}
			continue;
		}
		if (entry->territory != H2T_NONE)
		{
			entry->previous = entry->territory;
			entry->territory = H2T_NONE;
		}
		if (entry->contest > 0)
		{
			entry->contest = MAX(entry->contest - H2T_DECAY, 0);
			entry->control = 0;
			entry->progress = (byte)(entry->contest * H2T_PROGRESS_FULL / h2t.contest_ticks);
		}
		else if (entry->control > 0)
		{
			entry->control = MAX(entry->control - H2T_DECAY, 0);
			entry->contest = 0;
			entry->progress = (byte)(entry->control * H2T_PROGRESS_FULL / h2t.control_ticks);
		}
	}
}

/* the host: who takes and undoes territories (territories_update_holders) */
static void h2t_update_holders(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	unsigned long changed = 0;
	long t;

	/* (a holder who quit: the territory neutral) */
	for (t = 0; t < h2t.count; t++)
	{
		struct player_datum *holder;

		if (h2t_in_play(t) && h2t.holders[t] != NONE &&
			(!(holder = player_try_and_get(h2t.holders[t])) || holder->quit_out_of_game))
		{
			h2t_set_holder(t, NONE, "its holder left");
		}
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute_index = h2t_absolute(iterator.datum_index);
		struct h2_territory_player *entry;
		real_point3d origin;
		long holder;

		if (absolute_index == NONE)
			continue;
		entry = &h2t.players[absolute_index];
		t = entry->territory;
		if (t == H2T_NONE || !h2t_in_play(t) || !h2t_living(player, &origin))
			continue;
		holder = h2t.holders[t];
		if (holder != NONE)
		{
			long holder_absolute = h2t_absolute(holder);

			if (holder == iterator.datum_index || h2t_same_side(holder, iterator.datum_index))
				continue;
			/* (the holder himself in it: no time) */
			if (holder_absolute != NONE && h2t.players[holder_absolute].territory == t)
			{
				h2t_reset_player(entry);
				continue;
			}
			entry->control = 0;
			entry->contest++;
			if (entry->contest < h2t.contest_ticks)
				entry->progress = (byte)(entry->contest * H2T_PROGRESS_FULL / h2t.contest_ticks);
			else
			{
				h2t_set_holder(t, NONE, "contested");
				changed |= 1UL << t;
			}
		}
		else
		{
			entry->contest = 0;
			entry->control++;
			if (entry->control < h2t.control_ticks)
				entry->progress = (byte)(entry->control * H2T_PROGRESS_FULL / h2t.control_ticks);
			else
			{
				h2t_set_holder(t, iterator.datum_index, NULL);
				changed |= 1UL << t;
			}
		}
	}
	/* (everyone in a territory that changed hands starts again) */
	if (changed)
	{
		long index;

		for (index = 0; index < H2T_PLAYERS; index++)
		{
			if (h2t.players[index].territory != H2T_NONE && (changed & (1UL << h2t.players[index].territory)))
				h2t_reset_player(&h2t.players[index]);
		}
	}
}

/* the host: a second for each territory held, each second
(territories_update_scores), and the game won */
static void h2t_update_scores(void)
{
	long score_to_win = game_engine_get_variant()->universal_variant.score_to_win * TICKS_PER_MINUTE;
	boolean teams = game_engine_has_teams();
	long t, index;

	if (game_time_get() % TICKS_PER_SECOND)
		return;
	for (t = 0; t < h2t.count; t++)
	{
		struct player_datum *holder;
		long absolute_index;

		if (!h2t_in_play(t) || h2t.holders[t] == NONE || !(holder = player_try_and_get(h2t.holders[t])) ||
			(absolute_index = h2t_absolute(h2t.holders[t])) == NONE)
		{
			continue;
		}
		h2t.player_score[absolute_index] = MIN(h2t.player_score[absolute_index] + TICKS_PER_SECOND, H2T_MAXIMUM_SCORE);
		if (h2t_team(holder) != NONE)
			h2t.team_score[h2t_team(holder)] = MIN(h2t.team_score[h2t_team(holder)] + TICKS_PER_SECOND, H2T_MAXIMUM_SCORE);
	}
	if (score_to_win <= 0)
		return;
	for (index = 0; index < H2T_PLAYERS; index++)
	{
		if ((teams ? h2t.team_score[index] : h2t.player_score[index]) >= score_to_win)
		{
			platform_log("territories: %s %ld has %ld s of %ld: the game is over", teams ? "team" : "player", index,
				(teams ? h2t.team_score[index] : h2t.player_score[index]) / TICKS_PER_SECOND, score_to_win / TICKS_PER_SECOND);
			game_engine_end_game();
			return;
		}
	}
}

static void h2t_log_progress(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	char text[512];
	int length = 0;
	long t;

	if (!getenv("HALO_TERRITORIES_LOG") || game_time_get() % TICKS_PER_SECOND)
		return;
	text[0] = 0;
	for (t = 0; t < h2t.count && length < (int)sizeof(text) - 64; t++)
	{
		/* (each territory's holder by team and name: the same on every
		machine, which a player's index is not) */
		if (h2t_in_play(t))
		{
			struct player_datum *holder = h2t.holders[t] != NONE ? player_try_and_get(h2t.holders[t]) : NULL;
			char name[16];
			long k;

			for (k = 0; holder && k < 12 && holder->name[k]; k++)
				name[k] = holder->name[k] > 0x20 && holder->name[k] < 0x7F ? (char)holder->name[k] : '_';
			name[holder ? k : 0] = 0;
			length += snprintf(text + length, sizeof(text) - length, "%s%ld:%d:%s", length ? " " : "", t,
				holder ? (int)holder->team_index : -1, holder ? name : "-");
		}
	}
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && length < (int)sizeof(text) - 64)
	{
		long absolute_index = h2t_absolute(iterator.datum_index);
		real_point3d origin;

		if (absolute_index == NONE || h2t.players[absolute_index].territory == H2T_NONE ||
			!h2t_in_play(h2t.players[absolute_index].territory))
		{
			continue;
		}
		if (!h2t_living(player, &origin))
			origin = h2t.territories[h2t.players[absolute_index].territory].center;
		length += snprintf(text + length, sizeof(text) - length, " | p%ld team %d in %d %d/63 (dz %.2f)", absolute_index,
			(int)player->team_index, (int)h2t.players[absolute_index].territory, (int)h2t.players[absolute_index].progress,
			origin.z - h2t.territories[h2t.players[absolute_index].territory].center.z);
	}
	platform_log("territories: %s tick %ld holders %s; red %ld s, blue %ld s", h2t_host() ? "host" : "client",
		(long)game_time_get(), text, h2t.team_score[0] / TICKS_PER_SECOND, h2t.team_score[1] / TICKS_PER_SECOND);
}

/* ---------- the engine */

static boolean h2t_initialize_for_new_map(void)
{
	struct game_variant const *variant = game_engine_get_variant();
	struct territories_variant settings;
	long t, in_play = 0, on_map = 0, index;

	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	h2t.count = PIN(settings.territory_count, 1, MAXIMUM_TERRITORIES);
	h2t.contest_ticks = PIN(settings.contest_seconds, 1, 600) * TICKS_PER_SECOND;
	h2t.control_ticks = PIN(settings.control_seconds, 1, 600) * TICKS_PER_SECOND;
	for (t = 0; t < MAXIMUM_TERRITORIES; t++)
	{
		h2t.holders[t] = NONE;
		on_map += h2t.territories[t].present;
		in_play += h2t_in_play(t);
	}
	for (index = 0; index < H2T_PLAYERS; index++)
	{
		csmemset(&h2t.players[index], 0, sizeof(h2t.players[index]));
		h2t.players[index].territory = H2T_NONE;
		h2t.players[index].previous = H2T_NONE;
	}
	csmemset(h2t.player_score, 0, sizeof(h2t.player_score));
	csmemset(h2t.team_score, 0, sizeof(h2t.team_score));
	h2t.none_logged = FALSE;
	h2t.silent_logged = 0;
	platform_log("territories: %s: %ld of the map's %ld territories in play, %ld s contest time, %ld s control time, "
		"%ld s to win, %s", h2t.map_name, in_play, on_map, h2t.contest_ticks / TICKS_PER_SECOND,
		h2t.control_ticks / TICKS_PER_SECOND, (long)variant->universal_variant.score_to_win * 60L,
		game_engine_has_teams() ? "teams" : "free for all");
	return TRUE;
}

static void h2t_nothing(void)
{
	return;
}

static void h2t_game_starting(void)
{
	h2t_announce(0);
}

static void h2t_player_added(long player_index)
{
	long absolute_index = h2t_absolute(player_index);
	struct player_datum *player = player_try_and_get(player_index);

	if (absolute_index == NONE)
		return;
	csmemset(&h2t.players[absolute_index], 0, sizeof(h2t.players[absolute_index]));
	h2t.players[absolute_index].territory = H2T_NONE;
	h2t.players[absolute_index].previous = H2T_NONE;
	/* (not the time of a player who quit from the slot; a team's stays) */
	h2t.player_score[absolute_index] = 0;
	if (player && !game_engine_has_teams() && h2t_team(player) != NONE)
		h2t.team_score[h2t_team(player)] = 0;
}

/* every machine: what the player is told of the territory he stands in */
static void h2t_player_update(long player_index)
{
	long absolute_index = h2t_absolute(player_index);
	struct h2_territory_player const *entry;
	long message = NONE;

	game_engine_state_message(player_index, NONE, NONE);
	if (absolute_index == NONE)
		return;
	entry = &h2t.players[absolute_index];
	if (entry->territory == H2T_NONE || !h2t_in_play(entry->territory) || !game_engine_can_score())
		return;
	if (h2t.holders[entry->territory] == NONE)
		message = _territories_message_taking;
	else if (h2t_same_side(h2t.holders[entry->territory], player_index))
		message = _territories_message_held;
	else
		message = _territories_message_contesting;
	game_engine_state_message(player_index, message, player_index);
}

static void h2t_update(void)
{
	long t;

	if (h2t_host() && game_engine_can_score())
	{
		h2t_update_players();
		h2t_update_holders();
		h2t_update_scores();
	}
	h2t_log_progress();
	for (t = 0; t < MAXIMUM_TERRITORIES; t++)
	{
		if (h2t_in_play(t))
			game_engine_set_goal_position((short)t, &h2t.territories[t].center, 0.0f, "default", NONE, NONE, NONE);
		else
			game_engine_clear_goal_position((short)t);
	}
	for (t = 0; t < h2t.count && !h2t_in_play(t); t++);
	if (t == h2t.count && !h2t.none_logged)
	{
		platform_log("territories: no territory of this map is in play");
		h2t.none_logged = TRUE;
	}
}

static long h2t_get_score(long player_index, enum get_score_type score_type)
{
	struct player_datum *player = player_try_and_get(player_index);
	long absolute_index = h2t_absolute(player_index);

	if (!player || absolute_index == NONE)
		return 0;
	if (score_type == _get_score_team && game_engine_has_teams())
		return h2t_team(player) != NONE ? h2t.team_score[h2t_team(player)] : 0;
	return h2t.player_score[absolute_index];
}

static wchar_t *h2t_format_player_score(long player_index, wchar_t *buffer)
{
	long absolute_index = h2t_absolute(player_index);

	ticks_to_unicode_time_string(absolute_index != NONE ? h2t.player_score[absolute_index] : 0, 256, buffer);
	return buffer;
}

static wchar_t *h2t_format_team_score(long team_index, wchar_t *buffer)
{
	ticks_to_unicode_time_string(team_index >= 0 && team_index < H2T_PLAYERS ? h2t.team_score[team_index] : 0, 256, buffer);
	return buffer;
}

static boolean h2t_format_message(long player_index, long message, long message_data, wchar_t *buffer, long buffer_size)
{
	long absolute_index = h2t_absolute(player_index);
	struct h2_territory_player const *entry;
	long percent;

	(void)message_data;
	if (message < _territories_message_taking || message > _territories_message_held || absolute_index == NONE)
		return FALSE;
	entry = &h2t.players[absolute_index];
	if (entry->territory == H2T_NONE)
		return FALSE;
	percent = PIN((long)entry->progress, 0, H2T_PROGRESS_FULL) * 100 / H2T_PROGRESS_FULL;
	switch (message)
	{
	case _territories_message_taking:
		usnprintf(buffer, buffer_size, TW(L"Taking territory %d: %d%%"), (int)entry->territory + 1, (int)percent);
		break;
	case _territories_message_contesting:
		usnprintf(buffer, buffer_size, TW(L"Contesting territory %d: %d%%"), (int)entry->territory + 1, (int)percent);
		break;
	default:
		usnprintf(buffer, buffer_size, game_engine_has_teams() ? TW(L"Your team controls territory %d") :
			TW(L"You control territory %d"), (int)entry->territory + 1);
		break;
	}
	buffer[buffer_size - 1] = 0;
	return TRUE;
}

static boolean h2t_player_can_see_goal(long player_index, long goal_index)
{
	(void)player_index;
	return h2t_in_play(goal_index);
}

struct game_engine *territories_engine_get(
	void)
{
	h2t.engine = king_engine;
	h2t.engine.name = "territories";
	h2t.engine.initialize_for_new_map = h2t_initialize_for_new_map;
	h2t.engine.player_added = h2t_player_added;
	h2t.engine.game_starting = h2t_game_starting;
	h2t.engine.pregame_post_rasterize = h2t_nothing;
	h2t.engine.post_rasterize_objects = h2t_nothing;
	h2t.engine.player_update_each_tick = h2t_player_update;
	h2t.engine.update = h2t_update;
	h2t.engine.get_player_score = h2t_get_score;
	h2t.engine.format_player_score = h2t_format_player_score;
	h2t.engine.format_team_name = h2t_format_team_score;
	h2t.engine.format_message = h2t_format_message;
	h2t.engine.player_can_see_goal = h2t_player_can_see_goal;
	return &h2t.engine;
}

/* ---------- game_engine.c's, h2_hud.c's, the bots' and the spawns' */

boolean territories_goal_color(
	long player_index,
	long goal_index,
	unsigned long *rgb)
{
	long holder;
	struct player_datum *player;

	if (!territories_active() || !h2t_in_play(goal_index))
		return FALSE;
	/* (a neutral one: Halo 2's "territories" waypoint's grey) */
	if ((holder = h2t.holders[goal_index]) == NONE || !(player = player_try_and_get(holder)))
	{
		*rgb = 0xC0C0C0UL;
		return TRUE;
	}
	/* (Halo 2's waypoints' red and blue: default_red's, default's) */
	if (game_engine_has_teams())
		*rgb = player->team_index == 0 ? 0xFF552BUL : 0x2896FFUL;
	else
		*rgb = holder == player_index ? 0x2896FFUL : 0xFF552BUL;
	return TRUE;
}

/* (h2_hud.c: the HUD's Territories bars and the capture meter) the
territories in play, each one's holder (NONE: neutral), the contender of a
neutral one (the player furthest into taking it; NONE none) and its bar's
fraction - a held one's 1 less the furthest contest of it (1 - progress /
63), a neutral one's the furthest take of it (progress / 63), 0 untouched -
and the player's own progress in the territory he stands in (his charge, 0
none; Halo 2 draws it where the bomb's arming meter goes): the count (0:
not a Territories game) */
long h2_territories_hud(
	long player_index,
	long *holders,
	long *contenders,
	real *fractions,
	long maximum,
	real *charge)
{
	long t, n = 0, index, absolute = h2t_absolute(player_index);

	*charge = 0.0f;
	if (!territories_active() || h2t.count <= 0)
		return 0;
	for (t = 0; t < h2t.count && n < maximum; t++)
	{
		long holder, best = NONE, progress = 0;

		if (!h2t_in_play(t))
			continue;
		holder = h2t.holders[t];
		for (index = 0; index < H2T_PLAYERS; index++)
		{
			struct h2_territory_player const *entry = &h2t.players[index];

			if (entry->territory != t || entry->progress <= 0)
				continue;
			/* (Halo 2: a held territory's is the highest progress in it, ties
			the later; a neutral one's the first highest) */
			if (holder != NONE ? entry->progress >= progress : entry->progress > progress)
				progress = entry->progress, best = index;
		}
		holders[n] = holder;
		contenders[n] = NONE;
		if (holder == NONE && best != NONE)
		{
			struct data_iterator iterator;

			data_iterator_new(&iterator, player_data);
			while (data_iterator_next(&iterator) != NULL)
			{
				if (h2t_absolute(iterator.datum_index) == best)
					contenders[n] = iterator.datum_index;
			}
		}
		fractions[n] = holder != NONE ? 1.0f - (real)progress / (real)H2T_PROGRESS_FULL : (real)progress / (real)H2T_PROGRESS_FULL;
		n++;
	}
	if (absolute != NONE && h2t.players[absolute].territory != H2T_NONE && h2t.players[absolute].progress > 0)
		*charge = (real)h2t.players[absolute].progress / (real)H2T_PROGRESS_FULL;
	return n;
}

long territories_bot_goals(
	long player_index,
	real_point3d *positions,
	long maximum)
{
	long count = 0, t;

	if (!territories_active())
		return 0;
	/* the territories its side does not hold */
	for (t = 0; t < h2t.count && count < maximum; t++)
	{
		if (h2t_in_play(t) && !h2t_same_side(h2t.holders[t], player_index))
		{
			positions[count] = h2t.territories[t].center;
			positions[count++].z += 0.63f;
		}
	}
	if (count)
		return count;
	/* (every one held: those an enemy stands in) */
	for (t = 0; t < h2t.count && count < maximum; t++)
	{
		struct data_iterator iterator;

		if (!h2t_in_play(t))
			continue;
		data_iterator_new(&iterator, player_data);
		while (data_iterator_next(&iterator))
		{
			long absolute_index = h2t_absolute(iterator.datum_index);

			if (absolute_index != NONE && h2t.players[absolute_index].territory == t &&
				!h2t_same_side(iterator.datum_index, player_index))
			{
				positions[count] = h2t.territories[t].center;
				positions[count++].z += 0.63f;
				break;
			}
		}
	}
	return count;
}

long h2_territories_held(
	long player_index,
	real_point3d *centers,
	long maximum)
{
	long count = 0, t;

	if (!territories_active())
		return 0;
	for (t = 0; t < h2t.count && count < maximum; t++)
	{
		if (h2t_in_play(t) && h2t_same_side(h2t.holders[t], player_index))
			centers[count++] = h2t.territories[t].center;
	}
	return count;
}

long h2_territories_player_in(
	long player_index)
{
	long absolute_index = h2t_absolute(player_index);
	long territory;

	if (!territories_active() || absolute_index == NONE)
		return NONE;
	territory = h2t.players[absolute_index].territory;
	return territory != H2T_NONE && territory < h2t.count && h2t_in_play(territory) ? territory : NONE;
}

boolean h2_territories_side_holds(
	long territory,
	long player_index)
{
	if (!territories_active() || !VALID_INDEX(territory, h2t.count) || !h2t_in_play(territory))
		return FALSE;
	return h2t_same_side(h2t.holders[territory], player_index);
}

/* ---------- the distributed netcode */

long territories_network_state_size(
	void)
{
	return sizeof(struct territories_network_state);
}

long territories_write_network_state(
	byte *buffer,
	long size)
{
	struct territories_network_state state;
	long t, index;

	if (size < (long)sizeof(state))
		return 0;
	csmemset(&state, 0, sizeof(state));
	state.version = H2T_NETWORK_STATE_VERSION;
	state.count = (byte)h2t.count;
	for (t = 0; t < MAXIMUM_TERRITORIES; t++)
		state.holders[t] = h2t_in_play(t) && h2t.holders[t] != NONE ? distributed_player_to_byte(h2t.holders[t]) : H2T_NONE;
	for (index = 0; index < H2T_PLAYERS; index++)
	{
		state.territory[index] = h2t.players[index].territory;
		state.progress[index] = h2t.players[index].progress;
	}
	csmemcpy(state.player_score, h2t.player_score, sizeof(state.player_score));
	csmemcpy(state.team_score, h2t.team_score, sizeof(state.team_score));
	csmemcpy(buffer, &state, sizeof(state));
	return sizeof(state);
}

/* a client: a state refused, logged once a game for each reason */
static boolean h2t_refuse(long reason, char const *why)
{
	static unsigned long logged;

	if (game_time_get() < 2)
		logged = 0;
	if (!(logged & (1UL << reason)))
		platform_log("territories: the host's state refused: %s", why);
	logged |= 1UL << reason;
	return FALSE;
}

/* a client: the host's, checked first (a value out of its range refuses the
whole state) */
boolean territories_read_network_state(
	byte const *buffer,
	long size,
	boolean first)
{
	struct territories_network_state state;
	long holders[MAXIMUM_TERRITORIES];
	long t, index;

	if (size != (long)sizeof(state))
		return h2t_refuse(0, "its size");
	csmemcpy(&state, buffer, sizeof(state));
	if (state.version != H2T_NETWORK_STATE_VERSION || state.count != h2t.count || state.pad[0] || state.pad[1])
		return h2t_refuse(1, "its version or territory count");
	for (t = 0; t < MAXIMUM_TERRITORIES; t++)
	{
		if (state.holders[t] != H2T_NONE && (!h2t_in_play(t) || state.holders[t] >= H2T_PLAYERS))
			return h2t_refuse(2, "a holder");
	}
	for (index = 0; index < H2T_PLAYERS; index++)
	{
		if ((state.territory[index] != H2T_NONE && !h2t_in_play(state.territory[index])) ||
			state.progress[index] > H2T_PROGRESS_FULL ||
			state.player_score[index] < 0 || state.player_score[index] > H2T_MAXIMUM_SCORE ||
			state.team_score[index] < 0 || state.team_score[index] > H2T_MAXIMUM_SCORE)
		{
			return h2t_refuse(3, "a player's territory, progress or score");
		}
	}
	/* (a holder the client has not yet: none until it has) */
	for (t = 0; t < MAXIMUM_TERRITORIES; t++)
		holders[t] = state.holders[t] != H2T_NONE ? distributed_player_from_byte(state.holders[t]) : NONE;
	for (t = 0; t < MAXIMUM_TERRITORIES; t++)
	{
		long previous = h2t.holders[t];

		h2t.holders[t] = holders[t];
		if (previous != holders[t])
		{
			platform_log("territories: the host says territory %ld is %s (player %d)", t, holders[t] == NONE ? "neutral" : "held",
				(int)state.holders[t]);
			if (!first)
				h2t_holder_changed(t, previous, holders[t]);
		}
	}
	for (index = 0; index < H2T_PLAYERS; index++)
	{
		h2t.players[index].territory = state.territory[index];
		h2t.players[index].progress = state.progress[index];
	}
	csmemcpy(h2t.player_score, state.player_score, sizeof(h2t.player_score));
	csmemcpy(h2t.team_score, state.team_score, sizeof(h2t.team_score));
	return TRUE;
}

#ifdef HALO_BIG_ENDIAN
/* the state between this machine's byte order and the wire's (its scores:
the rest are bytes) */
void distributed_wire_swap(void *data, long count, long size);

void territories_network_state_byte_swap(
	byte *buffer,
	long size)
{
	if (size != (long)sizeof(struct territories_network_state))
		return;
	distributed_wire_swap(buffer + offsetof(struct territories_network_state, player_score), 2 * H2T_PLAYERS, sizeof(long));
}
#endif
