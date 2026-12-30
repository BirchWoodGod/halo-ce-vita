/*
H3_GAMETYPES.C

Halo 3's game types this engine has no game engine of its own for, on a
Halo 3 level: Infection and VIP, played on Team Slayer by the host; Halo 3's
start of a Juggernaut game; and the level's own territories given to
Territories (h2_territories.c).

A game type here is a Team Slayer variant with a mark and a kind in the
variant's bytes past Slayer's three switches (zeros in every other Slayer
variant), so it travels with the variant: the names "infection" and "vip"
of game_engine_get_variant_by_name build them.

Infection (Halo 3's built-in variant: 3 rounds, a quarter of the players
start as zombies, respawn 3 s, 1 point for a zombie killed and 1 for a human
infected, -1 for a suicide or a betrayal):
- the red team is the humans, the blue team the zombies. A second after the
  round starts a quarter of the players (one at least) are made zombies, at
  random; the others are humans.
- a human who dies comes back a zombie. A zombie comes back a zombie.
- a round ends 3 s after the last human is gone; the next starts with
  everyone human again and new zombies. After the third the game ends.
- the points are Team Slayer's: one a kill of the other side, to the killer
  and to the side the killer is on then.
- a zombie has the zombie's traits of the built-in variant (below).
Not from the disc's data: that any death (not only a zombie's kill) infects,
and how the next round's zombies are picked (the variant says "winner";
picked at random here).

VIP (Halo 3's built-in variant: teams, 10 points to win, 1 point for killing
the other team's VIP, respawn 5 s, the next VIP by "next kill"):
- each team has one VIP: a living player picked at random as the game starts
  (the original's lone player is its team's VIP by its 20th update).
- only a kill of the other team's VIP scores. A team whose VIP dies has none
  until one of its players gets a kill, who becomes it; after 10 s without
  one a living player is picked at random.
- each VIP has a nav point on every screen, and the VIP's traits (below).

Juggernaut (Halo 3's built-in variant: a random first juggernaut, 3 s after
the game is without one; killing the juggernaut makes the killer it): this
engine's own Juggernaut waits for the first kill instead, so on a Halo 3
level a living player is picked at random after those 3 s.

The players' traits, as the disc's built-in variants name them (the trait
sets "infection_zombie", "infection_human_last_man", "juggernaut_juggernaut"
and "vip_vip"; everything a set leaves unchanged is left alone):
- a zombie: the energy sword alone, where the level has one, with a battery
  that does not run down; no grenades; picks up no weapon; takes no seat of a
  vehicle; three quarters of gravity.
- the last human: a nav point everyone sees.
- the juggernaut: shields of twice the strength, recharging at half the
  rate; 125 % damage dealt; everyone's speed; takes no seat of a vehicle; a
  nav point everyone sees (the stock game's own).
- a VIP: shields of twice the strength, recharging at half the rate; damage
  resistance 90 % (a ninth more damage taken); the magnum in hand; rides as a
  passenger only; a nav point everyone sees.
Shields of half the rate wait twice as long after a hit before they recharge
(10 s), then rise through normal strength to the role's without a stop, as
measured on the original's VIP and juggernaut. A new body has its role's
full shields; a living player given the role keeps what he has and it rises
from there at once; one who loses the role is cut back to full normal
shields. That a set's weapon is
given to a living player at once is the reading taken here, not measured.
HALO_H3_TRAITS=0: none of these but the zombie's sword.

The built-in variants played by name - Rockets, Elimination, One Flag: a
level's own game engine settings (h3_variants.c) say what each is: its game
type, teams, score to win, respawn times, rounds and their length, its weapon
set and the trait set every player has. The variant carries only which one
it is (a mark past its game type's own bytes); every machine reads the
settings from its own copy of the level as the game starts. A level without
them plays the plain game type.
- every player's trait set: the weapons a body starts with (the multiplayer
  globals' weapon of that name, in place of the usual ones), ammunition that
  does not run out (the reserve stays full; a weapon is still reloaded), and
  what the roles' sets change. A weapon set that takes every weapon off the
  map: none is placed.
- rounds: a round ends when a team (or a player) has the round's score to
  win, or its time is up; then everyone starts again and the next begins.
  After the last the game ends. The scores add up over the rounds.
  One Flag: one team attacks the other's flag; the sides change with the
  round, and a capture ends it.
Not from the files (stand-ins, to be measured on the original): the pause
between two rounds (3 s), that a round's time running out while the flag is
carried waits for the carrier, and that the game's winner is the side with
the most points over all rounds.

HALO_H3_ROUND_SECONDS=N: a round game's rounds N seconds long (a test's).
HALO_H3_GAMETYPES_LOG=1: each change logged. Host authoritative: a client
does none of this but the nav points, the seats refused and its own players'
gravity; it has the VIPs from the host in the Slayer state's target bytes.
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/game_engine_playlist.h"
#include "game/players.h"
#include "interface/hud_messaging.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "cache/cache_files.h"
#include "text/unicode.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "h2_make_state.h"

#include "h2_port.h"
#include "h3_import.h"
#include "h3_saved_files.h"
#include "h3_results.h"
#include "h3_variants.h"
#include "h3_forge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean network_game_distributed_client(void);
boolean halo3_mode_active(void);
boolean h3_level_direct_loaded(void);
boolean h3_level_ctf_stand_parent(short team, float place[3]);
boolean h3_level_ctf_stand_place(short team, boolean asymmetric, float place[3], boolean *own);
/* team_change.c's: a player put on a team by a game type's own rule */
boolean team_change_rules_move(long player_index, short team);
/* h2_territories.c's */
void h2_territories_level_set(char const *map_name, long count, real_point3d const *centers, real const *radii, real const *below,
	real const *above);
void territories_variant_set(struct game_variant *variant, long territory_count, long contest_seconds, long control_seconds);
struct game_variant *build_game_variant_territories(struct game_variant *variant);

enum
{
	/* 'H3GT' */
	H3GT_MAGIC = 0x54473348,
	_h3gt_none = 0,
	_h3gt_infection,
	_h3gt_vip,
	H3GT_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	H3GT_HUMANS = 0,
	H3GT_ZOMBIES = 1,
	H3GT_INFECTION_ROUNDS = 3,
	H3GT_ROUND_START_TICKS = TICKS_PER_SECOND,
	H3GT_ROUND_END_TICKS = 3 * TICKS_PER_SECOND,
	H3GT_ROUND_SETTLE_TICKS = 10,
	H3GT_VIP_START_TICKS = 10,
	H3GT_VIP_WAIT_TICKS = 10 * TICKS_PER_SECOND,
	H3GT_JUGGERNAUT_DELAY_TICKS = 3 * TICKS_PER_SECOND,
	/* a player's role, by the game type */
	_h3gt_role_none = 0,
	_h3gt_role_zombie,
	_h3gt_role_last_human,
	_h3gt_role_juggernaut,
	_h3gt_role_vip,
	/* (a built-in variant's own: who carries the flag, the ball or the bomb; who has just respawned) */
	_h3gt_role_carrier,
	_h3gt_role_respawned,
	NUMBER_OF_H3GT_ROLES,
	/* which seats a role may take */
	_h3gt_vehicles_full = 0,
	_h3gt_vehicles_passenger,
	_h3gt_vehicles_none,
	/* the nav point of Infection's last human (0 and 1 are the VIPs', a team's each) */
	H3GT_GOAL_LAST_HUMAN = 2,
	/* this engine's Juggernaut: the ball type and the trait its juggernaut has */
	H3GT_ODDBALL_JUGGERNAUT = 2,
	/* ... and its "speed with ball" that leaves the speed alone */
	H3GT_ODDBALL_SPEED_NORMAL = 1,
	/* a built-in variant of the level's game engine settings played by name: its mark in the variant ('H3BV') */
	H3GT_BUILTIN_MAGIC = 0x56423348,
	H3GT_BUILTIN_OFFSET = 0x10,
	_h3gt_builtin_none = 0,
	_h3gt_builtin_rockets,
	_h3gt_builtin_elimination,
	_h3gt_builtin_one_flag,
	/* (the rest of the settings' variants: found by the variant's title where its game type's bytes leave no room for the mark) */
	_h3gt_builtin_duel,
	_h3gt_builtin_lowball,
	_h3gt_builtin_ninja_ball,
	_h3gt_builtin_rocketball,
	_h3gt_builtin_tank_flag,
	_h3gt_builtin_attrition_ctf,
	_h3gt_builtin_neutral_assault,
	_h3gt_builtin_one_bomb,
	_h3gt_builtin_attrition_assault,
	_h3gt_builtin_low_ammo_infection,
	_h3gt_builtin_alpha_zombie,
	_h3gt_builtin_hide_and_seek,
	_h3gt_builtin_mosh_pit,
	_h3gt_builtin_land_grab,
	_h3gt_builtin_flag_rally,
	_h3gt_builtin_mad_dash,
	_h3gt_builtin_ninjanaut,
	_h3gt_builtin_one_sided_vip,
	_h3gt_builtin_escort,
	_h3gt_builtin_influential_vip,
	/* (a player's own game variant, imported: h3_import.c, h3_variants_imported_set) */
	_h3gt_builtin_imported,
	NUMBER_OF_H3GT_BUILTINS,
	/* (a stand-in, not from the files: the pause between a round's end and the next round's start) */
	H3GT_ROUND_PAUSE_TICKS = 3 * TICKS_PER_SECOND,
	/* ... and the updates after a round's start in which a dead player is brought back at once */
	H3GT_ROUND_RESPAWN_TICKS = 15,
	/* Halo 3's shields: the delay before they recharge, the ticks a full recharge takes */
	H3GT_SHIELD_DELAY_TICKS = 5 * TICKS_PER_SECOND,
	H3GT_SHIELD_RECHARGE_TICKS = 2 * TICKS_PER_SECOND,
};

/* the least a hit takes from the shields (a fraction of normal strength): a smaller fall is the game letting shields
past normal strength run down */
#define H3GT_SHIELD_HIT 0.002f

/* a role's traits: what the disc's built-in variant changes for it */
struct h3gt_traits
{
	real damage;            /* dealt */
	real resistance;        /* damage taken is divided by it */
	real shield_multiplier;
	real shield_recharge;
	real gravity;
	byte vehicles;
	boolean sword_only;     /* the energy sword alone, never run down, no grenades, no pick-up */
	boolean magnum;         /* the magnum in hand */
	boolean waypoint;       /* a nav point everyone sees */
	/* (a built-in variant's set for every player) the weapons a new body has in place of the usual ones - weapon tags'
	paths, NULL: none -, a reserve of ammunition that stays full, no grenades, no weapon picked up */
	boolean loadout;
	char const *primary;
	char const *secondary;
	boolean infinite_ammo;
	boolean no_grenades;
	boolean no_pick_up;
	/* (a trait set of the level's settings) the walking speed's scale (0: unchanged), no damage taken */
	real speed;
	boolean invulnerable;
};

static struct h3gt_traits const h3gt_role_traits[] =
{
	/* none */       { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, _h3gt_vehicles_full, FALSE, FALSE, FALSE },
	/* zombie */     { 1.0f, 1.0f, 1.0f, 1.0f, 0.75f, _h3gt_vehicles_none, TRUE, FALSE, FALSE },
	/* last human */ { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, _h3gt_vehicles_full, FALSE, FALSE, TRUE },
	/* juggernaut */ { 1.25f, 1.0f, 2.0f, 0.5f, 1.0f, _h3gt_vehicles_none, FALSE, FALSE, TRUE },
	/* VIP */        { 1.0f, 0.9f, 2.0f, 0.5f, 1.0f, _h3gt_vehicles_passenger, FALSE, TRUE, TRUE },
	/* carrier */    { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, _h3gt_vehicles_full, FALSE, FALSE, FALSE },
	/* respawned */  { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, _h3gt_vehicles_full, FALSE, FALSE, FALSE },
};

/* the game type's bytes in the variant, where Slayer's are (Slayer's three
switches first) */
struct h3gt_variant
{
	boolean no_death_bonus;
	boolean no_kill_penalty;
	boolean kill_in_order;
	byte kind;
	unsigned long magic;
};

typedef char verify_h3gt_variant_size[sizeof(struct h3gt_variant) == 8 && sizeof(struct h3gt_variant) <= sizeof(union game_engine_variant) ? 1 : -1];

/* a built-in variant's mark, past the bytes Slayer's, CTF's and King's variants use: which one it is and, once a game
has started with it, the score that wins a round (so the game's own score to win, every round's together, is not
taken for a round's when the variant starts another game) */
struct h3gt_builtin_mark
{
	unsigned long magic;
	byte builtin;
	boolean applied;
	short round_score;
};

typedef char verify_h3gt_builtin_mark_size[H3GT_BUILTIN_OFFSET + sizeof(struct h3gt_builtin_mark) <= sizeof(union game_engine_variant) ? 1 : -1];

static struct game_variant *h3gt_build_infection(struct game_variant *variant);
static struct game_variant *h3gt_build_vip(struct game_variant *variant);
static struct game_variant *h3gt_build_juggernaut(struct game_variant *variant);
static struct game_variant *h3gt_build_territories(struct game_variant *variant);
struct game_variant *build_game_variant_assault(struct game_variant *variant);
struct game_variant *build_game_variant_single_bomb(struct game_variant *variant);
struct game_variant *build_game_variant_neutral_bomb(struct game_variant *variant);
boolean assault_variant(struct game_variant const *variant);
boolean territories_variant(struct game_variant const *variant);

/* the built-in variants played by name: the name a game is asked for by, the game's title, the settings' variant
(its type and its name there), and the stock game type it is played on (the last, a player's imported variant, is
filled when it is named) */
static struct
{
	char const *name;
	wchar_t const *title;
	short type;
	char const *settings_name;
	struct game_variant *(*build)(struct game_variant *variant);
	/* (what the variant shows before its game starts, where no level's settings have been read yet: the score that
	wins a round and the respawn time, as Halo 3's variants have them) */
	short round_score;
	short respawn_seconds;
} h3gt_builtins[NUMBER_OF_H3GT_BUILTINS] =
{
	{ NULL, NULL, 0, NULL, NULL, 0, 0 },
	{ "rockets", L"Rockets", _h3_variant_slayer, "rockets", build_game_variant_slayer, 25, 5 },
	{ "elimination", L"Elimination", _h3_variant_slayer, "elimination", build_game_variant_team_slayer, 5, 15 },
	{ "one_flag", L"One Flag", _h3_variant_ctf, "one_flag", build_game_variant_ctf, 1, 10 },
	/* (the titles are this engine's words for the settings' names, 11 letters at most) */
	{ "duel", L"Duel", _h3_variant_slayer, "duel", build_game_variant_slayer, 10, 5 },
	{ "lowball", L"Lowball", _h3_variant_oddball, "lowball", build_game_variant_team_oddball, 0, 10 },
	{ "ninja_ball", L"Ninjaball", _h3_variant_oddball, "ninja_ball", build_game_variant_oddball, 0, 5 },
	{ "rocketball", L"Rocketball", _h3_variant_oddball, "rocketball", build_game_variant_oddball, 0, 5 },
	{ "tank_flag", L"Tank Flag", _h3_variant_ctf, "tank_flag", build_game_variant_ctf, 3, 10 },
	{ "attrition_ctf", L"Attrit. CTF", _h3_variant_ctf, "attrition_ctf", build_game_variant_ctf, 3, 60 },
	{ "neutral_assault", L"NeutralBomb", _h3_variant_assault, "neutral_assault", build_game_variant_neutral_bomb, 0, 10 },
	{ "one_bomb", L"One Bomb", _h3_variant_assault, "one_bomb", build_game_variant_single_bomb, 0, 10 },
	{ "attrition_assault", L"Attrit Bomb", _h3_variant_assault, "attrition_assault", build_game_variant_assault, 0, 60 },
	{ "low_ammo_infection", L"Low Ammo", _h3_variant_infection, "low_ammo_infection", h3gt_build_infection, 0, 3 },
	{ "alpha_zombie", L"AlphaZombie", _h3_variant_infection, "alpha_zombie", h3gt_build_infection, 0, 3 },
	{ "hide_and_seek", L"Hide + Seek", _h3_variant_infection, "hide_and_seek", h3gt_build_infection, 0, 3 },
	{ "mosh_pit", L"Mosh Pit", _h3_variant_king, "mosh_pit", build_game_variant_king, 0, 3 },
	{ "land_grab", L"Land Grab", _h3_variant_territories, "land_grab", h3gt_build_territories, 0, 10 },
	{ "flag_rally", L"Flag Rally", _h3_variant_territories, "flag_rally", h3gt_build_territories, 0, 10 },
	{ "mad_dash", L"Mad Dash", _h3_variant_juggernaut, "mad_dash", h3gt_build_juggernaut, 5, 5 },
	{ "ninjanaut", L"Ninjanaut", _h3_variant_juggernaut, "ninjanaut", h3gt_build_juggernaut, 10, 5 },
	{ "one_sided_vip", L"1 Sided VIP", _h3_variant_vip, "one_sided_vip", h3gt_build_vip, 0, 10 },
	{ "escort", L"Escort", _h3_variant_vip, "escort", h3gt_build_vip, 0, 10 },
	{ "influential_vip", L"Influen VIP", _h3_variant_vip, "influential_vip", h3gt_build_vip, 10, 5 },
	{ NULL, NULL, 0, NULL, NULL, 0, 0 },
};

/* (the imported variant's entry: the name it was asked for by - its file's, with ".mpvr" -, its settings' name, its
title) */
static char h3gt_imported_name[96];
static char h3gt_imported_settings[H3_VARIANT_NAME_SIZE];
static wchar_t h3gt_imported_title[12];

static struct
{
	/* the game the state is of (its time: one that went back is a new game) */
	long last_tick;
	/* Infection */
	long round;
	boolean assigned;
	long round_start_tick;
	long assigned_tick;
	long round_end_tick;
	boolean infect[H3GT_PLAYERS];
	long armed_unit[H3GT_PLAYERS];
	boolean over;
	/* VIP: each team's (NONE: none), the tick it lost one, a player whose kill makes them the next */
	long vip[2];
	boolean vip_died[2];
	long vip_lost_tick[2];
	long vip_next[2];
	/* Juggernaut: the tick the game was first seen without one */
	long juggernaut_none_tick;
	/* the traits: each player's role as last seen, and the unit and shield it was last worked on */
	byte role[H3GT_PLAYERS];
	long trait_unit[H3GT_PLAYERS];
	real trait_shield[H3GT_PLAYERS];
	/* (a role's own weapon being put in its hands: not a pick-up) */
	boolean giving;
	/* ... and the ticks left before shields past normal strength recharge (the recharge delay, from the last hit) */
	long trait_delay[H3GT_PLAYERS];
	/* a built-in variant: the one the game started as (its settings read: h3_gametypes_builtin_apply), every player's
	traits, and its rounds - the round (from 1), the tick it began, each side's score then, the tick its end was seen
	(NONE: it runs), the tick until which the dead come back at once, whether the last is over */
	long builtin;
	struct h3_variant_settings builtin_settings;
	struct h3gt_traits builtin_traits;
	char builtin_weapons[2][128];
	/* ... its roles' trait sets, where the settings name one (known), each with its weapons' paths; the ticks a
	player has the respawn's set, and the tick each player's body was first seen */
	struct h3gt_traits builtin_role_traits[NUMBER_OF_H3GT_ROLES];
	boolean builtin_role_known[NUMBER_OF_H3GT_ROLES];
	char builtin_role_weapons[NUMBER_OF_H3GT_ROLES][2][128];
	long respawn_traits_ticks;
	long body_tick[H3GT_PLAYERS];
	long body_unit[H3GT_PLAYERS];
	/* ... and the weapon and vehicle sets played (a test's may stand in for the settings') */
	char weapon_set[H3_VARIANT_NAME_SIZE];
	char vehicle_set[H3_VARIANT_NAME_SIZE];
	long set_logged;
	long builtin_round;
	long builtin_round_start_tick;
	long round_base[H3GT_PLAYERS];
	long builtin_round_end_tick;
	long round_respawn_tick;
	long round_ticks;
	boolean rounds_over;
	boolean ctf_cut;
	/* the level's territories */
	long territory_count;
	real_point3d territory_centers[MAXIMUM_TERRITORIES];
	real territory_radii[MAXIMUM_TERRITORIES];
	real territory_below[MAXIMUM_TERRITORIES];
	real territory_above[MAXIMUM_TERRITORIES];
	char territory_map[64];
} h3gt = { .vip = { NONE, NONE }, .vip_next = { NONE, NONE }, .juggernaut_none_tick = NONE };
/* (a dedicated server's kept level brings back the level's territories: h2_make_state.h) */
H2_MAKE_STATE_FIELDS(h3gt, territory_count, territory_map);

static boolean h3gt_traits_on(void)
{
	static int off = -1;

	if (off < 0)
		off = getenv("HALO_H3_TRAITS") && !atoi(getenv("HALO_H3_TRAITS"));
	return !off;
}

static boolean h3gt_log(void)
{
	static int log = -1;

	if (log < 0)
		log = getenv("HALO_H3_GAMETYPES_LOG") && atoi(getenv("HALO_H3_GAMETYPES_LOG"));
	return log > 0;
}

/* ---------- the variants */

static long h3gt_kind_of(struct game_variant const *variant)
{
	struct h3gt_variant settings;

	if (!variant || variant->game_engine_index != game_engine_slayer || !variant->universal_variant.teams)
		return _h3gt_none;
	memcpy(&settings, &variant->game_engine_variant, sizeof(settings));
	return settings.magic == H3GT_MAGIC && (settings.kind == _h3gt_infection || settings.kind == _h3gt_vip) ? settings.kind : _h3gt_none;
}

static long h3gt_kind(void)
{
	return game_engine_running() ? h3gt_kind_of(game_engine_get_variant()) : _h3gt_none;
}

/* whether a variant's game type leaves room for a built-in variant's mark past its own bytes: Slayer's (Infection
and VIP are played on it), CTF's own and King's (Territories is played on it); not Oddball's, nor Assault's on CTF */
static boolean h3gt_mark_fits(struct game_variant const *variant)
{
	return variant->game_engine_index == game_engine_slayer || variant->game_engine_index == game_engine_king ||
		(variant->game_engine_index == game_engine_ctf && !assault_variant(variant));
}

/* the built-in variant a variant is marked as (_h3gt_builtin_none: none) */
static long h3gt_builtin_of(struct game_variant const *variant)
{
	struct h3gt_builtin_mark mark;
	long builtin;

	if (!variant)
		return _h3gt_builtin_none;
	if (h3gt_mark_fits(variant))
	{
		memcpy(&mark, (byte const *)&variant->game_engine_variant + H3GT_BUILTIN_OFFSET, sizeof(mark));
		return mark.magic == H3GT_BUILTIN_MAGIC && mark.builtin > _h3gt_builtin_none && mark.builtin < NUMBER_OF_H3GT_BUILTINS ?
			mark.builtin : _h3gt_builtin_none;
	}
	/* (Oddball's and Assault's bytes fill the variant: by its title, in Halo 3 mode) */
	for (builtin = _h3gt_builtin_one_flag + 1; builtin < NUMBER_OF_H3GT_BUILTINS && halo3_mode_active(); builtin++)
	{
		wchar_t const *title = h3gt_builtins[builtin].title;
		short k;

		if (!title)
			continue;
		for (k = 0; k < (short)NUMBEROF(variant->human_readable_game_description) && title[k] == variant->human_readable_game_description[k] && title[k]; k++)
			;
		if (k < (short)NUMBEROF(variant->human_readable_game_description) && !title[k] && !variant->human_readable_game_description[k])
			return builtin;
	}
	return _h3gt_builtin_none;
}

/* the built-in variant the running game was started as, its settings read from the level */
static long h3gt_builtin(void)
{
	long builtin = game_engine_running() && h3_level_direct_loaded() ? h3gt_builtin_of(game_engine_get_variant()) : _h3gt_builtin_none;

	return builtin != _h3gt_builtin_none && builtin == h3gt.builtin ? builtin : _h3gt_builtin_none;
}

/* (forge_halo3.inc) whether the game played has symmetric rules, as Halo 3's game variants say: One Flag, One Bomb,
Infection, Juggernaut and one-sided VIP games are asymmetric, every other game symmetric. A Halo 3 map variant's object
for symmetric games only is left out of an asymmetric game, and one for asymmetric games only out of a symmetric one.
From summers-aaron/halo-3 game/game_options.cpp c_game_variant::get_rules_are_symmetric */
int h3_gametypes_rules_symmetric(void)
{
	struct game_variant const *variant = game_engine_running() ? game_engine_get_variant() : NULL;
	long builtin = h3gt_builtin();

	if (!variant || !h3_level_direct_loaded())
		return TRUE;
	if (builtin != _h3gt_builtin_none)
	{
		short type = h3gt_builtins[builtin].type;

		if (type == _h3_variant_infection || type == _h3_variant_juggernaut || builtin == _h3gt_builtin_one_flag ||
			builtin == _h3gt_builtin_one_bomb || builtin == _h3gt_builtin_one_sided_vip)
		{
			return FALSE;
		}
	}
	return !(variant->game_engine_index == game_engine_ctf && variant->game_engine_variant.ctf.single_flag_time > 0);
}

static void h3gt_builtin_build(struct game_variant *variant, long builtin)
{
	struct game_variant result;
	struct h3gt_builtin_mark mark;
	struct h3_variant_settings const *settings = h3_variants_find(h3gt_builtins[builtin].type, h3gt_builtins[builtin].settings_name);

	h3gt_builtins[builtin].build(&result);
	/* (the network game's variant is what the game list, the lobby's card and a joining machine show before the game:
	the variant's own score to win - a round's - and respawn time from the moment it is named, not the stock game
	type's (a Rockets game said Slayer's 15). The last level's settings where one was read, else the table's. The
	game's start takes the score as the round's, as it does one the lobby set) */
	if ((settings && settings->score_to_win > 0) || h3gt_builtins[builtin].round_score > 0)
		result.universal_variant.score_to_win = settings && settings->score_to_win > 0 ? settings->score_to_win : h3gt_builtins[builtin].round_score;
	result.universal_variant.respawn_time = (settings ? settings->respawn_seconds : h3gt_builtins[builtin].respawn_seconds) * TICKS_PER_SECOND;
	csmemset(result.human_readable_game_description, 0, sizeof(result.human_readable_game_description));
	ustrncpy(result.human_readable_game_description, h3gt_builtins[builtin].title, NUMBEROF(result.human_readable_game_description) - 1);
	csmemset(&mark, 0, sizeof(mark));
	mark.magic = H3GT_BUILTIN_MAGIC;
	mark.builtin = (byte)builtin;
	if (h3gt_mark_fits(&result))
		memcpy((byte *)&result.game_engine_variant + H3GT_BUILTIN_OFFSET, &mark, sizeof(mark));
	*variant = result;
}

static void h3gt_build(struct game_variant *variant, long kind)
{
	struct game_variant result;
	struct h3gt_variant settings;

	build_game_variant_team_slayer(&result);
	ustrncpy(result.human_readable_game_description, kind == _h3gt_infection ? L"Infection" : L"VIP",
		NUMBEROF(result.human_readable_game_description) - 1);
	csmemset(&settings, 0, sizeof(settings));
	/* (Halo 3 has no faster dead players or slower killers) */
	settings.no_death_bonus = TRUE;
	settings.no_kill_penalty = TRUE;
	settings.kind = (byte)kind;
	settings.magic = H3GT_MAGIC;
	csmemset(&result.game_engine_variant, 0, sizeof(result.game_engine_variant));
	memcpy(&result.game_engine_variant, &settings, sizeof(settings));
	if (kind == _h3gt_infection)
	{
		/* (the rounds end the game, not the score) */
		result.universal_variant.score_to_win = 1000;
		result.universal_variant.respawn_time = 3 * TICKS_PER_SECOND;
		result.universal_variant.suicide_penalty = 5 * TICKS_PER_SECOND;
	}
	else
	{
		result.universal_variant.score_to_win = 10;
		result.universal_variant.respawn_time = 5 * TICKS_PER_SECOND;
		result.universal_variant.suicide_penalty = 10 * TICKS_PER_SECOND;
	}
	*variant = result;
}

static struct game_variant *h3gt_build_infection(struct game_variant *variant)
{
	h3gt_build(variant, _h3gt_infection);
	return variant;
}

static struct game_variant *h3gt_build_vip(struct game_variant *variant)
{
	h3gt_build(variant, _h3gt_vip);
	return variant;
}

/* (Halo 3's Juggernaut and Territories, as h3_gametypes_variant_by_name builds them) */
static struct game_variant *h3gt_build_juggernaut(struct game_variant *variant)
{
	build_game_variant_juggernaut(variant);
	variant->universal_variant.suicide_penalty = 10 * TICKS_PER_SECOND;
	if (h3gt_traits_on())
		variant->game_engine_variant.oddball.speed_with_ball = H3GT_ODDBALL_SPEED_NORMAL;
	return variant;
}

static struct game_variant *h3gt_build_territories(struct game_variant *variant)
{
	build_game_variant_territories(variant);
	territories_variant_set(variant, MAXIMUM_TERRITORIES, 30, 30);
	variant->universal_variant.suicide_penalty = 10 * TICKS_PER_SECOND;
	return variant;
}

/* a player's imported game variant of that name (h3_import.c: its file in the imported game variants' folder, or a
path) made the imported built-in entry: its settings the file's (h3_variants_imported_set), played on the stock game
type of its game engine */
static void h3gt_imported_find(char const *name)
{
	struct h3sf_game_variant *file = malloc(sizeof(*file));
	char stem[H3_VARIANT_NAME_SIZE], why[H3SF_WHY_SIZE];
	struct h3_variant_settings const *settings;
	short k;

	if (!file)
		return;
	if (!h3_import_game_variant_find(name, file, stem, sizeof(stem), why, sizeof(why)))
	{
		if (why[0])
			platform_log("h3 gametypes: the imported game variant %s is not played: %s", name, why);
		free(file);
		return;
	}
	if (!h3_variants_imported_set(stem, file))
	{
		platform_log("h3 gametypes: the imported game variant %s is a Forge variant: no game type to play", name);
		free(file);
		return;
	}
	settings = h3_variants_find(h3_variants_imported_settings_type(), stem);
	snprintf(h3gt_imported_name, sizeof(h3gt_imported_name), "%s", name);
	snprintf(h3gt_imported_settings, sizeof(h3gt_imported_settings), "%s", stem);
	csmemset(h3gt_imported_title, 0, sizeof(h3gt_imported_title));
	for (k = 0; k < (short)NUMBEROF(h3gt_imported_title) - 1 && k < H3SF_NAME_LENGTH && file->metadata.name[k]; k++)
		h3gt_imported_title[k] = (wchar_t)file->metadata.name[k];
	if (!h3gt_imported_title[0])
		ustrncpy(h3gt_imported_title, L"Imported", NUMBEROF(h3gt_imported_title) - 1);
	h3gt_builtins[_h3gt_builtin_imported].name = h3gt_imported_name;
	h3gt_builtins[_h3gt_builtin_imported].title = h3gt_imported_title;
	h3gt_builtins[_h3gt_builtin_imported].settings_name = h3gt_imported_settings;
	h3gt_builtins[_h3gt_builtin_imported].type = settings ? settings->type : _h3_variant_slayer;
	h3gt_builtins[_h3gt_builtin_imported].round_score = settings && settings->score_to_win > 0 ? settings->score_to_win : 0;
	h3gt_builtins[_h3gt_builtin_imported].respawn_seconds = settings ? settings->respawn_seconds : 5;
	switch (h3gt_builtins[_h3gt_builtin_imported].type)
	{
	case _h3_variant_slayer:
		h3gt_builtins[_h3gt_builtin_imported].build = settings && settings->teams ? build_game_variant_team_slayer : build_game_variant_slayer;
		break;
	case _h3_variant_oddball:
		h3gt_builtins[_h3gt_builtin_imported].build = settings && settings->teams ? build_game_variant_team_oddball : build_game_variant_oddball;
		break;
	case _h3_variant_king:
		h3gt_builtins[_h3gt_builtin_imported].build = settings && settings->teams ? build_game_variant_team_king : build_game_variant_king;
		break;
	case _h3_variant_ctf:
		h3gt_builtins[_h3gt_builtin_imported].build = build_game_variant_ctf;
		break;
	case _h3_variant_assault:
		/* (the file's game type: 0 multiple bombs, 1 one bomb, 2 a neutral bomb) */
		h3gt_builtins[_h3gt_builtin_imported].build = file->settings[1] == 1 ? build_game_variant_single_bomb : file->settings[1] == 2 ?
			build_game_variant_neutral_bomb : build_game_variant_assault;
		break;
	case _h3_variant_infection:
		h3gt_builtins[_h3gt_builtin_imported].build = h3gt_build_infection;
		break;
	case _h3_variant_territories:
		h3gt_builtins[_h3gt_builtin_imported].build = h3gt_build_territories;
		break;
	case _h3_variant_juggernaut:
		h3gt_builtins[_h3gt_builtin_imported].build = h3gt_build_juggernaut;
		break;
	default:
		h3gt_builtins[_h3gt_builtin_imported].build = h3gt_build_vip;
		break;
	}
	platform_log("h3 gametypes: the imported game variant \"%s\" (%s) is played as %s", stem, name,
		h3gt_builtins[_h3gt_builtin_imported].type == _h3_variant_slayer ? "Slayer" : h3gt_builtins[_h3gt_builtin_imported].type == _h3_variant_ctf ?
		"Capture the Flag" : h3gt_builtins[_h3gt_builtin_imported].type == _h3_variant_oddball ? "Oddball" :
		h3gt_builtins[_h3gt_builtin_imported].type == _h3_variant_king ? "King of the Hill" : h3gt_builtins[_h3gt_builtin_imported].type ==
		_h3_variant_assault ? "Assault" : h3gt_builtins[_h3gt_builtin_imported].type == _h3_variant_infection ? "Infection" :
		h3gt_builtins[_h3gt_builtin_imported].type == _h3_variant_territories ? "Territories" : h3gt_builtins[_h3gt_builtin_imported].type ==
		_h3_variant_juggernaut ? "Juggernaut" : "VIP");
	free(file);
}

/* (game_engine_get_variant_by_name) Halo 3's game types by name; and on a
Halo 3 game this engine's Juggernaut and Territories with Halo 3's times */
boolean h3_gametypes_variant_by_name(char const *name, struct game_variant *variant)
{
	long builtin;

	if (!name || !variant)
		return FALSE;
	/* (a player's own imported game variant by its name, in Halo 3 mode: played as one more built-in variant) */
	if (halo3_mode_active())
		h3gt_imported_find(name);
	/* (Halo 3's built-in variants by name, in Halo 3 mode: "elimination" is Halo 3's there, this engine's elsewhere) */
	for (builtin = _h3gt_builtin_none + 1; builtin < NUMBER_OF_H3GT_BUILTINS && halo3_mode_active(); builtin++)
	{
		if (h3gt_builtins[builtin].name && !strcmp(name, h3gt_builtins[builtin].name))
		{
			h3gt_builtin_build(variant, builtin);
			return TRUE;
		}
	}
	if (!strcmp(name, "infection"))
		h3gt_build(variant, _h3gt_infection);
	else if (!strcmp(name, "vip"))
		h3gt_build(variant, _h3gt_vip);
	else if (!strcmp(name, "juggernaut") && halo3_mode_active())
	{
		/* (Halo 3's: 10 points, respawn 5 s, a suicide 10 s more; its juggernaut runs at everyone's speed - this
		engine's is slowed to three quarters) */
		h3gt_build_juggernaut(variant);
	}
	else if (!strcmp(name, "territories") && halo3_mode_active())
	{
		/* (Halo 3's: every territory of the map, 30 s to take one, respawn 10 s, a suicide 10 s more; the score is this
		engine's - a second for each territory held each second, to 5 minutes) */
		h3gt_build_territories(variant);
	}
	else
	{
		/* (a stock game type named in Halo 3 mode: Halo 3's score to win and respawn times from now - h3_gameplay.c;
		in Halo 2 mode, MCC's Halo 2 ones - h2_rules.c) */
		void h3_gameplay_variant_named(struct game_variant *variant);
		void h2_rules_variant_named(struct game_variant *variant);

		h3_gameplay_variant_named(variant);
		h2_rules_variant_named(variant);
		return FALSE;
	}
	return TRUE;
}

/* whether a variant is this engine's Juggernaut: Oddball with its third ball type (game_engine_oddball.c) */
static boolean h3gt_juggernaut(struct game_variant const *variant)
{
	enum { BALL_TYPE_JUGGERNAUT = 2 };

	return variant->game_engine_index == game_engine_oddball &&
		variant->game_engine_variant.oddball.oddball_ball_type == BALL_TYPE_JUGGERNAUT;
}

/* (h3_net.c, the lobby's game) the name of a game type played on another's game engine; NULL: the engine's own */
char const *h3_gametypes_variant_name(struct game_variant const *variant)
{
	if (!variant)
		return NULL;
	if (h3gt_builtin_of(variant) != _h3gt_builtin_none)
		return h3gt_builtins[h3gt_builtin_of(variant)].name;
	switch (h3gt_kind_of(variant))
	{
	case _h3gt_infection: return "infection";
	case _h3gt_vip: return "vip";
	}
	if (territories_variant(variant))
		return "territories";
	if (assault_variant(variant))
		return "bomb";
	if (h3gt_juggernaut(variant))
		return "juggernaut";
	return NULL;
}

/* (h3_online.c, presence) the game type now played, as Halo 3's rich presence named its game engines: slayer, ctf,
oddball, koth, juggernaut, infection, vip, territories, assault; "" none */
char const *h3_gametypes_presence_key(void)
{
	struct game_variant const *variant = game_engine_running() ? game_engine_get_variant() : NULL;

	if (!variant)
		return "";
	if (territories_variant(variant))
		return "territories";
	if (assault_variant(variant))
		return "assault";
	switch (h3gt_kind_of(variant))
	{
	case _h3gt_infection: return "infection";
	case _h3gt_vip: return "vip";
	}
	if (h3gt_juggernaut(variant))
		return "juggernaut";
	switch (variant->game_engine_index)
	{
	case game_engine_ctf: return "ctf";
	case game_engine_slayer: return "slayer";
	case game_engine_oddball: return "oddball";
	case game_engine_king: return "koth";
	}
	return "";
}

/* ---------- the players */

static boolean h3gt_host(void)
{
	return !network_game_distributed_client();
}

static long h3gt_absolute(long player_index)
{
	long absolute = player_index == NONE ? NONE : DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

	return absolute >= 0 && absolute < H3GT_PLAYERS ? absolute : NONE;
}

static boolean h3gt_living(struct player_datum const *player)
{
	struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;

	return unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
}

/* the players in the game (not quit), of a team (NONE: any), living only or not */
static long h3gt_players(long *out, long maximum, long team, boolean living)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long count = 0;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->quit_out_of_game || (team != NONE && player->team_index != team) || (living && !h3gt_living(player)))
			continue;
		if (count < maximum)
			out[count] = iterator.datum_index;
		count++;
	}
	return MIN(count, maximum);
}

static void h3gt_tell_all(wchar_t const *text)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->local_player_index != NONE)
			hud_print_message(player->local_player_index, text);
	}
}

static void h3gt_new_game(void)
{
	long k;

	h3gt.round = 0;
	h3gt.assigned = FALSE;
	h3gt.round_start_tick = 0;
	h3gt.round_end_tick = NONE;
	h3gt.over = FALSE;
	csmemset(h3gt.infect, 0, sizeof(h3gt.infect));
	for (k = 0; k < H3GT_PLAYERS; k++)
		h3gt.armed_unit[k] = NONE;
	for (k = 0; k < 2; k++)
	{
		h3gt.vip[k] = NONE;
		h3gt.vip_died[k] = FALSE;
		h3gt.vip_next[k] = NONE;
		h3gt.vip_lost_tick[k] = NONE;
	}
	h3gt.juggernaut_none_tick = NONE;
	csmemset(h3gt.role, 0, sizeof(h3gt.role));
	for (k = 0; k < H3GT_PLAYERS; k++)
		h3gt.trait_unit[k] = NONE;
	h3gt.builtin_round = 1;
	h3gt.builtin_round_start_tick = 0;
	csmemset(h3gt.round_base, 0, sizeof(h3gt.round_base));
	h3gt.builtin_round_end_tick = NONE;
	h3gt.round_respawn_tick = 0;
	h3gt.rounds_over = FALSE;
	h3gt.ctf_cut = FALSE;
}

/* ---------- Infection */

/* a zombie's new body takes the energy sword in hand, where the level has one */
static void h3gt_arm_zombie(long player_index, struct player_datum *player)
{
	long absolute = h3gt_absolute(player_index);
	struct tag_iterator tags;
	long tag_index, sword = NONE;

	if (absolute == NONE || player->unit_index == NONE || h3gt.armed_unit[absolute] == player->unit_index || !h3gt_living(player))
		return;
	h3gt.armed_unit[absolute] = player->unit_index;
	/* (a built-in variant whose zombies have another weapon: theirs is given with their traits) */
	if (h3gt.builtin != _h3gt_builtin_none && h3gt.builtin_role_known[_h3gt_role_zombie] && !h3gt.builtin_role_traits[_h3gt_role_zombie].sword_only)
		return;
	tag_iterator_new(&tags, 'weap');
	while ((tag_index = tag_iterator_next(&tags)) != NONE && sword == NONE)
	{
		char const *name = tag_get_name(tag_index);

		if (name && strstr(name, "energy_blade"))
			sword = tag_index;
	}
	if (sword != NONE)
	{
		struct object_placement_data data;
		long weapon_index;

		object_placement_data_new(&data, sword, NONE);
		data.position = object_get(player->unit_index)->object.position;
		weapon_index = object_new(&data);
		if (weapon_index != NONE)
		{
			long held[MAXIMUM_WEAPONS_PER_UNIT];
			short k;

			memcpy(held, unit_get(player->unit_index)->unit.weapon_object_indices, sizeof(held));
			unit_drop_current_weapon(player->unit_index, TRUE);
			/* (a zombie picks up no weapon: this one is given) */
			h3gt.giving = TRUE;
			if (!unit_add_weapon_to_inventory(player->unit_index, weapon_index, TRUE))
				object_delete(weapon_index);
			h3gt.giving = FALSE;
			/* (the sword alone: the weapon the body came with is gone, not left on the ground) */
			for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT && h3gt_traits_on(); k++)
			{
				struct object_datum *old = held[k] != NONE ? object_try_and_get(held[k]) : NULL;

				if (old && old->object.parent_object_index == NONE)
					object_delete(held[k]);
			}
		}
	}
	if (h3gt_log())
		platform_log("h3 gametypes %ld: infection: zombie %ld %s", (long)game_time_get(), absolute,
			sword != NONE ? "takes the energy sword" : "has no sword: the level has none");
}

static void h3gt_infection_assign(void)
{
	long players[H3GT_PLAYERS], count = h3gt_players(players, H3GT_PLAYERS, NONE, FALSE), zombies, k;
	boolean zombie[H3GT_PLAYERS];

	if (count < 2)
		return;
	/* (a quarter, to the nearest player, one at least) */
	zombies = MAX((count + 2) / 4, 1);
	csmemset(zombie, 0, sizeof(zombie));
	for (k = 0; k < zombies; k++)
	{
		long pick = random_range(0, (short)count), tries = 0;

		while (zombie[pick] && tries++ < count)
			pick = (pick + 1) % count;
		zombie[pick] = TRUE;
	}
	for (k = 0; k < count; k++)
	{
		struct player_datum *player = player_get(players[k]);
		short team = zombie[k] ? H3GT_ZOMBIES : H3GT_HUMANS;

		if (player->team_index != team)
			team_change_rules_move(players[k], team);
	}
	csmemset(h3gt.infect, 0, sizeof(h3gt.infect));
	h3gt.assigned = TRUE;
	h3gt.assigned_tick = game_time_get();
	h3gt.round++;
	h3gt.round_end_tick = NONE;
	platform_log("h3 gametypes %ld: infection: round %ld of %d starts: %ld of %ld players are zombies", (long)game_time_get(), h3gt.round,
		(int)H3GT_INFECTION_ROUNDS, zombies, count);
	h3gt_tell_all(L"Infection: a new round");
}

static void h3gt_infection_update(void)
{
	long now = game_time_get(), players[H3GT_PLAYERS], count, humans = 0, zombies = 0, k;

	if (h3gt.over)
		return;
	if (!h3gt.assigned)
	{
		if (now - h3gt.round_start_tick >= H3GT_ROUND_START_TICKS)
			h3gt_infection_assign();
		return;
	}
	/* (the players the new round moved are on their old team until their bodies are gone, a few updates: no zombie
	armed and no round ended on those) */
	if (now - h3gt.assigned_tick < H3GT_ROUND_SETTLE_TICKS)
		return;
	count = h3gt_players(players, H3GT_PLAYERS, NONE, FALSE);
	for (k = 0; k < count; k++)
	{
		struct player_datum *player = player_get(players[k]);
		long absolute = h3gt_absolute(players[k]);

		/* (a human who died: a zombie before coming back) */
		if (absolute != NONE && h3gt.infect[absolute] && player->team_index == H3GT_HUMANS && !h3gt_living(player))
		{
			if (team_change_rules_move(players[k], H3GT_ZOMBIES) && h3gt_log())
				platform_log("h3 gametypes %ld: infection: player %ld is a zombie now", now, absolute);
		}
		if (absolute != NONE && player->team_index == H3GT_ZOMBIES)
			h3gt.infect[absolute] = FALSE;
		if (player->team_index == H3GT_ZOMBIES)
		{
			zombies++;
			h3gt_arm_zombie(players[k], player);
		}
		else
			humans++;
	}
	/* (the zombies all left: one of the humans) */
	if (zombies == 0 && humans >= 2)
	{
		long pick = players[random_range(0, (short)count)];

		team_change_rules_move(pick, H3GT_ZOMBIES);
		platform_log("h3 gametypes %ld: infection: no zombie left: player %ld is one", now, h3gt_absolute(pick));
		return;
	}
	if (humans == 0 && zombies >= 2)
	{
		if (h3gt.round_end_tick == NONE)
		{
			h3gt.round_end_tick = now + H3GT_ROUND_END_TICKS;
			platform_log("h3 gametypes %ld: infection: round %ld is over: no human left", now, h3gt.round);
			h3gt_tell_all(L"Infection: everyone is infected");
		}
		else if (now >= h3gt.round_end_tick)
		{
			if (h3gt.round >= H3GT_INFECTION_ROUNDS)
			{
				h3gt.over = TRUE;
				platform_log("h3 gametypes %ld: infection: the last round is over: the game ends", now);
				game_engine_end_game();
			}
			else
			{
				h3_results_round_ended();
				h3gt.assigned = FALSE;
				/* (assigned at once: everyone goes back to the humans but the new zombies) */
				h3gt.round_start_tick = now - H3GT_ROUND_START_TICKS;
			}
		}
	}
	else
		h3gt.round_end_tick = NONE;
}

/* ---------- VIP */

static void h3gt_vip_set(long team, long player_index, char const *why)
{
	struct player_datum *player = player_get(player_index);
	wchar_t text[96];

	h3gt.vip[team] = player_index;
	h3gt.vip_died[team] = FALSE;
	h3gt.vip_next[team] = NONE;
	h3gt.vip_lost_tick[team] = NONE;
	platform_log("h3 gametypes %ld: vip: player %ld is team %ld's VIP (%s)", (long)game_time_get(), h3gt_absolute(player_index), team, why);
	usnprintf(text, NUMBEROF(text), L"%s is the %s team's VIP", player->name, team ? L"blue" : L"red");
	h3gt_tell_all(text);
}

static void h3gt_vip_update(void)
{
	long now = game_time_get(), team;

	for (team = 0; team < 2; team++)
	{
		struct player_datum *vip = h3gt.vip[team] != NONE ? player_try_and_get(h3gt.vip[team]) : NULL;

		/* (a VIP who died - seen here an update later, so the kill that took him is scored whichever of the game's calls
		came first -, left or changed sides) */
		if (h3gt.vip[team] != NONE && (h3gt.vip_died[team] || !vip || vip->quit_out_of_game || vip->team_index != team))
		{
			h3gt.vip_died[team] = FALSE;
			h3gt.vip[team] = NONE;
			h3gt.vip_lost_tick[team] = now;
			vip = NULL;
		}
		if (!vip)
		{
			long players[H3GT_PLAYERS], count;
			struct player_datum *next = h3gt.vip_next[team] != NONE ? player_try_and_get(h3gt.vip_next[team]) : NULL;

			if (next && !next->quit_out_of_game && next->team_index == team && h3gt_living(next))
				h3gt_vip_set(team, h3gt.vip_next[team], "its kill");
			else if (now >= H3GT_VIP_START_TICKS && (h3gt.vip_lost_tick[team] == NONE || now - h3gt.vip_lost_tick[team] >= H3GT_VIP_WAIT_TICKS) &&
				(count = h3gt_players(players, H3GT_PLAYERS, team, TRUE)) > 0)
			{
				h3gt_vip_set(team, players[random_range(0, (short)count)], "picked at random");
			}
		}
	}
}

/* ---------- the traits */

boolean h3_gametypes_refuses_seat(long unit_index, long target_unit_index, short seat_index);
real h3_gametypes_gravity_scale(long player_index);
real h3_gametypes_speed_scale(long player_index);

static boolean h3gt_juggernaut_game(void)
{
	struct game_variant const *variant = game_engine_running() ? game_engine_get_variant() : NULL;

	return variant && variant->game_engine_index == game_engine_oddball &&
		variant->game_engine_variant.oddball.oddball_ball_type == H3GT_ODDBALL_JUGGERNAUT && h3_level_direct_loaded();
}

/* a player's role now. A client has the teams, the juggernaut and the VIPs from the host */
static long h3gt_role(long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	long kind;

	if (!player || !h3gt_traits_on() || !game_engine_running())
		return _h3gt_role_none;
	if (h3gt_juggernaut_game())
	{
		long trait = game_engine_get_variant()->game_engine_variant.oddball.trait_with_ball;

		return trait && game_engine_test_trait(player_index, trait) ? _h3gt_role_juggernaut : _h3gt_role_none;
	}
	kind = h3gt_kind();
	if (kind == _h3gt_vip)
		return VALID_INDEX(player->team_index, 2) && h3gt.vip[player->team_index] == player_index ? _h3gt_role_vip : _h3gt_role_none;
	if (kind == _h3gt_infection && (h3gt.assigned || !h3gt_host()))
	{
		long players[H3GT_PLAYERS];

		if (player->team_index == H3GT_ZOMBIES)
			return _h3gt_role_zombie;
		if (h3gt_players(players, H3GT_PLAYERS, H3GT_HUMANS, FALSE) == 1 && h3gt_players(players, H3GT_PLAYERS, H3GT_ZOMBIES, FALSE) >= 1)
			return _h3gt_role_last_human;
	}
	/* (a built-in variant's: the flag's, ball's or bomb's carrier - the weapon in hand is one that must be carried in
	hand -, then a player who has just respawned) */
	if (h3gt_builtin() != _h3gt_builtin_none && h3gt_living(player))
	{
		struct unit_datum *unit = unit_get(player->unit_index);
		long weapon = VALID_INDEX(unit->unit.current_weapon_index, MAXIMUM_WEAPONS_PER_UNIT) ?
			unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
		long absolute = h3gt_absolute(player_index);

		if (h3gt.builtin_role_known[_h3gt_role_carrier] && weapon != NONE && object_try_and_get(weapon) && weapon_is_flag(weapon))
			return _h3gt_role_carrier;
		if (h3gt.builtin_role_known[_h3gt_role_respawned] && absolute != NONE && h3gt.body_unit[absolute] == player->unit_index &&
			game_time_get() - h3gt.body_tick[absolute] < h3gt.respawn_traits_ticks && game_time_get() >= h3gt.body_tick[absolute])
		{
			return _h3gt_role_respawned;
		}
	}
	return _h3gt_role_none;
}

/* a role's traits; a player without a role has the built-in variant's set for every player */
static struct h3gt_traits const *h3gt_traits_of_role(long role)
{
	if (h3gt_traits_on() && h3gt_builtin() != _h3gt_builtin_none)
	{
		if (role == _h3gt_role_none)
			return &h3gt.builtin_traits;
		/* (a role's set as the variant's settings name it, in place of the game type's usual one) */
		if (h3gt.builtin_role_known[role])
			return &h3gt.builtin_role_traits[role];
	}
	return &h3gt_role_traits[role];
}

static struct h3gt_traits const *h3gt_traits_of(long player_index)
{
	return h3gt_traits_of_role(h3gt_role(player_index));
}

/* (h2_match_loadout.c, a matchmaking game's battle rifle start) whether a player's role or the built-in variant gives him
weapons of its own: a zombie's sword, a VIP's magnum, a trait set's weapons */
boolean h3_gametypes_gives_weapons(long player_index)
{
	struct h3gt_traits const *traits;

	if (!h3_level_direct_loaded() || player_index == NONE)
		return FALSE;
	traits = h3gt_traits_of(player_index);
	return traits->loadout || traits->sword_only || traits->magnum;
}

/* the weapon definition made of the level's weapon tag of that path (NONE: none): a tag here has the level's
tag's last name, with "h3_" before it */
static long h3gt_find_weapon_path(char const *path)
{
	struct tag_iterator tags;
	long tag_index;
	char const *leaf = path && strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path;
	int pass;

	if (!leaf || !leaf[0])
		return NONE;
	/* (the level's own first - "h3_" before the name -: the engine's kit has a shotgun and a sniper rifle of its own) */
	for (pass = 0; pass < 2; pass++)
	{
		tag_iterator_new(&tags, 'weap');
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			char const *name = tag_get_name(tag_index), *slash = name ? strrchr(name, '\\') : NULL;
			char const *last = slash ? slash + 1 : name;

			if (last && (pass ? !strcmp(last, leaf) : !strncmp(last, "h3_", 3) && !strcmp(last + 3, leaf)))
				return tag_index;
		}
	}
	return NONE;
}

/* a new body's weapons the set's, in place of the ones it came with: the primary in hand, then the secondary */
static void h3gt_give_loadout(long unit_index, struct h3gt_traits const *traits)
{
	char const *paths[2] = { traits->primary, traits->secondary };
	boolean first = TRUE;
	short k;

	unit_delete_all_weapons(unit_index);
	for (k = 0; k < 2; k++)
	{
		long definition_index = h3gt_find_weapon_path(paths[k]), weapon_index;
		struct object_placement_data data;

		if (definition_index == NONE)
		{
			if (paths[k])
				platform_log("h3 gametypes %ld: traits: the level has no weapon %s", (long)game_time_get(), paths[k]);
			continue;
		}
		object_placement_data_new(&data, definition_index, NONE);
		data.position = object_get(unit_index)->object.bounding_sphere_center;
		weapon_index = object_new(&data);
		if (weapon_index == NONE)
			continue;
		h3gt.giving = TRUE;
		if (unit_add_weapon_to_inventory(unit_index, weapon_index, first ? 2 : 0))
			first = FALSE;
		else
			object_delete(weapon_index);
		h3gt.giving = FALSE;
	}
	if (h3gt_log())
		platform_log("h3 gametypes %ld: traits: a new body's weapons: %s, %s", (long)game_time_get(), paths[0] ? paths[0] : "none",
			paths[1] ? paths[1] : "none");
}

/* ammunition that does not run out: each weapon held has its full reserve (it is still reloaded) and a full battery */
static void h3gt_refill(struct unit_datum *unit)
{
	short w, m;

	for (w = 0; w < MAXIMUM_WEAPONS_PER_UNIT; w++)
	{
		struct weapon_datum *weapon = unit->unit.weapon_object_indices[w] != NONE ?
			(struct weapon_datum *)object_try_and_get(unit->unit.weapon_object_indices[w]) : NULL;
		struct weapon_definition *definition;

		if (!weapon)
			continue;
		weapon->weapon.age = 0.0f;
		definition = weapon_definition_get(weapon->definition_index);
		for (m = 0; m < (short)NUMBEROF(weapon->weapon.magazines) && m < definition->weapon.magazines.count; m++)
		{
			struct weapon_magazine_definition *magazine = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, m, struct weapon_magazine_definition);

			if (weapon->weapon.magazines[m].rounds_total < magazine->rounds_total_maximum)
				weapon->weapon.magazines[m].rounds_total = magazine->rounds_total_maximum;
		}
	}
}

static long h3gt_find_weapon(char const *part)
{
	struct tag_iterator tags;
	long tag_index;

	tag_iterator_new(&tags, 'weap');
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		char const *name = tag_get_name(tag_index);

		if (name && strstr(name, part))
			return tag_index;
	}
	return NONE;
}

/* a role's weapon put in the unit's hand in place of the one there, unless it holds one already */
static void h3gt_give_weapon(long unit_index, char const *part)
{
	long definition_index = h3gt_find_weapon(part), weapon_index;
	struct unit_datum *unit = unit_get(unit_index);
	struct object_placement_data data;
	short k;

	if (definition_index == NONE)
		return;
	for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
	{
		struct object_datum *held = unit->unit.weapon_object_indices[k] != NONE ? object_try_and_get(unit->unit.weapon_object_indices[k]) : NULL;

		if (held && held->definition_index == definition_index)
			return;
	}
	object_placement_data_new(&data, definition_index, NONE);
	data.position = unit->object.position;
	weapon_index = object_new(&data);
	if (weapon_index == NONE)
		return;
	if (VALID_INDEX(unit->unit.current_weapon_index, MAXIMUM_WEAPONS_PER_UNIT) &&
		unit->unit.weapon_object_indices[unit->unit.current_weapon_index] != NONE)
	{
		long old = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];

		unit_drop_current_weapon(unit_index, TRUE);
		if (object_try_and_get(old) && object_get(old)->object.parent_object_index == NONE)
			object_delete(old);
	}
	if (!unit_add_weapon_to_inventory(unit_index, weapon_index, TRUE))
		object_delete(weapon_index);
}

/* (the log, once a second) a player with a role: its shields, weapons and grenades, and which seats of the nearest
vehicle it may take */
static void h3gt_traits_log(long player_index, long absolute, long role, struct unit_datum *unit)
{
	struct object_iterator vehicles;
	struct object_datum *vehicle;
	char weapons[160] = "", seats[96] = "no vehicle";
	long nearest = NONE, used = 0;
	real best = 1e12f;
	short k;

	for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
	{
		struct object_datum *weapon = unit->unit.weapon_object_indices[k] != NONE ? object_try_and_get(unit->unit.weapon_object_indices[k]) : NULL;
		char const *name = weapon ? tag_get_name(weapon->definition_index) : NULL;

		if (name && used < (long)sizeof(weapons) - 48)
			used += snprintf(weapons + used, sizeof(weapons) - used, "%s%s", used ? "," : "", strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name);
	}
	object_iterator_new(&vehicles, _object_mask_vehicle, 0);
	while ((vehicle = (struct object_datum *)object_iterator_next(&vehicles)) != NULL)
	{
		real d = distance_squared3d(&vehicle->object.position, &unit->object.position);

		if (d < best)
			best = d, nearest = vehicles.index;
	}
	if (nearest != NONE)
	{
		struct unit_definition *definition = unit_definition_get(object_get(nearest)->definition_index);
		long driver = 0, gunner = 0, passenger = 0;

		for (k = 0; k < definition->unit.seats.count; k++)
		{
			boolean refused = h3_gametypes_refuses_seat(player_get(player_index)->unit_index, nearest, k);

			if (unit_seat_is_driver(nearest, k))
				driver += !refused;
			else if (unit_seat_is_gunner(nearest, k))
				gunner += !refused;
			else
				passenger += !refused;
		}
		snprintf(seats, sizeof(seats), "seats allowed: driver %ld gunner %ld passenger %ld of %ld", driver, gunner, passenger,
			(long)definition->unit.seats.count);
	}
	platform_log("h3 gametypes %ld: traits: player %ld role %ld: shield %.3f (stun %d), speed %.2f, weapons %s, grenades %d %d, gravity %.2f, %s%s",
		(long)game_time_get(), absolute, role, unit->object.shield_vitality, (int)unit->object.shield_stun_ticks,
		player_get(player_index)->speed_multiplier * h3_gametypes_speed_scale(player_index), weapons,
		(int)unit->unit.grenade_counts[0], (int)unit->unit.grenade_counts[1], h3_gametypes_gravity_scale(player_index), seats,
		unit->object.parent_object_index != NONE ? ", in a seat" : "");
}

/* (each tick, the host) each living player's traits kept on its body */
static void h3gt_traits_update(void)
{
	long players[H3GT_PLAYERS], count = h3gt_players(players, H3GT_PLAYERS, NONE, FALSE), k;

	for (k = 0; k < count; k++)
	{
		long absolute = h3gt_absolute(players[k]), role = h3gt_role(players[k]), was;
		struct h3gt_traits const *traits = h3gt_traits_of_role(role);
		struct player_datum *player = player_get(players[k]);
		struct unit_datum *unit;
		boolean new_body;

		if (absolute == NONE)
			continue;
		was = h3gt.role[absolute];
		h3gt.role[absolute] = (byte)role;
		if (!h3gt_living(player))
		{
			h3gt.trait_unit[absolute] = NONE;
			continue;
		}
		unit = unit_get(player->unit_index);
		new_body = h3gt.trait_unit[absolute] != player->unit_index;
		if (h3gt.body_unit[absolute] != player->unit_index)
		{
			/* (a new body: the respawn's traits count from now; the role is asked again) */
			h3gt.body_unit[absolute] = player->unit_index;
			h3gt.body_tick[absolute] = game_time_get();
			role = h3gt_role(players[k]);
			traits = h3gt_traits_of_role(role);
			h3gt.role[absolute] = (byte)role;
		}
		if (was != role && h3gt_log())
			platform_log("h3 gametypes %ld: traits: player %ld role %ld -> %ld", (long)game_time_get(), absolute, was, role);
		/* shields: a new body has the role's full strength; a living player given the role keeps the shields he has,
		which rise to the role's strength at its rate at once (the original's new juggernaut: from normal strength to
		twice it in 120 updates); one who loses it is cut back to full normal shields */
		if (was != role || new_body)
		{
			if (new_body && traits->shield_multiplier > 1.0f)
				unit->object.shield_vitality *= traits->shield_multiplier;
			else if (unit->object.shield_vitality > traits->shield_multiplier)
				unit->object.shield_vitality = traits->shield_multiplier;
			if (traits->magnum)
				h3gt_give_weapon(player->unit_index, "magnum");
			if (new_body && traits->loadout)
				h3gt_give_loadout(player->unit_index, traits);
			h3gt.trait_shield[absolute] = unit->object.shield_vitality;
			h3gt.trait_delay[absolute] = 0;
		}
		h3gt.trait_unit[absolute] = player->unit_index;
		if (traits->shield_multiplier > 1.0f || traits->shield_recharge != 1.0f)
		{
			real now = unit->object.shield_vitality, last = h3gt.trait_shield[absolute];

			/* (as measured on the original's VIP, whose shields recharge at half the rate: after a hit they stay where
			they are for 300 updates - the usual 150 over the rate -, then rise a 120th of normal strength an update -
			the usual 60th times the rate -, through normal strength and on to the role's, without a stop.
			The game here recharges to normal strength only, at its own rate and after its own delay, and lets
			stronger shields run down: until the role's delay is over nothing rises and nothing runs down; after it
			the shields rise at the role's rate, whatever the game added) */
			if (now < last - H3GT_SHIELD_HIT)
				h3gt.trait_delay[absolute] = (long)((real)H3GT_SHIELD_DELAY_TICKS / traits->shield_recharge + 0.5f);
			else
			{
				if (h3gt.trait_delay[absolute] > 0)
					h3gt.trait_delay[absolute]--;
				now = last;
				if (h3gt.trait_delay[absolute] <= 0 && now < traits->shield_multiplier)
					now = MIN(now + traits->shield_recharge / (real)H3GT_SHIELD_RECHARGE_TICKS, traits->shield_multiplier);
			}
			unit->object.shield_vitality = now;
		}
		/* (a set with no shields: none, whatever the game recharged) */
		if (traits->shield_multiplier <= 0.0f)
			unit->object.shield_vitality = 0.0f;
		h3gt.trait_shield[absolute] = unit->object.shield_vitality;
		if ((role != _h3gt_role_none || h3gt_builtin() != _h3gt_builtin_none) && h3gt_log() && game_time_get() % TICKS_PER_SECOND == 0)
			h3gt_traits_log(players[k], absolute, role, unit);
		if (traits->infinite_ammo)
			h3gt_refill(unit);
		if (traits->no_grenades)
			csmemset(unit->unit.grenade_counts, 0, sizeof(unit->unit.grenade_counts));
		if (traits->sword_only)
		{
			short w;

			csmemset(unit->unit.grenade_counts, 0, sizeof(unit->unit.grenade_counts));
			for (w = 0; w < MAXIMUM_WEAPONS_PER_UNIT; w++)
			{
				struct weapon_datum *weapon = unit->unit.weapon_object_indices[w] != NONE ?
					(struct weapon_datum *)object_try_and_get(unit->unit.weapon_object_indices[w]) : NULL;

				if (weapon)
					weapon->weapon.age = 0.0f;
			}
		}
	}
}

/* (each tick, every machine) the nav points everyone sees: the VIPs' (a team's each) and the last human's */
static void h3gt_waypoints_update(long kind)
{
	long team;

	if (kind == _h3gt_vip)
	{
		for (team = 0; team < 2; team++)
		{
			struct player_datum *vip = h3gt.vip[team] != NONE ? player_try_and_get(h3gt.vip[team]) : NULL;

			if (vip && h3gt_living(vip))
			{
				real_point3d position = object_get(vip->unit_index)->object.position;

				game_engine_set_goal_position((short)team, &position, 0.8f, "default", NONE, NONE, h3gt.vip[team]);
			}
			else
				game_engine_clear_goal_position((short)team);
		}
	}
	else if (kind == _h3gt_infection)
	{
		long players[H3GT_PLAYERS], count = h3gt_players(players, H3GT_PLAYERS, H3GT_HUMANS, TRUE);

		if (count == 1 && h3gt_role(players[0]) == _h3gt_role_last_human)
		{
			real_point3d position = object_get(player_get(players[0])->unit_index)->object.position;

			game_engine_set_goal_position(H3GT_GOAL_LAST_HUMAN, &position, 0.8f, "default", NONE, NONE, players[0]);
		}
		else
			game_engine_clear_goal_position(H3GT_GOAL_LAST_HUMAN);
	}
}

/* (game_engine.c, the damage one player deals another) the roles' share: the juggernaut's 125 % in place of this
engine's own 150 %, a VIP's damage resistance of 90 % */
real h3_gametypes_damage_scale(long damaging_player_index, long damaged_player_index)
{
	real scale = 1.0f;

	if (!h3_level_direct_loaded() || !game_engine_running())
		return 1.0f;
	if (h3gt_role(damaging_player_index) == _h3gt_role_juggernaut)
		scale *= h3gt_role_traits[_h3gt_role_juggernaut].damage / 1.5f;
	else
		scale *= h3gt_traits_of(damaging_player_index)->damage;
	scale /= h3gt_traits_of(damaged_player_index)->resistance;
	if (h3gt_traits_of(damaged_player_index)->invulnerable)
		scale = 0.0f;
	if (scale != 1.0f && h3gt_log())
		platform_log("h3 gametypes %ld: traits: damage of player %ld on player %ld scaled %.3f", (long)game_time_get(),
			h3gt_absolute(damaging_player_index), h3gt_absolute(damaged_player_index), scale);
	return scale;
}

/* (bipeds.c, a player's body in the air) the role's share of gravity */
real h3_gametypes_gravity_scale(long player_index)
{
	if (!h3_level_direct_loaded() || !game_engine_running())
		return 1.0f;
	return h3gt_traits_of(player_index)->gravity;
}

/* (h3_gameplay.c's share of a player's walking speed, every machine) the trait set's speed: a built-in variant's for
every player, or the role's */
real h3_gametypes_speed_scale(long player_index)
{
	real speed;

	if (!h3_level_direct_loaded() || !game_engine_running() || h3gt_builtin() == _h3gt_builtin_none)
		return 1.0f;
	speed = h3gt_traits_of(player_index)->speed;
	return speed > 0.0f ? speed : 1.0f;
}

/* (units.c, a unit asking for a seat) whether the player's role refuses it: every seat, or all but a passenger's */
boolean h3_gametypes_refuses_seat(long unit_index, long target_unit_index, short seat_index)
{
	struct unit_datum *unit;
	byte vehicles;

	if (!h3_level_direct_loaded() || !game_engine_running() || !(unit = unit_try_and_get(unit_index)) || unit->unit.player_index == NONE)
		return FALSE;
	vehicles = h3gt_traits_of(unit->unit.player_index)->vehicles;
	if (vehicles == _h3gt_vehicles_none)
		return TRUE;
	return vehicles == _h3gt_vehicles_passenger &&
		(unit_seat_is_driver(target_unit_index, seat_index) || unit_seat_is_gunner(target_unit_index, seat_index));
}

/* (game_engine.c, a unit about to pick a weapon up) whether the player's role picks up none */
boolean h3_gametypes_refuses_pick_up(long unit_index, long weapon_index)
{
	struct unit_datum *unit;
	short k;

	if (!h3_level_direct_loaded() || !game_engine_running() || !(unit = unit_try_and_get(unit_index)) || unit->unit.player_index == NONE)
		return FALSE;
	/* (the question is asked of a weapon the unit holds too, before it is brought to the hand: the sword a zombie
	was given is his to use. Refused, a joined machine - which has the sword from the host, not from the giving -
	never readied it: its zombie held nothing and saw no sword) */
	for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
	{
		if (weapon_index != NONE && unit->unit.weapon_object_indices[k] == weapon_index)
			return FALSE;
	}
	return !h3gt.giving && (h3gt_traits_of(unit->unit.player_index)->sword_only || h3gt_traits_of(unit->unit.player_index)->no_pick_up);
}

/* (game_engine_slayer.c, the host's Slayer state) the byte the state carries for a player: in a VIP game his team's
VIP, so every machine knows both; and that byte taken by a client */
long h3_gametypes_state_target(long player_index, long target)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (h3gt_kind() != _h3gt_vip || !player || !VALID_INDEX(player->team_index, 2))
		return target;
	return h3gt.vip[player->team_index];
}

void h3_gametypes_state_target_read(long player_index, long target)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (h3gt_kind() != _h3gt_vip || h3gt_host() || !player || !VALID_INDEX(player->team_index, 2))
		return;
	if (h3gt.vip[player->team_index] != target)
		platform_log("h3 gametypes %ld: vip: the host says team %ld's VIP is player %ld", (long)game_time_get(), (long)player->team_index,
			h3gt_absolute(target));
	h3gt.vip[player->team_index] = target;
}

/* ---------- the built-in variants */

/* a trait set of the level's settings made a role's traits (role none: every player's): what it changes, over the
role's usual ones; its weapons' paths kept in weapons */
static void h3gt_builtin_traits_set(struct h3_variant_traits const *set, long role, struct h3gt_traits *traits, char weapons[2][128])
{
	char left[160] = "";
	short k;

	*traits = h3gt_role_traits[role];
	if (!set)
		return;
	/* (everything the set leaves alone is as a player without a role has it) */
	*traits = h3gt_role_traits[_h3gt_role_none];
	traits->waypoint = h3gt_role_traits[role].waypoint;
	if (set->damage_percent > 0 && set->damage_percent != H3_TRAIT_FATALITY)
		traits->damage = (real)set->damage_percent / 100.0f;
	if (set->damage_resistance > 0 && set->damage_resistance != H3_TRAIT_INVULNERABLE)
		traits->resistance = (real)set->damage_resistance / 100.0f;
	traits->invulnerable = set->damage_resistance == H3_TRAIT_INVULNERABLE;
	if (set->shield_percent >= 0)
		traits->shield_multiplier = (real)set->shield_percent / 100.0f;
	if (set->shield_recharge_percent > 0)
		traits->shield_recharge = (real)set->shield_recharge_percent / 100.0f;
	if (set->gravity_percent > 0)
		traits->gravity = (real)set->gravity_percent / 100.0f;
	if (set->speed_percent > 0)
		traits->speed = (real)set->speed_percent / 100.0f;
	if (set->vehicles == _h3_trait_vehicles_none)
		traits->vehicles = _h3gt_vehicles_none;
	else if (set->vehicles == _h3_trait_vehicles_passenger)
		traits->vehicles = _h3gt_vehicles_passenger;
	/* (the weapons: a set that names the first leaves the second as the settings' usual set has it; that one's is none.
	The energy sword alone is the zombie's: the sword in hand, never run down, as the game type gives it) */
	if (set->primary_weapon[0] && role == _h3gt_role_zombie && !strcmp(set->primary_weapon, "energy_sword"))
		traits->sword_only = TRUE;
	else if (set->primary_weapon[0] && role != _h3gt_role_none && !strcmp(set->primary_weapon, "magnum"))
		traits->magnum = TRUE;
	else if (set->primary_weapon[0])
	{
		struct h3_variant_traits const *usual = h3_variants_traits("default");
		char const *names[2] = { set->primary_weapon, set->secondary_weapon[0] ? set->secondary_weapon : usual ? usual->secondary_weapon : "none" };

		traits->loadout = TRUE;
		for (k = 0; k < 2; k++)
		{
			char const *path = strcmp(names[k], "none") ? h3_variants_weapon_path(names[k]) : NULL;

			snprintf(weapons[k], 128, "%s", path ? path : "");
		}
		traits->primary = weapons[0][0] ? weapons[0] : NULL;
		traits->secondary = weapons[1][0] ? weapons[1] : NULL;
	}
	traits->infinite_ammo = set->infinite_ammo == 1;
	traits->no_grenades = set->grenades == 0;
	traits->no_pick_up = set->weapon_pick_up == 0;
	if (set->waypoint >= 0)
		traits->waypoint = set->waypoint == 2;
	/* (what this engine has no rule for yet is said, not passed over) */
	if (set->damage_percent == H3_TRAIT_FATALITY)
		strncat(left, " every hit kills", sizeof(left) - strlen(left) - 1);
	if (set->headshot_immunity == 1 || set->recharging_grenades == 1)
		strncat(left, " headshot immunity or recharging grenades", sizeof(left) - strlen(left) - 1);
	platform_log("h3 gametypes: %s traits '%s': damage %.2f, resistance %.2f%s, shields %.2f recharging %.2f, speed %.2f, gravity %.2f, seats %d, "
		"weapons %s, %s%s%s%s%s%s%s", role == _h3gt_role_none ? "every player's" : role == _h3gt_role_carrier ? "the carrier's" :
		role == _h3gt_role_respawned ? "the respawned player's" : role == _h3gt_role_zombie ? "the zombie's" : role == _h3gt_role_last_human ?
		"the last human's" : role == _h3gt_role_juggernaut ? "the juggernaut's" : "the VIP's", set->name, traits->damage, traits->resistance,
		traits->invulnerable ? " (no damage taken)" : "", traits->shield_multiplier, traits->shield_recharge, traits->speed > 0.0f ? traits->speed : 1.0f,
		traits->gravity, (int)traits->vehicles, traits->primary ? traits->primary : traits->sword_only ? "the energy sword" : traits->magnum ?
		"the magnum" : "(none)", traits->secondary ? traits->secondary : "(none)", traits->loadout || traits->sword_only || traits->magnum ? "" :
		" (the usual ones)", traits->infinite_ammo ? ", ammunition that does not run out" : "", traits->no_grenades ? ", no grenades" : "",
		traits->no_pick_up ? ", no weapon picked up" : "", traits->waypoint ? ", a nav point everyone sees" : "", left[0] ? "; not applied:" : "", left);
}

/* (h3_gameplay.c, a game starting on a Halo 3 level, every machine) a variant marked as one of Halo 3's built-in ones
plays by the level's own settings for it; TRUE: it is one */
boolean h3_gametypes_builtin_apply(struct game_variant *variant)
{
	static struct { long role; short settings_role; } const roles[] =
	{
		{ _h3gt_role_carrier, _h3_variant_role_carrier }, { _h3gt_role_zombie, _h3_variant_role_zombie },
		{ _h3gt_role_last_human, _h3_variant_role_last_human }, { _h3gt_role_juggernaut, _h3_variant_role_juggernaut },
		{ _h3gt_role_vip, _h3_variant_role_vip },
	};
	long builtin = h3gt_builtin_of(variant), rounds, k;
	struct h3_variant_settings const *settings;
	struct h3_variant_traits const *everyone;
	struct game_variant_options options;
	struct h3gt_builtin_mark mark;
	struct game_variant stock;
	boolean own_rounds;
	char const *test;

	h3gt.builtin = _h3gt_builtin_none;
	csmemset(h3gt.builtin_role_known, 0, sizeof(h3gt.builtin_role_known));
	h3gt.weapon_set[0] = h3gt.vehicle_set[0] = 0;
	h3gt.set_logged = 0;
	/* (a variant marked as an imported one on a machine that has none imported: the plain game type) */
	if (builtin == _h3gt_builtin_none || !h3_level_direct_loaded() || !h3gt_builtins[builtin].name)
		return FALSE;
	settings = h3_variants_find(h3gt_builtins[builtin].type, h3gt_builtins[builtin].settings_name);
	if (!settings)
	{
		platform_log("h3 gametypes: the level has no settings for the built-in variant %s: the plain game type is played",
			h3gt_builtins[builtin].name);
		return TRUE;
	}
	h3gt.builtin = builtin;
	h3gt.builtin_settings = *settings;
	/* (the rounds here are Slayer's, CTF's and King's; Infection, Assault and Territories keep their game type's own,
	and Oddball has none) */
	own_rounds = h3gt_mark_fits(variant) && h3gt_kind_of(variant) != _h3gt_infection && !territories_variant(variant);
	rounds = own_rounds ? MAX(settings->rounds, 1) : 1;
	if (!own_rounds)
	{
		if (settings->rounds > 1 && h3gt_kind_of(variant) != _h3gt_infection)
			platform_log("h3 gametypes: %s: the settings' %d rounds of %d min are not applied (the game type's own rounds are played)",
				h3gt_builtins[builtin].name, (int)settings->rounds, (int)settings->round_minutes);
		h3gt.builtin_settings.rounds = 1;
	}
	/* (a round's length: the settings' minutes; HALO_H3_ROUND_SECONDS: a test's shorter rounds) */
	h3gt.round_ticks = settings->round_minutes * 60 * TICKS_PER_SECOND;
	if (rounds > 1 && getenv("HALO_H3_ROUND_SECONDS") && atoi(getenv("HALO_H3_ROUND_SECONDS")) > 0)
		h3gt.round_ticks = atoi(getenv("HALO_H3_ROUND_SECONDS")) * TICKS_PER_SECOND;
	if (settings->teams != (variant->universal_variant.teams != FALSE))
		platform_log("h3 gametypes: %s: the level's settings say %s; played as it was started", h3gt_builtins[builtin].name,
			settings->teams ? "teams" : "free for all");
	/* (the score that wins a round: the settings', unless the lobby or a game type file gave the game another - one
	that is not the stock game type's own. The scores add up over the rounds: the game's own score to win is every
	round's) */
	h3gt_builtins[builtin].build(&stock);
	csmemset(&mark, 0, sizeof(mark));
	if (h3gt_mark_fits(variant))
		memcpy(&mark, (byte const *)&variant->game_engine_variant + H3GT_BUILTIN_OFFSET, sizeof(mark));
	if (!mark.applied)
	{
		mark.applied = TRUE;
		mark.round_score = variant->universal_variant.score_to_win != stock.universal_variant.score_to_win &&
			variant->universal_variant.score_to_win > 0 && variant->universal_variant.score_to_win < 30000 ?
			(short)variant->universal_variant.score_to_win : settings->score_to_win;
		if (h3gt_mark_fits(variant))
			memcpy((byte *)&variant->game_engine_variant + H3GT_BUILTIN_OFFSET, &mark, sizeof(mark));
	}
	h3gt.builtin_settings.score_to_win = mark.round_score;
	/* (Oddball's and King's own: the settings' points, counted in seconds - h3_gameplay.c; Juggernaut, on Oddball,
	counts kills, and Territories, on King, has its own score) */
	if (mark.round_score > 0 && (variant->game_engine_index == game_engine_oddball || variant->game_engine_index == game_engine_king))
	{
		void h3_gameplay_score_seconds_set(struct game_variant *variant, long points);

		if (territories_variant(variant))
			;
		else if (variant->game_engine_index == game_engine_oddball && variant->game_engine_variant.oddball.oddball_ball_type == H3GT_ODDBALL_JUGGERNAUT)
			variant->universal_variant.score_to_win = mark.round_score;
		else
		{
			h3_gameplay_score_seconds_set(variant, settings->score_to_win);
			if (variant->game_engine_index == game_engine_king)
				variant->game_engine_variant.king.moving_hill = settings->king_hill_seconds > 0;
		}
	}
	else if (mark.round_score > 0)
		variant->universal_variant.score_to_win = mark.round_score * rounds;
	variant->universal_variant.respawn_time = settings->respawn_seconds * TICKS_PER_SECOND;
	variant->universal_variant.suicide_penalty = settings->suicide_seconds * TICKS_PER_SECOND;
	variant->universal_variant.respawn_time_growth = settings->respawn_growth_seconds * TICKS_PER_SECOND;
	variant->universal_variant.lives = settings->lives;
	/* (One Flag: this engine's single flag game, the sides changed by the round - h3_gametypes_ctf_swap_timer) */
	if (variant->game_engine_index == game_engine_ctf && own_rounds && settings->ctf_game == _h3_ctf_single_flag)
		variant->game_engine_variant.ctf.single_flag_time = h3gt.round_ticks > 0 ? h3gt.round_ticks : 0x3FFFFFFF;
	options = *game_variant_options_get();
	if (rounds > 1)
		options.time_limit = 0;
	else if (settings->round_minutes > 0 && own_rounds)
		options.time_limit = settings->round_minutes;
	options.friendly_fire = settings->friendly_fire ? _friendly_fire_on : _friendly_fire_off;
	options.friendly_fire_penalty = settings->betrayal_seconds;
	/* (the weapon and vehicle sets: the settings'; HALO_H3_WEAPON_SET, HALO_H3_VEHICLE_SET: a test's, on every machine) */
	test = getenv("HALO_H3_WEAPON_SET");
	snprintf(h3gt.weapon_set, sizeof(h3gt.weapon_set), "%s", test && test[0] ? test : settings->weapon_set);
	test = getenv("HALO_H3_VEHICLE_SET");
	snprintf(h3gt.vehicle_set, sizeof(h3gt.vehicle_set), "%s", test && test[0] ? test : settings->vehicle_set);
	if (h3_variants_weapon_set_empties(h3gt.weapon_set))
		options.no_map_weapons = TRUE;
	game_set_game_variant_options(&options);
	platform_log("h3 gametypes: %s by the level's settings: %s, score to win %d a round, %ld round%s of %d min, respawn %d s, suicide +%d s, "
		"betrayal +%d s, lives %d, weapon set '%s'%s, vehicle set '%s', grenades on the map %d", h3gt_builtins[builtin].name,
		settings->teams ? "teams" : "free for all", (int)h3gt.builtin_settings.score_to_win, rounds, rounds == 1 ? "" : "s",
		(int)settings->round_minutes, (int)settings->respawn_seconds, (int)settings->suicide_seconds, (int)settings->betrayal_seconds,
		(int)settings->lives, h3gt.weapon_set, options.no_map_weapons ? " (no weapons on the map)" : "", h3gt.vehicle_set,
		(int)settings->grenades_on_map);
	/* (every player's traits: the settings'; HALO_H3_PLAYER_TRAITS: a test's set of the level's by name) */
	test = getenv("HALO_H3_PLAYER_TRAITS");
	everyone = test && test[0] ? h3_variants_traits(test) : strcmp(settings->player_traits, "default") && strcmp(settings->player_traits, "unchanged") ?
		h3_variants_traits(settings->player_traits) : NULL;
	h3gt_builtin_traits_set(everyone, _h3gt_role_none, &h3gt.builtin_traits, h3gt.builtin_weapons);
	/* (HALO_H3_PLAYER_SHIELDS=0: a test's players without shields - no set of the discs' settings has that choice) */
	if (getenv("HALO_H3_PLAYER_SHIELDS") && !atoi(getenv("HALO_H3_PLAYER_SHIELDS")))
		h3gt.builtin_traits.shield_multiplier = 0.0f;
	/* (no shields for every player is the game's own switch, which every machine's shield display reads) */
	SET_FLAG(variant->universal_variant.flags, _game_variant_no_shields_bit, h3gt.builtin_traits.shield_multiplier <= 0.0f);
	for (k = 0; k < (long)NUMBEROF(roles); k++)
	{
		struct h3_variant_traits const *set = h3_variants_traits(settings->role_traits[roles[k].settings_role]);

		if (!set || !strcmp(set->name, "unchanged") || !strcmp(set->name, "default"))
			continue;
		h3gt.builtin_role_known[roles[k].role] = TRUE;
		h3gt_builtin_traits_set(set, roles[k].role, &h3gt.builtin_role_traits[roles[k].role], h3gt.builtin_role_weapons[roles[k].role]);
	}
	h3gt.respawn_traits_ticks = settings->respawn_traits_seconds * TICKS_PER_SECOND;
	if (h3gt.respawn_traits_ticks > 0 && h3_variants_traits(settings->respawn_traits) && strcmp(settings->respawn_traits, "unchanged"))
	{
		h3gt.builtin_role_known[_h3gt_role_respawned] = TRUE;
		h3gt_builtin_traits_set(h3_variants_traits(settings->respawn_traits), _h3gt_role_respawned, &h3gt.builtin_role_traits[_h3gt_role_respawned],
			h3gt.builtin_role_weapons[_h3gt_role_respawned]);
		platform_log("h3 gametypes: %s: a player has the respawn's traits for %d s", h3gt_builtins[builtin].name, (int)settings->respawn_traits_seconds);
	}
	/* (the carrier's speed is its trait set's: this engine's own Oddball slows or speeds its carrier besides) */
	if (variant->game_engine_index == game_engine_oddball && h3gt.builtin_role_known[_h3gt_role_carrier])
		variant->game_engine_variant.oddball.speed_with_ball = H3GT_ODDBALL_SPEED_NORMAL;
	return TRUE;
}

/* (game_engine.c, the host about to make an item of the map: its definition) a built-in variant's weapon set: the
weapon that replaces the one placed (a weapon the level has), -2: none is made (the set takes it off the map, the level
has no such weapon, or the variant has no grenades on the map and it is one); else the definition as it is */
long h3_gametypes_set_item(long definition_index)
{
	struct object_definition *definition;
	char const *path, *name;
	long replaced;

	if (!h3_level_direct_loaded() || definition_index == NONE || h3gt_builtin() == _h3gt_builtin_none)
		return definition_index;
	definition = object_definition_get(definition_index);
	name = tag_get_name(definition_index);
	if (!h3gt.builtin_settings.grenades_on_map && definition->object.type == _object_type_equipment && name && strstr(name, "grenade"))
		return -2;
	if (definition->object.type != _object_type_weapon || !h3gt.weapon_set[0])
		return definition_index;
	path = h3_variants_set_replaces(FALSE, h3gt.weapon_set, name);
	if (!path)
		return definition_index;
	replaced = path[0] ? h3gt_find_weapon_path(path) : NONE;
	if (h3gt.set_logged++ < 48)
		platform_log("h3 gametypes: weapon set '%s': %s on the map is %s%s", h3gt.weapon_set, name, replaced != NONE ? tag_get_name(replaced) :
			path[0] ? path : "taken off", replaced == NONE && path[0] ? " (the level has no such weapon: none made)" : "");
	return replaced != NONE ? replaced : -2;
}

/* (halo2_mode.c, a vehicle of the map about to be made, every machine) a built-in variant's vehicle set: the vehicle
that replaces the one placed, NONE: none is made; -2: the definition as it is */
long h3_gametypes_set_vehicle(long definition_index)
{
	struct tag_iterator tags;
	char const *path, *leaf;
	long tag_index;
	int pass;

	if (!h3_level_direct_loaded() || definition_index == NONE || h3gt.builtin == _h3gt_builtin_none || !h3gt.vehicle_set[0])
		return -2;
	path = h3_variants_set_replaces(TRUE, h3gt.vehicle_set, tag_get_name(definition_index));
	if (!path)
		return -2;
	leaf = strrchr(path, '\\') ? strrchr(path, '\\') + 1 : path;
	/* (a vehicle made of the level's own - under the modes' folders - before one of the engine's kit of that name) */
	for (pass = 0, tag_index = NONE; pass < 2 && tag_index == NONE && leaf[0]; pass++)
	{
		tag_iterator_new(&tags, 'vehi');
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			char const *name = tag_get_name(tag_index), *slash = name ? strrchr(name, '\\') : NULL;
			char const *last = slash ? slash + 1 : name;
			boolean own = name && (!strncmp(name, "h2\\", 3) || !strncmp(name, "h3\\", 3));

			if (last && (pass || own) && (!strcmp(last, leaf) || (!strncmp(last, "h3_", 3) && !strcmp(last + 3, leaf))))
				break;
		}
	}
	if (h3gt.set_logged++ < 48)
		platform_log("h3 gametypes: vehicle set '%s': %s on the map is %s%s", h3gt.vehicle_set, tag_get_name(definition_index),
			tag_index != NONE ? tag_get_name(tag_index) : path[0] ? path : "taken off", tag_index == NONE && path[0] ?
			" (the level has no such vehicle: none made)" : "");
	return tag_index;
}

/* a side's score in a round game: a team's */
static long h3gt_round_score(long side)
{
	return game_engine_get_team_score(side);
}

/* a round is over: the last ends the game, else the next starts after the pause (at once: pause FALSE) */
static void h3gt_round_ended(char const *why, boolean pause)
{
	long now = game_time_get();

	platform_log("h3 gametypes %ld: round %ld of %d is over (%s): this round %ld - %ld, in all %ld - %ld", now, h3gt.builtin_round,
		(int)h3gt.builtin_settings.rounds, why, h3gt_round_score(0) - h3gt.round_base[0], h3gt_round_score(1) - h3gt.round_base[1],
		h3gt_round_score(0), h3gt_round_score(1));
	if (h3gt.builtin_round >= h3gt.builtin_settings.rounds)
	{
		h3gt.rounds_over = TRUE;
		platform_log("h3 gametypes %ld: the last round is over: the game ends", now);
		game_engine_end_game();
		return;
	}
	h3_results_round_ended();
	h3gt.builtin_round_end_tick = pause ? now : now - H3GT_ROUND_PAUSE_TICKS;
	h3gt_tell_all(L"Round over");
}

/* (each tick, the host) a built-in variant's rounds */
static void h3gt_rounds_update(void)
{
	struct h3_variant_settings const *settings = &h3gt.builtin_settings;
	long now = game_time_get(), players[H3GT_PLAYERS], count, k;
	boolean one_flag = game_engine_get_variant()->game_engine_index == game_engine_ctf && settings->ctf_game == _h3_ctf_single_flag;

	if (settings->rounds <= 1 || h3gt.rounds_over || !game_engine_has_teams())
		return;
	/* (a round just begun: everyone starts it - the dead are back at once) */
	if (now < h3gt.round_respawn_tick)
	{
		count = h3gt_players(players, H3GT_PLAYERS, NONE, FALSE);
		for (k = 0; k < count; k++)
		{
			struct player_datum *player = player_get(players[k]);

			if (!h3gt_living(player) && player->respawn_timer > 1)
				player->respawn_timer = 1;
		}
	}
	if (h3gt.builtin_round_end_tick == NONE)
	{
		boolean won = settings->score_to_win > 0 && (h3gt_round_score(0) - h3gt.round_base[0] >= settings->score_to_win ||
			h3gt_round_score(1) - h3gt.round_base[1] >= settings->score_to_win);
		boolean timed = h3gt.round_ticks > 0 && now - h3gt.builtin_round_start_tick >= h3gt.round_ticks;

		/* (One Flag: the round ends as the sides change, in the flag's own update; a capture asks for the change) */
		if (one_flag)
			h3gt.ctf_cut = h3gt.ctf_cut || won;
		else if (won || timed)
			h3gt_round_ended(won ? "the score to win" : "its time", TRUE);
		return;
	}
	if (now - h3gt.builtin_round_end_tick < H3GT_ROUND_PAUSE_TICKS)
		return;
	h3gt.builtin_round++;
	h3gt.builtin_round_start_tick = now;
	h3gt.round_base[0] = h3gt_round_score(0);
	h3gt.round_base[1] = h3gt_round_score(1);
	h3gt.builtin_round_end_tick = NONE;
	h3gt.round_respawn_tick = now + H3GT_ROUND_RESPAWN_TICKS;
	count = h3gt_players(players, H3GT_PLAYERS, NONE, TRUE);
	for (k = 0; k < count; k++)
		unit_kill_no_statistics(player_get(players[k])->unit_index);
	platform_log("h3 gametypes %ld: round %ld of %d starts: %ld living players start again", now, h3gt.builtin_round, (int)settings->rounds, count);
	h3gt_tell_all(L"A new round");
}

/* (game_engine_ctf.c, the host's single flag game, each tick before it looks at its timer: at 0, with the flag in
nobody's hands, the sides change) One Flag's rounds: a capture ends the round - the sides change now -, and each change
is a round's end; after the last round's nothing changes any more */
void h3_gametypes_ctf_swap_timer(long *timer, boolean carried)
{
	if (!timer || h3gt_builtin() == _h3gt_builtin_none || h3gt.builtin_settings.rounds <= 1 || !h3gt_host() ||
		game_engine_get_variant()->game_engine_index != game_engine_ctf)
	{
		return;
	}
	if (h3gt.rounds_over)
	{
		*timer = MAX(*timer, 1);
		return;
	}
	if (h3gt.ctf_cut && !carried)
		*timer = 0;
	if (*timer == 0 && !carried && h3gt.builtin_round_end_tick == NONE)
	{
		h3gt_round_ended(h3gt.ctf_cut ? "a capture" : "its time", FALSE);
		h3gt.ctf_cut = FALSE;
		if (h3gt.rounds_over)
			*timer = 1;
	}
}

/* (game_engine_slayer.c, the host, a player killed by himself or by one of his side) the points the killer's score
changes by: a built-in variant's own for a suicide or a betrayal (Elimination: none), else the one point Slayer takes */
long h3_gametypes_slayer_penalty(long killing_player_index, long dead_player_index)
{
	if (h3gt_builtin() == _h3gt_builtin_none || h3gt.builtin_settings.type != _h3_variant_slayer)
		return -1;
	/* (a round beginning: the players started again died of no one's doing - not a suicide) */
	if (killing_player_index == dead_player_index && h3gt.builtin_round > 1 && game_time_get() < h3gt.round_respawn_tick)
		return 0;
	return killing_player_index == dead_player_index ? h3gt.builtin_settings.suicide_points : h3gt.builtin_settings.betrayal_points;
}

/* ---------- a flag stand on a vehicle

Sandtrap's two Capture the Flag stands are on its Elephants' upper decks, 2.5 units over the sand. This engine's
flag is put at its stand's place and then falls as any item does until something holds it; nothing of a vehicle
holds an item, so after every reset the flag fell through the deck to the sand and lay there, away from its
stand.

A flag at home - nobody has taken it since its last reset - that falls from where the reset put it (more than
H3GT_STAND_FALL: a stand with nothing under it) is put back and held there from then on, on the host; a flag whose stand
is on the ground settles as before. And a stand that lies inside a big vehicle's bounds when the game starts rides that vehicle: its place (the
level's flag point, which the reset, the capture and the nav points all read) is kept at the same spot of the vehicle
as it drives, on every machine.

That the stand belongs to the vehicle is the level's word: the stand's placement names its parent object, and where
that is a vehicle the level places, the stand rides the vehicle made at that place (h3_level_ctf_stand_parent). A
stand whose placement names none rides nothing, wherever it stands.
HALO_H3_FLAG_STAND_PARENT=0: taken from where the stand is placed instead (inside a vehicle's bounding sphere, a
vehicle over H3GT_STAND_VEHICLE_RADIUS across), as before. HALO_H3_FLAG_STANDS=0: none of this. */

enum
{
	H3GT_STAND_BIND_TICK = 45,
	/* (the flag's own bit: someone has taken it since it was last put on its stand - game_engine_ctf.c) */
	H3GT_FLAG_HANDLED_BIT = 6,
};

/* how far from its placement the stand's parent vehicle is looked for when the stands are bound (a second and a half
into the game: it has settled on its wheels, not driven) */
#define H3GT_STAND_PARENT_REACH 3.0f
/* the least bounding radius of a vehicle a stand can stand on (an Elephant's is over 5; a Warthog's about 1) */
#define H3GT_STAND_VEHICLE_RADIUS 3.0f
/* a flag at home this far from where it was put has fallen or been pushed: put back */
#define H3GT_STAND_SLACK 0.02f
/* a flag at home that has sunk this far under where it was put has nothing to stand on */
#define H3GT_STAND_FALL 0.3f

static struct
{
	long last_tick;
	boolean bound;
	struct
	{
		long vehicle;           /* (NONE: the stand does not ride) */
		real_point3d local;     /* (the stand's place in the vehicle's frame: along its forward, left and up) */
		long flag;              /* (the flag object at home, NONE) */
		real_point3d home;      /* (where the last reset put it) */
		boolean held;           /* (it fell from there once: held from then on) */
	} stands[2];
} h3gt_stands = { 0, FALSE, { { NONE, { 0 }, NONE, { 0 }, FALSE }, { NONE, { 0 }, NONE, { 0 }, FALSE } } };

static struct scenario_netgame_flag *h3gt_stand_point(short team)
{
	struct scenario *scenario = global_scenario_get();
	long k;

	for (k = 0; scenario && k < scenario->netgame_flags.count; k++)
	{
		struct scenario_netgame_flag *flag = TAG_BLOCK_GET_ELEMENT(&scenario->netgame_flags, k, struct scenario_netgame_flag);

		if (flag->type == _netgame_flag_ctf_flag && flag->team_index == team)
			return flag;
	}
	return NULL;
}

static void h3gt_stands_bind(void)
{
	short team;

	for (team = 0; team < 2; team++)
	{
		struct scenario_netgame_flag *point = h3gt_stand_point(team);
		struct object_iterator vehicles;
		struct object_datum *vehicle;
		real best = 1e12f;
		boolean by_parent = !(getenv("HALO_H3_FLAG_STAND_PARENT") && !atoi(getenv("HALO_H3_FLAG_STAND_PARENT")));
		float parent[3], placed[3];
		real_point3d parent_place;

		h3gt_stands.stands[team].vehicle = NONE;
		if (by_parent && (!point || !h3_level_ctf_stand_parent(team, parent)))
			continue;
		if (by_parent)
			parent_place.x = parent[0], parent_place.y = parent[1], parent_place.z = parent[2];
		object_iterator_new(&vehicles, _object_mask_vehicle, 0);
		while (point && (vehicle = (struct object_datum *)object_iterator_next(&vehicles)) != NULL)
		{
			real radius = vehicle->object.bounding_sphere_radius, d = distance_squared3d(&vehicle->object.bounding_sphere_center, &point->position);
			real_vector3d offset, left;

			/* (the vehicle made where the parent is placed: the nearest to that place, within H3GT_STAND_PARENT_REACH) */
			if (by_parent)
			{
				d = distance_squared3d(&vehicle->object.position, &parent_place);
				if (d > H3GT_STAND_PARENT_REACH * H3GT_STAND_PARENT_REACH || d >= best)
					continue;
			}
			else if (radius < H3GT_STAND_VEHICLE_RADIUS || d > radius * radius || d >= best)
				continue;
			best = d;
			/* (the stand as the level places it for symmetric games: a One Flag game may have put the team's point
			elsewhere by now) */
			if (!h3_level_ctf_stand_place(team, FALSE, placed, NULL))
				placed[0] = point->position.x, placed[1] = point->position.y, placed[2] = point->position.z;
			offset.i = placed[0] - vehicle->object.position.x;
			offset.j = placed[1] - vehicle->object.position.y;
			offset.k = placed[2] - vehicle->object.position.z;
			cross_product3d(&vehicle->object.up, &vehicle->object.forward, &left);
			h3gt_stands.stands[team].vehicle = vehicles.index;
			h3gt_stands.stands[team].local.x = dot_product3d(&offset, &vehicle->object.forward);
			h3gt_stands.stands[team].local.y = dot_product3d(&offset, &left);
			h3gt_stands.stands[team].local.z = dot_product3d(&offset, &vehicle->object.up);
		}
		if (h3gt_stands.stands[team].vehicle != NONE)
			platform_log("h3 gametypes: team %d's flag stand at %.1f %.1f %.1f rides %s", (int)team, point->position.x, point->position.y,
				point->position.z, tag_get_name(object_get(h3gt_stands.stands[team].vehicle)->definition_index));
	}
}

/* ---------- One Flag on the level's own asymmetric stands

A level places each team's flag stand for every game, for symmetric games only or for asymmetric games only. This
engine's single flag game stood on the two symmetric stands. A One Flag game on a level with a stand for asymmetric
games only (Orbital's, in front of the lower base) is played on the asymmetric ones: the defenders' flag stands
where the level places the defending side's asymmetric stand, and the attackers bring it to the attacking side's.

The level names the sides by team: the team with the asymmetric stand defends. When the sides change with the round
the other team defends the same stand, as on the disc, where the teams trade places: here the two stands' teams are
exchanged, and so are the teams of the level's starting places, so each side starts from the base it now holds. Every
machine does it alike, from the flag's team, which the host's game carries. Any other game has the stands and the
starting places as the level was made.

STAND-IN: the starting places exchanged are every one with a team; whether the level also places respawn areas for
asymmetric games only is not read. HALO_H3_ONE_FLAG_PLACES=0: the symmetric stands, as before. */

static struct
{
	unsigned long generation;
	boolean placed;         /* (the stands' points are the asymmetric ones) */
	boolean exchanged;      /* (the starting places' teams are exchanged) */
	short defender;         /* (the team defending now) */
	short side;             /* (the level's defending side: the team with the stand for asymmetric games only) */
} h3gt_one_flag = { 0, FALSE, FALSE, NONE, 0 };

/* the team whose placed stand - and the vehicle it rides, if any - team's stand is now (NONE: a stand for asymmetric
games only, which rides nothing) */
static short h3gt_stand_source(short team)
{
	if (!h3gt_one_flag.placed)
		return team;
	return team == h3gt_one_flag.defender ? (short)NONE : (short)(1 - h3gt_one_flag.side);
}

static void h3gt_one_flag_starts_exchange(void)
{
	struct scenario *scenario = global_scenario_get();
	long k;

	for (k = 0; scenario && k < scenario->players.count; k++)
	{
		struct player_starting_location *start = TAG_BLOCK_GET_ELEMENT(&scenario->players, k, struct player_starting_location);

		if (start->team_index == 0 || start->team_index == 1)
			start->team_index ^= 1;
	}
	h3gt_one_flag.exchanged = !h3gt_one_flag.exchanged;
}

/* (each tick of any game, every machine) */
static void h3gt_one_flag_update(void)
{
	extern unsigned long halo_map_generation;
	struct game_variant const *variant = game_engine_running() ? game_engine_get_variant() : NULL;
	boolean wanted, own[2] = { FALSE, FALSE };
	float places[2][3];
	short side, team, defender = NONE;
	struct object_iterator weapons;
	struct object_datum *object;
	long flag = NONE;

	if (!h3_level_direct_loaded() || !variant)
		return;
	/* (a level made anew has its stands and starting places as made) */
	if (h3gt_one_flag.generation != halo_map_generation)
	{
		h3gt_one_flag.generation = halo_map_generation;
		h3gt_one_flag.placed = h3gt_one_flag.exchanged = FALSE;
		h3gt_one_flag.defender = NONE;
	}
	wanted = variant->game_engine_index == game_engine_ctf && h3gt_builtin() != _h3gt_builtin_none &&
		h3gt.builtin_settings.ctf_game == _h3_ctf_single_flag && variant->game_engine_variant.ctf.single_flag_time > 0 &&
		!(getenv("HALO_H3_ONE_FLAG_PLACES") && !atoi(getenv("HALO_H3_ONE_FLAG_PLACES"))) &&
		h3_level_ctf_stand_place(0, TRUE, places[0], &own[0]) && h3_level_ctf_stand_place(1, TRUE, places[1], &own[1]) && (own[0] || own[1]);
	if (!wanted)
	{
		if (h3gt_one_flag.exchanged)
			h3gt_one_flag_starts_exchange();
		for (team = 0; team < 2 && h3gt_one_flag.placed; team++)
		{
			struct scenario_netgame_flag *point = h3gt_stand_point(team);
			float place[3];

			if (point && h3_level_ctf_stand_place(team, FALSE, place, NULL))
				point->position.x = place[0], point->position.y = place[1], point->position.z = place[2];
		}
		h3gt_one_flag.placed = FALSE;
		h3gt_one_flag.defender = NONE;
		return;
	}
	/* (the flag's team defends) */
	object_iterator_new(&weapons, _object_mask_weapon, 0);
	while ((object = (struct object_datum *)object_iterator_next(&weapons)) != NULL)
	{
		if (weapon_is_flag(weapons.index) && VALID_INDEX(object->object.owner_team_index, 2))
		{
			flag = weapons.index;
			defender = object->object.owner_team_index;
			break;
		}
	}
	if (defender == NONE)
		defender = h3gt_one_flag.defender;
	if (defender == NONE || (defender == h3gt_one_flag.defender && h3gt_one_flag.placed))
		return;
	/* (the level's defending side: the team with a stand for asymmetric games only) */
	side = own[0] ? 0 : 1;
	for (team = 0; team < 2; team++)
	{
		struct scenario_netgame_flag *point = h3gt_stand_point(team);
		float const *place = places[team == defender ? side : 1 - side];

		if (point)
			point->position.x = place[0], point->position.y = place[1], point->position.z = place[2];
	}
	if ((defender != side) != h3gt_one_flag.exchanged)
		h3gt_one_flag_starts_exchange();
	h3gt_one_flag.placed = TRUE;
	h3gt_one_flag.defender = defender;
	h3gt_one_flag.side = side;
	platform_log("h3 gametypes %ld: One Flag on the level's asymmetric stands: team %d defends the flag at %.1f %.1f %.1f, team %d brings it to "
		"%.1f %.1f %.1f%s", (long)game_time_get(), (int)defender, places[side][0], places[side][1], places[side][2], 1 - (int)defender,
		places[1 - side][0], places[1 - side][1], places[1 - side][2], h3gt_one_flag.exchanged ?
		" (the sides changed: the starting places' teams exchanged)" : "");
	/* (the host: the flag at home is stood on the stand it now has) */
	if (h3gt_host() && flag != NONE && (object = object_try_and_get(flag)) != NULL && object->object.parent_object_index == NONE &&
		!TEST_FLAG(((struct weapon_datum *)object)->weapon.flags, H3GT_FLAG_HANDLED_BIT))
	{
		real_vector3d forward = object->object.forward, up = object->object.up;
		real_point3d home;

		home.x = places[side][0], home.y = places[side][1], home.z = places[side][2];
		object_set_position(flag, &home, &forward, &up);
		csmemset(&object->object.translational_velocity, 0, sizeof(object->object.translational_velocity));
	}
}

/* (each tick, every machine) */
static void h3gt_stands_update(void)
{
	static int off = -1;
	long now;
	short team;
	struct object_iterator weapons;
	struct object_datum *object;

	if (off < 0)
		off = getenv("HALO_H3_FLAG_STANDS") && !atoi(getenv("HALO_H3_FLAG_STANDS"));
	if (off || !h3_level_direct_loaded() || !game_engine_running() || game_engine_get_variant()->game_engine_index != game_engine_ctf)
		return;
	now = game_time_get();
	if (now < h3gt_stands.last_tick || !h3gt_stands.last_tick)
	{
		h3gt_stands.bound = FALSE;
		for (team = 0; team < 2; team++)
		{
			h3gt_stands.stands[team].vehicle = h3gt_stands.stands[team].flag = NONE;
			h3gt_stands.stands[team].held = FALSE;
		}
	}
	h3gt_stands.last_tick = MAX(now, 1);
	if (!h3gt_stands.bound && now >= H3GT_STAND_BIND_TICK)
	{
		h3gt_stands.bound = TRUE;
		h3gt_stands_bind();
	}
	/* (a stand on a vehicle: at the same spot of it) */
	for (team = 0; team < 2; team++)
	{
		short source = h3gt_stand_source(team);
		struct scenario_netgame_flag *point = source != NONE && h3gt_stands.stands[source].vehicle != NONE ? h3gt_stand_point(team) : NULL;
		struct object_datum *vehicle = point ? (struct object_datum *)object_try_and_get(h3gt_stands.stands[source].vehicle) : NULL;
		real_point3d const *local = &h3gt_stands.stands[source != NONE ? source : team].local;
		real_vector3d left;

		if (!vehicle)
			continue;
		cross_product3d(&vehicle->object.up, &vehicle->object.forward, &left);
		point->position.x = vehicle->object.position.x + local->x * vehicle->object.forward.i + local->y * left.i + local->z * vehicle->object.up.i;
		point->position.y = vehicle->object.position.y + local->x * vehicle->object.forward.j + local->y * left.j + local->z * vehicle->object.up.j;
		point->position.z = vehicle->object.position.z + local->x * vehicle->object.forward.k + local->y * left.k + local->z * vehicle->object.up.k;
	}
	if (!h3gt_host())
		return;
	/* (the flags at home held on their stands) */
	object_iterator_new(&weapons, _object_mask_weapon, 0);
	while ((object = (struct object_datum *)object_iterator_next(&weapons)) != NULL)
	{
		struct weapon_datum *weapon = (struct weapon_datum *)object;
		struct scenario_netgame_flag *point;
		real_point3d home;

		team = object->object.owner_team_index;
		if (!weapon_is_flag(weapons.index) || !VALID_INDEX(team, 2) || !(point = h3gt_stand_point(team)))
			continue;
		if (object->object.parent_object_index != NONE || TEST_FLAG(weapon->weapon.flags, H3GT_FLAG_HANDLED_BIT))
		{
			h3gt_stands.stands[team].flag = NONE;
			continue;
		}
		/* (just reset: where it was put is its home; a riding stand's home is the stand) */
		if (h3gt_stands.stands[team].flag != weapons.index)
		{
			h3gt_stands.stands[team].flag = weapons.index;
			h3gt_stands.stands[team].home = object->object.position;
			/* (only a flag put on its stand: one that lies elsewhere untaken - a round's start elsewhere - is left) */
			if (distance_squared3d(&object->object.position, &point->position) > 1.0f)
			{
				h3gt_stands.stands[team].flag = NONE;
				continue;
			}
		}
		home = h3gt_stand_source(team) != NONE && h3gt_stands.stands[h3gt_stand_source(team)].vehicle != NONE ? point->position :
			h3gt_stands.stands[team].home;
		if (!h3gt_stands.stands[team].held)
		{
			if (object->object.position.z > home.z - H3GT_STAND_FALL)
				continue;
			h3gt_stands.stands[team].held = TRUE;
			platform_log("h3 gametypes %ld: team %d's flag fell from its stand at %.1f %.1f %.1f (nothing holds it there): held on the stand from now on",
				now, (int)team, home.x, home.y, home.z);
		}
		if (distance_squared3d(&object->object.position, &home) > H3GT_STAND_SLACK * H3GT_STAND_SLACK)
		{
			real_vector3d forward = object->object.forward, up = object->object.up;

			object_set_position(weapons.index, &home, &forward, &up);
		}
		csmemset(&object->object.translational_velocity, 0, sizeof(object->object.translational_velocity));
		if (h3gt_log() && now % (10 * TICKS_PER_SECOND) == 0)
			platform_log("h3 gametypes %ld: team %d's flag is held on its stand at %.2f %.2f %.2f", now, (int)team, object->object.position.x,
				object->object.position.y, object->object.position.z);
	}
}

/* ---------- the game's hooks */

/* (game_engine_update, each tick) */
void h3_gametypes_update(void)
{
	long kind = h3gt_kind(), now;
	boolean juggernaut = h3gt_juggernaut_game(), builtin = h3gt_builtin() != _h3gt_builtin_none;

	h3gt_one_flag_update();
	h3gt_stands_update();
	if (kind == _h3gt_none && !juggernaut && !builtin)
		return;
	now = game_time_get();
	if (now < h3gt.last_tick || h3gt.last_tick == 0)
	{
		long juggernaut_none_tick = h3gt.juggernaut_none_tick;

		h3gt_new_game();
		/* (Juggernaut's own count, started by the stock game before this update) */
		if (juggernaut)
			h3gt.juggernaut_none_tick = juggernaut_none_tick;
	}
	h3gt.last_tick = MAX(now, 1);
	/* (Halo 3's juggernaut runs at everyone's speed; this engine's is slowed to three quarters. Set on the game's own
	variant, on every machine, whichever way the game was started) */
	if (juggernaut && h3gt_traits_on())
	{
		struct game_variant *variant = (struct game_variant *)game_engine_get_variant();

		if (variant->game_engine_variant.oddball.speed_with_ball != H3GT_ODDBALL_SPEED_NORMAL)
		{
			variant->game_engine_variant.oddball.speed_with_ball = H3GT_ODDBALL_SPEED_NORMAL;
			platform_log("h3 gametypes %ld: juggernaut: the juggernaut's speed is everyone's", now);
		}
	}
	if (h3gt_host())
	{
		if (kind == _h3gt_infection)
			h3gt_infection_update();
		else if (kind == _h3gt_vip)
			h3gt_vip_update();
		if (builtin)
			h3gt_rounds_update();
		if (h3gt_traits_on())
			h3gt_traits_update();
	}
	h3gt_waypoints_update(kind);
}

/* (h3_hud.c, h3_hud_scoreboard.c, the carnage report) Infection is played on two teams - the humans and the zombies,
which a player changes as he is infected - but scored by the player, as Halo 3's is: its score displays and its report
list the players and name the player with the most points, not a team */
boolean h3_gametypes_scored_by_player(void)
{
	return h3gt_kind() == _h3gt_infection;
}

/* (game_engine_should_end_game) a team game ends when only one team has players left. Infection is such a game on
purpose - its last human becomes a zombie, and its rounds end it */
boolean h3_gametypes_one_team_plays(void)
{
	return h3gt_kind() == _h3gt_infection && !h3gt.over;
}

/* (game_engine_slayer.c, a player killed by another of the other side, on the host) whether the kill scores its
point: every one in Infection, the other team's VIP's alone in VIP */
boolean h3_gametypes_kill_scores(long killing_player_index, long dead_player_index)
{
	long kind = h3gt_kind();
	struct player_datum *dead = dead_player_index != NONE ? player_try_and_get(dead_player_index) : NULL;
	struct player_datum *killer = killing_player_index != NONE ? player_try_and_get(killing_player_index) : NULL;

	if (kind != _h3gt_vip || !dead || !killer || !VALID_INDEX(dead->team_index, 2) || !VALID_INDEX(killer->team_index, 2))
		return TRUE;
	/* (a team without a VIP: the player whose kill this is becomes it) */
	if ((h3gt.vip[killer->team_index] == NONE || h3gt.vip_died[killer->team_index]) && h3gt.vip_next[killer->team_index] == NONE)
		h3gt.vip_next[killer->team_index] = killing_player_index;
	if (h3gt.vip[dead->team_index] != dead_player_index)
		return FALSE;
	platform_log("h3 gametypes %ld: vip: team %ld's VIP killed by player %ld: a point", (long)game_time_get(), (long)dead->team_index,
		h3gt_absolute(killing_player_index));
	return TRUE;
}

/* (game_engine_player_killed, every death, on the host) Infection: a human who dies comes back a zombie; VIP: a
team's VIP who dies is its VIP no more */
void h3_gametypes_player_died(long dead_player_index)
{
	long kind = h3gt_kind(), absolute = h3gt_absolute(dead_player_index);
	struct player_datum *dead = dead_player_index != NONE ? player_try_and_get(dead_player_index) : NULL;

	if (kind == _h3gt_none || !h3gt_host() || !dead || absolute == NONE)
		return;
	if (kind == _h3gt_infection && h3gt.assigned && dead->team_index == H3GT_HUMANS)
		h3gt.infect[absolute] = TRUE;
	if (kind == _h3gt_vip && VALID_INDEX(dead->team_index, 2) && h3gt.vip[dead->team_index] == dead_player_index)
	{
		h3gt.vip_died[dead->team_index] = TRUE;
		h3gt.vip_next[dead->team_index] = NONE;
		platform_log("h3 gametypes %ld: vip: team %ld's VIP died", (long)game_time_get(), (long)dead->team_index);
	}
}

/* ---------- Juggernaut */

/* (game_engine_oddball.c, the host, a Juggernaut game without a juggernaut) on a Halo 3 level: a living player picked
at random once the game has been without one for 3 s; NONE: not yet, or not a Halo 3 level */
long h3_gametypes_juggernaut_pick(void)
{
	long players[H3GT_PLAYERS], count, now = game_time_get();

	if (!h3_level_direct_loaded())
		return NONE;
	if (h3gt.juggernaut_none_tick == NONE || now < h3gt.juggernaut_none_tick || now - h3gt.juggernaut_none_tick > 60 * TICKS_PER_SECOND)
		h3gt.juggernaut_none_tick = now;
	if (now - h3gt.juggernaut_none_tick < H3GT_JUGGERNAUT_DELAY_TICKS || (count = h3gt_players(players, H3GT_PLAYERS, NONE, TRUE)) < 1)
		return NONE;
	h3gt.juggernaut_none_tick = NONE;
	platform_log("h3 gametypes %ld: juggernaut: a player picked at random of %ld living", now, count);
	return players[random_range(0, (short)count)];
}

/* ---------- Territories */

/* (h3_level.c, a multiplayer level's objects read) the level's territories: none, then each */
void h3_gametypes_territories_clear(char const *map_name)
{
	h3gt.territory_count = 0;
	snprintf(h3gt.territory_map, sizeof(h3gt.territory_map), "%s", map_name ? map_name : "");
}

void h3_gametypes_territory_add(float const position[3], float radius, float below, float above)
{
	long k = h3gt.territory_count;

	if (k >= MAXIMUM_TERRITORIES)
		return;
	h3gt.territory_centers[k].x = position[0];
	h3gt.territory_centers[k].y = position[1];
	h3gt.territory_centers[k].z = position[2];
	h3gt.territory_radii[k] = radius > 0.1f && radius < 100.0f ? radius : 2.5f;
	h3gt.territory_below[k] = below >= 0.1f && below < 100.0f ? below : 0.5f;
	h3gt.territory_above[k] = above >= 0.9f && above < 100.0f ? above : 2.0f;
	h3gt.territory_count++;
}

/* (game_engine_initialize_for_new_map, a Territories game starting) whether the level is a Halo 3 one with
territories: they are given to Territories' game */
boolean h3_gametypes_territories_level(void)
{
	if (!h3_level_direct_loaded() || h3gt.territory_count <= 0)
		return FALSE;
	h2_territories_level_set(h3gt.territory_map, h3gt.territory_count, h3gt.territory_centers, h3gt.territory_radii, h3gt.territory_below,
		h3gt.territory_above);
	return TRUE;
}

/* ---------- the game results (h3_results.c) */

/* the game type a Slayer variant plays here: Infection (1), VIP (2), else none (0) */
long h3_gametypes_kind_played(void)
{
	return h3gt_kind();
}

/* a team's VIP now (NONE: none, or not a VIP game) */
long h3_gametypes_vip_of_team(long team)
{
	return h3gt_kind() == _h3gt_vip && VALID_INDEX(team, 2) ? h3gt.vip[team] : NONE;
}

/* the zombies' team while an Infection round's sides are set (NONE: not now) */
long h3_gametypes_infection_zombies(void)
{
	return h3gt_kind() == _h3gt_infection && h3gt.assigned && !h3gt.over ? H3GT_ZOMBIES : NONE;
}
