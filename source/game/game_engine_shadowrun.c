/*
GAME_ENGINE_SHADOWRUN.C

port: the Shadowrun prototype's game type (port/common/modes/shadowrun/game/shadowrun_mode.c),
in Shadowrun mode only: game_engine_variant_cleanup gives no other variant
its index. Two teams (RNA red, Lineage blue) play rounds: a buy phase at
each round's start, then the round, which a team wins by leaving the other
none alive (with no lives left), or blue wins by holding out to its time;
then a pause, and the next round, in which the living start again at a
starting location, whole. The first team to the rounds to win, or the last
round, ends the game.

Its rules are the map's: the globals tag's Shadowrun block (in Halo's
padding, 0xEC) holds its rounds, times, lives and money. Read from its own
executable in Ghidra and written fresh here; the same callbacks as its own
engine, on our own state.

Not yet: the buy menu (its phase runs, the menu is not drawn), the money's
use, the round's objective (blue carrying the artifact to its flag), the
catch-up lives for a losing team, the extra lives, its messages
(format_message, 0x96BE0: CTF's strings), its HUD (0x95C60), and the
network game's state for clients (the host decides everything). Its own
engine prints nothing at a round's end or start, and neither does this.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "game/game_engine.h"
#include "game/game_engine_playlist.h"
#include "game/game_globals.h"
#include "game/game.h"
#include "game/players.h"
#include "physics/collisions.h"
#include "game/players_runtime.h"
#include "items/items.h"
#include "items/weapons.h"
#include "units/units.h"
#include "tag_files/tag_files.h"
#include "text/text_group.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "text/unicode.h"
#include "halo_port_limits.h"
#include "shadowrun_mode.h"
#include "shadowrun_buy_menu.h"
#include "shadowrun_abilities.h"
#include "shadowrun_network.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	NUMBER_OF_SHADOWRUN_TEAMS = 2,
	/* where the globals tag keeps its Shadowrun block (Halo's unused0) */
	SHADOWRUN_GLOBALS_SETTINGS_OFFSET = 0xEC,
	/* its artifacts: one at each of red's CTF flags (five at most), brought
	to blue's (its 0x2A2340, 0x2A2354, 0x2A2368) */
	MAXIMUM_SHADOWRUN_ARTIFACTS = 5,
	/* the artifact's team (its 0x95770 sets the object's 0x68 to it):
	blue defends it */
	SHADOWRUN_ARTIFACT_TEAM = 1,
	/* the weapon's runtime flag CTF's flag has when taken (0x1EC, 0x40) */
	_shadowrun_artifact_taken_bit = 6,
	SHADOWRUN_ARTIFACT_FAILURE_SOUND_INTERVAL = 4 * TICKS_PER_SECOND,
	SHADOWRUN_ARTIFACT_WARNING_INTERVAL = 600,
};

/* the multiplayer sounds its engine plays (CTF's: Halo's globals' list) */
enum
{
	_shadowrun_sound_blue_team_has_the_flag = 0x8,
	_shadowrun_sound_blue_team_flag_returned = 0x9,
	_shadowrun_sound_blue_team_score = 0xA,
	_shadowrun_sound_red_team_has_the_flag = 0xB,
	_shadowrun_sound_red_team_flag_returned = 0xC,
	_shadowrun_sound_red_team_score = 0xD,
	_shadowrun_sound_flag_failure = 0x1C,
	_shadowrun_sound_red_team_ctf = 0x26,
};

/* its messages (CTF's numbers: its format_message 0x96BE0 is CTF's on its
rounds won) */
enum
{
	_shadowrun_message_you_scored = 0x1F,
	_shadowrun_message_enemy_scored,
	_shadowrun_message_good_guys_scored,
	_shadowrun_message_you_returned = 0x23,
	_shadowrun_message_enemy_has_it,
	_shadowrun_message_enemy_returned = 0x26,
	_shadowrun_message_good_guys_have_it,
	_shadowrun_message_good_guys_returned,
	_shadowrun_message_yours_was_returned,
	_shadowrun_message_enemys_was_returned,
	_shadowrun_message_time_expired,
	_shadowrun_message_you_are_on_attack,
	_shadowrun_message_you_are_on_defense,
};

/* ---------- structures */

/* the globals tag's Shadowrun block's element, as far as it is read here
(its own engine copies these at a new map) */
struct shadowrun_settings
{
	long round_count;           /* 0x00 the game's last round */
	long round_seconds;         /* 0x04 blue wins a round it holds out to this */
	boolean no_elimination;     /* 0x08 a round is not won by leaving none alive */
	byte pad09[3];
	long lives_blue;            /* 0x0C each blue player's lives a round */
	long lives_red;             /* 0x10 each red player's */
	long buy_seconds;           /* 0x14 the buy phase */
	long between_rounds_seconds;/* 0x18 the pause after a round */
	long buy_menu_seconds;      /* 0x1C into a round, the buy menus close */
	long money_round_won;       /* 0x20 */
	long money_round_lost;      /* 0x24 */
	long money_kill;            /* 0x28 a kill of a player's first life */
	long money_kill_again;      /* 0x2C of a later one */
	long money_team_kill;       /* 0x30 */
	long money_artifact_scored; /* 0x34 the carrier's, the artifact brought in */
	long money_artifact_grabbed;/* 0x38 its first grab of a round */
	long money_artifact_returned;/* 0x3C a defender's return */
	real team_lives_per_player; /* 0x40 a team ahead in rounds: its lives, times its players (0.5) */
	real team_lives_per_round;  /* 0x44 and times the rounds it leads by (0.5) */
	real extra_lives_per_death; /* 0x48 a player's lives past its own, its deaths past its kills (0) */
	real last_survivor_radius;  /* 0x4C the last defender this near the artifact */
	long money_last_survivor;   /* 0x50 is paid this */
	long last_survivor_seconds; /* 0x54 each this long */
	long money_callback98;      /* 0x58 an enemy's creature killed (its engine's 0x98: 0x96A00; 2005 0xA1AF0) */
	long money_callback9C;      /* 0x5C an assist (0x9C: 0x96A50; 2005 0xA1B30) */
	long money_magic_kill;      /* 0x60 a kill its magic made (the caster's) */
	long money_magic_kill_again;/* 0x64 */
	long team_money_kill;       /* 0x68 the killer's team's, a kill */
	long team_money_artifact_scored; /* 0x6C */
	long team_money_magic_kill; /* 0x70 */
	long team_money_kill_again; /* 0x74 */
	long team_money_magic_kill_again; /* 0x78 */
	long team_money_artifact_grabbed; /* 0x7C */
	long team_money_team_kill;  /* 0x80 */
	long team_money_callback98; /* 0x84 the creature killer's team's */
	long team_money_artifact_returned; /* 0x88 */
	long team_money_held_out;   /* 0x8C blue's, a round held to its time */
	long controller_preset;     /* 0x90 its controller preset (15) */
	long starting_money;        /* 0x94 a player's money as they join */
	long rounds_to_win;         /* 0x98 */
	struct tag_reference unknown9C; /* 0x9C */
	long artifact_return_seconds; /* 0xAC an artifact left lying goes home (0: never) */
	boolean artifact_touch_return; /* 0xB0 a defender's touch sends it home */
};

/* the 2005 build's element is longer (its maps' globals: 0x93C at least):
its engine's init (0xA08E0) reads the above and these two (its Slayer,
0x900..0x92C, which this engine doesn't play) */
enum
{
	SHADOWRUN_2005_SETTINGS_MONEY_SHARE = 0x934,  /* real: of a player's money, to its unit's master (0xA0550) */
	SHADOWRUN_2005_SETTINGS_OVERTIME = 0x938,     /* long: seconds a round runs past its time with the artifact out */
	SHADOWRUN_2005_SETTINGS_PLAY_ON = 0xEC,       /* byte: out of lives, one still spawns, out of it (0xA2270, its player's 0x90) */
	SHADOWRUN_2005_SETTINGS_SIZE = 0x93C,
};

typedef char verify_shadowrun_settings_rounds_to_win[
	offsetof(struct shadowrun_settings, rounds_to_win) == 0x98 ? 1 : -1];
typedef char verify_shadowrun_settings_artifact_touch_return[
	offsetof(struct shadowrun_settings, artifact_touch_return) == 0xB0 ? 1 : -1];

/* a player's round, as its own engine keeps it (sixteen of them there) */
struct shadowrun_player
{
	long death_round;
	long deaths;
	long kills;
	long magic_kills;           /* its player's 0xA8: its creatures' kills */
	long money;                 /* its player's 0x178 */
	long income;                /* 0x1B8: paid each new round */
	long grab_round;            /* its 0x2A2474: the round of its last paid grab */
	boolean last_survivor;      /* 0x2A246C: the last defender near the artifact */
	long last_survivor_time;    /* 0x2A2470: when it was last paid for it */
	boolean resurrected;        /* its player's 0x1AC: to spawn where it lay */
	real_point3d resurrect_position; /* 0x1A0 */
	boolean zombie;             /* its player's 0x3F (Halo's pad byte there):
		playing on past its lives this round, with the settings' 0x08 on
		(its HUD's "Z O M B I E") */
	long quit_logged_round;     /* (the round its quit was logged in, + 1) */
	long extra_lives;           /* its engine's 0x2B8E74 (2005): this round's lives past its
		own, (its deaths - its kills) times the settings' 0x48, at a new round */
	/* port: the shop in Slayer (game_engine_shadowrun_slayer_shop): its
	deaths since its last kill, and whether they have paid */
	long deaths_without_kill;
	boolean deaths_paid;
};

/* ---------- prototypes */

long find_best_starting_location_index(long player_index);
boolean network_game_distributed_client(void);

/* ---------- globals */

static struct
{
	struct shadowrun_settings settings;
	long round;
	long team_rounds[NUMBER_OF_SHADOWRUN_TEAMS];
	/* each team's lives past its players' own (its own engine gives the
	losing team some each round: not yet) */
	long team_lives[NUMBER_OF_SHADOWRUN_TEAMS];
	boolean buy_phase;
	boolean between_rounds;
	boolean buy_menus_closed;
	boolean game_over;
	long phase_start_time;
	long round_start_time;
	struct shadowrun_player players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
	/* the artifacts (its 0x2A2340 homes, 0x2A2354 objects, 0x2A2368 the
	places they are brought to) */
	struct scenario_netgame_flag *artifact_homes[MAXIMUM_SHADOWRUN_ARTIFACTS];
	long artifacts[MAXIMUM_SHADOWRUN_ARTIFACTS];
	struct scenario_netgame_flag *capture_points[MAXIMUM_SHADOWRUN_ARTIFACTS];
	boolean artifact_taken;     /* 0x2A2434: its timeout waits (sudden death) */
	/* the 2005 build's (its 0x2B8DA2, 0x2B8DC4, 0x2B8DC8): a round whose
	time runs out with the artifact out runs on this long, then is blue's
	(the 2004 build's waits for the artifact) */
	boolean build_2005;
	boolean overtime;
	long overtime_start_time;
	long overtime_ticks;
	real money_share;
	boolean play_on;
	boolean artifact_warning;   /* 0x2A2388: red has it, a sound each 600 ticks */
	long artifact_warning_ticks;/* 0x2A238C */
	boolean capturing;          /* 0x2A243C: a carrier reached a capture point */
	long capture_point;         /* 0x2A2440 */
	long capture_ticks;         /* 0x2A2438: counted down there to the round */
	long next_failure_sound_time; /* 0x2A2390 */
	/* (a network client: its menus closed for the round, as its host's) */
	boolean client_menus_closed;
} shadowrun_globals;

/* the rules its own maps play by, where a map has no block */
static struct shadowrun_settings const shadowrun_default_settings =
{
	.round_count = 13, .round_seconds = 300, .lives_blue = 1, .lives_red = 1, .buy_seconds = 8,
	.between_rounds_seconds = 5, .buy_menu_seconds = 30, .money_round_won = 1000, .money_round_lost = 1000,
	.money_kill = 500, .money_kill_again = 250, .money_team_kill = -1000, .last_survivor_radius = 3.5f,
	.money_last_survivor = 100, .last_survivor_seconds = 4, .controller_preset = 15, .rounds_to_win = 7,
	.artifact_return_seconds = 60,
};

/* ---------- private code */

static struct shadowrun_player *shadowrun_player_get(
	long player_index)
{
	long absolute_index = player_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	return VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS) ?
		&shadowrun_globals.players[absolute_index] : NULL;
}

static long shadowrun_team(
	long team_index)
{
	return VALID_INDEX(team_index, NUMBER_OF_SHADOWRUN_TEAMS) ? team_index : 0;
}

static void shadowrun_read_settings(
	void)
{
	struct tag_block const *block = global_game_globals ?
		(struct tag_block const *)((byte const *)global_game_globals + SHADOWRUN_GLOBALS_SETTINGS_OFFSET) : NULL;

	shadowrun_globals.settings = shadowrun_default_settings;
	/* (the game type's rules: Assault, the 2005 build's, or ShadowRun, the
	2004 build's; on any map: game_engine_shadowrun_assault) */
	shadowrun_globals.build_2005 = game_engine_shadowrun_assault();
	shadowrun_globals.overtime = FALSE;
	shadowrun_globals.overtime_ticks = 0;
	shadowrun_globals.money_share = 0.0f;
	shadowrun_globals.play_on = FALSE;
	shadowrun_mode_log("game type: %s (the %s build's rules)", game_engine_shadowrun_reversed() ? "Shadowrun, the reversed game," : shadowrun_globals.build_2005 ? "Assault" : "ShadowRun",
		shadowrun_globals.build_2005 ? "2005" : "2004");
	if (block && block->count > 0 && block->address)
	{
		shadowrun_globals.settings = *TAG_BLOCK_GET_ELEMENT(block, 0, struct shadowrun_settings);
		/* (the 2005 build's maps: its longer element) */
		if (shadowrun_globals.build_2005 && shadowrun_mode_open_map_2005())
		{
			byte const *element = (byte const *)TAG_BLOCK_GET_ELEMENT(block, 0, struct shadowrun_settings);

			shadowrun_globals.overtime_ticks =
				*(long const *)(element + SHADOWRUN_2005_SETTINGS_OVERTIME) * TICKS_PER_SECOND;
			shadowrun_globals.money_share = *(real const *)(element + SHADOWRUN_2005_SETTINGS_MONEY_SHARE);
			shadowrun_globals.play_on = *(element + SHADOWRUN_2005_SETTINGS_PLAY_ON) != 0;
			shadowrun_mode_log("2005 rules: overtime %ld s with the artifact out, money share %.2f%s",
				shadowrun_globals.overtime_ticks / TICKS_PER_SECOND, shadowrun_globals.money_share,
				shadowrun_globals.play_on ? ", out of lives play on" : "");
		}
		shadowrun_mode_log("rules from the globals: %ld rounds (%ld to win), %ld s each, buy %ld s, between %ld s, "
			"lives red %ld blue %ld%s", shadowrun_globals.settings.round_count, shadowrun_globals.settings.rounds_to_win,
			shadowrun_globals.settings.round_seconds, shadowrun_globals.settings.buy_seconds,
			shadowrun_globals.settings.between_rounds_seconds, shadowrun_globals.settings.lives_red,
			shadowrun_globals.settings.lives_blue, shadowrun_globals.settings.no_elimination ? ", no elimination" : "");
	}
	else
	{
		shadowrun_mode_log("the globals have no Shadowrun rules: its own maps' are played");
	}
	shadowrun_mode_log("money: start %ld, round won %ld lost %ld, kill %ld (again %ld, team kill %ld), "
		"team's share %ld (again %ld, team kill %ld)", shadowrun_globals.settings.starting_money,
		shadowrun_globals.settings.money_round_won, shadowrun_globals.settings.money_round_lost,
		shadowrun_globals.settings.money_kill, shadowrun_globals.settings.money_kill_again,
		shadowrun_globals.settings.money_team_kill, shadowrun_globals.settings.team_money_kill,
		shadowrun_globals.settings.team_money_kill_again, shadowrun_globals.settings.team_money_team_kill);
	shadowrun_mode_log("artifact money: scored %ld (team %ld), grabbed %ld (team %ld), returned %ld (team %ld), "
		"last defender %ld each %ld s within %.2f, held to time team %ld; home after %ld s%s",
		shadowrun_globals.settings.money_artifact_scored, shadowrun_globals.settings.team_money_artifact_scored,
		shadowrun_globals.settings.money_artifact_grabbed, shadowrun_globals.settings.team_money_artifact_grabbed,
		shadowrun_globals.settings.money_artifact_returned, shadowrun_globals.settings.team_money_artifact_returned,
		shadowrun_globals.settings.money_last_survivor, shadowrun_globals.settings.last_survivor_seconds,
		shadowrun_globals.settings.last_survivor_radius, shadowrun_globals.settings.team_money_held_out,
		shadowrun_globals.settings.artifact_return_seconds,
		shadowrun_globals.settings.artifact_touch_return ? ", a defender's touch returns it" : "");
	/* (a test's switch: a solo test's round runs, as no one is on blue) */
	if (getenv("HALO_SHADOWRUN_TEST_NO_ELIMINATION"))
	{
		shadowrun_globals.settings.no_elimination = TRUE;
		shadowrun_mode_log("test: no elimination (HALO_SHADOWRUN_TEST_NO_ELIMINATION)");
	}
	if (getenv("HALO_SHADOWRUN_TEST_MONEY"))
	{
		shadowrun_globals.settings.starting_money = atol(getenv("HALO_SHADOWRUN_TEST_MONEY"));
		shadowrun_mode_log("test: starting money %ld (HALO_SHADOWRUN_TEST_MONEY)", shadowrun_globals.settings.starting_money);
	}
	/* (none of them below one) */
	shadowrun_globals.settings.round_count = MAX(shadowrun_globals.settings.round_count, 1);
	shadowrun_globals.settings.rounds_to_win = MAX(shadowrun_globals.settings.rounds_to_win, 1);
	shadowrun_globals.settings.buy_seconds = MAX(shadowrun_globals.settings.buy_seconds, 0);
	shadowrun_globals.settings.between_rounds_seconds = MAX(shadowrun_globals.settings.between_rounds_seconds, 0);
}

static void shadowrun_add_money(
	long player_index,
	long amount)
{
	struct shadowrun_player *player = shadowrun_player_get(player_index);

	/* (a network client has its money from its host) */
	if (!player || network_game_distributed_client())
		return;
	/* (the 2005 build's Assault, its 0xA0550: a player whose unit is
	another's creature (its unit's 0x5DC) gives that one the settings'
	share of what it earns, 0x934; 0 on its maps) */
	if (shadowrun_globals.build_2005 && shadowrun_globals.money_share > 0.0f && amount > 0 &&
		player_get(player_index)->unit_index != NONE)
	{
		long master = shadowrun_abilities_creature_caster(player_get(player_index)->unit_index);

		if (master != NONE && master != player_index && shadowrun_player_get(master))
		{
			long share = (long)((real)amount * PIN(shadowrun_globals.money_share, 0.0f, 1.0f));

			amount -= share;
			shadowrun_add_money(master, share);
		}
	}
	player->money = MAX(player->money + amount, 0);
}

/* every player of a team given money (its 0x95520) */
static void shadowrun_add_team_money(
	long team_index,
	long amount)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		/* (a player who quit is left out, as at a round's end) */
		if (player->team_index == team_index && !player->quit_out_of_game)
			shadowrun_add_money(iterator.datum_index, amount);
	}
}

/* the netgame flag's own two values past Halo's (its weapon group's place):
how long a carrier stays at a capture point (0x24, seconds) and how near
(0x28, against the squared distance) */
static real shadowrun_capture_point_seconds(
	struct scenario_netgame_flag const *flag)
{
	return *(real const *)((byte const *)flag + 0x24);
}

static real shadowrun_capture_point_radius(
	struct scenario_netgame_flag const *flag)
{
	return *(real const *)((byte const *)flag + 0x28);
}

/* the artifact sent home (its 0x972C0): not taken, no capture going */
static void shadowrun_artifact_reset(
	long weapon_index)
{
	long artifact;

	shadowrun_globals.artifact_taken = FALSE;
	shadowrun_globals.artifact_warning = FALSE;
	shadowrun_globals.artifact_warning_ticks = 0;
	for (artifact = 0; artifact < MAXIMUM_SHADOWRUN_ARTIFACTS; artifact++)
	{
		if (shadowrun_globals.artifacts[artifact] == weapon_index && shadowrun_globals.artifact_homes[artifact])
		{
			struct weapon_datum *weapon = weapon_get(weapon_index);

			game_engine_flag_reset(weapon_index, &shadowrun_globals.artifact_homes[artifact]->position);
			SET_FLAG(weapon->weapon.flags, _shadowrun_artifact_taken_bit, FALSE);
		}
	}
	shadowrun_globals.capturing = FALSE;
	shadowrun_globals.capture_ticks = 0;
}

/* the first capture point a position is within the radius of, NONE for none
(its 0x96490 and 0x96400; none between rounds) */
static long shadowrun_capture_point_near(
	real_point3d const *position,
	real radius)
{
	long point;

	if (shadowrun_globals.between_rounds)
		return NONE;
	for (point = 0; point < MAXIMUM_SHADOWRUN_ARTIFACTS; point++)
	{
		struct scenario_netgame_flag const *flag = shadowrun_globals.capture_points[point];

		if (flag && distance_squared3d(&flag->position, position) < radius * radius)
			return point;
	}
	return NONE;
}

/* port: whether the carrier is on the capture point's side of the walls:
both builds test only 1 world unit from it (0x96490), which on RNA Yard
R6, whose point sits by a wall, scores from outside the building (Punny88).
A clear line through the structure from the point, a little up, to the
carrier's middle: FASA's zone is a place in the room. Logged once when it
refuses */
static boolean shadowrun_capture_point_reaches(
	struct scenario_netgame_flag const *flag,
	struct unit_datum const *unit)
{
	static long logged_time = NONE;
	struct collision_result collision;
	real_point3d origin = flag->position;
	real_point3d target = unit->object.bounding_sphere_center;
	real_vector3d vector;

	origin.z += 0.3f;
	vector.i = target.x - origin.x;
	vector.j = target.y - origin.y;
	vector.k = target.z - origin.z;
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_back_facing_surfaces_bit), &origin, &vector, NONE, &collision))
	{
		return TRUE;
	}
	if (logged_time == NONE || game_time_get() > logged_time + 5 * TICKS_PER_SECOND)
	{
		shadowrun_mode_log("artifact: carrier at (%.2f %.2f %.2f) is within reach of the capture point but behind a wall: "
			"not captured", target.x, target.y, target.z);
		logged_time = game_time_get();
	}
	return FALSE;
}

/* port: (a test: HALO_SHADOWRUN_TEST_DELIVERY_PROBE) the capture point's
line-of-sight test against the places a carrier could stand within its
reach: 16 directions round it at 0.5 and 0.95 world units, the carrier's
middle 0, 0.3 and 0.6 above the point, each '.' clear or '#' behind a wall;
the floor under the point, and where each blocked ray at 0.95 met the
structure (Punny's v0.2 test report, RNA Yard R6) */
static void shadowrun_capture_point_probe(
	long point,
	struct scenario_netgame_flag const *flag)
{
	static real const radii[] = { 0.5f, 0.95f };
	static real const heights[] = { 0.0f, 0.3f, 0.6f };
	long collision_flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_back_facing_surfaces_bit);
	struct collision_result collision;
	real_point3d origin = flag->position;
	real_vector3d down = { 0.0f, 0.0f, -2.0f };
	short radius, height, direction;

	origin.z += 0.3f;
	if (collision_test_vector(collision_flags, &origin, &down, NONE, &collision))
	{
		shadowrun_mode_log("test: delivery probe %ld: the floor %.3f below the point (%.2f %.2f %.2f), plane %.2f %.2f %.2f",
			point, flag->position.z - collision.point.z, flag->position.x, flag->position.y, flag->position.z,
			collision.plane.n.i, collision.plane.n.j, collision.plane.n.k);
	}
	else
		shadowrun_mode_log("test: delivery probe %ld: no floor under the point", point);
	for (radius = 0; radius < NUMBEROF(radii); radius++)
	{
		for (height = 0; height < NUMBEROF(heights); height++)
		{
			char line[17];

			for (direction = 0; direction < 16; direction++)
			{
				real angle = (real)direction * (6.2831853f / 16.0f);
				real_vector3d vector;

				vector.i = flag->position.x + radii[radius] * cosf(angle) - origin.x;
				vector.j = flag->position.y + radii[radius] * sinf(angle) - origin.y;
				vector.k = flag->position.z + heights[height] - origin.z;
				line[direction] = collision_test_vector(collision_flags, &origin, &vector, NONE, &collision) ? '#' : '.';
				if (line[direction] == '#' && radius == NUMBEROF(radii) - 1 && height == 1)
				{
					shadowrun_mode_log("test: delivery probe %ld: direction %d blocked at %.2f of the way, (%.2f %.2f %.2f)",
						point, direction, collision.t, collision.point.x, collision.point.y, collision.point.z);
				}
			}
			line[16] = 0;
			shadowrun_mode_log("test: delivery probe %ld: at %.2f, %.1f up: %s", point, radii[radius], heights[height], line);
		}
	}
}

/* the squared distance to the nearest artifact lying loose (its 0x96680) */
static real shadowrun_nearest_loose_artifact(
	real_point3d const *position)
{
	real nearest = 3.4028235e+38f;
	long artifact;

	for (artifact = 0; artifact < MAXIMUM_SHADOWRUN_ARTIFACTS; artifact++)
	{
		long weapon_index = shadowrun_globals.artifacts[artifact];
		struct object_datum *object = weapon_index != NONE ? object_try_and_get(weapon_index) : NULL;

		if (object && object->object.parent_object_index == NONE)
			nearest = MIN(nearest, distance_squared3d(&object->object.position, position));
	}
	return nearest;
}

/* a defender touching its taken artifact when touches do not return it
(its 0x96630): the failure sound, for a local player, each 4 s */
static void shadowrun_artifact_failure_sound(
	long player_index)
{
	if (game_time_get() > shadowrun_globals.next_failure_sound_time && player_index != NONE &&
		player_get(player_index)->local_player_index != NONE)
	{
		game_engine_play_multiplayer_sound(_shadowrun_sound_flag_failure);
		shadowrun_globals.next_failure_sound_time = game_time_get() + SHADOWRUN_ARTIFACT_FAILURE_SOUND_INTERVAL;
	}
}

static void shadowrun_round_ended(long winning_team);

/* the artifact brought in (its 0x96370): the team wins the round, the
carrier and the team are paid */
static void shadowrun_artifact_scored(
	long player_index,
	long team_index)
{
	if (shadowrun_globals.between_rounds)
		return;
	shadowrun_globals.team_rounds[team_index]++;
	shadowrun_add_money(player_index, shadowrun_globals.settings.money_artifact_scored);
	shadowrun_add_team_money(team_index, shadowrun_globals.settings.team_money_artifact_scored);
	game_engine_play_multiplayer_sound(team_index != 0 ? _shadowrun_sound_blue_team_score : _shadowrun_sound_red_team_score);
	game_show_score_you_ally_enemy(player_index, _shadowrun_message_you_scored, _shadowrun_message_good_guys_scored,
		_shadowrun_message_enemy_scored, player_index);
	shadowrun_mode_log("artifact: player %08lX brought it in for %s", (unsigned long)player_index,
		team_index == 0 ? "red" : "blue");
	shadowrun_round_ended(team_index);
}

/* a round over: the winners' money and the losers', and the pause before
the next (its own engine's 0x95580; its callers count the round won first) */
static void shadowrun_round_ended(
	long winning_team)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		/* (a player who quit is not paid: its own 0x95580 pays every player
		of its table, quit or not; ours leaves them out) */
		if (player->quit_out_of_game)
			continue;
		shadowrun_add_money(iterator.datum_index, player->team_index == winning_team ?
			shadowrun_globals.settings.money_round_won : shadowrun_globals.settings.money_round_lost);
	}
	shadowrun_globals.between_rounds = TRUE;
	shadowrun_globals.buy_phase = FALSE;
	shadowrun_globals.phase_start_time = game_time_get();
	shadowrun_mode_log("round %ld ended: %s wins it, red %ld blue %ld", shadowrun_globals.round + 1,
		winning_team == 0 ? "red" : "blue", shadowrun_globals.team_rounds[0], shadowrun_globals.team_rounds[1]);
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct shadowrun_player *round_player = shadowrun_player_get(iterator.datum_index);

		if (round_player)
		{
			shadowrun_mode_log("round %ld ended: player %08lX (%s) has %ld", shadowrun_globals.round + 1,
				(unsigned long)iterator.datum_index, player->team_index == 0 ? "red" : "blue", round_player->money);
		}
	}
}

/* the next round (its own engine's 0x97a10): everyone's deaths forgotten,
the living back at a starting location, whole; the dead come back in the
buy phase (shadowrun_engine_player_may_spawn) */
static void shadowrun_new_round(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	shadowrun_globals.round++;
	shadowrun_abilities_new_round();
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct shadowrun_player *round_player = shadowrun_player_get(iterator.datum_index);

		if (round_player)
		{
			round_player->deaths = 0;
			round_player->last_survivor = FALSE;
			/* (its income, 0 unless its level block gave one: 0x97A82) */
			round_player->money += round_player->income;
		}
		if (player->unit_index != NONE)
		{
			struct object_datum *unit = object_get(player->unit_index);
			long location_index;

			if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit) || unit->object.parent_object_index != NONE)
				continue;
			location_index = find_best_starting_location_index(iterator.datum_index);
			if (location_index != NONE)
			{
				game_engine_unit_to_starting_location(player->unit_index,
					player_get_starting_location((short)location_index));
			}
		}
	}
	/* the artifacts home, dropped by a carrier (its 0x97B80), the round's
	goals cleared and the sides told (0x97BDF) */
	{
		long artifact;

		for (artifact = 0; artifact < MAXIMUM_SHADOWRUN_ARTIFACTS; artifact++)
		{
			long weapon_index = shadowrun_globals.artifacts[artifact];
			long carrier;

			if (weapon_index == NONE || !object_try_and_get(weapon_index))
				continue;
			carrier = ctf_find_flag_carrier(weapon_index);
			if (carrier != NONE)
				unit_drop_current_weapon(player_get(carrier)->unit_index, TRUE);
			shadowrun_artifact_reset(weapon_index);
		}
		game_show_score(NONE, _shadowrun_message_time_expired);
		game_engine_clear_goal_position(0);
		game_engine_clear_goal_position(1);
		game_engine_play_multiplayer_sound(_shadowrun_sound_red_team_ctf);
		game_engine_clear_goal_position(2);
		game_engine_clear_goal_position(3);
		game_show_score_team(1, _shadowrun_message_you_are_on_defense);
		game_show_score_team(0, _shadowrun_message_you_are_on_attack);
	}
	/* (both builds' new round, 2004 0x97A10, 2005 0xA2B30: the team ahead in
	rounds has lives to share, the rounds it leads by times the settings'
	0x44, truncated, times its players times 0x40, truncated; a player
	with more deaths than kills this game has its own extra lives, its
	deaths past its kills times 0x48, truncated) */
	{
		struct shadowrun_settings const *settings = &shadowrun_globals.settings;
		long players[NUMBER_OF_SHADOWRUN_TEAMS] = { 0, 0 };
		long ahead = shadowrun_globals.team_rounds[0] > shadowrun_globals.team_rounds[1] ? 0 : 1;
		long lead = labs(shadowrun_globals.team_rounds[0] - shadowrun_globals.team_rounds[1]);

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct shadowrun_player *round_player = shadowrun_player_get(iterator.datum_index);

			/* port: a player who left counts for no lives (HCH: the quit
			counted as players) */
			if (!player->quit_out_of_game)
				players[shadowrun_team(player->team_index)]++;
			if (round_player)
			{
				long behind = player->statistics.deaths - player->statistics.kills[0];

				round_player->extra_lives = behind > 0 ? (long)((real)behind * settings->extra_lives_per_death) : 0;
			}
		}
		shadowrun_globals.team_lives[0] = shadowrun_globals.team_lives[1] = 0;
		shadowrun_globals.team_lives[ahead] = (long)((real)((long)((real)lead * settings->team_lives_per_round) *
			players[ahead]) * settings->team_lives_per_player);
		if (shadowrun_globals.team_lives[ahead] > 0)
		{
			shadowrun_mode_log("round %ld: %s, ahead by %ld, has %ld lives to share", shadowrun_globals.round + 1,
				ahead == 0 ? "red" : "blue", lead, shadowrun_globals.team_lives[ahead]);
		}
	}
	shadowrun_globals.buy_menus_closed = FALSE;
	shadowrun_mode_log("round %ld: the buy phase", shadowrun_globals.round + 1);
}

/* whether a team has someone alive, or a life left to come back with */
static void shadowrun_teams_alive(
	boolean alive[NUMBER_OF_SHADOWRUN_TEAMS])
{
	struct data_iterator iterator;
	struct player_datum *player;

	alive[0] = alive[1] = FALSE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct shadowrun_player *round_player = shadowrun_player_get(iterator.datum_index);
		long team = shadowrun_team(player->team_index);
		long lives = team == 1 ? shadowrun_globals.settings.lives_blue : shadowrun_globals.settings.lives_red;

		if (player->quit_out_of_game)
			continue;
		if (player->unit_index != NONE ||
			(round_player && round_player->deaths < lives) ||
			shadowrun_globals.team_lives[team] > 0)
		{
			alive[team] = TRUE;
			/* (its 0x97EAA on: one still in it past its lives this round,
			outside the time between rounds, is a zombie when the settings'
			0x08 says so; the rest are not) */
			if (round_player)
			{
				round_player->zombie = round_player->deaths >= lives &&
					round_player->death_round == shadowrun_globals.round && !shadowrun_globals.between_rounds &&
					(shadowrun_globals.settings.no_elimination || (shadowrun_globals.build_2005 && shadowrun_globals.play_on));
			}
		}
	}
}

/* ---------- the engine's callbacks */

static void shadowrun_engine_nothing(
	void)
{
}

static boolean shadowrun_engine_initialize_for_new_map(
	void)
{
	short location_count = player_get_starting_location_count();
	short location_index;

	if (!game_engine_get_variant()->universal_variant.teams)
		error(_error_silent, "shadowrun started up without teams");
	csmemset(&shadowrun_globals, 0, sizeof(shadowrun_globals));
	shadowrun_read_settings();
	shadowrun_network_reset();
	/* the artifacts at red's CTF flags, to be brought to blue's (its 0x95A67
	and 0x95770) */
	{
		struct scenario *scenario = global_scenario_get();
		long flag_indices[MAXIMUM_SHADOWRUN_ARTIFACTS];
		long count, index;

		for (index = 0; index < MAXIMUM_SHADOWRUN_ARTIFACTS; index++)
			shadowrun_globals.artifacts[index] = NONE;
		/* (Shadowrun, the reversed game: blue's flags hold the artifacts,
		red's are where they go) */
		short pickup_team = game_engine_shadowrun_reversed() ? 1 : 0;

		count = find_netgame_flags(NULL, 0.0f, 0.0f, _netgame_flag_ctf_flag, (short)!pickup_team,
			MAXIMUM_SHADOWRUN_ARTIFACTS, flag_indices);
		for (index = 0; index < count; index++)
		{
			shadowrun_globals.capture_points[index] = TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, flag_indices[index],
				struct scenario_netgame_flag);
			shadowrun_mode_log("artifact: capture point %ld (%.2f %.2f %.2f), %.2f s within %.2f", index,
				shadowrun_globals.capture_points[index]->position.x, shadowrun_globals.capture_points[index]->position.y,
				shadowrun_globals.capture_points[index]->position.z,
				shadowrun_capture_point_seconds(shadowrun_globals.capture_points[index]),
				shadowrun_capture_point_radius(shadowrun_globals.capture_points[index]));
			if (getenv("HALO_SHADOWRUN_TEST_DELIVERY_PROBE"))
				shadowrun_capture_point_probe(index, shadowrun_globals.capture_points[index]);
		}
		count = find_netgame_flags(NULL, 0.0f, 0.0f, _netgame_flag_ctf_flag, pickup_team, MAXIMUM_SHADOWRUN_ARTIFACTS,
			flag_indices);
		for (index = 0; index < count; index++)
		{
			struct scenario_netgame_flag *home = TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, flag_indices[index],
				struct scenario_netgame_flag);
			long weapon_index;

			shadowrun_globals.artifact_homes[index] = home;
			weapon_index = ctf_create_flag_object(home);
			if (weapon_index == NONE)
			{
				error(_error_silent, "failed to create the flag");
				shadowrun_mode_log("artifact: %ld not made: this map's globals have no flag object", index);
				continue;
			}
			weapon_get(weapon_index)->object.owner_team_index = SHADOWRUN_ARTIFACT_TEAM;
			shadowrun_globals.artifacts[index] = weapon_index;
			shadowrun_mode_log("artifact: %ld at (%.2f %.2f %.2f)", index, home->position.x, home->position.y,
				home->position.z);
		}
		game_show_score_team(1, _shadowrun_message_you_are_on_defense);
		game_show_score_team(0, _shadowrun_message_you_are_on_attack);
	}
	/* (the game starts with the first round's buy phase) */
	shadowrun_globals.buy_phase = TRUE;
	shadowrun_globals.phase_start_time = game_time_get();
	for (location_index = 0; location_index < location_count; location_index++)
	{
		struct player_starting_location *location = player_get_starting_location(location_index);

		if (location->team_index != 0 && location->team_index != 1)
		{
			error(_error_silent, "NETGAME_FLAG_WARNING starting location %d bad team index %d", location_index,
				location->team_index);
		}
	}
	shadowrun_mode_log("round 1: the buy phase");
	return TRUE;
}

static void shadowrun_engine_player_added(
	long player_index)
{
	struct shadowrun_player *player = shadowrun_player_get(player_index);

	if (player)
	{
		csmemset(player, 0, sizeof(*player));
		/* (its 0x9ED9F: the globals' starting money, income none) */
		player->money = shadowrun_globals.settings.starting_money;
		player->grab_round = NONE;
	}
}

static void shadowrun_engine_handle_message(
	void *message)
{
	(void)message;
}

static void shadowrun_engine_statistics_append(
	long statistic)
{
	(void)statistic;
}

/* a test's switch (HALO_SHADOWRUN_TEST_ARTIFACT, logged): in a round, the
first player is moved onto the first artifact, then, carrying it, onto the
first capture point, so the pickup and the capture run as in play
("carry": only onto the artifact) */
static void shadowrun_test_artifact_run(
	void)
{
	static boolean logged = FALSE;
	static boolean logged_players = FALSE;
	struct data_iterator iterator;
	struct player_datum *player;
	struct unit_datum *unit;
	real_point3d const *target = NULL;

	if (!getenv("HALO_SHADOWRUN_TEST_ARTIFACT") || shadowrun_globals.buy_phase || shadowrun_globals.between_rounds ||
		shadowrun_globals.artifacts[0] == NONE || !shadowrun_globals.capture_points[0] ||
		(getenv("HALO_SHADOWRUN_TEST_ARTIFACT_AFTER") && game_time_get() < shadowrun_globals.round_start_time +
			atol(getenv("HALO_SHADOWRUN_TEST_ARTIFACT_AFTER")) * TICKS_PER_SECOND))
	{
		return;
	}
	if (!logged)
	{
		shadowrun_mode_log("test: the first player is moved to the artifact and its capture point "
			"(HALO_SHADOWRUN_TEST_ARTIFACT)");
		logged = TRUE;
	}
	/* (HALO_SHADOWRUN_TEST_ARTIFACT_PLAYER=remote: the first player of
	another machine on red instead, a network client's) */
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!logged_players && getenv("HALO_SHADOWRUN_TEST_ARTIFACT_PLAYER"))
		{
			shadowrun_mode_log("test: player %08lX team %d local %d unit %08lX", (unsigned long)iterator.datum_index,
				(int)player->team_index, (int)player->local_player_index, (unsigned long)player->unit_index);
		}
		if (!getenv("HALO_SHADOWRUN_TEST_ARTIFACT_PLAYER") || (player->local_player_index == NONE && player->team_index == 0))
			break;
	}
	logged_players = TRUE;
	if (!player || player->unit_index == NONE)
		return;
	unit = unit_get(player->unit_index);
	if (unit_has_weapon(player->unit_index, shadowrun_globals.artifacts[0]))
	{
		/* ("carry": only taken, never brought in) */
		if (!strcmp(getenv("HALO_SHADOWRUN_TEST_ARTIFACT"), "carry"))
			return;
		if (distance_squared3d(&unit->object.position, &shadowrun_globals.capture_points[0]->position) > 0.25f)
			target = &shadowrun_globals.capture_points[0]->position;
	}
	else if (!TEST_FLAG(weapon_get(shadowrun_globals.artifacts[0])->weapon.flags, _shadowrun_artifact_taken_bit) &&
		distance_squared3d(&unit->object.position, &shadowrun_globals.artifact_homes[0]->position) > 0.25f)
	{
		target = &shadowrun_globals.artifact_homes[0]->position;
	}
	else if (game_time_get() % (2 * TICKS_PER_SECOND) == 0)
	{
		struct weapon_datum *artifact = weapon_get(shadowrun_globals.artifacts[0]);

		shadowrun_mode_log("test: at the artifact: usable %d, its label \"%s\", parent %08lX, on the map %d",
			(int)unit_can_use_weapon(player->unit_index, shadowrun_globals.artifacts[0]),
			weapon_get_label(shadowrun_globals.artifacts[0]), (unsigned long)artifact->object.parent_object_index,
			(int)TEST_FLAG(artifact->object.flags, _object_connected_to_map_bit));
	}
	if (target)
	{
		real_point3d position = *target;

		position.z += 0.1f;
		object_set_position(player->unit_index, &position, NULL, NULL);
		if (game_time_get() % TICKS_PER_SECOND == 0)
		{
			shadowrun_mode_log("test: player %08lX (team %d, %s) moved to (%.2f %.2f %.2f), at (%.2f %.2f %.2f)",
				(unsigned long)player_index_from_unit_index(player->unit_index), (int)player->team_index,
				player->local_player_index == NONE ? "remote" : "local", position.x, position.y, position.z,
				unit->object.position.x, unit->object.position.y, unit->object.position.z);
		}
	}
}

/* port: Slayer with the shop (game_engine_update): the host's money and
spells to its clients, a client's buys to its host, and the spells' upkeep */
void game_engine_shadowrun_slayer_update(
	void)
{
	shadowrun_network_update();
	shadowrun_abilities_update();
}

static void shadowrun_engine_update(
	void)
{
	long now = game_time_get();
	struct shadowrun_settings const *settings = &shadowrun_globals.settings;

	/* (the host's state to its clients; a client's requests to it) */
	shadowrun_network_update();
	/* (Enhanced Vision's nav points, on every machine for its own players) */
	shadowrun_abilities_update();
	/* (the host decides the rounds; a client has them from it, and opens
	and closes its menus as its host's phases go: its 0x97D00 opens them
	each tick of the buy phase on every machine) */
	if (network_game_distributed_client())
	{
		short local_player_index;

		if (shadowrun_globals.game_over)
			return;
		if (!shadowrun_globals.buy_menus_closed)
			shadowrun_globals.client_menus_closed = FALSE;
		for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
		{
			if (local_player_get_player_index(local_player_index) == NONE)
				continue;
			if (shadowrun_globals.buy_phase)
				shadowrun_buy_menu_open_for_phase(local_player_index);
			else if (shadowrun_globals.buy_menus_closed && !shadowrun_globals.client_menus_closed)
				shadowrun_buy_menu_close(local_player_index);
		}
		if (shadowrun_globals.buy_menus_closed)
			shadowrun_globals.client_menus_closed = TRUE;
		return;
	}
	if (shadowrun_globals.game_over)
		return;
	/* (a test's switch, HALO_SHADOWRUN_TEST_TRACE: each player's unit
	every two seconds, a machine that left among them) */
	if (getenv("HALO_SHADOWRUN_TEST_TRACE") && now % (2 * TICKS_PER_SECOND) == 0)
	{
		struct data_iterator iterator;
		struct player_datum *player;

		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct object_datum *unit = player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;

			shadowrun_mode_log("trace: player %08lX %s, machine %d, unit %08lX%s at (%.2f %.2f %.2f)",
				(unsigned long)iterator.datum_index, player->quit_out_of_game ? "quit" : "in",
				(int)player->network_player_data.machine_index, (unsigned long)player->unit_index,
				unit && TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ? " (dead)" : "",
				unit ? unit->object.position.x : 0.0f, unit ? unit->object.position.y : 0.0f,
				unit ? unit->object.position.z : 0.0f);
		}
	}
	if (shadowrun_globals.round >= settings->round_count ||
		shadowrun_globals.team_rounds[0] >= settings->rounds_to_win ||
		shadowrun_globals.team_rounds[1] >= settings->rounds_to_win)
	{
		shadowrun_mode_log("game over after %ld rounds: red %ld blue %ld", shadowrun_globals.round + 1,
			shadowrun_globals.team_rounds[0], shadowrun_globals.team_rounds[1]);
		shadowrun_globals.game_over = TRUE;
		game_engine_end_game();
		return;
	}
	/* red has the artifact: a sound each 600 ticks (its 0x97E34, in every
	phase) */
	if (shadowrun_globals.artifact_warning)
	{
		if (shadowrun_globals.artifact_warning_ticks > SHADOWRUN_ARTIFACT_WARNING_INTERVAL)
		{
			game_engine_play_multiplayer_sound(_shadowrun_sound_red_team_has_the_flag);
			shadowrun_globals.artifact_warning_ticks = 0;
		}
		shadowrun_globals.artifact_warning_ticks++;
	}
	if (shadowrun_globals.buy_phase)
	{
		/* (the buy menus are opened each tick of the phase: its 0x97D00
		calls 0x86B00 for each local player) */
		{
			short local_player_index;

			for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
			{
				if (local_player_get_player_index(local_player_index) != NONE)
					shadowrun_buy_menu_open_for_phase(local_player_index);
			}
		}
		if (now > shadowrun_globals.phase_start_time + settings->buy_seconds * TICKS_PER_SECOND)
		{
			shadowrun_globals.buy_phase = FALSE;
			shadowrun_globals.round_start_time = now;
			shadowrun_globals.overtime = FALSE;
			shadowrun_mode_log("round %ld starts", shadowrun_globals.round + 1);
		}
		return;
	}
	if (shadowrun_globals.between_rounds)
	{
		if (now > shadowrun_globals.phase_start_time + settings->between_rounds_seconds * TICKS_PER_SECOND)
		{
			shadowrun_globals.between_rounds = FALSE;
			shadowrun_globals.buy_phase = TRUE;
			shadowrun_globals.phase_start_time = now;
			shadowrun_new_round();
		}
		return;
	}
	if (!shadowrun_globals.buy_menus_closed &&
		now > shadowrun_globals.round_start_time + settings->buy_menu_seconds * TICKS_PER_SECOND)
	{
		shadowrun_globals.buy_menus_closed = TRUE;
		/* (its 0x86BF0 for each local player) */
		{
			short local_player_index;

			for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
				shadowrun_buy_menu_close(local_player_index);
		}
	}
	shadowrun_test_artifact_run();
	/* blue holds out to the round's time, unless the artifact is out of its
	home (sudden death: its HUD says so), and is paid for it (0x97D97) */
	/* (the 2005 build's: the time runs out with it out, overtime for its
	settings' 0x938, 0xA2F5E; then blue's as at the time) */
	if (shadowrun_globals.build_2005 && settings->round_seconds > 0)
	{
		boolean ended = FALSE;

		if (shadowrun_globals.overtime)
		{
			if (!shadowrun_globals.artifact_taken)
				shadowrun_globals.overtime = FALSE;
			else if (now > shadowrun_globals.overtime_start_time + shadowrun_globals.overtime_ticks)
				ended = TRUE;
		}
		else if (now > shadowrun_globals.round_start_time + settings->round_seconds * TICKS_PER_SECOND)
		{
			if (shadowrun_globals.artifact_taken)
			{
				shadowrun_globals.overtime = TRUE;
				shadowrun_globals.overtime_start_time = now;
			}
			else
				ended = TRUE;
		}
		if (ended)
		{
			shadowrun_globals.overtime = FALSE;
			shadowrun_add_team_money(1, settings->team_money_held_out);
			shadowrun_globals.team_rounds[1]++;
			shadowrun_round_ended(1);
			return;
		}
	}
	else if (settings->round_seconds > 0 && !shadowrun_globals.artifact_taken &&
		now > shadowrun_globals.round_start_time + settings->round_seconds * TICKS_PER_SECOND)
	{
		shadowrun_add_team_money(1, settings->team_money_held_out);
		shadowrun_globals.team_rounds[1]++;
		shadowrun_round_ended(1);
		return;
	}
	/* a team left with none alive and no lives loses it (both: red wins,
	as its own engine has it); its players' zombie flags each update
	(0x97E5A on), whatever the settings */
	{
		boolean alive[NUMBER_OF_SHADOWRUN_TEAMS];

		shadowrun_teams_alive(alive);
		if (settings->no_elimination)
			return;
		if (!alive[0] && alive[1])
		{
			shadowrun_globals.team_rounds[1]++;
			shadowrun_round_ended(1);
		}
		else if (!(alive[0] && alive[1]))
		{
			shadowrun_globals.team_rounds[0]++;
			shadowrun_round_ended(0);
		}
	}
}

/* each player, each tick (its own engine's 0x97360): the last defender
near a loose artifact is paid now and then; a carrier at a capture point
starts its count, and brings it in at its end while still near enough */
static void shadowrun_engine_player_update(
	long player_index)
{
	struct player_datum *player = player_get(player_index);
	struct shadowrun_player *round_player = shadowrun_player_get(player_index);
	struct shadowrun_settings const *settings = &shadowrun_globals.settings;
	struct unit_datum *unit;
	long weapon_index;

	if (game_engine_player_has_flag(player_index))
		game_engine_player_depower_active_camo(player_index);
	/* (the host decides it; a client has the round from it) */
	if (network_game_distributed_client() || player->unit_index == NONE)
		return;
	unit = unit_get(player->unit_index);
	/* (resurrected: spawned where it lay) */
	if (round_player && round_player->resurrected)
	{
		round_player->resurrected = FALSE;
		object_set_position(player->unit_index, &round_player->resurrect_position, NULL, NULL);
		shadowrun_mode_log("player %08lX resurrected at (%.2f %.2f %.2f)", (unsigned long)player_index,
			round_player->resurrect_position.x, round_player->resurrect_position.y, round_player->resurrect_position.z);
	}

	/* (the last of blue alive, 0x973F9) */
	if (player->team_index == 1 && round_player)
	{
		struct data_iterator iterator;
		struct player_datum *other;
		long defenders = 0;

		data_iterator_new(&iterator, player_data);
		while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (other->team_index == 1 && other->unit_index != NONE)
				defenders++;
		}
		if (defenders == 1)
		{
			if (settings->last_survivor_radius * settings->last_survivor_radius <=
				shadowrun_nearest_loose_artifact(&unit->object.position))
			{
				round_player->last_survivor = FALSE;
			}
			else
			{
				if (!round_player->last_survivor)
					round_player->last_survivor_time = game_time_get();
				round_player->last_survivor = TRUE;
				if (round_player->last_survivor_time + settings->last_survivor_seconds * TICKS_PER_SECOND <
					game_time_get())
				{
					shadowrun_add_money(player_index, settings->money_last_survivor);
					round_player->last_survivor_time = game_time_get();
				}
			}
		}
	}

	/* (the carrier, 0x97517) */
	if (unit->unit.current_weapon_index == NONE)
		return;
	weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	if (weapon_index == NONE || !game_engine_can_score() || !weapon_is_flag(weapon_index))
		return;
	if (!shadowrun_globals.capturing)
	{
		long point = shadowrun_capture_point_near(&unit->object.position, 1.0f);

		if (point == NONE || !shadowrun_capture_point_reaches(shadowrun_globals.capture_points[point], unit))
			return;
		shadowrun_globals.capturing = TRUE;
		shadowrun_globals.capture_point = point;
		/* (its 0x1A8D40: rounded as the FPU rounds) */
		shadowrun_globals.capture_ticks = (long)lrintf(
			shadowrun_capture_point_seconds(shadowrun_globals.capture_points[point]) * (real)TICKS_PER_SECOND - 0.5f);
		shadowrun_mode_log("artifact: player %08lX at capture point %ld, %ld ticks", (unsigned long)player_index, point,
			shadowrun_globals.capture_ticks);
	}
	{
		struct scenario_netgame_flag const *point = shadowrun_globals.capture_points[shadowrun_globals.capture_point];
		real radius = shadowrun_capture_point_radius(point);

		/* (the radius is held against the squared distance, as its own) */
		if ((radius == 0.0f || distance_squared3d(&point->position, &unit->object.position) < radius) &&
			--shadowrun_globals.capture_ticks < 0)
		{
			shadowrun_artifact_scored(player_index, player->team_index);
			unit_drop_current_weapon(player->unit_index, TRUE);
			shadowrun_artifact_reset(weapon_index);
		}
	}
}

/* the artifact each tick (its own engine's 0x97650): home after the
settings' time lying loose; its waypoints (CTF's) */
static void shadowrun_engine_weapon_update(
	long weapon_index,
	struct weapon_datum *weapon)
{
	unsigned long return_ticks = (unsigned long)shadowrun_globals.settings.artifact_return_seconds * TICKS_PER_SECOND;
	long carrier_player_index;
	long team_index = weapon->object.owner_team_index;
	long other_team_index = (team_index + 1) % 2;
	real_point3d position;

	if (!network_game_distributed_client() && return_ticks != 0 &&
		(unsigned long)(game_time_get() - weapon->item.last_owned_time) > return_ticks &&
		weapon_is_flag(weapon_index) && TEST_FLAG(weapon->object.flags, _object_connected_to_map_bit) &&
		weapon->object.parent_object_index == NONE)
	{
		if (TEST_FLAG(weapon->weapon.flags, _shadowrun_artifact_taken_bit))
		{
			game_engine_play_multiplayer_sound(team_index != 0 ? _shadowrun_sound_blue_team_flag_returned :
				_shadowrun_sound_red_team_flag_returned);
			shadowrun_globals.artifact_warning = FALSE;
			shadowrun_globals.artifact_warning_ticks = 0;
			game_show_score_team(team_index, _shadowrun_message_yours_was_returned);
			game_show_score_team(other_team_index, _shadowrun_message_enemys_was_returned);
			shadowrun_mode_log("artifact: left lying, back home");
		}
		shadowrun_artifact_reset(weapon_index);
	}

	carrier_player_index = ctf_find_flag_carrier(weapon_index);
	item_get_position_even_if_in_inventory(weapon_index, &position);
	game_engine_set_goal_position((short)team_index, &position, 0.0f, "flag_blue", NONE, (short)other_team_index,
		carrier_player_index);
	if (carrier_player_index != NONE)
	{
		long artifact;

		/* (the carrier's: its home, half a unit up y, as CTF's) */
		for (artifact = 0; artifact < MAXIMUM_SHADOWRUN_ARTIFACTS; artifact++)
		{
			if (shadowrun_globals.artifacts[artifact] == weapon_index && shadowrun_globals.artifact_homes[artifact])
				position = shadowrun_globals.artifact_homes[artifact]->position;
		}
		position.y += 0.5f;
		game_engine_set_goal_position((short)(team_index + 2), &position, 0.0f, "default", carrier_player_index, NONE,
			NONE);
	}
	else
	{
		game_engine_clear_goal_position((short)(team_index + 2));
	}
}

/* a player touching the artifact (its own engine's 0x97820): blue's touch
returns it (when the settings let it, 0xB0), red takes it */
static boolean shadowrun_engine_picking_up(
	long weapon_index,
	long player_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	struct shadowrun_settings const *settings = &shadowrun_globals.settings;
	struct player_datum *player;

	if (player_index == NONE)
		return TRUE;
	/* port: not in the buy phase (its open menu held everyone still there;
	a player who shuts it, or a bot, could take the artifact before the
	round and its clock start) */
	if (shadowrun_globals.buy_phase)
		return FALSE;
	player = player_get(player_index);
	if (weapon->object.owner_team_index == player->team_index)
	{
		if (!settings->artifact_touch_return)
		{
			if (TEST_FLAG(weapon->weapon.flags, _shadowrun_artifact_taken_bit))
				shadowrun_artifact_failure_sound(player_index);
			return FALSE;
		}
		if (TEST_FLAG(weapon->weapon.flags, _shadowrun_artifact_taken_bit) && game_engine_can_score())
		{
			shadowrun_globals.artifact_warning = FALSE;
			shadowrun_globals.artifact_warning_ticks = 0;
			player->statistics.multiplayer_statistics.ctf_statistics.flag_returns++;
			game_show_score_you_ally_enemy(player_index, _shadowrun_message_you_returned,
				_shadowrun_message_good_guys_returned, _shadowrun_message_enemy_returned, player_index);
			game_engine_play_multiplayer_sound(player->team_index != 0 ? _shadowrun_sound_blue_team_flag_returned :
				_shadowrun_sound_red_team_flag_returned);
			shadowrun_add_money(player_index, settings->money_artifact_returned);
			shadowrun_add_team_money(player->team_index, settings->team_money_artifact_returned);
			shadowrun_mode_log("artifact: returned by player %08lX", (unsigned long)player_index);
		}
		shadowrun_globals.artifact_taken = FALSE;
		shadowrun_artifact_reset(weapon_index);
		return FALSE;
	}
	if (!TEST_FLAG(weapon->weapon.flags, _shadowrun_artifact_taken_bit) && game_engine_can_score())
	{
		struct shadowrun_player *round_player = shadowrun_player_get(player_index);

		player->statistics.multiplayer_statistics.ctf_statistics.flag_grabs++;
		/* (paid for its first grab of a round) */
		if (round_player && round_player->grab_round != shadowrun_globals.round)
		{
			shadowrun_add_money(player_index, settings->money_artifact_grabbed);
			shadowrun_add_team_money(player->team_index, settings->team_money_artifact_grabbed);
		}
		shadowrun_globals.artifact_taken = TRUE;
		if (round_player)
			round_player->grab_round = shadowrun_globals.round;
		game_engine_play_multiplayer_sound(player->team_index != 0 ? _shadowrun_sound_blue_team_has_the_flag :
			_shadowrun_sound_red_team_has_the_flag);
		if (!game_engine_get_variant()->game_engine_variant.ctf.assault)
		{
			shadowrun_globals.artifact_warning = TRUE;
			shadowrun_globals.artifact_warning_ticks = 0;
			game_show_score_you_ally_enemy(player_index, NONE, _shadowrun_message_good_guys_have_it,
				_shadowrun_message_enemy_has_it, player_index);
		}
		shadowrun_mode_log("artifact: taken by player %08lX", (unsigned long)player_index);
	}
	SET_FLAG(weapon->weapon.flags, _shadowrun_artifact_taken_bit, TRUE);
	return TRUE;
}

/* whether a unit may pick up a weapon (its own engine's 0x96960): not the
artifact between rounds, and blue not its own at home */
static boolean shadowrun_engine_allow_pick_up(
	long unit_index,
	long weapon_index)
{
	long player_index = player_index_from_unit_index(unit_index);
	struct weapon_datum *weapon;

	if (player_index == NONE || weapon_index == NONE)
		return TRUE;
	weapon = weapon_try_and_get(weapon_index);
	if (!weapon || !weapon_is_flag(weapon_index))
		return TRUE;
	if (shadowrun_globals.between_rounds)
		return FALSE;
	return TEST_FLAG(weapon->weapon.flags, _shadowrun_artifact_taken_bit) ||
		weapon->object.owner_team_index != player_get(player_index)->team_index;
}

static void shadowrun_engine_weapon_dropped(
	long weapon_index)
{
	(void)weapon_index;
}

/* its messages (its own engine's 0x96BE0: CTF's, on its rounds won) */
static boolean shadowrun_engine_format_message(
	long player_index,
	long message,
	long message_data,
	wchar_t *buffer,
	long buffer_size)
{
	return ctf_format_message_with_scores(shadowrun_globals.team_rounds, player_index, message, message_data, buffer,
		buffer_size);
}

static long shadowrun_get_score(
	long player_index,
	enum get_score_type score_type)
{
	struct player_datum *player = player_get(player_index);
	struct shadowrun_player *round_player = shadowrun_player_get(player_index);

	if (score_type == _get_score_team)
		return shadowrun_globals.team_rounds[shadowrun_team(player->team_index)];
	return round_player ? round_player->kills : 0;
}

static wchar_t *shadowrun_format_player_score(
	long player_index,
	wchar_t *buffer)
{
	usprintf(buffer, L"%d", (int)shadowrun_get_score(player_index, _get_score_individual));
	return buffer;
}

/* its own engine's (0x97110): the map's "Score", ui\multiplayer_game_text's
0x9A */
static wchar_t *shadowrun_format_score_name(
	wchar_t *buffer)
{
	long string_list_index = tag_loaded(UNICODE_STRING_LIST_TAG, "ui\\multiplayer_game_text");

	/* (its callers' buffers hold 256) */
	ustrncpy_terminated(buffer, string_list_index != NONE ?
		unicode_string_list_get_string(string_list_index, 0x9A) : L"", 256);
	return buffer;
}

static wchar_t *shadowrun_format_team_name(
	long team_index,
	wchar_t *buffer)
{
	usprintf(buffer, L"%d", (int)shadowrun_globals.team_rounds[shadowrun_team(team_index)]);
	return buffer;
}

static void shadowrun_engine_player_damaged_player(
	long damaging_player_index,
	long dead_player_index,
	boolean damage_type)
{
	(void)damaging_player_index;
	(void)dead_player_index;
	(void)damage_type;
}

/* a death (its own engine's 0x96a90): counted against the round's lives;
the killer's money. A kill a caster's creature made (its 0x98CC0: the
killing unit's 0x5A5/0x5A6, its caster at 0x5C8) is the caster's magic
kill (its player's 0xA8, not its kills at 0x98), paid at 0x60/0x64 and the
team's 0x70/0x78 */
static void shadowrun_engine_player_killed_player(
	long killing_player_index,
	long killing_object_index,
	long dead_player_index,
	boolean friendly_fire)
{
	struct shadowrun_player *dead = shadowrun_player_get(dead_player_index);
	long caster_player_index = shadowrun_abilities_creature_caster(killing_object_index);
	boolean magic = caster_player_index != NONE;
	struct shadowrun_player *killer;

	if (magic)
		killing_player_index = caster_player_index;
	killer = shadowrun_player_get(killing_player_index);
	/* (a network client has the counts and money from its host) */
	if (shadowrun_globals.between_rounds || network_game_distributed_client())
		return;
	if (killer && killing_player_index != dead_player_index)
	{
		struct shadowrun_settings const *settings = &shadowrun_globals.settings;
		boolean again = dead && dead->death_round == shadowrun_globals.round;
		long team_index = player_get(killing_player_index)->team_index;

		if (friendly_fire)
		{
			shadowrun_add_money(killing_player_index, settings->money_team_kill);
			shadowrun_add_team_money(team_index, settings->team_money_team_kill);
		}
		else if (magic)
		{
			shadowrun_add_money(killing_player_index, again ? settings->money_magic_kill_again : settings->money_magic_kill);
			shadowrun_add_team_money(team_index, again ? settings->team_money_magic_kill_again :
				settings->team_money_magic_kill);
			killer->magic_kills++;
			shadowrun_mode_log("magic kill: player %08lX's creature %08lX killed player %08lX (%ld magic kills, money %ld)",
				(unsigned long)killing_player_index, (unsigned long)killing_object_index, (unsigned long)dead_player_index,
				killer->magic_kills, killer->money);
		}
		else
		{
			shadowrun_add_money(killing_player_index, again ? settings->money_kill_again : settings->money_kill);
			shadowrun_add_team_money(team_index, again ? settings->team_money_kill_again : settings->team_money_kill);
			killer->kills++;
		}
	}
	if (dead)
	{
		dead->death_round = shadowrun_globals.round;
		dead->deaths++;
	}
}

static real shadowrun_engine_starting_location_rating(
	long player_index,
	struct player_starting_location const *starting_location)
{
	(void)player_index;
	(void)starting_location;
	return 1.0f;
}

static void shadowrun_engine_prespawn_player_update(
	long player_index)
{
	(void)player_index;
}

static boolean shadowrun_engine_test_flag(
	long flag)
{
	/* (only flag 0: the starting locations are the teams') */
	return flag == 0;
}

/* whether a player due to spawn may (its own engine's 0x971A0): anyone in
the buy phase; in a round, a player with a life left, else one of the
team's */
static boolean shadowrun_engine_player_may_spawn(
	long player_index,
	boolean should_spawn)
{
	struct player_datum *player = player_get(player_index);
	struct shadowrun_player *round_player = shadowrun_player_get(player_index);
	long team = shadowrun_team(player->team_index);
	long lives = team == 1 ? shadowrun_globals.settings.lives_blue : shadowrun_globals.settings.lives_red;

	/* (its own engine lets even a player who quit spawn here: its 0x971A0
	returns TRUE in the buy phase whatever should_spawn says, so a machine
	that left comes back each round as a ghost on its last input. Not ours) */
	if (player->quit_out_of_game)
	{
		if (round_player && round_player->quit_logged_round != shadowrun_globals.round + 1)
		{
			round_player->quit_logged_round = shadowrun_globals.round + 1;
			shadowrun_mode_log("player %08lX quit: not spawned (round %ld%s)", (unsigned long)player_index,
				shadowrun_globals.round + 1, shadowrun_globals.buy_phase ? ", the buy phase" : "");
		}
		return FALSE;
	}
	if (shadowrun_globals.buy_phase || (round_player && round_player->resurrected))
		return TRUE;
	if (!should_spawn)
		return FALSE;
	/* (its 0xA2270: this round's extra lives go first, then its own, then
	the team's) */
	if (round_player && round_player->death_round == shadowrun_globals.round && round_player->extra_lives > 0)
	{
		round_player->extra_lives--;
	}
	else if (round_player && round_player->death_round == shadowrun_globals.round && round_player->deaths >= lives)
	{
		/* (the 2005 build's Assault, its 0xA2270: out of its lives and the
		team's, with the settings' 0xEC on, it plays on out of it, else it
		waits) */
		if (shadowrun_globals.team_lives[team] < 1)
		{
			if (shadowrun_globals.build_2005 && shadowrun_globals.play_on)
			{
				round_player->zombie = TRUE;
				return TRUE;
			}
			return FALSE;
		}
		shadowrun_globals.team_lives[team]--;
	}
	return TRUE;
}

/* ---------- public code */

/* port: its engine's two callbacks past Halo's (the port's engine has no
slots for them; game_statistics.c calls these). 0x98 (2005: 0xA1AF0, called
from its 0xA4A90 as a unit dies): a caster's creature killed by a unit of
another team pays that unit's player the settings' 0x58 and its team 0x84.
0x9C (0xA1B30, from 0xA4A90's assists: an enemy that did more than 0.4 of
the best damage) pays the assisting player 0x5C. Its 0xA0550 would give a
share of each to the master of a unit someone else controls (its unit's
0x5DC, master at 0x644, share at the 2005 settings' 0x934); the port has no
controlled units, so each is paid whole */
void game_engine_shadowrun_creature_killed(
	long dead_unit_index,
	long killing_object_index)
{
	struct unit_datum *dead = dead_unit_index != NONE ? (struct unit_datum *)object_try_and_get(dead_unit_index) : NULL;
	struct unit_datum *killer = killing_object_index != NONE ? (struct unit_datum *)object_try_and_get(killing_object_index) : NULL;
	long caster_player_index;
	long killing_player_index;
	struct player_datum *killing_player;

	if (!game_engine_shadowrun_running() || !dead || !killer || shadowrun_globals.between_rounds ||
		network_game_distributed_client())
	{
		return;
	}
	caster_player_index = shadowrun_abilities_creature_caster(dead_unit_index);
	if (caster_player_index == NONE || !TEST_FLAG(_object_mask_unit, killer->object.type) ||
		!player_try_and_get(caster_player_index))
		return;
	killing_player_index = killer->unit.player_index;
	if (killing_player_index == NONE)
		killing_player_index = shadowrun_abilities_creature_caster(killing_object_index);
	killing_player = killing_player_index != NONE ? player_try_and_get(killing_player_index) : NULL;
	if (!killing_player || killing_player->team_index == player_get(caster_player_index)->team_index)
		return;
	shadowrun_add_money(killing_player_index, shadowrun_globals.settings.money_callback98);
	shadowrun_add_team_money(killing_player->team_index, shadowrun_globals.settings.team_money_callback98);
	shadowrun_mode_log("creature kill: player %08lX killed player %08lX's creature %08lX (paid %ld, team %ld)",
		(unsigned long)killing_player_index, (unsigned long)caster_player_index, (unsigned long)dead_unit_index,
		shadowrun_globals.settings.money_callback98, shadowrun_globals.settings.team_money_callback98);
}

void game_engine_shadowrun_assist(
	long player_index)
{
	if (!game_engine_shadowrun_running() || player_index == NONE || shadowrun_globals.between_rounds ||
		network_game_distributed_client())
	{
		return;
	}
	shadowrun_add_money(player_index, shadowrun_globals.settings.money_callback9C);
	shadowrun_mode_log("assist: player %08lX paid %ld", (unsigned long)player_index,
		shadowrun_globals.settings.money_callback9C);
}

boolean game_engine_shadowrun_running(
	void)
{
	return shadowrun_mode_active() && game_engine && game_engine->type == game_engine_shadowrun;
}

/* ---------- the shop in Slayer

port: ours, in Shadowrun mode only. Halo's Slayer and Team Slayer, played
on the prototype's maps, with its shop: a player starts with $0, a pistol
and no grenades, and the map places no weapons, grenades or powerups. Its
shop button opens the shop at any time (none opens it at a spawn). A kill
pays SHADOWRUN_SLAYER_KILL_MONEY, one that follows another within Halo's
multikill time (its statistics' multiple kills) pays
SHADOWRUN_SLAYER_MULTIKILL_MONEY instead; three deaths with no kill
between pay SHADOWRUN_SLAYER_DEATHS_MONEY once, until the player's next
kill. A suicide or a teammate's kill pays nothing. The money is kept
through a death; a new map, or a new player in the slot, starts at $0.
The host decides it all, and its clients hear each player's money in the
game type's state (shadowrun_network.c), as in the ShadowRun game type */

enum
{
	SHADOWRUN_SLAYER_KILL_MONEY = 500,
	SHADOWRUN_SLAYER_MULTIKILL_MONEY = 750,
	SHADOWRUN_SLAYER_DEATHS_MONEY = 500,
	SHADOWRUN_SLAYER_DEATHS = 3,
};

boolean game_engine_shadowrun_slayer_shop(
	void)
{
	return shadowrun_mode_active() && game_engine && game_engine->type == game_engine_slayer;
}

/* whether the prototype's money, shop and HUD are played: its game type,
or Slayer's shop */
boolean game_engine_shadowrun_shop(
	void)
{
	return game_engine_shadowrun_running() || game_engine_shadowrun_slayer_shop();
}

void game_engine_shadowrun_slayer_new_map(
	void)
{
	if (!game_engine_shadowrun_slayer_shop())
		return;
	csmemset(shadowrun_globals.players, 0, sizeof(shadowrun_globals.players));
	shadowrun_network_reset();
	shadowrun_mode_log("shop: %s with the shop: start $0, a pistol, no grenades and nothing on the map; "
		"a kill $%d, a multikill $%d, %d deaths with no kill $%d once",
		game_engine_has_teams() ? "Team Slayer" : "Slayer", SHADOWRUN_SLAYER_KILL_MONEY,
		SHADOWRUN_SLAYER_MULTIKILL_MONEY, SHADOWRUN_SLAYER_DEATHS, SHADOWRUN_SLAYER_DEATHS_MONEY);
}

void game_engine_shadowrun_slayer_player_added(
	long player_index)
{
	struct shadowrun_player *player = game_engine_shadowrun_slayer_shop() ? shadowrun_player_get(player_index) : NULL;

	if (player)
		csmemset(player, 0, sizeof(*player));
}

void game_engine_shadowrun_slayer_killed(
	long killing_player_index,
	long dead_player_index,
	boolean friendly_fire)
{
	struct shadowrun_player *dead;
	struct shadowrun_player *killer;

	if (!game_engine_shadowrun_slayer_shop() || network_game_distributed_client())
		return;
	dead = shadowrun_player_get(dead_player_index);
	killer = killing_player_index != dead_player_index ? shadowrun_player_get(killing_player_index) : NULL;
	if (killer && !friendly_fire && player_try_and_get(killing_player_index))
	{
		/* (Halo's statistics have counted this kill: more than one is a
		multikill under way) */
		boolean multikill = player_get(killing_player_index)->statistics.multiple_kills > 1;
		long pay = multikill ? SHADOWRUN_SLAYER_MULTIKILL_MONEY : SHADOWRUN_SLAYER_KILL_MONEY;

		killer->money += pay;
		killer->kills++;
		killer->deaths_without_kill = 0;
		killer->deaths_paid = FALSE;
		shadowrun_mode_log("shop: player %08lX killed player %08lX: $%ld%s, has $%ld", (unsigned long)killing_player_index,
			(unsigned long)dead_player_index, pay, multikill ? " (a multikill)" : "", killer->money);
	}
	if (dead)
	{
		dead->deaths++;
		dead->deaths_without_kill++;
		if (dead->deaths_without_kill >= SHADOWRUN_SLAYER_DEATHS && !dead->deaths_paid)
		{
			dead->deaths_paid = TRUE;
			dead->money += SHADOWRUN_SLAYER_DEATHS_MONEY;
			shadowrun_mode_log("shop: player %08lX died %ld times with no kill: $%d, has $%ld", (unsigned long)dead_player_index,
				dead->deaths_without_kill, SHADOWRUN_SLAYER_DEATHS_MONEY, dead->money);
		}
	}
}

/* port: what a Shadowrun game's listing says it plays to: the rounds to
win, its map's once it runs, the prototypes' 7 in its lobby */
long game_engine_shadowrun_listed_rounds_to_win(
	void)
{
	return game_engine_shadowrun_running() ? shadowrun_globals.settings.rounds_to_win :
		shadowrun_default_settings.rounds_to_win;
}

/* port: the rounds a team needs to win the game (its globals' 0x98), 0
without its game type: what a listing says it plays to, the variant's
score being unused */
long game_engine_shadowrun_rounds_to_win(
	void)
{
	return game_engine_shadowrun_running() ? shadowrun_globals.settings.rounds_to_win : 0;
}

long game_engine_shadowrun_money(
	long player_index)
{
	struct shadowrun_player *player = game_engine_shadowrun_shop() ? shadowrun_player_get(player_index) : NULL;

	return player ? player->money : 0;
}

void game_engine_shadowrun_set_money(
	long player_index,
	long money)
{
	struct shadowrun_player *player = game_engine_shadowrun_shop() ? shadowrun_player_get(player_index) : NULL;

	if (player)
		player->money = money;
}

long game_engine_shadowrun_magic_kills(
	long player_index)
{
	struct shadowrun_player *player = game_engine_shadowrun_shop() ? shadowrun_player_get(player_index) : NULL;

	return player ? player->magic_kills : 0;
}

boolean game_engine_shadowrun_menus_held(
	void)
{
	return game_engine_shadowrun_running() && (shadowrun_globals.buy_phase || shadowrun_globals.between_rounds);
}

boolean game_engine_shadowrun_resurrect(
	long player_index,
	real_point3d const *position)
{
	struct shadowrun_player *round_player = game_engine_shadowrun_running() ? shadowrun_player_get(player_index) : NULL;

	/* (a player who left stays gone: its body is not used up) */
	if (!round_player || player_get(player_index)->quit_out_of_game)
		return FALSE;
	round_player->resurrected = TRUE;
	round_player->resurrect_position = *position;
	player_get(player_index)->respawn_timer = 0;
	return TRUE;
}

/* port: the time the HUD's round clock counts from: this machine's game
time on the host (and in a game of its own); on a network client, the
host's, as the phases' start times are: the host's latest tick it has heard
and half the way back (network_distributed.c). A client's own clock can
run ahead of the host's (a slow host, long frames), and its round clock ran
out while the host's had a minute left (Punny's v0.2 test report). Without
a word from the host yet, its own */
static long game_engine_shadowrun_hud_time(
	void)
{
	extern long distributed_latest_host_time(void);
	extern real distributed_own_round_trip_ticks(void);
	long host_time;

	if (!network_game_distributed_client())
		return game_time_get();
	host_time = distributed_latest_host_time();
	if (host_time == NONE)
		return game_time_get();
	return host_time + (long)(distributed_own_round_trip_ticks() * 0.5f);
}

boolean game_engine_shadowrun_hud_state(
	long player_index,
	struct shadowrun_hud_state *state)
{
	struct shadowrun_player *round_player = game_engine_shadowrun_running() ? shadowrun_player_get(player_index) : NULL;
	struct shadowrun_settings const *settings = &shadowrun_globals.settings;
	long end;

	if (!round_player)
		return FALSE;
	csmemset(state, 0, sizeof(*state));
	if (shadowrun_globals.buy_phase)
	{
		state->phase = 1;
		end = shadowrun_globals.phase_start_time + settings->buy_seconds * TICKS_PER_SECOND;
	}
	else if (shadowrun_globals.between_rounds)
	{
		state->phase = 2;
		end = shadowrun_globals.phase_start_time + settings->between_rounds_seconds * TICKS_PER_SECOND;
	}
	else if (shadowrun_globals.overtime)
	{
		/* (the 2005 build's overtime: its HUD counts it down, 0xA0E63) */
		end = shadowrun_globals.overtime_start_time + shadowrun_globals.overtime_ticks;
	}
	else
	{
		end = shadowrun_globals.round_start_time + settings->round_seconds * TICKS_PER_SECOND;
	}
	state->ticks_left = end - game_engine_shadowrun_hud_time();
	state->overtime = state->phase == 0 && shadowrun_globals.overtime;
	state->artifact_taken = shadowrun_globals.artifact_taken;
	state->capturing = shadowrun_globals.capturing;
	state->capture_ticks = shadowrun_globals.capture_ticks;
	state->last_survivor = round_player->last_survivor;
	/* (its flag is worked out in every phase, false outside a round's;
	this update's stops early outside one, so it is read in one only) */
	state->zombie = state->phase == 0 && round_player->zombie;
	state->lives = shadowrun_globals.team_lives[shadowrun_team(player_get(player_index)->team_index)] + 1;
	/* port: the objective markers, our own code after HCH's Team HUD 2 and
	Punny88's notes on it (learned from HCH's patched builds, so HCH's
	behavior, not FASA's). The attackers (the artifact's other team) see
	the artifact, and while one of them carries it, the delivery points.
	The defenders see it loose or carried (on its carrier), not at home;
	HCH shows them that only in the reversed game. Each 0.44 world units
	up, as HCH's HUD lifts it. Not between rounds or after a capture */
	if (state->phase == 0 && !shadowrun_globals.capturing)
	{
		long viewer_team = shadowrun_team(player_get(player_index)->team_index);
		long artifact;

		for (artifact = 0; artifact < MAXIMUM_SHADOWRUN_ARTIFACTS; artifact++)
		{
			long weapon_index = shadowrun_globals.artifacts[artifact];
			struct weapon_datum *weapon;
			long carrier;
			boolean defender;
			real_point3d position;

			if (weapon_index == NONE || !object_try_and_get_and_verify_type(weapon_index, _object_mask_weapon))
				continue;
			weapon = weapon_get(weapon_index);
			defender = shadowrun_team(weapon->object.owner_team_index) == viewer_team;
			carrier = ctf_find_flag_carrier(weapon_index);
			if (!defender && carrier != NONE)
			{
				long point;

				for (point = 0; point < MAXIMUM_SHADOWRUN_ARTIFACTS && state->objective_count < NUMBEROF(state->objectives); point++)
				{
					if (!shadowrun_globals.capture_points[point])
						continue;
					state->objectives[state->objective_count].position = shadowrun_globals.capture_points[point]->position;
					state->objectives[state->objective_count].position.z += 0.44f;
					state->objectives[state->objective_count++].kind = _shadowrun_objective_delivery;
				}
				continue;
			}
			if (state->objective_count >= NUMBEROF(state->objectives) ||
				(defender && carrier == NONE && !TEST_FLAG(weapon->weapon.flags, _shadowrun_artifact_taken_bit)))
			{
				continue;
			}
			if (carrier != NONE && player_get(carrier)->unit_index != NONE)
				object_get_origin(player_get(carrier)->unit_index, &position);
			else
				item_get_position_even_if_in_inventory(weapon_index, &position);
			position.z += carrier != NONE ? 0.44f + 0.7f : 0.44f;
			state->objectives[state->objective_count].position = position;
			state->objectives[state->objective_count++].kind = carrier != NONE ? _shadowrun_objective_carrier :
				_shadowrun_objective_loose;
		}
	}
	return TRUE;
}

/* (shadowrun_network.c) its round and a player's, as the host sends them
and a client takes them */
void game_engine_shadowrun_network_round(
	struct shadowrun_network_round *round)
{
	csmemset(round, 0, sizeof(*round));
	round->round = shadowrun_globals.round;
	round->team_rounds[0] = shadowrun_globals.team_rounds[0];
	round->team_rounds[1] = shadowrun_globals.team_rounds[1];
	round->team_lives[0] = shadowrun_globals.team_lives[0];
	round->team_lives[1] = shadowrun_globals.team_lives[1];
	round->buy_phase = shadowrun_globals.buy_phase;
	round->between_rounds = shadowrun_globals.between_rounds;
	round->buy_menus_closed = shadowrun_globals.buy_menus_closed;
	round->game_over = shadowrun_globals.game_over;
	round->artifact_taken = shadowrun_globals.artifact_taken;
	round->capturing = shadowrun_globals.capturing;
	round->phase_start_time = shadowrun_globals.phase_start_time;
	round->round_start_time = shadowrun_globals.round_start_time;
	round->capture_ticks = shadowrun_globals.capture_ticks;
}

void game_engine_shadowrun_network_set_round(
	struct shadowrun_network_round const *round)
{
	if (!game_engine_shadowrun_running())
		return;
	if (round->round != shadowrun_globals.round || round->buy_phase != shadowrun_globals.buy_phase ||
		round->between_rounds != shadowrun_globals.between_rounds)
	{
		shadowrun_mode_log("network: round %ld, %s (red %ld blue %ld)", round->round + 1,
			round->buy_phase ? "the buy phase" : round->between_rounds ? "between rounds" : "in play",
			round->team_rounds[0], round->team_rounds[1]);
	}
	shadowrun_globals.round = round->round;
	shadowrun_globals.team_rounds[0] = round->team_rounds[0];
	shadowrun_globals.team_rounds[1] = round->team_rounds[1];
	shadowrun_globals.team_lives[0] = round->team_lives[0];
	shadowrun_globals.team_lives[1] = round->team_lives[1];
	shadowrun_globals.buy_phase = round->buy_phase;
	shadowrun_globals.between_rounds = round->between_rounds;
	shadowrun_globals.buy_menus_closed = round->buy_menus_closed;
	shadowrun_globals.game_over = round->game_over;
	shadowrun_globals.artifact_taken = round->artifact_taken;
	shadowrun_globals.capturing = round->capturing;
	shadowrun_globals.phase_start_time = round->phase_start_time;
	shadowrun_globals.round_start_time = round->round_start_time;
	shadowrun_globals.capture_ticks = round->capture_ticks;
}

boolean game_engine_shadowrun_network_player(
	long player_index,
	struct shadowrun_network_player *player)
{
	struct shadowrun_player *round_player = game_engine_shadowrun_shop() ? shadowrun_player_get(player_index) : NULL;

	if (!round_player)
		return FALSE;
	player->money = round_player->money;
	player->kills = round_player->kills;
	player->magic_kills = round_player->magic_kills;
	player->deaths = round_player->deaths;
	player->death_round = round_player->death_round;
	player->last_survivor = round_player->last_survivor;
	player->zombie = round_player->zombie;
	return TRUE;
}

void game_engine_shadowrun_network_set_player(
	long player_index,
	struct shadowrun_network_player const *player)
{
	struct shadowrun_player *round_player = game_engine_shadowrun_shop() ? shadowrun_player_get(player_index) : NULL;

	if (!round_player)
		return;
	if (round_player->money != player->money)
	{
		shadowrun_mode_log("network: player %08lX's money %ld (was %ld)", (unsigned long)player_index, player->money,
			round_player->money);
	}
	round_player->money = player->money;
	round_player->kills = player->kills;
	round_player->magic_kills = player->magic_kills;
	round_player->deaths = player->deaths;
	round_player->death_round = player->death_round;
	round_player->last_survivor = player->last_survivor;
	round_player->zombie = player->zombie;
}

/* port: a built-in's name, as Bomb's builder gives its own: the server
listing's game type and the lobby show it (none named it: "New game type") */
static void shadowrun_variant_name(
	struct game_variant *variant,
	wchar_t const *name)
{
	csmemset(variant->human_readable_game_description, 0, sizeof(variant->human_readable_game_description));
	ustrncpy(variant->human_readable_game_description, name, NUMBEROF(variant->human_readable_game_description) - 1);
}

/* port: the 2005 build's Assault rather than the 2004 build's ShadowRun:
the variant's first byte (its own union, unused by its game type) */
boolean game_engine_shadowrun_assault(
	void)
{
	struct game_variant const *variant = game_engine_get_variant();

	return variant && variant->game_engine_index == game_engine_shadowrun &&
		((byte const *)&variant->game_engine_variant)[0] != 0;
}

/* port: Shadowrun as HCH's 2005 menus have it (Punny88's notes; the
original 2005 executable's 0xA08E0 has red's flags as the pickups and
blue's as the goals only): Assault's rules with the two ends swapped, red
stealing the artifact from blue's end and bringing it home */
boolean game_engine_shadowrun_reversed(
	void)
{
	struct game_variant const *variant = game_engine_get_variant();

	return variant && variant->game_engine_index == game_engine_shadowrun &&
		((byte const *)&variant->game_engine_variant)[0] == 2;
}

struct game_variant *build_game_variant_shadowrun_reversed(
	struct game_variant *variant)
{
	build_game_variant_shadowrun(variant);
	((byte *)&variant->game_engine_variant)[0] = 2;
	shadowrun_variant_name(variant, L"Shadowrun");
	return variant;
}

/* port: the 2005 build's Assault: its ShadowRun variant with its rules
(the time running out with the artifact out: overtime, then blue's) */
struct game_variant *build_game_variant_shadowrun_assault(
	struct game_variant *variant)
{
	build_game_variant_shadowrun(variant);
	((byte *)&variant->game_engine_variant)[0] = 1;
	shadowrun_variant_name(variant, L"Assault");
	return variant;
}

/* its own executable's default gametype (its first): ShadowRun, teams,
friendly waypoints, no shields, double health, 60-tick respawns */
struct game_variant *build_game_variant_shadowrun(
	struct game_variant *variant)
{
	struct game_variant result = { 0 };

	result.game_engine_index = game_engine_shadowrun;
	SET_FLAG(result.universal_variant.flags, _game_variant_allow_friendly_navpoints_bit, TRUE);
	SET_FLAG(result.universal_variant.flags, _game_variant_no_shields_bit, TRUE);
	result.universal_variant.teams = TRUE;
	result.universal_variant.goal_radar = 2;
	result.universal_variant.respawn_time = 60;
	result.universal_variant.suicide_penalty = 60;
	result.universal_variant.health = 2.0f;
	result.universal_variant.score_to_win = 5;
	result.flags = 1;
	*variant = result;
	shadowrun_variant_name(variant, L"ShadowRun 2004");

	return variant;
}

struct game_engine shadowrun_engine =
{
	"shadowrun",
	game_engine_shadowrun,
	shadowrun_engine_nothing,
	shadowrun_engine_initialize_for_new_map,
	shadowrun_engine_nothing,
	shadowrun_engine_player_added,
	shadowrun_engine_nothing,
	shadowrun_engine_nothing,
	shadowrun_engine_statistics_append,
	shadowrun_engine_handle_message,
	shadowrun_engine_handle_message,
	shadowrun_engine_nothing,
	shadowrun_engine_nothing,
	shadowrun_engine_player_update,
	shadowrun_engine_weapon_update,
	shadowrun_engine_picking_up,
	shadowrun_engine_weapon_dropped,
	shadowrun_engine_update,
	shadowrun_get_score,
	shadowrun_format_player_score,
	shadowrun_format_score_name,
	shadowrun_format_team_name,
	shadowrun_engine_allow_pick_up,
	shadowrun_engine_player_damaged_player,
	shadowrun_engine_player_killed_player,
	shadowrun_engine_format_message,
	shadowrun_engine_starting_location_rating,
	shadowrun_engine_prespawn_player_update,
	NULL,
	NULL,
	NULL,
	shadowrun_engine_test_flag,
	NULL,
	NULL,
	shadowrun_engine_player_may_spawn,
};

/* port: (a test's walk, port/common/modes/shadowrun/game/shadowrun_test_carry.c) the first
capture point's position; FALSE when the map has none */
boolean game_engine_shadowrun_capture_point_position(
	real_point3d *point)
{
	if (!shadowrun_globals.capture_points[0])
		return FALSE;
	*point = shadowrun_globals.capture_points[0]->position;
	return TRUE;
}
