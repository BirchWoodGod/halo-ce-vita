/*
RAGDOLLS_PROPS.C

Physics props (halo2.physics, HALO_H2_PHYSICS: "full" on the PC,
"reduced" on the Vita, "off"): a Halo 2 level's crates move. Halo 2 gives
its 'bloc' objects (crates: drums, tires, pallets, packing crates, the
dumpster, concrete chunks, coconuts, fusion coils, the main crane, the
hinge lights, the awnings) Havok rigid bodies, from their physics models
(phmo): a mass, a centre of mass, an inertia, damping, and for some
constraints that hinge them to the world or to each other. Its scenery
(parapets, pillars, palm trees, bushes) is fixed. This engine has no
Havok; h2_level.c makes every crate this engine's scenery, fixed where the
level placed it, with its collision model.

Here each crate moves as Halo 2's does, with the small
position-based solver (ragdolls_solver.c) where the build has no Jolt, or
HALO_PHYSICS_ENGINE names it (with Jolt, the default: each a rigid body with
its physics model's shapes, "the second engine" below): a crate is a handful of particles at its corners
(a box: 26 - its corners, its edges' and faces' middles -, from its collision
model's bounds; a round one - a drum, a
tire, a fusion coil - two rings about its round axis) held in its shape by
the ragdolls' shape matching (one rigid part), stepped twice a tick with
the game's gravity, meeting the structure and the other objects through
the game's own collision tests, with Coulomb friction; its fitted rotation
and middle are the scenery object's place each tick (object_set_position),
so its collision moves with it, and what players, vehicles and projectiles
meet is where it is drawn.

What moves one (the machine that runs the game only):
- a blow (ragdolls_note_damage), Halo 2's rule: a
  change of velocity of the damage effect's instantaneous acceleration
  times the crate's acceleration scale (obje 0x14), none at or under 0.3
  world units a second, whatever its mass - a shot or a melee blow along
  the shot at the point nearest the line, so it turns as well as moves; an
  explosion's away from the epicentre lifted 0.15, wherever in its radius
  (a rocket throws a 55 gallon drum 2.75 x 2 = 5.5 wu/s, a battle rifle
  round nudges it 0.4, an SMG round does not move it);
- a unit walking or driving into it: a living biped's motion (or, against
  the crate already, where it means to go: its throttle) or a vehicle's,
  met with the game's own vector test, pushes it as a body of the unit's
  mass meeting one of the crate's would (a tire flies from a Warthog, a
  packing crate barely moves for a Spartan);
- another prop it strikes, as it was struck.
A prop comes to rest (asleep, costing nothing) when no particle has moved
1.5 mm a tick for half a second (a third on the reduced tier), or after
twenty seconds awake (ten); the most awake at once is 24 (6 reduced), the
one awake longest put to sleep for a new one. Every prop starts asleep, as
Halo 2's do: a level costs nothing until something is knocked.

The network: the props are game state, the host's. Only the host (or a
game played alone) steps them; it tells its clients each awake prop's place
every tick, each one come to rest three times as it does, and every prop
ever moved again every two seconds (a joiner, a lost message), by the
scenery's index and definition (every machine places the level's scenery
at the same indices as it loads); a client puts its copy there and never
steps one itself (its own blows and pushes are the host's to deal). A
build without props drops the message as a kind it does not know.

Each step is deterministic for a machine - no random numbers, a fixed
order -, and only one machine steps them, so there is nothing to keep in
step but the host's word.

The hinged props (the main crane's arm and its link, the hinge lights,
the awnings) turn about their joints instead, later in this file: the
host's too, sent as their angles in the same message.

Conveyors (Elongation's crate belts, Colossus's can belts): a Halo 2
structure BSP's collision material may name a conveyor surface (its
conveyor surface index, 0x0A; the BSP's conveyor surfaces at 0xB4, 0x18
each: u, v - the world's step for a unit of its texture's u and v). The
belt moves as its shader's base map slides (the shader's map animations:
"bitmap translation x" and "y", a ramp each period): its velocity is
-(u x the u slide's rate + v x the v slide's), world units a second
(Elongation's 0.48, Colossus's 0.45 to 0.66: each crate carried toward
its eraser, each can toward the pit). A prop on one rides it, carried each
tick by the belt's motion - awake, as it is stepped; asleep, its object
moved and the belt under it looked at again every few ticks, woken to
fall when it is gone. Its clients carry it too, between the host's
places. The props a script makes (object_create: the cans, the crates)
are found as they are made, the host wakes them to fall, and they are not
put back when they fall far (the pit's kill volume deletes them).

HALO_H2_PHYSICS_LOG=1: a line each time a prop wakes, sleeps or is moved
by the network, its cost every ten seconds while any is awake; =2 the
props found at a map's start; =3 each awake prop every tenth tick.
"@props ..." test commands (main.c, HALO_TEST_COMMANDS): list, boom NAME [n] [dx dy
dz], shoot NAME [n], push NAME n vx vy vz, hash, stats.
*/

#include "cseries.h"
#include "real_math.h"
#include "objects/objects.h"
#include "objects/object_definitions.h"
#include "game/game_globals.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "models/model_definitions.h"
#include "units/units.h"
#include "units/bipeds.h"
#include "units/biped_definitions.h"
#include "physics/collisions.h"
#include "physics/collision_model_definitions.h"
#include "physics/breakable_surfaces.h"
#include "physics/physics_definitions.h"
#include "h2_vehicle_physics.h"
#include "physics/collision_bsp_definitions.h"
#include "structures/structure_bsp_definitions.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "game/game.h"
#include "game/players.h"
#include "game/game_globals.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "cache/cache_files.h"
#include "render_epoch.h"
#include "ptick.h"
#include "objects/object_lights.h"
#include "effects/effects.h"
#include "network_distributed.h"
#include "network_wire.h"

#include "ragdolls_solver.h"
#include "ragdolls_props.h"
#include "h2_jolt_ragdoll.h"
#include "h2_physics_jolt.h"
#include "h2_player_body.h"
#ifdef HALO_JOLT
#include "h2_jolt_hull.h"
#endif
#include "ragdolls.h"
#include "h2_cache.h"
#include "h2_damage.h"
#include "h2_level.h"
#include "h2_object_sleep.h"
#include "h2_phantoms.h"
#include "h2_build_heap.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* port/linux/src/port_config.c */
const char *config_string(const char *name);
extern volatile unsigned long halo_settings_generation;
void platform_log(const char *format, ...);
unsigned long long vita_host_time_us(void);
/* physics.c: world units a tick, each tick */
extern real global_gravity;
/* cache_files.c */
char const *cache_files_map_directory(void);
/* damage.c */
void area_of_effect_cause_damage(struct damage_data *damage, long ignore_object_index);
void damage_data_new(struct damage_data *damage, long definition_index);
/* (C99's, which the game's gnu89 headers leave undeclared; sinf, cosf, acosf and atan2f are
halo_math.h's, the same bits on every port) */
float sqrtf(float x);
float fabsf(float x);
float floorf(float x);

/* ---------- constants */

enum
{
	PROPS_MAXIMUM = 128,
	PROPS_MAXIMUM_KINDS = 32,
	PROPS_MAXIMUM_PARTICLES = 48,
	/* the awake props' particles, a pool (an asleep prop has none) */
	PROPS_BODIES = 24,
	PROPS_SUBSTEPS = 2,
	PROPS_ITERATIONS = 2,
	/* still this long, asleep (full; reduced) */
	PROPS_SLEEP_TICKS_FULL = 15,
	PROPS_SLEEP_TICKS_REDUCED = 10,
	/* awake this long at most */
	PROPS_AWAKE_TICKS_FULL = 20 * TICKS_PER_SECOND,
	PROPS_AWAKE_TICKS_REDUCED = 10 * TICKS_PER_SECOND,
	/* awake at once */
	PROPS_ACTIVE_FULL = 24,
	PROPS_ACTIVE_REDUCED = 6,
	/* a round prop's particles a ring */
	/* (a ring of n tips over its flats on a slope steeper than 180/n
	degrees: 24 rolls down 7.5, 12 down 15) */
	PROPS_RING_FULL = 24,
	PROPS_RING_REDUCED = 12,
	/* the network: a prop come to rest sent this many times, this far apart;
	every prop ever moved every this often (each at its own tick of it), so
	many a message */
	PROPS_REST_REPEATS = 3,
	PROPS_REST_REPEAT_TICKS = 10,
	PROPS_REFRESH_TICKS = 2 * TICKS_PER_SECOND,
	PROPS_STATES_PER_MESSAGE = 32,
	/* a client's copy moved by the host: its poses copied this long after */
	PROPS_CLIENT_MOVING_TICKS = TICKS_PER_SECOND,
	/* the hinged props' joints */
	PROPS_MAXIMUM_JOINTS = 2,
	PROPS_MAXIMUM_SWINGS = 16,
	PROPS_SWING_NODES = 32,
};

enum
{
	_prop_free = 0,
	_prop_asleep,
	_prop_awake,
};

enum
{
	_props_tier_off = 0,
	_props_tier_reduced,
	_props_tier_full,
};

/* the joint types (Halo 2's phmo: limited hinges at 0xE8, ball and
sockets at 0xF0, ragdoll constraints at 0xB8) */
enum
{
	_props_joint_hinge = 0,
	_props_joint_ball,
	_props_joint_ragdoll,
};

/* the props' particles' radius (2 cm) and their tests' surfaces: the
structure seen from the front (not its invisible player clipping), the
objects one stands on or against */
#define PROPS_PARTICLE_RADIUS 0.02f
#define PROPS_COLLISION_FLAGS \
	(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) | \
	FLAG(_collision_test_ignore_invisible_surfaces_bit) | FLAG(_collision_test_objects_bit) | \
	FLAG(_collision_test_objects_bipeds_bit) | FLAG(_collision_test_objects_vehicles_bit) | \
	FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit))
/* the units' pushes: a vector that meets scenery only */
#define PROPS_CONTACT_FLAGS \
	(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) | \
	FLAG(_collision_test_objects_scenery_bit))
/* (and a swing's: the swinging props are this engine's machines) */
#define PROPS_SWING_CONTACT_FLAGS \
	(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) | \
	FLAG(_collision_test_objects_machines_bit))
/* moved less than this in a tick (1.5 mm): still */
#define PROPS_STILL 0.0005f
/* (a slow body's rest, as Halo 2's bodies come to it: a body
creeping - a drum on its side rocking or rolling down a slope of a degree
- is put to sleep when its middle moved less than this in a second, its
corners less than twice that) */
#define PROPS_CREEP 0.02f
#define PROPS_CREEP_TICKS TICKS_PER_SECOND
/* air drag a step */
#define PROPS_AIR_DAMPING 0.998f
/* world units a tick from metres a second */
#define PROPS_SPEED(metres_per_second) ((metres_per_second) / 3.048f / TICKS_PER_SECOND)
/* the fastest a blow throws a prop (Halo 2 has no cap of its own: its
largest blow, a fusion coil's blast on a small drum, 16 world units a
second; this is the solver's safety), the fastest a unit's push does, and
the most it turns one a tick (radians) */
#define PROPS_MAXIMUM_SPEED PROPS_SPEED(60.0f)
#define PROPS_PUSH_MAXIMUM_SPEED PROPS_SPEED(9.0f)
#define PROPS_MAXIMUM_TURN 0.5f
/* the mass of a biped and of a vehicle pushing (Halo 2's: a Spartan's
phmo, a Warthog's, kilograms), and the most of a unit's speed a prop is
given (a light one bounces ahead of a vehicle) */
#define PROPS_BIPED_MASS 110.0f
#define PROPS_VEHICLE_MASS 1500.0f
#define PROPS_PUSH_MOST 1.25f
/* lighter than this, a prop a moving vehicle is about to strike is let
through (it would stop a Warthog dead, as a wall: CE's vehicles meet
scenery so) and knocked ahead of it; the vehicle's body taken as this share
of its bounding sphere, looked ahead this many ticks; let through at most
this long */
#define PROPS_VEHICLE_PASS_MASS 1200.0f
#define PROPS_VEHICLE_BODY_SHARE 0.6f
#define PROPS_VEHICLE_LOOK_TICKS 4.0f
#define PROPS_PASSABLE_MOST_TICKS 90
/* a biped standing against a prop, meaning to go into it: how fast it
pushes (a walk, 2 m/s) */
#define PROPS_BIPED_PUSH_SPEED PROPS_SPEED(2.0f)
/* the explosion's throw: its acceleration's share given a prop of the
reference mass, scaled by the square root of its mass against it */
#define PROPS_REFERENCE_MASS 186.0f
#define PROPS_EXPLOSION_SHARE 0.45f
/* Halo 2's damage impulse on a crate: the damage
effect's instantaneous acceleration times the crate's acceleration scale
(obje 0x14), a change of velocity in world units a second - none at or
under this - along the damage's direction, area damage's lifted 0.15 */
#define H2_OBJECT_ACCELERATION_SCALE 0x14
#define PROPS_H2_IMPULSE_LEAST 0.3f
#define PROPS_H2_AREA_LIFT 0.15f
/* a shot's least push (1 m/s for the reference mass) and a melee blow's
(4 m/s) */
#define PROPS_SHOT_SPEED PROPS_SPEED(1.0f)
#define PROPS_MELEE_SPEED PROPS_SPEED(4.0f)
/* fallen below the world, or this far from where it was placed: put back
and at rest */
#define PROPS_LOST_DISTANCE 300.0f

/* ---------- structures */

/* a joint of a hinged prop (its node's turn about a pivot, from Halo 2's
constraint) */
struct props_joint
{
	short type;
	short node;                 /* Halo 2's phmo node of the body that turns */
	short parent;               /* ... the body it hangs from (NONE: the world) */
	real_point3d pivot;         /* in the body's node space */
	real_vector3d axis;         /* a hinge's, in the body's node space */
	/* a hinge's angle's zero: frame A's forward in the body's node space,
	frame B's in its parent body's (the world's: the object's) */
	real_vector3d reference;
	real_vector3d parent_reference;
	real minimum, maximum;      /* radians, Halo 2's (Havok's: B's turn from A) */
	/* frame A's left, and frame B's left and up (reference and axis are A's
	forward and up, parent_reference B's forward), and a ragdoll
	constraint's limits: the low and high of its twist (about forward), its
	cone (about left) and its plane (about up), radians */
	real_vector3d left, parent_left, parent_axis;
	real limits[6];
	/* a hinge's name (a string id), and whether a damage section holds it
	fast until that section is destroyed (the model's damage constraints:
	the main crane's arm, held by its pin) */
	unsigned long name_sid;
	boolean held;
	real mass;
	real_point3d center_of_mass;   /* in the body's node space */
	real inertia;               /* about the axis */
	real damping;
	char node_name[32];
	/* the body's node and its parent body's among the render model's (this
	engine's model's) nodes: NONE not found / the world */
	short render_node;
	short render_parent;
};

/* a Halo 2 crate's physics (its phmo), by its name */
struct props_kind
{
	char name[64];
	/* the damage section that holds joints fast (props_joint held): its
	vitality, Halo 2's (the model's maximum vitality times the section's
	share), the damage left when its response fires (its threshold), its
	region's name (a render node of the name: where it is struck), its
	transition effect's tag name */
	boolean holds;
	real hold_vitality;
	real hold_threshold;
	boolean hold_thin;          /* (its section's material thin metal, not thick: the damage table) */
	boolean hold_marker;        /* (a target of that section: a blast in its radius counts again) */
	char hold_region[32];
	char hold_effect[128];
	real mass;
	real linear_damping, angular_damping;
	short motion_type;
	short body_count;
	boolean dynamic;
	short joint_count;
	struct props_joint joints[PROPS_MAXIMUM_JOINTS];
	struct ragdolls_solver_friction friction;
	/* Halo 2's physics material (its phmo's first material, the globals'
	material of that name): friction, restitution */
	char material[48];
	real material_friction;
	real restitution;
	/* Halo 2's body: its inertia tensor's diagonal (its own frame, the
	object's for a crate of one node) and centre of mass */
	real inertia[3];
	real_point3d center_of_mass;
	/* Halo 2's acceleration scale (obje 0x14): a blow's velocity change
	is the damage's acceleration times it */
	real acceleration_scale;
	/* Halo 2's convex hull (its one polyhedron's vertices, the object's
	space; 0: a box or no polyhedron) */
	short hull_count;
	real_point3d hull[PROPS_MAXIMUM_PARTICLES];
	/* Halo 2's rigid body as it is (one body, a loose prop): its shapes in
	props_shapes' pool (first, count; 0: none read), its whole inertia tensor
	(kg world units^2 about its centre of mass, its own axes) */
	short shape_first, shape_count;
	real inertia_tensor[9];
	/* where the body's node rests in the object's frame (added to the
	shapes, the hull and the centre of mass as they were read) */
	real_vector3d node_offset;
};

/* what every tick's walks over all the props read
(ragdolls_props_tick's, the vehicles' and units' passage, the Jolt tick, the
render's moving test) first, in the prop's first 32 bytes - a Vita cache
line, each prop on its own lines (aligned): Cairo's 86 props were walked
5-6 times a tick, each walk on another line of a ~1 KB prop (its particle
shape first), ~3 lines a prop a tick missed (callgrind, the Vita's caches).
The same fields, the same values: only where they sit in the struct (a
static of this file, not the game state) */
struct props_prop
{
	long object_index;
	long definition_index;
	short kind;
	short state;
	/* (HALO_PHYSICS_ENGINE=jolt) its body, NONE none (where it was put
	last: jolt_position, below) */
	int jolt_body;
	/* the network: moved this tick; ever moved; ticks since it came to rest
	(NONE: not resting); a client: the tick its copy was last moved
	(client_moved_time, below) */
	long rest_ticks;
	/* let through by vehicles this many ticks more (_object_no_collisions_bit
	set: every machine decides it alike, from the vehicles near) */
	short passable_ticks;
	short passable_age;
	/* riding a conveyor: its motion (belt, below), world units a tick (ticks
	until the belt under it is looked at again, asleep); made by a script, by
	its name (it falls as far as it falls) */
	short belt_check_ticks;
	boolean moved;
	boolean ever_moved;
	boolean riding;
	/* settled as the map began (each is woken once to come to rest where
	the level put it: Halo 2 settles its crates as a map loads -
	its own frames show pallets flat and tires lying where the
	scenario has them tilted or a little above the ground); awake settling
	as the map began: not carried - a crate the level placed on a belt
	stays, as Halo 2's resting bodies do, till knocked */
	boolean settled;
	boolean settling;
	boolean made_by_name;
	/* (the rest: past the first line) */
	/* placed in the air, nothing under it for 3 wu: one a phantom may hold
	up (Midship's platform) */
	boolean hung;
	/* ... and was in such a phantom at its last tick awake */
	boolean held;
	/* (Jolt, one a phantom holds) the ticks it has been nearly still; the
	bipeds on it this tick - how many, and the sum of where they stand from
	its origin - and those as it was last awake */
	short hold_still_ticks;
	/* (one a phantom holds: its up's lean along its placed forward at the
	last tick) */
	real hold_roll;
	short ride_count, rest_ride_count;
	real_point3d ride_sum, rest_ride_sum;
	short particle_count;
	short still_ticks;
	long awake_ticks;
	/* (the low frequency test: the middle and the first particle a second
	ago) */
	real_point3d creep_middle, creep_corner;
	long creep_ticks;
	unsigned long woken;
	/* (the shape, in the object's own space: each particle's place; their
	middle) */
	real_point3d local[PROPS_MAXIMUM_PARTICLES];
	real_point3d local_middle;
	real radius;                /* about the middle */
	/* its particles' radius: small at a box's corners, large about a round
	one's rings (their outline nearly its circle, so it rolls rather than
	resting on the flats between them) */
	real particle_radius;
	/* round: its axis among its own (0..2: a drum's, a tire's), a ball
	(-1), or not round (-2); its rolling radius and its rolling inertia's
	share k (I = k m r^2: a ball 0.4, a cylinder 0.5, a tire 0.8) */
	short round_axis;
	real rolling_radius;
	real rolling_k;
	/* its shape a box (its collision model's bounds, 26 particles): what other
	props meet it as (props_box_contact) */
	boolean box;
	/* (awake) the particles, their places about the middle in the
	orientation it woke in, the fitted rotation since */
	struct ragdoll_particle *particles;     /* (awake: its body's, the pool's) */
	real_vector3d *rest;
	short body;
	real quaternion[4];
	real_vector3d wake_forward, wake_up;
	/* where the level placed it (lost: put back) */
	real_point3d placed;
	real_vector3d placed_forward, placed_up;
	/* (the network's: rest_ticks, above) */
	long client_moved_time;
	/* (Jolt: a round one's radius and half length, in the object's units;
	its collision model's bounds) */
	real round_radius, round_half;
	real low[3], high[3];
	/* (Jolt) where its body was put last, to see another's moves (a test's
	put, the network's) */
	real_point3d jolt_position;
	real_vector3d jolt_forward, jolt_up;
	/* (riding a conveyor: above) */
	real_vector3d belt;
} __attribute__((aligned(32)));

typedef char props_prop_first_line_assert[offsetof(struct props_prop, made_by_name) < 32 ? 1 : -1];

/* one prop's place on the wire (36 bytes); a named prop's name, + 1 (0:
none): one a Halo 2 level's scripts make (Colossus's cans, Elongation's
crates) is made on each machine as it is told, at an object index of its
own, and found by its name */
struct props_network_state
{
	long object_index;
	long definition_index;
	real_point3d position;
	struct distributed_vector forward;
	struct distributed_vector up;
	word flags;
	word name;
};

typedef char props_network_state_size_assert[sizeof(struct props_network_state) == 36 ? 1 : -1];

/* a swinging prop's state, in a props message's slot (its flags where a
prop's are, the swing bit set): its joints' angles, each joint's axes in
turn (the main crane's arm and link, a light's two, an awning's one) */
struct props_network_swing_state
{
	long object_index;
	long definition_index;
	real angles[PROPS_MAXIMUM_JOINTS * 2];
	byte unused[8];
	word flags;
	word pad;
};

typedef char props_network_swing_state_size_assert[
	sizeof(struct props_network_swing_state) == sizeof(struct props_network_state) &&
	offsetof(struct props_network_swing_state, flags) == offsetof(struct props_network_state, flags) ? 1 : -1];
/* (its definition goes as its tag's key: h2_tag_map.c) */
typedef char props_network_state_definition_offset_assert[
	offsetof(struct props_network_state, definition_index) == H2_TAG_MAP_PROPS_STATE_DEFINITION &&
	offsetof(struct props_network_swing_state, definition_index) == H2_TAG_MAP_PROPS_STATE_DEFINITION ? 1 : -1];

struct props_network_message
{
	struct distributed_message_header header;
	struct props_network_state states[PROPS_STATES_PER_MESSAGE];
};

enum
{
	_props_network_state_at_rest_bit = 0,
	/* (a swinging prop's: struct props_network_swing_state) */
	_props_network_state_swing_bit = 1,
	/* (a swing's: its holding section destroyed) */
	_props_network_state_released_bit = 2,
	/* riding a conveyor: the client carries it on between the host's places */
	_props_network_state_riding_bit = 3,
};

/* Halo 2's physics materials (shared.map's globals, matg at 0x150, 0xB4
each: name 0, friction 0x1C, restitution 0x20, density 0x24) */
enum { PROPS_MAXIMUM_MATERIALS = 256 };
static struct
{
	short count;
	struct { char name[48]; real friction, restitution, density; } entries[PROPS_MAXIMUM_MATERIALS];
} props_materials;

/* (the prop props_step steps now: props_wake does not put it to sleep) */
static struct props_prop *props_stepping;

/* the awake props' bodies: their particles and rest shapes */
static struct
{
	short owner;                /* the prop's slot, NONE: free */
	struct ragdoll_particle particles[PROPS_MAXIMUM_PARTICLES];
	real_vector3d rest[PROPS_MAXIMUM_PARTICLES];
} props_bodies[PROPS_BODIES];

/* (the swinging props, later in the file) */
static void props_swing_note_damage(long object_index, struct damage_data const *damage);
static void props_turn(real_vector3d const *v, real_vector3d const *axis, real angle, real_vector3d *result);
static void props_matrix_point(real_matrix4x3 const *m, real_point3d const *local, real_point3d *world);
static boolean props_swing_posed(long object_index);
static short props_swings_network_states(struct props_network_state *states, short room, short *cursor, boolean refresh);
static void props_swing_network_apply(struct props_network_swing_state const *state);

/* (HALO_PHYSICS_ENGINE=jolt: the props' second engine, later in the file;
without HALO_JOLT never on) */
static boolean props_jolt_on(void);
#ifdef HALO_JOLT
static boolean props_jolt_wake(struct props_prop *prop, char const *why);
static void props_jolt_sleep(struct props_prop *prop);
static void props_jolt_middle(struct props_prop const *prop, real_point3d *middle, real_vector3d *velocity);
static void props_jolt_push(struct props_prop *prop, real_point3d const *point, real_vector3d const *dv);
static void props_jolt_build(void);
static void props_jolt_add_made(struct props_prop *prop);
static void props_jolt_remove_freed(struct props_prop *prop);
static void props_jolt_release(void);
static void props_jolt_tick(void);
static void props_jolt_stats_log(char const *why);
#endif

/* ---------- globals */

static struct
{
	char map_name[64];
	short kind_count;
	struct props_kind kinds[PROPS_MAXIMUM_KINDS];
	/* the props of this map (found at its first tick) */
	unsigned long map_generation;
	boolean found;
	short count;
	struct props_prop props[PROPS_MAXIMUM];
	/* by an object's absolute index, its prop's slot plus one */
	unsigned char slot_by_object[MAXIMUM_OBJECTS_PER_MAP];
	unsigned long ticks;
	unsigned long sequence;
	short refresh_cursor;
	/* the props still to settle as the map began */
	short unsettled;
} props;

/* the level's conveyors (ragdolls_props_map_loaded): each BSP's collision
materials that move, their velocity (world units a second) */
enum
{
	PROPS_MAXIMUM_CONVEYORS = 64,
	/* (asleep, riding: the belt under it looked at this often) */
	PROPS_BELT_CHECK_TICKS = 6,
	/* (riding: its place sent this often; the client carries it between) */
	PROPS_RIDING_SEND_TICKS = 10,
	/* the objects a script made since the last tick (props_made_by_name) */
	PROPS_MAXIMUM_MADE = 32,
};

static struct
{
	short count;
	struct { short bsp; short material; real_vector3d velocity; } entries[PROPS_MAXIMUM_CONVEYORS];
} props_conveyors;

static struct
{
	short count;
	long objects[PROPS_MAXIMUM_MADE];
} props_made;

static struct
{
	unsigned long woken, slept, steps, rays, pushes, blows, lost, sent, received;
	unsigned long window_ticks;
	unsigned long long window_us, window_most_us, busy_us;
	unsigned long busy_ticks;
	short most_awake;
} props_stats;

/* ---------- settings */

static short props_tier_value = -1;

static short props_tier(
	void)
{
	static unsigned long settings_seen;

	if (props_tier_value < 0 || settings_seen != halo_settings_generation)
	{
		char const *setting = HALO_ENV_ONCE("HALO_H2_PHYSICS");

		settings_seen = halo_settings_generation;
		if (!setting || !*setting)
			setting = config_string("halo2.physics");
		if (!setting || !*setting)
		{
#ifdef HALO_VITA
			setting = "reduced";
#else
			setting = "full";
#endif
		}
		if (!strcasecmp(setting, "off") || !strcmp(setting, "0") || !strcasecmp(setting, "false"))
			props_tier_value = _props_tier_off;
		else if (!strcasecmp(setting, "reduced") || !strcasecmp(setting, "vita"))
			props_tier_value = _props_tier_reduced;
		else
			props_tier_value = _props_tier_full;
	}
	return props_tier_value;
}

static short props_active_cap(
	void)
{
	char const *setting = HALO_ENV_ONCE("HALO_H2_PHYSICS_ACTIVE");

	if (setting && *setting)
		return (short)PIN(atoi(setting), 1, props_jolt_on() ? PROPS_MAXIMUM : PROPS_BODIES);
	/* (Jolt: every prop a body of its own - one put to sleep to make room
	would hang where it was, in the air) */
	if (props_jolt_on())
		return PROPS_MAXIMUM;
	return props_tier() == _props_tier_full ? PROPS_ACTIVE_FULL : PROPS_ACTIVE_REDUCED;
}

static int props_log_level(
	void)
{
	static int level = -1;

	if (level < 0)
	{
		char const *setting = HALO_ENV_ONCE("HALO_H2_PHYSICS_LOG");

		level = setting ? atoi(setting) : 0;
	}
	return level;
}

/* the machine that runs the game: the host of a network game, or a game
played alone (a client only follows the host) */
static boolean props_authority(
	void)
{
	return game_connection() != _game_connection_network_client;
}

/* ---------- vectors */

static real props_dot(real_vector3d const *a, real_vector3d const *b)
{
	return a->i * b->i + a->j * b->j + a->k * b->k;
}

static void props_cross(real_vector3d const *a, real_vector3d const *b, real_vector3d *result)
{
	real_vector3d c;

	c.i = a->j * b->k - a->k * b->j;
	c.j = a->k * b->i - a->i * b->k;
	c.k = a->i * b->j - a->j * b->i;
	*result = c;
}

static void props_between(real_point3d const *from, real_point3d const *to, real_vector3d *result)
{
	result->i = to->x - from->x;
	result->j = to->y - from->y;
	result->k = to->z - from->z;
}

static real props_length(real_vector3d const *v)
{
	return sqrtf(props_dot(v, v));
}

static real props_distance(real_point3d const *a, real_point3d const *b)
{
	real_vector3d v;

	props_between(a, b, &v);
	return props_length(&v);
}

static real props_normalize(real_vector3d *v)
{
	real length = props_length(v);

	if (length > 1e-12f)
	{
		v->i /= length;
		v->j /= length;
		v->k /= length;
	}
	return length;
}

static void props_move(real_point3d *point, real_vector3d const *v, real scale)
{
	point->x += v->i * scale;
	point->y += v->j * scale;
	point->z += v->k * scale;
}

static boolean props_finite(real_point3d const *p)
{
	volatile real x = p->x, y = p->y, z = p->z;

	return x - x == 0.f && y - y == 0.f && z - z == 0.f;
}

/* an object's frame: forward, left, up */
static void props_object_axes(real_vector3d const *forward, real_vector3d const *up, real_vector3d axes[3])
{
	axes[0] = *forward;
	props_cross(up, forward, &axes[1]);
	axes[2] = *up;
}

/* an object's scale (0, as some placed objects carry: 1 - the props'
shapes all fell to a point with 0, and slid about without turning) */
static real props_object_scale(struct object_datum const *object)
{
	return object->object.scale > 0.001f ? object->object.scale : 1.f;
}

/* a point of the object's own space in the world */
static void props_local_to_world(real_point3d const *origin, real_vector3d const axes[3], real scale,
	real_point3d const *local, real_point3d *world)
{
	world->x = origin->x + scale * (axes[0].i * local->x + axes[1].i * local->y + axes[2].i * local->z);
	world->y = origin->y + scale * (axes[0].j * local->x + axes[1].j * local->y + axes[2].j * local->z);
	world->z = origin->z + scale * (axes[0].k * local->x + axes[1].k * local->y + axes[2].k * local->z);
}

/* the point of a prop's collision model's box (its bounds, the object's
frame) nearest a point in the world; the point itself inside it */
static void props_box_nearest(struct props_prop const *prop, struct object_datum const *object,
	real_point3d const *point, real_point3d *nearest)
{
	real_vector3d axes[3], offset;
	real_point3d local;
	real scale = props_object_scale(object);
	short axis;

	props_object_axes(&object->object.forward, &object->object.up, axes);
	props_between(&object->object.position, point, &offset);
	local.x = props_dot(&offset, &axes[0]) / scale;
	local.y = props_dot(&offset, &axes[1]) / scale;
	local.z = props_dot(&offset, &axes[2]) / scale;
	for (axis = 0; axis < 3; axis++)
		(&local.x)[axis] = PIN((&local.x)[axis], prop->low[axis], prop->high[axis]);
	props_local_to_world(&object->object.position, axes, scale, &local, nearest);
}

/* a prop's hull points in the world, where its object is now (0: a kind
with no hull read) */
static short props_hull_in_world(struct props_prop const *prop, struct object_datum const *object,
	real_point3d points[PROPS_MAXIMUM_PARTICLES])
{
	struct props_kind const *kind = &props.kinds[prop->kind];
	real_vector3d axes[3];
	short k;

	props_object_axes(&object->object.forward, &object->object.up, axes);
	for (k = 0; k < kind->hull_count && k < PROPS_MAXIMUM_PARTICLES; k++)
		props_local_to_world(&object->object.position, axes, props_object_scale(object), &kind->hull[k], &points[k]);
	return k;
}

/* whether a phantom that holds bodies holds this prop where it is: its
centre of mass in it, or its hull reaching into it (HALO_H2_HOLD_OVERLAP=0:
the centre of mass alone, as before) */
static boolean props_phantom_holds(struct props_prop const *prop, struct object_datum const *object,
	real_point3d const *centre, real_point3d *marker, real hold[2], boolean *negates, real alignment[3])
{
	static int overlap = -1;
	real_point3d points[PROPS_MAXIMUM_PARTICLES];
	short count = 0;

	if (overlap < 0)
		overlap = !(getenv("HALO_H2_HOLD_OVERLAP") && !strcmp(getenv("HALO_H2_HOLD_OVERLAP"), "0"));
	if (overlap)
		count = props_hull_in_world(prop, object, points);
	return h2_phantoms_body_hold(prop->object_index, centre, count ? points : NULL, count, marker, hold, negates, alignment);
}

/* ---------- Halo 2's physics models (map load) */

/* (Halo 2's layouts, MCC's maps, checked against zanzibar.map:
an object's model (hlmt) at 0x34; the model's physics model at 0x20; the
physics model's mass at 4, rigid bodies at 0x38 (0xA0 each: node 0, motion
type 0x1A, linear and angular damping 0x24/0x28, shape type 0x38, mass
0x40, centre of mass 0x50, inertia rows 0x60/0x70/0x80), nodes at 0xC8
(0x0C each: name, flags, parent, sibling, child), limited hinges at 0xE8
(0x84 each: name, body nodes A and B at 4/6, frames A and B at 8 and 0x3C
- scale, forward, left, up, position -, limits 0x7C/0x80 in degrees),
ball and sockets at 0xF0 (0x78 each) and ragdoll constraints at 0xB8 (0x94
each: twist, cone and plane limits 0x78..0x8C), the same nodes and frames) */
#define H2_OBJECT_MODEL 0x34
#define H2_MODEL_PHYSICS_MODEL 0x20
#define H2_PHMO_MASS 0x04
#define H2_PHMO_RIGID_BODIES 0x38
#define H2_PHMO_RIGID_BODY_SIZE 0xA0
/* (boxes at 0x60; polyhedra at 0x70 - four-vectors count 0x68, three
inline four-vectors 0x70, the vertex count 0x100 -; the four-vectors block
at 0x78, 0x30 each: four x, four y, four z) */
#define H2_PHMO_BOXES 0x60
#define H2_PHMO_POLYHEDRA 0x70
#define H2_PHMO_FOUR_VECTORS 0x78
#define H2_PHMO_FOUR_VECTOR_SIZE 0x30
#define H2_PHMO_POLYHEDRON_FOUR_VECTORS_SIZE 0x68
#define H2_PHMO_POLYHEDRON_INLINE_FOUR_VECTORS 0x70
#define H2_PHMO_POLYHEDRON_VERTEX_COUNT 0x100
#define H2_PHMO_NODES 0xC8
#define H2_PHMO_NODE_SIZE 0x0C
#define H2_PHMO_HINGES 0xE8
#define H2_PHMO_HINGE_SIZE 0x84
#define H2_PHMO_BALL_SOCKETS 0xF0
#define H2_PHMO_BALL_SOCKET_SIZE 0x78
#define H2_PHMO_RAGDOLLS 0xB8
#define H2_PHMO_RAGDOLL_SIZE 0x94
/* (Halo 2's shapes: spheres 0x48 (0xA0 each: radius 0x38, translation
0x90), pills 0x58 (0x60: radius 0x38, bottom 0x40, top 0x50), boxes 0x60 (0xB0:
radius 0x38, half extents 0x40, axes 0x70/0x80/0x90, centre 0xA0), polyhedra
0x70 (0x120: radius 0x38, four-vectors 0x68, inline 0x70, vertices 0x100,
plane equations 0x110), the four-vectors block 0x78 (0x30), plane equations
0x80 (0x10: normal, w; inside n.x + w <= 0), lists 0x90 (0x68: children 0x20,
up to four inline at 0x28, 0x10 each: type, index; more in the list shapes
0x98, 0x10 each, in turn). Each shape friction 0x0C, restitution 0x10. A body's
shape type: 0 sphere, 1 pill, 2 box, 4 polyhedron, 14 list, 15 MOPP; 6 a
phantom about a shape (its entry in the phantoms 0x108 names it at 0x18/0x1A):
a trigger - Elongation's unseen crate_cushion, the lifts, the jump pads - not
read, nothing solid) */
#define H2_PHMO_SPHERES 0x48
#define H2_PHMO_SPHERE_SIZE 0xA0
#define H2_PHMO_MULTI_SPHERES 0x50
#define H2_PHMO_PILLS 0x58
#define H2_PHMO_PILL_SIZE 0x60
#define H2_PHMO_BOX_SIZE 0xB0
#define H2_PHMO_POLYHEDRON_SIZE 0x120
#define H2_PHMO_PLANES 0x80
#define H2_PHMO_LISTS 0x90
#define H2_PHMO_LIST_SIZE 0x68
#define H2_PHMO_LIST_SHAPES 0x98
#define H2_PHMO_LIST_SHAPE_SIZE 0x10
#define H2_PHMO_MOPPS 0xA0
#define H2_PHMO_MOPP_SIZE 0x28
/* (the scenario's crates: placements 0x328, palette 0x330, 0x28 each) */
#define H2_SCENARIO_CRATE_PALETTE 0x330
#define H2_SCENARIO_CRATES 0x328
#define H2_SCENARIO_CRATE_SIZE 0x4C
/* (a physics model's phantom types at 0x28, 0x68 each: the alignment
marker's name at 0x0C, the alignment's acceleration at 0x58 and its most
at 0x5C - radians a second squared and a second) */
#define H2_PHMO_PHANTOM_TYPES 0x28
#define H2_PHMO_PHANTOM_TYPE_SIZE 0x68

/* Halo 2's door springs: an unseen crate beside a door's hinge whose
physics model is one phantom that turns what is in it back into line with
its alignment marker (Turf's hinge_door_spring: its phantom type's
alignment acceleration 0.785 radians a second squared, 45 degrees, to at
most 1.309 a second, 75 degrees; "ignores players" - the door alone). Here a
swing's joint with such a crate placed within PROPS_SPRING_REACH of its
pivot is turned back to its angle at rest (the door shut) that way
(props_swing_spring) */
#define PROPS_MAXIMUM_SPRINGS 16
#define PROPS_SPRING_REACH 1.0f
static struct
{
	short count;
	struct
	{
		real_point3d position;
		real acceleration;      /* radians a tick, each tick */
		real speed;             /* radians a tick */
	} springs[PROPS_MAXIMUM_SPRINGS];
} props_springs;


static real props_read_real(struct h2_cache const *cache, unsigned long address)
{
	unsigned long bits = h2_cache_read32(cache, address);
	real value;

	memcpy(&value, &bits, sizeof(value));
	return value;
}

static short props_read_short(struct h2_cache const *cache, unsigned long address)
{
	unsigned char const *p = h2_cache_at(cache, address, 2);

	return p ? (short)(p[0] | (p[1] << 8)) : NONE;
}

static void props_read_vector(struct h2_cache const *cache, unsigned long address, real *v)
{
	v[0] = props_read_real(cache, address);
	v[1] = props_read_real(cache, address + 4);
	v[2] = props_read_real(cache, address + 8);
}

/* a held prop's model's damage data, logged */
static void props_kind_log_damage(
	struct h2_cache *cache,
	struct h2_cache_tag const *model,
	struct props_kind const *kind)
{
	long material_count = 0, info_count = 0, section_count = 0, i, r;
	unsigned long materials, info, sections;
	char a[64], b[64];
	unsigned long global_materials[8];

	memset(global_materials, 0, sizeof(global_materials));
	if (h2_cache_block(cache, model->address + 0x58, 0x14, &material_count, &materials))
	{
		for (i = 0; i < material_count; i++)
		{
			unsigned long at = materials + 0x14 * i;

			a[0] = b[0] = 0;
			h2_cache_string(cache, h2_cache_read32(cache, at), a, sizeof(a));
			h2_cache_string(cache, h2_cache_read32(cache, at + 0xC), b, sizeof(b));
			if (i < 8)
				global_materials[i] = h2_cache_read32(cache, at + 0xC);
			platform_log("h2 physics: %s material %ld '%s': section %d, global '%s' (index %d)", kind->name, i, a,
				(int)props_read_short(cache, at + 6), b, (int)props_read_short(cache, at + 0x10));
		}
	}
	if (!h2_cache_block(cache, model->address + 0x60, 0xF8, &info_count, &info) || info_count < 1 ||
		!h2_cache_block(cache, info + 0xBC, 0x38, &section_count, &sections))
	{
		return;
	}
	a[0] = 0;
	h2_cache_string(cache, h2_cache_read32(cache, info + 4), a, sizeof(a));
	platform_log("h2 physics: %s damage info: flags %lx, indirect material '%s', indirect section %d, vitality %.2f, shield %.2f, "
		"stun %.2f recharge %.2f", kind->name, h2_cache_read32(cache, info), a, (int)props_read_short(cache, info + 8),
		(double)props_read_real(cache, info + 0x28), (double)props_read_real(cache, info + 0x8C),
		(double)props_read_real(cache, info + 0x30), (double)props_read_real(cache, info + 0x34));
	for (i = 0; i < section_count; i++)
	{
		unsigned long section = sections + 0x38 * i;
		long response_count = 0;
		unsigned long responses;

		a[0] = 0;
		h2_cache_string(cache, h2_cache_read32(cache, section), a, sizeof(a));
		h2_cache_block(cache, section + 0xC, 0x50, &response_count, &responses);
		platform_log("h2 physics: %s section %ld '%s': flags %lx, vitality share %.3f, stun %.2f recharge %.2f, %ld responses", kind->name,
			i, a, h2_cache_read32(cache, section + 4), (double)props_read_real(cache, section + 8),
			(double)props_read_real(cache, section + 0x14), (double)props_read_real(cache, section + 0x18), response_count);
		for (r = 0; r < response_count; r++)
		{
			unsigned long response = responses + 0x50 * r;
			long effect = h2_cache_reference(cache, response + 0xC);

			a[0] = b[0] = 0;
			h2_cache_string(cache, h2_cache_read32(cache, response + 0x1C), a, sizeof(a));
			h2_cache_string(cache, h2_cache_read32(cache, response + 0x3C), b, sizeof(b));
			platform_log("h2 physics: %s  response %ld: type %d, constraint %d, flags %lx, threshold %.3f, region '%s', state %d, "
				"delay %.2f, group '%s', total %.3f, effect %s", kind->name, r, (int)props_read_short(cache, response),
				(int)props_read_short(cache, response + 2), h2_cache_read32(cache, response + 4),
				(double)props_read_real(cache, response + 8), a, (int)props_read_short(cache, response + 0x20),
				(double)props_read_real(cache, response + 0x2C), b, (double)props_read_real(cache, response + 0x4C),
				effect != NONE ? h2_cache_tag_name(cache, effect) : "(none)");
		}
	}
	/* (every damage effect by the materials') */
	if (props_log_level() >= 2)
	{
		long tags = h2_cache_tag_count(cache);

		for (i = 0; i < tags; i++)
		{
			struct h2_cache_tag t;

			if (h2_cache_tag_get(cache, i, &t) && t.group_tag == 'jpt!')
			{
				platform_log("h2 physics: jpt %s: lower %.1f upper %.1f..%.1f radius %.2f..%.2f, multipliers %.3f %.3f %.3f",
					h2_cache_tag_name(cache, i), (double)props_read_real(cache, t.address + 0x1C),
					(double)props_read_real(cache, t.address + 0x20), (double)props_read_real(cache, t.address + 0x24),
					(double)props_read_real(cache, t.address), (double)props_read_real(cache, t.address + 4),
					(double)h2_damage_multiplier(cache, i, global_materials[0]), (double)h2_damage_multiplier(cache, i, global_materials[1]),
					(double)h2_damage_multiplier(cache, i, global_materials[2]));
			}
		}
	}
}

/* the rigid body of a phmo node (NONE: none) */
static long props_body_of_node(struct h2_cache const *cache, unsigned long bodies, long body_count, short node)
{
	long body;

	for (body = 0; body < body_count; body++)
	{
		if (props_read_short(cache, bodies + H2_PHMO_RIGID_BODY_SIZE * body) == node)
			return body;
	}
	return NONE;
}

static void props_joint_body(struct h2_cache const *cache, unsigned long bodies, long body_count,
	struct props_joint *joint)
{
	long body = props_body_of_node(cache, bodies, body_count, joint->node);
	real com[3], inertia[3];

	joint->mass = 1.f;
	joint->damping = 0.05f;
	joint->center_of_mass = *global_origin3d;
	joint->inertia = 1.f;
	if (body == NONE)
		return;
	body = (long)(bodies + H2_PHMO_RIGID_BODY_SIZE * body);
	joint->mass = MAX(0.5f, props_read_real(cache, (unsigned long)body + 0x40));
	joint->damping = PIN(props_read_real(cache, (unsigned long)body + 0x28), 0.f, 4.f);
	props_read_vector(cache, (unsigned long)body + 0x50, com);
	joint->center_of_mass.x = com[0];
	joint->center_of_mass.y = com[1];
	joint->center_of_mass.z = com[2];
	inertia[0] = props_read_real(cache, (unsigned long)body + 0x60);
	inertia[1] = props_read_real(cache, (unsigned long)body + 0x74);
	inertia[2] = props_read_real(cache, (unsigned long)body + 0x88);
	/* (about the axis: the diagonal's along it, at least the mass at its
	centre's distance - the pendulum's) */
	{
		real_vector3d a = joint->axis;
		real_vector3d r;
		real along;

		r.i = com[0] - joint->pivot.x;
		r.j = com[1] - joint->pivot.y;
		r.k = com[2] - joint->pivot.z;
		along = props_dot(&r, &a);
		r.i -= a.i * along;
		r.j -= a.j * along;
		r.k -= a.k * along;
		joint->inertia = fabsf(a.i) * inertia[0] + fabsf(a.j) * inertia[1] + fabsf(a.k) * inertia[2] +
			joint->mass * props_dot(&r, &r);
		if (!(joint->inertia > 1e-3f))
			joint->inertia = 1e-3f;
	}
}

/* ---------- Halo 2's shapes as they are (the props' Jolt bodies) */

enum
{
	PROPS_SHAPES_MOST = 256,
	PROPS_SHAPE_POINTS_MOST = 4096,
	PROPS_SHAPE_PLANES_MOST = 128,
	/* (a list within a list within ...: deeper is not Halo 2's) */
	PROPS_SHAPE_DEPTH = 4,
};

/* each kind's shapes, the object's frame, world units (shape points into
points) */
static struct
{
	short count;
	long point_count;
	struct props_shape
	{
		short type;             /* H2_PHYSICS_JOLT_SHAPE_... */
		real radius;
		real a[3], b[3];
		real half[3], centre[3], axes[9];
		long first_point;
		short point_count;
		real friction, restitution;
	} shapes[PROPS_SHAPES_MOST];
	real points[3 * PROPS_SHAPE_POINTS_MOST];
	/* (what was not read: logged as the map loads) */
	short unread_types[16];
} props_shapes;

struct props_shape_blocks
{
	long spheres_count, pills_count, boxes_count, polyhedra_count, four_vectors_count, planes_count, lists_count,
		list_shapes_count, multi_spheres_count, mopps_count;
	unsigned long spheres, pills, boxes, polyhedra, four_vectors, planes, lists, list_shapes, multi_spheres, mopps;
};

/* the polyhedron's first four-vector in the four-vectors block (a polyhedron
of more than three takes them there, in turn), and its first plane */
static void props_polyhedron_starts(struct h2_cache *cache, struct props_shape_blocks const *blocks, long index,
	long *four_vector, long *plane)
{
	long k;

	*four_vector = 0;
	*plane = 0;
	for (k = 0; k < index; k++)
	{
		unsigned long at = blocks->polyhedra + H2_PHMO_POLYHEDRON_SIZE * (unsigned long)k;
		long size = (long)h2_cache_read32(cache, at + H2_PHMO_POLYHEDRON_FOUR_VECTORS_SIZE);

		if (size > 3)
			*four_vector += size;
		*plane += (long)h2_cache_read32(cache, at + 0x110);
	}
}

/* Havok's radius about a hull: each vertex put out to where its faces' planes,
each moved out by the radius, meet (the hull Jolt rounds inside by that radius
is then Havok's: the solid the same) */
static void props_hull_put_out(real *points, short count, real const *planes, long plane_count, real radius)
{
	short v;

	for (v = 0; v < count; v++)
	{
		real *p = &points[3 * v];
		double m[9] = { 0 }, rhs[3] = { 0 }, det;
		real sum[3] = { 0.f, 0.f, 0.f };
		long k;
		short touching = 0;

		for (k = 0; k < plane_count; k++)
		{
			real const *n = &planes[4 * k];
			real distance = n[0] * p[0] + n[1] * p[1] + n[2] * p[2] + n[3];
			int r, c;

			if (fabsf(distance) > 2.e-3f)
				continue;
			touching++;
			for (r = 0; r < 3; r++)
			{
				sum[r] += n[r];
				rhs[r] += (double)n[r] * (double)(radius - n[3]);
				for (c = 0; c < 3; c++)
					m[3 * r + c] += (double)n[r] * (double)n[c];
			}
		}
		det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
		if (touching >= 3 && fabs(det) > 1.e-6)
		{
			double x[3];
			int c;

			for (c = 0; c < 3; c++)
			{
				double t[9];
				int r;

				memcpy(t, m, sizeof(t));
				for (r = 0; r < 3; r++)
					t[3 * r + c] = rhs[r];
				x[c] = (t[0] * (t[4] * t[8] - t[5] * t[7]) - t[1] * (t[3] * t[8] - t[5] * t[6]) +
					t[2] * (t[3] * t[7] - t[4] * t[6])) / det;
			}
			p[0] = (real)x[0];
			p[1] = (real)x[1];
			p[2] = (real)x[2];
		}
		else
		{
			real length = sqrtf(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);

			if (length > 1.e-6f)
			{
				p[0] += radius * sum[0] / length;
				p[1] += radius * sum[1] / length;
				p[2] += radius * sum[2] / length;
			}
		}
	}
}

/* one shape (type, index) into the pool, a list's children in turn; FALSE:
one not read */
static boolean props_shape_read(struct h2_cache *cache, struct props_shape_blocks const *blocks, short type, short index,
	short depth, char const *name)
{
	struct props_shape *shape;
	unsigned long at;

	/* (a bounding volume tree over a shape - Midship's platform's, over its
	list of five boxes and three polyhedra -: the shape it holds, its type
	and index at 0x18; the tree itself is not read, Jolt makes its own) */
	if (type == 15)
	{
		unsigned long mopp;

		if (index < 0 || index >= blocks->mopps_count || depth >= PROPS_SHAPE_DEPTH)
			return FALSE;
		mopp = blocks->mopps + H2_PHMO_MOPP_SIZE * (unsigned long)index;
		return props_shape_read(cache, blocks, props_read_short(cache, mopp + 0x18), props_read_short(cache, mopp + 0x1A),
			(short)(depth + 1), name);
	}
	if (type == 14)
	{
		unsigned long list;
		long children, child, first_shared = 0, k;
		boolean all = TRUE;

		if (index < 0 || index >= blocks->lists_count || depth >= PROPS_SHAPE_DEPTH)
			return FALSE;
		list = blocks->lists + H2_PHMO_LIST_SIZE * (unsigned long)index;
		children = (long)h2_cache_read32(cache, list + 0x20);
		/* (a list of more than four: its children in the list shapes, after
		those of the lists before it of more than four) */
		for (k = 0; k < index; k++)
		{
			long before = (long)h2_cache_read32(cache, blocks->lists + H2_PHMO_LIST_SIZE * (unsigned long)k + 0x20);

			if (before > 4)
				first_shared += before;
		}
		if (children < 1 || children > 64 || (children > 4 && first_shared + children > blocks->list_shapes_count))
			return FALSE;
		for (child = 0; child < children; child++)
		{
			unsigned long entry = children <= 4 ? list + 0x28 + 0x10 * (unsigned long)child :
				blocks->list_shapes + H2_PHMO_LIST_SHAPE_SIZE * (unsigned long)(first_shared + child);

			if (!props_shape_read(cache, blocks, props_read_short(cache, entry), props_read_short(cache, entry + 2),
				(short)(depth + 1), name))
			{
				all = FALSE;
			}
		}
		return all;
	}
	if (props_shapes.count >= PROPS_SHAPES_MOST)
		return FALSE;
	shape = &props_shapes.shapes[props_shapes.count];
	memset(shape, 0, sizeof(*shape));
	shape->axes[0] = shape->axes[4] = shape->axes[8] = 1.f;
	switch (type)
	{
	case 0:
		if (index < 0 || index >= blocks->spheres_count)
			return FALSE;
		at = blocks->spheres + H2_PHMO_SPHERE_SIZE * (unsigned long)index;
		shape->type = H2_PHYSICS_JOLT_SHAPE_SPHERE;
		/* (0xA0 each: the radius 0x38; then a second header, a rotation of
		three rows from 0x60 - none turned in any map seen, and a sphere has
		no use for one - and its centre at 0x90) */
		shape->radius = props_read_real(cache, at + 0x38);
		props_read_vector(cache, at + 0x90, shape->a);
		if (props_log_level() >= 2)
			platform_log("h2 physics: %s: sphere %d: radius %.4f, centre %.4f %.4f %.4f", name, (int)index, (double)shape->radius,
				(double)shape->a[0], (double)shape->a[1], (double)shape->a[2]);
		break;
	case 1:
		if (index < 0 || index >= blocks->pills_count)
			return FALSE;
		at = blocks->pills + H2_PHMO_PILL_SIZE * (unsigned long)index;
		shape->type = H2_PHYSICS_JOLT_SHAPE_PILL;
		shape->radius = props_read_real(cache, at + 0x38);
		props_read_vector(cache, at + 0x40, shape->a);
		props_read_vector(cache, at + 0x50, shape->b);
		break;
	case 2:
		if (index < 0 || index >= blocks->boxes_count)
			return FALSE;
		at = blocks->boxes + H2_PHMO_BOX_SIZE * (unsigned long)index;
		shape->type = H2_PHYSICS_JOLT_SHAPE_BOX;
		shape->radius = props_read_real(cache, at + 0x38);
		props_read_vector(cache, at + 0x40, shape->half);
		props_read_vector(cache, at + 0x70, &shape->axes[0]);
		props_read_vector(cache, at + 0x80, &shape->axes[3]);
		props_read_vector(cache, at + 0x90, &shape->axes[6]);
		props_read_vector(cache, at + 0xA0, shape->centre);
		break;
	case 4:
	{
		long size, vertices, first_four, first_plane, plane_count, k;
		unsigned long source;

		if (index < 0 || index >= blocks->polyhedra_count)
			return FALSE;
		at = blocks->polyhedra + H2_PHMO_POLYHEDRON_SIZE * (unsigned long)index;
		size = (long)h2_cache_read32(cache, at + H2_PHMO_POLYHEDRON_FOUR_VECTORS_SIZE);
		vertices = (long)h2_cache_read32(cache, at + H2_PHMO_POLYHEDRON_VERTEX_COUNT);
		plane_count = (long)h2_cache_read32(cache, at + 0x110);
		props_polyhedron_starts(cache, blocks, index, &first_four, &first_plane);
		if (size < 1 || vertices < 4 || vertices > 4 * size || vertices > 1024 ||
			(size > 3 && first_four + size > blocks->four_vectors_count) ||
			props_shapes.point_count + vertices > PROPS_SHAPE_POINTS_MOST)
		{
			return FALSE;
		}
		source = size <= 3 ? at + H2_PHMO_POLYHEDRON_INLINE_FOUR_VECTORS :
			blocks->four_vectors + H2_PHMO_FOUR_VECTOR_SIZE * (unsigned long)first_four;
		shape->type = H2_PHYSICS_JOLT_SHAPE_HULL;
		shape->radius = props_read_real(cache, at + 0x38);
		shape->first_point = props_shapes.point_count;
		shape->point_count = (short)vertices;
		for (k = 0; k < vertices; k++)
		{
			unsigned long lane = source + H2_PHMO_FOUR_VECTOR_SIZE * (unsigned long)(k / 4) + 4 * (unsigned long)(k % 4);
			real *point = &props_shapes.points[3 * (props_shapes.point_count + k)];

			point[0] = props_read_real(cache, lane);
			point[1] = props_read_real(cache, lane + 0x10);
			point[2] = props_read_real(cache, lane + 0x20);
		}
		/* (Havok's radius outside the vertices) */
		if (shape->radius > 1.e-4f && plane_count > 0 && plane_count <= PROPS_SHAPE_PLANES_MOST &&
			first_plane + plane_count <= blocks->planes_count)
		{
			real planes[4 * PROPS_SHAPE_PLANES_MOST];

			for (k = 0; k < 4 * plane_count; k++)
				planes[k] = props_read_real(cache, blocks->planes + 0x10 * (unsigned long)first_plane + 4 * (unsigned long)k);
			props_hull_put_out(&props_shapes.points[3 * props_shapes.point_count], shape->point_count, planes, plane_count,
				shape->radius);
		}
		props_shapes.point_count += vertices;
		break;
	}
	default:
		if (type >= 0 && type < 16)
			props_shapes.unread_types[type]++;
		platform_log("h2 physics: %s: a shape of type %d (index %d) not read", name, (int)type, (int)index);
		return FALSE;
	}
	if (!(shape->radius >= 0.f && shape->radius < 100.f))
		shape->radius = 0.f;
	shape->friction = props_read_real(cache, at + 0x0C);
	shape->restitution = props_read_real(cache, at + 0x10);
	if (!(shape->friction >= 0.f && shape->friction <= 4.f))
		shape->friction = 0.5f;
	if (!(shape->restitution >= 0.f && shape->restitution <= 1.f))
		shape->restitution = 0.f;
	props_shapes.count++;
	return TRUE;
}

/* a loose prop's one rigid body's shapes and inertia (nothing for another) */
static void props_kind_shapes_read(struct h2_cache *cache, unsigned long physics, unsigned long bodies, long body_count,
	struct props_kind *kind)
{
	struct props_shape_blocks blocks;
	short first = props_shapes.count;
	long first_point = props_shapes.point_count;
	int r, c;

	kind->shape_first = first;
	kind->shape_count = 0;
	if (body_count != 1)
		return;
	memset(&blocks, 0, sizeof(blocks));
	h2_cache_block(cache, physics + H2_PHMO_SPHERES, H2_PHMO_SPHERE_SIZE, &blocks.spheres_count, &blocks.spheres);
	h2_cache_block(cache, physics + H2_PHMO_MULTI_SPHERES, 1, &blocks.multi_spheres_count, &blocks.multi_spheres);
	h2_cache_block(cache, physics + H2_PHMO_PILLS, H2_PHMO_PILL_SIZE, &blocks.pills_count, &blocks.pills);
	h2_cache_block(cache, physics + H2_PHMO_BOXES, H2_PHMO_BOX_SIZE, &blocks.boxes_count, &blocks.boxes);
	h2_cache_block(cache, physics + H2_PHMO_POLYHEDRA, H2_PHMO_POLYHEDRON_SIZE, &blocks.polyhedra_count, &blocks.polyhedra);
	h2_cache_block(cache, physics + H2_PHMO_FOUR_VECTORS, H2_PHMO_FOUR_VECTOR_SIZE, &blocks.four_vectors_count, &blocks.four_vectors);
	h2_cache_block(cache, physics + H2_PHMO_PLANES, 0x10, &blocks.planes_count, &blocks.planes);
	h2_cache_block(cache, physics + H2_PHMO_LISTS, H2_PHMO_LIST_SIZE, &blocks.lists_count, &blocks.lists);
	h2_cache_block(cache, physics + H2_PHMO_LIST_SHAPES, H2_PHMO_LIST_SHAPE_SIZE, &blocks.list_shapes_count, &blocks.list_shapes);
	h2_cache_block(cache, physics + H2_PHMO_MOPPS, H2_PHMO_MOPP_SIZE, &blocks.mopps_count, &blocks.mopps);
	if (!props_shape_read(cache, &blocks, props_read_short(cache, bodies + 0x38), props_read_short(cache, bodies + 0x3A), 0,
		kind->name))
	{
		/* (not all of it: none, the props' old shapes then) */
		props_shapes.count = first;
		props_shapes.point_count = first_point;
		platform_log("h2 physics: %s: its physics model's shape not read whole (type %d): its collision model's hull instead",
			kind->name, (int)props_read_short(cache, bodies + 0x38));
		return;
	}
	kind->shape_count = (short)(props_shapes.count - first);
	for (r = 0; r < 3; r++)
	{
		for (c = 0; c < 3; c++)
			kind->inertia_tensor[3 * r + c] = props_read_real(cache, bodies + 0x60 + 0x10 * (unsigned long)r + 4 * (unsigned long)c);
	}
}

/* a loose prop's one body hangs on a node of its physics model, and its
shapes and centre of mass are in that node's frame (Halo 2 puts the body
where the node is, and the object's root where the node's place in the
model says: Midship's platform's body is on its 'center_platform' node, 1.08
world units under the root and 1.03 along). The props keep them in the
object's frame: the node's place from the root - the render model's node of
its name, its translation and its parents' (0x0C in each node of 0x60) -
added to each. A node the model turns (none does among the crates of the
multiplayer maps) is left as it was read, and said. */
static void props_kind_body_node_apply(struct h2_cache *cache, unsigned long bodies, unsigned long nodes, long node_count,
	unsigned long render_nodes, long render_node_count, struct props_kind *kind)
{
	short node = props_read_short(cache, bodies);
	real offset[3] = { 0.f, 0.f, 0.f };
	unsigned long sid;
	long r, found = NONE, depth;
	short index;

	if (kind->body_count != 1 || node < 0 || node >= node_count)
		return;
	sid = h2_cache_read32(cache, nodes + H2_PHMO_NODE_SIZE * (unsigned long)node);
	for (r = 0; r < render_node_count; r++)
	{
		if (h2_cache_read32(cache, render_nodes + 0x60 * (unsigned long)r) == sid)
		{
			found = r;
			break;
		}
	}
	for (r = found, depth = 0; r >= 0 && r < render_node_count && depth < 32; depth++)
	{
		unsigned long at = render_nodes + 0x60 * (unsigned long)r;
		real translation[3], rotation[3];

		props_read_vector(cache, at + 0x0C, translation);
		props_read_vector(cache, at + 0x18, rotation);
		if (fabsf(rotation[0]) > 0.0005f || fabsf(rotation[1]) > 0.0005f || fabsf(rotation[2]) > 0.0005f)
		{
			platform_log("h2 physics: %s: its body's node is turned in its model: its shapes left in the node's frame",
				kind->name);
			return;
		}
		offset[0] += translation[0], offset[1] += translation[1], offset[2] += translation[2];
		r = props_read_short(cache, at + 4);
	}
	if (!(fabsf(offset[0]) < 100.f && fabsf(offset[1]) < 100.f && fabsf(offset[2]) < 100.f) ||
		(fabsf(offset[0]) < 0.0001f && fabsf(offset[1]) < 0.0001f && fabsf(offset[2]) < 0.0001f))
	{
		return;
	}
	kind->center_of_mass.x += offset[0];
	kind->center_of_mass.y += offset[1];
	kind->center_of_mass.z += offset[2];
	for (index = 0; index < kind->shape_count; index++)
	{
		struct props_shape *shape = &props_shapes.shapes[kind->shape_first + index];
		long k;
		int c;

		for (c = 0; c < 3; c++)
		{
			shape->a[c] += offset[c];
			shape->b[c] += offset[c];
			shape->centre[c] += offset[c];
		}
		for (k = 0; k < shape->point_count; k++)
		{
			for (c = 0; c < 3; c++)
				props_shapes.points[3 * (shape->first_point + k) + c] += offset[c];
		}
	}
	if (props_log_level() >= 2)
		platform_log("h2 physics: %s: its body on node %d, %.3f %.3f %.3f from its root: its %d shapes and centre of mass there",
			kind->name, (int)node, (double)offset[0], (double)offset[1], (double)offset[2], (int)kind->shape_count);
}

static void props_kind_read(struct h2_cache *cache, long crate_tag, struct props_kind *kind)
{
	struct h2_cache_tag t, model, physics;
	char const *name = h2_cache_tag_name(cache, crate_tag);
	char const *slash = name ? strrchr(name, '\\') : NULL;
	unsigned long bodies, hinges, balls, ragdolls, nodes, render_nodes = 0;
	long body_count = 0, hinge_count = 0, ball_count = 0, ragdoll_count = 0, node_count = 0, render_node_count = 0, index;

	memset(kind, 0, sizeof(*kind));
	snprintf(kind->name, sizeof(kind->name), "%s", slash ? slash + 1 : name ? name : "");
	kind->friction.static_share = 0.7f;
	kind->friction.kinetic_share = 0.5f;
	if (!h2_cache_tag_get(cache, crate_tag, &t) ||
		!h2_cache_tag_get(cache, h2_cache_reference(cache, t.address + H2_OBJECT_MODEL), &model) ||
		!h2_cache_tag_get(cache, h2_cache_reference(cache, model.address + H2_MODEL_PHYSICS_MODEL), &physics))
	{
		return;
	}
	kind->mass = props_read_real(cache, physics.address + H2_PHMO_MASS);
	kind->acceleration_scale = MAX(0.f, props_read_real(cache, t.address + H2_OBJECT_ACCELERATION_SCALE));
	h2_cache_block(cache, physics.address + H2_PHMO_RIGID_BODIES, H2_PHMO_RIGID_BODY_SIZE, &body_count, &bodies);
	h2_cache_block(cache, physics.address + H2_PHMO_HINGES, H2_PHMO_HINGE_SIZE, &hinge_count, &hinges);
	h2_cache_block(cache, physics.address + H2_PHMO_BALL_SOCKETS, H2_PHMO_BALL_SOCKET_SIZE, &ball_count, &balls);
	h2_cache_block(cache, physics.address + H2_PHMO_RAGDOLLS, H2_PHMO_RAGDOLL_SIZE, &ragdoll_count, &ragdolls);
	h2_cache_block(cache, physics.address + H2_PHMO_NODES, H2_PHMO_NODE_SIZE, &node_count, &nodes);
	/* (the render model's nodes, by their names' string ids: a physics
	model's node is the render model's node of its name) */
	{
		struct h2_cache_tag render;

		render_node_count = 0;
		if (h2_cache_tag_get(cache, h2_cache_reference(cache, model.address), &render))
			h2_cache_block(cache, render.address + 0x48, 0x60, &render_node_count, &render_nodes);
	}
	/* (HALO_H2_PHYSICS_LOG=4: the physics model's blocks' counts, and its
	constraints' bytes as reals: what a kind this file does not move yet holds) */
	if (props_log_level() >= 4)
	{
		static unsigned short const blocks[] = { 0x28, 0x30, 0x38, 0x40, 0x48, 0x50, 0x58, 0x60, 0x68, 0x70, 0x78, 0x80, 0x88,
			0x90, 0x98, 0xA0, 0xA8, 0xB0, 0xB8, 0xC0, 0xC8, 0xD0, 0xD8, 0xE0, 0xE8, 0xF0, 0xF8, 0x100, 0x108 };
		short b;

		for (b = 0; b < (short)NUMBEROF(blocks); b++)
		{
			long count = (long)h2_cache_read32(cache, physics.address + blocks[b]);
			unsigned long at = h2_cache_read32(cache, physics.address + blocks[b] + 4);

			if (count <= 0 || count > 4096)
				continue;
			platform_log("h2 physics: %s phmo block %03x: %ld at %08lx", kind->name, (unsigned)blocks[b], count, at);
			if ((blocks[b] == 0x28 || blocks[b] >= 0x90) && blocks[b] != 0xA8 && blocks[b] != 0xC0 && blocks[b] != 0xC8 && blocks[b] != 0xD0 && blocks[b] != 0xD8)
			{
				unsigned long o;
				unsigned char const *bytes;

				for (o = 0; o < 0xC0; o += 0x20)
				{
					if ((bytes = (unsigned char const *)h2_cache_at(cache, at + o, 0x20)) != NULL)
					{
						real v[8];
						unsigned int w[8];

						memcpy(v, bytes, sizeof(v));
						memcpy(w, bytes, sizeof(w));
						platform_log("h2 physics:   +%02lx: %.4g %.4g %.4g %.4g %.4g %.4g %.4g %.4g | %08x %08x %08x %08x %08x %08x %08x %08x", o,
							(double)v[0], (double)v[1], (double)v[2], (double)v[3], (double)v[4], (double)v[5], (double)v[6],
							(double)v[7], w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
					}
				}
			}
		}
	}
	kind->body_count = (short)body_count;
	if (body_count > 0)
	{
		real com[3];

		kind->inertia[0] = props_read_real(cache, bodies + 0x60);
		kind->inertia[1] = props_read_real(cache, bodies + 0x74);
		kind->inertia[2] = props_read_real(cache, bodies + 0x88);
		props_read_vector(cache, bodies + 0x50, com);
		kind->center_of_mass.x = com[0];
		kind->center_of_mass.y = com[1];
		kind->center_of_mass.z = com[2];
		kind->motion_type = props_read_short(cache, bodies + 0x1A);
		kind->linear_damping = PIN(props_read_real(cache, bodies + 0x24), 0.f, 4.f);
		kind->angular_damping = PIN(props_read_real(cache, bodies + 0x28), 0.f, 4.f);
		props_kind_shapes_read(cache, physics.address, bodies, body_count, kind);
		props_kind_body_node_apply(cache, bodies, nodes, node_count, render_nodes, render_node_count, kind);
	}
	/* (the body's node: Halo 2 gives the body's shapes and its centre of mass
	in the frame of the node it hangs on - the render model's node of the
	name -, which rests away from the object's origin for Midship's platform
	(its second node, a unit under and beside the root). Where that node
	rests, through its parents, is added here, so that all below is in the
	object's frame. A node that rests turned is left as it was) */
	if (body_count == 1)
	{
		short node = props_read_short(cache, bodies), guard;
		real_vector3d offset = { 0.f, 0.f, 0.f };
		boolean turned = FALSE;
		long r = NONE;

		if (node >= 0 && node < node_count)
		{
			unsigned long sid = h2_cache_read32(cache, nodes + H2_PHMO_NODE_SIZE * (unsigned long)node);

			for (r = 0; r < render_node_count && h2_cache_read32(cache, render_nodes + 0x60 * (unsigned long)r) != sid; r++)
				;
		}
		for (guard = 0; r >= 0 && r < render_node_count && guard < 64; guard++)
		{
			unsigned long at = render_nodes + 0x60 * (unsigned long)r;
			real translation[3];

			props_read_vector(cache, at + 0x0C, translation);
			if (fabsf(props_read_real(cache, at + 0x24)) < 0.99999f)
				turned = TRUE;
			offset.i += translation[0], offset.j += translation[1], offset.k += translation[2];
			r = props_read_short(cache, at + 4);
		}
		if (turned && props_log_level())
			platform_log("h2 physics: %s: its body's node rests turned: its offset %.3f %.3f %.3f not applied", kind->name,
				(double)offset.i, (double)offset.j, (double)offset.k);
		else if (!turned && props_finite((real_point3d const *)&offset) && (offset.i != 0.f || offset.j != 0.f || offset.k != 0.f))
		{
			short k;
			long point;

			/* (its shapes moved with the node, not its centre of mass: the Xbox
			game's platform is held, swings and takes blows about the centre
			of mass where the body's own frame puts it, at the object's origin
			- it rests 0.92 across and 1.08 over where the moved centre would
			put it, and a frag beside it tips it a third as far) */
			for (k = 0; k < kind->shape_count; k++)
			{
				struct props_shape *shape = &props_shapes.shapes[kind->shape_first + k];

				shape->a[0] += offset.i, shape->a[1] += offset.j, shape->a[2] += offset.k;
				shape->b[0] += offset.i, shape->b[1] += offset.j, shape->b[2] += offset.k;
				shape->centre[0] += offset.i, shape->centre[1] += offset.j, shape->centre[2] += offset.k;
				for (point = 0; shape->type == H2_PHYSICS_JOLT_SHAPE_HULL && point < shape->point_count; point++)
				{
					real *at = &props_shapes.points[3 * (shape->first_point + point)];

					at[0] += offset.i, at[1] += offset.j, at[2] += offset.k;
				}
			}
			kind->node_offset = offset;
			if (props_log_level())
				platform_log("h2 physics: %s: its body hangs on node %d, %.3f %.3f %.3f from the object's origin", kind->name,
					(int)node, (double)offset.i, (double)offset.j, (double)offset.k);
		}
	}
	/* (its shape: Halo 2's convex hull - its one polyhedron's vertices,
	four to a four-vector, inline in the polyhedron up to three of them, else
	in the four-vectors block -, when its body is one polyhedron and no box) */
	{
		long box_count = 0, polyhedron_count = 0, block_count = 0;
		unsigned long boxes, polyhedra, four_vectors;

		kind->hull_count = 0;
		h2_cache_block(cache, physics.address + H2_PHMO_BOXES, 1, &box_count, &boxes);
		h2_cache_block(cache, physics.address + H2_PHMO_POLYHEDRA, 1, &polyhedron_count, &polyhedra);
		h2_cache_block(cache, physics.address + H2_PHMO_FOUR_VECTORS, H2_PHMO_FOUR_VECTOR_SIZE, &block_count, &four_vectors);
		if (body_count == 1 && box_count == 0 && polyhedron_count == 1)
		{
			long size = (long)h2_cache_read32(cache, polyhedra + H2_PHMO_POLYHEDRON_FOUR_VECTORS_SIZE);
			long vertices = (long)h2_cache_read32(cache, polyhedra + H2_PHMO_POLYHEDRON_VERTEX_COUNT);
			unsigned long at = size <= 3 ? polyhedra + H2_PHMO_POLYHEDRON_INLINE_FOUR_VECTORS : four_vectors;

			if (size >= 1 && vertices >= 4 && vertices <= 4 * size && vertices <= PROPS_MAXIMUM_PARTICLES &&
				(size <= 3 || block_count >= size))
			{
				long k;

				for (k = 0; k < vertices; k++)
				{
					unsigned long lane = at + H2_PHMO_FOUR_VECTOR_SIZE * (k / 4) + 4 * (k % 4);

					kind->hull[k].x = props_read_real(cache, lane) + kind->node_offset.i;
					kind->hull[k].y = props_read_real(cache, lane + 0x10) + kind->node_offset.j;
					kind->hull[k].z = props_read_real(cache, lane + 0x20) + kind->node_offset.k;
				}
				kind->hull_count = (short)vertices;
			}
		}
	}
	/* (the joints: ragdoll constraints (0xB8, 0x94 each), limited hinges
	(0xE8, 0x84), ball and sockets (0xF0, 0x78) - every kind begins with the
	same 0x74 bytes: name, node a 4, node b 6 (-1 the world), frame A's
	forward 0x0C, left 0x18, up 0x24, position 0x30, frame B's the same from
	0x40. The one that hangs a thing from the world first: of Headlong's
	beam's two, its ragdoll constraint before the hinge under it) */
	for (index = 0; index < ragdoll_count + hinge_count + ball_count && kind->joint_count < PROPS_MAXIMUM_JOINTS; index++)
	{
		boolean ragdoll = index < ragdoll_count;
		boolean hinge = !ragdoll && index < ragdoll_count + hinge_count;
		unsigned long entry = ragdoll ? ragdolls + H2_PHMO_RAGDOLL_SIZE * index :
			hinge ? hinges + H2_PHMO_HINGE_SIZE * (index - ragdoll_count) :
			balls + H2_PHMO_BALL_SOCKET_SIZE * (index - ragdoll_count - hinge_count);
		struct props_joint *joint = &kind->joints[kind->joint_count];
		real frame[3];

		memset(joint, 0, sizeof(*joint));
		joint->type = ragdoll ? _props_joint_ragdoll : hinge ? _props_joint_hinge : _props_joint_ball;
		joint->name_sid = h2_cache_read32(cache, entry);
		joint->node = props_read_short(cache, entry + 4);
		joint->parent = props_read_short(cache, entry + 6);
		/* (frame A, in the body's node: its up the hinge's axis, its
		position the pivot) */
		props_read_vector(cache, entry + 0x08 + 4 + 24, frame);
		joint->axis.i = frame[0];
		joint->axis.j = frame[1];
		joint->axis.k = frame[2];
		if (props_normalize(&joint->axis) < 0.5f)
		{
			joint->axis.i = 1.f;
			joint->axis.j = joint->axis.k = 0.f;
		}
		props_read_vector(cache, entry + 0x08 + 4 + 36, frame);
		joint->pivot.x = frame[0];
		joint->pivot.y = frame[1];
		joint->pivot.z = frame[2];
		/* (frame A's forward at 0x0C, frame B's at 0x40: a hinge's angle,
		the one its limits hold, is B's forward from A's about A's up) */
		props_read_vector(cache, entry + 0x0C, frame);
		joint->reference.i = frame[0], joint->reference.j = frame[1], joint->reference.k = frame[2];
		props_read_vector(cache, entry + 0x18, frame);
		joint->left.i = frame[0], joint->left.j = frame[1], joint->left.k = frame[2];
		props_read_vector(cache, entry + 0x40, frame);
		joint->parent_reference.i = frame[0], joint->parent_reference.j = frame[1], joint->parent_reference.k = frame[2];
		props_read_vector(cache, entry + 0x4C, frame);
		joint->parent_left.i = frame[0], joint->parent_left.j = frame[1], joint->parent_left.k = frame[2];
		props_read_vector(cache, entry + 0x58, frame);
		joint->parent_axis.i = frame[0], joint->parent_axis.j = frame[1], joint->parent_axis.k = frame[2];
		if (hinge)
		{
			joint->minimum = props_read_real(cache, entry + 0x7C) * 0.017453292f;
			joint->maximum = props_read_real(cache, entry + 0x80) * 0.017453292f;
		}
		else if (ragdoll)
		{
			short l;
			real reach = 0.f;

			/* (twist 0x78, cone 0x80, plane 0x88: low then high, degrees) */
			for (l = 0; l < 6; l++)
			{
				joint->limits[l] = props_read_real(cache, entry + 0x78 + 4 * (unsigned long)l) * 0.017453292f;
				if (!(joint->limits[l] >= -3.1415927f && joint->limits[l] <= 3.1415927f))
					joint->limits[l] = 0.f;
				if (l >= 2)
					reach = MAX(reach, fabsf(joint->limits[l]));
			}
			/* (the swing of the older code, of one range: its widest) */
			joint->minimum = -reach;
			joint->maximum = reach;
		}
		else
		{
			/* (a ball and socket has no limits in the file: a hanging light
			swings 35 degrees, and turns freely about its hang) */
			joint->minimum = -0.61f;
			joint->maximum = 0.61f;
			joint->limits[0] = -3.1415927f, joint->limits[1] = 3.1415927f;
			joint->limits[2] = joint->limits[4] = -0.61f;
			joint->limits[3] = joint->limits[5] = 0.61f;
		}
		if (!(joint->maximum >= joint->minimum))
			joint->minimum = joint->maximum = 0.f;
		joint->render_node = joint->render_parent = NONE;
		{
			short which;

			for (which = 0; which < 2; which++)
			{
				short node = which ? joint->parent : joint->node;
				unsigned long sid;
				long r;

				if (node < 0 || node >= node_count)
					continue;
				sid = h2_cache_read32(cache, nodes + H2_PHMO_NODE_SIZE * node);
				if (!which)
					snprintf(joint->node_name, sizeof(joint->node_name), "%08lx", sid);
				for (r = 0; r < render_node_count; r++)
				{
					if (h2_cache_read32(cache, render_nodes + 0x60 * r) == sid)
					{
						if (which)
							joint->render_parent = (short)r;
						else
							joint->render_node = (short)r;
						break;
					}
				}
			}
		}
		props_joint_body(cache, bodies, body_count, joint);
		kind->joint_count++;
	}
	/* (the joints a damage section holds fast: the model's damage info
(hlmt 0x60, 0xF8 each: maximum vitality 0x28, damage sections 0xBC -
0x38 each: name, flags, vitality share 8, instant responses 0xC, 0x50
each: constraint damage type 2 - 3 loosen one, 4 loosen its group -,
damage threshold 8, transition effect 0xC, region 0x1C, constraint group
0x3C - and damage constraints 0xE0, 0x14 each: the physics model's
constraint's name 0, its group 8). Halo 2 keeps such a constraint rigid
until the response fires: the main crane's hinge01, in group "iluvcock"
of the pin's section, loosened when the pin is shot away) */
	{
		long info_count = 0, section_count = 0, constraint_count = 0, c, sc, r;
		unsigned long info, sections, constraints;

		if (h2_cache_block(cache, model.address + 0x60, 0xF8, &info_count, &info) && info_count > 0 &&
			h2_cache_block(cache, info + 0xBC, 0x38, &section_count, &sections) &&
			h2_cache_block(cache, info + 0xE0, 0x14, &constraint_count, &constraints))
		{
			real maximum = props_read_real(cache, info + 0x28);

			for (c = 0; c < constraint_count && c < 8; c++)
			{
				unsigned long constraint_sid = h2_cache_read32(cache, constraints + 0x14 * c);
				unsigned long group_sid = h2_cache_read32(cache, constraints + 0x14 * c + 8);
				short j;

				for (sc = 0; sc < section_count; sc++)
				{
					long response_count = 0;
					unsigned long responses;

					if (!h2_cache_block(cache, sections + 0x38 * sc + 0xC, 0x50, &response_count, &responses))
						continue;
					for (r = 0; r < response_count; r++)
					{
						unsigned long response = responses + 0x50 * r;
						short type = props_read_short(cache, response + 2);

						if ((type != 3 && type != 4) || h2_cache_read32(cache, response + 0x3C) != group_sid)
							continue;
						for (j = 0; j < kind->joint_count; j++)
						{
							if (kind->joints[j].type == _props_joint_hinge && kind->joints[j].name_sid == constraint_sid)
								kind->joints[j].held = TRUE;
						}
						if (!kind->holds && maximum > 0.f)
						{
							long effect = h2_cache_reference(cache, response + 0xC);
							char const *effect_name = effect != NONE ? h2_cache_tag_name(cache, effect) : NULL;

							kind->holds = TRUE;
							kind->hold_vitality = maximum * PIN(props_read_real(cache, sections + 0x38 * sc + 8), 0.f, 1.f);
							kind->hold_threshold = PIN(props_read_real(cache, response + 8), 0.f, 1.f);
							h2_cache_string(cache, h2_cache_read32(cache, response + 0x1C), kind->hold_region,
								sizeof(kind->hold_region));
							snprintf(kind->hold_effect, sizeof(kind->hold_effect), "%s", effect_name ? effect_name : "");
							/* (a target of this section: hlmt targets 0x68, 0x1C each, section at 0xC) */
							{
								long target_count = 0, m;
								unsigned long targets;

								if (h2_cache_block(cache, model.address + 0x68, 0x1C, &target_count, &targets))
								{
									for (m = 0; m < target_count; m++)
									{
										if (props_read_short(cache, targets + 0x1C * m + 0xC) == sc)
											kind->hold_marker = TRUE;
									}
								}
							}
							/* (the metal of the material this section is struck on) */
							{
								long material_count = 0, m;
								unsigned long materials;
								char metal[64];

								if (h2_cache_block(cache, model.address + 0x58, 0x14, &material_count, &materials))
								{
									for (m = 0; m < material_count; m++)
									{
										if (props_read_short(cache, materials + 0x14 * m + 6) == sc &&
											h2_cache_string(cache, h2_cache_read32(cache, materials + 0x14 * m + 0xC), metal, sizeof(metal)))
										{
											kind->hold_thin = strstr(metal, "metal_thin") != NULL;
										}
									}
								}
							}
						}
					}
				}
			}
		}
	}
	/* (HALO_H2_PHYSICS_LOG: what a held prop's model says - its materials,
	sections and responses -, and what every damage effect of the level
	does to its materials: the data the holding rule rests on) */
	if (props_log_level() && kind->holds)
		props_kind_log_damage(cache, &model, kind);
	/* (a loose crate: one moving body, no joints) */
	kind->dynamic = body_count == 1 && kind->joint_count == 0 && kind->motion_type != 4 && kind->motion_type != 5 &&
		kind->mass > 0.f;
	/* (friction by what it is made of) */
	if (strstr(kind->name, "tire"))
	{
		kind->friction.static_share = 0.95f;
		kind->friction.kinetic_share = 0.8f;
	}
	else if (strstr(kind->name, "drum") || strstr(kind->name, "fusion_coil") || strstr(kind->name, "dumpster") ||
		strstr(kind->name, "case") || strstr(kind->name, "generator"))
	{
		kind->friction.static_share = 0.55f;
		kind->friction.kinetic_share = 0.35f;
	}
	else if (strstr(kind->name, "concrete"))
	{
		kind->friction.static_share = 0.85f;
		kind->friction.kinetic_share = 0.65f;
	}
	else if (strstr(kind->name, "crate") || strstr(kind->name, "pallet"))
	{
		kind->friction.static_share = 0.65f;
		kind->friction.kinetic_share = 0.45f;
	}
	/* (Halo 2's own: its phmo's first material - the global material named
	second, else first - and that material's friction and restitution,
	against Halo 2's terrain's (0.9 and 0.2), as Havok combines them: the
	square root of the product) */
	kind->restitution = 0.f;
	{
		long material_count = 0;
		unsigned long materials;

		if (h2_cache_block(cache, physics.address + 0x40, 0xC, &material_count, &materials) && material_count > 0)
		{
			char first[48] = "", second[48] = "";
			short k;

			h2_cache_string(cache, h2_cache_read32(cache, materials), first, sizeof(first));
			h2_cache_string(cache, h2_cache_read32(cache, materials + 4), second, sizeof(second));
			snprintf(kind->material, sizeof(kind->material), "%s", second[0] ? second : first);
			for (k = 0; k < props_materials.count; k++)
			{
				if (!strcmp(props_materials.entries[k].name, kind->material))
				{
					real friction = sqrtf(MAX(0.f, props_materials.entries[k].friction) * 0.9f);

					kind->material_friction = props_materials.entries[k].friction;
					kind->restitution = sqrtf(MAX(0.f, props_materials.entries[k].restitution) * 0.2f);
					kind->friction.static_share = friction;
					kind->friction.kinetic_share = 0.8f * friction;
					break;
				}
			}
		}
	}
}

/* a shader's base map's slide: its map animations (its first postprocess
definition, 0x20, 0x7C each: animation properties at 0x3C, 0x14 each -
time period at 8, function data at 0xC -, references at 0x44, a word
each: the property's type in the high half, 4 translation x, 5 translation
y), a ramp's (its function's first byte 0) from its low (4) to its high (8)
each period: texture units a second, u and v (h2_level.c's
shader_map_animation reads the same, unsigned) */
static void props_shader_slide(
	struct h2_cache *cache,
	long shader_tag,
	real *rate_u,
	real *rate_v)
{
	struct h2_cache_tag shader;
	long definition_count, property_count, reference_count, k;
	unsigned long definitions, properties, references;

	*rate_u = *rate_v = 0.f;
	if (!h2_cache_tag_get(cache, shader_tag, &shader) ||
		!h2_cache_block(cache, shader.address + 0x20, 0x7C, &definition_count, &definitions) || definition_count < 1 ||
		!h2_cache_block(cache, definitions + 0x3C, 0x14, &property_count, &properties) ||
		!h2_cache_block(cache, definitions + 0x44, 4, &reference_count, &references))
	{
		return;
	}
	for (k = 0; k < reference_count; k++)
	{
		unsigned long reference = h2_cache_read32(cache, references + 4 * k);
		long type = (long)(reference >> 16), index = (long)(reference & 0xFFFF);
		unsigned char const *property = index < property_count ? h2_cache_at(cache, properties + 0x14 * index, 0x14) : NULL;
		unsigned char const *data;
		real period, low, high, *rate;
		unsigned long data_size = 0, data_address = 0;

		if (!property || (type != 4 && type != 5))
			continue;
		memcpy(&period, property + 8, 4);
		memcpy(&data_size, property + 0xC, 4);
		memcpy(&data_address, property + 0x10, 4);
		data = data_size >= 12 ? h2_cache_at(cache, data_address, 12) : NULL;
		if (!data || data[0] != 0 || !(period > 0.f && period < 3600.f))
			continue;
		memcpy(&low, data + 4, 4);
		memcpy(&high, data + 8, 4);
		rate = type == 4 ? rate_u : rate_v;
		if (*rate == 0.f && high == high && low == low && fabsf(high - low) < 1000.f)
			*rate = (high - low) / period;
	}
}

/* the level's conveyors: each structure BSP's collision materials (0x0C,
0x14 each: the conveyor surface index at 0x0A, the shader at 0x0C) that
name a conveyor surface (0xB4, 0x18 each: u, v), their velocity */
static void props_conveyors_read(
	struct h2_cache *cache)
{
	long bsp_count = h2_cache_structure_count(cache), bsp;

	props_conveyors.count = 0;
	for (bsp = 0; bsp < bsp_count && bsp < MAXIMUM_STRUCTURE_BSPS_PER_SCENARIO; bsp++)
	{
		unsigned long sbsp, lightmap, materials, surfaces;
		long material_count, surface_count, material;
		char why[160];

		if (!h2_cache_structure_load(cache, bsp, &sbsp, &lightmap, why, sizeof(why)) ||
			!h2_cache_block(cache, sbsp + 0xB4, 0x18, &surface_count, &surfaces) || surface_count <= 0 ||
			!h2_cache_block(cache, sbsp + 0x0C, 0x14, &material_count, &materials))
		{
			continue;
		}
		for (material = 0; material < material_count && material <= SHORT_MAX &&
			props_conveyors.count < PROPS_MAXIMUM_CONVEYORS; material++)
		{
			unsigned char const *entry = h2_cache_at(cache, materials + 0x14 * material, 0x14);
			short conveyor = entry ? (short)(entry[0x0A] | (entry[0x0B] << 8)) : NONE;
			long shader_tag;
			real u[3], v[3], rate_u, rate_v;
			unsigned char const *surface;
			real_vector3d *velocity;

			if (conveyor < 0 || conveyor >= surface_count ||
				!(surface = h2_cache_at(cache, surfaces + 0x18 * conveyor, 0x18)))
			{
				continue;
			}
			memcpy(u, surface, 12);
			memcpy(v, surface + 12, 12);
			shader_tag = h2_cache_reference(cache, materials + 0x14 * material + 0x0C);
			if (shader_tag == NONE)
				shader_tag = h2_cache_reference(cache, materials + 0x14 * material);
			props_shader_slide(cache, shader_tag, &rate_u, &rate_v);
			if (rate_u == 0.f && rate_v == 0.f)
				continue;
			props_conveyors.entries[props_conveyors.count].bsp = (short)bsp;
			props_conveyors.entries[props_conveyors.count].material = (short)material;
			velocity = &props_conveyors.entries[props_conveyors.count].velocity;
			/* (the texture slides by the rate: the surface it is drawn on
			moves against it) */
			velocity->i = -(u[0] * rate_u + v[0] * rate_v);
			velocity->j = -(u[1] * rate_u + v[1] * rate_v);
			velocity->k = -(u[2] * rate_u + v[2] * rate_v);
			if (!props_finite((real_point3d const *)velocity) || props_length(velocity) > 20.f)
				continue;
			props_conveyors.count++;
			if (props_log_level())
			{
				platform_log("h2 physics: conveyor: BSP %ld material %ld (surface %d): %.3f %.3f %.3f world units a second",
					bsp, material, (int)conveyor, (double)velocity->i, (double)velocity->j, (double)velocity->k);
			}
		}
	}
	if (props_conveyors.count)
		platform_log("h2 physics: %d conveyor materials", (int)props_conveyors.count);
}

/* the level's door springs: each crate placement whose physics model's
phantom type turns what is in it into line with a marker (its alignment
acceleration and most) */
static void props_springs_read(
	struct h2_cache *cache,
	unsigned long scenario)
{
	unsigned long palette, placements;
	long palette_count = 0, placement_count = 0, i;

	props_springs.count = 0;
	if (!h2_cache_block(cache, scenario + H2_SCENARIO_CRATE_PALETTE, 0x28, &palette_count, &palette) ||
		!h2_cache_block(cache, scenario + H2_SCENARIO_CRATES, H2_SCENARIO_CRATE_SIZE, &placement_count, &placements))
	{
		return;
	}
	for (i = 0; i < placement_count && props_springs.count < PROPS_MAXIMUM_SPRINGS; i++)
	{
		unsigned long placement = placements + H2_SCENARIO_CRATE_SIZE * (unsigned long)i, types;
		short entry = props_read_short(cache, placement);
		struct h2_cache_tag t, model, physics;
		long type_count = 0, k;
		real v[3];

		if (entry < 0 || entry >= palette_count ||
			!h2_cache_tag_get(cache, h2_cache_reference(cache, palette + 0x28 * (unsigned long)entry), &t) ||
			!h2_cache_tag_get(cache, h2_cache_reference(cache, t.address + H2_OBJECT_MODEL), &model) ||
			!h2_cache_tag_get(cache, h2_cache_reference(cache, model.address + H2_MODEL_PHYSICS_MODEL), &physics) ||
			!h2_cache_block(cache, physics.address + H2_PHMO_PHANTOM_TYPES, H2_PHMO_PHANTOM_TYPE_SIZE, &type_count, &types))
		{
			continue;
		}
		for (k = 0; k < type_count; k++)
		{
			unsigned long type = types + H2_PHMO_PHANTOM_TYPE_SIZE * (unsigned long)k;
			real acceleration = props_read_real(cache, type + 0x58), most = props_read_real(cache, type + 0x5C);

			if (!h2_cache_read32(cache, type + 0x0C) || !(acceleration > 0.f && acceleration < 100.f) || !(most > 0.f && most < 100.f))
				continue;
			props_read_vector(cache, placement + 8, v);
			props_springs.springs[props_springs.count].position.x = v[0];
			props_springs.springs[props_springs.count].position.y = v[1];
			props_springs.springs[props_springs.count].position.z = v[2];
			props_springs.springs[props_springs.count].acceleration = acceleration / (TICKS_PER_SECOND * TICKS_PER_SECOND);
			props_springs.springs[props_springs.count].speed = most / TICKS_PER_SECOND;
			if (props_log_level() >= 2)
			{
				platform_log("h2 physics: a door spring at %.2f %.2f %.2f: %.3f rad/s^2 to %.3f rad/s", (double)v[0], (double)v[1], (double)v[2],
					(double)acceleration, (double)most);
			}
			props_springs.count++;
			break;
		}
	}
}

void ragdolls_props_map_loaded(
	char const *map_name)
{
	char const *directory = map_name ? h2_maps_directory_of(map_name) : cache_files_map_directory();
	struct h2_cache *cache;
	struct h2_cache_tag scenario;
	unsigned long palette;
	long palette_count = 0, index;
	char why[160];

	props.kind_count = 0;
	props_springs.count = 0;
	props_shapes.count = 0;
	props_shapes.point_count = 0;
	memset(props_shapes.unread_types, 0, sizeof(props_shapes.unread_types));
	props.map_name[0] = 0;
	props.found = FALSE;
	props_conveyors.count = 0;
	props_made.count = 0;
	if (!map_name || !directory || !h2_level_is_halo2_map(directory, map_name))
		return;
	cache = h2_cache_open(directory, map_name, why, sizeof(why));
	if (!cache)
	{
		platform_log("h2 physics: %s.map cannot be read: %s (its crates stay where they are)", map_name, why);
		return;
	}
	snprintf(props.map_name, sizeof(props.map_name), "%s", map_name);
	/* (Halo 2's physics materials, from the shared map's globals) */
	props_materials.count = 0;
	{
		struct h2_cache *shared = h2_cache_open(directory, "shared", why, sizeof(why));

		if (shared)
		{
			long globals = NONE, tag_count = h2_cache_tag_count(shared), t;
			struct h2_cache_tag tag;
			unsigned long materials;
			long material_count = 0, k;

			for (t = 0; t < tag_count && globals == NONE; t++)
			{
				if (h2_cache_tag_get(shared, t, &tag) && tag.group_tag == 'matg')
					globals = t;
			}
			if (globals != NONE && h2_cache_tag_get(shared, globals, &tag) &&
				h2_cache_block(shared, tag.address + 0x150, 0xB4, &material_count, &materials))
			{
				for (k = 0; k < material_count && props_materials.count < PROPS_MAXIMUM_MATERIALS; k++)
				{
					unsigned long entry = materials + 0xB4 * k;

					if (!h2_cache_string(shared, h2_cache_read32(shared, entry),
						props_materials.entries[props_materials.count].name,
						sizeof(props_materials.entries[0].name)))
					{
						continue;
					}
					props_materials.entries[props_materials.count].friction = props_read_real(shared, entry + 0x1C);
					props_materials.entries[props_materials.count].restitution = props_read_real(shared, entry + 0x20);
					props_materials.entries[props_materials.count].density = props_read_real(shared, entry + 0x24);
					props_materials.count++;
				}
			}
			h2_jolt_ragdoll_map_loaded(cache, shared);
			h2_cache_close(shared);
		}
		platform_log("h2 physics: %d physics materials from shared.map's globals", (int)props_materials.count);
	}
	if (h2_cache_tag_get(cache, h2_cache_scenario_tag(cache), &scenario) &&
		h2_cache_block(cache, scenario.address + H2_SCENARIO_CRATE_PALETTE, 0x28, &palette_count, &palette))
	{
		for (index = 0; index < palette_count && props.kind_count < PROPS_MAXIMUM_KINDS; index++)
		{
			long tag = h2_cache_reference(cache, palette + 0x28 * index);
			struct props_kind *kind = &props.kinds[props.kind_count];
			short other;

			short shapes_before = props_shapes.count;
			long points_before = props_shapes.point_count;

			if (tag == NONE)
				continue;
			props_kind_read(cache, tag, kind);
			for (other = 0; other < props.kind_count && strcmp(props.kinds[other].name, kind->name); other++)
				;
			if (!kind->name[0] || (!kind->dynamic && !kind->joint_count) || other < props.kind_count)
			{
				props_shapes.count = shapes_before;
				props_shapes.point_count = points_before;
				continue;
			}
			if (props_log_level() >= 2 || HALO_ENV_ONCE("HALO_H2_DEBUG"))
			{
				short j;

				platform_log("h2 physics: %s: mass %.1f, acceleration scale %.2f, %d bodies, motion %d, damping %.2f/%.2f, %s, %d joints, material %s "
					"(friction %.2f, restitution with the ground %.2f)",
					kind->name, (double)kind->mass, (double)kind->acceleration_scale, (int)kind->body_count, (int)kind->motion_type,
					(double)kind->linear_damping, (double)kind->angular_damping, kind->dynamic ? "loose" : "hinged",
					(int)kind->joint_count, kind->material[0] ? kind->material : "none", (double)kind->material_friction,
					(double)kind->restitution);
				for (j = 0; j < kind->joint_count; j++)
				{
					struct props_joint const *joint = &kind->joints[j];

					platform_log("h2 physics:   joint %d (render node %d from %d): %s node %d from %d, pivot %.3f %.3f %.3f, axis %.3f %.3f %.3f, "
						"%.1f..%.1f degrees, mass %.1f, centre %.3f %.3f %.3f, inertia %.2f", (int)j, (int)joint->render_node,
						(int)joint->render_parent,
						joint->type == _props_joint_hinge ? "hinge" : joint->type == _props_joint_ragdoll ? "ragdoll" : "ball",
						(int)joint->node, (int)joint->parent,
						(double)joint->pivot.x, (double)joint->pivot.y, (double)joint->pivot.z, (double)joint->axis.i,
						(double)joint->axis.j, (double)joint->axis.k, (double)(joint->minimum * 57.29578f),
						(double)(joint->maximum * 57.29578f), (double)joint->mass, (double)joint->center_of_mass.x,
						(double)joint->center_of_mass.y, (double)joint->center_of_mass.z, (double)joint->inertia);
				}
			}
			props.kind_count++;
		}
	}
	props_conveyors_read(cache);
	if (h2_cache_tag_get(cache, h2_cache_scenario_tag(cache), &scenario))
		props_springs_read(cache, scenario.address);
	h2_cache_close(cache);
	platform_log("h2 physics: %s: %d crate kinds with physics (tier %s)", map_name, (int)props.kind_count,
		props_tier() == _props_tier_full ? "full" : props_tier() == _props_tier_reduced ? "reduced" : "off");
}

/* ---------- the props of a map */

static short props_kind_of_definition(
	long definition_index)
{
	char const *name = tag_get_name(definition_index);
	char const *prefix = "h2\\objects\\";
	short kind;

	if (!name || strncmp(name, prefix, strlen(prefix)))
		return NONE;
	name += strlen(prefix);
	for (kind = 0; kind < props.kind_count; kind++)
	{
		if (!strcmp(props.kinds[kind].name, name))
			return kind;
	}
	return NONE;
}

/* the prop's shape from its collision model: its bounds, a box's corners
or, a round one, two rings (the particles inset by their radius) */
/* (a hull in the object's own space, as its collision model is: its
bounds each within 15% (2 cm) of the collision's - a chunk's hull in its
body's own frame is not, and its particles would start in the ground) */
static boolean props_hull_fits(
	struct props_kind const *kind,
	real const low[3],
	real const high[3])
{
	real hull_low[3] = { 1e9f, 1e9f, 1e9f }, hull_high[3] = { -1e9f, -1e9f, -1e9f };
	short k, axis;

	for (k = 0; k < kind->hull_count; k++)
	{
		real const p[3] = { kind->hull[k].x, kind->hull[k].y, kind->hull[k].z };

		for (axis = 0; axis < 3; axis++)
		{
			hull_low[axis] = MIN(hull_low[axis], p[axis]);
			hull_high[axis] = MAX(hull_high[axis], p[axis]);
		}
	}
	for (axis = 0; axis < 3; axis++)
	{
		real tolerance = MAX(0.02f, 0.15f * (high[axis] - low[axis]));

		if (fabsf(hull_low[axis] - low[axis]) > tolerance || fabsf(hull_high[axis] - high[axis]) > tolerance)
			return FALSE;
	}
	return TRUE;
}

static boolean props_shape(
	struct props_prop *prop,
	struct object_datum const *object)
{
	struct object_definition const *definition = object_definition_get(object->definition_index);
	real low[3] = { 1e9f, 1e9f, 1e9f }, high[3] = { -1e9f, -1e9f, -1e9f };
	real round_reach[3] = { 0.f, 0.f, 0.f };
	long vertex_total = 0;
	short axis, ring;

	if (definition->object.collision_model.index != NONE)
	{
		struct collision_model const *model = collision_model_definition_get(definition->object.collision_model.index);
		short node_index, bsp_index;
		long vertex_index;

		for (node_index = 0; node_index < model->nodes.count; node_index++)
		{
			struct collision_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct collision_node);

			for (bsp_index = 0; bsp_index < node->bsps.count; bsp_index++)
			{
				struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&node->bsps, bsp_index, struct collision_bsp);

				for (vertex_index = 0; vertex_index < bsp->vertices.count; vertex_index++)
				{
					real_point3d const *p = (real_point3d const *)TAG_BLOCK_GET_ELEMENT(&bsp->vertices, vertex_index,
						struct collision_vertex);

					low[0] = MIN(low[0], p->x); high[0] = MAX(high[0], p->x);
					low[1] = MIN(low[1], p->y); high[1] = MAX(high[1], p->y);
					low[2] = MIN(low[2], p->z); high[2] = MAX(high[2], p->z);
					vertex_total++;
				}
			}
		}
		/* (round about an axis: no vertex further from it than its half
		width and a little; the box's corners would be 41% further) */
		for (axis = 0; axis < 3 && vertex_total >= 12; axis++)
		{
			short u = (short)((axis + 1) % 3), v = (short)((axis + 2) % 3);
			real cu = 0.5f * (low[u] + high[u]), cv = 0.5f * (low[v] + high[v]);
			real hu = 0.5f * (high[u] - low[u]), hv = 0.5f * (high[v] - low[v]);
			real most = 0.f;

			if (hu <= 0.f || hv <= 0.f || fabsf(hu - hv) > 0.15f * MAX(hu, hv))
				continue;
			for (node_index = 0; node_index < model->nodes.count; node_index++)
			{
				struct collision_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct collision_node);

				for (bsp_index = 0; bsp_index < node->bsps.count; bsp_index++)
				{
					struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&node->bsps, bsp_index,
						struct collision_bsp);

					for (vertex_index = 0; vertex_index < bsp->vertices.count; vertex_index++)
					{
						real const *p = (real const *)TAG_BLOCK_GET_ELEMENT(&bsp->vertices, vertex_index,
							struct collision_vertex);
						real du = p[u] - cu, dv = p[v] - cv;

						most = MAX(most, sqrtf(du * du + dv * dv));
					}
				}
			}
			if (most < 1.12f * MAX(hu, hv))
				round_reach[axis] = most;
		}
	}
	if (!vertex_total || high[0] - low[0] <= 0.f)
	{
		/* (no collision: a cube in its bounding sphere) */
		real h = MAX(0.05f, 0.55f * definition->object.bounding_radius);

		low[0] = low[1] = low[2] = -h;
		high[0] = high[1] = high[2] = h;
	}
	prop->local_middle.x = 0.5f * (low[0] + high[0]);
	prop->local_middle.y = 0.5f * (low[1] + high[1]);
	prop->local_middle.z = 0.5f * (low[2] + high[2]);
	prop->particle_count = 0;
	prop->box = FALSE;
	for (axis = 0; axis < 3; axis++)
	{
		prop->low[axis] = low[axis];
		prop->high[axis] = high[axis];
	}
	/* (the roundest axis, if any) */
	{
		short round = NONE;
		struct props_kind const *kind = &props.kinds[prop->kind];

		prop->particle_radius = PROPS_PARTICLE_RADIUS;
		prop->round_axis = -2;
		prop->rolling_radius = 0.f;
		prop->rolling_k = strstr(kind->name, "tire") ? 0.8f : 0.5f;
		for (axis = 0; axis < 3; axis++)
		{
			if (round_reach[axis] > 0.f && (round == NONE || round_reach[axis] < round_reach[round]))
				round = axis;
		}
		/* (a ball - Halo 2's sphere motion: a coconut -: particles over its
		surface) */
		if (kind->motion_type == 0 || kind->motion_type == 1)
		{
			real reach = 0.f;
			short k;

			for (axis = 0; axis < 3; axis++)
				reach = MAX(reach, 0.5f * (high[axis] - low[axis]));
			/* (thin particles on its surface, spread evenly - a Fibonacci
			sphere -, as many as the rings' budget) */
			{
				short count = props_tier() == _props_tier_full ? 32 : 20;

				prop->round_axis = -1;
				prop->rolling_radius = reach;
				prop->rolling_k = 0.4f;
				reach = MAX(0.01f, reach - PROPS_PARTICLE_RADIUS);
				for (k = 0; k < count; k++)
				{
					real z = 1.f - 2.f * (k + 0.5f) / count;
					real ring_radius = sqrtf(MAX(0.f, 1.f - z * z));
					real angle = 2.3999632f * k;

					prop->local[prop->particle_count].x = prop->local_middle.x + reach * ring_radius * cosf(angle);
					prop->local[prop->particle_count].y = prop->local_middle.y + reach * ring_radius * sinf(angle);
					prop->local[prop->particle_count].z = prop->local_middle.z + reach * z;
					prop->particle_count++;
				}
			}
		}
		/* (a round one's Halo 2 hull - the drums', coils', tires' and power
		modules' octagonal prisms -: a particle at each vertex, inset by its
		radius (the irregular ones - concrete chunks - keep their box: their
		hulls' particles fitted badly and drove them off). An octagon rests on a
		flat side and tips over an edge on a slope over 22.5 degrees, as
		Havok's polyhedron does: the rings of 24 rolled down 7.5 - the
		beach's tire and fusion coil rolled into the sea as the map began.
		HALO_H2_PROPS_ROUND=1: the rings, rolling on a round contact) */
		else if (round != NONE && kind->hull_count >= 8 && !HALO_ENV_ONCE("HALO_H2_PROPS_ROUND") && props_hull_fits(kind, low, high))
		{
			real_point3d centre = { 0.f, 0.f, 0.f };
			short k;

			for (k = 0; k < kind->hull_count; k++)
			{
				centre.x += kind->hull[k].x / kind->hull_count;
				centre.y += kind->hull[k].y / kind->hull_count;
				centre.z += kind->hull[k].z / kind->hull_count;
			}
			for (k = 0; k < kind->hull_count; k++)
			{
				real_vector3d in;
				real length;

				props_between(&kind->hull[k], &centre, &in);
				length = props_normalize(&in);
				prop->local[prop->particle_count] = kind->hull[k];
				props_move(&prop->local[prop->particle_count], &in, MIN(PROPS_PARTICLE_RADIUS, 0.5f * length));
				prop->particle_count++;
			}
			prop->local_middle = centre;
			if (props_log_level() >= 2)
				platform_log("h2 physics: %s hull %d vertices about %.3f %.3f %.3f; collision %.3f..%.3f %.3f..%.3f %.3f..%.3f",
					kind->name, (int)kind->hull_count, (double)centre.x, (double)centre.y, (double)centre.z,
					(double)low[0], (double)high[0], (double)low[1], (double)high[1], (double)low[2], (double)high[2]);
		}
		else if (round != NONE)
		{
			short ring_count = props_tier() == _props_tier_full ? PROPS_RING_FULL : PROPS_RING_REDUCED;
			short u = (short)((round + 1) % 3), v = (short)((round + 2) % 3);
			real outer = round_reach[round];
			real half_length = 0.5f * (high[round] - low[round]);
			/* (fat: nearly half its radius, no more than half its length - a
			tire is narrow) */
			/* (thin, on the rim: friction acts at a particle's centre, so one
			inside the rim would slide as the prop rolls and brake it) */
			real r = PROPS_PARTICLE_RADIUS;
			real reach = MAX(0.01f, outer - r);
			real half = MAX(0.f, half_length - r);

			prop->particle_radius = r;
			prop->round_axis = round;
			prop->rolling_radius = outer;
			prop->round_radius = round_reach[round];
			prop->round_half = 0.5f * (high[round] - low[round]);
			for (ring = 0; ring < 2; ring++)
			{
				short k;

				for (k = 0; k < ring_count; k++)
				{
					real angle = 6.2831853f * k / ring_count + (ring ? 3.1415927f / ring_count : 0.f);
					real p[3];

					p[round] = (ring ? half : -half);
					p[u] = reach * cosf(angle);
					p[v] = reach * sinf(angle);
					prop->local[prop->particle_count].x = prop->local_middle.x + p[0];
					prop->local[prop->particle_count].y = prop->local_middle.y + p[1];
					prop->local[prop->particle_count].z = prop->local_middle.z + p[2];
					prop->particle_count++;
				}
			}
		}
		/* (a box: a particle at each corner, each edge's middle and each
		face's middle - 26, its surface's 3 x 3 x 3 lattice. With its corners
		alone a crate stood on another only by them, and Halo 2's crates'
		collision models have bevelled edges (Turf's crate_tech_giant_blue:
		its top flat only 15 cm in from its sides, lower toward them): a top
		crate's corners, over the lower one's bevels, met nothing, and its
		bottom face, with no particle on it, went through the lower one's
		top - the stacks fell through when touched.
		A box rests on its face. The upper ones, slow, are not tested
		against the world (the props' step: more than 16 particles)) */
		else
		{
			short corner;

			prop->box = TRUE;
			for (corner = 0; corner < 27; corner++)
			{
				real p[3];
				short place[3];

				place[0] = (short)(corner % 3);
				place[1] = (short)((corner / 3) % 3);
				place[2] = (short)(corner / 9);
				if (place[0] == 1 && place[1] == 1 && place[2] == 1)
					continue;
				for (axis = 0; axis < 3; axis++)
				{
					real half = MAX(0.f, 0.5f * (high[axis] - low[axis]) - PROPS_PARTICLE_RADIUS);

					p[axis] = place[axis] == 0 ? -half : place[axis] == 2 ? half : 0.f;
				}
				prop->local[prop->particle_count].x = prop->local_middle.x + p[0];
				prop->local[prop->particle_count].y = prop->local_middle.y + p[1];
				prop->local[prop->particle_count].z = prop->local_middle.z + p[2];
				prop->particle_count++;
			}
		}
	}
	prop->radius = 0.f;
	for (ring = 0; ring < prop->particle_count; ring++)
		prop->radius = MAX(prop->radius, props_distance(&prop->local[ring], &prop->local_middle));
	prop->radius += prop->particle_radius;
	/* (its rolling inertia's share from Halo 2's own: I about its round
	axis over m r^2 - a ball's about any) */
	{
		struct props_kind const *kind = &props.kinds[prop->kind];
		short about = prop->round_axis >= 0 ? prop->round_axis : 0;

		if (prop->round_axis >= -1 && kind->inertia[about] > 0.f && kind->mass > 0.f && prop->rolling_radius > 0.01f)
		{
			prop->rolling_k = PIN(kind->inertia[about] / (kind->mass * prop->rolling_radius * prop->rolling_radius),
				0.2f, 1.2f);
		}
	}
	return prop->particle_count >= 4;
}

static void props_release_all(
	void)
{
#ifdef HALO_JOLT
	props_jolt_release();
#endif
	memset(props.slot_by_object, 0, sizeof(props.slot_by_object));
	memset(props.props, 0, sizeof(props.props));
	{
		short body;

		for (body = 0; body < PROPS_BODIES; body++)
			props_bodies[body].owner = NONE;
	}
	props.count = 0;
	props.found = FALSE;
	props.unsettled = 0;
}

/* the scenery object a prop if its kind is a loose crate's (a free slot's,
else a new one), asleep; NULL if it is not one */
static struct props_prop *props_add(
	long object_index,
	struct object_datum *object)
{
	short kind = props_kind_of_definition(object->definition_index);
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	struct props_prop *prop;
	short slot;

	if (kind == NONE || !props.kinds[kind].dynamic || object->object.parent_object_index != NONE ||
		absolute_index < 0 || absolute_index >= MAXIMUM_OBJECTS_PER_MAP)
	{
		return NULL;
	}
	/* (one a script made: a slot a deleted one left, else the next) */
	for (slot = 0; slot < props.count && props.props[slot].state != _prop_free; slot++)
		;
	if (slot == PROPS_MAXIMUM || slot >= 255)
		return NULL;
	prop = &props.props[slot];
#ifdef HALO_JOLT
	/* (a freed slot's body still in the world - a client's, whose world is
	never stepped, keeps it: out first) */
	if (slot < props.count)
		props_jolt_remove_freed(prop);
#endif
	memset(prop, 0, sizeof(*prop));
	prop->object_index = object_index;
	prop->definition_index = object->definition_index;
	prop->kind = kind;
	prop->state = _prop_asleep;
	prop->body = NONE;
	prop->rest_ticks = NONE;
	prop->client_moved_time = NONE;
	prop->placed = object->object.position;
	prop->placed_forward = object->object.forward;
	prop->placed_up = object->object.up;
	prop->jolt_body = NONE;
	if (!props_shape(prop, object))
	{
		prop->state = _prop_free;
		return NULL;
	}
	props.slot_by_object[absolute_index] = (unsigned char)(slot + 1);
	prop->settled = HALO_ENV_ONCE("HALO_H2_PHYSICS_NO_SETTLE") != NULL;
	if (!prop->settled)
		props.unsettled++;
	if (props_log_level() >= 2)
	{
		platform_log("h2 physics: prop %d %08lx %s at %.2f %.2f %.2f: %d particles, radius %.2f, mass %.0f",
			(int)slot, (unsigned long)object_index, props.kinds[kind].name, (double)object->object.position.x,
			(double)object->object.position.y, (double)object->object.position.z, (int)prop->particle_count,
			(double)prop->radius, (double)props.kinds[kind].mass);
	}
	if (slot == props.count)
		props.count++;
#ifdef HALO_JOLT
	props_jolt_add_made(prop);
#endif
	return prop;
}

/* the level's loose crates, as it placed them (each asleep) */
static void props_find(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	props_release_all();
	props.found = TRUE;
	props.map_generation = halo_map_generation;
	if (props_log_level() >= 2)
	{
		struct object_iterator all;
		struct object_datum *o;

		object_iterator_new(&all, _object_mask_all, 0);
		while ((o = (struct object_datum *)object_iterator_next(&all)) != NULL)
		{
			if (TEST_FLAG(o->object.flags, _object_outside_of_map_bit) && o->object.parent_object_index == NONE)
			{
				platform_log("h2 physics: outside the map: %08lx %s at %.2f %.2f %.2f", (unsigned long)all.index,
					tag_get_name(o->definition_index), (double)o->object.position.x, (double)o->object.position.y,
					(double)o->object.position.z);
			}
		}
	}
	if (!props.kind_count || props_tier() == _props_tier_off)
		return;
	object_iterator_new(&iterator, _object_mask_scenery, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL && props.count < PROPS_MAXIMUM)
		props_add(iterator.index, object);
	/* (a crate placed on another stays where it was placed: woken to settle it
	fell through the one under it, which sleeps - Turf's and Elongation's stacks
	stood one high, two of Turf's packing crates lost under the floor) */
	{
		short a, b_index;

		for (a = 0; a < props.count; a++)
		{
			struct props_prop *upper = &props.props[a];

			if (upper->state == _prop_free || upper->settled)
				continue;
			/* (nor one hung high, nothing under it for 3 wu: Headlong's hanging
			plate, on its cable at 31 wu, dropped to the street) */
			{
				struct collision_result collision;
				real_vector3d down;

				set_real_vector3d(&down, 0.0f, 0.0f, -3.0f);
				if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
						&upper->placed, &down, upper->object_index, &collision))
				{
					upper->hung = TRUE;
					upper->settled = TRUE;
					props.unsettled--;
					continue;
				}
			}
			/* (nor one a phantom holds where it stands - Gemini's column caps,
			their feet in their holders, the columns under them: woken to
			settle, nothing held them and they toppled off) */
			{
				struct object_datum const *upper_object = object_try_and_get(upper->object_index);
				struct props_kind const *upper_kind = &props.kinds[upper->kind];
				real_vector3d axes[3];
				real_point3d centre, marker;
				real hold[2], alignment[3];
				boolean negates = FALSE;

				if (upper_object)
				{
					props_object_axes(&upper_object->object.forward, &upper_object->object.up, axes);
					props_local_to_world(&upper_object->object.position, axes, props_object_scale(upper_object),
						&upper_kind->center_of_mass, &centre);
				}
				if (upper_object && props_phantom_holds(upper, upper_object, &centre, &marker, hold, &negates, alignment))
				{
					if (props_log_level())
						platform_log("h2 physics: %s %08lx stands in a phantom that holds it: hung there",
							upper_kind->name, (unsigned long)upper->object_index);
					upper->hung = TRUE;
					upper->settled = TRUE;
					props.unsettled--;
					continue;
				}
			}
			for (b_index = 0; b_index < props.count; b_index++)
			{
				struct props_prop *lower = &props.props[b_index];
				real dx = upper->placed.x - lower->placed.x, dy = upper->placed.y - lower->placed.y;

				if (b_index != a && lower->state != _prop_free && upper->placed.z - lower->placed.z > 0.1f &&
					upper->placed.z - lower->placed.z < upper->radius + lower->radius &&
					dx * dx + dy * dy < lower->radius * lower->radius)
				{
					upper->settled = TRUE;
					props.unsettled--;
					break;
				}
			}
		}
	}
	platform_log("h2 physics: %d loose props on %s", (int)props.count, props.map_name);
#ifdef HALO_JOLT
	if (props_jolt_on())
		props_jolt_build();
#endif
}

static struct props_prop *props_of_object(
	long object_index)
{
	long absolute_index;
	struct props_prop *prop;

	if (object_index == NONE)
		return NULL;
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	if (absolute_index < 0 || absolute_index >= MAXIMUM_OBJECTS_PER_MAP || !props.slot_by_object[absolute_index])
		return NULL;
	prop = &props.props[props.slot_by_object[absolute_index] - 1];
	return prop->object_index == object_index && prop->state != _prop_free ? prop : NULL;
}

/* ---------- conveyors */

/* the conveyor under the point within reach below it (the structure's
ground there, a moving material of the loaded BSP's): its motion along the
ground, world units a tick; FALSE: none */
static boolean props_conveyor_under(
	real_point3d const *point,
	real reach,
	long ignore_object,
	real_vector3d *belt)
{
	struct collision_result collision;
	real_vector3d down = { 0.f, 0.f, 0.f };
	short bsp, k;

	if (!props_conveyors.count)
		return FALSE;
	down.k = -reach;
	bsp = global_structure_bsp_index_get();
	props_stats.rays++;
	if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
			point, &down, ignore_object, &collision) ||
		collision.type != _collision_result_structure || collision.plane.n.k < 0.5f)
	{
		return FALSE;
	}
	for (k = 0; k < props_conveyors.count; k++)
	{
		if (props_conveyors.entries[k].bsp == bsp && props_conveyors.entries[k].material == collision.material_index)
		{
			real_vector3d const *v = &props_conveyors.entries[k].velocity;
			real into = props_dot(v, &collision.plane.n);

			belt->i = (v->i - collision.plane.n.i * into) / TICKS_PER_SECOND;
			belt->j = (v->j - collision.plane.n.j * into) / TICKS_PER_SECOND;
			belt->k = (v->k - collision.plane.n.k * into) / TICKS_PER_SECOND;
			return TRUE;
		}
	}
	return FALSE;
}

/* the conveyor under the prop anywhere along its length (its middle, and
either way along its object's forward and left axes, 0.6 of its radius
out: a long can lying across a belt's edge rides it) */
static boolean props_conveyor_under_prop(
	struct props_prop const *prop,
	real_point3d const *middle,
	struct object_datum const *object,
	real_vector3d *belt)
{
	real reach = prop->particle_radius + 0.3f + MAX(0.f, middle->z - object->object.position.z);
	real out = 0.6f * prop->radius;
	real_vector3d axes[3];
	short probe;

	if (!props_conveyors.count)
		return FALSE;
	props_object_axes(&object->object.forward, &object->object.up, axes);
	for (probe = 0; probe < 5; probe++)
	{
		real_point3d point = *middle;

		if (probe)
			props_move(&point, &axes[(probe - 1) / 2], (probe & 1) ? out : -out);
		if (props_conveyor_under(&point, MAX(reach, 0.5f * prop->radius + 0.3f), prop->object_index, belt))
			return TRUE;
	}
	return FALSE;
}

/* the prop's object moved along by its belt (asleep: its particles are
none; a client's copy between the host's places) */
static void props_object_carry(
	struct props_prop *prop,
	struct object_datum *object)
{
	real_point3d position = object->object.position;

	position.x += prop->belt.i;
	position.y += prop->belt.j;
	position.z += prop->belt.k;
	object_set_position(prop->object_index, &position, NULL, NULL);
}

/* off a conveyor's end: going on at the belt's speed (each particle's
motion a substep its share of the belt's a tick), as off a moving belt */
static void props_belt_momentum(
	struct props_prop *prop,
	real_vector3d const *belt)
{
	short index;

	if (!prop->particles)
		return;
	for (index = 0; index < prop->particle_count; index++)
		props_move(&prop->particles[index].previous, belt, -1.f / PROPS_SUBSTEPS);
}

/* (objects.c) an object a script made by its name: looked at next tick */
void ragdolls_props_note_made_by_name(
	long object_index)
{
	/* (ptick.h) the ragdolls and props keep their own state, outside the game state a
	speculative update's snapshot puts back: such an update is not speculated */
	if (HALO_PTICK_GUARDED(_ptick_abort_other, "ragdoll props note made by name"))
		return;
	if (object_index != NONE && props.kind_count && props_made.count < PROPS_MAXIMUM_MADE)
		props_made.objects[props_made.count++] = object_index;
}

static boolean props_wake(struct props_prop *prop, char const *why);

/* the objects scripts made since the last tick, those that are loose
crates made props (the host wakes them: they fall where they were made,
onto a belt or into a pit) */
static void props_made_update(
	void)
{
	short index;

	for (index = 0; index < props_made.count; index++)
	{
		long object_index = props_made.objects[index];
		struct object_datum *object = object_try_and_get_and_verify_type(object_index, _object_mask_scenery);
		struct props_prop *prop;

		if (!object)
			continue;
		/* (made before the map's first tick found the props: one already) */
		if ((prop = props_of_object(object_index)) == NULL && (prop = props_add(object_index, object)) == NULL)
			continue;
		prop->made_by_name = TRUE;
		prop->settling = FALSE;
		/* (not settled as the map began: woken now) */
		if (!prop->settled)
		{
			prop->settled = TRUE;
			props.unsettled--;
		}
		if (props_authority() && prop->state == _prop_asleep)
			props_wake(prop, "made by a script");
	}
	props_made.count = 0;
}

void ragdolls_props_note_surface_broken(
	real_point3d const *centre,
	real radius)
{
	/* (ptick.h) the ragdolls and props keep their own state, outside the game state a
	speculative update's snapshot puts back: such an update is not speculated */
	if (HALO_PTICK_GUARDED(_ptick_abort_other, "ragdoll props note surface broken"))
		return;
	short index;

	if (!props.kind_count || !centre || !props_authority())
		return;
	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];
		struct object_datum *object;
		real_vector3d to;

		if (prop->state != _prop_asleep || !(object = object_try_and_get(prop->object_index)))
			continue;
		props_between(centre, &object->object.bounding_sphere_center, &to);
		if (props_length(&to) <= radius + prop->radius + 0.25f)
			props_wake(prop, "the surface under it broke");
	}
}

/* ---------- waking, pushing */

static void props_sleep(
	struct props_prop *prop,
	char const *why)
{
	prop->state = _prop_asleep;
	prop->rest_ticks = 0;
	prop->settling = FALSE;
	props_stats.slept++;
#ifdef HALO_JOLT
	if (props_jolt_on())
		props_jolt_sleep(prop);
#endif
	/* (its body back to the pool) */
	if (prop->body >= 0 && prop->body < PROPS_BODIES)
		props_bodies[prop->body].owner = NONE;
	prop->body = NONE;
	prop->particles = NULL;
	prop->rest = NULL;
	if (props_log_level())
	{
		struct object_datum const *object = object_try_and_get(prop->object_index);

		platform_log("h2 physics: %s %08lx asleep (%s) after %ld ticks at %.3f %.3f %.3f", props.kinds[prop->kind].name,
			(unsigned long)prop->object_index, why, prop->awake_ticks, object ? (double)object->object.position.x : 0.0,
			object ? (double)object->object.position.y : 0.0, object ? (double)object->object.position.z : 0.0);
	}
}

/* (placed partly in solid structure - two of Zanzibar's fusion coils
sink into the floor -: lifted out a little at a time, else left as it
is: a particle that starts in solid structure meets nothing and falls
through the world; FALSE: still in it) */
static boolean props_lift_out(
	struct props_prop *prop,
	struct object_datum *object,
	char const *why)
{
	real_vector3d axes[3];
	real_point3d origin = object->object.position;
	short lift, index;

	props_object_axes(&object->object.forward, &object->object.up, axes);
	for (lift = 0; lift <= 10; lift++)
	{
		boolean solid = FALSE;

		for (index = 0; index < prop->particle_count && !solid; index++)
		{
			real_point3d p;

			props_local_to_world(&origin, axes, props_object_scale(object), &prop->local[index], &p);
			solid = collision_test_point(FLAG(_collision_test_structure_bit), &p, NONE);
		}
		if (!solid)
			break;
		origin.z += 0.05f;
	}
	if (lift > 10)
	{
		if (props_log_level())
			platform_log("h2 physics: %s %08lx not woken (%s): it stands in solid structure", props.kinds[prop->kind].name,
				(unsigned long)prop->object_index, why);
		return FALSE;
	}
	if (lift > 0)
		object_set_position(prop->object_index, &origin, NULL, NULL);
	return TRUE;
}

/* the particles where the object is, still */
static boolean props_wake(
	struct props_prop *prop,
	char const *why)
{
	struct object_datum *object = object_try_and_get(prop->object_index);
	real_vector3d axes[3];
	real_point3d middle;
	short index, awake = 0, oldest = NONE;

	if (!object)
		return FALSE;
	if (prop->state == _prop_awake)
		return TRUE;
#ifdef HALO_JOLT
	if (props_jolt_on())
		return props_jolt_wake(prop, why);
#endif
	/* (the particle solver has no phantoms: a prop a phantom holds up -
	Midship's platform, floating in its volume - stays where the level placed
	it, not woken to fall) */
	{
		real_vector3d none = { 0.f, 0.f, 0.f };
		boolean floats = FALSE;

		if (prop->hung && h2_phantoms_push_body(prop->object_index, &object->object.bounding_sphere_center, NULL, &none, &floats,
				NULL) && floats)
		{
			return FALSE;
		}
	}
	/* (room among the awake: the one awake longest put to sleep - never the
	one being stepped, which woke this one by striking it: its particles
	let go under it crashed the step - 08a, after a Covenant's death) */
	for (index = 0; index < props.count; index++)
	{
		if (props.props[index].state != _prop_awake || &props.props[index] == props_stepping)
			continue;
		awake++;
		if (oldest == NONE || props.props[index].woken < props.props[oldest].woken)
			oldest = index;
	}
	if (awake >= props_active_cap() && oldest != NONE)
		props_sleep(&props.props[oldest], "made room");
	/* (a body from the pool) */
	{
		short body;

		for (body = 0; body < PROPS_BODIES && props_bodies[body].owner != NONE; body++)
			;
		if (body == PROPS_BODIES)
			return FALSE;
		prop->body = body;
		props_bodies[body].owner = (short)(prop - props.props);
		prop->particles = props_bodies[body].particles;
		prop->rest = props_bodies[body].rest;
	}
	props_object_axes(&object->object.forward, &object->object.up, axes);
	/* (placed partly in solid structure - two of Zanzibar's fusion coils
	sink into the floor -: lifted out a little at a time, else left as it
	is: a particle that starts in solid structure meets nothing and falls
	through the world) */
	{
		real_point3d origin = object->object.position;
		short lift;

		for (lift = 0; lift <= 10; lift++)
		{
			boolean solid = FALSE;

			for (index = 0; index < prop->particle_count && !solid; index++)
			{
				real_point3d p;

				props_local_to_world(&origin, axes, props_object_scale(object), &prop->local[index], &p);
				solid = collision_test_point(FLAG(_collision_test_structure_bit), &p, NONE);
			}
			if (!solid)
				break;
			origin.z += 0.05f;
		}
		if (lift > 10)
		{
			if (props_log_level())
				platform_log("h2 physics: %s %08lx not woken (%s): it stands in solid structure", props.kinds[prop->kind].name,
					(unsigned long)prop->object_index, why);
			props_bodies[prop->body].owner = NONE;
			prop->body = NONE;
			prop->particles = NULL;
			prop->rest = NULL;
			return FALSE;
		}
		if (lift > 0)
			object_set_position(prop->object_index, &origin, NULL, NULL);
	}
	props_local_to_world(&object->object.position, axes, props_object_scale(object), &prop->local_middle, &middle);
	for (index = 0; index < prop->particle_count; index++)
	{
		struct ragdoll_particle *particle = &prop->particles[index];

		memset(particle, 0, sizeof(*particle));
		props_local_to_world(&object->object.position, axes, props_object_scale(object), &prop->local[index], &particle->position);
		particle->previous = particle->position;
		particle->start = particle->position;
		particle->inverse_mass = 1.f;
		particle->radius = prop->particle_radius;
		particle->node_index = 0;
		particle->parent = particle->child = particle->cluster = NONE;
		particle->collides = TRUE;
		props_between(&middle, &particle->position, &prop->rest[index]);
	}
	prop->quaternion[0] = 1.f;
	prop->quaternion[1] = prop->quaternion[2] = prop->quaternion[3] = 0.f;
	if (props_log_level() >= 4)
	{
		platform_log("h2 physics: %08lx woken in body %d: middle %.3f %.3f %.3f particle 0 %.3f %.3f %.3f local 0 %.3f %.3f %.3f rest 0 %.3f %.3f %.3f",
			(unsigned long)prop->object_index, (int)prop->body, (double)middle.x, (double)middle.y, (double)middle.z,
			(double)prop->particles[0].position.x, (double)prop->particles[0].position.y, (double)prop->particles[0].position.z,
			(double)prop->local[0].x, (double)prop->local[0].y, (double)prop->local[0].z, (double)prop->rest[0].i,
			(double)prop->rest[0].j, (double)prop->rest[0].k);
	}
	prop->wake_forward = object->object.forward;
	prop->wake_up = object->object.up;
	prop->state = _prop_awake;
	prop->still_ticks = 0;
	h2_object_sleep_wake(prop->object_index); /* (Halo 2's object sleep: a body moving wakes its object, 0x1c4a20) */
	prop->creep_ticks = 0;
	prop->awake_ticks = 0;
	prop->rest_ticks = NONE;
	prop->woken = ++props.sequence;
	props_stats.woken++;
	if (props_log_level())
	{
		platform_log("h2 physics: %s %08lx woken (%s) at %.3f %.3f %.3f", props.kinds[prop->kind].name,
			(unsigned long)prop->object_index, why, (double)object->object.position.x, (double)object->object.position.y,
			(double)object->object.position.z);
	}
	return TRUE;
}

/* the prop's middle and its velocity now (world units a tick) */
static void props_middle(
	struct props_prop const *prop,
	real_point3d *middle,
	real_vector3d *velocity)
{
	short index;

#ifdef HALO_JOLT
	if (props_jolt_on())
	{
		props_jolt_middle(prop, middle, velocity);
		return;
	}
#endif
	*middle = *global_origin3d;
	if (velocity)
		*velocity = *global_zero_vector3d;
	for (index = 0; index < prop->particle_count; index++)
	{
		middle->x += prop->particles[index].position.x;
		middle->y += prop->particles[index].position.y;
		middle->z += prop->particles[index].position.z;
		if (velocity)
		{
			velocity->i += prop->particles[index].position.x - prop->particles[index].previous.x;
			velocity->j += prop->particles[index].position.y - prop->particles[index].previous.y;
			velocity->k += prop->particles[index].position.z - prop->particles[index].previous.z;
		}
	}
	middle->x /= prop->particle_count;
	middle->y /= prop->particle_count;
	middle->z /= prop->particle_count;
	if (velocity)
	{
		/* (a tick's: the particles' motion is a substep's) */
		velocity->i *= (real)PROPS_SUBSTEPS / prop->particle_count;
		velocity->j *= (real)PROPS_SUBSTEPS / prop->particle_count;
		velocity->k *= (real)PROPS_SUBSTEPS / prop->particle_count;
	}
}

/* the prop (awake) given velocity change dv at point (NULL: its middle):
its particles' as a rigid body's of equal particles - the change at the
middle dv, the turn I^-1 (r x dv) (each particle a share of the mass) */
static void props_push(
	struct props_prop *prop,
	real_point3d const *point,
	real_vector3d const *dv)
{
	real_point3d middle;
	real_vector3d omega = { 0.f, 0.f, 0.f };
	real_vector3d limited;
	real dv_length = props_length(dv);
	short index;

	if (prop->state != _prop_awake || !(dv_length > 0.f))
		return;
#ifdef HALO_JOLT
	if (props_jolt_on())
	{
		props_jolt_push(prop, point, dv);
		return;
	}
#endif
	if (dv_length > PROPS_MAXIMUM_SPEED)
	{
		real_vector3d scaled = *dv;

		scaled.i *= PROPS_MAXIMUM_SPEED / dv_length;
		scaled.j *= PROPS_MAXIMUM_SPEED / dv_length;
		scaled.k *= PROPS_MAXIMUM_SPEED / dv_length;
		props_push(prop, point, &scaled);
		return;
	}
	props_stats.pushes++;
	/* (no faster than the most in all: a frag and the fusion coils it sets
	off throw a tire once, not three times over) */
	{
		real_vector3d velocity, wanted;
		real speed;

		props_middle(prop, &middle, &velocity);
		wanted.i = velocity.i + dv->i;
		wanted.j = velocity.j + dv->j;
		wanted.k = velocity.k + dv->k;
		speed = props_length(&wanted);
		if (speed > PROPS_MAXIMUM_SPEED)
		{
			limited.i = wanted.i * PROPS_MAXIMUM_SPEED / speed - velocity.i;
			limited.j = wanted.j * PROPS_MAXIMUM_SPEED / speed - velocity.j;
			limited.k = wanted.k * PROPS_MAXIMUM_SPEED / speed - velocity.k;
			if (props_dot(&limited, dv) <= 0.f)
				return;
			dv = &limited;
			dv_length = props_length(dv);
			if (!(dv_length > 1e-6f))
				return;
		}
	}
	if (point)
	{
		/* (the inertia of the particles about the middle, its inverse) */
		real m[3][3] = { { 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f }, { 0.f, 0.f, 0.f } };
		real inverse[3][3], determinant;
		real_vector3d r, torque;
		short a, b;

		for (index = 0; index < prop->particle_count; index++)
		{
			real_vector3d p;

			props_between(&middle, &prop->particles[index].position, &p);
			for (a = 0; a < 3; a++)
			{
				for (b = 0; b < 3; b++)
					m[a][b] += (a == b ? props_dot(&p, &p) : 0.f) - p.n[a] * p.n[b];
			}
		}
		determinant = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
			m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
			m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
		if (fabsf(determinant) > 1e-9f)
		{
			inverse[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) / determinant;
			inverse[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / determinant;
			inverse[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / determinant;
			inverse[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) / determinant;
			inverse[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / determinant;
			inverse[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / determinant;
			inverse[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) / determinant;
			inverse[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / determinant;
			inverse[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / determinant;
			props_between(&middle, point, &r);
			props_cross(&r, dv, &torque);
			for (a = 0; a < 3; a++)
			{
				omega.n[a] = prop->particle_count *
					(inverse[a][0] * torque.i + inverse[a][1] * torque.j + inverse[a][2] * torque.k);
			}
			/* (Halo 2's inertia, where its body has one: the turn about each
			of its own axes the impulse's moment over that axis' inertia - the
			mass's share: dv is the impulse over the mass) */
			{
				struct props_kind const *kind = &props.kinds[prop->kind];

				if (kind->inertia[0] > 0.f && kind->inertia[1] > 0.f && kind->inertia[2] > 0.f && kind->mass > 0.f)
				{
					struct ragdoll_rotation rotation;
					real_vector3d axes[3], axis;

					props_object_axes(&prop->wake_forward, &prop->wake_up, axes);
					ragdolls_solver_rotation_from_quaternion(prop->quaternion, &rotation);
					omega = *global_zero_vector3d;
					for (a = 0; a < 3; a++)
					{
						real about;

						ragdolls_solver_rotate(&rotation, &axes[a], &axis);
						about = kind->mass * props_dot(&torque, &axis) / kind->inertia[a];
						omega.i += axis.i * about;
						omega.j += axis.j * about;
						omega.k += axis.k * about;
					}
				}
			}
			/* (a turn no faster than the most) */
			{
				real turn = props_length(&omega);

				if (turn > PROPS_MAXIMUM_TURN)
				{
					omega.i *= PROPS_MAXIMUM_TURN / turn;
					omega.j *= PROPS_MAXIMUM_TURN / turn;
					omega.k *= PROPS_MAXIMUM_TURN / turn;
				}
			}
		}
	}
	for (index = 0; index < prop->particle_count; index++)
	{
		struct ragdoll_particle *particle = &prop->particles[index];
		real_vector3d p, spin;
		short plane;

		props_between(&middle, &particle->position, &p);
		props_cross(&omega, &p, &spin);
		/* (dv and the turn are a tick's; a particle's motion, position less
		previous, a substep's) */
		particle->previous.x -= (dv->i + spin.i) / PROPS_SUBSTEPS;
		particle->previous.y -= (dv->j + spin.j) / PROPS_SUBSTEPS;
		particle->previous.z -= (dv->k + spin.k) / PROPS_SUBSTEPS;
		/* (thrown off a surface: not kept to it) */
		for (plane = 0; plane < RAGDOLLS_SOLVER_PLANES; plane++)
		{
			if (particle->planes[plane].ticks > 0 && props_dot(&particle->planes[plane].normal, dv) > 0.2f * dv_length)
				particle->planes[plane].ticks = 0;
		}
	}
	prop->still_ticks = 0;
	prop->creep_ticks = 0;
}

/* a prop's velocity change for a body of mass meeting it at speed: as
much as momentum gives a light one, no more than PROPS_PUSH_MOST of it */
static real props_push_share(
	real pusher_mass,
	real prop_mass)
{
	return MIN(PROPS_PUSH_MOST, 2.f * pusher_mass / (pusher_mass + MAX(1.f, prop_mass)));
}

/* ---------- the blows (the machine that runs the game) */

/* a prop's particle's place (awake, the solver's; Jolt's, where its shape
has it on the object) */
static void props_point_at(
	struct props_prop const *prop,
	short index,
	real_point3d *point)
{
	struct object_datum const *object;
	real_vector3d axes[3];

	if (prop->particles)
	{
		*point = prop->particles[index].position;
		return;
	}
	object = object_try_and_get(prop->object_index);
	if (!object)
	{
		*point = *global_origin3d;
		return;
	}
	props_object_axes(&object->object.forward, &object->object.up, axes);
	props_local_to_world(&object->object.position, axes, props_object_scale(object), &prop->local[index], point);
}

void ragdolls_props_note_damage(
	long object_index,
	struct damage_data const *damage)
{
	struct props_prop *prop;
	struct damage_effect_definition const *effect;
	struct props_kind const *kind;
	real_vector3d direction, dv;
	real_point3d middle, at;
	real speed;
	boolean explosion, melee;
	short index;

	if (!damage || damage->definition_index == NONE || props_tier() == _props_tier_off)
		return;
	/* (a swinging prop: the host's, its clients sent its angles) */
	props_swing_note_damage(object_index, damage);
	if (!props_authority())
		return;
	prop = props_of_object(object_index);
	if (!prop || !object_try_and_get(object_index))
		return;
	effect = damage_effect_definition_get(damage->definition_index);
	if (!effect)
		return;
	kind = &props.kinds[prop->kind];
	melee = effect->damage.category == 6;
	explosion = !melee && effect->cutoff_radius > 0.f;
	/* (Halo 2's: the acceleration times the crate's scale, a tick's) */
	speed = MAX(0.f, effect->damage.instantaneous_acceleration) * kind->acceleration_scale;
	if (!(speed > PROPS_H2_IMPULSE_LEAST))
	{
		if (props_log_level())
		{
			platform_log("h2 physics: %s %08lx %s: not moved (%.2f x %.2f, at most %.1f wu/s)", kind->name,
				(unsigned long)object_index, explosion ? "in an explosion" : melee ? "struck" : "shot",
				(double)effect->damage.instantaneous_acceleration, (double)kind->acceleration_scale, (double)PROPS_H2_IMPULSE_LEAST);
		}
		return;
	}
	speed /= TICKS_PER_SECOND;
	if (!props_wake(prop, explosion ? "an explosion" : melee ? "a melee blow" : "a shot"))
		return;
	props_stats.blows++;
	props_middle(prop, &middle, NULL);
	if (explosion)
	{
		/* (Halo 2's: from the epicentre toward the nearest point of the
		prop's body - its collision model's box here -, lifted; a point
		impulse at the epicentre. Toward the nearest point, not the middle:
		a blast on the ground beside a drum kicks out its foot and tips its
		top back toward the blast, as the Xbox game's drums do, where toward
		the middle it tipped the top away and the floor threw it up) */
		real_point3d nearest;

		props_box_nearest(prop, object_get(object_index), &damage->epicenter, &nearest);
		props_between(&damage->epicenter, &nearest, &direction);
		if (props_normalize(&direction) < 1e-4f)
			direction = *global_up3d;
		direction.k += PROPS_H2_AREA_LIFT;
		props_normalize(&direction);
		at = damage->epicenter;
	}
	else
	{
		direction = damage->direction;
		if (props_normalize(&direction) < 1e-4f)
			direction = *global_forward3d;
		/* (at the particle nearest the line through the origin: where it
		was hit) */
		at = middle;
		if (props_jolt_on())
		{
			real_vector3d to, off;
			real along, away;

			props_between(&damage->origin, &middle, &to);
			along = props_dot(&to, &direction);
			at = damage->origin;
			props_move(&at, &direction, along);
			props_between(&middle, &at, &off);
			away = props_length(&off);
			if (away > 0.7f * prop->radius)
			{
				at = middle;
				props_move(&at, &off, 0.7f * prop->radius / away);
			}
		}
		else
		{
			real nearest = 1e9f;

			for (index = 0; index < prop->particle_count; index++)
			{
				real_vector3d to;
				real along, away;

				real_point3d p;

				props_point_at(prop, index, &p);
				props_between(&damage->origin, &p, &to);
				along = props_dot(&to, &direction);
				away = props_dot(&to, &to) - along * along;
				if (away < nearest)
				{
					nearest = away;
					at = p;
				}
			}
		}
	}
	dv.i = direction.i * speed;
	dv.j = direction.j * speed;
	dv.k = direction.k * speed;
	if (props_log_level())
	{
		platform_log("h2 physics: %s %08lx %s: %.2f wu/s (%.2f x %.2f)", kind->name,
			(unsigned long)object_index, explosion ? "thrown by an explosion" : melee ? "struck" : "shot",
			(double)(speed * TICKS_PER_SECOND), (double)effect->damage.instantaneous_acceleration,
			(double)kind->acceleration_scale);
	}
	props_push(prop, &at, &dv);
}

/* a prop let through by vehicles (its collision off) or not */
static void props_set_passable(
	struct props_prop *prop,
	struct object_datum *object,
	boolean passable)
{
	if (passable && prop->passable_ticks <= 0)
		prop->passable_age = 0;
	prop->passable_ticks = passable ? 3 : 0;
	SET_FLAG(object->object.flags, _object_no_collisions_bit, passable);
}

/* a vehicle's box in its own frame: its collision model's vertices, each
node's put where the vehicle's nodes are (a definition's, kept) - what a
prop meets, not its sphere (a Warthog's sphere reaches a metre past its
bumpers: props were knocked before it touched them) */
static boolean props_vehicle_box(
	long vehicle_index,
	struct object_datum const *vehicle,
	real low[3],
	real high[3])
{
	static struct { long definition_index; real low[3], high[3]; boolean valid; } boxes[8];
	static short next_box;
	struct object_definition const *definition = object_definition_get(vehicle->definition_index);
	struct collision_model const *model;
	real_matrix4x3 const *nodes;
	real_vector3d axes[3];
	short node_count, n, b, k;

	for (k = 0; k < 8; k++)
	{
		if (boxes[k].definition_index == vehicle->definition_index && boxes[k].valid)
		{
			memcpy(low, boxes[k].low, sizeof(boxes[k].low));
			memcpy(high, boxes[k].high, sizeof(boxes[k].high));
			return TRUE;
		}
	}
	if (definition->object.collision_model.index == NONE)
		return FALSE;
	model = collision_model_definition_get(definition->object.collision_model.index);
	node_count = (short)(vehicle->object.node_matrices.size / (short)sizeof(real_matrix4x3));
	nodes = (real_matrix4x3 const *)object_header_block_get(vehicle_index, &vehicle->object.node_matrices);
	props_object_axes(&vehicle->object.forward, &vehicle->object.up, axes);
	low[0] = low[1] = low[2] = 1e9f;
	high[0] = high[1] = high[2] = -1e9f;
	for (n = 0; n < model->nodes.count && n < node_count; n++)
	{
		struct collision_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, n, struct collision_node);

		for (b = 0; b < node->bsps.count; b++)
		{
			struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&node->bsps, b, struct collision_bsp);
			long v;

			for (v = 0; v < bsp->vertices.count; v++)
			{
				real_point3d world;
				real_vector3d offset;

				props_matrix_point(&nodes[n], (real_point3d const *)TAG_BLOCK_GET_ELEMENT(&bsp->vertices, v,
					struct collision_vertex), &world);
				props_between(&vehicle->object.position, &world, &offset);
				for (k = 0; k < 3; k++)
				{
					real along = props_dot(&offset, &axes[k]);

					low[k] = MIN(low[k], along);
					high[k] = MAX(high[k], along);
				}
			}
		}
	}
	if (!(high[0] > low[0]))
		return FALSE;
	boxes[next_box].definition_index = vehicle->definition_index;
	memcpy(boxes[next_box].low, low, sizeof(boxes[next_box].low));
	memcpy(boxes[next_box].high, high, sizeof(boxes[next_box].high));
	boxes[next_box].valid = TRUE;
	next_box = (short)((next_box + 1) % 8);
	return TRUE;
}

/* how far a point is from the vehicle's box (0 inside), and the box's
nearest point to it, in the world */
static real props_vehicle_box_distance(
	struct object_datum const *vehicle,
	real const low[3],
	real const high[3],
	real_point3d const *point,
	real_vector3d const *shift,
	real_point3d *nearest)
{
	real_vector3d axes[3], offset;
	real local[3], clamped[3], distance2 = 0.f;
	short k;

	props_object_axes(&vehicle->object.forward, &vehicle->object.up, axes);
	props_between(&vehicle->object.position, point, &offset);
	if (shift)
	{
		offset.i -= shift->i;
		offset.j -= shift->j;
		offset.k -= shift->k;
	}
	for (k = 0; k < 3; k++)
	{
		local[k] = props_dot(&offset, &axes[k]);
		clamped[k] = PIN(local[k], low[k], high[k]);
		distance2 += (local[k] - clamped[k]) * (local[k] - clamped[k]);
	}
	*nearest = vehicle->object.position;
	for (k = 0; k < 3; k++)
		props_move(nearest, &axes[k], clamped[k]);
	if (shift)
		props_move(nearest, shift, 1.f);
	return sqrtf(distance2);
}

/* a vehicle's mass for its pushes, kilograms: its Halo 2 force model's
(its phmo's mass, h2_vehicle_physics.h: the Scorpion 52011, the Warthog
3855, the Ghost 1526), else its physics tag's when that is of a vehicle's
size, else the Warthog-like stand-in */
static real props_vehicle_mass(
	struct object_datum const *vehicle)
{
	struct h2vp_definition const *h2 = h2_vehicle_physics_definition(vehicle->definition_index);
	struct object_definition const *definition = object_definition_get(vehicle->definition_index);
	struct physics_definition const *physics;

	if (h2 && h2->mass >= 100.f)
		return h2->mass;
	if (definition->object.physics.index == NONE)
		return PROPS_VEHICLE_MASS;
	physics = physics_definition_get(definition->object.physics.index);
	return physics->mass >= 100.f ? physics->mass : PROPS_VEHICLE_MASS;
}

/* each machine, each tick: a moving vehicle meeting a prop - its box (not
its sphere) within the prop's reach now or a tick on -: a light one let
through (it would stop the vehicle dead, as a wall) and knocked ahead, a
heavy one pushed; the machine that runs the game moves them
(props_unit_contacts handles the bipeds) */
static void props_vehicle_passage(
	boolean authority)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short index;

	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];
		struct object_datum *prop_object;

		if (prop->passable_ticks <= 0 || !(prop_object = object_try_and_get(prop->object_index)))
			continue;
		prop->passable_age++;
		if (--prop->passable_ticks <= 0 || prop->passable_age > PROPS_PASSABLE_MOST_TICKS)
			props_set_passable(prop, prop_object, FALSE);
	}
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		real_vector3d velocity = object->object.translational_velocity;
		real speed = props_length(&velocity);
		real low[3], high[3];

		if (object->object.parent_object_index != NONE || speed < 0.01f ||
			!props_vehicle_box(iterator.index, object, low, high))
		{
			continue;
		}
		for (index = 0; index < props.count; index++)
		{
			struct props_prop *prop = &props.props[index];
			struct object_datum *prop_object;
			struct props_kind const *kind = &props.kinds[prop->kind];
			real_point3d middle, nearest, nearest_next;
			real_vector3d to, away, axes[3];
			real now, next, reach;
			boolean light;

			if (prop->state == _prop_free || !(prop_object = object_try_and_get(prop->object_index)))
				continue;
			/* (far: nothing) */
			props_between(&object->object.bounding_sphere_center, &prop_object->object.bounding_sphere_center, &to);
			if (props_length(&to) > object->object.bounding_sphere_radius + prop->radius + 2.f * speed)
				continue;
			props_object_axes(&prop_object->object.forward, &prop_object->object.up, axes);
			props_local_to_world(&prop_object->object.position, axes, props_object_scale(prop_object), &prop->local_middle,
				&middle);
			reach = prop->radius + 0.03f;
			now = props_vehicle_box_distance(object, low, high, &middle, NULL, &nearest);
			next = props_vehicle_box_distance(object, low, high, &middle, &velocity, &nearest_next);
			if (now > reach && next > reach)
				continue;
			light = kind->mass < PROPS_VEHICLE_PASS_MASS;
			if (light)
			{
				if (prop->passable_ticks <= 0 && props_log_level())
				{
					platform_log("h2 physics: %s %08lx let through by vehicle %08lx (%.1f m/s, %.2f from its box)", kind->name,
						(unsigned long)prop->object_index, (unsigned long)iterator.index,
						(double)(speed * 3.048f * TICKS_PER_SECOND), (double)MIN(now, next));
				}
				props_set_passable(prop, prop_object, TRUE);
			}
			if (authority && !props_jolt_on() && (prop->state == _prop_awake || props_wake(prop, "a vehicle")))
			{
				/* (the vehicle's own mass against the prop's, Halo 2's
				bodies: a Scorpion (52011 kg) or a Warthog (3855) sends
				Metropolis's cars (an uberchassis 1866 kg, a panel truck
				9300) off at its own speed and more, a Ghost (1526) is
				stopped by one. Every vehicle taken as 1500 kg, a heavy prop
				was pushed at 0.89 of the vehicle's speed and never over
				7.2 m/s, so the tank rammed the car it was pushing every
				tick, and the pushed car shook. A light one, let through and
				knocked ahead, is capped as before) */
				real vehicle_mass = props_vehicle_mass(object);
				real share = props_push_share(vehicle_mass, kind->mass);
				real wanted = light ? MIN(speed * MIN(1.f, share), 0.8f * PROPS_PUSH_MAXIMUM_SPEED) :
					MIN(speed * share, PROPS_MAXIMUM_SPEED);
				real_vector3d prop_velocity, direction, dv;
				real along;

				/* (along the vehicle's way and out from its box where it meets
				the prop) */
				props_between(now <= next ? &nearest : &nearest_next, &middle, &away);
				if (props_normalize(&away) < 1e-4f)
				{
					away = velocity;
					props_normalize(&away);
				}
				direction = velocity;
				props_normalize(&direction);
				direction.i += away.i;
				direction.j += away.j;
				direction.k += MAX(0.f, away.k);
				props_normalize(&direction);
				props_middle(prop, &middle, &prop_velocity);
				along = props_dot(&prop_velocity, &direction);
				if (along < wanted)
				{
					real_point3d at = now <= next ? nearest : nearest_next;

					dv.i = direction.i * (wanted - along);
					dv.j = direction.j * (wanted - along);
					dv.k = direction.k * (wanted - along) + (light ? 0.15f * (wanted - along) : 0.f);
					/* (struck where the box meets it: it turns as well as goes) */
					props_push(prop, &at, &dv);
				}
			}
		}
	}
}

/* the units walking and driving into props: each living biped's motion
(against one, its throttle) and each moving vehicle's into a heavy prop
(the light ones: props_vehicle_passage) met with a vector that finds
scenery; one that finds a prop pushes it */
static void props_unit_contacts(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		struct unit_datum const *unit = (struct unit_datum const *)object;
		boolean vehicle = object->object.type == _object_type_vehicle;
		real_vector3d motion = object->object.translational_velocity;
		real_vector3d direction;
		real speed, reach, unit_radius, unit_mass;
		short index;

		if (object->object.parent_object_index != NONE || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		unit_radius = vehicle ? object->object.bounding_sphere_radius :
			MAX(0.1f, biped_definition_get(object->definition_index)->biped.collision_radius);
		unit_mass = vehicle ? PROPS_VEHICLE_MASS : PROPS_BIPED_MASS;
		speed = props_length(&motion);
		/* (a biped standing against one: where it means to go) */
		if (!vehicle && speed < 0.25f * PROPS_BIPED_PUSH_SPEED)
		{
			real_vector3d throttle = unit->unit.throttle;

			throttle.k = 0.f;
			if (props_length(&throttle) < 0.3f)
				continue;
			props_normalize(&throttle);
			motion.i = throttle.i * PROPS_BIPED_PUSH_SPEED;
			motion.j = throttle.j * PROPS_BIPED_PUSH_SPEED;
			motion.k = 0.f;
			speed = PROPS_BIPED_PUSH_SPEED;
		}
		if (speed < 0.003f)
			continue;
		direction = motion;
		props_normalize(&direction);
		reach = unit_radius + 2.f * speed + 0.1f;
		for (index = 0; index < props.count; index++)
		{
			struct props_prop *prop = &props.props[index];
			struct object_datum *prop_object;
			real_point3d middle;
			real_vector3d to;
			short ray;

			if (prop->state == _prop_free || prop->passable_ticks > 0 || vehicle ||
				!(prop_object = object_try_and_get(prop->object_index)))
			{
				continue;
			}
#ifdef HALO_JOLT
			/* (one a phantom holds takes the bipeds on it by their weight
			and their landings: props_jolt_riders) */
			if (prop->hung && prop->jolt_body != NONE && props_jolt_on())
				continue;
#endif
			middle = prop_object->object.bounding_sphere_center;
			props_between(&object->object.bounding_sphere_center, &middle, &to);
			if (props_length(&to) > prop_object->object.bounding_sphere_radius + reach + unit_radius ||
				props_dot(&to, &direction) <= 0.f)
			{
				continue;
			}
			/* (two vectors: at the unit's middle and low, a crate below a
			Spartan's waist) */
			for (ray = 0; ray < 2; ray++)
			{
				struct collision_result collision;
				real_point3d start = object->object.bounding_sphere_center;
				real_vector3d vector;

				if (ray == 1)
				{
					start.z -= vehicle ? 0.35f * unit_radius : 0.6f * MAX(0.1f, object->object.bounding_sphere_center.z -
						object->object.position.z);
				}
				vector.i = direction.i * (reach + unit_radius);
				vector.j = direction.j * (reach + unit_radius);
				vector.k = direction.k * (reach + unit_radius);
				props_stats.rays++;
				if (collision_test_vector(PROPS_CONTACT_FLAGS, &start, &vector, iterator.index, &collision) &&
					collision.object_index == prop->object_index)
				{
					real share = props_push_share(unit_mass, props.kinds[prop->kind].mass);
					real wanted = speed * share;
					real_vector3d prop_velocity, dv;
					real along;

					if (prop->state != _prop_awake && !props_wake(prop, vehicle ? "a vehicle" : "a biped"))
						break;
					props_middle(prop, &middle, &prop_velocity);
					along = props_dot(&prop_velocity, &direction);
					if (along >= wanted)
						break;
					dv.i = direction.i * (wanted - along);
					dv.j = direction.j * (wanted - along);
					dv.k = direction.k * (wanted - along);
					props_push(prop, &collision.point, &dv);
					break;
				}
			}
		}
	}
}

/* ---------- stepping */

static void props_solve_shape(
	struct props_prop *prop)
{
	real_point3d middle;
	real_vector3d a[3];
	struct ragdoll_rotation rotation;
	short index, axis;

	props_middle(prop, &middle, NULL);
	memset(a, 0, sizeof(a));
	for (index = 0; index < prop->particle_count; index++)
	{
		real_vector3d p;

		props_between(&middle, &prop->particles[index].position, &p);
		for (axis = 0; axis < 3; axis++)
		{
			a[axis].i += p.i * prop->rest[index].n[axis];
			a[axis].j += p.j * prop->rest[index].n[axis];
			a[axis].k += p.k * prop->rest[index].n[axis];
		}
	}
	ragdolls_solver_extract_rotation(a, prop->quaternion, 3);
	ragdolls_solver_rotation_from_quaternion(prop->quaternion, &rotation);
	for (index = 0; index < prop->particle_count; index++)
	{
		real_vector3d offset;

		ragdolls_solver_rotate(&rotation, &prop->rest[index], &offset);
		prop->particles[index].position = middle;
		props_move(&prop->particles[index].position, &offset, 1.f);
	}
}

/* the object put where the particles are: their fitted rotation and
middle */
static void props_place_object(
	struct props_prop *prop,
	struct object_datum *object)
{
	struct ragdoll_rotation rotation;
	real_point3d middle, position;
	real_vector3d forward, up, axes[3], local_middle;

	props_middle(prop, &middle, NULL);
	ragdolls_solver_rotation_from_quaternion(prop->quaternion, &rotation);
	ragdolls_solver_rotate(&rotation, &prop->wake_forward, &forward);
	ragdolls_solver_rotate(&rotation, &prop->wake_up, &up);
	props_normalize(&forward);
	/* (exactly square) */
	{
		real along = props_dot(&up, &forward);

		up.i -= forward.i * along;
		up.j -= forward.j * along;
		up.k -= forward.k * along;
		props_normalize(&up);
	}
	props_object_axes(&forward, &up, axes);
	/* (the object's origin: the middle less the shape's middle turned) */
	local_middle.i = props_object_scale(object) * (axes[0].i * prop->local_middle.x + axes[1].i * prop->local_middle.y +
		axes[2].i * prop->local_middle.z);
	local_middle.j = props_object_scale(object) * (axes[0].j * prop->local_middle.x + axes[1].j * prop->local_middle.y +
		axes[2].j * prop->local_middle.z);
	local_middle.k = props_object_scale(object) * (axes[0].k * prop->local_middle.x + axes[1].k * prop->local_middle.y +
		axes[2].k * prop->local_middle.z);
	position = middle;
	props_move(&position, &local_middle, -1.f);
	object_set_position(prop->object_index, &position, &forward, &up);
}

/* (props_step) the box props near an awake one, for their boxes: Halo 2's
crates meet each other as their physics models' boxes, not
as their collision models, whose edges are bevelled: a crate stacked on
another met the lower one's bevels at its corners and went through its
top (Turf's stacks). Each its object's frame, as placed now */
enum { PROPS_BOX_NEAR = 8 };
struct props_box_near
{
	struct props_prop *prop;
	real_point3d origin;
	real_vector3d axes[3];
	real scale;
};

static short props_boxes_near(struct props_prop const *prop, struct props_box_near *near)
{
	real_point3d middle;
	short index, count = 0;

	props_middle(prop, &middle, NULL);
	for (index = 0; index < props.count && count < PROPS_BOX_NEAR; index++)
	{
		struct props_prop *other = &props.props[index];
		struct object_datum *object;
		real_point3d other_middle;

		if (other == prop || other->state == _prop_free || !other->box ||
			!(object = object_try_and_get(other->object_index)) || object->definition_index != other->definition_index)
		{
			continue;
		}
		near[count].prop = other;
		near[count].origin = object->object.position;
		props_object_axes(&object->object.forward, &object->object.up, near[count].axes);
		near[count].scale = props_object_scale(object);
		props_local_to_world(&near[count].origin, near[count].axes, near[count].scale, &other->local_middle, &other_middle);
		if (props_distance(&middle, &other_middle) < prop->radius + other->radius * near[count].scale + 0.25f)
			count++;
	}
	return count;
}

/* a particle against the near props' boxes (their collision models' bounds,
as its own shape is): out of one it is in, through the face it came in by
(else the nearest), that face kept to as a plane; the prop met, NULL none */
static struct props_prop *props_box_contact(struct ragdoll_particle *particle, struct props_box_near const *near,
	short near_count, struct ragdolls_solver_friction const *friction)
{
	short k;

	for (k = 0; k < near_count; k++)
	{
		struct props_prop const *other = near[k].prop;
		real r = particle->radius / near[k].scale;
		real here[3], before[3];
		real_vector3d offset, normal;
		real_point3d face;
		short axis, best_axis = NONE, best_side = 0;
		real best = 0.f;
		boolean inside = TRUE;

		props_between(&near[k].origin, &particle->position, &offset);
		for (axis = 0; axis < 3; axis++)
			here[axis] = props_dot(&offset, &near[k].axes[axis]) / near[k].scale;
		for (axis = 0; axis < 3 && inside; axis++)
			inside = here[axis] > other->low[axis] - r && here[axis] < other->high[axis] + r;
		if (!inside)
			continue;
		props_between(&near[k].origin, &particle->start, &offset);
		for (axis = 0; axis < 3; axis++)
			before[axis] = props_dot(&offset, &near[k].axes[axis]) / near[k].scale;
		/* (the face it crossed this tick, the least deep of them. One it was
		in already is left: two placed overlapping, as Halo 2's levels place
		some crates side by side, are not driven apart - their collision
		models meet as they did) */
		for (axis = 0; axis < 3; axis++)
		{
			real low_depth = here[axis] - (other->low[axis] - r), high_depth = other->high[axis] + r - here[axis];

			if (before[axis] <= other->low[axis] - r && (best_axis == NONE || low_depth < best))
			{
				best = low_depth;
				best_axis = axis;
				best_side = -1;
			}
			if (before[axis] >= other->high[axis] + r && (best_axis == NONE || high_depth < best))
			{
				best = high_depth;
				best_axis = axis;
				best_side = 1;
			}
		}
		if (best_axis == NONE)
			continue;
		normal = near[k].axes[best_axis];
		if (best_side < 0)
		{
			normal.i = -normal.i;
			normal.j = -normal.j;
			normal.k = -normal.k;
		}
		{
			real_point3d local;

			local.x = here[0];
			local.y = here[1];
			local.z = here[2];
			(&local.x)[best_axis] = best_side < 0 ? other->low[best_axis] : other->high[best_axis];
			props_local_to_world(&near[k].origin, near[k].axes, near[k].scale, &local, &face);
		}
		ragdolls_solver_plane_remember(particle, &normal, &face);
		ragdolls_solver_plane_keep(particle, &normal, props_dot(&normal, (real_vector3d const *)&face), friction);
		return near[k].prop;
	}
	return NULL;
}

/* a tick of an awake prop */
static void props_step(
	struct props_prop *prop,
	struct object_datum *object)
{
	struct props_kind const *kind = &props.kinds[prop->kind];
	real step_gravity = global_gravity / (PROPS_SUBSTEPS * PROPS_SUBSTEPS);
	real damping = PROPS_AIR_DAMPING * (1.f - MIN(0.5f, kind->linear_damping / (TICKS_PER_SECOND * PROPS_SUBSTEPS)));
	real most = 0.f;
	real upper;
	short substep, iteration, index;
	/* (a round prop on its curved side: it rolls - the ground under it
	slippery to its particles, its turn made from how far it goes) */
	boolean rolling = FALSE;
	real_vector3d ground_normal = { 0.f, 0.f, 0.f }, roll_axis = { 0.f, 0.f, 1.f };
	real_point3d middle_start;
	struct ragdolls_solver_friction const *friction = &kind->friction;
	static struct ragdolls_solver_friction const slippery = { 0.03f, 0.02f };
	struct props_box_near near[PROPS_BOX_NEAR];
	short near_count;

	props_middle(prop, &middle_start, NULL);
	/* (on a conveyor: carried along by its motion this tick, particles and
	all, its velocity its own) */
	if (props_conveyors.count)
	{
		boolean was_riding = prop->riding;
		real_vector3d was_belt = prop->belt;

		prop->riding = !prop->settling && props_conveyor_under_prop(prop, &middle_start, object, &prop->belt);
		if (prop->riding)
		{
			for (index = 0; index < prop->particle_count; index++)
			{
				props_move(&prop->particles[index].position, &prop->belt, 1.f);
				props_move(&prop->particles[index].previous, &prop->belt, 1.f);
			}
			props_move(&middle_start, &prop->belt, 1.f);
		}
		else if (was_riding)
			props_belt_momentum(prop, &was_belt);
	}
	/* (on the ground on its curved side: one vector down from its middle
	finds the ground and its slope) */
	if (prop->round_axis >= -1)
	{
		struct collision_result collision;
		real_vector3d down = { 0.f, 0.f, 0.f };

		down.k = -(prop->rolling_radius + 0.15f);
		props_stats.rays++;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
				FLAG(_collision_test_ignore_invisible_surfaces_bit) | FLAG(_collision_test_objects_bit) |
				FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
				&middle_start, &down, prop->object_index, &collision) &&
			collision.plane.n.k > 0.5f)
		{
			ground_normal = collision.plane.n;
			if (prop->round_axis == -1)
				rolling = TRUE;
			else
			{
				struct ragdoll_rotation rotation;
				real_vector3d axes[3];

				props_object_axes(&prop->wake_forward, &prop->wake_up, axes);
				ragdolls_solver_rotation_from_quaternion(prop->quaternion, &rotation);
				ragdolls_solver_rotate(&rotation, &axes[prop->round_axis], &roll_axis);
				props_normalize(&roll_axis);
				rolling = fabsf(props_dot(&roll_axis, &ground_normal)) < 0.35f;
			}
		}
		if (rolling)
		{
			short plane;

			friction = &slippery;
			/* (its particles let go of the planes they held: the ground is
			met below as one round contact) */
			for (index = 0; index < prop->particle_count; index++)
			{
				for (plane = 0; plane < RAGDOLLS_SOLVER_PLANES; plane++)
					prop->particles[index].planes[plane].ticks = 0;
			}
		}
	}
	for (index = 0; index < prop->particle_count; index++)
		prop->particles[index].start = prop->particles[index].position;
	for (substep = 0; substep < PROPS_SUBSTEPS; substep++)
	{
		for (index = 0; index < prop->particle_count; index++)
		{
			struct ragdoll_particle *particle = &prop->particles[index];
			real_vector3d motion;

			props_between(&particle->previous, &particle->position, &motion);
			particle->previous = particle->position;
			props_move(&particle->position, &motion, damping);
			particle->position.z -= step_gravity;
			particle->pushed = 0.f;
		}
		/* (Halo 2's angular damping - its rigid body's, a share a second:
		the crates' 0.05, the Midship platform's 0.3 -: each particle's
		motion about the body's mean motion, its turn, kept 1 - d dt) */
		if (kind->angular_damping > 0.f && prop->particle_count > 0)
		{
			real keep = 1.f - MIN(0.5f, kind->angular_damping / (TICKS_PER_SECOND * PROPS_SUBSTEPS));
			real_vector3d mean = { 0.f, 0.f, 0.f };

			for (index = 0; index < prop->particle_count; index++)
			{
				mean.i += prop->particles[index].position.x - prop->particles[index].previous.x;
				mean.j += prop->particles[index].position.y - prop->particles[index].previous.y;
				mean.k += prop->particles[index].position.z - prop->particles[index].previous.z;
			}
			mean.i /= prop->particle_count;
			mean.j /= prop->particle_count;
			mean.k /= prop->particle_count;
			for (index = 0; index < prop->particle_count; index++)
			{
				struct ragdoll_particle *particle = &prop->particles[index];

				particle->position.x = particle->previous.x + mean.i + (particle->position.x - particle->previous.x - mean.i) * keep;
				particle->position.y = particle->previous.y + mean.j + (particle->position.y - particle->previous.y - mean.j) * keep;
				particle->position.z = particle->previous.z + mean.k + (particle->position.z - particle->previous.z - mean.k) * keep;
			}
		}
		for (iteration = 0; iteration < PROPS_ITERATIONS; iteration++)
		{
			props_solve_shape(prop);
			for (index = 0; index < prop->particle_count; index++)
				ragdolls_solver_solve_planes(&prop->particles[index]);
		}
		for (index = 0; index < prop->particle_count; index++)
			ragdolls_solver_keep_planes(&prop->particles[index], friction);
	}
	{
		real_point3d middle;

		props_middle(prop, &middle, NULL);
		upper = middle.z + 0.3f * prop->radius;
	}
	/* (the world met: the structure and the objects - another prop struck
	is knocked as it was struck; the box props near as their boxes) */
	near_count = props_boxes_near(prop, near);
	for (index = 0; index < prop->particle_count; index++)
	{
		struct ragdoll_particle *particle = &prop->particles[index];
		real_vector3d velocity;
		long met = NONE;
		boolean hit;

		props_between(&particle->start, &particle->position, &velocity);
		/* (a round prop's many particles: those well above its middle, moving
		slowly, not tested - what it rests and rolls on is below) */
		if (prop->particle_count > 16 && particle->position.z > upper && props_length(&velocity) < 0.05f)
			continue;
		/* (rolling: the lower particles' ground is the round contact's) */
		if (rolling)
		{
			real_point3d middle_now;
			real_vector3d offset;

			props_middle(prop, &middle_now, NULL);
			props_between(&middle_now, &particle->position, &offset);
			if (props_dot(&offset, &ground_normal) < -0.3f * prop->rolling_radius)
				continue;
		}
		props_stats.rays++;
		{
			real_vector3d incoming;

			props_between(&particle->previous, &particle->position, &incoming);
			particle->animated.x = incoming.i;
			particle->animated.y = incoming.j;
			particle->animated.z = incoming.k;
		}
		hit = ragdolls_solver_collide_particle(particle, prop->passable_ticks > 0 ?
			PROPS_COLLISION_FLAGS & ~FLAG(_collision_test_objects_vehicles_bit) : PROPS_COLLISION_FLAGS,
			prop->object_index, friction, &met);
		/* (and the box props near as their boxes: props_box_contact) */
		if (near_count)
		{
			struct props_prop *box = props_box_contact(particle, near, near_count, friction);

			if (box)
			{
				hit = TRUE;
				if (met == NONE)
					met = box->object_index;
			}
		}
		if (hit && (kind->restitution > 0.f || met != NONE))
		{
			struct props_prop *other = props_of_object(met);
			short plane;

			/* (a hard strike bounces back by Halo 2's restitution - the
			material's with the ground's: the newest plane met, the motion
			into it before) */
			for (plane = 0; plane < RAGDOLLS_SOLVER_PLANES && kind->restitution > 0.f; plane++)
			{
				struct ragdoll_plane const *met_plane = &particle->planes[plane];
				real_vector3d incoming, now;
				real into, now_normal;

				if (met_plane->ticks != RAGDOLLS_SOLVER_PLANE_TICKS)
					continue;
				incoming.i = particle->animated.x;
				incoming.j = particle->animated.y;
				incoming.k = particle->animated.z;
				into = props_dot(&incoming, &met_plane->normal);
				if (into > -PROPS_SPEED(3.6f) / PROPS_SUBSTEPS)
					break;
				props_between(&particle->previous, &particle->position, &now);
				now_normal = props_dot(&now, &met_plane->normal);
				/* (its motion along the plane kept, back off it -e of what came in) */
				props_move(&particle->previous, &met_plane->normal, now_normal + kind->restitution * into);
				break;
			}
			if (met == NONE)
				continue;

			if (other && other != prop && props_length(&velocity) > PROPS_SPEED(0.5f))
			{
				real share = props_push_share(kind->mass, props.kinds[other->kind].mass) * 0.5f;
				real_vector3d dv = velocity;

				if (other->state == _prop_awake || props_wake(other, "another prop"))
				{
					dv.i *= share;
					dv.j *= share;
					dv.k *= share;
					props_push(other, &particle->position, &dv);
				}
			}
		}
	}
	if (rolling)
	{
		real_point3d middle_now;
		real_vector3d travel, turn, gravity_along;
		real along_normal, angle, share;

		props_middle(prop, &middle_now, NULL);
		/* (the round contact: held its radius off the ground, along the
		slope's normal, no motion into it) */
		{
			struct collision_result collision;
			real_vector3d probe;
			real reach = prop->rolling_radius + 0.15f;

			probe.i = -ground_normal.i * reach;
			probe.j = -ground_normal.j * reach;
			probe.k = -ground_normal.k * reach;
			props_stats.rays++;
			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_ignore_invisible_surfaces_bit) | FLAG(_collision_test_objects_bit) |
					FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
					&middle_now, &probe, prop->object_index, &collision))
			{
				real gap = collision.t * reach - prop->rolling_radius;

				if (gap < 0.f)
				{
					for (index = 0; index < prop->particle_count; index++)
					{
						props_move(&prop->particles[index].position, &ground_normal, -gap);
						props_move(&prop->particles[index].previous, &ground_normal, -gap);
					}
					props_move(&middle_now, &ground_normal, -gap);
				}
				for (index = 0; index < prop->particle_count; index++)
				{
					struct ragdoll_particle *particle = &prop->particles[index];
					real_vector3d velocity;
					real into;

					props_between(&particle->previous, &particle->position, &velocity);
					into = props_dot(&velocity, &ground_normal);
					if (into < 0.f)
						props_move(&particle->previous, &ground_normal, into);
				}
			}
		}
		props_between(&middle_start, &middle_now, &travel);
		along_normal = props_dot(&travel, &ground_normal);
		travel.i -= ground_normal.i * along_normal;
		travel.j -= ground_normal.j * along_normal;
		travel.k -= ground_normal.k * along_normal;
		/* (rolling without slipping: turned by the way it went over its
		radius, about n x travel - a drum's about its own axis only) */
		props_cross(&ground_normal, &travel, &turn);
		if (prop->round_axis >= 0)
		{
			real about = props_dot(&turn, &roll_axis);

			turn.i = roll_axis.i * about;
			turn.j = roll_axis.j * about;
			turn.k = roll_axis.k * about;
		}
		angle = props_normalize(&turn) / MAX(0.02f, prop->rolling_radius);
		if (props_log_level() >= 4)
		{
			platform_log("h2 physics: %08lx rolling: normal %.2f %.2f %.2f axis %.2f %.2f %.2f travel %.4f %.4f %.4f angle %.4f q %.3f %.3f %.3f %.3f",
				(unsigned long)prop->object_index, (double)ground_normal.i, (double)ground_normal.j, (double)ground_normal.k,
				(double)roll_axis.i, (double)roll_axis.j, (double)roll_axis.k, (double)travel.i, (double)travel.j,
				(double)travel.k, (double)angle, (double)prop->quaternion[0], (double)prop->quaternion[1],
				(double)prop->quaternion[2], (double)prop->quaternion[3]);
		}
		if (angle > 1e-6f)
		{
			for (index = 0; index < prop->particle_count; index++)
			{
				struct ragdoll_particle *particle = &prop->particles[index];
				real_vector3d offset;

				props_between(&middle_now, &particle->position, &offset);
				props_turn(&offset, &turn, angle, &offset);
				particle->position = middle_now;
				props_move(&particle->position, &offset, 1.f);
				props_between(&middle_now, &particle->previous, &offset);
				props_turn(&offset, &turn, angle, &offset);
				particle->previous = middle_now;
				props_move(&particle->previous, &offset, 1.f);
			}
		}
		/* (gravity along the ground goes to turning it too: its speed gains
		1/(1+k) of a slide's; and a little rolling resistance) */
		gravity_along.i = ground_normal.i * ground_normal.k * global_gravity / PROPS_SUBSTEPS;
		gravity_along.j = ground_normal.j * ground_normal.k * global_gravity / PROPS_SUBSTEPS;
		gravity_along.k = (ground_normal.k * ground_normal.k - 1.f) * global_gravity / PROPS_SUBSTEPS;
		share = prop->rolling_k / (1.f + prop->rolling_k);
		for (index = 0; index < prop->particle_count; index++)
		{
			struct ragdoll_particle *particle = &prop->particles[index];
			real_vector3d velocity;

			props_between(&particle->previous, &particle->position, &velocity);
			props_move(&particle->previous, &gravity_along, share);
			props_move(&particle->previous, &velocity, prop->round_axis == -1 ? 0.004f : 0.008f);
		}
	}
	props_solve_shape(prop);
	if (rolling && props_log_level() >= 4)
	{
		platform_log("h2 physics: %08lx after the fit q %.4f %.4f %.4f %.4f p0 %.3f %.3f %.3f rest0 %.3f %.3f %.3f",
			(unsigned long)prop->object_index, (double)prop->quaternion[0], (double)prop->quaternion[1],
			(double)prop->quaternion[2], (double)prop->quaternion[3], (double)prop->particles[0].position.x,
			(double)prop->particles[0].position.y, (double)prop->particles[0].position.z, (double)prop->rest[0].i,
			(double)prop->rest[0].j, (double)prop->rest[0].k);
	}
	for (index = 0; index < prop->particle_count; index++)
	{
		struct ragdoll_particle const *particle = &prop->particles[index];

		if (!props_finite(&particle->position) || !props_finite(&particle->previous))
		{
			most = -1.f;
			break;
		}
		most = MAX(most, props_distance(&particle->start, &particle->position));
	}
	/* (lost: not a number, fallen through the world or far away - put
	back where the level placed it, at rest) */
	{
		real_point3d middle;

		if (most >= 0.f)
			props_middle(prop, &middle, NULL);
		/* (one a script made falls as far as it falls - Colossus's cans
		into the pit, where its kill volume deletes them -; out of the world
		altogether, deleted) */
		if (most >= 0.f && prop->made_by_name)
		{
			if (middle.z < prop->placed.z - 200.f)
			{
				platform_log("h2 physics: %s %08lx fell out of the world: deleted", kind->name, (unsigned long)prop->object_index);
				props_sleep(prop, "fallen out of the world");
				object_delete(prop->object_index);
				return;
			}
		}
		else if (most < 0.f || props_distance(&middle, &prop->placed) > PROPS_LOST_DISTANCE || middle.z < prop->placed.z - 30.f)
		{
			props_stats.lost++;
			platform_log("h2 physics: %s %08lx lost: put back where it was placed", kind->name,
				(unsigned long)prop->object_index);
			object_set_position(prop->object_index, &prop->placed, &prop->placed_forward, &prop->placed_up);
			prop->moved = TRUE;
			props_sleep(prop, "lost");
			return;
		}
	}
	props_place_object(prop, object);
	prop->moved = TRUE;
	prop->ever_moved = TRUE;
	prop->awake_ticks++;
	prop->still_ticks = most < PROPS_STILL ? prop->still_ticks + 1 : 0;
	/* (creeping for a second: asleep) */
	{
		real_point3d middle;
		boolean creeping = FALSE;

		props_middle(prop, &middle, NULL);
		if (prop->creep_ticks <= 0 || prop->awake_ticks - prop->creep_ticks >= PROPS_CREEP_TICKS)
		{
			creeping = prop->creep_ticks > 0 && props_distance(&middle, &prop->creep_middle) < PROPS_CREEP &&
				props_distance(&prop->particles[0].position, &prop->creep_corner) < 2.f * PROPS_CREEP;
			prop->creep_middle = middle;
			prop->creep_corner = prop->particles[0].position;
			prop->creep_ticks = prop->awake_ticks;
		}
		if (creeping)
		{
			props_sleep(prop, "creeping");
			return;
		}
	}
	if (props_log_level() >= 3 && prop->awake_ticks % 10 == 0)
	{
		platform_log("h2 physics: %s %08lx tick %ld: most moved %.5f, at %.3f %.3f %.3f", kind->name,
			(unsigned long)prop->object_index, prop->awake_ticks, (double)most, (double)object->object.position.x,
			(double)object->object.position.y, (double)object->object.position.z);
	}
	if (prop->still_ticks >= (props_tier() == _props_tier_full ? PROPS_SLEEP_TICKS_FULL : PROPS_SLEEP_TICKS_REDUCED))
		props_sleep(prop, "at rest");
	else if (prop->awake_ticks >= (props_tier() == _props_tier_full ? PROPS_AWAKE_TICKS_FULL : PROPS_AWAKE_TICKS_REDUCED))
		props_sleep(prop, "awake too long");
}

/* ---------- the second engine: Jolt Physics (HALO_PHYSICS_ENGINE=jolt)

Each loose prop a Jolt rigid body - a convex hull
of its collision model's vertices, or a cylinder for a round one -, of its
Halo 2 mass (phmo), Jolt's inertia for that shape, Halo 2's damping; the
level (the structure's collision surfaces and the fixed scenery's collision
models) one static Jolt mesh; each vehicle a kinematic hull of its collision
model, moved where the game puts it, so props meet its real body. Jolt works
in metres (a world unit is 3.048 m) at the game's tick, two collision steps.
The machine that runs the game steps it; positions go to the objects and on
to the network as before. Blows and the bipeds' pushes are impulses. */

static boolean props_jolt_on(
	void)
{
#ifdef HALO_JOLT
	static int on = -1;

	if (on < 0)
	{
		char const *setting = HALO_ENV_ONCE("HALO_PHYSICS_ENGINE");

		/* (Jolt, each prop Halo 2's own shapes, unless HALO_PHYSICS_ENGINE
		names the particle solver: "particles" or "ours") */
		on = !(setting && (!strcasecmp(setting, "particles") || !strcasecmp(setting, "ours")));
		platform_log("h2 physics: the props' engine is %s", on ? "Jolt, Halo 2's shapes" :
			"the particle solver (HALO_PHYSICS_ENGINE)");
	}
	return on > 0;
#else
	return FALSE;
#endif
}

#ifdef HALO_JOLT

#define PROPS_JOLT_METRES 3.048f
/* the gap the Xbox game's props rest at over the level's floors (world
units): 0.010 on every floor measured on Zanzibar */
#define PROPS_JOLT_LEVEL_GAP 0.010f
#define PROPS_JOLT_VEHICLES 32
#define PROPS_JOLT_HULL_POINTS 256
#define PROPS_JOLT_PANES 256

static struct
{
	boolean built;
	int level_body;
	long level_triangles, level_scenery;
	/* (the scenery objects in the level's mesh, by absolute index) */
	unsigned char in_mesh[MAXIMUM_OBJECTS_PER_MAP / 8 + 1];
	short level_structure;
	unsigned long map_generation;
	/* (the structure's breakable panes that stand: their bodies, NONE none) */
	int panes[PROPS_JOLT_PANES];
	short pane_count;
	struct
	{
		long object_index;
		int body;
		boolean seen;
	} vehicles[PROPS_JOLT_VEHICLES];
	unsigned long long build_us;
	unsigned long stepped_tick;
} props_jolt;

/* object frame (forward, left, up) <-> quaternion x y z w */
void ragdolls_props_jolt_quaternion(real_vector3d const *forward, real_vector3d const *up, float q[4])
{
	real_vector3d axes[3];
	real m00, m11, m22, trace;

	props_object_axes(forward, up, axes);
	m00 = axes[0].i; m11 = axes[1].j; m22 = axes[2].k;
	trace = m00 + m11 + m22;
	/* (m[r][c]: column c the image of axis c) */
#define M(r, c) (axes[c].n[r])
	if (trace > 0.f)
	{
		real s = sqrtf(trace + 1.f) * 2.f;

		q[3] = 0.25f * s;
		q[0] = (M(2, 1) - M(1, 2)) / s;
		q[1] = (M(0, 2) - M(2, 0)) / s;
		q[2] = (M(1, 0) - M(0, 1)) / s;
	}
	else if (m00 > m11 && m00 > m22)
	{
		real s = sqrtf(1.f + m00 - m11 - m22) * 2.f;

		q[3] = (M(2, 1) - M(1, 2)) / s;
		q[0] = 0.25f * s;
		q[1] = (M(0, 1) + M(1, 0)) / s;
		q[2] = (M(0, 2) + M(2, 0)) / s;
	}
	else if (m11 > m22)
	{
		real s = sqrtf(1.f + m11 - m00 - m22) * 2.f;

		q[3] = (M(0, 2) - M(2, 0)) / s;
		q[0] = (M(0, 1) + M(1, 0)) / s;
		q[1] = 0.25f * s;
		q[2] = (M(1, 2) + M(2, 1)) / s;
	}
	else
	{
		real s = sqrtf(1.f + m22 - m00 - m11) * 2.f;

		q[3] = (M(1, 0) - M(0, 1)) / s;
		q[0] = (M(0, 2) + M(2, 0)) / s;
		q[1] = (M(1, 2) + M(2, 1)) / s;
		q[2] = 0.25f * s;
	}
#undef M
}

void ragdolls_props_jolt_axes(float const q[4], real_vector3d *forward, real_vector3d *up)
{
	real x = q[0], y = q[1], z = q[2], w = q[3];

	forward->i = 1.f - 2.f * (y * y + z * z);
	forward->j = 2.f * (x * y + w * z);
	forward->k = 2.f * (x * z - w * y);
	up->i = 2.f * (x * z + w * y);
	up->j = 2.f * (y * z - w * x);
	up->k = 1.f - 2.f * (x * x + y * y);
}

static void props_jolt_metres(real_point3d const *p, float out[3])
{
	out[0] = p->x * PROPS_JOLT_METRES;
	out[1] = p->y * PROPS_JOLT_METRES;
	out[2] = p->z * PROPS_JOLT_METRES;
}

/* an object's collision model's vertices in its own space (the nodes'
matrices taken back into the object's frame), scaled to metres; how many */
static int props_jolt_model_points(long object_index, float *points, int most)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct object_definition const *definition;
	struct collision_model const *model;
	real_vector3d axes[3];
	short node_index, bsp_index;
	int count = 0;

	if (!object)
		return 0;
	definition = object_definition_get(object->definition_index);
	if (definition->object.collision_model.index == NONE)
		return 0;
	model = collision_model_definition_get(definition->object.collision_model.index);
	props_object_axes(&object->object.forward, &object->object.up, axes);
	for (node_index = 0; node_index < model->nodes.count; node_index++)
	{
		struct collision_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct collision_node);
		real_matrix4x3 const *matrix;

		/* (the collision model can have more nodes than the object:
		Outskirts' insertion pod halted here) */
		if (!object_has_node(object_index, node_index))
			continue;
		matrix = object_get_node_matrix(object_index, node_index);
		for (bsp_index = 0; bsp_index < node->bsps.count; bsp_index++)
		{
			struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&node->bsps, bsp_index, struct collision_bsp);
			long vertex_index, step = MAX(1, bsp->vertices.count / MAX(1, most / 2));

			for (vertex_index = 0; vertex_index < bsp->vertices.count && count < most; vertex_index += step)
			{
				real_point3d const *p = (real_point3d const *)TAG_BLOCK_GET_ELEMENT(&bsp->vertices, vertex_index,
					struct collision_vertex);
				real_point3d world;
				real_vector3d d;

				matrix4x3_transform_point(matrix, p, &world);
				props_between(&object->object.position, &world, &d);
				points[3 * count + 0] = props_dot(&d, &axes[0]) * PROPS_JOLT_METRES;
				points[3 * count + 1] = props_dot(&d, &axes[1]) * PROPS_JOLT_METRES;
				points[3 * count + 2] = props_dot(&d, &axes[2]) * PROPS_JOLT_METRES;
				count++;
			}
		}
	}
	return count;
}

/* the level's triangles: a growing list */
struct props_jolt_mesh
{
	float *vertices;
	int *triangles;
	long vertex_count, vertex_most, triangle_count, triangle_most;
	/* (only counted: props_jolt_level_mesh sizes its arrays first) */
	boolean counting;
};

static boolean props_jolt_mesh_room(struct props_jolt_mesh *mesh, long vertices, long triangles)
{
	if (mesh->vertex_count + vertices > mesh->vertex_most)
	{
		long most = MAX(mesh->vertex_most * 2, mesh->vertex_count + vertices + 1024);
		float *grown = realloc(mesh->vertices, sizeof(float) * 3 * most);

		if (!grown)
			return FALSE;
		mesh->vertices = grown;
		mesh->vertex_most = most;
	}
	if (mesh->triangle_count + triangles > mesh->triangle_most)
	{
		long most = MAX(mesh->triangle_most * 2, mesh->triangle_count + triangles + 1024);
		int *grown = realloc(mesh->triangles, sizeof(int) * 3 * most);

		if (!grown)
			return FALSE;
		mesh->triangles = grown;
		mesh->triangle_most = most;
	}
	return TRUE;
}

/* a collision bsp's visible surfaces (each fanned into triangles, wound to
face along its plane; two-sided ones both ways), through matrix (NULL:
none) */
static void props_jolt_mesh_add_bsp(struct props_jolt_mesh *mesh, struct collision_bsp const *bsp,
	real_matrix4x3 const *matrix, short pane)
{
	long surface_index;

	for (surface_index = 0; surface_index < bsp->surfaces.count; surface_index++)
	{
		struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index,
			struct collision_surface);
		real_point3d corners[MAXIMUM_VERTICES_PER_COLLISION_SURFACE + 8];
		long edge_index = surface->first_edge_index, count = 0, k, first;
		/* (the plane's index is the designator less its top bit, which says the
		surface faces against the plane: read as its complement, every such
		surface was past the planes and left out - Lockout's ledges under five
		of its power modules) */
		long plane_index = (long)(surface->plane_designator & 0x7FFFFFFF);
		real_vector3d normal, a, b, c;
		boolean flip, two_sided = TEST_FLAG(surface->flags, 0);

		if (TEST_FLAG(surface->flags, 1) || plane_index < 0 || plane_index >= bsp->bsp3d.planes.count)
			continue;
		/* (the structure's breakable panes (flag 3) each a body of its own, gone when
		it breaks: pane NONE the rest, else only that pane's; -2 all, a machine's) */
		if (!matrix && pane != -2 && (TEST_FLAG(surface->flags, 3) ?
			surface->breakable_surface_index != pane : pane != NONE))
		{
			continue;
		}
		do
		{
			struct collision_edge const *edge;
			boolean right;

			if (edge_index < 0 || edge_index >= bsp->edges.count)
			{
				count = 0;
				break;
			}
			edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, edge_index, struct collision_edge);
			right = edge->surface_indices[1] == surface_index;
			if (!VALID_INDEX(edge->vertex_indices[right], bsp->vertices.count))
			{
				count = 0;
				break;
			}
			corners[count++] = TAG_BLOCK_GET_ELEMENT(&bsp->vertices, edge->vertex_indices[right],
				struct collision_vertex)->point;
			edge_index = edge->edge_indices[right];
		} while (edge_index != surface->first_edge_index && count < NUMBEROF(corners));
		if (count < 3)
			continue;
		normal = TAG_BLOCK_GET_ELEMENT(&bsp->bsp3d.planes, plane_index, real_plane3d)->n;
		if (surface->plane_designator < 0)
		{
			normal.i = -normal.i;
			normal.j = -normal.j;
			normal.k = -normal.k;
		}
		/* (which way its corners go round, by all of them - the sum of each
		edge's cross with the next from the first corner: a surface whose first
		three corners lie in a line (a corner in the middle of a long edge) has
		none by those alone, and wound the wrong way it faced down and nothing
		stood on it - Lockout's ledges under five of its power modules) */
		c.i = c.j = c.k = 0.f;
		for (k = 1; k + 1 < count; k++)
		{
			real_vector3d part;

			props_between(&corners[0], &corners[k], &a);
			props_between(&corners[0], &corners[k + 1], &b);
			props_cross(&a, &b, &part);
			c.i += part.i, c.j += part.j, c.k += part.k;
		}
		flip = props_dot(&c, &normal) < 0.f;
		if (mesh->counting)
		{
			mesh->vertex_count += count;
			mesh->triangle_count += (two_sided ? 2 : 1) * (count - 2);
			continue;
		}
		if (!props_jolt_mesh_room(mesh, count, 2 * (count - 2)))
		{
			static long said;

			if (said++ < 4)
				platform_log("h2 physics: jolt: no memory for the level's mesh past %ld triangles: the rest of it left out",
					mesh->triangle_count);
			return;
		}
		first = mesh->vertex_count;
		for (k = 0; k < count; k++)
		{
			real_point3d p = corners[k];

			/* (each surface out along its face by the gap the Xbox game's props
			keep over the level, a one-sided one only: they rest that far over
			its floors, where on each other they rest touching) */
			if (!two_sided)
			{
				p.x += PROPS_JOLT_LEVEL_GAP * normal.i;
				p.y += PROPS_JOLT_LEVEL_GAP * normal.j;
				p.z += PROPS_JOLT_LEVEL_GAP * normal.k;
			}
			if (matrix)
			{
				real_point3d local = p;

				matrix4x3_transform_point(matrix, &local, &p);
			}
			props_jolt_metres(&p, &mesh->vertices[3 * mesh->vertex_count++]);
		}
		for (k = 1; k + 1 < count; k++)
		{
			int *t = &mesh->triangles[3 * mesh->triangle_count++];

			t[0] = (int)first;
			t[1] = (int)(first + (flip ? k + 1 : k));
			t[2] = (int)(first + (flip ? k : k + 1));
			if (two_sided)
			{
				int *back = &mesh->triangles[3 * mesh->triangle_count++];

				back[0] = t[0];
				back[1] = t[2];
				back[2] = t[1];
			}
		}
	}
}

static void props_jolt_release(
	void)
{
	short index;

	if (props_jolt.built)
		h2_physics_jolt_destroy();
	memset(&props_jolt, 0, sizeof(props_jolt));
	props_jolt.level_body = NONE;
	for (index = 0; index < PROPS_JOLT_VEHICLES; index++)
		props_jolt.vehicles[index].object_index = NONE;
}

/* the material: Halo 2's crate kinds by name (friction from the solver's,
a bounce by what it is) */
static void props_jolt_material(struct props_kind const *kind, float *friction, float *restitution)
{
	*friction = kind->friction.static_share;
	*restitution = 0.15f;
	if (strstr(kind->name, "tire"))
		*restitution = 0.45f;
	else if (strstr(kind->name, "drum") || strstr(kind->name, "fusion_coil") || strstr(kind->name, "coconut"))
		*restitution = 0.25f;
	else if (strstr(kind->name, "concrete"))
		*restitution = 0.05f;
}

/* (the level's mesh's arrays: the C heap's, else a block of their own) */
static void *props_jolt_mesh_alloc(unsigned long bytes)
{
	void *p = malloc(bytes);

	return p ? p : h2_any_block_alloc_named("halo_jolt_level_mesh", bytes, NULL);
}

static void props_jolt_mesh_free(void *p)
{
	if (p && (((uintptr_t)p & 4095) || !h2_user_block_free(p)))
		free(p);
}

/* the structure's collision and the fixed scenery's into mesh (counting:
only counted); the scenery objects in it */
static long props_jolt_level_gather(struct props_jolt_mesh *mesh)
{
	struct structure_bsp *structure = global_structure_bsp_get();
	struct object_iterator iterator;
	struct object_datum *object;
	long scenery = 0;

	if (structure && structure->collision_bsp.count > 0)
		props_jolt_mesh_add_bsp(mesh, TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp), NULL, NONE);
	object_iterator_new(&iterator, _object_mask_scenery, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		struct object_definition const *definition = object_definition_get(object->definition_index);
		struct collision_model const *model;
		short node_index, bsp_index;

		if (props_of_object(iterator.index) || props_kind_of_definition(object->definition_index) != NONE ||
			object->object.parent_object_index != NONE || definition->object.collision_model.index == NONE)
		{
			continue;
		}
		model = collision_model_definition_get(definition->object.collision_model.index);
		if (!mesh->counting && HALO_ENV_ONCE("HALO_H2_HULL_MESH_LOG"))
		{
			real_matrix4x3 const *m = object_get_node_matrix(iterator.index, 0);

			platform_log("h2 mesh: %08lx %s at %.2f %.2f %.2f flags %lx scale %.3f, node 0 %.2f %.2f %.2f forward %.2f %.2f %.2f scale %.3f, %d nodes",
				(unsigned long)iterator.index, tag_get_name(object->definition_index), (double)object->object.position.x, (double)object->object.position.y,
				(double)object->object.position.z, (unsigned long)object->object.flags, (double)object->object.scale, (double)m->position.x, (double)m->position.y, (double)m->position.z,
				(double)m->forward.i, (double)m->forward.j, (double)m->forward.k, (double)m->scale, (int)model->nodes.count);
		}
		for (node_index = 0; node_index < model->nodes.count; node_index++)
		{
			struct collision_node const *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct collision_node);

			if (!object_has_node(iterator.index, node_index))
				continue;
			for (bsp_index = 0; bsp_index < node->bsps.count; bsp_index++)
			{
				props_jolt_mesh_add_bsp(mesh, TAG_BLOCK_GET_ELEMENT(&node->bsps, bsp_index, struct collision_bsp),
					object_get_node_matrix(iterator.index, node_index), NONE);
			}
		}
		scenery++;
		if (!mesh->counting)
		{
			long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index);

			if (absolute_index >= 0 && absolute_index < MAXIMUM_OBJECTS_PER_MAP)
				props_jolt.in_mesh[absolute_index / 8] |= (unsigned char)(1 << (absolute_index & 7));
		}
	}
	return scenery;
}

/* the level's mesh: the structure's collision, the fixed scenery's (its
arrays sized by a count first, never grown: 01b's 78000 triangles doubled
their way up through the C heap, and a growth it refused left the rest of
the level out of the mesh) */
static long props_jolt_level_mesh(
	void)
{
	struct structure_bsp *structure = global_structure_bsp_get();
	struct props_jolt_mesh mesh;
	long scenery;

	memset(&mesh, 0, sizeof(mesh));
	memset(props_jolt.in_mesh, 0, sizeof(props_jolt.in_mesh));
	/* (room() asks for a surface's whole fan both ways: a surface's worth more) */
	{
		long counted_vertices, counted_triangles;
		struct props_jolt_mesh count;

		memset(&count, 0, sizeof(count));
		count.counting = TRUE;
		props_jolt_level_gather(&count);
		counted_vertices = count.vertex_count + MAXIMUM_VERTICES_PER_COLLISION_SURFACE + 8;
		counted_triangles = count.triangle_count + 2 * (MAXIMUM_VERTICES_PER_COLLISION_SURFACE + 8);
		mesh.vertices = props_jolt_mesh_alloc(sizeof(float) * 3 * (unsigned long)counted_vertices);
		mesh.triangles = props_jolt_mesh_alloc(sizeof(int) * 3 * (unsigned long)counted_triangles);
		if (mesh.vertices && mesh.triangles)
		{
			mesh.vertex_most = counted_vertices;
			mesh.triangle_most = counted_triangles;
		}
		else
		{
			platform_log("h2 physics: jolt: no memory for the level's mesh (%ld vertices, %ld triangles)", count.vertex_count,
				count.triangle_count);
			props_jolt_mesh_free(mesh.vertices);
			props_jolt_mesh_free(mesh.triangles);
			mesh.vertices = NULL;
			mesh.triangles = NULL;
		}
	}
	scenery = props_jolt_level_gather(&mesh);
	props_jolt.level_triangles = mesh.triangle_count;
	props_jolt.level_scenery = scenery;
	props_jolt.level_body = h2_physics_jolt_add_mesh(mesh.vertices, (int)mesh.vertex_count, mesh.triangles,
		(int)mesh.triangle_count);
	props_jolt.level_structure = global_structure_bsp_index;
	props_jolt_mesh_free(mesh.vertices);
	props_jolt_mesh_free(mesh.triangles);
	/* (the panes that stand) */
	{
		short pane;

		props_jolt.pane_count = 0;
		for (pane = 0; structure && structure->collision_bsp.count > 0 && pane < PROPS_JOLT_PANES; pane++)
		{
			props_jolt.panes[pane] = NONE;
			if (pane >= structure->breakable_surfaces.count || !breakable_surface_extant(pane))
				continue;
			memset(&mesh, 0, sizeof(mesh));
			props_jolt_mesh_add_bsp(&mesh, TAG_BLOCK_GET_ELEMENT(&structure->collision_bsp, 0, struct collision_bsp), NULL, pane);
			if (mesh.triangle_count > 0)
			{
				props_jolt.panes[pane] = h2_physics_jolt_add_mesh(mesh.vertices, (int)mesh.vertex_count, mesh.triangles,
					(int)mesh.triangle_count);
				props_jolt.pane_count = pane + 1;
			}
			if (mesh.vertices)
				free(mesh.vertices);
			if (mesh.triangles)
				free(mesh.triangles);
		}
		if (props_jolt.pane_count && props_log_level())
			platform_log("h2 physics: jolt: %d breakable panes, each a body of its own", (int)structure->breakable_surfaces.count);
	}
	return scenery;
}

/* the world with the level in it, if this map's has not been made */
static void props_jolt_world_build(
	void)
{
	float gravity[3];

	if (props_jolt.built && props_jolt.map_generation == halo_map_generation)
		return;
	props_jolt_release();
	gravity[0] = gravity[1] = 0.f;
	gravity[2] = -global_gravity * PROPS_JOLT_METRES * TICKS_PER_SECOND * TICKS_PER_SECOND;
	/* (the props, the vehicles, the ragdolls' parts: twelve of some 25) */
	if (!h2_physics_jolt_create(PROPS_MAXIMUM + PROPS_JOLT_VEHICLES + 12 * 32 + 8 + PROPS_MAXIMUM_SWINGS * PROPS_MAXIMUM_JOINTS, gravity))
		return;
	props_jolt.built = TRUE;
	props_jolt.map_generation = halo_map_generation;
	/* (Halo 2's terrain's friction and restitution, as the props meet the level) */
	h2_physics_jolt_prop_material(0.9f, 0.2f);
	props_jolt_level_mesh();
}

/* a prop's body of Halo 2's shapes (its physics model's: props_shapes), its
mass, centre of mass, inertia and damping; NONE: none */
static int props_jolt_add_tag_body(struct props_prop const *prop, struct props_kind const *kind,
	struct object_datum const *object, real scale)
{
	static struct h2_physics_jolt_shape shapes[PROPS_SHAPES_MOST];
	static float points[3 * PROPS_SHAPE_POINTS_MOST];
	struct h2_physics_jolt_prop_desc desc;
	float metres = scale * PROPS_JOLT_METRES;
	long used = 0;
	short index;
	int c, body;

	memset(&desc, 0, sizeof(desc));
	for (index = 0; index < kind->shape_count; index++)
	{
		struct props_shape const *in = &props_shapes.shapes[kind->shape_first + index];
		struct h2_physics_jolt_shape *out = &shapes[index];

		memset(out, 0, sizeof(*out));
		out->type = in->type;
		out->radius = in->radius * metres;
		out->friction = in->friction;
		out->restitution = in->restitution;
		for (c = 0; c < 3; c++)
		{
			out->a[c] = in->a[c] * metres;
			out->b[c] = in->b[c] * metres;
			out->half[c] = in->half[c] * metres;
			out->centre[c] = in->centre[c] * metres;
		}
		if (in->type == H2_PHYSICS_JOLT_SHAPE_BOX)
		{
			real_vector3d forward, up;

			forward.i = in->axes[0], forward.j = in->axes[1], forward.k = in->axes[2];
			up.i = in->axes[6], up.j = in->axes[7], up.k = in->axes[8];
			ragdolls_props_jolt_quaternion(&forward, &up, out->rotation);
		}
		if (in->type == H2_PHYSICS_JOLT_SHAPE_HULL)
		{
			long k;

			out->points = &points[3 * used];
			out->point_count = in->point_count;
			for (k = 0; k < 3 * in->point_count; k++)
				points[3 * used + k] = props_shapes.points[3 * in->first_point + k] * metres;
			used += in->point_count;
		}
	}
	desc.shapes = shapes;
	desc.shape_count = kind->shape_count;
	desc.mass = kind->mass;
	props_jolt_metres(&kind->center_of_mass, desc.centre);
	for (c = 0; c < 3; c++)
		desc.centre[c] *= scale;
	for (c = 0; c < 9; c++)
		desc.inertia[c] = kind->inertia_tensor[c] * metres * metres;
	props_jolt_metres(&object->object.position, desc.position);
	ragdolls_props_jolt_quaternion(&object->object.forward, &object->object.up, desc.rotation);
	desc.linear_damping = kind->linear_damping;
	desc.angular_damping = kind->angular_damping;
	body = h2_physics_jolt_add_prop(&desc);
	/* (HALO_H2_PHYSICS_LOG=4: each shape's place in the object's frame, and
	the box around the object's collision model there - the two agree when
	the body is where the players' collision is) */
	if (props_log_level() >= 4)
	{
		static float model_points[3 * 256];
		int count = props_jolt_model_points(prop->object_index, model_points, 256), k;
		float low[3] = { 1.e9f, 1.e9f, 1.e9f }, high[3] = { -1.e9f, -1.e9f, -1.e9f };

		for (k = 0; k < 3 * count; k++)
		{
			low[k % 3] = MIN(low[k % 3], model_points[k] / PROPS_JOLT_METRES);
			high[k % 3] = MAX(high[k % 3], model_points[k] / PROPS_JOLT_METRES);
		}
		platform_log("h2 physics: jolt: %s collision model %d points: %.3f..%.3f %.3f..%.3f %.3f..%.3f", kind->name, count,
			(double)low[0], (double)high[0], (double)low[1], (double)high[1], (double)low[2], (double)high[2]);
		for (index = 0; index < kind->shape_count; index++)
		{
			struct props_shape const *in = &props_shapes.shapes[kind->shape_first + index];

			if (in->type == H2_PHYSICS_JOLT_SHAPE_HULL)
			{
				float l[3] = { 1.e9f, 1.e9f, 1.e9f }, h[3] = { -1.e9f, -1.e9f, -1.e9f };

				for (k = 0; k < 3 * in->point_count; k++)
				{
					l[k % 3] = MIN(l[k % 3], props_shapes.points[3 * in->first_point + k]);
					h[k % 3] = MAX(h[k % 3], props_shapes.points[3 * in->first_point + k]);
				}
				platform_log("h2 physics: jolt:   shape %d hull %d points radius %.3f: %.3f..%.3f %.3f..%.3f %.3f..%.3f", (int)index,
					(int)in->point_count, (double)in->radius, (double)l[0], (double)h[0], (double)l[1], (double)h[1], (double)l[2],
					(double)h[2]);
			}
			else
			{
				platform_log("h2 physics: jolt:   shape %d type %d radius %.3f a %.3f %.3f %.3f b %.3f %.3f %.3f centre %.3f %.3f %.3f half %.3f %.3f %.3f "
					"axes %.2f %.2f %.2f / %.2f %.2f %.2f / %.2f %.2f %.2f", (int)index, (int)in->type, (double)in->radius,
					(double)in->a[0], (double)in->a[1], (double)in->a[2], (double)in->b[0], (double)in->b[1], (double)in->b[2],
					(double)in->centre[0], (double)in->centre[1], (double)in->centre[2], (double)in->half[0], (double)in->half[1],
					(double)in->half[2], (double)in->axes[0], (double)in->axes[1], (double)in->axes[2], (double)in->axes[3],
					(double)in->axes[4], (double)in->axes[5], (double)in->axes[6], (double)in->axes[7], (double)in->axes[8]);
			}
		}
	}
	if (body == NONE || props_log_level() >= 2)
	{
		platform_log("h2 physics: jolt: %s %08lx: body %d of Halo 2's %d shapes (first %s), mass %.1f, centre %.3f %.3f %.3f, "
			"inertia %.2f %.2f %.2f, damping %.2f/%.2f, friction %.2f, restitution %.2f", kind->name,
			(unsigned long)prop->object_index, body, (int)kind->shape_count,
			shapes[0].type == H2_PHYSICS_JOLT_SHAPE_SPHERE ? "sphere" : shapes[0].type == H2_PHYSICS_JOLT_SHAPE_PILL ? "pill" :
			shapes[0].type == H2_PHYSICS_JOLT_SHAPE_BOX ? "box" : "hull", (double)desc.mass, (double)desc.centre[0],
			(double)desc.centre[1], (double)desc.centre[2], (double)desc.inertia[0], (double)desc.inertia[4],
			(double)desc.inertia[8], (double)desc.linear_damping, (double)desc.angular_damping, (double)shapes[0].friction,
			(double)shapes[0].restitution);
	}
	return body;
}

/* a prop's body, asleep where it stands, in the built world: Halo 2's
shapes (props_jolt_add_tag_body), else its round shape or its collision
model's hull (the level's props as the world is built; one a script makes
later - Elongation's crates, made on its belts all game - as it is added,
props_add: without one it never wakes) */
static void props_jolt_add_prop(
	struct props_prop *prop)
{
	static float points[3 * PROPS_JOLT_HULL_POINTS];
	struct props_kind const *kind = &props.kinds[prop->kind];
	struct h2_physics_jolt_body_desc desc;
	struct object_datum *prop_object = object_try_and_get(prop->object_index);

	real scale;

	prop->jolt_body = NONE;
	if (!prop_object)
		return;
	/* (a scenery object's scale reads 0 before its first update: 1) */
	scale = prop_object->object.scale > 0.f ? prop_object->object.scale : 1.f;
	memset(&desc, 0, sizeof(desc));
	desc.motion = H2_PHYSICS_JOLT_DYNAMIC;
	desc.cylinder_axis = -1;
	desc.convex_radius = 0.02f;
	/* (Halo 2's own shapes, mass, centre of mass and inertia) */
	if (kind->shape_count > 0 && kind->mass > 0.f)
	{
		prop->jolt_body = props_jolt_add_tag_body(prop, kind, prop_object, scale);
		prop->jolt_position = prop_object->object.position;
		prop->jolt_forward = prop_object->object.forward;
		prop->jolt_up = prop_object->object.up;
		if (prop->jolt_body != NONE)
			return;
	}
	if (prop->round_axis >= 0 && !HALO_ENV_ONCE("HALO_JOLT_HULLS_ONLY"))
	{
		desc.cylinder_axis = prop->round_axis;
		desc.radius = prop->round_radius * scale * PROPS_JOLT_METRES;
		desc.half_height = MAX(0.02f, prop->round_half * scale * PROPS_JOLT_METRES);
		props_jolt_metres(&prop->local_middle, desc.centre);
	}
	else
	{
		desc.points = points;
		desc.point_count = props_jolt_model_points(prop->object_index, points, PROPS_JOLT_HULL_POINTS);
		if (desc.point_count < 4)
		{
			/* (no collision model: its box) */
			short corner;

			for (corner = 0; corner < 8; corner++)
			{
				points[3 * corner + 0] = (corner & 1 ? prop->high[0] : prop->low[0]) * PROPS_JOLT_METRES;
				points[3 * corner + 1] = (corner & 2 ? prop->high[1] : prop->low[1]) * PROPS_JOLT_METRES;
				points[3 * corner + 2] = (corner & 4 ? prop->high[2] : prop->low[2]) * PROPS_JOLT_METRES;
			}
			desc.point_count = 8;
		}
		if (props_log_level() >= 2)
		{
			float extent = 0.f;
			int k;

			for (k = 0; k < 3 * desc.point_count; k++)
				extent = MAX(extent, fabsf(points[k]));
			platform_log("h2 physics: jolt: %s hull: %d points, reach %.2f m", kind->name, desc.point_count,
				(double)extent);
		}
	}
	props_jolt_metres(&prop_object->object.position, desc.position);
	ragdolls_props_jolt_quaternion(&prop_object->object.forward, &prop_object->object.up, desc.rotation);
	desc.mass = MAX(1.f, kind->mass);
	props_jolt_material(kind, &desc.friction, &desc.restitution);
	desc.linear_damping = MAX(0.02f, kind->linear_damping);
	desc.angular_damping = MAX(0.05f, kind->angular_damping);
	prop->jolt_body = h2_physics_jolt_add_body(&desc);
	prop->jolt_position = prop_object->object.position;
	prop->jolt_forward = prop_object->object.forward;
	prop->jolt_up = prop_object->object.up;
	if (prop->jolt_body == NONE || props_log_level() >= 2)
		platform_log("h2 physics: jolt: %s %08lx: body %d, %s (axis %d radius %.3f half %.3f scale %.2f; %d points), "
			"mass %.1f, friction %.2f, restitution %.2f", kind->name, (unsigned long)prop->object_index, prop->jolt_body,
			desc.point_count ? "hull" : "cylinder", (int)prop->round_axis, (double)prop->round_radius,
			(double)prop->round_half, (double)prop_object->object.scale, desc.point_count, (double)desc.mass,
			(double)desc.friction, (double)desc.restitution);
}

static void props_jolt_build(
	void)
{
	unsigned long long started = vita_host_time_us();
	struct h2_physics_jolt_stats stats;
	short index;

	props_jolt_world_build();
	if (!props_jolt.built)
		return;
	/* (the props, asleep where they stand) */
	for (index = 0; index < props.count; index++)
		props_jolt_add_prop(&props.props[index]);
	h2_physics_jolt_optimize();
	props_jolt.build_us = vita_host_time_us() - started;
	h2_physics_jolt_get_stats(&stats);
	platform_log("h2 physics: jolt: level %ld triangles (structure and %ld scenery), %d bodies, built in %.1f ms, "
		"heap %.2f MB now, %.2f MB peak", props_jolt.level_triangles, props_jolt.level_scenery, stats.bodies,
		(double)props_jolt.build_us / 1000.0, (double)stats.bytes_now / 1048576.0, (double)stats.bytes_peak / 1048576.0);
}

/* (props_add) a prop added once this map's world was built - one a script
made: its body now */
static void props_jolt_add_made(
	struct props_prop *prop)
{
	if (props_jolt_on() && props_jolt.built && props_jolt.map_generation == halo_map_generation)
		props_jolt_add_prop(prop);
}

/* (props_add) a freed slot's body out of the world, before the slot is
used again */
static void props_jolt_remove_freed(
	struct props_prop *prop)
{
	if (props_jolt.built && prop->state == _prop_free && prop->jolt_body != NONE)
		h2_physics_jolt_remove_body(prop->jolt_body);
	prop->jolt_body = NONE;
}

static boolean props_jolt_wake(
	struct props_prop *prop,
	char const *why)
{
	short index, awake = 0, oldest = NONE;

	if (prop->jolt_body == NONE)
		return FALSE;
	if (!prop->ever_moved)
	{
		struct object_datum *object = object_try_and_get(prop->object_index);

		if (!object || !props_lift_out(prop, object, why))
			return FALSE;
	}
	for (index = 0; index < props.count; index++)
	{
		if (props.props[index].state != _prop_awake)
			continue;
		awake++;
		if (oldest == NONE || props.props[index].woken < props.props[oldest].woken)
			oldest = index;
	}
	if (awake >= props_active_cap() && oldest != NONE)
		props_sleep(&props.props[oldest], "made room");
	h2_physics_jolt_activate(prop->jolt_body);
	prop->state = _prop_awake;
	prop->still_ticks = 0;
	prop->hold_still_ticks = 0;
	h2_object_sleep_wake(prop->object_index); /* (Halo 2's object sleep: a body moving wakes its object, 0x1c4a20) */
	prop->awake_ticks = 0;
	prop->rest_ticks = NONE;
	prop->woken = ++props.sequence;
	props_stats.woken++;
	if (props_log_level())
		platform_log("h2 physics: %s %08lx woken (%s, jolt)", props.kinds[prop->kind].name,
			(unsigned long)prop->object_index, why);
	return TRUE;
}

static void props_jolt_sleep(
	struct props_prop *prop)
{
	if (prop->jolt_body != NONE)
		h2_physics_jolt_deactivate(prop->jolt_body);
}

static void props_jolt_middle(
	struct props_prop const *prop,
	real_point3d *middle,
	real_vector3d *velocity)
{
	struct object_datum const *object = object_try_and_get(prop->object_index);
	real_vector3d axes[3];

	*middle = *global_origin3d;
	if (object)
	{
		props_object_axes(&object->object.forward, &object->object.up, axes);
		props_local_to_world(&object->object.position, axes, object->object.scale > 0.f ? object->object.scale : 1.f,
			&prop->local_middle, middle);
	}
	if (velocity)
	{
		float linear[3] = { 0.f, 0.f, 0.f };

		if (prop->jolt_body != NONE)
			h2_physics_jolt_get_velocity(prop->jolt_body, linear, NULL);
		velocity->i = linear[0] / (PROPS_JOLT_METRES * TICKS_PER_SECOND);
		velocity->j = linear[1] / (PROPS_JOLT_METRES * TICKS_PER_SECOND);
		velocity->k = linear[2] / (PROPS_JOLT_METRES * TICKS_PER_SECOND);
	}
}

/* dv (world units a tick) at point (NULL: the middle): an impulse of the
body's mass, the speed no more than the most a blow gives */
static void props_jolt_push(
	struct props_prop *prop,
	real_point3d const *point,
	real_vector3d const *dv)
{
	real_point3d middle;
	real_vector3d velocity, wanted, limited = *dv;
	real speed, mass;
	float impulse[3], at[3];

	if (prop->jolt_body == NONE)
		return;
	props_stats.pushes++;
	props_jolt_middle(prop, &middle, &velocity);
	wanted.i = velocity.i + dv->i;
	wanted.j = velocity.j + dv->j;
	wanted.k = velocity.k + dv->k;
	speed = props_length(&wanted);
	if (speed > PROPS_MAXIMUM_SPEED)
	{
		limited.i = wanted.i * PROPS_MAXIMUM_SPEED / speed - velocity.i;
		limited.j = wanted.j * PROPS_MAXIMUM_SPEED / speed - velocity.j;
		limited.k = wanted.k * PROPS_MAXIMUM_SPEED / speed - velocity.k;
		if (props_dot(&limited, dv) <= 0.f)
			return;
	}
	mass = h2_physics_jolt_mass(prop->jolt_body);
	impulse[0] = limited.i * PROPS_JOLT_METRES * TICKS_PER_SECOND * mass;
	impulse[1] = limited.j * PROPS_JOLT_METRES * TICKS_PER_SECOND * mass;
	impulse[2] = limited.k * PROPS_JOLT_METRES * TICKS_PER_SECOND * mass;
	if (point)
		props_jolt_metres(point, at);
	h2_physics_jolt_activate(prop->jolt_body);
	h2_physics_jolt_add_impulse(prop->jolt_body, impulse, point ? at : NULL);
	prop->still_ticks = 0;
}

/* the vehicles: kinematic hulls where the game has them */
static void props_jolt_vehicles(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	static float points[3 * PROPS_JOLT_HULL_POINTS];
	short index;

	for (index = 0; index < PROPS_JOLT_VEHICLES; index++)
		props_jolt.vehicles[index].seen = FALSE;
	object_iterator_new(&iterator, _object_mask_vehicle, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		short slot = NONE, free_slot = NONE;
		float position[3], rotation[4];

		if (object->object.parent_object_index != NONE || h2_jolt_hull_of(iterator.index))
			continue;
		for (index = 0; index < PROPS_JOLT_VEHICLES; index++)
		{
			if (props_jolt.vehicles[index].object_index == iterator.index)
				slot = index;
			else if (free_slot == NONE && props_jolt.vehicles[index].object_index == NONE)
				free_slot = index;
		}
		props_jolt_metres(&object->object.position, position);
		ragdolls_props_jolt_quaternion(&object->object.forward, &object->object.up, rotation);
		if (slot == NONE)
		{
			struct h2_physics_jolt_body_desc desc;

			if (free_slot == NONE)
				continue;
			memset(&desc, 0, sizeof(desc));
			desc.motion = H2_PHYSICS_JOLT_KINEMATIC;
			desc.points = points;
			desc.point_count = props_jolt_model_points(iterator.index, points, PROPS_JOLT_HULL_POINTS);
			desc.convex_radius = 0.05f;
			desc.cylinder_axis = -1;
			memcpy(desc.position, position, sizeof(position));
			memcpy(desc.rotation, rotation, sizeof(rotation));
			desc.friction = 0.6f;
			desc.restitution = 0.1f;
			if (desc.point_count < 4)
				continue;
			slot = free_slot;
			props_jolt.vehicles[slot].object_index = iterator.index;
			props_jolt.vehicles[slot].body = h2_physics_jolt_add_body(&desc);
			if (props_log_level())
				platform_log("h2 physics: jolt: vehicle %08lx %s: a kinematic hull of %d points",
					(unsigned long)iterator.index, tag_get_name(object->definition_index), desc.point_count);
		}
		else
		{
			h2_physics_jolt_set_enabled(props_jolt.vehicles[slot].body, TRUE);
			h2_physics_jolt_move_kinematic(props_jolt.vehicles[slot].body, position, rotation, 1.f / TICKS_PER_SECOND);
		}
		props_jolt.vehicles[slot].seen = TRUE;
	}
	/* (gone, or ridden by another: out of play) */
	for (index = 0; index < PROPS_JOLT_VEHICLES; index++)
	{
		if (props_jolt.vehicles[index].object_index == NONE || props_jolt.vehicles[index].seen)
			continue;
		if (!object_try_and_get(props_jolt.vehicles[index].object_index))
		{
			h2_physics_jolt_remove_body(props_jolt.vehicles[index].body);
			props_jolt.vehicles[index].object_index = NONE;
		}
		else
			h2_physics_jolt_set_enabled(props_jolt.vehicles[index].body, FALSE);
	}
}

static void props_jolt_stats_log(
	char const *why)
{
	struct h2_physics_jolt_stats stats;

	h2_physics_jolt_get_stats(&stats);
	platform_log("h2 physics: jolt %s: %d bodies, %d active, heap %.2f MB now %.2f MB peak (%lu allocations), "
		"%lu steps %.3f ms a step", why, stats.bodies, stats.active_bodies, (double)stats.bytes_now / 1048576.0,
		(double)stats.bytes_peak / 1048576.0, stats.allocations, stats.steps,
		stats.steps ? (double)stats.step_ms_total / stats.steps : 0.0);
}

/* ---------- a prop a phantom holds, and the bipeds on it

Midship's platform: a body the level placed in the air, in a volume that
gives gravity back, pulls to its centre and aligns. How Halo 2 holds such a
body was measured on the Xbox (the platform alone, and with one and two
players standing, jumping and landing on it, its place and axes read each
tick); the numbers below that are not the tags' are those measurements.

- Its centre of mass is brought to the volume's marker - not to where the
  level placed it: the first touch moves Midship's platform a third of a
  world unit across - and it rests PROPS_HOLD_RISE over the marker. Each
  tick its velocity is made the one that closes PROPS_HOLD_RATE of the way
  a second, changed by no more than the centre's acceleration and kept
  under its most speed. No spring: it comes to its place without swinging,
  most of the way in a second.
- Gravity is given back.
- It is turned level by an angular acceleration, for each radian it is
  turned away, of the alignment's acceleration times its spring (Midship:
  34.9 rad/s^2 a radian, a swing of 1.06 s), never more than that
  acceleration nor faster than the alignment's most speed. Nothing slows
  the swing but the body's own angular damping (the tag's 0.3): it rocks
  for seconds.
- A biped standing on it presses where it stands with its weight each
  tick, after the pull, so the body rests lower under it (0.016 world units
  a player) and tipped toward it (0.85 degrees for one player a world unit
  out); one that comes down on it gives it the blow of a body of its mass
  meeting the platform's mass there and sticking. Any number of bipeds,
  each its own.
- It goes still as Halo 2's bodies do, once it has turned and moved slowly
  for a while, wherever its swing then is, and stays so under those who
  stand still on it; a biped stepping on or off, walking or landing wakes
  it. */

/* (the share of its way to its place it closes a second, and how far over
the marker it rests, world units) */
#define PROPS_HOLD_RATE 2.1f
#define PROPS_HOLD_RISE 0.0361f
/* (still: turning slower than this, radians a second, and moving slower
than this, world units a second, for this many ticks) */
#define PROPS_HOLD_STILL_SPIN 0.04f
#define PROPS_HOLD_STILL_SPEED 0.02f
#define PROPS_HOLD_STILL_TICKS 45
/* (the vector under a biped's feet that finds what it stands on: from this
far over them to this far under; a landing slower than this is none; the
mass a biped presses and lands with, kilograms - a standing player's weight
on the platform was measured as 650 kg world units a second squared, 156 kg
under Halo 2's gravity, and its landings fit the same mass -; how far those
on a sleeping one move before they wake it) */
#define PROPS_RIDER_LIFT 0.1f
#define PROPS_RIDER_REACH 0.08f
#define PROPS_RIDER_LANDING_SPEED PROPS_SPEED(0.5f)
#define PROPS_RIDER_MASS 156.f
#define PROPS_RIDER_MOVED 0.03f
#define PROPS_RIDERS 16

static struct props_rider
{
	long unit_index;
	short prop;                 /* the prop it stood on at the last tick, NONE none */
	real_vector3d velocity;     /* its velocity at the last tick, world units a tick */
	long tick;
} props_riders[PROPS_RIDERS];

/* the centre of mass of a prop's body in the world */
static void props_jolt_centre(
	struct props_prop const *prop,
	struct object_datum const *object,
	real_point3d *centre)
{
	real_vector3d axes[3];

	props_object_axes(&object->object.forward, &object->object.up, axes);
	props_local_to_world(&object->object.position, axes, props_object_scale(object), &props.kinds[prop->kind].center_of_mass,
		centre);
}

/* the mass a blow along n at a point of a prop's body meets: its mass, and
its inertia about its centre of mass (the kind's, its own axes) as the
point is off it */
static real props_jolt_point_mass(
	struct props_prop const *prop,
	struct object_datum const *object,
	real_point3d const *point,
	real_vector3d const *n)
{
	struct props_kind const *kind = &props.kinds[prop->kind];
	real scale = props_object_scale(object);
	real_vector3d axes[3], arm, r, d, c, w, turned;
	real_point3d centre;
	real const *t = kind->inertia_tensor;
	real determinant, inverse;

	if (kind->mass <= 0.f)
		return 0.f;
	props_jolt_centre(prop, object, &centre);
	props_object_axes(&object->object.forward, &object->object.up, axes);
	props_between(&centre, point, &arm);
	r.i = props_dot(&arm, &axes[0]), r.j = props_dot(&arm, &axes[1]), r.k = props_dot(&arm, &axes[2]);
	d.i = props_dot(n, &axes[0]), d.j = props_dot(n, &axes[1]), d.k = props_dot(n, &axes[2]);
	props_cross(&r, &d, &c);
	determinant = t[0] * (t[4] * t[8] - t[5] * t[7]) - t[1] * (t[3] * t[8] - t[5] * t[6]) + t[2] * (t[3] * t[7] - t[4] * t[6]);
	if (!(fabsf(determinant) > 1.e-6f))
		return kind->mass;
	/* (the turn the blow's moment gives: the inertia's inverse times it;
	the tensor is for the kind's own size) */
	w.i = (c.i * (t[4] * t[8] - t[5] * t[7]) - c.j * (t[1] * t[8] - t[2] * t[7]) + c.k * (t[1] * t[5] - t[2] * t[4])) / determinant;
	w.j = (-c.i * (t[3] * t[8] - t[5] * t[6]) + c.j * (t[0] * t[8] - t[2] * t[6]) - c.k * (t[0] * t[5] - t[2] * t[3])) / determinant;
	w.k = (c.i * (t[3] * t[7] - t[4] * t[6]) - c.j * (t[0] * t[7] - t[1] * t[6]) + c.k * (t[0] * t[4] - t[1] * t[3])) / determinant;
	props_cross(&w, &r, &turned);
	inverse = 1.f / kind->mass + props_dot(&turned, &d) / (scale * scale);
	return inverse > 1.e-9f ? 1.f / inverse : kind->mass;
}

/* the pull, the gravity given back and the turn back level of the phantom
that holds a prop, on its body's velocity */
static void props_jolt_phantom(
	struct props_prop *prop,
	struct object_datum const *object)
{
	float linear[3], angular[3];
	real_vector3d velocity, wanted, change, left;
	real_point3d centre, marker;
	boolean negates = FALSE;
	real hold[2] = { 0.f, 0.f }, alignment[3] = { 0.f, 0.f, 0.f };
	real length;

	props_jolt_centre(prop, object, &centre);
	if (!props_phantom_holds(prop, object, &centre, &marker, hold, &negates, alignment))
	{
		if (props_log_level() >= 3 && prop->awake_ticks % 5 == 0)
			platform_log("h2 physics: %08lx hung, in no phantom at %.3f %.3f %.3f (object at z %.3f)",
				(unsigned long)prop->object_index, (double)centre.x, (double)centre.y, (double)centre.z,
				(double)object->object.position.z);
		prop->held = FALSE;
		return;
	}
	prop->held = TRUE;
	h2_physics_jolt_get_velocity(prop->jolt_body, linear, angular);
	velocity.i = linear[0] / PROPS_JOLT_METRES;
	velocity.j = linear[1] / PROPS_JOLT_METRES;
	velocity.k = linear[2] / PROPS_JOLT_METRES;
	/* (to its place: the velocity that closes its share of the way) */
	marker.z += PROPS_HOLD_RISE;
	props_between(&centre, &marker, &wanted);
	wanted.i *= PROPS_HOLD_RATE, wanted.j *= PROPS_HOLD_RATE, wanted.k *= PROPS_HOLD_RATE;
	length = props_length(&wanted);
	if (length > hold[1])
		wanted.i *= hold[1] / length, wanted.j *= hold[1] / length, wanted.k *= hold[1] / length;
	change.i = wanted.i - velocity.i, change.j = wanted.j - velocity.j, change.k = wanted.k - velocity.k;
	length = props_length(&change);
	if (length > hold[0] / TICKS_PER_SECOND)
	{
		real most = hold[0] / TICKS_PER_SECOND / length;

		change.i *= most, change.j *= most, change.k *= most;
	}
	velocity.i += change.i, velocity.j += change.j, velocity.k += change.k;
	if (props_log_level() >= 3 && prop->awake_ticks % 5 == 0)
	{
		platform_log("h2 physics: %08lx held by a phantom%s: centre %.3f %.3f %.3f, %.3f %.3f %.3f from its place; velocity %.3f %.3f %.3f wu/s",
			(unsigned long)prop->object_index, negates ? " that gives gravity back" : "", (double)centre.x, (double)centre.y,
			(double)centre.z, (double)(marker.x - centre.x), (double)(marker.y - centre.y), (double)(marker.z - centre.z),
			(double)velocity.i, (double)velocity.j, (double)velocity.k);
	}
	/* (the step's gravity given back before it is taken) */
	if (negates)
		velocity.k += global_gravity * TICKS_PER_SECOND;
	if (alignment[0] > 0.f && alignment[1] > 0.f && alignment[2] > 0.f)
	{
		real_vector3d placed_left, turn, part;
		real pull, speed;

		/* (the turn that takes its axes to the placed ones: half the sum of
		each axis crossed with its placed one - the turn's axis, by the
		angle's sine) */
		props_cross(&object->object.up, &object->object.forward, &left);
		props_cross(&prop->placed_up, &prop->placed_forward, &placed_left);
		props_cross(&object->object.forward, &prop->placed_forward, &turn);
		props_cross(&left, &placed_left, &part);
		turn.i += part.i, turn.j += part.j, turn.k += part.k;
		props_cross(&object->object.up, &prop->placed_up, &part);
		turn.i += part.i, turn.j += part.j, turn.k += part.k;
		turn.i *= 0.5f, turn.j *= 0.5f, turn.k *= 0.5f;
		pull = alignment[0] * alignment[1];
		if (props_length(&turn) > 1.f / alignment[0])
			pull = alignment[1] / props_length(&turn);
		angular[0] += turn.i * pull / TICKS_PER_SECOND;
		angular[1] += turn.j * pull / TICKS_PER_SECOND;
		angular[2] += turn.k * pull / TICKS_PER_SECOND;
		/* (its roll - its up leaning along its placed forward - stops as it
		comes level: the Xbox game's platform rolls once after a blow and
		rests level that way, where it keeps rocking the other way) */
		{
			real roll = props_dot(&object->object.up, &prop->placed_forward);

			if (prop->hold_roll != 0.f && (roll == 0.f || (roll > 0.f) != (prop->hold_roll > 0.f)))
			{
				real about = angular[0] * placed_left.i + angular[1] * placed_left.j + angular[2] * placed_left.k;

				angular[0] -= about * placed_left.i;
				angular[1] -= about * placed_left.j;
				angular[2] -= about * placed_left.k;
			}
			prop->hold_roll = roll;
		}
		speed = sqrtf(angular[0] * angular[0] + angular[1] * angular[1] + angular[2] * angular[2]);
		if (speed > alignment[2])
		{
			angular[0] *= alignment[2] / speed;
			angular[1] *= alignment[2] / speed;
			angular[2] *= alignment[2] / speed;
		}
	}
	linear[0] = velocity.i * PROPS_JOLT_METRES;
	linear[1] = velocity.j * PROPS_JOLT_METRES;
	linear[2] = velocity.k * PROPS_JOLT_METRES;
	h2_physics_jolt_set_velocity(prop->jolt_body, linear, angular);
}

/* the bipeds on the props phantoms hold: found by a short vector down from
each living biped's feet; those on a prop asleep wake it when one has come or
gone or they have moved; on one awake each presses with its weight and, come
down on it since the last tick, with its landing */
static void props_jolt_riders(
	void)
{
	static struct
	{
		short prop;
		real_point3d point;
		real_vector3d normal;
		real into;              /* the speed it came down on the surface at (world units a tick); 0: it stood there already */
		long unit_index;
	} contacts[PROPS_RIDERS];
	struct object_iterator iterator;
	struct object_datum *object;
	short index, hung = 0, count = 0, k;

	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];

		if (prop->state == _prop_free || !prop->hung || prop->jolt_body == NONE)
			continue;
		hung++;
		prop->ride_count = 0;
		prop->ride_sum = *global_origin3d;
	}
	if (!hung)
		return;
	object_iterator_new(&iterator, _object_mask_biped, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		struct props_rider *rider = NULL, *spare = NULL;
		struct collision_result collision;
		real_point3d feet = object->object.position;
		boolean near = FALSE;
		short on = NONE, r;

		if (object->object.parent_object_index != NONE || TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			continue;
		for (index = 0; index < props.count && on == NONE; index++)
		{
			struct props_prop *prop = &props.props[index];
			struct object_datum const *prop_object;
			real_point3d start = feet;
			real_vector3d down = { 0.f, 0.f, -(PROPS_RIDER_REACH + PROPS_RIDER_LIFT) }, to;

			if (prop->state == _prop_free || !prop->hung || prop->jolt_body == NONE ||
				!(prop_object = object_try_and_get(prop->object_index)))
			{
				continue;
			}
			props_between(&feet, &prop_object->object.bounding_sphere_center, &to);
			if (props_length(&to) > prop_object->object.bounding_sphere_radius + 2.f)
				continue;
			near = TRUE;
			start.z += PROPS_RIDER_LIFT;
			props_stats.rays++;
			if (collision_test_vector(PROPS_CONTACT_FLAGS, &start, &down, iterator.index, &collision) &&
				collision.object_index == prop->object_index)
			{
				on = index;
			}
		}
		/* (only those near one are kept track of) */
		if (!near)
			continue;
		for (r = 0; r < PROPS_RIDERS; r++)
		{
			if (props_riders[r].unit_index == iterator.index && props_riders[r].tick == props.ticks - 1)
				rider = &props_riders[r];
			else if (!spare && props_riders[r].tick != props.ticks - 1 && props_riders[r].tick != props.ticks)
				spare = &props_riders[r];
		}
		if (on != NONE && count < PROPS_RIDERS)
		{
			struct props_prop *prop = &props.props[on];
			struct object_datum const *prop_object = object_get(prop->object_index);

			contacts[count].prop = on;
			contacts[count].point = collision.point;
			contacts[count].normal = collision.plane.n;
			contacts[count].into = 0.f;
			contacts[count].unit_index = iterator.index;
			/* (come down on it since the last tick: the speed it closed on
			the surface at, the surface's own there taken off) */
			if (rider && rider->prop != on)
			{
				float linear[3], angular[3];
				real_point3d centre;
				real_vector3d arm, surface, closing;

				h2_physics_jolt_get_velocity(prop->jolt_body, linear, angular);
				props_jolt_centre(prop, prop_object, &centre);
				props_between(&centre, &collision.point, &arm);
				surface.i = (linear[0] / PROPS_JOLT_METRES + angular[1] * arm.k - angular[2] * arm.j) / TICKS_PER_SECOND;
				surface.j = (linear[1] / PROPS_JOLT_METRES + angular[2] * arm.i - angular[0] * arm.k) / TICKS_PER_SECOND;
				surface.k = (linear[2] / PROPS_JOLT_METRES + angular[0] * arm.j - angular[1] * arm.i) / TICKS_PER_SECOND;
				if (prop->state != _prop_awake)
					surface = *global_zero_vector3d;
				closing.i = rider->velocity.i - surface.i;
				closing.j = rider->velocity.j - surface.j;
				closing.k = rider->velocity.k - surface.k;
				contacts[count].into = MAX(0.f, -props_dot(&closing, &collision.plane.n));
			}
			prop->ride_count++;
			prop->ride_sum.x += feet.x - prop_object->object.position.x;
			prop->ride_sum.y += feet.y - prop_object->object.position.y;
			prop->ride_sum.z += feet.z - prop_object->object.position.z;
			count++;
		}
		if (!rider)
			rider = spare;
		if (rider)
		{
			rider->unit_index = iterator.index;
			rider->prop = on;
			rider->velocity = object->object.translational_velocity;
			rider->tick = props.ticks;
		}
	}
	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];
		struct object_datum const *prop_object;

		if (prop->state == _prop_free || !prop->hung || prop->jolt_body == NONE ||
			!(prop_object = object_try_and_get(prop->object_index)))
		{
			continue;
		}
		/* (asleep: woken when one has come or gone, or those on it moved) */
		if (prop->state != _prop_awake)
		{
			if (prop->ride_count == prop->rest_ride_count &&
				props_distance(&prop->ride_sum, &prop->rest_ride_sum) < PROPS_RIDER_MOVED)
			{
				continue;
			}
			if (!props_jolt_wake(prop, prop->ride_count > prop->rest_ride_count ? "a biped on it" :
				prop->ride_count < prop->rest_ride_count ? "a biped off it" : "the bipeds on it moved"))
			{
				continue;
			}
		}
		prop->rest_ride_count = prop->ride_count;
		prop->rest_ride_sum = prop->ride_sum;
		for (k = 0; k < count; k++)
		{
			real_vector3d impulse = { 0.f, 0.f, -PROPS_RIDER_MASS * global_gravity };
			float jolt_impulse[3], at[3];

			if (contacts[k].prop != index)
				continue;
			if (contacts[k].into > PROPS_RIDER_LANDING_SPEED)
			{
				real met = props_jolt_point_mass(prop, prop_object, &contacts[k].point, &contacts[k].normal);
				real blow = contacts[k].into * PROPS_RIDER_MASS * met / (PROPS_RIDER_MASS + met);

				impulse.i -= contacts[k].normal.i * blow;
				impulse.j -= contacts[k].normal.j * blow;
				impulse.k -= contacts[k].normal.k * blow;
				if (props_log_level() >= 2)
					platform_log("h2 physics: biped %08lx came down on %08lx at %.3f wu/s, %.3f %.3f %.3f: it meets %.0f kg there",
						(unsigned long)contacts[k].unit_index, (unsigned long)prop->object_index,
						(double)(contacts[k].into * TICKS_PER_SECOND), (double)contacts[k].point.x, (double)contacts[k].point.y,
						(double)contacts[k].point.z, (double)met);
			}
			jolt_impulse[0] = impulse.i * PROPS_JOLT_METRES * TICKS_PER_SECOND;
			jolt_impulse[1] = impulse.j * PROPS_JOLT_METRES * TICKS_PER_SECOND;
			jolt_impulse[2] = impulse.k * PROPS_JOLT_METRES * TICKS_PER_SECOND;
			props_jolt_metres(&contacts[k].point, at);
			h2_physics_jolt_activate(prop->jolt_body);
			h2_physics_jolt_add_impulse(prop->jolt_body, jolt_impulse, at);
			prop->still_ticks = 0;
		}
	}
}

/* a tick (the machine that runs the game): another's moves taken, the
vehicles placed, the phantoms' holds and what stands on them, a step, the
props put where Jolt has them */
static void props_jolt_tick(
	void)
{
	short index;

	if (!props_jolt.built)
		return;
	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];
		struct object_datum *object = object_try_and_get(prop->object_index);

		if (prop->jolt_body == NONE)
			continue;
		if (prop->state == _prop_free || !object)
		{
			h2_physics_jolt_remove_body(prop->jolt_body);
			prop->jolt_body = NONE;
			continue;
		}
		/* (moved by another - a test's put, a lift -: the body follows) */
		if (object->object.position.x != prop->jolt_position.x || object->object.position.y != prop->jolt_position.y ||
			object->object.position.z != prop->jolt_position.z || object->object.forward.i != prop->jolt_forward.i ||
			object->object.forward.j != prop->jolt_forward.j || object->object.up.k != prop->jolt_up.k)
		{
			float position[3], rotation[4], zero[3] = { 0.f, 0.f, 0.f };

			props_jolt_metres(&object->object.position, position);
			ragdolls_props_jolt_quaternion(&object->object.forward, &object->object.up, rotation);
			h2_physics_jolt_set_transform(prop->jolt_body, position, rotation, prop->state == _prop_awake);
			h2_physics_jolt_set_velocity(prop->jolt_body, zero, zero);
		}
	}
	/* (a pane broken: gone, what rested on it falls - Beaver Creek's skylight) */
	for (index = 0; index < props_jolt.pane_count; index++)
	{
		if (props_jolt.panes[index] != NONE && !breakable_surface_extant(index))
		{
			h2_physics_jolt_remove_body(props_jolt.panes[index]);
			props_jolt.panes[index] = NONE;
			if (props_log_level())
				platform_log("h2 physics: jolt: breakable pane %d broke: its body gone", (int)index);
		}
	}
	/* (the phantoms' push on the props awake in them) */
	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];
		struct object_datum const *object = object_try_and_get(prop->object_index);

		if (prop->jolt_body != NONE && object && prop->hung && prop->state == _prop_awake &&
			h2_physics_jolt_active(prop->jolt_body))
		{
			props_jolt_phantom(prop, object);
		}
	}
	/* (... and after it, the weight and the landings of the bipeds on them) */
	props_jolt_riders();
	props_jolt_vehicles();
	h2_jolt_hulls_before_step();
	h2_player_bodies_before_step();
	h2_physics_jolt_step(1.f / TICKS_PER_SECOND, 0);
	h2_jolt_hulls_after_step();
	h2_player_bodies_after_step();
	props_jolt.stepped_tick = props.ticks;
	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];
		struct props_kind const *kind = &props.kinds[prop->kind];
		struct object_datum *object = object_try_and_get(prop->object_index);
		boolean active;
		float position[3], rotation[4];
		real_point3d at;
		real_vector3d forward, up;
		real moved;

		if (prop->jolt_body == NONE || !object)
			continue;
		active = h2_physics_jolt_active(prop->jolt_body);
		/* (woken by Jolt - struck by another prop, a vehicle -: awake, room
		made as for any) */
		if (active && prop->state != _prop_awake)
		{
			props_jolt_wake(prop, "jolt contact");
			active = h2_physics_jolt_active(prop->jolt_body);
		}
		if (!active)
		{
			if (prop->state == _prop_awake)
				props_sleep(prop, "at rest");
			continue;
		}
		h2_physics_jolt_get_transform(prop->jolt_body, position, rotation);
		at.x = position[0] / PROPS_JOLT_METRES;
		at.y = position[1] / PROPS_JOLT_METRES;
		at.z = position[2] / PROPS_JOLT_METRES;
		ragdolls_props_jolt_axes(rotation, &forward, &up);
		if (!props_finite(&at) || props_distance(&at, &prop->placed) > PROPS_LOST_DISTANCE || at.z < prop->placed.z - 30.f)
		{
			props_stats.lost++;
			platform_log("h2 physics: %s %08lx lost (jolt): put back where it was placed", kind->name,
				(unsigned long)prop->object_index);
			object_set_position(prop->object_index, &prop->placed, &prop->placed_forward, &prop->placed_up);
			prop->moved = TRUE;
			props_sleep(prop, "lost");
			continue;
		}
		moved = props_distance(&at, &object->object.position);
		object_set_position(prop->object_index, &at, &forward, &up);
		prop->jolt_position = object->object.position;
		prop->jolt_forward = object->object.forward;
		prop->jolt_up = object->object.up;
		prop->moved = TRUE;
		prop->ever_moved = TRUE;
		prop->awake_ticks++;
		prop->still_ticks = moved < PROPS_STILL ? prop->still_ticks + 1 : 0;
		if (props_log_level() >= 3 && prop->awake_ticks % 10 == 0)
		{
			platform_log("h2 physics: %s %08lx tick %ld (jolt): moved %.5f, at %.3f %.3f %.3f", kind->name,
				(unsigned long)prop->object_index, prop->awake_ticks, (double)moved, (double)at.x, (double)at.y,
				(double)at.z);
		}
		/* (Jolt puts a body to sleep when it comes to rest: no
		limit of its own, which would leave one hanging; a body still moving
		after a minute - wedged, rocking - is put to sleep where it is) */
		if (prop->awake_ticks >= 60 * TICKS_PER_SECOND && !(prop->held && prop->ride_count))
			props_sleep(prop, "awake too long");
		/* (held by a phantom: still once it has turned and moved slowly a
		while, wherever its swing is then) */
		else if (prop->held)
		{
			float linear[3], spin[3];

			h2_physics_jolt_get_velocity(prop->jolt_body, linear, spin);
			if (sqrtf(spin[0] * spin[0] + spin[1] * spin[1] + spin[2] * spin[2]) < PROPS_HOLD_STILL_SPIN &&
				sqrtf(linear[0] * linear[0] + linear[1] * linear[1] + linear[2] * linear[2]) <
					PROPS_HOLD_STILL_SPEED * PROPS_JOLT_METRES)
			{
				if (++prop->hold_still_ticks >= PROPS_HOLD_STILL_TICKS)
					props_sleep(prop, "still in its phantom");
			}
			else
				prop->hold_still_ticks = 0;
		}
	}
	if (props_log_level() && props.ticks % (10 * TICKS_PER_SECOND) == 0)
		props_jolt_stats_log("10 s");
}

#endif // HALO_JOLT

boolean ragdolls_props_jolt_world(
	void)
{
#ifdef HALO_JOLT
	return props_jolt_on() && props_jolt.built && h2_physics_jolt_exists();
#else
	return FALSE;
#endif
}

void ragdolls_props_jolt_step(
	void)
{
#ifdef HALO_JOLT
	if (!ragdolls_props_jolt_world() || props_jolt.stepped_tick == props.ticks)
		return;
	props_jolt.stepped_tick = props.ticks;
	h2_jolt_hulls_before_step();
	h2_player_bodies_before_step();
	h2_physics_jolt_step(1.f / TICKS_PER_SECOND, 0);
	h2_jolt_hulls_after_step();
	h2_player_bodies_after_step();
#endif
}

/* (physics.c, a rigid hull's sweep) whether an object it met is in Jolt's
world already: a fixed scenery object in the level's mesh */
boolean ragdolls_props_hull_ignores(
	long object_index)
{
#ifdef HALO_JOLT
	long absolute_index = object_index != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index) : NONE;

	return absolute_index >= 0 && absolute_index < MAXIMUM_OBJECTS_PER_MAP && (props_jolt.in_mesh[absolute_index / 8] & (1 << (absolute_index & 7))) != 0;
#else
	return FALSE;
#endif
}

#ifdef HALO_JOLT
boolean ragdolls_props_hull_world(
	void)
{
	unsigned long long started;
	boolean made = !props_jolt.built || props_jolt.map_generation != halo_map_generation;

	if (!made && props_jolt.level_structure == global_structure_bsp_index)
		return h2_physics_jolt_exists();
	started = vita_host_time_us();
	props_jolt_world_build();
	if (!props_jolt.built || !h2_physics_jolt_exists())
		return FALSE;
	/* (a campaign level's other structure BSP: its collision in the mesh's
	place) */
	if (props_jolt.level_structure != global_structure_bsp_index)
	{
		if (props_jolt.level_body != NONE)
			h2_physics_jolt_remove_body(props_jolt.level_body);
		props_jolt_level_mesh();
		made = TRUE;
	}
	if (made)
	{
		h2_physics_jolt_optimize();
		platform_log("h2 vehicles: the hulls' world: level %ld triangles (structure %d and %ld scenery), built in %.1f ms",
			props_jolt.level_triangles, (int)props_jolt.level_structure, props_jolt.level_scenery,
			(double)(vita_host_time_us() - started) / 1000.0);
	}
	return TRUE;
}

void ragdolls_props_hull_step(
	void)
{
	if (!props_jolt.built || !h2_physics_jolt_exists() || props_jolt.stepped_tick == props.ticks)
		return;
	props_jolt.stepped_tick = props.ticks;
	h2_jolt_hulls_before_step();
	h2_player_bodies_before_step();
	h2_physics_jolt_step(1.f / TICKS_PER_SECOND, 0);
	h2_jolt_hulls_after_step();
	h2_player_bodies_after_step();
}
#endif

static void props_swings_tick(void);
static void props_swings_reset(void);

/* (objects_dispose_from_old_map) a map left: its level mesh no longer kept
for a revert's world */
void ragdolls_props_map_left(
	void)
{
#ifdef HALO_JOLT
	h2_physics_jolt_forget_meshes();
#endif
}

/* ---------- what Halo 2 mode's units ask of a body or a prop
(h2_object_sleep.c, h2_render_nodes.c): its ragdoll's state is ragdolls.c's,
where the build has ragdolls */

#ifdef HALO_PORT_RAGDOLLS
int ragdolls_h2_object_state(long object_index);
#else
#define ragdolls_h2_object_state(object_index) 0
#endif

/* a body with a ragdoll of its own */
boolean ragdolls_object_ragdolled(
	long object_index)
{
	return ragdolls_h2_object_state(object_index) != 0;
}

/* ... or a physics prop that moves now */
boolean ragdolls_object_has_pose(
	long object_index)
{
	return ragdolls_h2_object_state(object_index) != 0 || ragdolls_props_object_moving(object_index);
}

/* a dead body whose ragdoll is awake, or a prop that moves now: kept awake
by Halo 2's object sleep */
boolean ragdolls_object_awake(
	long object_index)
{
	return ragdolls_h2_object_state(object_index) == 2 || ragdolls_props_object_moving(object_index);
}

/* (objects.c, object_new_by_name) the object a script made, noted; its index */
long ragdolls_props_made_by_name(
	long object_index)
{
	ragdolls_props_note_made_by_name(object_index);
	return object_index;
}

void ragdolls_props_reset(
	void)
{
	props_release_all();
	props_swings_reset();
}

static void props_test_trace_tick(void);

void ragdolls_props_tick(
	void)
{
	unsigned long long started;
	short index, awake = 0;

	props.ticks++;
	props_test_trace_tick();
	if (!props.kind_count)
		return;
	if (!props.found || props.map_generation != halo_map_generation)
		props_find();
	props_swings_tick();
	/* (the crates scripts made since: props too, on every machine) */
	if (props_made.count && props_tier() != _props_tier_off)
		props_made_update();
	if (!props.count || props_tier() == _props_tier_off)
		return;
	for (index = 0; index < props.count; index++)
		props.props[index].moved = FALSE;
	started = vita_host_time_us();
	/* (on every machine: its own vehicles - a client's own Warthog is its
	to drive - pass the light props alike) */
	props_vehicle_passage(props_authority());
	/* (a client follows its host; the props the host says ride a conveyor
	it carries on between the host's places) */
	if (!props_authority())
	{
		for (index = 0; props_conveyors.count && index < props.count; index++)
		{
			struct props_prop *prop = &props.props[index];
			struct object_datum *object;

			if (prop->state == _prop_free || !prop->riding || !(object = object_try_and_get(prop->object_index)) ||
				object->definition_index != prop->definition_index)
			{
				continue;
			}
			props_object_carry(prop, object);
		}
		return;
	}
	/* (as the map began: the props not settled yet woken, as many as there
	is room for among the awake, each to come to rest) */
	if (props.unsettled > 0)
	{
		short awake_now = 0;

		for (index = 0; index < props.count; index++)
			awake_now += props.props[index].state == _prop_awake;
		for (index = 0; index < props.count && awake_now < props_active_cap() && props.unsettled > 0; index++)
		{
			struct props_prop *prop = &props.props[index];

			if (prop->settled || prop->state != _prop_asleep)
				continue;
			prop->settled = TRUE;
			props.unsettled--;
			prop->settling = TRUE;
			if (props_wake(prop, "settling as the map begins"))
				awake_now++;
		}
	}
	props_unit_contacts();
	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];
		struct object_datum *object;

		if (prop->state == _prop_free)
			continue;
		object = object_try_and_get(prop->object_index);
		/* (gone: a fusion coil blown up) */
		if (!object || object->definition_index != prop->definition_index)
		{
			long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(prop->object_index);

			if (absolute_index >= 0 && absolute_index < MAXIMUM_OBJECTS_PER_MAP)
				props.slot_by_object[absolute_index] = 0;
			/* (its body back to the pool: one deleted awake - Elongation's
			crates, falling into the eraser's volume - kept it, and once the
			pool's 24 were gone none woke: crates piled up asleep at the
			belts' ends, the script making each again while it was there) */
			if (prop->body >= 0 && prop->body < PROPS_BODIES && props_bodies[prop->body].owner == index)
				props_bodies[prop->body].owner = NONE;
			prop->body = NONE;
			prop->particles = NULL;
			prop->rest = NULL;
			prop->state = _prop_free;
			continue;
		}
		if (prop->state == _prop_asleep)
		{
			if (prop->rest_ticks != NONE)
				prop->rest_ticks++;
			/* (asleep on a conveyor: carried along, the belt under it looked
			at again now and then - gone, woken to fall off its end) */
			if (props_conveyors.count && --prop->belt_check_ticks <= 0)
			{
				boolean was_riding = prop->riding;

				prop->belt_check_ticks = PROPS_BELT_CHECK_TICKS;
				prop->riding = prop->made_by_name &&
					props_conveyor_under_prop(prop, &object->object.bounding_sphere_center, object, &prop->belt);
				if (was_riding && !prop->riding)
				{
					real_vector3d belt = prop->belt;

					/* (prop->belt is the last belt's: the probe found none) */
					if (props_wake(prop, "off the end of a conveyor"))
						props_belt_momentum(prop, &belt);
					continue;
				}
			}
			if (prop->riding)
			{
				props_object_carry(prop, object);
				prop->ever_moved = TRUE;
				prop->moved = props.ticks % PROPS_RIDING_SEND_TICKS == 0;
			}
			continue;
		}
		awake++;
		props_stats.steps++;
#ifdef HALO_JOLT
		if (props_jolt_on())
			continue;
#endif
		props_stepping = prop;
		props_step(prop, object);
		props_stepping = NULL;
	}
#ifdef HALO_JOLT
	if (props_jolt_on())
	{
		props_jolt_tick();
		for (awake = 0, index = 0; index < props.count; index++)
			awake += props.props[index].state == _prop_awake;
	}
#endif
	props_stats.most_awake = MAX(props_stats.most_awake, awake);
	if (awake)
	{
		unsigned long long elapsed = vita_host_time_us() - started;

		props_stats.busy_ticks++;
		props_stats.busy_us += elapsed;
		props_stats.window_ticks++;
		props_stats.window_us += elapsed;
		props_stats.window_most_us = MAX(props_stats.window_most_us, elapsed);
	}
	if (props_log_level() && props.ticks % (10 * TICKS_PER_SECOND) == 0 && props_stats.window_ticks)
	{
		platform_log("h2 physics: %d awake; %lu ticks busy in 10 s, %.3f ms a tick on them, at most %.3f; %lu vectors "
			"in all", (int)awake, props_stats.window_ticks,
			(double)props_stats.window_us / props_stats.window_ticks / 1000.0, (double)props_stats.window_most_us / 1000.0,
			props_stats.rays);
		props_stats.window_ticks = 0;
		props_stats.window_us = props_stats.window_most_us = 0;
	}
}

/* ---------- the render */

boolean ragdolls_props_move_crates(
	void)
{
	return props.kind_count > 0 && props_tier() != _props_tier_off;
}

boolean ragdolls_props_object_moving(
	long object_index)
{
	struct props_prop const *prop = props_of_object(object_index);

	if (!prop)
		return props_swing_posed(object_index);
	if (prop->state == _prop_awake || prop->moved || prop->riding)
		return TRUE;
	/* (a client's copy the host moved lately; asleep a moment: its last
	poses copied, so its interpolation ends where it rests) */
	if (prop->client_moved_time != NONE && game_time_get() - prop->client_moved_time < PROPS_CLIENT_MOVING_TICKS)
		return TRUE;
	return prop->rest_ticks != NONE && prop->rest_ticks < 3;
}

/* ---------- the network */

word ragdolls_props_network_entry_size(
	void)
{
	return sizeof(struct props_network_state);
}

static void props_network_state_make(
	struct props_prop const *prop,
	struct object_datum const *object,
	struct props_network_state *state)
{
	memset(state, 0, sizeof(*state));
	state->object_index = prop->object_index;
	state->definition_index = prop->definition_index;
	state->position = object->object.position;
	distributed_vector_pack(&object->object.forward, DISTRIBUTED_UNIT_SCALE, &state->forward);
	distributed_vector_pack(&object->object.up, DISTRIBUTED_UNIT_SCALE, &state->up);
	SET_FLAG(state->flags, _props_network_state_at_rest_bit, prop->state != _prop_awake);
	SET_FLAG(state->flags, _props_network_state_riding_bit, prop->riding);
	if (object->object.name_index >= 0 && object->object.name_index < MAXIMUM_OBJECT_NAMES_PER_SCENARIO)
		state->name = (word)(object->object.name_index + 1);
}

/* (h2_net_kinds.c: a game of Halo 2 or Halo 3 mode) */
boolean h2_net_kinds_on(void);

void ragdolls_props_network_host_tick(
	void)
{
	struct props_network_message message;
	short count = 0, index;
	boolean refresh;

	if (game_connection() != _game_connection_network_server || (!props.count && !props_swings_network_states(NULL, 0, NULL, FALSE)) ||
		network_wire_crossplay() || !h2_net_kinds_on())
	{
		return;
	}
	refresh = game_time_get() % PROPS_REFRESH_TICKS == 0;
	for (index = 0; index < props.count; index++)
	{
		struct props_prop const *prop = &props.props[index];
		struct object_datum const *object;
		boolean due;

		if (prop->state == _prop_free || !prop->ever_moved)
			continue;
		/* (the refresh of every prop ever moved: each at its own tick of the
		two seconds, not all of them in one tick's datagrams) */
		due = prop->moved || (game_time_get() + index) % PROPS_REFRESH_TICKS == 0 ||
			(prop->rest_ticks != NONE && prop->rest_ticks <= PROPS_REST_REPEATS * PROPS_REST_REPEAT_TICKS &&
				prop->rest_ticks % PROPS_REST_REPEAT_TICKS == 0);
		if (!due || !(object = object_try_and_get(prop->object_index)))
			continue;
		props_network_state_make(prop, object, &message.states[count++]);
		if (count == PROPS_STATES_PER_MESSAGE)
		{
			distributed_send(&message, _distributed_message_props_states, count,
				(word)(sizeof(message.header) + count * sizeof(struct props_network_state)), _distributed_to_clients);
			props_stats.sent += count;
			count = 0;
		}
	}
	/* (the swinging props: their angles) */
	{
		short cursor = 0;

		for (;;)
		{
			count += props_swings_network_states(message.states + count, PROPS_STATES_PER_MESSAGE - count, &cursor, refresh);
			if (count < PROPS_STATES_PER_MESSAGE)
				break;
			distributed_send(&message, _distributed_message_props_states, count,
				(word)(sizeof(message.header) + count * sizeof(struct props_network_state)), _distributed_to_clients);
			props_stats.sent += count;
			count = 0;
		}
	}
	if (count)
	{
		distributed_send(&message, _distributed_message_props_states, count,
			(word)(sizeof(message.header) + count * sizeof(struct props_network_state)), _distributed_to_clients);
		props_stats.sent += count;
	}
}

/* (h3_objphys.c, the host's) a Halo 3 level's crates - this engine's scenery, as Halo 2's - told in the props'
message: each object's place and axes, and whether it has come to rest. The clients place them as they do a prop
(ragdolls_props_network_handle_states) */
void ragdolls_props_network_send_scenery(
	long const *object_indices,
	unsigned char const *at_rest,
	short count)
{
	struct props_network_message message;
	short filled = 0, index;

	if (game_connection() != _game_connection_network_server || network_wire_crossplay() || !h2_net_kinds_on())
		return;
	for (index = 0; index <= count; index++)
	{
		struct object_datum const *object = index < count ? object_try_and_get_and_verify_type(object_indices[index], _object_mask_scenery) : NULL;

		if (object)
		{
			struct props_network_state *state = &message.states[filled++];

			memset(state, 0, sizeof(*state));
			state->object_index = object_indices[index];
			state->definition_index = object->definition_index;
			state->position = object->object.position;
			distributed_vector_pack(&object->object.forward, DISTRIBUTED_UNIT_SCALE, &state->forward);
			distributed_vector_pack(&object->object.up, DISTRIBUTED_UNIT_SCALE, &state->up);
			SET_FLAG(state->flags, _props_network_state_at_rest_bit, at_rest[index] != 0);
			if (object->object.name_index >= 0 && object->object.name_index < MAXIMUM_OBJECT_NAMES_PER_SCENARIO)
				state->name = (word)(object->object.name_index + 1);
		}
		if (filled == PROPS_STATES_PER_MESSAGE || (index == count && filled))
		{
			distributed_send(&message, _distributed_message_props_states, filled,
				(word)(sizeof(message.header) + filled * sizeof(struct props_network_state)), _distributed_to_clients);
			props_stats.sent += filled;
			filled = 0;
		}
	}
}

void ragdolls_props_network_handle_states(
	void const *entries,
	short count)
{
	struct props_network_state const *states = entries;
	short index;

	if (game_connection() != _game_connection_network_client)
		return;
	for (index = 0; index < count; index++)
	{
		struct props_network_state const *state = &states[index];
		struct props_prop *prop;
		struct object_datum *object;
		real_vector3d forward, up;
		long object_index;

		if (TEST_FLAG(state->flags, _props_network_state_swing_bit))
		{
			props_swing_network_apply((struct props_network_swing_state const *)state);
			continue;
		}
		/* (a named one: this machine's of that name) */
		object_index = state->name ?
			(state->name <= global_scenario_get()->object_names.count ? object_index_from_name_index((short)(state->name - 1)) : NONE) :
			distributed_object_index_valid(state->object_index) ? state->object_index : NONE;
		if (object_index == NONE ||
			!(object = object_try_and_get_and_verify_type(object_index, _object_mask_scenery)) ||
			object->definition_index != state->definition_index || object->object.parent_object_index != NONE)
		{
			continue;
		}
		distributed_vector_unpack(&state->forward, DISTRIBUTED_UNIT_SCALE, &forward);
		distributed_vector_unpack(&state->up, DISTRIBUTED_UNIT_SCALE, &up);
		if (!distributed_point_valid(&state->position, UNIT_WORLD_BOUND) || !distributed_axes_make_valid(&forward, &up))
			continue;
		props_stats.received++;
		/* (unchanged: nothing to move) */
		if (object->object.position.x == state->position.x && object->object.position.y == state->position.y &&
			object->object.position.z == state->position.z && props_dot(&object->object.forward, &forward) > 0.99999f &&
			props_dot(&object->object.up, &up) > 0.99999f)
		{
			if (!TEST_FLAG(state->flags, _props_network_state_riding_bit) && (prop = props_of_object(object_index)) != NULL)
				prop->riding = FALSE;
			continue;
		}
		object_set_position(object_index, &state->position, &forward, &up);
		prop = props_of_object(object_index);
		if (prop)
		{
			prop->client_moved_time = game_time_get();
			prop->ever_moved = TRUE;
			/* (riding a conveyor: carried on from here, by the belt this
			machine finds under it) */
			prop->riding = TEST_FLAG(state->flags, _props_network_state_riding_bit) &&
				props_conveyor_under_prop(prop, &object->object.bounding_sphere_center, object, &prop->belt);
		}
		if (props_log_level() >= 3)
		{
			platform_log("h2 physics: the host moved %08lx to %.3f %.3f %.3f%s", (unsigned long)object_index,
				(double)state->position.x, (double)state->position.y, (double)state->position.z,
				TEST_FLAG(state->flags, _props_network_state_at_rest_bit) ? " (at rest)" : "");
		}
	}
}

/* ---------- the hinged props (the host's)

The main crane's arm (hinged to the world) and its link (hinged to the
arm), the hinge lights (hung on a ball and socket), the awnings (hinged
to the wall): h2_level.c makes them this engine's machines with Halo 2's
nodes (h2_objanim.c, not animated), so each body's node can turn. Each
joint here is one angle (a ball and socket, two) about its pivot, a
pendulum: the gravity on its body's centre of mass about the axis, its
damping, its limits (a stop that takes most of the motion), the blows
that strike it (a shot's, an explosion's turn about the pivot, by its
inertia); the link carried by the arm's turn. A swing sleeps once it
moves less than 0.02 degrees a tick for a second. Drawn by
ragdolls_props_pose_override, and its game nodes - its collision - put
where it is drawn (ragdolls_props_swing_nodes_apply). Only the machine
that runs the game steps them; it sends its clients their angles
(ragdolls_props_network_host_tick), as it sends the props' places. */

struct props_swing_joint
{
	short kind_joint;
	short node;                 /* this engine's model's node */
	short axes;                 /* 1 a hinge, 2 a ball (two horizontal axes) */
	real_point3d pivot;         /* in the world, at rest */
	real_vector3d axis[2];      /* in the world, at rest */
	real_vector3d arm;          /* pivot to centre of mass, in the world, at rest */
	real inertia;
	real minimum, maximum;
	real damping;
	real angle[2];
	real velocity[2];
	unsigned long subtree;      /* the nodes it carries (bits) */
	/* its two frames in the world, at rest: the body's forward and left
	(frame A), its parent's (frame B) - the joint the physics module holds
	it by is made of them */
	real_vector3d a_forward, a_left, b_forward, b_left;
	/* (the physics module's: its body and joint, NONE none; whether the
	joint made is the one that holds it fast) */
	int body, joint;
	boolean joint_holds;
	boolean held;               /* fast until its holding section is destroyed */
	/* (a door's spring: turned back to its angle at rest by this much a
	tick, each tick, to at most spring_speed a tick; 0: none) */
	real spring_acceleration, spring_speed;
};

struct props_swing
{
	long object_index;
	long definition_index;
	short kind;
	short node_count;
	short joint_count;
	boolean awake;
	boolean posed;
	short still_ticks;
	/* (the host's: it has moved since the map began - sent again every
	PROPS_REFRESH_TICKS -, and the ticks since it came to rest) */
	boolean ever_moved;
	short rest_ticks;
	/* (its kind's holding section: the damage it has taken, and where it is
	struck - its region's node's collision, a sphere in the world at rest) */
	real hold_damage;           /* (for the log) */
	long hold_level;            /* Halo 2's section's fill, 0..255 */
	boolean released;
	short hold_node;            /* (NONE: none of its region's name) */
	real_point3d hold_centre;
	real hold_radius;
	struct props_swing_joint joints[PROPS_MAXIMUM_JOINTS];
	/* (its bodies made in the physics module's world, and which world) */
	boolean bodies_made;
	unsigned long bodies_generation;
	/* a hanging light's spotlight (the PC's full tier): a lasting light on
	the lamp's node, pointing down from its bulb - it swings with it */
	real_matrix4x3 rest[PROPS_SWING_NODES];
	real_matrix4x3 pose[PROPS_SWING_NODES];
};

static struct
{
	unsigned long map_generation;
	boolean found;
	short count;
	struct props_swing swings[PROPS_MAXIMUM_SWINGS];
	unsigned long woken, steps;
} props_swings;

/* still: no joint turning faster than this (radians a tick: 0.02 degrees) */
#define PROPS_SWING_STILL 0.00035f
#define PROPS_SWING_SLEEP_TICKS 30
/* what a stop gives back of the motion into it */
#define PROPS_SWING_RESTITUTION 0.25f
/* (a swing part's half width, for a blast's distance to it) */
#define PROPS_SWING_HALF_WIDTH 0.6f
/* the fastest a blow turns a part (radians a tick) */
#define PROPS_SWING_MOST 0.25f

static void props_swings_reset(
	void)
{
	memset(&props_swings, 0, sizeof(props_swings));
}

static struct props_swing *props_swing_of_object(
	long object_index)
{
	short index;

	if (object_index == NONE)
		return NULL;
	for (index = 0; index < props_swings.count; index++)
	{
		if (props_swings.swings[index].object_index == object_index)
			return &props_swings.swings[index];
	}
	return NULL;
}

/* a vector turned by angle about a unit axis (Rodrigues) */
static void props_turn(real_vector3d const *v, real_vector3d const *axis, real angle, real_vector3d *result)
{
	real c = cosf(angle), s = sinf(angle);
	real_vector3d k_cross_v;
	real k_dot_v = props_dot(axis, v);

	props_cross(axis, v, &k_cross_v);
	result->i = v->i * c + k_cross_v.i * s + axis->i * k_dot_v * (1.f - c);
	result->j = v->j * c + k_cross_v.j * s + axis->j * k_dot_v * (1.f - c);
	result->k = v->k * c + k_cross_v.k * s + axis->k * k_dot_v * (1.f - c);
}

/* a joint's turn (its angles) applied to a vector */
static void props_joint_turn(struct props_swing_joint const *joint, real_vector3d const *v, real_vector3d *result)
{
	real_vector3d t = *v;
	short k;

	for (k = 0; k < joint->axes; k++)
		props_turn(&t, &joint->axis[k], joint->angle[k], &t);
	*result = t;
}

static void props_matrix_point(real_matrix4x3 const *m, real_point3d const *local, real_point3d *world)
{
	world->x = m->position.x + m->scale * (m->forward.i * local->x + m->left.i * local->y + m->up.i * local->z);
	world->y = m->position.y + m->scale * (m->forward.j * local->x + m->left.j * local->y + m->up.j * local->z);
	world->z = m->position.z + m->scale * (m->forward.k * local->x + m->left.k * local->y + m->up.k * local->z);
}

static void props_matrix_vector(real_matrix4x3 const *m, real_vector3d const *local, real_vector3d *world)
{
	world->i = m->forward.i * local->i + m->left.i * local->j + m->up.i * local->k;
	world->j = m->forward.j * local->i + m->left.j * local->j + m->up.j * local->k;
	world->k = m->forward.k * local->i + m->left.k * local->j + m->up.k * local->k;
}

/* the level's swinging crates (machines of their nodes, h2_objanim.c),
each at rest as the level placed it */
static void props_swings_find(
	void)
{
	struct object_iterator iterator;
	struct object_datum *object;

	props_swings_reset();
	props_swings.found = TRUE;
	props_swings.map_generation = halo_map_generation;
	if (!props.kind_count || props_tier() == _props_tier_off)
		return;
	object_iterator_new(&iterator, _object_mask_machine, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL &&
		props_swings.count < PROPS_MAXIMUM_SWINGS)
	{
		short kind_index = props_kind_of_definition(object->definition_index);
		struct props_kind const *kind = kind_index != NONE ? &props.kinds[kind_index] : NULL;
		struct props_swing *swing = &props_swings.swings[props_swings.count];
		real_matrix4x3 const *nodes;
		short node_count, j, n;

		if (!kind || !kind->joint_count)
			continue;
		node_count = (short)(object->object.node_matrices.size / (short)sizeof(real_matrix4x3));
		if (node_count < 2 || node_count > PROPS_SWING_NODES)
			continue;
		nodes = (real_matrix4x3 const *)object_header_block_get(iterator.index, &object->object.node_matrices);
		memset(swing, 0, sizeof(*swing));
		swing->object_index = iterator.index;
		swing->definition_index = object->definition_index;
		swing->kind = kind_index;
		swing->node_count = node_count;
		memcpy(swing->rest, nodes, node_count * sizeof(real_matrix4x3));
		memcpy(swing->pose, nodes, node_count * sizeof(real_matrix4x3));
		/* (the model's node tree: each node's parent) */
		{
			struct object_definition const *definition = object_definition_get(object->definition_index);
			struct model const *model = definition->object.model.index != NONE ?
				model_definition_get(definition->object.model.index) : NULL;
			short parents[PROPS_SWING_NODES];

			if (!model || model->nodes.count != node_count)
				continue;
			for (n = 0; n < node_count; n++)
				parents[n] = TAG_BLOCK_GET_ELEMENT(&model->nodes, n, struct model_node)->parent_node_index;
			for (j = 0; j < kind->joint_count; j++)
			{
				struct props_joint const *k = &kind->joints[j];
				struct props_swing_joint *joint = &swing->joints[swing->joint_count];
				real_matrix4x3 const *body;
				real_point3d com;
				real reach;

				if (k->render_node < 0 || k->render_node >= node_count)
					continue;
				memset(joint, 0, sizeof(*joint));
				joint->kind_joint = j;
				joint->node = k->render_node;
				body = &nodes[joint->node];
				props_matrix_point(body, &k->pivot, &joint->pivot);
				props_matrix_point(body, &k->center_of_mass, &com);
				/* (the centre from the body's own collision, where it is: its
				node's BSPs' vertices' middle, in the world - Halo 2's centre
				of mass is in a frame this engine's nodes need not share) */
				if (definition->object.collision_model.index != NONE)
				{
					struct collision_model const *collision =
						collision_model_definition_get(definition->object.collision_model.index);

					if (collision->nodes.count == node_count)
					{
						struct collision_node const *cnode =
							TAG_BLOCK_GET_ELEMENT(&collision->nodes, joint->node, struct collision_node);
						real_point3d low = { 1e9f, 1e9f, 1e9f }, high = { -1e9f, -1e9f, -1e9f };
						long vertex_count = 0;
						short b;

						for (b = 0; b < cnode->bsps.count; b++)
						{
							struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&cnode->bsps, b, struct collision_bsp);
							long v;

							for (v = 0; v < bsp->vertices.count; v++)
							{
								real_point3d world;

								props_matrix_point(body, (real_point3d const *)TAG_BLOCK_GET_ELEMENT(&bsp->vertices, v,
									struct collision_vertex), &world);
								low.x = MIN(low.x, world.x); high.x = MAX(high.x, world.x);
								low.y = MIN(low.y, world.y); high.y = MAX(high.y, world.y);
								low.z = MIN(low.z, world.z); high.z = MAX(high.z, world.z);
								vertex_count++;
							}
						}
						if (vertex_count >= 4)
						{
							com.x = 0.5f * (low.x + high.x);
							com.y = 0.5f * (low.y + high.y);
							com.z = 0.5f * (low.z + high.z);
						}
					}
				}
				props_between(&joint->pivot, &com, &joint->arm);
				reach = props_length(&joint->arm);
				if (k->type == _props_joint_hinge)
				{
					real_vector3d a, b, a_cross_b;
					real bind = 0.f;

					joint->axes = 1;
					props_matrix_vector(body, &k->axis, &joint->axis[0]);
					props_normalize(&joint->axis[0]);
					/* (Halo 2's limits hold Havok's hinge angle: frame B's turn
					from frame A's about A's axis - the parent's from the
					body's. The body turned by an angle here turns that one
					back by it: its range here the limits' mirror about the
					angle at rest. Read as they were, the main crane's arm
					(0 to 75: B from A) leant back past upright, held there by
					its weight, and never fell; Halo 2's falls 75 degrees, from
					15 short of upright to level, its link folding out flat
					beside it: Zanzibar's falling bridge) */
					props_matrix_vector(body, &k->reference, &a);
					props_matrix_vector(k->render_parent >= 0 && k->render_parent < node_count ? &nodes[k->render_parent] :
						&nodes[0], &k->parent_reference, &b);
					/* (each square to the axis) */
					{
						real da = props_dot(&a, &joint->axis[0]), db = props_dot(&b, &joint->axis[0]);

						a.i -= da * joint->axis[0].i; a.j -= da * joint->axis[0].j; a.k -= da * joint->axis[0].k;
						b.i -= db * joint->axis[0].i; b.j -= db * joint->axis[0].j; b.k -= db * joint->axis[0].k;
					}
					if (props_normalize(&a) > 1e-3f && props_normalize(&b) > 1e-3f)
					{
						props_cross(&a, &b, &a_cross_b);
						bind = atan2f(props_dot(&a_cross_b, &joint->axis[0]), props_dot(&a, &b));
					}
					joint->minimum = bind - k->maximum;
					joint->maximum = bind - k->minimum;
				}
				else
				{
					/* (a ball: about two level axes square to its hang) */
					joint->axes = 2;
					joint->axis[0] = *global_forward3d;
					joint->axis[1] = *global_left3d;
					joint->minimum = k->minimum;
					joint->maximum = k->maximum;
				}
				joint->body = joint->joint = NONE;
				{
					real_matrix4x3 const *parent_body = k->render_parent >= 0 && k->render_parent < node_count ?
						&nodes[k->render_parent] : &nodes[0];

					props_matrix_vector(body, &k->reference, &joint->a_forward);
					props_matrix_vector(body, &k->left, &joint->a_left);
					props_matrix_vector(parent_body, &k->parent_reference, &joint->b_forward);
					props_matrix_vector(parent_body, &k->parent_left, &joint->b_left);
				}
				joint->held = k->held;
				/* (a hinge with a door spring beside its pivot) */
				joint->spring_acceleration = joint->spring_speed = 0.f;
				if (joint->axes == 1)
				{
					short sp;
					real nearest = PROPS_SPRING_REACH;

					for (sp = 0; sp < props_springs.count; sp++)
					{
						real distance = props_distance(&props_springs.springs[sp].position, &joint->pivot);

						if (distance < nearest)
						{
							nearest = distance;
							joint->spring_acceleration = props_springs.springs[sp].acceleration;
							joint->spring_speed = props_springs.springs[sp].speed;
						}
					}
				}
				joint->inertia = MAX(k->inertia, k->mass * reach * reach + 0.05f * k->mass);
				joint->damping = PIN(k->damping, 0.02f, 2.f);
				/* (the nodes it carries: its node and every node below it) */
				for (n = 0; n < node_count; n++)
				{
					short up = n;

					while (up != NONE && up != joint->node && up >= 0 && up < node_count)
						up = parents[up];
					if (up == joint->node)
						joint->subtree |= 1UL << n;
				}
				swing->joint_count++;
			}
		}
		if (!swing->joint_count)
			continue;
		/* (its holding section's region: the node of its name, its collision's
		middle - the main crane's pin) */
		if (kind->holds)
		{
			struct object_definition const *definition = object_definition_get(object->definition_index);
			struct model const *model = definition->object.model.index != NONE ?
				model_definition_get(definition->object.model.index) : NULL;
			short hold_node = NONE;

			for (n = 0; model && n < node_count && n < model->nodes.count; n++)
			{
				if (!strcmp(TAG_BLOCK_GET_ELEMENT(&model->nodes, n, struct model_node)->name, kind->hold_region))
					hold_node = n;
			}
			swing->hold_node = hold_node;
			swing->hold_centre = hold_node != NONE ? nodes[hold_node].position : object->object.bounding_sphere_center;
			swing->hold_radius = 0.5f;
			if (hold_node != NONE && definition->object.collision_model.index != NONE)
			{
				struct collision_model const *collision = collision_model_definition_get(definition->object.collision_model.index);

				if (collision->nodes.count == node_count)
				{
					struct collision_node const *cnode = TAG_BLOCK_GET_ELEMENT(&collision->nodes, hold_node, struct collision_node);
					real_point3d low = { 1e9f, 1e9f, 1e9f }, high = { -1e9f, -1e9f, -1e9f };
					long vertex_count = 0;
					short b;

					for (b = 0; b < cnode->bsps.count; b++)
					{
						struct collision_bsp const *bsp = TAG_BLOCK_GET_ELEMENT(&cnode->bsps, b, struct collision_bsp);
						long v;

						for (v = 0; v < bsp->vertices.count; v++)
						{
							real_point3d world;

							props_matrix_point(&nodes[hold_node], (real_point3d const *)TAG_BLOCK_GET_ELEMENT(&bsp->vertices, v,
								struct collision_vertex), &world);
							low.x = MIN(low.x, world.x); high.x = MAX(high.x, world.x);
							low.y = MIN(low.y, world.y); high.y = MAX(high.y, world.y);
							low.z = MIN(low.z, world.z); high.z = MAX(high.z, world.z);
							vertex_count++;
						}
					}
					if (vertex_count >= 4)
					{
						real_vector3d half;

						swing->hold_centre.x = 0.5f * (low.x + high.x);
						swing->hold_centre.y = 0.5f * (low.y + high.y);
						swing->hold_centre.z = 0.5f * (low.z + high.z);
						props_between(&swing->hold_centre, &high, &half);
						swing->hold_radius = MAX(0.25f, props_length(&half));
					}
				}
			}
			if (props_log_level() >= 2)
			{
				platform_log("h2 physics: swing %08lx %s held by its section '%s' (%.1f vitality, fires at %.0f%%, %s) "
					"at %.2f %.2f %.2f r %.2f", (unsigned long)iterator.index, kind->name, kind->hold_region,
					(double)kind->hold_vitality, (double)(kind->hold_threshold * 100.f), kind->hold_effect,
					(double)swing->hold_centre.x, (double)swing->hold_centre.y, (double)swing->hold_centre.z,
					(double)swing->hold_radius);
			}
		}
		if (props_log_level() >= 2)
		{
			for (j = 0; j < swing->joint_count; j++)
			{
				struct props_swing_joint const *joint = &swing->joints[j];

				platform_log("h2 physics: swing %08lx at %.2f %.2f %.2f (cluster %d, %s, sphere %.2f %.2f %.2f r %.2f, header %08lx): "
					"node %d at %.2f %.2f %.2f", (unsigned long)iterator.index,
					(double)object->object.position.x, (double)object->object.position.y, (double)object->object.position.z,
					(int)object->object.location.cluster_index,
					TEST_FLAG(object->object.flags, _object_outside_of_map_bit) ? "outside the map" : "inside",
					(double)object->object.bounding_sphere_center.x, (double)object->object.bounding_sphere_center.y,
					(double)object->object.bounding_sphere_center.z, (double)object->object.bounding_sphere_radius,
					(unsigned long)object_header_get(iterator.index)->flags,
					(int)joint->node, (double)nodes[joint->node].position.x, (double)nodes[joint->node].position.y,
					(double)nodes[joint->node].position.z);
				platform_log("h2 physics: swing %08lx %s joint %d node %d: pivot %.2f %.2f %.2f axis %.2f %.2f %.2f arm %.2f "
					"%.2f %.2f, inertia %.1f, nodes %08lx, turns %.1f to %.1f degrees", (unsigned long)iterator.index, kind->name, (int)j,
					(int)joint->node, (double)joint->pivot.x, (double)joint->pivot.y, (double)joint->pivot.z,
					(double)joint->axis[0].i, (double)joint->axis[0].j, (double)joint->axis[0].k, (double)joint->arm.i,
					(double)joint->arm.j, (double)joint->arm.k, (double)joint->inertia, joint->subtree,
					(double)(joint->minimum * 57.29578f), (double)(joint->maximum * 57.29578f));
			}
		}
		props_swings.count++;
	}
	platform_log("h2 physics: %d swinging props on %s", (int)props_swings.count, props.map_name);
}

/* the pose: each node turned by the joints that carry it, the deepest
first, each about its pivot at rest */
static void props_swing_pose(
	struct props_swing *swing)
{
	short n, j;

	for (n = 0; n < swing->node_count; n++)
	{
		real_matrix4x3 m = swing->rest[n];

		for (j = swing->joint_count - 1; j >= 0; j--)
		{
			struct props_swing_joint const *joint = &swing->joints[j];
			real_vector3d offset;

			if (!(joint->subtree & (1UL << n)))
				continue;
			props_joint_turn(joint, &m.forward, &m.forward);
			props_joint_turn(joint, &m.left, &m.left);
			props_joint_turn(joint, &m.up, &m.up);
			props_between(&joint->pivot, &m.position, &offset);
			props_joint_turn(joint, &offset, &offset);
			m.position = joint->pivot;
			props_move(&m.position, &offset, 1.f);
		}
		/* (its holding section destroyed: its region's node, the pin, gone -
		Halo 2's region in its destroyed state, nothing drawn - shrunk to
		nothing where it was, its collision with it) */
		if (swing->released && n == swing->hold_node)
			m.scale = 0.001f;
		swing->pose[n] = m;
	}
	swing->posed = TRUE;
}

/* a joint's centre of mass now, in the world (its parents' turns too) */
static void props_swing_centre(
	struct props_swing const *swing,
	short j,
	real_point3d *centre)
{
	real_point3d p = swing->joints[j].pivot;
	short k;

	props_move(&p, &swing->joints[j].arm, 1.f);
	for (k = j; k >= 0; k--)
	{
		struct props_swing_joint const *joint = &swing->joints[k];
		real_vector3d offset;

		if (k != j && !(joint->subtree & (1UL << swing->joints[j].node)))
			continue;
		props_between(&joint->pivot, &p, &offset);
		props_joint_turn(joint, &offset, &offset);
		p = joint->pivot;
		props_move(&p, &offset, 1.f);
	}
	*centre = p;
}

#ifdef HALO_JOLT

/* ---------- the swings in the physics module (Rukus)

Each joint's part is a body there - its mass at its centre of mass, its
inertia the pendulum's about the pivot - held to its parent's part, or to
the world, by a joint of the constraint's own kind and limits: a limited
hinge (B's turn from A's, the file's angles as they are) or a swing and
twist (a ragdoll constraint's twist, cone and plane; a ball and socket's 35
degrees). The module steps them with the props; each tick the angles are
read back from the bodies, and the pose, the collision's nodes and what the
clients are sent follow from the angles as before. The parts meet nothing:
what strikes one turns its body (props_swing_body_turn).
HALO_H2_SWING_JOINTS=0: each joint its own pendulum, as before. */

static boolean props_swing_joints_on(
	void)
{
	static int on = -1;

	if (on < 0)
	{
		char const *setting = getenv("HALO_H2_SWING_JOINTS");

		on = !setting || atoi(setting) != 0;
		platform_log("h2 physics: the swings are %s", on ? "bodies and joints in the physics module" :
			"pendulums (HALO_H2_SWING_JOINTS=0)");
	}
	return on && props_jolt_on() && props_jolt.built && h2_physics_jolt_exists();
}

static void props_quaternion_turn(float const q[4], real_vector3d const *v, real_vector3d *out)
{
	real_vector3d u = { q[0], q[1], q[2] }, c, d;

	props_cross(&u, v, &c);
	props_cross(&u, &c, &d);
	out->i = v->i + 2.f * (q[3] * c.i + d.i);
	out->j = v->j + 2.f * (q[3] * c.j + d.j);
	out->k = v->k + 2.f * (q[3] * c.k + d.k);
}

/* the joint's parent among the swing's joints: the deepest other one that
carries its node; NONE: the world */
static short props_swing_joint_parent(struct props_swing const *swing, short j)
{
	short k, parent = NONE;

	for (k = 0; k < swing->joint_count; k++)
	{
		if (k != j && (swing->joints[k].subtree & (1UL << swing->joints[j].node)) &&
			(parent == NONE || (swing->joints[parent].subtree & (1UL << swing->joints[k].node))))
		{
			parent = k;
		}
	}
	return parent;
}

/* a joint's joint in the module, as it is now: held fast, or its own */
static void props_swing_joint_make(struct props_swing *swing, short j)
{
	struct props_swing_joint *joint = &swing->joints[j];
	struct props_joint const *k = &props.kinds[swing->kind].joints[joint->kind_joint];
	struct h2_physics_jolt_joint_desc desc;
	short parent = props_swing_joint_parent(swing, j);
	real_vector3d a_forward = joint->a_forward, a_left = joint->a_left, b_forward = joint->b_forward, b_left = joint->b_left;
	int c;

	if (joint->joint != NONE)
		h2_physics_jolt_remove_joint(joint->joint);
	joint->joint = NONE;
	joint->joint_holds = joint->held;
	if (joint->body == NONE)
		return;
	memset(&desc, 0, sizeof(desc));
	desc.body = joint->body;
	desc.parent = parent != NONE ? swing->joints[parent].body : -1;
	props_jolt_metres(&joint->pivot, desc.pivot);
	/* (a frame the file leaves empty: the other's, else any) */
	if (props_normalize(&a_forward) < 0.5f)
		a_forward = *global_forward3d;
	if (props_normalize(&a_left) < 0.5f)
		a_left = *global_left3d;
	if (props_normalize(&b_forward) < 0.5f)
		b_forward = a_forward;
	if (props_normalize(&b_left) < 0.5f)
		b_left = a_left;
	if (k->type == _props_joint_hinge)
	{
		desc.kind = H2_PHYSICS_JOLT_JOINT_HINGE;
		for (c = 0; c < 3; c++)
		{
			desc.axis[c] = desc.parent_axis[c] = joint->axis[0].n[c];
			desc.normal[c] = a_forward.n[c];
			/* (held fast: no turn from where it is) */
			desc.parent_normal[c] = joint->held ? a_forward.n[c] : b_forward.n[c];
		}
		desc.limits[0] = joint->held ? 0.f : k->minimum;
		desc.limits[1] = joint->held ? 0.f : k->maximum;
	}
	else
	{
		desc.kind = H2_PHYSICS_JOLT_JOINT_CONE;
		for (c = 0; c < 3; c++)
		{
			desc.axis[c] = a_forward.n[c];
			desc.normal[c] = a_left.n[c];
			desc.parent_axis[c] = b_forward.n[c];
			desc.parent_normal[c] = b_left.n[c];
		}
		memcpy(desc.limits, k->limits, sizeof(desc.limits));
	}
	joint->joint = h2_physics_jolt_add_joint(&desc);
	if (props_log_level() >= 2 || joint->joint == NONE)
	{
		platform_log("h2 physics: swing %08lx %s joint %d: body %d %s %d as a %s%s, joint %d", (unsigned long)swing->object_index,
			props.kinds[swing->kind].name, (int)j, joint->body, desc.parent >= 0 ? "on body" : "on the world", desc.parent,
			k->type == _props_joint_hinge ? "limited hinge" : k->type == _props_joint_ragdoll ? "ragdoll constraint" : "ball and socket",
			joint->held ? " (held fast)" : "", joint->joint);
	}
}

/* the swing's bodies and joints made, at rest; FALSE: not (the pendulums
step it) */
static boolean props_swing_bodies_make(struct props_swing *swing)
{
	short j;

	if (!props_swing_joints_on())
		return FALSE;
	for (j = 0; j < swing->joint_count; j++)
	{
		struct props_swing_joint *joint = &swing->joints[j];
		struct props_joint const *k = &props.kinds[swing->kind].joints[joint->kind_joint];
		real reach2 = props_dot(&joint->arm, &joint->arm);
		real_point3d centre = joint->pivot;
		float at[3];

		props_move(&centre, &joint->arm, 1.f);
		props_jolt_metres(&centre, at);
		/* (about its own centre: the pendulum's about the pivot less the
		mass at the arm's end) */
		joint->body = h2_physics_jolt_add_swing_body(at, k->mass,
			MAX(joint->inertia - k->mass * reach2, 0.05f * k->mass) * PROPS_JOLT_METRES * PROPS_JOLT_METRES,
			MIN(0.5f * TICKS_PER_SECOND, joint->damping) + 0.06f);
		joint->joint = NONE;
		joint->angle[0] = joint->angle[1] = joint->velocity[0] = joint->velocity[1] = 0.f;
		if (joint->body == NONE)
		{
			while (--j >= 0)
			{
				h2_physics_jolt_remove_body(swing->joints[j].body);
				swing->joints[j].body = swing->joints[j].joint = NONE;
			}
			return FALSE;
		}
	}
	for (j = 0; j < swing->joint_count; j++)
		props_swing_joint_make(swing, j);
	swing->bodies_made = TRUE;
	swing->bodies_generation = h2_physics_jolt_generation();
	return TRUE;
}

/* a blow: joint j's part turned about axis (the world's) by change, radians
a tick, about its pivot */
static void props_swing_body_turn(struct props_swing *swing, short j, real_vector3d const *axis, real change)
{
	struct props_swing_joint const *joint = &swing->joints[j];
	float position[3], rotation[4], linear[3], angular[3];
	real_vector3d arm, turn, carried;
	short k;

	if (joint->body == NONE)
		return;
	h2_physics_jolt_get_transform(joint->body, position, rotation);
	h2_physics_jolt_get_velocity(joint->body, linear, angular);
	props_quaternion_turn(rotation, &joint->arm, &arm);
	turn.i = axis->i * change * TICKS_PER_SECOND;
	turn.j = axis->j * change * TICKS_PER_SECOND;
	turn.k = axis->k * change * TICKS_PER_SECOND;
	props_cross(&turn, &arm, &carried);
	for (k = 0; k < 3; k++)
	{
		angular[k] += turn.n[k];
		linear[k] += carried.n[k] * PROPS_JOLT_METRES;
	}
	for (k = 0; k < swing->joint_count; k++)
	{
		if (swing->joints[k].body != NONE)
			h2_physics_jolt_activate(swing->joints[k].body);
	}
	h2_physics_jolt_set_velocity(joint->body, linear, angular);
}

/* a tick of a swing in the module: its angles read back from its bodies */
static void props_swing_bodies_read(struct props_swing *swing)
{
	real most = 0.f;
	boolean active = FALSE;
	short j;

	for (j = 0; j < swing->joint_count; j++)
	{
		struct props_swing_joint *joint = &swing->joints[j];
		short parent = props_swing_joint_parent(swing, j);
		float position[3], q[4], p[4] = { 0.f, 0.f, 0.f, 1.f }, r[4];
		real was[2] = { joint->angle[0], joint->angle[1] };
		short k;

		if (joint->body == NONE)
			continue;
		/* (let go since its joint was made: its own joint now) */
		if (joint->joint_holds != joint->held)
			props_swing_joint_make(swing, j);
		active = active || h2_physics_jolt_active(joint->body);
		h2_physics_jolt_get_transform(joint->body, position, q);
		if (parent != NONE && swing->joints[parent].body != NONE)
			h2_physics_jolt_get_transform(swing->joints[parent].body, position, p);
		/* (its turn from its parent's: the parent's conjugate times its own) */
		r[0] = p[3] * q[0] - p[0] * q[3] - p[1] * q[2] + p[2] * q[1];
		r[1] = p[3] * q[1] + p[0] * q[2] - p[1] * q[3] - p[2] * q[0];
		r[2] = p[3] * q[2] - p[0] * q[1] + p[1] * q[0] - p[2] * q[3];
		r[3] = p[3] * q[3] + p[0] * q[0] + p[1] * q[1] + p[2] * q[2];
		if (joint->axes == 1)
		{
			real along = r[0] * joint->axis[0].i + r[1] * joint->axis[0].j + r[2] * joint->axis[0].k;
			real angle = 2.f * atan2f(along, r[3]);

			if (angle > 3.1415927f)
				angle -= 6.2831855f;
			if (angle < -3.1415927f)
				angle += 6.2831855f;
			joint->angle[0] = angle;
		}
		else
		{
			/* (a ball's two angles: about forward, then about left - what
			takes straight down to where its hang points now) */
			real_vector3d down = { 0.f, 0.f, -1.f }, now;

			props_quaternion_turn(r, &down, &now);
			joint->angle[0] = asinf(PIN(now.j, -1.f, 1.f));
			joint->angle[1] = atan2f(-now.i, -now.k);
		}
		for (k = 0; k < joint->axes; k++)
		{
			joint->velocity[k] = joint->angle[k] - was[k];
			most = MAX(most, fabsf(joint->velocity[k]));
		}
	}
	if (props_log_level() >= 3)
	{
		platform_log("h2 physics: swing %08lx angles %.4f/%.4f %.4f/%.4f velocities %.5f/%.5f %.5f/%.5f (bodies)",
			(unsigned long)swing->object_index, (double)swing->joints[0].angle[0], (double)swing->joints[0].angle[1],
			(double)swing->joints[1].angle[0], (double)swing->joints[1].angle[1], (double)swing->joints[0].velocity[0],
			(double)swing->joints[0].velocity[1], (double)swing->joints[1].velocity[0], (double)swing->joints[1].velocity[1]);
	}
	props_swing_pose(swing);
	swing->ever_moved = TRUE;
	swing->rest_ticks = 0;
	props_swings.steps++;
	swing->still_ticks = most < PROPS_SWING_STILL ? swing->still_ticks + 1 : 0;
	if (!active || swing->still_ticks >= PROPS_SWING_SLEEP_TICKS)
	{
		for (j = 0; j < swing->joint_count; j++)
		{
			if (swing->joints[j].body != NONE)
				h2_physics_jolt_deactivate(swing->joints[j].body);
			swing->joints[j].velocity[0] = swing->joints[j].velocity[1] = 0.f;
		}
		swing->awake = FALSE;
		if (props_log_level())
			platform_log("h2 physics: swing %08lx %s at rest", (unsigned long)swing->object_index, props.kinds[swing->kind].name);
	}
}

/* a tick of an awake swing by the module; FALSE: not made there */
static boolean props_swing_bodies_tick(struct props_swing *swing)
{
	short j;

	if (!props_swing_joints_on())
		return FALSE;
	/* (the world made again - another structure BSP -: its bodies went with it) */
	if (swing->bodies_made && swing->bodies_generation != h2_physics_jolt_generation())
	{
		swing->bodies_made = FALSE;
		for (j = 0; j < swing->joint_count; j++)
			swing->joints[j].body = swing->joints[j].joint = NONE;
	}
	if (!swing->bodies_made)
	{
		if (!props_swing_bodies_make(swing))
			return FALSE;
		/* (let go with no blow - its pin shot away -: awake to fall) */
		for (j = 0; j < swing->joint_count; j++)
			h2_physics_jolt_activate(swing->joints[j].body);
	}
	else
	{
		/* (let go since: woken to fall) */
		for (j = 0; j < swing->joint_count; j++)
		{
			if (swing->joints[j].joint_holds != swing->joints[j].held)
			{
				short k;

				for (k = 0; k < swing->joint_count; k++)
					h2_physics_jolt_activate(swing->joints[k].body);
			}
		}
	}
	/* (stepped with the props; when nothing else stepped the world last
	tick, here) */
	if (props_jolt.stepped_tick + 1 != props.ticks && props_jolt.stepped_tick != props.ticks)
	{
		h2_jolt_hulls_before_step();
		h2_player_bodies_before_step();
		h2_physics_jolt_step(1.f / TICKS_PER_SECOND, 0);
		h2_jolt_hulls_after_step();
		h2_player_bodies_after_step();
		props_jolt.stepped_tick = props.ticks - 1;
	}
	props_swing_bodies_read(swing);
	return TRUE;
}

#endif

/* a push to a swing: the part nearest the point turned as a point mass
there given speed along direction */
static void props_swing_push(
	struct props_swing *swing,
	real_point3d const *point,
	real_vector3d const *direction,
	real speed)
{
	short j, nearest = NONE;
	real nearest_distance = 1e9f;

	for (j = 0; j < swing->joint_count; j++)
	{
		real_point3d centre;
		real distance;

		/* (a joint held fast turns with nothing) */
		if (swing->joints[j].held)
			continue;
		props_swing_centre(swing, j, &centre);
		distance = props_distance(&centre, point);
		if (distance < nearest_distance)
		{
			nearest_distance = distance;
			nearest = j;
		}
	}
	if (nearest == NONE)
		return;
	{
		struct props_swing_joint *joint = &swing->joints[nearest];
		struct props_kind const *kind = &props.kinds[swing->kind];
		real_point3d centre;
		real_vector3d r, r_cross_d;
		real r2;
		short k;

		props_swing_centre(swing, nearest, &centre);
		props_between(&joint->pivot, &centre, &r);
		r2 = MAX(props_dot(&r, &r), 0.05f);
		props_cross(&r, direction, &r_cross_d);
		/* (a heavy part turned less: the crane's arm barely, a light swung
		hard) */
		speed *= PIN(sqrtf(PROPS_REFERENCE_MASS / MAX(1.f, kind->joints[joint->kind_joint].mass)), 0.05f, 2.f);
		for (k = 0; k < joint->axes; k++)
		{
			real change = speed * props_dot(&joint->axis[k], &r_cross_d) / r2;

#ifdef HALO_JOLT
			if (swing->bodies_made || props_swing_bodies_make(swing))
			{
				props_swing_body_turn(swing, nearest, &joint->axis[k], PIN(change, -PROPS_SWING_MOST, PROPS_SWING_MOST));
				continue;
			}
#endif
			joint->velocity[k] = PIN(joint->velocity[k] + change, -PROPS_SWING_MOST, PROPS_SWING_MOST);
		}
	}
	if (!swing->awake)
	{
		swing->awake = TRUE;
		props_swings.woken++;
		if (props_log_level())
		{
			platform_log("h2 physics: swing %08lx %s struck (%.2f m/s)", (unsigned long)swing->object_index,
				props.kinds[swing->kind].name, (double)(speed * 3.048f * TICKS_PER_SECOND));
		}
	}
	swing->still_ticks = 0;
}

/* a tick of a swing: each angle a pendulum's - gravity on its centre of
mass about its axis, its damping, its stops */
static void props_swing_step(
	struct props_swing *swing)
{
	real_vector3d gravity = { 0.f, 0.f, -global_gravity };
	real most = 0.f;
	short j, k;

	for (j = 0; j < swing->joint_count; j++)
	{
		struct props_swing_joint *joint = &swing->joints[j];
		struct props_kind const *kind = &props.kinds[swing->kind];
		real mass = kind->joints[joint->kind_joint].mass;
		real_vector3d arm, torque;

		if (joint->held)
		{
			joint->velocity[0] = joint->velocity[1] = 0.f;
			continue;
		}
		props_joint_turn(joint, &joint->arm, &arm);
		props_cross(&arm, &gravity, &torque);
		for (k = 0; k < joint->axes; k++)
		{
			real acceleration = mass * props_dot(&joint->axis[k], &torque) / joint->inertia;
			real *angle = &joint->angle[k], *velocity = &joint->velocity[k];

			*velocity += acceleration;
			*velocity *= 1.f - MIN(0.5f, joint->damping / TICKS_PER_SECOND) - 0.002f;
			*angle += *velocity;
			if (*angle < joint->minimum)
			{
				*angle = joint->minimum;
				if (*velocity < 0.f)
					*velocity = -*velocity * PROPS_SWING_RESTITUTION;
			}
			else if (*angle > joint->maximum)
			{
				*angle = joint->maximum;
				if (*velocity > 0.f)
					*velocity = -*velocity * PROPS_SWING_RESTITUTION;
			}
			/* (at a stop and held there by its weight: still) */
			if ((*angle <= joint->minimum && acceleration < 0.f) || (*angle >= joint->maximum && acceleration > 0.f))
			{
				if (fabsf(*velocity) < 2.f * fabsf(acceleration) + PROPS_SWING_STILL)
					*velocity = 0.f;
			}
			most = MAX(most, fabsf(*velocity));
		}
	}
	if (props_log_level() >= 3)
	{
		platform_log("h2 physics: swing %08lx angles %.4f/%.4f %.4f/%.4f velocities %.5f/%.5f %.5f/%.5f",
			(unsigned long)swing->object_index, (double)swing->joints[0].angle[0], (double)swing->joints[0].angle[1],
			(double)swing->joints[1].angle[0], (double)swing->joints[1].angle[1], (double)swing->joints[0].velocity[0],
			(double)swing->joints[0].velocity[1], (double)swing->joints[1].velocity[0], (double)swing->joints[1].velocity[1]);
	}
	props_swing_pose(swing);
	swing->ever_moved = TRUE;
	swing->rest_ticks = 0;
	props_swings.steps++;
	swing->still_ticks = most < PROPS_SWING_STILL ? swing->still_ticks + 1 : 0;
	if (swing->still_ticks >= PROPS_SWING_SLEEP_TICKS)
	{
		swing->awake = FALSE;
		if (props_log_level())
			platform_log("h2 physics: swing %08lx %s at rest", (unsigned long)swing->object_index, props.kinds[swing->kind].name);
	}
}

/* a swing's part turned at least as fast as a point on it, at point, moves
along direction at speed (world units a tick) - a door pushed by a unit
walking into it: the part keeps pace with the unit, no faster, however
long the unit leans on it (props_swing_push adds a blow's turn on top
of what the part has) */
static void props_swing_push_along(
	struct props_swing *swing,
	real_point3d const *point,
	real_vector3d const *direction,
	real speed)
{
	short j, nearest = NONE;
	real nearest_distance = 1e9f;

	for (j = 0; j < swing->joint_count; j++)
	{
		real_point3d centre;
		real distance;

		if (swing->joints[j].held || swing->joints[j].axes != 1)
			continue;
		props_swing_centre(swing, j, &centre);
		distance = props_distance(&centre, point);
		if (distance < nearest_distance)
		{
			nearest_distance = distance;
			nearest = j;
		}
	}
	if (nearest == NONE)
		return;
	{
		struct props_swing_joint *joint = &swing->joints[nearest];
		real_vector3d r, r_cross_d;
		real along, r2, wanted, change;

		/* (the point's arm about the axis: square to it) */
		props_between(&joint->pivot, point, &r);
		along = props_dot(&r, &joint->axis[0]);
		r.i -= along * joint->axis[0].i;
		r.j -= along * joint->axis[0].j;
		r.k -= along * joint->axis[0].k;
		r2 = props_dot(&r, &r);
		if (r2 < 0.01f)
			return;
		props_cross(&r, direction, &r_cross_d);
		wanted = PIN(speed * props_dot(&joint->axis[0], &r_cross_d) / r2, -PROPS_SWING_MOST, PROPS_SWING_MOST);
		/* (turning that way that fast already) */
		if ((wanted >= 0.f && joint->velocity[0] >= wanted) || (wanted < 0.f && joint->velocity[0] <= wanted))
			return;
		change = wanted - joint->velocity[0];
#ifdef HALO_JOLT
		if (swing->bodies_made || props_swing_bodies_make(swing))
			props_swing_body_turn(swing, nearest, &joint->axis[0], change);
		else
#endif
			joint->velocity[0] = wanted;
	}
	if (!swing->awake)
	{
		swing->awake = TRUE;
		props_swings.woken++;
		if (props_log_level())
		{
			platform_log("h2 physics: swing %08lx %s pushed (%.2f m/s)", (unsigned long)swing->object_index,
				props.kinds[swing->kind].name, (double)(speed * 3.048f * TICKS_PER_SECOND));
		}
	}
	swing->still_ticks = 0;
}

/* the units brushing the swinging parts (a hinge light walked into) and
walking or driving into them (a door: Halo 2's player pushes its Havok
body, the door swings open ahead of him - Turf's hinge_door) */
static void props_swing_unit_contacts(
	struct props_swing *swing)
{
	struct object_iterator iterator;
	struct object_datum *object;
	short j;

	object_iterator_new(&iterator, _object_mask_unit, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		real speed = props_length(&object->object.translational_velocity);

		if (object->object.parent_object_index != NONE)
			continue;
		if (speed >= 0.01f)
		{
			for (j = 0; j < swing->joint_count; j++)
			{
				real_point3d centre;
				real reach = 0.5f * object->object.bounding_sphere_radius + 0.25f;

				props_swing_centre(swing, j, &centre);
				if (props_distance(&centre, &object->object.bounding_sphere_center) < reach)
				{
					real_vector3d direction = object->object.translational_velocity;

					props_normalize(&direction);
					props_swing_push(swing, &centre, &direction, speed * 0.5f);
				}
			}
		}
		/* (a living unit's motion - a biped stopped against it, where it means
		to go: its throttle -, met with the game's own vectors, at its middle
		and low: the part it finds turned to keep pace) */
		if (!TEST_FLAG(object->object.damage_flags, _object_dead_bit))
		{
			struct unit_datum const *unit = (struct unit_datum const *)object;
			boolean vehicle = object->object.type == _object_type_vehicle;
			real_vector3d motion = object->object.translational_velocity, direction;
			real unit_radius, reach;
			struct object_datum const *swing_object = object_try_and_get(swing->object_index);
			real_vector3d to;
			short ray;

			if (!swing_object)
				return;
			unit_radius = vehicle ? object->object.bounding_sphere_radius :
				MAX(0.1f, biped_definition_get(object->definition_index)->biped.collision_radius);
			if (!vehicle && speed < 0.25f * PROPS_BIPED_PUSH_SPEED)
			{
				real_vector3d throttle = unit->unit.throttle;

				throttle.k = 0.f;
				if (props_length(&throttle) < 0.3f)
					continue;
				props_normalize(&throttle);
				motion.i = throttle.i * PROPS_BIPED_PUSH_SPEED;
				motion.j = throttle.j * PROPS_BIPED_PUSH_SPEED;
				motion.k = 0.f;
				speed = PROPS_BIPED_PUSH_SPEED;
			}
			if (speed < 0.003f)
				continue;
			direction = motion;
			props_normalize(&direction);
			reach = unit_radius + 2.f * speed + 0.1f;
			props_between(&object->object.bounding_sphere_center, &swing_object->object.bounding_sphere_center, &to);
			if (props_length(&to) > swing_object->object.bounding_sphere_radius + reach + unit_radius)
				continue;
			for (ray = 0; ray < 2; ray++)
			{
				struct collision_result collision;
				real_point3d start = object->object.bounding_sphere_center;
				real_vector3d vector;

				if (ray == 1)
				{
					start.z -= vehicle ? 0.35f * unit_radius : 0.6f * MAX(0.1f, object->object.bounding_sphere_center.z -
						object->object.position.z);
				}
				vector.i = direction.i * (reach + unit_radius);
				vector.j = direction.j * (reach + unit_radius);
				vector.k = direction.k * (reach + unit_radius);
				if (collision_test_vector(PROPS_SWING_CONTACT_FLAGS, &start, &vector, iterator.index, &collision) &&
					collision.object_index == swing->object_index)
				{
					props_swing_push_along(swing, &collision.point, &direction, speed);
					break;
				}
			}
		}
	}
}

/* a tick of a sprung joint (a door): turned back toward its angle at rest
at its spring's acceleration, to at most its speed, slowing to stop there */
static void props_swing_spring(
	struct props_swing *swing)
{
	short j;

	for (j = 0; j < swing->joint_count; j++)
	{
		struct props_swing_joint *joint = &swing->joints[j];
		real angle = joint->angle[0], velocity = joint->velocity[0], wanted, change;

		if (joint->spring_acceleration <= 0.f || joint->axes != 1 || joint->held)
			continue;
		if (fabsf(angle) < 0.005f && fabsf(velocity) < joint->spring_acceleration)
			continue;
		/* (toward rest no faster than stops there at that acceleration) */
		wanted = MIN(joint->spring_speed, sqrtf(2.f * joint->spring_acceleration * fabsf(angle)));
		if (angle > 0.f)
			wanted = -wanted;
		change = PIN(wanted - velocity, -joint->spring_acceleration, joint->spring_acceleration);
		if (change == 0.f)
			continue;
#ifdef HALO_JOLT
		if (swing->bodies_made)
			props_swing_body_turn(swing, j, &joint->axis[0], change);
		else
#endif
			joint->velocity[0] += change;
		if (!swing->awake)
		{
			swing->awake = TRUE;
			props_swings.woken++;
		}
		swing->still_ticks = 0;
	}
}

static void props_swings_tick(
	void)
{
	short index;

	if (!props_swings.found || props_swings.map_generation != halo_map_generation)
		props_swings_find();
	if (props_tier() == _props_tier_off)
		return;
	for (index = 0; index < props_swings.count; index++)
	{
		struct props_swing *swing = &props_swings.swings[index];
		struct object_datum *object = object_try_and_get(swing->object_index);

		if (!object || object->definition_index != swing->definition_index)
		{
			swing->object_index = NONE;
			swing->awake = swing->posed = FALSE;
			continue;
		}
		/* (a client's swings are the host's: ragdolls_props_network_handle_
		states poses them; stepped here as well, its own walking into one
		would let its own crane down - its bridge where the host's is not) */
		if (props_authority())
		{
			props_swing_unit_contacts(swing);
			props_swing_spring(swing);
#ifdef HALO_JOLT
			if (swing->awake && props_swing_bodies_tick(swing))
				continue;
#endif
			if (swing->awake)
				props_swing_step(swing);
			else if (swing->ever_moved && swing->rest_ticks < 1000)
				swing->rest_ticks++;
		}
	}
}

/* the holding section's transition effect (h2_effects.c made Halo 2's
effects this level's tags, h2\<its name>), where it was */
/* (object_cause_damage's node, for the blow noted next) */
static long props_struck_object = NONE;
static short props_struck_node = NONE;

static void props_swing_hold_effect(
	struct props_swing const *swing)
{
	char path[160];
	long effect;
	char const *names[1] = { "" };

	if (!props.kinds[swing->kind].hold_effect[0])
		return;
	snprintf(path, sizeof(path), "h2\\%s", props.kinds[swing->kind].hold_effect);
	if ((effect = tag_loaded('effe', path)) == NONE)
		return;
	effect_new_unattached_from_markers(effect, swing->object_index, global_zero_vector3d, 1, names, &swing->hold_centre,
		global_up3d, 1.0f, 1.0f, NULL, NULL, FALSE);
}

/* damage taken by a swing's holding section, Halo 2's rule: the section's level is a byte, raised by each hit's share of
the span to the response's threshold (the sum truncated, each hit), and the
response fires when it is full. Its damage is the object's maximum vitality's
share. The response: Zanzibar's crane its pin gone, its first hinge's group
loosened */
static void props_swing_hold_strike(
	struct props_swing *swing,
	real amount)
{
	struct props_kind const *kind = &props.kinds[swing->kind];
	real fraction = amount / MAX(kind->hold_vitality, 1e-3f) / MAX(1.f - kind->hold_threshold, 1.f / 255.f);
	short j;

	if (!(fraction > 0.f))
		return;
	swing->hold_damage += amount;
	swing->hold_level = PIN((long)(fraction * 255.f + (real)swing->hold_level), 0, 255);
	if (props_log_level())
	{
		platform_log("h2 physics: swing %08lx %s: its '%s' struck for %.2f, total %.2f, level %ld of 255", (unsigned long)swing->object_index,
			kind->name, kind->hold_region, (double)amount, (double)swing->hold_damage, swing->hold_level);
	}
	if (swing->hold_level < 255)
		return;
	swing->released = TRUE;
	for (j = 0; j < swing->joint_count; j++)
		swing->joints[j].held = FALSE;
	swing->awake = TRUE;
	swing->still_ticks = 0;
	props_swing_pose(swing);
	props_swing_hold_effect(swing);
	platform_log("h2 physics: swing %08lx %s: its '%s' destroyed, let go", (unsigned long)swing->object_index,
		kind->name, kind->hold_region);
}

void ragdolls_props_note_struck_node(
	long object_index,
	short node_index)
{
	/* (ptick.h) the ragdolls and props keep their own state, outside the game state a
	speculative update's snapshot puts back: such an update is not speculated */
	if (HALO_PTICK_GUARDED(_ptick_abort_other, "ragdoll props note struck node"))
		return;
	props_struck_object = object_index;
	props_struck_node = node_index;
}

/* a point's distance to a segment */
static real props_segment_distance(
	real_point3d const *point,
	real_point3d const *a,
	real_point3d const *b)
{
	real_vector3d along, to;
	real length2, t;
	real_point3d nearest;

	props_between(a, b, &along);
	props_between(a, point, &to);
	length2 = props_dot(&along, &along);
	t = length2 > 1e-6f ? PIN(props_dot(&to, &along) / length2, 0.f, 1.f) : 0.f;
	nearest = *a;
	props_move(&nearest, &along, t);
	return props_distance(point, &nearest);
}

/* an explosion and a swing held by a section, Halo 2's rules: the
blast's falloff is from the object's nearest point, not a
centre - our sphere, about the crane's raised arm, is 2.7 wu over its pin -;
its damage is the object's indirect section's, from anywhere on it, the
pin's (the default region), on its indirect material; and a
target marker in the blast's radius takes it again: the
pin's, size 0.25 */
void ragdolls_props_note_area_damage(
	long object_index,
	struct damage_data const *damage)
{
	/* (ptick.h) the ragdolls and props keep their own state, outside the game state a
	speculative update's snapshot puts back: such an update is not speculated */
	if (HALO_PTICK_GUARDED(_ptick_abort_other, "ragdoll props note area damage"))
		return;
	struct props_swing *swing = props_swing_of_object(object_index);
	struct props_kind const *kind;
	struct damage_effect_definition const *effect;
	struct collision_result collision;
	real_vector3d to;
	real nearest, to_section, amount, scale, range;
	boolean blocked;
	short j;

	if (!swing || !damage || damage->definition_index == NONE || props_tier() == _props_tier_off || !props_authority() ||
		!props.kinds[swing->kind].holds || swing->released || !(effect = damage_effect_definition_get(damage->definition_index)))
	{
		return;
	}
	kind = &props.kinds[swing->kind];
	to_section = MAX(0.f, props_distance(&damage->epicenter, &swing->hold_centre) - swing->hold_radius);
	nearest = to_section;
	for (j = 0; j < swing->joint_count; j++)
	{
		real_point3d centre, tip, pivot = swing->joints[j].pivot;
		real_vector3d along;
		real distance;

		props_swing_centre(swing, j, &centre);
		if (j == 0)
		{
			/* (the arm: from its pivot through its centre of mass, as far again) */
			props_between(&pivot, &centre, &along);
			tip = pivot;
			props_move(&tip, &along, 2.f);
			distance = props_segment_distance(&damage->epicenter, &pivot, &tip);
		}
		else
		{
			distance = props_distance(&damage->epicenter, &centre);
		}
		nearest = MIN(nearest, MAX(0.f, distance - PROPS_SWING_HALF_WIDTH));
	}
	if (nearest > effect->cutoff_radius)
		return;
	/* (the world between the blast and the crate: a wall stops it) */
	props_between(&damage->epicenter, &swing->hold_centre, &to);
	blocked = collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
		&damage->epicenter, &to, object_index, &collision);
	if (blocked)
	{
		props_between(&damage->epicenter, &swing->joints[0].pivot, &to);
		blocked = collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
			&damage->epicenter, &to, object_index, &collision);
	}
	if (blocked)
		return;
	range = effect->cutoff_radius - effect->falloff_radius;
	scale = range > 0.f ? PIN(1.f - (nearest - effect->falloff_radius) / range, 0.f, 1.f) : 1.f;
	amount = ((1.f - scale) * effect->damage.damage_minimum + scale * effect->damage.damage_upper_bound) *
		h2_damage_metal_multiplier(damage->definition_index, kind->hold_thin);
	if (props_log_level())
	{
		platform_log("h2 physics: swing %08lx: a blast %.2f wu off its part, %.2f off its '%s', scale %.2f, damage %.2f", (unsigned long)object_index,
			(double)nearest, (double)to_section, kind->hold_region, (double)scale, (double)amount);
	}
	props_swing_hold_strike(swing, amount);
	if (!swing->released && to_section - 0.25f <= effect->cutoff_radius && kind->hold_marker)
		props_swing_hold_strike(swing, amount);
}

/* (ragdolls_props_note_damage) a blow to a swing: the host's alone */
static void props_swing_note_damage(
	long object_index,
	struct damage_data const *damage)
{
	struct props_swing *swing = props_swing_of_object(object_index);
	struct damage_effect_definition const *effect;
	real_vector3d direction;
	real_point3d at;
	real speed;
	boolean explosion, melee;

	if (!swing || props_tier() == _props_tier_off || !props_authority() ||
		!(effect = damage_effect_definition_get(damage->definition_index)))
	{
		return;
	}
	melee = effect->damage.category == 6;
	explosion = !melee && effect->cutoff_radius > 0.f;
	if (explosion)
	{
		short j;
		real nearest = 1e9f;

		at = damage->epicenter;
		/* (at the part nearest the blast, away from it) */
		for (j = 0; j < swing->joint_count; j++)
		{
			real_point3d centre;

			props_swing_centre(swing, j, &centre);
			if (props_distance(&centre, &damage->epicenter) < nearest)
			{
				nearest = props_distance(&centre, &damage->epicenter);
				at = centre;
			}
		}
		props_between(&damage->epicenter, &at, &direction);
		if (props_normalize(&direction) < 1e-4f)
			direction = *global_up3d;
		speed = MAX(0.f, effect->damage.instantaneous_acceleration) / TICKS_PER_SECOND * PROPS_EXPLOSION_SHARE *
			PIN(damage->scale, 0.f, 1.f);
	}
	else
	{
		direction = damage->direction;
		if (props_normalize(&direction) < 1e-4f)
			direction = *global_forward3d;
		at = damage->origin;
		speed = melee ? PROPS_MELEE_SPEED : MAX(PROPS_SHOT_SPEED,
			MAX(0.f, effect->damage.instantaneous_acceleration) / TICKS_PER_SECOND);
	}
	/* (a direct blow to its holding section's part: shots on its region's
	node alone - Halo 2's section of the collision material struck; the arm
	and link are other sections' -, with the damage table on its metal; a
	blast counts through ragdolls_props_note_area_damage) */
	if (props.kinds[swing->kind].holds && !swing->released && !explosion)
	{
		struct props_kind const *kind = &props.kinds[swing->kind];
		boolean on_it = props_struck_object == object_index && props_struck_node != NONE ?
			props_struck_node == swing->hold_node :
			props_distance(&damage->origin, &swing->hold_centre) <= swing->hold_radius + 0.3f;

		if (on_it)
		{
			props_swing_hold_strike(swing, MAX(0.f, effect->damage.damage_upper_bound) *
				h2_damage_metal_multiplier(damage->definition_index, kind->hold_thin));
		}
	}
	props_swing_push(swing, &at, &direction, speed);
}

static boolean props_swing_posed(
	long object_index)
{
	struct props_swing const *swing = props_swing_of_object(object_index);

	return swing && swing->posed;
}

boolean ragdolls_props_pose_override(
	long object_index,
	real_matrix4x3 *matrices,
	short node_count)
{
	struct props_swing const *swing = props_swing_of_object(object_index);

	if (!swing || !swing->posed || swing->node_count != node_count)
		return FALSE;
	memcpy(matrices, swing->pose, node_count * sizeof(real_matrix4x3));
	return TRUE;
}

/* (objects.c, a machine's node matrices just recomputed) a swinging prop
turned from its rest: its game nodes put where it is drawn, so its
collision turns with it - the main crane's arm let down as a bridge, an
awning hanging: walked on where they are, not where the level placed them
(they were only the picture, and a player fell through the crane's bridge) */
void ragdolls_props_swing_nodes_apply(
	long object_index)
{
	struct props_swing const *swing;
	struct object_datum *object;
	static int setting = -1;

	/* (HALO_H2_SWING_COLLISION=0: the picture only, as before) */
	if (setting < 0)
		setting = !HALO_ENV_ONCE("HALO_H2_SWING_COLLISION") || atoi(HALO_ENV_ONCE("HALO_H2_SWING_COLLISION")) != 0;
	if (!setting || !props_swings.count || !(swing = props_swing_of_object(object_index)) || !swing->posed ||
		!(object = object_try_and_get_and_verify_type(object_index, _object_mask_machine)) ||
		swing->node_count != (short)(object->object.node_matrices.size / (short)sizeof(real_matrix4x3)))
	{
		return;
	}
	memcpy(object_header_block_get(object_index, &object->object.node_matrices), swing->pose,
		swing->node_count * sizeof(real_matrix4x3));
}

real_matrix4x3 *ragdolls_props_live_node_matrices(
	long object_index)
{
	struct props_swing *swing = props_swing_of_object(object_index);

	return swing && swing->posed ? swing->pose : NULL;
}

/* (the host's network tick) the swings due to be sent, from *cursor, as
many as there is room for: each moving every tick, one come to rest three
times as it does, every one ever moved on a refresh (a joiner, a lost
message). With no room (states NULL): how many swings there are */
static short props_swings_network_states(
	struct props_network_state *states,
	short room,
	short *cursor,
	boolean refresh)
{
	short count = 0;

	if (!states)
		return props_swings.count;
	for (; *cursor < props_swings.count && count < room; (*cursor)++)
	{
		struct props_swing const *swing = &props_swings.swings[*cursor];
		struct props_network_swing_state *state = (struct props_network_swing_state *)&states[count];
		short j, k, n = 0;

		if (swing->object_index == NONE || !swing->ever_moved ||
			!(swing->awake || refresh || (swing->rest_ticks > 0 &&
				swing->rest_ticks <= PROPS_REST_REPEATS * PROPS_REST_REPEAT_TICKS && swing->rest_ticks % PROPS_REST_REPEAT_TICKS == 0)))
		{
			continue;
		}
		memset(state, 0, sizeof(*state));
		state->object_index = swing->object_index;
		state->definition_index = swing->definition_index;
		for (j = 0; j < swing->joint_count; j++)
		{
			for (k = 0; k < swing->joints[j].axes && n < NUMBEROF(state->angles); k++)
				state->angles[n++] = swing->joints[j].angle[k];
		}
		SET_FLAG(state->flags, _props_network_state_swing_bit, TRUE);
		SET_FLAG(state->flags, _props_network_state_released_bit, swing->released);
		SET_FLAG(state->flags, _props_network_state_at_rest_bit, !swing->awake);
		count++;
	}
	return count;
}

/* (a client) the host's angles for one of its swings: posed so, its
collision with it (ragdolls_props_swing_nodes_apply) */
static void props_swing_network_apply(
	struct props_network_swing_state const *state)
{
	struct props_swing *swing;
	short j, k, n = 0;

	if (game_connection() != _game_connection_network_client || !distributed_object_index_valid(state->object_index))
		return;
	if (!props_swings.found || props_swings.map_generation != halo_map_generation)
		props_swings_find();
	if (!(swing = props_swing_of_object(state->object_index)) || swing->definition_index != state->definition_index)
		return;
	for (j = 0; j < swing->joint_count; j++)
	{
		struct props_swing_joint *joint = &swing->joints[j];

		for (k = 0; k < joint->axes && n < NUMBEROF(state->angles); k++, n++)
		{
			/* (a value no joint takes - a damaged message - left alone) */
			if (!(state->angles[n] >= joint->minimum - 0.01f && state->angles[n] <= joint->maximum + 0.01f))
				return;
		}
	}
	for (j = 0, n = 0; j < swing->joint_count; j++)
	{
		struct props_swing_joint *joint = &swing->joints[j];

		for (k = 0; k < joint->axes && n < NUMBEROF(state->angles); k++, n++)
		{
			joint->angle[k] = state->angles[n];
			joint->velocity[k] = 0.f;
		}
	}
	if (TEST_FLAG(state->flags, _props_network_state_released_bit) && !swing->released)
	{
		swing->released = TRUE;
		props_swing_hold_effect(swing);
	}
	props_swing_pose(swing);
	swing->ever_moved = TRUE;
	props_stats.received++;
	if (props_log_level() >= 3)
	{
		platform_log("h2 physics: the host turned swing %08lx (%s) to %.3f %.3f%s", (unsigned long)state->object_index,
			props.kinds[swing->kind].name, (double)state->angles[0], (double)state->angles[1],
			TEST_FLAG(state->flags, _props_network_state_at_rest_bit) ? " (at rest)" : "");
	}
}

/* ---------- tests */

static struct props_prop *props_test_find(
	char const *name,
	int nth)
{
	short index;
	int seen = 0;

	for (index = 0; index < props.count; index++)
	{
		struct props_prop *prop = &props.props[index];

		if (prop->state == _prop_free)
			continue;
		if ((!strcmp(name, "any") || !strcmp(props.kinds[prop->kind].name, name)) && seen++ == nth)
			return prop;
	}
	return NULL;
}

static long props_test_effect(
	char const *want,
	boolean explosion)
{
	struct tag_iterator tags;
	long tag_index, effect = NONE;

	/* (a tag whose name ends with it first: "rifle\melee", not its
	melee_response) */
	tag_iterator_new(&tags, DAMAGE_EFFECT_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		char const *name = tag_get_name(tag_index);
		size_t length = strlen(name), want_length = strlen(want);

		if (length >= want_length && !strcmp(name + length - want_length, want))
			return tag_index;
	}
	tag_iterator_new(&tags, DAMAGE_EFFECT_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&tags)) != NONE)
	{
		char const *name = tag_get_name(tag_index);
		struct damage_effect_definition const *definition = damage_effect_definition_get(tag_index);

		/* (the tag named: whatever its radius - a melee's has one) */
		if (strstr(name, want) && (explosion == (definition->cutoff_radius > 0.f) || strchr(want, ' ')))
			return tag_index;
		if (explosion != (definition->cutoff_radius > 0.f))
			continue;
		if (effect == NONE && strstr(name, explosion ? "explosion" : "bullet"))
			effect = tag_index;
	}
	return effect;
}

/* a hash of every prop's place (the network test: the host's and a
client's alike) */
static unsigned long props_test_hash(
	short *moved_count)
{
	unsigned long hash = 2166136261UL;
	short index;

	*moved_count = 0;
	for (index = 0; index < props.count; index++)
	{
		struct props_prop const *prop = &props.props[index];
		struct object_datum const *object = object_try_and_get(prop->object_index);
		long quantized[6];
		short k;

		if (!object)
			continue;
		if (prop->ever_moved)
			(*moved_count)++;
		/* (to a centimetre and a hundredth: the wire's own precision is a
		32767th of a unit vector) */
		quantized[0] = (long)floorf(object->object.position.x * 32.8f + 0.5f);
		quantized[1] = (long)floorf(object->object.position.y * 32.8f + 0.5f);
		quantized[2] = (long)floorf(object->object.position.z * 32.8f + 0.5f);
		quantized[3] = (long)floorf(object->object.forward.i * 100.f + 0.5f);
		quantized[4] = (long)floorf(object->object.forward.j * 100.f + 0.5f);
		quantized[5] = (long)floorf(object->object.up.k * 100.f + 0.5f);
		for (k = 0; k < 6; k++)
		{
			hash ^= (unsigned long)quantized[k];
			hash *= 16777619UL;
		}
	}
	return hash;
}

/* the unit the last kill command struck */
static long props_test_killed = NONE;

/* the nth player (absolute index), NULL none */
static struct player_datum *props_test_player(
	int which)
{
	struct data_iterator iterator;
	struct player_datum *player;
	int seen = 0;

	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (seen++ == which)
			return player;
	}
	return NULL;
}

/* (a test's trace of one prop, each tick) */
static struct
{
	short prop;
	long ticks;
} props_test_trace = { NONE, 0 };

static void props_test_trace_tick(
	void)
{
	struct props_prop const *prop;
	struct object_datum const *object;
	struct data_iterator iterator;
	struct player_datum *player;
	char units[256] = "";

	if (props_test_trace.ticks <= 0 || props_test_trace.prop < 0 || props_test_trace.prop >= props.count)
		return;
	props_test_trace.ticks--;
	prop = &props.props[props_test_trace.prop];
	if (prop->state == _prop_free || !(object = object_try_and_get(prop->object_index)))
		return;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		struct object_datum const *unit = player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		size_t used = strlen(units);

		if (unit)
		{
			snprintf(units + used, sizeof(units) - used, " | %.4f %.4f %.4f %.4f", (double)unit->object.position.x,
				(double)unit->object.position.y, (double)unit->object.position.z,
				(double)unit->object.translational_velocity.k);
		}
	}
	platform_log("props trace: %ld %s %.4f %.4f %.4f forward %.4f %.4f %.4f up %.4f %.4f %.4f%s", (long)game_time_get(),
		prop->state == _prop_awake ? "awake" : "asleep", (double)object->object.position.x, (double)object->object.position.y,
		(double)object->object.position.z, (double)object->object.forward.i, (double)object->object.forward.j,
		(double)object->object.forward.k, (double)object->object.up.i, (double)object->object.up.j, (double)object->object.up.k,
		units);
}

void ragdolls_props_test_command(
	char const *arguments)
{
	char word[32] = "", name[64] = "any", effect_name[96] = "";
	int nth = 0;
	float a = 0.f, b = 0.f, c = 0.f;

	/* (boom and shoot: an effect whose tag name has the seventh word, given,
	'+' for a space) */
	sscanf(arguments, " %31s %63s %d %f %f %f %95s", word, name, &nth, &a, &b, &c, effect_name);
	{
		char *plus;

		/* ('+' for a space) */
		while ((plus = strchr(effect_name, '+')) != NULL)
			*plus = ' ';
	}
	/* (boomat x y z: a frag grenade's explosion there, props or none) */
	/* (under: what stands under each prop - the structure, or an object, its
	type, and whether the props' Jolt world holds it) */
	if (!strcmp(word, "under"))
	{
		short index;

		for (index = 0; index < props.count; index++)
		{
			struct props_prop const *prop = &props.props[index];
			struct object_datum const *object = prop->state != _prop_free ? object_try_and_get(prop->object_index) : NULL;
			struct collision_result collision;
			real_point3d start;
			real_vector3d down = { 0.f, 0.f, -2.f };

			if (!object)
				continue;
			start = prop->placed;
			start.z += 0.1f;
			if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
					FLAG(_collision_test_objects_machines_bit), &start, &down, prop->object_index, &collision))
			{
				platform_log("props under: %d %s placed %.2f %.2f %.2f: nothing within 2", (int)index, props.kinds[prop->kind].name,
					(double)prop->placed.x, (double)prop->placed.y, (double)prop->placed.z);
			}
			else if (collision.type == _collision_result_object && object_try_and_get(collision.object_index))
			{
				struct object_datum const *under = object_get(collision.object_index);

				platform_log("props under: %d %s placed %.2f %.2f %.2f: %.2f over object %08lx %s type %d flags %lx, in the props' world %d",
					(int)index, props.kinds[prop->kind].name, (double)prop->placed.x, (double)prop->placed.y, (double)prop->placed.z,
					(double)(prop->placed.z - collision.point.z), (unsigned long)collision.object_index,
					tag_get_name(under->definition_index), (int)under->object.type, (unsigned long)under->object.flags,
					(int)ragdolls_props_hull_ignores(collision.object_index));
			}
			else
			{
				float jolt_fraction = -1.f;
#ifdef HALO_JOLT
				{
					float origin[3], direction[3] = { 0.f, 0.f, -2.f * PROPS_JOLT_METRES };

					real_point3d low = collision.point;

					/* (from just over the surface the game met: under the prop's own body) */
					low.z += 0.01f;
					props_jolt_metres(&low, origin);
					jolt_fraction = h2_physics_jolt_ray(origin, direction);
				}
#endif
				platform_log("props under: %d %s placed %.2f %.2f %.2f: %.2f over the structure (bsp %d of %d, surface %ld flags %x, breakable %d, material %d, normal %.2f %.2f %.2f); the props' world's ray from there meets %.3f below (-1: nothing)",
					(int)index, props.kinds[prop->kind].name, (double)prop->placed.x, (double)prop->placed.y, (double)prop->placed.z,
					(double)(prop->placed.z - collision.point.z), (int)collision.bsp_index,
					(int)global_structure_bsp_get()->collision_bsp.count, (long)collision.surface_index, (unsigned)collision.flags,
					(int)collision.breakable_surface_index, (int)collision.material_index, (double)collision.plane.n.i,
					(double)collision.plane.n.j, (double)collision.plane.n.k,
					jolt_fraction < 0.f ? -1.0 : (double)(jolt_fraction * 2.f - 0.01f));
			}
		}
		return;
	}
	/* (vehicles: every vehicle's place, facing and motion) */
	if (!strcmp(word, "vehicles"))
	{
		struct object_iterator iterator;
		struct object_datum *object;

		object_iterator_new(&iterator, _object_mask_vehicle, 0);
		while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
		{
			platform_log("props vehicle %08lx %s at %.4f %.4f %.4f forward %.4f %.4f %.4f up %.4f %.4f %.4f velocity %.5f %.5f %.5f, tick %ld",
				(unsigned long)iterator.index, tag_get_name(object->definition_index), (double)object->object.position.x,
				(double)object->object.position.y, (double)object->object.position.z, (double)object->object.forward.i,
				(double)object->object.forward.j, (double)object->object.forward.k, (double)object->object.up.i,
				(double)object->object.up.j, (double)object->object.up.k, (double)object->object.translational_velocity.i,
				(double)object->object.translational_velocity.j, (double)object->object.translational_velocity.k,
				(long)game_time_get());
		}
		return;
	}
	if (!strcmp(word, "boomat"))
	{
		long effect = props_test_effect("frag grenade\\explosion", TRUE);
		struct damage_data damage;

		sscanf(arguments, " %31s %f %f %f", word, &a, &b, &c);
		if (effect == NONE)
			return;
		damage_data_new(&damage, effect);
		damage.origin.x = a;
		damage.origin.y = b;
		damage.origin.z = c;
		damage.epicenter = damage.origin;
		damage.direction = *global_down3d;
		scenario_location_from_point(&damage.location, &damage.origin);
		damage.scale = 1.f;
		platform_log("props test: %s at %.2f %.2f %.2f", tag_get_name(effect), (double)a, (double)b, (double)c);
		area_of_effect_cause_damage(&damage, NONE);
		return;
	}
	/* (pin n [effect]: the first swing's holding section shot n times,
	a battle rifle's rounds: the main crane let go) */
	if (!strcmp(word, "pin"))
	{
		struct props_swing *swing = NULL;
		short s, shots;
		long effect;
		int count = 1;
		char want[96] = "battle_rifle_bullet";

		/* (pin n [effect's name's end]) */
		sscanf(arguments, " %31s %d %95s", word, &count, want);
		shots = (short)MAX(1, count);

		for (s = 0; s < props_swings.count; s++)
		{
			if (props_swings.swings[s].object_index != NONE && props.kinds[props_swings.swings[s].kind].holds &&
				!props_swings.swings[s].released)
			{
				swing = &props_swings.swings[s];
				break;
			}
		}
		effect = props_test_effect(want, FALSE);
		if (!swing || effect == NONE)
		{
			platform_log("props test: no held swing or no effect");
			return;
		}
		for (s = 0; s < shots; s++)
		{
			struct damage_data damage;

			damage_data_new(&damage, effect);
			damage.origin = swing->hold_centre;
			damage.epicenter = damage.origin;
			damage.direction = *global_forward3d;
			scenario_location_from_point(&damage.location, &damage.origin);
			damage.scale = 1.f;
			object_cause_damage(&damage, swing->object_index, swing->hold_node, NONE, NONE, NULL);
		}
		platform_log("props test: %d of %s at the pin of %s", (int)shots, tag_get_name(effect), props.kinds[swing->kind].name);
		return;
	}
	/* (swing n speed [dx dy dz]: swinging prop n struck at its part's centre
along (dx dy dz), speed m/s; look swing|prop n distance yaw pitch: the
debug camera that far from it, looking at it) */
	if (!strcmp(word, "swing"))
	{
		int which = 0, part = -1;
		float speed = 3.f, dx = 1.f, dy = 0.f, dz = 0.f;
		struct props_swing *swing;
		real_point3d centre;
		real_vector3d direction;

		sscanf(arguments, " %31s %d %f %f %f %f %d", word, &which, &speed, &dx, &dy, &dz, &part);
		if (which < 0 || which >= props_swings.count || (swing = &props_swings.swings[which])->object_index == NONE)
		{
			platform_log("props test: no swing %d", which);
			return;
		}
		props_swing_centre(swing, (short)(part >= 0 && part < swing->joint_count ? part : swing->joint_count - 1), &centre);
		direction.i = dx;
		direction.j = dy;
		direction.k = dz;
		props_normalize(&direction);
		props_swing_push(swing, &centre, &direction, PROPS_SPEED(speed));
		platform_log("props test: swing %d (%s) struck at %.2f %.2f %.2f", which, props.kinds[swing->kind].name,
			(double)centre.x, (double)centre.y, (double)centre.z);
		return;
	}
	if (!strcmp(word, "look"))
	{
		char what[16] = "";
		int which = 0;
		float distance = 4.f, yaw = 0.f, pitch = 0.f;
		real_point3d centre;

		sscanf(arguments, " %31s %15s %d %f %f %f", word, what, &which, &distance, &yaw, &pitch);
		if (!strcmp(what, "swing") && which >= 0 && which < props_swings.count)
			props_swing_centre(&props_swings.swings[which], (short)(props_swings.swings[which].joint_count - 1), &centre);
		else if (!strcmp(what, "prop") && which >= 0 && which < props.count && object_try_and_get(props.props[which].object_index))
			centre = object_try_and_get(props.props[which].object_index)->object.bounding_sphere_center;
		else if (!strcmp(what, "body"))
		{
			/* (the unit the last kill command killed: its ragdoll's sphere, else
			the body's) */
			real radius;

			if (props_test_killed == NONE || !object_try_and_get(props_test_killed))
				return;
			centre = object_get(props_test_killed)->object.bounding_sphere_center;
		}
		else if (!strcmp(what, "unit"))
		{
			/* (player n's unit, living or its body) */
			struct player_datum *player = props_test_player(which);
			struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;

			if (!unit)
				return;
			centre = unit->object.bounding_sphere_center;
		}
		else
			return;
		{
			real y = yaw * 0.017453292f, p = pitch * 0.017453292f;
			real_vector3d forward;

			forward.i = cosf(y) * cosf(p);
			forward.j = sinf(y) * cosf(p);
			forward.k = sinf(p);
			/* (the flying camera set there itself: the debug camera's file is
			not there to write in a test's folders) */
			{
				extern void director_set_flying_camera(short local_player_index, real_point3d const *position,
					real_vector3d const *forward);
				real_point3d from;

				from.x = centre.x - forward.i * distance;
				from.y = centre.y - forward.j * distance;
				from.z = centre.z - forward.k * distance;
				director_set_flying_camera(0, &from, &forward);
			}
		}
		return;
	}
	/* (probe x y z: four level vectors toward the point from 3 units off,
	what each meets - a rock with no collision meets nothing) */
	if (!strcmp(word, "probe"))
	{
		float px = 0.f, py = 0.f, pz = 0.f;
		char line[512] = "";
		short k;

		sscanf(arguments, " %31s %f %f %f", word, &px, &py, &pz);
		for (k = 0; k < 4; k++)
		{
			struct collision_result collision;
			real_point3d from;
			real_vector3d vector;
			size_t used = strlen(line);

			vector.i = k == 0 ? 6.f : k == 1 ? -6.f : 0.f;
			vector.j = k == 2 ? 6.f : k == 3 ? -6.f : 0.f;
			vector.k = 0.f;
			from.x = px - 0.5f * vector.i;
			from.y = py - 0.5f * vector.j;
			from.z = pz;
			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
				FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
				FLAG(_collision_test_objects_machines_bit), &from, &vector, NONE, &collision))
			{
				struct object_datum const *hit = collision.object_index != NONE ? object_try_and_get(collision.object_index) : NULL;

				snprintf(line + used, sizeof(line) - used, " [%.2f %s]", (double)(collision.t * 6.f),
					hit ? tag_get_name(hit->definition_index) : "structure");
			}
			else
				snprintf(line + used, sizeof(line) - used, " [nothing]");
		}
		platform_log("props probe %.2f %.2f %.2f:%s", (double)px, (double)py, (double)pz, line);
		return;
	}
	/* (placements: the scenario's scenery placements of a palette entry
named NAME, each and whether an object of it stands there) */
	if (!strcmp(word, "placements"))
	{
		struct scenario *scenario = global_scenario_get();
		long index;

		for (index = 0; scenario && index < scenario->scenery.count; index++)
		{
			struct scenario_object_datum const *placed = (struct scenario_object_datum const *)
				((byte const *)XBOX_POINTER(void, scenario->scenery.address) + 72 * index);
			long definition = VALID_INDEX(placed->palette_entry_index, scenario->scenery_palette.count) ?
				TAG_BLOCK_GET_ELEMENT(&scenario->scenery_palette, placed->palette_entry_index,
					struct scenario_object_palette_entry)->reference.index : NONE;
			char const *definition_name = definition != NONE ? tag_get_name(definition) : "none";
			struct object_iterator iterator;
			struct object_datum *object;
			boolean found = FALSE;

			if (strcmp(name, "any") && !strstr(definition_name, name))
				continue;
			object_iterator_new(&iterator, _object_mask_scenery, 0);
			while (!found && (object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
			{
				found = object->definition_index == definition &&
					props_distance(&object->object.position, &placed->position) < 0.05f;
			}
			platform_log("props placement %ld: palette %d %s at %.2f %.2f %.2f flags %04x bsp %04x misc %04x: %s", index,
				(int)placed->palette_entry_index, definition_name, (double)placed->position.x, (double)placed->position.y,
				(double)placed->position.z, (unsigned)placed->placement_flags, (unsigned)placed->on_bsp_flags,
				(unsigned)placed->misc_flags, found ? "there" : "MISSING");
		}
		return;
	}
	/* (drop x y z: a vector down from 6 above, objects only - what it meets) */
	if (!strcmp(word, "drop"))
	{
		float px = 0.f, py = 0.f, pz = 0.f;
		struct collision_result collision;
		real_point3d from;
		real_vector3d vector = { 0.f, 0.f, -12.f };

		sscanf(arguments, " %31s %f %f %f", word, &px, &py, &pz);
		from.x = px;
		from.y = py;
		from.z = pz + 6.f;
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_objects_bit) |
			FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit), &from, &vector, NONE,
			&collision))
		{
			struct object_datum const *hit = collision.object_index != NONE ? object_try_and_get(collision.object_index) : NULL;

			platform_log("props drop %.2f %.2f %.2f: %s at z %.2f", (double)px, (double)py, (double)pz,
				hit ? tag_get_name(hit->definition_index) : "?", (double)collision.point.z);
		}
		else
			platform_log("props drop %.2f %.2f %.2f: nothing", (double)px, (double)py, (double)pz);
		return;
	}
	/* (lights: the map's light tags, their flags, radius, angles, colour,
gel and duration) */
	if (!strcmp(word, "lights"))
	{
		struct tag_iterator tags;
		long tag_index;

		tag_iterator_new(&tags, 'ligh');
		while ((tag_index = tag_iterator_next(&tags)) != NONE)
		{
			unsigned char const *d = tag_get('ligh', tag_index);
			real values[6];
			unsigned long flags;
			long gel;

			memcpy(&flags, d, 4);
			memcpy(values, d + 4, sizeof(values));
			memcpy(&gel, d + 0x64 + 12, 4);
			platform_log("props light %s: flags %lx radius %.2f modifiers %.2f %.2f falloff %.2f cutoff %.2f gel %s duration %.1f",
				tag_get_name(tag_index), flags, (double)values[0], (double)values[1], (double)values[2], (double)values[3],
				(double)values[4], gel != NONE ? tag_get_name(gel) : "none", (double)*(real const *)(d + 0xF4));
		}
		return;
	}
	/* (kill P frag|head [dx dy]: player P's unit killed by a frag grenade's
	explosion at its feet, offset dx dy, or a shot through its head along
	+x - the ragdolls' tests on the players' Spartans and Elites) */
	if (!strcmp(word, "kill"))
	{
		char how[16] = "frag";
		int which = 1;
		float dx = 0.3f, dy = 0.2f, px = 0.f, py = 0.f;
		int placed;
		struct player_datum *player;
		struct object_datum *unit;
		struct damage_data damage;
		long effect;

		placed = sscanf(arguments, " %31s %d %15s %f %f %f %f", word, &which, how, &dx, &dy, &px, &py);
		player = props_test_player(which);
		unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		if (!unit)
		{
			platform_log("props test: no player %d unit", which);
			return;
		}
		/* (x y given: the unit stood on the ground there first) */
		if (placed >= 7)
		{
			struct collision_result collision;
			real_point3d at = { px, py, 30.f };
			real_vector3d down = { 0.f, 0.f, -60.f };

			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
				&at, &down, NONE, &collision))
			{
				at = collision.point;
				at.z += 0.05f;
				object_set_position(player->unit_index, &at, NULL, NULL);
				unit->object.translational_velocity = *global_zero_vector3d;
			}
		}
		props_test_killed = player->unit_index;
		if (!strcmp(how, "none"))
			return;
		effect = props_test_effect(!strcmp(how, "frag") ? "frag grenade\\explosion" : "sniper rifle bullet", !strcmp(how, "frag"));
		if (effect == NONE)
			effect = props_test_effect("bullet", FALSE);
		if (effect == NONE)
			return;
		damage_data_new(&damage, effect);
		damage.scale = 1.f;
		if (!strcmp(how, "frag"))
		{
			damage.origin = unit->object.position;
			damage.origin.x += dx;
			damage.origin.y += dy;
			damage.origin.z += 0.05f;
			damage.epicenter = damage.origin;
			damage.direction = *global_up3d;
			scenario_location_from_point(&damage.location, &damage.origin);
			platform_log("props test: %s at player %d's feet", tag_get_name(effect), which);
			/* (thrice: a Spartan's shield takes the first) */
			area_of_effect_cause_damage(&damage, NONE);
			area_of_effect_cause_damage(&damage, NONE);
			area_of_effect_cause_damage(&damage, NONE);
		}
		else
		{
			damage.origin = unit->object.bounding_sphere_center;
			damage.origin.z += 0.25f;
			damage.epicenter = damage.origin;
			damage.direction = *global_forward3d;
			damage.multiplier = 100.f;
			scenario_location_from_point(&damage.location, &damage.origin);
			platform_log("props test: %s through player %d's head", tag_get_name(effect), which);
			object_cause_damage(&damage, player->unit_index, NONE, NONE, NONE, NULL);
			if (player->unit_index != NONE && object_try_and_get(player->unit_index) &&
				!TEST_FLAG(object_get(player->unit_index)->object.damage_flags, _object_dead_bit))
			{
				object_cause_damage(&damage, player->unit_index, NONE, NONE, NONE, NULL);
			}
		}
		return;
	}
	/* (stand p x y z: player p's unit (-1: every player's) put there, still;
	trace NAME n ticks: the prop's place, axes and the players on it logged
	each tick for so many ticks) */
	if (!strcmp(word, "stand"))
	{
		int which = -1, seen = 0;
		float x = 0.f, y = 0.f, z = 0.f;
		struct data_iterator iterator;
		struct player_datum *player;

		sscanf(arguments, " %31s %d %f %f %f", word, &which, &x, &y, &z);
		data_iterator_new(&iterator, player_data);
		while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
		{
			struct object_datum *unit = player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
			real_point3d at;

			if ((which >= 0 && seen++ != which) || !unit)
				continue;
			at.x = x, at.y = y, at.z = z;
			object_set_position(player->unit_index, &at, NULL, NULL);
			unit->object.translational_velocity = *global_zero_vector3d;
			platform_log("props test: player unit %08lx stood at %.3f %.3f %.3f", (unsigned long)player->unit_index, (double)x,
				(double)y, (double)z);
		}
		return;
	}
	if (!strcmp(word, "trace"))
	{
		struct props_prop const *prop = props_test_find(name, nth);

		props_test_trace.prop = prop ? (short)(prop - props.props) : NONE;
		props_test_trace.ticks = (long)a;
		return;
	}
	/* (ground x0 y0 x1 y1: the ground's height at ten points along a line) */
	if (!strcmp(word, "ground"))
	{
		float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f, z0 = 30.f;
		char line[512] = "";
		short k;

		sscanf(arguments, " %31s %f %f %f %f %f", word, &x0, &y0, &x1, &y1, &z0);
		for (k = 0; k <= 10; k++)
		{
			struct collision_result collision;
			real_point3d at;
			real_vector3d down = { 0.f, 0.f, -60.f };
			size_t used = strlen(line);

			at.x = x0 + (x1 - x0) * k / 10.f;
			at.y = y0 + (y1 - y0) * k / 10.f;
			at.z = z0;
			snprintf(line + used, sizeof(line) - used, " %.4f", collision_test_vector(FLAG(_collision_test_structure_bit) |
				FLAG(_collision_test_front_facing_surfaces_bit), &at, &down, NONE, &collision) ? (double)collision.point.z : -99.0);
		}
		platform_log("props ground %.1f %.1f -> %.1f %.1f:%s", (double)x0, (double)y0, (double)x1, (double)y1, line);
		return;
	}
	/* (gaps: every Halo 2 object of the level (h2\\objects\\...) not a unit or
	an item, the gap under its origin - what a vector straight down from
	just above it meets, itself left out; logged when over 0.1) */
	if (!strcmp(word, "gaps"))
	{
		struct object_iterator iterator;
		struct object_datum *object;

		object_iterator_new(&iterator, ~(unsigned long)(_object_mask_unit | _object_mask_item), 0);
		while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
		{
			char const *object_name = tag_get_name(object->definition_index);
			struct collision_result collision;
			real_point3d start = object->object.position;
			real_vector3d down = { 0.f, 0.f, -6.f };
			real gap;

			if (!object_name || strncmp(object_name, "h2\\objects\\", 11) || object->object.parent_object_index != NONE)
				continue;
			start.z += 0.1f;
			if (!collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
					FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
					FLAG(_collision_test_objects_machines_bit), &start, &down, iterator.index, &collision))
			{
				platform_log("props test: gap %08lx %s at %.2f %.2f %.2f: nothing below", (unsigned long)iterator.index,
					object_name + 11, (double)object->object.position.x, (double)object->object.position.y,
					(double)object->object.position.z);
				continue;
			}
			gap = object->object.position.z - collision.point.z;
			if (gap > 0.1f || gap < -0.1f)
			{
				platform_log("props test: gap %08lx %s at %.2f %.2f %.2f up %.2f: %.2f over %s", (unsigned long)iterator.index,
					object_name + 11, (double)object->object.position.x, (double)object->object.position.y,
					(double)object->object.position.z, (double)object->object.up.k, (double)gap,
					collision.type == _collision_result_object ? tag_get_name(object_get(collision.object_index)->definition_index) :
					"the structure");
			}
		}
		return;
	}
	if (!strcmp(word, "list") || !strcmp(word, "hash"))
	{
		short moved;
		unsigned long hash = props_test_hash(&moved);
		short index;

		if (!strcmp(word, "list"))
		{
			for (index = 0; index < props.count; index++)
			{
				struct props_prop const *prop = &props.props[index];
				struct object_datum const *object = object_try_and_get(prop->object_index);

				if (!object)
					continue;
				platform_log("props list: %d %08lx %s %s at %.3f %.3f %.3f forward %.3f %.3f %.3f up %.3f %.3f %.3f",
					(int)index, (unsigned long)prop->object_index, props.kinds[prop->kind].name,
					prop->state == _prop_awake ? "awake" : "asleep", (double)object->object.position.x,
					(double)object->object.position.y, (double)object->object.position.z,
					(double)object->object.forward.i, (double)object->object.forward.j, (double)object->object.forward.k,
					(double)object->object.up.i, (double)object->object.up.j, (double)object->object.up.k);
			}
		}
		platform_log("props hash: %08lx, %d props, %d ever moved, tick %ld", hash, (int)props.count, (int)moved,
			(long)game_time_get());
	}
	else if (!strcmp(word, "stats"))
	{
		platform_log("props stats: %d props, %lu woken, %lu slept, %lu steps, %lu pushes, %lu blows, %lu vectors, %lu lost, "
			"%lu sent, %lu received, most awake %d, %lu ticks busy %.3f ms a tick", (int)props.count, props_stats.woken,
			props_stats.slept, props_stats.steps, props_stats.pushes, props_stats.blows, props_stats.rays, props_stats.lost,
			props_stats.sent, props_stats.received, (int)props_stats.most_awake, props_stats.busy_ticks,
			props_stats.busy_ticks ? (double)props_stats.busy_us / props_stats.busy_ticks / 1000.0 : 0.0);
#ifdef HALO_JOLT
		if (props_jolt_on())
			props_jolt_stats_log("stats");
#endif
	}
	/* (put NAME n x y: the prop stood on the ground there; ram x y yaw
speed: player 0's vehicle (else the nearest Warthog to the player, or to
x y with no player) put on the ground there facing yaw degrees, moving at
speed m/s - it coasts) */
	else if (!strcmp(word, "put") || !strcmp(word, "ram"))
	{
		boolean ram = !strcmp(word, "ram");
		struct props_prop *prop = NULL;
		struct object_datum *target = NULL;
		long target_index = NONE;
		struct collision_result collision;
		real_point3d at;
		real_vector3d down = { 0.f, 0.f, -60.f }, forward;
		float x = 0.f, y = 0.f, yaw = 0.f, speed = 0.f;
		int side = 0;

		if (ram)
		{
			long player_index = local_player_get_player_index(0);
			struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;

			sscanf(arguments, " %31s %f %f %f %f", word, &x, &y, &yaw, &speed);
			if (player && player->unit_index != NONE && (target = object_try_and_get(player->unit_index)) != NULL &&
				target->object.parent_object_index != NONE)
			{
				target_index = target->object.parent_object_index;
				target = object_try_and_get(target_index);
			}
			else
			{
				/* (not riding: the nearest vehicle to it, empty - no driver to
				brake it; with no player here, a dedicated host's, the nearest
				to x y) */
				struct object_iterator iterator;
				struct object_datum *vehicle;
				real nearest = 1e9f;
				real_point3d from;

				if (target)
					from = target->object.position;
				else
					from.x = x, from.y = y, from.z = 0.f;

				target = NULL;
				object_iterator_new(&iterator, _object_mask_vehicle, 0);
				while ((vehicle = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
				{
					real distance = props_distance(&from, &vehicle->object.position);

					if (strstr(tag_get_name(vehicle->definition_index), "warthog") && distance < nearest)
					{
						nearest = distance;
						target = vehicle;
						target_index = iterator.index;
					}
				}
			}
		}
		else
		{
			/* (put NAME n x y [yaw [side]]: side 1 lays it on its side - a
			drum's or a tire's axis level - and lets it fall there) */
			sscanf(arguments, " %31s %63s %d %f %f %f %d", word, name, &nth, &x, &y, &yaw, &side);
			prop = props_test_find(name, nth);
			if (prop)
			{
				target_index = prop->object_index;
				target = object_try_and_get(target_index);
			}
		}
		if (!target)
		{
			platform_log("props test: nothing to %s", word);
			return;
		}
		at.x = x;
		at.y = y;
		at.z = 30.f;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
			&at, &down, NONE, &collision))
		{
			at = collision.point;
		}
		forward.i = cosf(yaw * 0.017453292f);
		forward.j = sinf(yaw * 0.017453292f);
		forward.k = 0.f;
		if (prop)
		{
			real lowest = 0.f;
			short index;

			for (index = 0; index < prop->particle_count; index++)
				lowest = MIN(lowest, prop->local[index].z);
			at.z -= lowest - prop->particle_radius - 0.01f;
			if (prop->state == _prop_awake)
				props_sleep(prop, "put");
			if (side)
			{
				real_vector3d level_up;

				/* (its own up level, square to forward: lying on its side) */
				level_up.i = -forward.j;
				level_up.j = forward.i;
				level_up.k = 0.f;
				at.z += prop->radius + 0.05f;
				object_set_position(target_index, &at, &forward, &level_up);
				props_wake(prop, "put on its side");
			}
			else
				object_set_position(target_index, &at, &forward, global_up3d);
			prop->moved = prop->ever_moved = TRUE;
		}
		else
		{
			at.z += 0.6f;
			object_set_position(target_index, &at, &forward, global_up3d);
			target->object.translational_velocity.i = forward.i * PROPS_SPEED(speed);
			target->object.translational_velocity.j = forward.j * PROPS_SPEED(speed);
			target->object.translational_velocity.k = 0.f;
			target->object.angular_velocity = *global_zero_vector3d;
			SET_FLAG(target->object.flags, _object_at_rest_bit, FALSE);
			object_activate(target_index);
		}
		platform_log("props test: %s %08lx at %.2f %.2f %.2f", word, (unsigned long)target_index, (double)at.x,
			(double)at.y, (double)at.z);
	}
	/* (bring NAME n distance: the prop put that far in front of player 0's
	unit, or the vehicle it drives, on the ground below - a test's setup) */
	else if (!strcmp(word, "bring"))
	{
		struct props_prop *prop = props_test_find(name, nth);
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		struct collision_result collision;
		real_point3d at;
		real_vector3d forward, down = { 0.f, 0.f, -4.f };

		if (unit && unit->object.parent_object_index != NONE)
			unit = object_try_and_get(unit->object.parent_object_index);
		if (!prop || !unit)
		{
			platform_log("props test: no prop \"%s\" %d or no player", name, nth);
			return;
		}
		/* (along where it goes, moving; else where it faces) */
		forward = unit->object.translational_velocity;
		forward.k = 0.f;
		if (props_length(&forward) < 0.02f)
		{
			forward = unit->object.forward;
			forward.k = 0.f;
		}
		props_normalize(&forward);
		at = unit->object.position;
		props_move(&at, &forward, a > 0.f ? a : 4.f);
		at.z += 1.5f;
		if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
			&at, &down, NONE, &collision))
		{
			at = collision.point;
		}
		/* (its lowest particle on the ground) */
		{
			real lowest = 0.f;
			short index;

			for (index = 0; index < prop->particle_count; index++)
				lowest = MIN(lowest, prop->local[index].z);
			at.z -= lowest - prop->particle_radius - 0.01f;
		}
		if (prop->state == _prop_awake)
			props_sleep(prop, "brought");
		object_set_position(prop->object_index, &at, global_forward3d, global_up3d);
		prop->moved = prop->ever_moved = TRUE;
		platform_log("props test: %s %08lx brought to %.2f %.2f %.2f", props.kinds[prop->kind].name,
			(unsigned long)prop->object_index, (double)at.x, (double)at.y, (double)at.z);
	}
	else if (!strcmp(word, "boom") || !strcmp(word, "shoot") || !strcmp(word, "push"))
	{
		struct props_prop *prop = props_test_find(name, nth);
		struct object_datum *object = prop ? object_try_and_get(prop->object_index) : NULL;

		if (!object)
		{
			platform_log("props test: no prop \"%s\" %d", name, nth);
			return;
		}
		if (!strcmp(word, "push"))
		{
			real_vector3d dv;

			dv.i = PROPS_SPEED(a);
			dv.j = PROPS_SPEED(b);
			dv.k = PROPS_SPEED(c);
			if (props_wake(prop, "a test"))
			{
				real_point3d middle;

				props_middle(prop, &middle, NULL);
				props_push(prop, NULL, &dv);
			}
		}
		else
		{
			long effect = props_test_effect(effect_name[0] ? effect_name : !strcmp(word, "boom") ? "frag grenade\\explosion" :
				"assault rifle", !strcmp(word, "boom"));
			struct damage_data damage;

			if (effect == NONE)
			{
				platform_log("props test: no damage effect");
				return;
			}
			damage_data_new(&damage, effect);
			damage.origin = object->object.bounding_sphere_center;
			damage.origin.x += a;
			damage.origin.y += b;
			damage.origin.z += c;
			damage.epicenter = damage.origin;
			damage.direction.i = -a;
			damage.direction.j = -b;
			damage.direction.k = -c;
			if (props_normalize(&damage.direction) < 1e-4f)
				damage.direction = *global_forward3d;
			scenario_location_from_point(&damage.location, &damage.origin);
			damage.scale = 1.f;
			platform_log("props test: %s at %.2f %.2f %.2f by %08lx (%s)", tag_get_name(effect), (double)damage.origin.x,
				(double)damage.origin.y, (double)damage.origin.z, (unsigned long)prop->object_index,
				props.kinds[prop->kind].name);
			if (!strcmp(word, "boom"))
				area_of_effect_cause_damage(&damage, NONE);
			else
				object_cause_damage(&damage, prop->object_index, NONE, NONE, NONE, NULL);
		}
	}
	else
		platform_log("props test: unknown \"%s\" (list, hash, stats, boom, shoot, push, gaps)", arguments);
}
