/*
SERVER_CE.C

Halo Custom Edition 1.0.10 players in the dedicated server's game
(port/linux/host/ce_transport.h, ce_messages.h), while the server plays a
map a Custom Edition client has too: a Custom Edition map, the same .map
file on both sides, so the tags' handles match without any table.

A Custom Edition client is a machine of the game of its own, with no
connection (network_server_manager.c's virtual machines): its one player,
at controller 0, is to every other machine a player of another machine
like any other, and the host runs it from its client's updates
(server_ce_take_actions, each update the host builds: the way a client
machine's player's input comes in). So a game takes as many Custom Edition
players as a Custom Edition client holds (16).

What its client is told comes from the game's own state, each tick:
  - once it has loaded the map: every player (added), and each player's
    biped and weapons as they appear (created, spawned), and taken away
    as they go (deleted);
  - every tick: each other player's position and actions, which its game
    animates and moves.

Only in the server program (HALO_SERVER), and only with ce_joins on (and
gamespy_listing, whose port takes the joins): off by default.
*/

#include "cseries.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "game/player_queues_new.h"
#include "memory/data.h"
#include "networking/network_client_manager.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "networking/network_server_manager.h"
#include "items/weapons.h"
#include "items/weapon_definitions.h"
#include "objects/objects.h"
#include "units/units.h"
#include "../../../linux/host/dedicated.h"
#include "../../../linux/host/server_admin.h"

/* (cseries_windows.c's: the game's clock, in milliseconds) */
unsigned long system_milliseconds(void);

/* the dedicated server's welcome, and whether it reaches everyone
(port/linux/game/chat.c) */
char const *chat_host_welcome(void);
int chat_host_welcome_everyone(void);

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef HALO_SERVER

#include "../../../linux/host/ce_transport.h"
#include "../../../linux/host/ce_messages.h"
#include "script_rcon.h"
#include "../../../linux/host/gamespy_listing.h"

/* (game_engine_ctf.c's and the other game types', the server's) */
void game_engine_ctf_get_state(long scores[2], long *flag_swap_timer);
void game_engine_oddball_get_state(long const **individual_scores, long const **team_scores, long const **ball_owners);
long const *game_engine_king_get_state(long *hill_id);
void game_engine_race_get_state(long const **first_flags, long const **lap_flags, long const **team_laps,
	unsigned long *lap_completed_value, long *rally_flag);
/* (network_server_manager_internal.h's) */
struct network_game *network_game_server_get_game(struct network_game_server *server);
/* (port/linux/game/network_distributed.c's: bans.txt) */
boolean network_distributed_banned(unsigned long address, char const *hardware_id);
/* (the host's rules', port/linux/game/host_rules.h: sv_lock) */
boolean host_rules_joins_locked(void);
/* (and its limit on the machines of one address: max_machines_per_address) */
boolean network_distributed_address_full(unsigned long address, unsigned long const *others, short count);
long network_distributed_address_limit(void);

enum
{
	/* the Custom Edition clients in a game, each its own machine: as many
	as the transport takes, and a Custom Edition client's game holds */
	CE_CLIENTS = CE_MAXIMUM_PEERS,
	/* the wire's object numbers (9 bits; 0 is none) */
	NETWORK_OBJECTS = 511,
	TRACKED_PLAYERS = 32,
	/* the units' weapons a tick can know the holders of */
	HELD_WEAPONS = 512,
	PAYLOAD_SIZE = 1200,
	/* a client's own biped's place, this often */
	LOCAL_UPDATE_TICKS = 15,
	/* a client's updates waiting, at most, before they are played faster */
	CAUGHT_UP_UPDATES = 2,
	/* a biped's vitality and grenades, at most this often */
	BIPED_UPDATE_TICKS = 3,
	BIPED_REFRESH_TICKS = 30,
	/* a moving or changed item's place and rounds, at most this often */
	ITEM_UPDATE_TICKS = 5,
	/* a still vehicle's place, again, this often */
	VEHICLE_REFRESH_TICKS = 90,
	/* a join waiting for a game to start, at most (a client gives
	up on an unanswered join after about 15 seconds) */
	JOIN_WAIT_MILLISECONDS = 12000,
	/* between games: the scores' keep-alive this often; a client's join
	for the next game at most this long after it was told to reconnect */
	POSTGAME_KEEP_ALIVE_MILLISECONDS = 5000,
	REJOIN_WAIT_MILLISECONDS = 45000,
	/* the welcome line, this long after a client first has the map loaded */
	WELCOME_DELAY_MILLISECONDS = 60000,
	/* the players' pings its keep-alives carry (every 3 seconds), made again
	this often */
	PING_TICKS = 30,
};

/* where a client is between games */
enum
{
	/* in the game (or loading it) */
	CE_PHASE_PLAYING = 0,
	/* the game over: its end and the scores told */
	CE_PHASE_ENDED,
	/* the next game up: told to reconnect (its client closes its connection
	and connects again a second later, its machine kept for it) */
	CE_PHASE_RECONNECTING,
	/* joined an empty server between games: its player is in the lobby (so
	the server starts a game for it), its join answered once that game plays */
	CE_PHASE_LOBBY,
};

/* where a client was told an item is */
enum
{
	ITEM_UNKNOWN = 0,
	ITEM_WORLD,
	ITEM_HELD,
};

struct ce_client
{
	boolean active;
	int peer;
	/* its machine in the game (network_game_server_port_add_virtual_machine;
	NONE: none), whose player at controller 0 is its player */
	long machine_index;
	char name[13];
	unsigned long address;
	boolean added;
	boolean loaded;
	/* what this client was told of each player (by absolute index):
	added, and the unit created for it */
	long announced[TRACKED_PLAYERS];
	long announced_team[TRACKED_PLAYERS];
	int announced_list[TRACKED_PLAYERS];
	long unit_sent[TRACKED_PLAYERS];
	/* each player's last unit it was told died: taken away once our game
	takes the body away */
	long body[TRACKED_PLAYERS];
	/* each player's biped as it was told last (biped_state), that
	update's baseline number and tick */
	int biped_sent[TRACKED_PLAYERS];
	int biped_baseline[TRACKED_PLAYERS];
	long biped_tick[TRACKED_PLAYERS];
	/* the items (weapons, equipment) it was told of, by wire number: the
	object, where it is (ITEM_*), on whom, its baseline number, where it
	was and its rounds as told last, and when */
	long item[NETWORK_OBJECTS + 1];
	char item_state[NETWORK_OBJECTS + 1];
	long item_holder[NETWORK_OBJECTS + 1];
	unsigned char item_baseline[NETWORK_OBJECTS + 1];
	float item_position[NETWORK_OBJECTS + 1][3];
	int item_rounds[NETWORK_OBJECTS + 1];
	/* (and its team as told: a client takes an object's team only as it is
	created) */
	short item_owner[NETWORK_OBJECTS + 1];
	long item_tick[NETWORK_OBJECTS + 1];
	/* each player's vehicle and seat as it was told (NONE: on foot) */
	long vehicle_sent[TRACKED_PLAYERS];
	/* when each other player's place is told, and its sequence number
	(ce_place_due, ce_messages.h) */
	struct ce_place_state place[TRACKED_PLAYERS];
	short seat_sent[TRACKED_PLAYERS];
	/* in a free for all, the team each player has on its wire (ffa_teams):
	given once, kept while the player stays in its roster, so a player's
	team never moves under its biped; by absolute index, with the player
	it was given to */
	signed char ffa_team[TRACKED_PLAYERS];
	long ffa_player[TRACKED_PLAYERS];
	int update_id;
	int local_sequence;
	/* where its biped was as the update being played began (Custom
	Edition's own server tells a client that, every half second: its game
	puts its biped there and plays its updates since again) */
	float start_position[3];
	int start_update_id;
	boolean have_start;
	/* or, in a vehicle's seat, the vehicle and its motion then */
	long start_vehicle;
	struct ce_vehicle_motion start_motion;
	/* the scores and numbers it was told last (by absolute index) */
	int scores_sent[CE_GAME_PLAYERS];
	int team_scores_sent[CE_GAME_PLAYERS];
	/* (by the player's absolute index: a roster takes players in the
	game's order, so its 16 can be any of the first TRACKED_PLAYERS) */
	struct ce_player_statistics statistics_sent[TRACKED_PLAYERS];
	boolean statistics_known[TRACKED_PLAYERS];
	boolean scores_known;
	/* Capture the Flag's scores and flag swap timer as told last */
	long ctf_scores_sent[2];
	long ctf_swap_sent;
	long ctf_team_sent;
	boolean ctf_known;
	/* the other game types' state as told last (game_type_state) */
	unsigned int game_type_sent[CE_GAME_TYPE_VALUES];
	int game_type_count;
	/* the roster it was told last (game settings), to tell it again as it
	changes */
	struct ce_network_player roster[CE_GAME_PLAYERS];
	/* each of those slots' player (its datum handle; NONE: none) */
	long roster_players[CE_GAME_PLAYERS];
	int roster_count;
	boolean roster_known;
	/* what the roster was built from as it was told last (roster_signature)
	and the client's own player then */
	unsigned long roster_signature;
	long roster_own_player;
	boolean welcomed;
	/* when it first had the map loaded (system_milliseconds; 0: not yet):
	the welcome line comes a while after */
	unsigned long joined_time;
	/* the update being played (its ticks left), as the client's own game
	plays it: each update holds for its tick count, in order (but a client
	that got ahead is caught up: its game keeps only its last few updates
	to replay from our corrections) */
	struct ce_client_update current;
	boolean have_current;
	/* the weapon and zoom its client chose last, as given to its player
	(a choice is given once, as it changes: between choices the game's
	own, such as readying a weapon picked up, stand), and the unit they
	were for (a new unit: none given yet) */
	int chosen_weapon;
	int chosen_zoom;
	/* the weapon, grenade and zoom its player's actions hold, kept as the
	game keeps a local player's (player_control.c): the game's own choices
	(a weapon picked up, readied, run out of) and the client's, given as
	they change; and the unit they are of */
	short weapon_choice;
	short grenade_choice;
	short zoom_choice;
	long choice_unit;
	/* a zoom chosen while a weapon was still being readied: given once the
	weapon is in hand (its levels are the new weapon's); NONE: none */
	int pending_zoom;
	long chosen_unit;
	/* when its actions last changed (system_milliseconds; 0: not yet), for
	the AFK limit (server_conduct.c) */
	unsigned long input_time;
	int ticks_left;
	/* between games (CE_PHASE_*), since when, the game's end as told (its
	postgame mode), and the scores' keep-alive last sent */
	int phase;
	unsigned long phase_time;
	int postgame_sent;
	unsigned long keep_alive_time;
	/* when its keep-alives' pings were last made (game ticks) */
	long pings_tick;
};

static struct
{
	boolean configured;
	boolean enabled;
	/* the line each Custom Edition player gets in their chat once in the
	game (ce_welcome; empty: none) */
	char welcome[CE_CHAT_SIZE + 1];
	boolean welcome_set;
	/* ce_welcome was set (the environment's or the file's, even empty), not
	the built-in line: with welcome_everyone it is said in place of the
	welcome */
	boolean welcome_chosen;
	struct ce_client clients[CE_CLIENTS];
	/* each wire number's object, and (an item's) its definition and where
	it was last tick */
	long objects[NETWORK_OBJECTS + 1];
	long object_definitions[NETWORK_OBJECTS + 1];
	float object_positions[NETWORK_OBJECTS + 1][3];
	/* the game tick each wire number was given */
	long object_ticks[NETWORK_OBJECTS + 1];
	/* joins waiting for a game to start */
	struct ce_event waiting[CE_GAME_PLAYERS];
	unsigned long waiting_time[CE_GAME_PLAYERS];
	int waiting_count;
	/* no game played since the last one: the objects' wire numbers start
	over with the next */
	boolean between_games;
	/* the game settings' random number, one a game */
	unsigned int random_seed;
	/* the server is showing a HUD message (server_ce_showing_message) */
	boolean showing_message;
	/* what every client's roster is built from, this tick (roster_signature) */
	unsigned long roster_signature;
} ce;

/* ---------- objects' wire numbers */

static int network_object(
	long object_index,
	boolean allocate)
{
	int number;

	if (object_index == NONE)
		return 0;
	for (number = 1; number <= NETWORK_OBJECTS; number++)
	{
		if (ce.objects[number] == object_index)
			return number;
	}
	if (!allocate)
		return 0;
	for (number = 1; number <= NETWORK_OBJECTS; number++)
	{
		if (ce.objects[number] == NONE || !object_try_and_get(ce.objects[number]))
		{
			ce.objects[number] = object_index;
			ce.object_definitions[number] = NONE;
			ce.object_ticks[number] = game_time_get();
			return number;
		}
	}
	return 0;
}

/* an item that comes back on its spawn (the game makes a new one there
each time the spawn's period comes round and lets the old one go, if no one
took it, in the same tick): the new one takes the old one's wire number, so
a Custom Edition client's item stays where it is, as on Custom Edition's
own servers (which tell a client of an item only when one comes back after
it was taken). Each wire number's item's definition and place are kept
from the tick before, to know its replacement by */
static void held_weapons_update(void);
static long weapon_holder(long weapon_index);

static void items_kept(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	int number, index;

	held_weapons_update();
	for (number = 1; number <= NETWORK_OBJECTS; number++)
	{
		struct object_datum *old;

		if (ce.objects[number] == NONE)
			continue;
		if ((old = object_try_and_get(ce.objects[number])) != NULL)
		{
			if (TEST_FLAG(_object_mask_weapon | _object_mask_equipment, old->object.type))
			{
				ce.object_definitions[number] = old->definition_index;
				ce.object_positions[number][0] = old->object.position.x;
				ce.object_positions[number][1] = old->object.position.y;
				ce.object_positions[number][2] = old->object.position.z;
			}
			else
				ce.object_definitions[number] = NONE;
			continue;
		}
		/* (gone: its replacement, the same item on the same spot, made
		this tick and not on any wire yet, in no one's hands) */
		if (ce.object_definitions[number] == NONE)
			continue;
		object_iterator_new(&iterator, _object_mask_weapon | _object_mask_equipment, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			float dx = object->object.position.x - ce.object_positions[number][0];
			float dy = object->object.position.y - ce.object_positions[number][1];
			float dz = object->object.position.z - ce.object_positions[number][2];

			if (object->definition_index != ce.object_definitions[number] ||
				object->object.parent_object_index != NONE || dx * dx + dy * dy + dz * dz > 0.01f * 0.01f ||
				network_object(iterator.index, FALSE))
			{
				continue;
			}
			/* (a weapon a unit holds but isn't using is detached: not one) */
			if (TEST_FLAG(_object_mask_weapon, object->object.type) && weapon_holder(iterator.index) != NONE)
				continue;
			for (index = 0; index < CE_CLIENTS; index++)
			{
				struct ce_client *client = &ce.clients[index];

				if (client->active && client->item[number] == ce.objects[number] &&
					client->item_state[number] == ITEM_WORLD)
				{
					client->item[number] = iterator.index;
				}
			}
			ce.objects[number] = iterator.index;
			break;
		}
		ce.object_definitions[number] = NONE;
	}
}

/* whether an item not on any wire yet lies where a told item of its kind
does, in no one's hands: a new one made on its spawn, the old one not let
go yet (the next tick, usually). It waits: once the old one goes it takes
its wire number (items_kept); while the old one stays it is not told (a
client sees the one item there), and once the old one is taken it is told
as an item come back */
static boolean item_waits(
	long object_index)
{
	struct object_datum *object = object_get(object_index);
	int number;

	if (object->object.parent_object_index != NONE ||
		(TEST_FLAG(_object_mask_weapon, object->object.type) && weapon_holder(object_index) != NONE))
	{
		return FALSE;
	}
	for (number = 1; number <= NETWORK_OBJECTS; number++)
	{
		struct object_datum *old;
		float dx, dy, dz;

		/* (one given its number this tick is another item made with it,
		two placed on one spot: both told, as Custom Edition's servers do) */
		if (ce.objects[number] == NONE || ce.objects[number] == object_index ||
			ce.object_ticks[number] == game_time_get() ||
			(old = object_try_and_get(ce.objects[number])) == NULL || old->definition_index != object->definition_index ||
			old->object.parent_object_index != NONE ||
			(TEST_FLAG(_object_mask_weapon, old->object.type) && weapon_holder(ce.objects[number]) != NONE))
		{
			continue;
		}
		dx = old->object.position.x - object->object.position.x;
		dy = old->object.position.y - object->object.position.y;
		dz = old->object.position.z - object->object.position.z;
		/* (made exactly where the old one is: items on spots near each other
		are other items) */
		if (dx * dx + dy * dy + dz * dz <= 0.01f * 0.01f)
			return TRUE;
	}
	return FALSE;
}

/* a player's number on a client's wire (5 bits; 0: none): its slot in the
roster that client was told, plus one, so a client's 16 players are
always numbered within its own player table (a game of more players
than 16 tells each client 16 of them). A player not in its roster: 0 */
static int network_player_number(
	struct ce_client const *client,
	long player_index)
{
	int slot;

	if (player_index == NONE)
		return 0;
	for (slot = 0; slot < client->roster_count; slot++)
	{
		if (client->roster_players[slot] == player_index)
			return slot + 1;
	}
	return 0;
}

/* whether a Custom Edition client is shown a team game: a game type it is
shown as it is (engine_told), with teams; any other (Bomb, shown as
Slayer) is a free for all to it. The roster and every player's and
biped's team follow this one test */
static boolean engine_told(long engine);

static boolean ce_team_game(
	void)
{
	struct game_variant const *variant = game_engine ? game_engine_get_variant() : NULL;

	return variant && engine_told(variant->game_engine_index) && variant->universal_variant.teams;
}

/* a free for all's teams on a client's wire: each player of its roster
keeps the team it was given while it stays in that roster; a player new
to it takes the lowest team no other there holds. So no two of a client's
16 share one, and no player's team changes under its biped as players
before it leave */
static void ffa_teams(
	struct ce_client *client,
	long const *players,
	int count)
{
	unsigned int used = 0;
	int slot, pass;

	/* (first the players keeping theirs, then the new ones) */
	for (pass = 0; pass < 2; pass++)
	{
		for (slot = 0; slot < count; slot++)
		{
			long player_index = players[slot];
			long absolute;
			int team;

			if (player_index == NONE || (absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)) >= TRACKED_PLAYERS)
				continue;
			team = client->ffa_player[absolute] == player_index ? client->ffa_team[absolute] : -1;
			if (pass == 0)
			{
				if (team >= 0 && team < CE_GAME_PLAYERS && !(used & (1u << team)))
					used |= 1u << team;
				else
					client->ffa_player[absolute] = NONE;
				continue;
			}
			if (client->ffa_player[absolute] == player_index)
				continue;
			for (team = 0; team < CE_GAME_PLAYERS && (used & (1u << team)); team++)
				;
			used |= 1u << team;
			client->ffa_team[absolute] = (signed char)team;
			client->ffa_player[absolute] = player_index;
		}
	}
}

/* a player's team on a client's wire: a team game's team; in a free for
all (each player its own team) the team ffa_teams gave it on that client */
static int client_team(
	struct ce_client const *client,
	long player_index)
{
	long team = player_index == NONE ? NONE : player_get(player_index)->team_index;

	if (!ce_team_game() && player_index != NONE)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

		if (absolute < TRACKED_PLAYERS && client->ffa_player[absolute] == player_index)
			return client->ffa_team[absolute];
		return 0;
	}
	if (team == NONE || team < 0)
		return 0;
	return (int)(team % CE_GAME_PLAYERS);
}

/* ---------- the roster */

static void put_text(
	char *out,
	int size,
	wchar_t const *name)
{
	int index;

	for (index = 0; index < size - 1 && name[index]; index++)
		out[index] = name[index] >= 0x20 && name[index] < 0x7f ? (char)name[index] : '?';
	out[index] = 0;
}

/* whether a game type is shown to Custom Edition clients as it is (its
state told them as it changes): the others stay Slayer to them */
static boolean engine_told(
	long engine)
{
	return engine == game_engine_slayer || engine == game_engine_ctf || engine == game_engine_oddball ||
		engine == game_engine_king || engine == game_engine_race;
}

/* the game's own variant, over Custom Edition's Slayer: the game type and
its own settings (Halo PC's engine variant starts as the Xbox's does: its
first bytes are ours), teams, the radar and player options, respawns,
health, the score and limits. The universal fields are Halo PC's game variant's, in its order:
teams; flags (other players on the radar, friend indicators, infinite
grenades, no shields, invisible, generic equipment, friends only on the
radar); objective indicator; odd man out; respawn growth, respawn time and
suicide penalty (ticks); lives; health; score; weapons; each team's
vehicles; vehicle respawn; friendly fire; its penalty (ticks); team
balance; time limit (ticks) */
static void settings_from(
	struct ce_game_settings *settings,
	struct game_variant const *variant,
	struct game_variant_options const *options)
{
	struct universal_variant const *universal;
	unsigned int flags;
	char name[sizeof(settings->variant_name)];

	if (!variant || !engine_told(variant->game_engine_index))
		return;
	universal = &variant->universal_variant;
	settings->engine = (int)variant->game_engine_index;
	csmemset(settings->engine_variant, 0, sizeof(settings->engine_variant));
	csmemcpy(settings->engine_variant, &variant->game_engine_variant,
		MIN(sizeof(variant->game_engine_variant), sizeof(settings->engine_variant)));
	/* (bit 8, unknown, as Custom Edition's own server sends it) */
	flags = settings->universal[4] & ~0x7fu;
	if (TEST_FLAG(universal->flags, _game_variant_draw_object_in_motion_sensor_bit) &&
		(!options || options->radar_players != _radar_players_none))
	{
		flags |= 1u << 0;
		if (options && options->radar_players == _radar_players_friends)
			flags |= 1u << 6;
	}
	if (TEST_FLAG(universal->flags, _game_variant_allow_friendly_navpoints_bit))
		flags |= 1u << 1;
	if (TEST_FLAG(universal->flags, _game_variant_infinite_grenades_bit))
		flags |= 1u << 2;
	if (TEST_FLAG(universal->flags, _game_variant_no_shields_bit))
		flags |= 1u << 3;
	if (TEST_FLAG(universal->flags, _game_variant_always_invisible_bit))
		flags |= 1u << 4;
	if (TEST_FLAG(universal->flags, _game_variant_generic_starting_equipment_bit))
		flags |= 1u << 5;
	settings->universal[0] = universal->teams ? 1 : 0;
	settings->universal[4] = flags;
	/* (Headhunter's nav points in view only, 3, are none to Custom Edition) */
	settings->universal[5] = universal->goal_radar == 3 ? 2u : (unsigned int)universal->goal_radar;
	settings->universal[6] = universal->odd_man_out ? 1 : 0;
	settings->universal[10] = (unsigned int)universal->respawn_time_growth;
	settings->universal[11] = (unsigned int)universal->respawn_time;
	settings->universal[12] = (unsigned int)universal->suicide_penalty;
	settings->universal[13] = (unsigned int)universal->lives;
	csmemcpy(&settings->universal[14], &universal->health, sizeof(settings->universal[14]));
	settings->universal[15] = (unsigned int)universal->score_to_win;
	settings->universal[16] = ce_weapon_set_to_ce(universal->weapon_set);
	if (options)
	{
		if (universal->teams)
		{
			settings->universal[21] = (unsigned int)(options->friendly_fire_penalty * TICKS_PER_SECOND);
			settings->universal[22] = options->auto_team_balance ? 1 : 0;
		}
		if (options->time_limit > 0)
			settings->universal[23] = (unsigned int)(options->time_limit * 60 * TICKS_PER_SECOND);
	}
	put_text(name, sizeof(name), variant->human_readable_game_description);
	if (name[0])
		snprintf(settings->variant_name, sizeof(settings->variant_name), "%s", name);
	else if (variant->game_engine_index == game_engine_ctf)
		snprintf(settings->variant_name, sizeof(settings->variant_name), "%s", "CTF");
	else if (variant->game_engine_index == game_engine_oddball)
		snprintf(settings->variant_name, sizeof(settings->variant_name), "%s", "Oddball");
	else if (variant->game_engine_index == game_engine_king)
		snprintf(settings->variant_name, sizeof(settings->variant_name), "%s", "King");
	else if (variant->game_engine_index == game_engine_race)
		snprintf(settings->variant_name, sizeof(settings->variant_name), "%s", "Race");
	else if (universal->teams)
		snprintf(settings->variant_name, sizeof(settings->variant_name), "%s", "Team Slayer");
}

static void settings_from_variant(
	struct ce_game_settings *settings)
{
	settings_from(settings, game_engine_get_variant(), game_variant_options_get());
}

/* a team as a Custom Edition client takes it (its team tables hold 16): in a
team game the game's own; in a free-for-all each player's own (its slot),
which past 16 players wraps (a client holds at most 16 players anyway) */
static int wire_team(
	long team)
{
	if (team == NONE || team < 0)
		return 0;
	return (int)(team % CE_GAME_PLAYERS);
}

/* a player's team as the game has it (the network game's own record can
lag behind its auto balance and moves), by machine and controller */
static long network_player_team(
	struct network_player const *player)
{
	struct data_iterator iterator;
	struct player_datum *datum;

	if (player_data)
	{
		data_iterator_new(&iterator, player_data);
		while ((datum = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (datum->network_player_data.machine_index == player->machine_index &&
				datum->network_player_data.controller_index == player->controller_index)
			{
				return datum->team_index;
			}
		}
	}
	return player->team_index;
}

/* a network game's player's datum (its handle), by machine and
controller: NONE while the game has none for it */
static long network_player_datum(
	struct network_player const *player)
{
	struct data_iterator iterator;
	struct player_datum *datum;

	if (player_data)
	{
		data_iterator_new(&iterator, player_data);
		while ((datum = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			if (datum->network_player_data.machine_index == player->machine_index &&
				datum->network_player_data.controller_index == player->controller_index)
			{
				return iterator.datum_index;
			}
		}
	}
	return NONE;
}

/* a client's player (its datum handle): its machine's, at controller 0;
NONE while the game has none for it */
static long client_player(
	struct ce_client const *client)
{
	struct data_iterator iterator;
	struct player_datum *datum;

	/* (and only while that machine is still its virtual machine: a machine
	of that index the game has since given another client is not its) */
	if (!client->active || client->machine_index == NONE || !player_data ||
		!network_game_server_port_machine_is_virtual(client->machine_index))
	{
		return NONE;
	}
	data_iterator_new(&iterator, player_data);
	while ((datum = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (datum->network_player_data.machine_index == client->machine_index &&
			datum->network_player_data.controller_index == 0)
		{
			return iterator.datum_index;
		}
	}
	return NONE;
}

/* (slot_players, if any: each slot's player, NONE for none) */
static void game_settings_for(
	int peer,
	char const *name,
	long own_player,
	struct ce_game_settings *settings,
	long *slot_players)
{
	struct dedicated_status status;
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	struct network_player const *own = own_player == NONE ? NULL : &player_get(own_player)->network_player_data;
	boolean own_listed = FALSE;
	int machine = 15;
	int others = 0;
	long index;

	dedicated_server_get_status(&status);
	if (slot_players)
	{
		for (index = 0; index < CE_GAME_PLAYERS; index++)
			slot_players[index] = NONE;
	}
	ce_game_settings_slayer(settings);
	settings_from_variant(settings);
	snprintf(settings->name, sizeof(settings->name), "%s", status.name);
	gamespy_map_name(status.map, settings->map, sizeof(settings->map));
	settings->maximum_players = CE_GAME_PLAYERS;
	/* (the same for every client, all game: Custom Edition's own server
	sends one number again as its roster changes) */
	settings->random_seed = ce.random_seed;
	/* (the game's players in the game's order, each its own machine number,
	the client's own player the number its challenge told it; a player not
	in the game yet, last) */
	if (game)
	{
		for (index = 0; index < game->player_count; index++)
		{
			struct network_player *player = &game->players[index];
			struct ce_network_player *slot = &settings->players[settings->player_count];
			long team;
			boolean is_own;

			if (!network_player_is_valid(player))
				continue;
			is_own = own && player->machine_index == own->machine_index && player->controller_index == own->controller_index;
			/* (the client's own player always; the others, at most 15) */
			if (!is_own && others >= CE_GAME_PLAYERS - 1)
				continue;
			/* (and only players the client's updates can carry: a player
			past the first TRACKED_PLAYERS is never added to it) */
			if (!is_own)
			{
				long datum = network_player_datum(player);

				if (datum != NONE && DATUM_INDEX_TO_ABSOLUTE_INDEX(datum) >= TRACKED_PLAYERS)
					continue;
			}
			if (!is_own)
				others++;
			if (is_own)
			{
				own_listed = TRUE;
				slot->machine = peer;
			}
			else
			{
				if (machine == peer)
					machine--;
				slot->machine = machine--;
			}
			put_text(slot->name, sizeof(slot->name), player->name);
			slot->color = player->primary_color_index;
			slot->controller = 0;
			team = network_player_team(player);
			/* (a free for all: its slot until the client's own teams are
			given, ffa_teams_told) */
			slot->team = ce_team_game() ? wire_team(team) : settings->player_count;
			slot->list_index = settings->player_count;
			if (slot_players)
				slot_players[settings->player_count] = network_player_datum(player);
			settings->player_count++;
		}
	}
	if (!own_listed && settings->player_count < CE_GAME_PLAYERS)
	{
		struct ce_network_player *slot = &settings->players[settings->player_count];

		snprintf(slot->name, sizeof(slot->name), "%s", name[0] ? name : "Player");
		slot->color = own ? own->primary_color_index : 0;
		slot->machine = peer;
		slot->controller = 0;
		slot->team = !ce_team_game() ? settings->player_count :
			own && own_player != NONE ? wire_team(player_get(own_player)->team_index) : 0;
		slot->list_index = settings->player_count;
		if (slot_players)
			slot_players[settings->player_count] = own_player;
		settings->player_count++;
	}
}

/* what the rosters are built from, as one number: the network game's
players (who, where, their names and colors) and each player's team as
the game has it. Taken once a tick; a client's roster is built again only
as it changes */
static unsigned long roster_signature(
	void)
{
	struct network_game_server *server = global_network_game_server_get();
	struct network_game *game = server ? network_game_server_get_game(server) : NULL;
	unsigned long hash = 2166136261u;
	long index;

#define ROSTER_MIX(value) (hash = (hash ^ (unsigned long)(value)) * 16777619u)
	if (game)
	{
		ROSTER_MIX(game->player_count);
		for (index = 0; index < game->player_count; index++)
		{
			struct network_player const *player = &game->players[index];
			int character;

			ROSTER_MIX(network_player_is_valid(player));
			ROSTER_MIX(player->machine_index);
			ROSTER_MIX(player->controller_index);
			ROSTER_MIX(player->primary_color_index);
			ROSTER_MIX(player->team_index);
			for (character = 0; character < 12 && player->name[character]; character++)
				ROSTER_MIX(player->name[character]);
		}
	}
	if (player_data)
	{
		struct data_iterator iterator;
		struct player_datum *datum;

		data_iterator_new(&iterator, player_data);
		while ((datum = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			ROSTER_MIX(iterator.datum_index);
			ROSTER_MIX(datum->network_player_data.machine_index);
			ROSTER_MIX(datum->network_player_data.controller_index);
			ROSTER_MIX(datum->team_index);
		}
	}
#undef ROSTER_MIX
	return hash;
}

/* (the roster a client was told, as one record: told again as it changes) */
static void roster_told(
	struct ce_client *client,
	struct ce_game_settings const *settings,
	long const *slot_players)
{
	csmemcpy(client->roster, settings->players, sizeof(client->roster));
	/* (a player numbered differently now: its numbers told again under
	its new number) */
	if (csmemcmp(client->roster_players, slot_players, sizeof(client->roster_players)))
	{
		csmemset(client->statistics_known, 0, sizeof(client->statistics_known));
		client->scores_known = FALSE;
	}
	csmemcpy(client->roster_players, slot_players, sizeof(client->roster_players));
	client->roster_count = settings->player_count;
	client->roster_known = TRUE;
}

/* a free for all's roster with the client's own teams (ffa_teams) */
static void ffa_teams_told(
	struct ce_client *client,
	struct ce_game_settings *settings,
	long const *slot_players)
{
	int slot;

	if (ce_team_game())
		return;
	ffa_teams(client, slot_players, settings->player_count);
	for (slot = 0; slot < settings->player_count; slot++)
	{
		long player_index = slot_players[slot];

		if (player_index != NONE && DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) < TRACKED_PLAYERS &&
			client->ffa_player[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)] == player_index)
		{
			settings->players[slot].team = client->ffa_team[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)];
		}
	}
}

/* the roster again, as players come, go or change teams: Custom Edition's
own server sends its clients the whole game settings again, so their
scoreboards, names and friends follow */
static void send_roster(
	struct ce_client *client)
{
	struct ce_game_settings settings;
	struct ce_payload payload;
	unsigned char out[PAYLOAD_SIZE];
	long slot_players[CE_GAME_PLAYERS];
	long own_player = client_player(client);

	/* (nothing it is built from changed: the same roster) */
	if (client->roster_known && client->roster_signature == ce.roster_signature && client->roster_own_player == own_player)
		return;
	game_settings_for(client->peer, client->name, own_player, &settings, slot_players);
	ffa_teams_told(client, &settings, slot_players);
	if (!client->roster_known || client->roster_count != settings.player_count ||
		csmemcmp(client->roster, settings.players, sizeof(client->roster)) ||
		csmemcmp(client->roster_players, slot_players, sizeof(client->roster_players)))
	{
		ce_payload_begin(&payload, out, sizeof(out));
		ce_payload_put_game_settings(&payload, &settings);
		if (!ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE))
			return;
		roster_told(client, &settings, slot_players);
	}
	client->roster_signature = ce.roster_signature;
	client->roster_own_player = own_player;
}

/* ---------- joins */

static struct ce_client *client_for_peer(
	int peer)
{
	short index;

	for (index = 0; index < CE_CLIENTS; index++)
	{
		if (ce.clients[index].active && ce.clients[index].peer == peer)
			return &ce.clients[index];
	}
	return NULL;
}

static void leave(int peer);
static void leave_client(struct ce_client *client);

/* whether a Custom Edition client has the map (a Custom Edition map, the
same .map file on both sides) */
static boolean map_playable(
	char const *map)
{
	char const *base = map;
	char const *cursor;
	char const *at;

	for (cursor = map; *cursor; cursor++)
	{
		if (*cursor == '\\' || *cursor == '/')
			base = cursor + 1;
	}
	at = strchr(base, '@');
	return at && !strcmp(at + 1, "ce");
}

/* what a client was told of the game, forgotten (it joins the next game
afresh): it keeps its connection, name, address and machine */
static void client_reset(
	struct ce_client *client)
{
	struct ce_client kept = *client;
	long index;

	csmemset(client, 0, sizeof(*client));
	client->active = TRUE;
	client->peer = kept.peer;
	client->machine_index = kept.machine_index;
	client->address = kept.address;
	client->welcomed = kept.welcomed;
	client->joined_time = kept.joined_time;
	client->input_time = kept.input_time;
	client->start_vehicle = NONE;
	client->chosen_unit = NONE;
	client->pending_zoom = NONE;
	client->weapon_choice = NONE;
	client->grenade_choice = NONE;
	client->zoom_choice = NONE;
	client->choice_unit = NONE;
	csmemcpy(client->name, kept.name, sizeof(client->name));
	for (index = 0; index < TRACKED_PLAYERS; index++)
	{
		client->announced[index] = NONE;
		client->ffa_player[index] = NONE;
		client->unit_sent[index] = NONE;
		client->body[index] = NONE;
		client->vehicle_sent[index] = NONE;
		ce_place_reset(&client->place[index]);
	}
	for (index = 0; index <= NETWORK_OBJECTS; index++)
		client->item[index] = NONE;
}

/* the player's name as the game takes it */
static void wide_player_name(
	char const *name,
	wchar_t wide_name[13])
{
	int character;

	for (character = 0; character < 12 && name[character]; character++)
		wide_name[character] = (wchar_t)(unsigned char)name[character];
	wide_name[character] = 0;
	if (!character)
	{
		static char const fallback[] = "Player";

		for (character = 0; fallback[character]; character++)
			wide_name[character] = (wchar_t)fallback[character];
		wide_name[character] = 0;
	}
}

/* the game settings and begin game for a join taken: FALSE when the join
was gone before it was taken */
static boolean accept_join(
	int peer,
	char const *name,
	long own_player)
{
	static const unsigned char begin_game[] = { 1, 0, 0, 0, 0, CE_MESSAGE_BEGIN_GAME };
	struct ce_game_settings settings;
	long slot_players[CE_GAME_PLAYERS];
	struct ce_payload payload;
	unsigned char out[PAYLOAD_SIZE];

	struct ce_client *client = client_for_peer(peer);

	game_settings_for(peer, name, own_player, &settings, slot_players);
	if (client)
		ffa_teams_told(client, &settings, slot_players);
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_game_settings(&payload, &settings);
	ce_payload_put_message(&payload, begin_game, sizeof(begin_game));
	if (ce_transport_accept(peer, out, ce_payload_end(&payload)) == 0)
		return FALSE;
	if (client)
		roster_told(client, &settings, slot_players);
	return TRUE;
}

/* the client's machine in the game, and its player on it (in game, queued:
the game adds it within a tick or two). FALSE: the game took neither */
static boolean seat_client(
	struct ce_client *client)
{
	wchar_t wide_name[13];

	wide_player_name(client->name, wide_name);
	if (client->machine_index == NONE || !network_game_server_port_machine_is_virtual(client->machine_index))
	{
		client->machine_index = network_game_server_port_add_virtual_machine(wide_name, client->address);
		if (client->machine_index == NONE)
			return FALSE;
	}
	if (client_player(client) != NONE)
		return TRUE;
	if (network_game_server_port_add_virtual_player(client->machine_index, wide_name, 0))
		return TRUE;
	network_game_server_port_remove_virtual_machine(client->machine_index);
	client->machine_index = NONE;
	return FALSE;
}

/* a client back for the next game, on its connection: its machine kept
(its player too, unless the game let it go) */
static boolean rejoin(
	struct ce_client *client)
{
	if (client_player(client) == NONE)
	{
		if (!seat_client(client))
		{
			ce_transport_refuse(client->peer, CE_REJECT_UNKNOWN);
			error(_error_silent, "ce: Custom Edition player \"%s\" could not join the next game", client->name);
			leave(client->peer);
			return TRUE;
		}
	}
	client_reset(client);
	error(_error_silent, "ce: Custom Edition player \"%s\" joins the next game", client->name);
	if (!accept_join(client->peer, client->name, client_player(client)))
	{
		leave(client->peer);
		error(_error_silent, "ce: a Custom Edition player's join was gone before the game took it");
	}
	return TRUE;
}

/* whether a Custom Edition client joining from this address (host byte
order) goes past max_machines_per_address: the other machines in the game
and the other Custom Edition clients counted by theirs */
static boolean address_full(
	unsigned long address)
{
	unsigned long others[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	boolean counted[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	struct data_iterator iterator;
	struct player_datum *player;
	short count = 0;
	short index;

	if (network_distributed_address_limit() <= 0 || !player_data)
		return FALSE;
	csmemset(counted, 0, sizeof(counted));
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL && count < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
	{
		long machine_index = player->network_player_data.machine_index;
		unsigned long other;

		if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES || counted[machine_index])
			continue;
		counted[machine_index] = TRUE;
		other = network_game_server_machine_address(machine_index);
		if (other)
			others[count++] = other;
	}
	/* (and the Custom Edition clients whose machines have no player in the
	game yet: one just in, or between games) */
	for (index = 0; index < CE_CLIENTS && count < HALO_PORT_MAXIMUM_NETWORK_MACHINES; index++)
	{
		long machine_index = ce.clients[index].machine_index;

		if (ce.clients[index].active && (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
			!counted[machine_index]))
		{
			others[count++] = ce.clients[index].address;
		}
	}
	return network_distributed_address_full(address, others, count);
}

static boolean join(
	struct ce_event const *event)
{
	struct dedicated_status status;
	struct ce_client *client;
	short index;

	/* (a join that went while it waited: nothing to answer) */
	if (!ce_transport_awaiting(event->peer))
		return TRUE;
	dedicated_server_get_status(&status);
	/* (a join that has its machine: answered once its player is in the
	game, in the lobby once the game plays) */
	if ((client = client_for_peer(event->peer)) != NULL && client->phase == CE_PHASE_LOBBY)
	{
		/* (a client gives up on a join in about 15 seconds: the short
		countdown, not the lobby's) */
		if (status.state == _dedicated_state_lobby)
			dedicated_server_start_soon();
		if (status.state != _dedicated_state_in_game)
			return FALSE;
		if (client_player(client) == NONE)
			return FALSE;
		client->phase = CE_PHASE_PLAYING;
		client_reset(client);
		if (!accept_join(event->peer, event->name, client_player(client)))
		{
			leave(event->peer);
			error(_error_silent, "ce: a Custom Edition player's join was gone before the game took it");
			return TRUE;
		}
		error(_error_silent, "ce: Custom Edition player \"%s\" is in the game", event->name);
		return TRUE;
	}
	/* (a client back for the next game, on its new connection: its machine
	kept for it) */
	for (index = 0; index < CE_CLIENTS; index++)
	{
		client = &ce.clients[index];
		if (client->active && client->phase == CE_PHASE_RECONNECTING && client->address == event->address &&
			!strcmp(client->name, event->name) && client_for_peer(event->peer) == NULL)
		{
			if (status.state != _dedicated_state_in_game)
				return FALSE;
			client->peer = event->peer;
			return rejoin(client);
		}
	}
	/* (none new while joins are locked, sv_lock: as a Chupathingy machine
	is kept out; a client back for the next game, above, was in already) */
	if (host_rules_joins_locked())
	{
		ce_transport_refuse(event->peer, CE_REJECT_FULL);
		error(_error_silent, "ce: a Custom Edition player was turned away: joins are locked (sv_lock)");
		return TRUE;
	}
	if (network_distributed_banned(event->address, NULL))
	{
		ce_transport_refuse(event->peer, CE_REJECT_BANNED);
		error(_error_silent, "ce: a Custom Edition player was turned away: banned");
		return TRUE;
	}
	/* (and held to the limit on the machines of one address, as a
	Chupathingy machine is: each Custom Edition client counts as one) */
	if (address_full(event->address))
	{
		ce_transport_refuse(event->peer, CE_REJECT_FULL);
		error(_error_silent, "ce: a Custom Edition player was turned away: too many players from their address");
		return TRUE;
	}
	/* (between games: "the game is ending, hold up" at once, as Custom
	Edition's own server answers a join while its game's end shows; in an
	empty server's lobby its player is added there, so a game starts for it) */
	if (status.state != _dedicated_state_in_game && status.state != _dedicated_state_lobby)
	{
		ce_transport_hold_up(event->peer);
		error(_error_silent, "ce: a Custom Edition player's join between games: told to hold up");
		return TRUE;
	}
	/* (a map its client doesn't have: Custom Edition players play Custom
	Edition maps only) */
	if (!map_playable(status.map))
	{
		ce_transport_refuse(event->peer, CE_REJECT_UNKNOWN);
		error(_error_silent, "ce: a Custom Edition player was turned away: the map is not a Custom Edition map");
		return TRUE;
	}
	/* (a game of 16 players already: the most a Custom Edition client's
	game holds; with Custom Edition players in, the server takes no more,
	network_game_has_free_player_slot. Counted with the Custom Edition
	players on their way in, whose players the game adds in a tick or two) */
	{
		struct network_game_server *server = global_network_game_server_get();
		struct network_game *game = server ? network_game_server_get_game(server) : NULL;
		long coming = 0;

		for (index = 0; index < CE_CLIENTS; index++)
		{
			if (ce.clients[index].active && client_player(&ce.clients[index]) == NONE)
				coming++;
		}
		if (game && game->player_count + coming >= CE_GAME_PLAYERS)
		{
			ce_transport_refuse(event->peer, CE_REJECT_FULL);
			error(_error_silent, "ce: a Custom Edition player was turned away: the game has 16 players");
			return TRUE;
		}
	}
	for (index = 0; index < CE_CLIENTS && ce.clients[index].active; index++)
		;
	if (index == CE_CLIENTS)
	{
		ce_transport_refuse(event->peer, CE_REJECT_FULL);
		error(_error_silent, "ce: a Custom Edition player was turned away: %d Custom Edition players in", CE_CLIENTS);
		return TRUE;
	}
	client = &ce.clients[index];
	csmemset(client, 0, sizeof(*client));
	client->active = TRUE;
	client->peer = event->peer;
	client->machine_index = NONE;
	client->address = event->address;
	snprintf(client->name, sizeof(client->name), "%s", event->name);
	if (!seat_client(client))
	{
		csmemset(client, 0, sizeof(*client));
		ce_transport_refuse(event->peer, CE_REJECT_FULL);
		error(_error_silent, "ce: a Custom Edition player was turned away: the game did not add them");
		return TRUE;
	}
	client_reset(client);
	/* (answered once its player is in the game, so its client is told the
	team the game gave it: in the lobby, once the game it waits for plays) */
	ce.clients[index].phase = CE_PHASE_LOBBY;
	if (status.state == _dedicated_state_lobby)
		error(_error_silent, "ce: Custom Edition player \"%s\" waits in the lobby as machine #%ld", event->name,
			client->machine_index);
	else
		error(_error_silent, "ce: Custom Edition player \"%s\" joins as machine #%ld", event->name, client->machine_index);
	return FALSE;
}

static void leave_client(
	struct ce_client *client)
{
	/* (its machine out of the game, its player with it: every machine told
	it quit) */
	if (client->machine_index != NONE)
		network_game_server_port_remove_virtual_machine(client->machine_index);
	error(_error_silent, "ce: Custom Edition player \"%s\" left", client->name);
	csmemset(client, 0, sizeof(*client));
}

static void leave(
	int peer)
{
	struct ce_client *client = client_for_peer(peer);

	if (client)
		leave_client(client);
}

/* ---------- what each client is told */

static void put_object_start(
	struct ce_object_create *create,
	long object_index,
	int number)
{
	struct object_datum *object = object_get(object_index);

	csmemset(create, 0, sizeof(*create));
	create->definition = (unsigned int)object->definition_index;
	create->object = number;
	/* (its owner team: a flag's is its team's; none: 0xffff) */
	create->owner = object->object.owner_team_index == NONE ? 0xffff : (int)(object->object.owner_team_index & 0xffff);
	ce_direction(&object->object.forward.i, create->forward);
	ce_direction(&object->object.up.i, create->up);
	create->position[0] = object->object.position.x;
	create->position[1] = object->object.position.y;
	create->position[2] = object->object.position.z;
}

/* a weapon's rounds (each magazine's left and loaded) and its age, 6 bits
of 1 (what a client's game needs to fire it as its holder's actions say) */
static void put_weapon_state(
	struct ce_weapon_create *create,
	long weapon_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	int index;
	real age = weapon->weapon.age;

	create->baseline = 1;
	for (index = 0; index < 2; index++)
	{
		create->ammunition[index] = weapon->weapon.magazines[index].rounds_total & 0xffff;
		create->magazine[index] = weapon->weapon.magazines[index].rounds_loaded & 0xffff;
	}
	age = age < 0.0f ? 0.0f : age > 1.0f ? 1.0f : age;
	create->age = (int)(age * 63.0f + 0.5f);
}

/* a weapon's rounds left, as one number (to see a change) */
static int weapon_rounds(
	long weapon_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);

	return (weapon->weapon.magazines[0].rounds_total & 0xffff) | (weapon->weapon.magazines[1].rounds_total & 0xffff) << 16;
}

/* (what a client was told of an item) */
static void item_told(
	struct ce_client *client,
	int number,
	long object_index,
	int state,
	long holder,
	int baseline)
{
	struct object_datum *object = object_get(object_index);

	client->item[number] = object_index;
	client->item_state[number] = (char)state;
	client->item_holder[number] = holder;
	client->item_baseline[number] = (unsigned char)baseline;
	client->item_position[number][0] = object->object.position.x;
	client->item_position[number][1] = object->object.position.y;
	client->item_position[number][2] = object->object.position.z;
	client->item_rounds[number] = TEST_FLAG(_object_mask_weapon, object->object.type) ? weapon_rounds(object_index) : 0;
	client->item_owner[number] = object->object.owner_team_index;
	client->item_tick[number] = game_time_get();
}

/* what a biped update carries, as one number (to see a change) */
static int biped_state(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);

	return (unit->unit.grenade_counts[0] & 7) | (unit->unit.grenade_counts[1] & 7) << 3 |
		ce_body_bits(unit->object.body_vitality) << 6 | ce_shield_bits(unit->object.shield_vitality) << 9;
}

static void send_unit(
	struct ce_client *client,
	long player_index,
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct ce_biped_create biped;
	struct ce_player_spawn spawn;
	struct ce_payload payload;
	unsigned char out[PAYLOAD_SIZE];
	int biped_number = network_object(unit_index, TRUE);
	int index, length;

	ce_payload_begin(&payload, out, sizeof(out));
	csmemset(&spawn, 0, sizeof(spawn));
	spawn.player = network_player_number(client, player_index);
	spawn.biped = biped_number;
	spawn.unknown_medium = 0xffff;
	/* (its team: the client's HUD shows its own player's team from this,
	and a team game's biped colors follow it) */
	spawn.team = (unsigned int)client_team(client, player_index);
	for (index = 0; index < MAXIMUM_WEAPONS_PER_UNIT; index++)
	{
		long weapon_index = unit->unit.weapon_object_indices[index];
		struct ce_weapon_create weapon;
		int number;

		if (weapon_index == NONE || !object_try_and_get(weapon_index))
			continue;
		number = network_object(weapon_index, TRUE);
		csmemset(&weapon, 0, sizeof(weapon));
		put_object_start(&weapon.object, weapon_index, number);
		/* (a held weapon goes with its biped: no place of its own) */
		csmemset(weapon.object.position, 0, sizeof(weapon.object.position));
		put_weapon_state(&weapon, weapon_index);
		ce_payload_put_weapon_create(&payload, &weapon);
		spawn.weapons[index] = number;
		item_told(client, number, weapon_index, ITEM_HELD, unit_index, weapon.baseline);
	}
	csmemset(&biped, 0, sizeof(biped));
	put_object_start(&biped.object, unit_index, biped_number);
	/* (its owner team, its player's: a client takes a player's team
from its biped) */
	biped.object.owner = client_team(client, player_index);
	biped.object.player = network_player_number(client, player_index);
	/* (its colors as our game made them, its team's in a team game; none
made: white) */
	for (index = 0; index < 4; index++)
	{
		real_rgb_color const *color = &unit->object.base_change_colors[index];
		boolean made = color->red > 0.0f || color->green > 0.0f || color->blue > 0.0f;

		biped.change_colors[index * 3 + 0] = made ? color->red : 1.0f;
		biped.change_colors[index * 3 + 1] = made ? color->green : 1.0f;
		biped.change_colors[index * 3 + 2] = made ? color->blue : 1.0f;
	}
	biped.unknown_6bits_a = 63;
	biped.baseline = 1;
	biped.grenades[0] = unit->unit.grenade_counts[0];
	biped.grenades[1] = unit->unit.grenade_counts[1];
	biped.body = ce_body_bits(unit->object.body_vitality);
	biped.shield = ce_shield_bits(unit->object.shield_vitality);
	ce_payload_put_biped_create(&payload, &biped);
	ce_payload_put_player_spawn(&payload, &spawn);
	length = ce_payload_end(&payload);
	ce_transport_send(client->peer, out, length, TRUE);
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

		client->biped_sent[absolute] = biped_state(unit_index);
		client->biped_baseline[absolute] = 1;
		client->biped_tick[absolute] = game_time_get();
	}
}

/* (a player's biped as its HUD shows it, as it changes: vitality and
grenades) */
static void put_biped_update(
	struct ce_client *client,
	struct ce_payload *payload,
	long absolute,
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct ce_biped_update update;
	int state = biped_state(unit_index);

	/* (and again once a second: a client's own guesses of its damage
	are put right) */
	if (game_time_get() - client->biped_tick[absolute] < BIPED_UPDATE_TICKS ||
		(state == client->biped_sent[absolute] && game_time_get() - client->biped_tick[absolute] < BIPED_REFRESH_TICKS))
	{
		return;
	}
	client->biped_baseline[absolute] = (client->biped_baseline[absolute] + 1) & 0xff;
	client->biped_sent[absolute] = state;
	client->biped_tick[absolute] = game_time_get();
	csmemset(&update, 0, sizeof(update));
	update.object = network_object(unit_index, FALSE);
	update.baseline = client->biped_baseline[absolute];
	/* (our game's shield is the one: a client's own guess of it is put
	right) */
	update.apply_shield = TRUE;
	update.grenades[0] = unit->unit.grenade_counts[0];
	update.grenades[1] = unit->unit.grenade_counts[1];
	update.body = ce_body_bits(unit->object.body_vitality);
	update.shield = ce_shield_bits(unit->object.shield_vitality);
	ce_payload_put_biped_update(payload, &update);
}

static int throttle_bits(
	real_vector3d const *throttle)
{
	int bits = 0;

	if (throttle->i > 0.3f)
		bits |= 8;
	else if (throttle->i < -0.3f)
		bits |= 4;
	if (throttle->j > 0.3f)
		bits |= 2;
	else if (throttle->j < -0.3f)
		bits |= 1;
	return bits;
}

static void send_delete(
	struct ce_client *client,
	long object_index)
{
	struct ce_payload payload;
	unsigned char out[32];
	int number = network_object(object_index, FALSE);

	if (!number)
		return;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_object_delete(&payload, number);
	ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
}

static void send_chat(
	struct ce_client *client,
	char const *text)
{
	struct ce_payload payload;
	unsigned char out[PAYLOAD_SIZE];

	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_chat(&payload, CE_CHAT_SERVER, CE_CHAT_NO_PLAYER, text);
	ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
}

static void player_statistics(
	struct player_datum const *player,
	struct ce_player_statistics *statistics)
{
	int index;

	csmemset(statistics, 0, sizeof(*statistics));
	for (index = 0; index < 4; index++)
	{
		statistics->kills[index] = player->statistics.kills[index] & 0xffff;
		statistics->assists[index] = player->statistics.assists[index] & 0xffff;
	}
	statistics->betrayals = player->statistics.friendly_fire_kills & 0xffff;
	statistics->deaths = player->statistics.deaths & 0xffff;
	statistics->suicides = player->statistics.suicides & 0xffff;
	/* (the game type's own three: a flag's grabs, returns and captures;
	the ball's time, kills of its carrier and kills with it; ...) */
	{
		short const *specific = (short const *)&player->statistics.multiplayer_statistics;

		long engine = game_engine ? game_engine_get_variant()->game_engine_index : NONE;

		for (index = 0; index < 3; index++)
			statistics->game_specific[index] = specific[index] & 0xffff;
		/* (the ball's and the hill's time in seconds, as Custom Edition's
		own server sends them: a King player's time on the scoreboard is
		this one; Race's lap times stay in ticks, which its client turns
		into seconds) */
		if (engine == game_engine_oddball || engine == game_engine_king)
			statistics->game_specific[0] = (specific[0] / TICKS_PER_SECOND) & 0xffff;
	}
	statistics->multiplayer_special = (int)player->multiplayer_special;
	statistics->speed_multiplier = player->speed_multiplier;
}

/* the game type's state as a client is told it (Oddball, King, Race):
its message type and numbers, each player's by its number on that
client's wire, each team's by team; 0: none for this game type */
static int game_type_state(
	struct ce_client const *client,
	unsigned int values[CE_GAME_TYPE_VALUES],
	int *count)
{
	long engine = game_engine ? game_engine_get_variant()->game_engine_index : NONE;
	int slot, team;

	csmemset(values, 0, sizeof(unsigned int) * CE_GAME_TYPE_VALUES);
	/* (a value by player: its slot in the client's roster; by team: the
	team as the client has it) */
#define BY_PLAYER(out, array) \
	for (slot = 0; slot < client->roster_count && slot < CE_GAME_PLAYERS; slot++) \
	{ \
		long player_index = client->roster_players[slot]; \
		if (player_index != NONE && DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) < HALO_PORT_MAXIMUM_NETWORK_PLAYERS) \
			(out)[slot] = (unsigned int)(array)[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)]; \
	}
	/* (by team: in a free for all each player's own team on this client
	(client_team), so its value goes under that team) */
#define BY_TEAM(out, array) \
	if (ce_team_game()) \
	{ \
		for (team = 0; team < CE_GAME_PLAYERS; team++) \
			(out)[team] = (unsigned int)(array)[team]; \
	} \
	else \
	{ \
		for (team = 0; team < CE_GAME_PLAYERS; team++) \
			(out)[team] = 0; \
		for (slot = 0; slot < client->roster_count && slot < CE_GAME_PLAYERS; slot++) \
		{ \
			long player_index = client->roster_players[slot]; \
			long own_team = player_index == NONE ? NONE : player_get(player_index)->team_index; \
			if (own_team >= 0 && own_team < HALO_PORT_MAXIMUM_NETWORK_PLAYERS) \
				(out)[client_team(client, player_index)] = (unsigned int)(array)[own_team]; \
		} \
	}
	if (engine == game_engine_oddball)
	{
		long const *individual, *teams, *owners;
		int ball;

		game_engine_oddball_get_state(&individual, &teams, &owners);
		BY_PLAYER(values, individual);
		BY_TEAM(values + 16, teams);
		/* (times in seconds, as a Custom Edition client counts them: our
		ticks showed 52 seconds as 25:47; and so told once a second) */
		for (slot = 0; slot < 32; slot++)
			values[slot] /= TICKS_PER_SECOND;
		/* (the carriers by player: 0 for none, as a new game's state has
		them (our capture of Custom Edition's server), else the ball's
		number plus one) */
		for (ball = 0; ball < 16; ball++)
		{
			for (slot = 0; owners[ball] != NONE && slot < client->roster_count && slot < CE_GAME_PLAYERS; slot++)
			{
				if (client->roster_players[slot] == owners[ball])
					values[32 + slot] = (unsigned int)ball + 1;
			}
		}
		*count = 48;
		return CE_DELTA_ODDBALL_UPDATE;
	}
	if (engine == game_engine_king)
	{
		long hill;
		long const *scores = game_engine_king_get_state(&hill);

		BY_TEAM(values, scores);
		/* (times in seconds, as Oddball's) */
		for (team = 0; team < 16; team++)
			values[team] /= TICKS_PER_SECOND;
		values[16] = (unsigned int)hill;
		*count = 17;
		return CE_DELTA_KING_UPDATE;
	}
	if (engine == game_engine_race)
	{
		long const *first_flags, *lap_flags, *team_laps;
		unsigned long lap_completed;
		long rally;

		game_engine_race_get_state(&first_flags, &lap_flags, &team_laps, &lap_completed, &rally);
		BY_TEAM(values, team_laps);
		BY_PLAYER(values + 16, first_flags);
		BY_PLAYER(values + 32, lap_flags);
		values[48] = (unsigned int)lap_completed;
		values[49] = (unsigned int)rally;
		*count = 50;
		return CE_DELTA_RACE_UPDATE;
	}
#undef BY_PLAYER
#undef BY_TEAM
	*count = 0;
	return 0;
}

/* (each player's numbers and, in Slayer, the scores, as they change: what
the client's scoreboard and carnage report show) */
static void send_scores(
	struct ce_client *client)
{
	struct ce_payload payload;
	unsigned char out[PAYLOAD_SIZE];
	struct data_iterator iterator;
	struct player_datum *player;
	boolean any = FALSE;

	ce_payload_begin(&payload, out, sizeof(out));
	if (game_engine && game_engine->get_player_score && game_engine_get_variant()->game_engine_index == game_engine_slayer)
	{
		int scores[CE_GAME_PLAYERS], team_scores[CE_GAME_PLAYERS];
		int index;

		csmemset(scores, 0, sizeof(scores));
		for (index = 0; index < CE_GAME_PLAYERS; index++)
			team_scores[index] = (int)game_engine_get_team_score(index);
		data_iterator_new(&iterator, player_data);
		while ((player = data_iterator_next(&iterator)) != NULL)
		{
			int number = network_player_number(client, iterator.datum_index);

			/* (by its number on the client's wire) */
			if (number)
				scores[number - 1] = (int)game_engine->get_player_score(iterator.datum_index, _get_score_individual);
		}
		if (!client->scores_known || csmemcmp(scores, client->scores_sent, sizeof(scores)) ||
			csmemcmp(team_scores, client->team_scores_sent, sizeof(team_scores)))
		{
			ce_payload_put_slayer_scores(&payload, scores, team_scores);
			csmemcpy(client->scores_sent, scores, sizeof(scores));
			csmemcpy(client->team_scores_sent, team_scores, sizeof(team_scores));
			client->scores_known = TRUE;
			any = TRUE;
		}
	}
	/* (Capture the Flag's scores as they change, and its flag swap timer as
	it starts again: a client counts it down itself) */
	if (game_engine && game_engine_get_variant()->game_engine_index == game_engine_ctf)
	{
		long scores[2], swap_timer;

		long team_with_flag = 0;

		game_engine_ctf_get_state(scores, &swap_timer);
		/* (one flag: the team whose flag it is, as Custom Edition's own
		server tells it (the flag's own team); two flags: 0, as it does) */
		if (game_engine_get_variant()->game_engine_variant.ctf.single_flag_time > 0)
		{
			struct object_iterator flags;
			struct object_datum *flag;

			object_iterator_new(&flags, _object_mask_weapon, 0);
			while ((flag = object_iterator_next(&flags)) != NULL)
			{
				if (weapon_is_flag(flags.index) && flag->object.owner_team_index != NONE)
				{
					team_with_flag = flag->object.owner_team_index;
					break;
				}
			}
		}
		if (!client->ctf_known || scores[0] != client->ctf_scores_sent[0] || scores[1] != client->ctf_scores_sent[1] ||
			swap_timer > client->ctf_swap_sent || team_with_flag != client->ctf_team_sent)
		{
			int sent[2];

			sent[0] = (int)scores[0];
			sent[1] = (int)scores[1];
			ce_payload_put_ctf_update(&payload, (unsigned int)swap_timer, sent, (int)team_with_flag);
			client->ctf_team_sent = team_with_flag;
			client->ctf_scores_sent[0] = scores[0];
			client->ctf_scores_sent[1] = scores[1];
			client->ctf_known = TRUE;
			any = TRUE;
		}
		client->ctf_swap_sent = swap_timer;
	}
	/* (Oddball's, King's and Race's state: as a client joins, and then the
	hill as it moves, the ball's times (once a second: a Custom Edition
	client does not count them itself) and Race's as they change. The
	hill's times a client counts itself, as Custom Edition's own server
	leaves them to it: told again, they ran off on the scoreboard) */
	{
		unsigned int values[CE_GAME_TYPE_VALUES];
		int count;
		int type = game_type_state(client, values, &count);
		boolean changed = type && count != client->game_type_count;

		if (type && !changed)
		{
			if (type == CE_DELTA_KING_UPDATE)
				changed = values[16] != client->game_type_sent[16];
			else
				changed = csmemcmp(values, client->game_type_sent, sizeof(unsigned int) * count) != 0;
		}
		if (changed)
		{
			ce_payload_put_game_type_update(&payload, type, values, count);
			csmemcpy(client->game_type_sent, values, sizeof(unsigned int) * count);
			client->game_type_count = count;
			any = TRUE;
		}
	}
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);
		struct ce_player_statistics statistics;

		if (absolute >= TRACKED_PLAYERS || client->announced[absolute] != iterator.datum_index ||
			!network_player_number(client, iterator.datum_index))
		{
			continue;
		}
		player_statistics(player, &statistics);
		if (client->statistics_known[absolute] &&
			!csmemcmp(&statistics, &client->statistics_sent[absolute], sizeof(statistics)))
		{
			continue;
		}
		ce_payload_put_player_statistics(&payload, network_player_number(client, iterator.datum_index), &statistics);
		client->statistics_sent[absolute] = statistics;
		client->statistics_known[absolute] = TRUE;
		any = TRUE;
	}
	if (any)
		ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
}

/* the wire number of the player whose unit this is (0: none, or one the
client was not told of) */
static int unit_player_number(
	struct ce_client *client,
	long unit_index)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (unit_index == NONE)
		return 0;
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index);

		if (player->unit_index == unit_index && absolute < TRACKED_PLAYERS && client->unit_sent[absolute] == unit_index)
			return network_player_number(client, iterator.datum_index);
	}
	return 0;
}

static void put_item_update(
	struct ce_client *client,
	struct ce_payload *payload,
	int number,
	long weapon_index)
{
	struct weapon_datum *weapon = weapon_get(weapon_index);
	struct ce_weapon_update update;
	int index;
	real age = weapon->weapon.age;

	csmemset(&update, 0, sizeof(update));
	update.object = number;
	update.baseline = (client->item_baseline[number] + 1) & 0xff;
	update.position[0] = weapon->object.position.x;
	update.position[1] = weapon->object.position.y;
	update.position[2] = weapon->object.position.z;
	for (index = 0; index < 2; index++)
		update.ammunition[index] = weapon->weapon.magazines[index].rounds_total & 0xffff;
	age = age < 0.0f ? 0.0f : age > 1.0f ? 1.0f : age;
	update.age = (int)(age * 63.0f + 0.5f);
	ce_payload_put_weapon_update(payload, &update);
}

/* the items in the world (weapons and equipment) as they appear, move and
go, and as players pick weapons up and let them go: a weapon picked up is
the action its client's game plays (a pickup, or a swap for the weapon
held); one let go is put where our game has it */
/* the units' weapons and their holders, as update_items found them (a
weapon a unit holds but is not using is detached from it, so its parent
says nothing of who holds it) */
static struct
{
	long weapon[HELD_WEAPONS];
	long holder[HELD_WEAPONS];
	int count;
} held;

static void held_weapons_update(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	held.count = 0;
	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum *unit = (struct unit_datum *)object;
		int index;

		for (index = 0; index < MAXIMUM_WEAPONS_PER_UNIT && held.count < HELD_WEAPONS; index++)
		{
			if (unit->unit.weapon_object_indices[index] == NONE)
				continue;
			held.weapon[held.count] = unit->unit.weapon_object_indices[index];
			held.holder[held.count] = iterator.index;
			held.count++;
		}
	}
}

/* who holds a weapon (in hand or put away), else its parent */
static long weapon_holder(
	long weapon_index)
{
	struct object_datum *object = object_get(weapon_index);
	int index;

	if (object->object.parent_object_index != NONE)
		return object->object.parent_object_index;
	for (index = 0; index < held.count; index++)
	{
		if (held.weapon[index] == weapon_index)
			return held.holder[index];
	}
	return NONE;
}

static void update_items(
	struct ce_client *client,
	struct ce_payload *reliable)
{
	struct object_iterator iterator;
	struct object_datum *object;
	int number;

	held_weapons_update();
	/* (items gone: taken away; and a flag whose team changed (one flag
	Capture the Flag, its sides swapped): taken away and made again, as
	Custom Edition's own server makes the flag for the other team) */
	for (number = 1; number <= NETWORK_OBJECTS; number++)
	{
		struct object_datum *item;

		if (client->item[number] != NONE && client->item_state[number] != ITEM_UNKNOWN &&
			((item = object_try_and_get(client->item[number])) == NULL || ce.objects[number] != client->item[number] ||
				(TEST_FLAG(_object_mask_weapon, item->object.type) && weapon_is_flag(client->item[number]) &&
					item->object.owner_team_index != client->item_owner[number])))
		{
			ce_payload_put_object_delete(reliable, number);
			client->item[number] = NONE;
			client->item_state[number] = ITEM_UNKNOWN;
		}
	}
	/* (pickups first, so a weapon let go for another is known as a swap) */
	object_iterator_new(&iterator, _object_mask_weapon, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long holder = weapon_holder(iterator.index);
		int holder_player = holder == NONE ? 0 : unit_player_number(client, holder);
		struct ce_action_result result;
		int dropped = 0, other;

		number = network_object(iterator.index, FALSE);
		if (!number || !holder_player || client->item[number] != iterator.index ||
			client->item_state[number] != ITEM_WORLD)
		{
			continue;
		}
		/* (the weapon this player let go for it, this tick: a swap) */
		for (other = 1; other <= NETWORK_OBJECTS; other++)
		{
			struct object_datum *let_go;

			if (client->item_state[other] != ITEM_HELD || client->item_holder[other] != holder ||
				(let_go = object_try_and_get(client->item[other])) == NULL ||
				(TEST_FLAG(_object_mask_weapon, let_go->object.type) ? weapon_holder(client->item[other]) : let_go->object.parent_object_index) != NONE)
			{
				continue;
			}
			dropped = other;
			/* (its client's game lets it go itself: where it lands is told
			as it moves) */
			client->item_state[other] = ITEM_WORLD;
			client->item_holder[other] = NONE;
			break;
		}
		/* (a flag or ball: its note on the holder's HUD first, as Custom
		Edition's own server sends it) */
		if (weapon_is_flag(iterator.index) && holder_player == network_player_number(client, client_player(client)))
		{
			/* (the note is its own player's: only the holder's client) */
			ce_payload_put_hud_add_item(reliable, (unsigned int)object->definition_index, 0, 0);
		}
		csmemset(&result, 0, sizeof(result));
		result.player = holder_player;
		result.weapon_pickup = 1;
		result.object = number;
		result.result = dropped ? _player_action_result_swap_for_weapon : _player_action_result_add_weapon_to_inventory;
		result.seat = 0xffff;
		result.dropped = dropped;
		ce_payload_put_action_result(reliable, &result);
		item_told(client, number, iterator.index, ITEM_HELD, holder, client->item_baseline[number]);
	}
	object_iterator_new(&iterator, _object_mask_weapon | _object_mask_equipment, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		boolean weapon = TEST_FLAG(_object_mask_weapon, object->object.type);
		long holder = weapon ? weapon_holder(iterator.index) : object->object.parent_object_index;
		int holder_player = holder == NONE ? 0 : unit_player_number(client, holder);

		/* (a full payload: the rest next tick) */
		if (reliable->position > (PAYLOAD_SIZE - 80) * 8)
			break;
		/* (a new item on a spawn whose old one is still there: not yet) */
		if (holder == NONE && !network_object(iterator.index, FALSE) && item_waits(iterator.index))
			continue;
		number = network_object(iterator.index, holder == NONE || (weapon && holder_player));
		if (!number)
			continue;
		if (client->item[number] != iterator.index || client->item_state[number] == ITEM_UNKNOWN)
		{
			struct ce_object_create create;

			/* (one in a vehicle's hands waits for vehicles; one that came
			to a player's hands but from the world waits for its player's
			next spawn) */
			if (holder != NONE)
				continue;
			put_object_start(&create, iterator.index, number);
			if (weapon)
			{
				struct ce_weapon_create created;

				csmemset(&created, 0, sizeof(created));
				created.object = create;
				put_weapon_state(&created, iterator.index);
				created.baseline = 2;
				ce_payload_put_weapon_create(reliable, &created);
			}
			else
				ce_payload_put_equipment_create(reliable, &create, 2);
			item_told(client, number, iterator.index, ITEM_WORLD, NONE, 2);
			continue;
		}
		if (!weapon)
			continue;
		/* (picked up by a player its client doesn't know: told at that
		player's spawn) */
		if (client->item_state[number] == ITEM_WORLD && holder != NONE)
			continue;
		if (client->item_state[number] == ITEM_HELD && holder == NONE)
		{
			/* (let go, not for another: by a player still in the game (a flag
			or ball dropped), the drop its client's game plays, as Custom
			Edition's own server tells it; then put where it fell) */
			long former = client->item_holder[number];
			int former_number = former == NONE ? 0 : network_object(former, FALSE);

			if (former_number && object_try_and_get(former) && unit_player_number(client, former))
				ce_payload_put_unit_drop_weapon(reliable, former_number, number, TRUE);
			put_item_update(client, reliable, number, iterator.index);
			item_told(client, number, iterator.index, ITEM_WORLD, NONE, (client->item_baseline[number] + 1) & 0xff);
			continue;
		}
		if (client->item_state[number] == ITEM_HELD && holder != client->item_holder[number])
			continue;
		/* (moving, or its rounds changed: its place and rounds) */
		if (game_time_get() - client->item_tick[number] >= ITEM_UPDATE_TICKS)
		{
			float dx = object->object.position.x - client->item_position[number][0];
			float dy = object->object.position.y - client->item_position[number][1];
			float dz = object->object.position.z - client->item_position[number][2];
			boolean moved = holder == NONE && dx * dx + dy * dy + dz * dz > 0.05f * 0.05f;

			if (moved || weapon_rounds(iterator.index) != client->item_rounds[number])
			{
				put_item_update(client, reliable, number, iterator.index);
				item_told(client, number, iterator.index, client->item_state[number], client->item_holder[number],
					(client->item_baseline[number] + 1) & 0xff);
			}
		}
	}
}

static void vehicle_motion(
	long vehicle_index,
	struct ce_vehicle_motion *motion)
{
	struct object_datum *vehicle = object_get(vehicle_index);

	csmemset(motion, 0, sizeof(*motion));
	motion->position[0] = vehicle->object.position.x;
	motion->position[1] = vehicle->object.position.y;
	motion->position[2] = vehicle->object.position.z;
	motion->velocity[0] = vehicle->object.translational_velocity.i;
	motion->velocity[1] = vehicle->object.translational_velocity.j;
	motion->velocity[2] = vehicle->object.translational_velocity.k;
	motion->angular_velocity[0] = vehicle->object.angular_velocity.i;
	motion->angular_velocity[1] = vehicle->object.angular_velocity.j;
	motion->angular_velocity[2] = vehicle->object.angular_velocity.k;
	ce_direction(&vehicle->object.forward.i, motion->forward);
	ce_direction(&vehicle->object.up.i, motion->up);
}

static void put_vehicle_update(
	struct ce_client *client,
	struct ce_payload *payload,
	int number,
	long vehicle_index)
{
	struct object_datum *vehicle = object_get(vehicle_index);
	struct ce_vehicle_update update;

	csmemset(&update, 0, sizeof(update));
	update.object = number;
	update.baseline = (client->item_baseline[number] + 1) & 0xff;
	update.time = (unsigned int)system_milliseconds();
	update.at_rest = TEST_FLAG(vehicle->object.flags, _object_at_rest_bit) ? 1 : 0;
	vehicle_motion(vehicle_index, &update.motion);
	ce_payload_put_vehicle_update(payload, &update);
}

/* the vehicles: made with their weapons, then their place and motion each
tick while they move (and again now and then while still) */
static void update_vehicles(
	struct ce_client *client,
	struct ce_payload *reliable,
	struct ce_payload *moving)
{
	struct object_iterator iterator;
	struct unit_datum *vehicle;

	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((vehicle = object_iterator_next(&iterator)) != NULL)
	{
		int number, index;

		if (reliable->position > (PAYLOAD_SIZE - 160) * 8)
			break;
		number = network_object(iterator.index, TRUE);
		if (!number)
			continue;
		if (client->item[number] != iterator.index || client->item_state[number] == ITEM_UNKNOWN)
		{
			struct ce_vehicle_create create;

			csmemset(&create, 0, sizeof(create));
			put_object_start(&create.object, iterator.index, number);
			/* (its weapons first, their parent it) */
			for (index = 0; index < 4 && index < MAXIMUM_WEAPONS_PER_UNIT; index++)
			{
				long weapon_index = vehicle->unit.weapon_object_indices[index];
				struct ce_weapon_create weapon;
				int weapon_number;

				if (weapon_index == NONE || !object_try_and_get(weapon_index) ||
					(weapon_number = network_object(weapon_index, TRUE)) == 0)
				{
					continue;
				}
				csmemset(&weapon, 0, sizeof(weapon));
				put_object_start(&weapon.object, weapon_index, weapon_number);
				weapon.object.parent = number;
				put_weapon_state(&weapon, weapon_index);
				weapon.baseline = 2;
				ce_payload_put_weapon_create(reliable, &weapon);
				item_told(client, weapon_number, weapon_index, ITEM_HELD, iterator.index, 2);
				create.weapons[index] = weapon_number;
			}
			create.baseline = 1;
			ce_payload_put_vehicle_create(reliable, &create);
			item_told(client, number, iterator.index, ITEM_WORLD, NONE, 1);
			continue;
		}
		/* (moving: each tick, as Custom Edition's server sends them; still:
		once as it stops, then now and then) */
		{
			boolean still = TEST_FLAG(vehicle->object.flags, _object_at_rest_bit);
			float dx = vehicle->object.position.x - client->item_position[number][0];
			float dy = vehicle->object.position.y - client->item_position[number][1];
			float dz = vehicle->object.position.z - client->item_position[number][2];
			boolean moved = dx * dx + dy * dy + dz * dz > 0.01f * 0.01f;

			/* (one a player drives: that player's messages carry it) */
			if (vehicle->unit.driver_object_index != NONE && unit_player_number(client, vehicle->unit.driver_object_index))
				continue;
			if (!still && moving->position < (PAYLOAD_SIZE - 64) * 8)
			{
				put_vehicle_update(client, moving, number, iterator.index);
				item_told(client, number, iterator.index, ITEM_WORLD, NONE, (client->item_baseline[number] + 1) & 0xff);
			}
			else if (still && (moved || game_time_get() - client->item_tick[number] >= VEHICLE_REFRESH_TICKS))
			{
				put_vehicle_update(client, reliable, number, iterator.index);
				item_told(client, number, iterator.index, ITEM_WORLD, NONE, (client->item_baseline[number] + 1) & 0xff);
			}
		}
	}
}

/* (a player into or out of a vehicle's seat, as its client's game plays
it: the action of getting in, or the unit out) */
static void update_seat(
	struct ce_client *client,
	struct ce_payload *reliable,
	long player_index,
	struct player_datum *player)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	struct unit_datum *unit = player->unit_index == NONE ? NULL : unit_get(player->unit_index);
	long vehicle_index = unit ? unit->object.parent_object_index : NONE;
	short seat = unit ? unit->unit.parent_seat_index : NONE;
	int vehicle_number = vehicle_index == NONE ? 0 : network_object(vehicle_index, FALSE);

	if (player->unit_index != client->unit_sent[absolute])
		return;
	if (vehicle_number && client->item[vehicle_number] != vehicle_index)
		vehicle_number = 0;
	if (!vehicle_number)
		vehicle_index = NONE;
	if (vehicle_index == client->vehicle_sent[absolute] && (vehicle_index == NONE || seat == client->seat_sent[absolute]))
		return;
	if (client->vehicle_sent[absolute] != NONE && network_object(player->unit_index, FALSE))
		ce_payload_put_unit_exit(reliable, network_object(player->unit_index, FALSE), TRUE);
	if (vehicle_index != NONE)
	{
		struct ce_action_result result;

		csmemset(&result, 0, sizeof(result));
		result.player = network_player_number(client, player_index);
		result.object = vehicle_number;
		result.result = _player_action_result_enter_vehicle;
		result.seat = seat & 0xffff;
		ce_payload_put_action_result(reliable, &result);
	}
	client->vehicle_sent[absolute] = vehicle_index;
	client->seat_sent[absolute] = seat;
}

static void update_client(
	struct ce_client *client)
{
	struct data_iterator iterator;
	struct player_datum *player;
	struct ce_payload payload, reliable;
	unsigned char out[PAYLOAD_SIZE], reliable_out[PAYLOAD_SIZE];
	long own_player = client_player(client);
	boolean any = FALSE;
	int length, list;
	/* (the players whose places this tick's payload carries) */
	long told[TRACKED_PLAYERS];
	int told_count = 0, index;

	send_roster(client);
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_begin(&reliable, reliable_out, sizeof(reliable_out));
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		long player_index = iterator.datum_index;
		long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);

		if (absolute >= TRACKED_PLAYERS)
			continue;
		/* (its slot in the roster this client was told: a player not in it
		yet waits for the roster that has it) */
		for (list = 0; list < client->roster_count && client->roster_players[list] != player_index; list++)
			;
		if (list >= client->roster_count)
			continue;
		/* (a player new to the client, on another team now, or in another
		roster slot (players before it left): its client takes a player's
		team and roster slot from this) */
		if (client->announced[absolute] != player_index || client->announced_team[absolute] != player->team_index ||
			client->announced_list[absolute] != list)
		{
			struct ce_payload added;
			unsigned char added_out[64];
			int added_length;
			boolean again = client->announced[absolute] == player_index;

			ce_payload_begin(&added, added_out, sizeof(added_out));
			ce_payload_put_player_add(&added, list,
				(unsigned int)player_index, network_player_number(client, player_index),
				client_team(client, player_index));
			added_length = ce_payload_end(&added);
			if (ce_transport_send(client->peer, added_out, added_length, TRUE))
			{
				client->announced[absolute] = player_index;
				client->announced_team[absolute] = player->team_index;
				client->announced_list[absolute] = list;
				if (!again)
					client->unit_sent[absolute] = NONE;
			}
		}
		/* (a body our game took away: taken away on the client too) */
		if (client->body[absolute] != NONE && !object_try_and_get(client->body[absolute]))
		{
			send_delete(client, client->body[absolute]);
			client->body[absolute] = NONE;
		}
		if (player->unit_index != client->unit_sent[absolute])
		{
			long old_unit = client->unit_sent[absolute];

			if (old_unit != NONE)
			{
				/* (a unit that is still there died: its client plays the
				death and keeps the body until our game takes it away;
				one that is gone is taken away at once) */
				if (player->unit_index == NONE && object_try_and_get(old_unit) && network_object(old_unit, FALSE))
				{
					struct ce_payload killed;
					unsigned char killed_out[64];

					if (client->body[absolute] != NONE)
						send_delete(client, client->body[absolute]);
					ce_payload_begin(&killed, killed_out, sizeof(killed_out));
					ce_payload_put_unit_killed(&killed, network_object(old_unit, FALSE), (int)player->respawn_timer);
					ce_transport_send(client->peer, killed_out, ce_payload_end(&killed), TRUE);
					client->body[absolute] = old_unit;
				}
				else
					send_delete(client, old_unit);
			}
			client->unit_sent[absolute] = player->unit_index;
			if (player->unit_index != NONE)
				send_unit(client, player_index, player->unit_index);
		}
		if (player->unit_index != NONE && player->unit_index == client->unit_sent[absolute])
			put_biped_update(client, &reliable, absolute, player->unit_index);
		/* (its own biped, twice a second, as Custom Edition's server does:
		an update and where the biped was as that update began. Its game
		puts the biped there and plays its own updates from that one on
		again, so it ends where our game has it) */
		if (player_index == own_player && player->unit_index != NONE && client->have_start &&
			game_time_get() % LOCAL_UPDATE_TICKS == 0)
		{
			int vehicle_number = client->start_vehicle == NONE ? 0 : network_object(client->start_vehicle, FALSE);

			/* (in a vehicle's seat: the vehicle, as it was then) */
			if (vehicle_number && object_try_and_get(client->start_vehicle))
			{
				ce_payload_put_local_vehicle_update(&payload, client->local_sequence, client->start_update_id,
					vehicle_number, &client->start_motion);
			}
			else
			{
				ce_payload_put_local_player_update(&payload, client->local_sequence, client->start_update_id,
					client->start_position);
			}
			client->local_sequence = (client->local_sequence + 1) & 31;
			any = TRUE;
		}
		if (player_index != own_player && player->unit_index != NONE)
		{
			struct unit_datum *unit = unit_get(player->unit_index);
			struct ce_remote_actions actions;
			float position[3];

			csmemset(&actions, 0, sizeof(actions));
			actions.player = network_player_number(client, player_index);
			actions.update_id = client->update_id;
			actions.ticks = 1;
			actions.control_flags = unit->unit.control_flags & 0x7fff;
			ce_direction(&unit->unit.aiming_vector.i, actions.facing);
			actions.throttle = throttle_bits(&unit->unit.throttle);
			actions.primary_trigger = unit->unit.primary_trigger > 0.5f;
			actions.weapon = unit->unit.current_weapon_index < 0 ? 0 : unit->unit.current_weapon_index & 7;
			actions.grenade = unit->unit.current_grenade_index < 0 ? 0 : unit->unit.current_grenade_index & 3;
			ce_payload_put_remote_player_actions(&payload, &actions);
			/* (driving: the vehicle's place and motion; riding in another
			seat: the vehicle's own updates carry it. At Custom Edition's
			rates, or at once: ce_place_due. Marked told once the payload is
			made: an overflowed one told nothing. Its place in the world: a
			seated unit's own is its seat's, relative to the vehicle, which
			doesn't show the vehicle's jumps) */
			{
				real_point3d origin;

				object_get_origin(player->unit_index, &origin);
				position[0] = origin.x;
				position[1] = origin.y;
				position[2] = origin.z;
			}
			if (unit->object.parent_object_index != NONE)
			{
				long vehicle_index = unit->object.parent_object_index;
				int vehicle_number = network_object(vehicle_index, FALSE);
				boolean driving = vehicle_number && client->item[vehicle_number] == vehicle_index &&
					TEST_FLAG(_object_mask_vehicle, object_get(vehicle_index)->object.type) &&
					unit_get(vehicle_index)->unit.driver_object_index == player->unit_index;

				if (ce_place_due(&client->place[absolute], game_time_get(), player->unit_index, vehicle_index,
					unit->unit.parent_seat_index, position, driving) && driving)
				{
					struct ce_vehicle_motion motion;

					vehicle_motion(vehicle_index, &motion);
					ce_payload_put_remote_vehicle_position(&payload, actions.player, client->update_id,
						client->place[absolute].sequence, vehicle_number, &motion);
					told[told_count++] = absolute;
				}
			}
			else if (ce_place_due(&client->place[absolute], game_time_get(), player->unit_index, NONE, -1, position, FALSE))
			{
				ce_payload_put_remote_player_position(&payload, actions.player, client->update_id,
					client->place[absolute].sequence, position);
				told[told_count++] = absolute;
			}
			any = TRUE;
		}
	}
	update_vehicles(client, &reliable, &payload);
	if (payload.position > 11)
		any = TRUE;
	if (any)
	{
		length = ce_payload_end(&payload);
		ce_transport_send(client->peer, out, length, FALSE);
		client->update_id = (client->update_id + 1) & 63;
		/* (the places it carried: told) */
		for (index = 0; length > 0 && index < told_count; index++)
			ce_place_told(&client->place[told[index]], game_time_get());
	}
	update_items(client, &reliable);
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		if (DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index) < TRACKED_PLAYERS)
			update_seat(client, &reliable, iterator.datum_index, player);
	}
	if (reliable.position > 11)
		ce_transport_send(client->peer, reliable_out, ce_payload_end(&reliable), TRUE);
	send_scores(client);
}

/* ---------- between games */

static void send_message(
	struct ce_client *client,
	unsigned char const *message,
	int length)
{
	struct ce_payload payload;
	unsigned char out[64];

	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_message(&payload, message, length);
	ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
}

/* a client through the end of a game and on to the next, as Custom
Edition's own server takes its clients from map to map: the game's end
step by step (its client shows the scores), the scores' keep-alive while
they're up, then, once the next game plays, the next game's settings
without a map and the reconnect: its client closes its connection and
connects again a second later, joining the next game as a new client would,
and is given its machine back (join, rejoin). FALSE: it was let go */
static boolean between_games(
	struct ce_client *client,
	struct dedicated_status const *status)
{
	static const unsigned char game_over[] = { 1, 0, 0, 0, 0, CE_MESSAGE_GAME_OVER };
	static const unsigned char keep_alive[] = { 1, 0, 0, CE_MESSAGE_POSTGAME_KEEP_ALIVE };
	unsigned long now = system_milliseconds();
	boolean in_game = status->state == _dedicated_state_in_game;
	long mode = in_game || status->state == _dedicated_state_postgame ? game_engine_postgame_mode() : 0;

	/* (waiting in the lobby for its game: join answers it) */
	if (client->phase == CE_PHASE_LOBBY)
		return FALSE;
	/* (the game left before it was loaded: let go, as before) */
	if (client->phase == CE_PHASE_PLAYING && !client->loaded)
	{
		if (in_game)
			return TRUE;
		ce_transport_drop(client->peer);
		leave(client->peer);
		return FALSE;
	}
	if (client->phase == CE_PHASE_PLAYING || client->phase == CE_PHASE_ENDED)
	{
		/* (a game gone without its end shown: over all the same) */
		if (!in_game && mode == 0)
			mode = 3;
		/* (the next game up: the old one's end was all told) */
		if (client->phase == CE_PHASE_ENDED && in_game && mode == 0)
			mode = client->postgame_sent;
		while (client->postgame_sent < mode && client->postgame_sent < 3)
		{
			struct ce_payload payload;
			unsigned char out[32];

			client->postgame_sent++;
			ce_payload_begin(&payload, out, sizeof(out));
			ce_payload_put_postgame_mode(&payload, client->postgame_sent);
			ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
			if (client->postgame_sent == 2)
			{
				send_message(client, game_over, sizeof(game_over));
				client->keep_alive_time = now;
			}
		}
		if (client->postgame_sent && client->phase == CE_PHASE_PLAYING)
		{
			client->phase = CE_PHASE_ENDED;
			client->phase_time = now;
		}
	}
	if (client->phase == CE_PHASE_ENDED)
	{
		if (client->postgame_sent >= 2 && now - client->keep_alive_time >= POSTGAME_KEEP_ALIVE_MILLISECONDS)
		{
			send_message(client, keep_alive, sizeof(keep_alive));
			client->keep_alive_time = now;
		}
		/* (the next game plays: on to it, if its client has the map) */
		if (in_game && game_engine_postgame_mode() == 0)
		{
			static const unsigned char reconnect[] = { 1, 0, 0, 0, 0, 0, 0, 3, 0xe8, CE_MESSAGE_RECONNECT };
			struct ce_game_settings settings;
			struct ce_payload payload;
			unsigned char out[PAYLOAD_SIZE];

			if (!map_playable(status->map))
			{
				error(_error_silent, "ce: Custom Edition player \"%s\" let go: the next map is not a Custom Edition map", client->name);
				ce_transport_drop(client->peer);
				leave(client->peer);
				return FALSE;
			}
			/* (its own player as itself, its machine kept for the next game) */
			game_settings_for(client->peer, client->name, client_player(client), &settings, NULL);
			settings.map[0] = 0;
			ce_payload_begin(&payload, out, sizeof(out));
			ce_payload_put_game_settings(&payload, &settings);
			ce_payload_put_message(&payload, reconnect, sizeof(reconnect));
			ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
			client->loaded = FALSE;
			client->have_current = FALSE;
			client->phase = CE_PHASE_RECONNECTING;
			client->phase_time = now;
		}
	}
	if (client->phase == CE_PHASE_RECONNECTING && now - client->phase_time > REJOIN_WAIT_MILLISECONDS)
	{
		error(_error_silent, "ce: Custom Edition player \"%s\" let go: no join for the next game", client->name);
		if (client->peer != NONE)
			ce_transport_drop(client->peer);
		leave_client(client);
		return FALSE;
	}
	return client->phase == CE_PHASE_PLAYING;
}

/* ---------- public code */

static struct ce_client *client_of_player(long player_index);
long distributed_player_ping(short player_index);

long server_ce_player_ping(
	long player_index)
{
	struct ce_client *client = client_of_player(player_index);
	int ping;

	if (!client || client->peer == NONE)
		return NONE;
	ping = ce_transport_ping(client->peer);
	return ping < 0 ? NONE : ping;
}

/* the ping of the Custom Edition client on a virtual machine, for
distributed_player_ping (our clients' scoreboards, the server's log):
NONE for any other machine, or one not timed yet */
long server_ce_machine_ping(
	long machine_index)
{
	short index;

	if (machine_index == NONE || !network_game_server_port_machine_is_virtual(machine_index))
		return NONE;
	for (index = 0; ce.enabled && index < CE_CLIENTS; index++)
	{
		struct ce_client const *client = &ce.clients[index];

		if (client->active && client->machine_index == machine_index && client->peer != NONE)
		{
			int ping = ce_transport_ping(client->peer);

			return ping < 0 ? NONE : ping;
		}
	}
	return NONE;
}

/* each player's ping, by its slot in the roster a client was told, for
its keep-alives to carry (its scoreboard's ping column, as Custom
Edition's own server sends it): a Custom Edition player's its client's
round trip, any other's the game's (the host's own players, and any not
known yet: 0) */
static void send_pings(
	struct ce_client *client)
{
	struct ce_ping pings[CE_PING_ENTRIES];
	int count = 0;
	int slot;

	if (client->peer == NONE)
		return;
	for (slot = 0; slot < client->roster_count && count < CE_PING_ENTRIES; slot++)
	{
		long player_index = client->roster_players[slot];
		long ping;

		if (player_index == NONE || !datum_try_and_get(player_data, player_index))
			continue;
		ping = server_ce_player_ping(player_index);
		if (ping == NONE)
			ping = distributed_player_ping((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index));
		pings[count].player = slot;
		pings[count].ping = ping == NONE || ping < 0 ? 0 : (unsigned int)ping;
		count++;
	}
	ce_transport_set_pings(client->peer, pings, count);
	client->pings_tick = game_time_get();
}

void server_ce_update(
	void)
{
	struct ce_event event;
	struct dedicated_status status;
	static long last_tick = NONE;
	short index;

	if (!ce.configured)
	{
		long number;

		ce.configured = TRUE;
		for (number = 0; number <= NETWORK_OBJECTS; number++)
		{
			ce.objects[number] = NONE;
			ce.object_definitions[number] = NONE;
		}
		ce.random_seed = (unsigned int)rand();
	}
	ce.enabled = server_gamespy_enabled() && server_gamespy_joins();
	if (!ce.enabled)
	{
		/* (joins turned off: the transport closed its connections, so their
		players go too) */
		for (index = 0; index < CE_CLIENTS; index++)
		{
			if (ce.clients[index].active)
				leave_client(&ce.clients[index]);
		}
		ce.waiting_count = 0;
		return;
	}
	while (ce_transport_next_event(&event))
	{
		struct ce_client *client = client_for_peer(event.peer);

		switch (event.type)
		{
		case CE_EVENT_JOIN:
			if (!join(&event) && ce.waiting_count < CE_GAME_PLAYERS)
			{
				ce.waiting[ce.waiting_count] = event;
				ce.waiting_time[ce.waiting_count] = system_milliseconds();
				ce.waiting_count++;
			}
			break;
		case CE_EVENT_LOADED:
			if (client)
			{
				client->loaded = TRUE;
				if (!client->joined_time)
					client->joined_time = system_milliseconds() ? system_milliseconds() : 1;
			}
			break;
		case CE_EVENT_LEFT:
			/* (a client told to reconnect closes its connection: its machine
			waits for its new one) */
			if (client && client->phase == CE_PHASE_RECONNECTING)
				client->peer = NONE;
			else
				leave(event.peer);
			break;
		}
	}
	/* (joins waiting for a game or a seat: tried again, for as long as a
	client waits for its answer; then refused) */
	for (index = 0; index < ce.waiting_count; index++)
	{
		boolean answered = join(&ce.waiting[index]);

		if (!answered && system_milliseconds() - ce.waiting_time[index] > JOIN_WAIT_MILLISECONDS)
		{
			struct ce_client *reserved = client_for_peer(ce.waiting[index].peer);

			ce_transport_refuse(ce.waiting[index].peer, CE_REJECT_FULL);
			error(_error_silent, "ce: a Custom Edition player was turned away: no game started in time");
			if (reserved && reserved->phase == CE_PHASE_LOBBY)
				leave_client(reserved);
			answered = TRUE;
		}
		if (answered)
		{
			ce.waiting[index] = ce.waiting[ce.waiting_count - 1];
			ce.waiting_time[index] = ce.waiting_time[ce.waiting_count - 1];
			ce.waiting_count--;
			index--;
		}
	}
	dedicated_server_get_status(&status);
	/* (between games a client that connects is told to hold up, as Custom
	Edition's own server tells it) */
	{
		/* (but not a client told to reconnect, back from its address: the
		next game is its, even if the game ends while it reconnects) */
		unsigned long returning[CE_CLIENTS];
		int count = 0;

		for (index = 0; index < CE_CLIENTS; index++)
		{
			if (ce.clients[index].active && ce.clients[index].phase == CE_PHASE_RECONNECTING)
				returning[count++] = ce.clients[index].address;
		}
		ce_transport_set_hold_up(status.state != _dedicated_state_in_game && status.state != _dedicated_state_lobby,
			returning, count);
	}
	/* (a new game: its objects' wire numbers start over) */
	if (status.state != _dedicated_state_in_game)
		ce.between_games = TRUE;
	else if (ce.between_games && game_engine_postgame_mode() == 0)
	{
		long number;

		for (number = 0; number <= NETWORK_OBJECTS; number++)
		{
			ce.objects[number] = NONE;
			ce.object_definitions[number] = NONE;
		}
		ce.between_games = FALSE;
		/* (and its random number, one a game) */
		ce.random_seed = (unsigned int)rand();
	}
	/* (the game's end, and on to the next game) */
	for (index = 0; index < CE_CLIENTS; index++)
	{
		if (ce.clients[index].active)
			between_games(&ce.clients[index], &status);
	}
	/* (each player's rcon requests: the server's scripts', script_rcon.c) */
	for (index = 0; index < CE_CLIENTS; index++)
	{
		struct ce_client *client = &ce.clients[index];
		char password[CE_RCON_PASSWORD_SIZE + 1], command[CE_RCON_COMMAND_SIZE + 1];

		while (client->active && client->machine_index != NONE && ce_transport_next_rcon(client->peer, password,
			(int)sizeof(password), command, (int)sizeof(command)))
		{
			script_rcon_command(client->machine_index, password, command);
		}
	}
	if (status.state != _dedicated_state_in_game)
	{
		last_tick = NONE;
		return;
	}
	if (game_time_get() == last_tick)
		return;
	last_tick = game_time_get();
	items_kept();
	ce.roster_signature = roster_signature();
	for (index = 0; index < CE_CLIENTS; index++)
	{
		struct ce_client *client = &ce.clients[index];

		/* (and through the moments before the scores, as the game plays on) */
		/* (the welcome line, once, a minute into its first game: by then
		its player has looked around, and the line isn't lost in the
		join's own messages) */
		if (client->active && client->loaded && client->phase == CE_PHASE_PLAYING && !client->welcomed &&
			client->joined_time && system_milliseconds() - client->joined_time >= WELCOME_DELAY_MILLISECONDS)
		{
			char const *welcome = server_ce_line_for_join();

			if (welcome[0])
				send_chat(client, welcome);
			client->welcomed = TRUE;
		}
		if (client->active && client->loaded && (client->phase == CE_PHASE_PLAYING ||
			(client->phase == CE_PHASE_ENDED && game_engine_postgame_mode() != 0)))
		{
			update_client(client);
			if (client->pings_tick == 0 || game_time_get() - client->pings_tick >= PING_TICKS ||
				game_time_get() < client->pings_tick)
			{
				send_pings(client);
			}
		}
	}
}

/* the weapon, grenade and zoom a client chose, onto its player's action
(which holds the game's own choices): the weapon and zoom only as they
change, so the game's own changes (a weapon readied as it is picked up,
a swap, a new unit's first weapon) aren't pulled back by a choice the
client made before them. The wire's values: weapon 0-3, grenade 0 frag
and 1 plasma (as the client's HUD shows them), zoom the level; all bits
set is none */
static void server_ce_choices(
	struct ce_client *client,
	long player_index,
	struct ce_client_update const *update,
	struct player_action *action)
{
	long unit_index = player_index == NONE ? NONE : player_get(player_index)->unit_index;
	struct unit_datum *unit;

	if (unit_index == NONE)
	{
		client->chosen_unit = NONE;
		return;
	}
	/* (a new unit: what the client chose for the last one is not given
	again; only what it chooses next) */
	if (client->chosen_unit != unit_index)
	{
		client->chosen_unit = unit_index;
		client->chosen_weapon = update->weapon;
		client->chosen_zoom = update->zoom;
		client->pending_zoom = NONE;
		return;
	}
	unit = unit_get(unit_index);
	if (update->weapon != client->chosen_weapon)
	{
		client->chosen_weapon = update->weapon;
		if (update->weapon < MAXIMUM_WEAPONS_PER_UNIT && unit_inventory_get_weapon(unit_index, (short)update->weapon) != NONE)
		{
			action->desired_weapon_index = (short)update->weapon;
			action->desired_zoom_level = NONE;
		}
	}
	if (update->zoom != client->chosen_zoom)
	{
		client->chosen_zoom = update->zoom;
		client->pending_zoom = update->zoom;
	}
	/* (given once the weapon it is for is in hand: one asked during a
	switch waits for the switch, else the old weapon's levels would cap it) */
	if (client->pending_zoom != NONE && unit->unit.current_weapon_index == unit->unit.desired_weapon_index &&
		action->desired_weapon_index == unit->unit.current_weapon_index)
	{
		long weapon_index = unit_inventory_get_weapon(unit_index, unit->unit.current_weapon_index);
		short levels = weapon_index == NONE ? 0 :
			weapon_definition_get(weapon_get(weapon_index)->definition_index)->weapon.zoom_level_count;

		/* (a level the weapon has, else none: a level past them would
		count as zoomed for aim assist) */
		action->desired_zoom_level = client->pending_zoom < levels ? (short)client->pending_zoom : NONE;
		client->pending_zoom = NONE;
	}
	/* (the grenade, always: the client's HUD shows its own choice from the
	start, and the game changes it only when one type runs out, which the
	client follows. A type it has none of is left to the game) */
	if (update->grenade < NUMBER_OF_UNIT_GRENADE_TYPES && unit->unit.grenade_counts[update->grenade] > 0)
		action->desired_grenade_index = (short)update->grenade;
}

/* the weapon, grenade and zoom the game holds for the player between its
client's choices, kept as player_control.c keeps a local player's: none
for a new unit; the unit's own weapon when none is held, or the held one is
gone (the next one if neither), a weapon that must be readied (a flag, a
ball) taken at once, and the unit's grenade (or the next) when none is
left of the one held */
static void game_choices(
	struct ce_client *client,
	long unit_index)
{
	struct unit_datum *unit;
	short must_be_readied_weapon;

	if (unit_index != client->choice_unit)
	{
		client->choice_unit = unit_index;
		client->weapon_choice = NONE;
		client->grenade_choice = NONE;
		client->zoom_choice = NONE;
	}
	if (unit_index == NONE)
		return;
	unit = unit_get(unit_index);
	if (client->weapon_choice == NONE || unit_inventory_get_weapon(unit_index, client->weapon_choice) == NONE)
		client->weapon_choice = unit->unit.desired_weapon_index;
	if (client->weapon_choice == NONE || unit_inventory_get_weapon(unit_index, client->weapon_choice) == NONE)
	{
		client->weapon_choice = unit_inventory_next_weapon(unit_index, client->weapon_choice, FALSE);
		client->zoom_choice = NONE;
	}
	must_be_readied_weapon = unit_inventory_get_must_be_readied_weapon(unit_index);
	if (must_be_readied_weapon != NONE && client->weapon_choice != must_be_readied_weapon)
	{
		client->weapon_choice = must_be_readied_weapon;
		client->zoom_choice = NONE;
	}
	if (client->grenade_choice == NONE || !unit_get_grenade_count(unit_index, client->grenade_choice))
		client->grenade_choice = unit->unit.desired_grenade_index;
	if (client->grenade_choice == NONE || !unit_get_grenade_count(unit_index, client->grenade_choice))
		client->grenade_choice = unit_inventory_next_grenade(unit_index, client->grenade_choice, 1);
}

/* the player's action this update, from its client's updates: each plays
for its tick count, in order (one that fell behind caught up); with none
yet, or none read (its client between connections), still */
static void client_action(
	struct ce_client *client,
	long player_index,
	boolean read_updates,
	struct player_action *action)
{
	struct ce_client_update update;
	long unit_index = player_get(player_index)->unit_index;
	float forward, left;

	game_choices(client, unit_index);
	csmemset(action, 0, sizeof(*action));
	action->desired_weapon_index = client->weapon_choice;
	action->desired_grenade_index = client->grenade_choice;
	action->desired_zoom_level = client->zoom_choice;
	if (!read_updates)
		return;
	if (client->ticks_left > 0)
		client->ticks_left--;
	if (client->ticks_left > 0 && ce_transport_pending_updates(client->peer) > CAUGHT_UP_UPDATES)
		client->ticks_left = 0;
	if (client->ticks_left <= 0 && ce_transport_next_update(client->peer, &update))
	{
		/* (its actions changed: it is not away) */
		if (!client->have_current || update.control_flags != client->current.control_flags ||
			update.throttle != client->current.throttle || update.yaw != client->current.yaw ||
			update.pitch != client->current.pitch || update.primary_trigger != client->current.primary_trigger ||
			update.weapon != client->current.weapon || update.grenade != client->current.grenade ||
			update.zoom != client->current.zoom)
		{
			client->input_time = system_milliseconds() ? system_milliseconds() : 1;
		}
		client->current = update;
		client->have_current = TRUE;
		client->ticks_left = update.ticks > 0 ? update.ticks : 1;
		/* (where its biped is now, before this tick moves it: where the
		update begins) */
		client->have_start = FALSE;
		if (unit_index != NONE)
		{
			struct object_datum *object = object_get(unit_index);

			client->start_vehicle = object->object.parent_object_index;
			if (client->start_vehicle != NONE)
				vehicle_motion(client->start_vehicle, &client->start_motion);
			client->start_position[0] = object->object.position.x;
			client->start_position[1] = object->object.position.y;
			client->start_position[2] = object->object.position.z;
			client->start_update_id = update.update_id;
			client->have_start = TRUE;
		}
	}
	/* (no actions yet: still, with the game's own weapon choices) */
	if (!client->have_current)
		return;
	update = client->current;
	ce_throttle(update.throttle, &forward, &left);
	action->control_flags = update.control_flags;
	action->desired_facing.yaw = update.yaw;
	action->desired_facing.pitch = update.pitch;
	action->throttle.i = forward;
	action->throttle.j = left;
	action->primary_trigger = update.primary_trigger ? 1.0f : 0.0f;
	server_ce_choices(client, player_index, &update, action);
	/* (the choices given, held from now on, as player_control.c keeps a
	local player's) */
	client->weapon_choice = action->desired_weapon_index;
	client->grenade_choice = action->desired_grenade_index;
	client->zoom_choice = action->desired_zoom_level;
}

void server_ce_take_actions(
	long update_number)
{
	short index;

	if (!ce.enabled)
		return;
	for (index = 0; index < CE_CLIENTS; index++)
	{
		struct ce_client *client = &ce.clients[index];
		long player_index = client_player(client);
		struct player_action action;
		unsigned short control_flags;

		if (player_index == NONE)
			continue;
		/* (its updates read only while it plays: in the lobby, or between
		connections, its player stands still) */
		client_action(client, player_index,
			client->peer != NONE && (client->phase == CE_PHASE_PLAYING || client->phase == CE_PHASE_ENDED), &action);
		control_flags = (unsigned short)action.control_flags;
		/* (as a client machine's player's input comes in: this update's) */
		update_server_handle_distributed_input(player_index, update_number, &action, &control_flags, 1);
	}
}

/* the game's own weapon or zoom change for a player (player_control.c,
for a player not this machine's own): a Custom Edition player's held
choices follow it, as a local player's do */
static struct ce_client *client_of_player(
	long player_index)
{
	short index;

	for (index = 0; ce.enabled && player_index != NONE && index < CE_CLIENTS; index++)
	{
		if (ce.clients[index].active && client_player(&ce.clients[index]) == player_index)
			return &ce.clients[index];
	}
	return NULL;
}

void server_ce_set_desired_weapon(
	long player_index,
	short desired_weapon_index)
{
	struct ce_client *client = client_of_player(player_index);

	if (client)
		client->weapon_choice = desired_weapon_index;
}

void server_ce_unzoom(
	long player_index)
{
	struct ce_client *client = client_of_player(player_index);

	if (client)
		client->zoom_choice = NONE;
}

void server_ce_set_welcome(
	char const *text)
{
	/* (short: Custom Edition's chat doesn't wrap, and a 640-wide screen
	shows about 90 characters of a line) */
	static char const default_welcome[] = "Playing on Chupathingy: free, runs Halo PC and Xbox maps. chupathingy.org";

	snprintf(ce.welcome, sizeof(ce.welcome), "%s", text ? text : default_welcome);
	ce.welcome_set = TRUE;
	ce.welcome_chosen = text != NULL;
}

char const *server_ce_line_for_join(
	void)
{
	/* (welcome_everyone: the server's welcome, unless ce_welcome was set) */
	if (chat_host_welcome_everyone() && !ce.welcome_chosen)
		return chat_host_welcome();
	return server_ce_welcome();
}

char const *server_ce_welcome(
	void)
{
	if (!ce.welcome_set)
		server_ce_set_welcome(NULL);
	return ce.welcome;
}

int server_ce_say(
	char const *text)
{
	short index;
	int count = 0;

	for (index = 0; index < CE_CLIENTS; index++)
	{
		if (ce.clients[index].active && ce.clients[index].loaded)
		{
			send_chat(&ce.clients[index], text);
			count++;
		}
	}
	return count;
}

/* the Custom Edition client of this machine's and controller's player, if
one */
static struct ce_client *client_for_player(
	long machine_index,
	long controller_index)
{
	short index;

	if (!ce.enabled)
		return NULL;
	for (index = 0; index < CE_CLIENTS; index++)
	{
		struct ce_client *client = &ce.clients[index];

		if (client->active && client->machine_index != NONE && client->machine_index == machine_index &&
			controller_index == 0 && network_game_server_port_machine_is_virtual(machine_index))
		{
			return client;
		}
	}
	return NULL;
}

boolean server_ce_kick(
	long machine_index,
	long controller_index,
	unsigned long *address)
{
	struct ce_client *client = client_for_player(machine_index, controller_index);

	if (!client)
		return FALSE;
	if (address)
		*address = client->address;
	ce_transport_kick(client->peer, CE_REJECT_KICKED);
	leave(client->peer);
	return TRUE;
}

boolean server_ce_player(
	long machine_index,
	long controller_index,
	unsigned long *address)
{
	struct ce_client *client = client_for_player(machine_index, controller_index);

	if (client && address)
		*address = client->address;
	return client != NULL;
}

boolean server_ce_tell(
	long machine_index,
	long controller_index,
	char const *text)
{
	struct ce_client *client = client_for_player(machine_index, controller_index);

	if (!client || !client->loaded)
		return FALSE;
	send_chat(client, text);
	return TRUE;
}

boolean server_ce_rcon(
	long machine_index,
	long controller_index,
	char const *text)
{
	struct ce_client *client = client_for_player(machine_index, controller_index);
	struct ce_payload payload;
	unsigned char out[PAYLOAD_SIZE];

	if (!client)
		return FALSE;
	if (!client->loaded)
		return TRUE;
	ce_payload_begin(&payload, out, sizeof(out));
	ce_payload_put_rcon_response(&payload, text);
	ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
	return TRUE;
}

boolean server_ce_players_present(
	void)
{
	short index;

	for (index = 0; ce.enabled && index < CE_CLIENTS; index++)
	{
		if (ce.clients[index].active)
			return TRUE;
	}
	return FALSE;
}

/* a HUD message's number as Custom Edition has it: the game's own messages
are ours up to the time left (30); then Custom Edition has one more of its
own (31, "You were telefragged"), and a game type's messages start after
them (32, Capture the Flag's "Red Team 1 Blue Team 0"), where ours start at
30 (every one checked on a real client) */
enum
{
	FIRST_GAME_TYPE_MESSAGE = 30,
	CE_FIRST_GAME_TYPE_MESSAGE = 32,
};

static unsigned int ce_message_number(
	long message)
{
	if (message >= FIRST_GAME_TYPE_MESSAGE)
		return (unsigned int)(message - FIRST_GAME_TYPE_MESSAGE + CE_FIRST_GAME_TYPE_MESSAGE);
	return (unsigned int)message;
}

/* a message on a player's HUD (game_engine.c's game_show_score_one_player):
told to the player's Custom Edition client, as Custom Edition's own server
tells it */
void server_ce_multiplayer_message(
	long player_index,
	long message,
	long message_data)
{
	short index;

	/* (a game type a Custom Edition client is shown as Slayer (Bomb): its
	own messages would read as Slayer's there, "You scored" as "new
	target"; not told) */
	if (message >= FIRST_GAME_TYPE_MESSAGE &&
		(!game_engine || !engine_told(game_engine_get_variant()->game_engine_index)))
	{
		return;
	}
	for (index = 0; ce.enabled && index < CE_CLIENTS; index++)
	{
		struct ce_client *client = &ce.clients[index];
		struct ce_payload payload;
		unsigned char out[32];
		long data = message_data;

		if (!client->active || !client->loaded || client->phase != CE_PHASE_PLAYING ||
			client_player(client) != player_index)
		{
			continue;
		}
		/* (a player the message names (a killer, a carrier): its client
		knows the players of its roster by the handles it was told
		(player add), and may look the one named up without a check; one
		outside its roster: not told) */
		if (data != NONE && (data >> 16) != 0 && player_data && player_try_and_get(data) &&
			!network_player_number(client, data))
		{
			continue;
		}
		/* (the scores first: a capture's message shows them, "You scored
		1 to 0", from what its client has) */
		send_scores(client);
		ce_payload_begin(&payload, out, sizeof(out));
		ce_payload_put_hud_message(&payload, network_player_number(client, player_index), ce_message_number(message),
			(unsigned int)data);
		ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
	}
}

/* while the server shows a message (its sounds are its client's to play) */
void server_ce_showing_message(
	boolean showing)
{
	ce.showing_message = showing;
}

/* one of the game's multiplayer sounds (game_engine_multiplayer_sounds.c):
every Custom Edition client hears it, as Custom Edition's own server sends
it; but not one the server played for its own players' sake (a message's,
a respawn's countdown, a teleporter's, the game's end), which a client
plays itself */
void server_ce_multiplayer_sound(
	long sound_index)
{
	enum
	{
		/* (game_engine_multiplayer_sounds.c's) */
		SOUND_GAME_OVER = 0x01,
		SOUND_TELEPORTER_ACTIVATE = 0x1B,
		SOUND_COUNTDOWN_FOR_RESPAWN = 0x1D,
		SOUND_PLAYER_RESPAWN = 0x1F,
		SOUND_COUNTDOWN_TIMER_END = 0x2A,
	};
	short index;

	if (!ce.enabled || ce.showing_message || sound_index == SOUND_TELEPORTER_ACTIVATE ||
		sound_index == SOUND_COUNTDOWN_FOR_RESPAWN || sound_index == SOUND_PLAYER_RESPAWN)
	{
		return;
	}
	/* (the game's end: its client plays "game over" itself as it is told
	the game is over (between_games), and Custom Edition's own server sends
	no sound with it (research capture mc1-map-change: postgame modes 1 to
	3, game over and the scores' keep-alive, no sound); sent as well, it
	was heard twice) */
	if (sound_index == SOUND_GAME_OVER)
		return;
	/* (the ball's beep every five seconds its carrier holds it: its
	carrier's client counts the time and beeps itself, and Custom
	Edition's own server sends no such sound) */
	if (sound_index == SOUND_COUNTDOWN_TIMER_END && game_engine &&
		game_engine_get_variant()->game_engine_index == game_engine_oddball)
	{
		return;
	}
	for (index = 0; index < CE_CLIENTS; index++)
	{
		struct ce_client *client = &ce.clients[index];
		struct ce_payload payload;
		unsigned char out[16];

		if (!client->active || !client->loaded || client->phase != CE_PHASE_PLAYING)
			continue;
		ce_payload_begin(&payload, out, sizeof(out));
		ce_payload_put_multiplayer_sound(&payload, (unsigned int)sound_index);
		ce_transport_send(client->peer, out, ce_payload_end(&payload), TRUE);
	}
}

/* the host kicked or banned a Custom Edition player's machine (its
Moderation screen, a kick for cheating: network_server_manager.c): its
client let go, as sv_kick lets it go */
void server_ce_machine_dropped(
	long machine_index)
{
	struct ce_client *client = client_for_player(machine_index, 0);

	if (!client)
		return;
	if (client->peer != NONE)
		ce_transport_kick(client->peer, CE_REJECT_KICKED);
	leave_client(client);
}

void server_ce_status_flags(
	struct game_variant const *variant,
	struct game_variant_options const *options,
	char *player_flags,
	int size,
	unsigned long *game_flags)
{
	struct ce_game_settings settings;
	unsigned int flags;

	ce_game_settings_slayer(&settings);
	settings_from(&settings, variant, options);
	ce_status_flags(&settings, player_flags, size, &flags);
	*game_flags = flags;
}

unsigned long server_ce_input_time(
	long machine_index,
	long controller_index)
{
	struct ce_client *client = client_for_player(machine_index, controller_index);

	return client ? client->input_time : 0;
}

#endif
