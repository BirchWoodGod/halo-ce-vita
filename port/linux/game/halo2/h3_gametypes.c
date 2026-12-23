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
#include "items/weapons.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "cache/cache_files.h"
#include "text/unicode.h"
#include "units/unit_definitions.h"
#include "units/units.h"

#include "h2_port.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean network_game_distributed_client(void);
boolean halo3_mode_active(void);
boolean h3_level_direct_loaded(void);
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
};

static struct h3gt_traits const h3gt_role_traits[] =
{
	/* none */       { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, _h3gt_vehicles_full, FALSE, FALSE, FALSE },
	/* zombie */     { 1.0f, 1.0f, 1.0f, 1.0f, 0.75f, _h3gt_vehicles_none, TRUE, FALSE, FALSE },
	/* last human */ { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, _h3gt_vehicles_full, FALSE, FALSE, TRUE },
	/* juggernaut */ { 1.25f, 1.0f, 2.0f, 0.5f, 1.0f, _h3gt_vehicles_none, FALSE, FALSE, TRUE },
	/* VIP */        { 1.0f, 0.9f, 2.0f, 0.5f, 1.0f, _h3gt_vehicles_passenger, FALSE, TRUE, TRUE },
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
	/* the level's territories */
	long territory_count;
	real_point3d territory_centers[MAXIMUM_TERRITORIES];
	real territory_radii[MAXIMUM_TERRITORIES];
	real territory_below[MAXIMUM_TERRITORIES];
	real territory_above[MAXIMUM_TERRITORIES];
	char territory_map[64];
} h3gt = { .vip = { NONE, NONE }, .vip_next = { NONE, NONE }, .juggernaut_none_tick = NONE };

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

/* (game_engine_get_variant_by_name) Halo 3's game types by name; and on a
Halo 3 game this engine's Juggernaut and Territories with Halo 3's times */
boolean h3_gametypes_variant_by_name(char const *name, struct game_variant *variant)
{
	if (!name || !variant)
		return FALSE;
	if (!strcmp(name, "infection"))
		h3gt_build(variant, _h3gt_infection);
	else if (!strcmp(name, "vip"))
		h3gt_build(variant, _h3gt_vip);
	else if (!strcmp(name, "juggernaut") && halo3_mode_active())
	{
		/* (Halo 3's: 10 points, respawn 5 s, a suicide 10 s more; its juggernaut runs at everyone's speed - this
		engine's is slowed to three quarters) */
		build_game_variant_juggernaut(variant);
		variant->universal_variant.suicide_penalty = 10 * TICKS_PER_SECOND;
		if (h3gt_traits_on())
			variant->game_engine_variant.oddball.speed_with_ball = H3GT_ODDBALL_SPEED_NORMAL;
	}
	else if (!strcmp(name, "territories") && halo3_mode_active())
	{
		/* (Halo 3's: every territory of the map, 30 s to take one, respawn 10 s, a suicide 10 s more; the score is this
		engine's - a second for each territory held each second, to 5 minutes) */
		build_game_variant_territories(variant);
		territories_variant_set(variant, MAXIMUM_TERRITORIES, 30, 30);
		variant->universal_variant.suicide_penalty = 10 * TICKS_PER_SECOND;
	}
	else
		return FALSE;
	return TRUE;
}

/* (h3_net.c, the lobby's game) the name of a game type played on another's game engine; NULL: the engine's own */
char const *h3_gametypes_variant_name(struct game_variant const *variant)
{
	boolean territories_variant(struct game_variant const *variant);
	boolean assault_variant(struct game_variant const *variant);
	enum
	{
		/* (this engine's Juggernaut: Oddball with its third ball type, game_engine_oddball.c) */
		BALL_TYPE_JUGGERNAUT = 2,
	};

	if (!variant)
		return NULL;
	switch (h3gt_kind_of(variant))
	{
	case _h3gt_infection: return "infection";
	case _h3gt_vip: return "vip";
	}
	if (territories_variant(variant))
		return "territories";
	if (assault_variant(variant))
		return "bomb";
	if (variant->game_engine_index == game_engine_oddball &&
		variant->game_engine_variant.oddball.oddball_ball_type == BALL_TYPE_JUGGERNAUT)
	{
		return "juggernaut";
	}
	return NULL;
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
	return _h3gt_role_none;
}

static struct h3gt_traits const *h3gt_traits_of(long player_index)
{
	return &h3gt_role_traits[h3gt_role(player_index)];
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
		player_get(player_index)->speed_multiplier, weapons,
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
		struct h3gt_traits const *traits = &h3gt_role_traits[role];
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
		h3gt.trait_shield[absolute] = unit->object.shield_vitality;
		if (role != _h3gt_role_none && h3gt_log() && game_time_get() % TICKS_PER_SECOND == 0)
			h3gt_traits_log(players[k], absolute, role, unit);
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
	return !h3gt.giving && h3gt_traits_of(unit->unit.player_index)->sword_only;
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

/* ---------- the game's hooks */

/* (game_engine_update, each tick) */
void h3_gametypes_update(void)
{
	long kind = h3gt_kind(), now;
	boolean juggernaut = h3gt_juggernaut_game();

	if (kind == _h3gt_none && !juggernaut)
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
