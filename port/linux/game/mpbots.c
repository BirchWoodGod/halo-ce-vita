/*
MPBOTS.C

Computer players (bots) for multiplayer games: a local (split screen) game's
lobby takes as many as the settings ask for (mpbots.count, 0 by default;
mpbots_lobby.c adds and removes them, each the one player of a virtual
machine of the game's server), and each is in the game as a player is: it
spawns and respawns, is on a team, and is in the scores and the game's
rules, with its controls from here instead of a controller: the game tick
takes every bot's action from mpbots_update_actions
(players_update_before_game), where a player's comes from its pad. A bot
has no view: nothing is drawn for it.

What a bot does with its controls comes in parts (Chupathingy #1000): here
it stands where it spawned, facing the way it spawned, and presses nothing.

Bots are never players of the statistics: a game with bots in it, or one
they were in since its map loaded, is not recorded for Delta Stats
(game_events.c: a recording under way when one joins is let go unsent) and
no game list report is sent of it (game_engine.c). Nothing of a bot is in
the game state, and no other machine sees a local game: no message of the
network protocol changes.

The files, settings and functions are named mpbots so they stay clear of a
dedicated server's bots (players sharing its machine).
*/

#include "halo_port_features.h"

#if HALO_MPBOTS

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "objects/objects.h"
#include "networking/network_game_globals.h"

#include "mpbots.h"

#include <math.h>
#include <string.h>

/* the platform layer's */
const char *config_string(char const *name);
long config_integer(char const *name);

/* ---------- settings */

long mpbots_wanted_count(void)
{
	long count = config_integer("mpbots.count");

	return count < 0 ? 0 : count > MPBOTS_MAXIMUM ? MPBOTS_MAXIMUM : count;
}

short mpbots_teams(void)
{
	return strcmp(config_string("mpbots.teams"), "against") ? _mpbots_teams_even : _mpbots_teams_against;
}

/* ---------- machines

The machine each bot plays on (NONE: that bot is in no game): the server's
virtual machines (mpbots_lobby.c), which only this machine knows are bots. */

static long mpbots_machines[MPBOTS_MAXIMUM] =
{
	NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE,
};

/* whether bots are in this game, or were since the map loaded (sticky, so a
game a bot left is still one bots played in) */
static boolean mpbots_played;

void mpbots_set_machine(long bot_index, long machine_index)
{
	if (bot_index >= 0 && bot_index < MPBOTS_MAXIMUM)
		mpbots_machines[bot_index] = machine_index;
}

long mpbots_machine(long bot_index)
{
	return bot_index >= 0 && bot_index < MPBOTS_MAXIMUM ? mpbots_machines[bot_index] : NONE;
}

long mpbots_bot_of_machine(long machine_index)
{
	long bot_index;

	if (machine_index == NONE)
		return NONE;
	for (bot_index = 0; bot_index < MPBOTS_MAXIMUM; bot_index++)
	{
		if (mpbots_machines[bot_index] == machine_index)
			return bot_index;
	}
	return NONE;
}

int mpbots_machine_is_bot(long machine_index)
{
	return mpbots_bot_of_machine(machine_index) != NONE;
}

int mpbots_player_is_bot(long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	return player && player->local_player_index == NONE &&
		mpbots_machine_is_bot(player->network_player_data.machine_index);
}

int mpbots_game_has_bots(void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (mpbots_played)
		return TRUE;
	if (!player_data || !player_data->valid)
		return FALSE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (player->local_player_index == NONE && mpbots_machine_is_bot(player->network_player_data.machine_index))
		{
			mpbots_played = TRUE;
			break;
		}
	}
	return mpbots_played;
}

void mpbots_network_player(long bot_index, struct network_player *player)
{
	/* (the Marines of Halo's campaign; eleven characters at most) */
	static char const *const names[MPBOTS_MAXIMUM] =
	{
		"Johnson", "Jenkins", "Mendoza", "Bisenti", "Stacker", "Polaski", "Chips", "Kojo",
		"Rawley", "Riley", "Wellsley", "Hall", "Fitzgerald", "Locklear", "Mitchell",
	};
	char const *name = names[bot_index % MPBOTS_MAXIMUM];
	long index;

	csmemset(player, 0, sizeof(*player));
	for (index = 0; index < (long)NUMBEROF(player->name) - 1 && name[index]; index++)
		player->name[index] = (wchar_t)name[index];
	player->name[index] = 0;
	player->primary_color_index = NONE;
	player->icon_index = 0;
	player->machine_index = (char)mpbots_machine(bot_index);
	player->controller_index = 0;
	player->team_index = 0;
	player->player_list_index = NONE;
}

/* ---------- the map */

void mpbots_initialize_for_new_map(void)
{
	mpbots_played = FALSE;
}

void mpbots_dispose_from_old_map(void)
{
	mpbots_played = FALSE;
}

/* ---------- the tick */

void mpbots_update_actions(struct player_action *actions)
{
	struct data_iterator iterator;
	struct player_datum *player;

	/* (bots play in a local game alone: mpbots_lobby.c) */
	if (!game_engine_running() || !network_game_is_splitscreen_local())
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct player_action *action;

		if (player->local_player_index != NONE || !mpbots_machine_is_bot(player->network_player_data.machine_index) ||
			absolute_index < 0 || absolute_index >= HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
		{
			continue;
		}
		/* (a virtual machine sends nothing: the bot's controls are all of
		its action) */
		action = &actions[absolute_index];
		csmemset(action, 0, sizeof(*action));
		action->desired_weapon_index = NONE;
		action->desired_grenade_index = NONE;
		action->desired_zoom_level = NONE;
		/* (it looks the way its unit faces: the way it spawned) */
		if (player->unit_index != NONE)
		{
			struct object_datum *object = object_get(player->unit_index);

			action->desired_facing.yaw = (real)atan2(object->object.forward.j, object->object.forward.i);
		}
	}
}

#endif
