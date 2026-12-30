/*
NETWORK_DISTRIBUTED.H

What the distributed netcode's modules share (port/linux/NETCODE.md):
network_distributed.c (the messages, the players, the game's state),
network_objects.c (the game's objects: who has which, where they are, what
units carry) and network_damage.c (damage: the host's, replayed on its
clients, and the clients' hits, reported to the host).
*/

#ifndef __NETWORK_DISTRIBUTED_H
#define __NETWORK_DISTRIBUTED_H
#pragma once

#include "bungie_net/common/message_header.h"
#include "networking/network_connection.h"

/* ---------- constants */

/* the messages, all of the game's "data" kind (network_distributed.c) */
enum
{
	/* a client's own players' units, every tick (unreliable) */
	_distributed_message_player_prediction = 1,
	/* every player's unit, every tick (unreliable) */
	_distributed_message_unit_states,
	/* the players' statistics (unreliable) */
	_distributed_message_player_statistics,
	/* what units carry (unreliable) */
	_distributed_message_inventories,
	/* objects created and deleted (reliable) */
	_distributed_message_object_changes,
	/* where objects are (unreliable) */
	_distributed_message_object_states,
	/* the game type's state (reliable) */
	_distributed_message_game_state,
	/* the host's objects all told (reliable, to one client) */
	_distributed_message_objects_synchronized,
	/* a client has loaded the game: it wants the host's objects (reliable) */
	_distributed_message_client_ready,
	/* damage the host dealt, for its clients' effects (unreliable: to the
	machines of the players it concerns, a kill to all) */
	_distributed_message_damage_events,
	/* a client's own players' hits (reliable) */
	_distributed_message_hit_reports,
	/* the vehicle a client's own player drives, every tick (unreliable) */
	_distributed_message_vehicle_prediction,
	/* what players picked up, for their clients to show (reliable, to
	each player's machine) */
	_distributed_message_pickups,
	/* a client's own players' input, every tick, each tick's buttons with
	the next ticks' (unreliable) */
	_distributed_message_player_inputs,
	/* every player's input as the host ran it, every tick, the same way
	(unreliable) */
	_distributed_message_relayed_actions,
	/* the unreliable messages of a tick to one machine, in one datagram */
	_distributed_message_batch,
	/* the host's text to every client, which shows it in red on its
	console (a player dropped for cheating: distributed_note_client_clock) */
	_distributed_message_notice,
	/* a client's Discord user, as its Discord told it (reliable, with its
	ready: distributed_client_send_identity) */
	_distributed_message_client_identity,
	/* every player's ping as the host measures it, every two seconds, for
	the scoreboard (unreliable) */
	_distributed_message_pings,
	/* (Halo 2 mode) where the host's physics props are (a Halo 2 level's
	crates: drums, tires, fusion coils), as they move and every two seconds
	(ragdolls_props.c, unreliable; 50 as Project Ark's). Kept whatever the
	build, as the ones below */
	_distributed_message_props_states = 50,
	/* (Halo 2 mode, port/linux/game/halo2) a Halo 2 level's medals and
	post-game counts, the host's, to its joiners as they change and once a
	second (h2_medals.c, unreliable; 52 as Project Ark's); each machine's
	players' Halo 2 emblems, a joiner's to the host and the host's table to
	every joiner, reliably (h2_emblem_net.c). Only Halo 2 mode's builds send
	them; a build without them drops them as kinds it does not know. The
	numbers are kept whatever the build, so no other kind takes them */
	_distributed_message_h2_medals = 52,
	_distributed_message_h2_emblems = 53,
	/* (Halo 2 mode) dual wielding: a client's take of the weapon nearby in
	its player's left hand, to the host in its next updates, and the host's table of
	every unit's left weapon, to its clients when it changes and twice a
	second (h2_dual_wield.c). Kept whatever the build, as the two above.
	(54 is the lobby's emblems on the connection streams, h2_emblem_net.c,
	56 a dedicated server's playlist there, h2_lobby_info.c, and 58 the
	lobby's nameplates there, h2_nameplate.c) */
	_distributed_message_h2_dual_wield = 55,
	/* (Halo 2 and Halo 3 modes) the host's build stamp, to a machine when it
	has loaded, reliably: a joiner of another build leaves and says why
	(halo2/h2_net_stamp.c). Kept whatever the build, as the ones above; a
	build without it drops it as a kind it does not know */
	_distributed_message_h2_build_stamp = 57,
	/* (Halo 2 mode) held for a client's ask that its host boot a betrayer
	(halo2/h2_betrayal.c; the original's simulation_event_request_player_boot).
	Nothing sends it yet; a build without it drops it as a kind it does not
	know. Kept whatever the build, as the ones above */
	_distributed_message_h2_boot_request = 59,
	/* (Halo 3 mode) each machine's players' Halo 3 appearances - model,
	armour, colours -, a joiner's to the host and the host's table to every
	joiner, reliably (halo2/h3_appearance.c), as Halo 2's emblems are. Kept
	whatever the build, as the three above. (56 is left free: the Halo 2
	lobby's server card uses it on the connection streams) */
	_distributed_message_h3_appearance = 60,
	/* (Halo 3 mode) a Halo 3 level's equipment as the host has it: what each
	player carries, each pickup (there or taken) and each deployed object
	(where, how old, at rest, ended), to its clients, reliably when one
	changes and a dozen of them unreliably twice a second
	(halo2/h3_equipment.c, "the network"). A client that hears it follows
	it; a build without it drops it as a kind it does not know and plays its
	own equipment, as before. Kept whatever the build, as the ones above */
	_distributed_message_h3_equipment = 62,
	/* (Halo 3 mode) host migration (halo2/h3_host_migration.c,
	network.host_migration, off by default): the host's roster to its
	clients, reliably, when the machines change and every few seconds - the
	game's key, and for each machine its index, its address as the host has
	it and its place in the order the machines would take the game over in -
	and the host's goodbye as it leaves. A build without it drops it as a
	kind it does not know, and leaves the game when the host goes, as before */
	_distributed_message_h3_host_migration = 63,
	/* the host's actors' units: their control and state (network_actors.c).
	A number of its own, clear of the kinds upstream adds: a build without
	it drops the message as a kind it does not know, so the network version
	stays upstream's and its players join as before */
	_distributed_message_actor_states = 64,
	/* co-op (a campaign map, no game engine): the host's structure BSP,
	twice a second, for a client to switch to; numbered as actor_states */
	_distributed_message_structure_bsp,
	/* co-op: the host's cinematic, camera and screen fade, every tick
	(network_coop.c) */
	_distributed_message_coop_presentation,
	/* (0.2.0's co-op script sounds; now part of coop_events. The number
	stays taken so a 0.2.0 build never misreads a newer message.) */
	_distributed_message_coop_sounds_retired,
	/* co-op: device group state (network_coop.c) */
	_distributed_message_coop_device_groups,
	/* co-op: which named objects exist on the host (network_coop.c) */
	_distributed_message_coop_object_names,
	/* co-op: a client's vote to skip the cutscene, to the host (network_coop.c) */
	_distributed_message_coop_skip_vote,
	/* co-op: what the host's scripts did once: sounds, titles, HUD text,
	animations (network_coop.c) */
	_distributed_message_coop_events,
	/* co-op: where the host's scenery and machines are, when they move
	(network_coop.c) */
	_distributed_message_coop_object_transforms,
	/* the damage the host's AI units are taking, which their shields'
	flares are drawn by (network_actors.c); 73 in upstream's AI sync too */
	_distributed_message_actor_damage = 73,
	/* co-op: how the host's objects look (their permutations, scale), when
	that changes (network_coop.c) */
	_distributed_message_coop_object_looks,
	/* the flinch and death animations the host picked for its units, which a
	client plays rather than its own picks (network_objects.c) */
	_distributed_message_damage_animations = 75,
	/* co-op: the host's cinematic screen effect (blur, filters, video), when
	it changes and every two seconds (network_coop.c) */
	_distributed_message_coop_screen_effect = 76,
	/* co-op: where the host's devices are (doors, elevators), when they move
	(network_coop.c) */
	_distributed_message_coop_device_states = 77,
	/* OpenCE's text chat, which Delta chat bridges (game/chat.c,
	src/delta_chat_bridge.h): a player's line to the host and the host's line
	(or notice) to a machine that hears it, reliably, each a 68-byte entry;
	and the host's chat settings to each client, a 4-byte entry. 87 to 89 as
	in OpenCE's version of 2026-10-18 */
	_distributed_message_chat_up = 87,
	_distributed_message_chat_down = 88,
	_distributed_message_chat_config = 89,
	/* the host's policy on aiming assist for the mouse and keyboard, reliably
	to a client when it has loaded and when the host's setting changes
	(network.block_mouse_aim_assist): 12 bytes, the header and a 16-bit
	value (1: blocked) and 16 bits of 0. 90 as in OpenCE's network version 32. */
	_distributed_message_aim_assist_policy = 90,
	/* the host's shield effects (glow, light show, overshield), reliably to
	a client when it has loaded and once each game: 12 bytes, the header and
	a 16-bit value (0 stock to 6, 6 each machine's own look from version
	38) and 16 bits of 0, network_rules.c. 91 as in OpenCE's network version
	36; a client takes and keeps it, and draws stock, the one this build
	has. A host announcing 36 or later sends it: stock, or from 38 each
	machine's own (6) */
	_distributed_message_shield_effects = 91,
	/* (Halo 3 mode) Forge with more than one machine (forge/game/
	forge_network.inc, game.forge_hosted): the host's layout, reliably to
	its clients - each object placed (once let go), moved (where it was let
	go, once at rest) or deleted, each of the map's own objects deleted,
	each palette kind's run-time minimum and maximum -, and the whole of it
	to a machine that has loaded; a client's placing, moving and deleting
	asked of the host, reliably, which does them and tells everyone. Halo CE
	and Halo 2 games send and take none of it; a build without it drops it as
	a kind it does not know. 92: the next after the shield effects */
	_distributed_message_h3_forge_edits = 92,

	NUMBER_OF_DISTRIBUTED_MESSAGES
};

/* where a message goes */
enum
{
	_distributed_to_clients,
	_distributed_to_clients_reliably,
	_distributed_to_host,
	_distributed_to_host_reliably,
};

/* how far part of an error is closed rather than jumped (world units): the
host's copy of a client's own player's unit or vehicle, and a client's copy
of the host's units and objects, which it moves half of the way there each
tick, drawn as it goes; further, it is put there, drawn gliding
(network_objects_reconcile). Later Halo engines do the same. */
#define HOST_BLEND_DISTANCE 0.25f
#define HOST_VEHICLE_BLEND_DISTANCE 0.5f
#define REMOTE_BLEND_DISTANCE 1.0f
/* world units: how far a remote unit may be from where the host says
before it is put there, and how far from the origin a unit can be (the
world's, as the camera that follows it has it: observer.c's
valid_world_real) */
#define REMOTE_CORRECTION_TOLERANCE 0.05f
#define UNIT_WORLD_BOUND 5000.0f
#define REMOTE_VEHICLE_BLEND_DISTANCE 2.0f

enum
{
	/* the objects tracked by index: all of them */
	MAXIMUM_TRACKED_OBJECTS = HALO_PORT_MAXIMUM_OBJECTS_PER_MAP,
	MAXIMUM_TRACKED_PLAYERS = HALO_PORT_MAXIMUM_NETWORK_PLAYERS,
	/* a player index in a byte: none */
	NO_PLAYER = 0xFF,
};

/* ---------- structures */

struct distributed_message_header
{
	message_header header;
	byte type;
	byte count;
	long game_time;
};

/* a vector in 16-bit parts: a unit vector's of 1/32767, a velocity's of
1/1024 world units a tick, an angular velocity's of 1/4096 of a radian */
struct distributed_vector
{
	short i;
	short j;
	short k;
};

/* (what goes on the wire, as it is on every machine) */
typedef char distributed_message_header_size_assert[
	sizeof(struct distributed_message_header) == 8 ? 1 : -1];
typedef char distributed_message_header_game_time_offset_assert[
	offsetof(struct distributed_message_header, game_time) == 4 ? 1 : -1];
typedef char distributed_vector_size_assert[sizeof(struct distributed_vector) == 6 ? 1 : -1];

/* (Halo 2 and Halo 3 modes, halo2/h2_tag_map.c) where the kinds' entries
name tags: each such field goes on the wire as the tag's key, by its name,
not this machine's index; an animation of a graph goes as its name's 16-bit
key (its unit's graph, or the graph field before it). Each kind's module
checks its offset */
enum
{
	H2_TAG_MAP_OBJECT_CHANGE_DEFINITION = 8,
	H2_TAG_MAP_DAMAGE_EVENT_DEFINITION = 8,
	H2_TAG_MAP_HIT_REPORT_DEFINITION = 4,
	H2_TAG_MAP_PICKUP_DEFINITION = 4,
	H2_TAG_MAP_PROPS_STATE_DEFINITION = 4,
	H2_TAG_MAP_ACTOR_STATE_SPEECH = 44,
	H2_TAG_MAP_ACTOR_STATE_GRAPH = 48,
	H2_TAG_MAP_ACTOR_STATE_ANIMATION = 52,
	H2_TAG_MAP_DAMAGE_ANIMATION_UNIT = 0,
	H2_TAG_MAP_DAMAGE_ANIMATION = 4,
};

/* ---------- macros */

/* the entries of a type that fit one unreliable message, in a tick's batch
(its header, and the message's size and header but for its message header);
a longer message is split where a batch is full */
#define DATAGRAM_ENTRIES(type) \
	((short)((DATAGRAM_MAXIMUM_SIZE - 2 * sizeof(struct distributed_message_header) - sizeof(word) + \
		sizeof(message_header)) / sizeof(type)))
/* ... and one reliable message (its count a byte) */
#define RELIABLE_ENTRIES(type) \
	((short)MIN(255, (MAXIMUM_MESSAGE_SIZE - sizeof(struct distributed_message_header)) / sizeof(type)))

/* ---------- prototypes/NETWORK_DISTRIBUTED.C */

/* (a host whose game's layout has a checkpoint epoch: network_rules.h,
"chupa-43a's facts") a co-op revert: the next epoch, and its boundary to
every loaded client before anything of it */
void network_distributed_checkpoint_boundary(void);
/* the checkpoint epoch: the host's, a client's last taken (0 none) */
unsigned int network_distributed_epoch(void);
/* the height of a vehicle's up below which its riders leave it on the
ground: 0 (upside down) but in a network game whose layout says another */
real network_distributed_rider_ejection_up(void);

/* sends a message (its header filled in here) where destination says: the
unreliable ones gathered into one datagram a machine each tick */
void distributed_send(void *message, byte type, short count, word size, short destination);
void distributed_client_send_identity(void);
/* ... unreliably to one client (the host) */
void distributed_send_to_machine(long machine_index, void *message, byte type, short count, word size);
/* ... reliably to one client (the host) */
void distributed_send_to_machine_reliably(long machine_index, void *message, byte type, short count, word size);
/* (the host) a text in one client's console and, on a client that shows
its host's notices there, its chat (_distributed_message_notice, as OpenCE's
servers send their server messages): printable ASCII, cut to the notice's
159 characters */
void distributed_send_notice_to_machine(long machine_index, char const *text);
/* (the host) a player's multi-kill as everyone's chat shows it, as the
announcer names it (game_engine.c): two kills a Double Kill, three a Triple
Kill, four or more a Killtacular; nothing on a client, or with the host's
announcer setting off (chat.h's chat_host_announcer) */
void distributed_announce_multiple_kills(long player_index, short multiple_kills);
/* (the host) a player's kills in a row among everyone's chat lines, as the
announcer names them: five a Killing Spree, each five more Running Riot;
nothing on a client, or with the announcer setting off */
void distributed_announce_kills_in_a_row(long player_index, short kills_in_a_row);
/* the player at an absolute index, or NULL */
struct player_datum *distributed_player(short player_index);
/* a player's absolute index for a message, NO_PLAYER for none; and back */
byte distributed_player_to_byte(long player_index);
long distributed_player_from_byte(byte player_index);
/* whether the player is one of this machine's */
boolean distributed_player_is_local(long player_index);
/* the player's living unit, or NONE */
long distributed_living_unit(struct player_datum const *player);
/* whether the player is one of that client machine's (the host) */
boolean distributed_machine_has_player(long machine_index, short player_index);
/* a correction made (this machine moved a unit or vehicle toward the
host's word): what it moved (net_monitor.h's _net_monitor_*), how far
(world units) and whether it moved all the way at once (a snap) */
void distributed_count_correction(int kind, real distance, boolean snap);
/* (the host) the client machines in the game, but for its own; their count */
short distributed_client_machines(long *machine_indices, short maximum);
/* (the host) how long a message takes that client and its answer back, in
ticks (and its jitter), as its players' input messages tell */
real distributed_machine_round_trip_ticks(long machine_index);
/* (the host) that client's round trip, in ticks, smoothed, and its jitter
apart (the default's, and half of it, before it is measured) */
void distributed_machine_round_trip(long machine_index, real *average, real *deviation);
/* (a client) the host's latest tick it has had a message of, NONE for none */
long distributed_latest_host_time(void);
/* (a client) how long the host takes to have this machine's players and
tell it back, in ticks (0 before it is measured) */
real distributed_own_round_trip_ticks(void);
/* (a client) milliseconds since the host's last message this game was
taken, NONE before the first */
long distributed_host_silent_milliseconds(void);
/* a player's ping (the round trip of its machine's messages to the host and
back, as the host measures it) in milliseconds: 0 for the host's own
players, NONE before it is known */
long distributed_player_ping(short player_index);
/* (the host) a client machine's round trip in milliseconds as it measures it,
NONE before it is known */
long distributed_machine_ping_milliseconds(long machine_index);
/* (the host, in its tick) the client machine a player is on, NONE for none
(the host's own players') */
long distributed_player_machine(short player_index);
/* (the host, in its tick) whether the client's players can see the player
(or the player is its own, or it has none alive to see with) */
boolean distributed_machine_sees_player(long machine_index, short player_index);
/* what a message says, checked: a number finite; a point's parts finite
and within bound of the origin; an object's index whole (its identifier
never 0, which any object at the index matches) */
boolean distributed_real_valid(real value);
boolean distributed_point_valid(real_point3d const *point, real bound);
boolean distributed_object_index_valid(long object_index);
/* whether a tag index from the host really is a tag of that group */
boolean distributed_tag_of_group(long tag_index, unsigned long group_tag);
/* the graph's animation, if a graph tag and animation index from the host are valid */
struct animation *distributed_graph_animation(long animation_graph_index, short animation_index);
/* ... an orientation's two axes (unpacked): TRUE when they are one long
and about square, then made exactly so */
boolean distributed_axes_make_valid(real_vector3d *forward, real_vector3d *up);
/* the vectors in 16 bits a part (struct distributed_vector) */
void distributed_vector_pack(real_vector3d const *vector, real scale, struct distributed_vector *result);
void distributed_vector_unpack(struct distributed_vector const *vector, real scale, real_vector3d *result);
#define DISTRIBUTED_UNIT_SCALE 32767.0f
#define DISTRIBUTED_VELOCITY_SCALE 1024.0f
#define DISTRIBUTED_ANGULAR_VELOCITY_SCALE 4096.0f
/* an angle as a 16-bit fraction of a turn, and back (yaw from 0 to 2 pi,
pitch from -pi to pi) */
short distributed_angle_pack(real angle);
real distributed_angle_unpack(short value, boolean signed_angle);
/* shields and health in 16 bits */
word distributed_vitality_pack(real value);
real distributed_vitality_unpack(word value);

/* whether the host's policy blocks the mouse and keyboard's aiming assist
(the view's magnetism) now: the host's setting on a host, the host's word on
a client (blocked until it speaks, or always allowed by a host of a version
that has no such policy), never in single player or the menus */
boolean network_aim_assist_blocked(void);
/* whether the game is played by the rules of the network version or a
later one: a client by its host's advertised version (one not known plays
by the older rules), a host by the number it announces
(delta_legacy_announce) */
boolean network_rules_of_version(unsigned int version);
/* the host's shield look permission (OpenCE's message 113): a dedicated
server's allow_shield_look, set; a player's host's network.allow_shield_look;
always in online co-op */
void network_distributed_set_shield_look_allowed(boolean allowed);
boolean network_distributed_host_allows_shield_look(void);
/* the host's kill feed policy (OpenCE's message 114): a dedicated server's
kill_feed, set; a player's host's network.kill_feed (both on unless set) */
void network_distributed_set_kill_feed_allowed(boolean allowed);
boolean network_distributed_host_allows_kill_feed(void);

/* ---------- prototypes/NETWORK_ACTORS.C */

void network_actors_new_game(void);
/* (the host, after each tick) the units its actors drove this tick, to
each client */
void network_actors_host_tick(void);
/* (a client) the host's word on its actors' units */
void network_actors_handle_states(void const *entries, short count);
word network_actors_entry_size(void);
/* (a client, in its tick where the host runs its actors) each actor's unit
given the control the host last sent for it */
void network_actors_drive(void);

/* ---------- prototypes/NETWORK_COOP.C */

void network_coop_new_game(void);
/* after each tick, on the host and on a client */
void network_coop_host_tick(void);
void network_coop_client_tick(void);
/* the message handlers, and their entry sizes */
word network_coop_presentation_entry_size(void);
void network_coop_handle_presentation(void const *entries, long host_time);
word network_coop_event_entry_size(void);
void network_coop_handle_events(void const *entries, short count);
word network_coop_device_group_entry_size(void);
void network_coop_handle_device_groups(void const *entries, short count);
word network_coop_object_names_entry_size(void);
void network_coop_handle_object_names(void const *entries);
word network_coop_object_transform_entry_size(void);
word network_coop_object_look_entry_size(void);
void network_coop_handle_object_looks(void const *entries, short count);
word network_coop_screen_effect_entry_size(void);
word network_coop_device_state_entry_size(void);
void network_coop_handle_device_states(void const *entries, short count);
void network_coop_handle_screen_effect(void const *entries, short count);
word network_actors_damage_entry_size(void);
void network_actors_handle_damage(void const *entries, short count);
void network_coop_handle_object_transforms(void const *entries, short count);
word network_coop_skip_vote_entry_size(void);
void network_coop_handle_skip_vote(long machine_index, void const *entries);
/* game_sound.c: a sound the host's scripts played */
enum
{
	_coop_sound_impulse,
	_coop_sound_looping_start,
	_coop_sound_looping_stop,
};
void network_coop_note_sound(short kind, long definition_index, long object_index, real scale);

/* ---------- prototypes/NETWORK_OBJECTS.C */

void network_objects_new_game(void);
/* after each tick */
void network_objects_host_tick(void);
word network_objects_damage_animation_entry_size(void);
void network_objects_handle_damage_animations(void const *entries, short count);
void network_objects_client_tick(void);
/* (the host) a client has loaded the game and asks for the host's objects:
again, having failed to make one of them */
void network_objects_client_asked(long machine_index, boolean again);
void network_objects_handle_changes(void const *entries, short count);
void network_objects_handle_synchronized(void);
/* (a client) whether it has the host's objects, and their reset at a newer
checkpoint epoch (FALSE) or at its snapshot's end (TRUE) */
boolean network_objects_client_synchronized(void);
void network_objects_checkpoint_reset(boolean synchronized_again);
/* (Halo 3 mode's host migration: this machine, a client until now, is the host) */
void network_objects_take_over(void);
void network_objects_handle_states(void const *entries, short count);
void network_objects_handle_inventories(void const *entries, short count);
/* (a client) its own player picked up the weapon, to ready once its unit has it */
void network_objects_client_picked_up_weapon(short local_player_index, long unit_index, long definition_index);
void network_objects_handle_vehicle_prediction(long machine_index, void const *entries, short count);
/* (the host) the vehicle predictions come in since the last tick, taken */
void network_objects_apply_vehicle_predictions(void);
word network_objects_entry_size(byte type);
/* whether this client has the host's object at this index */
boolean network_objects_client_has(long object_index);
/* ... or, within blend_distance of it, half of the way there (drawn as it
moves); TRUE when it was put there */
boolean network_objects_reconcile(long object_index, real_point3d const *position, real_vector3d const *forward,
	real_vector3d const *up, real_vector3d const *velocity, real_vector3d const *angular_velocity,
	real blend_distance);
#if defined(HALO_GAME_BROWSER) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_CONSOLE) && !defined(HALO_SWITCH_CONSOLE)
/* a Custom Edition server's objects (port/linux/game/ce_objects.c): one
made as the host's (NONE: it couldn't be), one deleted on its word, and each
tick the others of the server's kinds removed */
struct object_placement_data;
long network_objects_foreign_new(struct object_placement_data *placement);
void network_objects_foreign_delete(long object_index);
void network_objects_foreign_tick(void);
/* the unit's weapon slot holds this weapon (NONE: none), as the server says */
void network_objects_foreign_set_weapon(long unit_index, short weapon_slot, long weapon_index);
#endif
/* a unit in the vehicle's seat as the host has it (NONE: in none) */
void network_objects_set_seat(long unit_index, long vehicle_index, short seat_index);
/* (the host) a vehicle's own looping effect pushes it this tick */
void network_objects_note_own_push(long vehicle_index);
/* (the host) the ticks between sends to a machine of a unit at position, by
how near that machine's players are (network_actors.c) */
short network_objects_send_period(long machine_index, real_point3d const *position);

/* ---------- prototypes/NETWORK_DAMAGE.C */

void network_damage_new_game(void);
/* the host's tables (history, trails, rates): allocated while this machine
hosts (network_game_server_create), FALSE with no memory for them; freed
when it stops (network_game_server_dispose) */
boolean network_damage_host_tables_allocate(void);
void network_damage_host_tables_free(void);
/* the host: a grenade a player's unit threw (units.c), whose damage that
player's machine reports */
void network_damage_note_grenade(long unit_index, short grenade_type);
void network_damage_host_tick(void);
void network_damage_client_tick(void);
void network_damage_handle_events(void const *entries, short count);
void network_damage_handle_reports(long machine_index, void const *entries, short count);
word network_damage_entry_size(byte type);

#ifdef HALO_BIG_ENDIAN
/* ---------- the wire's byte order (a big-endian console)

The messages go as the PCs and the original Xbox send them, each number
little-endian. A big-endian machine (HALO_BIG_ENDIAN: the Xbox 360's and the
Wii U's PowerPC) turns a message into that order as it is sent and back as
it comes (network_distributed.c's distributed_wire_message), entry by entry
by its kind; the entries the netcode packs itself (the units' states, the
relayed actions) are put in that order as they are packed (distributed_put).
A little-endian build has none of this: its structures are the wire's. */

/* count numbers of size bytes each (2 or 4; any other size is left as it
is) at data, each reversed in place; data need not be aligned */
void distributed_wire_swap(void *data, long count, long size);
/* a field of the structure at entry, its numbers of size bytes each */
#define WIRE_SWAP_FIELD(entry, type, field, size) \
	distributed_wire_swap((byte *)(entry) + offsetof(type, field), \
		(long)(sizeof(((type *)0)->field) / (size)), (size))
/* the fields from first to last of the structure at entry, all of them
numbers of size bytes each, with no padding between them */
#define WIRE_SWAP_FIELDS(entry, type, first, last, size) \
	distributed_wire_swap((byte *)(entry) + offsetof(type, first), \
		(long)((offsetof(type, last) + sizeof(((type *)0)->last) - offsetof(type, first)) / (size)), (size))

/* the entries of a module's kinds of message (count of them at entries, of
size bytes in all: only whole entries are turned) between this machine's
order and the wire's, either way (each entry's layout is fixed); FALSE for
a kind not the module's */
boolean network_objects_wire_entries(byte type, byte *entries, short count, long size);
boolean network_damage_wire_entries(byte type, byte *entries, short count, long size);
boolean network_actors_wire_entries(byte type, byte *entries, short count, long size);
boolean network_coop_wire_entries(byte type, byte *entries, short count, long size);
/* (game_engine.c) the game type's state the host sends (game_engine_write_
network_state), between this machine's order and the wire's */
void game_engine_network_state_byte_swap(byte *buffer, long size);

/* (network_distributed.c) a message of size bytes, its message header in
this machine's order (the transport's on both sides), in the other order:
its tick, then its entries by its kind (a kind no module knows, its header
alone). A copy in one of two buffers (one for messages sent, one for those
received), which the next message that way reuses; the message itself if
it is too large to be one. */
void *distributed_wire_copy(void const *message, word size, boolean received);
/* what the netcode packs itself, a number at a time in the wire's order (a
field of several by its parts' size) */
byte *distributed_wire_put(byte *cursor, void const *data, short size, short part);
boolean distributed_wire_take(byte const **cursor, byte const *end, void *data, short size, short part);
#endif

/* the wire's samples are in a little-endian build made to capture them
(HALO_NETWORK_WIRE_CAPTURE) and in a big-endian one with its developer tools
(HALO_CONSOLE_DEBUG_TOOLS, configure.py --console-debug-tools), whose
network_wire_self_test compares them; a big-endian build without them has
the self-test alone, which says so */
#if defined(HALO_NETWORK_WIRE_CAPTURE) || (defined(HALO_BIG_ENDIAN) && defined(HALO_CONSOLE_DEBUG_TOOLS))
#define HALO_NETWORK_WIRE_SAMPLES
#endif

#ifdef HALO_NETWORK_WIRE_SAMPLES
/* ---------- the wire's samples (network_distributed.c's
network_wire_self_test)

A sample of each kind of message, its fields filled one by one with numbers
of their own types' sizes (in this machine's order): a little-endian build
made with HALO_NETWORK_WIRE_CAPTURE writes their bytes, which are the wire's
(wire_samples.h); a big-endian one turns its own into the wire's order and
compares. */
/* the field (of size bytes: a byte, a short or a long) given the next
number */
void wire_sample_set(void *field, long size);
#define WIRE_SAMPLE(field) wire_sample_set(&(field), (long)sizeof(field))
/* ... each element of an array of them */
void wire_sample_array(void *array, long count, long size);
#define WIRE_SAMPLES(array) \
	wire_sample_array(array, (long)(sizeof(array) / sizeof((array)[0])), (long)sizeof((array)[0]))
#define WIRE_SAMPLE_VECTOR(vector) (WIRE_SAMPLE((vector).i), WIRE_SAMPLE((vector).j), WIRE_SAMPLE((vector).k))
/* each module's sample entries of a kind (two, or one of a kind its
handler reads one of): their bytes, 0 for a kind not the module's */
word network_objects_wire_sample(byte type, byte *entries);
word network_damage_wire_sample(byte type, byte *entries);
word network_actors_wire_sample(byte type, byte *entries);
word network_coop_wire_sample(byte type, byte *entries);
#endif

/* network_distributed.c's hooks into its sends (each on the line it goes
with, so that a little-endian build's code is what it was): nothing on a
little-endian machine */
#ifdef HALO_BIG_ENDIAN
#define WIRE_MESSAGE(message, size) distributed_wire_copy(message, size, FALSE)
#define WIRE_MESSAGE_OUT(message, size) ((message) = WIRE_MESSAGE(message, size))
#define WIRE_HEADER_OUT(header) WIRE_SWAP_FIELD(header, struct distributed_message_header, game_time, sizeof(long))
#define WIRE_WORD_OUT(value) distributed_wire_swap(value, 1, sizeof(word))
/* (the one prefix, the relayed actions' update: a long) */
#define WIRE_PREFIX_OUT(prefix, size) distributed_wire_swap(prefix, (size) == sizeof(long) ? 1 : 0, sizeof(long))
#define distributed_put(cursor, data, size) distributed_wire_put(cursor, data, size, size)
#define distributed_take(cursor, end, data, size) distributed_wire_take(cursor, end, data, size, size)
#define distributed_put_parts(cursor, data, size, part) distributed_wire_put(cursor, data, size, part)
#define distributed_take_parts(cursor, end, data, size, part) distributed_wire_take(cursor, end, data, size, part)
#else
#define WIRE_MESSAGE(message, size) (message)
#define WIRE_MESSAGE_OUT(message, size)
#define WIRE_HEADER_OUT(header)
#define WIRE_WORD_OUT(value)
#define WIRE_PREFIX_OUT(prefix, size)
#define distributed_put_parts(cursor, data, size, part) distributed_put(cursor, data, size)
#define distributed_take_parts(cursor, end, data, size, part) distributed_take(cursor, end, data, size)
#endif

/* port: OpenCE's lobby kinds (network_rules.h's NETWORK_RULES_LOBBY_*):
one entry (body_size bytes) sent reliably to the machine, or the host (NONE),
under a header of no tick and no checkpoint, as the game's layout has it (the
size sent, 0 for none); and a message heard (from the machine, or the host,
NONE): TRUE when it is one of the lobby kinds, handled (the chat bridge's,
opence_wire_lobby.c's) or dropped (in a round, or not over the sender's
stream) */
int network_distributed_lobby_send(long machine_index, byte type, void const *body, int body_size);
/* ... whether this machine is between a network game's rounds, in its lobby
(the main menu's scene runs behind it as a game) or loading the next: no
round is played */
boolean network_distributed_between_rounds(void);
boolean network_distributed_lobby_message(long machine_index, void const *message, word size, boolean from_stream);

#endif // __NETWORK_DISTRIBUTED_H
