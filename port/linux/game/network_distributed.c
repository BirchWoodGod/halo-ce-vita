/*
NETWORK_DISTRIBUTED.C

The distributed netcode's own messages (port/linux/NETCODE.md): the game's
"data" message kind (message header type 2, which the Xbox game never sent),
beside its packets, and handled here (network_*_message_handler.c).

The host decides; its clients predict their own players and show the
rest as the host has it:

- The game's objects (units, vehicles, weapons, equipment) are the host's,
  at the same datum index on every machine (network_objects.c): the host
  says which it has, where they are and what units carry.
- Every tick, a client sends the host its own players' input, each tick's
  buttons again with the next three ticks' (a press is lost only with four
  datagrams in a row), and the host takes each tick's buttons once. The
  host sends every client the other players' input as its tick ran it, the
  same way, and the clients drive those players with it
  (player_queues_new.c).
- Every tick, a client sends the host where its own players' units are (it
  predicts them from its own input); the host takes that as they are,
  within a tolerance, as later Halo engines do, at its next tick (on a
  moving elevator, only across: its own elevator takes them up and down).
- Every tick, the host sends every client every player's unit: which unit
  the player has, alive or not, the seat it rides, its shields and health
  (down, recharging, the damage they show), and where it is (dead: who
  killed it, which a client announces when its copy dies). A client binds,
  kills, seats and places its copies to match (it decides no deaths or
  spawns itself), and its own only when far off (a respawn, a teleport).
  Players far from a client's own, or out of their sight, are sent to it
  (their units and their input) less often, but at once when they come into
  sight, and their input every tick while their buttons change.
- Twice a second, and with every kill, the host sends the players'
  statistics (kills, deaths, ...) that changed, and once a second a few
  more round them all, which clients take as they are; a machine that has
  loaded, all of them.
- The host sends the game type's state (the scores, the flags, the balls
  and the hill) when it changes (looked at five times a second), once a
  second, and to a machine that has loaded, which clients take as it is
  (game_engine_write_network_state).
- Damage is the host's: a client reports its own players' hits, which the
  host checks and deals, and replays the damage the host deals for its
  effects (network_damage.c).

The unreliable messages of a tick to a machine go in as few datagrams (a
batch) as they fill, and each carries its tick (its header's game time):
one that arrives after a newer of its kind is dropped. Vectors travel in 16
bits a part, and a unit's state and a player's input only with the parts
that are not their defaults.

Players are named by their absolute index, which is the same on every
machine (their datum identifiers need not be).
*/

#include "cseries.h"
#include "mcc_cache.h"
#include "lua_scripting.h"
#include "cseries/errors.h"
#include "cache/cache_files.h"
#include "devices/devices.h"
#include "models/model_animation_definitions.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "game/game_modes.h" /* port: the game modes layer (docs/modes.md) */
#include "main/main.h"
#include "game/player_queues_new.h"
#include "networking/network_game_globals.h"
#include "objects/objects.h"
#include "objects/damage.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "units/units.h"
#include "units/biped_definitions.h"
#include "units/bipeds.h"
#include "network_coop.h"
#include "host_evidence.h"
#include "conduct_rules.h"
#include "ce_session.h"
#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)
/* (ce_replay.c) */
void ce_replay_check_tick(void);
#endif
#include "network_distributed.h"
#include "mcc_network_messages.h"
#include "net_monitor.h"
#include "latency_meter.h"
#include "network_rules.h"
#include "../include/delta.h" /* (the platform numbers, _delta_platform_xbox) */
#include "content_sha256.h"
#include "../src/delta_chat_bridge.h"
#include "networking/opence_wire.h"
#ifdef HALO_GAME_BROWSER
#include "../src/server_names.h"
/* (delta_peer_game.c's: a machine's verified accounts, device and handles
as a ban line's fields; 0 when it has none) */
int delta_peer_game_machine_identity_text(int machine_index, char *text, int size);
#endif
/* (the platform a Delta machine told, delta.h's _delta_platform_*: 0 none) */
int delta_peer_game_machine_platform(int machine_index);
#ifdef HALO_PORT_CHAT
#include "chat.h"
#endif
#include "mcc_network.h"
#include "mcc_script_effects.h"
#include "mcc_game_speed.h"
#include "mcc_object_names_network.h" /* port (Halo 2 mode, port/linux/game/halo2: h2_medals.c, h2_emblem_net.c - one line, so that the mode-off build's line numbers stay) */ HALO2(void h2_medals_network_send(boolean refresh); void h2_medals_network_send_all(long machine_index); void h2_medals_network_handle(void const *entries, short count, long machine_index); unsigned short h2_medals_network_entry_size(void); void h2_emblem_net_host_tick(void); void h2_emblem_net_client_tick(void); void h2_emblem_net_send_all(long machine_index); void h2_emblem_net_handle(void const *entries, short count, long machine_index); unsigned short h2_emblem_net_entry_size(void);)

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>

/* network_game_globals.c's and network_server_message_handler.c's */
boolean network_distributed_client_send(void *message, word size);
boolean network_distributed_client_send_reliably(void *message, word size);
boolean network_distributed_server_send_to_all_reliably(void *message, word size);
boolean network_distributed_server_send_to_machine(long machine_index, void *message, word size);
boolean network_distributed_server_send_to_machine_reliably(long machine_index, void *message, word size);
short network_distributed_server_machines(long *machine_indices, short maximum);
/* players.c's */
void network_player_attach_unit(long player_index, long unit_index);
void network_player_detach_unit(long player_index);
void network_player_show_pickup(long player_index, short kind, long definition_index, short count);
/* game_engine.c's */
long game_engine_write_network_state(byte *buffer, long size);
void game_engine_read_network_state(byte const *buffer, long size);
/* physics.c's (world units a tick, each tick) */
extern real global_gravity;
/* network_server_manager.c's, cseries_windows.c's, console.c's, p2p.c's */
void network_game_server_kick_machine(long machine_index, boolean kept_out);
unsigned long network_game_server_machine_address(long machine_index);
char const *network_game_server_machine_hardware_id(long machine_index);
void p2p_hardware_id_sanitize(char *destination, int size, const char *source);
void p2p_discord_sanitize(char *destination, int size, const char *source, int name);
void p2p_discord_identity(char *id, int id_size, char *name, int name_size);
unsigned long p2p_peer_endpoint_address(unsigned long virtual_address);
/* network_connection.c's, ui_widget.c's, port_config.c's, network_client_manager.c's */
boolean network_connection_last_read_was_unreliable(void);
boolean main_menu_is_active(void);
int config_boolean(char const *name);
long config_integer(char const *name);
unsigned int network_game_client_host_network_version(void);
/* (network_client_message_handler.c's: the project whose plain game the host plays, -1 none) */
int network_game_client_host_fork_get(void);
unsigned long system_milliseconds(void);
void console_warning(const char *format, ...);

/* the host: a client's game run faster than its clock (a speed hack, which
speeds up the machine's own clock: nothing on it can tell), found by its
ticks, which its messages are stamped with, going by faster than the
host's own clock's time, and ahead of the host's (a client's clock never
is: it starts at the host's, and only ever jumps forward to it, when it is
behind; a host that stalled has every client ahead, their ticks going by as
fast as time). Measured over each window this long (milliseconds)... */
#define CLIENT_CLOCK_WINDOW_MILLISECONDS 2000
/* ... faster than this many times as fast as time, and this many ticks
ahead of the host at its end: its players' predictions not taken (the
host's copies go as its own ticks have them) ... */
#define CLIENT_CLOCK_FAST_RATE 1.1f
/* ... an original Xbox's ticks by its own frames: a PAL console (50 Hz)
playing a 60 Hz game's tick timing runs exactly 60/50 as fast as time,
which is no hack (the Warthog build, 0.9.2c), so its rate is held against
the same margin over that: 1.2 times 1.1 */
#define CLIENT_CLOCK_XBOX_RATE (60.0f / 50.0f)
#define CLIENT_CLOCK_AHEAD_TICKS 15
/* ... and so many windows in a row, dropped */
#define CLIENT_CLOCK_FAST_WINDOWS 5
/* the longest notice's text (_distributed_message_notice) */
#define MAXIMUM_NOTICE_LENGTH 160
/* how far a datagram's tick may be from the latest a message from its
sender had, either way (distributed_sender_times): as long as a machine may
go silent before it is dropped */
#define DISTRIBUTED_TIME_WINDOW_TICKS (15 * TICKS_PER_SECOND)
typedef char distributed_time_window_assert[DISTRIBUTED_TIME_WINDOW_TICKS == NETWORK_RULES_TIME_WINDOW_TICKS ? 1 : -1];
/* a Discord user's id and name as kept, with their ends (p2p.h's
P2P_DISCORD_ID_SIZE and P2P_DISCORD_NAME_SIZE) */
#define DISCORD_ID_SIZE 24
#define DISCORD_NAME_SIZE 40
/* where the host logs the players it dropped for cheating, a line each */
#define CHEATERS_FILE "d:\\cheaters.txt"
/* ... and those it bans (by hand, and cheaters): their addresses refused */
#define BANS_FILE "d:\\bans.txt"

/* a client's Discord user, as told (_distributed_message_client_identity) */
struct distributed_client_identity
{
	char discord_id[DISCORD_ID_SIZE];
	char discord_name[DISCORD_NAME_SIZE];
};

enum
{
	STATISTICS_INTERVAL_TICKS = 15,
	/* the players' statistics sent unchanged once a second, round them all
	(the message is unreliable) */
	STATISTICS_REFRESH_TICKS = TICKS_PER_SECOND,
	STATISTICS_REFRESH_PLAYERS = 16,
	/* the game type's state looked at, and sent unchanged */
	GAME_STATE_INTERVAL_TICKS = 6,
	/* ... when it changes (reliably: no refresh), no more often than this
	(the king's and the ball's scores change every tick), but the game's end
	at once */
	GAME_STATE_MINIMUM_TICKS = 2 * GAME_STATE_INTERVAL_TICKS,
	MAXIMUM_GAME_STATE_SIZE = 0xF00,
	MAXIMUM_STATISTICS_PER_MESSAGE = 64,
	/* the players' pings sent, for the scoreboard */
	PING_INTERVAL_TICKS = 2 * TICKS_PER_SECOND,
	MAXIMUM_PINGS_PER_MESSAGE = 128,
	/* a ping not known */
	UNKNOWN_PING = 0xFFFF,
	MAXIMUM_PICKUPS_PER_TICK = 64,
	/* ticks a client's own player may ride where the host says it does not
	(or the other way round) before it is put where the host has it: its
	own prediction reaches the host and comes back in about a round trip */
	SEAT_DISAGREEMENT_TICKS = 15,
	/* how long a client waits for a player's killing blow once the host's
	states say the player died, before the unit dies without it (an
	actor's waits as long: network_objects.c) */
	DEATH_BLOW_WAIT_TICKS = TICKS_PER_SECOND / 2,
	/* the machines, and the host: a client's messages' sender */
	MAXIMUM_SENDERS = HALO_PORT_MAXIMUM_NETWORK_MACHINES + 1,
	HOST_SENDER = HALO_PORT_MAXIMUM_NETWORK_MACHINES,
	/* a round trip before one is measured, and the longest taken (ticks) */
	DEFAULT_ROUND_TRIP_TICKS = 6,
	MAXIMUM_ROUND_TRIP_TICKS = 60,
	/* ... and beyond it, the ticks a client's own player may ride otherwise
	than the host has it */
	SEAT_DISAGREEMENT_SLACK_TICKS = 6,
	/* a client: where its own players' units were, the last ticks (a power
	of two, more than the longest round trip) */
	OWN_POSITION_TICKS = 64,
	/* the host: the ticks after it took a client's player's position that it
	still tells the client which of its ticks it has them at */
	PREDICTION_ECHO_TICKS = 3,
	/* ... and the client's ticks it takes as run since the anchor beyond
	the host's (its messages delayed, then bunched) */
	PREDICTION_JITTER_TICKS = 6,
	/* ... and the most of a client's round trip it takes a client's player
	in the air to be ahead of its copy by (distributed_on_foot_ceiling) */
	PREDICTION_CEILING_LEAD_TICKS = 15,
	/* ... how long it measures predictions from one it took, the anchor,
	before it takes a newer as the anchor (the jitter and the blend granted
	once a second, not once a tick) */
	PREDICTION_ANCHOR_TICKS = TICKS_PER_SECOND,
	/* ... and how long it remembers how fast its own copy of a client's
	player went (an anchor's second, and the client's round trip: a client
	learns of an explosion that throws its player a round trip late) */
	PREDICTION_SPEED_TICKS = PREDICTION_ANCHOR_TICKS + MAXIMUM_ROUND_TRIP_TICKS,
};

/* struct distributed_unit_state flags */
enum
{
	/* the player has a unit that is alive */
	_distributed_unit_alive_bit = 0,
	/* ... and not riding (its position is its own) */
	_distributed_unit_placed_bit,
	/* (dead) how it died: killed by a teammate, or by an empty vehicle */
	_distributed_unit_friendly_fire_bit,
	_distributed_unit_killed_by_vehicle_bit,
	/* (alive) its shields: down, charging, overcharging */
	_distributed_unit_shield_depleted_bit,
	_distributed_unit_shield_charging_bit,
	_distributed_unit_shield_over_charging_bit,
	/* (alive) the host has the unit where the client's own prediction had
	it at the tick in predicted_time */
	_distributed_unit_predicted_bit,
	/* (dead) killed by a biped that is no player's, an actor, in the place
	of a living player's first shield bit, as OpenCE's 1.1.1 has it: a
	build before ignores it, and says that the player died */
	_distributed_unit_killed_by_biped_bit = 4,
};

/* struct distributed_unit_state unit flags */
enum
{
	/* (alive) camouflaged, and doubly so */
	_distributed_unit_camouflaged_bit = 0,
	_distributed_unit_super_camouflaged_bit,
};

/* a unit state's parts on the wire: which of those that are not always
there it has (distributed_unit_state_write); one it has not is its default */
enum
{
	/* (alive) the vehicle it rides and the seat */
	_distributed_unit_part_riding_bit = 0,
	/* (alive, placed) its up, when not straight up */
	_distributed_unit_part_up_bit,
	/* (alive) the damage its shields and body show, when any */
	_distributed_unit_part_damage_bit,
	/* (alive) how long its powerups have left, when any */
	_distributed_unit_part_powerups_bit,
	/* (alive) its camouflage, when any */
	_distributed_unit_part_camouflage_bit,
	/* (dead) who killed it, when anyone */
	_distributed_unit_part_killer_bit,
};

/* world units: how far a client's own player's unit may be from the host's
before the host takes it no longer, and before the client is put where the
host has it (no further than that: between the two they would disagree for
good, the host's player somewhere its own is not) */
#define HOST_ACCEPT_TOLERANCE 3.5f
#define LOCAL_CORRECTION_TOLERANCE 3.0f
/* how fast a client's own player's unit moves at most (world units a tick) */
#define MAXIMUM_PREDICTED_SPEED 2.0f
/* ... on foot: this many times as fast as a player runs and jumps, or as
fast as the host's ticks threw its copy lately, whichever is more; and how
much further a tick than that it may be (world units a tick) */
#define PREDICTED_ON_FOOT_SPEED_SCALE 2.0f
#define PREDICTED_ON_FOOT_SPEED_MARGIN 0.05f
/* ... and how much higher than a jump takes it above where the host last
had it on the ground it may be (world units: steps climbed in the ticks a
prediction is late, where the host and the client have the ground) */
#define PREDICTED_RISE_TOLERANCE 1.0f

/* how far players are from a client's own (world units) before the host
sends them to it (their units and their input) every second tick, every
third, and every fourth; one no cluster of the client's players' can see
(the map's potentially visible set), or dead, every sixth. The set errs on
the side of seeing: a player comes into view in it before any line of sight
does, and is sent at once when they do, as a player whose buttons have
changed in the ticks their input carries is sent every tick. A player a client's player
aims near is sent at least every second tick, and every tick through a
scope (a sniper sees a far player as well as a near one, as Ares does).
(Cosines of the half angles.) */
#define NEAR_PLAYER_DISTANCE 25.0f
#define MIDDLE_PLAYER_DISTANCE 60.0f
#define FAR_PLAYER_DISTANCE 120.0f
#define AIMED_AT_COSINE 0.819f /* 35 degrees: on the screen */
#define SCOPED_AT_COSINE 0.940f /* 20 degrees: in a scope's view, and round it */
enum
{
	HIDDEN_PLAYER_PERIOD_TICKS = 6,
};

/* shields, health and the damage they show in 16 bits: 0 to 4 */
#define VITALITY_SCALE 16384.0f

/* a player's unit, as this machine has it (its bytes on the wire are fewer:
distributed_unit_state_write) */
struct distributed_unit_state
{
	byte player_index;
	byte flags;
	/* (dead) the player who killed it, NO_PLAYER for none */
	byte killing_player_index;
	byte unit_flags;
	/* the player's unit (the host's), NONE for none */
	long unit_index;
	/* the vehicle it rides and its seat, NONE for none */
	long vehicle_index;
	short seat_index;
	/* how camouflaged the unit is, of 255 */
	byte active_camouflage;
	byte pad;
	real_point3d position;
	struct distributed_vector velocity;
	struct distributed_vector forward;
	struct distributed_vector up;
	/* (_distributed_unit_predicted_bit) the client's tick, its low 16 bits */
	short predicted_time;
	/* (VITALITY_SCALE) */
	word body_vitality;
	word shield_vitality;
	/* what the shields' and the HUD's effects show */
	word current_body_damage;
	word recent_body_damage;
	word current_shield_damage;
	word recent_shield_damage;
	/* the player's powerups: how long each has left */
	short powerup_durations[NUMBER_OF_PLAYER_POWERUPS];
};

/* a client's player's input at one of its ticks, with the buttons of the
ticks before it */
struct distributed_player_input
{
	byte player_index;
	/* co-op: the structure BSP the client has loaded */
	byte structure_bsp_index;
	/* network co-op: 1 if this player plays without friendly fire between
	players, else 0 (a client of this build sends 0; the host only records it) */
	byte coop_no_friendly_fire;
	byte pad;
	/* the client's tick */
	long tick;
	/* the latest host tick the client has had a message of (the host
	measures the round trip by it) */
	long host_time;
	struct player_action action;
	unsigned short control_flags[DISTRIBUTED_INPUT_HISTORY];
};

typedef char distributed_player_input_size_assert[
	sizeof(struct distributed_player_input) == 12 + 0x20 + 2 * DISTRIBUTED_INPUT_HISTORY ? 1 : -1];
typedef char distributed_player_input_action_offset_assert[
	offsetof(struct distributed_player_input, action) == 12 ? 1 : -1];
typedef char distributed_player_input_head_assert[
	offsetof(struct distributed_player_input, coop_no_friendly_fire) == 2 &&
	offsetof(struct distributed_player_input, tick) == 4 &&
	offsetof(struct distributed_player_input, host_time) == 8 &&
	NETWORK_RULES_INPUT_HEAD_SIZE == 12 && NETWORK_RULES_INPUT_SIZE == 52 ? 1 : -1];

/* a player's input as the host ran it, as this machine has it: the host's
update (the same for every player of a tick) goes once a message, and on
the wire the ticks' buttons before the latest only where they differ from
the tick after (distributed_relayed_action_write) */
struct distributed_relayed_action
{
	byte player_index;
	signed char desired_weapon_index;
	signed char desired_grenade_index;
	signed char desired_zoom_level;
	unsigned short control_flags[DISTRIBUTED_INPUT_HISTORY];
	/* of a turn */
	short yaw;
	short pitch;
	/* of 127, and 255 */
	signed char throttle_i;
	signed char throttle_j;
	byte primary_trigger;
};

/* a relayed action's parts on the wire: which of the ticks' buttons before
the latest it has (bit h - 1 for tick h), the others those of the tick
after */
typedef char distributed_relayed_action_parts_assert[DISTRIBUTED_INPUT_HISTORY - 1 <= 8 ? 1 : -1];

enum
{
	/* a unit state's bytes on the wire: its player, flags and parts, the
	most it has, and a relayed action's (past the update each message has
	first) */
	DISTRIBUTED_UNIT_STATE_MINIMUM_SIZE = 3,
	DISTRIBUTED_UNIT_STATE_MAXIMUM_SIZE = 3 + 4 + (4 + 2) + (12 + 3 * 6) + 2 + 2 * 2 + 4 * 2 +
		2 * NUMBER_OF_PLAYER_POWERUPS + 2 + 1,
	DISTRIBUTED_RELAYED_ACTION_MINIMUM_SIZE = 14,
	DISTRIBUTED_RELAYED_ACTION_MAXIMUM_SIZE = 14 + 2 * (DISTRIBUTED_INPUT_HISTORY - 1),
};

struct distributed_pickup
{
	byte player_index;
	byte kind;
	short count;
	long definition_index;
};

typedef char distributed_pickup_size_assert[sizeof(struct distributed_pickup) == 8 ? 1 : -1];
/* (its definition goes as its tag's key in Halo 2 and Halo 3 modes: halo2/h2_tag_map.c) */
typedef char distributed_pickup_definition_offset_assert[
	offsetof(struct distributed_pickup, definition_index) == H2_TAG_MAP_PICKUP_DEFINITION ? 1 : -1];

struct distributed_player_statistics
{
	short player_index;
	short pad;
	struct game_statistics statistics;
};

typedef char distributed_player_statistics_size_assert[
	sizeof(struct distributed_player_statistics) == 4 + sizeof(struct game_statistics) ? 1 : -1];

struct distributed_statistics_message
{
	struct distributed_message_header header;
	struct distributed_player_statistics players[MAXIMUM_STATISTICS_PER_MESSAGE];
};

/* a player's ping, in milliseconds (UNKNOWN_PING: not known) */
struct distributed_player_ping
{
	byte player_index;
	byte pad;
	word milliseconds;
};

typedef char distributed_player_ping_size_assert[sizeof(struct distributed_player_ping) == 4 ? 1 : -1];

struct distributed_pings_message
{
	struct distributed_message_header header;
	struct distributed_player_ping players[MAXIMUM_PINGS_PER_MESSAGE];
};

/* a batch's datagram: its header, then each message's size and its bytes
past its message header */
struct distributed_batch
{
	word size;
	/* (the messages in it, for the header's further bytes each has on a
	wire whose layout has them: distributed_batch_room) */
	word messages;
	byte data[DATAGRAM_MAXIMUM_SIZE];
};

/* what each message in a batch takes besides its entries: its size, and
its header but for its message header */
#define BATCH_MESSAGE_OVERHEAD \
	((word)(sizeof(word) + sizeof(struct distributed_message_header) - sizeof(message_header)))

/* messages of entries of a size of their own, to one machine (or the host),
each as long as the batch has room for (distributed_packer_add): nothing
else goes into that batch while it packs */
struct distributed_packer
{
	short sender;
	byte type;
	short count;
	/* the bytes every message has first (the relayed actions' update), and
	the bytes past the header so far, of room */
	word prefix_size;
	word size;
	word room;
	struct
	{
		struct distributed_message_header header;
		byte data[DATAGRAM_MAXIMUM_SIZE];
	} message;
};

/* ---------- globals */

static long distributed_last_sent_time = NONE;

/* the layout of the network version this game is played by (the host's
number, or the one this host announces: network_rules.h), for chupa-43a's
facts, which a signed table's row gives a version past the build's own:
the distributed header's further bytes and checkpoint epoch, a unit state's
further parts, the riders' ejection. Taken at each game's start and each
tick; a game of a version without them is played as it always was */
static struct network_rules_layout distributed_layout;
static boolean distributed_layout_valid = FALSE;
typedef char distributed_layout_kinds_assert[NETWORK_RULES_BATCH_KIND == _distributed_message_batch &&
	NETWORK_RULES_CLIENT_READY_KIND == _distributed_message_client_ready &&
	NETWORK_RULES_INVENTORIES_KIND == _distributed_message_inventories &&
	NETWORK_RULES_OBJECT_CHANGES_KIND == _distributed_message_object_changes &&
	NETWORK_RULES_OBJECTS_SYNCHRONIZED_KIND == _distributed_message_objects_synchronized ? 1 : -1];
static word distributed_kind_entry_size(byte type, boolean *uniform);
/* (network_rules_unit_state_length walks a record by these bits) */
typedef char distributed_unit_bits_assert[_distributed_unit_alive_bit == 0 && _distributed_unit_placed_bit == 1 &&
	_distributed_unit_predicted_bit == 7 && _distributed_unit_part_riding_bit == 0 &&
	_distributed_unit_part_up_bit == 1 && _distributed_unit_part_damage_bit == 2 &&
	_distributed_unit_part_powerups_bit == 3 && _distributed_unit_part_camouflage_bit == 4 &&
	_distributed_unit_part_killer_bit == 5 && NUMBER_OF_PLAYER_POWERUPS == 2 ? 1 : -1];
static void distributed_send_boundary(long machine_index);
static boolean distributed_held_back(byte type); HALO2(boolean h2_net_kind_held_back(int type); boolean h2_net_kind_known(int type); void h2_net_kind_sent(int type, int size); unsigned short h2_net_stamp_entry_size(void); void h2_net_stamp_send(long machine_index); void h2_net_stamp_handle(void const *entries, short count, long machine_index); void *h2_tag_map_out(void *message, word size); void const *h2_tag_map_in(void const *message, word size);) /* port (Halo 2 and Halo 3 modes' kinds: halo2/h2_net_kinds.c; their tags by name, halo2/h2_tag_map.c) */
static void distributed_checkpoint_reset(boolean keep_receive_times);
/* the checkpoint epoch: a host's own (counted up at each map and co-op
revert), a client's as the host's boundary message last said (0: none yet,
when it takes nothing of the host's) */
static uint32_t distributed_epoch = 0;
static uint8_t const distributed_no_parts[sizeof(((struct network_rules_layout *)0)->unit_part_size)] = { 0 };

/* how each player last died, by absolute index: the host's own, which it
sends its clients, and a client's copy of the host's */
static struct distributed_death
{
	boolean valid;
	/* the killer's absolute index, or NONE */
	short killing_player_index;
	boolean friendly_fire;
	boolean killed_by_vehicle;
	/* by a biped no player's (an actor): the host's word (a client may not
	have the one that did it) */
	boolean killed_by_biped;
	/* a client: when the host's states first said the player's living unit
	here was dead (NONE: not), to wait for the killing blow
	(DEATH_BLOW_WAIT_TICKS) */
	long dead_since;
} distributed_deaths[MAXIMUM_TRACKED_PLAYERS];
/* the host: a kill this tick, whose statistics the clients should have
with it */
static boolean distributed_statistics_due;
/* the host: what players on other machines picked up this tick */
static struct distributed_pickup distributed_pickups[MAXIMUM_PICKUPS_PER_TICK];
static short distributed_pickup_count;
/* a client: the ticks each of its own players has ridden other than as
the host has it */
static short distributed_seat_disagreements[MAXIMUM_TRACKED_PLAYERS];

/* the host: each client's player's latest prediction, taken at the next
tick, and the client's tick of the one taken last and when */
static struct
{
	boolean valid;
	long time;
	struct distributed_unit_state state;
	long taken_time;
	long taken_host_time;
} distributed_predictions[MAXIMUM_TRACKED_PLAYERS];
/* the host: the anchor, where it took each client's player to be (one
taken, a newer once a second: the next may be no further from it than the
player moves in the client's ticks since), at which of the client's ticks
and its own; and when it last took one, and where that left its unit */
static struct
{
	boolean valid;
	long unit_index;
	long time;
	long host_time;
	real_point3d position;
	long taken_host_time;
	real_point3d taken_host_position;
} distributed_accepted[MAXIMUM_TRACKED_PLAYERS];
/* ... what its own ticks did to its copy of each client's player's unit on
foot, beyond the client's word it took (an explosion's throw, a jump): how
fast they sent it, and how fast up, the most of this span of
PREDICTION_SPEED_TICKS and of the one before; the unit (NONE: none on
foot), the velocity it took (what its next tick started from) and whether
the unit was on the ground then; where it last had the unit on the ground
(or where it started: a new life, a ride's end, a teleporter) and the
highest it has had it since; and those speeds kept through a flight begun
while it had them (a throw's flight outlasting the span) */
static struct distributed_host_speed
{
	long time;
	real speeds[2];
	real rises[2];
	real flight_speed;
	real flight_rise;
	long unit_index;
	real_vector3d velocity;
	boolean grounded;
	real ground_height;
	real top_height;
	/* the last tick it had the unit on the ground (or where it started) */
	long ground_time;
} distributed_host_speeds[MAXIMUM_TRACKED_PLAYERS];
/* a client: where each of its own players' units was at its last ticks,
and how long the host takes to have them (ticks) */
static struct distributed_own_position
{
	long time;
	long unit_index;
	real_point3d position;
	/* the elevator the unit was in floor contact with (NONE: none) */
	long elevator_index;
} distributed_own_positions[MAXIMUM_LOCAL_PLAYERS][OWN_POSITION_TICKS];
static real distributed_own_round_trip;
/* the host: the players each machine had when it last told the host that it
had loaded (a machine new at its index has none of the old one's state) */
static long distributed_machine_players[HALO_PORT_MAXIMUM_NETWORK_MACHINES][MAXIMUM_LOCAL_PLAYERS];
/* (the host) the client machines that have said their ready this game: a
co-op revert's checkpoint boundary goes to each */
static boolean distributed_machine_ready[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
/* the host: what each player's unit was last sent as (a change goes to
every client at once) */
static struct
{
	byte flags;
	long unit_index;
	long vehicle_index;
	short seat_index;
} distributed_sent_units[MAXIMUM_TRACKED_PLAYERS];

/* the host: whether each client's players could see each player last tick
(one who comes into sight is sent at once) */
static boolean distributed_seen[HALO_PORT_MAXIMUM_NETWORK_MACHINES][MAXIMUM_TRACKED_PLAYERS];
/* the host: where each client's players were when last alive (a client
whose players are dead watches from there) */
static struct distributed_viewer
{
	boolean valid;
	short cluster_index;
	real_point3d position;
	real_vector3d aim;
} distributed_viewers[HALO_PORT_MAXIMUM_NETWORK_MACHINES][MAXIMUM_LOCAL_PLAYERS];
/* the host, this tick: every player's unit and input, what each client is
sent of each player (decided before the damage, which goes where the
players it hurt do), and the client each player is on (NONE for none: the
host's own) */
enum
{
	_distributed_send_state_bit = 0,
	_distributed_send_action_bit,
	/* the client's players can see the player (whether its state goes this
	tick or not): what hurts the player it is told of */
	_distributed_send_sees_bit,
};
static struct distributed_unit_state distributed_host_states[MAXIMUM_TRACKED_PLAYERS];
static struct distributed_relayed_action distributed_host_actions[MAXIMUM_TRACKED_PLAYERS];
static long distributed_host_update_number;
static byte distributed_sends[HALO_PORT_MAXIMUM_NETWORK_MACHINES][MAXIMUM_TRACKED_PLAYERS];
static long distributed_player_machines[MAXIMUM_TRACKED_PLAYERS];
/* the host: each player's statistics as last sent (only a change is sent,
and once a second a few players' whatever they are, round them all) */
static unsigned long distributed_sent_statistics[MAXIMUM_TRACKED_PLAYERS];
static short distributed_statistics_cursor;
/* the host: the game type's state as last sent (its checksum and its
leading postgame state), and when */
static unsigned long distributed_game_state_checksum;
static long distributed_game_state_postgame;
static long distributed_game_state_time;

/* the latest tick of each kind of unreliable message had from each sender
(a machine, or the host), NONE for none */
static long distributed_received_times[MAXIMUM_SENDERS][NUMBER_OF_DISTRIBUTED_MESSAGES];
/* the latest tick of any message had from each sender, NONE for none: a
datagram, which anyone can send as from another machine, is dropped when
its tick is further from it than DISTRIBUTED_TIME_WINDOW_TICKS (one stamped
far ahead would have every newer one of the sender's taken for stale, and
its clock for fast); a message over the sender's stream, which only it can
send, is taken whatever its tick, and moves it
(distributed_message_time_bounded) */
static long distributed_sender_times[MAXIMUM_SENDERS];
/* the host: each client machine's clock, measured (CLIENT_CLOCK_WINDOW_MILLISECONDS):
its latest tick, and its tick and the host's time as the window began
(NONE: none begun); how many windows in a row it went fast, and whether
the last did; and whether, since they began, a message that came over its
stream was that far ahead too (a datagram's source address is all that
says which machine sent it, and anyone can send one as from another's: a
machine is banned only on its stream's word, distributed_note_client_clock) */
/* the host: each client machine's Discord user, as it told it, the text
kept only of what is allowed (p2p_discord_sanitize) */
static struct distributed_client_identity distributed_client_identities[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
/* a client: its Discord user as last sent this game, and whether it was */
static struct distributed_client_identity distributed_sent_identity;
static boolean distributed_identity_sent;
static struct distributed_client_clock
{
	long latest_tick;
	long window_tick;
	unsigned long window_time;
	short fast_windows;
	boolean fast;
	boolean ahead_on_stream;
	/* (its datagrams' word logged, unverified, while they go on saying so) */
	boolean logged_unverified;
} distributed_client_clocks[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
/* the host: whether the message being handled came over its machine's
stream (network_distributed_handle_stream_message) */
static boolean distributed_handling_stream_message;
/* a client: the host's latest tick it has had a message of */
static long distributed_host_time = NONE;
/* ... and when (system_milliseconds) it last had one, for the ping meter;
heard is FALSE before the first of a game */
static struct
{
	boolean heard;
	unsigned long time;
} distributed_host_heard;
/* the host: each client's round trip, in ticks, and its jitter */
static struct
{
	boolean valid;
	real average;
	real deviation;
} distributed_round_trips[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
/* a client: each player's ping as the host last told it (UNKNOWN_PING: not
told) */
static word distributed_player_pings[MAXIMUM_TRACKED_PLAYERS];

/* the host: its clients' machines, found once a tick */
static struct
{
	boolean in_tick;
	boolean valid;
	short count;
	long indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
} distributed_machines;

/* the unreliable messages of this tick, a batch for each machine and one
for the host */
static struct distributed_batch distributed_batches[MAXIMUM_SENDERS];
/* (the largest messages, packed a machine at a time) */
static struct distributed_packer distributed_packer;

/* for the automated tests' reports (network_test.c) */
static struct
{
	long sent;
	long received;
	long corrections;
	/* (of them, this machine's own players': the host pulling a prediction
	back) */
	long own_corrections;
} distributed_statistics;

/* ---------- shared (network_distributed.h) */

void network_distributed_statistics(
	long *sent,
	long *received,
	long *corrections)
{
	*sent = distributed_statistics.sent;
	*received = distributed_statistics.received;
	*corrections = distributed_statistics.corrections;
}

void distributed_count_correction(
	int kind,
	real distance,
	boolean snap)
{
	distributed_statistics.corrections++;
	if (kind == _net_monitor_own_player || kind == _net_monitor_own_vehicle)
		distributed_statistics.own_corrections++;
	net_monitor_correction(kind, distance, snap);
}

boolean distributed_real_valid(
	real value)
{
	/* (NaN and the infinities less themselves are not 0) */
	return value - value == 0.0f;
}

boolean distributed_point_valid(
	real_point3d const *point,
	real bound)
{
	return fabsf(point->x) <= bound && fabsf(point->y) <= bound && fabsf(point->z) <= bound;
}

/* whether a tag index from the host really is a tag of that group */
boolean distributed_tag_of_group(
	long tag_index,
	unsigned long group_tag)
{
	struct tag_iterator iterator;
	long index;

	tag_iterator_new(&iterator, group_tag);
	while ((index = tag_iterator_next(&iterator)) != NONE)
	{
		if (index == tag_index)
			return TRUE;
	}

	return FALSE;
}

/* the graph's animation, if the graph tag and index are valid */
struct animation *distributed_graph_animation(
	long animation_graph_index,
	short animation_index)
{
	struct animation_graph *graph;

	if (!distributed_tag_of_group(animation_graph_index, ANIMATION_GRAPH_TAG))
		return NULL;
	graph = animation_graph_definition_get(animation_graph_index);
	if (animation_index < 0 || animation_index >= graph->animations.count)
		return NULL;

	return TAG_BLOCK_GET_ELEMENT(&graph->animations, animation_index, struct animation);
}

boolean distributed_object_index_valid(
	long object_index)
{
	return object_index != NONE && DATUM_INDEX_TO_IDENTIFIER(object_index) != 0;
}

boolean distributed_axes_make_valid(
	real_vector3d *forward,
	real_vector3d *up)
{
	real forward_length = (real)sqrt(forward->i * forward->i + forward->j * forward->j + forward->k * forward->k);
	real up_length = (real)sqrt(up->i * up->i + up->j * up->j + up->k * up->k);
	real dot;
	real length;

	if (!(forward_length > 0.5f && forward_length < 1.5f && up_length > 0.5f && up_length < 1.5f))
		return FALSE;
	forward->i /= forward_length;
	forward->j /= forward_length;
	forward->k /= forward_length;
	dot = (forward->i * up->i + forward->j * up->j + forward->k * up->k) / up_length;
	if (!(fabsf(dot) < 0.1f))
		return FALSE;
	/* (up square to forward) */
	up->i -= dot * up_length * forward->i;
	up->j -= dot * up_length * forward->j;
	up->k -= dot * up_length * forward->k;
	length = (real)sqrt(up->i * up->i + up->j * up->j + up->k * up->k);
	up->i /= length;
	up->j /= length;
	up->k /= length;
	return TRUE;
}

void distributed_vector_pack(
	real_vector3d const *vector,
	real scale,
	struct distributed_vector *result)
{
	real parts[3];
	short index;

	parts[0] = vector->i;
	parts[1] = vector->j;
	parts[2] = vector->k;
	for (index = 0; index < 3; index++)
	{
		real value = parts[index] * scale;

		value = value > 32767.0f ? 32767.0f : value < -32767.0f ? -32767.0f : value;
		parts[index] = (real)floor(value + 0.5f);
	}
	result->i = (short)parts[0];
	result->j = (short)parts[1];
	result->k = (short)parts[2];
}

void distributed_vector_unpack(
	struct distributed_vector const *vector,
	real scale,
	real_vector3d *result)
{
	result->i = (real)vector->i / scale;
	result->j = (real)vector->j / scale;
	result->k = (real)vector->k / scale;
}

word distributed_vitality_pack(
	real value)
{
	value *= VITALITY_SCALE;
	value = value > 65535.0f ? 65535.0f : value < 0.0f ? 0.0f : value;
	return (word)(long)floor(value + 0.5f);
}

real distributed_vitality_unpack(
	word value)
{
	return (real)value / VITALITY_SCALE;
}

short distributed_angle_pack(
	real angle)
{
	real turns = angle / (2.0f * _pi);

	turns -= (real)floor(turns);
	return (short)(word)((long)floor(turns * 65536.0f + 0.5f) & 0xFFFF);
}

real distributed_angle_unpack(
	short value,
	boolean signed_angle)
{
	real angle = (real)(word)value * (2.0f * _pi) / 65536.0f;

	if (signed_angle && angle >= _pi)
		angle -= 2.0f * _pi;
	return angle;
}

static void distributed_layout_refresh(
	void)
{
	short connection = game_connection();
	unsigned int version = NETWORK_RULES_VERSION_UNKNOWN;

	if (connection == _game_connection_network_client)
		version = network_game_client_host_network_version();
	else if (connection == _game_connection_network_server)
		version = (unsigned int)delta_legacy_announce();
	if (!distributed_layout_valid || distributed_layout.version != version)
	{
		network_rules_layout(version, &distributed_layout);
		distributed_layout_valid = TRUE;
		if (distributed_layout.header_extra)
		{
			error(_error_log, "network: version %u's layout: the header %d bytes longer%s, %s", version,
				distributed_layout.header_extra, distributed_layout.epoch_kind ? " with a checkpoint epoch" : "",
				connection == _game_connection_network_server ? "as this host" : "as the host's client");
		}
	}
}

static struct network_rules_layout const *distributed_wire_layout(
	void)
{
	if (!distributed_layout_valid)
		distributed_layout_refresh();
	return &distributed_layout;
}

/* port: MCC maps' messages (mcc_network_messages.h): a network game whose
layout has 43's settings record (two MCC digests after the local data) and
its checkpoint epochs */
boolean network_distributed_mcc_layout(
	void)
{
	short connection = game_connection();

	if (connection != _game_connection_network_client && connection != _game_connection_network_server)
		return FALSE;
	distributed_layout_refresh();
	/* (43's record: 64 bytes past 35's, the MCC digests, and an epoch) */
	return distributed_layout.settings_size >= NETWORK_RULES_SETTINGS_EXTENDED_SIZE + 64 && distributed_layout.epoch_kind;
}

boolean network_distributed_mcc_session(
	void)
{
	return mcc_cache_tags_loaded() && network_distributed_mcc_layout();
}

/* (an MCC message in an MCC game: chester's handlers, their checks as 43's
record says: mcc_network.c, mcc_object_names_network.c, mcc_game_speed.c) */
static void distributed_mcc_message(
	long machine_index,
	struct distributed_message_header const *header,
	void const *entries,
	word size)
{
	word body = (word)(size - sizeof(*header));

	/* (every one the host's, to its clients) */
	if (machine_index != NONE || game_connection() != _game_connection_network_client)
		return;
	switch (header->type)
	{
	case _distributed_message_mcc_grenades:
		if (header->count <= 64 && body >= header->count * mcc_network_inventory_entry_size())
			mcc_network_handle_inventories(entries, header->count);
		break;
	case _distributed_message_mcc_campaign:
		if (header->count == 1 && body >= mcc_network_campaign_entry_size())
			mcc_network_handle_campaign(entries, header->count);
		break;
	case _distributed_message_mcc_object_names:
		if (body >= header->count * mcc_object_names_entry_size())
			mcc_object_names_receive(entries, header->count, header->game_time);
		break;
	case _distributed_message_mcc_game_speed:
		/* (a clock command: the host's ordered stream alone, one entry) */
		if (!network_connection_last_read_was_unreliable() && header->count == 1 && body == sizeof(real))
			mcc_game_speed_receive(entries, header->count);
		break;
	default:
		/* (103 to 106: none of them taken here yet) */
		break;
	}
}

/* ---------- OpenCE's MCC package sharing (103 and 104), which this build
never does: a host's decline, a client's note (mcc_network_messages.h) */

#ifndef HALO_MCC
#include "../include/halo_port_features.h"
#endif
#if defined(HALO_MCC) && HALO_MCC
#include "mcc_share_rules.h"
#include "mcc_identity.h"
boolean network_distributed_server_send_to_machine_reliably(long machine_index, void *message, word size);
boolean network_game_server_map_share_machine(long machine_index, unsigned long *address);
boolean network_distributed_client_send_reliably(void *message, word size);

/* the game's layout for these, in the lobby too (where game_connection says
nothing yet, so distributed_wire_layout can't): the host's by the number it
announces, a client's by its host's */
static void distributed_mcc_share_layout(
	boolean hosting,
	struct network_rules_layout *layout)
{
	network_rules_layout(hosting ? (unsigned int)delta_legacy_announce() : network_game_client_host_network_version(),
		layout);
}

/* a message of ours (its header's 8 bytes then the body) as the game's wire
has it (the header's further bytes, the epoch) to the machine, or the host
(NONE), reliably: the size sent, 0 for none */
static int distributed_mcc_share_send(
	long machine_index,
	byte type,
	byte const *body,
	int body_size)
{
	struct network_rules_layout layout_buffer, *layout = &layout_buffer;
	byte message[sizeof(struct distributed_message_header) + MCC_ADMISSION_SIZE];
	byte wide[sizeof(message) + NETWORK_RULES_HEADER_EXTRA_LIMIT];
	int size = (int)sizeof(struct distributed_message_header) + body_size, wide_size;
	long game_time = game_in_progress() ? game_time_get() : 0;
	word header = 0;

	if (body_size < 0 || body_size > MCC_ADMISSION_SIZE)
		return 0;
	distributed_mcc_share_layout(machine_index != NONE, layout);
	/* (as map_share_wire.c builds one: the message header word in this
	machine's order, which the transport turns; the rest byte by byte,
	little-endian, the same on every machine) */
	build_message_header(&header, (word)size, 2, 0);
	csmemcpy(message, &header, sizeof(header));
	message[2] = type;
	message[3] = 1;
	message[4] = (byte)game_time;
	message[5] = (byte)(game_time >> 8);
	message[6] = (byte)(game_time >> 16);
	message[7] = (byte)(game_time >> 24);
	csmemcpy(message + sizeof(struct distributed_message_header), body, (size_t)body_size);
	wide_size = network_rules_header_expand(message, size, wide, (int)sizeof(wide), layout->header_extra,
		layout->epoch_kind != 0, distributed_epoch);
	if (!wide_size)
		return 0;
	if (machine_index == NONE)
		network_distributed_client_send_reliably(wide, (word)wide_size);
	else
		network_distributed_server_send_to_machine_reliably(machine_index, wide, (word)wide_size);
	return wide_size;
}

boolean network_distributed_mcc_share_message(
	long machine_index,
	void const *message,
	word size)
{
	struct network_rules_layout layout_buffer, *layout = &layout_buffer;
	byte const *bytes = (byte const *)message;
	byte narrow[sizeof(struct distributed_message_header) + MCC_SHARE_RESPONSE_SIZE + NETWORK_RULES_HEADER_EXTRA_LIMIT];
	byte reply[MCC_SHARE_RESPONSE_SIZE];
	uint32_t epoch;
	int narrow_size, body_size;
	/* (the caller's side: the host's handler names the machine, a client's
	says NONE) */
	boolean hosting = machine_index != NONE;

	if (size < sizeof(struct distributed_message_header) ||
		(bytes[2] != MCC_SHARE_REQUEST_KIND && bytes[2] != MCC_SHARE_RESPONSE_KIND))
	{
		return FALSE;
	}
	/* (a layout without MCC's messages: dropped unread, as every build of
	it drops them) */
	distributed_mcc_share_layout(hosting, layout);
	if (!layout->epoch_kind || size > sizeof(narrow))
		return TRUE;
	narrow_size = network_rules_header_strip(bytes, size, narrow, layout->header_extra, layout->epoch_kind != 0, 0, 0,
		&epoch);
	if (!narrow_size)
		return TRUE;
	body_size = narrow_size - (int)sizeof(struct distributed_message_header);
	if (!hosting)
	{
		/* (a client: an answer it never asked for, noted and dropped) */
		if (bytes[2] == MCC_SHARE_RESPONSE_KIND)
		{
			int result = mcc_share_answer_result(narrow + sizeof(struct distributed_message_header), (size_t)body_size);

			error(_error_silent, "mcc: the host sent an MCC package answer (OpenCE's 104, result %d, op %d): this build "
				"never asks for one, so it is dropped; a missing MCC map comes from the Workshop", result,
				body_size > 0 ? narrow[sizeof(struct distributed_message_header)] : -1);
		}
		return TRUE;
	}
	if (bytes[2] != MCC_SHARE_REQUEST_KIND)
		return TRUE;
	/* (the host: declined, said once a machine; so is one it can't read) */
	if (!mcc_share_decline(narrow + sizeof(struct distributed_message_header), (size_t)body_size, reply))
	{
		static long said_unread_machine = NONE;

		if (said_unread_machine != machine_index)
		{
			said_unread_machine = machine_index;
			error(_error_silent, "mcc: machine %ld sent an MCC package request (OpenCE's 103) this build can't read "
				"(#%d bytes): dropped", machine_index, body_size);
		}
		return TRUE;
	}
	if (distributed_mcc_share_send(machine_index, MCC_SHARE_RESPONSE_KIND, reply, MCC_SHARE_RESPONSE_SIZE))
	{
		static long said_machine = NONE;

		if (said_machine != machine_index)
		{
			said_machine = machine_index;
			error(_error_silent, "mcc: machine %ld asked for the MCC map package (OpenCE's 103, op %d): declined (104, "
				"sharing off); this build shares no MCC packages, its joiners get the Workshop", machine_index,
				reply[0]);
		}
	}
	return TRUE;
}

/* ---------- OpenCE's MCC admission hold (105): a client that has to check
its files against the host's MCC identity first asks the host to keep it
while it does (docs/mcc.md, "Joining a game with a Workshop map"). The
host's side: its answers, and the machine kept like one downloading the
map */

/* (milliseconds) the least between two answers to a machine */
#define ADMISSION_ANSWER_GAP 1000UL

static struct mcc_admission distributed_admissions[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
static unsigned long distributed_admission_answered[HALO_PORT_MAXIMUM_NETWORK_MACHINES];

static void distributed_admission_answer(
	long machine_index,
	uint32_t op,
	byte const *body)
{
	byte answer[MCC_ADMISSION_SIZE];
	unsigned long now = system_milliseconds();
	int index;

	if (distributed_admission_answered[machine_index] &&
		now - distributed_admission_answered[machine_index] < ADMISSION_ANSWER_GAP)
	{
		return;
	}
	distributed_admission_answered[machine_index] = now ? now : 1;
	/* (the op, then the client's generation and identity echoed) */
	csmemcpy(answer, body, MCC_ADMISSION_SIZE);
	for (index = 0; index < 4; index++)
		answer[index] = (byte)(op >> (8 * index));
	distributed_mcc_share_send(machine_index, MCC_ADMISSION_KIND, answer, MCC_ADMISSION_SIZE);
}

boolean network_distributed_mcc_admission_message(
	long machine_index,
	void const *message,
	word size)
{
	struct network_rules_layout layout;
	byte const *bytes = (byte const *)message;
	byte narrow[sizeof(struct distributed_message_header) + MCC_ADMISSION_SIZE + NETWORK_RULES_HEADER_EXTRA_LIMIT];
	byte host[MCC_ADMISSION_IDENTITY_SIZE];
	uint32_t epoch;
	unsigned long address = 0, now = system_milliseconds();
	int narrow_size, answer;
	boolean opened;

	if (size < sizeof(struct distributed_message_header) || bytes[2] != MCC_ADMISSION_KIND)
		return FALSE;
	/* (a layout without MCC's messages, a machine that isn't a joined
	client's, or a message of another shape: dropped unread) */
	distributed_mcc_share_layout(TRUE, &layout);
	if (!layout.epoch_kind || size > sizeof(narrow) || machine_index < 0 ||
		machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		!network_game_server_map_share_machine(machine_index, &address))
	{
		return TRUE;
	}
	narrow_size = network_rules_header_strip(bytes, size, narrow, layout.header_extra, TRUE, 0, 0, &epoch);
	if (narrow_size != (int)sizeof(struct distributed_message_header) + MCC_ADMISSION_SIZE || narrow[3] != 1)
		return TRUE;
	opened = distributed_admissions[machine_index].state == MCC_ADMISSION_PENDING &&
		distributed_admissions[machine_index].address == address;
	answer = mcc_admission_take(&distributed_admissions[machine_index], address,
		narrow + sizeof(struct distributed_message_header), MCC_ADMISSION_SIZE,
		mcc_identity_host_admission(host) ? host : NULL, now ? now : 1);
	if (answer < 0)
		return TRUE;
	if (!opened && distributed_admissions[machine_index].state == MCC_ADMISSION_PENDING)
	{
		error(_error_silent, "mcc: machine %ld checks its files for this game's MCC map (OpenCE's admission hold, "
			"105): kept while it does", machine_index);
	}
	if (answer)
		distributed_admission_answer(machine_index, (uint32_t)answer, narrow + sizeof(struct distributed_message_header));
	return TRUE;
}

boolean network_distributed_mcc_admission_holding(
	long machine_index)
{
	unsigned long address = 0;

	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		!network_game_server_map_share_machine(machine_index, &address))
	{
		return FALSE;
	}
	return mcc_admission_holding(&distributed_admissions[machine_index], address, system_milliseconds()) != 0;
}

boolean network_distributed_mcc_share_request(
	char const *level)
{
	byte request[MCC_SHARE_REQUEST_SIZE];
	struct network_rules_layout layout;
	size_t length = level ? strlen(level) : 0;

	/* (a client of a host of a version with MCC's messages, in the lobby
	or the game; never the host's own machine) */
	if (!global_network_game_client_get() || global_network_game_server_get() || !length ||
		length >= MCC_SHARE_LEVEL_SIZE)
	{
		return FALSE;
	}
	distributed_mcc_share_layout(FALSE, &layout);
	if (!layout.epoch_kind)
		return FALSE;
	csmemset(request, 0, sizeof(request));
	request[0] = MCC_SHARE_OP_MANIFEST;
	csmemcpy(request + 16, level, length);
	error(_error_silent, "mcc: asking the host for the MCC map package %s (OpenCE's 103, a manifest request: the test's "
		"probe)", level);
	return distributed_mcc_share_send(NONE, MCC_SHARE_REQUEST_KIND, request, (int)sizeof(request)) != 0;
}
#else
boolean network_distributed_mcc_share_message(long machine_index, void const *message, word size)
{
	(void)machine_index;
	(void)message;
	(void)size;
	return FALSE;
}

boolean network_distributed_mcc_share_request(char const *level)
{
	(void)level;
	return FALSE;
}

boolean network_distributed_mcc_admission_message(long machine_index, void const *message, word size)
{
	(void)machine_index;
	(void)message;
	(void)size;
	return FALSE;
}

boolean network_distributed_mcc_admission_holding(long machine_index)
{
	(void)machine_index;
	return FALSE;
}
#endif

/* port: map sharing's messages (83 to 86, map_share_wire.c) carry the
header's further bytes of the game's layout, as every distributed message
does: OpenCE's 42 on (4 bytes, the epoch). The layout in the lobby too,
where game_connection says nothing yet: the host's by the number it
announces, a client's by its host's */
static void distributed_share_layout(
	boolean hosting,
	struct network_rules_layout *layout)
{
	network_rules_layout(hosting ? (unsigned int)delta_legacy_announce() : network_game_client_host_network_version(),
		layout);
}

int network_distributed_share_widen(
	boolean hosting,
	void const *message,
	int size,
	void *out,
	int room)
{
	struct network_rules_layout layout;

	distributed_share_layout(hosting, &layout);
	if (!layout.header_extra)
	{
		if (size < 0 || size > room)
			return 0;
		csmemcpy(out, message, (size_t)size);
		return size;
	}
	return network_rules_header_expand((uint8_t const *)message, size, (uint8_t *)out, room, layout.header_extra,
		layout.epoch_kind != 0, distributed_epoch);
}

int network_distributed_share_extra(
	boolean hosting)
{
	struct network_rules_layout layout;

	distributed_share_layout(hosting, &layout);
	return layout.header_extra;
}

int network_distributed_share_narrow(
	boolean hosting,
	void const *message,
	int size,
	void *out,
	int room)
{
	struct network_rules_layout layout;
	uint32_t epoch;

	if (size < 0 || size > room)
		return 0;
	distributed_share_layout(hosting, &layout);
	if (!layout.header_extra)
	{
		csmemcpy(out, message, (size_t)size);
		return size;
	}
	return network_rules_header_strip((uint8_t const *)message, size, (uint8_t *)out, layout.header_extra,
		layout.epoch_kind != 0, 0, 0, &epoch);
}

/* port: OpenCE's lobby kinds (108 to 112: network_rules.h's
NETWORK_RULES_LOBBY_*), between a network game's rounds: the lobby's chat
(chat.c, through the chat bridge) and version 46's lobby status
(opence_wire_lobby.c). Each is one entry under a header of no tick and no
checkpoint (the header's further bytes of the game's layout, the epoch 0),
reliably over the sender's stream, as OpenCE's builds send them. A message
of ours (its header's 8 bytes, then the entry) to the machine, or the host
(NONE): the size sent, 0 for none */
boolean network_distributed_between_rounds(
	void)
{
	/* (the lobby shows over the main menu's scene, which runs as a game) */
	return !game_in_progress() || main_menu_is_active();
}

/* (the host, at the round's carnage report: the server's postgame) a
client's message it still takes: one line of the round's chat, which an
OpenCE player says there (their builds from 2026-12-14), as wide as its
layout's header makes it; nothing else of the round */
boolean network_distributed_postgame_message(
	void const *message,
	word size)
{
	struct network_rules_layout const *layout = distributed_wire_layout();
	byte const *bytes = (byte const *)message;

	return message && size >= sizeof(struct distributed_message_header) && bytes[2] == _distributed_message_chat_up &&
		bytes[3] == 1 && size <= sizeof(struct distributed_message_header) + layout->header_extra +
		NETWORK_RULES_LOBBY_ENTRY_LIMIT;
}

int network_distributed_lobby_send(
	long machine_index,
	byte type,
	void const *body,
	int body_size)
{
	struct network_rules_layout layout;
	byte message[sizeof(struct distributed_message_header) + NETWORK_RULES_LOBBY_ENTRY_LIMIT];
	byte wide[sizeof(message) + NETWORK_RULES_HEADER_EXTRA_LIMIT];
	int size = (int)sizeof(struct distributed_message_header) + body_size, wide_size;
	word header = 0;

	if (body_size < 0 || body_size > NETWORK_RULES_LOBBY_ENTRY_LIMIT || type < NETWORK_RULES_LOBBY_FIRST_KIND ||
		type > NETWORK_RULES_LOBBY_LAST_KIND)
	{
		return 0;
	}
	distributed_share_layout(machine_index != NONE, &layout);
	build_message_header(&header, (word)size, 2, 0);
	csmemset(message, 0, sizeof(message));
	csmemcpy(message, &header, sizeof(header));
	message[2] = type;
	message[3] = 1;
	csmemcpy(message + sizeof(struct distributed_message_header), body, (size_t)body_size);
	wide_size = network_rules_header_expand(message, size, wide, (int)sizeof(wide), layout.header_extra,
		layout.epoch_kind != 0, 0);
	if (!wide_size)
		return 0;
	if (machine_index == NONE)
		network_distributed_client_send_reliably(wide, (word)wide_size);
	else
		network_distributed_server_send_to_machine_reliably(machine_index, wide, (word)wide_size);
	return wide_size;
}

boolean network_distributed_lobby_message(
	long machine_index,
	void const *message,
	word size,
	boolean from_stream)
{
	byte narrow[sizeof(struct distributed_message_header) + NETWORK_RULES_LOBBY_ENTRY_LIMIT +
		NETWORK_RULES_HEADER_EXTRA_LIMIT];
	int narrow_size;
	byte type;

	if (size < sizeof(struct distributed_message_header))
		return FALSE;
	type = ((byte const *)message)[2];
	if (type < NETWORK_RULES_LOBBY_FIRST_KIND || type > NETWORK_RULES_LOBBY_LAST_KIND)
		return FALSE;
	/* (a round's machine sends none: OpenCE's builds send them in the lobby
	alone; a datagram could be anyone's, the streams alone) */
	if (!network_distributed_between_rounds() || !from_stream)
		return TRUE;
	narrow_size = network_distributed_share_narrow(machine_index != NONE, message, size, narrow, (int)sizeof(narrow));
	if (narrow_size < (int)sizeof(struct distributed_message_header) || narrow[2] != type || narrow[3] != 1)
		return TRUE;
	if (type <= NETWORK_RULES_LOBBY_CHAT_LAST_KIND)
	{
#ifdef HALO_PORT_CHAT
		chat_bridge_lobby_message(machine_index, type, narrow + sizeof(struct distributed_message_header),
			narrow_size - (int)sizeof(struct distributed_message_header));
#endif
	}
	else
	{
		opence_wire_lobby_message(machine_index, type, narrow + sizeof(struct distributed_message_header),
			narrow_size - (int)sizeof(struct distributed_message_header));
	}
	return TRUE;
}

/* where a message goes at the transport */
enum
{
	_distributed_wire_to_host,
	_distributed_wire_to_host_reliably,
	_distributed_wire_to_machine,
	_distributed_wire_to_machine_reliably,
	_distributed_wire_to_all_reliably,
};

static void distributed_wire_write(
	short route,
	long machine_index,
	void *message,
	word size)
{
	switch (route)
	{
	case _distributed_wire_to_host: network_distributed_client_send(message, size); break;
	case _distributed_wire_to_host_reliably: network_distributed_client_send_reliably(message, size); break;
	case _distributed_wire_to_machine: network_distributed_server_send_to_machine(machine_index, message, size); break;
	case _distributed_wire_to_machine_reliably:
		network_distributed_server_send_to_machine_reliably(machine_index, message, size);
		break;
	case _distributed_wire_to_all_reliably: network_distributed_server_send_to_all_reliably(message, size); break;
	}
}

/* a message (or a batch, in wire order but its message header) to the
transport as the game's wire has it: with the header's further bytes (the
epoch first) when the layout has them, else as it is. A reliable message
of alike entries that the further bytes make too long goes as two */
static void distributed_wire_send(
	short route,
	long machine_index,
	void *message,
	word size)
{
	/* (the buffers a message is widened or narrowed in, 4 KB each: held
	for good, or on a console with HALO_CONSOLE_TRANSIENT_TABLES on the
	call's stack) */
#ifndef HALO_CONSOLE_TRANSIENT_TABLES
	static
#endif
	byte wide[sizeof(message_header) + MAXIMUM_MESSAGE_SIZE + NETWORK_RULES_HEADER_EXTRA_LIMIT];
	struct network_rules_layout const *layout = distributed_wire_layout();
	byte *bytes = (byte *)message;
	int wide_size;

	if (!layout->header_extra)
	{
		distributed_wire_write(route, machine_index, message, size);
		return;
	}
	if (size + layout->header_extra > MAXIMUM_MESSAGE_SIZE && bytes[2] != _distributed_message_batch)
	{
		/* (in two on its entries' boundaries: a kind whose entries are all
		one size, by the size its reader takes; any other is dropped) */
#ifndef HALO_CONSOLE_TRANSIENT_TABLES
		static
#endif
		byte half[sizeof(message_header) + MAXIMUM_MESSAGE_SIZE];
		boolean uniform = FALSE;
		word entry_size = distributed_kind_entry_size(bytes[2], &uniform);
		int split = network_rules_reliable_split(size, bytes[3], uniform ? entry_size : 0, layout->header_extra,
			MAXIMUM_MESSAGE_SIZE);
		byte first;
		byte rest;
		word first_size;
		word rest_size;

		if (split <= 0)
		{
			error(_error_silent, "distributed message of type #%d (#%d bytes) has no room for the header's further "
				"bytes and no entries to split on; dropped", bytes[2], size);
			return;
		}
		first = (byte)split;
		rest = (byte)(bytes[3] - first);
		first_size = (word)(sizeof(struct distributed_message_header) + first * entry_size);
		rest_size = (word)(sizeof(struct distributed_message_header) + rest * entry_size);

		csmemcpy(half, bytes, first_size);
		half[3] = first;
		build_message_header((word *)half, first_size, 2, 0);
		distributed_wire_send(route, machine_index, half, first_size);
		csmemcpy(half, bytes, sizeof(struct distributed_message_header));
		csmemcpy(half + sizeof(struct distributed_message_header), bytes + first_size, rest * entry_size);
		half[3] = rest;
		build_message_header((word *)half, rest_size, 2, 0);
		distributed_wire_send(route, machine_index, half, rest_size);
		return;
	}
	wide_size = network_rules_header_expand(bytes, size, wide, (int)sizeof(wide), layout->header_extra,
		layout->epoch_kind != 0, distributed_epoch);
	if (!wide_size || wide_size > MAXIMUM_MESSAGE_SIZE)
	{
		error(_error_silent, "distributed message of type #%d (#%d bytes) has no room for the header's further bytes; "
			"dropped", bytes[2], size);
		return;
	}
	distributed_wire_write(route, machine_index, wide, (word)wide_size);
}

/* the further header bytes each message of a batch has on the wire */
static word distributed_header_extra(
	void)
{
	return (word)distributed_wire_layout()->header_extra;
}

static void distributed_batch_flush(
	short sender)
{
	struct distributed_batch *batch = &distributed_batches[sender];
	struct distributed_message_header *header = (struct distributed_message_header *)batch->data;

	if (!batch->size)
		return;
	header->type = _distributed_message_batch;
	header->count = 0;
	header->game_time = game_time_get();
	header->header = 0;
	build_message_header(&header->header, batch->size, 2, 0); WIRE_HEADER_OUT(header);
	if (sender == HOST_SENDER)
		distributed_wire_send(_distributed_wire_to_host, NONE, batch->data, batch->size);
	else
		distributed_wire_send(_distributed_wire_to_machine, sender, batch->data, batch->size);
	batch->size = 0;
	batch->messages = 0;
}

/* the bytes a message's entries (past its header) have in the machine's
batch now; when fewer than minimum, the batch is sent first, and they are
an empty batch's */
static word distributed_batch_room(
	short sender,
	word minimum)
{
	struct distributed_batch *batch = &distributed_batches[sender];
	word extra = distributed_header_extra();
	/* (on the wire: the batch's further header bytes, each message's, and
	the next one's) */
	word used = (word)((batch->size ? batch->size : (word)sizeof(struct distributed_message_header)) +
		extra * (batch->messages + 2));

	if (used + BATCH_MESSAGE_OVERHEAD + minimum > DATAGRAM_MAXIMUM_SIZE)
	{
		distributed_batch_flush(sender);
		used = (word)(sizeof(struct distributed_message_header) + 2 * extra);
	}
	return (word)(DATAGRAM_MAXIMUM_SIZE - used - BATCH_MESSAGE_OVERHEAD);
}

/* a message's header and entries into the machine's batch, which has room
for them */
static void distributed_batch_append(
	short sender,
	struct distributed_message_header const *header,
	byte const *entries,
	word entries_size)
{
	struct distributed_batch *batch = &distributed_batches[sender];
	word length = (word)(sizeof(*header) - sizeof(message_header) + entries_size);

	if (!batch->size)
		batch->size = sizeof(struct distributed_message_header);
	WIRE_WORD_OUT(&length); csmemcpy(batch->data + batch->size, &length, sizeof(word));
	csmemcpy(batch->data + batch->size + sizeof(word), (byte const *)header + sizeof(message_header),
		sizeof(*header) - sizeof(message_header));
	csmemcpy(batch->data + batch->size + BATCH_MESSAGE_OVERHEAD, entries, entries_size);
	batch->size += (word)(BATCH_MESSAGE_OVERHEAD + entries_size);
	batch->messages++;
}

/* where a message's bytes past its message header go: a machine's batch,
sent at the tick's end (or sooner, full). A message of entries of
entry_size bytes each is split where a batch is full, the rest going in
the next; one not to be split (entry_size 0) goes whole, and one larger
than a datagram, which is a mistake, is dropped. */
static void distributed_batch_add(
	short sender,
	void const *message,
	word size,
	word entry_size)
{
	struct distributed_message_header header;
	byte const *entries = (byte const *)message + sizeof(header);
	word entries_size;
	short count;

	if (size < sizeof(header))
		return;
	csmemcpy(&header, message, sizeof(header));
	entries_size = (word)(size - sizeof(header));
	count = header.count;
	if (!entry_size || !count || entries_size != count * entry_size)
	{
		if (distributed_batch_room(sender, entries_size) < entries_size)
		{
			error(_error_silent, "distributed message of type #%d is #%d bytes, too large for a datagram; dropped",
				header.type, size);
			return;
		}
		distributed_batch_append(sender, &header, entries, entries_size);
		return;
	}
	while (count > 0)
	{
		short fit = (short)MIN(count, distributed_batch_room(sender, entry_size) / entry_size);

		if (fit <= 0)
		{
			error(_error_silent,
				"distributed message of type #%d has entries of #%d bytes, too large for a datagram; dropped",
				header.type, entry_size);
			return;
		}
		header.count = (byte)fit;
		distributed_batch_append(sender, &header, entries, (word)(fit * entry_size));
		entries += fit * entry_size;
		count -= fit;
	}
}

/* (the machines' datagrams in a turn that starts one further each tick:
none always last) */
static void distributed_batches_flush(
	void)
{
	short first = (short)((unsigned long)game_time_get() % MAXIMUM_SENDERS);
	short step;

	for (step = 0; step < MAXIMUM_SENDERS; step++)
		distributed_batch_flush((short)((first + step) % MAXIMUM_SENDERS));
}

static void distributed_fill_header(
	void *message,
	byte type,
	short count,
	word size)
{
	struct distributed_message_header *header = (struct distributed_message_header *)message;

	header->type = type;
	header->count = (byte)count;
	header->game_time = game_time_get();
	header->header = 0;
	build_message_header(&header->header, size, 2, 0);
	distributed_statistics.sent++;
	net_monitor_message_out(type, size); HALO2(h2_net_kind_sent(type, size);)
}

/* the size of each of a message's entries, when they are alike, else 0 */
static word distributed_entry_size(
	short count,
	word size)
{
	word entries_size = (word)(size - sizeof(struct distributed_message_header));

	if (count <= 0 || size <= sizeof(struct distributed_message_header) || entries_size % count)
		return 0;
	return (word)(entries_size / count);
}

void distributed_send(
	void *message,
	byte type,
	short count,
	word size,
	short destination)
{
	HALO2(if (type == _distributed_message_h2_dual_wield && (destination == _distributed_to_host_reliably || destination == _distributed_to_host) && getenv("HALO_H2_DUAL_WIELD_LOG")) platform_log("h2 dual wield: to the host, %d bytes%s", (int)size, distributed_held_back(type) ? " (held back)" : "");) if (distributed_held_back(type) HALO2(|| h2_net_kind_held_back(type)))
		return;
	distributed_fill_header(message, type, count, size); HALO2(message = h2_tag_map_out(message, size);) WIRE_MESSAGE_OUT(message, size);
	switch (destination)
	{
	case _distributed_to_clients:
	{
		long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
		short machine_count = distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
		short index;

		for (index = 0; index < machine_count; index++)
			distributed_batch_add((short)machine_indices[index], message, size, HALO2_ELSE(type == _distributed_message_h2_dual_wield ? 0 : distributed_entry_size(count, size), distributed_entry_size(count, size))); /* port (Halo 2 mode): the dual wield table goes whole, never split across datagrams - a client takes each message as the whole table (h2_dual_wield.c) */
		break;
	}
	case _distributed_to_clients_reliably: distributed_wire_send(_distributed_wire_to_all_reliably, NONE, message, size); break;
	case _distributed_to_host:
		distributed_batch_add(HOST_SENDER, message, size, distributed_entry_size(count, size));
		break;
	case _distributed_to_host_reliably: distributed_wire_send(_distributed_wire_to_host_reliably, NONE, message, size); break;
	}
}

void distributed_send_to_machine(
	long machine_index,
	void *message,
	byte type,
	short count,
	word size)
{
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES HALO2(|| h2_net_kind_held_back(type)))
		return;
	distributed_fill_header(message, type, count, size); HALO2(message = h2_tag_map_out(message, size);) WIRE_MESSAGE_OUT(message, size);
	distributed_batch_add((short)machine_index, message, size, distributed_entry_size(count, size));
}

void distributed_send_to_machine_reliably(
	long machine_index,
	void *message,
	byte type,
	short count,
	word size)
{
	HALO2(if (h2_net_kind_held_back(type)) return;) distributed_fill_header(message, type, count, size); HALO2(message = h2_tag_map_out(message, size);) WIRE_MESSAGE_OUT(message, size);
	distributed_wire_send(_distributed_wire_to_machine_reliably, machine_index, message, size);
}

/* a packer's messages of the type, to the machine (or the host), each
beginning with the prefix */
static void distributed_packer_begin(
	struct distributed_packer *packer,
	short sender,
	byte type,
	void const *prefix,
	word prefix_size)
{
	packer->sender = sender;
	packer->type = type;
	packer->count = 0;
	packer->prefix_size = prefix_size;
	packer->size = prefix_size;
	packer->room = 0;
	if (prefix_size)
		csmemcpy(packer->message.data, prefix, prefix_size); WIRE_PREFIX_OUT(packer->message.data, prefix_size);
}

/* the message packed so far, into the batch */
static void distributed_packer_flush(
	struct distributed_packer *packer)
{
	word size = (word)(sizeof(packer->message.header) + packer->size);

	if (!packer->count)
		return;
	if (distributed_held_back(packer->type))
	{
		packer->count = 0;
		packer->size = packer->prefix_size;
		return;
	}
	distributed_fill_header(&packer->message, packer->type, packer->count, size);
	distributed_batch_add(packer->sender, WIRE_MESSAGE(&packer->message, size), size, 0);
	packer->count = 0;
	packer->size = packer->prefix_size;
}

/* an entry into the message, which goes into the batch first when the
entry would not fit it (and a batch full goes first then) */
static void distributed_packer_add(
	struct distributed_packer *packer,
	void const *entry,
	word entry_size)
{
	if (packer->count && (packer->size + entry_size > packer->room || packer->count >= 255))
		distributed_packer_flush(packer);
	if (!packer->count)
		packer->room = MIN(distributed_batch_room(packer->sender, (word)(packer->prefix_size + entry_size)),
			(word)sizeof(packer->message.data));
	if (packer->size + entry_size > packer->room)
		return;
	csmemcpy(packer->message.data + packer->size, entry, entry_size);
	packer->size += entry_size;
	packer->count++;
}

/* the bytes of what a message says, in order: written, and read no further
than its end (FALSE past it) */
static byte *(distributed_put)(
	byte *cursor,
	void const *data,
	short size)
{
	csmemcpy(cursor, data, size);
	return cursor + size;
}

static boolean (distributed_take)(
	byte const **cursor,
	byte const *end,
	void *data,
	short size)
{
	if (end - *cursor < size)
		return FALSE;
	csmemcpy(data, *cursor, size);
	*cursor += size;
	return TRUE;
}

struct player_datum *distributed_player(
	short player_index)
{
	struct player_datum *player;

	if (player_index < 0 || player_index >= player_data->maximum_count)
		return NULL;
	player = (struct player_datum *)((byte *)xbox_pointer(player_data->data) + player_index * player_data->size);
	return player->identifier ? player : NULL;
}

byte distributed_player_to_byte(
	long player_index)
{
	return player_index != NONE ? (byte)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) : NO_PLAYER;
}

long distributed_player_from_byte(
	byte player_index)
{
	struct player_datum *player = player_index != NO_PLAYER ? distributed_player(player_index) : NULL;

	return player ? DATUM_INDEX_NEW(player_index, player->identifier) : NONE;
}

boolean distributed_player_is_local(
	long player_index)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	return player && player->local_player_index != NONE;
}

long distributed_living_unit(
	struct player_datum const *player)
{
	if (!player || player->unit_index == NONE || !object_try_and_get(player->unit_index) ||
		TEST_FLAG(object_get(player->unit_index)->object.damage_flags, _object_dead_bit))
	{
		return NONE;
	}
	return player->unit_index;
}

boolean distributed_machine_has_player(
	long machine_index,
	short player_index)
{
	long *player_list = machine_get_player_list(machine_index);
	short local_player_index;

	for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
	{
		if (player_list[local_player_index] != NONE &&
			DATUM_INDEX_TO_ABSOLUTE_INDEX(player_list[local_player_index]) == player_index)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* whether the machine's players are this machine's (the host's own machine
is in the game as its clients are) */
static boolean distributed_machine_is_local(
	long machine_index)
{
	long *player_list = machine_get_player_list(machine_index);
	short local_player_index;

	for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
	{
		struct player_datum *player = player_list[local_player_index] != NONE ?
			player_try_and_get(player_list[local_player_index]) : NULL;

		if (player && player->local_player_index != NONE)
			return TRUE;
	}
	return FALSE;
}

short distributed_client_machines(
	long *machine_indices,
	short maximum)
{
	short index;

	/* (found once a tick: the machines do not change during one) */
	if (!distributed_machines.valid)
	{
		short count = network_distributed_server_machines(distributed_machines.indices,
			HALO_PORT_MAXIMUM_NETWORK_MACHINES);

		distributed_machines.count = 0;
		for (index = 0; index < count; index++)
		{
			if (distributed_machines.indices[index] >= 0 &&
				distributed_machines.indices[index] < HALO_PORT_MAXIMUM_NETWORK_MACHINES &&
				!distributed_machine_is_local(distributed_machines.indices[index]))
			{
				distributed_machines.indices[distributed_machines.count++] = distributed_machines.indices[index];
			}
		}
		distributed_machines.valid = distributed_machines.in_tick;
	}
	for (index = 0; index < distributed_machines.count && index < maximum; index++)
		machine_indices[index] = distributed_machines.indices[index];
	return index;
}

/* (the host) a machine has loaded the game: if it is new at its index (its
players are not those the index had), none of the old machine's state, and
TRUE (it has none of the game's either); FALSE for one that asks again */
static boolean distributed_machine_loaded(
	long machine_index)
{
	long *player_list;
	short type;
	short player_index;

	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		return FALSE;
	player_list = machine_get_player_list(machine_index);
	if (!csmemcmp(distributed_machine_players[machine_index], player_list,
		sizeof(distributed_machine_players[machine_index])))
	{
		return FALSE;
	}
	csmemcpy(distributed_machine_players[machine_index], player_list,
		sizeof(distributed_machine_players[machine_index]));
	distributed_machine_ready[machine_index] = FALSE;
	for (type = 0; type < NUMBER_OF_DISTRIBUTED_MESSAGES; type++)
		distributed_received_times[machine_index][type] = NONE;
	distributed_sender_times[machine_index] = NONE;
	csmemset(&distributed_round_trips[machine_index], 0, sizeof(distributed_round_trips[machine_index]));
	csmemset(distributed_viewers[machine_index], 0, sizeof(distributed_viewers[machine_index]));
	csmemset(&distributed_client_clocks[machine_index], 0, sizeof(distributed_client_clocks[machine_index]));
	distributed_client_clocks[machine_index].window_tick = NONE;
	csmemset(&distributed_client_identities[machine_index], 0, sizeof(distributed_client_identities[machine_index]));
	host_evidence_reset_machine(machine_index);
	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
		distributed_seen[machine_index][player_index] = FALSE;
	return TRUE;
}

long distributed_latest_host_time(
	void)
{
	return distributed_host_time;
}

real distributed_own_round_trip_ticks(
	void)
{
	return distributed_own_round_trip;
}

long distributed_host_silent_milliseconds(
	void)
{
	if (!distributed_host_heard.heard)
		return NONE;
	/* (a difference, which the millisecond clock's wrap leaves right; at
	most an hour) */
	return (long)MIN(system_milliseconds() - distributed_host_heard.time, 3600000UL);
}

long distributed_player_machine(
	short player_index)
{
	return player_index >= 0 && player_index < MAXIMUM_TRACKED_PLAYERS ?
		distributed_player_machines[player_index] : NONE;
}

boolean distributed_machine_sees_player(
	long machine_index,
	short player_index)
{
	return machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES &&
		player_index >= 0 && player_index < MAXIMUM_TRACKED_PLAYERS &&
		TEST_FLAG(distributed_sends[machine_index][player_index], _distributed_send_sees_bit);
}

long distributed_player_ping(
	short player_index)
{
	long machine_index;

	if (player_index < 0 || player_index >= MAXIMUM_TRACKED_PLAYERS || !distributed_player(player_index))
		return NONE;
	if (game_connection() == _game_connection_network_client)
		return distributed_player_pings[player_index] == UNKNOWN_PING ? NONE : (long)distributed_player_pings[player_index];
	if (game_connection() != _game_connection_network_server)
		return NONE;
	/* (the host: its own players' none, a client's its machine's) */
#ifdef HALO_SERVER
	/* port: a dedicated server's Custom Edition player's: their client's
	round trip, timed from its acknowledgements (port/common/server/host/server_ce.c).
	Its virtual machine has no connection, so it is none of the client
	machines below, and was 0 as the host's own players are */
	{
		long server_ce_machine_ping(long machine_index);
		long ce_ping = server_ce_machine_ping(distributed_player(player_index)->network_player_data.machine_index);

		if (ce_ping != NONE)
			return ce_ping;
	}
#endif
	machine_index = distributed_player_machines[player_index];
	if (machine_index == NONE)
		return 0;
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		!distributed_round_trips[machine_index].valid)
	{
		return NONE;
	}
	return (long)(distributed_round_trips[machine_index].average * 1000.0f / TICKS_PER_SECOND + 0.5f);
}

/* (the host) a client machine's round trip as it measures it, in
milliseconds; NONE before it is known (OpenCE's roster preview: opence_wire_game.c) */
long distributed_machine_ping_milliseconds(
	long machine_index)
{
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		!distributed_round_trips[machine_index].valid)
	{
		return NONE;
	}
	return (long)(distributed_round_trips[machine_index].average * 1000.0f / TICKS_PER_SECOND + 0.5f);
}

real distributed_machine_round_trip_ticks(
	long machine_index)
{
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		!distributed_round_trips[machine_index].valid)
	{
		return (real)DEFAULT_ROUND_TRIP_TICKS;
	}
	return distributed_round_trips[machine_index].average + 2.0f * distributed_round_trips[machine_index].deviation;
}

void distributed_machine_round_trip(
	long machine_index,
	real *average,
	real *deviation)
{
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		!distributed_round_trips[machine_index].valid)
	{
		*average = (real)DEFAULT_ROUND_TRIP_TICKS;
		*deviation = (real)DEFAULT_ROUND_TRIP_TICKS / 2.0f;
		return;
	}
	*average = distributed_round_trips[machine_index].average;
	*deviation = distributed_round_trips[machine_index].deviation;
}

/* ---------- units */

static void distributed_state_from_player(
	short player_index,
	struct distributed_unit_state *state)
{
	struct player_datum *player = distributed_player(player_index);
	long unit_index = distributed_living_unit(player);

	csmemset(state, 0, sizeof(*state));
	state->player_index = (byte)player_index;
	state->unit_index = NONE;
	state->vehicle_index = NONE;
	state->seat_index = NONE;
	if (unit_index != NONE)
	{
		struct unit_datum *unit = unit_get(unit_index);
		struct damage_network_state damage;
		real camouflage = unit->unit.active_camouflage;

		state->unit_index = unit_index;
		SET_FLAG(state->flags, _distributed_unit_alive_bit, TRUE);
		SET_FLAG(state->flags, _distributed_unit_placed_bit, unit->object.parent_object_index == NONE);
		if (unit->object.parent_object_index != NONE && unit->unit.parent_seat_index != NONE)
		{
			state->vehicle_index = unit->object.parent_object_index;
			state->seat_index = unit->unit.parent_seat_index;
		}
		state->position = unit->object.position;
		distributed_vector_pack(&unit->object.translational_velocity, DISTRIBUTED_VELOCITY_SCALE, &state->velocity);
		distributed_vector_pack(&unit->object.forward, DISTRIBUTED_UNIT_SCALE, &state->forward);
		distributed_vector_pack(&unit->object.up, DISTRIBUTED_UNIT_SCALE, &state->up);
		damage_get_network_state(unit_index, &damage);
		SET_FLAG(state->flags, _distributed_unit_shield_depleted_bit, damage.shield_depleted);
		SET_FLAG(state->flags, _distributed_unit_shield_charging_bit, damage.shield_charging);
		SET_FLAG(state->flags, _distributed_unit_shield_over_charging_bit, damage.shield_over_charging);
		state->body_vitality = distributed_vitality_pack(damage.body_vitality);
		state->shield_vitality = distributed_vitality_pack(damage.shield_vitality);
		state->current_body_damage = distributed_vitality_pack(damage.current_body_damage);
		state->recent_body_damage = distributed_vitality_pack(damage.recent_body_damage);
		state->current_shield_damage = distributed_vitality_pack(damage.current_shield_damage);
		state->recent_shield_damage = distributed_vitality_pack(damage.recent_shield_damage);
		csmemcpy(state->powerup_durations, player->powerup_durations, sizeof(state->powerup_durations));
		SET_FLAG(state->unit_flags, _distributed_unit_camouflaged_bit,
			TEST_FLAG(unit->unit.flags, _unit_active_camouflaged_bit));
		SET_FLAG(state->unit_flags, _distributed_unit_super_camouflaged_bit,
			TEST_FLAG(unit->unit.flags, _unit_super_camouflaged_bit));
		camouflage = camouflage > 1.0f ? 1.0f : camouflage < 0.0f ? 0.0f : camouflage;
		state->active_camouflage = (byte)(long)floor(camouflage * 255.0f + 0.5f);
		/* (the host) a client's player where the client had them: at which of
		its ticks (with the ticks run since) */
		if (game_connection() == _game_connection_network_server && player_index < MAXIMUM_TRACKED_PLAYERS &&
			distributed_predictions[player_index].taken_host_time != NONE &&
			game_time_get() - distributed_predictions[player_index].taken_host_time < PREDICTION_ECHO_TICKS)
		{
			SET_FLAG(state->flags, _distributed_unit_predicted_bit, TRUE);
			state->predicted_time = (short)(word)(distributed_predictions[player_index].taken_time +
				game_time_get() - distributed_predictions[player_index].taken_host_time);
		}
	}
	state->killing_player_index = NO_PLAYER;
	if (unit_index == NONE && player_index < MAXIMUM_TRACKED_PLAYERS && distributed_deaths[player_index].valid)
	{
		struct distributed_death const *death = &distributed_deaths[player_index];

		if (death->killing_player_index != NONE)
			state->killing_player_index = (byte)death->killing_player_index;
		SET_FLAG(state->flags, _distributed_unit_friendly_fire_bit, death->friendly_fire);
		SET_FLAG(state->flags, _distributed_unit_killed_by_vehicle_bit, death->killed_by_vehicle);
		SET_FLAG(state->flags, _distributed_unit_killed_by_biped_bit, death->killed_by_biped);
	}
}

/* the state's bytes on the wire (at most DISTRIBUTED_UNIT_STATE_MAXIMUM_SIZE):
its player, flags and parts, then (alive) its unit, the vehicle and seat it
rides, (placed) where it is, how fast it moves and which way it faces,
(predicted) the client's tick, its shields and health, the damage they
show, its powerups and camouflage, or (dead) who killed it; what is its
default is left out (distributed_unit_state_read). The predicted tick is
its own client's alone (own). */
static word distributed_unit_state_write(
	struct distributed_unit_state const *state,
	boolean own,
	byte *buffer)
{
	byte flags = state->flags;
	byte parts = 0;
	byte *cursor = buffer + DISTRIBUTED_UNIT_STATE_MINIMUM_SIZE;

	if (!own)
		SET_FLAG(flags, _distributed_unit_predicted_bit, FALSE);
	if (TEST_FLAG(flags, _distributed_unit_alive_bit))
	{
		cursor = distributed_put(cursor, &state->unit_index, sizeof(state->unit_index));
		if (state->vehicle_index != NONE)
		{
			SET_FLAG(parts, _distributed_unit_part_riding_bit, TRUE);
			cursor = distributed_put(cursor, &state->vehicle_index, sizeof(state->vehicle_index));
			cursor = distributed_put(cursor, &state->seat_index, sizeof(state->seat_index));
		}
		if (TEST_FLAG(flags, _distributed_unit_placed_bit))
		{
			cursor = distributed_put_parts(cursor, &state->position, sizeof(state->position), sizeof(real));
			cursor = distributed_put_parts(cursor, &state->velocity, sizeof(state->velocity), sizeof(short));
			cursor = distributed_put_parts(cursor, &state->forward, sizeof(state->forward), sizeof(short));
			if (state->up.i || state->up.j || state->up.k != (short)DISTRIBUTED_UNIT_SCALE)
			{
				SET_FLAG(parts, _distributed_unit_part_up_bit, TRUE);
				cursor = distributed_put_parts(cursor, &state->up, sizeof(state->up), sizeof(short));
			}
		}
		if (TEST_FLAG(flags, _distributed_unit_predicted_bit))
			cursor = distributed_put(cursor, &state->predicted_time, sizeof(state->predicted_time));
		cursor = distributed_put(cursor, &state->body_vitality, sizeof(state->body_vitality));
		cursor = distributed_put(cursor, &state->shield_vitality, sizeof(state->shield_vitality));
		if (state->current_body_damage || state->recent_body_damage || state->current_shield_damage ||
			state->recent_shield_damage)
		{
			SET_FLAG(parts, _distributed_unit_part_damage_bit, TRUE);
			cursor = distributed_put(cursor, &state->current_body_damage, sizeof(state->current_body_damage));
			cursor = distributed_put(cursor, &state->recent_body_damage, sizeof(state->recent_body_damage));
			cursor = distributed_put(cursor, &state->current_shield_damage, sizeof(state->current_shield_damage));
			cursor = distributed_put(cursor, &state->recent_shield_damage, sizeof(state->recent_shield_damage));
		}
		{
			short powerup_index;

			for (powerup_index = 0; powerup_index < NUMBER_OF_PLAYER_POWERUPS; powerup_index++)
			{
				if (state->powerup_durations[powerup_index])
					break;
			}
			if (powerup_index < NUMBER_OF_PLAYER_POWERUPS)
			{
				SET_FLAG(parts, _distributed_unit_part_powerups_bit, TRUE);
				cursor = distributed_put_parts(cursor, state->powerup_durations, sizeof(state->powerup_durations), sizeof(short));
			}
		}
		if (state->unit_flags || state->active_camouflage)
		{
			SET_FLAG(parts, _distributed_unit_part_camouflage_bit, TRUE);
			cursor = distributed_put(cursor, &state->unit_flags, sizeof(state->unit_flags));
			cursor = distributed_put(cursor, &state->active_camouflage, sizeof(state->active_camouflage));
		}
	}
	else if (state->killing_player_index != NO_PLAYER)
	{
		SET_FLAG(parts, _distributed_unit_part_killer_bit, TRUE);
		cursor = distributed_put(cursor, &state->killing_player_index, sizeof(state->killing_player_index));
	}
	buffer[0] = state->player_index;
	buffer[1] = flags;
	buffer[2] = parts;
	return (word)(cursor - buffer);
}

/* a state from its bytes on the wire, no further than end: the bytes it
took, 0 for none that make one */
static word distributed_unit_state_read(
	byte const *buffer,
	byte const *end,
	struct distributed_unit_state *state)
{
	byte const *cursor = buffer;
	byte parts;
	int after_up = 0, last = 0;

	csmemset(state, 0, sizeof(*state));
	state->unit_index = NONE;
	state->vehicle_index = NONE;
	state->seat_index = NONE;
	state->killing_player_index = NO_PLAYER;
	state->up.k = (short)DISTRIBUTED_UNIT_SCALE;
	if (!distributed_take(&cursor, end, &state->player_index, sizeof(state->player_index)) ||
		!distributed_take(&cursor, end, &state->flags, sizeof(state->flags)) ||
		!distributed_take(&cursor, end, &parts, sizeof(parts)))
	{
		return 0;
	}
	/* (a layout's further parts this build passes over: after the up, and
	last; a part the state cannot have makes it unreadable) */
	{
		struct network_rules_layout const *layout = distributed_wire_layout();

		if (parts & ~NETWORK_RULES_UNIT_PARTS_BUILT_IN)
		{
			boolean alive = TEST_FLAG(state->flags, _distributed_unit_alive_bit);
			boolean placed = TEST_FLAG(state->flags, _distributed_unit_placed_bit);

			after_up = network_rules_unit_part_bytes(layout, parts, DELTA_LAYOUT_PART_AFTER_UP, alive, placed);
			last = network_rules_unit_part_bytes(layout, parts, DELTA_LAYOUT_PART_LAST, alive, placed);
			/* (a layout that says further parts: one it does not say is
			unreadable; without any, read as ever) */
			if ((after_up < 0 || last < 0) &&
				csmemcmp(layout->unit_part_size, distributed_no_parts, sizeof(distributed_no_parts)))
			{
				return 0;
			}
			if (after_up < 0 || last < 0)
				after_up = last = 0;
		}
	}
	if (TEST_FLAG(state->flags, _distributed_unit_alive_bit))
	{
		if (!distributed_take(&cursor, end, &state->unit_index, sizeof(state->unit_index)))
			return 0;
		if (TEST_FLAG(parts, _distributed_unit_part_riding_bit) &&
			(!distributed_take(&cursor, end, &state->vehicle_index, sizeof(state->vehicle_index)) ||
				!distributed_take(&cursor, end, &state->seat_index, sizeof(state->seat_index))))
		{
			return 0;
		}
		if (TEST_FLAG(state->flags, _distributed_unit_placed_bit) &&
			(!distributed_take_parts(&cursor, end, &state->position, sizeof(state->position), sizeof(real)) ||
				!distributed_take_parts(&cursor, end, &state->velocity, sizeof(state->velocity), sizeof(short)) ||
				!distributed_take_parts(&cursor, end, &state->forward, sizeof(state->forward), sizeof(short)) ||
				(TEST_FLAG(parts, _distributed_unit_part_up_bit) &&
					!distributed_take_parts(&cursor, end, &state->up, sizeof(state->up), sizeof(short)))))
		{
			return 0;
		}
		if (after_up)
		{
			if (end - cursor < after_up)
				return 0;
			cursor += after_up;
		}
		if (TEST_FLAG(state->flags, _distributed_unit_predicted_bit) &&
			!distributed_take(&cursor, end, &state->predicted_time, sizeof(state->predicted_time)))
		{
			return 0;
		}
		if (!distributed_take(&cursor, end, &state->body_vitality, sizeof(state->body_vitality)) ||
			!distributed_take(&cursor, end, &state->shield_vitality, sizeof(state->shield_vitality)))
		{
			return 0;
		}
		if (TEST_FLAG(parts, _distributed_unit_part_damage_bit) &&
			(!distributed_take(&cursor, end, &state->current_body_damage, sizeof(state->current_body_damage)) ||
				!distributed_take(&cursor, end, &state->recent_body_damage, sizeof(state->recent_body_damage)) ||
				!distributed_take(&cursor, end, &state->current_shield_damage, sizeof(state->current_shield_damage)) ||
				!distributed_take(&cursor, end, &state->recent_shield_damage, sizeof(state->recent_shield_damage))))
		{
			return 0;
		}
		if (TEST_FLAG(parts, _distributed_unit_part_powerups_bit) &&
			!distributed_take_parts(&cursor, end, state->powerup_durations, sizeof(state->powerup_durations), sizeof(short)))
		{
			return 0;
		}
		if (TEST_FLAG(parts, _distributed_unit_part_camouflage_bit) &&
			(!distributed_take(&cursor, end, &state->unit_flags, sizeof(state->unit_flags)) ||
				!distributed_take(&cursor, end, &state->active_camouflage, sizeof(state->active_camouflage))))
		{
			return 0;
		}
		if (last)
		{
			if (end - cursor < last)
				return 0;
			cursor += last;
		}
	}
	else if (TEST_FLAG(parts, _distributed_unit_part_killer_bit) &&
		!distributed_take(&cursor, end, &state->killing_player_index, sizeof(state->killing_player_index)))
	{
		return 0;
	}
	/* (a layout with further parts: the record's length as network_rules.c
	walks it, or none) */
	{
		struct network_rules_layout const *layout = distributed_wire_layout();

		if (csmemcmp(layout->unit_part_size, distributed_no_parts, sizeof(distributed_no_parts)) &&
			network_rules_unit_state_length(layout, buffer, (int)(end - buffer), NUMBER_OF_PLAYER_POWERUPS) !=
				(int)(cursor - buffer))
		{
			return 0;
		}
	}
	return (word)(cursor - buffer);
}

/* moves the unit toward the state (at position) if it is further than
tolerance from it: within blend_distance part of the way, further all of it,
no faster than maximum_speed across and up and maximum_fall_speed down (0
for any); FALSE for a state that cannot be */
static boolean distributed_apply_state(
	int correction_kind,
	long unit_index,
	struct distributed_unit_state const *state,
	real_point3d const *position,
	real tolerance,
	real blend_distance,
	real maximum_speed,
	real maximum_fall_speed)
{
	struct object_datum *object = object_get(unit_index);
	real_vector3d error;
	real_vector3d velocity;
	real_vector3d forward;
	real_vector3d up;

	distributed_vector_unpack(&state->velocity, DISTRIBUTED_VELOCITY_SCALE, &velocity);
	distributed_vector_unpack(&state->forward, DISTRIBUTED_UNIT_SCALE, &forward);
	distributed_vector_unpack(&state->up, DISTRIBUTED_UNIT_SCALE, &up);
	if (!distributed_point_valid(position, UNIT_WORLD_BOUND) || !distributed_axes_make_valid(&forward, &up))
		return FALSE;
	if (maximum_speed > 0.0f)
	{
		real rise = velocity.k > 0.0f ? velocity.k : 0.0f;
		real speed = (real)sqrt(velocity.i * velocity.i + velocity.j * velocity.j + rise * rise);

		if (speed > maximum_speed)
		{
			velocity.i *= maximum_speed / speed;
			velocity.j *= maximum_speed / speed;
			if (velocity.k > 0.0f)
				velocity.k *= maximum_speed / speed;
		}
		if (maximum_fall_speed > 0.0f && velocity.k < -maximum_fall_speed)
			velocity.k = -maximum_fall_speed;
	}
	error.i = position->x - object->object.position.x;
	error.j = position->y - object->object.position.y;
	error.k = position->z - object->object.position.z;
	if (error.i * error.i + error.j * error.j + error.k * error.k <= tolerance * tolerance)
		return TRUE;
	if (network_objects_reconcile(unit_index, position, &forward, &up, &velocity, NULL, blend_distance))
	{
		real distance = (real)sqrt(error.i * error.i + error.j * error.j + error.k * error.k);

		distributed_count_correction(correction_kind, distance, net_monitor_snap(distance, blend_distance));
	}
	return TRUE;
}

/* the elevator (a machine of an elevator's definition) a biped is in floor
contact with, NONE for none: one it remembers after a jump or a step off
is not (bipeds.c keeps it a moment) */
static long distributed_floor_elevator(
	long unit_index)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get_and_verify_type(unit_index,
		_object_mask_biped);

	if (!biped || biped->biped.elevator_object_index == NONE ||
		!object_try_and_get_and_verify_type(biped->biped.elevator_object_index, _object_mask_machine))
	{
		return NONE;
	}
	return network_rules_floor_contact(TEST_FLAG(biped->biped.flags, _biped_airborne_bit),
		biped->biped.elevator_ticks) ?
		biped->biped.elevator_object_index : NONE;
}

/* (a client) where its own players' units are this tick, noted */
static void distributed_note_own_positions(
	void)
{
	short local_player_index;

	for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
	{
		long player_index = local_player_get_player_index(local_player_index);
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		long unit_index = distributed_living_unit(player);
		struct distributed_own_position *own =
			&distributed_own_positions[local_player_index][game_time_get() & (OWN_POSITION_TICKS - 1)];

		/* (not riding: a rider's position is its seat's) */
		if (unit_index != NONE && object_get(unit_index)->object.parent_object_index != NONE)
			unit_index = NONE;
		own->time = game_time_get();
		own->unit_index = unit_index;
		own->elevator_index = NONE;
		if (unit_index != NONE)
		{
			own->position = object_get(unit_index)->object.position;
			own->elevator_index = distributed_floor_elevator(unit_index);
		}
	}
}

/* (a client) its own player's unit where the host has it, if that is
further than a tolerance from where this machine had it at the tick the
host has it at (its own prediction come back): moved by the difference,
keeping what it has done since (no rubber band a round trip long); without
that tick, from where it is */
static void distributed_correct_own_unit(
	struct player_datum const *player,
	long unit_index,
	struct distributed_unit_state const *state)
{
	short local_player_index = player->local_player_index;
	real_point3d position = state->position;

	/* (co-op: the host has its player in a BSP this machine hasn't loaded
	yet, the switch still on its way. Moved there, it would fall with no
	floor under it, so it stays on the floor it has until the BSP loads.) */
	if (network_coop_active() && scenario_leaf_index_from_point(&state->position) == NONE &&
		scenario_leaf_index_from_point(&object_get(unit_index)->object.position) != NONE)
	{
		return;
	}
	if (TEST_FLAG(state->flags, _distributed_unit_predicted_bit) &&
		local_player_index >= 0 && local_player_index < MAXIMUM_LOCAL_PLAYERS)
	{
		long now = game_time_get();
		long time = now - (long)(word)((word)now - (word)state->predicted_time);
		struct distributed_own_position *own =
			&distributed_own_positions[local_player_index][time & (OWN_POSITION_TICKS - 1)];

		if (own->time == time && own->unit_index == unit_index)
		{
			struct object_datum *object = object_get(unit_index);
			real_vector3d error;
			short index;

			/* (how long the host takes to have this machine's players, as
			the round trip is smoothed on the host) */
			if (distributed_own_round_trip <= 0.0f)
				distributed_own_round_trip = (real)(now - time);
			else
				distributed_own_round_trip += ((real)(now - time) - distributed_own_round_trip) / 8.0f;
			error.i = state->position.x - own->position.x;
			error.j = state->position.y - own->position.y;
			error.k = state->position.z - own->position.z;
			/* (on the elevator it was recorded on, how high the host has it
			is the elevator's phase, which each machine's own copy carries
			up and down: not corrected, the height left out) */
			if (!network_rules_elevator_correction(own->elevator_index, distributed_floor_elevator(unit_index),
				&error.i))
			{
				return;
			}
			{
				real_point3d before = object->object.position;

				position.x = before.x + error.i;
				position.y = before.y + error.j;
				position.z = before.z + error.k;
				distributed_apply_state(_net_monitor_own_player, unit_index, state, &position,
					LOCAL_CORRECTION_TOLERANCE, 0.0f, 0.0f, 0.0f);
				/* (the ticks noted since moved as it was, not corrected again) */
				error.i = object->object.position.x - before.x;
				error.j = object->object.position.y - before.y;
				error.k = object->object.position.z - before.z;
				for (index = 0; index < OWN_POSITION_TICKS; index++)
				{
					struct distributed_own_position *noted = &distributed_own_positions[local_player_index][index];

					if (noted->unit_index == unit_index)
					{
						noted->position.x += error.i;
						noted->position.y += error.j;
						noted->position.z += error.k;
					}
				}
				return;
			}
		}
	}
	distributed_apply_state(_net_monitor_own_player, unit_index, state, &position,
		LOCAL_CORRECTION_TOLERANCE, 0.0f, 0.0f, 0.0f);
}

/* (a client) its own players' units, to the host */
static void distributed_client_send_predictions(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	distributed_packer_begin(&distributed_packer, HOST_SENDER, _distributed_message_player_prediction, NULL, 0);
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		long unit_index = distributed_living_unit(player);
		struct distributed_unit_state state;
		byte entry[DISTRIBUTED_UNIT_STATE_MAXIMUM_SIZE];

		/* a client speaks for its own players only, where they are */
		if (player->local_player_index == NONE || unit_index == NONE ||
			object_get(unit_index)->object.parent_object_index != NONE)
		{
			continue;
		}
		distributed_state_from_player((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index), &state);
		distributed_packer_add(&distributed_packer, entry, distributed_unit_state_write(&state, TRUE, entry));
	}
	distributed_packer_flush(&distributed_packer);
}

/* (the host) a client's own players: the latest of each, taken at the next
tick */
static void distributed_handle_predictions(
	long machine_index,
	long time,
	byte const *data,
	byte const *end,
	short count)
{
	short index;

	for (index = 0; index < count; index++)
	{
		struct distributed_unit_state state;
		word size = distributed_unit_state_read(data, end, &state);

		if (!size)
			break;
		data += size;
		if (state.player_index >= MAXIMUM_TRACKED_PLAYERS ||
			!distributed_machine_has_player(machine_index, state.player_index) ||
			!TEST_FLAG(state.flags, _distributed_unit_alive_bit) ||
			!TEST_FLAG(state.flags, _distributed_unit_placed_bit))
		{
			continue;
		}
		distributed_predictions[state.player_index].valid = TRUE;
		distributed_predictions[state.player_index].time = time;
		distributed_predictions[state.player_index].state = state;
	}
}

/* (the host) how fast a client's player's unit on foot may go, a tick, and
how high (distributed_on_foot_bound) */
struct distributed_on_foot_bound
{
	/* across and up (world units a tick) */
	real speed;
	/* the highest the host has had it since it last had it on the ground,
	and how far above where it had it then it may be (world units) */
	real top_height;
	real rise;
	/* ... in the air, the speed up it may have left the ground at and the
	height it may have had then, and the ticks the host's copy has been in
	the air (none on the ground): as high as a thing thrown up so, falling
	since (distributed_on_foot_ceiling) */
	real rise_speed;
	real rise_base;
	long airborne_ticks;
	/* gravity on it in the air (a Bomb game type's trait: world units a
	tick, each tick) */
	real gravity;
};

/* (the host) how fast a client's player's unit on foot may go, a tick, and
how high: across and up twice as fast as the player runs and jumps (their
speed in the game, double speed), or as fast as the host's own ticks sent
its copy lately (an explosion's throw, which the client learns of a round
trip late), whichever is more, no more than MAXIMUM_PREDICTED_SPEED; down
as fast as that and a fall from the highest it has had it since it was on
the ground (distributed_on_foot_fall_speed); up no higher above where it
last had it on the ground than a jump takes it (or a run up a slope, and
the legs drawn up) and what its ticks threw it up. What its ticks sent it
is its speed less as much as the velocity it took of the client was faster
than the player goes of their own, and up what its tick added to that, but
a jump's: a client that says it goes faster than that gains nothing by it
(its gravity on a copy said to hover and fall, its turn at a wall), nor
any height. */
static void distributed_on_foot_bound(
	short player_index,
	long unit_index,
	struct distributed_on_foot_bound *bound)
{
	struct distributed_host_speed *noted = &distributed_host_speeds[player_index];
	struct object_datum *object = object_get(unit_index);
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get_and_verify_type(unit_index,
		_object_mask_biped);
	struct player_datum *player = distributed_player(player_index);
	struct game_globals *globals = scenario_get_game_globals();
	long now = game_time_get();
	real_vector3d const *velocity = &object->object.translational_velocity;
	real host_speed = (real)sqrt(velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k);
	real taken_speed = (real)sqrt(noted->velocity.i * noted->velocity.i + noted->velocity.j * noted->velocity.j +
		noted->velocity.k * noted->velocity.k);
	real run_speed = 0.0f;
	real jump_speed = 0.0f;
	real crouch_rise = 0.0f;
	real base_speed;
	real added_rise;
	real rise_speed;

	/* (a unit new on foot, a new life or a ride's end: all its speed its
	ticks', from where it is) */
	if (noted->unit_index != unit_index)
	{
		noted->unit_index = unit_index;
		noted->velocity.i = 0.0f;
		noted->velocity.j = 0.0f;
		noted->velocity.k = 0.0f;
		noted->grounded = FALSE;
		noted->flight_speed = 0.0f;
		noted->flight_rise = 0.0f;
		noted->ground_height = object->object.position.z;
		noted->top_height = object->object.position.z;
		noted->ground_time = now;
		taken_speed = 0.0f;
	}
	/* (the most of each span) */
	if (now < noted->time || now - noted->time >= 2 * PREDICTION_SPEED_TICKS)
	{
		noted->time = now;
		noted->speeds[0] = 0.0f;
		noted->speeds[1] = 0.0f;
		noted->rises[0] = 0.0f;
		noted->rises[1] = 0.0f;
	}
	else if (now - noted->time >= PREDICTION_SPEED_TICKS)
	{
		noted->time = now;
		noted->speeds[1] = noted->speeds[0];
		noted->speeds[0] = 0.0f;
		noted->rises[1] = noted->rises[0];
		noted->rises[0] = 0.0f;
	}
	/* (as bipeds.c moves a player: forward or back and sideways at once) */
	if (globals && globals->player_information.count > 0)
	{
		struct game_globals_player_information *information = TAG_BLOCK_GET_ELEMENT(&globals->player_information, 0,
			struct game_globals_player_information);
		real forward = MAX(information->run_forward_speed, information->run_backward_speed);
		real sideways = information->run_sideways_speed;

		run_speed = (real)sqrt(forward * forward + sideways * sideways) / TICKS_PER_SECOND;
		if (game_players_are_double_speed() && information->double_speed_multiplier > 1.0f)
			run_speed *= information->double_speed_multiplier;
	}
	if (player && player->speed_multiplier > 1.0f)
		run_speed *= player->speed_multiplier;
	if (biped)
	{
		struct biped_definition *definition = biped_definition_get(biped->definition_index);

		jump_speed = definition->biped.jump_velocity;
#ifdef HALO_GAME_BROWSER
		/* (the traits' jump, as biped_jump has it) */
		if (player)
			jump_speed *= game_mode_jump_multiplier(DATUM_INDEX_NEW(player_index, player->identifier));
#endif
		crouch_rise = definition->biped.collision_height_standing - definition->biped.collision_height_crouching;
	}
	base_speed = PREDICTED_ON_FOOT_SPEED_SCALE * (real)sqrt(run_speed * run_speed + jump_speed * jump_speed);
	/* (so written that a tag's speed not a number is none) */
	if (!(base_speed >= 0.0f))
		base_speed = 0.0f;
	if (!(jump_speed >= 0.0f))
		jump_speed = 0.0f;
	if (!(crouch_rise >= 0.0f))
		crouch_rise = 0.0f;
	/* (what its tick sent it, noted; so written that a speed not a number
	is none) */
	if (taken_speed > base_speed)
		host_speed -= taken_speed - base_speed;
	added_rise = MAX(velocity->k, 0.0f) - MAX(noted->velocity.k, 0.0f);
	if (noted->grounded)
		added_rise -= jump_speed;
	if (host_speed > noted->speeds[0])
		noted->speeds[0] = host_speed;
	if (added_rise > noted->rises[0])
		noted->rises[0] = added_rise;
	/* (how high: where it is on the ground, or the highest since; and in
	the air, a throw's speeds kept till it lands, a few seconds at most) */
	noted->grounded = !biped || !TEST_FLAG(biped->biped.flags, _biped_airborne_bit);
	if (noted->grounded)
	{
		noted->ground_height = object->object.position.z;
		noted->ground_time = now;
	}
	if (noted->grounded || object->object.position.z > noted->top_height)
		noted->top_height = object->object.position.z;
	if (noted->grounded || biped->biped.airborne_ticks >= SCHAR_MAX)
	{
		noted->flight_speed = 0.0f;
		noted->flight_rise = 0.0f;
	}
	else
	{
		noted->flight_speed = MAX(noted->flight_speed, MAX(noted->speeds[0], noted->speeds[1]));
		noted->flight_rise = MAX(noted->flight_rise, MAX(noted->rises[0], noted->rises[1]));
	}
	bound->speed = MAX(base_speed, MAX(MAX(noted->speeds[0], noted->speeds[1]), noted->flight_speed));
	/* (some: none is no bound, distributed_apply_state) */
	bound->speed = MAX(bound->speed, PREDICTED_ON_FOOT_SPEED_MARGIN);
	bound->speed = MIN(bound->speed, MAXIMUM_PREDICTED_SPEED);
	bound->top_height = noted->top_height;
	/* (a jump's rise, as fast up as it or a run up a slope is: its speed
	squared over twice gravity) */
	rise_speed = MAX(MAX(noted->rises[0], noted->rises[1]), noted->flight_rise);
	/* (a throw of it on the ground was noted less a jump, which its own
	client may have made as it came: a jump's again on top) */
	if (rise_speed > 0.0f)
		rise_speed += jump_speed;
	rise_speed += MAX(jump_speed, run_speed);
	bound->rise = UNIT_WORLD_BOUND;
	/* (and its gravity trait, as bipeds.c has it) */
	bound->gravity = global_gravity;
#ifdef HALO_GAME_BROWSER
	if (player)
		bound->gravity *= game_mode_gravity_multiplier(DATUM_INDEX_NEW(player_index, player->identifier));
#endif
	if (biped && bound->gravity > 0.0f)
		bound->rise = rise_speed * rise_speed / (2.0f * bound->gravity) + crouch_rise + PREDICTED_RISE_TOLERANCE;
	bound->rise_speed = rise_speed;
	bound->rise_base = crouch_rise + PREDICTED_RISE_TOLERANCE;
	bound->airborne_ticks = noted->grounded ? 0 : now - noted->ground_time;
	if (!(bound->rise >= 0.0f))
		bound->rise = UNIT_WORLD_BOUND;
}

/* (the host) how fast a client's player's unit on foot may fall at a
height (world units a tick): as fast as it goes across, and as fast as a
fall from the highest the host has had it since it was on the ground, no
more than MAXIMUM_PREDICTED_SPEED */
static real distributed_on_foot_fall_speed(
	struct distributed_on_foot_bound const *bound,
	real height)
{
	real drop = bound->top_height - height;
	real speed = bound->speed;

	if (drop > 0.0f && bound->gravity > 0.0f)
		speed += (real)sqrt(2.0f * bound->gravity * drop);
	return MIN(speed, MAXIMUM_PREDICTED_SPEED);
}

/* (the host) how far above where the host last had a client's player's
unit on the ground it may be: a jump's height (or a throw's), and in the
air no higher than a thing thrown up at that speed falls to since (the
ticks its copy has been in the air, less the client's round trip and
jitter, which are the client's ahead): no hovering in the air, nor coming
down slowly */
static real distributed_on_foot_ceiling(
	short player_index,
	struct distributed_on_foot_bound const *bound)
{
	real rise = bound->rise;
	/* (a round trip a client makes long gains it no more than this) */
	real ticks = (real)bound->airborne_ticks -
		MIN(distributed_machine_round_trip_ticks(distributed_player_machine(player_index)),
			(real)PREDICTION_CEILING_LEAD_TICKS) -
		(real)PREDICTION_JITTER_TICKS;

	if (bound->airborne_ticks > 0 && ticks > 0.0f && bound->gravity > 0.0f)
	{
		real ceiling = bound->rise_base + bound->rise_speed * ticks - 0.5f * bound->gravity * ticks * ticks;

		if (ceiling < rise)
			rise = ceiling;
	}
	return rise;
}

/* (the host) whether a client's player's unit on foot goes from one point
to the other in the ticks: across and up no further than at its speed, down
no further than it falls to there, a little more a tick (and a blend) */
static boolean distributed_on_foot_move_valid(
	struct distributed_on_foot_bound const *bound,
	real_point3d const *from,
	real_point3d const *to,
	long ticks)
{
	real dx = to->x - from->x;
	real dy = to->y - from->y;
	real dz = to->z - from->z;
	real rise = dz > 0.0f ? dz : 0.0f;
	real reach = MIN(bound->speed + PREDICTED_ON_FOOT_SPEED_MARGIN, MAXIMUM_PREDICTED_SPEED) * (real)ticks +
		HOST_BLEND_DISTANCE;
	real fall_reach = MIN(distributed_on_foot_fall_speed(bound, to->z) + PREDICTED_ON_FOOT_SPEED_MARGIN,
		MAXIMUM_PREDICTED_SPEED) * (real)ticks + HOST_BLEND_DISTANCE;

	/* (so written that a position not a number is not within) */
	return dx * dx + dy * dy + rise * rise <= reach * reach && -dz <= fall_reach;
}

/* (the host) whether a unit rides an elevator (bipeds.c's elevator, which it
keeps a moment after the unit leaves its floor, as in a jump): one that is
moving, or that the unit stands on at rest. A stopped elevator remembered
alone, after a jump, is not riding it. */
static boolean distributed_riding_elevator(
	long unit_index)
{
	struct biped_datum *biped = (struct biped_datum *)object_try_and_get_and_verify_type(unit_index,
		_object_mask_biped);
	struct device_datum *elevator;

	if (!biped || biped->biped.elevator_object_index == NONE)
		return FALSE;
	elevator = (struct device_datum *)object_try_and_get_and_verify_type(biped->biped.elevator_object_index,
		_object_mask_machine);
	return network_rules_riding_elevator(elevator != NULL, elevator && elevator->device.position_velocity != 0.0f,
		distributed_floor_elevator(unit_index) != NONE);
}

/* (the host) a client's player's prediction of its unit on foot, taken
where it says within a tolerance (distributed_apply_predictions). Riding a
an elevator (moving, or stood on), only across: a client's elevator follows the host's
(network_coop.c), behind it by the time the host's word takes to come, and
the client's prediction a round trip behind the host's elevator when it
comes. Taken up and down too, it would put the host's unit under its own
elevator's floor going up, to fall through it, and the client's after it
(distributed_correct_own_unit); each machine's elevator carries its own
unit up and down as it moves, and they meet where it stops. */
static void distributed_take_prediction(
	short player_index,
	long unit_index,
	struct distributed_on_foot_bound const *bound)
{
	struct distributed_unit_state const *state = &distributed_predictions[player_index].state;
	struct object_datum *object = object_get(unit_index);
	long now = game_time_get();
	real_point3d position = state->position;
	real dx, dy, dz;

	/* MCC movement effects stay host-simulated, rather than widening the
	 * security bounds on client-supplied positions and velocities. */
	if (mcc_script_effects_host_movement())
		return;
	if (distributed_riding_elevator(unit_index))
		position.z = object->object.position.z;
	dx = position.x - object->object.position.x;
	dy = position.y - object->object.position.y;
	dz = position.z - object->object.position.z;
	/* (each refusal counted for the server's moderators: host_evidence.h) */
	if (!(dx * dx + dy * dy + dz * dz <= HALO2_ELSE(__extension__ ({ real h3_gameplay_position_accept(short player_index, long unit_index, real accept); real accept = h3_gameplay_position_accept(player_index, unit_index, HOST_ACCEPT_TOLERANCE); /* port: a Halo 3 game's own distance (halo2/h3_gameplay.c) */ accept * accept; }), HOST_ACCEPT_TOLERANCE * HOST_ACCEPT_TOLERANCE)))
	{
		host_evidence_note(distributed_player_machine(player_index), _host_evidence_movement);
		return;
	}
	if (distributed_accepted[player_index].valid)
	{
		long ticks = MIN(distributed_predictions[player_index].time - distributed_accepted[player_index].time,
			now - distributed_accepted[player_index].host_time + PREDICTION_JITTER_TICKS);

		/* (the host's own unit moved further than a unit moves since the
		last taken, which only the host moves it by: taken from where it
		is, a new anchor, and its height where it starts) */
		if (!distributed_on_foot_move_valid(bound, &distributed_accepted[player_index].taken_host_position,
			&object->object.position, now - distributed_accepted[player_index].taken_host_time))
		{
			distributed_accepted[player_index].valid = FALSE;
			distributed_host_speeds[player_index].ground_height = object->object.position.z;
			distributed_host_speeds[player_index].top_height = object->object.position.z;
			distributed_host_speeds[player_index].ground_time = now;
		}
		else if (ticks <= 0 || !distributed_on_foot_move_valid(bound, &distributed_accepted[player_index].position,
			&position, ticks))
		{
			host_evidence_note(distributed_player_machine(player_index), _host_evidence_movement);
			return;
		}
	}
	/* (no higher above where the host last had it on the ground than a
	jump, or a throw its ticks gave it, takes it, and in the air falling:
	past that the host's copy falls as its ticks have it) */
	if (!(position.z - distributed_host_speeds[player_index].ground_height <=
		distributed_on_foot_ceiling(player_index, bound)))
	{
		host_evidence_note(distributed_player_machine(player_index), _host_evidence_movement);
		return;
	}
	/* (the client told which of its ticks the host has it at) */
	if (distributed_apply_state(_net_monitor_host, unit_index, state, &position, 0.0f, HALO2_ELSE(__extension__ ({ real h3_gameplay_position_blend(real blend); h3_gameplay_position_blend(HOST_BLEND_DISTANCE); }), HOST_BLEND_DISTANCE),
		bound->speed,
		distributed_on_foot_fall_speed(bound, position.z)))
	{
		distributed_predictions[player_index].taken_time = distributed_predictions[player_index].time;
		distributed_predictions[player_index].taken_host_time = now;
		/* (a new anchor: the first, one a second on, or after a jump) */
		if (!distributed_accepted[player_index].valid ||
			now - distributed_accepted[player_index].host_time >= PREDICTION_ANCHOR_TICKS)
		{
			distributed_accepted[player_index].valid = TRUE;
			distributed_accepted[player_index].unit_index = unit_index;
			distributed_accepted[player_index].time = distributed_predictions[player_index].time;
			distributed_accepted[player_index].host_time = now;
			distributed_accepted[player_index].position = position;
		}
		distributed_accepted[player_index].taken_host_time = now;
		distributed_accepted[player_index].taken_host_position = object->object.position;
	}
}

/* (the host) the clients' players where they say, within a tolerance: a
little off closed by half, more put there. Each accepted moves the host's
unit, and the next is measured from there, so a client could take its
player HOST_ACCEPT_TOLERANCE further each tick: a prediction is also no
further from the anchor (one taken, a newer once a second) than the player
moves in the client's ticks since (distributed_on_foot_bound, and a little
more), those no more than the host's since and a little jitter, no higher
than it climbs or jumps; its velocity is no faster. A teleporter moves the
host's own unit too, further than it moves since the last taken: it is
measured from where the host has it only, a new anchor (as it is after a
new life, or a ride). */
static void distributed_apply_predictions(
	void)
{
	short player_index;

	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
	{
		struct distributed_unit_state const *state = &distributed_predictions[player_index].state;
		struct distributed_on_foot_bound bound;
		long unit_index;

		if (!distributed_predictions[player_index].valid && !distributed_accepted[player_index].valid &&
			distributed_host_speeds[player_index].unit_index == NONE)
		{
			continue;
		}
		unit_index = distributed_living_unit(distributed_player(player_index));
		if (unit_index != NONE && object_get(unit_index)->object.parent_object_index != NONE)
			unit_index = NONE;
		if (distributed_accepted[player_index].valid && distributed_accepted[player_index].unit_index != unit_index)
			distributed_accepted[player_index].valid = FALSE;
		/* (how fast it may go, a tick, what the host's tick did to its own
		copy noted before the client's word is taken; riding or dead, noted
		afresh on foot) */
		if (unit_index != NONE)
			distributed_on_foot_bound(player_index, unit_index, &bound);
		else
			distributed_host_speeds[player_index].unit_index = NONE;
		if (distributed_predictions[player_index].valid)
		{
			distributed_predictions[player_index].valid = FALSE;
			distributed_predictions[player_index].taken_host_time = NONE;
			/* (of the unit it has now: not one of a life before; and not
			from a co-op client still loading the host's BSP, whose player
			falls there with no floor under it) */
			if (unit_index != NONE && unit_index == state->unit_index &&
				unit_get(unit_index)->unit.player_index != NONE &&
				network_coop_player_has_structure_bsp(unit_get(unit_index)->unit.player_index))
			{
				distributed_take_prediction(player_index, unit_index, &bound);
			}
		}
		/* (what the host's next tick starts from) */
		if (unit_index != NONE)
		{
			struct object_datum *object = object_get(unit_index);

			distributed_host_speeds[player_index].velocity = object->object.translational_velocity;
			if (object->object.position.z > distributed_host_speeds[player_index].top_height)
				distributed_host_speeds[player_index].top_height = object->object.position.z;
		}
	}
}

/* (a client) the host's word on a player's unit */
/* (a client) the unit the host gives a player taken from any other player
that has it here first: a unit is one player's, and a player left holding
a unit given to another kept it after it was gone */
static void distributed_unit_release_others(
	long player_index,
	long unit_index)
{
	struct data_iterator iterator;
	struct player_datum *other;

	data_iterator_new(&iterator, player_data);
	while ((other = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (iterator.datum_index != player_index && other->unit_index == unit_index)
			network_player_detach_unit(iterator.datum_index);
	}
}

static void distributed_handle_unit_state(
	struct distributed_unit_state const *state)
{
	struct player_datum *player = distributed_player(state->player_index);
	long player_index;
	long unit_index;
	boolean alive = TEST_FLAG(state->flags, _distributed_unit_alive_bit);
	boolean local;

	if (!player)
		return;
	player_index = DATUM_INDEX_NEW(state->player_index, player->identifier);
	local = player->local_player_index != NONE;
	/* how it died, for when this machine's copy dies
	(network_distributed_player_killed) */
	if (state->player_index < MAXIMUM_TRACKED_PLAYERS)
	{
		struct distributed_death *death = &distributed_deaths[state->player_index];

		death->valid = !alive;
		death->killing_player_index = state->killing_player_index != NO_PLAYER ?
			state->killing_player_index : NONE;
		death->friendly_fire = TEST_FLAG(state->flags, _distributed_unit_friendly_fire_bit);
		death->killed_by_vehicle = TEST_FLAG(state->flags, _distributed_unit_killed_by_vehicle_bit);
		/* (the bit is a living player's shields') */
		death->killed_by_biped = !alive && TEST_FLAG(state->flags, _distributed_unit_killed_by_biped_bit);
	}
	unit_index = distributed_living_unit(player);
	if (!alive)
	{
		/* died on the host, who counts it. Its killing blow (network_damage.c)
		kills it here with the death the host's had, so it is given a while
		to come before the unit dies without one, as it falls. */
		if (unit_index != NONE && state->player_index < MAXIMUM_TRACKED_PLAYERS)
		{
			long *dead_since = &distributed_deaths[state->player_index].dead_since;

			if (*dead_since == NONE)
				*dead_since = game_time_get();
			else if (game_time_get() - *dead_since >= DEATH_BLOW_WAIT_TICKS)
				unit_kill_no_statistics(unit_index);
		}
		return;
	}
	if (state->player_index < MAXIMUM_TRACKED_PLAYERS)
		distributed_deaths[state->player_index].dead_since = NONE;
	/* spawned on the host: the host's unit is the player's here too, once
	this machine has it (network_objects.c) */
	if (state->unit_index == NONE || !network_objects_client_has(state->unit_index) ||
		!object_try_and_get_and_verify_type(state->unit_index, _object_mask_unit) ||
		TEST_FLAG(object_get(state->unit_index)->object.damage_flags, _object_dead_bit))
	{
		return;
	}
	if (player->unit_index != state->unit_index)
	{
		if (player->unit_index != NONE)
			network_player_detach_unit(player_index);
		/* (a respawn: its countdown's last beep, if this machine's countdown
		hadn't reached it, #1418) */
		else
			game_engine_client_respawned(player_index);
		distributed_unit_release_others(player_index, state->unit_index);
		network_player_attach_unit(player_index, state->unit_index);
		/* (a unit of a life this machine missed the end of, no player's
		now: unit_kill_no_statistics is for players' units only) */
		if (unit_index != NONE && unit_index != state->unit_index && !mcc_script_effects_preserve_body())
			unit_kill(unit_index);
	}
	unit_index = state->unit_index;
	/* the seat it rides: a client's own player's, once it has ridden
	otherwise for longer than its prediction takes to reach the host and
	come back (a player within the tracked ones, as players.c's datums are) */
	if (state->player_index < MAXIMUM_TRACKED_PLAYERS)
	{
		struct unit_datum *unit = unit_get(unit_index);
		long vehicle_index = unit->object.parent_object_index != NONE && unit->unit.parent_seat_index != NONE ?
			unit->object.parent_object_index : NONE;
		boolean same = vehicle_index == state->vehicle_index &&
			(vehicle_index == NONE || unit->unit.parent_seat_index == state->seat_index);
		short *disagreement = &distributed_seat_disagreements[state->player_index];

		if (same)
			*disagreement = 0;
		else if (!local HALO2(|| __extension__ ({ extern boolean h2_board_net_seat_now(long unit_index, long vehicle_index, short seat_index); h2_board_net_seat_now(unit_index, state->vehicle_index, state->seat_index); })) || ++*disagreement > MAX(SEAT_DISAGREEMENT_TICKS,
			(short)ceil(distributed_own_round_trip) + SEAT_DISAGREEMENT_SLACK_TICKS))
		{
			network_objects_set_seat(unit_index, state->vehicle_index, state->seat_index);
			*disagreement = 0;
		}
	}
	{
		struct damage_network_state damage;

		damage.shield_depleted = TEST_FLAG(state->flags, _distributed_unit_shield_depleted_bit);
		damage.shield_charging = TEST_FLAG(state->flags, _distributed_unit_shield_charging_bit);
		damage.shield_over_charging = TEST_FLAG(state->flags, _distributed_unit_shield_over_charging_bit);
		damage.body_vitality = distributed_vitality_unpack(state->body_vitality);
		damage.shield_vitality = distributed_vitality_unpack(state->shield_vitality);
		damage.current_body_damage = distributed_vitality_unpack(state->current_body_damage);
		damage.recent_body_damage = distributed_vitality_unpack(state->recent_body_damage);
		damage.current_shield_damage = distributed_vitality_unpack(state->current_shield_damage);
		damage.recent_shield_damage = distributed_vitality_unpack(state->recent_shield_damage);
		damage_set_network_state(unit_index, &damage);
	}
	/* the host's powerups (the host decides pickups) */
	{
		struct unit_datum *unit = unit_get(unit_index);

		csmemcpy(player->powerup_durations, state->powerup_durations, sizeof(player->powerup_durations));
		SET_FLAG(unit->unit.flags, _unit_active_camouflaged_bit,
			TEST_FLAG(state->unit_flags, _distributed_unit_camouflaged_bit));
		SET_FLAG(unit->unit.flags, _unit_super_camouflaged_bit,
			TEST_FLAG(state->unit_flags, _distributed_unit_super_camouflaged_bit));
		unit->unit.active_camouflage = (real)state->active_camouflage / 255.0f;
	}
	if (TEST_FLAG(state->flags, _distributed_unit_placed_bit) &&
		object_get(unit_index)->object.parent_object_index == NONE)
	{
		real_point3d before = object_get(unit_index)->object.position;

		if (local)
			distributed_correct_own_unit(player, unit_index, state);
		else
		{
			distributed_apply_state(_net_monitor_remote_player, unit_index, state, &state->position,
				REMOTE_CORRECTION_TOLERANCE,
				REMOTE_BLEND_DISTANCE, 0.0f, 0.0f);
		}
		/* moved further than a step at once (the host's teleporter sent
		it): on the teleporter it lands on, as a teleporter leaves the
		player it sends, so that this machine's does not send it back each
		time the host's word puts it there until it steps off
		(game_engine_update_teleporter) */
		if (distance_squared3d(&before, &object_get(unit_index)->object.position) > 1.0f)
		{
			player->teleporter_index = find_netgame_flag(&object_get(unit_index)->object.position, 1.0f, 0.0f,
				_netgame_flag_teleporter_source, NONE);
		}
	}
}

/* (a client) the host's word on every player's unit */
static void distributed_handle_unit_states(
	byte const *data,
	byte const *end,
	short count)
{
	short index;

	for (index = 0; index < count; index++)
	{
		struct distributed_unit_state state;
		word size = distributed_unit_state_read(data, end, &state);

		if (!size)
			break;
		data += size;
		net_monitor_unit_state(state.player_index);
		distributed_handle_unit_state(&state);
	}
}

/* ---------- input */

/* (a client) its own players' input of the tick just run, with the buttons
of the ticks before it, to the host */
static void distributed_client_send_inputs(
	void)
{
	struct
	{
		struct distributed_message_header header;
		struct distributed_player_input inputs[MAXIMUM_LOCAL_PLAYERS];
	} message;
	short count = 0;
	short local_player_index;

	for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
	{
		long player_index = local_player_get_player_index(local_player_index);
		struct distributed_player_input *input = &message.inputs[count];

		if (player_index == NONE)
			continue;
		csmemset(input, 0, sizeof(*input));
		if (!update_client_distributed_input(local_player_index, &input->tick, &input->action, input->control_flags))
			continue;
		input->player_index = distributed_player_to_byte(player_index);
		input->structure_bsp_index = (byte)global_structure_bsp_index_get();
		input->host_time = distributed_host_time;
		count++;
	}
	if (count)
	{
		distributed_send(&message, _distributed_message_player_inputs, count,
			(word)(sizeof(message.header) + count * sizeof(struct distributed_player_input)), _distributed_to_host);
	}
}

/* (the host, in co-op) where each client player's input last faced, by
absolute index: how far it turns between inputs is its looking around */
static struct
{
	boolean valid;
	real_euler_angles2d facing;
} distributed_input_facings[MAXIMUM_TRACKED_PLAYERS];

/* (the host) whether each player's last input said it plays without
friendly fire (a co-op client's choice: byte 2 of its input entry), by
absolute index. Recorded as read; the host's own friendly fire setting
decides what hurts. */
static boolean distributed_coop_declined[MAXIMUM_TRACKED_PLAYERS];

/* (the host) each client player's input as it last changed, and when
(system_milliseconds), for a dedicated server's AFK limit
(port/common/server/host/server_conduct.c): the same input again and again is none */
static struct
{
	boolean valid;
	struct conduct_input input;
	unsigned long time;
} distributed_input_activity[MAXIMUM_TRACKED_PLAYERS];

/* (the host) when a client's player's input last was input (conduct_rules.h),
system_milliseconds; 0 if it sent none this game */
unsigned long network_distributed_player_input_time(
	short player_index)
{
	if (player_index < 0 || player_index >= MAXIMUM_TRACKED_PLAYERS || !distributed_input_activity[player_index].valid)
		return 0;
	return distributed_input_activity[player_index].time ? distributed_input_activity[player_index].time : 1;
}

static void distributed_note_input_activity(
	short player_index,
	struct player_action const *action)
{
	struct conduct_input input;

	csmemset(&input, 0, sizeof(input));
	input.control_flags = action->control_flags;
	input.yaw = action->desired_facing.yaw;
	input.pitch = action->desired_facing.pitch;
	input.throttle_i = action->throttle.i;
	input.throttle_j = action->throttle.j;
	input.primary_trigger = action->primary_trigger;
	input.weapon_index = action->desired_weapon_index;
	input.grenade_index = action->desired_grenade_index;
	input.zoom_level = action->desired_zoom_level;
	/* (the first: input, as the player just came) */
	if (!distributed_input_activity[player_index].valid ||
		conduct_input_active(&distributed_input_activity[player_index].input, &input))
	{
		distributed_input_activity[player_index].time = system_milliseconds();
	}
	distributed_input_activity[player_index].valid = TRUE;
	distributed_input_activity[player_index].input = input;
}

/* (the host, in co-op) a client player's input counted in the scripts'
action tests, as a local player's is (player_control_action_test_note) */
static void distributed_note_input_actions(
	short player_index,
	struct player_action const *action)
{
	real_euler_angles2d turn = { 0.0f, 0.0f };

	if (distributed_input_facings[player_index].valid)
	{
		turn.yaw = action->desired_facing.yaw - distributed_input_facings[player_index].facing.yaw;
		turn.pitch = action->desired_facing.pitch - distributed_input_facings[player_index].facing.pitch;
		/* (the short way round) */
		if (turn.yaw > _pi)
			turn.yaw -= 2.0f * _pi;
		else if (turn.yaw < -_pi)
			turn.yaw += 2.0f * _pi;
	}
	distributed_input_facings[player_index].valid = TRUE;
	distributed_input_facings[player_index].facing = action->desired_facing;
	player_control_action_test_note(action->control_flags, &turn, &action->throttle, action->primary_trigger);
}

/* (the host) a client's players' input, and from it (once a message) how
long a message takes that client and back */
static void distributed_handle_inputs(
	long machine_index,
	struct distributed_player_input const *inputs,
	short count)
{
	long host_time = NONE;
	short index;

	for (index = 0; index < count; index++)
	{
		struct distributed_player_input const *input = &inputs[index];
		struct player_datum *player;
		struct player_action action;

		if (input->player_index >= MAXIMUM_TRACKED_PLAYERS ||
			!distributed_machine_has_player(machine_index, input->player_index))
		{
			continue;
		}
		player = distributed_player(input->player_index);
		if (!player)
			continue;
		/* (the sticks and the trigger no further than a controller's) */
		action = input->action;
		action.throttle.i = PIN(action.throttle.i, -1.0f, 1.0f);
		action.throttle.j = PIN(action.throttle.j, -1.0f, 1.0f);
		action.primary_trigger = PIN(action.primary_trigger, 0.0f, 1.0f);
		/* (a spectator's buttons pick whom it watches: not counted) */
		if (network_coop_active() && player->unit_index != NONE)
			distributed_note_input_actions(input->player_index, &action);
		network_coop_note_player_structure_bsp(input->player_index, input->structure_bsp_index);
		/* (whether the player declined friendly fire: any value but 0; kept
		for the player, which no rule of this host uses yet) */
		distributed_coop_declined[input->player_index] = input->coop_no_friendly_fire != 0;
		distributed_note_input_activity(input->player_index, &action);
		update_server_handle_distributed_input(DATUM_INDEX_NEW(input->player_index, player->identifier), input->tick,
			&action, input->control_flags, DISTRIBUTED_INPUT_HISTORY);
		if (input->host_time != NONE && (host_time == NONE || input->host_time > host_time))
			host_time = input->host_time;
	}
	if (host_time != NONE && machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
	{
		long sample = game_time_get() - host_time;

		/* (a longer one as the longest taken) */
		if (sample >= 0)
		{
			sample = MIN(sample, MAXIMUM_ROUND_TRIP_TICKS);
			/* (as TCP smooths its own: an eighth, a quarter) */
			if (!distributed_round_trips[machine_index].valid)
			{
				distributed_round_trips[machine_index].valid = TRUE;
				distributed_round_trips[machine_index].average = (real)sample;
				distributed_round_trips[machine_index].deviation = (real)sample / 2.0f;
			}
			else
			{
				real difference = (real)sample - distributed_round_trips[machine_index].average;

				distributed_round_trips[machine_index].average += difference / 8.0f;
				distributed_round_trips[machine_index].deviation +=
					((real)fabs(difference) - distributed_round_trips[machine_index].deviation) / 4.0f;
			}
		}
	}
}

/* the cluster the object (or what it rides) is in, NONE for none */
static short distributed_object_cluster(
	long object_index)
{
	struct object_datum *object = object_get(object_index);

	while (object->object.parent_object_index != NONE)
		object = object_get(object->object.parent_object_index);
	return object->object.location.cluster_index;
}

/* the player's input as the host's tick ran it, in fewer bytes; whether
their buttons or choices changed in the ticks it carries */
static boolean distributed_relayed_action_from(
	short player_index,
	struct player_action const **recent,
	short const *recent_counts,
	struct distributed_relayed_action *relayed)
{
	struct player_action const *action = &recent[0][player_index];
	real throttle_i = action->throttle.i > 1.0f ? 1.0f : action->throttle.i < -1.0f ? -1.0f : action->throttle.i;
	real throttle_j = action->throttle.j > 1.0f ? 1.0f : action->throttle.j < -1.0f ? -1.0f : action->throttle.j;
	real trigger = action->primary_trigger > 1.0f ? 1.0f : action->primary_trigger < 0.0f ? 0.0f :
		action->primary_trigger;
	boolean changed = FALSE;
	short history;

	csmemset(relayed, 0, sizeof(*relayed));
	relayed->player_index = (byte)player_index;
	relayed->desired_weapon_index = (signed char)action->desired_weapon_index;
	relayed->desired_grenade_index = (signed char)action->desired_grenade_index;
	relayed->desired_zoom_level = (signed char)MIN(action->desired_zoom_level, 127);
	for (history = 0; history < DISTRIBUTED_INPUT_HISTORY; history++)
	{
		struct player_action const *past = recent[history] && player_index < recent_counts[history] ?
			&recent[history][player_index] : NULL;

		relayed->control_flags[history] = past ? (unsigned short)past->control_flags : 0;
		if (history > 0 && (!past || relayed->control_flags[history] != relayed->control_flags[history - 1] ||
			past->desired_weapon_index != action->desired_weapon_index ||
			past->desired_grenade_index != action->desired_grenade_index ||
			past->desired_zoom_level != action->desired_zoom_level))
		{
			changed = TRUE;
		}
	}
	relayed->yaw = distributed_angle_pack(action->desired_facing.yaw);
	relayed->pitch = distributed_angle_pack(action->desired_facing.pitch);
	relayed->throttle_i = (signed char)(long)floor(throttle_i * 127.0f + 0.5f);
	relayed->throttle_j = (signed char)(long)floor(throttle_j * 127.0f + 0.5f);
	relayed->primary_trigger = (byte)(long)floor(trigger * 255.0f + 0.5f);
	return changed;
}

/* the action's bytes on the wire (at most
DISTRIBUTED_RELAYED_ACTION_MAXIMUM_SIZE): its player and parts, the
choices, facing, sticks and trigger, the latest tick's buttons, and those of
the ticks before only where they differ from the tick after's
(distributed_relayed_action_read) */
static word distributed_relayed_action_write(
	struct distributed_relayed_action const *relayed,
	byte *buffer)
{
	byte parts = 0;
	byte *cursor = buffer + 2;
	short history;

	cursor = distributed_put(cursor, &relayed->desired_weapon_index, sizeof(relayed->desired_weapon_index));
	cursor = distributed_put(cursor, &relayed->desired_grenade_index, sizeof(relayed->desired_grenade_index));
	cursor = distributed_put(cursor, &relayed->desired_zoom_level, sizeof(relayed->desired_zoom_level));
	cursor = distributed_put(cursor, &relayed->yaw, sizeof(relayed->yaw));
	cursor = distributed_put(cursor, &relayed->pitch, sizeof(relayed->pitch));
	cursor = distributed_put(cursor, &relayed->throttle_i, sizeof(relayed->throttle_i));
	cursor = distributed_put(cursor, &relayed->throttle_j, sizeof(relayed->throttle_j));
	cursor = distributed_put(cursor, &relayed->primary_trigger, sizeof(relayed->primary_trigger));
	cursor = distributed_put(cursor, &relayed->control_flags[0], sizeof(relayed->control_flags[0]));
	for (history = 1; history < DISTRIBUTED_INPUT_HISTORY; history++)
	{
		if (relayed->control_flags[history] != relayed->control_flags[history - 1])
		{
			SET_FLAG(parts, history - 1, TRUE);
			cursor = distributed_put(cursor, &relayed->control_flags[history], sizeof(relayed->control_flags[history]));
		}
	}
	buffer[0] = relayed->player_index;
	buffer[1] = parts;
	return (word)(cursor - buffer);
}

/* an action from its bytes on the wire, no further than end: the bytes it
took, 0 for none that make one */
static word distributed_relayed_action_read(
	byte const *buffer,
	byte const *end,
	struct distributed_relayed_action *relayed)
{
	byte const *cursor = buffer;
	byte parts;
	short history;

	csmemset(relayed, 0, sizeof(*relayed));
	if (!distributed_take(&cursor, end, &relayed->player_index, sizeof(relayed->player_index)) ||
		!distributed_take(&cursor, end, &parts, sizeof(parts)) ||
		!distributed_take(&cursor, end, &relayed->desired_weapon_index, sizeof(relayed->desired_weapon_index)) ||
		!distributed_take(&cursor, end, &relayed->desired_grenade_index, sizeof(relayed->desired_grenade_index)) ||
		!distributed_take(&cursor, end, &relayed->desired_zoom_level, sizeof(relayed->desired_zoom_level)) ||
		!distributed_take(&cursor, end, &relayed->yaw, sizeof(relayed->yaw)) ||
		!distributed_take(&cursor, end, &relayed->pitch, sizeof(relayed->pitch)) ||
		!distributed_take(&cursor, end, &relayed->throttle_i, sizeof(relayed->throttle_i)) ||
		!distributed_take(&cursor, end, &relayed->throttle_j, sizeof(relayed->throttle_j)) ||
		!distributed_take(&cursor, end, &relayed->primary_trigger, sizeof(relayed->primary_trigger)) ||
		!distributed_take(&cursor, end, &relayed->control_flags[0], sizeof(relayed->control_flags[0])))
	{
		return 0;
	}
	for (history = 1; history < DISTRIBUTED_INPUT_HISTORY; history++)
	{
		if (!TEST_FLAG(parts, history - 1))
			relayed->control_flags[history] = relayed->control_flags[history - 1];
		else if (!distributed_take(&cursor, end, &relayed->control_flags[history],
			sizeof(relayed->control_flags[history])))
		{
			return 0;
		}
	}
	return (word)(cursor - buffer);
}

/* (the host) what each client is sent this tick of every player: their unit,
and their input as its last tick ran it (with the buttons of the ticks
before it). Those near the client's own players every tick, those further,
or out of their sight, less often (NEAR_PLAYER_DISTANCE), and those dead or
not yet spawned as those out of sight; whose life, seat or shields' state
changed, or who came into sight, at once; whose buttons changed lately,
their input every tick; one who has left the game, only a change. A
client's own players' units every tick, their input never (it has its own),
and no dead player's input (it drives nothing). A client whose players are
dead watches from where they last were alive. Decided before the damage is
sent (network_damage.c), which goes where the players it hurt do; sent
after it (distributed_host_send_players). */
static void distributed_host_plan_players(
	void)
{
	static boolean present[MAXIMUM_TRACKED_PLAYERS];
	static boolean changed[MAXIMUM_TRACKED_PLAYERS];
	static boolean has_action[MAXIMUM_TRACKED_PLAYERS];
	static boolean action_changed[MAXIMUM_TRACKED_PLAYERS];
	static boolean quit[MAXIMUM_TRACKED_PLAYERS];
	static real_point3d origins[MAXIMUM_TRACKED_PLAYERS];
	static short clusters[MAXIMUM_TRACKED_PLAYERS];
	static boolean placed[MAXIMUM_TRACKED_PLAYERS];
	long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short machine_count = distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
	struct structure_bsp *structure_bsp = global_structure_bsp_get();
	short cluster_count = structure_bsp ? (short)structure_bsp->clusters.count : 0;
	long now = game_time_get();
	struct player_action const *recent[DISTRIBUTED_INPUT_HISTORY];
	short recent_counts[DISTRIBUTED_INPUT_HISTORY];
	short player_index;
	short machine_number;
	short history;

	distributed_host_update_number = update_server_ticked_update_number();
	for (history = 0; history < DISTRIBUTED_INPUT_HISTORY; history++)
	{
		recent[history] = distributed_host_update_number != NONE ?
			update_server_update_actions(distributed_host_update_number - history, &recent_counts[history]) : NULL;
	}
	csmemset(distributed_sends, 0, sizeof(distributed_sends));
	/* (the client each player is on) */
	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
		distributed_player_machines[player_index] = NONE;
	for (machine_number = 0; machine_number < machine_count; machine_number++)
	{
		long *player_list = machine_get_player_list(machine_indices[machine_number]);
		short local_player_index;

		for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
		{
			short index = player_list[local_player_index] != NONE ?
				(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_list[local_player_index]) : NONE;

			if (index >= 0 && index < MAXIMUM_TRACKED_PLAYERS)
				distributed_player_machines[index] = machine_indices[machine_number];
		}
	}
	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
	{
		struct player_datum *player = distributed_player(player_index);
		struct distributed_unit_state *state = &distributed_host_states[player_index];
		long unit_index;

		present[player_index] = player != NULL;
		placed[player_index] = FALSE;
		has_action[player_index] = FALSE;
		if (!player)
			continue;
		quit[player_index] = player->quit_out_of_game;
		distributed_state_from_player(player_index, state);
		unit_index = distributed_living_unit(player);
		if (unit_index != NONE)
		{
			object_get_origin(unit_index, &origins[player_index]);
			clusters[player_index] = distributed_object_cluster(unit_index);
			placed[player_index] = TRUE;
		}
		changed[player_index] =
			/* (the predicted bit is its own client's alone) */
			distributed_sent_units[player_index].flags != (byte)(state->flags & ~FLAG(_distributed_unit_predicted_bit)) ||
			distributed_sent_units[player_index].unit_index != state->unit_index ||
			distributed_sent_units[player_index].vehicle_index != state->vehicle_index ||
			distributed_sent_units[player_index].seat_index != state->seat_index;
		distributed_sent_units[player_index].flags = (byte)(state->flags & ~FLAG(_distributed_unit_predicted_bit));
		distributed_sent_units[player_index].unit_index = state->unit_index;
		distributed_sent_units[player_index].vehicle_index = state->vehicle_index;
		distributed_sent_units[player_index].seat_index = state->seat_index;
		if (placed[player_index] && recent[0] && player_index < recent_counts[0])
		{
			has_action[player_index] = TRUE;
			action_changed[player_index] = distributed_relayed_action_from(player_index, recent, recent_counts,
				&distributed_host_actions[player_index]);
		}
	}
	for (machine_number = 0; machine_number < machine_count; machine_number++)
	{
		long machine_index = machine_indices[machine_number];
		long *player_list = machine_get_player_list(machine_index);
		real_point3d viewers[MAXIMUM_LOCAL_PLAYERS];
		unsigned long *viewer_pvs[MAXIMUM_LOCAL_PLAYERS];
		real_vector3d viewer_aims[MAXIMUM_LOCAL_PLAYERS];
		boolean viewer_scoped[MAXIMUM_LOCAL_PLAYERS];
		short viewer_count = 0;
		short index;

		/* its players where they are, or were when last alive (each viewer's
		row of the map's potentially visible set) */
		for (index = 0; index < MAXIMUM_LOCAL_PLAYERS; index++)
		{
			short viewer_index = player_list[index] != NONE ?
				(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_list[index]) : NONE;
			struct distributed_viewer *viewer = &distributed_viewers[machine_index][index];
			boolean scoped = FALSE;

			if (viewer_index < 0 || viewer_index >= MAXIMUM_TRACKED_PLAYERS)
				viewer->valid = FALSE;
			else if (placed[viewer_index])
			{
				struct unit_datum *unit = unit_get(distributed_living_unit(distributed_player(viewer_index)));

				viewer->valid = TRUE;
				viewer->cluster_index = clusters[viewer_index];
				viewer->position = origins[viewer_index];
				viewer->aim = unit->unit.aiming_vector;
				/* (NONE unzoomed: a char, which is unsigned on ARM) */
				scoped = (signed char)unit->unit.current_zoom_level >= 0;
			}
			if (!viewer->valid)
				continue;
			viewers[viewer_count] = viewer->position;
			viewer_pvs[viewer_count] = viewer->cluster_index >= 0 && viewer->cluster_index < cluster_count ?
				structure_bsp_get_cluster_pvs(structure_bsp, viewer->cluster_index) : NULL;
			viewer_aims[viewer_count] = viewer->aim;
			viewer_scoped[viewer_count++] = scoped;
		}
		for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
		{
			boolean own = distributed_player_machines[player_index] == machine_index;
			byte *sends = &distributed_sends[machine_index][player_index];
			boolean send = FALSE;
			boolean seen = TRUE;
			short period = 1;

			if (!present[player_index] || (quit[player_index] && !own && !changed[player_index]))
				continue;
			if (!own && !placed[player_index])
			{
				/* (dead, or not yet spawned: a spawn is a change, sent at once) */
				period = HIDDEN_PLAYER_PERIOD_TICKS;
				distributed_seen[machine_index][player_index] = TRUE;
			}
			/* (a client that has had no player alive watches anyone) */
			else if (!own && viewer_count)
			{
				real distances_squared[MAXIMUM_LOCAL_PLAYERS];
				boolean sees[MAXIMUM_LOCAL_PLAYERS];
				short to = clusters[player_index];
				real nearest = -1.0f;
				boolean visible = FALSE;

				for (index = 0; index < viewer_count; index++)
				{
					real dx = origins[player_index].x - viewers[index].x;
					real dy = origins[player_index].y - viewers[index].y;
					real dz = origins[player_index].z - viewers[index].z;

					distances_squared[index] = dx * dx + dy * dy + dz * dz;
					if (nearest < 0.0f || distances_squared[index] < nearest)
						nearest = distances_squared[index];
					/* (outside the map's clusters: in sight, to be safe) */
					sees[index] = !viewer_pvs[index] || to < 0 || to >= cluster_count ||
						BIT_VECTOR_TEST_FLAG(viewer_pvs[index], to);
					visible |= sees[index];
				}
				period = !visible ? HIDDEN_PLAYER_PERIOD_TICKS :
					nearest < NEAR_PLAYER_DISTANCE * NEAR_PLAYER_DISTANCE ? 1 :
					nearest < MIDDLE_PLAYER_DISTANCE * MIDDLE_PLAYER_DISTANCE ? 2 :
					nearest < FAR_PLAYER_DISTANCE * FAR_PLAYER_DISTANCE ? 3 : 4;
				/* (came into sight: at once) */
				if (visible && !distributed_seen[machine_index][player_index])
					send = TRUE;
				distributed_seen[machine_index][player_index] = visible;
				seen = visible;
				/* aimed near, when not sent this tick otherwise: the cosine of the
				angle off the aim, compared squared (along / distance >= cosine) */
				if (!send && !changed[player_index] && period > 1 && (now + player_index) % period != 0)
				{
					short aimed_period = HIDDEN_PLAYER_PERIOD_TICKS;

					for (index = 0; index < viewer_count; index++)
					{
						real along;

						if (!sees[index])
							continue;
						along = (origins[player_index].x - viewers[index].x) * viewer_aims[index].i +
							(origins[player_index].y - viewers[index].y) * viewer_aims[index].j +
							(origins[player_index].z - viewers[index].z) * viewer_aims[index].k;
						if (along > 0.0f && viewer_scoped[index] &&
							along * along >= SCOPED_AT_COSINE * SCOPED_AT_COSINE * distances_squared[index])
						{
							aimed_period = 1;
						}
						else if (along > 0.0f &&
							along * along >= AIMED_AT_COSINE * AIMED_AT_COSINE * distances_squared[index])
						{
							aimed_period = MIN(aimed_period, 2);
						}
					}
					period = MIN(period, aimed_period);
				}
			}
			else
			{
				distributed_seen[machine_index][player_index] = TRUE;
			}
			send |= changed[player_index] || (now + player_index) % period == 0;
			if (seen || own)
				SET_FLAG(*sends, _distributed_send_sees_bit, TRUE);
			if (send || own)
				SET_FLAG(*sends, _distributed_send_state_bit, TRUE);
			if (!own && has_action[player_index] && (send || action_changed[player_index]))
				SET_FLAG(*sends, _distributed_send_action_bit, TRUE);
		}
	}
}

/* (the host) to each client what distributed_host_plan_players decided, the
input before the units, as the host's tick had them */
static void distributed_host_send_players(
	void)
{
	long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short machine_count = distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
	short machine_number;

	for (machine_number = 0; machine_number < machine_count; machine_number++)
	{
		long machine_index = machine_indices[machine_number];
		short player_index;

		distributed_packer_begin(&distributed_packer, (short)machine_index, _distributed_message_relayed_actions,
			&distributed_host_update_number, sizeof(distributed_host_update_number));
		for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
		{
			byte entry[DISTRIBUTED_RELAYED_ACTION_MAXIMUM_SIZE];

			if (TEST_FLAG(distributed_sends[machine_index][player_index], _distributed_send_action_bit))
			{
				distributed_packer_add(&distributed_packer, entry,
					distributed_relayed_action_write(&distributed_host_actions[player_index], entry));
			}
		}
		distributed_packer_flush(&distributed_packer);
		distributed_packer_begin(&distributed_packer, (short)machine_index, _distributed_message_unit_states, NULL, 0);
		for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
		{
			byte entry[DISTRIBUTED_UNIT_STATE_MAXIMUM_SIZE];

			if (TEST_FLAG(distributed_sends[machine_index][player_index], _distributed_send_state_bit))
			{
				distributed_packer_add(&distributed_packer, entry,
					distributed_unit_state_write(&distributed_host_states[player_index],
						distributed_player_machines[player_index] == machine_index, entry));
			}
		}
		distributed_packer_flush(&distributed_packer);
	}
}

/* (a client) the host's input for its players, for the others it drives:
the host's update, then each player's */
static void distributed_handle_actions(
	byte const *data,
	byte const *end,
	short count)
{
	long update_number;
	short index;

	if (!distributed_take(&data, end, &update_number, sizeof(update_number)))
		return;
	for (index = 0; index < count; index++)
	{
		struct distributed_relayed_action relayed;
		struct player_action action;
		word size = distributed_relayed_action_read(data, end, &relayed);

		if (!size)
			break;
		data += size;
		csmemset(&action, 0, sizeof(action));
		action.control_flags = relayed.control_flags[0];
		action.desired_facing.yaw = distributed_angle_unpack(relayed.yaw, FALSE);
		action.desired_facing.pitch = distributed_angle_unpack(relayed.pitch, TRUE);
		action.throttle.i = PIN((real)relayed.throttle_i / 127.0f, -1.0f, 1.0f);
		action.throttle.j = PIN((real)relayed.throttle_j / 127.0f, -1.0f, 1.0f);
		action.primary_trigger = (real)relayed.primary_trigger / 255.0f;
		action.desired_weapon_index = relayed.desired_weapon_index;
		action.desired_grenade_index = relayed.desired_grenade_index;
		action.desired_zoom_level = relayed.desired_zoom_level;
		update_client_handle_relayed_action(relayed.player_index, update_number, &action,
			relayed.control_flags, DISTRIBUTED_INPUT_HISTORY, TRUE);
	}
}

/* ---------- deaths */

/* a player died (game_engine_player_killed, before it announces who killed
whom): the host notes who killed them for its clients; on a client, whose
copy of the death knows nothing of the killer, the host's killer, as this
machine has them */
void network_distributed_player_killed(
	long *killing_player_index,
	long *killing_object_index,
	long dead_player_index,
	boolean *friendly_fire)
{
	short dead_absolute_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index);
	struct distributed_death *death;

	if (dead_absolute_index < 0 || dead_absolute_index >= MAXIMUM_TRACKED_PLAYERS)
		return;
	death = &distributed_deaths[dead_absolute_index];
	if (game_connection() == _game_connection_network_server)
	{
		struct object_datum *killing_object = *killing_object_index != NONE ?
			object_try_and_get(*killing_object_index) : NULL;

		death->valid = TRUE;
		death->killing_player_index = *killing_player_index != NONE ?
			(short)DATUM_INDEX_TO_ABSOLUTE_INDEX(*killing_player_index) : NONE;
		death->friendly_fire = *friendly_fire;
		death->killed_by_vehicle = *killing_player_index == NONE && killing_object &&
			killing_object->object.type == _object_type_vehicle;
		death->killed_by_biped = *killing_player_index == NONE && killing_object &&
			killing_object->object.type == _object_type_biped;
#ifdef HALO_GAME_BROWSER
		/* (a death that counts nothing, Bomb's blast taking the scoring
		team's own: the player's own, by a vehicle, which no other death
		is; a client before this took it as the player's own) */
		if (game_engine_bomb_silent_death(*killing_player_index, dead_player_index, *friendly_fire))
			death->killed_by_vehicle = TRUE;
#endif
		distributed_statistics_due = TRUE;
	}
	else if (game_connection() == _game_connection_network_client && death->valid)
	{
		struct player_datum *killing_player = death->killing_player_index != NONE ?
			distributed_player(death->killing_player_index) : NULL;

		*friendly_fire = death->friendly_fire;
		*killing_player_index = NONE;
		if (killing_player)
		{
			*killing_player_index = DATUM_INDEX_NEW(death->killing_player_index, killing_player->identifier);
			*killing_object_index = killing_player->unit_index;
		}
		/* (an empty vehicle's: the one that did it, the same object here) */
		else if (!death->killed_by_vehicle || *killing_object_index == NONE ||
			!object_try_and_get(*killing_object_index) ||
			object_get(*killing_object_index)->object.type != _object_type_vehicle)
		{
			*killing_object_index = NONE;
		}
	}
}

/* (a client) whether the host's word on a player's death is that it counts
nothing (network_distributed_player_killed) */
boolean network_distributed_death_silent(
	long dead_player_index)
{
	short dead_absolute_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index);
	struct distributed_death const *death;

	if (dead_absolute_index < 0 || dead_absolute_index >= MAXIMUM_TRACKED_PLAYERS)
		return FALSE;
	death = &distributed_deaths[dead_absolute_index];
	return death->valid && death->killing_player_index == dead_absolute_index && death->killed_by_vehicle;
}

/* (a client) whether the host says that a biped no player's, an actor,
killed this player: this machine may not have the one that did it */
boolean network_distributed_player_killed_by_biped(
	long dead_player_index)
{
	short dead_absolute_index = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(dead_player_index);

	return game_connection() == _game_connection_network_client &&
		dead_absolute_index >= 0 && dead_absolute_index < MAXIMUM_TRACKED_PLAYERS &&
		distributed_deaths[dead_absolute_index].valid &&
		distributed_deaths[dead_absolute_index].killing_player_index == NONE &&
		distributed_deaths[dead_absolute_index].killed_by_biped;
}

/* (a client) the host's word on how a player died, with the damage that
killed them (network_damage.c), before this machine's copy dies */
void distributed_set_death(
	short dead_player_index,
	byte killing_player_index,
	boolean friendly_fire,
	boolean killed_by_vehicle,
	boolean killed_by_biped)
{
	struct distributed_death *death;

	if (dead_player_index < 0 || dead_player_index >= MAXIMUM_TRACKED_PLAYERS)
		return;
	death = &distributed_deaths[dead_player_index];
	death->valid = TRUE;
	death->killing_player_index = killing_player_index != NO_PLAYER ? killing_player_index : NONE;
	death->friendly_fire = friendly_fire;
	death->killed_by_vehicle = killed_by_vehicle;
	death->killed_by_biped = killed_by_biped;
}

/* (the host) how a player died, for the damage that killed them */
boolean distributed_get_death(
	short dead_player_index,
	byte *killing_player_index,
	boolean *friendly_fire,
	boolean *killed_by_vehicle,
	boolean *killed_by_biped)
{
	struct distributed_death const *death;

	if (dead_player_index < 0 || dead_player_index >= MAXIMUM_TRACKED_PLAYERS)
		return FALSE;
	death = &distributed_deaths[dead_player_index];
	*killing_player_index = death->killing_player_index != NONE ? (byte)death->killing_player_index : NO_PLAYER;
	*friendly_fire = death->friendly_fire;
	*killed_by_vehicle = death->killed_by_vehicle;
	*killed_by_biped = death->killed_by_biped;
	return death->valid;
}

/* ---------- pickups */

/* (the host) a player on another machine picked something up (players.c),
for that machine to show */
void network_distributed_player_picked_up(
	long player_index,
	short kind,
	long definition_index,
	short count)
{
	struct distributed_pickup *pickup;

	if (game_connection() != _game_connection_network_server ||
		distributed_pickup_count >= MAXIMUM_PICKUPS_PER_TICK)
	{
		return;
	}
	pickup = &distributed_pickups[distributed_pickup_count++];
	pickup->player_index = distributed_player_to_byte(player_index);
	pickup->kind = (byte)kind;
	pickup->count = count;
	pickup->definition_index = definition_index;
}

/* (the host) each machine what its players picked up (no other machine
shows it) */
static void distributed_send_pickups(
	void)
{
	struct
	{
		struct distributed_message_header header;
		struct distributed_pickup pickups[MAXIMUM_PICKUPS_PER_TICK];
	} message;
	short index;

	for (index = 0; index < distributed_pickup_count; index++)
	{
		long machine_index = distributed_player_machine(distributed_pickups[index].player_index);
		short other;
		short count = 0;

		/* (each machine once, with all of its players') */
		for (other = 0; other < index; other++)
		{
			if (distributed_player_machine(distributed_pickups[other].player_index) == machine_index)
				break;
		}
		if (machine_index == NONE || other < index)
			continue;
		for (other = index; other < distributed_pickup_count; other++)
		{
			if (distributed_player_machine(distributed_pickups[other].player_index) == machine_index)
				message.pickups[count++] = distributed_pickups[other];
		}
		distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_pickups, count,
			(word)(sizeof(message.header) + count * sizeof(struct distributed_pickup)));
	}
	distributed_pickup_count = 0;
}

/* ---------- statistics */

/* the bytes' checksum (FNV-1a) */
static unsigned long distributed_checksum(
	void const *data,
	long size)
{
	byte const *bytes = (byte const *)data;
	unsigned long checksum = 2166136261UL;
	long index;

	for (index = 0; index < size; index++)
		checksum = (checksum ^ bytes[index]) * 16777619UL;
	return checksum;
}

/* (the host) every player's ping (distributed_player_ping), for the
clients' scoreboards */
static void distributed_send_pings(
	void)
{
	struct distributed_pings_message message;
	short limit = MIN(MAXIMUM_PINGS_PER_MESSAGE, RELIABLE_ENTRIES(struct distributed_player_ping));
	short count = 0;
	short player_index;

	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
	{
		long ping = distributed_player_ping(player_index);

		if (!distributed_player(player_index))
			continue;
		message.players[count].player_index = (byte)player_index;
		message.players[count].pad = 0;
		message.players[count].milliseconds = ping == NONE ? UNKNOWN_PING : (word)MIN(ping, UNKNOWN_PING - 1);
		count++;
		if (count == limit)
		{
			distributed_send(&message, _distributed_message_pings, count,
				(word)(sizeof(message.header) + count * sizeof(struct distributed_player_ping)),
				_distributed_to_clients);
			count = 0;
		}
	}
	if (count)
	{
		distributed_send(&message, _distributed_message_pings, count,
			(word)(sizeof(message.header) + count * sizeof(struct distributed_player_ping)),
			_distributed_to_clients);
	}
}

/* ---------- the aim assist policy */

/* the message (NETWORK_RULES_AIM_ASSIST_SIZE bytes) */
struct distributed_aim_assist_message
{
	struct distributed_message_header header;
	word block_mouse;
	word reserved;
};

typedef char distributed_aim_assist_message_size_assert[
	sizeof(struct distributed_aim_assist_message) == NETWORK_RULES_AIM_ASSIST_SIZE &&
	offsetof(struct distributed_aim_assist_message, block_mouse) == 8 &&
	offsetof(struct distributed_aim_assist_message, reserved) == 10 ? 1 : -1];

/* the version that has the policy (a host of an older one cannot speak it) */
#define AIM_ASSIST_POLICY_NETWORK_VERSION 32

/* a client: whether the host's policy blocks the mouse's magnetism. Blocked
at the start of every game until the host speaks, so that a client cannot opt
in before it does; a host of a version before the policy cannot speak, so its
games allow what the player's own setting does. */
static boolean distributed_aim_assist_blocked_by_host = TRUE;
/* the host: the value last sent (NONE: none this game) */
static long distributed_aim_assist_sent = NONE;

static boolean distributed_aim_assist_setting(
	void)
{
	return config_boolean("network.block_mouse_aim_assist") != 0;
}

boolean network_aim_assist_blocked(
	void)
{
	short connection = game_connection();

#ifdef HALO_GAME_BROWSER
	/* (Hardcore: no aim assist for any device, game_modes.c) */
	{
		boolean game_mode_no_aim_assist(void);

		if (game_in_progress() && !main_menu_is_active() && game_mode_no_aim_assist())
			return TRUE;
	}
#endif
	return network_rules_aim_assist_blocks(game_in_progress(), main_menu_is_active(),
		connection == _game_connection_network_server, connection == _game_connection_network_client,
		distributed_aim_assist_setting(), distributed_aim_assist_blocked_by_host);
}

boolean network_rules_of_version(
	unsigned int version)
{
	unsigned int host;

	/* (a host, or a game of this machine's own: by the number it announces,
	the built-in one or a legacy table's, which its OpenCE machines are of) */
	if (game_connection() != _game_connection_network_client)
		return (unsigned int)delta_legacy_announce() >= version;
	host = network_game_client_host_network_version();
	return host != NETWORK_RULES_VERSION_UNKNOWN && host >= version;
}

/* a client: the host's shield effects, as it last said (message 91), stock
at the start of every game. They are its choice of how every machine draws
players' shields, for fairness; this build has no glow or light show of its
own and draws stock, which a stock host's game is exactly, and the others
differ from only in their look. 6 (version 38) leaves each machine its own
player's look; this build has no look of its own to choose, so it draws stock
for it too. */
static short distributed_shield_effects = 0;
/* (whether the host has said them this game, for the log) */
static boolean distributed_shield_effects_heard = FALSE;

/* OpenCE's distributed message 92, client_build, which this build never
sends and drops unread */
#define DISTRIBUTED_CLIENT_BUILD_KIND 92

/* the distributed message kinds this game has seen from a client that this
build does not know, a bit a kind (each said in the log once a game) */
static byte distributed_unknown_kinds_seen[32];
/* ... and from a host, a bit a kind: each said in the log once a run, however
many games a host sends it in */
static byte distributed_host_unknown_kinds_seen[32];
/* (the host) the client machines whose OpenCE vote this game has dropped, a
bit a machine: each told once, and logged once */
static byte distributed_vote_machines_told[(HALO_PORT_MAXIMUM_NETWORK_MACHINES + 7) / 8];

/* (the host) an OpenCE client's vote (its ask for a kick or the game's end,
78, or its map choice, 95), dropped unread: the first from a machine this
game is logged (its kind, nothing of what it says) and the machine's player
told, over OpenCE's chat, that this host has no votes */
static void distributed_vote_dropped(
	long machine_index,
	byte type)
{
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		(distributed_vote_machines_told[machine_index >> 3] & (1 << (machine_index & 7))))
	{
		return;
	}
	distributed_vote_machines_told[machine_index >> 3] |= (byte)(1 << (machine_index & 7));
	error(_error_log, "network: machine %ld sent an OpenCE vote (kind %d), dropped: this host has no votes",
		machine_index, (int)type);
#ifdef HALO_PORT_CHAT
	chat_host_notice_to_machine((short)machine_index, "This server has no voting. Ask a moderator.");
#endif
}

/* whether this build knows a distributed message's kind (network_distributed.h) */
static boolean distributed_kind_known(
	byte type)
{
	return (type >= _distributed_message_player_prediction && type <= _distributed_message_pings) ||
		(type >= _distributed_message_actor_states && type <= _distributed_message_coop_device_states) ||
		(type >= _distributed_message_chat_up && type <= _distributed_message_shield_effects) HALO2(|| h2_net_kind_known(type)); /* port (Halo 2 and Halo 3 modes' kinds, known only in a game of those modes: halo2/h2_net_kinds.c) */
}

/* a message of a kind this build does not know, from the host (machine_index
NONE) or a client: dropped, as ever. A kind the layout of the sender's
version lists (network_rules.h: built in, or a signed legacy table's facts)
is one such a machine sends that a machine without it drops; another is said
in the log, as the sign of a newer host's change this build and its table do
not know: once a game from a client, once a run from a host. */
static void distributed_unknown_kind(
	long machine_index,
	byte type)
{
	struct network_rules_layout layout;
	unsigned int version = machine_index == NONE ? network_game_client_host_network_version() :
		(unsigned int)delta_legacy_announce();
	byte *seen;

	/* (OpenCE's client_build, a player's build, repository and mods: dropped
	unread and unlogged, and never sent: docs/delta/versioning.md, "Never send message
	92") */
	if (type == DISTRIBUTED_CLIENT_BUILD_KIND)
		return;
	/* (a layout's checkpoint boundary anywhere it is not taken: in a batch,
	or from a client) */
	if (distributed_wire_layout()->epoch_kind && type == distributed_wire_layout()->epoch_kind)
		return;
	/* (OpenCE's votes, a kick or the game's end (78, 79) and the map (94,
	95): this build plays none, shows none and never votes; dropped unread,
	from a host or a client of any version. A client's own vote (78, 95)
	is noted once a game and its player told: distributed_vote_dropped) */
	if (type == NETWORK_RULES_VOTE_REQUEST_KIND || type == NETWORK_RULES_VOTE_STATUS_KIND ||
		type == NETWORK_RULES_MAP_VOTE_STATUS_KIND || type == NETWORK_RULES_MAP_VOTE_CHOICE_KIND)
	{
		if (machine_index != NONE &&
			(type == NETWORK_RULES_VOTE_REQUEST_KIND || type == NETWORK_RULES_MAP_VOTE_CHOICE_KIND))
		{
			distributed_vote_dropped(machine_index, type);
		}
		return;
	}
	/* (another project's host's own kinds in its plain games, a third
	person policy, its game privacy, platforms: dropped unread and unlogged,
	network_rules.h, "other projects' hosts") */
	if (machine_index == NONE && network_rules_fork_drops(network_game_client_host_fork_get(), type))
		return;
	seen = machine_index == NONE ? distributed_host_unknown_kinds_seen : distributed_unknown_kinds_seen;
	if (seen[type >> 3] & (1 << (type & 7)))
		return;
	seen[type >> 3] |= (byte)(1 << (type & 7));
	network_rules_layout(version, &layout);
	if (!network_rules_layout_drops(&layout, type))
	{
		error(_error_log, "network: dropped a distributed message of kind %d from %s (network version %u), which "
			"this build does not know and its legacy table's layouts do not list", (int)type,
			machine_index == NONE ? "the host" : "a client", version);
	}
}

/* (the host) the setting to one client machine, or to every client (NONE) */
static void distributed_send_aim_assist(
	long machine_index)
{
	union
	{
		struct distributed_aim_assist_message message;
		byte bytes[NETWORK_RULES_AIM_ASSIST_SIZE];
	} policy;

	network_rules_aim_assist_write(policy.bytes, distributed_aim_assist_setting(), game_time_get());
	if (machine_index == NONE)
	{
		distributed_send(&policy.message, _distributed_message_aim_assist_policy, 1, sizeof(policy.message),
			_distributed_to_clients_reliably);
	}
	else
	{
		distributed_send_to_machine_reliably(machine_index, &policy.message, _distributed_message_aim_assist_policy, 1,
			sizeof(policy.message));
	}
}

/* (the host) a client has loaded: it is told the policy. If the setting is not what the
clients were last told, they all are, once (and the next tick need not). */
static void distributed_tell_aim_assist(
	long machine_index)
{
	long wanted = distributed_aim_assist_setting() ? 1 : 0;

	if (wanted != distributed_aim_assist_sent)
	{
		distributed_aim_assist_sent = wanted;
		distributed_send_aim_assist(NONE);
	}
	else if (machine_index != NONE)
	{
		distributed_send_aim_assist(machine_index);
	}
}


/* the message 91 (NETWORK_RULES_SHIELD_EFFECTS_SIZE bytes) */
struct distributed_shield_effects_message
{
	struct distributed_message_header header;
	word effects;
	word reserved;
};

typedef char distributed_shield_effects_message_size_assert[
	sizeof(struct distributed_shield_effects_message) == NETWORK_RULES_SHIELD_EFFECTS_SIZE &&
	offsetof(struct distributed_shield_effects_message, effects) == 8 &&
	offsetof(struct distributed_shield_effects_message, reserved) == 10 ? 1 : -1];

/* the version whose clients take message 91's seventh value, "players" */
#define SHIELD_EFFECTS_PLAYERS_NETWORK_VERSION 38
#define SHIELD_EFFECTS_STOCK 0
#define SHIELD_EFFECTS_PLAYERS 6

/* the host: the value last sent to every client (NONE: none this game) */
static long distributed_shield_effects_sent = NONE;

/* (the host) its shield effects: this build draws no glow, light show or
overshield of its own, so stock (0), or from version 38 "players" (6), which
leaves each machine its own player's look, as offline. None before 36, whose
machines do not know the message. */
static long distributed_shield_effects_setting(
	void)
{
	if (!network_rules_of_version(NETWORK_RULES_SHIELD_EFFECTS_VERSION))
		return NONE;
	return network_rules_of_version(SHIELD_EFFECTS_PLAYERS_NETWORK_VERSION) ? SHIELD_EFFECTS_PLAYERS :
		SHIELD_EFFECTS_STOCK;
}

/* (the host) the shield effects to one client machine, or to every client
(NONE), as the aim assist policy is sent */
static void distributed_send_shield_effects(
	long machine_index,
	long effects)
{
	union
	{
		struct distributed_shield_effects_message message;
		byte bytes[NETWORK_RULES_SHIELD_EFFECTS_SIZE];
	} choice;

	network_rules_shield_effects_write(choice.bytes, (int)effects, game_time_get());
	if (machine_index == NONE)
	{
		distributed_send(&choice.message, _distributed_message_shield_effects, 1, sizeof(choice.message),
			_distributed_to_clients_reliably);
	}
	else
	{
		distributed_send_to_machine_reliably(machine_index, &choice.message, _distributed_message_shield_effects, 1,
			sizeof(choice.message));
	}
}

/* (the host) a client has loaded: it is told the shield effects. If they are
not what the clients were last told this game (the first tick of a game, or
a legacy table's newer number), they all are, once. */
static void distributed_tell_shield_effects(
	long machine_index)
{
	long wanted = distributed_shield_effects_setting();

	if (wanted == NONE)
		return;
	if (wanted != distributed_shield_effects_sent)
	{
		distributed_shield_effects_sent = wanted;
		distributed_send_shield_effects(NONE, wanted);
	}
	else if (machine_index != NONE)
	{
		distributed_send_shield_effects(machine_index, wanted);
	}
}

/* the shield look permission (OpenCE's message 113, NETWORK_RULES_SHIELD_LOOK_SIZE
bytes, as theirs from 1.1.0c): whether the host lets each player draw their
own shield look (display.shield_look, port/linux/game/shield_look.c), or
only the stock one. Sent reliably to a client when it has loaded and to
every client when it changes, as the shield effects are; only to the
machines that joined with the lobby bit (OpenCE's 46
and this build's own), as an older one has no use for it. */
struct distributed_shield_look_message
{
	struct distributed_message_header header;
	word allowed;
	word reserved;
};

typedef char distributed_shield_look_message_size_assert[
	sizeof(struct distributed_shield_look_message) == NETWORK_RULES_SHIELD_LOOK_SIZE &&
	offsetof(struct distributed_shield_look_message, allowed) == 8 ? 1 : -1];

/* the host: the value last sent to every client (NONE: none this game) */
static long distributed_shield_look_sent = NONE;
/* (a dedicated server's setting, allow_shield_look, once it is set) */
static boolean distributed_shield_look_host_set = FALSE;
static boolean distributed_shield_look_host_allowed = FALSE;

void network_distributed_set_shield_look_allowed(
	boolean allowed)
{
	distributed_shield_look_host_set = TRUE;
	distributed_shield_look_host_allowed = allowed ? TRUE : FALSE;
}

boolean network_distributed_host_allows_shield_look(
	void)
{
	/* (online co-op leaves each player their own look, as OpenCE's does) */
	if (network_coop_active())
		return TRUE;
	if (distributed_shield_look_host_set)
		return distributed_shield_look_host_allowed;
#ifdef HALO_SERVER
	return FALSE;
#else
	return config_boolean("network.allow_shield_look") != 0;
#endif
}

static void distributed_send_shield_look_to(
	long machine_index,
	long allowed)
{
	union
	{
		struct distributed_shield_look_message message;
		byte bytes[NETWORK_RULES_SHIELD_LOOK_SIZE];
	} look;

	if (!opence_wire_host_machine_reads_shield_look(machine_index))
		return;
	network_rules_shield_look_write(look.bytes, (int)allowed, game_time_get());
	distributed_send_to_machine_reliably(machine_index, &look.message, NETWORK_RULES_SHIELD_LOOK_KIND, 1,
		sizeof(look.message));
}

/* (the host) a client has loaded: it is told. If the permission is not what
the clients were last told this game, they all are, once. */
static void distributed_tell_shield_look(
	long machine_index)
{
	long wanted = network_distributed_host_allows_shield_look() ? 1 : 0;

	if (wanted != distributed_shield_look_sent)
	{
		long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
		short machine_count = distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
		short index;

		distributed_shield_look_sent = wanted;
		for (index = 0; index < machine_count; index++)
			distributed_send_shield_look_to(machine_indices[index], wanted);
	}
	else if (machine_index != NONE)
	{
		distributed_send_shield_look_to(machine_index, wanted);
	}
}

/* OpenCE's kill feed policy (message 114, docs/opence-compat.md): whether
the host lets each player have the kill feed (display.kill_feed: game_engine.c),
sent as the shield look permission is, to the machines that read 113 */
struct distributed_kill_feed_message
{
	struct distributed_message_header header;
	word allowed;
	word reserved;
};

typedef char distributed_kill_feed_message_size_assert[
	sizeof(struct distributed_kill_feed_message) == NETWORK_RULES_KILL_FEED_SIZE &&
	offsetof(struct distributed_kill_feed_message, allowed) == 8 ? 1 : -1];

/* the host: the value last sent to every client (NONE: none this game) */
static long distributed_kill_feed_sent = NONE;
/* (a dedicated server's setting, kill_feed, once it is set) */
static boolean distributed_kill_feed_host_set = FALSE;
static boolean distributed_kill_feed_host_allowed = TRUE;

void network_distributed_set_kill_feed_allowed(
	boolean allowed)
{
	distributed_kill_feed_host_set = TRUE;
	distributed_kill_feed_host_allowed = allowed ? TRUE : FALSE;
}

boolean network_distributed_host_allows_kill_feed(
	void)
{
	if (distributed_kill_feed_host_set)
		return distributed_kill_feed_host_allowed;
#ifdef HALO_SERVER
	return TRUE;
#else
	return config_boolean("network.kill_feed") != 0;
#endif
}

static void distributed_send_kill_feed_to(
	long machine_index,
	long allowed)
{
	union
	{
		struct distributed_kill_feed_message message;
		byte bytes[NETWORK_RULES_KILL_FEED_SIZE];
	} feed;

	if (!opence_wire_host_machine_reads_shield_look(machine_index))
		return;
	network_rules_kill_feed_write(feed.bytes, (int)allowed, game_time_get());
	distributed_send_to_machine_reliably(machine_index, &feed.message, NETWORK_RULES_KILL_FEED_KIND, 1,
		sizeof(feed.message));
}

/* (the host) a client has loaded: it is told. If the policy is not what the
clients were last told this game, they all are, once. */
static void distributed_tell_kill_feed(
	long machine_index)
{
	long wanted = network_distributed_host_allows_kill_feed() ? 1 : 0;

	if (wanted != distributed_kill_feed_sent)
	{
		long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
		short machine_count = distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
		short index;

		distributed_kill_feed_sent = wanted;
		for (index = 0; index < machine_count; index++)
			distributed_send_kill_feed_to(machine_indices[index], wanted);
	}
	else if (machine_index != NONE)
	{
		distributed_send_kill_feed_to(machine_index, wanted);
	}
}

/* Co-op: the host's structure BSP. Clients switch BSP only when told
(their own trigger volumes don't, players.c). A switch is sent at once and
reliably; it is also resent regularly so a client that joined late catches
up. */
#define STRUCTURE_BSP_INTERVAL_TICKS (TICKS_PER_SECOND / 2)

static short distributed_sent_structure_bsp_index = NONE;

struct distributed_structure_bsp
{
	short structure_bsp_index;
	short pad;
};

struct distributed_structure_bsp_message
{
	struct distributed_message_header header;
	struct distributed_structure_bsp structure_bsp;
};

static void distributed_send_structure_bsp(
	void)
{
	struct distributed_structure_bsp_message message;
	short index = global_structure_bsp_index_get();
	boolean switched = index != distributed_sent_structure_bsp_index;

	message.structure_bsp.structure_bsp_index = index;
	message.structure_bsp.pad = 0; HALO2(message.structure_bsp.pad = (short)__extension__ ({ unsigned short h3_campaign_coop_zone_mask(void); h3_campaign_coop_zone_mask(); });) /* port (Halo 3 mode): a level made in parts - the BSPs of the host's zone set, which its joiners make ahead (h3_campaign.c); 0 otherwise */
	distributed_send(&message, _distributed_message_structure_bsp, 1, (word)sizeof(message),
		switched ? _distributed_to_clients_reliably : _distributed_to_clients);
	distributed_sent_structure_bsp_index = index;
}

static void distributed_handle_structure_bsp(
	struct distributed_structure_bsp const *structure_bsp)
{
	short index = structure_bsp->structure_bsp_index;
	HALO2(if (__extension__ ({ boolean h3_campaign_coop_client_structure_bsp(short, unsigned short); h3_campaign_coop_client_structure_bsp(index, (unsigned short)structure_bsp->pad); })) return;) /* port (Halo 3 mode): a level made in parts switches when the host's part is made here (h3_campaign.c) */
	if (network_coop_active() && index >= 0 && index < global_scenario_get()->structure_bsp_references.count &&
		index != global_structure_bsp_index_get())
	{
		main_switch_structure_bsp(index);
	}
}

/* the players' statistics that changed since they were last sent, and when
refreshing, STATISTICS_REFRESH_PLAYERS more whatever they are, round them
all (a client that lost a change has it again within eight seconds) */
static void distributed_send_statistics(
	boolean refresh)
{
	struct distributed_statistics_message message;
	short limit = MIN(MAXIMUM_STATISTICS_PER_MESSAGE, RELIABLE_ENTRIES(struct distributed_player_statistics));
	short count = 0;
	short refreshed = refresh ? 0 : STATISTICS_REFRESH_PLAYERS;
	/* (where this round starts: the cursor moves past the last player it
	refreshed, which must not shift the players this round visits) */
	short first = distributed_statistics_cursor;
	short step;

	for (step = 0; step < MAXIMUM_TRACKED_PLAYERS; step++)
	{
		short player_index = (short)((first + step) % MAXIMUM_TRACKED_PLAYERS);
		struct player_datum *player = distributed_player(player_index);
		unsigned long checksum;

		if (!player)
			continue;
		checksum = distributed_checksum(&player->statistics, sizeof(player->statistics));
		if (checksum == distributed_sent_statistics[player_index])
		{
			if (refreshed >= STATISTICS_REFRESH_PLAYERS)
				continue;
			refreshed++;
			distributed_statistics_cursor = (short)((player_index + 1) % MAXIMUM_TRACKED_PLAYERS);
		}
		distributed_sent_statistics[player_index] = checksum;
		message.players[count].player_index = player_index;
		message.players[count].pad = 0;
		message.players[count].statistics = player->statistics;
		count++;
		if (count == limit)
		{
			distributed_send(&message, _distributed_message_player_statistics, count,
				(word)(sizeof(message.header) + count * sizeof(struct distributed_player_statistics)),
				_distributed_to_clients);
			count = 0;
		}
	}
	if (count)
	{
		distributed_send(&message, _distributed_message_player_statistics, count,
			(word)(sizeof(message.header) + count * sizeof(struct distributed_player_statistics)),
			_distributed_to_clients);
	}
}

/* every player's statistics, to a machine that has loaded (the others', and
what was last sent them, as they are) */
static void distributed_send_all_statistics(
	long machine_index)
{
	struct distributed_statistics_message message;
	short limit = MIN(MAXIMUM_STATISTICS_PER_MESSAGE, RELIABLE_ENTRIES(struct distributed_player_statistics));
	short count = 0;
	short player_index;

	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
	{
		struct player_datum *player = distributed_player(player_index);

		if (!player)
			continue;
		message.players[count].player_index = player_index;
		message.players[count].pad = 0;
		message.players[count].statistics = player->statistics;
		count++;
		if (count == limit)
		{
			distributed_send_to_machine(machine_index, &message, _distributed_message_player_statistics, count,
				(word)(sizeof(message.header) + count * sizeof(struct distributed_player_statistics)));
			count = 0;
		}
	}
	if (count)
	{
		distributed_send_to_machine(machine_index, &message, _distributed_message_player_statistics, count,
			(word)(sizeof(message.header) + count * sizeof(struct distributed_player_statistics)));
	}
}

/* ---------- the game type's state */

/* the game type's state (larger than a datagram: reliably) to a machine
that has loaded, or (NONE) to every client when it changed (at most every
other look, unless the game ended) */
static void distributed_send_game_state(
	long machine_index)
{
	struct
	{
		struct distributed_message_header header;
		byte data[MAXIMUM_GAME_STATE_SIZE];
	} message;
	long size = game_engine_write_network_state(message.data, sizeof(message.data));
	unsigned long checksum;

	if (size <= 0)
		return;
	if (machine_index != NONE)
	{
		distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_game_state, 0,
			(word)(sizeof(message.header) + size));
		return;
	}
	checksum = distributed_checksum(message.data, size);
	if (distributed_game_state_time != NONE &&
		(checksum == distributed_game_state_checksum ||
			(game_time_get() - distributed_game_state_time < GAME_STATE_MINIMUM_TICKS &&
				(size < (long)sizeof(long) ||
					csmemcmp(message.data, &distributed_game_state_postgame, sizeof(long)) == 0))))
	{
		return;
	}
	if (size >= (long)sizeof(long))
		csmemcpy(&distributed_game_state_postgame, message.data, sizeof(long));
	distributed_game_state_checksum = checksum;
	distributed_game_state_time = game_time_get();
	distributed_send(&message, _distributed_message_game_state, 0, (word)(sizeof(message.header) + size),
		_distributed_to_clients_reliably);
}

/* (host_evidence.h counts every machine there may be) */
typedef char distributed_evidence_machines_assert[
	HALO_PORT_MAXIMUM_NETWORK_MACHINES <= HOST_EVIDENCE_MACHINES ? 1 : -1];

/* ---------- the game */

/* a new map loading (game.c), before any of the new game's messages can
apply: nothing sent or had yet */
void network_distributed_new_game(
	void)
{
	short sender;
	short type;
	short player_index;

	distributed_last_sent_time = NONE;
	csmemset(distributed_deaths, 0, sizeof(distributed_deaths));
	csmemset(distributed_seat_disagreements, 0, sizeof(distributed_seat_disagreements));
	csmemset(distributed_predictions, 0, sizeof(distributed_predictions));
	csmemset(distributed_accepted, 0, sizeof(distributed_accepted));
	csmemset(distributed_host_speeds, 0, sizeof(distributed_host_speeds));
	csmemset(distributed_round_trips, 0, sizeof(distributed_round_trips));
	csmemset(distributed_input_facings, 0, sizeof(distributed_input_facings));
	csmemset(distributed_coop_declined, 0, sizeof(distributed_coop_declined));
	csmemset(distributed_input_activity, 0, sizeof(distributed_input_activity));
	csmemset(distributed_client_clocks, 0, sizeof(distributed_client_clocks));
	csmemset(distributed_client_identities, 0, sizeof(distributed_client_identities));
	host_evidence_reset();
	distributed_identity_sent = FALSE;
	{
		short machine_index;

		for (machine_index = 0; machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; machine_index++)
			distributed_client_clocks[machine_index].window_tick = NONE;
	}
	csmemset(distributed_seen, 0, sizeof(distributed_seen));
	csmemset(distributed_viewers, 0, sizeof(distributed_viewers));
	csmemset(distributed_sends, 0, sizeof(distributed_sends));
	/* (none sent: every player's the first time) */
	csmemset(distributed_sent_statistics, 0, sizeof(distributed_sent_statistics));
	distributed_statistics_cursor = 0;
	distributed_game_state_checksum = 0;
	distributed_game_state_postgame = 0;
	distributed_game_state_time = NONE;
	distributed_host_update_number = NONE;
	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
	{
		distributed_deaths[player_index].dead_since = NONE;
		distributed_sent_units[player_index].flags = 0;
		distributed_sent_units[player_index].unit_index = NONE;
		distributed_sent_units[player_index].vehicle_index = NONE;
		distributed_sent_units[player_index].seat_index = NONE;
	}
	/* (the layout of this game's version; a host's next checkpoint epoch, a
	client's none until the host's boundary) */
	distributed_layout_valid = FALSE;
	distributed_layout_refresh();
	distributed_epoch = game_connection() == _game_connection_network_server ?
		network_rules_epoch_next(distributed_epoch) : 0;
	for (sender = 0; sender < MAXIMUM_SENDERS; sender++)
	{
		distributed_batches[sender].size = 0;
		distributed_batches[sender].messages = 0;
		for (type = 0; type < NUMBER_OF_DISTRIBUTED_MESSAGES; type++)
			distributed_received_times[sender][type] = NONE;
		distributed_sender_times[sender] = NONE;
	}
	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
	{
		distributed_predictions[player_index].taken_host_time = NONE;
		distributed_host_speeds[player_index].unit_index = NONE;
		distributed_player_machines[player_index] = NONE;
	}
	for (sender = 0; sender < MAXIMUM_LOCAL_PLAYERS; sender++)
	{
		for (type = 0; type < OWN_POSITION_TICKS; type++)
		{
			distributed_own_positions[sender][type].time = NONE;
			distributed_own_positions[sender][type].unit_index = NONE;
		}
	}
	distributed_own_round_trip = 0.0f;
	csmemset(distributed_player_pings, 0xFF, sizeof(distributed_player_pings));
	csmemset(distributed_machine_players, 0xFF, sizeof(distributed_machine_players));
	csmemset(distributed_machine_ready, 0, sizeof(distributed_machine_ready));
	distributed_machines.in_tick = FALSE;
	distributed_machines.valid = FALSE;
	distributed_host_time = NONE;
	distributed_host_heard.heard = FALSE;
	/* (a client: blocked until the host speaks, if the host is known to have
	a version with the policy; a host not known, such as one joined by an
	invitation, is heard when it speaks) */
	distributed_aim_assist_blocked_by_host =
		network_game_client_host_network_version() != 0xFFFF &&
		network_game_client_host_network_version() >= AIM_ASSIST_POLICY_NETWORK_VERSION;
	distributed_aim_assist_sent = NONE;
	distributed_shield_effects_sent = NONE;
	distributed_shield_look_sent = NONE;
	distributed_shield_effects = 0;
	distributed_shield_effects_heard = FALSE;
	opence_wire_shield_look_new_game();
	distributed_kill_feed_sent = NONE;
	opence_wire_kill_feed_new_game();
	csmemset(distributed_unknown_kinds_seen, 0, sizeof(distributed_unknown_kinds_seen));
	csmemset(distributed_vote_machines_told, 0, sizeof(distributed_vote_machines_told));
	distributed_statistics_due = FALSE;
	distributed_pickup_count = 0;
	/* (each player's latest input: player_queues_new.c) */
	update_queues_distributed_reset();
	network_objects_new_game();
	network_damage_new_game();
	network_actors_new_game();
	network_coop_new_game();
}

/* after each tick (game_time.c) */
/* every 10 seconds of a network game, each player's network health in the
log (debug.txt), for playtests: "net health:", the ping (ms, the host's
round trip to the player's machine; a client's as the host told it) and its
jitter (the host's), this machine's corrections since the last line (every
unit it moved toward the host's word: mostly other players smoothed, and in
brackets its own players alone, the host pulling a prediction back: a
rubber band), and the messages sent and received */
static void distributed_log_health(
	void)
{
	static long last_tick = -1;
	static long last_corrections = 0;
	static long last_own_corrections = 0;
	short player_index;
	char line[1024];
	int length = 0;

	if (game_time_get() < last_tick)
		last_tick = -1;
	if (last_tick >= 0 && game_time_get() - last_tick < 10 * TICKS_PER_SECOND)
		return;
	last_tick = game_time_get();
	length = snprintf(line, sizeof(line),
		"net health: %s tick %ld corrections +%ld (own +%ld) sent %ld received %ld |",
		game_connection() == _game_connection_network_server ? "host" : "client", (long)game_time_get(),
		distributed_statistics.corrections - last_corrections,
		distributed_statistics.own_corrections - last_own_corrections, distributed_statistics.sent,
		distributed_statistics.received);
	last_corrections = distributed_statistics.corrections;
	last_own_corrections = distributed_statistics.own_corrections;
	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS && length > 0 && length < (int)sizeof(line) - 64;
		player_index++)
	{
		long machine_index;
		long ping;

		if (!distributed_player(player_index))
			continue;
		ping = distributed_player_ping(player_index);
		machine_index = distributed_player_machines[player_index];
		length += snprintf(line + length, sizeof(line) - (size_t)length, " player %d ping %ld", (int)player_index, ping);
		if (game_connection() == _game_connection_network_server && machine_index >= 0 &&
			machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES && distributed_round_trips[machine_index].valid)
		{
			length += snprintf(line + length, sizeof(line) - (size_t)length, " jitter %ld",
				(long)(distributed_round_trips[machine_index].deviation * 1000.0f / TICKS_PER_SECOND + 0.5f));
		}
	}
	error(_error_log, "%s", line);
}

void network_distributed_tick(
	void)
{
	short connection = game_connection();

	/* port: a Custom Edition server's game (ce_session.c): its host speaks
	Custom Edition's wire, not ours; none of our own netcode's sends */
#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)
	/* (debug.ce_replay_check's, in any game: off, nothing) */
	ce_replay_check_tick();
	if (ce_session_active())
	{
		ce_session_tick();
		return;
	}
#endif
	if (game_time_get() == distributed_last_sent_time)
		return;
	distributed_last_sent_time = game_time_get();
	distributed_layout_refresh();
	if (connection == _game_connection_network_server || connection == _game_connection_network_client)
		distributed_log_health();
	distributed_machines.in_tick = TRUE;
	if (connection == _game_connection_network_server)
	{
		short player_index;

		/* (a living player's last death is behind them: a death the game
		does not note, one it does not score, has no killer) */
		for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
		{
			if (distributed_deaths[player_index].valid &&
				distributed_living_unit(distributed_player(player_index)) != NONE)
			{
				distributed_deaths[player_index].valid = FALSE;
			}
		}
		/* the clients' players where they say they are, then the objects
		first (created before anything names them), the damage dealt this
		tick before the units it hurt and killed (but where the units go
		decided first: the damage goes where the players it hurt do), and a
		kill's statistics before the kill, so that a client announcing it
		counts it (a double kill, a killing spree) */
		HALO2({ void h3_film_client_state_begin(void); h3_film_client_state_begin(); /* (a Halo 3 film: the clients' word on their players and vehicles recorded as the host takes it, or the film's taken in its place: halo2/h3_film.c) */ }) distributed_apply_predictions();
		network_objects_apply_vehicle_predictions(); HALO2({ void h3_film_client_state_end(void); h3_film_client_state_end(); })
		network_objects_host_tick();
		distributed_host_plan_players();
		network_damage_host_tick();
		if (distributed_statistics_due || game_time_get() % STATISTICS_INTERVAL_TICKS == 0)
			distributed_send_statistics(game_time_get() % STATISTICS_REFRESH_TICKS == 0); HALO2(h2_medals_network_send(game_time_get() % STATISTICS_REFRESH_TICKS == 0); h2_emblem_net_host_tick(); h3_appearance_net_host_tick();)
		distributed_statistics_due = FALSE; HALO2(h2_dual_wield_network_host_tick(); ragdolls_props_network_host_tick(); h3_objphys_network_host_tick(); h3_equipment_net_host_tick(); h3_host_migration_host_tick(); forge_network_host_tick();)
		if (game_time_get() % PING_INTERVAL_TICKS == 0)
			distributed_send_pings();
		/* (before the players, so clients load a new BSP before they hear
		where the host moved everyone into it) */
		if (network_coop_active() && (global_structure_bsp_index_get() != distributed_sent_structure_bsp_index ||
			game_time_get() % STRUCTURE_BSP_INTERVAL_TICKS == 0))
		{
			distributed_send_structure_bsp();
		}
		distributed_host_send_players();
		network_actors_host_tick();
		network_coop_host_tick();
		distributed_send_pickups();
		/* (a change of the setting, or the first tick of a game) */
		distributed_tell_aim_assist(NONE);
		distributed_tell_shield_effects(NONE);
		distributed_tell_shield_look(NONE);
		distributed_tell_kill_feed(NONE);
		if (game_time_get() % GAME_STATE_INTERVAL_TICKS == 0)
			distributed_send_game_state(NONE);
	}
	else if (connection == _game_connection_network_client)
	{
		distributed_note_own_positions();
		distributed_client_send_inputs();
		distributed_client_send_predictions();
		network_objects_client_tick();
		network_damage_client_tick();
		network_coop_client_tick(); HALO2(h2_emblem_net_client_tick(); h3_appearance_net_client_tick(); h3_host_migration_client_tick();)
	}
	distributed_batches_flush();
	distributed_machines.in_tick = FALSE;
	distributed_machines.valid = FALSE;
}

/* whether a message's tick is near enough the latest had from its sender
to be taken (distributed_sender_times); from_stream: it came over the
sender's stream (or a client's connection to the host), not in a datagram */
static boolean distributed_message_time_bounded(
	long machine_index,
	long game_time,
	boolean from_stream)
{
	short sender = machine_index == NONE ? HOST_SENDER : (short)machine_index;
	long *latest;
	short type;
	int taken;
	int32_t latest_tick;

	if (sender < 0 || sender >= MAXIMUM_SENDERS)
		return FALSE;
	latest = &distributed_sender_times[sender];
	latest_tick = (int32_t)*latest;
	taken = network_rules_stamp_window(&latest_tick, (int32_t)game_time, from_stream, DISTRIBUTED_TIME_WINDOW_TICKS);
	if (taken == 0)
	{
		static unsigned long last_logged_time;
		static boolean logged;
		unsigned long now = system_milliseconds();

		if (!logged || now - last_logged_time >= 1000)
		{
			error(_error_silent, "distributed message stamped %ld ticks from its sender's latest in a datagram; dropped",
				game_time - *latest);
			last_logged_time = now;
			logged = TRUE;
		}
		return FALSE;
	}
	*latest = latest_tick;
	if (taken == 2)
	{
		/* (the sender's own word: what a datagram sent as from it had moved
		its latest to is forgotten) */
		for (type = 0; type < NUMBER_OF_DISTRIBUTED_MESSAGES; type++)
			distributed_received_times[sender][type] = NONE;
	}
	return TRUE;
}

/* whether an unreliable message of the kind is older than one had already
(then it is dropped: the newer has overtaken it) */
static boolean distributed_message_stale(
	long machine_index,
	struct distributed_message_header const *header)
{
	short sender = machine_index == NONE ? HOST_SENDER : (short)machine_index;
	long *latest;

	switch (header->type)
	{
	case _distributed_message_player_prediction:
	case _distributed_message_unit_states:
	case _distributed_message_player_statistics:
	case _distributed_message_inventories:
	case _distributed_message_object_states:
	case _distributed_message_vehicle_prediction:
	case _distributed_message_player_inputs:
	case _distributed_message_relayed_actions:
	case _distributed_message_damage_events:
	case _distributed_message_pings:
	case _distributed_message_actor_states:
	case _distributed_message_structure_bsp:
	case _distributed_message_coop_presentation:
	case _distributed_message_coop_device_groups:
	case _distributed_message_coop_object_names:
	case _distributed_message_coop_skip_vote:
	case _distributed_message_coop_events:
	case _distributed_message_coop_object_transforms:
	case _distributed_message_actor_damage:
	case _distributed_message_coop_object_looks:
	case _distributed_message_damage_animations:
	case _distributed_message_coop_screen_effect:
	case _distributed_message_coop_device_states: HALO2(case _distributed_message_props_states: case _distributed_message_h2_medals: case _distributed_message_h2_dual_wield:)
		break;
	default:
		return FALSE;
	}
	if (sender < 0 || sender >= MAXIMUM_SENDERS)
		return TRUE;
	latest = &distributed_received_times[sender][header->type];
	/* (a tick's several messages of a kind have its time alike) */
	if (*latest != NONE && header->game_time < *latest)
		return TRUE;
	*latest = header->game_time;
	return FALSE;
}

/* (the host) a text shown in red on every machine's console: its own, and
every client's (_distributed_message_notice) */
static void distributed_send_notice(
	char const *text)
{
	struct
	{
		struct distributed_message_header header;
		char text[MAXIMUM_NOTICE_LENGTH];
	} message;
	long length = csstrlen(text);

	if (length > MAXIMUM_NOTICE_LENGTH - 1)
		length = MAXIMUM_NOTICE_LENGTH - 1;
	csmemset(&message, 0, sizeof(message));
	csmemcpy(message.text, text, length);
	console_warning("%s", message.text);
	error(_error_log, "%s", message.text);
	distributed_send(&message, _distributed_message_notice, 0, (word)(sizeof(message.header) + length + 1),
		_distributed_to_clients_reliably);
}

void distributed_send_notice_to_machine(
	long machine_index,
	char const *text)
{
	struct
	{
		struct distributed_message_header header;
		char text[MAXIMUM_NOTICE_LENGTH];
	} message;
	long length = csstrlen(text);

	if (length > MAXIMUM_NOTICE_LENGTH - 1)
		length = MAXIMUM_NOTICE_LENGTH - 1;
	csmemset(&message, 0, sizeof(message));
	csmemcpy(message.text, text, length);
	distributed_send_to_machine_reliably(machine_index, &message, _distributed_message_notice, 0,
		(word)(sizeof(message.header) + length + 1));
}

/* a run of kills' line, as the announcer names it (game_engine.c's
messages), with the player's name for its "%s"; NULL for a single kill */
static char const *distributed_multiple_kills_line(
	short multiple_kills)
{
	if (multiple_kills >= 4)
		return "%s got a Killtacular!";
	if (multiple_kills == 3)
		return "%s got a Triple Kill!";
	if (multiple_kills == 2)
		return "%s got a Double Kill!";
	return NULL;
}

/* kills in a row's line, as the announcer names it: a Killing Spree at five,
Running Riot at each five more; NULL between */
static char const *distributed_kills_in_a_row_line(
	short kills_in_a_row)
{
	if (kills_in_a_row == 5)
		return "%s is on a Killing Spree!";
	if (kills_in_a_row > 5 && kills_in_a_row % 5 == 0)
		return "%s is Running Riot!";
	return NULL;
}

/* a line about a player: the player's name as the chat writes it in ASCII
(player_name_character_ascii: a Latin letter without its mark, '?' for what
has none) in the line's "%s" */
static void distributed_kills_text(
	wchar_t const *name,
	short length,
	char const *line,
	char *text,
	long size)
{
	char plain[16];
	long count = 0;
	short index;

	for (index = 0; index < length && name[index] && count + 1 < (long)sizeof(plain); index++)
		plain[count++] = player_name_character_ascii(name[index]);
	plain[count] = 0;
	snprintf(text, size, line, plain);
}

/* (the host) a player's line among everyone's chat lines, while the host's
announcer setting is on */
static void distributed_announce_kills(
	long player_index,
	char const *line)
{
	struct player_datum *player;
	char text[64];

	if (!line || game_connection() != _game_connection_network_server || player_index == NONE)
		return;
	player = player_get(player_index);
	distributed_kills_text(player->name, (short)NUMBEROF(player->name), line, text, sizeof(text));
#ifdef HALO_PORT_CHAT
	chat_host_announce(text);
#endif
}

void distributed_announce_multiple_kills(
	long player_index,
	short multiple_kills)
{
	distributed_announce_kills(player_index, distributed_multiple_kills_line(multiple_kills));
}

void distributed_announce_kills_in_a_row(
	long player_index,
	short kills_in_a_row)
{
	distributed_announce_kills(player_index, distributed_kills_in_a_row_line(kills_in_a_row));
}

/* (the host) the names of a client machine's players, in ASCII, for a
notice ("?" for what is not ASCII) */
static void distributed_machine_player_names(
	long machine_index,
	char *names,
	long size)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long length = 0;

	names[0] = 0;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		short index;

		if (distributed_player_machine((short)DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.datum_index)) != machine_index)
			continue;
		if (length && length + 2 < size)
		{
			names[length++] = ',';
			names[length++] = ' ';
		}
		for (index = 0; index < (short)NUMBEROF(player->name) && player->name[index] && length + 1 < size; index++)
			names[length++] = player->name[index] >= 32 && player->name[index] < 127 ? (char)player->name[index] : '?';
		names[length] = 0;
	}
	if (!length)
		snprintf(names, size, "machine #%ld", machine_index);
}

/* (a client) its Discord user, as its Discord told it (none without one:
not running, or internet play off), to the host: once it is a machine the
host takes messages of (its ready sent: network_objects_client_tick), and
again when it changes (Discord connecting later), looked at once a second */
void distributed_client_send_identity(
	void)
{
	struct
	{
		struct distributed_message_header header;
		struct distributed_client_identity identity;
	} message;

	if (distributed_identity_sent && game_time_get() % TICKS_PER_SECOND != 0)
		return;
	csmemset(&message, 0, sizeof(message));
	p2p_discord_identity(message.identity.discord_id, sizeof(message.identity.discord_id),
		message.identity.discord_name, sizeof(message.identity.discord_name));
	if (distributed_identity_sent &&
		!csmemcmp(&message.identity, &distributed_sent_identity, sizeof(distributed_sent_identity)))
	{
		return;
	}
	distributed_sent_identity = message.identity;
	distributed_identity_sent = TRUE;
	distributed_send(&message, _distributed_message_client_identity, 1, (word)sizeof(message),
		_distributed_to_host_reliably);
}

/* (the host) a client machine's address (host byte order) as the internet
has it: an internet play peer's stand-in (100.64.0.0/10, p2p.c) its real
one, the address the peer's tunnel is heard from, when that is known; any
other as it is */
static unsigned long distributed_real_address(
	unsigned long address)
{
	/* (network byte order for p2p.c: its first number the lowest byte) */
	if ((address & 0xFFC00000) == 0x64400000)
	{
		/* (32 bits, also where a long has 64) */
		unsigned long network = ((address >> 24) & 0xFF) | ((address >> 8) & 0xFF00) | ((address << 8) & 0xFF0000) |
			((address << 24) & 0xFF000000UL);
		unsigned long real;

#ifdef HALO_BIG_ENDIAN
		/* (network byte order is a big-endian machine's own: neither turned) */
		network = address;
		real = p2p_peer_endpoint_address(network) & 0xFFFFFFFFUL;
		return real ? real : address;
#else
		real = p2p_peer_endpoint_address(network) & 0xFFFFFFFFUL;
		if (real)
			return (real >> 24) | ((real >> 8) & 0xFF00) | ((real << 8) & 0xFF0000) | ((real << 24) & 0xFF000000UL);
#endif
	}
	return address;
}

/* (the host) a client machine's address as text: its real one, for an
internet play peer's stand-in (distributed_real_address). Whole, for the
host's own CHEATERS_FILE and BANS_FILE, which match on it: never for the log
(log_address.h) */
static void distributed_address_text(
	unsigned long address,
	char *text,
	long size)
{
	if (address)
	{
		address = distributed_real_address(address);
		snprintf(text, size, "%lu.%lu.%lu.%lu", (address >> 24) & 255, (address >> 16) & 255, (address >> 8) & 255,
			address & 255);
	}
	else
	{
		snprintf(text, size, "unknown");
	}
}

/* (the host's) the most machines of one address its games take, a
dedicated server's setting's once it is set (network_distributed_set_
address_limit), else network.max_machines_per_address; 0 for no limit */
static boolean distributed_address_limit_set;
static long distributed_address_limit;

void network_distributed_set_address_limit(
	long maximum)
{
	distributed_address_limit_set = TRUE;
	distributed_address_limit = maximum < 0 ? 0 : maximum > NETWORK_RULES_ADDRESS_LIMIT_MAXIMUM ?
		NETWORK_RULES_ADDRESS_LIMIT_MAXIMUM : maximum;
}

long network_distributed_address_limit(
	void)
{
	long maximum;

	if (distributed_address_limit_set)
		return distributed_address_limit;
	maximum = config_integer("network.max_machines_per_address");
	return maximum < 0 ? 0 : maximum > NETWORK_RULES_ADDRESS_LIMIT_MAXIMUM ? NETWORK_RULES_ADDRESS_LIMIT_MAXIMUM :
		maximum;
}

/* (the host: network_server_manager.c) whether a machine joining from
address (host byte order, the game's address of it) goes past the limit,
the game's addresses of the count machines in the game already in others:
each counted by its real address (distributed_real_address), so the
machines behind one public address are counted together, and a local
network's left alone (network_rules_address_is_local) */
boolean network_distributed_address_full(
	unsigned long address,
	unsigned long const *others,
	short count)
{
	uint32_t real_others[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	long maximum = network_distributed_address_limit();
	short index;

	if (maximum <= 0 || !address)
		return FALSE;
	if (count > HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		count = HALO_PORT_MAXIMUM_NETWORK_MACHINES;
	for (index = 0; index < count; index++)
		real_others[index] = (uint32_t)distributed_real_address(others[index]);
	return network_rules_address_full((uint32_t)distributed_real_address(address), real_others, count, maximum) ?
		TRUE : FALSE;
}

/* (the computers' hosts and the dedicated server keep bans' addresses as a
keyed hash; a console's own storage keeps them as they are) */
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
/* (browser_http.h's, posix_browser.c: a key read from the file at path, or
made there (random) the first time, readable by this user alone) */
int posix_browser_ban_key(const char *path, unsigned char *key, int size);
/* (the platform's: an Xbox path as this machine's, xbox_files.c) */
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);

/* the key CHEATERS_FILE's and BANS_FILE's addresses are kept with, as a
keyed hash (distributed_ban_address) */
#define BAN_ADDRESSES_KEY_FILE "d:\\ban_addresses.key"

enum
{
	BAN_ADDRESS_KEY_SIZE = 32,
	/* the hash's bytes kept */
	BAN_ADDRESS_TAG_SIZE = 16,
};

/* the key (BAN_ADDRESSES_KEY_FILE), read or made once a run: TRUE, else
FALSE (addresses are kept as they are, as before) */
static boolean distributed_ban_key(
	unsigned char *key)
{
	static int state;
	static unsigned char cached[BAN_ADDRESS_KEY_SIZE];

	if (!state)
	{
		char path[1024];

		platform_translate_path(BAN_ADDRESSES_KEY_FILE, path, sizeof(path));
		state = posix_browser_ban_key(path, cached, BAN_ADDRESS_KEY_SIZE) ? 1 : -1;
		if (state < 0)
			error(_error_log, "could not read or make %s: bans keep addresses as they are", BAN_ADDRESSES_KEY_FILE);
	}
	if (state > 0)
		csmemcpy(key, cached, BAN_ADDRESS_KEY_SIZE);
	return state > 0;
}

/* HMAC-SHA-256 (RFC 2104) of text with the key */
static void distributed_ban_hmac(
	unsigned char const *key,
	char const *text,
	unsigned char *digest)
{
	struct content_sha256 context;
	unsigned char pad[64];
	unsigned char inner[CONTENT_SHA256_SIZE];
	short index;

	for (index = 0; index < 64; index++)
		pad[index] = (unsigned char)((index < BAN_ADDRESS_KEY_SIZE ? key[index] : 0) ^ 0x36);
	content_sha256_begin(&context);
	content_sha256_add(&context, pad, sizeof(pad));
	content_sha256_add(&context, text, strlen(text));
	content_sha256_end(&context, inner);
	for (index = 0; index < 64; index++)
		pad[index] = (unsigned char)((index < BAN_ADDRESS_KEY_SIZE ? key[index] : 0) ^ 0x5C);
	content_sha256_begin(&context);
	content_sha256_add(&context, pad, sizeof(pad));
	content_sha256_add(&context, inner, sizeof(inner));
	content_sha256_end(&context, digest);
}
#endif

/* (the host) an address as CHEATERS_FILE and BANS_FILE keep it: a keyed
hash ("h1:" and hex), so that the files name no one's address, where the
key can be had; else (and "unknown") as it is */
static void distributed_ban_address(
	char const *address,
	char *text,
	long size)
{
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
	unsigned char key[BAN_ADDRESS_KEY_SIZE];

	if (address[0] >= '0' && address[0] <= '9' && distributed_ban_key(key))
	{
		static char const digits[] = "0123456789abcdef";
		unsigned char digest[CONTENT_SHA256_SIZE];
		long length = 0;
		short index;

		distributed_ban_hmac(key, address, digest);
		length = snprintf(text, size, "h1:");
		for (index = 0; index < BAN_ADDRESS_TAG_SIZE && length + 2 < size; index++)
		{
			text[length++] = digits[digest[index] >> 4];
			text[length++] = digits[digest[index] & 15];
		}
		text[length] = 0;
		csmemset(key, 0, sizeof(key));
		return;
	}
#endif
	snprintf(text, size, "%s", address);
}

/* (the host) a client machine's address as text (distributed_address_text) */
static void distributed_machine_address_text(
	long machine_index,
	char *text,
	long size)
{
	distributed_address_text(network_game_server_machine_address(machine_index), text, size);
}

/* text of a player's (their names) kept to printable ASCII, no longer
than the size: no line of theirs breaks or runs on */
static void distributed_printable(
	char *destination,
	long size,
	char const *source)
{
	long length = 0;

	for (; source && *source && length < size - 1; source++)
		destination[length++] = *source >= 32 && *source < 127 ? *source : '?';
	destination[length] = 0;
}

/* (the host) a line in a list of players (CHEATERS_FILE, BANS_FILE): when,
their address, Discord user and names, and why; separated by tabs, each
part kept to the characters allowed and their lengths (what a player could
tell: their Discord user and names). The Discord user of the machine at
the index, if it is one in the game (NONE: none). A ban for a while has
until= last, when it ends (seconds since 1970, UTC); one without is for
ever */
/* (network_distributed_ban_games's) the games the next BANS_FILE line
written keeps its machine out for (0: none, a time's ban or for ever) */
static long distributed_record_games;

static void distributed_write_player_record(
	char const *file_name,
	char const *address,
	long machine_index,
	char const *names,
	char const *reason,
	unsigned long until)
{
	char discord_id[DISCORD_ID_SIZE] = "";
	char discord_name[DISCORD_NAME_SIZE] = "";
	char hardware_id[40] = "";
	char kept_names[96];
	char kept_reason[96];
	char hashed_address[48];
	char kept_address[48];
	char when[32] = "";
	time_t now = time(NULL);
	struct tm *local = localtime(&now);
	FILE *file;

	if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES && game_in_progress())
	{
		p2p_discord_sanitize(discord_id, sizeof(discord_id), distributed_client_identities[machine_index].discord_id, 0);
		p2p_discord_sanitize(discord_name, sizeof(discord_name),
			distributed_client_identities[machine_index].discord_name, 1);
	}
	if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		p2p_hardware_id_sanitize(hardware_id, 33, network_game_server_machine_hardware_id(machine_index));
	distributed_printable(kept_names, sizeof(kept_names), names);
	distributed_printable(kept_reason, sizeof(kept_reason), reason);
	distributed_ban_address(address, hashed_address, sizeof(hashed_address));
	distributed_printable(kept_address, sizeof(kept_address), hashed_address);
	if (local)
		strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", local);
	file = fopen(file_name, "a");
	if (!file)
	{
		error(_error_log, "could not open %s to add a player to it", file_name);
		return;
	}
	/* (the Discord user as the machine told it, which it may say is anyone's:
	marked so) */
	fprintf(file, "%s\tip=%s\thwid=%s\tdiscord_username=%s%s\tdiscord_id=%s%s\tplayers=%s\treason=%s", when,
		kept_address, hardware_id[0] ? hardware_id : "none",
		discord_name[0] ? discord_name : "none", discord_name[0] ? " (self-reported)" : "",
		discord_id[0] ? discord_id : "none", discord_id[0] ? " (self-reported)" : "",
		kept_names, kept_reason);
	if (until)
		fprintf(file, "\tuntil=%lu", until);
	/* (a ban for a number of games: those that start from now on count,
	network_distributed_bans_game_ended) */
	if (distributed_record_games > 0 && !strcmp(file_name, BANS_FILE))
		fprintf(file, "\tgames=%ld\tgames_after=%lu", distributed_record_games, (unsigned long)now);
#ifdef HALO_GAME_BROWSER
	/* (a machine whose players proved who they are over Delta Peer, bound
	to this host: their accounts and device, so the ban follows the account
	too) */
	if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
	{
		char identity[256];

		if (delta_peer_game_machine_identity_text((int)machine_index, identity, (int)sizeof(identity)) > 0)
			fprintf(file, "\t%s", identity);
	}
#endif
	fprintf(file, "\n");
	fclose(file);
}

/* (the host) a client machine's address as text, its real one (an internet
play peer's), without its port, and an address as the server has it: for a
dedicated server's private combat log alone (server_combat.c), never the
log or anything shown */
void network_distributed_machine_address(
	long machine_index,
	char *text,
	long size)
{
	distributed_machine_address_text(machine_index, text, size);
}

void network_distributed_address_text(
	unsigned long address,
	char *text,
	long size)
{
	distributed_address_text(address, text, size);
}

/* (the host) a player a dedicated server's combat flags suspect: a line in
CHEATERS_FILE (the address as a keyed hash), neither dropped nor banned */
void network_distributed_note_suspect(
	long machine_index,
	char const *names,
	char const *reason)
{
	char address[32];

	distributed_machine_address_text(machine_index, address, sizeof(address));
	distributed_write_player_record(CHEATERS_FILE, address, machine_index, names, reason, 0);
}

/* (the host) a player dropped for cheating: in CHEATERS_FILE, and banned
(BANS_FILE) */
static void distributed_log_cheater(
	long machine_index,
	char const *names,
	char const *reason)
{
	char address[32];

	distributed_machine_address_text(machine_index, address, sizeof(address));
	distributed_write_player_record(CHEATERS_FILE, address, machine_index, names, reason, 0);
	distributed_write_player_record(BANS_FILE, address, machine_index, names, reason, 0);
}

/* a line of BANS_FILE's field (its "name=" given), up to the next tab or
the line's end, kept to printable ASCII, in text; FALSE if it has none */
static boolean distributed_ban_field(
	char const *line,
	char const *name,
	char *text,
	long size)
{
	char const *field = line;
	long name_length = (long)strlen(name);
	long length = 0;

	if (size > 0)
		text[0] = 0;
	/* (a field's name begins the line or follows a tab) */
	while (field && *field)
	{
		if ((field == line || field[-1] == '\t') && !strncmp(field, name, (size_t)name_length))
			break;
		field = strchr(field, '\t');
		if (field)
			field++;
	}
	if (!field || !*field)
		return FALSE;
	for (field += name_length; *field && *field != '\t' && *field != '\r' && *field != '\n' && length < size - 1;
		field++)
	{
		text[length++] = *field >= 32 && *field < 127 ? *field : '?';
	}
	if (size > 0)
		text[length] = 0;
	return TRUE;
}

/* when a line of BANS_FILE's ban ends (its "until=", seconds since 1970); 0
if it is for ever */
static unsigned long distributed_ban_until(
	char const *line)
{
	char text[24];

	if (!distributed_ban_field(line, "until=", text, sizeof(text)))
		return 0;
	return strtoul(text, NULL, 10);
}

/* whether a line of BANS_FILE's ban is over: for a while, and that time
past; or for a number of games ("games="), and none left */
static boolean distributed_ban_over(
	char const *line)
{
	unsigned long until = distributed_ban_until(line);
	char text[24];

	if (until && (unsigned long)time(NULL) >= until)
		return TRUE;
	return distributed_ban_field(line, "games=", text, sizeof(text)) && strtol(text, NULL, 10) <= 0;
}

/* whether a line of BANS_FILE's is a ban (an address or a hardware id to
refuse, or a dedicated server's name rule: a field "name="; # begins a
comment) */
static boolean distributed_ban_line(
	char const *line)
{
	char name[4];

	return line[0] != '#' && (strstr(line, "ip=") || strstr(line, "hwid=") || strstr(line, "account=") ||
		strstr(line, "device=") || distributed_ban_field(line, "name=", name, sizeof(name)));
}

/* (the dedicated server's, server_shared_bans.c: the bans file several
servers share, checked after BANS_FILE; NULL none) a machine's address as
BANS_FILE matches it (dotted, or empty), its hardware id, and its proven
accounts and device as a line of BANS_FILE has them (or empty). Set by
network_distributed_set_more_bans, below; a build without the game browser
has no dedicated server, and none */
static boolean (*distributed_more_bans)(char const *address, char const *hardware_id, char const *identity);

#ifdef HALO_GAME_BROWSER
/* (the dedicated server: server_commands.c, as a player joins or changes
their name) whether a player's name (count characters, as Unicode code
points) is one a line of BANS_FILE's names, its "name=" (server_names.h's
rule key: case, accents, look-alike letters, color codes and spaces aside,
the whole name; never a part of one), the ban not over (its "until="): the
rule as written, kept to printable ASCII, in rule */
boolean network_distributed_name_banned(
	unsigned int const *name,
	int count,
	char *rule,
	long rule_size)
{
	char line[512];
	char text[96];
	FILE *file;
	boolean banned = FALSE;

	if (rule_size > 0)
		rule[0] = 0;
	if (!name || count <= 0)
		return FALSE;
	file = fopen(BANS_FILE, "r");
	if (!file)
		return FALSE;
	while (!banned && fgets(line, sizeof(line), file))
	{
		char const *start;
		char const *end;

		if (line[0] == '#' || !distributed_ban_field(line, "name=", text, sizeof(text)))
			continue;
		if (distributed_ban_over(line))
			continue;
		/* (the rule's own text, as it is in the file: UTF-8 kept for its
		key, unlike distributed_ban_field's printable copy) */
		start = line;
		while (start && !((start == line || start[-1] == '\t') && !strncmp(start, "name=", 5)))
		{
			start = strchr(start, '\t');
			if (start)
				start++;
		}
		if (!start)
			continue;
		start += 5;
		end = start + strcspn(start, "\t\r\n");
		if ((size_t)(end - start) >= sizeof(text))
			continue;
		csmemcpy(text, start, (size_t)(end - start));
		text[end - start] = 0;
		if (!server_names_rule_matches(text, name, count))
			continue;
		banned = TRUE;
		distributed_printable(rule, rule_size, text);
	}
	fclose(file);
	return banned;
}

void network_distributed_set_more_bans(
	boolean (*check)(char const *address, char const *hardware_id, char const *identity))
{
	distributed_more_bans = check;
}

/* (the dedicated server: server_commands.c) a comment line in BANS_FILE,
"# " and the text (kept to printable ASCII): TRUE if written */
boolean network_distributed_ban_comment(
	char const *text)
{
	char kept[192];
	FILE *file;

	distributed_printable(kept, sizeof(kept), text);
	file = fopen(BANS_FILE, "a");
	if (!file)
		return FALSE;
	fprintf(file, "# %s\n", kept);
	fclose(file);
	return TRUE;
}
#endif

/* (the host's) each client machine's budget for its lobby messages
(network_rules.h), and whether its going over has been logged since it
joined or came back to the lobby */
static struct
{
	struct network_rules_lobby_budget budget;
	boolean logged;
} distributed_lobby_budgets[HALO_PORT_MAXIMUM_NETWORK_MACHINES];

/* (the host's) each client machine's budget for saying it is ready
(network_rules.h: each one has the host send it the game's state again),
full again when the machine joins or comes back to the lobby */
static struct network_rules_lobby_budget distributed_ready_budgets[HALO_PORT_MAXIMUM_NETWORK_MACHINES];

/* (the host: network_server_manager.c) a machine joined the game, or came
back to its lobby from the carnage report: its budget full again */
void network_distributed_machine_gone(
	long machine_index)
{
	if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
	{
		distributed_machine_ready[machine_index] = FALSE;
		network_rules_lobby_budget_reset(&distributed_ready_budgets[machine_index]);
	}
}

void network_distributed_lobby_budget_reset(
	long machine_index)
{
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		return;
	network_rules_lobby_budget_reset(&distributed_lobby_budgets[machine_index].budget);
	distributed_lobby_budgets[machine_index].logged = FALSE;
}

/* (the host's) a client machine's lobby message dropped, over its budget:
logged once (the machine's index, nothing of the message or of its
address). The one place a refused message of a machine's is counted: a
count of each player's refusals, as evidence for the host, is fed from
here (not yet) */
static void distributed_lobby_message_refused(
	long machine_index)
{
	if (!distributed_lobby_budgets[machine_index].logged)
	{
		distributed_lobby_budgets[machine_index].logged = TRUE;
		error(_error_silent, "machine #%ld sends lobby messages faster than %d a second: the ones past that dropped",
			machine_index, NETWORK_RULES_LOBBY_PER_SECOND);
	}
}

/* (the host: network_server_message_handler.c) whether a client machine's
lobby message (its settings, a player's settings, a player added or
removed) is in its budget: FALSE to drop it */
boolean network_distributed_lobby_message_allowed(
	long machine_index)
{
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		return TRUE;
	if (network_rules_lobby_budget_take(&distributed_lobby_budgets[machine_index].budget,
		(uint32_t)system_milliseconds()))
	{
		return TRUE;
	}
	distributed_lobby_message_refused(machine_index);
	return FALSE;
}

/* (the host: network_server_manager.c) whether a machine of this address
(host byte order; an internet play peer's by its real one) is banned: its
address one of BANS_FILE's (each line's "ip=", which a host may add or
take out by hand), and the ban not over (its "until=") */
boolean network_distributed_banned(
	unsigned long address,
	char const *hardware_id)
{
	char text[32];
	char hashed[48];
	char line[512];
	char kept_hardware_id[40];
	char const *matched = NULL;
	long line_number = 0;
	FILE *file;
	boolean banned = FALSE;

	p2p_hardware_id_sanitize(kept_hardware_id, 33, hardware_id);
	if (address)
		distributed_address_text(address, text, sizeof(text));
	else
		text[0] = 0;
	file = fopen(BANS_FILE, "r");
	if (!file)
		return distributed_more_bans && distributed_more_bans(strcmp(text, "unknown") ? text : "", kept_hardware_id, "");
	/* (a line's address as kept, or as written by hand: either is taken) */
	if (text[0] && strcmp(text, "unknown"))
		distributed_ban_address(text, hashed, sizeof(hashed));
	else
		hashed[0] = 0;
	while (!banned && fgets(line, sizeof(line), file))
	{
		char const *ip = strstr(line, "ip=");
		char const *hwid = strstr(line, "hwid=");
		size_t length = csstrlen(text);
		size_t hashed_length = csstrlen(hashed);
		size_t hardware_id_length = csstrlen(kept_hardware_id);

		line_number++;
		/* (not a comment, nor a ban for a while that is over) */
		if (!distributed_ban_line(line) || distributed_ban_over(line))
			continue;

		/* (the whole address: 1.2.3.4 is not 1.2.3.45) */
		if (length && ip && !strncmp(ip + 3, text, length) &&
			(ip[3 + length] == '\t' || ip[3 + length] == '\n' || ip[3 + length] == '\r' ||
				ip[3 + length] == ' ' || ip[3 + length] == 0))
		{
			banned = TRUE;
			matched = "address";
		}
		if (hashed_length && ip && !strncmp(ip + 3, hashed, hashed_length) &&
			(ip[3 + hashed_length] == '\t' || ip[3 + hashed_length] == '\n' || ip[3 + hashed_length] == '\r' ||
				ip[3 + hashed_length] == ' ' || ip[3 + hashed_length] == 0))
		{
			banned = TRUE;
			matched = "address";
		}
		/* (or the whole hardware id) */
		if (hardware_id_length && hwid && !strncmp(hwid + 5, kept_hardware_id, hardware_id_length) &&
			(hwid[5 + hardware_id_length] == '\t' || hwid[5 + hardware_id_length] == '\n' ||
				hwid[5 + hardware_id_length] == '\r' || hwid[5 + hardware_id_length] == ' ' ||
				hwid[5 + hardware_id_length] == 0))
		{
			banned = TRUE;
			matched = matched ? "address and hardware id" : "hardware id";
		}
		/* (which ban it was, for the host's log: the line, its players and
		its reason, never the address) */
		if (banned)
		{
			char players[64], reason[96];

			distributed_ban_field(line, "players=", players, sizeof(players));
			distributed_ban_field(line, "reason=", reason, sizeof(reason));
			error(_error_log, "bans.txt line %ld matches by %s (players %s, reason %s)", line_number, matched,
				players[0] ? players : "-", reason[0] ? reason : "-");
		}
	}
	fclose(file);
	if (!banned && distributed_more_bans)
		banned = distributed_more_bans(strcmp(text, "unknown") ? text : "", kept_hardware_id, "");
	return banned;
}

#ifdef HALO_GAME_BROWSER
/* whether an ID (32 hex digits) is one of a comma list's */
static boolean distributed_listed(
	char const *list,
	char const *id)
{
	size_t length = csstrlen(id);
	char const *cursor = list;

	while (length && cursor && *cursor)
	{
		if (!strncmp(cursor, id, length) && (cursor[length] == ',' || cursor[length] == 0))
			return TRUE;
		cursor = strchr(cursor, ',');
		if (cursor)
			cursor++;
	}
	return FALSE;
}

/* (the dedicated server: server_moderation.c, once a machine's players
proved who they are) whether one of its verified accounts, or its device,
is banned in BANS_FILE (a line's "account=" or "device=", the ban not
over) */
boolean network_distributed_identity_banned(
	long machine_index)
{
	char identity[256], accounts[160], device[40], line[768], field[160];
	FILE *file;
	boolean banned = FALSE;

	if (delta_peer_game_machine_identity_text((int)machine_index, identity, (int)sizeof(identity)) <= 0)
		return FALSE;
	distributed_ban_field(identity, "account=", accounts, sizeof(accounts));
	distributed_ban_field(identity, "device=", device, sizeof(device));
	file = fopen(BANS_FILE, "r");
	if (!file)
		return distributed_more_bans && distributed_more_bans("", "", identity);
	while (!banned && fgets(line, sizeof(line), file))
	{
		char const *cursor;

		if (!distributed_ban_line(line) || distributed_ban_over(line))
			continue;
		if (device[0] && distributed_ban_field(line, "device=", field, sizeof(field)) && !strcmp(field, device))
			banned = TRUE;
		if (!banned && distributed_ban_field(line, "account=", field, sizeof(field)))
		{
			for (cursor = accounts; cursor && *cursor && !banned; )
			{
				char one[40];
				size_t length = strcspn(cursor, ",");

				if (length < sizeof(one))
				{
					csmemcpy(one, cursor, length);
					one[length] = 0;
					banned = distributed_listed(field, one);
				}
				cursor = strchr(cursor, ',');
				if (cursor)
					cursor++;
			}
		}
	}
	fclose(file);
	if (!banned && distributed_more_bans)
		banned = distributed_more_bans("", "", identity);
	return banned;
}
#endif

/* (the dedicated server's sv_ban_account) a Delta account banned that need
not be in the game: a line of BANS_FILE with only its account (32 hex
digits), for ever (until 0) or until then, its handle as the players';
docs/delta/control.md, "Shared ban lists". TRUE if written */
boolean network_distributed_ban_account(
	char const *account,
	char const *handle,
	char const *reason,
	unsigned long until)
{
	char kept_handle[64];
	char kept_reason[96];
	char when[32] = "";
	time_t now = time(NULL);
	struct tm *local = localtime(&now);
	FILE *file;
	long index;

	for (index = 0; index < 32; index++)
	{
		if (!account || !((account[index] >= '0' && account[index] <= '9') ||
			(account[index] >= 'a' && account[index] <= 'f')))
		{
			return FALSE;
		}
	}
	if (account[32])
		return FALSE;
	distributed_printable(kept_handle, sizeof(kept_handle), handle && handle[0] ? handle : "-");
	distributed_printable(kept_reason, sizeof(kept_reason), reason);
	if (local)
		strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", local);
	file = fopen(BANS_FILE, "a");
	if (!file)
		return FALSE;
	fprintf(file, "%s\tip=none\thwid=none\tplayers=%s\treason=%s", when, kept_handle, kept_reason);
	if (until)
		fprintf(file, "\tuntil=%lu", until);
	fprintf(file, "\taccount=%s\n", account);
	fclose(file);
	return TRUE;
}

/* (the host: network_server_manager.c, its ban command; the dedicated
server's sv_ban, port/common/server/host/server_commands.c) a machine banned: its line
in BANS_FILE, for ever (until 0) or until then (seconds since 1970), and
every machine told, "<names> <reason>" (the Discord user of the machine at
the index, if it is one in the game; its address, host byte order) */
void network_distributed_ban_until(
	long machine_index,
	unsigned long address,
	char const *names,
	char const *reason,
	unsigned long until)
{
	char text[32];
	char kept_names[64];
	char discord_id[DISCORD_ID_SIZE] = "";
	char discord_name[DISCORD_NAME_SIZE] = "";
	char discord[DISCORD_ID_SIZE + DISCORD_NAME_SIZE + 16] = "";
	char notice[MAXIMUM_NOTICE_LENGTH];

	distributed_address_text(address, text, sizeof(text));
	distributed_write_player_record(BANS_FILE, text, machine_index, names, reason, until);
	distributed_printable(kept_names, sizeof(kept_names), names);
	if (game_in_progress() && machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
	{
		p2p_discord_sanitize(discord_id, sizeof(discord_id), distributed_client_identities[machine_index].discord_id, 0);
		p2p_discord_sanitize(discord_name, sizeof(discord_name),
			distributed_client_identities[machine_index].discord_name, 1);
	}
	/* (a player's Discord account is the host's to know, never the lobby's:
	it is in the bans file, and in this host's log; the notice names the
	player's game name alone) */
	if (discord_id[0] || discord_name[0])
	{
		snprintf(discord, sizeof(discord), " (Discord: %s, %s)", discord_name, discord_id);
		error(_error_log, "banned %s%s: %s", kept_names, discord, reason);
	}
	snprintf(notice, sizeof(notice), "%s %s", kept_names, reason);
	/* (to every client in the game: in the lobby, the host's own) */
	if (game_in_progress())
		distributed_send_notice(notice);
	else
	{
		console_warning("%s", notice);
		error(_error_log, "%s", notice);
	}
}

/* BANS_FILE rewritten, each ban line (not a comment, nor another's) given
to edit, which changes it in place (within LINE_SIZE) and answers whether
it stays; FALSE when nothing changed, or the file could not be rewritten */
typedef boolean (*distributed_ban_edit)(char *line, long size, void *context, boolean *changed);

static boolean distributed_bans_rewrite(
	distributed_ban_edit edit,
	void *context)
{
	enum
	{
		MAXIMUM_BANS_FILE_SIZE = 1024 * 1024,
	};
	char *contents;
	char line[512];
	long size = 0;
	boolean changed = FALSE;
	FILE *file = fopen(BANS_FILE, "r");

	if (!file)
		return FALSE;
	contents = malloc(MAXIMUM_BANS_FILE_SIZE);
	if (!contents)
	{
		fclose(file);
		error(_error_log, "no memory to rewrite %s", BANS_FILE);
		return FALSE;
	}
	while (fgets(line, sizeof(line), file))
	{
		long length;

		if (distributed_ban_line(line) && !edit(line, (long)sizeof(line), context, &changed))
		{
			changed = TRUE;
			continue;
		}
		length = (long)strlen(line);
		if (size + length >= MAXIMUM_BANS_FILE_SIZE)
		{
			fclose(file);
			free(contents);
			error(_error_log, "%s is too large to rewrite", BANS_FILE);
			return FALSE;
		}
		csmemcpy(contents + size, line, length);
		size += length;
	}
	fclose(file);
	if (changed)
	{
		file = fopen(BANS_FILE, "w");
		if (!file || (size && fwrite(contents, 1, (size_t)size, file) != (size_t)size))
		{
			if (file)
				fclose(file);
			error(_error_log, "could not write %s", BANS_FILE);
			changed = FALSE;
		}
		else
			fclose(file);
	}
	free(contents);
	return changed;
}

/* a line's "games=" set to games, the rest of it as it was */
static void distributed_ban_set_games(
	char *line,
	long size,
	long games)
{
	char rest[512];
	char *field = strstr(line, "\tgames=");
	char *end;

	if (!field)
		return;
	field += 7;
	end = field;
	while (*end >= '0' && *end <= '9')
		end++;
	if (*end == '-')
		end++;
	snprintf(rest, sizeof(rest), "%s", end);
	snprintf(field, (size_t)(size - (field - line)), "%ld%s", games, rest);
}

struct distributed_ban_games_add
{
	char const *hardware_id;
	char const *address;
	long games;
	boolean added;
};

/* (network_distributed_ban_games's) a games ban of the same machine, not
over: its games added to */
static boolean distributed_ban_games_add_edit(
	char *line,
	long size,
	void *context,
	boolean *changed)
{
	struct distributed_ban_games_add *add = (struct distributed_ban_games_add *)context;
	char text[48];
	long games;

	if (add->added || !distributed_ban_field(line, "games=", text, sizeof(text)) || distributed_ban_over(line))
		return TRUE;
	games = strtol(text, NULL, 10);
	if ((add->hardware_id[0] && distributed_ban_field(line, "hwid=", text, sizeof(text)) &&
		!strcmp(text, add->hardware_id)) ||
		(add->address[0] && distributed_ban_field(line, "ip=", text, sizeof(text)) && !strcmp(text, add->address)))
	{
		distributed_ban_set_games(line, size, games + add->games);
		add->added = TRUE;
		*changed = TRUE;
	}
	return TRUE;
}

/* (the dedicated server's sv_ban <player> 3g) a machine banned for a
number of games, the games that start from now on: as
network_distributed_ban_until does, with "games=" in its line; a games ban
of that machine already (by hardware id or address) gets them added to
what it has left */
void network_distributed_ban_games(
	long machine_index,
	unsigned long address,
	char const *names,
	char const *reason,
	long games)
{
	struct distributed_ban_games_add add;
	char text[32];
	char hashed[48];
	char kept_address[48];
	char hardware_id[40] = "";

	if (games < 1)
		return;
	distributed_address_text(address, text, sizeof(text));
	distributed_ban_address(text, hashed, sizeof(hashed));
	distributed_printable(kept_address, sizeof(kept_address), hashed);
	if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		p2p_hardware_id_sanitize(hardware_id, 33, network_game_server_machine_hardware_id(machine_index));
	add.hardware_id = hardware_id;
	add.address = kept_address;
	add.games = games;
	add.added = FALSE;
	if (distributed_bans_rewrite(distributed_ban_games_add_edit, &add) && add.added)
	{
		error(_error_log, "%s: %ld more games on their ban", names, games);
		return;
	}
	distributed_record_games = games;
	network_distributed_ban_until(machine_index, address, names, reason, 0);
	distributed_record_games = 0;
}

/* (network_distributed_bans_game_ended's) a games ban made before the
game started: one game fewer; none left, the line taken out */
static boolean distributed_ban_game_ended_edit(
	char *line,
	long size,
	void *context,
	boolean *changed)
{
	unsigned long started = *(unsigned long const *)context;
	char text[24];
	long games;

	if (!distributed_ban_field(line, "games=", text, sizeof(text)))
		return TRUE;
	games = strtol(text, NULL, 10);
	if (distributed_ban_field(line, "games_after=", text, sizeof(text)) && strtoul(text, NULL, 10) >= started)
		return TRUE;
	*changed = TRUE;
	if (games <= 1)
	{
		char players[96];

		distributed_ban_field(line, "players=", players, sizeof(players));
		error(_error_log, "the ban of %s is over: its games are played", players[0] ? players : "a machine");
		return FALSE;
	}
	distributed_ban_set_games(line, size, games - 1);
	return TRUE;
}

/* (the dedicated server: dedicated.c, as a game ends) the bans for a number
of games counted down: each one made before the game started (Unix seconds)
has one game fewer, and one with none left is taken out of BANS_FILE.
Nothing is written when no line has "games=" */
void network_distributed_bans_game_ended(
	unsigned long started)
{
	(void)distributed_bans_rewrite(distributed_ban_game_ended_edit, &started);
}

/* (the dedicated server's sv_banlist) the games BANS_FILE's index-th ban
(as network_distributed_ban_entry counts) has left: 0 when it is not a
ban for a number of games */
long network_distributed_ban_entry_games(
	long index)
{
	char line[512];
	char text[24];
	FILE *file = fopen(BANS_FILE, "r");
	long count = 0;
	long games = 0;

	if (!file)
		return 0;
	while (fgets(line, sizeof(line), file))
	{
		if (!distributed_ban_line(line) || count++ != index)
			continue;
		if (distributed_ban_field(line, "games=", text, sizeof(text)))
			games = strtol(text, NULL, 10);
		break;
	}
	fclose(file);
	return games > 0 ? games : 0;
}

void network_distributed_ban(
	long machine_index,
	unsigned long address,
	char const *names)
{
	network_distributed_ban_until(machine_index, address, names, "banned by the host", 0);
}

/* (the dedicated server's sv_banlist) BANS_FILE's index-th ban (from 0,
comments and other lines not counted): when it was made, the hardware id
banned ("none"), the players' names (a name rule's line: "name=" and its
name), why, and when it ends (0: never); no address. FALSE past the last */
boolean network_distributed_ban_entry(
	long index,
	char *when,
	long when_size,
	char *hardware_id,
	long hardware_id_size,
	char *players,
	long players_size,
	char *reason,
	long reason_size,
	unsigned long *until)
{
	char line[512];
	FILE *file = fopen(BANS_FILE, "r");
	long count = 0;
	boolean found = FALSE;

	if (!file)
		return FALSE;
	while (!found && fgets(line, sizeof(line), file))
	{
		if (!distributed_ban_line(line))
			continue;
		if (count++ != index)
			continue;
		found = TRUE;
		/* (the first field, its date and time) */
		{
			long length = 0;

			while (line[length] && line[length] != '\t' && line[length] != '\n' && length < when_size - 1)
			{
				when[length] = line[length] >= 32 && line[length] < 127 ? line[length] : '?';
				length++;
			}
			when[length] = 0;
			/* (a line written by hand may begin with a field) */
			if (strchr(when, '='))
				when[0] = 0;
		}
		if (!distributed_ban_field(line, "hwid=", hardware_id, hardware_id_size) || !hardware_id[0])
			snprintf(hardware_id, (size_t)hardware_id_size, "none");
		/* (a name rule's line, with no players: its name, as the line has
		it) */
		if (!distributed_ban_field(line, "players=", players, players_size) && players_size > 5 &&
			distributed_ban_field(line, "name=", players + 5, players_size - 5))
		{
			csmemcpy(players, "name=", 5);
		}
		distributed_ban_field(line, "reason=", reason, reason_size);
		*until = distributed_ban_until(line);
	}
	fclose(file);
	return found;
}

/* (the dedicated server's sv_unban) BANS_FILE's index-th ban (as
network_distributed_ban_entry counts) taken out, every other line kept as
it was; FALSE if there is none, or the file could not be written */
boolean network_distributed_unban(
	long index)
{
	enum
	{
		/* (a bans file larger than this is not rewritten) */
		MAXIMUM_BANS_FILE_SIZE = 1024 * 1024,
	};
	/* (the file's lines kept, on the heap only while it is rewritten: a
	static buffer was a megabyte of every build's image, the console's
	too) */
	char *contents;
	char line[512];
	long size = 0;
	long count = 0;
	boolean found = FALSE;
	FILE *file = fopen(BANS_FILE, "r");

	if (!file)
		return FALSE;
	contents = malloc(MAXIMUM_BANS_FILE_SIZE);
	if (!contents)
	{
		fclose(file);
		error(_error_log, "no memory to rewrite %s", BANS_FILE);
		return FALSE;
	}
	while (fgets(line, sizeof(line), file))
	{
		long length = (long)strlen(line);

		if (distributed_ban_line(line) && count++ == index)
		{
			found = TRUE;
			continue;
		}
		if (size + length >= MAXIMUM_BANS_FILE_SIZE)
		{
			fclose(file);
			free(contents);
			error(_error_log, "%s is too large to rewrite", BANS_FILE);
			return FALSE;
		}
		csmemcpy(contents + size, line, length);
		size += length;
	}
	fclose(file);
	if (found)
		file = fopen(BANS_FILE, "w");
	if (!found || !file)
	{
		if (found)
			error(_error_log, "could not open %s to take a ban out of it", BANS_FILE);
		free(contents);
		return FALSE;
	}
	if (size && fwrite(contents, 1, (size_t)size, file) != (size_t)size)
	{
		fclose(file);
		free(contents);
		error(_error_log, "could not write %s", BANS_FILE);
		return FALSE;
	}
	fclose(file);
	free(contents);
	return TRUE;
}

/* (the host: network_server_manager.c) a notice about the game: in a game,
to every client and here; in the lobby, here alone (the console and the
log) */
void network_distributed_host_notice(
	char const *text)
{
	if (game_in_progress())
		distributed_send_notice(text);
	else
	{
		console_warning("%s", text);
		error(_error_log, "%s", text);
	}
}

/* (the host: network_server_manager.c, its kick command) players kicked by
the host, which may join again: every machine told, nothing kept (no line
in BANS_FILE) */
void network_distributed_kick_reason(
	char const *names,
	char const *reason);

void network_distributed_kick(
	char const *names)
{
	network_distributed_kick_reason(names, NULL);
}

/* (the host's Moderation screen: moderation_screen.c) the same, with why
(NULL or empty: nothing said) */
void network_distributed_kick_reason(
	char const *names,
	char const *reason)
{
	char kept_names[64];
	char kept_reason[64] = "";
	char notice[MAXIMUM_NOTICE_LENGTH];

	distributed_printable(kept_names, sizeof(kept_names), names);
	if (reason && reason[0])
		distributed_printable(kept_reason, sizeof(kept_reason), reason);
	snprintf(notice, sizeof(notice), "%s kicked by the host%s%s", kept_names, kept_reason[0] ? ": " : "", kept_reason);
	/* (to every client in the game: in the lobby, the host's own) */
	if (game_in_progress())
		distributed_send_notice(notice);
	else
	{
		console_warning("%s", notice);
		error(_error_log, "%s", notice);
	}
}

/* whether a client machine's clock ran fast over a window: its ticks going
by faster than CLIENT_CLOCK_FAST_RATE times as fast as time (an original
Xbox's, CLIENT_CLOCK_FAST_RATE times CLIENT_CLOCK_XBOX_RATE), and ahead of
the host's */
static boolean distributed_client_clock_fast(
	real rate,
	long ahead,
	boolean original_xbox)
{
	real fastest = CLIENT_CLOCK_FAST_RATE * (original_xbox ? CLIENT_CLOCK_XBOX_RATE : 1.0f);

	return rate > fastest && ahead > CLIENT_CLOCK_AHEAD_TICKS;
}

/* (the host) a client machine's tick, which one of its messages is
stamped with: its clock measured, each window, against the host's; one
whose game runs fast (distributed_client_clock) has its players'
predictions refused, and if it goes on, is dropped */
static void distributed_note_client_clock(
	long machine_index,
	long tick)
{
	struct distributed_client_clock *clock;
	unsigned long now = system_milliseconds();
	unsigned long elapsed;

	/* MCC clocks include only host-approved speed changes. Other maps use wall time. */
	now = mcc_game_speed_clock(now);
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		return;
	clock = &distributed_client_clocks[machine_index];
	if (distributed_handling_stream_message && tick - game_time_get() > CLIENT_CLOCK_AHEAD_TICKS)
		clock->ahead_on_stream = TRUE;
	if (clock->window_tick == NONE)
	{
		clock->latest_tick = tick;
		clock->window_tick = tick;
		clock->window_time = now;
		return;
	}
	if (tick > clock->latest_tick)
		clock->latest_tick = tick;
	elapsed = now - clock->window_time;
	if (elapsed < CLIENT_CLOCK_WINDOW_MILLISECONDS)
		return;
	{
		real rate = (real)(clock->latest_tick - clock->window_tick) /
			((real)elapsed * (real)TICKS_PER_SECOND / 1000.0f);
		long ahead = clock->latest_tick - game_time_get();

		clock->fast = distributed_client_clock_fast(rate, ahead,
			delta_peer_game_machine_platform((int)machine_index) == _delta_platform_xbox);
		/* (each window it ran fast, counted for the server's moderators) */
		if (clock->fast)
			host_evidence_note(machine_index, _host_evidence_clock);
		if (!clock->fast)
		{
			clock->fast_windows = 0;
			clock->ahead_on_stream = FALSE;
			clock->logged_unverified = FALSE;
		}
		else if (++clock->fast_windows == 1)
		{
			error(_error_log, "machine #%ld's game runs %.2f times as fast as this host's (%ld ticks ahead): "
				"its players' predictions refused", machine_index, rate, ahead);
		}
		else if (clock->fast_windows >= CLIENT_CLOCK_FAST_WINDOWS && clock->ahead_on_stream)
		{
			error(_error_log, "machine #%ld's game ran %.2f times as fast as this host's for %d seconds "
				"(%ld ticks ahead): dropped", machine_index, rate,
				CLIENT_CLOCK_FAST_WINDOWS * CLIENT_CLOCK_WINDOW_MILLISECONDS / 1000, ahead);
			{
				char names[64];
				char discord_id[DISCORD_ID_SIZE];
				char discord_name[DISCORD_NAME_SIZE];
				char discord[DISCORD_ID_SIZE + DISCORD_NAME_SIZE + 16] = "";
				char reason[96];
				char text[MAXIMUM_NOTICE_LENGTH];

				distributed_machine_player_names(machine_index, names, sizeof(names));
				p2p_discord_sanitize(discord_id, sizeof(discord_id),
					distributed_client_identities[machine_index].discord_id, 0);
				p2p_discord_sanitize(discord_name, sizeof(discord_name),
					distributed_client_identities[machine_index].discord_name, 1);
				/* (a player's Discord account is the host's to know, never the
				lobby's: it goes to this host's own log, and the notice says the
				game's name alone) */
				if (discord_id[0] || discord_name[0])
				{
					snprintf(discord, sizeof(discord), " (Discord: %s, %s)", discord_name, discord_id);
					error(_error_log, "machine #%ld kicked for a speed hack%s", machine_index, discord);
				}
				snprintf(reason, sizeof(reason), "speed hack (game ran %.2f times as fast)", rate);
				snprintf(text, sizeof(text), "%s kicked by the host: their game ran %.2f times as fast (a speed hack)",
					names, rate);
				distributed_send_notice(text);
				distributed_log_cheater(machine_index, names, reason);
			}
			network_game_server_kick_machine(machine_index, TRUE);
			clock->fast_windows = 0;
			clock->ahead_on_stream = FALSE;
		}
		/* dropped, banned and kept out only when its stream said so too; on
		its datagrams' word alone (which another machine could have sent as
		from its address, to have it dropped and logged as a cheater) it
		stays, its players' predictions refused while they say so, and is
		logged once, unverified (dropped as above if its stream says so later) */
		else if (clock->fast_windows >= CLIENT_CLOCK_FAST_WINDOWS)
		{
			clock->fast_windows = CLIENT_CLOCK_FAST_WINDOWS;
			if (!clock->logged_unverified)
			{
				char names[64];
				char reason[96];
				char address[32];

				error(_error_log, "machine #%ld's datagrams said its game ran %.2f times as fast as this host's "
					"for %d seconds (%ld ticks ahead), its stream not: not dropped (unverified)", machine_index, rate,
					CLIENT_CLOCK_FAST_WINDOWS * CLIENT_CLOCK_WINDOW_MILLISECONDS / 1000, ahead);
				distributed_machine_player_names(machine_index, names, sizeof(names));
				snprintf(reason, sizeof(reason), "unverified speed hack (its datagrams only, not dropped: "
					"game ran %.2f times as fast)", rate);
				distributed_machine_address_text(machine_index, address, sizeof(address));
				distributed_write_player_record(CHEATERS_FILE, address, machine_index, names, reason, 0);
				clock->logged_unverified = TRUE;
			}
		}
	}
	clock->window_tick = clock->latest_tick;
	clock->window_time = now;
}

/* whether a client machine's game runs fast (distributed_note_client_clock):
its players' predictions not taken */
static boolean distributed_machine_clock_fast(
	long machine_index)
{
	return machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES &&
		distributed_client_clocks[machine_index].fast;
}

/* whether the messages handled now came in a batch (the unreliable ones;
one sent reliably comes on its own): a killing blow sent again reliably is
not overtaken by the newer damage sent with the ticks since
(distributed_message_stale) */
static boolean distributed_handling_batch;

/* a message of the distributed kind; machine_index is the sender's on the
host, NONE on a client */
/* a kind's entries' bytes as its reader takes them (the least, for those
of sizes of their own), and in *uniform whether every entry is that size
with nothing else after the header (a message of it splits on them) */
static word distributed_kind_entry_size(
	byte type,
	boolean *uniform)
{
	word size;

	switch (type)
	{
	case _distributed_message_player_prediction:
	case _distributed_message_unit_states: size = DISTRIBUTED_UNIT_STATE_MINIMUM_SIZE; break;
	case _distributed_message_player_statistics: size = sizeof(struct distributed_player_statistics); break;
	case _distributed_message_pings: size = sizeof(struct distributed_player_ping); break;
	case _distributed_message_actor_states: size = network_actors_entry_size(); break;
	case _distributed_message_structure_bsp: size = sizeof(struct distributed_structure_bsp); break;
	case _distributed_message_coop_presentation: size = network_coop_presentation_entry_size(); break;
	case _distributed_message_coop_events: size = network_coop_event_entry_size(); break;
	case _distributed_message_coop_skip_vote: size = network_coop_skip_vote_entry_size(); break;
	case _distributed_message_coop_device_groups: size = network_coop_device_group_entry_size(); break;
	case _distributed_message_coop_object_names: size = network_coop_object_names_entry_size(); break;
	case _distributed_message_coop_object_transforms: size = network_coop_object_transform_entry_size(); break;
	case _distributed_message_actor_damage: size = network_actors_damage_entry_size(); break;
	case _distributed_message_coop_object_looks: size = network_coop_object_look_entry_size(); break;
	case _distributed_message_damage_animations: size = network_objects_damage_animation_entry_size(); break;
	case _distributed_message_coop_screen_effect: size = network_coop_screen_effect_entry_size(); break;
	case _distributed_message_coop_device_states: size = network_coop_device_state_entry_size(); break; HALO2(case _distributed_message_props_states: size = ragdolls_props_network_entry_size(); break; case _distributed_message_h2_medals: size = h2_medals_network_entry_size(); break; case _distributed_message_h2_emblems: size = h2_emblem_net_entry_size(); break; case _distributed_message_h2_dual_wield: size = h2_dual_wield_network_entry_size(); break; case _distributed_message_h2_build_stamp: size = h2_net_stamp_entry_size(); break; case _distributed_message_h3_appearance: size = h3_appearance_net_entry_size(); break; case _distributed_message_h3_equipment: size = h3_equipment_net_entry_size(); break; case _distributed_message_h3_host_migration: size = h3_host_migration_entry_size(); break; case _distributed_message_h3_forge_edits: size = forge_network_entry_size(); break;)
	case _distributed_message_pickups: size = sizeof(struct distributed_pickup); break;
	case _distributed_message_aim_assist_policy: size = NETWORK_RULES_AIM_ASSIST_SIZE - sizeof(struct distributed_message_header); break;
	case _distributed_message_shield_effects: size = NETWORK_RULES_SHIELD_EFFECTS_SIZE - sizeof(struct distributed_message_header); break;
	case _distributed_message_chat_up:
	case _distributed_message_chat_down: size = DELTA_CHAT_BRIDGE_LINE_SIZE; break;
	case _distributed_message_chat_config: size = DELTA_CHAT_BRIDGE_CONFIG_SIZE; break;
	case _distributed_message_player_inputs: size = sizeof(struct distributed_player_input); break;
	case _distributed_message_relayed_actions: size = DISTRIBUTED_RELAYED_ACTION_MINIMUM_SIZE; break;
	case _distributed_message_game_state:
	case _distributed_message_objects_synchronized:
	case _distributed_message_notice:
	case _distributed_message_client_ready: size = 0; break;
	case _distributed_message_client_identity: size = sizeof(struct distributed_client_identity); break;
	case _distributed_message_damage_events:
	case _distributed_message_hit_reports: size = network_damage_entry_size(type); break;
	default: size = network_objects_entry_size(type); break;
	}
	if (uniform)
	{
		*uniform = size != 0 && type != _distributed_message_player_prediction &&
			type != _distributed_message_unit_states && type != _distributed_message_relayed_actions &&
			type != _distributed_message_game_state && type != _distributed_message_notice;
	}
	return size;
}

static void distributed_handle_message(
	long machine_index,
	word const *message,
	word size)
{
	struct distributed_message_header header;
	void const *entries = (byte const *)message + sizeof(header);
	short index;
	word entry_size;

	/* (none between games: loading, or in the menus) */
	if (size < sizeof(header) || !game_in_progress())
	{
		if (machine_index == NONE && !distributed_handling_batch)
			net_monitor_warning(_net_monitor_not_in_game, size >= sizeof(header) ?
				((struct distributed_message_header const *)message)->type : 0, size);
		return;
	}
#ifdef HALO_BIG_ENDIAN
	/* (a big-endian console: the message in this machine's order; a batch's
	messages each as it is handled) */
	if (((struct distributed_message_header const *)message)->type != _distributed_message_batch)
	{
		message = (word const *)distributed_wire_copy(message, size, TRUE);
		entries = (byte const *)message + sizeof(header);
	}
#endif
	/* port (Halo 2 and Halo 3 modes): the tags a message names come as their
	keys, made this machine's indices (halo2/h2_tag_map.c); a batch's
	messages each as it is handled */
	HALO2(if (((struct distributed_message_header const *)message)->type != _distributed_message_batch)
	{
		message = (word const *)h2_tag_map_in(message, size);
		entries = (byte const *)message + sizeof(header);
	})
	csmemcpy(&header, message, sizeof(header));
	/* (the server monitor: each message, and a datagram's tick from the host
	as it arrived) */
	if (machine_index == NONE)
	{
		net_monitor_message_in(header.type, size, header.game_time, distributed_handling_batch,
			!distributed_handling_batch && network_connection_last_read_was_unreliable());
#ifndef HALO_XBOX_CONSOLE
		/* (the network info's loss, display.net_info: counted only) */
		if (!distributed_handling_batch && network_connection_last_read_was_unreliable())
			latency_meter_host_tick(header.game_time);
#endif
	}
	/* a tick's messages in one: each as if it came alone */
	if (header.type == _distributed_message_batch)
	{
		word offset = sizeof(header);

		while (offset + sizeof(word) <= size)
		{
			word buffer[(sizeof(message_header) + DATAGRAM_MAXIMUM_SIZE + 1) / sizeof(word)];
			word length;

			csmemcpy(&length, (byte const *)message + offset, sizeof(word));
#ifdef HALO_BIG_ENDIAN
			distributed_wire_swap(&length, 1, sizeof(word));
#endif
			offset += sizeof(word);
			if (length > size - offset || length < sizeof(header) - sizeof(message_header) ||
				sizeof(message_header) + length > sizeof(buffer))
			{
				break;
			}
			csmemcpy(buffer, message, sizeof(message_header));
			csmemcpy((byte *)buffer + sizeof(message_header), (byte const *)message + offset, length);
			offset += length;
			/* (no batch in a batch) */
			if (((struct distributed_message_header const *)buffer)->type != _distributed_message_batch)
			{
				distributed_handling_batch = TRUE;
				distributed_handle_message(machine_index, buffer, (word)(sizeof(message_header) + length));
				distributed_handling_batch = FALSE;
			}
		}
		return;
	}
	/* port: MCC's kinds (mcc_network_messages.h), in an MCC game of a
	43-layout session; dropped in any other, as 43's builds drop them */
	if (header.type >= _distributed_message_mcc_first && header.type <= _distributed_message_mcc_last)
	{
		if (network_distributed_mcc_session())
			distributed_mcc_message(machine_index, &header, entries, size);
		else
			net_monitor_warning(_net_monitor_mcc, header.type, size);
		return;
	}
	HALO2(if (header.type == _distributed_message_h2_dual_wield && getenv("HALO_H2_DUAL_WIELD_LOG")) platform_log("h2 dual wield: a message of %d entries, %d bytes, from machine %ld", (int)header.count, (int)size, machine_index);)
	/* (OpenCE's shield look permission, 113, past this build's own kinds:
	the host's, reliably, of exactly the size, not at the main menu's scene;
	any other is dropped unread and unlogged. A host takes none) */
	if (header.type == NETWORK_RULES_SHIELD_LOOK_KIND)
	{
		int allowed;
#ifdef HALO_BIG_ENDIAN
		byte look[NETWORK_RULES_SHIELD_LOOK_SIZE];

		if (size == sizeof(look))
		{
			csmemcpy(look, message, sizeof(look));
			distributed_wire_swap(look, 1, sizeof(message_header));
			message = (word const *)look;
		}
#endif

		if (machine_index == NONE && game_connection() == _game_connection_network_client && !main_menu_is_active() &&
			network_rules_shield_look_read((byte const *)message, size, network_connection_last_read_was_unreliable(),
				&allowed))
		{
			opence_wire_shield_look_heard(allowed);
		}
		return;
	}
	/* (OpenCE's kill feed policy, 114, past this build's own kinds: read
	from the host alone, reliably and whole, else dropped unlogged) */
	if (header.type == NETWORK_RULES_KILL_FEED_KIND)
	{
		int allowed;
#ifdef HALO_BIG_ENDIAN
		byte feed[NETWORK_RULES_KILL_FEED_SIZE];

		if (size == sizeof(feed))
		{
			csmemcpy(feed, message, sizeof(feed));
			distributed_wire_swap(feed, 1, sizeof(message_header));
			message = (word const *)feed;
		}
#endif

		if (machine_index == NONE && game_connection() == _game_connection_network_client && !main_menu_is_active() &&
			network_rules_kill_feed_read((byte const *)message, size, network_connection_last_read_was_unreliable(),
				&allowed))
		{
			opence_wire_kill_feed_heard(allowed);
		}
		return;
	}
	/* (a kind this build does not know: dropped before anything reads it) */
	if (!distributed_kind_known(header.type))
	{
		net_monitor_warning(_net_monitor_unknown_kind, header.type, size);
		distributed_unknown_kind(machine_index, header.type);
		return;
	}
	/* (entries of a size of their own: their least here, and each read no
	further than the message's end) */
	entry_size = distributed_kind_entry_size(header.type, NULL);
	if (header.type == 0 || header.type >= NUMBER_OF_DISTRIBUTED_MESSAGES ||
		size < sizeof(header) + header.count * entry_size)
	{
		net_monitor_warning(_net_monitor_malformed, header.type, size);
#ifdef HALO_PORT_CHAT
		/* (OpenCE's chat: dropped, and said in the log once) */
		if (header.type >= _distributed_message_chat_up && header.type <= _distributed_message_chat_config)
			chat_bridge_message(machine_index, header.type, NULL, 0, FALSE);
#endif
		return;
	}
	/* (the kinds whose handlers read one entry: not without it) */
	switch (header.type)
	{
	case _distributed_message_structure_bsp:
	case _distributed_message_coop_presentation:
	case _distributed_message_coop_object_names:
	case _distributed_message_coop_skip_vote:
		if (header.count < 1)
			return;
		break;
	case _distributed_message_chat_up:
	case _distributed_message_chat_down:
	case _distributed_message_chat_config:
		if (header.count < 1)
		{
#ifdef HALO_PORT_CHAT
			chat_bridge_message(machine_index, header.type, NULL, 0, FALSE);
#endif
			return;
		}
		break;
	default:
		break;
	}
	distributed_statistics.received++;

	/* (the kinds a client sends only over its stream: in a datagram, which
	anyone can send as from it, they are not its) */
	if ((header.type == _distributed_message_client_ready ||
			header.type == _distributed_message_client_identity ||
			header.type == _distributed_message_hit_reports) &&
		!distributed_handling_stream_message)
	{
		net_monitor_warning(_net_monitor_wrong_sender, header.type, size);
		return;
	}
	/* (each kind from the host, or from a client) */
	switch (header.type)
	{
	case _distributed_message_player_prediction:
	case _distributed_message_client_ready:
	case _distributed_message_client_identity:
	case _distributed_message_hit_reports:
	case _distributed_message_vehicle_prediction:
	case _distributed_message_player_inputs:
	case _distributed_message_coop_skip_vote:
	case _distributed_message_chat_up:
		if (machine_index == NONE || game_connection() != _game_connection_network_server)
		{
			net_monitor_warning(_net_monitor_wrong_sender, header.type, size);
			return;
		}
		break;
	HALO2(case _distributed_message_h2_emblems: case _distributed_message_h3_appearance: case _distributed_message_h3_host_migration: case _distributed_message_h3_forge_edits: if (machine_index == NONE ? network_connection_last_read_was_unreliable() : !distributed_handling_stream_message) { net_monitor_warning(_net_monitor_wrong_sender, header.type, size); return; } break; case _distributed_message_h2_dual_wield: if (machine_index != NONE && !distributed_handling_stream_message) { net_monitor_warning(_net_monitor_wrong_sender, header.type, size); return; } break;) default:
		if (game_connection() != _game_connection_network_client)
		{
			net_monitor_warning(_net_monitor_wrong_sender, header.type, size);
			return;
		}
		break;
	}
	if (!distributed_message_time_bounded(machine_index, header.game_time,
		machine_index == NONE ? !network_connection_last_read_was_unreliable() : distributed_handling_stream_message))
	{
		net_monitor_warning(_net_monitor_out_of_window, header.type, size);
		return;
	}
	/* (a client: the host's latest tick, which its input messages tell it
	back) */
	if (machine_index == NONE &&
		(distributed_host_time == NONE || header.game_time > distributed_host_time))
	{
		distributed_host_time = header.game_time;
	}
	if (machine_index == NONE)
	{
		distributed_host_heard.heard = TRUE;
		distributed_host_heard.time = system_milliseconds();
	}
	if ((distributed_handling_batch || header.type != _distributed_message_damage_events) &&
		distributed_message_stale(machine_index, &header))
	{
		net_monitor_warning(_net_monitor_stale, header.type, size);
		return;
	}
	/* (the host: a client's clock, by its messages' ticks; and its players'
	predictions not taken while its game runs fast) */
	/* (a client of a layout with a checkpoint epoch, without the host's
	objects: their changes, their end, and what units carry over the
	stream; nothing else until then) */
	if (machine_index == NONE && distributed_wire_layout()->epoch_kind &&
		game_connection() == _game_connection_network_client && !network_objects_client_synchronized() &&
		!network_rules_client_takes_unsynchronized(header.type, !network_connection_last_read_was_unreliable(),
			distributed_handling_batch))
	{
		net_monitor_warning(_net_monitor_unsynchronized, header.type, size);
		return;
	}
	if (machine_index != NONE)
	{
		distributed_note_client_clock(machine_index, header.game_time);
		if ((header.type == _distributed_message_player_prediction ||
				header.type == _distributed_message_vehicle_prediction) &&
			distributed_machine_clock_fast(machine_index))
		{
			return;
		}
	}

	switch (header.type)
	{
	case _distributed_message_player_prediction:
		distributed_handle_predictions(machine_index, header.game_time, (byte const *)entries,
			(byte const *)message + size, header.count);
		break;
	case _distributed_message_unit_states:
		distributed_handle_unit_states((byte const *)entries, (byte const *)message + size, header.count);
		break;
	case _distributed_message_actor_states:
		network_actors_handle_states(entries, header.count);
		break;
	case _distributed_message_structure_bsp:
		distributed_handle_structure_bsp((struct distributed_structure_bsp const *)entries);
		break;
	case _distributed_message_coop_presentation:
		network_coop_handle_presentation(entries, header.game_time);
		break;
	case _distributed_message_coop_events:
		network_coop_handle_events(entries, header.count);
		break;
	case _distributed_message_coop_skip_vote:
		network_coop_handle_skip_vote(machine_index, entries);
		break;
	case _distributed_message_coop_device_groups:
		network_coop_handle_device_groups(entries, header.count);
		break;
	case _distributed_message_coop_object_names:
		network_coop_handle_object_names(entries);
		break;
	case _distributed_message_coop_object_transforms:
		network_coop_handle_object_transforms(entries, header.count);
		break;
	case _distributed_message_actor_damage:
		network_actors_handle_damage(entries, header.count);
		break;
	case _distributed_message_coop_object_looks:
		network_coop_handle_object_looks(entries, header.count);
		break;
	case _distributed_message_damage_animations:
		network_objects_handle_damage_animations(entries, header.count);
		break;
	case _distributed_message_coop_screen_effect:
		network_coop_handle_screen_effect(entries, header.count);
		break;
	case _distributed_message_coop_device_states:
		network_coop_handle_device_states(entries, header.count);
		break; HALO2(case _distributed_message_props_states: ragdolls_props_network_handle_states(entries, header.count); break; case _distributed_message_h2_medals: h2_medals_network_handle(entries, header.count, machine_index); break; case _distributed_message_h2_emblems: h2_emblem_net_handle(entries, header.count, machine_index); break; case _distributed_message_h2_dual_wield: h2_dual_wield_network_handle(entries, header.count, machine_index); break; case _distributed_message_h2_build_stamp: h2_net_stamp_handle(entries, header.count, machine_index); break; case _distributed_message_h3_appearance: h3_appearance_net_handle(entries, header.count, machine_index); break; case _distributed_message_h3_equipment: h3_equipment_net_handle(entries, header.count, machine_index); break; case _distributed_message_h3_host_migration: h3_host_migration_handle(entries, header.count, machine_index); break; case _distributed_message_h3_forge_edits: forge_network_handle(entries, header.count, machine_index); break;)
	/* OpenCE's chat (chat.c): a client's line over its machine's stream
	alone, the host's over the host's connection's stream alone (a datagram
	from either address could be anyone's); the first entry, the rest let go */
	case _distributed_message_chat_up:
	case _distributed_message_chat_down:
	case _distributed_message_chat_config:
#ifdef HALO_PORT_CHAT
		chat_bridge_message(machine_index, header.type, entries, entry_size,
			machine_index == NONE ? !network_connection_last_read_was_unreliable() : distributed_handling_stream_message);
#endif
		break;
	case _distributed_message_player_statistics:
	{
		/* the host's count of kills, deaths, ... */
		struct distributed_player_statistics const *players = (struct distributed_player_statistics const *)entries;

		for (index = 0; index < header.count; index++)
		{
			struct player_datum *player = distributed_player(players[index].player_index);

			if (player)
				player->statistics = players[index].statistics;
		}
		break;
	}
	case _distributed_message_pings:
	{
		/* the host's measure of each player's ping */
		struct distributed_player_ping ping;

		for (index = 0; index < header.count; index++)
		{
			csmemcpy(&ping, (byte const *)entries + index * sizeof(ping), sizeof(ping));
			if (ping.player_index < MAXIMUM_TRACKED_PLAYERS)
				distributed_player_pings[ping.player_index] = ping.milliseconds;
		}
		break;
	}
	case _distributed_message_inventories:
		network_objects_handle_inventories(entries, header.count);
		break;
	case _distributed_message_object_changes:
		network_objects_handle_changes(entries, header.count);
		break;
	case _distributed_message_object_states:
		network_objects_handle_states(entries, header.count);
		break;
	case _distributed_message_game_state:
		game_engine_read_network_state((byte const *)entries, size - sizeof(header));
		break;
	case _distributed_message_objects_synchronized:
		/* (a layout with a checkpoint epoch: over the host's stream alone,
		the header alone, no entries; projectiles, effects and the damage
		netcode let go again, the checkpoint's state but the receive times,
		then the identity again) */
		if (distributed_wire_layout()->epoch_kind)
		{
			if (machine_index != NONE || network_connection_last_read_was_unreliable() || distributed_handling_batch ||
				header.count != 0 || size != sizeof(header) || network_objects_client_synchronized())
			{
				break;
			}
			network_objects_checkpoint_reset(TRUE);
			network_damage_new_game();
			distributed_checkpoint_reset(TRUE);
			distributed_identity_sent = FALSE;
		}
		network_objects_handle_synchronized();
		break;
	case _distributed_message_client_identity:
		/* (a client's Discord user, as it tells it: kept only of what is
		allowed, whatever it sent) */
		if (header.count >= 1 && machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		{
			struct distributed_client_identity identity;

			csmemcpy(&identity, entries, sizeof(identity));
			identity.discord_id[sizeof(identity.discord_id) - 1] = 0;
			identity.discord_name[sizeof(identity.discord_name) - 1] = 0;
			p2p_discord_sanitize(distributed_client_identities[machine_index].discord_id,
				sizeof(distributed_client_identities[machine_index].discord_id), identity.discord_id, 0);
			p2p_discord_sanitize(distributed_client_identities[machine_index].discord_name,
				sizeof(distributed_client_identities[machine_index].discord_name), identity.discord_name, 1);
		}
		break;
	case _distributed_message_notice:
	{
		/* the host's text, in red on the console: printable, and ended */
		char text[MAXIMUM_NOTICE_LENGTH];
		long length = size - sizeof(header);
		long index;

		if (length > MAXIMUM_NOTICE_LENGTH - 1)
			length = MAXIMUM_NOTICE_LENGTH - 1;
		csmemcpy(text, entries, length);
		text[length] = 0;
		net_monitor_notice(text, (int)length);
		for (index = 0; index < length && text[index]; index++)
		{
			if (text[index] < 32 || text[index] > 126)
				text[index] = '?';
		}
		/* (Chimera scripts' "rcon message", which Halo PC's rcon answers
		printed on the console are: one may hide it, as a map's script
		hides the lines its server sends it) */
		if (!lua_scripting_rcon_message(text))
			break;
		console_warning("%s", text);
#ifdef HALO_PORT_CHAT
		/* (in the chat too, as an OpenCE host's own players see it) */
		chat_host_console_notice(text);
#endif
#ifdef HALO_CONSOLE_LOG_THROTTLE
		/* (where the log is slow to write: on the Switch, the first,
		debug.txt is on the card, and each line written
		waits for it on the game thread: a server's map vote, a screen of
		notices a second padded with blank ones, took frames to 2.5 s. Its
		blank lines are not written, and at most three a second, the rest
		counted on the next one that is) */
		{
			static unsigned long second_start;
			static long logged_this_second, left_out;
			unsigned long now = system_milliseconds();

			for (index = 0; text[index] == ' '; index++)
			{
			}
			if (!text[index])
				break;
			if (now - second_start >= 1000)
			{
				second_start = now;
				logged_this_second = 0;
			}
			if (logged_this_second >= 3)
			{
				left_out++;
				break;
			}
			logged_this_second++;
			if (left_out)
			{
				error(_error_log, "the host: (%ld more lines not written here)", left_out);
				left_out = 0;
			}
		}
#endif
		error(_error_log, "the host: %s", text);
		break;
	}
	case _distributed_message_client_ready:
	{
		boolean loaded;

		/* (over its budget: dropped, before anything is sent for it. A
		client that still needs the objects asks again by itself) */
		if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES &&
			!network_rules_ready_budget_take(&distributed_ready_budgets[machine_index], (uint32_t)system_milliseconds()))
		{
			break;
		}
		loaded = distributed_machine_loaded(machine_index);

		/* (a layout with a checkpoint epoch: the boundary first, before the
		host's objects; a revert's goes to it from now on) */
		if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES)
			distributed_machine_ready[machine_index] = TRUE;
		distributed_send_boundary(machine_index);
		/* (its count 1: the client asks again, having failed to make one of
		the host's objects) */
		network_objects_client_asked(machine_index, header.count != 0);
		/* (and the host's policy on aiming assist, its shield effects, its
		shield look permission and its kill feed policy) */
		distributed_tell_aim_assist(machine_index);
		distributed_tell_shield_effects(machine_index);
		distributed_tell_kill_feed(machine_index);
		distributed_tell_shield_look(machine_index); HALO2(h2_net_stamp_send(machine_index);) /* port (Halo 2 and Halo 3 modes: this host's build stamp, halo2/h2_net_stamp.c) */
		/* (a machine new at its index, which may have joined the game in
		progress: every player's statistics and the game type's state, after
		the objects it names) */
		if (loaded)
		{
			distributed_send_all_statistics(machine_index);
			distributed_send_game_state(machine_index);
		} HALO2(h2_medals_network_send_all(machine_index); h2_emblem_net_send_all(machine_index); h3_appearance_net_send_all(machine_index); h3_equipment_net_send_all(machine_index); forge_network_send_all(machine_index);) HALO2({ void h3_static_state_send_all(long machine_index); /* port (a Halo 3 level: its broken scenery and machines, network_damage.c) */ h3_static_state_send_all(machine_index); })
		break;
	}
	case _distributed_message_damage_events:
		network_damage_handle_events(entries, header.count);
		break;
	case _distributed_message_hit_reports:
		network_damage_handle_reports(machine_index, entries, header.count);
		break;
	case _distributed_message_vehicle_prediction:
		network_objects_handle_vehicle_prediction(machine_index, entries, header.count);
		break;
	case _distributed_message_player_inputs:
		distributed_handle_inputs(machine_index, (struct distributed_player_input const *)entries, header.count);
		break;
	case _distributed_message_relayed_actions:
		distributed_handle_actions((byte const *)entries, (byte const *)message + size, header.count);
		break;
	case _distributed_message_aim_assist_policy:
	{
		/* the host's policy on aiming assist: reliably, of exactly the size,
		not from a datagram, and not at the main menu's scene; anything else
		is dropped and leaves the policy as it was. A host takes none. */
		int block;
#ifdef HALO_BIG_ENDIAN
		/* (network_rules.c reads every byte as the wire has it, the message
		header too, which the transport gave in this machine's order) */
		byte policy[NETWORK_RULES_AIM_ASSIST_SIZE];

		if (size == sizeof(policy))
		{
			csmemcpy(policy, message, sizeof(policy));
			distributed_wire_swap(policy, 1, sizeof(message_header));
			message = (word const *)policy;
		}
#endif

		if (machine_index == NONE && game_connection() == _game_connection_network_client && !main_menu_is_active() &&
			network_rules_aim_assist_read((byte const *)message, size, network_connection_last_read_was_unreliable(),
				&block))
		{
			distributed_aim_assist_blocked_by_host = block != 0;
		}
		break;
	}
	case _distributed_message_shield_effects:
	{
		/* the host's shield effects: as the aim assist policy, reliably, of
		exactly the size, not from a datagram, up to the largest value of the
		host's version's layout (built in, or a signed legacy table's);
		anything else is dropped. A host takes none. */
		struct network_rules_layout layout;
		int effects;
#ifdef HALO_BIG_ENDIAN
		byte choice[NETWORK_RULES_SHIELD_EFFECTS_SIZE];

		if (size == sizeof(choice))
		{
			csmemcpy(choice, message, sizeof(choice));
			distributed_wire_swap(choice, 1, sizeof(message_header));
			message = (word const *)choice;
		}
#endif

		network_rules_layout(network_game_client_host_network_version(), &layout);
		if (machine_index == NONE && game_connection() == _game_connection_network_client &&
			network_rules_shield_effects_read((byte const *)message, size, network_connection_last_read_was_unreliable(),
				layout.shield_effects_maximum, &effects))
		{
			if (effects != distributed_shield_effects || !distributed_shield_effects_heard)
				error(_error_log, "the host's shield effects are %d (drawn as stock, as this build has no other)", effects);
			distributed_shield_effects = (short)effects;
			distributed_shield_effects_heard = TRUE;
		}
		break;
	}
	case _distributed_message_pickups:
	{
		/* what the host says this machine's players picked up */
		struct distributed_pickup const *pickups = (struct distributed_pickup const *)entries;

		for (index = 0; index < header.count; index++)
		{
			long player_index = distributed_player_from_byte(pickups[index].player_index);

			if (distributed_player_is_local(player_index))
			{
				network_player_show_pickup(player_index, pickups[index].kind, pickups[index].definition_index,
					pickups[index].count);
			}
		}
		break;
	}
	}
}

/* (a client) its netcode's own state at the host's newer checkpoint epoch:
what it sent and received when, its batches, its predictions and its own
positions, deaths, seats, what it saw and the host's speeds, and the input
queues; at the snapshot's end the same, the receive times kept */
static void distributed_checkpoint_reset(
	boolean keep_receive_times)
{
	short sender;
	short type;
	short player_index;

	distributed_last_sent_time = NONE;
	for (sender = 0; sender < MAXIMUM_SENDERS; sender++)
	{
		distributed_batches[sender].size = 0;
		distributed_batches[sender].messages = 0;
		if (keep_receive_times)
			continue;
		for (type = 0; type < NUMBER_OF_DISTRIBUTED_MESSAGES; type++)
			distributed_received_times[sender][type] = NONE;
		distributed_sender_times[sender] = NONE;
	}
	csmemset(distributed_deaths, 0, sizeof(distributed_deaths));
	csmemset(distributed_seat_disagreements, 0, sizeof(distributed_seat_disagreements));
	csmemset(distributed_predictions, 0, sizeof(distributed_predictions));
	csmemset(distributed_accepted, 0, sizeof(distributed_accepted));
	csmemset(distributed_host_speeds, 0, sizeof(distributed_host_speeds));
	csmemset(distributed_seen, 0, sizeof(distributed_seen));
	csmemset(distributed_viewers, 0, sizeof(distributed_viewers));
	for (player_index = 0; player_index < MAXIMUM_TRACKED_PLAYERS; player_index++)
	{
		distributed_deaths[player_index].dead_since = NONE;
		distributed_predictions[player_index].taken_host_time = NONE;
		distributed_host_speeds[player_index].unit_index = NONE;
	}
	for (sender = 0; sender < MAXIMUM_LOCAL_PLAYERS; sender++)
	{
		for (type = 0; type < OWN_POSITION_TICKS; type++)
		{
			distributed_own_positions[sender][type].time = NONE;
			distributed_own_positions[sender][type].unit_index = NONE;
		}
	}
	update_queues_distributed_reset();
}

/* (a client of a layout with a checkpoint epoch) whether what it would send
is held back: until it has the host's objects again, all but its ready */
static boolean distributed_held_back(
	byte type)
{
	return network_rules_client_held_back(distributed_wire_layout()->epoch_kind != 0,
		game_connection() == _game_connection_network_client, network_objects_client_synchronized(), type);
}

/* (a host whose layout has a checkpoint epoch) its boundary to a client
machine, over its stream: the header alone, of the layout's kind, before
anything of the epoch it says */
static void distributed_send_boundary(
	long machine_index)
{
	struct network_rules_layout const *layout = distributed_wire_layout();
	struct distributed_message_header message;

	if (!layout->epoch_kind || game_connection() != _game_connection_network_server)
		return;
	distributed_send_to_machine_reliably(machine_index, &message, (byte)layout->epoch_kind, 0, (word)sizeof(message));
	error(_error_log, "network: checkpoint boundary (message %d, epoch %lu) to machine %ld", layout->epoch_kind,
		(unsigned long)distributed_epoch, machine_index);
}

void network_distributed_checkpoint_boundary(
	void)
{
	long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short machine_count;
	short index;

	if (!distributed_wire_layout()->epoch_kind || game_connection() != _game_connection_network_server)
		return;
	/* (what is queued goes first, of the epoch it was made in) */
	distributed_batches_flush();
	distributed_epoch = network_rules_epoch_next(distributed_epoch);
	error(_error_log, "network: the checkpoint epoch is now %lu (a co-op revert)", (unsigned long)distributed_epoch);
	/* (every client machine in the game that has said its ready: one that
	has not takes it at its ready) */
	machine_count = distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
	for (index = 0; index < machine_count; index++)
	{
		long machine_index = machine_indices[index];

		if (machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES &&
			network_rules_revert_boundary_to(TRUE, distributed_machine_is_local(machine_index),
				distributed_machine_ready[machine_index]))
		{
			distributed_send_boundary(machine_index);
		}
	}
}

/* (a client) the host's checkpoint boundary: over its stream alone, not in a
batch, the header alone, a newer epoch than the one it has. The client
takes the epoch (and from then the host's messages of it alone, its own
stamped with it) and tells the host its identity again, which the host
dropped as of no epoch */
static void distributed_handle_boundary(
	long machine_index,
	word const *message,
	word size,
	uint32_t epoch)
{
	uint32_t previous = distributed_epoch;

	if (machine_index != NONE || game_connection() != _game_connection_network_client ||
		!network_rules_boundary_taken(size, ((byte const *)message)[3], !network_connection_last_read_was_unreliable(),
			distributed_handling_batch, epoch, distributed_epoch))
	{
		return;
	}
	distributed_epoch = epoch;
	error(_error_log, "network: the host's checkpoint epoch %lu (was %lu)", (unsigned long)epoch,
		(unsigned long)previous);
	/* (not synchronized: everything replicated is let go and taken again
	from the host's snapshot, which the client's next ready asks for; until
	its end only that ready is sent. Its identity goes again after it; this
	build never sends OpenCE's build report, 92) */
	distributed_checkpoint_reset(FALSE);
	network_objects_checkpoint_reset(FALSE);
	network_damage_new_game();
	network_actors_new_game();
#if !defined(HALO_XBOX_CONSOLE) || defined(HALO_CONSOLE_NETWORK_COOP)
	/* (an original Xbox build without network co-op has co-op's stubs
	alone, warthog-xbox's port/xbox/game/xbox_coop.c, and nothing of co-op
	to let go) */
	network_coop_checkpoint_reset();
#endif
	distributed_identity_sent = FALSE;
}

void network_distributed_handle_message(
	long machine_index,
	word const *message,
	word size)
{
	/* (a message of the game's wire made this build's: one with the header's
	further bytes without them, its epoch checked) */
#ifndef HALO_CONSOLE_TRANSIENT_TABLES
	static
#endif
	word narrow[(sizeof(message_header) + MAXIMUM_MESSAGE_SIZE + NETWORK_RULES_HEADER_EXTRA_LIMIT + 1) /
		sizeof(word)];
	struct network_rules_layout const *layout;
	boolean has_epoch;
	uint32_t epoch;
	int narrow_size;
	byte type;

	if (size < sizeof(struct distributed_message_header) || !game_in_progress())
	{
		if (machine_index == NONE)
			net_monitor_warning(_net_monitor_not_in_game, size >= 3 ? ((byte const *)message)[2] : 0, size);
		return;
	}
	layout = distributed_wire_layout();
	if (!layout->header_extra)
	{
		distributed_handle_message(machine_index, message, size);
		return;
	}
	if (size > sizeof(narrow))
		return;
	has_epoch = layout->epoch_kind != 0;
	type = ((byte const *)message)[2];
	/* (in a batch, a message of another epoch is left out: a host keeps a
	client's ready of any) */
	narrow_size = network_rules_header_strip((uint8_t const *)message, size, (uint8_t *)narrow, layout->header_extra,
		has_epoch, distributed_epoch, 0, &epoch);
	if (!narrow_size)
	{
		if (machine_index == NONE)
			net_monitor_warning(_net_monitor_epoch, type, size);
		return;
	}
	if (machine_index == NONE)
		net_monitor_layout_bytes(size - narrow_size);
	if (has_epoch && type != _distributed_message_batch)
	{
		if (type == layout->epoch_kind)
		{
			distributed_handle_boundary(machine_index, narrow, (word)narrow_size, epoch);
			return;
		}
		/* (a client takes the host's messages of its epoch alone, none before
		the first boundary; a host its clients' of its own, and a client's
		ready of any: the header alone, its count 0 or 1) */
		if (machine_index == NONE ? epoch != distributed_epoch || !distributed_epoch :
			!network_rules_host_takes(epoch, distributed_epoch, type, narrow_size, ((byte const *)narrow)[3],
				distributed_handling_stream_message, FALSE))
		{
			if (machine_index == NONE)
				net_monitor_warning(_net_monitor_epoch, type, narrow_size);
			return;
		}
	}
	distributed_handle_message(machine_index, narrow, (word)narrow_size);
}

unsigned int network_distributed_epoch(
	void)
{
	return (unsigned int)distributed_epoch;
}

real network_distributed_rider_ejection_up(
	void)
{
	short connection = game_connection();

	if (connection != _game_connection_network_server && connection != _game_connection_network_client)
		return 0.0f;
	return network_rules_rider_ejection_up(distributed_wire_layout());
}

/* (the host: network_server_message_handler.c) a client machine's message
of the distributed kind that came over its stream, which no other machine
can send as it: as network_distributed_handle_message */
void network_distributed_handle_stream_message(
	long machine_index,
	word const *message,
	word size)
{
	HALO2(if (size > 2 && ((byte const *)message)[2] == _distributed_message_h2_dual_wield && getenv("HALO_H2_DUAL_WIELD_LOG")) platform_log("h2 dual wield: machine %ld's stream message, %d bytes", machine_index, (int)size);) distributed_handling_stream_message = TRUE;
	network_distributed_handle_message(machine_index, message, size);
	distributed_handling_stream_message = FALSE;
}

#ifdef HALO_BIG_ENDIAN
/* ---------- the wire's byte order (network_distributed.h) */

void distributed_wire_swap(
	void *data,
	long count,
	long size)
{
	byte *cursor = (byte *)data;
	long index;

	if (size != 2 && size != 4)
		return;
	for (index = 0; index < count; index++, cursor += size)
	{
		byte swapped;

		swapped = cursor[0];
		cursor[0] = cursor[size - 1];
		cursor[size - 1] = swapped;
		if (size == 4)
		{
			swapped = cursor[1];
			cursor[1] = cursor[2];
			cursor[2] = swapped;
		}
	}
}

/* the entries of this module's kinds (as network_distributed.h's
network_*_wire_entries) */
static boolean distributed_wire_entries(
	byte type,
	byte *entries,
	short count,
	long size)
{
	short index;

	switch (type)
	{
	case _distributed_message_player_statistics:
	{
		struct distributed_player_statistics *players = (struct distributed_player_statistics *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*players) <= size; index++)
		{
			WIRE_SWAP_FIELD(&players[index], struct distributed_player_statistics, player_index, sizeof(short));
			WIRE_SWAP_FIELDS(&players[index], struct distributed_player_statistics, statistics.sort_key,
				statistics.suicides, sizeof(short));
			WIRE_SWAP_FIELDS(&players[index], struct distributed_player_statistics, statistics.shots_fired,
				statistics.seconds_online, sizeof(long));
			WIRE_SWAP_FIELDS(&players[index], struct distributed_player_statistics,
				statistics.killed_teammate_since_last_death, statistics.custom_data_size, sizeof(short));
			/* (every game type's statistics are shorts) */
			WIRE_SWAP_FIELD(&players[index], struct distributed_player_statistics, statistics.multiplayer_statistics,
				sizeof(short));
		}
		return TRUE;
	}
	case _distributed_message_pings:
	{
		struct distributed_player_ping *pings = (struct distributed_player_ping *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*pings) <= size; index++)
			WIRE_SWAP_FIELD(&pings[index], struct distributed_player_ping, milliseconds, sizeof(word));
		return TRUE;
	}
	case _distributed_message_structure_bsp:
	{
		struct distributed_structure_bsp *structure_bsps = (struct distributed_structure_bsp *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*structure_bsps) <= size; index++)
		{
			WIRE_SWAP_FIELD(&structure_bsps[index], struct distributed_structure_bsp, structure_bsp_index,
				sizeof(short));
		}
		return TRUE;
	}
	case _distributed_message_pickups:
	{
		struct distributed_pickup *pickups = (struct distributed_pickup *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*pickups) <= size; index++)
		{
			WIRE_SWAP_FIELD(&pickups[index], struct distributed_pickup, count, sizeof(short));
			WIRE_SWAP_FIELD(&pickups[index], struct distributed_pickup, definition_index, sizeof(long));
		}
		return TRUE;
	}
	case _distributed_message_player_inputs:
	{
		struct distributed_player_input *inputs = (struct distributed_player_input *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*inputs) <= size; index++)
		{
			WIRE_SWAP_FIELDS(&inputs[index], struct distributed_player_input, tick, host_time, sizeof(long));
			/* (the action: its buttons, facing, sticks and trigger, then its
			choices) */
			WIRE_SWAP_FIELDS(&inputs[index], struct distributed_player_input, action.control_flags,
				action.primary_trigger, sizeof(long));
			WIRE_SWAP_FIELDS(&inputs[index], struct distributed_player_input, action.desired_weapon_index,
				action.pad, sizeof(short));
			WIRE_SWAP_FIELD(&inputs[index], struct distributed_player_input, control_flags, sizeof(short));
		}
		return TRUE;
	}
	case _distributed_message_game_state:
		game_engine_network_state_byte_swap(entries, size);
		return TRUE;
	/* (packed a number at a time, as the wire has them: distributed_put;
	the relayed actions' update too, distributed_packer_begin) */
	case _distributed_message_player_prediction:
	case _distributed_message_unit_states:
	case _distributed_message_relayed_actions:
	/* (bytes and text) */
	case _distributed_message_client_identity:
	case _distributed_message_notice:
	case _distributed_message_chat_up:
	case _distributed_message_chat_down:
	case _distributed_message_chat_config:
	/* (none) */
	case _distributed_message_client_ready:
	case _distributed_message_objects_synchronized:
	/* (network_rules.c's, written and read as the wire has it) */
	case _distributed_message_aim_assist_policy:
	case _distributed_message_shield_effects:
		return TRUE;
	}
	return FALSE;
}

byte *distributed_wire_put(
	byte *cursor,
	void const *data,
	short size,
	short part)
{
	csmemcpy(cursor, data, size);
	distributed_wire_swap(cursor, size / part, part);
	return cursor + size;
}

boolean distributed_wire_take(
	byte const **cursor,
	byte const *end,
	void *data,
	short size,
	short part)
{
	if (end - *cursor < size)
		return FALSE;
	csmemcpy(data, *cursor, size);
	distributed_wire_swap(data, size / part, part);
	*cursor += size;
	return TRUE;
}

/* (a message of either way: the header's description) */
void *distributed_wire_copy(
	void const *message,
	word size,
	boolean received)
{
	static union
	{
		struct distributed_message_header header;
		byte bytes[sizeof(message_header) + MAXIMUM_MESSAGE_SIZE];
	} buffers[2];
	byte *copy = buffers[received ? 1 : 0].bytes;
	struct distributed_message_header *header = (struct distributed_message_header *)copy;
	byte *entries = copy + sizeof(*header);
	long entries_size = (long)size - (long)sizeof(*header);

	if (size < sizeof(*header) || size > sizeof(buffers[0].bytes))
		return (void *)message;
	csmemcpy(copy, message, size);
	WIRE_SWAP_FIELD(header, struct distributed_message_header, game_time, sizeof(long));
	/* (a kind no module knows, which the handler drops: its header alone) */
	if (!distributed_wire_entries(header->type, entries, header->count, entries_size) &&
		!network_objects_wire_entries(header->type, entries, header->count, entries_size) &&
		!network_damage_wire_entries(header->type, entries, header->count, entries_size) &&
		!network_actors_wire_entries(header->type, entries, header->count, entries_size))
	{
		network_coop_wire_entries(header->type, entries, header->count, entries_size);
	}
	return copy;
}
#endif

#ifdef HALO_NETWORK_WIRE_SAMPLES
/* ---------- the wire's samples (network_distributed.h)

Every kind of message the byte order turns, filled field by field with
numbers of the fields' own sizes; the units' states and the relayed actions
as the netcode packs them; and the game settings record's header, first
machine, first player and tail. A little-endian build made with
HALO_NETWORK_WIRE_CAPTURE writes their bytes (wire_samples.h, from the
32-bit Linux build: HALO_WIRE_CAPTURE=1 in its environment, read before main,
writes it to the standard output); a big-endian one compares its own, turned to the wire's order, with
them, and turns them back to compare with its own (network_wire_self_test). */

#include "networking/network_game_manager.h"

#include <stdio.h>
#include <stdlib.h>

void network_game_byte_swap(struct network_game *game, boolean to_host);

/* (the settings record's sample: its header, first machine, first player
and tail) */
#define WIRE_SAMPLE_RECORD 0xFF
#define WIRE_SAMPLE_GAME_TIME 0x0A0B0C0D

static byte const wire_sample_kinds[] =
{
	_distributed_message_player_statistics,
	_distributed_message_pings,
	_distributed_message_structure_bsp,
	_distributed_message_pickups,
	_distributed_message_player_inputs,
	_distributed_message_player_prediction,
	_distributed_message_unit_states,
	_distributed_message_relayed_actions,
	_distributed_message_object_changes,
	_distributed_message_object_states,
	_distributed_message_vehicle_prediction,
	_distributed_message_inventories,
	_distributed_message_damage_animations,
	_distributed_message_damage_events,
	_distributed_message_hit_reports,
	_distributed_message_actor_states,
	_distributed_message_actor_damage,
	_distributed_message_coop_presentation,
	_distributed_message_coop_events,
	_distributed_message_coop_device_groups,
	_distributed_message_coop_object_names,
	_distributed_message_coop_object_transforms,
	_distributed_message_coop_object_looks,
	_distributed_message_coop_device_states,
	_distributed_message_coop_screen_effect,
	_distributed_message_coop_skip_vote,
	WIRE_SAMPLE_RECORD,
};

static unsigned long wire_sample_next;

void wire_sample_set(
	void *field,
	long size)
{
	/* (each number's bytes all different, lowest first: 0x01, 0x02, ...
	then the next number's, so a byte out of place shows) */
	unsigned long value = 0;
	long index;

	for (index = size - 1; index >= 0; index--)
		value = (value << 8) | ((wire_sample_next * 4 + (unsigned long)index) % 251 + 1);
	wire_sample_next++;
	switch (size)
	{
	case 1: { byte number = (byte)value; csmemcpy(field, &number, 1); break; }
	case 2: { word number = (word)value; csmemcpy(field, &number, 2); break; }
	case 4: { unsigned long number = value; csmemcpy(field, &number, 4); break; }
	}
}

void wire_sample_array(
	void *array,
	long count,
	long size)
{
	long index;

	for (index = 0; index < count; index++)
		wire_sample_set((byte *)array + index * size, size);
}

static void wire_sample_unit_state(
	struct distributed_unit_state *state)
{
	csmemset(state, 0, sizeof(*state));
	WIRE_SAMPLE(state->player_index);
	state->flags = (byte)(FLAG(_distributed_unit_alive_bit) | FLAG(_distributed_unit_placed_bit) |
		FLAG(_distributed_unit_predicted_bit));
	WIRE_SAMPLE(state->unit_flags);
	WIRE_SAMPLE(state->unit_index);
	WIRE_SAMPLE(state->vehicle_index);
	WIRE_SAMPLE(state->seat_index);
	WIRE_SAMPLE(state->active_camouflage);
	WIRE_SAMPLES(state->position.n);
	WIRE_SAMPLE_VECTOR(state->velocity);
	WIRE_SAMPLE_VECTOR(state->forward);
	WIRE_SAMPLE_VECTOR(state->up);
	WIRE_SAMPLE(state->predicted_time);
	WIRE_SAMPLE(state->body_vitality);
	WIRE_SAMPLE(state->shield_vitality);
	WIRE_SAMPLE(state->current_body_damage);
	WIRE_SAMPLE(state->recent_body_damage);
	WIRE_SAMPLE(state->current_shield_damage);
	WIRE_SAMPLE(state->recent_shield_damage);
	WIRE_SAMPLES(state->powerup_durations);
}

static void wire_sample_relayed_action(
	struct distributed_relayed_action *relayed)
{
	csmemset(relayed, 0, sizeof(*relayed));
	WIRE_SAMPLE(relayed->player_index);
	WIRE_SAMPLE(relayed->desired_weapon_index);
	WIRE_SAMPLE(relayed->desired_grenade_index);
	WIRE_SAMPLE(relayed->desired_zoom_level);
	WIRE_SAMPLES(relayed->control_flags);
	WIRE_SAMPLE(relayed->yaw);
	WIRE_SAMPLE(relayed->pitch);
	WIRE_SAMPLE(relayed->throttle_i);
	WIRE_SAMPLE(relayed->throttle_j);
	WIRE_SAMPLE(relayed->primary_trigger);
}

/* this module's sample entries (as network_distributed.h's) */
static word distributed_wire_sample(
	byte type,
	byte *entries)
{
	short index;

	switch (type)
	{
	case _distributed_message_player_statistics:
	{
		struct distributed_player_statistics *players = (struct distributed_player_statistics *)entries;

		for (index = 0; index < 2; index++)
		{
			struct game_statistics *statistics = &players[index].statistics;

			WIRE_SAMPLE(players[index].player_index);
			WIRE_SAMPLE(statistics->sort_key);
			WIRE_SAMPLE(statistics->games_played);
			WIRE_SAMPLE(statistics->games_won);
			WIRE_SAMPLE(statistics->kills_in_a_row);
			WIRE_SAMPLE(statistics->multiple_kills);
			WIRE_SAMPLE(statistics->last_kill_time);
			WIRE_SAMPLES(statistics->kills);
			WIRE_SAMPLES(statistics->assists);
			WIRE_SAMPLE(statistics->friendly_fire_kills);
			WIRE_SAMPLE(statistics->deaths);
			WIRE_SAMPLE(statistics->suicides);
			WIRE_SAMPLE(statistics->shots_fired);
			WIRE_SAMPLE(statistics->shots_hit);
			WIRE_SAMPLE(statistics->seconds_online);
			WIRE_SAMPLE(statistics->killed_teammate_since_last_death);
			WIRE_SAMPLE(statistics->custom_data_size);
			WIRE_SAMPLE(statistics->multiplayer_statistics.oddball_statistics.time_with_the_ball);
			WIRE_SAMPLE(statistics->multiplayer_statistics.oddball_statistics.ball_carrier_kills);
			WIRE_SAMPLE(statistics->multiplayer_statistics.oddball_statistics.kills_as_ball_carrier);
		}
		return (word)(2 * sizeof(*players));
	}
	case _distributed_message_pings:
	{
		struct distributed_player_ping *pings = (struct distributed_player_ping *)entries;

		for (index = 0; index < 2; index++)
		{
			WIRE_SAMPLE(pings[index].player_index);
			WIRE_SAMPLE(pings[index].milliseconds);
		}
		return (word)(2 * sizeof(*pings));
	}
	case _distributed_message_structure_bsp:
	{
		struct distributed_structure_bsp *structure_bsp = (struct distributed_structure_bsp *)entries;

		WIRE_SAMPLE(structure_bsp->structure_bsp_index);
		return (word)sizeof(*structure_bsp);
	}
	case _distributed_message_pickups:
	{
		struct distributed_pickup *pickups = (struct distributed_pickup *)entries;

		for (index = 0; index < 2; index++)
		{
			WIRE_SAMPLE(pickups[index].player_index);
			WIRE_SAMPLE(pickups[index].kind);
			WIRE_SAMPLE(pickups[index].count);
			WIRE_SAMPLE(pickups[index].definition_index);
		}
		return (word)(2 * sizeof(*pickups));
	}
	case _distributed_message_player_inputs:
	{
		struct distributed_player_input *inputs = (struct distributed_player_input *)entries;

		for (index = 0; index < 2; index++)
		{
			struct distributed_player_input *input = &inputs[index];

			WIRE_SAMPLE(input->player_index);
			WIRE_SAMPLE(input->structure_bsp_index);
			WIRE_SAMPLE(input->coop_no_friendly_fire);
			WIRE_SAMPLE(input->tick);
			WIRE_SAMPLE(input->host_time);
			WIRE_SAMPLE(input->action.control_flags);
			WIRE_SAMPLES(input->action.desired_facing.n);
			WIRE_SAMPLES(input->action.throttle.n);
			WIRE_SAMPLE(input->action.primary_trigger);
			WIRE_SAMPLE(input->action.desired_weapon_index);
			WIRE_SAMPLE(input->action.desired_grenade_index);
			WIRE_SAMPLE(input->action.desired_zoom_level);
			WIRE_SAMPLES(input->control_flags);
		}
		return (word)(2 * sizeof(*inputs));
	}
	case _distributed_message_player_prediction:
	case _distributed_message_unit_states:
	{
		/* (packed) */
		struct distributed_unit_state state;
		word size = 0;

		for (index = 0; index < 2; index++)
		{
			wire_sample_unit_state(&state);
			size += distributed_unit_state_write(&state, TRUE, entries + size);
		}
		return size;
	}
	case _distributed_message_relayed_actions:
	{
		/* (packed, after the update, as distributed_packer_begin puts it) */
		struct distributed_relayed_action relayed;
		long update;
		word size = sizeof(update);

		WIRE_SAMPLE(update);
		csmemcpy(entries, &update, sizeof(update));
		WIRE_PREFIX_OUT(entries, sizeof(update));
		for (index = 0; index < 2; index++)
		{
			wire_sample_relayed_action(&relayed);
			size += distributed_relayed_action_write(&relayed, entries + size);
		}
		return size;
	}
	}
	return 0;
}

/* a sample of the kind: its message (the message header 0) and its size, 0
for none */
static word wire_sample_message(
	byte type,
	byte *message)
{
	struct distributed_message_header *header = (struct distributed_message_header *)message;
	byte *entries = message + sizeof(*header);
	word size;

	csmemset(message, 0, sizeof(*header) + MAXIMUM_MESSAGE_SIZE / 2);
	wire_sample_next = type;
	size = distributed_wire_sample(type, entries);
	if (!size)
		size = network_objects_wire_sample(type, entries);
	if (!size)
		size = network_damage_wire_sample(type, entries);
	if (!size)
		size = network_actors_wire_sample(type, entries);
	if (!size)
		size = network_coop_wire_sample(type, entries);
	if (!size)
		return 0;
	header->type = type;
	header->count = (byte)((type == _distributed_message_structure_bsp || type == _distributed_message_coop_presentation ||
		type == _distributed_message_coop_object_names || type == _distributed_message_coop_screen_effect ||
		type == _distributed_message_coop_skip_vote) ? 1 : 2);
	header->game_time = WIRE_SAMPLE_GAME_TIME;
	return (word)(sizeof(*header) + size);
}

/* the settings record's sample (oddball's rules, so the variant's union is
turned by its game type) */
static struct network_game wire_sample_game;

static void wire_sample_record(
	struct network_game *game)
{
	csmemset(game, 0, sizeof(*game));
	wire_sample_next = WIRE_SAMPLE_RECORD;
	WIRE_SAMPLES(game->name);
	WIRE_SAMPLE(game->map.version);
	WIRE_SAMPLE(game->map.name[0]);
	WIRE_SAMPLES(game->variant.human_readable_game_description);
	game->variant.game_engine_index = game_engine_oddball;
	WIRE_SAMPLE(game->variant.universal_variant.teams);
	WIRE_SAMPLE(game->variant.universal_variant.flags);
	WIRE_SAMPLE(game->variant.universal_variant.goal_radar);
	WIRE_SAMPLE(game->variant.universal_variant.odd_man_out);
	WIRE_SAMPLE(game->variant.universal_variant.respawn_time_growth);
	WIRE_SAMPLE(game->variant.universal_variant.respawn_time);
	WIRE_SAMPLE(game->variant.universal_variant.suicide_penalty);
	WIRE_SAMPLE(game->variant.universal_variant.lives);
	WIRE_SAMPLE(game->variant.universal_variant.health);
	WIRE_SAMPLE(game->variant.universal_variant.score_to_win);
	WIRE_SAMPLE(game->variant.universal_variant.weapon_set);
	WIRE_SAMPLE(game->variant.universal_variant.vehicle_set);
	WIRE_SAMPLE(game->variant.game_engine_variant.oddball.random_start);
	WIRE_SAMPLE(game->variant.game_engine_variant.oddball.ball_spawn_delay);
	WIRE_SAMPLE(game->variant.game_engine_variant.oddball.speed_with_ball);
	WIRE_SAMPLE(game->variant.game_engine_variant.oddball.trait_with_ball);
	WIRE_SAMPLE(game->variant.game_engine_variant.oddball.trait_without_ball);
	WIRE_SAMPLE(game->variant.game_engine_variant.oddball.oddball_ball_type);
	WIRE_SAMPLE(game->variant.game_engine_variant.oddball.ball_spawn_count);
	WIRE_SAMPLE(game->variant.flags);
	WIRE_SAMPLE(game->cooperative_flags);
	WIRE_SAMPLE(game->minimum_players);
	WIRE_SAMPLE(game->maximum_players);
	WIRE_SAMPLE(game->maximum_teams);
	WIRE_SAMPLE(game->difficulty);
	WIRE_SAMPLE(game->machine_count);
	WIRE_SAMPLES(game->machines[0].name);
	WIRE_SAMPLE(game->machines[0].machine_index);
	WIRE_SAMPLE(game->player_count);
	WIRE_SAMPLES(game->players[0].name);
	WIRE_SAMPLE(game->players[0].primary_color_index);
	WIRE_SAMPLE(game->players[0].icon_index);
	WIRE_SAMPLE(game->players[0].machine_index);
	WIRE_SAMPLE(game->players[0].controller_index);
	WIRE_SAMPLE(game->players[0].team_index);
	WIRE_SAMPLE(game->players[0].player_list_index);
	WIRE_SAMPLE(game->__unknown426);
	WIRE_SAMPLE(game->random_seed);
	WIRE_SAMPLE(game->number_of_games_played);
	WIRE_SAMPLE(game->variant_options.time_limit);
	WIRE_SAMPLE(game->variant_options.friendly_fire);
	WIRE_SAMPLE(game->variant_options.friendly_fire_penalty);
	WIRE_SAMPLE(game->variant_options.vehicle_respawn_time);
	WIRE_SAMPLE(game->variant_options.auto_team_balance);
	WIRE_SAMPLE(game->variant_options.radar_players);
	WIRE_SAMPLES(game->variant_options.vehicle_set);
	WIRE_SAMPLE(game->variant_options.loadout);
	WIRE_SAMPLE(game->local_data.game_objects_loaded);
}

/* the parts of a record the sample has, into bytes (the header and the
first machine, the first player, the tail: the same on every layout) or
back; their size */
static long wire_sample_record_parts(
	struct network_game *game,
	byte *bytes,
	boolean into_bytes)
{
	long const parts[3][2] =
	{
		{ 0, (long)(offsetof(struct network_game, machines) + sizeof(game->machines[0])) },
		{ (long)offsetof(struct network_game, players), (long)sizeof(game->players[0]) },
		{ (long)offsetof(struct network_game, __unknown426),
			(long)(sizeof(*game) - offsetof(struct network_game, __unknown426)) },
	};
	long size = 0;
	short part;

	for (part = 0; part < 3; part++)
	{
		if (into_bytes)
			csmemcpy(bytes + size, (byte *)game + parts[part][0], parts[part][1]);
		else
			csmemcpy((byte *)game + parts[part][0], bytes + size, parts[part][1]);
		size += parts[part][1];
	}
	return size;
}

#ifdef HALO_NETWORK_WIRE_CAPTURE
/* a little-endian build's samples, which are the wire's, as wire_samples.h */
__attribute__((constructor)) static void wire_samples_capture(
	void)
{
	static byte message[sizeof(message_header) + MAXIMUM_MESSAGE_SIZE];
	FILE *file = stdout;
	short kind;

	if (!getenv("HALO_WIRE_CAPTURE"))
		return;
	fprintf(file, "/*\nWIRE_SAMPLES.H\n\nThe wire's bytes of network_distributed.c's samples (network_wire_self_test),\n"
		"captured from the 32-bit Linux build made with HALO_NETWORK_WIRE_CAPTURE\n"
		"(HALO_WIRE_CAPTURE=1 in its environment, to the standard output). Generated:\n"
		"a change to the samples or to a message's layout captures it again.\n\n"
		"Each sample: its kind, its size (two bytes, low first), then its bytes past\n"
		"the message header; the kind 0 ends them.\n*/\n\n"
		"static unsigned char const wire_samples[] =\n{\n");
	for (kind = 0; kind < (short)NUMBEROF(wire_sample_kinds); kind++)
	{
		byte type = wire_sample_kinds[kind];
		byte *bytes;
		long size;
		long index;

		if (type == WIRE_SAMPLE_RECORD)
		{
			wire_sample_record(&wire_sample_game);
			size = wire_sample_record_parts(&wire_sample_game, message, TRUE);
			bytes = message;
		}
		else
		{
			size = (long)wire_sample_message(type, message) - (long)sizeof(message_header);
			bytes = message + sizeof(message_header);
		}
		fprintf(file, "\t%d, %ld, %ld,", (int)type, size & 0xFF, size >> 8);
		for (index = 0; index < size; index++)
			fprintf(file, "%s0x%02x,", index % 16 ? " " : "\n\t\t", bytes[index]);
		fprintf(file, "\n");
	}
	fprintf(file, "\t0\n};\n");
	fflush(file);
	exit(0);
}
#endif

#ifdef HALO_BIG_ENDIAN
#include "wire_samples.h"

/* the samples, turned to the wire's order and compared with the PC's bytes
(wire_samples.h), and those turned back and compared with this machine's;
the count that differ, and a line saying so in report */
long network_wire_self_test(
	char *report,
	long report_size)
{
	static byte message[sizeof(message_header) + MAXIMUM_MESSAGE_SIZE];
	static byte expected[sizeof(message_header) + MAXIMUM_MESSAGE_SIZE];
	static struct network_game turned;
	byte const *sample = wire_samples;
	long samples = 0;
	long failed = 0;
	long written = 0;

	report[0] = 0;
	while (*sample)
	{
		byte type = sample[0];
		long size = sample[1] | (sample[2] << 8);
		byte const *bytes = sample + 3;
		long mismatch = NONE;
		char const *which = "sent";
		long ours;
		long index;

		sample += 3 + size;
		samples++;
		if (type == WIRE_SAMPLE_RECORD)
		{
			wire_sample_record(&wire_sample_game);
			turned = wire_sample_game;
			network_game_byte_swap(&turned, FALSE);
			ours = wire_sample_record_parts(&turned, expected, TRUE);
			for (index = 0; index < size && index < ours && mismatch == NONE; index++)
			{
				if (expected[index] != bytes[index])
					mismatch = index;
			}
			if (mismatch == NONE && ours == size)
			{
				csmemset(&turned, 0, sizeof(turned));
				wire_sample_record_parts(&turned, (byte *)bytes, FALSE);
				network_game_byte_swap(&turned, TRUE);
				wire_sample_record_parts(&turned, message, TRUE);
				wire_sample_record_parts(&wire_sample_game, expected, TRUE);
				which = "received";
				for (index = 0; index < size && mismatch == NONE; index++)
				{
					if (message[index] != expected[index])
						mismatch = index;
				}
			}
		}
		else
		{
			byte *wire;

			ours = (long)wire_sample_message(type, expected) - (long)sizeof(message_header);
			wire = (byte *)distributed_wire_copy(expected, (word)(ours + sizeof(message_header)), FALSE);
			for (index = 0; index < size && index < ours && mismatch == NONE; index++)
			{
				if (wire[sizeof(message_header) + index] != bytes[index])
					mismatch = index;
			}
			if (mismatch == NONE && ours == size)
			{
				which = "received";
				csmemset(message, 0, sizeof(message_header));
				csmemcpy(message + sizeof(message_header), bytes, size);
				wire = (byte *)distributed_wire_copy(message, (word)(size + sizeof(message_header)), TRUE);
				if (type == _distributed_message_player_prediction || type == _distributed_message_unit_states ||
					type == _distributed_message_relayed_actions)
				{
					/* (packed: taken and packed again, as the PC's) */
					byte const *cursor = wire + sizeof(struct distributed_message_header);
					byte const *end = wire + sizeof(message_header) + size;
					byte *repacked = message + sizeof(struct distributed_message_header);
					long update;
					short entry;

					if (type == _distributed_message_relayed_actions)
					{
						distributed_take(&cursor, end, &update, sizeof(update));
						csmemcpy(repacked, &update, sizeof(update));
						WIRE_PREFIX_OUT(repacked, sizeof(update));
						repacked += sizeof(update);
					}
					for (entry = 0; entry < 2; entry++)
					{
						word taken;

						if (type == _distributed_message_relayed_actions)
						{
							struct distributed_relayed_action relayed;

							taken = distributed_relayed_action_read(cursor, end, &relayed);
							repacked += distributed_relayed_action_write(&relayed, repacked);
						}
						else
						{
							struct distributed_unit_state state;

							taken = distributed_unit_state_read(cursor, end, &state);
							repacked += distributed_unit_state_write(&state, TRUE, repacked);
						}
						cursor += taken;
					}
					/* (the header as it came, turned: its tick this machine's) */
					csmemcpy(message, wire, sizeof(struct distributed_message_header));
					WIRE_HEADER_OUT((struct distributed_message_header *)message);
					for (index = 0; index < size && mismatch == NONE; index++)
					{
						if (message[sizeof(message_header) + index] != bytes[index])
							mismatch = index;
					}
				}
				else
				{
					for (index = 0; index < size && mismatch == NONE; index++)
					{
						if (wire[sizeof(message_header) + index] != expected[sizeof(message_header) + index])
							mismatch = index;
					}
				}
			}
		}
		if (ours != size || mismatch != NONE)
		{
			failed++;
			if (written < report_size - 1)
			{
				int length = ours != size ?
					snprintf(report + written, (size_t)(report_size - written), "%s%d: %ld bytes, the PC's %ld",
						failed > 1 ? "; " : "", (int)type, ours, size) :
					snprintf(report + written, (size_t)(report_size - written), "%s%d %s: byte %ld",
						failed > 1 ? "; " : "", (int)type, which, mismatch);

				if (length > 0)
					written += length;
			}
		}
	}
	if (!failed)
		snprintf(report, (size_t)report_size, "all %ld samples as the PC's bytes, both ways", samples);
	return failed;
}
#endif
#endif

#if defined(HALO_BIG_ENDIAN) && !defined(HALO_NETWORK_WIRE_SAMPLES)
/* the self-test without its samples, which are a developer tool on a
big-endian build (--console-debug-tools): none compared, none failed */
long network_wire_self_test(
	char *report,
	long report_size)
{
	if (report_size > 0)
		snprintf(report, (size_t)report_size, "not checked (debug tools only)");
	return 0;
}
#endif

#ifdef HALO_HALO2
/* ---------- a game taken over from its host (Halo 3 mode's host migration,
halo2/h3_host_migration.c; no other game calls these) */

/* (the host) a client machine's round trip in milliseconds; NONE: not measured */
long network_distributed_machine_round_trip(
	long machine_index)
{
	if (machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES ||
		!distributed_round_trips[machine_index].valid)
	{
		return NONE;
	}
	return (long)(distributed_round_trips[machine_index].average * 1000.0f / TICKS_PER_SECOND + 0.5f);
}

/* (the host) whether the machine has said it is ready (it has asked for the
host's objects, at this map) */
boolean network_distributed_machine_is_ready(
	long machine_index)
{
	return machine_index >= 0 && machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES &&
		distributed_machine_ready[machine_index];
}

/* this machine, a client of the game until now, is its host from now on
(game_connection() is the server's already): the host's tables as a new
game starts them - nothing told to any machine, every machine new at its
index, so each gets the whole game at its ready - and the checkpoint epoch
after the old host's, which the old host's messages still on their way do
not carry */
void network_distributed_take_over(
	void)
{
	uint32_t epoch = distributed_epoch;
	short machine_index;

	if (game_connection() != _game_connection_network_server)
		return;
	/* (what was queued for the old host goes nowhere) */
	network_distributed_new_game();
	/* (network_distributed_new_game: the next epoch after this machine's
	last as a host; here, after the one the old host gave) */
	distributed_epoch = network_rules_epoch_next(epoch);
	for (machine_index = 0; machine_index < HALO_PORT_MAXIMUM_NETWORK_MACHINES; machine_index++)
	{
		distributed_machine_ready[machine_index] = FALSE;
		csmemset(distributed_machine_players[machine_index], 0xFF, sizeof(distributed_machine_players[machine_index]));
	}
	network_objects_take_over();
	error(_error_log, "network: this machine took the game over as its host: checkpoint epoch %lu (was %lu)",
		(unsigned long)distributed_epoch, (unsigned long)epoch);
}

/* (a client) its connection is to another host of the same game: nothing
of the old host's is waited for, and what is replicated is asked for again
(the new host's boundary, of a newer epoch, follows its ready) */
void network_distributed_host_changed(
	void)
{
	if (game_connection() != _game_connection_network_client)
		return;
	distributed_checkpoint_reset(FALSE);
	network_objects_checkpoint_reset(FALSE);
	distributed_identity_sent = FALSE;
	distributed_host_heard.heard = FALSE;
}
#endif
