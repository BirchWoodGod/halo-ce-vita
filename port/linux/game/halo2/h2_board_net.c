/*
H2_BOARD_NET.C

Halo 2's boarding over the network: what the seats alone do not tell a
joiner.

Boarding rides the engine's seat sync: the host decides
(units.c's units_boarding_update, h2_vehicle_damage.c's
h2_vehicle_hull_boarder) and each player's vehicle and seat go out with its
unit's state. Three things were the host's alone:

- the thrown-out rider's ejection, a custom animation played in the seat
  before it leaves it (unit_boarding_eject);
- a hull boarder's blow on the hatch and its grenade dropped in, custom
  animations played in the boarding seat (h2_vehicle_hull_boarder);
- the boarder's view turned the way the vehicle faces as it takes the seat
  (unit_boarding_face_vehicle).

The two animations go to the joiners with the host's damage animations
(network_objects.c: _distributed_message_damage_animations, each in three
ticks' messages), as an entry of a type of their own
(H2_BOARD_NET_ANIMATION_TYPE: a build without it lets the entry go, as any
type it does not know). The entry names the unit and the animation of its
own graph, the host's pick; a joiner plays exactly that one. Only players'
units: an AI unit's custom animations are its actor's state's
(network_actors.c), and in network co-op every unit's are co-op's events'.

The view is turned on the joiner whose player it is, as the host's seat
for it gets there (network_objects_set_seat).

HALO_H2_BOARD_LOG=1 logs what is sent and played, and each tick a seated
player's unit plays a custom animation (both machines, to be compared).
HALO_H2_BOARD_TEST=<seconds> is the host's scripted board for the network
test (see h2_board_net_test_tick).
*/

#include "cseries.h"
#include "render_epoch.h" /* HALO_ENV_ONCE */
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/players.h"
#include "memory/data.h"
#include "models/model_animation_definitions.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "tag_files/tag_groups.h"
#include "cache/cache_files.h"
#include "units/units.h"
#include "units/unit_definitions.h"

#include "network_distributed.h"
#include "network_coop.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
extern unsigned long halo_map_generation;

/* (units.c) */
boolean h2_boarding_rules(void);
boolean network_game_distributed_client(void);
short unit_seat_boarding_target(long vehicle_index, short seat_index);
boolean unit_seat_boarding_beats(long vehicle_index, short seat_index);
void unit_boarding_face_vehicle(long unit_index, long vehicle_index);
/* (network_objects.c) */
void network_objects_h2_board_animation(long unit_index, short animation_index);

enum
{
	H2_BOARD_NET_UNITS = 64,
	/* (a joiner's own player thrown out: how long after the host's ejection
	began here the host's word that it is out of the seat is taken at once) */
	H2_BOARD_NET_EJECTION_TICKS = 3 * TICKS_PER_SECOND,
};

static boolean h2_board_net_log(void)
{
	return HALO_ENV_ONCE("HALO_H2_BOARD_LOG") != NULL;
}

/* the unit's own graph (the one both animations are of), NONE for none */
static long h2_board_net_graph(long unit_index)
{
	return unit_definition_get(unit_get(unit_index)->definition_index)->object.animation_graph.index;
}

static char const *h2_board_net_animation_name(long graph_index, short animation_index)
{
	struct animation_graph *graph = graph_index != NONE ? animation_graph_definition_get(graph_index) : NULL;

	return graph && VALID_INDEX(animation_index, graph->animations.count) ?
		TAG_BLOCK_GET_ELEMENT(&graph->animations, animation_index, struct animation)->name : "(none)";
}

/* ---------- the host */

/* (units.c's unit_boarding_eject, h2_vehicle_damage.c's
h2_vehicle_hull_boarder) the unit's custom animation started, as
unit_start_user_animation does, and the host's pick queued for its joiners */
boolean h2_board_net_start_animation(long unit_index, long graph_index, char const *name)
{
	struct unit_datum *unit;

	if (!unit_start_user_animation(unit_index, graph_index, name, FALSE))
		return FALSE;
	unit = unit_get(unit_index);
	if (unit->unit.player_index != NONE && game_connection() == _game_connection_network_server && !network_coop_active() &&
		graph_index == h2_board_net_graph(unit_index) && unit->unit.animation.state == _unit_state_user_animation)
	{
		network_objects_h2_board_animation(unit_index, unit->object.animation.state.index);
		if (h2_board_net_log())
		{
			platform_log("h2 board net: tick %ld: the host sends unit %08lx's animation %d (%s)", (long)game_time_get(),
				(unsigned long)unit_index, (int)unit->object.animation.state.index,
				h2_board_net_animation_name(graph_index, unit->object.animation.state.index));
		}
	}
	return TRUE;
}

/* ---------- a joiner */

/* (the picks played: a pick is sent three times) */
static struct
{
	long unit_index;
	unsigned long generation;
	long tick;          /* (when it was played here, NONE if it was not) */
	byte number;
} h2_board_net_played[H2_BOARD_NET_UNITS];

/* (network_objects.c's network_objects_handle_damage_animations) an entry of
this module's type: the host's unit plays that animation of its graph */
void h2_board_net_handle_animation(long unit_index, short animation_index, byte number)
{
	struct unit_datum *unit;
	struct animation_graph *graph;
	long graph_index, slot;

	if (!network_game_distributed_client() || network_coop_active() || !h2_boarding_rules())
		return;
	if (!distributed_object_index_valid(unit_index) || !network_objects_client_has(unit_index) ||
		(unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_biped)) == NULL ||
		TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
	{
		return;
	}
	graph_index = h2_board_net_graph(unit_index);
	if (graph_index == NONE)
		return;
	graph = animation_graph_definition_get(graph_index);
	if (!VALID_INDEX(animation_index, graph->animations.count) ||
		TAG_BLOCK_GET_ELEMENT(&graph->animations, animation_index, struct animation)->type != _animation_base)
	{
		return;
	}
	slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) % H2_BOARD_NET_UNITS;
	if (h2_board_net_played[slot].unit_index == unit_index && h2_board_net_played[slot].generation == halo_map_generation &&
		h2_board_net_played[slot].number == number)
	{
		return;
	}
	h2_board_net_played[slot].unit_index = unit_index;
	h2_board_net_played[slot].generation = halo_map_generation;
	h2_board_net_played[slot].number = number;
	h2_board_net_played[slot].tick = NONE;
	/* (a seat's animation: only in a seat. A unit this machine has out of
	it already - its own player's, who left - keeps what it does) */
	if (unit->object.parent_object_index == NONE || unit->unit.parent_seat_index == NONE)
		return;
	unit_port_play_user_animation(unit_index, graph_index, animation_index, FALSE, 0);
	h2_board_net_played[slot].tick = game_time_get();
	if (h2_board_net_log())
	{
		platform_log("h2 board net: tick %ld: unit %08lx plays the host's animation %d (%s)", (long)game_time_get(),
			(unsigned long)unit_index, (int)animation_index, h2_board_net_animation_name(graph_index, animation_index));
	}
}

/* (network_objects.c's network_objects_set_seat, before the unit is moved)
whether the host's seat for the unit is the one its boarding seat boards:
the boarder taking the seat */
boolean h2_board_net_seat_boarded(long unit_index, long vehicle_index, short seat_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit);

	return unit && vehicle_index != NONE && seat_index != NONE && h2_boarding_rules() &&
		unit->object.parent_object_index == vehicle_index && unit->unit.parent_seat_index != NONE &&
		unit->unit.parent_seat_index != seat_index &&
		unit_seat_boarding_target(vehicle_index, unit->unit.parent_seat_index) == seat_index;
}

/* (network_distributed.c's distributed_handle_unit_state: a joiner's own
player's seat, which waits out its prediction's round trip before the
host's is taken) whether the host's seat for the unit is boarding's doing,
taken at once: the seat its boarding seat boards, or out of the seat the
host's ejection was just played in - neither is a seat the player could
have predicted otherwise */
boolean h2_board_net_seat_now(long unit_index, long vehicle_index, short seat_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit);
	long slot = DATUM_INDEX_TO_ABSOLUTE_INDEX(unit_index) % H2_BOARD_NET_UNITS;

	if (!unit || !h2_boarding_rules() || unit->object.parent_object_index == NONE || unit->unit.parent_seat_index == NONE)
		return FALSE;
	if (vehicle_index != NONE)
		return h2_board_net_seat_boarded(unit_index, vehicle_index, seat_index);
	return h2_board_net_played[slot].unit_index == unit_index && h2_board_net_played[slot].generation == halo_map_generation &&
		h2_board_net_played[slot].tick != NONE && game_time_get() >= h2_board_net_played[slot].tick &&
		game_time_get() - h2_board_net_played[slot].tick < H2_BOARD_NET_EJECTION_TICKS &&
		unit_seat_boarding_target(unit->object.parent_object_index, unit->unit.parent_seat_index) == NONE;
}

/* (network_objects_set_seat, the unit moved) the boarder in the seat: it
faces the way the vehicle does, and its own player's view with it, as the
host turns its own (units_boarding_update) */
void h2_board_net_seat_taken(long unit_index, long vehicle_index, short seat_index)
{
	struct unit_datum *unit = (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit);

	if (!unit || unit->object.parent_object_index != vehicle_index || unit->unit.parent_seat_index != seat_index)
		return;
	unit_boarding_face_vehicle(unit_index, vehicle_index);
	if (h2_board_net_log())
	{
		platform_log("h2 board net: tick %ld: unit %08lx takes seat %d of %08lx, turned to the vehicle's heading",
			(long)game_time_get(), (unsigned long)unit_index, (int)seat_index, (unsigned long)vehicle_index);
	}
}

/* ---------- the log and the test */

/* (HALO_H2_BOARD_LOG, both machines, each tick) every seated player's unit
playing a custom animation: its seat, animation and frame */
static void h2_board_net_log_tick(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!h2_board_net_log() || !h2_boarding_rules())
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = player->unit_index != NONE ?
			(struct unit_datum *)object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit) : NULL;

		if (!unit || unit->object.parent_object_index == NONE || unit->unit.animation.state != _unit_state_user_animation)
			continue;
		platform_log("h2 board net: tick %ld: player %ld unit %08lx seat %d of %08lx: animation %d (%s) frame %d",
			(long)game_time_get(), (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), (unsigned long)player->unit_index,
			(int)unit->unit.parent_seat_index, (unsigned long)unit->object.parent_object_index,
			(int)unit->object.animation.state.index,
			h2_board_net_animation_name(unit->object.animation.animation_graph_index, unit->object.animation.state.index),
			(int)unit->object.animation.state.frame_index);
	}
}

/* (units.c's units_boarding_update, a joiner's tick) */
void h2_board_net_client_tick(void)
{
	h2_board_net_log_tick();
}

/* the test's hull boarder and the buttons it presses next
(h2_vehicle_hull_boarder asks) */
static struct
{
	long start;         /* (the tick the script began, NONE before) */
	long vehicle_index;
	long rider_index;
	long boarder_index;
	short step;
	long press_unit_index;
	unsigned long press;
} h2_board_net_test = { NONE, NONE, NONE, NONE, 0, NONE, 0 };

unsigned long h2_board_net_test_pressed(long unit_index)
{
	unsigned long press = 0;

	if (h2_board_net_test.press && h2_board_net_test.press_unit_index == unit_index)
	{
		press = h2_board_net_test.press;
		h2_board_net_test.press = 0;
	}
	return press;
}

/* (units.c's units_boarding_update, the host's tick)
HALO_H2_BOARD_TEST=<seconds>: that long into a network game with two
players, the host seats one in the nearest vehicle that has a boarding seat
(HALO_H2_BOARD_TEST_VEHICLE: whose tag's name has that), and three seconds
later the other in its boarding seat, as boarding does. On a hull the
boarder then strikes the hatch (5 and 8 seconds after) and drops a grenade
in (11 seconds after). The first player rides and the last boards;
HALO_H2_BOARD_TEST_BOARDER=first the other way round */
void h2_board_net_test_tick(void)
{
	char const *seconds = HALO_ENV_ONCE("HALO_H2_BOARD_TEST");
	char const *name = HALO_ENV_ONCE("HALO_H2_BOARD_TEST_VEHICLE");
	char const *who = HALO_ENV_ONCE("HALO_H2_BOARD_TEST_BOARDER");
	struct data_iterator iterator;
	struct player_datum *player, *first = NULL, *last = NULL;
	long now = game_time_get(), elapsed;

	h2_board_net_log_tick();
	if (!seconds || game_connection() != _game_connection_network_server || !h2_boarding_rules())
		return;
	if (now < h2_board_net_test.start)
		h2_board_net_test.start = NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (!first)
			first = player;
		last = player;
	}
	if (!first || last == first || first->unit_index == NONE || last->unit_index == NONE)
		return;
	if (h2_board_net_test.start == NONE)
	{
		struct object_iterator vehicles;
		long rider_index = who && !strcmp(who, "first") ? last->unit_index : first->unit_index;
		long boarder_index = who && !strcmp(who, "first") ? first->unit_index : last->unit_index;
		long nearest_index = NONE;
		real nearest_distance = 0.0f;
		short seat_index, boarding_seat_index = NONE;

		if (now < atoi(seconds) * TICKS_PER_SECOND || h2_board_net_test.step == NONE)
			return;
		object_iterator_new(&vehicles, _object_mask_vehicle, 0);
		while (object_iterator_next(&vehicles))
		{
			struct object_datum *vehicle = object_get(vehicles.index);
			struct unit_definition *definition = unit_definition_get(vehicle->definition_index);
			real distance = distance_squared3d(&object_get(rider_index)->object.position, &vehicle->object.position);
			boolean boards = FALSE;

			for (seat_index = 0; seat_index < definition->unit.seats.count; seat_index++)
				boards |= unit_seat_boarding_target(vehicles.index, seat_index) != NONE;
			platform_log("h2 board test: vehicle %08lx %s%s", (unsigned long)vehicles.index, tag_get_name(vehicle->definition_index),
				boards ? " (boarded)" : "");
			if (!boards || TEST_FLAG(vehicle->object.damage_flags, _object_dead_bit) ||
				(name && *name && !strstr(tag_get_name(vehicle->definition_index), name)))
			{
				continue;
			}
			if (nearest_index == NONE || distance < nearest_distance)
			{
				nearest_index = vehicles.index;
				nearest_distance = distance;
			}
		}
		h2_board_net_test.step = NONE;      /* (once a game, whatever comes of it) */
		/* (none of that name about: one made beside the rider, if the level
		has its tag) */
		if (nearest_index == NONE && name && *name)
		{
			struct tag_iterator tags;
			long tag_index;

			tag_iterator_new(&tags, 'vehi');
			while (nearest_index == NONE && (tag_index = tag_iterator_next(&tags)) != NONE)
			{
				struct object_placement_data placement;
				struct object_datum *rider = object_get(rider_index);

				if (!strstr(tag_get_name(tag_index), name))
					continue;
				object_placement_data_new(&placement, tag_index, NONE);
				placement.position = rider->object.position;
				placement.position.x += 4.0f * rider->object.forward.i;
				placement.position.y += 4.0f * rider->object.forward.j;
				placement.position.z += 1.5f;
				nearest_index = object_new(&placement);
				platform_log("h2 board test: vehicle %08lx %s made beside the rider", (unsigned long)nearest_index, tag_get_name(tag_index));
			}
		}
		if (nearest_index == NONE)
		{
			platform_log("h2 board test: no vehicle to board");
			return;
		}
		for (seat_index = 0; seat_index < unit_definition_get(object_get(nearest_index)->definition_index)->unit.seats.count; seat_index++)
		{
			if (unit_seat_boarding_target(nearest_index, seat_index) != NONE)
			{
				boarding_seat_index = seat_index;
				break;
			}
		}
		if (boarding_seat_index == NONE)
		{
			platform_log("h2 board test: vehicle %08lx has no boarding seat", (unsigned long)nearest_index);
			return;
		}
		if (!unit_enter_seat(rider_index, nearest_index, unit_seat_boarding_target(nearest_index, boarding_seat_index)))
		{
			platform_log("h2 board test: unit %08lx cannot ride %08lx", (unsigned long)rider_index, (unsigned long)nearest_index);
			return;
		}
		h2_board_net_test.start = now;
		h2_board_net_test.vehicle_index = nearest_index;
		h2_board_net_test.rider_index = rider_index;
		h2_board_net_test.boarder_index = boarder_index;
		h2_board_net_test.step = 1;
		platform_log("h2 board test: tick %ld: unit %08lx rides seat %d of %08lx (%s); unit %08lx boards by seat %d%s", now,
			(unsigned long)rider_index, (int)unit_seat_boarding_target(nearest_index, boarding_seat_index), (unsigned long)nearest_index,
			tag_get_name(object_get(nearest_index)->definition_index), (unsigned long)boarder_index, (int)boarding_seat_index,
			unit_seat_boarding_beats(nearest_index, boarding_seat_index) ? " (a hull's)" : "");
		return;
	}
	if (!object_try_and_get(h2_board_net_test.vehicle_index) || !object_try_and_get(h2_board_net_test.boarder_index) ||
		!object_try_and_get(h2_board_net_test.rider_index))
	{
		return;
	}
	elapsed = now - h2_board_net_test.start;
	if (h2_board_net_test.step == 1 && elapsed >= 3 * TICKS_PER_SECOND)
	{
		struct unit_definition *definition = unit_definition_get(object_get(h2_board_net_test.vehicle_index)->definition_index);
		struct unit_datum *boarder = unit_get(h2_board_net_test.boarder_index);
		short seat_index;
		boolean seated = FALSE;

		h2_board_net_test.step = 2;
		/* (a grenade to drop in) */
		if (boarder->unit.current_grenade_index >= 0 && boarder->unit.current_grenade_index < NUMBER_OF_UNIT_GRENADE_TYPES &&
			boarder->unit.grenade_counts[boarder->unit.current_grenade_index] <= 0)
		{
			boarder->unit.grenade_counts[boarder->unit.current_grenade_index] = 2;
		}
		for (seat_index = 0; seat_index < definition->unit.seats.count && !seated; seat_index++)
		{
			if (unit_seat_boarding_target(h2_board_net_test.vehicle_index, seat_index) != NONE)
				seated = unit_enter_seat(h2_board_net_test.boarder_index, h2_board_net_test.vehicle_index, seat_index);
		}
		platform_log("h2 board test: tick %ld: unit %08lx %s (enemies: %s)", now, (unsigned long)h2_board_net_test.boarder_index,
			seated ? "boards" : "cannot board",
			game_team_is_enemy(boarder->object.owner_team_index, object_get(h2_board_net_test.rider_index)->object.owner_team_index) ?
			"yes" : "no");
	}
	else if ((h2_board_net_test.step == 2 && elapsed >= 8 * TICKS_PER_SECOND) ||
		(h2_board_net_test.step == 3 && elapsed >= 11 * TICKS_PER_SECOND) ||
		(h2_board_net_test.step == 4 && elapsed >= 14 * TICKS_PER_SECOND))
	{
		struct unit_datum *boarder = unit_get(h2_board_net_test.boarder_index);
		boolean grenade = h2_board_net_test.step == 4;

		h2_board_net_test.step++;
		if (boarder->object.parent_object_index == h2_board_net_test.vehicle_index && boarder->unit.parent_seat_index != NONE &&
			unit_seat_boarding_beats(h2_board_net_test.vehicle_index, boarder->unit.parent_seat_index))
		{
			h2_board_net_test.press_unit_index = h2_board_net_test.boarder_index;
			h2_board_net_test.press = grenade ? FLAG(_unit_control_throw_grenade_bit) : FLAG(_unit_control_use_equipment_bit);
			platform_log("h2 board test: tick %ld: unit %08lx on the hull presses %s", now,
				(unsigned long)h2_board_net_test.boarder_index, grenade ? "grenade" : "melee");
		}
	}
}
