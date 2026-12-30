/*
GAME_MODES.C

The game modes layer (game_modes.h, docs/modes.md): what the gametype's
further options make of a game, on every machine alike.

The rules are OpenCE's version 35 rules, written from our own
specification of them (nothing of theirs was read for this), so that our
players join their SWAT, Hardcore, Gun Game and Infection games and their
players join ours, and one game means the same on both. The modes were
first made by OpenCE's contributors; the credit is in docs/modes.md.

Where each rule lives:
- the variant's overrides at the game's start: game_mode_variant_overrides,
  from network_game_manager.c as the game's variant is set;
- SWAT's headshots: objects/damage.c, as damage is dealt (the host alone
  deals damage);
- Hardcore's motion sensor: game_engine.c's HUD gates;
- Hardcore's aim: aim_assist.c (the controller) and
  port/linux/game/network_distributed.c (the mouse, with the host's policy);
- Hardcore's restore: game_engine_player_killed;
- Gun Game and Infection: below, each in its own section, through the
  layer's shared rules.

The layer's shared rules (game_modes.h, "the layer's shared rules") are
what the modes and the Bomb game types both use: loadouts and host-given
weapons (game_engine_postspawn_player_update, game_engine_update), pickup
rules (game_engine_allow_pick_up), the damage of a kill (objects/damage.c)
and team change (port/linux/game/team_change.c). The Bomb game types keep
their engine, their traits and their Delta capabilities
(game_engine_bomb.c); what they share with the modes is asked through here.
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "game_engine.h"
#include "game_engine_playlist.h"
#include "game_engine_slayer.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "game.h"
#include "players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "interface/hud_messaging.h"
#include "text/unicode.h"
#include "../../port/linux/game/network_rules.h"

#include "game_modes.h"
#include "halo2_mode.h" /* port: port/linux/game/halo2_mode.c */

#ifdef HALO_GAME_BROWSER

/* ---------- globals */

/* the game's further options, as the network game gave them (the defaults
until it does) */
static byte game_mode_options[GAME_MODE_OPTIONS_SIZE] = { 0 };
static boolean game_mode_options_given = FALSE;

/* the layer's own state of the game on its map */
static struct
{
	/* the damage category of the kill being counted, or NONE */
	short kill_damage_category;
	/* the layer is putting a weapon in a unit's hands */
	boolean giving_weapon;
	/* Gun Game: the game's weapon list (network_rules.h's
	NETWORK_RULES_GUN_*, the host's shuffled in a random game), its length,
	and each weapon's definition on this map */
	byte gun_list[NETWORK_RULES_GUN_GAME_WEAPONS];
	short gun_count;
	long gun_definitions[NETWORK_RULES_GUN_GAME_WEAPONS];
	/* ... and when the host last gave each player a weapon (a game tick),
	by the player's absolute index */
	long gun_given_time[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
} game_mode_globals = { NONE, FALSE, { 0 }, 0, { 0 }, { 0 } };

/* ---------- private code */

/* (objects/damage.c's _damage_category_melee, as units.c names it too) */
#define _game_mode_damage_category_melee 6

/* (Gun Game's, below) */
static boolean gun_game(void);
static void gun_game_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire);
/* (networking/network_server_manager_internal.h's) */
struct network_game *network_game_server_get_game(struct network_game_server *server);

/* (Infection's, below) */
static boolean infection(void);
static int infection_player_role(long player_index);
static void infection_player_killed(long killing_player_index, long dead_player_index);

static byte const *options_now(void)
{
	if (!game_mode_options_given)
	{
		network_rules_extended_options_default(game_mode_options);
		game_mode_options_given = TRUE;
	}
	return game_mode_options;
}

/* the modes the game plays now, by its engine's own variant */
static unsigned needed_now(void)
{
	struct game_variant const *variant = game_engine_get_variant();

	if (!variant || !variant->game_engine_index)
		return 0;
	return network_rules_modes_needed(options_now(), variant->game_engine_index, variant->universal_variant.teams != 0);
}

/* the host of the game: the game's server, or a game played alone */
static boolean host(void)
{
	return !network_game_distributed_client();
}

/* ---------- public code */

void game_mode_options_set(
	byte const *options)
{
	if (options)
		csmemcpy(game_mode_options, options, GAME_MODE_OPTIONS_SIZE);
	else
		network_rules_extended_options_default(game_mode_options);
	network_rules_extended_options_sanitize(game_mode_options);
	game_mode_options_given = TRUE;
}

byte const *game_mode_options_get(
	void)
{
	return options_now();
}

void game_mode_options_default(
	byte *options)
{
	network_rules_extended_options_default(options);
}

long game_mode_active(
	void)
{
	struct game_variant const *variant = game_engine_get_variant();
	int hardcore;

	/* (Headhunter, King's, needs no mode of the machines: by the options
	themselves) */
	if (variant && variant->game_engine_index == game_engine_king &&
		network_rules_extended_options_engine_mode(options_now(), NETWORK_RULES_ENGINE_KING,
			variant->universal_variant.teams != 0, &hardcore) == NETWORK_RULES_MODE_HEADHUNTER)
	{
		return NETWORK_RULES_MODE_HEADHUNTER;
	}
	return network_rules_modes_mode(needed_now(), &hardcore);
}

boolean game_mode_hardcore(
	void)
{
	return (needed_now() & NETWORK_RULES_MODES_HARDCORE) != 0;
}

byte game_mode_starting_grenades(
	long grenade_type)
{
	switch (grenade_type)
	{
	case _unit_grenade_human_fragmentation:
		return options_now()[NETWORK_RULES_OPTION_FRAG_GRENADES];
	case _unit_grenade_covenant_plasma:
		return options_now()[NETWORK_RULES_OPTION_PLASMA_GRENADES];
	}
	return NETWORK_RULES_STARTING_GRENADES_GAME;
}

unsigned long game_mode_needed(
	struct game_variant const *variant,
	byte const *options)
{
	byte sanitized[GAME_MODE_OPTIONS_SIZE];

	if (!variant || !variant->game_engine_index)
		return 0;
	if (options)
		csmemcpy(sanitized, options, sizeof(sanitized));
	else
		network_rules_extended_options_default(sanitized);
	network_rules_extended_options_sanitize(sanitized);
	return network_rules_modes_needed(sanitized, variant->game_engine_index, variant->universal_variant.teams != 0);
}

long game_mode_kind(
	struct game_variant const *variant,
	byte const *options)
{
	byte sanitized[GAME_MODE_OPTIONS_SIZE];

	if (!variant || !variant->game_engine_index)
		return 0;
	if (options)
		csmemcpy(sanitized, options, sizeof(sanitized));
	else
		network_rules_extended_options_default(sanitized);
	network_rules_extended_options_sanitize(sanitized);
	return network_rules_kind_of(sanitized, variant->game_engine_index, variant->universal_variant.teams != 0);
}

void game_mode_variant_overrides(
	struct game_variant *variant)
{
	unsigned needed;

	if (!variant || !variant->game_engine_index)
		return;
	needed = network_rules_modes_needed(options_now(), variant->game_engine_index,
		variant->universal_variant.teams != 0);
	/* SWAT: no shields, whatever the variant says */
	if (needed & NETWORK_RULES_MODES_SWAT)
		SET_FLAG(variant->universal_variant.flags, _game_variant_no_shields_bit, TRUE);
	/* Infection: everyone comes back for the whole round, nobody sits out,
	and a zombie's lack of grenades and its colors mean something */
	if (needed & NETWORK_RULES_MODES_INFECTION)
	{
		variant->universal_variant.lives = 0;
		variant->universal_variant.odd_man_out = FALSE;
		SET_FLAG(variant->universal_variant.flags, _game_variant_infinite_grenades_bit, FALSE);
		SET_FLAG(variant->universal_variant.flags, _game_variant_always_invisible_bit, FALSE);
	}
}

boolean game_mode_swat_headshot(
	short damage_category)
{
	/* (the categories are objects/damage.c's own: it asks whether SWAT
	plays and tests them itself; this says whether SWAT's rule is this
	machine's to apply) */
	(void)damage_category;
	return host() && game_engine_running() && game_mode_active() == NETWORK_RULES_MODE_SWAT;
}

boolean game_mode_hides_motion_sensor(
	void)
{
	return game_mode_hardcore();
}

boolean game_mode_no_aim_assist(
	void)
{
	return game_engine_running() && game_mode_hardcore();
}

void game_mode_player_killed(
	long killing_player_index,
	long dead_player_index,
	boolean friendly_fire)
{
	struct player_datum *killer;
	struct unit_datum *unit;

	if (host() && dead_player_index != NONE && gun_game())
		gun_game_player_killed(killing_player_index, dead_player_index, friendly_fire);
	if (host() && dead_player_index != NONE && infection())
		infection_player_killed(killing_player_index, dead_player_index);
	if (!host() || !game_mode_hardcore() || friendly_fire || killing_player_index == NONE ||
		killing_player_index == dead_player_index || dead_player_index == NONE)
	{
		return;
	}
	killer = player_try_and_get(killing_player_index);
	if (!killer || killer->unit_index == NONE)
		return;
	unit = unit_try_and_get(killer->unit_index);
	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
		return;
	/* the killer's body to full; shields to full when below it, no longer
	depleted or charging (an overshield past full is kept) */
	unit->object.body_vitality = unit->object.maximum_body_vitality > 0.0f ? 1.0f : unit->object.body_vitality;
	if (unit->object.maximum_shield_vitality > 0.0f && unit->object.shield_vitality < 1.0f)
	{
		unit->object.shield_vitality = 1.0f;
		SET_FLAG(unit->object.damage_flags, _object_shield_depleted_bit, FALSE);
		SET_FLAG(unit->object.damage_flags, _object_shield_charging_bit, FALSE);
	}
}

/* ---------- the layer's shared rules */

/* whether the game is one of the Bomb game types (engine 6), which play no
mode and no Hardcore and keep their own rules behind the layer's */
static boolean bomb_game(void)
{
	struct game_variant const *variant = game_engine_get_variant();

	return variant && variant->game_engine_index == game_engine_bomb;
}

/* ---------- Gun Game

Free for all Slayer where a player's score is their level and the level's
weapon is all they hold: every machine sets the score to win to the list's
length and keeps its own player from picking anything up; the host gives the
weapons, again when one is spent, and takes a level for a melee kill. */

/* (the eight weapons as a custom loadout names them, by NETWORK_RULES_GUN_*) */
static byte const gun_loadout_weapons[NETWORK_RULES_GUN_GAME_WEAPONS] =
{
	_loadout_weapon_rocket_launcher, _loadout_weapon_shotgun, _loadout_weapon_sniper_rifle,
	_loadout_weapon_plasma_rifle, _loadout_weapon_assault_rifle, _loadout_weapon_needler,
	_loadout_weapon_plasma_pistol, _loadout_weapon_pistol
};

static boolean gun_game(void)
{
	return game_mode_active() == NETWORK_RULES_MODE_GUN_GAME;
}

/* (the host's own source, which the simulation's machines do not share) */
static unsigned gun_random(void *context, unsigned count)
{
	(void)context;
	return count > 1 ? (unsigned)local_random_range(0, (short)count) : 0;
}

static void gun_game_new_map(struct game_variant *variant)
{
	byte const *options = options_now();
	unsigned has = 0;
	short index;

	for (index = 0; index < NETWORK_RULES_GUN_GAME_WEAPONS; index++)
	{
		game_mode_globals.gun_definitions[index] = game_engine_loadout_weapon_definition(gun_loadout_weapons[index]);
		if (game_mode_globals.gun_definitions[index] != NONE)
			has |= 1u << index;
	}
	game_mode_globals.gun_count = (short)network_rules_gun_game_list(has, options[NETWORK_RULES_OPTION_WEAPON_ORDER],
		game_mode_globals.gun_list);
	if (options[NETWORK_RULES_OPTION_WEAPON_ORDER] == NETWORK_RULES_WEAPON_ORDER_RANDOM && host())
		network_rules_gun_game_shuffle(game_mode_globals.gun_list, game_mode_globals.gun_count, gun_random, NULL);
	/* (every machine: the score to win is the list's length) */
	if (game_mode_globals.gun_count)
		variant->universal_variant.score_to_win = game_mode_globals.gun_count;
	error(_error_log, "game modes: Gun Game, %d weapons on this map, %s", (int)game_mode_globals.gun_count,
		options[NETWORK_RULES_OPTION_WEAPON_ORDER] == NETWORK_RULES_WEAPON_ORDER_RANDOM ? "in a random order" :
		options[NETWORK_RULES_OPTION_WEAPON_ORDER] == NETWORK_RULES_WEAPON_ORDER_WEAKEST ? "weakest first" :
		"strongest first");
}

/* the weapon definition of a player's level, or NONE */
static long gun_game_player_weapon(long player_index)
{
	int level;

	if (!game_mode_globals.gun_count)
		return NONE;
	level = network_rules_gun_game_level(game_engine_slayer_player_score(player_index), game_mode_globals.gun_count);
	return game_mode_globals.gun_definitions[game_mode_globals.gun_list[level]];
}

/* the host's: a living player holds their level's weapon and nothing else;
another when it is spent; nothing changes while a grenade is being thrown */
static void gun_game_update_player(long player_index)
{
	struct player_datum *player = player_get(player_index);
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	long wanted = gun_game_player_weapon(player_index);
	struct unit_datum *unit;
	long held_index;
	short slot, count = 0;

	if (wanted == NONE || player->unit_index == NONE || !VALID_INDEX(absolute_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS))
		return;
	unit = unit_try_and_get(player->unit_index);
	if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit) ||
		unit->unit.grenade_throw_state != _unit_grenade_throw_idle)
	{
		return;
	}
	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
		count += unit->unit.weapon_object_indices[slot] != NONE;
	held_index = VALID_INDEX(unit->unit.current_weapon_index, MAXIMUM_WEAPONS_PER_UNIT) ?
		unit->unit.weapon_object_indices[unit->unit.current_weapon_index] : NONE;
	/* (one given and not yet in hand: being readied) */
	if (held_index == NONE && count == 1 && VALID_INDEX(unit->unit.desired_weapon_index, MAXIMUM_WEAPONS_PER_UNIT))
		held_index = unit->unit.weapon_object_indices[unit->unit.desired_weapon_index];
	if (held_index != NONE && count == 1)
	{
		struct weapon_datum *weapon = weapon_get(held_index);

		if (weapon->definition_index == wanted)
		{
			struct weapon_definition *definition = weapon_definition_get(weapon->definition_index);
			boolean holds_rounds = definition->weapon.magazines.count > 0;

			if (!network_rules_gun_game_spent(holds_rounds, weapon->weapon.magazines[0].rounds_loaded,
				weapon->weapon.magazines[0].rounds_total, weapon->weapon.age,
				game_time_get() - game_mode_globals.gun_given_time[absolute_index], TICKS_PER_SECOND))
			{
				return;
			}
		}
	}
	if (game_mode_give_weapon(player->unit_index, wanted))
		game_mode_globals.gun_given_time[absolute_index] = game_time_get();
}

/* the host's, after Slayer has counted a kill: a melee kill takes the
victim back a level where the game says so, and no score stays below 0 */
static void gun_game_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire)
{
	boolean suicide = killing_player_index == NONE || killing_player_index == dead_player_index;
	long score = game_engine_slayer_player_score(dead_player_index);
	long after = network_rules_gun_game_death_score(score,
		game_mode_globals.kill_damage_category == _game_mode_damage_category_melee, friendly_fire, suicide,
		options_now()[NETWORK_RULES_OPTION_MELEE_DEMOTES]);

	game_engine_slayer_adjust_player_score(dead_player_index, after - score);
	if (!suicide && player_try_and_get(killing_player_index))
	{
		score = game_engine_slayer_player_score(killing_player_index);
		if (score < 0)
			game_engine_slayer_adjust_player_score(killing_player_index, -score);
	}
}

/* ---------- Infection

Team Slayer where the red team is the humans and the blue team the zombies.
The host runs the round (network_rules.c's: waiting, the countdown, the first
zombies, who turns and who scores, how it ends) and tells it in Infection's
own state, in place of Slayer's; every machine makes of that state each
player's team, speed, colors and shields, Slayer's scores, the clock, and
what a zombie may not do. The skull a zombie holds is the map's Oddball
ball. */

static struct
{
	/* the map's game is Infection */
	boolean playing;
	/* the round: the host's own; on a client its state is the host's, as
	last taken (taken: one of this game was) */
	struct network_rules_infection_round round;
	boolean taken;
	/* the skull's weapon definition on this map, or NONE */
	long ball_definition;
	/* what was last made of each player, by absolute index: the unit and
	the role its colors were set for, and the unit whose shield capacity
	was taken away, with that capacity */
	long applied_unit[NETWORK_RULES_INFECTION_SLOTS];
	byte applied_role[NETWORK_RULES_INFECTION_SLOTS];
	long shield_unit[NETWORK_RULES_INFECTION_SLOTS];
	real shield_capacity[NETWORK_RULES_INFECTION_SLOTS];
	/* the ticks of the active round played, as last counted (a finished
	round's clock stays where it stopped) */
	long played;
	/* the phase and the local players' roles last told on the HUD */
	long told_phase;
	byte told_role[NETWORK_RULES_INFECTION_SLOTS];
} infection_globals;

static boolean infection(void)
{
	return infection_globals.playing && game_mode_active() == NETWORK_RULES_MODE_INFECTION;
}

/* the number of the game the state belongs to: the network game's count of
games played, which the host and its clients have alike from the lobby on
(0 for a game with no network game) */
static long infection_game_number(void)
{
	struct network_game *game = network_game_get_game();

	return game ? game->number_of_games_played : 0;
}

/* a player's identity in the state: its network record's, as it is */
static unsigned long infection_identity(struct player_datum const *player)
{
	byte units[NETWORK_RULES_INFECTION_NAME_UNITS * 2];
	short index;

	for (index = 0; index < NETWORK_RULES_INFECTION_NAME_UNITS; index++)
	{
		word unit = (word)player->network_player_data.name[index];

		units[index * 2] = (byte)unit;
		units[index * 2 + 1] = (byte)(unit >> 8);
	}
	return network_rules_infection_identity(units, (byte)player->network_player_data.machine_index,
		(byte)player->network_player_data.controller_index, (byte)player->network_player_data.player_list_index);
}

/* a player's entry of the state, or NULL (a slot's entry is a player's
only with their identity) */
static struct network_rules_infection_entry const *infection_entry(long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (!player)
		return NULL;
	return network_rules_infection_entry_of(&infection_globals.round.state, (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index),
		(uint32_t)infection_identity(player));
}

static int infection_player_role(long player_index)
{
	struct network_rules_infection_entry const *entry = infection_entry(player_index);

	return entry ? entry->role : NETWORK_RULES_INFECTION_NOBODY;
}

static boolean infection_zombie(long player_index)
{
	return infection() && infection_player_role(player_index) == NETWORK_RULES_INFECTION_ZOMBIE;
}

static boolean infection_active(void)
{
	return infection_globals.round.state.phase == NETWORK_RULES_INFECTION_ACTIVE;
}

/* whether a unit holds a skull */
static boolean infection_unit_holds_skull(struct unit_datum const *unit)
{
	short slot;

	for (slot = 0; slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
	{
		long weapon_index = unit->unit.weapon_object_indices[slot];

		if (weapon_index != NONE && object_get(weapon_index)->definition_index == infection_globals.ball_definition)
			return TRUE;
	}
	return FALSE;
}

static void infection_new_map(void)
{
	byte const *options = options_now();
	long limit = game_variant_options_get()->time_limit;
	short slot;

	csmemset(&infection_globals, 0, sizeof(infection_globals));
	/* (never on a Halo 2 or Halo 3 level, whose own game types these are not) */
#ifdef HALO_HALO2
	if (halo2_mode_active())
		return;
#endif
	infection_globals.playing = TRUE;
	infection_globals.ball_definition = get_ball_definition_index();
	infection_globals.told_phase = NONE;
	for (slot = 0; slot < NETWORK_RULES_INFECTION_SLOTS; slot++)
	{
		infection_globals.applied_unit[slot] = NONE;
		infection_globals.shield_unit[slot] = NONE;
	}
	network_rules_infection_round_new(&infection_globals.round, (int32_t)infection_game_number(),
		options[NETWORK_RULES_OPTION_FIRST_ZOMBIES], options[NETWORK_RULES_OPTION_COUNTDOWN],
		limit > 0 ? limit * 60L * TICKS_PER_SECOND : 0, TICKS_PER_SECOND, 0);
	error(_error_log, "game modes: Infection, game %ld, %d first zombies, countdown %d s, limit %ld min%s",
		(long)infection_globals.round.state.game, (int)options[NETWORK_RULES_OPTION_FIRST_ZOMBIES],
		(int)options[NETWORK_RULES_OPTION_COUNTDOWN], limit,
		infection_globals.ball_definition == NONE ? ", no ball on this map" : "");
}

/* the host's: a zombie's skull, in place of everything it held */
static boolean infection_give_skull(long unit_index)
{
	return infection_globals.ball_definition != NONE &&
		game_mode_give_weapon(unit_index, infection_globals.ball_definition);
}

/* the host's: skulls nobody holds (a dead zombie's) are taken off the map */
static void infection_delete_loose_skulls(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long loose[16];
	short count = 0;

	if (infection_globals.ball_definition == NONE)
		return;
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL && count < (short)NUMBEROF(loose))
	{
		if (object->definition_index == infection_globals.ball_definition && object->object.parent_object_index == NONE)
		{
			struct data_iterator players;
			struct player_datum *player;
			boolean held = FALSE;

			/* (one in a unit's inventory and not in its hands has no
			parent either) */
			data_iterator_new(&players, player_data);
			while (!held && (player = (struct player_datum *)data_iterator_next(&players)) != NULL)
			{
				struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
				short slot;

				for (slot = 0; unit && slot < MAXIMUM_WEAPONS_PER_UNIT; slot++)
					held |= unit->unit.weapon_object_indices[slot] == iterator.index;
			}
			if (!held)
				loose[count++] = iterator.index;
		}
	}
	while (count > 0)
		object_delete(loose[--count]);
}

/* the host's tick of the round */
static void infection_host_update(void)
{
	struct network_rules_infection_round *round = &infection_globals.round;
	struct data_iterator iterator;
	struct player_datum *player;
	long players[NETWORK_RULES_INFECTION_SLOTS];
	byte alive[NETWORK_RULES_INFECTION_SLOTS];
	byte picked[16];
	int picked_count = 0;
	int what;
	int slot;

	csmemset(alive, 0, sizeof(alive));
	for (slot = 0; slot < NETWORK_RULES_INFECTION_SLOTS; slot++)
		players[slot] = NONE;
	/* who is in the game: a newcomer gets an entry, one who left loses it */
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit;
		unsigned long identity;

		slot = (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		if (!VALID_INDEX(slot, NETWORK_RULES_INFECTION_SLOTS) || player->quit_out_of_game)
			continue;
		players[slot] = iterator.datum_index;
		identity = infection_identity(player);
		if (!round->state.entries[slot].role || round->state.entries[slot].identity != identity)
			network_rules_infection_round_joined(round, slot, (uint32_t)identity);
		unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		alive[slot] = unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
	}
	for (slot = 0; slot < NETWORK_RULES_INFECTION_SLOTS; slot++)
	{
		if (players[slot] == NONE)
			network_rules_infection_round_left(round, slot);
	}
	what = network_rules_infection_round_tick(round, game_time_get(), alive, infection_globals.ball_definition != NONE,
		gun_random, NULL, picked, &picked_count);
	/* a living zombie of the active round holds its skull: the first ones
	as they are picked, the others as they come back */
	if (round->state.phase == NETWORK_RULES_INFECTION_ACTIVE)
	{
		for (slot = 0; slot < NETWORK_RULES_INFECTION_SLOTS; slot++)
		{
			struct unit_datum *unit;

			if (!alive[slot] || round->state.entries[slot].role != NETWORK_RULES_INFECTION_ZOMBIE)
				continue;
			player = player_get(players[slot]);
			unit = unit_get(player->unit_index);
			if (infection_unit_holds_skull(unit))
				continue;
			if (!infection_give_skull(player->unit_index))
			{
				/* (a skull that cannot be given: the round is nobody's) */
				error(_error_log, "game modes: Infection: player %d's skull could not be given", slot);
				network_rules_infection_round_abandon(round, game_time_get());
				what = NETWORK_RULES_INFECTION_OVER;
				break;
			}
		}
	}
	if (game_time_get() % (TICKS_PER_SECOND / 2) == 0)
		infection_delete_loose_skulls();
	if (what == NETWORK_RULES_INFECTION_PICKED)
		error(_error_log, "game modes: Infection: the round is active at tick %ld with %d first zombies", game_time_get(),
			picked_count);
	if (what == NETWORK_RULES_INFECTION_OVER)
	{
		error(_error_log, "game modes: Infection: the round is over at tick %ld, winner %ld", game_time_get(),
			(long)round->state.winner);
		game_engine_end_game();
	}
}

/* the host's, as a death is counted: who turns, and who scores */
static void infection_player_killed(long killing_player_index, long dead_player_index)
{
	long killer_slot = killing_player_index != NONE && player_try_and_get(killing_player_index) ?
		DATUM_INDEX_TO_ABSOLUTE_INDEX(killing_player_index) : NONE;

	if (network_rules_infection_round_killed(&infection_globals.round, (int)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index),
		(int)killer_slot))
	{
		error(_error_log, "game modes: Infection: player %ld is a zombie now", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index));
	}
}

/* a HUD line for this machine's players */
static void infection_tell(struct player_datum const *only, wchar_t const *text)
{
	struct data_iterator iterator;
	struct player_datum *player;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->local_player_index != NONE && (!only || only == player))
			hud_print_message(player->local_player_index, text);
	}
}

/* every machine's: what the state makes of each player, each tick */
static void infection_apply(void)
{
	struct network_rules_infection_state const *state = &infection_globals.round.state;
	byte const *options = options_now();
	struct network_game_server *server = host() ? global_network_game_server_get() : NULL;
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	long individual[NETWORK_RULES_INFECTION_SLOTS];
	struct data_iterator iterator;
	struct player_datum *player;

	csmemset(individual, 0, sizeof(individual));
	if (state->phase == NETWORK_RULES_INFECTION_ACTIVE)
		infection_globals.played = MAX(game_time_get() - state->phase_tick, 0);
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct network_rules_infection_entry const *entry = infection_entry(iterator.datum_index);
		struct unit_datum *unit;
		boolean zombie;
		short team;

		if (!entry || !entry->role || !VALID_INDEX(slot, NETWORK_RULES_INFECTION_SLOTS))
			continue;
		zombie = entry->role == NETWORK_RULES_INFECTION_ZOMBIE;
		team = (short)network_rules_infection_role_team(entry->role);
		individual[slot] = entry->score;
		/* the team: the player's, its network record's, and on the host the
		game record's, which later joiners and the next lobby read */
		player->team_index = team;
		player->network_player_data.team_index = (char)team;
		if (game && VALID_INDEX(player->network_player_data.player_list_index, HALO_PORT_MAXIMUM_NETWORK_PLAYERS))
			game->players[player->network_player_data.player_list_index].team_index = (char)team;
		player->speed_multiplier = zombie ? options[NETWORK_RULES_OPTION_ZOMBIE_SPEED] / 100.0f : 1.0f;
		if (player->local_player_index != NONE && infection_globals.told_role[slot] != entry->role)
		{
			if (zombie && state->phase >= NETWORK_RULES_INFECTION_ACTIVE)
				infection_tell(player, L"You are a zombie");
			infection_globals.told_role[slot] = entry->role;
		}
		unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		if (!unit)
		{
			infection_globals.applied_unit[slot] = NONE;
			continue;
		}
		unit->object.owner_team_index = team;
		if (infection_globals.applied_unit[slot] != player->unit_index || infection_globals.applied_role[slot] != entry->role)
		{
			/* (a living player who turned: the grenade in its hand stays
			there) */
			if (zombie && infection_globals.applied_unit[slot] == player->unit_index)
				unit->unit.grenade_throw_state = _unit_grenade_throw_idle;
			player_port_recolor_unit(iterator.datum_index);
			infection_globals.applied_unit[slot] = player->unit_index;
			infection_globals.applied_role[slot] = entry->role;
		}
		if (TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			continue;
		if (zombie)
		{
			csmemset(unit->unit.grenade_counts, 0, sizeof(unit->unit.grenade_counts));
			csmemset(player->powerup_durations, 0, sizeof(player->powerup_durations));
		}
		/* a zombie's shields, where the game takes them: no capacity; a
		human's again, the unit's own comes back, empty */
		if (zombie && !options[NETWORK_RULES_OPTION_ZOMBIE_SHIELDS])
		{
			if (infection_globals.shield_unit[slot] != player->unit_index)
			{
				infection_globals.shield_unit[slot] = player->unit_index;
				infection_globals.shield_capacity[slot] = unit->object.maximum_shield_vitality;
			}
			unit->object.maximum_shield_vitality = 0.0f;
			unit->object.shield_vitality = 0.0f;
			SET_FLAG(unit->object.damage_flags, _object_shield_depleted_bit, TRUE);
			SET_FLAG(unit->object.damage_flags, _object_shield_charging_bit, FALSE);
		}
		else if (infection_globals.shield_unit[slot] == player->unit_index)
		{
			unit->object.maximum_shield_vitality = infection_globals.shield_capacity[slot];
			infection_globals.shield_unit[slot] = NONE;
		}
	}
	/* Slayer's scores are the state's: a player's own, and each side's sum */
	game_engine_slayer_mode_scores(individual, NETWORK_RULES_INFECTION_SLOTS,
		network_rules_infection_team_score(state, NETWORK_RULES_INFECTION_HUMAN),
		network_rules_infection_team_score(state, NETWORK_RULES_INFECTION_ZOMBIE));
	if (infection_globals.told_phase != state->phase)
	{
		if (state->phase == NETWORK_RULES_INFECTION_COUNTDOWN && infection_globals.round.countdown_ticks > 0)
		{
			wchar_t text[64];

			usnprintf(text, NUMBEROF(text), L"The infection starts in %d seconds",
				(int)(infection_globals.round.countdown_ticks / TICKS_PER_SECOND));
			infection_tell(NULL, text);
		}
		else if (state->phase == NETWORK_RULES_INFECTION_ACTIVE)
			infection_tell(NULL, L"The infection has started");
		else if (state->phase == NETWORK_RULES_INFECTION_FINISHED)
			infection_tell(NULL, state->winner == 1 ? L"The zombies win" : state->winner == 0 ? L"The humans win" :
				L"Nobody wins");
		infection_globals.told_phase = state->phase;
	}
}

long game_mode_network_state_write(
	byte *buffer,
	long size)
{
	if (!infection() || size < NETWORK_RULES_INFECTION_STATE_SIZE)
		return 0;
	network_rules_infection_write(&infection_globals.round.state, buffer);
	return NETWORK_RULES_INFECTION_STATE_SIZE;
}

boolean game_mode_network_state_read(
	byte const *buffer,
	long size,
	boolean *read)
{
	byte const *options;

	if (!infection())
		return FALSE;
	*read = network_rules_infection_read(buffer, (size_t)MAX(size, 0), (int32_t)infection_game_number(),
		!infection_globals.taken, infection_globals.round.state.revision, &infection_globals.round.state) != 0;
	if (*read && !infection_globals.taken)
	{
		/* (the countdown's length, for the HUD's line: the game's option) */
		options = options_now();
		infection_globals.round.countdown_ticks = (long)options[NETWORK_RULES_OPTION_COUNTDOWN] * TICKS_PER_SECOND;
		infection_globals.taken = TRUE;
	}
	return TRUE;
}

boolean game_mode_owns_scores(
	void)
{
	return infection();
}

boolean game_mode_ends_own_game(
	void)
{
	return infection();
}

long game_mode_time_played(
	void)
{
	struct network_rules_infection_state const *state = &infection_globals.round.state;

	if (!infection())
		return game_time_get();
	/* (the limit's time runs from the round's becoming active, and stops
	with it) */
	if (state->phase < NETWORK_RULES_INFECTION_ACTIVE)
		return 0;
	if (state->phase == NETWORK_RULES_INFECTION_ACTIVE)
		return MAX(game_time_get() - state->phase_tick, 0);
	return infection_globals.played;
}

long game_mode_did_player_win(
	long player_index)
{
	struct network_rules_infection_state const *state = &infection_globals.round.state;
	int role;

	if (!infection())
		return GAME_MODE_NO_VERDICT;
	if (state->phase != NETWORK_RULES_INFECTION_FINISHED || state->winner == NETWORK_RULES_INFECTION_NO_WINNER)
		return NONE;
	role = infection_player_role(player_index);
	return role != NETWORK_RULES_INFECTION_NOBODY && network_rules_infection_role_team(role) == state->winner;
}

long game_mode_respawn_ticks(
	long ticks)
{
	if (!infection())
		return ticks;
	return (long)options_now()[NETWORK_RULES_OPTION_ZOMBIE_RESPAWN] * TICKS_PER_SECOND;
}

boolean game_mode_sets_teams(
	void)
{
	return infection();
}

long game_mode_player_shields(
	long player_index)
{
	if (infection_zombie(player_index) && !options_now()[NETWORK_RULES_OPTION_ZOMBIE_SHIELDS])
		return FALSE;
	return game_engine_traits_shields(player_index);
}

boolean game_mode_refuses_equipment(
	long player_index)
{
	return infection_zombie(player_index);
}

boolean game_mode_refuses_seat(
	long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;

	return unit && unit->unit.player_index != NONE && infection_zombie(unit->unit.player_index);
}

boolean game_mode_keeps_weapon(
	long player_index,
	long weapon_index)
{
	struct player_datum *player;
	struct unit_datum *unit;

	if (weapon_index == NONE || !infection_zombie(player_index) || !infection_active() ||
		object_get(weapon_index)->definition_index != infection_globals.ball_definition)
	{
		return FALSE;
	}
	player = player_get(player_index);
	unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	return unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);
}

real game_mode_melee_damage_multiplier(
	long player_index)
{
	struct player_datum *player;
	struct unit_datum *unit;

	if (player_index == NONE || !infection_zombie(player_index) || !infection_active())
		return 1.0f;
	player = player_get(player_index);
	unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
	if (!unit || !infection_unit_holds_skull(unit))
		return 1.0f;
	return options_now()[NETWORK_RULES_OPTION_SKULL_DAMAGE] / 100.0f;
}

boolean game_mode_melee_strikes_rider(
	long unit_index,
	long rider_index)
{
	struct network_rules_infection_blow blow;
	struct unit_datum *unit;
	struct unit_datum *rider;
	struct object_datum *vehicle;

	if (!infection())
		return FALSE;
	unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	rider = rider_index != NONE ? unit_try_and_get(rider_index) : NULL;
	if (!unit || !rider || unit->unit.player_index == NONE || rider->unit.player_index == NONE)
		return FALSE;
	csmemset(&blow, 0, sizeof(blow));
	blow.phase = infection_globals.round.state.phase;
	blow.striker_role = infection_player_role(unit->unit.player_index);
	blow.striker_holds_skull = infection_unit_holds_skull(unit);
	blow.rider_role = infection_player_role(rider->unit.player_index);
	blow.rider_alive = !TEST_FLAG(rider->object.damage_flags, _object_dead_bit);
	vehicle = rider->object.parent_object_index != NONE ? object_try_and_get_and_verify_type(
		rider->object.parent_object_index, _object_mask_vehicle) : NULL;
	if (rider->object.type == _object_type_biped && vehicle)
	{
		struct unit_definition *definition = unit_definition_get(vehicle->definition_index);
		short seat = rider->unit.parent_seat_index;

		if (seat >= 0 && seat < definition->unit.seats.count)
		{
			blow.rider_in_vehicle_seat = TRUE;
			blow.seat_hidden = TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat)->flags,
				_unit_seat_invisible_bit) != 0;
		}
	}
	return network_rules_infection_blow_strikes_rider(&blow) != 0;
}

boolean game_mode_can_delete_flag(
	long weapon_index)
{
	return infection() && weapon_index != NONE &&
		object_get(weapon_index)->definition_index == infection_globals.ball_definition;
}

long game_mode_infection_report(
	long player_index,
	long *phase,
	long *score)
{
	struct network_rules_infection_entry const *entry;

	if (!infection())
		return NONE;
	*phase = infection_globals.round.state.phase;
	entry = infection_entry(player_index);
	*score = entry ? entry->score : 0;
	return entry ? entry->role : NETWORK_RULES_INFECTION_NOBODY;
}

long game_mode_gun_game_levels(
	void)
{
	return gun_game() ? game_mode_globals.gun_count : 0;
}

long game_mode_gun_game_weapon(
	long player_index)
{
	return gun_game() && player_index != NONE ? gun_game_player_weapon(player_index) : NONE;
}

void game_mode_new_map(
	struct game_variant *variant)
{
	game_mode_globals.kill_damage_category = NONE;
	game_mode_globals.giving_weapon = FALSE;
	game_mode_globals.gun_count = 0;
	csmemset(game_mode_globals.gun_given_time, 0, sizeof(game_mode_globals.gun_given_time));
	infection_globals.playing = FALSE;
	if (variant && variant->game_engine_index == game_engine_slayer &&
		(network_rules_modes_needed(options_now(), variant->game_engine_index, variant->universal_variant.teams != 0) &
			NETWORK_RULES_MODES_INFECTION))
	{
		infection_new_map();
	}
	if (variant && variant->game_engine_index == game_engine_slayer &&
		(network_rules_modes_needed(options_now(), variant->game_engine_index, variant->universal_variant.teams != 0) &
			NETWORK_RULES_MODES_GUN_GAME))
	{
		gun_game_new_map(variant);
	}
}

void game_mode_update(
	void)
{
	struct data_iterator iterator;

	if (!game_engine_running())
		return;
	/* Infection: the host's round, then what every machine makes of it */
	if (infection())
	{
		if (host() && game_engine_can_score())
			infection_host_update();
		infection_apply();
	}
	if (!host())
		return;
	if (gun_game())
	{
		data_iterator_new(&iterator, player_data);
		while (data_iterator_next(&iterator))
			gun_game_update_player(iterator.datum_index);
	}
}

void game_mode_loadout_given(
	long unit_index)
{
	/* a melee-only Bomb game's sword, if the map has one (the host's) */
	if (bomb_game())
		game_engine_bomb_give_sword(unit_index);
}

void game_mode_player_spawned(
	long player_index)
{
	/* Gun Game: the level's weapon from the first tick, in place of
	whatever the map or the game type starts a player with */
	if (host() && player_index != NONE && gun_game())
		gun_game_update_player(player_index);
}

boolean game_mode_give_weapon(
	long unit_index,
	long definition_index)
{
	struct object_placement_data placement_data;
	long weapon_index;
	boolean given;

	if (!host() || unit_index == NONE || definition_index == NONE)
		return FALSE;
	unit_port_delete_weapons(unit_index);
	object_placement_data_new(&placement_data, definition_index, NONE);
	/* (a ball is a team's, as Oddball's are: a client refuses one of none,
	port/linux/game/network_objects.c) */
	if (definition_index == get_ball_definition_index())
		placement_data.owner_team_index = 0;
	weapon_index = object_new(&placement_data);
	if (weapon_index == NONE)
		return FALSE;
	game_mode_globals.giving_weapon = TRUE;
	given = unit_add_weapon_to_inventory(unit_index, weapon_index, _unit_add_weapon_replace);
	game_mode_globals.giving_weapon = FALSE;
	if (!given)
		object_delete(weapon_index);
	return given;
}

boolean game_mode_giving_weapon(
	void)
{
	return game_mode_globals.giving_weapon;
}

boolean game_mode_allow_pick_up(
	long unit_index,
	long weapon_index)
{
	/* Gun Game: only a weapon the unit already holds (the test readying
	a held weapon makes too), or one the host is giving it */
	if (gun_game() && !game_mode_globals.giving_weapon)
		return unit_has_weapon(unit_index, weapon_index);
	/* Infection: a zombie takes nothing but the skull the host gives it
	(one it holds is held); a human takes no skull */
	if (infection() && weapon_index != NONE)
	{
		struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
		boolean skull = object_get(weapon_index)->definition_index == infection_globals.ball_definition;

		if (unit && unit->unit.player_index != NONE)
		{
			if (infection_player_role(unit->unit.player_index) == NETWORK_RULES_INFECTION_ZOMBIE)
				return skull && (game_mode_globals.giving_weapon || unit_has_weapon(unit_index, weapon_index));
			return !skull;
		}
	}
	return TRUE;
}

void game_mode_kill_damage(
	short category)
{
	game_mode_globals.kill_damage_category = category;
}

boolean game_mode_team_change_waits(
	void)
{
	/* (a round-based game type's: Bomb's) */
	return game_engine_bomb_rounds();
}

boolean game_mode_traits_active(
	void)
{
	return game_engine_traits_active();
}

real game_mode_damage_multiplier(
	long damaging_player_index,
	long damaged_player_index)
{
	return game_engine_traits_damage_multiplier(damaging_player_index, damaged_player_index);
}

real game_mode_jump_multiplier(
	long player_index)
{
	return game_engine_traits_jump_multiplier(player_index);
}

real game_mode_gravity_multiplier(
	long player_index)
{
	return game_engine_traits_gravity_multiplier(player_index);
}

real game_mode_melee_reach_multiplier(
	long player_index)
{
	return game_engine_traits_melee_multiplier(player_index);
}

boolean game_mode_team_change_allowed(
	void)
{
	/* (Infection's teams are its roles) */
	return !infection();
}

/* ---------- the built-ins */

static struct game_mode_builtin const game_mode_builtins[NUMBER_OF_GAME_MODE_BUILTINS] =
{
	{ "swat", L"SWAT", build_game_variant_swat, NETWORK_RULES_MODE_SWAT, 0 },
	{ "hardcore", L"Hardcore", build_game_variant_hardcore, NETWORK_RULES_MODE_NONE, 1 },
	{ "hc_ctf", L"HC CTF", build_game_variant_hc_ctf, NETWORK_RULES_MODE_NONE, 1 },
	{ "hc_oddball", L"HC Oddball", build_game_variant_hc_oddball, NETWORK_RULES_MODE_NONE, 1 },
	{ "hc_king", L"HC King", build_game_variant_hc_king, NETWORK_RULES_MODE_NONE, 1 },
	{ "headhunter", L"Headhunter", build_game_variant_headhunter, NETWORK_RULES_MODE_HEADHUNTER, 0 },
	{ "team_headhunter", L"Team Hunter", build_game_variant_team_headhunter, NETWORK_RULES_MODE_HEADHUNTER, 0 },
	{ "gun_game", L"Gun Game", build_game_variant_gun_game, NETWORK_RULES_MODE_GUN_GAME, 0 },
	{ "infection", L"Infection", build_game_variant_infection, NETWORK_RULES_MODE_INFECTION, 0 },
};

struct game_mode_builtin const *game_mode_builtin(
	long index)
{
	if (index < 0 || index >= NUMBER_OF_GAME_MODE_BUILTINS)
		return NULL;
	return &game_mode_builtins[index];
}

long game_mode_builtin_named(
	char const *name)
{
	long index;

	if (!name)
		return NONE;
	/* (Halo 3 mode has an Infection of its own under the name:
	port/linux/game/halo2/h3_gametypes.c) */
#ifdef HALO_HALO2
	if (halo2_mode_active() && !csstrcmp(name, "infection"))
		return NONE;
#endif
	for (index = 0; index < NUMBER_OF_GAME_MODE_BUILTINS; index++)
	{
		if (!csstrcmp(name, game_mode_builtins[index].name))
			return index;
	}
	return NONE;
}

void game_mode_builtin_options(
	long index,
	struct game_variant const *variant,
	struct game_variant_options *options,
	byte *modes)
{
	struct game_mode_builtin const *builtin = game_mode_builtin(index);

	game_variant_options_default(variant, options);
	network_rules_extended_options_default(modes);
	if (!builtin)
		return;
	network_rules_mode_options_builtin(builtin->mode, builtin->hardcore, modes);
	/* SWAT: each player starts with a pistol and an assault rifle, and
	the map places no weapons; nobody on the motion tracker */
	if (builtin->mode == NETWORK_RULES_MODE_SWAT)
	{
		options->loadout = _loadout_custom;
		options->primary_weapon = _loadout_weapon_pistol;
		options->secondary_weapon = _loadout_weapon_assault_rifle;
		options->no_map_weapons = TRUE;
		options->radar_players = _radar_players_none;
	}
	/* Gun Game: the host gives every weapon, and the map places none */
	if (builtin->mode == NETWORK_RULES_MODE_GUN_GAME)
		options->no_map_weapons = TRUE;
	/* Infection: a 5-minute round, and no harm among a side */
	if (builtin->mode == NETWORK_RULES_MODE_INFECTION)
	{
		options->time_limit = 5;
		options->friendly_fire = _friendly_fire_off;
	}
	/* Headhunter: everyone starts with an assault rifle and a pistol,
	whatever the map gives in King of the Hill, in a 10-minute game */
	if (builtin->mode == NETWORK_RULES_MODE_HEADHUNTER)
	{
		options->loadout = _loadout_custom;
		options->primary_weapon = _loadout_weapon_assault_rifle;
		options->secondary_weapon = _loadout_weapon_pistol;
		options->time_limit = 10;
	}
	/* Hardcore: friendly fire on, nobody on the motion tracker (which is
	not drawn) */
	if (builtin->hardcore)
	{
		options->friendly_fire = _friendly_fire_on;
		options->radar_players = _radar_players_none;
	}
}

void game_mode_options_of_builtin(
	char const *name,
	byte *modes)
{
	long index = game_mode_builtin_named(name);

	network_rules_extended_options_default(modes);
	if (index != NONE)
		network_rules_mode_options_builtin(game_mode_builtins[index].mode, game_mode_builtins[index].hardcore, modes);
}

#endif /* HALO_GAME_BROWSER */
