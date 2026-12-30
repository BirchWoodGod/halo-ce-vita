/*
NETWORK_COOP.C

Campaign co-op over the network (port/linux/NETCODE.md).

A network game on a campaign map, with no game engine running, is co-op.
Only the host runs the map's scripts (game.c), so everything the scripts do
that clients need to see is sent from this file:

- Presentation, every tick: whether a cinematic is playing, the letterbox,
  the camera, the screen fade, the HUD settings the scripts control (what
  is shown, the mission timer), the players' maximum vitality, and the
  cutscene skip vote. A client plays them one a tick by the host's clock, a
  couple of ticks behind the newest, so the camera keeps an even pace. It
  starts and stops its own cinematic to match, and looks through the host's
  camera meanwhile. If the host goes quiet for two seconds, the client ends
  the cinematic so its players aren't stuck.
- Events, which happen once: script sounds (dialogue, music, ambience),
  chapter titles, help and objective text, "Checkpoint" messages, screen
  shake, nav points, and custom animations on units and scenery. Each is
  sent in three ticks' messages in case one is lost, and numbered so a
  client applies each exactly once, in order. The engine calls the
  network_coop_note_ functions (network_coop.h) to queue them.
- Devices (doors, elevators, switches, lights). A device moves toward its
  device group's value (devices.c). On a client nothing sets those values
  but this file: doors a player walks up to and switches a player uses are
  decided by the host (the player's action is relayed to it). The host
  sends a group's value for three ticks when it changes, plus a few groups
  every tick in rotation, those that have moved since the map loaded more
  often. A scenario group is identified by its index, which is the same on
  every machine; a device's own group by the device.
- Breakable surfaces (glass) the host breaks, each once as it breaks and
  a few at a time again in rotation (for a late joiner or a lost message).
- Named objects (scenery and devices) the scripts create or destroy.
  network_objects.c already handles units, vehicles, weapons and equipment.
  Twice a second the host sends which object names currently exist. A
  client that sees the same difference twice in a row, on the same BSP,
  creates or deletes its copy.
- State a late joiner would otherwise lack, resent every two seconds and on
  the tick a machine joins (host_resend): where scripted scenery and
  machines have moved, how objects look (permutations, scale), what the
  scripts have attached, the looping sounds playing, the full-screen
  cinematic effect and the nav points; on a join also the objective, the
  object names and every device that has moved.
- The view of a client with nobody to spectate yet: the host's view from
  behind, eased so it doesn't jerk.

The host also makes up for scripts written for one player: vitality they
set on player0 is set on every player (a10's shields), and a Pelican's
Warthog drop brings more Warthogs in a larger game.

Skipping a cutscene is a vote. Each player pressing the skip key during a
skippable cutscene votes (a client sends its players' votes to the host
every tick), and the host skips once more than half the players have voted. The skip itself is
the campaign's: the host reverts to the state saved when the cutscene began
and the script carries on past it. Clients catch up through the object,
device and name syncs. The host keeps its clock running through the revert,
because the netcode needs it to only go forward (network_coop_reverted).
A failed mission (game_lost, or the scripts' game_revert) reverts the same
way, rather than leaving the players stuck in the failure's cutscene.
In Halo 2 mode so does everyone being dead, as in its campaign (Halo 1's
co-op respawns everyone where they were at the checkpoint instead), and
each revert has every client take the host's objects again
(network_objects_h2_reverted): what died since is alive again there too.

Objects (scenery and devices) that aren't synced by network_objects.c are
found on a client by their scenario name, or, unnamed, by their object
index and tag, since the map placed them at the same index everywhere.
*/

/* ---------- headers */

#include "cseries.h"
#include "mcc_object_names.h"
#include "cseries/errors.h"
#include "cache/cache_files.h"
#include "camera/camera_scripting.h"
#include "camera/director.h"
#include "camera/observer.h"
#include "cutscene/cinematics.h"
#include "devices/devices.h"
#include "effects/effect_definitions.h"
#include "effects/player_effects.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "game/player_queues_new.h"
#include "hs/hs.h"
#include "hs/hs_library_external.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#include "interface/hud_messaging.h"
#include "interface/hud_unit.h"
#include "interface/hud_weapon.h"
#include "items/items.h"
#include "main/main.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "models/models.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "objects/object_types.h"
#include "objects/damage.h"
#include "objects/scenery.h"
#include "physics/breakable_surfaces.h"
#include "structures/structure_bsp_definitions.h"
#include "physics/collisions.h"
#include "physics/collision_usage.h"
#include "rasterizer/rasterizer_cinematics.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "sound/game_sound.h"
#include "sound/sound_manager.h"
#include "sound/sound_definitions.h"
#include "units/units.h"
#include "coop_enemies.h"
#include "coop_spectate.h"
#include "network_coop.h"
#include "network_distributed.h"

/* ---------- constants */

/* A joining player with nobody to spectate yet watches the host's view
from this far behind and above the host's eyes, easing a fraction of the way
toward it each tick. */
#define WATCH_HOST_DISTANCE 3.0f
#define WATCH_HOST_HEIGHT 1.0f
#define WATCH_HOST_FOLLOW 0.2f
/* how far in front of a wall behind the host that view stays */
#define WATCH_HOST_WALL_GAP 0.25f

/* how often the host sends again the state a client that joined since, or
missed a message, would lack (host_resend) */
#define OBJECT_REFRESH_TICKS (2 * TICKS_PER_SECOND)

/* the screen effect a client takes from its host: the rasterizer's
convolution types (none, blur, warp) and video overbright modes
(rasterizer_xbox_screen_effect.c), and at most this many extra convolution
passes, more than any script asks for */
#define SCREEN_EFFECT_CONVOLUTION_TYPES 3
#define SCREEN_EFFECT_OVERBRIGHT_MODES 3
#define SCREEN_EFFECT_MAXIMUM_EXTRA_PASSES 8

enum
{
	/* the farthest an object the cutscene camera films can be from it
	(camera_object_get) */
	CAMERA_OBJECT_DISTANCE = 8,
	/* a client ends the cinematic after this long without hearing from the host */
	PRESENTATION_SILENCE_TICKS = 2 * TICKS_PER_SECOND,
	/* A client plays the host's presentations (its cutscene camera, fades,
	letterbox) one a tick, about this many ticks behind the newest it has,
	so they keep an even pace however unevenly the network delivers them. */
	PRESENTATION_DELAY_TICKS = 2,
	PRESENTATION_BUFFER_COUNT = 8,
	/* the field of view (radians) is sent as a word, scaled by this */
	FIELD_OF_VIEW_SCALE = 10000,

	MAXIMUM_QUEUED_EVENTS = 128,
	/* each event is sent in this many ticks' messages */
	EVENT_SENDS = 3,

	/* the size of devices.c's device group array (devices_initialize's;
	every index into the arrays below is checked against this too) */
	MAXIMUM_DEVICE_GROUPS = 1024,
	/* a changed group is sent in this many ticks' messages */
	DEVICE_GROUP_SENDS = 3,
	/* unchanged groups sent each tick, in rotation */
	DEVICE_GROUP_REFRESHES_PER_TICK = 8,

	OBJECT_NAMES_INTERVAL_TICKS = TICKS_PER_SECOND / 2,
	OBJECT_NAME_BYTES = MAXIMUM_OBJECT_NAMES_PER_SCENARIO / 8,
	/* the types network_objects.c syncs; the object names sync skips them */
	NETWORKED_OBJECT_TYPES = _object_mask_biped | _object_mask_vehicle | _object_mask_weapon | _object_mask_equipment,

	/* the host forgets a client's skip vote it hasn't heard again for this long */
	SKIP_VOTE_HELD_TICKS = TICKS_PER_SECOND,
	/* After a skip the cutscene stays skippable until the script reaches
	cinematic_skip_stop; votes still in flight must not skip it again. */
	SKIP_COOLDOWN_TICKS = 2 * TICKS_PER_SECOND,

	/* a Pelican's Warthog drop: one Warthog for every this many players,
	at most this many in all */
	PLAYERS_PER_DROPPED_VEHICLE = 4,
	MAXIMUM_DROPPED_VEHICLES = 5,
};

/* (devices.c's literal count: a change there is one here) */
typedef char device_groups_count_assert[MAXIMUM_DEVICE_GROUPS == 1024 ? 1 : -1];

/* the host's tables of what it last sent of each object (host_sent_devices,
host_sent_transforms, host_sent_looks) and of the device groups
(host_devices), 165 KB for every object a map can hold: held from the
start, or on a console with HALO_CONSOLE_COOP_HEAP (halo_console_features.h)
taken from the heap as a co-op game's host first needs them, the object
tables only as long as the highest object index the level has used (a
level's objects take the lowest free indices: data.c's datum_new), and
given back at the next game's start (host_tables_take, host_objects_fit) */
#ifdef HALO_CONSOLE_COOP_HEAP
#define HOST_TABLE(name, count) *name
#define HOST_OBJECT_FITS(absolute_index) host_objects_fit(absolute_index)
static boolean host_objects_fit(short absolute_index);
#else
#define HOST_TABLE(name, count) name[count]
#define HOST_OBJECT_FITS(absolute_index) ((absolute_index) < MAXIMUM_OBJECTS_PER_MAP)
#endif

/* distributed_coop_event.kind */
enum
{
	_coop_event_sound,
	_coop_event_title,
	_coop_event_hud,
	_coop_event_player_effect,
	_coop_event_nav_point,
	_coop_event_unit_animation,
	_coop_event_scenery_animation,
	_coop_event_effect,
	_coop_event_attach,
	/* the host skipped the cutscene: a client stops its dialogue */
	/* the host reverted to its last saved state */
	_coop_event_reverted,
	/* a unit opened (value TRUE) or closed: a dropship's doors */
	_coop_event_unit_open,
	/* a breakable surface broke: value its index, frame its BSP, reals the
	damage's epicenter */
	_coop_event_surface_broken,
};

/* distributed_coop_event.type of an effect: at a cutscene flag (value), or on
an object's marker (value: its index in the object's model's markers) */
enum
{
	_coop_effect_at_flag,
	_coop_effect_on_marker,
};

/* distributed_coop_event.type of an attach event */
enum
{
	_coop_attach,
	_coop_detach,
};

/* which of a device's two groups an entry is */
enum
{
	_device_group_role_power,
	_device_group_role_position,
};

/* distributed_coop_presentation.flags */
enum
{
	_presentation_cinematic_bit = 0,
	_presentation_letterbox_bit,
	_presentation_fading_out_bit,
	_presentation_skippable_bit,
	_presentation_show_hud_bit,
	_presentation_show_help_text_bit,
	_presentation_timer_paused_bit,
	_presentation_timer_enabled_bit,
};

/* ---------- structures */

struct distributed_coop_presentation
{
	byte flags;
	byte fade_color[3];
	short fade_ticks;
	/* ticks since the fade began, capped at SHORT_MAX */
	short fade_elapsed;
	/* the host's game time when the fade began; a new value means a new fade */
	long fade_start_time;
	real_point3d camera_position;
	struct distributed_vector camera_forward;
	struct distributed_vector camera_up;
	word camera_field_of_view;
	/* the skip vote: machines that voted, out of how many */
	byte skip_votes;
	byte skip_voters;
	/* the scripts' HUD settings (hud_unit.c, hud_weapon.c) */
	long unit_hud_flags;
	long weapon_hud_flags;
	/* the script timer (hud_messaging.c); the clocks agree, so its
	reference time means the same on every machine */
	long timer_reference_time;
	short timer_ticks;
	short timer_flash_cutoff;
	short timer_x;
	short timer_y;
	short timer_corner;
	/* whether the scripts have the host's camera (camera_control): else a
	cutscene leaves it with the player, and a client spectates */
	byte camera_scripted;
	/* whether the scripts hold the players' controls (player_enable_input) */
	byte input_disabled;
	/* the object the camera films (camera_object_get) and the camera's
	offset from it: a client puts its camera by its own copy, which its
	timing may have a tick from the host's */
	long camera_object_index;
	real_vector3d camera_object_offset;
	/* whether the scripts' screen shake is running on the host. A client
	whose shake outlives it (the stop was skipped with a cutscene, or lost)
	ends its own. */
	byte scripted_shake;
	/* whether the scripts have set the players' maximum vitality, and to
	what (network_coop_set_players_vitality) */
	byte players_vitality_set;
	/* the cluster the scripts keep active (object_pvs_activate) plus one,
	0 for none: a cutscene filmed far from every player (b30's Elite at the
	shaft door) is active on the clients too. Plus one so the zeroed padding
	of a host without it reads as none. */
	short activating_cluster;
	real players_maximum_body_vitality;
	real players_maximum_shield_vitality;
	/* which teams are allies and friends (game_allegiance.c): the scripts
	make them, so a client's would leave the marines its enemies */
	unsigned long ally_teams[GAME_ALLEGIANCE_BITVECTOR_LONGS];
	unsigned long friendly_teams[GAME_ALLEGIANCE_BITVECTOR_LONGS];
};

struct distributed_coop_presentation_message
{
	struct distributed_message_header header;
	struct distributed_coop_presentation presentation;
};

/* Something that happens once. Which fields mean what depends on the kind:

	sound             type: _coop_sound_ kind; tag_index; object_index (the source, or NONE); reals[0]: scale
	title             value: title index; reals[0]: delay in seconds
	hud               type: _coop_hud_ kind; value
	player_effect     type: _coop_player_effect_ kind; reals: the function's arguments
	nav_point         type: _coop_nav_point_ kind; value: nav index (NONE to deactivate);
	                  target: team or unit; object_index: cutscene flag or object; reals[0]: offset
	unit_animation    object_index: unit; tag_index: graph (NONE: stop); value: animation;
	                  frame; interpolate
	scenery_animation object_index, name_index, definition_index: the scenery; tag_index: graph;
	                  value: animation; frame */
struct distributed_coop_event
{
	byte kind;
	byte type;
	word number;
	short value;
	short frame;
	short name_index;
	byte interpolate;
	byte pad;
	long object_index;
	long target;
	long tag_index;
	long definition_index;
	real reals[3];
};

struct distributed_coop_events_message
{
	struct distributed_message_header header;
	struct distributed_coop_event events[MAXIMUM_QUEUED_EVENTS];
};

/* A device group's state. group_index is set for a scenario group. For a
device's own group it is NONE, and the device is found by name_index, or
(unnamed) by object_index and definition_index. */
struct distributed_coop_device_group
{
	short group_index;
	short name_index;
	long object_index;
	long definition_index;
	byte role;
	byte flags;
	/* counts the host's immediate sets (wraps at 256) */
	byte snaps;
	/* sent because it changed, rather than in the rotation */
	byte changed;
	real value;
};

#define MAXIMUM_DEVICE_GROUPS_PER_MESSAGE 64

struct distributed_coop_device_groups_message
{
	struct distributed_message_header header;
	struct distributed_coop_device_group groups[MAXIMUM_DEVICE_GROUPS];
};

/* one bit per scenario object name: whether the host has that object */
struct distributed_coop_object_names
{
	short structure_bsp_index;
	short name_count;
	byte present[OBJECT_NAME_BYTES];
};

struct distributed_coop_object_names_message
{
	struct distributed_message_header header;
	struct distributed_coop_object_names names;
};

/* Where one of the host's scenery or machines is. Scripts move them (a
cutscene's drop pod) and nothing else tells a client. Found as the
scenery animations' are (object_find). */
struct distributed_coop_object_transform
{
	short name_index;
	short pad;
	long object_index;
	long definition_index;
	real_point3d position;
	struct distributed_vector forward;
	struct distributed_vector up;
};

#define MAXIMUM_OBJECT_TRANSFORMS_PER_MESSAGE 64
#define COOP_MOVED_OBJECTS (_object_mask_scenery | _object_mask_machine)

struct distributed_coop_object_transforms_message
{
	struct distributed_message_header header;
	struct distributed_coop_object_transform transforms[MAXIMUM_OBJECT_TRANSFORMS_PER_MESSAGE];
};

/* How one of the host's objects looks: the permutation of each region of
its model (NONE for none) and its scale. The scripts change them (a
helmet off, a ship scaled) and so does damage. */
struct distributed_coop_object_look
{
	short name_index;
	short pad;
	long object_index;
	long definition_index;
	byte region_permutations[MAXIMUM_REGIONS_PER_OBJECT];
	real scale;
};

#define MAXIMUM_OBJECT_LOOKS_PER_MESSAGE 64

struct distributed_coop_object_looks_message
{
	struct distributed_message_header header;
	struct distributed_coop_object_look looks[MAXIMUM_OBJECT_LOOKS_PER_MESSAGE];
};

/* a client's votes to skip the cinematic, sent every tick while they stand */
struct distributed_coop_skip_vote
{
	/* a bit for each local player that voted (an older client: 1 for its vote) */
	byte voted;
	/* pad[0]: its local players (an older client sends 0: one vote). The
	field keeps its name so the record of the wire stays the same: the
	bytes are, and an older host ignores them (network_format.py) */
	byte pad[3];
};

struct distributed_coop_skip_vote_message
{
	struct distributed_message_header header;
	struct distributed_coop_skip_vote vote;
};

/* ---------- globals */

/* client: the cinematic it started to match the host's */
static struct
{
	boolean cinematic_started;
	/* looking through the host's camera: its scripted cutscene camera, or
	its view for a player with nothing else to look at */
	boolean host_camera;
	/* the eased view behind the host, used while there is nothing else to
	watch (watching_host_valid is FALSE until it is first set) */
	boolean watching_host_valid;
	real_point3d watching_host_position;
	real_vector3d watching_host_forward;
	long heard_time;
	long fade_start_time;
	/* the host's presentations as they arrived, by the host's tick; the
	newest tick heard and the tick last played (nothing is played until
	one has been heard) */
	struct distributed_coop_presentation buffered[PRESENTATION_BUFFER_COUNT];
	long buffered_times[PRESENTATION_BUFFER_COUNT];
	boolean heard_any;
	boolean playing;
	long newest_time;
	long played_time;
} coop_presentation;

/* host: events still to be sent; client: the last one applied */
static struct
{
	struct distributed_coop_event events[MAXIMUM_QUEUED_EVENTS];
	short sends[MAXIMUM_QUEUED_EVENTS];
	short count;
	word next_number;
	word applied_number;
	boolean applied_any;
} coop_events;

/* host: each device group as last sent, indexed by group */
static struct
{
	/* false until the first tick, which records the map's starting state */
	boolean started;
	real values[MAXIMUM_DEVICE_GROUPS];
	byte flags[MAXIMUM_DEVICE_GROUPS];
	byte snaps[MAXIMUM_DEVICE_GROUPS];
	/* ticks this group is still to be sent as a change */
	byte sends[MAXIMUM_DEVICE_GROUPS];
	/* immediate sets so far (devices.c calls network_coop_note_device_snap) */
	byte snap_counts[MAXIMUM_DEVICE_GROUPS];
	/* whether this group has changed since the map loaded */
	boolean moved[MAXIMUM_DEVICE_GROUPS];
	short refresh_next, moved_refresh_next;
	struct distributed_coop_device_groups_message message;
#ifdef HALO_CONSOLE_COOP_HEAP
	/* (host_send_device_groups' list of group indices) */
	short group_indices[MAXIMUM_DEVICE_GROUPS];
#endif
}
#ifdef HALO_CONSOLE_COOP_HEAP
	/* (one of the host's tables: host_tables_take) */
	*host_devices_table;
#define host_devices (*host_devices_table)
#else
	host_devices;
#endif

/* The players' maximum vitality, once the scripts have set a player's: on
the host as they set it, on a client as the host's presentation has it.
Every player's unit is kept at it, a new one included. */
static struct
{
	boolean set;
	real maximum_body;
	real maximum_shield;
} players_vitality;

/* host: the client machines it had last tick. On the tick a new one
appears, and every OBJECT_REFRESH_TICKS, the state a client that joined
since would lack is sent again (refresh), and on the join every device that
has moved since the map loaded too (joined). */
static struct
{
	long machines[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short machine_count;
	boolean joined;
	boolean refresh;
} host_resend;

/* client: the host's snap count last seen for each of its groups */
static struct
{
	byte snaps[MAXIMUM_DEVICE_GROUPS];
	boolean seen[MAXIMUM_DEVICE_GROUPS];
} client_devices;

/* client: the script sounds (impulse ones: dialogue) it played lately,
which a skipped cutscene stops */
enum
{
	CLIENT_SCRIPT_SOUND_COUNT = 16,
};

static struct
{
	long definition_indices[CLIENT_SCRIPT_SOUND_COUNT];
	short next;
} client_script_sounds;

/* client: the object names that differed from the host's last time */
static byte client_names_differing[OBJECT_NAME_BYTES];

/* The cutscene skip vote, one for each player. The host records when it
last heard from each client that is showing the cutscene, how many players
it has, and when it last voted and with how many of them. A client keeps the
host's latest tally for display. */
static struct
{
	/* a bit for each local player that voted */
	byte voted;
	boolean offered;
	short votes;
	short voters;
	long client_heard_times[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	long client_vote_times[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	byte client_votes[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	byte client_players[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	/* host: no voting before this game time (set after a skip) */
	long cooldown_until;
	/* host: the vote passed and main_skip_cinematic was called once */
	boolean requested;
	/* host: the save the script makes as the cutscene becomes skippable is
	written (a skip reverts to it) */
	boolean skip_save_written;
} skip_vote;

/* ---------- prototypes */

static void client_play_presentation(void);
static void coop_restore_counts(void);
/* unit_scripting_commands.c */
void unit_scripting_set_current_vitality_of(long unit_index, real body_vitality, real shield_vitality); HALO2(static boolean h2_versus_glass_host(void); static boolean h2_versus_glass_client(void); static void h2_versus_glass_tick(void); static void h2_versus_glass_refresh_mark(short index); boolean h2_glass_net_set_broken(short index); static boolean h2_versus_devices_host(void); static boolean h2_versus_devices_client(void); static short h2_device_refreshes = DEVICE_GROUP_REFRESHES_PER_TICK; /* port (Halo 2 mode: a versus game's glass, at the file's end - one line, so that the mode-off build's line numbers stay) */)

/* ---------- private code */

static boolean coop_game(
	void)
{
	return network_coop_active();
}

static boolean coop_host(
	void)
{
	return game_connection() == _game_connection_network_server && coop_game();
}

static boolean coop_client(
	void)
{
	return game_connection() == _game_connection_network_client && coop_game();
}

/* host: sends count entries of entry_size in message to every client */
static void send_to_clients(
	void *message,
	byte type,
	short count,
	word entry_size)
{
	distributed_send(message, type, count, (word)(sizeof(struct distributed_message_header) + count * entry_size),
		_distributed_to_clients);
}

/* host, each tick: whether a client machine joined since the last, and so
whether to resend this tick (host_resend) */
static void host_resend_update(
	void)
{
	long machines[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short count = distributed_client_machines(machines, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
	short index, known;

	host_resend.joined = FALSE;
	for (index = 0; index < count && !host_resend.joined; index++)
	{
		for (known = 0; known < host_resend.machine_count && host_resend.machines[known] != machines[index]; known++)
			;
		host_resend.joined = known == host_resend.machine_count;
	}
	csmemcpy(host_resend.machines, machines, count * sizeof(machines[0]));
	host_resend.machine_count = count;
	host_resend.refresh = host_resend.joined || game_time_get() % OBJECT_REFRESH_TICKS == 0;
	if (host_resend.joined)
		error(_error_silent, "co-op: a machine joined; resending the game's state");
}

/* whether the object is a player's unit or carries one (scripts never delete those) */
static boolean object_holds_player(
	long object_index)
{
	long child_index;

	if (player_index_from_unit_index(object_index) != NONE)
		return TRUE;
	for (child_index = object_get(object_index)->object.first_child_object_index; child_index != NONE;
		child_index = object_get(child_index)->object.next_object_index)
	{
		if (object_holds_player(child_index))
			return TRUE;
	}

	return FALSE;
}

/* the object type a scenario object name refers to, or NONE */
static short object_name_type(
	short name_index)
{
	struct scenario *scenario = global_scenario_get();

	if (name_index < 0 || name_index >= scenario->object_names.count)
		return NONE;

	return TAG_BLOCK_GET_ELEMENT(&scenario->object_names, name_index, struct scenario_object_name)->runtime_object_type;
}

/* Client: finds the local copy of an object the host named, of one of the
types in type_mask, and returns its index (or NONE). An unnamed object sits
at the same object index on every machine; if its salt differs here,
matching the absolute index is enough, as long as the tag matches too. */
static long object_find(
	short name_index,
	long object_index,
	long definition_index,
	unsigned long type_mask)
{
	struct object_datum *object;

	if (name_index != NONE)
		object_index = object_index_from_name_index(name_index);
	if (object_index == NONE)
		return NONE;
	object = object_try_and_get_and_verify_type(object_index, type_mask);
	if (!object && name_index == NONE)
	{
		struct object_iterator iterator;
		struct object_datum *candidate;

		object_iterator_new(&iterator, type_mask, 0);
		while (!object && (candidate = object_iterator_next(&iterator)) != NULL)
		{
			if ((iterator.index & 0xFFFF) == (object_index & 0xFFFF))
			{
				object = candidate;
				object_index = iterator.index;
			}
		}
	}
	if (!object || object->definition_index != definition_index ||
		(name_index == NONE && object->object.name_index != NONE))
	{
		return NONE;
	}

	return object_index;
}

/* host: a new event, filled in by the caller; NULL if it isn't wanted or the queue is full */
static struct distributed_coop_event *event_new(
	byte kind)
{
	struct distributed_coop_event *event;

	if (!coop_host() HALO2(&& !(kind == _coop_event_surface_broken && h2_versus_glass_host())))
		return NULL;
	if (coop_events.count == MAXIMUM_QUEUED_EVENTS)
	{
		error(_error_silent, "co-op: event queue full; an event of kind %d is not sent", kind);
		return NULL;
	}
	event = &coop_events.events[coop_events.count];
	csmemset(event, 0, sizeof(*event));
	event->kind = kind;
	event->number = ++coop_events.next_number;
	event->object_index = NONE;
	event->target = NONE;
	event->tag_index = NONE;
	event->definition_index = NONE;
	event->name_index = NONE;
	coop_events.sends[coop_events.count] = 0;
	coop_events.count++;

	return event;
}

static void host_send_events(
	void)
{
	struct distributed_coop_events_message message;
	short index;

	if (!coop_events.count)
		return;
	csmemcpy(message.events, coop_events.events, coop_events.count * sizeof(message.events[0]));
	send_to_clients(&message, _distributed_message_coop_events, coop_events.count, sizeof(message.events[0]));
	/* drop the ones sent EVENT_SENDS times, keeping the rest in order */
	for (index = 0; index < coop_events.count; )
	{
		if (++coop_events.sends[index] < EVENT_SENDS)
		{
			index++;
			continue;
		}
		coop_events.count--;
		csmemmove(&coop_events.events[index], &coop_events.events[index + 1],
			(coop_events.count - index) * sizeof(coop_events.events[0]));
		csmemmove(&coop_events.sends[index], &coop_events.sends[index + 1],
			(coop_events.count - index) * sizeof(coop_events.sends[0]));
	}
}

/* Fills in the group's value, flags and snap count. Returns FALSE if the
group doesn't exist. */
static boolean device_group_state(
	short group_index,
	struct distributed_coop_device_group *entry)
{
	word flags;
	boolean runtime;

	if (group_index < 0 || group_index >= MAXIMUM_DEVICE_GROUPS ||
		!device_group_network_get(group_index, &entry->value, &flags, &runtime))
	{
		return FALSE;
	}
	entry->flags = (byte)flags;
	entry->snaps = host_devices.snap_counts[group_index];
	entry->changed = FALSE;

	return TRUE;
}

/* Host: lists every device group, scenario groups first, then each device's
own groups. group_indices gets each entry's group index. Returns the count. */
static short device_group_entries(
	struct distributed_coop_device_group *entries,
	short *group_indices)
{
	struct scenario *scenario = global_scenario_get();
	struct object_iterator iterator;
	struct device_datum *device;
	short count = 0, group_index;

	for (group_index = 0; group_index < scenario->device_groups.count && count < MAXIMUM_DEVICE_GROUPS; group_index++)
	{
		struct distributed_coop_device_group *entry = &entries[count];

		entry->group_index = group_index;
		entry->name_index = NONE;
		entry->object_index = NONE;
		entry->definition_index = NONE;
		entry->role = _device_group_role_power;
		if (device_group_state(group_index, entry))
			group_indices[count++] = group_index;
	}
	object_iterator_new(&iterator, _object_mask_device, 0);
	while ((device = object_iterator_next(&iterator)) != NULL)
	{
		short groups[2];
		short role;

		groups[_device_group_role_power] = device->device.power_group_index;
		groups[_device_group_role_position] = device->device.position_group_index;
		for (role = 0; role < NUMBEROF(groups) && count < MAXIMUM_DEVICE_GROUPS; role++)
		{
			struct distributed_coop_device_group *entry = &entries[count];
			real value;
			word flags;
			boolean runtime;

			/* scenario groups were listed above */
			if (!device_group_network_get(groups[role], &value, &flags, &runtime) || !runtime)
				continue;
			entry->group_index = NONE;
			entry->name_index = device->object.name_index;
			entry->object_index = iterator.index;
			entry->definition_index = device->definition_index;
			entry->role = (byte)role;
			if (device_group_state(groups[role], entry))
				group_indices[count++] = groups[role];
		}
	}

	return count;
}

/* client: the local group a host entry refers to, or NONE */
static short device_group_find(
	struct distributed_coop_device_group const *entry)
{
	struct device_datum *device;
	long device_index;
	real value;
	word flags;
	boolean runtime;
	short group_index;

	if (entry->group_index != NONE)
	{
		group_index = entry->group_index;
		return group_index >= 0 && group_index < global_scenario_get()->device_groups.count &&
			group_index < MAXIMUM_DEVICE_GROUPS &&
			device_group_network_get(group_index, &value, &flags, &runtime) && !runtime ? group_index : NONE;
	}
	device_index = object_find(entry->name_index, entry->object_index, entry->definition_index, _object_mask_device);
	if (device_index == NONE)
		return NONE;
	device = object_get_and_verify_type(device_index, _object_mask_device);
	switch (entry->role)
	{
	case _device_group_role_power: group_index = device->device.power_group_index; break;
	case _device_group_role_position: group_index = device->device.position_group_index; break;
	default: return NONE;
	}

	return group_index >= 0 && group_index < MAXIMUM_DEVICE_GROUPS &&
		device_group_network_get(group_index, &value, &flags, &runtime) && runtime ? group_index : NONE;
}

/* host: sends the groups that changed, plus the next few in each rotation:
one through every group, and a quicker one through the groups that have
moved since the map loaded. A late joiner loaded the same map, so those are
the ones it lacks, and a level's few moved devices (a light bridge) reach it
within a tick or two instead of after a pass through hundreds. */
static void host_send_device_groups(
	void)
{
#ifdef HALO_CONSOLE_COOP_HEAP
	short *group_indices = host_devices.group_indices;
#else
	static short group_indices[MAXIMUM_DEVICE_GROUPS];
#endif
	struct distributed_coop_device_group *entries = host_devices.message.groups;
	short count = device_group_entries(entries, group_indices);
	short moved_count = 0, moved_index = 0;
	short index, sent = 0;

	for (index = 0; index < count; index++)
	{
		struct distributed_coop_device_group const *entry = &entries[index];
		short group_index = group_indices[index];

		if (!host_devices.started ||
			entry->value != host_devices.values[group_index] ||
			entry->flags != host_devices.flags[group_index] ||
			entry->snaps != host_devices.snaps[group_index])
		{
			host_devices.values[group_index] = entry->value;
			host_devices.flags[group_index] = entry->flags;
			host_devices.snaps[group_index] = entry->snaps;
			/* clients loaded the same map, so the starting state isn't sent */
			if (host_devices.started)
			{
				host_devices.sends[group_index] = DEVICE_GROUP_SENDS;
				host_devices.moved[group_index] = TRUE;
			}
		}
		if (host_devices.moved[group_index])
			moved_count++;
	}
	if (host_devices.refresh_next >= count)
		host_devices.refresh_next = 0;
	if (host_devices.moved_refresh_next >= moved_count)
		host_devices.moved_refresh_next = 0;
	for (index = 0; index < count; index++)
	{
		struct distributed_coop_device_group *entry = &entries[index];
		short group_index = group_indices[index];
		boolean refresh = (index - host_devices.refresh_next + count) % count < HALO2_ELSE(h2_device_refreshes, DEVICE_GROUP_REFRESHES_PER_TICK);

		if (host_devices.moved[group_index])
		{
			refresh = refresh || host_resend.joined ||
				(moved_index - host_devices.moved_refresh_next + moved_count) % moved_count < HALO2_ELSE(h2_device_refreshes, DEVICE_GROUP_REFRESHES_PER_TICK);
			moved_index++;
		}
		entry->changed = host_devices.sends[group_index] != 0;
		if (entry->changed)
			host_devices.sends[group_index]--;
		else if (!refresh)
			continue;
		entries[sent++] = *entry;
	}
	host_devices.started = TRUE;
	host_devices.refresh_next = count ? (short)((host_devices.refresh_next + HALO2_ELSE(h2_device_refreshes, DEVICE_GROUP_REFRESHES_PER_TICK)) % count) : 0;
	host_devices.moved_refresh_next = moved_count ?
		(short)((host_devices.moved_refresh_next + HALO2_ELSE(h2_device_refreshes, DEVICE_GROUP_REFRESHES_PER_TICK)) % moved_count) : 0;
	/* (in messages of at most MAXIMUM_DEVICE_GROUPS_PER_MESSAGE, since a
	message counts its entries in a byte: each moved to the front, where the
	message's entries begin, over those already sent) */
	for (index = 0; index < sent; index += MAXIMUM_DEVICE_GROUPS_PER_MESSAGE)
	{
		short message_count = (short)MIN(sent - index, MAXIMUM_DEVICE_GROUPS_PER_MESSAGE);

		if (index > 0)
			csmemcpy(entries, &entries[index], message_count * sizeof(entries[0]));
		send_to_clients(&host_devices.message, _distributed_message_coop_device_groups, message_count,
			sizeof(entries[0]));
	}
}

/* Where one of the host's devices is: its position (open, closed, how far
up an elevator has gone) and power, which the device groups' values only
aim it at. Found as the scenery animations' are (object_find). */
struct distributed_coop_device_state
{
	short name_index;
	byte moving;
	byte pad;
	long object_index;
	long definition_index;
	real position;
	real power;
};

#define MAXIMUM_DEVICE_STATES_PER_MESSAGE 64

struct distributed_coop_device_states_message
{
	struct distributed_message_header header;
	struct distributed_coop_device_state states[MAXIMUM_DEVICE_STATES_PER_MESSAGE];
};

/* a client puts its device where the host's is when the host's is at rest
there, or when the two are this far apart while it moves (of the device's
travel, 0 to 1) */
#define DEVICE_POSITION_TOLERANCE 0.03f

/* host: each device's position and power as last sent, by its absolute
index, and whether they have changed since the map placed it */
static struct
{
	long object_index;
	boolean moved;
	real position;
	real power;
} HOST_TABLE(host_sent_devices, MAXIMUM_OBJECTS_PER_MAP);

/* host: the structure BSP each client player's machine last said it has,
NONE before its first input */
static short host_player_structure_bsps[MAXIMUM_TRACKED_PLAYERS];

/* host, each tick: the devices that moved or changed power (and, with the
resent state, all that ever have) */
static void host_send_device_states(
	void)
{
	struct distributed_coop_device_states_message message;
	struct object_iterator iterator;
	struct device_datum *device;
	short count = 0;

	object_iterator_new(&iterator, _object_mask_device, 0);
	while ((device = object_iterator_next(&iterator)) != NULL)
	{
		short absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index);
		struct distributed_coop_device_state *state;
		boolean changed;

		if (absolute_index < 0 || !HOST_OBJECT_FITS(absolute_index))
			continue;
		if (host_sent_devices[absolute_index].object_index != iterator.index)
		{
			/* (as the map placed it, on every machine) */
			host_sent_devices[absolute_index].object_index = iterator.index;
			host_sent_devices[absolute_index].moved = FALSE;
			host_sent_devices[absolute_index].position = device->device.position;
			host_sent_devices[absolute_index].power = device->device.power;
			continue;
		}
		changed = host_sent_devices[absolute_index].position != device->device.position ||
			host_sent_devices[absolute_index].power != device->device.power;
		if (!changed && !(host_resend.refresh && host_sent_devices[absolute_index].moved))
			continue;
		host_sent_devices[absolute_index].moved = TRUE;
		host_sent_devices[absolute_index].position = device->device.position;
		host_sent_devices[absolute_index].power = device->device.power;
		state = &message.states[count++];
		state->name_index = device->object.name_index;
		state->moving = (byte)(device->device.position_velocity != 0.0f);
		state->pad = 0;
		state->object_index = iterator.index;
		state->definition_index = device->definition_index;
		state->position = device->device.position;
		state->power = device->device.power;
		if (count == MAXIMUM_DEVICE_STATES_PER_MESSAGE)
		{
			send_to_clients(&message, _distributed_message_coop_device_states, count, sizeof(message.states[0]));
			count = 0;
		}
	}
	if (count > 0)
		send_to_clients(&message, _distributed_message_coop_device_states, count, sizeof(message.states[0]));
}

/* host: where each scenery or machine was last sent, by its absolute
index, and whether it has moved since the map placed it */
static struct
{
	long object_index;
	boolean moved;
	real_point3d position;
	real_vector3d forward;
} HOST_TABLE(host_sent_transforms, MAXIMUM_OBJECTS_PER_MAP);

/* host, each tick: the scenery and machines that moved (and, every
OBJECT_REFRESH_TICKS, all that ever have) */
static void host_send_object_transforms(
	void)
{
	struct distributed_coop_object_transforms_message message;
	struct object_iterator iterator;
	struct object_datum *object;
	short count = 0;

	object_iterator_new(&iterator, COOP_MOVED_OBJECTS, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		short absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index);
		struct distributed_coop_object_transform *transform;
		boolean moving;

		if (object->object.parent_object_index != NONE || absolute_index < 0 || !HOST_OBJECT_FITS(absolute_index))
			continue;
		if (host_sent_transforms[absolute_index].object_index != iterator.index)
		{
			/* an object seen for the first time is where the map placed it, on
			every machine, so there is nothing to send yet */
			host_sent_transforms[absolute_index].object_index = iterator.index;
			host_sent_transforms[absolute_index].moved = FALSE;
			host_sent_transforms[absolute_index].position = object->object.position;
			host_sent_transforms[absolute_index].forward = object->object.forward;
			continue;
		}
		moving = distance_squared3d(&host_sent_transforms[absolute_index].position, &object->object.position) >= 0.0001f ||
			dot_product3d(&host_sent_transforms[absolute_index].forward, &object->object.forward) <= 0.9999f;
		if (!moving && !(host_resend.refresh && host_sent_transforms[absolute_index].moved))
			continue;
		host_sent_transforms[absolute_index].moved = TRUE;
		host_sent_transforms[absolute_index].position = object->object.position;
		host_sent_transforms[absolute_index].forward = object->object.forward;
		transform = &message.transforms[count++];
		transform->name_index = object->object.name_index;
		transform->pad = 0;
		transform->object_index = iterator.index;
		transform->definition_index = object->definition_index;
		transform->position = object->object.position;
		distributed_vector_pack(&object->object.forward, DISTRIBUTED_UNIT_SCALE, &transform->forward);
		distributed_vector_pack(&object->object.up, DISTRIBUTED_UNIT_SCALE, &transform->up);
		if (count == MAXIMUM_OBJECT_TRANSFORMS_PER_MESSAGE)
		{
			send_to_clients(&message, _distributed_message_coop_object_transforms, count, sizeof(message.transforms[0]));
			count = 0;
		}
	}
	if (count > 0)
		send_to_clients(&message, _distributed_message_coop_object_transforms, count, sizeof(message.transforms[0]));
}

/* host: how each object looked when last sent, by its absolute index, and
whether that has changed since it was made */
static struct
{
	long object_index;
	boolean changed;
	byte region_permutations[MAXIMUM_REGIONS_PER_OBJECT];
	real scale;
} HOST_TABLE(host_sent_looks, MAXIMUM_OBJECTS_PER_MAP);

#ifdef HALO_CONSOLE_COOP_HEAP
/* The host's tables (HOST_TABLE), as a co-op game's host first needs them:
the device groups' whole, and the objects' grown as the level's highest
object index grows, OBJECT_TABLE_STEP at a time, cleared. When the heap has
no room, the devices, moved objects and looks of the objects past what is
there are not sent (logged once a game), and the next tick asks again. */
enum
{
	OBJECT_TABLE_STEP = 128,
};

static struct
{
	boolean taken;
	/* the objects the object tables hold, and the most they held this game */
	short object_capacity;
	short object_peak;
	boolean told;
} host_tables;

static boolean host_tables_take(
	void)
{
	if (host_tables.taken)
		return TRUE;
	host_devices_table = system_malloc(sizeof(*host_devices_table));
	if (!host_devices_table)
	{
		if (!host_tables.told)
			error(_error_silent, "co-op: no room for the host's device groups (%lu KB): devices not sent",
				(unsigned long)sizeof(*host_devices_table) / 1024);
		host_tables.told = TRUE;
		return FALSE;
	}
	csmemset(host_devices_table, 0, sizeof(*host_devices_table));
	host_tables.taken = TRUE;
	error(_error_silent, "co-op: the host's device groups taken from the heap (%lu KB)",
		(unsigned long)sizeof(*host_devices_table) / 1024);
	return TRUE;
}

/* one of the object tables at a new size, what it held copied and the
rest cleared (the old one is left for the caller); NULL when the heap has
no room */
static void *host_object_table_grow(
	void *table,
	short old_capacity,
	short capacity,
	unsigned long entry_size)
{
	byte *grown = system_malloc(capacity * entry_size);

	if (!grown)
		return NULL;
	if (table)
		csmemcpy(grown, table, old_capacity * entry_size);
	csmemset(grown + old_capacity * entry_size, 0, (capacity - old_capacity) * entry_size);
	return grown;
}

/* whether the object tables hold the object at this index, grown to it if
they don't yet */
static boolean host_objects_fit(
	short absolute_index)
{
	short capacity;
	void *devices, *transforms, *looks;

	if (absolute_index < host_tables.object_capacity)
		return TRUE;
	if (absolute_index >= MAXIMUM_OBJECTS_PER_MAP)
		return FALSE;
	/* (to every object the level has made so far at once, not a step at a
	time as the first tick meets them: one allocation, not eight) */
	capacity = (short)MAX(absolute_index + 1, object_header_data ? object_header_data->count : 0);
	capacity = (short)MIN((capacity + OBJECT_TABLE_STEP - 1) / OBJECT_TABLE_STEP * OBJECT_TABLE_STEP,
		MAXIMUM_OBJECTS_PER_MAP);
	devices = host_object_table_grow(host_sent_devices, host_tables.object_capacity, capacity, sizeof(*host_sent_devices));
	transforms = devices ? host_object_table_grow(host_sent_transforms, host_tables.object_capacity, capacity,
		sizeof(*host_sent_transforms)) : NULL;
	looks = transforms ? host_object_table_grow(host_sent_looks, host_tables.object_capacity, capacity,
		sizeof(*host_sent_looks)) : NULL;
	/* (all three, or none: the tables stay at the size they had) */
	if (!looks)
	{
		if (devices)
			system_free(devices);
		if (transforms)
			system_free(transforms);
		if (!host_tables.told)
			error(_error_silent, "co-op: no room for the host's object tables at %d objects: objects past %d not sent",
				(int)capacity, (int)host_tables.object_capacity);
		host_tables.told = TRUE;
		return FALSE;
	}
	if (host_sent_devices)
	{
		system_free(host_sent_devices);
		system_free(host_sent_transforms);
		system_free(host_sent_looks);
	}
	host_sent_devices = devices;
	host_sent_transforms = transforms;
	host_sent_looks = looks;
	host_tables.object_capacity = capacity;
	host_tables.object_peak = MAX(host_tables.object_peak, capacity);
	error(_error_silent, "co-op: the host's object tables grown to %d objects (%lu KB)", (int)capacity,
		(unsigned long)(capacity * (sizeof(*host_sent_devices) + sizeof(*host_sent_transforms) +
			sizeof(*host_sent_looks))) / 1024);
	return TRUE;
}

static void host_tables_give_back(
	void)
{
	if (host_tables.taken || host_tables.object_capacity)
	{
		error(_error_silent, "co-op: the host's tables given back: %d objects held at most",
			(int)host_tables.object_peak);
	}
	if (host_devices_table)
		system_free(host_devices_table);
	if (host_sent_devices)
		system_free(host_sent_devices);
	if (host_sent_transforms)
		system_free(host_sent_transforms);
	if (host_sent_looks)
		system_free(host_sent_looks);
	host_devices_table = NULL;
	host_sent_devices = NULL;
	host_sent_transforms = NULL;
	host_sent_looks = NULL;
	csmemset(&host_tables, 0, sizeof(host_tables));
}
#endif

/* host, each tick: the objects whose looks changed (and, every
OBJECT_REFRESH_TICKS, all whose looks ever have) */
static void host_send_object_looks(
	void)
{
	struct distributed_coop_object_looks_message message;
	struct object_iterator iterator;
	struct object_datum *object;
	short count = 0;

	object_iterator_new(&iterator, _object_mask_all, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		short absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index);
		struct distributed_coop_object_look *look;
		boolean changing;

		if (absolute_index < 0 || !HOST_OBJECT_FITS(absolute_index))
			continue;
		if (host_sent_looks[absolute_index].object_index != iterator.index)
		{
			/* an object seen for the first time looks the same on every machine */
			host_sent_looks[absolute_index].object_index = iterator.index;
			host_sent_looks[absolute_index].changed = FALSE;
			host_sent_looks[absolute_index].scale = object->object.scale;
			csmemcpy(host_sent_looks[absolute_index].region_permutations, object->object.region_permutations,
				sizeof(object->object.region_permutations));
			continue;
		}
		changing = host_sent_looks[absolute_index].scale != object->object.scale ||
			csmemcmp(host_sent_looks[absolute_index].region_permutations, object->object.region_permutations,
				sizeof(object->object.region_permutations));
		if (!changing && !(host_resend.refresh && host_sent_looks[absolute_index].changed))
			continue;
		host_sent_looks[absolute_index].changed = TRUE;
		host_sent_looks[absolute_index].scale = object->object.scale;
		csmemcpy(host_sent_looks[absolute_index].region_permutations, object->object.region_permutations,
			sizeof(object->object.region_permutations));
		look = &message.looks[count++];
		look->name_index = object->object.name_index;
		look->pad = 0;
		look->object_index = iterator.index;
		look->definition_index = object->definition_index;
		csmemcpy(look->region_permutations, object->object.region_permutations, sizeof(look->region_permutations));
		look->scale = object->object.scale;
		if (count == MAXIMUM_OBJECT_LOOKS_PER_MESSAGE)
		{
			send_to_clients(&message, _distributed_message_coop_object_looks, count, sizeof(message.looks[0]));
			count = 0;
		}
	}
	if (count > 0)
		send_to_clients(&message, _distributed_message_coop_object_looks, count, sizeof(message.looks[0]));
}

/* ---------- the cinematic screen effect

The scripts' full-screen effects (cinematic_screen_effect_*: blur, warp,
light enhancement, desaturation, the video effect) are state the host's
scripts set and a client's never do. The host sends it when it changes and
every OBJECT_REFRESH_TICKS, for a client that joined since or missed it. */

struct distributed_coop_screen_effect_message
{
	struct distributed_message_header header;
	struct rasterizer_screen_effect_port_state state;
};

/* host: the state last sent */
static struct rasterizer_screen_effect_port_state host_sent_screen_effect;

static void host_send_screen_effect(
	void)
{
	struct distributed_coop_screen_effect_message message;

	rasterizer_screen_effect_port_get(&message.state);
	if (!host_resend.refresh && !csmemcmp(&message.state, &host_sent_screen_effect, sizeof(message.state)))
		return;
	host_sent_screen_effect = message.state;
	send_to_clients(&message, _distributed_message_coop_screen_effect, 1, sizeof(message.state));
}

word network_coop_screen_effect_entry_size(
	void)
{
	return sizeof(struct rasterizer_screen_effect_port_state);
}

void network_coop_handle_screen_effect(
	void const *entries,
	short count)
{
	struct rasterizer_screen_effect_port_state state;
	/* every field from the tint onward is a real (rasterizer_cinematics.h) */
	real const *reals = &state.filter_desaturation_tint.red;
	short real_count = (short)((sizeof(state) -
		offsetof(struct rasterizer_screen_effect_port_state, filter_desaturation_tint)) / sizeof(real));
	short index;

	if (!coop_client() || count != 1)
		return;
	csmemcpy(&state, entries, sizeof(state));
	for (index = 0; index < real_count; index++)
	{
		if (!distributed_real_valid(reals[index]))
			return;
	}
	/* (what the rasterizer can draw: its convolution types and overbright
	modes, a script's few extra passes, and video with no convolution, as
	rasterizer_screen_effect_set_video leaves it) */
	state.convolution_type = (short)PIN(state.convolution_type, 0, SCREEN_EFFECT_CONVOLUTION_TYPES - 1);
	state.convolution_extra_passes = (short)PIN(state.convolution_extra_passes, 0, SCREEN_EFFECT_MAXIMUM_EXTRA_PASSES);
	state.video_overbright_mode = (short)PIN(state.video_overbright_mode, 0, SCREEN_EFFECT_OVERBRIGHT_MODES - 1);
	if (state.video_on)
	{
		state.convolution_type = 0;
		state.convolution_extra_passes = 0;
		state.convolution_radius[0] = state.convolution_radius[1] = 0.0f;
	}
	/* the game can only blur one window, so split screen goes without */
	if (main_get_window_count() > 1)
	{
		state.convolution_type = 0;
		state.convolution_radius[0] = state.convolution_radius[1] = 0.0f;
	}
	rasterizer_screen_effect_port_set(&state);
}

/* host: what its scripts have attached, sent again every
OBJECT_REFRESH_TICKS for a client that joined since */
enum
{
	MAXIMUM_ATTACHMENTS = 32,
};

static struct
{
	long parent_index;
	long child_index;
	short parent_marker_index;
	short child_marker_index;
} host_attachments[MAXIMUM_ATTACHMENTS];
static short host_attachment_count;

/* host: the HUD state the scripts set that a late joiner would lack: the
objective, and the nav points active, resent by host_send_hud_state.

The nav points are kept as the scripts gave them: one list for the team
(a team's nav points, each with its team), until a script names a single
unit: that unit then has a list of its own, which starts as its team's.
The last change to a flag or an object is the one kept, a removal too: a
change for the team is every unit's of that team, a unit's is its own. A
unit that is dead or gone gives its list up, so a new one (a player's next
body) starts with the team's again.

A refresh sends the team's list, each followed by what a unit with its own
list has differently for it (so no client sees a team's nav point flash up
for a unit that had it taken off), then what the units have that the team
hasn't. It goes at most NAV_POINT_SENDS_PER_TICK a tick, and one refresh is
finished before the next starts. */
enum
{
#ifndef HALO_XBOX_CONSOLE
	/* (a player's HUD shows up to 64: hud_nav_points.c) */
	MAXIMUM_NAV_POINTS = 64,
#else
	MAXIMUM_NAV_POINTS = 16,
#endif
	MAXIMUM_NAV_POINT_UNITS = 16,
	NAV_POINT_SENDS_PER_TICK = 8,
};

struct host_nav_point
{
	boolean flag; /* (a cutscene flag's, else an object's) */
	short nav_index;
	short team_index;
	long reference;
	real vertical_offset;
};

struct host_nav_point_list
{
	short count;
	struct host_nav_point nav_points[MAXIMUM_NAV_POINTS];
};

static struct
{
	short objective;
	struct host_nav_point_list team;
	short unit_count;
	struct
	{
		long unit_index;
		short team_index;
		struct host_nav_point_list list;
	} units[MAXIMUM_NAV_POINT_UNITS];
	/* a refresh under way: where it is (the team's list, then the units'),
	and whether another was asked for meanwhile */
	boolean refreshing;
	boolean refresh_pending;
	short next_team;
	short next_unit;
	short next_unit_entry;
} host_hud_state;

/* host: the looping sounds the scripts have started (music, ambience).
They are resent every OBJECT_REFRESH_TICKS so a late joiner hears them.
A host that plays no sound (the dedicated server) never hears a play-once
sound end, so it ends one itself once it has had time to play: when it
started, and the most ticks it can take (0: it loops, or has no length). */
enum
{
	MAXIMUM_LOOPING_SOUNDS = 32,
	/* (a part of a play-once sound longer than this is a bad tag's) */
	MAXIMUM_PLAY_ONCE_PART_MILLISECONDS = 10 * 60 * 1000,
	/* (after its length, how long the host waits before ending it; the
	clients' copies may end in that time, so it isn't resent then) */
	PLAY_ONCE_END_MARGIN_TICKS = 2 * TICKS_PER_SECOND,
};

static struct
{
	long definition_index;
	long object_index;
	real scale;
	long start_time;
	long play_once_ticks;
} host_looping_sounds[MAXIMUM_LOOPING_SOUNDS];
static short host_looping_sound_count;

/* client: the looping sounds that play once (a cutscene's music or
dialogue: fake impulse ones) the host's events started here. One that is no
longer playing here has played out, but the host's copy can play on longer
(a dedicated server, which renders no sound, never finishes it), and its
resends would start it again from the beginning, over and over. The host's
stop forgets it, so the scripts can start it again. */
static struct
{
	long definition_indices[MAXIMUM_LOOPING_SOUNDS];
	short count;
} client_looping_sounds;

static void host_send_object_names(
	void)
{
	struct distributed_coop_object_names_message message;
	struct distributed_coop_object_names *names = &message.names;
	short name_index;

	/* Expanded MCC maps carry all names in their dedicated messages. */
	if (mcc_object_names_active()) return;
	csmemset(names, 0, sizeof(*names));
	names->structure_bsp_index = global_structure_bsp_index_get();
	names->name_count = (short)MIN(global_scenario_get()->object_names.count, MAXIMUM_OBJECT_NAMES_PER_SCENARIO);
	for (name_index = 0; name_index < names->name_count; name_index++)
	{
		if (object_index_from_name_index(name_index) != NONE)
			names->present[name_index / 8] |= (byte)(1 << (name_index % 8));
	}
	send_to_clients(&message, _distributed_message_coop_object_names, 1, sizeof(message.names));
}

static void skip_vote_clear(
	void)
{
	short index;

	skip_vote.voted = 0;
	skip_vote.votes = 0;
	for (index = 0; index < NUMBEROF(skip_vote.client_vote_times); index++)
	{
		skip_vote.client_heard_times[index] = NONE;
		skip_vote.client_vote_times[index] = NONE;
		skip_vote.client_votes[index] = 0;
		skip_vote.client_players[index] = 0;
	}
}

/* the votes in a mask of local players' votes, at most players */
static short skip_vote_count(
	byte voted,
	short players)
{
	short count = 0;

	for (; voted; voted &= (byte)(voted - 1))
		count++;
	return MIN(count, players);
}

/* host: counts the votes to skip the cinematic, and skips when more than
half the players of the machines showing it have voted (a machine still
loading, or joined since it began, has no say until it shows it) */
static void host_count_skip_votes(
	void)
{
	long machine_indices[HALO_PORT_MAXIMUM_NETWORK_MACHINES];
	short machine_count = distributed_client_machines(machine_indices, HALO_PORT_MAXIMUM_NETWORK_MACHINES);
	long now = game_time_get();
	boolean skippable = cinematic_in_progress() && cinematic_can_be_skipped();
	boolean was_offered = skip_vote.offered;
	short index;

	/* Wait until the save the script makes when the cutscene becomes
	skippable has been written; reverting earlier would go back to the save
	before it. A save requested later in the cutscene doesn't hold up the
	vote, since the skip cancels it, as in a solo game. */
	if (!skippable)
		skip_vote.skip_save_written = FALSE;
	else if (!main_saving_map())
		skip_vote.skip_save_written = TRUE;
	skip_vote.offered = skippable && skip_vote.skip_save_written && now >= skip_vote.cooldown_until;
	if (skip_vote.offered && !was_offered)
		error(_error_silent, "co-op: the cutscene can be skipped");
	if (!skip_vote.offered)
	{
		skip_vote_clear();
		skip_vote.voters = 0;
		skip_vote.requested = FALSE;
		return;
	}
	/* already requested: main.c skips at the end of this frame */
	if (skip_vote.requested)
		return;
	/* the host's players vote too (a dedicated server has none) */
	skip_vote.voters = local_player_get_next(NONE) != NONE ? local_player_count() : 0;
	skip_vote.votes = skip_vote_count(skip_vote.voted, skip_vote.voters);
	for (index = 0; index < machine_count; index++)
	{
		long machine_index = machine_indices[index];
		long heard_time = skip_vote.client_heard_times[machine_index];
		long vote_time = skip_vote.client_vote_times[machine_index];
		short players = MAX(1, skip_vote.client_players[machine_index]);

		if (heard_time == NONE || now - heard_time > SKIP_VOTE_HELD_TICKS)
			continue;
		skip_vote.voters += players;
		if (vote_time != NONE && now - vote_time <= SKIP_VOTE_HELD_TICKS)
			skip_vote.votes += skip_vote_count(skip_vote.client_votes[machine_index], players);
	}
	if (skip_vote.votes * 2 > skip_vote.voters)
	{
		error(_error_silent, "co-op: skipping the cutscene (%d of %d voted)", skip_vote.votes, skip_vote.voters);
		skip_vote.requested = TRUE;
		main_skip_cinematic();
	}
}

/* the least speed (squared, world units a tick) of an object the cutscene
camera films when the scripts don't name it */
#define CAMERA_OBJECT_SPEED 0.01f
/* the camera an observer accepts (observer.c) */
#define CAMERA_WORLD_BOUND 5000.0f
#define CAMERA_MINIMUM_FIELD_OF_VIEW 0.001f
#define CAMERA_MAXIMUM_FIELD_OF_VIEW (_pi / 2.0f)

/* Host: the object the cutscene camera films: the nearest vehicle moving
close to it (a camera riding along with a drop pod or a Pelican), else the
one the scripts set it relative to; NONE for a camera on its own. The last
one is kept while it stays close, so the camera doesn't jump between two. */
static long camera_object_get(
	struct observer_result const *camera)
{
	static long filmed = NONE;
	real nearest = CAMERA_OBJECT_DISTANCE * CAMERA_OBJECT_DISTANCE;
	struct object_iterator iterator;
	struct object_datum *object;

	object = object_try_and_get_and_verify_type(filmed, _object_mask_vehicle);
	if (object && distance_squared3d(&camera->position, &object->object.position) < nearest)
		return filmed;
	filmed = NONE;
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		real distance = distance_squared3d(&camera->position, &object->object.position);

		if (distance < nearest && object->object.parent_object_index == NONE &&
			magnitude_squared3d(&object->object.translational_velocity) > CAMERA_OBJECT_SPEED)
		{
			nearest = distance;
			filmed = iterator.index;
		}
	}
	if (filmed != NONE)
		return filmed;
	return object_try_and_get(scripted_camera_object_relative_to()) ? scripted_camera_object_relative_to() : NONE;
}

/* host: the presentation sent to every client this tick */
static void host_presentation(
	struct distributed_coop_presentation *presentation)
{
	struct observer_result const *camera = observer_get_camera(0);
	struct hud_timer_state timer;
	real_rgb_color fade_color;
	boolean fading_out;
	long elapsed;

	csmemset(presentation, 0, sizeof(*presentation));
	SET_FLAG(presentation->flags, _presentation_cinematic_bit, cinematic_in_progress());
	SET_FLAG(presentation->flags, _presentation_letterbox_bit, cinematic_globals->show_letterbox);
	player_effect_port_screen_fade_get(&fade_color, &presentation->fade_ticks, &fading_out,
		&presentation->fade_start_time);
	SET_FLAG(presentation->flags, _presentation_fading_out_bit, fading_out);
	presentation->fade_color[0] = (byte)(PIN(fade_color.red, 0.0f, 1.0f) * 255.0f + 0.5f);
	presentation->fade_color[1] = (byte)(PIN(fade_color.green, 0.0f, 1.0f) * 255.0f + 0.5f);
	presentation->fade_color[2] = (byte)(PIN(fade_color.blue, 0.0f, 1.0f) * 255.0f + 0.5f);
	elapsed = game_time_get() - presentation->fade_start_time;
	presentation->fade_elapsed = (short)PIN(elapsed, 0, SHORT_MAX);
	if (camera)
	{
		presentation->camera_position = camera->position;
		distributed_vector_pack(&camera->forward, DISTRIBUTED_UNIT_SCALE, &presentation->camera_forward);
		distributed_vector_pack(&camera->up, DISTRIBUTED_UNIT_SCALE, &presentation->camera_up);
		presentation->camera_field_of_view =
			(word)PIN(camera->field_of_view * FIELD_OF_VIEW_SCALE + 0.5f, 1, UNSIGNED_SHORT_MAX);
		presentation->camera_object_index = camera_object_get(camera);
		if (presentation->camera_object_index != NONE)
		{
			vector_from_points3d(&object_get(presentation->camera_object_index)->object.position, &camera->position,
				&presentation->camera_object_offset);
		}
	}
	else
		presentation->camera_object_index = NONE;

	presentation->camera_scripted = (byte)(*director_camera_scripted != FALSE);
	presentation->input_disabled = (byte)!player_input_enabled();
	presentation->scripted_shake = (byte)player_effect_port_scripted_active();
	presentation->players_vitality_set = (byte)players_vitality.set;
	presentation->activating_cluster = (short)(objects_get_activating_cluster_index() + 1);
	presentation->players_maximum_body_vitality = players_vitality.maximum_body;
	presentation->players_maximum_shield_vitality = players_vitality.maximum_shield;
	game_allegiance_get_teams(presentation->ally_teams, presentation->friendly_teams);
	SET_FLAG(presentation->flags, _presentation_skippable_bit, skip_vote.offered);
	presentation->skip_votes = (byte)MIN(skip_vote.votes, 255);
	presentation->skip_voters = (byte)MIN(skip_vote.voters, 255);

	SET_FLAG(presentation->flags, _presentation_show_hud_bit, hud_scripted_globals->show_hud);
	SET_FLAG(presentation->flags, _presentation_show_help_text_bit, hud_scripted_globals->show_hud_help_text);
	presentation->unit_hud_flags = hud_unit_port_script_flags();
	presentation->weapon_hud_flags = hud_weapon_port_script_flags();
	hud_messaging_port_timer_get(&timer);
	SET_FLAG(presentation->flags, _presentation_timer_paused_bit, timer.paused);
	SET_FLAG(presentation->flags, _presentation_timer_enabled_bit, timer.enabled);
	presentation->timer_reference_time = timer.reference_time;
	presentation->timer_ticks = timer.ticks;
	presentation->timer_flash_cutoff = timer.flash_cutoff;
	presentation->timer_x = timer.x;
	presentation->timer_y = timer.y;
	presentation->timer_corner = timer.corner;
}

static void client_cinematic_end(
	void)
{
	if (!coop_presentation.cinematic_started)
		return;
	coop_presentation.cinematic_started = FALSE;
	cinematic_stop();
}

/* client with nothing else to watch: moves the camera (position, forward,
up) behind and above the host's eyes, like spectating a teammate. It eases
toward the target so the host looking around doesn't jerk it. Returns
whether the result is a camera the observer can accept. */
static boolean client_watch_host_from_behind(
	real_point3d *position,
	real_vector3d *forward,
	real_vector3d *up)
{
	real_point3d behind;
	real_vector3d level = { forward->i, forward->j, 0.0f };

	if (normalize3d(&level) == 0.0f)
		level = *forward;
	point_from_line3d(position, &level, -WATCH_HOST_DISTANCE, &behind);
	behind.z += WATCH_HOST_HEIGHT;
	if (!coop_presentation.watching_host_valid)
	{
		coop_presentation.watching_host_valid = TRUE;
		coop_presentation.watching_host_position = behind;
		coop_presentation.watching_host_forward = *forward;
	}
	else
	{
		points_interpolate(&coop_presentation.watching_host_position, &behind, WATCH_HOST_FOLLOW,
			&coop_presentation.watching_host_position);
		vectors_interpolate(&coop_presentation.watching_host_forward, forward, WATCH_HOST_FOLLOW,
			&coop_presentation.watching_host_forward);
	}
	if (normalize3d(&coop_presentation.watching_host_forward) == 0.0f)
		return FALSE;
	/* (a wall or ceiling between the host's eyes and the camera: the camera
	comes in front of it, rather than showing the view from inside it) */
	{
		real_vector3d reach;
		struct collision_result collision;
		boolean blocked;

		vector_from_points3d(position, &coop_presentation.watching_host_position, &reach);
		match_assert("port\\linux\\game\\network_coop.c", __LINE__,
			global_current_collision_user_depth < MAXIMUM_COLLISION_USER_STACK_DEPTH);
		global_current_collision_users[global_current_collision_user_depth++] = _collision_user_observer;
		blocked = collision_test_vector(
			FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit),
			position, &reach, NONE, &collision);
		--global_current_collision_user_depth;
		if (blocked)
		{
			real length = magnitude3d(&reach);
			real t = length > WATCH_HOST_WALL_GAP ? collision.t - WATCH_HOST_WALL_GAP / length : 0.0f;

			point_from_line3d(position, &reach, MAX(t, 0.0f), &coop_presentation.watching_host_position);
		}
	}
	*position = coop_presentation.watching_host_position;
	*forward = coop_presentation.watching_host_forward;
	/* World up is not square to a host looking up or down. Rebuild up from
	   the look direction when that pair would fail the camera check. */
	up->i = 0.0f;
	up->j = 0.0f;
	up->k = 1.0f;
	if (!distributed_axes_make_valid(forward, up))
		observer_up_from_forward(forward, up);
	return valid_real_vector3d_axes2(forward, up);
}

/* client: looks through the host's camera, or with its own */
static void client_host_camera_set(
	boolean host_camera)
{
	if (coop_presentation.host_camera == host_camera)
		return;
	coop_presentation.host_camera = host_camera;
	director_script_camera(host_camera);
}

static void client_apply_hud(
	struct distributed_coop_event const *event)
{
	switch (event->type)
	{
	case _coop_hud_help_text:
		hud_scripted_globals->show_hud_help_text = event->frame != 0;
		if (event->value >= 0 && event->value < hud_messaging_port_message_count())
			scripted_hud_set_state_message(event->value);
		break;
	case _coop_hud_objective:
		if (event->value >= 0 && event->value < hud_messaging_port_message_count())
			scripted_hud_set_objective(event->value);
		break;
	case _coop_hud_help_flash:
		scripted_hud_set_flashing_state(event->value != 0);
		break;
	case _coop_hud_messages_clear:
		scripted_hud_messages_clear();
		break;
	case _coop_hud_checkpoint:
		hud_autosave(event->value != 0);
		break;
	default:
		break;
	}
}

static void client_apply_player_effect(
	struct distributed_coop_event const *event)
{
	real const *reals = event->reals;

	switch (event->type)
	{
	case _coop_player_effect_translation:
		/* (the camera's shake, which moves it no further than an observer
		accepts) */
		scripted_player_effect_set_translation(PIN(reals[0], -CAMERA_WORLD_BOUND, CAMERA_WORLD_BOUND),
			PIN(reals[1], -CAMERA_WORLD_BOUND, CAMERA_WORLD_BOUND), PIN(reals[2], -CAMERA_WORLD_BOUND, CAMERA_WORLD_BOUND));
		break;
	case _coop_player_effect_rotation:
		scripted_player_effect_set_rotation(reals[0], reals[1], reals[2]);
		break;
	case _coop_player_effect_start:
		scripted_player_effect_start(PIN(reals[0], 0.0f, 1.0f), PIN(reals[1], 0.0f, 60.0f));
		break;
	case _coop_player_effect_stop:
		scripted_player_effect_stop(PIN(reals[0], 0.0f, 60.0f));
		break;
	default:
		break;
	}
}

static void client_apply_nav_point(
	struct distributed_coop_event const *event)
{
	struct scenario *scenario = global_scenario_get();
	boolean activate = event->value != NONE;
	boolean flag = event->type == _coop_nav_point_team_flag || event->type == _coop_nav_point_unit_flag;
	boolean team = event->type == _coop_nav_point_team_flag || event->type == _coop_nav_point_team_object;
	real offset = event->reals[0];

	if (activate && (event->value < 0 || event->value >= hud_globals->waypoint.arrows.count))
		return;
	if (flag && (event->object_index < 0 || event->object_index >= scenario->cutscene_flags.count))
		return;
	if (team && (event->target < 0 || event->target >= NUMBER_OF_SOLO_CAMPAIGN_TEAMS))
		return;
	if (!team && !object_try_and_get_and_verify_type(event->target, _object_mask_unit))
		return;
	switch (event->type)
	{
	case _coop_nav_point_team_flag:
		if (activate)
			hud_activate_team_nav_point_with_flag(event->value, (short)event->target, (short)event->object_index, offset);
		else
			hud_deactivate_team_nav_point_with_flag((short)event->target, (short)event->object_index);
		break;
	case _coop_nav_point_team_object:
		if (activate)
			hud_activate_team_nav_point_with_object(event->value, (short)event->target, event->object_index, offset);
		else
			hud_deactivate_team_nav_point_with_object((short)event->target, event->object_index);
		break;
	case _coop_nav_point_unit_flag:
		if (activate)
			hud_unit_activate_nav_point_with_flag(event->value, event->target, (short)event->object_index, offset);
		else
			hud_unit_deactivate_nav_point_with_flag(event->target, (short)event->object_index);
		break;
	case _coop_nav_point_unit_object:
		if (activate)
			hud_unit_activate_nav_point_with_object(event->value, event->target, event->object_index, offset);
		else
			hud_unit_deactivate_nav_point_with_object(event->target, event->object_index);
		break;
	default:
		break;
	}
}

static void client_apply_unit_animation(
	struct distributed_coop_event const *event)
{
	if (!distributed_object_index_valid(event->object_index) || !network_objects_client_has(event->object_index) ||
		!object_try_and_get_and_verify_type(event->object_index, _object_mask_unit))
	{
		return;
	}
	if (event->tag_index == NONE)
		unit_stop_custom_animation(event->object_index);
	else if (distributed_graph_animation(event->tag_index, event->value))
		unit_port_play_user_animation(event->object_index, event->tag_index, event->value, event->interpolate, event->frame);
}

static void client_apply_scenery_animation(
	struct distributed_coop_event const *event)
{
	long scenery_index = object_find(event->name_index, event->object_index, event->definition_index,
		_object_mask_scenery);
	struct animation *animation = distributed_graph_animation(event->tag_index, event->value);

	/* scenery animations have no random permutations, so the name finds the same one */
	if (scenery_index != NONE && animation)
		scenery_animation_start_at_frame(scenery_index, event->tag_index, animation->name, event->frame);
}

/* index of the looping sound in client_looping_sounds, or NONE */
static short client_looping_sound_find(
	long definition_index)
{
	short index;

	for (index = 0; index < client_looping_sounds.count; index++)
	{
		if (client_looping_sounds.definition_indices[index] == definition_index)
			return index;
	}
	return NONE;
}

static void client_looping_sound_started(
	long definition_index)
{
	struct looping_sound_definition *definition = looping_sound_definition_get(definition_index);

	if (TEST_FLAG(definition->flags, _looping_sound_fake_impulse_sound_bit) &&
		definition->runtime_scripting_sound_index != NONE &&
		client_looping_sound_find(definition_index) == NONE &&
		client_looping_sounds.count < MAXIMUM_LOOPING_SOUNDS)
	{
		client_looping_sounds.definition_indices[client_looping_sounds.count++] = definition_index;
	}
}

static void client_looping_sound_forget(
	long definition_index)
{
	short index = client_looping_sound_find(definition_index);

	if (index != NONE)
		client_looping_sounds.definition_indices[index] = client_looping_sounds.definition_indices[--client_looping_sounds.count];
}

static void client_apply_sound(
	struct distributed_coop_event const *event)
{
	long object_index = event->object_index != NONE && network_objects_client_has(event->object_index) ?
		event->object_index : NONE;
	real scale = PIN(event->reals[0], 0.0f, 1.0f);

	switch (event->type)
	{
	case _coop_sound_impulse:
		if (distributed_tag_of_group(event->tag_index, SOUND_DEFINITION_TAG))
		{
			scripted_sound_new(event->tag_index, object_index, scale);
			client_script_sounds.definition_indices[client_script_sounds.next] = event->tag_index;
			client_script_sounds.next = (short)((client_script_sounds.next + 1) % CLIENT_SCRIPT_SOUND_COUNT);
		}
		break;
	case _coop_sound_looping_start:
		/* a resent sound that is already playing here is left alone, and so
		is one that has played out here (client_looping_sounds) */
		if (distributed_tag_of_group(event->tag_index, LOOPING_SOUND_DEFINITION_TAG) &&
			looping_sound_definition_get(event->tag_index)->runtime_scripting_sound_index == NONE &&
			client_looping_sound_find(event->tag_index) == NONE)
		{
			scripted_looping_sound_start(event->tag_index, object_index, scale);
			client_looping_sound_started(event->tag_index);
		}
		break;
	case _coop_sound_looping_stop:
		if (distributed_tag_of_group(event->tag_index, LOOPING_SOUND_DEFINITION_TAG))
		{
			client_looping_sound_forget(event->tag_index);
			scripted_looping_sound_stop(event->tag_index);
		}
		break;
	default:
		break;
	}
}

static void client_apply_effect(
	struct distributed_coop_event const *event)
{
	long object_index;
	struct object_datum *object;
	struct model *model;

	if (!distributed_tag_of_group(event->tag_index, EFFECT_DEFINITION_TAG))
		return;
	if (event->type == _coop_effect_at_flag)
	{
		if (event->value >= 0 && event->value < global_scenario_get()->cutscene_flags.count)
			hs_effect_new(event->tag_index, event->value);
		return;
	}
	object_index = object_find(event->name_index, event->object_index, event->definition_index, _object_mask_all);
	object = object_index != NONE ? object_get(object_index) : NULL;
	model = object && object_definition_get(object->definition_index)->object.model.index != NONE ?
		model_definition_get(object_definition_get(object->definition_index)->object.model.index) : NULL;
	if (model && event->value >= 0 && event->value < model->markers.count)
	{
		hs_effect_new_from_object_marker(event->tag_index, object_index,
			TAG_BLOCK_GET_ELEMENT(&model->markers, event->value, struct model_marker)->name);
	}
}

/* the name of a marker of the object's model by its index there; "" (the
object's origin) for NONE or one it lacks */
static char const *object_marker_name(
	long object_index,
	short marker_index)
{
	long model_index = object_definition_get(object_get(object_index)->definition_index)->object.model.index;
	struct model *model = model_index != NONE ? model_definition_get(model_index) : NULL;

	if (!model || marker_index < 0 || marker_index >= model->markers.count)
		return "";
	return TAG_BLOCK_GET_ELEMENT(&model->markers, marker_index, struct model_marker)->name;
}

/* the index of a marker of the object's model by its name, NONE for "" or
one it lacks */
static short object_marker_index(
	long object_index,
	char const *marker_name)
{
	long model_index = object_definition_get(object_get(object_index)->definition_index)->object.model.index;

	return model_index != NONE && marker_name && marker_name[0] ? model_find_marker(model_index, marker_name) : NONE;
}

/* An attach or a detach. The parent is object_index, name_index and
definition_index; the child is target, with its definition in tag_index and
its name index in reals[0]; value and frame are the parent's and the child's
markers. */
static void client_apply_attach(
	struct distributed_coop_event const *event)
{
	long parent_index = object_find(event->name_index, event->object_index, event->definition_index, _object_mask_all);
	long child_index = object_find((short)PIN(event->reals[0], -1.0f, 32767.0f), event->target, event->tag_index,
		_object_mask_all);
	long ancestor_index;

	if (parent_index == NONE || child_index == NONE || parent_index == child_index)
		return;
	/* a resent attach this machine already has */
	if (event->type == _coop_attach && object_get(child_index)->object.parent_object_index == parent_index)
		return;
	/* (not to one of its own children, which objects.c cannot do: copies
	of the hierarchy that differ here, or a host's mistake) */
	for (ancestor_index = object_get(parent_index)->object.parent_object_index; event->type == _coop_attach &&
		ancestor_index != NONE; ancestor_index = object_get(ancestor_index)->object.parent_object_index)
	{
		if (ancestor_index == child_index)
			return;
	}
	if (event->type == _coop_detach)
		objects_scripting_detach(parent_index, child_index);
	else
	{
		struct object_datum *child = object_get(child_index);

		/* (a child this machine holds off the map: an item an inventory here
		named carried, taken off the map and hidden. Resent to a client that
		joined after the script attached it, it asserted. One in a unit's
		inventory here is left to that unit's next inventory; any other is
		put back on the map, seen, and attached) */
		if (child->object.parent_object_index == NONE &&
			!TEST_FLAG(child->object.flags, _object_connected_to_map_bit))
		{
			if (TEST_FLAG(_object_mask_item, child->object.type) &&
				TEST_FLAG(item_get(child_index)->item.flags, _item_attached_to_unit_bit))
			{
				return;
			}
			object_reconnect_to_map(child_index, NULL);
			object_set_visibility(child_index, TRUE);
		}
		objects_scripting_attach(parent_index, object_marker_name(parent_index, event->value), child_index,
			object_marker_name(child_index, event->frame));
	}
}

/* client: the cutscene was skipped, so the dialogue it started stops (the
host's went with its revert; its music stops through host_send_looping_sounds) */
static void client_stop_script_sounds(
	void)
{
	short index;

	for (index = 0; index < CLIENT_SCRIPT_SOUND_COUNT; index++)
	{
		long definition_index = client_script_sounds.definition_indices[index];

		if (definition_index != NONE && distributed_tag_of_group(definition_index, SOUND_DEFINITION_TAG))
			sound_stop_impulse(sound_definition_get(definition_index)->scripting_sound_index);
		client_script_sounds.definition_indices[index] = NONE;
	}
}

static void client_apply_event(
	struct distributed_coop_event const *event)
{
	switch (event->kind)
	{
	case _coop_event_sound:
		client_apply_sound(event);
		break;
	case _coop_event_title:
		if (event->value >= 0 && event->value < global_scenario_get()->cutscene_chapter_titles.count)
			cinematic_set_title_delayed(event->value, PIN(event->reals[0], 0.0f, 60.0f));
		break;
	case _coop_event_hud:
		client_apply_hud(event);
		break;
	case _coop_event_player_effect:
		client_apply_player_effect(event);
		break;
	case _coop_event_nav_point:
		client_apply_nav_point(event);
		break;
	case _coop_event_unit_animation:
		client_apply_unit_animation(event);
		break;
	case _coop_event_scenery_animation:
		client_apply_scenery_animation(event);
		break;
	case _coop_event_effect:
		client_apply_effect(event);
		break;
	case _coop_event_attach:
		client_apply_attach(event);
		break;
	case _coop_event_reverted:
		client_stop_script_sounds();
		HALO2(if (halo2_mode_active()) { void network_objects_h2_reverted(void); network_objects_h2_reverted(); })
		break;
	case _coop_event_surface_broken:
		if (event->frame == global_structure_bsp_index)
		{
			real_point3d epicenter = { event->reals[0], event->reals[1], event->reals[2] };

			HALO2(if (!(event->type == 1 && h2_glass_net_set_broken(event->value)))) breakable_surface_port_break(event->value, &epicenter);
		}
		break;
	case _coop_event_unit_open:
		if (distributed_object_index_valid(event->object_index) && network_objects_client_has(event->object_index) &&
			object_try_and_get_and_verify_type(event->object_index, _object_mask_unit))
		{
			if (event->value)
				unit_open(event->object_index);
			else
				unit_close(event->object_index);
		}
		break;
	default:
		break;
	}
}

/* client: the HUD settings in the host's presentation */
static void client_apply_hud_state(
	struct distributed_coop_presentation const *presentation)
{
	struct hud_timer_state timer;

	hud_scripted_globals->show_hud = TEST_FLAG(presentation->flags, _presentation_show_hud_bit);
	hud_scripted_globals->show_hud_help_text = TEST_FLAG(presentation->flags, _presentation_show_help_text_bit);
	hud_unit_port_set_script_flags(presentation->unit_hud_flags);
	hud_weapon_port_set_script_flags(presentation->weapon_hud_flags);
	timer.reference_time = presentation->timer_reference_time;
	timer.ticks = presentation->timer_ticks;
	timer.flash_cutoff = presentation->timer_flash_cutoff;
	timer.x = presentation->timer_x;
	timer.y = presentation->timer_y;
	timer.corner = presentation->timer_corner;
	timer.paused = TEST_FLAG(presentation->flags, _presentation_timer_paused_bit);
	timer.enabled = TEST_FLAG(presentation->flags, _presentation_timer_enabled_bit);
	hud_messaging_port_timer_set(&timer);
}

/* the players in the game */
static short coop_player_count(
	void)
{
	struct data_iterator iterator;
	short count = 0;

	data_iterator_new(&iterator, player_data);
	while (data_iterator_next(&iterator))
		count++;

	return count;
}

static boolean tag_name_has(
	long definition_index,
	char const *text)
{
	return definition_index != NONE && strstr(tag_get_name(definition_index), text) != NULL;
}

/* each tick: every player's unit at the players' maximum vitality. The
host's own units get their current vitality full, as the scripts' set does;
a client's follows the host's damage states. */
static void players_vitality_keep(
	void)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!players_vitality.set)
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit = object_try_and_get(player->unit_index);

		if (!unit || (unit->object.maximum_body_vitality == players_vitality.maximum_body &&
			unit->object.maximum_shield_vitality == players_vitality.maximum_shield))
		{
			continue;
		}
		if (coop_host())
			object_initialize_vitality(player->unit_index, &players_vitality.maximum_body, &players_vitality.maximum_shield);
		else
		{
			unit->object.maximum_body_vitality = players_vitality.maximum_body;
			unit->object.maximum_shield_vitality = players_vitality.maximum_shield;
		}
	}
}

/* ---------- public code */

void network_coop_new_game(
	void)
{
	csmemset(&coop_presentation, 0, sizeof(coop_presentation));
	csmemset(&coop_events, 0, sizeof(coop_events));
#ifndef HALO_CONSOLE_COOP_HEAP
	csmemset(&host_devices, 0, sizeof(host_devices));
#endif
	csmemset(&client_devices, 0, sizeof(client_devices));
	csmemset(client_names_differing, 0, sizeof(client_names_differing));
	csmemset(client_script_sounds.definition_indices, NONE, sizeof(client_script_sounds.definition_indices));
#ifdef HALO_CONSOLE_COOP_HEAP
	/* (taken again, cleared, by a co-op host's first tick) */
	host_tables_give_back();
#else
	csmemset(host_sent_transforms, 0, sizeof(host_sent_transforms));
	csmemset(host_sent_looks, 0, sizeof(host_sent_looks));
	csmemset(host_sent_devices, 0, sizeof(host_sent_devices));
#endif
	csmemset(host_player_structure_bsps, NONE, sizeof(host_player_structure_bsps));
	csmemset(&host_sent_screen_effect, 0, sizeof(host_sent_screen_effect));
	csmemset(&host_resend, 0, sizeof(host_resend));
	csmemset(&players_vitality, 0, sizeof(players_vitality));
	host_attachment_count = 0;
	host_looping_sound_count = 0;
	client_looping_sounds.count = 0;
	host_hud_state.objective = NONE;
	host_hud_state.team.count = 0;
	host_hud_state.unit_count = 0;
	host_hud_state.refreshing = FALSE;
	host_hud_state.refresh_pending = FALSE;
	skip_vote_clear();
	skip_vote.offered = FALSE;
	skip_vote.voters = 0;
	skip_vote.cooldown_until = 0;
	skip_vote.skip_save_written = FALSE;
	coop_enemies_new_game();
	coop_spectate_reset();
}

/* (a client of a layout with a checkpoint epoch: network_distributed.c) the
host's newer epoch: its script sounds stopped, its cinematic ended (and the
host's camera with it), and the presentation, events, devices, names,
resends, BSPs and skip vote as at a game's start */
void network_coop_checkpoint_reset(
	void)
{
	if (game_connection() != _game_connection_network_client)
		return;
	client_stop_script_sounds();
	client_cinematic_end();
	/* (the host's camera is given back to the director before the record
	of it is cleared: else the director stays scripted, held at the
	cutscene's last shot, and the next "own camera" changes nothing) */
	client_host_camera_set(FALSE);
	coop_spectate_reset();
	csmemset(&coop_presentation, 0, sizeof(coop_presentation));
	csmemset(&coop_events, 0, sizeof(coop_events));
	csmemset(&client_devices, 0, sizeof(client_devices));
	csmemset(client_names_differing, 0, sizeof(client_names_differing));
	csmemset(&host_resend, 0, sizeof(host_resend));
	csmemset(host_player_structure_bsps, NONE, sizeof(host_player_structure_bsps));
	skip_vote_clear();
	skip_vote.offered = FALSE;
	skip_vote.voters = 0;
}

/* A network game on a campaign scenario with no game engine. Checking the
scenario matters: the main menu's scene keeps running while a network game
is set up, also with no game engine, and it is not co-op. */
boolean network_coop_active(
	void)
{
	short connection = game_connection();

	return (connection == _game_connection_network_server || connection == _game_connection_network_client) &&
		global_scenario && global_scenario->type == _scenario_type_solo && !game_engine_running();
}

boolean network_coop_player_collisions(
	void)
{
	struct network_game *game;

	if (!network_coop_active() || !(game = network_game_get_game()))
		return TRUE;
	return !TEST_FLAG(game->cooperative_flags, _network_game_cooperative_no_player_collisions_bit);
}

boolean network_coop_devices_remote(
	void)
{
	return coop_client() HALO2(|| h2_versus_devices_client());
}

/* units.c: a vehicle left the vehicle carrying it. When a Pelican drops a
Warthog in a larger game, the host drops more beside it, so every player has
a ride: one Warthog for every four players, at most five. They go side by
side, alternately left and right, each only where no wall stands between it
and the first, and reach the clients as any vehicle does. */
void network_coop_vehicle_dropped(
	long vehicle_index,
	long carrier_index)
{
	struct object_datum const *vehicle = object_get(vehicle_index);
	short wanted = (short)MIN((coop_player_count() + PLAYERS_PER_DROPPED_VEHICLE - 1) / PLAYERS_PER_DROPPED_VEHICLE,
		MAXIMUM_DROPPED_VEHICLES) - 1;
	real_vector3d left;
	short spot, placed = 0;

	if (!coop_host() || wanted <= 0 || !tag_name_has(vehicle->definition_index, "warthog") ||
		!tag_name_has(object_get(carrier_index)->definition_index, "pelican"))
	{
		return;
	}
	cross_product3d(&vehicle->object.up, &vehicle->object.forward, &left);
	for (spot = 1; spot <= 2 * MAXIMUM_DROPPED_VEHICLES && placed < wanted; spot++)
	{
		/* (1.5 world units apart: a Warthog's width and a gap) */
		real distance = 1.5f * ((spot + 1) / 2) * (spot % 2 ? 1.0f : -1.0f);
		struct object_placement_data data;
		struct collision_result collision;
		real_vector3d offset;

		scale_vector3d(&left, distance, &offset);
		if (collision_test_vector(FLAG(_collision_test_structure_bit), &vehicle->object.position, &offset, NONE,
			&collision))
		{
			continue;
		}
		object_placement_data_new(&data, vehicle->definition_index, NONE);
		point_from_line3d(&vehicle->object.position, &offset, 1.0f, &data.position);
		data.forward = vehicle->object.forward;
		data.up = vehicle->object.up;
		data.translational_velocity = vehicle->object.translational_velocity;
		if (object_new(&data) != NONE)
			placed++;
	}
	error(_error_silent, "co-op: a Pelican dropped %d more Warthogs for %d players", placed, coop_player_count());
}

/* unit_scripting_commands.c: the scripts set a unit's maximum (maximum
TRUE) or current vitality. Campaign scripts name only player0 for what
every player should have, so in co-op a player's is set on every player's
unit, and a maximum is kept for those spawned later and sent to the
clients. FALSE if the unit isn't a co-op player's, for the caller to set. */
boolean network_coop_set_players_vitality(
	long unit_index,
	boolean maximum,
	real body,
	real shield)
{
	struct data_iterator iterator;
	struct player_datum *player;

	if (!coop_host() || player_index_from_unit_index(unit_index) == NONE)
		return FALSE;
	if (maximum)
	{
		players_vitality.set = TRUE;
		players_vitality.maximum_body = body;
		players_vitality.maximum_shield = shield;
	}
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum *unit = object_try_and_get(player->unit_index);

		if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			continue;
		if (maximum)
			object_initialize_vitality(player->unit_index, &body, &shield);
		else
			unit_scripting_set_current_vitality_of(player->unit_index, body, shield);
	}
	return TRUE;
}

void network_coop_note_device_snap(
	short group_index)
{
	if ((coop_host() HALO2(|| h2_versus_devices_host())) && group_index >= 0 && group_index < MAXIMUM_DEVICE_GROUPS)
	{
#ifdef HALO_CONSOLE_COOP_HEAP
		if (!host_tables_take())
			return;
#endif
		host_devices.snap_counts[group_index]++;
	}
}

/* index of the looping sound in host_looping_sounds, or NONE */
static short host_looping_sound_find(
	long definition_index)
{
	short index;

	for (index = 0; index < host_looping_sound_count; index++)
	{
		if (host_looping_sounds[index].definition_index == definition_index)
			return index;
	}
	return NONE;
}

/* the longest a sound of a looping sound's track can play, in
milliseconds (0 for none), capped */
static long play_once_part_milliseconds(
	struct tag_reference const *reference)
{
	if (reference->index == NONE)
		return 0;
	return PIN(sound_definition_get(reference->index)->longest_permutation_length, 0,
		MAXIMUM_PLAY_ONCE_PART_MILLISECONDS);
}

/* the most ticks a looping sound that plays once (a fake impulse one: a
cutscene's music or dialogue) can take: of its tracks, which play together,
the longest start, plus the longer loop, plus the longer stop. 0 for a
sound that loops, or has no length */
static long play_once_ticks(
	long definition_index)
{
	struct looping_sound_definition *definition = looping_sound_definition_get(definition_index);
	long longest = 0;
	short track_index;

	if (!TEST_FLAG(definition->flags, _looping_sound_fake_impulse_sound_bit))
		return 0;
	for (track_index = 0; track_index < definition->tracks.count; track_index++)
	{
		struct looping_sound_track *track =
			TAG_BLOCK_GET_ELEMENT(&definition->tracks, track_index, struct looping_sound_track);
		long length = play_once_part_milliseconds(&track->start_sound) +
			MAX(play_once_part_milliseconds(&track->loop_sound), play_once_part_milliseconds(&track->alternate_loop_sound)) +
			MAX(play_once_part_milliseconds(&track->stop_sound), play_once_part_milliseconds(&track->alternate_stop_sound));

		longest = MAX(longest, length);
	}
	return longest * TICKS_PER_SECOND / 1000;
}

/* whether this host plays no sound, so a play-once sound never ends here
on its own (the dedicated server) */
static boolean host_plays_no_sound(
	void)
{
#ifdef HALO_GAME_BROWSER
	boolean dedicated_server_active(void);

	if (dedicated_server_active())
		return TRUE;
#endif
	return debug_no_drawing;
}

/* host, each tick: a looping sound that stopped without the scripts
stopping it (it ended, or a skipped cutscene's revert took it) is stopped on
the clients too; the rest are started again with the resent state. Where no
sound plays, a play-once sound is stopped as the scripts' stop would, once
it has played for its length and a margin; it isn't resent in the margin,
when the clients' copies may have ended */
static void host_send_looping_sounds(
	void)
{
	short index = 0;

	while (index < host_looping_sound_count)
	{
		long definition_index = host_looping_sounds[index].definition_index;
		long play_once = host_looping_sounds[index].play_once_ticks;
		struct distributed_coop_event *event;

		if (looping_sound_definition_get(definition_index)->runtime_scripting_sound_index == NONE)
		{
			if ((event = event_new(_coop_event_sound)) != NULL)
			{
				event->type = _coop_sound_looping_stop;
				event->tag_index = definition_index;
			}
			host_looping_sounds[index] = host_looping_sounds[--host_looping_sound_count];
			continue;
		}
		if (play_once > 0 && host_plays_no_sound())
		{
			long played = game_time_get() - host_looping_sounds[index].start_time;

			if (played >= play_once + PLAY_ONCE_END_MARGIN_TICKS)
			{
				short count = host_looping_sound_count;

				/* (its stop goes to the clients, and takes it out of the
				list: network_coop_note_sound) */
				scripted_looping_sound_stop(definition_index);
				if (host_looping_sound_count == count)
					host_looping_sounds[index] = host_looping_sounds[--host_looping_sound_count];
				continue;
			}
			if (played >= play_once)
			{
				index++;
				continue;
			}
		}
		if (host_resend.refresh && (event = event_new(_coop_event_sound)) != NULL)
		{
			event->type = _coop_sound_looping_start;
			event->tag_index = definition_index;
			event->object_index = host_looping_sounds[index].object_index;
			event->reals[0] = host_looping_sounds[index].scale;
		}
		index++;
	}
}

void network_coop_note_sound(
	short kind,
	long definition_index,
	long object_index,
	real scale)
{
	struct distributed_coop_event *event = event_new(_coop_event_sound);
	short index;

	if (!event)
		return;
	event->type = (byte)kind;
	event->tag_index = definition_index;
	event->object_index = object_index;
	event->reals[0] = scale;

	index = host_looping_sound_find(definition_index);
	if (kind == _coop_sound_looping_stop && index != NONE)
	{
		host_looping_sounds[index] = host_looping_sounds[--host_looping_sound_count];
	}
	else if (kind == _coop_sound_looping_start)
	{
		if (index == NONE && host_looping_sound_count < MAXIMUM_LOOPING_SOUNDS)
			index = host_looping_sound_count++;
		if (index != NONE)
		{
			host_looping_sounds[index].definition_index = definition_index;
			host_looping_sounds[index].object_index = object_index;
			host_looping_sounds[index].scale = scale;
			host_looping_sounds[index].start_time = game_time_get();
			host_looping_sounds[index].play_once_ticks = play_once_ticks(definition_index);
		}
	}
}

void network_coop_note_title(
	short title_index,
	real delay)
{
	struct distributed_coop_event *event = event_new(_coop_event_title);

	if (!event)
		return;
	event->value = title_index;
	event->reals[0] = delay;
}

void network_coop_note_hud(
	short kind,
	short value)
{
	struct distributed_coop_event *event = event_new(_coop_event_hud);

	if (!event)
		return;
	event->type = (byte)kind;
	event->value = value;
	/* (help text shows only while the scripts show it; the presentation
	saying so comes a little after the event, so the event carries it) */
	event->frame = (short)hud_scripted_globals->show_hud_help_text;
	if (kind == _coop_hud_objective)
		host_hud_state.objective = value;
}

void network_coop_note_player_effect(
	short kind,
	real a,
	real b,
	real c)
{
	struct distributed_coop_event *event = event_new(_coop_event_player_effect);

	if (!event)
		return;
	event->type = (byte)kind;
	event->reals[0] = a;
	event->reals[1] = b;
	event->reals[2] = c;
}

static void send_nav_point(
	short kind,
	short nav_index,
	long target,
	long marker,
	real vertical_offset)
{
	struct distributed_coop_event *event = event_new(_coop_event_nav_point);

	if (!event)
		return;
	event->type = (byte)kind;
	event->value = nav_index;
	event->target = target;
	event->object_index = marker;
	event->reals[0] = vertical_offset;
}

/* host: whether a nav point is on an object that is gone or dead, which a
player's HUD drops (hud_update_nav_point_local_player). It is kept, not
forgotten: the list is outside the checkpoint, and a revert brings the
object back with the script that marked it already past. */
static boolean host_nav_point_object_dead(
	struct host_nav_point const *nav_point)
{
	struct object_datum *object;

	if (nav_point->flag)
		return FALSE;
	object = object_try_and_get(nav_point->reference);

	return !object || TEST_FLAG(object->object.damage_flags, _object_dead_bit);
}

/* host: a list's nav point for a flag or an object (and a team, NONE for
any), NONE for none */
static short host_nav_point_find(
	struct host_nav_point_list const *list,
	boolean flag,
	long reference,
	short team_index)
{
	short index;

	for (index = 0; index < list->count; index++)
	{
		struct host_nav_point const *nav_point = &list->nav_points[index];

		if (nav_point->flag == flag && nav_point->reference == reference &&
			(team_index == NONE || nav_point->team_index == team_index))
		{
			return index;
		}
	}
	return NONE;
}

/* host: a nav point set in a list, or (nav index NONE) taken off it. A full
list makes room with one on a dead object; with none, the new one isn't
kept (it was sent all the same). */
static void host_nav_point_set(
	struct host_nav_point_list *list,
	struct host_nav_point const *nav_point)
{
	short index = host_nav_point_find(list, nav_point->flag, nav_point->reference, nav_point->team_index);

	if (nav_point->nav_index == NONE)
	{
		if (index != NONE)
			list->nav_points[index] = list->nav_points[--list->count];
		return;
	}
	if (index == NONE)
	{
		if (list->count < MAXIMUM_NAV_POINTS)
		{
			index = list->count++;
		}
		else
		{
			for (index = 0; index < list->count && !host_nav_point_object_dead(&list->nav_points[index]); index++)
			{
			}
			if (index == list->count)
				return;
		}
	}
	list->nav_points[index] = *nav_point;
}

/* host: whether a unit with a list of its own is dead or gone */
static boolean host_nav_point_unit_gone(
	short unit)
{
	struct object_datum *object = object_try_and_get(host_hud_state.units[unit].unit_index);

	return !object || TEST_FLAG(object->object.damage_flags, _object_dead_bit);
}

/* host: the units dead or gone give their lists up (not while a refresh
walks them) */
static void host_nav_point_units_forget(
	void)
{
	short unit;

	if (host_hud_state.refreshing)
		return;
	for (unit = 0; unit < host_hud_state.unit_count; )
	{
		if (host_nav_point_unit_gone(unit))
			host_hud_state.units[unit] = host_hud_state.units[--host_hud_state.unit_count];
		else
			unit++;
	}
}

/* host: a unit's own list, made from its team's the first time a script
names it; NONE for a unit that is no player's (no HUD shows it) or no
room */
static short host_nav_point_unit(
	long unit_index)
{
	long player_index = player_index_from_unit_index(unit_index);
	short team_index;
	short unit;
	short index;

	for (unit = 0; unit < host_hud_state.unit_count; unit++)
	{
		if (host_hud_state.units[unit].unit_index == unit_index)
			return unit;
	}
	if (player_index == NONE)
		return NONE;
	host_nav_point_units_forget();
	if (host_hud_state.unit_count == MAXIMUM_NAV_POINT_UNITS)
		return NONE;
	team_index = player_get(player_index)->team_index;
	unit = host_hud_state.unit_count++;
	host_hud_state.units[unit].unit_index = unit_index;
	host_hud_state.units[unit].team_index = team_index;
	host_hud_state.units[unit].list.count = 0;
	for (index = 0; index < host_hud_state.team.count; index++)
	{
		if (host_hud_state.team.nav_points[index].team_index == team_index)
			host_nav_point_set(&host_hud_state.units[unit].list, &host_hud_state.team.nav_points[index]);
	}
	return unit;
}

void network_coop_note_nav_point(
	short kind,
	short nav_index,
	long target,
	long marker,
	real vertical_offset)
{
	struct host_nav_point nav_point;
	short unit;

	if (!coop_host())
		return;
	send_nav_point(kind, nav_index, target, marker, vertical_offset);
	nav_point.flag = kind == _coop_nav_point_team_flag || kind == _coop_nav_point_unit_flag;
	nav_point.nav_index = nav_index;
	nav_point.reference = marker;
	nav_point.vertical_offset = vertical_offset;
	if (kind == _coop_nav_point_team_flag || kind == _coop_nav_point_team_object)
	{
		nav_point.team_index = (short)target;
		host_nav_point_set(&host_hud_state.team, &nav_point);
		/* (the last change is every unit's of the team) */
		for (unit = 0; unit < host_hud_state.unit_count; unit++)
		{
			if (host_hud_state.units[unit].team_index == nav_point.team_index)
				host_nav_point_set(&host_hud_state.units[unit].list, &nav_point);
		}
	}
	else if ((unit = host_nav_point_unit(target)) != NONE)
	{
		nav_point.team_index = host_hud_state.units[unit].team_index;
		host_nav_point_set(&host_hud_state.units[unit].list, &nav_point);
	}
}

/* host: a unit's nav point sent to it (or, with nav_point NULL, the one for
the team's taken off it) */
static void host_send_unit_nav_point(
	short unit,
	struct host_nav_point const *nav_point,
	struct host_nav_point const *team_nav_point)
{
	struct host_nav_point const *of = nav_point ? nav_point : team_nav_point;

	send_nav_point(of->flag ? _coop_nav_point_unit_flag : _coop_nav_point_unit_object,
		nav_point ? nav_point->nav_index : NONE, host_hud_state.units[unit].unit_index, of->reference,
		nav_point ? nav_point->vertical_offset : 0.0f);
}

/* host: a team's nav point and what each unit with its own list has
differently for it; how many sends (only counted unless send) */
static short host_send_team_nav_point(
	short index,
	boolean send)
{
	struct host_nav_point const *nav_point = &host_hud_state.team.nav_points[index];
	short count = 0;
	short unit;

	/* (not one on a dead object: a script rarely takes one off a dead
	enemy, and resent, it flashed up on every client until the client
	dropped it again) */
	if (host_nav_point_object_dead(nav_point))
		return 0;
	if (send)
	{
		send_nav_point(nav_point->flag ? _coop_nav_point_team_flag : _coop_nav_point_team_object,
			nav_point->nav_index, nav_point->team_index, nav_point->reference, nav_point->vertical_offset);
	}
	count++;
	for (unit = 0; unit < host_hud_state.unit_count; unit++)
	{
		struct host_nav_point_list const *list = &host_hud_state.units[unit].list;
		short own;

		if (host_hud_state.units[unit].team_index != nav_point->team_index)
			continue;
		own = host_nav_point_find(list, nav_point->flag, nav_point->reference, NONE);
		if (own != NONE && list->nav_points[own].nav_index == nav_point->nav_index &&
			list->nav_points[own].vertical_offset == nav_point->vertical_offset)
		{
			continue;
		}
		if (send)
			host_send_unit_nav_point(unit, own != NONE ? &list->nav_points[own] : NULL, nav_point);
		count++;
	}
	return count;
}

/* host: the active nav points again (host_resend), and the objective to a
machine that joined (it shows on screen when it comes, so not more often) */
static void host_send_hud_state(
	void)
{
	short sent = 0;

	if (host_resend.refresh)
	{
		if (host_resend.joined && host_hud_state.objective != NONE)
		{
			struct distributed_coop_event *event = event_new(_coop_event_hud);

			if (event)
			{
				event->type = _coop_hud_objective;
				event->value = host_hud_state.objective;
			}
		}
		if (host_hud_state.refreshing)
		{
			host_hud_state.refresh_pending = TRUE;
		}
		else
		{
			host_nav_point_units_forget();
			host_hud_state.refreshing = TRUE;
			host_hud_state.next_team = 0;
			host_hud_state.next_unit = 0;
			host_hud_state.next_unit_entry = 0;
		}
	}
	if (!host_hud_state.refreshing)
		return;
	/* (a team's nav point goes with its units' differences, not split) */
	while (host_hud_state.next_team < host_hud_state.team.count)
	{
		short count = host_send_team_nav_point(host_hud_state.next_team, FALSE);

		if (sent && sent + count > NAV_POINT_SENDS_PER_TICK)
			return;
		sent += host_send_team_nav_point(host_hud_state.next_team, TRUE);
		host_hud_state.next_team++;
	}
	while (host_hud_state.next_unit < host_hud_state.unit_count)
	{
		short unit = host_hud_state.next_unit;
		struct host_nav_point_list const *list = &host_hud_state.units[unit].list;

		while (host_hud_state.next_unit_entry < list->count)
		{
			struct host_nav_point const *nav_point = &list->nav_points[host_hud_state.next_unit_entry];

			if (!host_nav_point_object_dead(nav_point) &&
				host_nav_point_find(&host_hud_state.team, nav_point->flag, nav_point->reference,
					host_hud_state.units[unit].team_index) == NONE)
			{
				if (sent >= NAV_POINT_SENDS_PER_TICK)
					return;
				host_send_unit_nav_point(unit, nav_point, NULL);
				sent++;
			}
			host_hud_state.next_unit_entry++;
		}
		host_hud_state.next_unit++;
		host_hud_state.next_unit_entry = 0;
	}
	host_hud_state.refreshing = FALSE;
	if (host_hud_state.refresh_pending)
	{
		/* (the next starts on the next tick) */
		host_hud_state.refresh_pending = FALSE;
		host_nav_point_units_forget();
		host_hud_state.refreshing = TRUE;
		host_hud_state.next_team = 0;
		host_hud_state.next_unit = 0;
		host_hud_state.next_unit_entry = 0;
	}
}

void network_coop_note_unit_animation(
	long unit_index,
	long animation_graph_index,
	short animation_index,
	boolean interpolate)
{
	struct distributed_coop_event *event = event_new(_coop_event_unit_animation);

	if (!event)
		return;
	event->object_index = unit_index;
	event->tag_index = animation_graph_index;
	event->value = animation_index;
	event->interpolate = (byte)interpolate;
}

void network_coop_note_unit_open(
	long unit_index,
	boolean open)
{
	struct distributed_coop_event *event = event_new(_coop_event_unit_open);

	if (!event)
		return;
	event->object_index = unit_index;
	event->value = (short)open;
}

/* unit_custom_animation_at_frame starts the animation and then sets the
frame in the same call, so the start is still queued and unsent: the frame
goes into it */
void network_coop_note_unit_animation_frame(
	long unit_index,
	short frame_index)
{
	short index;

	if (!coop_host())
		return;
	for (index = coop_events.count - 1; index >= 0; index--)
	{
		struct distributed_coop_event *event = &coop_events.events[index];

		if (event->kind == _coop_event_unit_animation && event->object_index == unit_index)
		{
			if (coop_events.sends[index] == 0)
				event->frame = frame_index;
			return;
		}
	}
}

void network_coop_note_scenery_animation(
	long object_index,
	long animation_graph_index,
	short animation_index,
	short frame_index)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct distributed_coop_event *event;

	if (!object || !(event = event_new(_coop_event_scenery_animation)))
		return;
	event->object_index = object_index;
	event->name_index = object->object.name_index;
	event->definition_index = object->definition_index;
	event->tag_index = animation_graph_index;
	event->value = animation_index;
	event->frame = frame_index;
}

/* An attach (with the markers' indexes) or a detach (NONE markers). */
static void send_attach(
	byte type,
	long parent_index,
	short parent_marker_index,
	long child_index,
	short child_marker_index)
{
	struct object_datum *parent = object_try_and_get(parent_index);
	struct object_datum *child = object_try_and_get(child_index);
	struct distributed_coop_event *event;

	if (!parent || !child || !(event = event_new(_coop_event_attach)))
		return;
	event->type = type;
	event->object_index = parent_index;
	event->name_index = parent->object.name_index;
	event->definition_index = parent->definition_index;
	event->target = child_index;
	event->tag_index = child->definition_index;
	event->reals[0] = child->object.name_index;
	event->value = parent_marker_index;
	event->frame = child_marker_index;
}

/* the child's attachment in host_attachments, or NONE */
static short host_attachment_find(
	long child_index)
{
	short index;

	for (index = 0; index < host_attachment_count; index++)
	{
		if (host_attachments[index].child_index == child_index)
			return index;
	}
	return NONE;
}

static void host_send_attachments(
	void)
{
	short index = 0;

	if (!host_resend.refresh)
		return;
	while (index < host_attachment_count)
	{
		struct object_datum *child = object_try_and_get(host_attachments[index].child_index);

		/* the child is gone or has a new parent: forget it */
		if (!child || child->object.parent_object_index != host_attachments[index].parent_index)
		{
			host_attachments[index] = host_attachments[--host_attachment_count];
			continue;
		}
		send_attach(_coop_attach, host_attachments[index].parent_index, host_attachments[index].parent_marker_index,
			host_attachments[index].child_index, host_attachments[index].child_marker_index);
		index++;
	}
}

void network_coop_note_attach(
	long parent_index,
	char const *parent_marker_name,
	long child_index,
	char const *child_marker_name)
{
	short parent_marker_index, child_marker_index;
	short index;

	if (!coop_host() || !object_try_and_get(parent_index) || !object_try_and_get(child_index))
		return;
	parent_marker_index = object_marker_index(parent_index, parent_marker_name);
	child_marker_index = object_marker_index(child_index, child_marker_name);
	send_attach(_coop_attach, parent_index, parent_marker_index, child_index, child_marker_index);

	index = host_attachment_find(child_index);
	if (index == NONE)
	{
		if (host_attachment_count == MAXIMUM_ATTACHMENTS)
			return;
		index = host_attachment_count++;
	}
	host_attachments[index].parent_index = parent_index;
	host_attachments[index].child_index = child_index;
	host_attachments[index].parent_marker_index = parent_marker_index;
	host_attachments[index].child_marker_index = child_marker_index;
}

void network_coop_note_detach(
	long parent_index,
	long child_index)
{
	short index;

	if (!coop_host())
		return;
	send_attach(_coop_detach, parent_index, NONE, child_index, NONE);
	index = host_attachment_find(child_index);
	if (index != NONE)
		host_attachments[index] = host_attachments[--host_attachment_count];
}

void network_coop_note_effect(
	long effect_definition_index,
	short cutscene_flag_index)
{
	struct distributed_coop_event *event = event_new(_coop_event_effect);

	if (!event)
		return;
	event->type = _coop_effect_at_flag;
	event->tag_index = effect_definition_index;
	event->value = cutscene_flag_index;
}

void network_coop_note_surface_broken(
	short breakable_surface_index,
	real_point3d const *epicenter)
{
	struct distributed_coop_event *event = event_new(_coop_event_surface_broken);

	if (!event)
		return;
	event->value = breakable_surface_index;
	event->frame = global_structure_bsp_index;
	event->reals[0] = epicenter->x;
	event->reals[1] = epicenter->y;
	event->reals[2] = epicenter->z;
}

/* host: a few broken surfaces again each refresh, round them all, for a
machine that joined since or lost the message (broken from their middle) */
static void host_send_broken_surfaces(
	void)
{
	enum { SURFACES_PER_REFRESH = 8 };
	static short cursor;
	struct structure_bsp *structure_bsp = global_structure_bsp_get();
	short count = (short)structure_bsp->breakable_surfaces.count;
	short sent = 0;
	short step;

	if (!host_resend.refresh || count <= 0)
		return;
	for (step = 0; step < count && sent < SURFACES_PER_REFRESH; step++)
	{
		short index = (short)((cursor + step) % count);

		if (!breakable_surface_extant(index))
		{
			struct structure_breakable_surface *surface = TAG_BLOCK_GET_ELEMENT(&structure_bsp->breakable_surfaces,
				index, struct structure_breakable_surface);

			network_coop_note_surface_broken(index, &surface->centroid); HALO2(h2_versus_glass_refresh_mark(index);)
			sent++;
		}
	}
	cursor = (short)((cursor + step) % count);
}

void network_coop_note_object_effect(
	long effect_definition_index,
	long object_index,
	char const *marker_name)
{
	struct object_datum *object = object_try_and_get(object_index);
	long model_index = object ? object_definition_get(object->definition_index)->object.model.index : NONE;
	short marker_index = model_index != NONE ? model_find_marker(model_index, marker_name) : NONE;
	struct distributed_coop_event *event;

	if (marker_index == NONE || !(event = event_new(_coop_event_effect)))
		return;
	event->type = _coop_effect_on_marker;
	event->tag_index = effect_definition_index;
	event->object_index = object_index;
	event->name_index = object->object.name_index;
	event->definition_index = object->definition_index;
	event->value = marker_index;
}

boolean network_coop_skip_offered(
	void)
{
	return coop_client() && skip_vote.offered && coop_presentation.cinematic_started;
}

boolean network_coop_vote_skip(
	short local_player_index)
{
	if (!coop_host() && !coop_client())
		return FALSE;
	if (local_player_index >= 0 && local_player_index < 8)
		skip_vote.voted |= (byte)(1 << local_player_index);
	return TRUE;
}

/* The host reverted its game state, clock included. The clock is
put back, since clients and the netcode expect it to only go forward, and
the script threads' wake times move by the same amount so they still wake
when they would have. The revert also renumbered the input queues from the
old clock (update_queues_reset_and_fill_with_lies); they are renumbered
from the restored one, or no tick would run until they caught up. And the
revert is stamped with the restored time, since the script's game_reverted
compares the stamp with the clock: otherwise it would play the cinematic
it was meant to skip. */
void network_coop_reverted(
	long now)
{
	long ticks;

	if (!coop_host())
		return;
	/* (the host keeps its clock moving forward: a restored unit can die
	again with the same index and a later time) */
	coop_spectate_reset();
	/* (a game whose layout has a checkpoint epoch: the next, said to every
	loaded client before anything of the reverted game) */
	network_distributed_checkpoint_boundary();
	ticks = now - game_time_get();
	if (ticks > 0)
	{
		game_time_set_distributed(now);
		update_queues_reset_and_fill_with_lies();
		game_state_port_restamp_revert_time();
		hs_runtime_port_shift_sleep_times(ticks);
	}
	/* (the scoreboard's kills and deaths from before the revert) */
	coop_restore_counts();
	/* (the dropships' riders kept are of the game state reverted from) */
	coop_enemies_reset();
	HALO2(if (halo2_mode_active()) { void network_objects_h2_reverted(void); network_objects_h2_reverted(); })
	error(_error_silent, "co-op: reverted %ld ticks, clock kept at %ld", ticks, now);
	event_new(_coop_event_reverted);
}

/* port: the co-op scoreboard's kills (display.coop_scoreboard_stats), which
the original tallied for no one: the host counts each enemy a player kills,
a living actor's biped of a team hostile to the player's, by the player who
dealt the killing blow (a corpse shot to pieces has no actor any more), and
its clients are sent the count with the players' statistics. From OpenCE
#966 by Guven and chester. */
void network_coop_record_kill(
	long dead_unit_index,
	long killing_player_index)
{
	struct unit_datum *dead_unit;
	struct player_datum *killing_player;

	if (killing_player_index == NONE || !coop_host())
		return;
	dead_unit = (struct unit_datum *)object_try_and_get_and_verify_type(dead_unit_index, _object_mask_biped);
	if (!dead_unit || (dead_unit->unit.actor_index == NONE && dead_unit->unit.swarm_actor_index == NONE))
		return;
	killing_player = player_try_and_get(killing_player_index);
	if (killing_player &&
		game_team_is_enemy((short)killing_player->team_index, dead_unit->object.owner_team_index) &&
		killing_player->statistics.kills[0] < SHORT_MAX)
	{
		killing_player->statistics.kills[0]++;
	}
}

/* the co-op scoreboard's kills and deaths as the host reverts, by the
players' slots (the session keeps them): a failed attempt's deaths and the
kills before it stay counted, the checkpoint's other statistics are its own */
static struct
{
	boolean valid;
	short kills;
	short deaths;
} coop_reverting_counts[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];

void network_coop_reverting(
	void)
{
	short slot;

	csmemset(coop_reverting_counts, 0, sizeof(coop_reverting_counts));
	if (!coop_host())
		return;
	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
	{
		struct player_datum *player = distributed_player(slot);

		if (!player || player->quit_out_of_game)
			continue;
		coop_reverting_counts[slot].valid = TRUE;
		coop_reverting_counts[slot].kills = player->statistics.kills[0];
		coop_reverting_counts[slot].deaths = player->statistics.deaths;
	}
}

static void coop_restore_counts(
	void)
{
	short slot;

	for (slot = 0; slot < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; slot++)
	{
		struct player_datum *player = distributed_player(slot);

		if (!coop_reverting_counts[slot].valid || !player || player->quit_out_of_game)
			continue;
		player->statistics.kills[0] = coop_reverting_counts[slot].kills;
		/* (no unit and no deaths is how players.c knows a player's first
		spawn on the level, which one the checkpoint has not spawned gets) */
		if (player->unit_index != NONE || player->statistics.deaths != 0)
			player->statistics.deaths = coop_reverting_counts[slot].deaths;
	}
	csmemset(coop_reverting_counts, 0, sizeof(coop_reverting_counts));
}

void network_coop_skip_done(
	void)
{
	if (!coop_host())
		return;
	skip_vote_clear();
	skip_vote.requested = FALSE;
	skip_vote.cooldown_until = game_time_get() + SKIP_COOLDOWN_TICKS;
}

boolean network_coop_skip_vote_status(
	short *votes,
	short *voters,
	boolean *voted)
{
	boolean offered = coop_host() ? skip_vote.offered : network_coop_skip_offered();

	if (!offered || skip_vote.voters <= 0)
		return FALSE;
	*votes = skip_vote.votes;
	*voters = skip_vote.voters;
	/* (every player here voted) */
	*voted = skip_vote_count(skip_vote.voted, local_player_count()) >= local_player_count();
	return TRUE;
}

/* host, after each tick */
void network_coop_host_tick(
	void)
{
	struct distributed_coop_presentation_message message;

	HALO2(h2_versus_glass_tick();) if (!coop_game())
		return;
	host_resend_update();
	players_vitality_keep();
	coop_enemies_update();
	host_count_skip_votes();
	host_presentation(&message.presentation);
	send_to_clients(&message, _distributed_message_coop_presentation, 1, sizeof(message.presentation));
#ifdef HALO_CONSOLE_COOP_HEAP
	if (host_tables_take())
#endif
		host_send_device_groups();
	if (host_resend.joined || game_time_get() % OBJECT_NAMES_INTERVAL_TICKS == 0)
		host_send_object_names();
	{
		host_send_object_transforms();
		host_send_device_states();
		host_send_object_looks();
	}
	host_send_screen_effect();
	host_send_attachments();
	host_send_looping_sounds();
	host_send_hud_state();
	host_send_broken_surfaces();
	host_send_events();
}

/* client, after each tick */
void network_coop_client_tick(
	void)
{
	/* (a multiplayer game's input and camera are its own) */
	HALO2(h2_versus_glass_tick();) if (!coop_client())
		return;
	client_play_presentation();
	players_vitality_keep();
	if (game_time_get() - coop_presentation.heard_time > PRESENTATION_SILENCE_TICKS)
	{
		client_cinematic_end();
		client_host_camera_set(FALSE);
		player_input_enable(TRUE);
	}
	/* sent every tick while a skip is offered, voted or not, because the
	host only counts machines it hears from */
	if (!network_coop_skip_offered())
		skip_vote.voted = 0;
	else
	{
		struct distributed_coop_skip_vote_message message;

		csmemset(&message.vote, 0, sizeof(message.vote));
		message.vote.voted = skip_vote.voted;
		message.vote.pad[0] = (byte)PIN(local_player_count(), 1, 8);
		distributed_send(&message, _distributed_message_coop_skip_vote, 1, (word)sizeof(message), _distributed_to_host);
	}
}

word network_coop_presentation_entry_size(
	void)
{
	return sizeof(struct distributed_coop_presentation);
}

word network_coop_event_entry_size(
	void)
{
	return sizeof(struct distributed_coop_event);
}

word network_coop_device_group_entry_size(
	void)
{
	return sizeof(struct distributed_coop_device_group);
}

void network_coop_note_player_structure_bsp(
	short player_index,
	short structure_bsp_index)
{
	if (player_index >= 0 && player_index < MAXIMUM_TRACKED_PLAYERS)
		host_player_structure_bsps[player_index] = structure_bsp_index;
}

boolean network_coop_player_has_structure_bsp(
	long player_index)
{
	struct player_datum *player;

	if (!network_coop_active())
		return TRUE;
	/* (no player, or none of the tracked: whose BSP is not known, which
	does not keep their predictions out) */
	player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	if (!player || DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index) >= MAXIMUM_TRACKED_PLAYERS)
		return TRUE;
	return player->local_player_index != NONE ||
		host_player_structure_bsps[DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index)] == global_structure_bsp_index_get();
}

word network_coop_device_state_entry_size(
	void)
{
	return sizeof(struct distributed_coop_device_state);
}

/* client: its devices where the host's are (DEVICE_POSITION_TOLERANCE) */
void network_coop_handle_device_states(
	void const *entries,
	short count)
{
	struct distributed_coop_device_state const *states = entries;
	short index;

	if (!coop_client() HALO2(&& !h2_versus_devices_client()))
		return;
	for (index = 0; index < count; index++)
	{
		struct distributed_coop_device_state const *state = &states[index];
		long device_index = object_find(state->name_index, state->object_index, state->definition_index,
			_object_mask_device);
		struct device_datum *device;
		real difference;

		if (device_index == NONE || !distributed_real_valid(state->position) || !distributed_real_valid(state->power))
			continue;
		device = object_get_and_verify_type(device_index, _object_mask_device);
		difference = device->device.position - state->position;
		if (difference < 0.0f)
			difference = -difference;
		device_port_set_state(device_index, state->power,
			(!state->moving && difference > 0.001f) || difference > DEVICE_POSITION_TOLERANCE, state->position);
	}
}

word network_coop_object_transform_entry_size(
	void)
{
	return sizeof(struct distributed_coop_object_transform);
}

/* port: a netcode write of an object's place (a correction, a blend, a
co-op transform) moves its own nodes only (object_set_position); its
children's (a held weapon, the units seated in a vehicle, what is attached)
waited for their next update, and a frame drawn before it showed them left
behind, then jumping after. They are worked out again now, the whole chain */
static void network_coop_children_follow(
	long object_index)
{
	long child_index;

	for (child_index = object_get(object_index)->object.first_child_object_index;
		child_index != NONE;
		child_index = object_get(child_index)->object.next_object_index)
	{
		object_compute_node_matrices_recursive(child_index);
	}
}

void network_coop_handle_object_transforms(
	void const *entries,
	short count)
{
	struct distributed_coop_object_transform const *transforms = entries;
	short index;

	if (!coop_client())
		return;
	for (index = 0; index < count; index++)
	{
		struct distributed_coop_object_transform const *transform = &transforms[index];
		long object_index = object_find(transform->name_index, transform->object_index, transform->definition_index,
			COOP_MOVED_OBJECTS);
		real_vector3d forward, up;

		if (object_index == NONE || object_get(object_index)->object.parent_object_index != NONE)
			continue;
		distributed_vector_unpack(&transform->forward, DISTRIBUTED_UNIT_SCALE, &forward);
		distributed_vector_unpack(&transform->up, DISTRIBUTED_UNIT_SCALE, &up);
		if (distributed_point_valid(&transform->position, UNIT_WORLD_BOUND) && distributed_axes_make_valid(&forward, &up))
		{
			object_set_position(object_index, &transform->position, &forward, &up);
			network_coop_children_follow(object_index);
		}
	}
}

word network_coop_object_look_entry_size(
	void)
{
	return sizeof(struct distributed_coop_object_look);
}

void network_coop_handle_object_looks(
	void const *entries,
	short count)
{
	struct distributed_coop_object_look const *looks = entries;
	short index;

	if (!coop_client())
		return;
	for (index = 0; index < count; index++)
	{
		struct distributed_coop_object_look const *look = &looks[index];
		long object_index = object_find(look->name_index, look->object_index, look->definition_index, _object_mask_all);
		struct object_datum *object = object_index != NONE ? object_get(object_index) : NULL;
		long model_index = object ? object_definition_get(object->definition_index)->object.model.index : NONE;
		struct model *model = model_index != NONE ? model_definition_get(model_index) : NULL;
		short region_index;

		if (!object)
			continue;
		/* only a permutation its model has, or none */
		for (region_index = 0; model && region_index < model->regions.count &&
			region_index < MAXIMUM_REGIONS_PER_OBJECT; region_index++)
		{
			byte permutation_index = look->region_permutations[region_index];

			if (permutation_index == (byte)NONE ||
				permutation_index < TAG_BLOCK_GET_ELEMENT(&model->regions, region_index, struct model_region)->permutations.count)
			{
				object->object.region_permutations[region_index] = permutation_index;
			}
		}
		if (distributed_real_valid(look->scale) && look->scale > 0.0f && look->scale < 100.0f &&
			look->scale != object->object.scale)
		{
			objects_scripting_set_scale(object_index, look->scale, 0);
		}
	}
}

word network_coop_object_names_entry_size(
	void)
{
	return sizeof(struct distributed_coop_object_names);
}

word network_coop_skip_vote_entry_size(
	void)
{
	return sizeof(struct distributed_coop_skip_vote);
}

/* host: a client's skip vote */
void network_coop_handle_skip_vote(
	long machine_index,
	void const *entries)
{
	struct distributed_coop_skip_vote const *vote = entries;

	if (!coop_host() || machine_index < 0 || machine_index >= HALO_PORT_MAXIMUM_NETWORK_MACHINES)
		return;
	skip_vote.client_heard_times[machine_index] = game_time_get();
	skip_vote.client_vote_times[machine_index] = vote->voted ? game_time_get() : NONE;
	skip_vote.client_votes[machine_index] = vote->voted;
	skip_vote.client_players[machine_index] = vote->pad[0];
}

void network_coop_handle_device_groups(
	void const *entries,
	short count)
{
	struct distributed_coop_device_group const *groups = entries;
	short index;

	if (!coop_client() HALO2(&& !h2_versus_devices_client()))
		return;
	for (index = 0; index < count; index++)
	{
		struct distributed_coop_device_group const *entry = &groups[index];
		short group_index = device_group_find(entry);
		real value, here;
		word flags;
		boolean runtime, snap;

		if (group_index == NONE || !device_group_network_get(group_index, &here, &flags, &runtime))
			continue;
		if (!distributed_real_valid(entry->value))
			continue;
		value = PIN(entry->value, 0.0f, 1.0f);
		/* Jump straight to the value when the host did, or when a rotation
		entry disagrees with us (we missed the change, or joined late).
		A change entry animates, as it did on the host. */
		snap = (client_devices.seen[group_index] && entry->snaps != client_devices.snaps[group_index]) ||
			(!entry->changed && value != here);
		if (snap || value != here || entry->flags != (byte)flags)
			device_group_network_set(group_index, value, entry->flags, snap);
		client_devices.snaps[group_index] = entry->snaps;
		client_devices.seen[group_index] = TRUE;
	}
}

/* Client: creates or deletes named scenery and devices to match the host.
A difference must show up twice in a row, on the same BSP, so a message
that crosses a BSP switch or a script's create can't cause a false one. */
void network_coop_handle_object_names(
	void const *entries)
{
	struct distributed_coop_object_names const *names = entries;
	short name_index;

	if (mcc_object_names_active()) return;

	if (!coop_client())
		return;
	if (names->structure_bsp_index != global_structure_bsp_index_get() ||
		names->name_count != MIN(global_scenario_get()->object_names.count, MAXIMUM_OBJECT_NAMES_PER_SCENARIO))
	{
		csmemset(client_names_differing, 0, sizeof(client_names_differing));
		return;
	}
	for (name_index = 0; name_index < names->name_count; name_index++)
	{
		byte *differing = &client_names_differing[name_index / 8];
		byte bit = (byte)(1 << (name_index % 8));
		boolean host_has = (names->present[name_index / 8] & bit) != 0;
		long object_index = object_index_from_name_index(name_index);
		short type = object_name_type(name_index);

		if (type < 0 || type >= NUMBER_OF_OBJECT_TYPES || TEST_FLAG(NETWORKED_OBJECT_TYPES, type) ||
			host_has == (object_index != NONE))
		{
			*differing &= (byte)~bit;
			continue;
		}
		if (!(*differing & bit))
		{
			*differing |= bit;
			continue;
		}
		*differing &= (byte)~bit;
		if (host_has)
			object_new_by_name(name_index);
		else if (!object_holds_player(object_index))
			object_delete(object_index);
	}
}

/* client: applies each event once, in order */
void network_coop_handle_events(
	void const *entries,
	short count)
{
	struct distributed_coop_event const *events = entries;
	short index;

	if (!coop_client() HALO2(&& !h2_versus_glass_client()))
		return;
	for (index = 0; index < count; index++)
	{
		/* already applied (the comparison handles the number wrapping) */
		if (coop_events.applied_any && (short)(events[index].number - coop_events.applied_number) <= 0)
			continue;
		coop_events.applied_number = events[index].number;
		coop_events.applied_any = TRUE;
		/* (not with a number that isn't one) */
		if (!distributed_real_valid(events[index].reals[0]) || !distributed_real_valid(events[index].reals[1]) ||
			!distributed_real_valid(events[index].reals[2]))
		{
			continue;
		}
		HALO2(if (coop_client() || events[index].kind == _coop_event_surface_broken)) client_apply_event(&events[index]);
	}
}

/* client: keeps the host's presentation of tick host_time, to be played
in its turn (client_play_presentation) */
void network_coop_handle_presentation(
	void const *entries,
	long host_time)
{
	short slot;

	if (!coop_client() || host_time < 0)
		return;
	coop_presentation.heard_time = game_time_get();
	if (coop_presentation.playing && host_time <= coop_presentation.played_time)
		return;
	slot = (short)(host_time % PRESENTATION_BUFFER_COUNT);
	coop_presentation.buffered[slot] = *(struct distributed_coop_presentation const *)entries;
	coop_presentation.buffered_times[slot] = host_time;
	if (!coop_presentation.heard_any || host_time > coop_presentation.newest_time)
		coop_presentation.newest_time = host_time;
	coop_presentation.heard_any = TRUE;
}

static void client_presentation_apply(
	struct distributed_coop_presentation const *presentation)
{
	boolean cinematic = TEST_FLAG(presentation->flags, _presentation_cinematic_bit);

	player_input_enable(!presentation->input_disabled);
	if (presentation->players_vitality_set && distributed_real_valid(presentation->players_maximum_body_vitality) &&
		distributed_real_valid(presentation->players_maximum_shield_vitality) &&
		presentation->players_maximum_body_vitality > 0.0f && presentation->players_maximum_shield_vitality >= 0.0f)
	{
		players_vitality.set = TRUE;
		players_vitality.maximum_body = presentation->players_maximum_body_vitality;
		players_vitality.maximum_shield = presentation->players_maximum_shield_vitality;
	}
	game_allegiance_set_teams(presentation->ally_teams, presentation->friendly_teams);
	if (!presentation->scripted_shake && player_effect_port_scripted_active())
		player_effect_port_scripted_end();

	/* a machine that joined mid-cutscene may already have started it */
	if (cinematic && !coop_presentation.cinematic_started)
	{
		if (!cinematic_in_progress())
			cinematic_start();
		coop_presentation.cinematic_started = TRUE;
	}
	else if (!cinematic)
	{
		client_cinematic_end();
	}
	/* Use the host's camera while its scripts control it. Spectate instead
	when the cutscene leaves the camera with the player, or when the watched
	teammate rides an AI-flown Pelican (a level's insertion): shots filmed
	beside a moving Pelican shake against this machine's copy of it. A player
	with no unit and nobody to watch also gets the host's view, rather than
	a dead camera at the world origin. */
	client_host_camera_set((coop_presentation.cinematic_started && presentation->camera_scripted &&
		!coop_spectate_watching_rider(0)) || coop_spectate_nothing_to_watch(0));
	if (coop_presentation.cinematic_started)
		cinematic_show_letterbox(TEST_FLAG(presentation->flags, _presentation_letterbox_bit));
	objects_port_set_activating_cluster((short)(presentation->activating_cluster - 1));
	if (coop_presentation.host_camera)
	{
		real_vector3d forward, up;

		distributed_vector_unpack(&presentation->camera_forward, DISTRIBUTED_UNIT_SCALE, &forward);
		distributed_vector_unpack(&presentation->camera_up, DISTRIBUTED_UNIT_SCALE, &up);
		real_point3d position = presentation->camera_position;
		struct object_datum *filmed = presentation->camera_object_index != NONE &&
			distributed_object_index_valid(presentation->camera_object_index) ?
			object_try_and_get(presentation->camera_object_index) : NULL;

		/* place the camera relative to this machine's copy of the filmed
		object, which may be a tick behind the host's */
		if (filmed && distributed_real_valid(presentation->camera_object_offset.i) &&
			distributed_real_valid(presentation->camera_object_offset.j) &&
			distributed_real_valid(presentation->camera_object_offset.k) &&
			magnitude_squared3d(&presentation->camera_object_offset) < CAMERA_OBJECT_DISTANCE * CAMERA_OBJECT_DISTANCE * 4.0f)
		{
			point_from_line3d(&filmed->object.position, &presentation->camera_object_offset, 1.0f, &position);
		}
		/* (where and how widely an observer can look: observer.c's
		match_assert_valid_observer_command) */
		if (distributed_point_valid(&position, CAMERA_WORLD_BOUND) && distributed_axes_make_valid(&forward, &up))
		{
			boolean camera_ready = TRUE;

			if (!(coop_presentation.cinematic_started && presentation->camera_scripted))
				camera_ready = client_watch_host_from_behind(&position, &forward, &up);
			/* (the cutscene's own camera: watching from behind starts over
			afterward, not from where it was before the cutscene) */
			else
				coop_presentation.watching_host_valid = FALSE;
			if (camera_ready && valid_real_vector3d_axes2(&forward, &up))
				scripted_camera_set_camera_point_relative(&position, &forward, &up,
					PIN((real)presentation->camera_field_of_view / FIELD_OF_VIEW_SCALE, CAMERA_MINIMUM_FIELD_OF_VIEW,
						CAMERA_MAXIMUM_FIELD_OF_VIEW), 0, NONE);
		}
	}
	else
	{
		coop_presentation.watching_host_valid = FALSE;
	}

	/* start each new fade, backdated to when the host started it */
	if (presentation->fade_start_time != coop_presentation.fade_start_time)
	{
		real_rgb_color color;

		color.red = presentation->fade_color[0] / 255.0f;
		color.green = presentation->fade_color[1] / 255.0f;
		color.blue = presentation->fade_color[2] / 255.0f;
		player_effect_port_screen_fade_set(&color, presentation->fade_ticks,
			TEST_FLAG(presentation->flags, _presentation_fading_out_bit),
			game_time_get() - presentation->fade_elapsed);
		coop_presentation.fade_start_time = presentation->fade_start_time;
	}

	skip_vote.offered = TEST_FLAG(presentation->flags, _presentation_skippable_bit);
	skip_vote.votes = presentation->skip_votes;
	skip_vote.voters = presentation->skip_voters;
	client_apply_hud_state(presentation);
}

/* client, each tick: plays the next of the host's presentations. It moves
one host tick a tick, two when it has fallen behind, and waits when it has
caught up with the newest; a lost tick's place is taken by the one before. */
static void client_play_presentation(
	void)
{
	struct distributed_coop_presentation const *presentation = NULL;
	long lag, best_time = NONE;
	short index;

	if (!coop_presentation.heard_any)
		return;
	lag = coop_presentation.newest_time - coop_presentation.played_time;
	if (!coop_presentation.playing || lag > PRESENTATION_BUFFER_COUNT || lag < -PRESENTATION_BUFFER_COUNT)
		coop_presentation.played_time = coop_presentation.newest_time - PRESENTATION_DELAY_TICKS;
	else if (lag > PRESENTATION_DELAY_TICKS + 1)
		coop_presentation.played_time += 2;
	else if (lag > 0)
		coop_presentation.played_time++;
	else
		return;
	coop_presentation.playing = TRUE;
	for (index = 0; index < PRESENTATION_BUFFER_COUNT; index++)
	{
		long time = coop_presentation.buffered_times[index];

		if (time <= coop_presentation.played_time && time > coop_presentation.played_time - PRESENTATION_BUFFER_COUNT &&
			time > best_time)
		{
			best_time = time;
			presentation = &coop_presentation.buffered[index];
		}
	}
	if (presentation)
		client_presentation_apply(presentation);
}

#ifdef HALO_BIG_ENDIAN
/* (network_distributed.h) this module's entries in the wire's order */
boolean network_coop_wire_entries(
	byte type,
	byte *entries,
	short count,
	long size)
{
	short index;

	switch (type)
	{
	case _distributed_message_coop_presentation:
	{
		struct distributed_coop_presentation *presentations = (struct distributed_coop_presentation *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*presentations) <= size; index++)
		{
			struct distributed_coop_presentation *presentation = &presentations[index];

			WIRE_SWAP_FIELDS(presentation, struct distributed_coop_presentation, fade_ticks, fade_elapsed,
				sizeof(short));
			WIRE_SWAP_FIELD(presentation, struct distributed_coop_presentation, fade_start_time, sizeof(long));
			WIRE_SWAP_FIELD(presentation, struct distributed_coop_presentation, camera_position, sizeof(real));
			/* (the camera's axes, then its field of view) */
			WIRE_SWAP_FIELDS(presentation, struct distributed_coop_presentation, camera_forward,
				camera_field_of_view, sizeof(short));
			WIRE_SWAP_FIELDS(presentation, struct distributed_coop_presentation, unit_hud_flags,
				timer_reference_time, sizeof(long));
			WIRE_SWAP_FIELDS(presentation, struct distributed_coop_presentation, timer_ticks, timer_corner,
				sizeof(short));
			WIRE_SWAP_FIELD(presentation, struct distributed_coop_presentation, camera_object_index, sizeof(long));
			WIRE_SWAP_FIELD(presentation, struct distributed_coop_presentation, camera_object_offset, sizeof(real));
			WIRE_SWAP_FIELD(presentation, struct distributed_coop_presentation, activating_cluster, sizeof(short));
			/* (the players' vitality, then the teams' allegiances) */
			WIRE_SWAP_FIELDS(presentation, struct distributed_coop_presentation, players_maximum_body_vitality,
				friendly_teams, sizeof(long));
		}
		return TRUE;
	}
	case _distributed_message_coop_events:
	{
		struct distributed_coop_event *events = (struct distributed_coop_event *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*events) <= size; index++)
		{
			WIRE_SWAP_FIELDS(&events[index], struct distributed_coop_event, number, name_index, sizeof(short));
			WIRE_SWAP_FIELDS(&events[index], struct distributed_coop_event, object_index, reals, sizeof(long));
		}
		return TRUE;
	}
	case _distributed_message_coop_device_groups:
	{
		struct distributed_coop_device_group *groups = (struct distributed_coop_device_group *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*groups) <= size; index++)
		{
			WIRE_SWAP_FIELDS(&groups[index], struct distributed_coop_device_group, group_index, name_index,
				sizeof(short));
			WIRE_SWAP_FIELDS(&groups[index], struct distributed_coop_device_group, object_index, definition_index,
				sizeof(long));
			WIRE_SWAP_FIELD(&groups[index], struct distributed_coop_device_group, value, sizeof(real));
		}
		return TRUE;
	}
	case _distributed_message_coop_object_names:
	{
		struct distributed_coop_object_names *names = (struct distributed_coop_object_names *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*names) <= size; index++)
		{
			WIRE_SWAP_FIELDS(&names[index], struct distributed_coop_object_names, structure_bsp_index, name_count,
				sizeof(short));
		}
		return TRUE;
	}
	case _distributed_message_coop_object_transforms:
	{
		struct distributed_coop_object_transform *transforms = (struct distributed_coop_object_transform *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*transforms) <= size; index++)
		{
			WIRE_SWAP_FIELD(&transforms[index], struct distributed_coop_object_transform, name_index, sizeof(short));
			WIRE_SWAP_FIELDS(&transforms[index], struct distributed_coop_object_transform, object_index,
				definition_index, sizeof(long));
			WIRE_SWAP_FIELD(&transforms[index], struct distributed_coop_object_transform, position, sizeof(real));
			WIRE_SWAP_FIELDS(&transforms[index], struct distributed_coop_object_transform, forward, up,
				sizeof(short));
		}
		return TRUE;
	}
	case _distributed_message_coop_object_looks:
	{
		struct distributed_coop_object_look *looks = (struct distributed_coop_object_look *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*looks) <= size; index++)
		{
			WIRE_SWAP_FIELD(&looks[index], struct distributed_coop_object_look, name_index, sizeof(short));
			WIRE_SWAP_FIELDS(&looks[index], struct distributed_coop_object_look, object_index, definition_index,
				sizeof(long));
			WIRE_SWAP_FIELD(&looks[index], struct distributed_coop_object_look, scale, sizeof(real));
		}
		return TRUE;
	}
	case _distributed_message_coop_device_states:
	{
		struct distributed_coop_device_state *states = (struct distributed_coop_device_state *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*states) <= size; index++)
		{
			WIRE_SWAP_FIELD(&states[index], struct distributed_coop_device_state, name_index, sizeof(short));
			/* (the object, its definition, its position and its power) */
			WIRE_SWAP_FIELDS(&states[index], struct distributed_coop_device_state, object_index, power,
				sizeof(long));
		}
		return TRUE;
	}
	case _distributed_message_coop_screen_effect:
	{
		struct rasterizer_screen_effect_port_state *states = (struct rasterizer_screen_effect_port_state *)entries;

		for (index = 0; index < count && (index + 1) * (long)sizeof(*states) <= size; index++)
		{
			WIRE_SWAP_FIELDS(&states[index], struct rasterizer_screen_effect_port_state, convolution_extra_passes,
				video_overbright_mode, sizeof(short));
			/* (the tint, then every intensity, radius and time) */
			WIRE_SWAP_FIELDS(&states[index], struct rasterizer_screen_effect_port_state, filter_desaturation_tint,
				near_clip_distance, sizeof(real));
		}
		return TRUE;
	}
	case _distributed_message_coop_skip_vote:
		return TRUE;
	}
	return FALSE;
}
#endif

#ifdef HALO_NETWORK_WIRE_SAMPLES
/* (network_distributed.h) this module's sample entries */
word network_coop_wire_sample(
	byte type,
	byte *entries)
{
	short index;

	switch (type)
	{
	case _distributed_message_coop_presentation:
	{
		struct distributed_coop_presentation *presentation = (struct distributed_coop_presentation *)entries;

		WIRE_SAMPLE(presentation->flags);
		WIRE_SAMPLES(presentation->fade_color);
		WIRE_SAMPLE(presentation->fade_ticks);
		WIRE_SAMPLE(presentation->fade_elapsed);
		WIRE_SAMPLE(presentation->fade_start_time);
		WIRE_SAMPLES(presentation->camera_position.n);
		WIRE_SAMPLE_VECTOR(presentation->camera_forward);
		WIRE_SAMPLE_VECTOR(presentation->camera_up);
		WIRE_SAMPLE(presentation->camera_field_of_view);
		WIRE_SAMPLE(presentation->skip_votes);
		WIRE_SAMPLE(presentation->skip_voters);
		WIRE_SAMPLE(presentation->unit_hud_flags);
		WIRE_SAMPLE(presentation->weapon_hud_flags);
		WIRE_SAMPLE(presentation->timer_reference_time);
		WIRE_SAMPLE(presentation->timer_ticks);
		WIRE_SAMPLE(presentation->timer_flash_cutoff);
		WIRE_SAMPLE(presentation->timer_x);
		WIRE_SAMPLE(presentation->timer_y);
		WIRE_SAMPLE(presentation->timer_corner);
		WIRE_SAMPLE(presentation->camera_scripted);
		WIRE_SAMPLE(presentation->input_disabled);
		WIRE_SAMPLE(presentation->camera_object_index);
		WIRE_SAMPLES(presentation->camera_object_offset.n);
		WIRE_SAMPLE(presentation->scripted_shake);
		WIRE_SAMPLE(presentation->players_vitality_set);
		WIRE_SAMPLE(presentation->activating_cluster);
		WIRE_SAMPLE(presentation->players_maximum_body_vitality);
		WIRE_SAMPLE(presentation->players_maximum_shield_vitality);
		WIRE_SAMPLES(presentation->ally_teams);
		WIRE_SAMPLES(presentation->friendly_teams);
		return (word)sizeof(*presentation);
	}
	case _distributed_message_coop_events:
	{
		struct distributed_coop_event *events = (struct distributed_coop_event *)entries;

		for (index = 0; index < 2; index++)
		{
			struct distributed_coop_event *event = &events[index];

			WIRE_SAMPLE(event->kind);
			WIRE_SAMPLE(event->type);
			WIRE_SAMPLE(event->number);
			WIRE_SAMPLE(event->value);
			WIRE_SAMPLE(event->frame);
			WIRE_SAMPLE(event->name_index);
			WIRE_SAMPLE(event->interpolate);
			WIRE_SAMPLE(event->object_index);
			WIRE_SAMPLE(event->target);
			WIRE_SAMPLE(event->tag_index);
			WIRE_SAMPLE(event->definition_index);
			WIRE_SAMPLES(event->reals);
		}
		return (word)(2 * sizeof(*events));
	}
	case _distributed_message_coop_device_groups:
	{
		struct distributed_coop_device_group *groups = (struct distributed_coop_device_group *)entries;

		for (index = 0; index < 2; index++)
		{
			WIRE_SAMPLE(groups[index].group_index);
			WIRE_SAMPLE(groups[index].name_index);
			WIRE_SAMPLE(groups[index].object_index);
			WIRE_SAMPLE(groups[index].definition_index);
			WIRE_SAMPLE(groups[index].role);
			WIRE_SAMPLE(groups[index].flags);
			WIRE_SAMPLE(groups[index].snaps);
			WIRE_SAMPLE(groups[index].changed);
			WIRE_SAMPLE(groups[index].value);
		}
		return (word)(2 * sizeof(*groups));
	}
	case _distributed_message_coop_object_names:
	{
		struct distributed_coop_object_names *names = (struct distributed_coop_object_names *)entries;

		WIRE_SAMPLE(names->structure_bsp_index);
		WIRE_SAMPLE(names->name_count);
		/* (the first of its bits: the rest as they are, zero) */
		WIRE_SAMPLE(names->present[0]);
		WIRE_SAMPLE(names->present[1]);
		return (word)sizeof(*names);
	}
	case _distributed_message_coop_object_transforms:
	{
		struct distributed_coop_object_transform *transforms = (struct distributed_coop_object_transform *)entries;

		for (index = 0; index < 2; index++)
		{
			WIRE_SAMPLE(transforms[index].name_index);
			WIRE_SAMPLE(transforms[index].object_index);
			WIRE_SAMPLE(transforms[index].definition_index);
			WIRE_SAMPLES(transforms[index].position.n);
			WIRE_SAMPLE_VECTOR(transforms[index].forward);
			WIRE_SAMPLE_VECTOR(transforms[index].up);
		}
		return (word)(2 * sizeof(*transforms));
	}
	case _distributed_message_coop_object_looks:
	{
		struct distributed_coop_object_look *looks = (struct distributed_coop_object_look *)entries;

		for (index = 0; index < 2; index++)
		{
			WIRE_SAMPLE(looks[index].name_index);
			WIRE_SAMPLE(looks[index].object_index);
			WIRE_SAMPLE(looks[index].definition_index);
			WIRE_SAMPLES(looks[index].region_permutations);
			WIRE_SAMPLE(looks[index].scale);
		}
		return (word)(2 * sizeof(*looks));
	}
	case _distributed_message_coop_device_states:
	{
		struct distributed_coop_device_state *states = (struct distributed_coop_device_state *)entries;

		for (index = 0; index < 2; index++)
		{
			WIRE_SAMPLE(states[index].name_index);
			WIRE_SAMPLE(states[index].moving);
			WIRE_SAMPLE(states[index].object_index);
			WIRE_SAMPLE(states[index].definition_index);
			WIRE_SAMPLE(states[index].position);
			WIRE_SAMPLE(states[index].power);
		}
		return (word)(2 * sizeof(*states));
	}
	case _distributed_message_coop_screen_effect:
	{
		struct rasterizer_screen_effect_port_state *state = (struct rasterizer_screen_effect_port_state *)entries;

		WIRE_SAMPLE(state->has_control);
		WIRE_SAMPLE(state->initialized);
		WIRE_SAMPLE(state->video_on);
		WIRE_SAMPLE(state->filter_desaturation_is_additive);
		WIRE_SAMPLE(state->filter_light_enhancement_uses_convolution_mask);
		WIRE_SAMPLE(state->filter_desaturation_uses_convolution_mask);
		WIRE_SAMPLE(state->convolution_extra_passes);
		WIRE_SAMPLE(state->convolution_type);
		WIRE_SAMPLE(state->video_overbright_mode);
		WIRE_SAMPLES(state->filter_desaturation_tint.n);
		WIRE_SAMPLE(state->video_noise_intensity);
		WIRE_SAMPLES(state->convolution_radius);
		WIRE_SAMPLES(state->convolution_time);
		WIRE_SAMPLES(state->filter_light_enhancement_intensity);
		WIRE_SAMPLES(state->filter_desaturation_intensity);
		WIRE_SAMPLES(state->filter_time);
		WIRE_SAMPLES(state->script_values);
		WIRE_SAMPLE(state->near_clip_distance);
		return (word)sizeof(*state);
	}
	case _distributed_message_coop_skip_vote:
	{
		struct distributed_coop_skip_vote *vote = (struct distributed_coop_skip_vote *)entries;

		WIRE_SAMPLE(vote->voted);
		return (word)sizeof(*vote);
	}
	}
	return 0;
}
#endif

#ifdef HALO_HALO2
/* ---------- Halo 2 mode: glass in a versus game (port/linux/game/halo2/h2_glass.c)

Last in the file, so that a build without the mode compiles it line for
line as before. Co-op tells its clients each breakable surface the host
breaks (the surface note above). A versus game on a Halo 2 level does too:
there the panes stand in the players' way and a round's one test breaks
them by the host's random number, so a client's own test is not the host's
(h2_glass.c: on a client it breaks nothing). The same event carries it, in
the same message, with the same three sends and the same rotation for a
machine that joined since or lost it - only what the host queues and what
a client takes differ: surface notes alone. A note from the rotation is
marked (its type 1) and breaks the pane without its shards. */

boolean h2_glass_on(void);
void h2_glass_net_tick(void);
boolean h2_damage_rules(void);

static boolean h2_versus_glass(
	void)
{
	return !coop_game() && h2_glass_on() && global_structure_bsp_get() != NULL;
}

static boolean h2_versus_glass_host(
	void)
{
	return game_connection() == _game_connection_network_server && h2_versus_glass();
}

static boolean h2_versus_glass_client(
	void)
{
	return game_connection() == _game_connection_network_client && h2_versus_glass();
}

/* host: the note just queued for pane `index` is the rotation's */
static void h2_versus_glass_refresh_mark(
	short index)
{
	struct distributed_coop_event *event = coop_events.count ? &coop_events.events[coop_events.count - 1] : NULL;

	if (event && h2_glass_on() && event->kind == _coop_event_surface_broken && event->value == index &&
		!coop_events.sends[coop_events.count - 1])
	{
		event->type = 1;
	}
}

/* ---------- Halo 2 mode: devices in a versus game

A Halo 2 multiplayer level has devices players use (Zanzibar's gate switch)
or that its scripts move, and a Halo 1 versus game synced none: each machine
moved its own, so a gate the host lowered for one player stayed up on every
other screen. On a Halo 2 level the host decides devices for a versus game
as it does for co-op (a client relays its player's use: players.c), and its
device groups and device states reach the clients by co-op's messages. The
rotation of unchanged groups is slower than co-op's (every
H2_DEVICE_ROTATION_TICKS), and the device states go out with the resent
state (every two seconds, and when a machine joins): a client moves its
devices toward the groups' values itself, and the states only correct where
it has drifted (always-turning gears, a late join). */

enum
{
	H2_DEVICE_ROTATION_TICKS = 6,
};

static boolean h2_versus_devices(
	void)
{
	return !coop_game() && global_scenario != NULL && h2_damage_rules();
}

static boolean h2_versus_devices_host(
	void)
{
	return game_connection() == _game_connection_network_server && h2_versus_devices();
}

static boolean h2_versus_devices_client(
	void)
{
	return game_connection() == _game_connection_network_client && h2_versus_devices();
}

/* each machine, after each tick of a network game (before co-op's own) */
static void h2_versus_glass_tick(
	void)
{
	boolean glass, devices;

	h2_glass_net_tick();
	glass = h2_versus_glass_host();
	devices = h2_versus_devices_host();
#ifdef HALO_CONSOLE_COOP_HEAP
	devices = devices && host_tables_take();
#endif
	h2_device_refreshes = !devices || game_time_get() % H2_DEVICE_ROTATION_TICKS == 0 ? DEVICE_GROUP_REFRESHES_PER_TICK : 0;
	if (!glass && !devices)
		return;
	host_resend_update();
	if (glass)
	{
		host_send_broken_surfaces();
		host_send_events();
	}
	if (devices)
	{
		host_send_device_groups();
		if (host_resend.refresh)
			host_send_device_states();
	}
}
#endif
