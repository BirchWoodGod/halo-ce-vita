/*
H2_MEDALS.C

A Halo 2 level's medals and post-game counts (h2_medals.h). The rules are
Halo 2's published medal rules (the game's manual and Bungie's medal list)
and the retail maps' own data (the multiplayer globals' event and medal
string ids); the same as the kill lines' (h2_hud.c h2_hud_player_killed):

- A kill's medals, at the killer's kill of another player who is not a
  teammate: the chain's - kills each within four seconds of the last (this
  engine's multiple_kills, game_statistics.c's 120 ticks) - a Double Kill at
  2, one medal each for 3, 4, 5 and 6 and, at 7 or more, Killimanjaro (the
  maps' flavor events double_kill .. killimanjaro); the spree's (kills
  without dying) at exactly 5, 10, 15, 20 and 25 (killing_spree,
  running_riot, 15_kills, 20_kills, 25_kills); a sniper kill (the sniper
  and beam rifles' damage); a
  splatter (a vehicle's); a stick (a plasma grenade's stuck detonation); a
  beat down (a melee) or, from behind, an assassination. Several can come
  of one kill.
- The flag's: taken from its stand, its carrier killed, returned.
- The longest spree and the time alive (the report's average life) are the
  report's player page; the kills between each pair of players its
  "killed" and "killed by" page.
- A vehicle boarded: a player's unit entering a seat with Halo 2's boarding
  seat flag.
- King's kills on the hill and from it, Territories' taken and lost.
- A vehicle destroyed with its driver: MCC's medal of that name
  (_game_results_medal_new_destroy_opponents_vehicle_killing_driver, read as
  a string in MCC's files).
Checked against Kirk's Halo 2 decompilation (Halo 2: kirklandsig/halo2-decompiled, src/
paths; credit KirkLazarus and contributors): the medal kinds match
include/game_rules/game_results_queries.h:56 e_game_medal, and the chain's
four seconds game_rules/multiplayer_score_tracking.cpp:60
k_kill_chain_seconds. The vehicle-with-its-driver medal is MCC's, not the
Xbox's.
(This file's rules were first written from a Halo
2 decompilation; re-stated here from the published rules above, which say
the same. Where a detail below was only in that source - which counters
the Xbox kept - it is not relied on.)
The bomb's (21-23): Assault's planting and carrier kills (h2_assault.c); its
defuse never given (no rule for it here).

Counted where the game is run (the host, a local game); a joiner is sent
the host's records in the distributed netcode's own message
(_distributed_message_h2_medals), only when the wire is this project's
(never a crossplay game's), host to client only, each entry checked and
rate limited (h2_medals_protocol.c, fuzzed by net_fuzz_h2_medals.c).
*/

/* ---------- headers */

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "items/projectile_definitions.h"
#include "scenario/scenario.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "game/game_globals.h"
#include "objects/damage_effect_definitions.h"
#include "objects/object_definitions.h"
#include "physics/collision_model_definitions.h"
#include "units/units.h"

#include "h2_betrayal.h"
#include "h2_hud.h"
#include "h2_medals.h"
#include "h2_rules.h"
#include "network_distributed.h"
#include "network_wire.h"

#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	/* the entries of one message (a datagram's room: 52 bytes each) */
	H2_MEDALS_ENTRIES_PER_MESSAGE = 16,
	/* the host's sends: a change at most this often, every player once in
	H2_MEDALS_REFRESH_TICKS */
	H2_MEDALS_SEND_TICKS = 15,
	H2_MEDALS_REFRESH_TICKS = 60,
	H2_MEDALS_REFRESH_PLAYERS = 8,
	/* (type_counts: King's, Territories') */
	H2_MEDALS_TYPE_ON_HILL = 0,
	H2_MEDALS_TYPE_FROM_HILL = 1,
	H2_MEDALS_TYPE_TERRITORIES_TAKEN = 0,
	H2_MEDALS_TYPE_TERRITORIES_LOST = 1,
	/* (Halo 2's game events, multiplayer_globals' general list) */
	H2_HUD_EVENTS_GENERAL = 0,
	H2_HUD_GENERAL_BOARDED_VEHICLE = 44,
};

#ifdef HALO_CONSOLE
/* (a console's game has fewer players than the records hold) */
typedef char h2_medals_players_check[H2_MEDALS_PLAYERS >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS ? 1 : -1];
#else
typedef char h2_medals_players_check[H2_MEDALS_PLAYERS == HALO_PORT_MAXIMUM_NETWORK_PLAYERS ? 1 : -1];
#endif

/* ---------- globals */

static struct
{
	/* the game counted here (the host's, a local game's) */
	boolean counting;
	struct h2_medal_record records[H2_MEDALS_PLAYERS];
	boolean present[H2_MEDALS_PLAYERS];
	/* the player last seen in each slot (its datum index): another one there
	starts from nothing */
	long players[H2_MEDALS_PLAYERS];
	/* who carried a flag at the last tick (a carrier's death this tick) */
	boolean carrying[H2_MEDALS_PLAYERS];
	/* the vehicle each drove at the last tick (a driver's death with it) */
	long driving[H2_MEDALS_PLAYERS];
	/* the host's sends: each record's checksum as last sent, the refresh cursor */
	unsigned long sent[H2_MEDALS_PLAYERS];
	short cursor;
	boolean due;
	/* (the game has ended and every record went once more, for the report) */
	boolean ended_told;
	/* a joiner's table of the host's */
	struct h2_medals_table taken;
	boolean any_taken;
} h2_medals;

struct h2_medals_message
{
	struct distributed_message_header header;
	struct h2_medals_net_entry entries[H2_MEDALS_ENTRIES_PER_MESSAGE];
};

void platform_log(char const *format, ...);
/* (h2_hud.c) a postgame string of the level's HUD file by its id's name */
char const *h2_hud_word(char const *id);
void h2_hud_mp_event(int kind, int event, long cause_player_index, long effect_player_index);

/* ---------- private code */

/* the medals' debug lines in the log (HALO_H2_MEDAL_LOG set): each medal,
head shot and objective count as it is given */
static boolean h2_medals_logging(void)
{
	return getenv("HALO_H2_MEDAL_LOG") != NULL;
}

/* whether this machine runs the game (not a joiner) */
static boolean h2_medals_runs_game(void)
{
	return !network_game_distributed_client() && !global_network_game_client_get() ? TRUE :
		global_network_game_server_get() != NULL;
}

static boolean h2_medals_level(void)
{
	return h2_rules_level() && game_engine != NULL;
}

static struct h2_medal_record *h2_medals_own(long player_index)
{
	long absolute = player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	if (absolute < 0 || absolute >= H2_MEDALS_PLAYERS)
		return NULL;
	h2_medals.present[absolute] = TRUE;
	return &h2_medals.records[absolute];
}

static void h2_medals_award(long player_index, int medal)
{
	struct h2_medal_record *record = h2_medals_own(player_index);

	if (!record || medal < 0 || medal >= H2_MEDAL_COUNT)
		return;
	if (record->counts[medal] < 255)
		record->counts[medal]++;
	h2_medals.due = TRUE;
	if (getenv("HALO_H2_EVENT_LOG") || h2_medals_logging())
		platform_log("h2 medals: player %ld: %s (%d)", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index), h2_medal_string_id(medal),
			(int)record->counts[medal]);
}

static boolean h2_medals_unit_carries_flag(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;
	long k;

	if (!unit)
		return FALSE;
	for (k = 0; k < MAXIMUM_WEAPONS_PER_UNIT; k++)
	{
		long weapon_index = unit->unit.weapon_object_indices[k];

		if (weapon_index != NONE && object_try_and_get(weapon_index) && weapon_is_flag(weapon_index))
			return TRUE;
	}
	return FALSE;
}

/* the vehicle a player's unit drives, NONE for none */
static long h2_medals_unit_driving(long unit_index)
{
	struct unit_datum *unit = unit_index != NONE ? unit_try_and_get(unit_index) : NULL;

	if (!unit || unit->object.parent_object_index == NONE || !unit_try_and_get(unit->object.parent_object_index) ||
		object_get(unit->object.parent_object_index)->object.type != _object_type_vehicle ||
		!unit_seat_is_driver(unit->object.parent_object_index, unit->unit.parent_seat_index))
	{
		return NONE;
	}
	return unit->object.parent_object_index;
}

/* a slot's player has left and another has it: the records are the slot's,
so the new player's start empty (its medals, its row and its column of the
kills between players), and are told again */
static void h2_medals_slot_clear(long absolute)
{
	long other;

	memset(&h2_medals.records[absolute], 0, sizeof(h2_medals.records[absolute]));
	h2_medals.carrying[absolute] = FALSE;
	h2_medals.driving[absolute] = NONE;
	for (other = 0; absolute < H2_MEDALS_VERSUS && other < H2_MEDALS_PLAYERS; other++)
		h2_medals.records[other].kills_of[absolute] = 0;
	h2_medals.due = TRUE;
	if (h2_medals_logging())
		platform_log("h2 medals: slot %ld has a new player: its records start again", absolute);
}

static boolean h2_medals_vehicle_dead(long vehicle_index)
{
	struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;

	return vehicle && TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit);
}

/* (of what a change is sent for at once: everything but the ticks alive,
which count up every tick of every living player and are read only by the
report after the game - they go with the once-a-second refresh, to a
machine as it loads, and with every record once as the game ends) */
static unsigned long h2_medals_checksum(struct h2_medal_record const *record)
{
	struct h2_medal_record counted = *record;
	unsigned char const *bytes = (unsigned char const *)&counted;
	unsigned long checksum = 2166136261UL;
	size_t index;

	counted.life_ticks = 0;
	for (index = 0; index < sizeof(counted); index++)
		checksum = (checksum ^ bytes[index]) * 16777619UL;
	return checksum;
}

/* the distributed netcode carries them: this project's wire only */
boolean h2_net_kinds_on(void);

static boolean h2_medals_network_wanted(void)
{
	return h2_medals.counting && h2_net_kinds_on() && global_network_game_server_get() != NULL && !network_wire_crossplay();
}

/* ---------- public code */

void h2_medals_game_start(void)
{
	memset(&h2_medals, 0, sizeof(h2_medals));
	h2_medals_table_reset(&h2_medals.taken);
	memset(h2_medals.driving, 0xFF, sizeof(h2_medals.driving));
	/* (Halo 2's betrayal boot, the host's: h2_betrayal.c) */
	h2_betrayal_game_start();
	if (!h2_medals_level())
		return;
	h2_medals.counting = h2_medals_runs_game();
	platform_log("h2 medals: a Halo 2 level's game: %s", h2_medals.counting ? "counted here" :
		network_wire_crossplay() ? "a joiner of a crossplay game: no medals" : "a joiner: the host's");
}

void h2_medals_update(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	/* (the announcer's queued lines, h2_hud.c: each game engine tick) */
	{
		void h2_hud_announcer_update(void);

		h2_hud_announcer_update();
	}
	h2_betrayal_update();
	if (!h2_medals.counting || !h2_medals_level())
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute = (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct unit_datum *unit = player->unit_index != NONE ? unit_try_and_get(player->unit_index) : NULL;
		boolean alive = unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);

		if (absolute < 0 || absolute >= H2_MEDALS_PLAYERS || player->quit_out_of_game)
			continue;
		if (h2_medals.present[absolute] && h2_medals.players[absolute] != iterator.datum_index)
			h2_medals_slot_clear(absolute);
		h2_medals.players[absolute] = iterator.datum_index;
		h2_medals.present[absolute] = TRUE;
		if (alive && h2_medals.records[absolute].life_ticks < 0x7FFFFFFFUL)
			h2_medals.records[absolute].life_ticks++;
		h2_medals.carrying[absolute] = alive && h2_medals_unit_carries_flag(player->unit_index);
		h2_medals.driving[absolute] = alive ? h2_medals_unit_driving(player->unit_index) : NONE;
	}
}

void h2_medals_player_killed(long killing_player_index, long dead_player_index, boolean friendly_fire,
	short multiple_kills, short kills_in_a_row, short marks)
{
	struct player_datum *killer, *dead;
	short category = (short)(marks & 0xFF);
	long dead_absolute, killer_absolute;
	struct h2_medal_record *record;

	if (!h2_medals.counting || !h2_medals_level() || killing_player_index == NONE || dead_player_index == NONE ||
		killing_player_index == dead_player_index || friendly_fire)
	{
		return;
	}
	killer = player_try_and_get(killing_player_index);
	dead = player_try_and_get(dead_player_index);
	if (!killer || !dead)
		return;
	dead_absolute = (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index);
	killer_absolute = (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(killing_player_index);
	record = h2_medals_own(killing_player_index);
	if (!record)
		return;
	/* the chain (2 .. 7 and more) */
	if (multiple_kills >= 7)
		h2_medals_award(killing_player_index, H2_MEDAL_MULTIPLE_KILL_7);
	else if (multiple_kills >= 2)
		h2_medals_award(killing_player_index, H2_MEDAL_MULTIPLE_KILL_2 + multiple_kills - 2);
	/* the spree (5, 10, 15, 20, 25) */
	if (kills_in_a_row == 5)
		h2_medals_award(killing_player_index, H2_MEDAL_5_KILLS_IN_A_ROW);
	else if (kills_in_a_row == 10)
		h2_medals_award(killing_player_index, H2_MEDAL_10_KILLS_IN_A_ROW);
	else if (kills_in_a_row == 15)
		h2_medals_award(killing_player_index, H2_MEDAL_15_KILLS_IN_A_ROW);
	else if (kills_in_a_row == 20)
		h2_medals_award(killing_player_index, H2_MEDAL_20_KILLS_IN_A_ROW);
	else if (kills_in_a_row == 25)
		h2_medals_award(killing_player_index, H2_MEDAL_25_KILLS_IN_A_ROW);
	/* the kill's kind (sniper, splatter, stick, beat down, assassination) */
	if (category == H2_HUD_DAMAGE_SNIPER)
		h2_medals_award(killing_player_index, H2_MEDAL_SNIPER_KILL);
	if (category == H2_HUD_DAMAGE_VEHICLE)
		h2_medals_award(killing_player_index, H2_MEDAL_COLLISION_KILL);
	if (marks & 0x100)
		h2_medals_award(killing_player_index, H2_MEDAL_PLASMA_STICK);
	if (category == H2_HUD_DAMAGE_MELEE)
		h2_medals_award(killing_player_index, (marks & 0x200) ? H2_MEDAL_STEALTH_KILL : H2_MEDAL_BASH_KILL);
	/* the flag's carrier (the victim holding a flag, not a suicide) */
	if (dead_absolute >= 0 && dead_absolute < H2_MEDALS_PLAYERS &&
		(h2_medals.carrying[dead_absolute] || h2_medals_unit_carries_flag(dead->unit_index)))
	{
		boolean assault_active(void);

		/* (Assault's flag is its bomb) */
		h2_medals_award(killing_player_index, assault_active() ? H2_MEDAL_BOMB_CARRIER_KILL : H2_MEDAL_FLAG_CARRIER_KILL);
	}
	/* the opponent's vehicle destroyed, the driver with it (MCC's name of
	the medal; the last tick's driver: the wreck may have thrown him out) */
	if (dead_absolute >= 0 && dead_absolute < H2_MEDALS_PLAYERS &&
		(h2_medals_vehicle_dead(h2_medals.driving[dead_absolute]) || h2_medals_vehicle_dead(h2_medals_unit_driving(dead->unit_index))))
	{
		h2_medals_award(killing_player_index, H2_MEDAL_KILLED_VEHICLE);
	}
	/* the longest spree, the kills of each */
	if (kills_in_a_row > (short)record->best_spree)
		record->best_spree = (unsigned short)kills_in_a_row;
	if (dead_absolute >= 0 && dead_absolute < H2_MEDALS_VERSUS && record->kills_of[dead_absolute] < 255)
		record->kills_of[dead_absolute]++;
	h2_medals.due = TRUE;
	(void)killer_absolute;
}

/* (damage.c ahead of the kill's statistics, units.c unit_damage_aftermath)
a Halo 2 level's damage to a unit as its marks: the damage's category in
the low byte, bit 8 a stuck grenade's detonation (the damage effect h2w
flags with this engine's damage flag 20: a grenade's attached detonation),
bit 9 a melee from behind (a melee "lethal to the unsuspecting" landing on a
unit that did not see it, as damage.c's instant kill). A Halo 1 level's: the
category alone, as before. The kill lines and the medals read them
(h2_hud.c, above); the host's kill and a joiner's replay of it (the same
damage effect, the same direction) give the same marks. */
short h2_medals_damage_marks(long unit_index, struct damage_data const *damage, short category)
{
	boolean unit_unsuspecting_h2(long unit_index, real_vector3d const *direction);
	struct damage_effect_definition const *definition;
	short marks = (short)(category & 0xFF);

	if (!h2_rules_level() || !damage || damage->definition_index == NONE)
		return category;
	definition = damage_effect_definition_get(damage->definition_index);
	if (definition->damage.flags & (1UL << 20))
		marks |= 0x100;
	if (category == H2_HUD_DAMAGE_MELEE && definition->damage.side_effect == 2 /* lethal to the unsuspecting */ &&
		unit_index != NONE && object_try_and_get(unit_index) && unit_unsuspecting_h2(unit_index, &damage->direction))
	{
		marks |= 0x200;
	}
	/* (a test's kills of every kind in turn, HALO_H2_TEST_KINDS=1: a plain
	kill, a stick, a beat down, an assassination, a splatter, a snipe - the
	kill's marks as each would leave them, so its line and medals are told
	as for that kind; every machine counts the kills it sees the same) */
	{
		static long test_kills;
		static short const kinds[] = { 0, 0x100, H2_HUD_DAMAGE_MELEE, H2_HUD_DAMAGE_MELEE | 0x200, H2_HUD_DAMAGE_VEHICLE, H2_HUD_DAMAGE_SNIPER };
		char const *test = getenv("HALO_H2_TEST_KINDS");

		if (test && test[0] == '1')
		{
			marks = kinds[test_kills++ % (long)NUMBEROF(kinds)];
			platform_log("h2 medals: the test's kill %ld: marks %x", test_kills, (unsigned)marks);
		}
	}
	return marks;
}

void h2_medals_flag_grabbed(long player_index)
{
	if (h2_medals.counting && h2_medals_level())
		h2_medals_award(player_index, H2_MEDAL_FLAG_GRAB);
}

void h2_medals_flag_returned(long player_index)
{
	if (h2_medals.counting && h2_medals_level())
		h2_medals_award(player_index, H2_MEDAL_FLAG_RETURN);
}

void h2_medals_bomb_planted(long player_index)
{
	if (h2_medals.counting && h2_medals_level())
		h2_medals_award(player_index, H2_MEDAL_BOMB_PLANT);
}

void h2_medals_boarded(long player_index)
{
	/* (the event's line and announcer on every machine; the count on the host's) */
	if (!h2_medals_level() || player_index == NONE)
		return;
	h2_hud_mp_event(H2_HUD_EVENTS_GENERAL, H2_HUD_GENERAL_BOARDED_VEHICLE, player_index, NONE);
	if (h2_medals.counting)
		h2_medals_award(player_index, H2_MEDAL_BOARDED_VEHICLE);
}

/* (h2_hud.c h2_hud_kill_told, after the kill's medals) our extra medals of
a kill (h2_medals_protocol.h): a kill of another player who is not a
teammate; victim_spree is the dead player's kills in a row before it */
void h2_medals_kill_extras(long killing_player_index, long dead_player_index, boolean friendly_fire, short victim_spree)
{
	struct player_datum *killer;
	struct unit_datum *unit;
	struct h2_medal_record *record;
	int extra;

	if (!h2_medals.counting || !h2_medals_level() || killing_player_index == NONE || dead_player_index == NONE ||
		killing_player_index == dead_player_index || friendly_fire)
	{
		return;
	}
	killer = player_try_and_get(killing_player_index);
	if (!killer || !(record = h2_medals_own(killing_player_index)))
		return;
	unit = killer->unit_index != NONE ? unit_try_and_get(killer->unit_index) : NULL;
	for (extra = 0; extra < H2_EXTRA_MEDAL_COUNT; extra++)
	{
		boolean earned = extra == H2_EXTRA_MEDAL_KILLJOY ? victim_spree >= 5 :
			!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit);

		if (!earned || record->extras[extra] >= 255)
			continue;
		record->extras[extra]++;
		h2_medals.due = TRUE;
		if (h2_medals_logging())
			platform_log("h2 medals: player %ld: %s (%d)", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(killing_player_index),
				h2_extra_medal_key(extra), (int)record->extras[extra]);
	}
}

/* (damage.c, a killing blow to a player's head by damage that can make a
head shot) the killer's Head Shots - another player's
death, not their own */
void h2_medals_head_shot(long killing_player_index, long dead_player_index)
{
	struct h2_medal_record *record;

	if (!h2_medals.counting || !h2_medals_level() || killing_player_index == dead_player_index ||
		!(record = h2_medals_own(killing_player_index)))
	{
		return;
	}
	if (record->head_shots < 0xFFFF)
		record->head_shots++;
	h2_medals.due = TRUE;
	if (h2_medals_logging())
		platform_log("h2 medals: player %ld: a head shot (%d)", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(killing_player_index),
			(int)record->head_shots);
}

/* (the test's shot) a weapon's shot's damage if it can make a head shot
(its flags' head shot bits, 1 and 11), else NONE */
static long h2_medals_head_shot_damage(long weapon_index)
{
	struct weapon_definition *weapon;
	struct weapon_trigger_definition *trigger;
	long impact;

	if (weapon_index == NONE || !object_try_and_get(weapon_index))
		return NONE;
	weapon = weapon_definition_get(object_get(weapon_index)->definition_index);
	if (weapon->weapon.triggers.count <= 0)
		return NONE;
	trigger = TAG_BLOCK_GET_ELEMENT(&weapon->weapon.triggers, 0, struct weapon_trigger_definition);
	impact = trigger->projectile.index != NONE ? projectile_definition_get(trigger->projectile.index)->projectile.impact_damage.index : NONE;
	return impact != NONE && (damage_effect_definition_get(impact)->damage.flags & 0x802) ? impact : NONE;
}

/* (network_test.c's test shot: HALO_H2_TEST_HEAD_SHOT=1) the
test's shot lands on the target's head - its collision model's head
material, the one damage.c's head shot looks for - as a real shot there
would; FALSE (and the shot as before) with the setting off or no head */
boolean h2_medals_test_head_shot(struct damage_data *damage, long unit_index)
{
	struct object_definition const *definition;
	struct collision_model const *collision_model;
	short m;

	if (!getenv("HALO_H2_TEST_HEAD_SHOT") || !atoi(getenv("HALO_H2_TEST_HEAD_SHOT")) || !halo2_mode_active() ||
		!object_try_and_get(unit_index))
	{
		return FALSE;
	}
	/* (a shot that cannot make a head shot - the SMG's, which a Slayer
	game starts with in hand -: the shooter's weapon that can, the battle
	rifle beside it, as a player switching to it would shoot) */
	if (!(damage_effect_definition_get(damage->definition_index)->damage.flags & 0x802) && damage->owner_object_index != NONE &&
		object_try_and_get(damage->owner_object_index))
	{
		struct unit_datum *shooter = unit_get(damage->owner_object_index);
		short w;

		for (w = 0; w < 4; w++)
		{
			long weapon_index = shooter->unit.weapon_object_indices[w];

			if (weapon_index == NONE || !object_try_and_get(weapon_index))
				continue;
			if (h2_medals_head_shot_damage(weapon_index) != NONE)
			{
				damage->definition_index = h2_medals_head_shot_damage(weapon_index);
				break;
			}
		}
	}
	/* (none carried: one lying in the level picked up, as the test's kill
	picks one up - Lockout's battle rifles) */
	if (!(damage_effect_definition_get(damage->definition_index)->damage.flags & 0x802) && damage->owner_object_index != NONE &&
		object_try_and_get(damage->owner_object_index))
	{
		struct object_iterator objects;

		object_iterator_new(&objects, _object_mask_weapon, 0);
		while (object_iterator_next(&objects))
		{
			long impact = h2_medals_head_shot_damage(objects.index);

			if (object_get(objects.index)->object.parent_object_index == NONE && impact != NONE &&
				unit_add_weapon_to_inventory(damage->owner_object_index, objects.index, TRUE))
			{
				platform_log("h2 medals: the test's shooter picks up %s", tag_get_name(object_get(objects.index)->definition_index));
				damage->definition_index = impact;
				break;
			}
		}
	}
	definition = object_definition_get(object_get(unit_index)->definition_index);
	if (definition->object.collision_model.index == NONE)
		return FALSE;
	collision_model = collision_model_definition_get(definition->object.collision_model.index);
	for (m = 0; m < (short)collision_model->resistance.materials.count; m++)
	{
		if (TEST_FLAG(TAG_BLOCK_GET_ELEMENT(&collision_model->resistance.materials, m, struct damage_resistance_material)->flags,
			0 /* damage.c's _damage_material_head_bit */))
		{
			platform_log("h2 medals: the test's shot on %08lx's head (material %d, %s, flags %08lx)", (unsigned long)unit_index, (int)m,
				tag_get_name(damage->definition_index), (unsigned long)damage_effect_definition_get(damage->definition_index)->damage.flags);
			object_cause_damage(damage, unit_index, NONE, NONE, m, NULL);
			return TRUE;
		}
	}
	return FALSE;
}

/* (network_test.c's test kill, HALO_H2_TEST_STICK=N) the damage a plasma
grenade stuck to the target does as it goes off - the attached detonation
damage of the globals' grenade whose stuck detonation is flagged
(h2_medals_damage_marks), dealt as projectiles.c deals it, the killer its
owner -, for the target's every Nth death (1: each); NONE for the test's own
kill */
long h2_medals_test_stick_damage(long unit_index)
{
	struct game_globals *globals;
	struct unit_datum *target;
	struct player_datum *dead;
	long every, k;

	if (!getenv("HALO_H2_TEST_STICK") || (every = atol(getenv("HALO_H2_TEST_STICK"))) <= 0 || !h2_rules_level() ||
		!object_try_and_get(unit_index) || !(globals = scenario_get_game_globals()))
	{
		return NONE;
	}
	target = unit_get(unit_index);
	if (TEST_FLAG(target->object.damage_flags, _object_dead_bit))
		return NONE;
	dead = target->unit.player_index != NONE ? player_try_and_get(target->unit.player_index) : NULL;
	if (!dead || dead->statistics.deaths % every != 0)
		return NONE;
	for (k = 0; k < globals->grenades.count; k++)
	{
		long projectile = TAG_BLOCK_GET_ELEMENT(&globals->grenades, k, struct game_globals_grenade)->projectile.index;
		long attached = projectile != NONE ? projectile_definition_get(projectile)->projectile.attached_detonation_damage.index : NONE;

		if (attached != NONE && (damage_effect_definition_get(attached)->damage.flags & (1UL << 20)))
		{
			platform_log("h2 medals: the test's kill: %s stuck to %08lx goes off (%s)", tag_get_name(projectile), (unsigned long)unit_index,
				tag_get_name(attached));
			return attached;
		}
	}
	platform_log("h2 medals: the test's stick: no grenade with a stuck detonation in the globals");
	return NONE;
}

static void h2_medals_type_count(long player_index, int which)
{
	struct h2_medal_record *record = h2_medals_own(player_index);

	if (!record)
		return;
	if (record->type_counts[which] < 0xFFFF)
		record->type_counts[which]++;
	h2_medals.due = TRUE;
	if (h2_medals_logging())
		platform_log("h2 medals: player %ld: objective count %d (%d)", (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index), which,
			(int)record->type_counts[which]);
}

void h2_medals_king_kill(long killing_player_index, long dead_player_index, boolean friendly_fire, boolean killer_on_hill,
	boolean dead_on_hill)
{
	if (!h2_medals.counting || !h2_medals_level() || friendly_fire || killing_player_index == NONE ||
		killing_player_index == dead_player_index)
	{
		return;
	}
	if (dead_on_hill)
		h2_medals_type_count(killing_player_index, H2_MEDALS_TYPE_ON_HILL);
	if (killer_on_hill)
		h2_medals_type_count(killing_player_index, H2_MEDALS_TYPE_FROM_HILL);
}

void h2_medals_territory_changed(long previous_player_index, long holder_player_index)
{
	if (!h2_medals.counting || !h2_medals_level())
		return;
	if (previous_player_index != NONE && player_try_and_get(previous_player_index))
		h2_medals_type_count(previous_player_index, H2_MEDALS_TYPE_TERRITORIES_LOST);
	if (holder_player_index != NONE && player_try_and_get(holder_player_index))
		h2_medals_type_count(holder_player_index, H2_MEDALS_TYPE_TERRITORIES_TAKEN);
}

boolean h2_medals_carrying(long player_index)
{
	long absolute = player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	return absolute >= 0 && absolute < H2_MEDALS_PLAYERS && h2_medals.carrying[absolute];
}

boolean h2_medals_active(void)
{
	return h2_medals_level() && (h2_medals.counting || h2_medals.any_taken);
}

boolean h2_medals_record(long player_index, struct h2_medal_record *record)
{
	long absolute = player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NONE;

	memset(record, 0, sizeof(*record));
	if (absolute < 0 || absolute >= H2_MEDALS_PLAYERS || !h2_medals_level())
		return FALSE;
	if (h2_medals.counting)
	{
		*record = h2_medals.records[absolute];
		return h2_medals.present[absolute];
	}
	else
	{
		struct h2_medal_record const *taken = h2_medals_table_get(&h2_medals.taken, (int)absolute);

		if (!taken)
			return FALSE;
		*record = *taken;
		return TRUE;
	}
}

char const *h2_medals_word(char const *id, char const *fallback)
{
	char const *words = h2_hud_word(id);

	return words && words[0] ? words : fallback;
}

char const *h2_medals_words(int medal)
{
	return h2_medals_word(h2_medal_string_id(medal), h2_medal_fallback_words(medal));
}

/* ---------- the network */

unsigned short h2_medals_network_entry_size(void)
{
	return (unsigned short)sizeof(struct h2_medals_net_entry);
}

static void h2_medals_send_message(struct h2_medals_message *message, short count, long machine_index)
{
	word size = (word)(sizeof(message->header) + (size_t)count * sizeof(struct h2_medals_net_entry));

#if defined(HALO_H2_ONLINE) || defined(HALO_HALO2)
	/* (Halo 2 mode's system link too - the joiner's report's
	MEDALS and PLAYER VS. PLAYER pages are the host's counts) */
	if (machine_index == NONE)
		distributed_send(message, _distributed_message_h2_medals, count, size, _distributed_to_clients);
	else
		distributed_send_to_machine(machine_index, message, _distributed_message_h2_medals, count, size);
#else
	/* (port) Halo 2 mode plays offline and split screen for now: no joiner
	to send the host's medals to (PLAN-next: Delta) */
	(void)machine_index; (void)message; (void)size;
#endif
}

void h2_medals_network_send(boolean refresh)
{
	struct h2_medals_message message;
	short count = 0, refreshed = 0, step;
	long game_time = game_time_get();
	boolean ended;

	if (!h2_medals_network_wanted())
		return;
	/* (the game's end: every record once, with its ticks alive as they ended) */
	ended = game_engine_postgame_mode() != 0 && !h2_medals.ended_told;
	if (!h2_medals.due && !ended && game_time % H2_MEDALS_SEND_TICKS != 0)
		return;
	h2_medals.due = FALSE;
	if (ended)
		h2_medals.ended_told = TRUE;
	for (step = 0; step < H2_MEDALS_PLAYERS; step++)
	{
		short player_index = (short)((h2_medals.cursor + step) % H2_MEDALS_PLAYERS);
		unsigned long checksum;
		boolean force = ended || (refresh && refreshed < H2_MEDALS_REFRESH_PLAYERS);

		if (!h2_medals.present[player_index] || !distributed_player(player_index))
			continue;
		checksum = h2_medals_checksum(&h2_medals.records[player_index]);
		if (checksum == h2_medals.sent[player_index] && !force)
			continue;
		if (force)
			refreshed++;
		h2_medals.sent[player_index] = checksum;
		h2_medals_net_encode(&message.entries[count++], player_index, &h2_medals.records[player_index]);
		if (count == H2_MEDALS_ENTRIES_PER_MESSAGE)
		{
			h2_medals_send_message(&message, count, NONE);
			count = 0;
		}
	}
	if (refresh)
		h2_medals.cursor = (short)((h2_medals.cursor + H2_MEDALS_REFRESH_PLAYERS) % H2_MEDALS_PLAYERS);
	if (count)
		h2_medals_send_message(&message, count, NONE);
}

void h2_medals_network_send_all(long machine_index)
{
	struct h2_medals_message message;
	short count = 0, player_index;

	if (!h2_medals_network_wanted())
		return;
	for (player_index = 0; player_index < H2_MEDALS_PLAYERS; player_index++)
	{
		if (!h2_medals.present[player_index] || !distributed_player(player_index))
			continue;
		h2_medals_net_encode(&message.entries[count++], player_index, &h2_medals.records[player_index]);
		if (count == H2_MEDALS_ENTRIES_PER_MESSAGE)
		{
			h2_medals_send_message(&message, count, machine_index);
			count = 0;
		}
	}
	if (count)
		h2_medals_send_message(&message, count, machine_index);
}

void h2_medals_network_handle(void const *entries, short count, long machine_index)
{
	struct h2_medals_net_entry const *entry = (struct h2_medals_net_entry const *)entries;
	unsigned long now = system_milliseconds();
	short index;
	int taken = 0;

	/* (the host's alone - a client has no host of its own to send to -, on
	this project's wire, on a joiner of a Halo 2 level's game) */
	if (machine_index != NONE || h2_medals.counting || !network_game_distributed_client() || network_wire_crossplay() ||
		!h2_net_kinds_on() || !h2_medals_level())
	{
		return;
	}
	for (index = 0; index < count; index++)
		taken += h2_medals_table_take(&h2_medals.taken, &entry[index], (uint32_t)now);
	if (taken)
	{
		h2_medals.any_taken = TRUE;
		if (h2_medals_logging())
			platform_log("h2 medals: the host's records: %d of %d entries taken", taken, (int)count);
	}
}
