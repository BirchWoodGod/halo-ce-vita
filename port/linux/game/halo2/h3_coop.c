/*
H3_COOP.C

Halo 3 campaign co-op (h3_coop.h). This engine's campaign co-op plays it: the
shared engine makes a player for each local player (player_spawn_count) with a
view and a HUD each, respawns the dead beside a living teammate and reverts to
the last checkpoint when all are dead; a network co-op game (network_coop.c)
adds the players who joined. What Halo 3 adds is here:

- who plays: in the campaign lobby controllers 2 to 4 join with A or START and
  leave with B; START GAME makes a local player for the first controller and
  each one joined. HALO_H3_COOP_PLAYERS (1 to 4): that many, whatever joined
  (tests);
- each player's number, as the scripts count them: player0 the first local
  player, player1 to player3 the rest in the order they were made (the scripts'
  (player_get n), (list_get (players) n));
- where each starts: a Halo 3 campaign level has a starting location for each
  campaign player at its insertion point (the Chief's, then the co-op
  players'). In co-op h3_level.c keeps the co-op players' after the Chief's and
  names them here; a player with none of its own (a level with fewer, a fifth
  in a network game) starts a step behind the first player, as Halo 2's
  four-player co-op does (h2_rules.c).

Alone nothing here changes what plays: no co-op location is kept, every
player's number is the first local player's, and the count is one.
*/

#include "cseries.h"
#include "h3_coop.h"
#include "h3_campaign.h"
#include "h3_level.h"
#include "h3_survival.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "game/players_runtime.h"
#include "input/input.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "main/main.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "units/units.h"
#include "scenario/scenario.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
boolean network_coop_active(void);
boolean h3_menu_scene(void);
boolean halo3_mode_active(void);
boolean halo3odst_mode_active(void);

/* how far behind its first player a player with no starting location of its
own starts, a row for each (world units: a little more than a biped's width).
STAND-IN: Halo 2's four-player co-op value (h2_rules.c); where the original
puts such a player is not measured */
#define H3_COOP_EXTRA_SPACING 0.6f

static struct
{
	/* the campaign lobby's joined controllers (bit n: controller n; the first
	always plays) and each controller's buttons last tick */
	unsigned joined;
	unsigned char held[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	boolean front_end;
	/* (a level played since the game started: the front end that follows is a return to it) */
	boolean played;
	/* the level's starting location of each campaign player (NONE: none) */
	long starts[H3_COOP_MAXIMUM_PLAYERS];
} h3_coop = { 0, { 0 }, FALSE, FALSE, { NONE, NONE, NONE, NONE } };

/* ---------- who plays */

boolean h3_coop_wanted(void)
{
	return player_spawn_count > 1 || network_coop_active();
}

boolean h3_coop_level_wanted(void)
{
	/* (a network game's campaign level: network co-op - network_coop_active asks the scenario, not yet the one being
	made) */
	return h3_coop_wanted() || game_connection() == _game_connection_network_server || game_connection() == _game_connection_network_client;
}

boolean h3_coop_active(void)
{
	return h3_coop_wanted() && h3_level_direct_loaded() && !game_engine_running() && !h3_menu_scene() && !h3_survival_asked();
}

short h3_coop_player_count(void)
{
	struct data_iterator iterator;
	struct player_datum *player;
	short count = 0;

	if (!h3_coop_active())
		return 1;
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		if (!player->quit_out_of_game)
			count++;
	}
	return count > 0 ? count : 1;
}

long h3_coop_player_index(short slot)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long first = local_player_get_player_index(0);
	short at = 1;

	if (slot == 0)
		return first;
	if (slot < 0 || slot >= H3_COOP_MAXIMUM_PLAYERS || !h3_coop_active())
		return NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		if (iterator.datum_index == first || player->quit_out_of_game)
			continue;
		if (at == slot)
			return iterator.datum_index;
		at++;
	}
	return NONE;
}

long h3_coop_player_unit(short slot)
{
	long player = h3_coop_player_index(slot);
	long unit = player != NONE ? player_get(player)->unit_index : NONE;

	if (unit == NONE || !object_try_and_get(unit) || TEST_FLAG(object_get(unit)->object.damage_flags, _object_dead_bit))
		return NONE;
	return unit;
}

short h3_coop_player_slot(long player_index)
{
	short slot;

	for (slot = 0; slot < H3_COOP_MAXIMUM_PLAYERS && player_index != NONE; slot++)
	{
		if (h3_coop_player_index(slot) == player_index)
			return slot;
	}
	return NONE;
}

/* ---------- network co-op */

/* the campaign's missions (Halo 3's levels\solo) */
static char const *const h3_coop_missions[] =
{
	"005_intro", "010_jungle", "020_base", "030_outskirts", "040_voi", "050_floodvoi", "070_waste", "100_citadel", "110_hc",
	"120_halo", "130_epilogue",
};

boolean h3_coop_campaign_level(char const *map_name)
{
	char const *file;
	size_t length;
	short k;

	if (!map_name || !halo3_mode_active() || halo3odst_mode_active())
		return FALSE;
	/* (the level's own path, levels\solo\<name>\<name>, or its file's name) */
	file = strrchr(map_name, '\\');
	file = file ? file + 1 : map_name;
	length = strlen(file);
	if (length > 4 && !strcmp(file + length - 4, ".map"))
		length -= 4;
	for (k = 0; k < (short)NUMBEROF(h3_coop_missions); k++)
	{
		if (strlen(h3_coop_missions[k]) == length && !strncmp(file, h3_coop_missions[k], length))
			return TRUE;
	}
	return FALSE;
}

/* ---------- the campaign lobby */

static short h3_coop_forced_count(void)
{
	char const *setting = getenv("HALO_H3_COOP_PLAYERS");

	if (setting && setting[0] >= '1' && setting[0] <= '4' && !setting[1])
		return (short)(setting[0] - '0');
	return 0;
}

void h3_coop_lobby_update(boolean campaign_lobby)
{
	short controller;

	for (controller = 1; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		struct gamepad_state const *pad = input_has_gamepad(controller) ? input_get_gamepad_state(controller) : NULL;
		unsigned char now = 0;

		if (pad)
		{
			now = (unsigned char)((pad->buttons[_gamepad_analog_button_a] ? 1 : 0) | (pad->buttons[_gamepad_binary_button_start] ? 2 : 0) |
				(pad->buttons[_gamepad_analog_button_b] ? 4 : 0));
		}
		/* (a controller unplugged leaves) */
		if (!pad && (h3_coop.joined & (1u << controller)))
		{
			h3_coop.joined &= ~(1u << controller);
			platform_log("h3 coop: controller %d left the campaign lobby (unplugged)", (int)controller + 1);
		}
		if (campaign_lobby && pad)
		{
			unsigned char pressed = (unsigned char)(now & ~h3_coop.held[controller]);

			if ((pressed & 3) && !(h3_coop.joined & (1u << controller)))
			{
				h3_coop.joined |= 1u << controller;
				platform_log("h3 coop: controller %d joined the campaign lobby (%d players)", (int)controller + 1, (int)h3_coop_lobby_count());
			}
			else if ((pressed & 4) && (h3_coop.joined & (1u << controller)))
			{
				h3_coop.joined &= ~(1u << controller);
				platform_log("h3 coop: controller %d left the campaign lobby (%d players)", (int)controller + 1, (int)h3_coop_lobby_count());
			}
		}
		h3_coop.held[controller] = now;
	}
}

unsigned h3_coop_lobby_controllers(void)
{
	return h3_coop.joined;
}

short h3_coop_lobby_count(void)
{
	short count = 1, controller, forced = h3_coop_forced_count();

	if (forced)
		return forced;
	for (controller = 1; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		if (h3_coop.joined & (1u << controller))
			count++;
	}
	return count;
}

void h3_coop_lobby_start(void)
{
	short count = h3_coop_lobby_count(), local = 0, controller;
	unsigned used = 1u;

	player_spawn_count = count;
	/* (the first controller for the first player; then each joined one, in order; past those - a count the test
	asked for - the next ones not used) */
	player_ui_set_single_player_local_player_controller(local++, 0);
	for (controller = 1; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS && local < count; controller++)
	{
		if (h3_coop.joined & (1u << controller))
		{
			player_ui_set_single_player_local_player_controller(local++, controller);
			used |= 1u << controller;
		}
	}
	for (controller = 1; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS && local < count; controller++)
	{
		if (!(used & (1u << controller)))
			player_ui_set_single_player_local_player_controller(local++, controller);
	}
	if (count > 1)
		platform_log("h3 coop: the mission starts with %d local players, split screen", (int)count);
}

void h3_coop_solo_start(void)
{
	player_spawn_count = 1;
	player_ui_set_single_player_local_player_controller(0, 0);
}

void h3_coop_menu_update(boolean front_end)
{
	/* (back in the front end after a co-op mission - this engine's main menu up, or Halo 3's menu level -: one
	player again for whatever is started next outside the campaign lobby) */
	if (!front_end && h3_level_direct_loaded())
		h3_coop.played = TRUE;
	if (front_end && !h3_coop.front_end && h3_coop.played && player_spawn_count != 1)
	{
		platform_log("h3 coop: the front end: one local player again (was %d)", (int)player_spawn_count);
		player_spawn_count = 1;
	}
	h3_coop.front_end = front_end;
}

/* ---------- where each player starts */

void h3_coop_starts_reset(void)
{
	short slot;

	for (slot = 0; slot < H3_COOP_MAXIMUM_PLAYERS; slot++)
		h3_coop.starts[slot] = NONE;
}

void h3_coop_start_set(short slot, long location_index)
{
	if (slot >= 0 && slot < H3_COOP_MAXIMUM_PLAYERS)
		h3_coop.starts[slot] = location_index;
}

/* whether a campaign level's first spawns are made here: a Halo 3 campaign level in co-op */
static boolean h3_coop_starts_apply(void)
{
	return h3_level_direct_loaded() && !game_engine_running() && h3_coop_wanted() && !h3_survival_asked();
}

boolean h3_coop_spawn_location(long player_index, long *location_index)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	struct scenario *scenario;

	if (!h3_coop_starts_apply() || absolute < 0 || absolute >= H3_COOP_MAXIMUM_PLAYERS * 4 || (absolute == 0 && h3_coop.starts[0] == NONE))
		return FALSE;
	scenario = global_scenario_get();
	if (!scenario || scenario->players.count <= 0)
		return FALSE;
	/* (its own, else the first player's - a step behind it, h3_coop_spawn_spread) */
	if (absolute < H3_COOP_MAXIMUM_PLAYERS && h3_coop.starts[absolute] != NONE && h3_coop.starts[absolute] < scenario->players.count)
		*location_index = h3_coop.starts[absolute];
	else
		*location_index = h3_coop.starts[0] != NONE && h3_coop.starts[0] < scenario->players.count ? h3_coop.starts[0] : 0;
	return TRUE;
}

boolean h3_coop_spawn_spread(long player_index, struct player_starting_location const *location,
	struct player_starting_location *moved)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	struct scenario *scenario;
	real_vector3d forward;
	short k, own = 0;

	if (!location || !h3_coop_starts_apply() || absolute <= 0)
		return FALSE;
	scenario = global_scenario_get();
	if (!scenario || scenario->players.count <= 0)
		return FALSE;
	/* (only a level's own starting location - not a respawn's place beside a teammate -, and only for a player
	with none of its own) */
	for (k = 0; k < scenario->players.count && location != player_get_starting_location(k); k++)
		;
	if (k >= scenario->players.count)
		return FALSE;
	if (absolute < H3_COOP_MAXIMUM_PLAYERS && h3_coop.starts[absolute] != NONE && h3_coop.starts[absolute] == k)
		return FALSE;
	/* (a row for each player before it with no location of its own) */
	for (k = 1; k <= absolute && k < H3_COOP_MAXIMUM_PLAYERS * 4; k++)
	{
		if (k >= H3_COOP_MAXIMUM_PLAYERS || h3_coop.starts[k] == NONE)
			own++;
	}
	/* (behind it, else beside it - left, right -, else behind and to a side: the first of those places in the
	level, each player past the first's own row out; nearer rows where none of a row's is) */
	{
		static real const turns[] = { 3.14159265f, 1.5707963f, -1.5707963f, 2.3561945f, -2.3561945f };
		real distance;

		for (distance = H3_COOP_EXTRA_SPACING * (real)(own > 0 ? own : 1); distance > 0.05f; distance *= 0.5f)
		{
			for (k = 0; k < (short)NUMBEROF(turns); k++)
			{
				/* (each row starting with its own side: two rows pulled in to one distance stand apart) */
				real turn = turns[(k + (own > 0 ? own - 1 : 0)) % (short)NUMBEROF(turns)];

				forward.i = (real)cos(location->facing + turn);
				forward.j = (real)sin(location->facing + turn);
				forward.k = 0.0f;
				*moved = *location;
				point_from_line3d(&location->position, &forward, distance, &moved->position);
				if (scenario_leaf_index_from_point(&moved->position) != NONE)
					return TRUE;
			}
		}
	}
	return FALSE;
}

/* ---------- what happens to each player (the log) */

/* (network co-op, every 10 s of game time) what this machine has of the
level: bipeds alive, those with no player (the AI's), vehicles, the structure
BSP - the host's and a joiner's lines compared show what reaches the joiner */
static void h3_coop_census(char const *who)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long bipeds = 0, others = 0, vehicles = 0;

	if (game_time_get() % 300 != 0)
		return;
	object_iterator_new(&iterator, _object_mask_biped | _object_mask_vehicle, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		if (object->object.type == _object_type_vehicle)
		{
			vehicles++;
			continue;
		}
		if (TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		bipeds++;
		if (((struct unit_datum *)object)->unit.player_index == NONE)
			others++;
	}
	platform_log("h3 coop: %s at game tick %ld: %ld bipeds alive (%ld not players), %ld vehicles, structure BSP %d", who, game_time_get(), bipeds,
		others, vehicles, (int)global_structure_bsp_index_get());
}

void h3_coop_client_update(void)
{
	void h3_campaign_coop_client_update(void);

	if (!h3_level_direct_loaded() || !network_coop_active())
		return;
	h3_campaign_coop_client_update();
	h3_campaign_coop_client_devices();
	h3_coop_census("a joiner");
}

void h3_coop_update(void)
{
	static long was[H3_COOP_MAXIMUM_PLAYERS] = { NONE, NONE, NONE, NONE };
	static void const *scenario_seen;
	short slot;

	if (!h3_coop_active())
		return;
	if (network_coop_active())
		h3_coop_census("the host");
	if (scenario_seen != global_scenario_get())
	{
		scenario_seen = global_scenario_get();
		for (slot = 0; slot < H3_COOP_MAXIMUM_PLAYERS; slot++)
			was[slot] = NONE;
	}
	for (slot = 0; slot < H3_COOP_MAXIMUM_PLAYERS; slot++)
	{
		long unit = h3_coop_player_unit(slot);
		real_point3d here, there;
		short other, nearest = NONE;
		real best = 1.0e9f;

		if (unit == was[slot])
			continue;
		was[slot] = unit;
		if (unit == NONE)
		{
			if (h3_coop_player_index(slot) != NONE)
				platform_log("h3 coop: player %d is dead (game tick %ld)", (int)slot, game_time_get());
			continue;
		}
		object_get_origin(unit, &here);
		for (other = 0; other < H3_COOP_MAXIMUM_PLAYERS; other++)
		{
			long u = other != slot ? h3_coop_player_unit(other) : NONE;
			real d;

			if (u == NONE)
				continue;
			object_get_origin(u, &there);
			d = (real)sqrt((here.x - there.x) * (here.x - there.x) + (here.y - there.y) * (here.y - there.y) + (here.z - there.z) * (here.z - there.z));
			if (d < best)
				best = d, nearest = other;
		}
		if (nearest != NONE)
			platform_log("h3 coop: player %d has a body at %.1f %.1f %.1f (game tick %ld), %.1f units from player %d", (int)slot, here.x, here.y, here.z,
				game_time_get(), best, (int)nearest);
		else
			platform_log("h3 coop: player %d has a body at %.1f %.1f %.1f (game tick %ld)", (int)slot, here.x, here.y, here.z, game_time_get());
	}
}
