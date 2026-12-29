/*
CE_MESSAGES.H

Halo Custom Edition 1.0.10's payloads (ce_messages.c): a bit stream of game
messages, each either a data packet (byte fields, the Xbox game's kind) or
a message delta (Custom Edition's own: fields of fixed bit widths). Used
by ce_transport.c; written from our own captures of Custom Edition 1.0.10's
client and dedicated server and from reading the retail binaries' behavior.

Built with the host's ABI: plain types only.
*/

#ifndef CE_MESSAGES_H
#define CE_MESSAGES_H

enum
{
	CE_GAME_PLAYERS = 16,
	CE_UNIVERSAL_FIELDS = 24,
	CE_ENGINE_VARIANT_SIZE = 56,

	/* data packet types (the game's message group) */
	CE_MESSAGE_NEW_CLIENT_CHALLENGE = 4,
	CE_MESSAGE_MACHINE_REJECTED = 6,
	CE_MESSAGE_BEGIN_GAME = 10,
	/* while the scores are shown, every 5 seconds */
	CE_MESSAGE_POSTGAME_KEEP_ALIVE = 13,
	CE_MESSAGE_JOIN_GAME_REQUEST = 14,
	CE_MESSAGE_MAP_IS_PRECACHED = 21,
	/* the game is over: the scores come up */
	CE_MESSAGE_GAME_OVER = 25,
	CE_MESSAGE_CLIENT_LOADED = 26,
	/* the next game is up: the client joins it again on its connection */
	CE_MESSAGE_RECONNECT = 33,

	/* message delta types */
	CE_DELTA_OBJECT_DELETE = 0,
	CE_DELTA_WEAPON_UPDATE = 3,
	CE_DELTA_BIPED_UPDATE = 4,
	CE_DELTA_VEHICLE_UPDATE = 5,
	CE_DELTA_PLAYER_SPAWN = 8,
	CE_DELTA_UNIT_EXIT = 9,
	CE_DELTA_ACTION_RESULT = 10,
	CE_DELTA_UNIT_KILLED = 12,
	CE_DELTA_CLIENT_UPDATE = 13,
	CE_DELTA_CHAT = 15,
	/* a weapon or equipment picked up: its HUD's note (the item's
	definition, a message offset and a quantity) */
	CE_DELTA_HUD_ADD_ITEM = 6,
	CE_DELTA_SLAYER_SCORES = 16,
	/* Capture the Flag's state: the flag swap timer, each team's score and
	the team with the flag (the definitions of Kornner Studios' OpenSauce,
	GPL-3.0, Halo1_CE.message_delta_definitions.xml) */
	CE_DELTA_CTF_UPDATE = 17,
	/* the other game types' states, each a run of 32-bit numbers (Kornner
	Studios' OpenSauce definitions, lengths checked against our captures of
	Custom Edition's server): Oddball each player's score, each team's and
	each player's ball, if any (16 each); King each team's score (16) and the
	hill; Race each team's laps, each player's first flag and laps' flags
	(16 each), a whole lap's flags and the rally flag */
	CE_DELTA_ODDBALL_UPDATE = 18,
	CE_DELTA_KING_UPDATE = 19,
	CE_DELTA_RACE_UPDATE = 20,
	CE_GAME_TYPE_VALUES = 50,
	CE_DELTA_PLAYER_STATISTICS = 21,
	/* the game's end, step by step (a 32-bit number: 1 the delay before
	the scores, 2 and 3 the scores coming up and shown) */
	CE_DELTA_POSTGAME_MODE = 22,
	/* a message on a player's HUD: the player, the game engine's message
	number and its data (another player's handle, a team, a time) */
	CE_DELTA_MULTIPLAYER_HUD_MESSAGE = 24,
	/* one of the game's multiplayer sounds (globals' list, by index) */
	CE_DELTA_MULTIPLAYER_SOUND = 25,
	/* a unit lets its weapon in hand go (a flag, a ball) */
	CE_DELTA_UNIT_DROP_CURRENT_WEAPON = 27,
	CE_DELTA_LOCAL_PLAYER_UPDATE = 35,
	CE_DELTA_LOCAL_VEHICLE_UPDATE = 36,
	CE_DELTA_REMOTE_PLAYER_ACTIONS = 37,
	CE_DELTA_REMOTE_PLAYER_POSITION = 39,
	CE_DELTA_REMOTE_VEHICLE_POSITION = 40,
	CE_DELTA_PLAYER_ADD = 7,
	CE_DELTA_VEHICLE_CREATE = 28,
	CE_DELTA_BIPED_CREATE = 29,
	CE_DELTA_EQUIPMENT_CREATE = 31,
	CE_DELTA_WEAPON_CREATE = 32,
	CE_DELTA_GAME_SETTINGS = 33,
	/* the client's word that it is there, about every 3 seconds */
	CE_DELTA_CLIENT_KEEP_ALIVE = 52,
	/* the server's, as often: up to 16 entries (an 8-bit and a 32-bit number) */
	CE_DELTA_SERVER_KEEP_ALIVE = 53,
	/* rcon: the client's request (a password and a command, 8-bit
	characters, a length first in the bits its longest needs: 8 and 64) and
	the server's response line (80 at most). Server scripts (SAPP's) and a
	player's Chimera scripts talk over them */
	CE_DELTA_RCON_REQUEST = 55,
	CE_DELTA_RCON_RESPONSE = 56,
	CE_RCON_PASSWORD_SIZE = 8,
	CE_RCON_COMMAND_SIZE = 64,
	CE_RCON_RESPONSE_SIZE = 80,
};

struct ce_network_player
{
	/* empty: no player in the slot */
	char name[13];
	int color;
	int icon;
	int machine;
	int controller;
	int team;
	int list_index;
};

/* the network game, as the game settings delta carries it */
struct ce_game_settings
{
	char name[65];
	int map_version;
	char map[129];
	char variant_name[25];
	int engine;
	/* the universal variant's fields in the wire's order (ce_messages.c) */
	unsigned int universal[CE_UNIVERSAL_FIELDS];
	unsigned char engine_variant[CE_ENGINE_VARIANT_SIZE];
	int variant_flags;
	int minimum_players;
	int maximum_players;
	int difficulty;
	int player_count;
	struct ce_network_player players[CE_GAME_PLAYERS];
	unsigned int random_seed;
	int games_played;
	int local_data;
};

/* an object's creation: the fields every kind starts with */
struct ce_object_create
{
	/* the object's tag: its datum handle in the map (salt 0xe174 + index) */
	unsigned int definition;
	/* 9 bits */
	int object;
	/* the owner team (a biped's: its player's team), 0xffff: none */
	int owner;
	/* 5 bits, 0: none */
	int player;
	/* 9 bits, 0: none */
	int parent;
	/* the two orientation vectors, each two 20-bit numbers */
	unsigned int forward[2];
	unsigned int up[2];
	float position[3];
};

struct ce_weapon_create
{
	struct ce_object_create object;
	unsigned int unknown_large;
	/* the first baseline number of its updates (Custom Edition's server:
	1 for a weapon made in a player's hands, 2 for one in the world) */
	int baseline;
	/* each magazine's rounds left (not loaded) */
	int ammunition[2];
	/* the weapon's age (a battery's use), 6 bits of 1 */
	int age;
	/* each magazine's rounds loaded */
	int magazine[2];
};

struct ce_biped_create
{
	struct ce_object_create object;
	float change_colors[12];
	int unknown_boolean;
	int unknown_6bits_a;
	/* the first baseline number of its updates (1) */
	int baseline;
	/* by type (0 frag, 1 plasma) */
	int grenades[2];
	/* its vitality (ce_body_bits, ce_shield_bits) */
	int body;
	int shield;
	int unknown_boolean_b;
};

/* a biped's state as it changes (what its player's HUD shows): the
object; a baseline number (8 bits, Custom Edition's server goes up from 2)
that the client keeps; grenades, body vitality in 3 bits of 1 and shield
vitality in 6 bits of 3 (ce_body_bits, ce_shield_bits). A client takes
the body vitality always, the shield only with apply_shield (Custom
Edition's server leaves it to the client's own damage) */
struct ce_biped_update
{
	int object;
	int baseline;
	int apply_shield;
	/* by type (0 frag, 1 plasma) */
	int grenades[2];
	int body;
	int shield;
	int unknown_boolean;
};

/* a weapon's place (in the world, or on its holder), rounds left in each
magazine and age (6 bits of 1), as it changes: a full update with the
next baseline number */
struct ce_weapon_update
{
	int object;
	int baseline;
	float position[3];
	int ammunition[2];
	int age;
};

/* a player's action as its client's game is to play it (players.h's
player_action_result, on the player's action object and seat): a weapon
pickup (weapon_pickup 1; result 7: added, 6: swapped for the one held,
named in dropped) or another action (weapon_pickup 0; 8: into a vehicle's
seat) */
struct ce_action_result
{
	int player;
	int weapon_pickup;
	int object;
	int result;
	int seat;
	int dropped;
};

/* a vehicle, still, with its weapons (made first, their parent this
vehicle), by object number (0: none); its first baseline number (1) */
struct ce_vehicle_create
{
	struct ce_object_create object;
	int weapons[4];
	int baseline;
};

/* a vehicle's place and motion (velocities per tick) */
struct ce_vehicle_motion
{
	float position[3];
	float velocity[3];
	float angular_velocity[3];
	unsigned int forward[2];
	unsigned int up[2];
};

/* a vehicle's place and motion, a full update with the next baseline
number, at the server's time in milliseconds (velocities in 31 bits a
component over the ranges the definitions give) */
struct ce_vehicle_update
{
	int object;
	int baseline;
	unsigned int time;
	int at_rest;
	struct ce_vehicle_motion motion;
};

/* a player's biped and weapons, by object index (0: none); its team (what
its client's HUD shows as its own team); the field names follow Kornner
Studios' OpenSauce (GPL-3.0) message delta definitions */
struct ce_player_spawn
{
	int player;
	int biped;
	unsigned int team;
	int unknown_object;
	int unknown_medium;
	int weapons[4];
	int unknown_mediums[3];
};

/* a client's actions (its update delta), as a unit's control: the fields
an update leaves out keep their last values */
struct ce_client_update
{
	int update_id;
	int ticks;
	/* the unit's control flags (units.h's bits) */
	unsigned int control_flags;
	float yaw;
	float pitch;
	/* 2 bits a direction: forward/back, then left/right (ce_messages.c) */
	int throttle;
	int primary_trigger;
	/* the weapon, grenade and zoom level it wants (3, 2 and 16 bits;
	all set: none) */
	int weapon;
	int grenade;
	int zoom;
};

/* another player's actions, as a client animates them */
struct ce_remote_actions
{
	int player;
	int update_id;
	int ticks;
	unsigned int control_flags;
	/* the facing, as the two 20-bit numbers of a direction (ce_direction) */
	unsigned int facing[2];
	int throttle;
	int primary_trigger;
	int weapon;
	int grenade;
};

/* a player's numbers, as the scoreboard and carnage report show them */
struct ce_player_statistics
{
	int kills[4];
	int assists[4];
	int betrayals;
	int deaths;
	int suicides;
	/* the game type's own (Capture the Flag, King, Oddball, Race) */
	int game_specific[3];
	int multiplayer_special;
	int flag;
	float speed_multiplier;
};

/* a chat line's kind: everyone, team, vehicle, or the server's (a server
line names no player: CE_CHAT_NO_PLAYER) */
enum
{
	CE_CHAT_ALL = 0,
	CE_CHAT_TEAM = 1,
	CE_CHAT_VEHICLE = 2,
	CE_CHAT_SERVER = 3,
	CE_CHAT_NO_PLAYER = 0xff,
	/* a line's characters, at most */
	CE_CHAT_SIZE = 255,
};

struct ce_payload
{
	unsigned char *data;
	int size;
	int position;
	int overflow;
};

/* a payload into out (size bytes) */
void ce_payload_begin(struct ce_payload *payload, unsigned char *out, int size);
/* a data packet (its bytes: version first, type last) */
void ce_payload_put_message(struct ce_payload *payload, const unsigned char *message, int length);
/* the game settings delta, in full */
void ce_payload_put_game_settings(struct ce_payload *payload, const struct ce_game_settings *settings);
/* a player in the game: its slot in the game settings' players, its datum
handle, its number on the wire (5 bits) and its team */
void ce_payload_put_player_add(struct ce_payload *payload, int list_index, unsigned int handle, int player, int team);
void ce_payload_put_weapon_create(struct ce_payload *payload, const struct ce_weapon_create *weapon);
void ce_payload_put_biped_create(struct ce_payload *payload, const struct ce_biped_create *biped);
/* equipment (grenades, powerups) in the world, still; its first baseline
number (2) */
void ce_payload_put_equipment_create(struct ce_payload *payload, const struct ce_object_create *equipment, int baseline);
void ce_payload_put_weapon_update(struct ce_payload *payload, const struct ce_weapon_update *update);
void ce_payload_put_action_result(struct ce_payload *payload, const struct ce_action_result *result);
void ce_payload_put_player_spawn(struct ce_payload *payload, const struct ce_player_spawn *spawn);
void ce_payload_put_vehicle_create(struct ce_payload *payload, const struct ce_vehicle_create *vehicle);
void ce_payload_put_vehicle_update(struct ce_payload *payload, const struct ce_vehicle_update *update);
/* a client's own player in a vehicle's seat, as ce_payload_put_local_player_update:
the vehicle (its object number) and its motion as that update began */
void ce_payload_put_local_vehicle_update(struct ce_payload *payload, int sequence, int update_id, int vehicle,
	const struct ce_vehicle_motion *motion);
/* another player driving a vehicle: the vehicle and its motion, in place
of the player's position */
void ce_payload_put_remote_vehicle_position(struct ce_payload *payload, int player, int update_id, int sequence,
	int vehicle, const struct ce_vehicle_motion *motion);
/* a unit out of its vehicle (its object number), as the retail client
plays it */
void ce_payload_put_unit_exit(struct ce_payload *payload, int unit, int flag);
void ce_payload_put_object_delete(struct ce_payload *payload, int object);
void ce_payload_put_biped_update(struct ce_payload *payload, const struct ce_biped_update *update);
/* a vitality as the biped messages carry it: body (0 to 1) in 3 bits,
shield (0 to 3, 1 full) in 6 */
int ce_body_bits(float vitality);
int ce_shield_bits(float vitality);
/* a client's own player: the last of its updates the server took (6 bits),
a sequence number (5 bits) and where its biped is (a client stops sending
updates once 64 go untaken) */
void ce_payload_put_local_player_update(struct ce_payload *payload, int sequence, int update_id,
	const float position[3]);
void ce_payload_put_remote_player_position(struct ce_payload *payload, int player, int update_id, int sequence,
	const float position[3]);
void ce_payload_put_remote_player_actions(struct ce_payload *payload, const struct ce_remote_actions *actions);
/* a unit killed (its object number), as Custom Edition's server tells a
death with no direction: the client plays the death itself and shows its
own player the respawn countdown (ticks) */
void ce_payload_put_unit_killed(struct ce_payload *payload, int object, int respawn_ticks);
/* a direction (unit vector) as the wire's two 20-bit numbers */
void ce_direction(const float vector[3], unsigned int out[2]);
/* the throttle's two numbers (forward, left) from its 4 bits */
void ce_throttle(int bits, float *forward, float *left);
/* client updates refused so far for a yaw or pitch that is not a usable number */
int ce_refused_facings(void);
/* the client updates in a payload, onto update (what they leave out stays):
how many were read */
int ce_payload_read_client_updates(const unsigned char *payload, int length, struct ce_client_update *update,
	void (*each)(void *context, const struct ce_client_update *update), void *context);
/* a client's rcon request: its password and command, printable ASCII
(anything else as '?'), each ended */
struct ce_rcon_request
{
	char password[CE_RCON_PASSWORD_SIZE + 1];
	char command[CE_RCON_COMMAND_SIZE + 1];
};
/* the same, and each rcon request in the payload to rcon (NULL: skipped) */
int ce_payload_read_client_messages(const unsigned char *payload, int length, struct ce_client_update *update,
	void (*each)(void *context, const struct ce_client_update *update),
	void (*rcon)(void *context, const struct ce_rcon_request *request), void *context);
/* an rcon response line (at most CE_RCON_RESPONSE_SIZE characters of it,
printable ASCII) */
void ce_payload_put_rcon_response(struct ce_payload *payload, const char *text);
/* a chat line (kind CE_CHAT_*, the player who said it or
CE_CHAT_NO_PLAYER), printable ASCII */
void ce_payload_put_chat(struct ce_payload *payload, int kind, int player, const char *text);
/* Slayer's scores: each player's (by absolute index) and each team's */
void ce_payload_put_slayer_scores(struct ce_payload *payload, const int players[CE_GAME_PLAYERS],
	const int teams[CE_GAME_PLAYERS]);
/* a player's numbers (its wire number, 5 bits), in full */
void ce_payload_put_player_statistics(struct ce_payload *payload, int player,
	const struct ce_player_statistics *statistics);
/* the server's keep-alive delta: one entry */
/* a player's ping as the server's keep-alive carries it: the player's
number in the client's roster (0 to 15) and milliseconds */
struct ce_ping
{
	int player;
	unsigned int ping;
};

enum
{
	CE_PING_ENTRIES = 16,
};

/* the server's keep-alive (53): each entry a player's ping, up to
CE_PING_ENTRIES (none: a single entry of player 0, ping 0) */
void ce_payload_put_server_keep_alive(struct ce_payload *payload, const struct ce_ping *pings, int count);
/* the payload's length in bytes (written in its first 11 bits), or 0 */
/* where the game is past its end (CE_DELTA_POSTGAME_MODE) */
/* a game type's state (CE_DELTA_ODDBALL_UPDATE, ...): its numbers in order */
void ce_payload_put_game_type_update(struct ce_payload *payload, int type, const unsigned int *values, int count);
/* Capture the Flag's state */
void ce_payload_put_ctf_update(struct ce_payload *payload, unsigned int flag_swap_timer, const int scores[2],
	int team_with_flag);
/* a HUD message for a player (its wire number) */
void ce_payload_put_hud_message(struct ce_payload *payload, int player, unsigned int message, unsigned int data);
void ce_payload_put_multiplayer_sound(struct ce_payload *payload, unsigned int sound);
/* a unit (its object number) lets the weapon (its object number) go */
void ce_payload_put_unit_drop_weapon(struct ce_payload *payload, int unit, int weapon, int immediate);
/* an item's note on its new holder's HUD */
void ce_payload_put_hud_add_item(struct ce_payload *payload, unsigned int definition, int offset, int quantity);
void ce_payload_put_postgame_mode(struct ce_payload *payload, int mode);
int ce_payload_end(struct ce_payload *payload);

/* a free-for-all Slayer game's settings, as Custom Edition's own server
sends them (name, map and players to fill in) */
void ce_game_settings_slayer(struct ce_game_settings *settings);

/* ---------- another player's place on a client's wire */

/* when to tell a client another player's place (messages 39 and 40), as
Custom Edition's own server does: every CE_PLACE_TICKS (a vehicle the player
drives: CE_PLACE_VEHICLE_TICKS), its actions told every tick in between; at
once for a new unit, one that got in or out or changed seats, and one moved
further in a tick than running or driving could (a teleporter, a move by a
command or script). Each player's sequence number steps once a place is told
(3 bits) */
enum
{
	CE_PLACE_TICKS = 30,
	CE_PLACE_VEHICLE_TICKS = 15,
};

struct ce_place_state
{
	int known;
	/* the place wanted at once (a new unit, seat, or a jump), until told */
	int forced;
	long told_tick;
	long unit;
	long parent;
	int seat;
	float last[3];
	int sequence;
};

void ce_place_reset(struct ce_place_state *state);
/* this tick's state of the player (its unit, the object it rides or NONE,
its seat, its place, whether it drives): 1 when its place is due */
int ce_place_due(struct ce_place_state *state, long tick, long unit, long parent, int seat, const float position[3],
	int driving);
/* its place told this tick (only once the payload carrying it was made) */
void ce_place_told(struct ce_place_state *state, long tick);
/* a game's settings as Custom Edition 1.0.10's servers put them in their
status replies, for its server list's Rules panel: player_flags ("<n>,<n>":
the universal settings, packed) and game_flags (the game type, 1 CTF to 5
Race, and its own settings, packed) */
void ce_status_flags(const struct ce_game_settings *settings, char *player_flags, int size, unsigned int *game_flags);

/* a weapon set in Custom Edition's numbers (Halo PC's: normal to human 0
to 9, then covenant, classic and heavy) from ours (game_engine.c's, which
has the Xbox's No Grenades at 10, before those three), and back. No
Grenades, which Custom Edition doesn't have, goes as normal; a number that
is none of them comes back as normal. In the header: the game's Custom
Edition client (ce_session.c) maps them too, without this file */
enum
{
	CE_WEAPON_SETS = 13,
	/* (game_engine.c's: No Grenades, the Xbox's, then Halo PC's covenant,
	classic and heavy) */
	CE_OUR_WEAPON_SET_NO_GRENADES = 10,
	CE_OUR_WEAPON_SET_HEAVY = 13,
};

static inline unsigned int ce_weapon_set_to_ce(long weapon_set)
{
	if (weapon_set < 0 || weapon_set > CE_OUR_WEAPON_SET_HEAVY || weapon_set == CE_OUR_WEAPON_SET_NO_GRENADES)
		return 0;
	return (unsigned int)(weapon_set < CE_OUR_WEAPON_SET_NO_GRENADES ? weapon_set : weapon_set - 1);
}

static inline long ce_weapon_set_from_ce(unsigned int weapon_set)
{
	if (weapon_set >= CE_WEAPON_SETS)
		return 0;
	return weapon_set < CE_OUR_WEAPON_SET_NO_GRENADES ? (long)weapon_set : (long)weapon_set + 1;
}

#endif
