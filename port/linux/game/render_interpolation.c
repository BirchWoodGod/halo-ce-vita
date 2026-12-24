/*
RENDER_INTERPOLATION.C

Frames between the game's 30 Hz ticks, for the native ports (port/linux,
port/android, port/windows; see port/linux/README.md, "Frame rate").

The game simulates in 30 Hz ticks and originally drew one frame per tick.
The ports draw at the display's refresh rate instead, and every frame shows
the world between the last two ticks: after each tick the camera, every
object's node matrices and the first-person weapon's pose are kept, and a
frame blends the previous and the latest by how far the game clock has run
into the next tick. That puts what is drawn one tick (33 ms) behind the
simulation, the usual price of interpolation. (A Catmull-Rom spline would
also need the tick after the pair it spans: two ticks behind.)

Rotations are blended as quaternions (normalised lerp, taking the shorter
way round), positions and scales linearly. Anything that moves further than
a tick of motion plausibly allows (teleports, respawns, camera cuts) snaps
instead of sweeping across the world, and so does a pose whose nodes moved
too far for one tick: two snapshots of different poses (a model swapped,
another weapon's skeleton, a pose left from seconds before) blended node by
node stretch vertices across the screen.

Particles, contrails and other effects already move every frame
(game_frame). A stream of particles from an object, made in the tick all at
once, is held back to be made through the frames between the ticks, on the
emitter as drawn (render_interpolation_particle_later).

An object the distributed netcode moves to where the host has it
(port/linux/game/network_objects.c) is drawn gliding there over a few ticks
rather than jumping: its snapshots move with it, and the difference is drawn
on top of it, whole until the next tick and fading from then on (no more than
a few world units of it: further is a jump). A local player's view glides so
with their unit, and with what it rides.

A console that draws between its ticks with no memory to spare for that
(HALO_CONSOLE_VIEW_INTERPOLATION, the original Xbox at display.frame_rate
60) keeps none of the objects' snapshots: they are drawn where the tick left
them. Only the view moves between ticks: on foot in first person the camera
turns with the stick every frame and eases into each tick's place over the
frame before the next tick, the first-person weapon with it, and what is
timed in ticks (fades, flashes, animated shaders) runs on the same clock. At
a steady 60 that is half a tick behind; at 30 (the pacer stepped down, or a
frame a tick) nothing is behind.
*/

#include "cseries.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "camera/camera_scripting.h"
#include "camera/director.h"
#include "camera/observer.h"
#include "cutscene/cinematics.h"
#include "game/game.h"
#include "game/players.h"
#include "effects/particles.h"
#include "render/render_cameras.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "objects/object_definitions.h"
#include "models/model_definitions.h"
#include "lua_scripting.h" /* (a pose a mod's Lua script set) */
#include "ragdolls.h" /* (a dead body's ragdoll's pose: ragdolls.c) */

/* port/linux/src/port_config.c */
int config_boolean(const char *name);
unsigned long config_changes(void);

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

/* (by absolute index: the object array's all) */
#define MAXIMUM_INTERPOLATED_OBJECTS MAXIMUM_OBJECTS_PER_MAP
#define MAXIMUM_INTERPOLATED_NODES 64

/* world units (10 feet each) a node may move in one tick before it snaps:
well beyond any vehicle, short of any teleport */
#define OBJECT_SNAP_DISTANCE 10.0f
/* ... a node may move in the object's root node's frame in one tick before
the pose is taken for a new one, not blended to: further than any limb or
part of a model moves in 33 ms (37 m/s), short of the game changing a pose
at once (an actor waking from dormancy, a model swapped), which blended
sweeps the vertices through poses it never had. (In the root's frame, so
that the whole object turning moves nothing: measured in the world, a fast
turn swung the head and weapon far enough to snap, and characters moved
like robots.) */
#define NODE_SNAP_DISTANCE 0.4f
/* ... or, a node moving steadily (render_interpolation_object_node_matrices),
further than it moved the tick before by this part of that move */
#define NODE_STEADY_GROWTH 1.5f
/* ... a first-person node may move relative to the camera: no animation
moves one this far in a tick (a melee swing moves one a good part of it);
only a pose that is not a number, or not of this weapon, is further */
#define FIRST_PERSON_SNAP_DISTANCE 4.0f
/* ... and its rotation may turn in one tick (the cosine of half the angle,
a turn of more than a third of a revolution being no swing but another pose) */
#define FIRST_PERSON_SNAP_COSINE 0.5f
/* a correction's difference left drawn after each tick (of 1) */
#define CORRECTION_DECAY 0.6f
/* ... and small enough to be none */
#define CORRECTION_NEGLIGIBLE 0.001f
/* ... or so large that it is no glide but a jump (corrections come one on
another: their sum is drawn): past the largest a client's own unit or
vehicle is corrected by (3 and 4 world units), short of a snap */
#define CORRECTION_MAXIMUM 8.0f
/* a camera cut: a jump or turn no player or scripted camera makes in 33 ms */
#define CAMERA_CUT_DISTANCE 3.0f
#define CAMERA_CUT_COSINE 0.5f
/* another player's flashlight (render_interpolation_flashlight): the
flashlights followed at once, the time a beam takes to come most of the way
(two thirds) to where its unit points it, in ticks, and how far it may turn
from one frame to the next before it is put there at once (a respawn) */
#define SMOOTHED_FLASHLIGHT_COUNT 32
#define SMOOTHED_FLASHLIGHT_TICKS 1.0f
#define SMOOTHED_FLASHLIGHT_SNAP_COSINE 0.5f
/* ... and how long one may go undrawn before it starts again where it is */
#define SMOOTHED_FLASHLIGHT_FORGET_TICKS 15
/* an object function's change in one tick past which it is a jump (a
sawtooth starting over, a square wave, a function switched on or off), not
a sweep: drawn at once, as at 30 Hz */
#define FUNCTION_SNAP_CHANGE 0.5f

/* ---------- structures */

struct interpolation_quaternion
{
	real i, j, k, w;
};

/* a node's rotation: whether its basis is one a quaternion can hold, and
that quaternion */
struct interpolation_rotation
{
	struct interpolation_quaternion quaternion;
	boolean is_rotation;
};

struct interpolated_object
{
	long object_index; /* NONE when unused */
	long tick; /* the tick of the latest snapshot */
	short node_count;
	short node_capacity;
	boolean has_previous;
	byte latest; /* which snapshot is the latest */
	long blended_frame;
	/* where it is drawn from where it is: a correction fading, and those
	since the last tick, drawn whole until the next begins to fade them */
	real_vector3d correction;
	real_vector3d correction_pending;
	/* [0] and [1]: the two snapshots, [2]: the blend drawn this frame */
	real_matrix4x3 *nodes;
	/* ... the two snapshots' rotations, found when first blended */
	struct interpolation_rotation *rotations;
	boolean rotations_valid[2];
	/* ... and a body's (a biped's), each node relative to its parent in the
	two snapshots, with their rotations, found with the rotations
	(render_interpolation_object_node_matrices) */
	real_matrix4x3 *locals;
	struct interpolation_rotation *local_rotations;
#ifndef HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
	/* its outgoing functions (A to D: the glows, lights and shaders that
	pulse with them) in the two snapshots, and the blend drawn this frame */
	real function_values[2][NUMBER_OF_OUTGOING_OBJECT_FUNCTIONS];
	real blended_function_values[NUMBER_OF_OUTGOING_OBJECT_FUNCTIONS];
	/* ... its change colors (what its shaders tint with) and a unit's
	active camouflage (amount, super amount), the same way */
	real_rgb_color change_colors[2][NUMBER_OF_OBJECT_CHANGE_COLORS];
	real_rgb_color blended_change_colors[NUMBER_OF_OBJECT_CHANGE_COLORS];
	real camouflage[2][2];
	real blended_camouflage[2];
	long functions_blended_frame;
#endif
	/* how far each node moved in the root's frame between the snapshots
	drawn, by the parity of the tick drawn ([tick & 1] node_capacity each),
	and the tick each holds (NONE: none): how much further a node may move
	the next tick and still be moving, not posed anew
	(render_interpolation_object_node_matrices) */
	real *node_moves;
	long node_moves_tick[2];
};

struct interpolated_camera
{
	long tick;
	boolean valid;
	boolean has_previous;
	struct observer_result previous;
	struct observer_result latest;
	struct observer_result blended;
	/* how far into the next tick the game clock was when each was taken */
	real previous_fraction;
	real latest_fraction;
	/* where each was centered (observer_get_focus), and whether the latest
	glided there */
	real_point3d previous_focus;
	real_point3d latest_focus;
	boolean focus_glides;
	/* the director's perspective at each (a change between them, first
	person to a scripted view or back, is a cut for the focus) */
	short previous_perspective;
	short latest_perspective;
	/* its player's unit (or what it rides) corrected: as an object's */
	real_vector3d correction;
	real_vector3d correction_pending;
	/* a view that moves in the frames' time (render_interpolation_camera_
	timed): when each snapshot was taken (ticks, as interpolation_tick
	counts them, and the part of a tick of the frame that took it), the
	snapshot before the previous one, whether a cut came to each of the
	last two (observer_timed_cut), and how far a tick the view last moved
	between two snapshots with no cut between them (0: not since it began) */
	boolean timed;
	boolean has_before;
	struct observer_result before;
	double before_time;
	double previous_time;
	double latest_time;
	boolean cut_to_previous;
	boolean cut_to_latest;
	real speed;
	/* the game cut the camera between the latest two snapshots
	(render_interpolation_camera_cut) */
	boolean marked_cut;
	/* a timed view's shot cut from, as the last frame drew it while the
	moment drawn had not reached the cut (render_interpolation_timed_cut_
	held), kept until the snapshot after the cut's */
	boolean holds_cut_from;
	struct observer_result cut_from;
	/* the snapshot before the previous one as a third-person view uses it
	(render_interpolation_blended_camera): its part of a tick, its focus and
	perspective, and whether the three were taken a tick apart each */
	real before_fraction;
	real_point3d before_focus;
	short before_perspective;
	boolean before_usable;
	boolean previous_consecutive;
	/* how the player's facing turned (radians, yaw and pitch) between the
	latest two snapshots and since the latest, but for the frame after each
	snapshot, where a seat's limits and leveling catch up with the tick:
	in the other frames only the player turns it (a first-person view from
	a seat: render_interpolation_seat_view); the facing as the last frame
	left it, that frame, and the frame the latest snapshot was taken */
	real_euler_angles2d turned_by_player;
	real_euler_angles2d turning_by_player;
	real_euler_angles2d facing;
	long facing_frame;
	long snapshot_frame;
};

struct interpolated_first_person
{
	long tick;
	short node_count;
	boolean has_previous;
	/* the weapon and animation graph the latest pose belongs to */
	long weapon_index;
	long graph_index;
	/* each node's pose relative to its parent (the root's to the camera) */
	real_orientation previous[MAXIMUM_INTERPOLATED_NODES];
	real_orientation latest[MAXIMUM_INTERPOLATED_NODES];
	real_orientation blended[MAXIMUM_INTERPOLATED_NODES];
};

/* ---------- globals */

static struct interpolated_object *interpolated_objects;
static struct interpolated_camera interpolated_cameras[MAXIMUM_LOCAL_PLAYERS];
static struct interpolated_first_person interpolated_first_person[MAXIMUM_LOCAL_PLAYERS];
static long interpolation_tick;

#ifndef HALO_CONSOLE_NO_PARTICLE_STREAMS
/* An effect's particles are made in the tick, all of the tick's at once, at
the emitter's place as the tick found it: a stream from an object (a
vehicle's exhaust, a burning wreck's smoke) came out in clumps 30 times a
second, and from a moving object each clump a tick's motion behind the
last, which the object drawn between the ticks then moved away from. Such a
particle, the nth of the tick's count, is held back for that part of the
tick and made in the first frame that far into it, where its node is drawn
then. Particles take the local random seed, never the game's: holding them
back changes nothing of the game. */

#define MAXIMUM_LATER_PARTICLES 512

struct later_particle
{
	struct new_particle_data data;
	long object_index;
	short node_index;
	/* where it was made in its node's frame */
	real_point3d node_position;
	/* made in the frames after this tick, this far into it */
	long tick;
	real fraction;
};

static struct later_particle later_particles[MAXIMUM_LATER_PARTICLES];
static short later_particle_count;
#endif

#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
/* other players' flashlights' beams as drawn (render_interpolation_flashlight) */
struct smoothed_flashlight
{
	long light_index; /* NONE when unused */
	long tick;
	real fraction;
	real_vector3d forward;
	real_vector3d up;
};

static struct smoothed_flashlight smoothed_flashlights[SMOOTHED_FLASHLIGHT_COUNT];
static boolean smoothed_flashlights_ready;
#endif

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* (the render's frame and the tick's, apart, with the tick beside the
render: game_time_update's frame effects begin a frame of their own on the
tick's thread while the render draws one; port/linux/include/tick_overlap.h) */
static long interpolation_frame_by_thread[2];
static boolean interpolation_rendering_by_thread[2];
static real interpolation_fraction_by_thread[2] = { 1.0f, 1.0f };
static long view_between_tick_by_thread[2] = { -2, -2 };
#define interpolation_frame interpolation_frame_by_thread[halo_epoch_on_mutator()]
#define interpolation_rendering interpolation_rendering_by_thread[halo_epoch_on_mutator()]
#define interpolation_fraction interpolation_fraction_by_thread[halo_epoch_on_mutator()]
#define view_between_tick view_between_tick_by_thread[halo_epoch_on_mutator()]
#ifdef HALO_PORT_RAGDOLLS
static boolean frame_ragdolls_by_thread[2];
#define frame_ragdolls frame_ragdolls_by_thread[halo_epoch_on_mutator()]
#endif
#else
static long interpolation_frame;
static boolean interpolation_rendering;
#ifdef HALO_PORT_RAGDOLLS
/* between render_interpolation_frame_begin and _end, whether between ticks or
not: a ragdoll is kept, and dead bodies may be drawn as their ragdolls lie */
static boolean frame_ragdolls;
#endif
static real interpolation_fraction = 1.0f;
#ifdef HALO_CONSOLE_VIEW_INTERPOLATION
/* the last tick a frame was drawn between ticks in (the console is drawing
at 60, not one frame a tick) */
static long view_between_tick = -2;
#endif
#endif
/* a cut the game made since each local player's camera's last snapshot
(render_interpolation_camera_cut) */
static boolean camera_cuts_pending[MAXIMUM_LOCAL_PLAYERS];
/* the last biped definition's nodes' parents
(interpolation_body_parents) */
static long body_parents_definition = NONE;
static short body_parents_count;
static short body_parents[MAXIMUM_INTERPOLATED_NODES];
/* each local player's first-person animation started with no blend in the
tick (render_interpolation_first_person_cut), and the tick its frames draw
that tick's pose as it is */
static boolean first_person_cuts_pending[MAXIMUM_LOCAL_PLAYERS];
static long first_person_cut_ticks[MAXIMUM_LOCAL_PLAYERS];

/* ---------- blending */

static real lerp(real a, real b, real t)
{
	return a + (b - a) * t;
}

static void point_lerp(real_point3d const *a, real_point3d const *b, real t, real_point3d *result)
{
	result->x = lerp(a->x, b->x, t);
	result->y = lerp(a->y, b->y, t);
	result->z = lerp(a->z, b->z, t);
}

static real vector_length(real_vector3d const *v)
{
	return (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
}

static void vector_nlerp(real_vector3d const *a, real_vector3d const *b, real t, real_vector3d *result)
{
	real length;

	result->i = lerp(a->i, b->i, t);
	result->j = lerp(a->j, b->j, t);
	result->k = lerp(a->k, b->k, t);
	length = vector_length(result);
	if (length > 1e-6f)
	{
		result->i /= length;
		result->j /= length;
		result->k /= length;
	}
	else
	{
		*result = *b;
	}
}

/* an orthonormal right-handed basis, which a quaternion can represent */
static boolean basis_is_rotation(real_matrix4x3 const *matrix)
{
	real_vector3d cross;
	real determinant;

	if (fabs(vector_length(&matrix->forward) - 1.0f) > 1e-2f ||
		fabs(vector_length(&matrix->left) - 1.0f) > 1e-2f ||
		fabs(vector_length(&matrix->up) - 1.0f) > 1e-2f)
	{
		return FALSE;
	}
	cross.i = matrix->forward.j * matrix->left.k - matrix->forward.k * matrix->left.j;
	cross.j = matrix->forward.k * matrix->left.i - matrix->forward.i * matrix->left.k;
	cross.k = matrix->forward.i * matrix->left.j - matrix->forward.j * matrix->left.i;
	determinant = cross.i * matrix->up.i + cross.j * matrix->up.j + cross.k * matrix->up.k;
	return determinant > 0.5f;
}

/* the basis vectors are the matrix's columns (x forward, y left, z up) */
static void quaternion_from_basis(real_matrix4x3 const *matrix, struct interpolation_quaternion *q)
{
	real m00 = matrix->forward.i, m10 = matrix->forward.j, m20 = matrix->forward.k;
	real m01 = matrix->left.i, m11 = matrix->left.j, m21 = matrix->left.k;
	real m02 = matrix->up.i, m12 = matrix->up.j, m22 = matrix->up.k;
	real trace = m00 + m11 + m22;
	real s;

	if (trace > 0.0f)
	{
		s = 0.5f / (real)sqrt(trace + 1.0f);
		q->w = 0.25f / s;
		q->i = (m21 - m12) * s;
		q->j = (m02 - m20) * s;
		q->k = (m10 - m01) * s;
	}
	else if (m00 > m11 && m00 > m22)
	{
		s = 2.0f * (real)sqrt(1.0f + m00 - m11 - m22);
		q->w = (m21 - m12) / s;
		q->i = 0.25f * s;
		q->j = (m01 + m10) / s;
		q->k = (m02 + m20) / s;
	}
	else if (m11 > m22)
	{
		s = 2.0f * (real)sqrt(1.0f + m11 - m00 - m22);
		q->w = (m02 - m20) / s;
		q->i = (m01 + m10) / s;
		q->j = 0.25f * s;
		q->k = (m12 + m21) / s;
	}
	else
	{
		s = 2.0f * (real)sqrt(1.0f + m22 - m00 - m11);
		q->w = (m10 - m01) / s;
		q->i = (m02 + m20) / s;
		q->j = (m12 + m21) / s;
		q->k = 0.25f * s;
	}
}

static void basis_from_quaternion(struct interpolation_quaternion const *q, real_matrix4x3 *matrix)
{
	real ii = q->i * q->i, jj = q->j * q->j, kk = q->k * q->k;
	real ij = q->i * q->j, ik = q->i * q->k, jk = q->j * q->k;
	real wi = q->w * q->i, wj = q->w * q->j, wk = q->w * q->k;

	matrix->forward.i = 1.0f - 2.0f * (jj + kk);
	matrix->forward.j = 2.0f * (ij + wk);
	matrix->forward.k = 2.0f * (ik - wj);
	matrix->left.i = 2.0f * (ij - wk);
	matrix->left.j = 1.0f - 2.0f * (ii + kk);
	matrix->left.k = 2.0f * (jk + wi);
	matrix->up.i = 2.0f * (ik + wj);
	matrix->up.j = 2.0f * (jk - wi);
	matrix->up.k = 1.0f - 2.0f * (ii + jj);
}

static void rotation_from_matrix(real_matrix4x3 const *matrix, struct interpolation_rotation *rotation)
{
	rotation->is_rotation = basis_is_rotation(matrix);
	if (rotation->is_rotation)
		quaternion_from_basis(matrix, &rotation->quaternion);
}

/* a matrix a fraction t of the way from a to b, their rotations found */
static void matrix_blend_rotations(
	real_matrix4x3 const *a,
	real_matrix4x3 const *b,
	struct interpolation_rotation const *rotation_a,
	struct interpolation_rotation const *rotation_b,
	real t,
	real_matrix4x3 *result)
{
	result->scale = lerp(a->scale, b->scale, t);
	point_lerp(&a->position, &b->position, t, &result->position);
	if (rotation_a->is_rotation && rotation_b->is_rotation)
	{
		struct interpolation_quaternion qa = rotation_a->quaternion, qb = rotation_b->quaternion, q;
		real length;

		/* q and -q are the same rotation: take the shorter way round */
		if (qa.i * qb.i + qa.j * qb.j + qa.k * qb.k + qa.w * qb.w < 0.0f)
		{
			qb.i = -qb.i;
			qb.j = -qb.j;
			qb.k = -qb.k;
			qb.w = -qb.w;
		}
		q.i = lerp(qa.i, qb.i, t);
		q.j = lerp(qa.j, qb.j, t);
		q.k = lerp(qa.k, qb.k, t);
		q.w = lerp(qa.w, qb.w, t);
		length = (real)sqrt(q.i * q.i + q.j * q.j + q.k * q.k + q.w * q.w);
		if (length > 1e-6f)
		{
			q.i /= length;
			q.j /= length;
			q.k /= length;
			q.w /= length;
			basis_from_quaternion(&q, result);
			return;
		}
	}
	/* a basis a quaternion cannot hold (scaled or mirrored): blend it as is */
	result->forward.i = lerp(a->forward.i, b->forward.i, t);
	result->forward.j = lerp(a->forward.j, b->forward.j, t);
	result->forward.k = lerp(a->forward.k, b->forward.k, t);
	result->left.i = lerp(a->left.i, b->left.i, t);
	result->left.j = lerp(a->left.j, b->left.j, t);
	result->left.k = lerp(a->left.k, b->left.k, t);
	result->up.i = lerp(a->up.i, b->up.i, t);
	result->up.j = lerp(a->up.j, b->up.j, t);
	result->up.k = lerp(a->up.k, b->up.k, t);
}

/* a node's place relative to its parent, between two: its direction and
its distance blended apart, so a bone keeps its length as it turns (a
straight line between the two would shorten it) */
static void translation_blend(
	real_point3d const *a,
	real_point3d const *b,
	real t,
	real_point3d *result)
{
	real_vector3d from, to, direction;
	real from_length, to_length, length;

	from.i = a->x;
	from.j = a->y;
	from.k = a->z;
	to.i = b->x;
	to.j = b->y;
	to.k = b->z;
	from_length = vector_length(&from);
	to_length = vector_length(&to);
	if (!(from_length > 1e-4f && to_length > 1e-4f))
	{
		point_lerp(a, b, t, result);
		return;
	}
	from.i /= from_length;
	from.j /= from_length;
	from.k /= from_length;
	to.i /= to_length;
	to.j /= to_length;
	to.k /= to_length;
	/* (turned near half round: no one way to turn it) */
	if (!(from.i * to.i + from.j * to.j + from.k * to.k > -0.9f))
	{
		point_lerp(a, b, t, result);
		return;
	}
	vector_nlerp(&from, &to, t, &direction);
	length = lerp(from_length, to_length, t);
	result->x = direction.i * length;
	result->y = direction.j * length;
	result->z = direction.k * length;
}

/* a node relative to its parent (FALSE: the parent is scaled or mirrored,
or the node is: no rotation to blend) */
static boolean matrix_from_parent(
	real_matrix4x3 const *parent,
	struct interpolation_rotation const *parent_rotation,
	real_matrix4x3 const *node,
	real_matrix4x3 *local,
	struct interpolation_rotation *local_rotation)
{
	real_matrix4x3 inverse;

	local_rotation->is_rotation = FALSE;
	if (!parent_rotation->is_rotation)
		return FALSE;
	matrix4x3_inverse(parent, &inverse);
	matrix4x3_multiply(&inverse, node, local);
	rotation_from_matrix(local, local_rotation);
	return local_rotation->is_rotation;
}

/* each node's parent in a body's model (NONE: none, or one not before it:
blended on its own), the object's definition's; NULL for an object that is
not a biped */
static short const *interpolation_body_parents(
	long object_index,
	short node_count)
{
	struct object_datum *object = object_get(object_index);
	struct object_definition *definition;
	struct model const *model;
	short node_index;

	if (object->object.type != _object_type_biped)
		return NULL;
	if (body_parents_definition == object->definition_index && body_parents_count == node_count)
		return body_parents;
	definition = object_definition_get(object->definition_index);
	if (!definition || definition->object.model.index == NONE)
		return NULL;
	model = model_definition_get(definition->object.model.index);
	if (!model || model->nodes.count < node_count)
		return NULL;
	for (node_index = 0; node_index < node_count; node_index++)
	{
		short parent = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct model_node)->parent_node_index;

		body_parents[node_index] = parent >= 0 && parent < node_index ? parent : NONE;
	}
	body_parents_definition = object->definition_index;
	body_parents_count = node_count;
	return body_parents;
}

/* the vector's parts' sum, large enough to be a correction (so written that
one not a number is none) */
static boolean correction_significant(real_vector3d const *correction)
{
	return fabs(correction->i) + fabs(correction->j) + fabs(correction->k) >= CORRECTION_NEGLIGIBLE;
}

/* a correction a tick on: what was drawn fades, what came since is drawn
whole from now on, fading from the next */
static void correction_advance(real_vector3d *correction, real_vector3d *pending)
{
	correction->i = correction->i * CORRECTION_DECAY + pending->i;
	correction->j = correction->j * CORRECTION_DECAY + pending->j;
	correction->k = correction->k * CORRECTION_DECAY + pending->k;
	*pending = *global_zero_vector3d;
	if (!correction_significant(correction))
		*correction = *global_zero_vector3d;
}

/* a correction as drawn this frame: fading through the tick as it does tick
to tick, and those since the tick whole */
static void correction_drawn(real_vector3d const *correction, real_vector3d const *pending, real_vector3d *drawn)
{
	real fade = lerp(1.0f, CORRECTION_DECAY, interpolation_fraction);

	drawn->i = correction->i * fade + pending->i;
	drawn->j = correction->j * fade + pending->j;
	drawn->k = correction->k * fade + pending->k;
}

/* a correction added (offset): all of it dropped when the sum is too large
to glide (or not a number) */
static void correction_add(real_vector3d *correction, real_vector3d *pending, real_vector3d const *offset)
{
	real i, j, k;

	pending->i += offset->i;
	pending->j += offset->j;
	pending->k += offset->k;
	i = correction->i + pending->i;
	j = correction->j + pending->j;
	k = correction->k + pending->k;
	if (!(i * i + j * j + k * k <= CORRECTION_MAXIMUM * CORRECTION_MAXIMUM))
	{
		*correction = *global_zero_vector3d;
		*pending = *global_zero_vector3d;
	}
}

static real distance_squared(real_point3d const *a, real_point3d const *b)
{
	real x = a->x - b->x, y = a->y - b->y, z = a->z - b->z;

	return x * x + y * y + z * z;
}

/* ---------- ticks */

void render_interpolation_tick(void)
{
	struct object_iterator iterator;
	struct object_datum *object;
	long previous_tick = interpolation_tick++;

	if (!halo_interpolation_enabled())
		return;
	/* the cameras' corrections a tick on, as the objects' (below) */
	{
		short local_player_index;

		for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
		{
			struct interpolated_camera *camera = &interpolated_cameras[local_player_index];

			if (camera->valid)
				correction_advance(&camera->correction, &camera->correction_pending);
		}
	}
#ifdef HALO_CONSOLE_VIEW_INTERPOLATION
	/* (no object's snapshots: they are drawn as the tick left them) */
	(void)iterator;
	(void)object;
	(void)previous_tick;
	return;
#else
	if (!interpolated_objects)
	{
		long index;

		interpolated_objects = calloc(MAXIMUM_INTERPOLATED_OBJECTS, sizeof(*interpolated_objects));
		if (!interpolated_objects)
			return;
		for (index = 0; index < MAXIMUM_INTERPOLATED_OBJECTS; index++)
			interpolated_objects[index].object_index = NONE;
	}

	object_iterator_new(&iterator, _object_mask_all, 0);
	while ((object = (struct object_datum *)object_iterator_next(&iterator)) != NULL)
	{
		long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(iterator.index);
		struct interpolated_object *record;
		short node_count = (short)(object->object.node_matrices.size / (short)sizeof(real_matrix4x3));
		boolean continuing;

		if (absolute_index >= MAXIMUM_INTERPOLATED_OBJECTS)
			continue;
		record = &interpolated_objects[absolute_index];
		if (node_count <= 0 || node_count > MAXIMUM_INTERPOLATED_NODES)
		{
			record->object_index = NONE;
			continue;
		}
		if (record->node_capacity < node_count)
		{
			real_matrix4x3 *nodes = realloc(record->nodes, 3 * node_count * sizeof(real_matrix4x3));
			struct interpolation_rotation *rotations;

			if (!nodes)
			{
				record->object_index = NONE;
				continue;
			}
			record->nodes = nodes;
			rotations = realloc(record->rotations, 2 * node_count * sizeof(struct interpolation_rotation));
			if (!rotations)
			{
				record->object_index = NONE;
				continue;
			}
			record->rotations = rotations;
			{
				real_matrix4x3 *locals = realloc(record->locals, 2 * node_count * sizeof(real_matrix4x3));

				if (!locals)
				{
					record->object_index = NONE;
					continue;
				}
				record->locals = locals;
				rotations = realloc(record->local_rotations, 2 * node_count * sizeof(struct interpolation_rotation));
				if (!rotations)
				{
					record->object_index = NONE;
					continue;
				}
				record->local_rotations = rotations;
			}
			{
				real *node_moves = realloc(record->node_moves, 2 * node_count * sizeof(real));

				if (!node_moves)
				{
					record->object_index = NONE;
					continue;
				}
				record->node_moves = node_moves;
			}
			record->node_capacity = node_count;
			record->object_index = NONE; /* the old snapshots moved */
		}
		continuing = record->object_index == iterator.index &&
			record->node_count == node_count &&
			record->tick == previous_tick;
		if (continuing)
		{
			record->latest ^= 1;
			correction_advance(&record->correction, &record->correction_pending);
		}
		else
		{
			record->correction = *global_zero_vector3d;
			record->correction_pending = *global_zero_vector3d;
			record->node_moves_tick[0] = NONE;
			record->node_moves_tick[1] = NONE;
		}
		memcpy(
			record->nodes + record->latest * record->node_capacity,
			object_get_node_matrices(iterator.index),
			node_count * sizeof(real_matrix4x3));
#ifdef HALO_PORT_RAGDOLLS
		/* (a dead body's ragdoll: its pose drawn, blended as any, the
		game's kept: ragdolls.c) */
		ragdolls_pose(iterator.index, record->nodes + record->latest * record->node_capacity, node_count); HALO2({ boolean ragdolls_props_pose_override(long, real_matrix4x3 *, short); /* port: a Halo 2 level's swinging prop's pose (ragdolls_props.c) */ ragdolls_props_pose_override(iterator.index, record->nodes + record->latest * record->node_capacity, node_count); })
#endif
#ifndef HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
		memcpy(
			record->function_values[record->latest],
			object->object.outgoing_function_values,
			sizeof(record->function_values[0]));
		memcpy(
			record->change_colors[record->latest],
			object->object.outgoing_change_colors,
			sizeof(record->change_colors[0]));
		record->camouflage[record->latest][0] = 0.0f;
		record->camouflage[record->latest][1] = 0.0f;
		if (TEST_FLAG(_object_mask_unit, object->object.type))
		{
			struct unit_datum const *unit = (struct unit_datum const *)object;

			record->camouflage[record->latest][0] = unit->unit.active_camouflage;
			record->camouflage[record->latest][1] = unit->unit.active_camouflage_super_amount;
		}
#endif
		record->rotations_valid[record->latest] = FALSE;
		record->object_index = iterator.index;
		record->node_count = node_count;
		record->tick = interpolation_tick;
		record->has_previous = continuing;
		record->blended_frame = NONE;
#ifndef HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
		record->functions_blended_frame = NONE;
#endif
	}
#endif
}

/* a new map (game.c): its objects take the indices of the last one's, and
nothing of theirs is drawn from */
void render_interpolation_reset(void)
{
	long index;

	if (interpolated_objects)
	{
		for (index = 0; index < MAXIMUM_INTERPOLATED_OBJECTS; index++)
			interpolated_objects[index].object_index = NONE;
	}
	memset(interpolated_cameras, 0, sizeof(interpolated_cameras));
	/* (another map's tags) */
	body_parents_definition = NONE;
	memset(camera_cuts_pending, 0, sizeof(camera_cuts_pending));
	memset(first_person_cuts_pending, 0, sizeof(first_person_cuts_pending));
	{
		short local_player_index;

		for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
			first_person_cut_ticks[local_player_index] = NONE;
	}
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
	/* (the flashlights followed are the last map's, their lights' indices
	another map's lights now) */
	smoothed_flashlights_ready = FALSE;
#endif
#ifndef HALO_CONSOLE_NO_PARTICLE_STREAMS
	/* (the particles held back are the last map's) */
	later_particle_count = 0;
#endif
	for (index = 0; index < MAXIMUM_LOCAL_PLAYERS; index++)
	{
		interpolated_first_person[index].node_count = 0;
		interpolated_first_person[index].has_previous = FALSE;
	}
}

/* ---------- frames */

void render_interpolation_frame_begin(void)
{
#ifdef HALO_PORT_RAGDOLLS
	/* (the dead bodies drawn as their ragdolls lie: ragdolls.c) */
	frame_ragdolls = ragdolls_frame_begin();
#endif
	interpolation_rendering = halo_interpolation_enabled();
	interpolation_frame++;
	interpolation_fraction = game_time_get_tick_fraction();
#ifdef HALO_CONSOLE_VIEW_INTERPOLATION
	/* The view eases into each tick over the frame before the next: at 60
	frames a second, half way on the frame of the tick and there on the frame
	between. At one frame a tick (the pacer stepped down to 30 for a heavy
	scene) every frame is the tick's own, and is drawn where the tick is,
	nothing behind. (A frame between ticks is half a tick into the next.) */
	if (interpolation_fraction > 0.25f)
		view_between_tick = interpolation_tick;
	interpolation_fraction = interpolation_tick - view_between_tick <= 1 ?
		MIN(interpolation_fraction + 0.5f, 1.0f) :
		1.0f;
#endif
}

void render_interpolation_frame_end(void)
{
#ifdef HALO_PORT_RAGDOLLS
	ragdolls_frame_end();
	frame_ragdolls = FALSE;
#endif
	interpolation_rendering = FALSE;
}

/* whether the frame drawn is between ticks (display.interpolation) */
boolean render_interpolation_drawing(void)
{
	return interpolation_rendering;
}

real render_interpolation_fraction(void)
{
	return interpolation_rendering ? interpolation_fraction : 1.0f;
}

real_matrix4x3 *render_interpolation_object_node_matrices(long object_index)
{
	struct interpolated_object *record;
	long absolute_index;

#ifdef HALO_PORT_RAGDOLLS
	/* (a dead body's ragdoll, drawn as it lies: while a frame is drawn,
	whether the frames are between ticks or not; ragdolls.c. With no
	ragdoll kept, as before ragdolls) */
	if (frame_ragdolls && object_index != NONE && !lua_scripting_object_posed(object_index))
	{
		real_matrix4x3 *ragdoll = ragdolls_drawn_pose(object_index);

		if (ragdoll && !interpolation_rendering)
			return ragdoll;
		if (ragdoll && interpolated_objects)
		{
			absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
			record = absolute_index < MAXIMUM_INTERPOLATED_OBJECTS ? &interpolated_objects[absolute_index] : NULL;
			if (!record || record->object_index != object_index || record->tick != interpolation_tick ||
				!record->has_previous)
			{
				return ragdoll;
			}
		}
	}
#endif
	if (!interpolation_rendering || !interpolated_objects || object_index == NONE)
		return NULL;
	/* (a pose a mod's Lua script set this frame, drawn as it set it) */
	if (lua_scripting_object_posed(object_index))
		return NULL;
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	if (absolute_index >= MAXIMUM_INTERPOLATED_OBJECTS)
		return NULL;
	record = &interpolated_objects[absolute_index];
	if (record->object_index != object_index || record->tick != interpolation_tick || !record->has_previous)
		return NULL;
	if (record->blended_frame != interpolation_frame)
	{
		real_matrix4x3 const *previous = record->nodes + (record->latest ^ 1) * record->node_capacity;
		real_matrix4x3 const *latest = record->nodes + record->latest * record->node_capacity;
		real_matrix4x3 *blended = record->nodes + 2 * record->node_capacity;
		short node_index;
		/* (so written that a position not a number snaps) */
		boolean snap = !(distance_squared(&previous[0].position, &latest[0].position) <=
			OBJECT_SNAP_DISTANCE * OBJECT_SNAP_DISTANCE);

		/* A node moved further in the root's frame than a tick allows: the
		two snapshots are different poses, not one moving (so written that
		a position not a number snaps). A node that moved the tick before
		may move half as far again besides: a part an animation carries
		away from its root faster each tick (a30's lifepod, whose body drops
		from its root in the opening, the camera with it) was taken for a
		new pose each tick and drawn stepping from tick to tick at high
		frame rates, where a new pose moves a node at once from still or
		slower */
		if (!snap)
		{
			real *moves = record->node_moves + (interpolation_tick & 1) * record->node_capacity;
			real const *moves_before = record->node_moves + ((interpolation_tick - 1) & 1) * record->node_capacity;
			boolean steady = record->node_moves_tick[(interpolation_tick - 1) & 1] == interpolation_tick - 1;

			for (node_index = 1; node_index < record->node_count; node_index++)
			{
				real_point3d previous_local, latest_local;
				real moved;

				matrix4x3_inverse_transform_point(&previous[0], &previous[node_index].position, &previous_local);
				matrix4x3_inverse_transform_point(&latest[0], &latest[node_index].position, &latest_local);
				moved = (real)sqrt(distance_squared(&previous_local, &latest_local));
				if (!(moved <= NODE_SNAP_DISTANCE + (steady ? NODE_STEADY_GROWTH * moves_before[node_index] : 0.0f)))
					snap = TRUE;
				/* (no further than an object may move in a tick) */
				moves[node_index] = moved < OBJECT_SNAP_DISTANCE ? moved : OBJECT_SNAP_DISTANCE;
			}
			record->node_moves_tick[interpolation_tick & 1] = interpolation_tick;
		}
		if (!snap)
		{
			struct interpolation_rotation *previous_rotations =
				record->rotations + (record->latest ^ 1) * record->node_capacity;
			struct interpolation_rotation *latest_rotations =
				record->rotations + record->latest * record->node_capacity;
			short const *parents = interpolation_body_parents(record->object_index, record->node_count);
			/* (each node drawn with a rotation, not a basis blended as is:
			one its children can be put on) */
			boolean blended_rotation[MAXIMUM_INTERPOLATED_NODES];
			short snapshot;

			/* (each snapshot's rotations found once, not every frame: its
			nodes' positions may move with a correction, their rotations
			never; a body's nodes relative to their parents the same) */
			for (snapshot = 0; snapshot < 2; snapshot++)
			{
				if (!record->rotations_valid[snapshot])
				{
					real_matrix4x3 const *nodes = record->nodes + snapshot * record->node_capacity;
					struct interpolation_rotation *rotations = record->rotations + snapshot * record->node_capacity;

					for (node_index = 0; node_index < record->node_count; node_index++)
						rotation_from_matrix(&nodes[node_index], &rotations[node_index]);
					if (parents)
					{
						real_matrix4x3 *locals = record->locals + snapshot * record->node_capacity;
						struct interpolation_rotation *local_rotations =
							record->local_rotations + snapshot * record->node_capacity;

						for (node_index = 0; node_index < record->node_count; node_index++)
						{
							local_rotations[node_index].is_rotation = FALSE;
							if (parents[node_index] != NONE)
							{
								matrix_from_parent(&nodes[parents[node_index]], &rotations[parents[node_index]],
									&nodes[node_index], &locals[node_index], &local_rotations[node_index]);
							}
						}
					}
					record->rotations_valid[snapshot] = TRUE;
				}
			}
			for (node_index = 0; node_index < record->node_count; node_index++)
			{
				short parent = parents ? parents[node_index] : NONE;

				/* (a body's node, put on its parent as drawn: each bone keeps
				its length, where its two ends blended on their own let it
				shrink or stretch in a fast move, another player's melee:
				#1845) */
				if (parent != NONE && blended_rotation[parent])
				{
					short previous_snapshot = record->latest ^ 1;
					real_matrix4x3 const *previous_local = record->locals + previous_snapshot * record->node_capacity + node_index;
					real_matrix4x3 const *latest_local = record->locals + record->latest * record->node_capacity + node_index;
					struct interpolation_rotation const *previous_local_rotation =
						record->local_rotations + previous_snapshot * record->node_capacity + node_index;
					struct interpolation_rotation const *latest_local_rotation =
						record->local_rotations + record->latest * record->node_capacity + node_index;

					if (previous_local_rotation->is_rotation && latest_local_rotation->is_rotation)
					{
						real_matrix4x3 local;

						matrix_blend_rotations(previous_local, latest_local, previous_local_rotation,
							latest_local_rotation, interpolation_fraction, &local);
						translation_blend(&previous_local->position, &latest_local->position, interpolation_fraction,
							&local.position);
						matrix4x3_multiply(&blended[parent], &local, &blended[node_index]);
						blended_rotation[node_index] = TRUE;
						continue;
					}
				}
				matrix_blend_rotations(&previous[node_index], &latest[node_index], &previous_rotations[node_index],
					&latest_rotations[node_index], interpolation_fraction, &blended[node_index]);
				blended_rotation[node_index] = previous_rotations[node_index].is_rotation &&
					latest_rotations[node_index].is_rotation;
			}
		}
		if (snap)
			memcpy(blended, latest, record->node_count * sizeof(real_matrix4x3));
		if (correction_significant(&record->correction) || correction_significant(&record->correction_pending))
		{
			real_vector3d drawn;

			correction_drawn(&record->correction, &record->correction_pending, &drawn);
			for (node_index = 0; node_index < record->node_count; node_index++)
			{
				blended[node_index].position.x += drawn.i;
				blended[node_index].position.y += drawn.j;
				blended[node_index].position.z += drawn.k;
			}
		}
		record->blended_frame = interpolation_frame;
	}
	return record->nodes + 2 * record->node_capacity;
}

#ifndef HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
/* a value between the last two ticks', or the latest when it changed more
than a sweep (so written that a value not a number snaps) */
static real interpolation_value(real previous, real latest)
{
	return fabsf(latest - previous) <= FUNCTION_SNAP_CHANGE ?
		lerp(previous, latest, interpolation_fraction) :
		latest;
}

/* the object's record with its function values, change colors and
camouflage blended for this frame; NULL when it is drawn as the tick left
it (interpolation off, no earlier tick) */
static struct interpolated_object *interpolation_object_values(long object_index)
{
	struct interpolated_object *record;
	long absolute_index;

	if (!interpolation_rendering || !interpolated_objects || object_index == NONE)
		return NULL;
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	if (absolute_index >= MAXIMUM_INTERPOLATED_OBJECTS)
		return NULL;
	record = &interpolated_objects[absolute_index];
	if (record->object_index != object_index || record->tick != interpolation_tick || !record->has_previous)
		return NULL;
	if (record->functions_blended_frame != interpolation_frame)
	{
		short previous = record->latest ^ 1;
		short latest = record->latest;
		short index;

		for (index = 0; index < NUMBER_OF_OUTGOING_OBJECT_FUNCTIONS; index++)
		{
			record->blended_function_values[index] = interpolation_value(
				record->function_values[previous][index], record->function_values[latest][index]);
		}
		for (index = 0; index < NUMBER_OF_OBJECT_CHANGE_COLORS; index++)
		{
			real_rgb_color const *a = &record->change_colors[previous][index];
			real_rgb_color const *b = &record->change_colors[latest][index];
			real_rgb_color *blended = &record->blended_change_colors[index];

			blended->red = interpolation_value(a->red, b->red);
			blended->green = interpolation_value(a->green, b->green);
			blended->blue = interpolation_value(a->blue, b->blue);
		}
		/* (camouflage fades in and out over a second or more; turned on
		at once by a cheat or a script, it fades in over the one tick) */
		for (index = 0; index < 2; index++)
		{
			record->blended_camouflage[index] = lerp(record->camouflage[previous][index],
				record->camouflage[latest][index], interpolation_fraction);
		}
		record->functions_blended_frame = interpolation_frame;
	}
	return record;
}
#endif

/* the object's outgoing functions as drawn: between the last two ticks,
as its pose. Functions are sampled once a tick, so a glow or light pulsing
with one stepped at 30 Hz however fast the frames came. (NULL, the values
of the tick, on a console: HALO_CONSOLE_NO_SMOOTH_FUNCTIONS) */
real *render_interpolation_object_function_values(long object_index)
{
#ifdef HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
	(void)object_index;
	return NULL;
#else
	struct interpolated_object *record = interpolation_object_values(object_index);

	return record ? record->blended_function_values : NULL;
#endif
}

/* ... its change colors, the same way (NULL: the tick's) */
real_rgb_color *render_interpolation_object_change_colors(long object_index)
{
#ifdef HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
	(void)object_index;
	return NULL;
#else
	struct interpolated_object *record = interpolation_object_values(object_index);

	return record ? record->blended_change_colors : NULL;
#endif
}

/* ... and a unit's active camouflage and its super amount; FALSE: the
tick's */
boolean render_interpolation_unit_camouflage(long unit_index, real *amount, real *super_amount)
{
#ifdef HALO_CONSOLE_NO_SMOOTH_FUNCTIONS
	(void)unit_index;
	(void)amount;
	(void)super_amount;
	return FALSE;
#else
	struct interpolated_object *record = interpolation_object_values(unit_index);

	if (!record)
		return FALSE;
	*amount = record->blended_camouflage[0];
	*super_amount = record->blended_camouflage[1];
	return TRUE;
#endif
}

/* a point carried by the object's root node (its bounding sphere's center,
where a nav point sits over it), moved from where the last tick left the
object to where it is drawn this frame. Left as it is when the object is
drawn as the tick left it (interpolation off, a snap, no earlier pose). */
void render_interpolation_object_point(long object_index, real_point3d *point)
{
	real_matrix4x3 const *drawn = render_interpolation_object_node_matrices(object_index);
	real_matrix4x3 const *nodes;
	real_point3d local;

	if (!drawn)
		return;
	/* (as of the last tick: object_get_node_matrices gives the drawn pose
	while a frame is drawn) */
	nodes = (real_matrix4x3 const *)object_header_block_get(object_index, &object_get(object_index)->object.node_matrices);
	matrix4x3_inverse_transform_point(&nodes[0], point, &local);
	matrix4x3_transform_point(&drawn[0], &local, point);
}

/* ---------- flashlights */

/* Another player's flashlight in a network game (lights_preprocess_scene),
its beam's direction as drawn. Their unit turns as their input comes in, the
host's from a client or the client's relayed by the host, and that comes a
tick late now and then, as the clocks and the network have it: the unit
stands still for a tick and turns twice as far the next. The pose blended
between the ticks shows that as a hitch, small on the model, but the beam
swings it across the walls, a tick's stop and a jump every few ticks while
they look around. The beam follows where their unit points it a little
behind (two thirds of the way in a tick, SMOOTHED_FLASHLIGHT_TICKS), which
evens those out. Only the beam drawn: the light the game keeps, its unit and
what the netcode sends are as they were. This machine's own players' lights,
and every light in a game on this machine alone or a saved film, are left
as they are. */
void render_interpolation_flashlight(
	long light_index,
	long unit_index,
	real_vector3d *forward,
	real_vector3d *up)
{
#ifdef HALO_CONSOLE_VIEW_INTERPOLATION
	(void)light_index;
	(void)unit_index;
	(void)forward;
	(void)up;
#else
	struct smoothed_flashlight *smoothed = NULL;
	struct smoothed_flashlight *oldest = NULL;
	real elapsed;
	short index;

	if (!interpolation_rendering ||
		(game_connection() != _game_connection_network_client &&
			game_connection() != _game_connection_network_server) ||
		unit_get_local_player_index(unit_index) != NONE)
	{
		return;
	}
	if (!smoothed_flashlights_ready)
	{
		for (index = 0; index < SMOOTHED_FLASHLIGHT_COUNT; index++)
			smoothed_flashlights[index].light_index = NONE;
		smoothed_flashlights_ready = TRUE;
	}
	for (index = 0; index < SMOOTHED_FLASHLIGHT_COUNT && !smoothed; index++)
	{
		struct smoothed_flashlight *entry = &smoothed_flashlights[index];

		if (entry->light_index == light_index)
			smoothed = entry;
		else if (!oldest || entry->light_index == NONE ||
			(oldest->light_index != NONE && entry->tick < oldest->tick))
		{
			oldest = entry;
		}
	}
	elapsed = smoothed ?
		(real)(interpolation_tick - smoothed->tick) + interpolation_fraction - smoothed->fraction :
		0.0f;
	/* (a light new here, one not drawn for a while, a clock gone back, a
	turn no one makes between two frames: from where it points now; so
	written that a direction not a number starts again too) */
	if (!smoothed || !(elapsed >= 0.0f) || elapsed > (real)SMOOTHED_FLASHLIGHT_FORGET_TICKS ||
		!(smoothed->forward.i * forward->i + smoothed->forward.j * forward->j + smoothed->forward.k * forward->k >=
			SMOOTHED_FLASHLIGHT_SNAP_COSINE))
	{
		if (!smoothed)
			smoothed = oldest;
		smoothed->light_index = light_index;
		smoothed->forward = *forward;
		smoothed->up = *up;
	}
	else if (elapsed > 0.0f)
	{
		real along = 1.0f - (real)exp(-elapsed / SMOOTHED_FLASHLIGHT_TICKS);
		real square;

		vector_nlerp(&smoothed->forward, forward, along, &smoothed->forward);
		vector_nlerp(&smoothed->up, up, along, &smoothed->up);
		/* (up kept square to forward) */
		square = smoothed->up.i * smoothed->forward.i + smoothed->up.j * smoothed->forward.j +
			smoothed->up.k * smoothed->forward.k;
		smoothed->up.i -= smoothed->forward.i * square;
		smoothed->up.j -= smoothed->forward.j * square;
		smoothed->up.k -= smoothed->forward.k * square;
		if (vector_length(&smoothed->up) > 1e-3f)
		{
			real length = vector_length(&smoothed->up);

			smoothed->up.i /= length;
			smoothed->up.j /= length;
			smoothed->up.k /= length;
		}
		else
			smoothed->up = *up;
	}
	smoothed->tick = interpolation_tick;
	smoothed->fraction = interpolation_fraction;
	*forward = smoothed->forward;
	*up = smoothed->up;
#endif
}

/* ---------- corrections */

/* the object (and what it carries) moved by the netcode from where it was,
offset from where it is now: drawn from there, gliding */
void render_interpolation_correct_object(long object_index, real_vector3d const *offset)
{
	struct object_datum *object;
	long child_index;
	long absolute_index;

	/* (so written that an offset not a number is none) */
	if (!interpolated_objects || object_index == NONE ||
		!(offset->i * offset->i + offset->j * offset->j + offset->k * offset->k <= OBJECT_SNAP_DISTANCE * OBJECT_SNAP_DISTANCE))
	{
		return;
	}
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	if (absolute_index < MAXIMUM_INTERPOLATED_OBJECTS &&
		interpolated_objects[absolute_index].object_index == object_index)
	{
		struct interpolated_object *record = &interpolated_objects[absolute_index];
		short snapshot;
		short node_index;

		/* the snapshots where it would have been, the difference drawn */
		for (snapshot = 0; snapshot < 2; snapshot++)
		{
			real_matrix4x3 *nodes = record->nodes + snapshot * record->node_capacity;

			for (node_index = 0; node_index < record->node_count; node_index++)
			{
				nodes[node_index].position.x -= offset->i;
				nodes[node_index].position.y -= offset->j;
				nodes[node_index].position.z -= offset->k;
			}
		}
		correction_add(&record->correction, &record->correction_pending, offset);
		record->blended_frame = NONE;
	}
	/* a local player's unit (by itself, or with what it rides): its
	first-person view, which the observer poses from it, glides with it */
	{
		short local_player_index;

		for (local_player_index = 0; local_player_index < MAXIMUM_LOCAL_PLAYERS; local_player_index++)
		{
			struct interpolated_camera *camera = &interpolated_cameras[local_player_index];

			if (!camera->valid || player_control_get_unit_index(local_player_index) != object_index)
				continue;
			camera->previous.position.x -= offset->i;
			camera->previous.position.y -= offset->j;
			camera->previous.position.z -= offset->k;
			camera->latest.position.x -= offset->i;
			camera->latest.position.y -= offset->j;
			camera->latest.position.z -= offset->k;
			camera->before.position.x -= offset->i;
			camera->before.position.y -= offset->j;
			camera->before.position.z -= offset->k;
			correction_add(&camera->correction, &camera->correction_pending, offset);
		}
	}
	object = object_get(object_index);
	for (child_index = object->object.first_child_object_index; child_index != NONE;
		child_index = object_get(child_index)->object.next_object_index)
	{
		render_interpolation_correct_object(child_index, offset);
	}
}

/* ---------- camera */

static struct observer_result direct_cameras[MAXIMUM_LOCAL_PLAYERS];
/* the frame each local player's view was last turned to where they aim
(render_interpolation_direct_camera), and the view it was turned from */
static long direct_camera_frames[MAXIMUM_LOCAL_PLAYERS];
static struct observer_result direct_camera_from[MAXIMUM_LOCAL_PLAYERS];

static struct observer_result const *render_interpolation_blended_camera(
	short local_player_index,
	struct observer_result const *observer);

/* A first-person view is posed from the player's facing, which the input
turns every frame (player_control.c), but the observer keeps it as of the
last tick and the blend above draws it a tick later still. On foot, the view
points where the player aims now (display.direct_camera). In a vehicle's
seat or a cinematic the view is the seat's or the script's: left as it is.
Android's touch look and controllers turn it the same way. */
static struct observer_result const *render_interpolation_direct_camera(
	short local_player_index,
	struct observer_result const *observer)
{
	static int enabled;
	static unsigned long read_at = (unsigned long)-1;
	struct observer_result *direct;
	long unit_index;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		enabled = config_boolean("display.direct_camera");
	}
#ifdef HALO_CONSOLE_VIEW_INTERPOLATION
	/* (a console at one frame a tick turns the view as the Xbox did, from
	the tick's facing) */
	if (!interpolation_rendering)
		return observer;
#endif
	if (!enabled || !observer ||
		director_get_perspective(local_player_index) != _director_perspective_first_person ||
		director_inhibited_facing(local_player_index) ||
		cinematic_in_progress())
	{
		return observer;
	}
	unit_index = player_control_get_unit_index(local_player_index);
	if (unit_index == NONE || object_get(unit_index)->object.parent_object_index != NONE)
		return observer;

	direct = &direct_cameras[local_player_index];
	*direct = *observer;
	player_control_get_facing_direction(local_player_index, &direct->forward);
	observer_up_from_forward(&direct->forward, &direct->up);
	direct_camera_from[local_player_index] = *observer;
	direct_camera_frames[local_player_index] = interpolation_frame;
	return direct;
}

/* a vector given in the from view's axes (forward, left, up), put in the to
view's */
static void view_turn_vector(
	struct observer_result const *from,
	struct observer_result const *to,
	real_vector3d *vector)
{
	real_vector3d from_left, to_left;
	real along_forward, along_left, along_up;

	from_left.i = from->up.j * from->forward.k - from->up.k * from->forward.j;
	from_left.j = from->up.k * from->forward.i - from->up.i * from->forward.k;
	from_left.k = from->up.i * from->forward.j - from->up.j * from->forward.i;
	to_left.i = to->up.j * to->forward.k - to->up.k * to->forward.j;
	to_left.j = to->up.k * to->forward.i - to->up.i * to->forward.k;
	to_left.k = to->up.i * to->forward.j - to->up.j * to->forward.i;
	along_forward = vector->i * from->forward.i + vector->j * from->forward.j + vector->k * from->forward.k;
	along_left = vector->i * from_left.i + vector->j * from_left.j + vector->k * from_left.k;
	along_up = vector->i * from->up.i + vector->j * from->up.j + vector->k * from->up.k;
	vector->i = along_forward * to->forward.i + along_left * to_left.i + along_up * to->up.i;
	vector->j = along_forward * to->forward.j + along_left * to_left.j + along_up * to->up.j;
	vector->k = along_forward * to->forward.k + along_left * to_left.k + along_up * to->up.k;
}

/* A local player's own flashlight that no first-person weapon carries
(empty-handed, or holding a flag or the oddball, which have no flashlight
marker: first_person_weapon_center_flashlight) is on their unit's head as
drawn, a tick behind, while the view turns with the mouse every frame
(display.direct_camera). Between the ticks the beam fell behind the view and
caught up again at each tick, so it shook on the screen as they looked
around. It is turned with the view: where it was against the view the unit
is drawn with, it is against the view drawn (lights_preprocess_scene). Left
as it is when the view isn't turned so (a vehicle, a cinematic, third
person, interpolation off) and on a console that only smooths the view. */
void render_interpolation_view_turn(
	long unit_index,
	real_point3d *position,
	real_vector3d *forward,
	real_vector3d *up)
{
#ifdef HALO_CONSOLE_VIEW_INTERPOLATION
	/* (a console that only smooths the view: its view between the ticks is
	the eased one, not the unit's as drawn, and the beam stays as retail
	had it) */
	(void)unit_index;
	(void)position;
	(void)forward;
	(void)up;
#else
	short local_player_index;
	struct observer_result const *from;
	struct observer_result const *to;
	real_vector3d offset;

	if (!interpolation_rendering || unit_index == NONE)
		return;
	local_player_index = unit_get_local_player_index(unit_index);
	if (local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS ||
		direct_camera_frames[local_player_index] != interpolation_frame)
	{
		return;
	}
	from = &direct_camera_from[local_player_index];
	to = &direct_cameras[local_player_index];
	offset.i = position->x - from->position.x;
	offset.j = position->y - from->position.y;
	offset.k = position->z - from->position.z;
	view_turn_vector(from, to, &offset);
	position->x = to->position.x + offset.i;
	position->y = to->position.y + offset.j;
	position->z = to->position.z + offset.k;
	view_turn_vector(from, to, forward);
	view_turn_vector(from, to, up);
#endif
}

struct observer_result const *render_interpolation_camera(
	short local_player_index,
	struct observer_result const *observer)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS)
		return observer;
	return render_interpolation_direct_camera(local_player_index,
		render_interpolation_blended_camera(local_player_index, observer));
}

/* between two of the observer's results: the position, the axes (up kept
square to forward) and the field of view */
static void observer_blend(
	struct observer_result const *a,
	struct observer_result const *b,
	real t,
	struct observer_result *result)
{
	real along, length;

	*result = *b;
	point_lerp(&a->position, &b->position, t, &result->position);
	vector_nlerp(&a->forward, &b->forward, t, &result->forward);
	vector_nlerp(&a->up, &b->up, t, &result->up);
	along = result->up.i * result->forward.i + result->up.j * result->forward.j + result->up.k * result->forward.k;
	result->up.i -= result->forward.i * along;
	result->up.j -= result->forward.j * along;
	result->up.k -= result->forward.k * along;
	length = vector_length(&result->up);
	if (length > 1e-6f)
	{
		result->up.i /= length;
		result->up.j /= length;
		result->up.k /= length;
	}
	else
	{
		result->up = b->up;
	}
	result->field_of_view = lerp(a->field_of_view, b->field_of_view, t);
}

/* A cut a script's camera command makes (camera_scripting.c,
scripted_camera_mark_cut): a camera point set with no transition, a camera
animation started, the scripted camera turned on or off or put in a unit's
eyes, each with no transition still running. The camera is not blended
across it, however near the two shots are: a cut to a shot a world unit
away, or a quarter turn round, was drawn as a quick whip (the a10 opening
has four). Taken by the local player's camera at its next snapshot. */
/* a local player's first-person weapon cut to an animation with no blend
(first_person_weapon_set_state: melee, ready, overheated): the frames of the
tick it started in draw its pose as it is; another player's isn't touched */
void render_interpolation_first_person_cut(
	short local_player_index)
{
	if (local_player_index >= 0 && local_player_index < MAXIMUM_LOCAL_PLAYERS)
		first_person_cuts_pending[local_player_index] = TRUE;
}

void render_interpolation_camera_cut(
	short local_player_index)
{
	if (local_player_index >= 0 && local_player_index < MAXIMUM_LOCAL_PLAYERS)
		camera_cuts_pending[local_player_index] = TRUE;
}

/* a cut between two of the observer's results (so written that a position
or direction not a number cuts) */
static boolean observer_cut(
	struct observer_result const *a,
	struct observer_result const *b)
{
	return !(distance_squared(&a->position, &b->position) <= CAMERA_CUT_DISTANCE * CAMERA_CUT_DISTANCE) ||
		!(a->forward.i * b->forward.i + a->forward.j * b->forward.j + a->forward.k * b->forward.k >= CAMERA_CUT_COSINE);
}

#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
/* Two snapshots whose times can be told apart: each taken while the clock
ran (a paused or stopped clock gives a whole tick, 1.0, at every frame) and
far enough apart. Written so a fraction or a gap not a number fails. */
static boolean camera_snapshot_times_usable(
	real previous_fraction,
	real latest_fraction,
	real apart,
	real least_apart)
{
	return previous_fraction < 1.0f && latest_fraction < 1.0f && apart > least_apart;
}

/* how far from the previous snapshot to the latest the camera is drawn at
the fraction t, by the times the snapshots were taken (the timed blend in
render_interpolation_blended_camera); by the fraction alone when their times
can't be told apart, so the camera never stops for a tick after a pause and
is never drawn at a division by nothing */
static real camera_timed_fraction(
	real t,
	real previous_fraction,
	real latest_fraction)
{
	real apart = 1.0f + latest_fraction - previous_fraction;

	if (!camera_snapshot_times_usable(previous_fraction, latest_fraction, apart, 0.05f))
	{
		return t;
	}
	return PIN((t - previous_fraction) / apart, -0.5f, 1.0f);
}

/* after a long frame (ticks since the last snapshot), how far from the
last snapshot to the latest the camera stood a tick before the latest */
static real camera_long_frame_along(
	real ticks,
	real previous_fraction,
	real latest_fraction)
{
	real apart = ticks + latest_fraction - previous_fraction;

	if (!camera_snapshot_times_usable(previous_fraction, latest_fraction, apart, 1.0f))
	{
		return (ticks - 1.0f) / ticks;
	}
	return (apart - 1.0f) / apart;
}

/* A view that moves in the frames' time, not the ticks': a scripted camera
(a cutscene's camera point and its transition, a camera animation, the dead
camera), which the director and the observer move once a frame by the
frame's time, so that the observer as a frame leaves it is where the camera
is at that frame's moment. Not a scripted first-person camera, which looks
from its unit as the tick left it, as the player's own view does. Its
snapshots are kept with their times, and the view is drawn where they place
it a tick before the frame's moment, as the objects are drawn; a moment
before the previous snapshot (taken late in its tick) is drawn between it
and the one before, not run back past it */
static boolean render_interpolation_camera_timed(short local_player_index)
{
	long relative_object_index;

	if (director_get_perspective(local_player_index) != _director_perspective_scripted)
		return FALSE;
	relative_object_index = scripted_camera_object_relative_to();
	return relative_object_index == NONE || !scripted_camera_object_is_first_person_camera(relative_object_index);
}

/* A cut between two snapshots of a timed view, taken at their times
(ticks). Its snapshots are as far apart as the frames that took them, a
tick or more, and a cutscene's fast camera (d40's flight after the
Longsword, c40's) moves nearly the distance of a cut in a tick, or further:
judged as the player's views are, two snapshots a little more than a tick
apart were a cut, drawn from the latest, a tick ahead of the world, and the
next not, so the camera jumped ahead a tick's flight and back at random
ticks uncapped, and after any long frame. It is a cut if it turned as far
as a cut does; or if it moved further than a cut's distance a tick and,
from the snapshot before (earlier, when no cut came between them), further
than a cut's distance from where its last move carried on would have put
it, or, with no such move to carry on (the first after a cut), further
than the view's last speed takes it besides: a camera set to another point,
or a cut from a moving camera, is still one, and a fast camera's first move
after a cut is not. (So written that a position not a number cuts.) */
static boolean observer_timed_cut(
	struct observer_result const *earlier,
	double earlier_time,
	real speed,
	struct observer_result const *a,
	double a_time,
	struct observer_result const *b,
	double b_time)
{
	double apart = b_time - a_time;
	real ticks = (real)(apart > 1.0 ? apart : 1.0);
	real reach = CAMERA_CUT_DISTANCE * ticks;
	real_point3d expected;
	real carried;

	if (!(a->forward.i * b->forward.i + a->forward.j * b->forward.j + a->forward.k * b->forward.k >= CAMERA_CUT_COSINE))
		return TRUE;
	if (distance_squared(&a->position, &b->position) <= reach * reach)
		return FALSE;
	if (!earlier || !(a_time > earlier_time))
	{
		reach += speed * ticks;
		return !(distance_squared(&a->position, &b->position) <= reach * reach);
	}
	carried = (real)(apart / (a_time - earlier_time));
	expected.x = a->position.x + (a->position.x - earlier->position.x) * carried;
	expected.y = a->position.y + (a->position.y - earlier->position.y) * carried;
	expected.z = a->position.z + (a->position.z - earlier->position.z) * carried;
	return !(distance_squared(&expected, &b->position) <= CAMERA_CUT_DISTANCE * CAMERA_CUT_DISTANCE);
}

/* (render_interpolation_blended_camera) a timed view a tick before the
frame's moment, now, between the two snapshots taken either side of it: the
last two, or (the previous one taken later in its tick than the frame) the
two before. After a cut between those two, the shot cut from as the last
frame drew it (render_interpolation_timed_cut_held), the world not yet at
the cut; else (a change of perspective) the shot cut to, carried back along
its first move to the moment drawn, no further back than a tick, nor than
the snapshot before the cut: not held still until the moment drawn reaches
it */
static void render_interpolation_timed_blend(
	struct interpolated_camera *camera,
	double now)
{
	double drawn_time = now - 1.0;
	struct observer_result const *from = &camera->previous;
	struct observer_result const *to = &camera->latest;
	double from_time = camera->previous_time;
	double to_time = camera->latest_time;
	real t;

	if (drawn_time < from_time && camera->has_before)
	{
		if (camera->cut_to_previous && camera->holds_cut_from)
		{
			camera->blended = camera->cut_from;
			return;
		}
		if (camera->cut_to_previous)
		{
			double back_to = drawn_time > camera->before_time ? drawn_time : camera->before_time;

			if (back_to < camera->previous_time - 1.0)
				back_to = camera->previous_time - 1.0;
			camera->blended = camera->previous;
			if (camera->latest_time > camera->previous_time)
			{
				observer_blend(&camera->previous, &camera->latest,
					(real)((back_to - camera->previous_time) / (camera->latest_time - camera->previous_time)),
					&camera->blended);
			}
			return;
		}
		from = &camera->before;
		to = &camera->previous;
		from_time = camera->before_time;
		to_time = camera->previous_time;
	}
	t = to_time > from_time ? (real)((drawn_time - from_time) / (to_time - from_time)) : 1.0f;
	/* (so written that a part not a number is none) */
	if (!(t > 0.0f))
		t = 0.0f;
	else if (t > 1.0f)
		t = 1.0f;
	observer_blend(from, to, t, &camera->blended);
}

/* (render_interpolation_blended_camera) a timed view the game just cut, a
tick before the frame's moment: the shot cut from, until the moment drawn
reaches the snapshot that took the cut. The world is drawn a tick behind,
so drawn from the latest snapshot the new shot showed the world as it was
before the cut for a tick (a cutscene's cut landed a tick early). The shot
cut from is carried on along its last move (from the snapshot before), no
further than a tick past its last snapshot, or held there with no move to
carry on. Not across a change of perspective (the player's own view into a
cutscene's first shot: the old view is the player's eyes, and the player's
body is drawn now): FALSE, drawn from the observer. */
static boolean render_interpolation_timed_cut_held(
	struct interpolated_camera *camera,
	double now)
{
	double drawn_time = now - 1.0;
	double along;

	if (camera->previous_perspective != camera->latest_perspective)
		return FALSE;
	/* (the moment drawn past the cut, later in the tick than the snapshot
	that took it: the shot cut to as that snapshot has it) */
	if (!(drawn_time < camera->latest_time))
	{
		camera->blended = camera->latest;
		return TRUE;
	}
	camera->blended = camera->previous;
	if (camera->has_before && !camera->cut_to_previous && camera->previous_time > camera->before_time)
	{
		double until = drawn_time < camera->previous_time + 1.0 ? drawn_time : camera->previous_time + 1.0;

		along = (until - camera->before_time) / (camera->previous_time - camera->before_time);
		/* (so written that a part not a number is none) */
		if (!(along > 0.0))
			along = 0.0;
		observer_blend(&camera->before, &camera->previous, (real)along, &camera->blended);
	}
	camera->cut_from = camera->blended;
	camera->holds_cut_from = TRUE;
	return TRUE;
}

/* A first-person view from a vehicle's seat (a Scorpion's riders, a
passenger's or a gunner's seat without a third-person camera) is posed from
the vehicle as each tick leaves it: where the seat's camera is, which way is
up, how far the seat lets the view turn (its yaw and pitch limits, held
against the vehicle) and how it levels the view as the vehicle tilts. Only
the player's own turning moves it between the ticks. Blended by the
snapshots' times like a view turned every frame, the part the vehicle moved
ran ahead one tick and fell back the next, so the view judders whenever the
frames don't divide a tick evenly (144 or 165 a second, uncapped; 60, 120
and 240 land on the same parts of every tick). It is blended as the vehicle
is drawn, by the fraction, but for a turn the player made between the two
snapshots, which is blended by their times, turn by turn (yaw and pitch):
the facing's change in the frames between the ticks. (The seat's limits and
leveling move the facing in the frame after a tick, as the tick left the
vehicle; a turn held against a limit moves nothing.) A seat whose camera is
a marker on the vehicle (a turret's sight) aims with the vehicle's own aim,
once a tick: by the fraction all through. */
/* of a change, the part a turn the same way round accounts for */
static real turn_part(
	real change,
	real turn)
{
	if (change > 0.0f && turn > 0.0f)
		return change < turn ? change : turn;
	if (change < 0.0f && turn < 0.0f)
		return change > turn ? change : turn;
	return 0.0f;
}

static void render_interpolation_seat_view(
	struct interpolated_camera const *camera,
	long unit_index,
	real t,
	real timed,
	struct observer_result *blended)
{
	struct unit_datum *unit = unit_get(unit_index);
	struct object_datum *parent = object_get(unit->object.parent_object_index);
	boolean marker_camera = FALSE;
	real_euler_angles2d from, to, angles;
	real yaw_by_player = 0.0f;
	real pitch_by_player = 0.0f;
	real along, length;

	if (TEST_FLAG(_object_mask_unit, parent->object.type) && unit->unit.parent_seat_index != NONE)
	{
		struct unit_definition *definition = unit_definition_get(parent->definition_index);

		if (unit->unit.parent_seat_index < definition->unit.seats.count)
		{
			struct unit_seat const *seat = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats,
				unit->unit.parent_seat_index, struct unit_seat);

			marker_camera = TEST_FLAG(seat->flags, _unit_seat_first_person_camera_bit);
		}
	}
	if (!marker_camera)
	{
		yaw_by_player = camera->turned_by_player.yaw;
		pitch_by_player = camera->turned_by_player.pitch;
	}
	euler_angles2d_from_vector3d(&from, &camera->previous.forward);
	euler_angles2d_from_vector3d(&to, &camera->latest.forward);
	angles.yaw = from.yaw + yaw_by_player * timed +
		(signed_angular_difference(from.yaw, to.yaw) - yaw_by_player) * t;
	angles.pitch = from.pitch + pitch_by_player * timed +
		(to.pitch - from.pitch - pitch_by_player) * t;
	vector3d_from_euler_angles2d(&blended->forward, &angles);
	/* (up as the vehicle tilts, square to the view) */
	vector_nlerp(&camera->previous.up, &camera->latest.up, t, &blended->up);
	along = blended->up.i * blended->forward.i + blended->up.j * blended->forward.j + blended->up.k * blended->forward.k;
	blended->up.i -= blended->forward.i * along;
	blended->up.j -= blended->forward.j * along;
	blended->up.k -= blended->forward.k * along;
	length = vector_length(&blended->up);
	if (length > 1e-6f)
	{
		blended->up.i /= length;
		blended->up.j /= length;
		blended->up.k /= length;
	}
	else
	{
		blended->up = camera->latest.up;
	}
}

#endif

static struct observer_result const *render_interpolation_blended_camera(
	short local_player_index,
	struct observer_result const *observer)
{
	struct interpolated_camera *camera;
	real t = interpolation_fraction;
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
	/* (the frame's moment, in ticks as interpolation_tick counts them) */
	double now = (double)interpolation_tick + (double)interpolation_fraction;
	boolean timed;
#endif

	if (!interpolation_rendering || !observer)
	{
		return observer;
	}
#ifdef HALO_CONSOLE_VIEW_INTERPOLATION
	/* (the objects are drawn as the tick left them, so a view that moves
	with one stays with it: only a first-person view on foot, whose unit
	isn't drawn, eases between ticks) */
	{
		long unit_index = player_control_get_unit_index(local_player_index);

		if (director_get_perspective(local_player_index) != _director_perspective_first_person ||
			cinematic_in_progress() ||
			unit_index == NONE || object_get(unit_index)->object.parent_object_index != NONE)
		{
			interpolated_cameras[local_player_index].valid = FALSE;
			return observer;
		}
	}
#endif
	camera = &interpolated_cameras[local_player_index];
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
	/* (how the facing turned since the last frame, once a frame: a
	first-person view from a seat, render_interpolation_seat_view) */
	if (camera->facing_frame != interpolation_frame)
	{
		real_euler_angles2d const *facing = player_control_get_facing_angles(local_player_index);

		if (camera->valid)
		{
			real yaw = signed_angular_difference(camera->facing.yaw, facing->yaw);
			real pitch = facing->pitch - camera->facing.pitch;

			/* (in the first frame after a snapshot's, no more of it than the
			player's own turn that frame, the same way round) */
			if (camera->facing_frame == camera->snapshot_frame)
			{
				real_vector2d throttle;
				real_euler_angles2d turn;

				player_control_get_debug_camera_input(local_player_index, &throttle, &turn);
				yaw = turn_part(yaw, turn.yaw);
				pitch = turn_part(pitch, turn.pitch);
			}
			camera->turning_by_player.yaw += yaw;
			camera->turning_by_player.pitch += pitch;
		}
		camera->facing = *facing;
		camera->facing_frame = interpolation_frame;
	}
#endif
	/* A scripted camera that moves with an object (a cinematic's camera
	point relative to a lifepod or dropship, or a unit's eyes in one) is
	placed by the object as it stands after the last tick. Blended from its
	own snapshots (taken at the first frame after each tick, a different
	part of a tick each tick), it did not follow the object as drawn, which
	is blended from the object's snapshots, or steps from tick to tick when
	its pose snaps: it ran up to 2 m ahead of or behind the object, out
	through the lifepod's hull in a30. It is drawn where the observer has
	it, moved with the object from where the object is to where it is
	drawn. (An animated camera has no such object.) */
	if (director_get_perspective(local_player_index) == _director_perspective_scripted)
	{
		long relative_object_index = scripted_camera_object_relative_to();
		real_matrix4x3 const *drawn;

		if (relative_object_index != NONE &&
			object_try_and_get_and_verify_type(relative_object_index, _object_mask_all) &&
			(drawn = render_interpolation_object_node_matrices(relative_object_index)) != NULL)
		{
			/* (as of the last tick: object_get_node_matrices gives the drawn
			pose while a frame is drawn) */
			real_matrix4x3 const *nodes = (real_matrix4x3 const *)object_header_block_get(
				relative_object_index, &object_get(relative_object_index)->object.node_matrices);

			camera->blended = *observer;
			camera->blended.position.x += drawn[0].position.x - nodes[0].position.x;
			camera->blended.position.y += drawn[0].position.y - nodes[0].position.y;
			camera->blended.position.z += drawn[0].position.z - nodes[0].position.z;
			/* (the snapshots start again after, a cut or not) */
			camera->valid = FALSE;
			camera_cuts_pending[local_player_index] = FALSE;
			return &camera->blended;
		}
	}
	/* the observer as it stood after each tick (the first frame drawn
	after the tick) */
	if (!camera->valid || camera->tick != interpolation_tick)
	{
		/* (its correction taken on each tick, render_interpolation_tick) */
		if (!camera->valid)
		{
			camera->correction = *global_zero_vector3d;
			camera->correction_pending = *global_zero_vector3d;
		}
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
		/* (a snapshot taken with the clock stopped, a whole tick at every
		frame, has no time of its own: blended as before) */
		timed = render_interpolation_camera_timed(local_player_index) && t < 1.0f;
		camera->has_before = camera->has_previous && camera->valid;
		camera->before = camera->previous;
		camera->before_time = camera->previous_time;
		camera->previous_time = camera->latest_time;
		camera->latest_time = timed ? now : (double)interpolation_tick;
		camera->timed = timed;
#endif
		camera->has_previous = camera->valid;
		camera->previous = camera->latest;
		camera->latest = *observer;
		camera->marked_cut = camera_cuts_pending[local_player_index];
		camera_cuts_pending[local_player_index] = FALSE;
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
		/* (a timed view's cuts judged as its snapshots are taken, each pair's
		verdict kept: observer_timed_cut) */
		camera->cut_to_previous = camera->cut_to_latest;
		camera->holds_cut_from = camera->holds_cut_from && camera->cut_to_previous && camera->has_previous;
		if (!camera->has_previous)
			camera->speed = 0.0f;
		camera->cut_to_latest = camera->has_previous && (camera->marked_cut || observer_timed_cut(
			camera->has_before && !camera->cut_to_previous ? &camera->before : NULL, camera->before_time,
			camera->speed, &camera->previous, camera->previous_time, &camera->latest, camera->latest_time));
		if (camera->has_previous && !camera->cut_to_latest && camera->latest_time > camera->previous_time)
		{
			camera->speed = (real)sqrt(distance_squared(&camera->previous.position, &camera->latest.position)) /
				(real)(camera->latest_time - camera->previous_time);
		}
#endif
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
		{
			boolean consecutive = camera->valid && interpolation_tick - camera->tick == 1;

			camera->before_fraction = camera->previous_fraction;
			camera->before_focus = camera->previous_focus;
			camera->before_perspective = camera->previous_perspective;
			camera->before_usable = camera->has_before && camera->previous_consecutive && consecutive;
			camera->previous_consecutive = consecutive;
		}
		camera->turned_by_player = camera->turning_by_player;
		camera->turning_by_player.yaw = 0.0f;
		camera->turning_by_player.pitch = 0.0f;
		camera->snapshot_frame = interpolation_frame;
#endif
		camera->previous_fraction = camera->latest_fraction;
		camera->latest_fraction = t;
		camera->previous_focus = camera->latest_focus;
		camera->focus_glides = observer_get_focus(local_player_index, &camera->latest_focus);
		camera->previous_perspective = camera->latest_perspective;
		camera->latest_perspective = (short)director_get_perspective(local_player_index);
		/* Several ticks since the last snapshot (a long frame): the objects
		are drawn between the last two ticks, so the camera's previous is
		where it was a tick ago, as nearly as a steady move from the last
		snapshot tells. (Blended across all the ticks since, the camera
		moved further each frame than the world it is in, out through a
		Pelican's hull for a frame.) A cut stays a cut. */
		if (
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
			/* (a timed view's snapshots keep their own times instead) */
			!camera->timed &&
#endif
			camera->has_previous && interpolation_tick - camera->tick > 1 &&
			!camera->marked_cut && !observer_cut(&camera->previous, &camera->latest))
		{
			real ticks = (real)(interpolation_tick - camera->tick);
			struct observer_result previous = camera->previous;
			real_point3d previous_focus = camera->previous_focus;
			real along = (ticks - 1.0f) / ticks;

#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
			/* (the snapshots taken that far apart in time, parts of a tick
			included: see the timed blend below) */
			along = camera_long_frame_along(ticks, camera->previous_fraction, camera->latest_fraction);
#endif
			observer_blend(&previous, &camera->latest, along, &camera->previous);
			camera->previous_fraction = camera->latest_fraction;
			/* (where it is centered moves once a tick) */
			point_lerp(&previous_focus, &camera->latest_focus, (ticks - 1.0f) / ticks, &camera->previous_focus);
		}
		camera->tick = interpolation_tick;
		camera->valid = TRUE;
	}
#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
	if (camera->timed)
	{
		if (!camera->has_previous)
			return observer;
		if (camera->cut_to_latest)
		{
			if (!render_interpolation_timed_cut_held(camera, now))
				return observer;
		}
		else
		{
			render_interpolation_timed_blend(camera, now);
		}
	}
	else
#endif
	if (!camera->has_previous || camera->marked_cut || observer_cut(&camera->previous, &camera->latest))
	{
		return observer;
	}
	else
	{

#ifndef HALO_CONSOLE_VIEW_INTERPOLATION
	/* What moves the camera every frame rather than once a tick (a
	cutscene's camera animation, a camera point it glides to, the player's
	facing that turns a vehicle's or a third-person view) is in each
	snapshot as it was at the frame taken: part of a frame into the tick, a
	different part each tick. Blended by the fraction alone, it ran ahead
	one tick and fell back the next, so a cutscene camera moved unevenly
	and a view turned fast in a vehicle jittered at high frame rates.
	Blended by the times the snapshots were taken, it is drawn where it was
	a tick before the frame, as the objects are. Where the camera is
	centered (the unit it follows) moves once a tick, unless it glides
	there, and is blended by the fraction, as the objects. A third-person or
	vehicle view's position stays between two snapshots, each kept off the
	walls by the camera's collision (a point past them could be inside one).
	Where its facing runs before the earlier of the latest two (the first
	frame after a tick came earlier in its tick than the last snapshot was
	taken), it is placed between that one and the one before it. (Held at
	the earlier snapshot, it stood still for that frame and caught up on the
	next, so the vehicle it follows jumped on the screen every few ticks at
	144 a second.) Snapshots taken in different perspectives (first person
	to a scripted view) are not centered on the same thing, so the focus
	isn't blended between them. A first-person view from a vehicle's seat:
	render_interpolation_seat_view. */
	{
		director_perspective perspective = director_get_perspective(local_player_index);
		real timed = camera_timed_fraction(t, camera->previous_fraction, camera->latest_fraction);
		real placed = timed;
		struct observer_result const *placed_from = &camera->previous;
		struct observer_result const *placed_to = &camera->latest;
		real_point3d const *focus_from = &camera->previous_focus;
		real_point3d const *focus_to = &camera->latest_focus;
		boolean focus_same = camera->previous_perspective == camera->latest_perspective;

		observer_blend(&camera->previous, &camera->latest, timed, &camera->blended);
		if (perspective != _director_perspective_scripted)
		{
			real_point3d focus_at_fraction, focus_at_time;
			long unit_index = player_control_get_unit_index(local_player_index);

			camera->blended.field_of_view = lerp(camera->previous.field_of_view, camera->latest.field_of_view, t);
			if (perspective == _director_perspective_third_person)
			{
				real latest_apart = 1.0f + camera->latest_fraction - camera->previous_fraction;
				real previous_apart = 1.0f + camera->previous_fraction - camera->before_fraction;

				if (timed < 0.0f && camera->before_usable &&
					camera->before_perspective == camera->previous_perspective &&
					camera_snapshot_times_usable(camera->before_fraction, camera->previous_fraction, previous_apart, 0.05f))
				{
					placed = PIN(1.0f + timed * latest_apart / previous_apart, 0.0f, 1.0f);
					placed_from = &camera->before;
					placed_to = &camera->previous;
					focus_from = &camera->before_focus;
					focus_to = &camera->previous_focus;
					focus_same = focus_same && camera->before_perspective == camera->previous_perspective;
				}
				else
				{
					placed = PIN(timed, 0.0f, 1.0f);
				}
				point_lerp(&placed_from->position, &placed_to->position, placed, &camera->blended.position);
			}
			else if (perspective == _director_perspective_first_person &&
				unit_index != NONE && object_get(unit_index)->object.parent_object_index != NONE &&
				camera->previous_perspective == camera->latest_perspective)
			{
				render_interpolation_seat_view(camera, unit_index, t, timed, &camera->blended);
			}
			if (!camera->focus_glides && focus_same)
			{
				point_lerp(&camera->previous_focus, &camera->latest_focus, t, &focus_at_fraction);
				point_lerp(focus_from, focus_to, placed, &focus_at_time);
				camera->blended.position.x += focus_at_fraction.x - focus_at_time.x;
				camera->blended.position.y += focus_at_fraction.y - focus_at_time.y;
				camera->blended.position.z += focus_at_fraction.z - focus_at_time.z;
			}
		}
	}
#else
	observer_blend(&camera->previous, &camera->latest, t, &camera->blended);
#endif
	}
	if (correction_significant(&camera->correction) || correction_significant(&camera->correction_pending))
	{
		real_vector3d drawn;

		correction_drawn(&camera->correction, &camera->correction_pending, &drawn);
		camera->blended.position.x += drawn.i;
		camera->blended.position.y += drawn.j;
		camera->blended.position.z += drawn.k;
	}
	return &camera->blended;
}

/* ---------- first-person weapon */

/* The first-person weapon and hands are posed from animation state that
changes once a tick, each node relative to its parent (a rotation, a
translation and a scale), and their matrices are built from the drawn camera
each frame. The pose is blended node by node before the matrices are built,
so each bone keeps its length: finished matrices blended one by one let a
forearm shrink or stretch in a fast swing (#1845). A node that turned more
than a third of a revolution, or jumped, in a tick is drawn as the tick has
it, and the nodes below it follow it, not the whole pose held for the tick
(a melee's left wrist turns about half round as the swing starts). */
real_orientation const *render_interpolation_first_person_pose(
	short local_player_index,
	real_orientation const *orientations,
	short node_count,
	long weapon_index,
	long graph_index)
{
	struct interpolated_first_person *first_person;
	short node_index;

	if (!interpolation_rendering ||
		local_player_index < 0 || local_player_index >= MAXIMUM_LOCAL_PLAYERS ||
		node_count <= 0 || node_count > MAXIMUM_INTERPOLATED_NODES)
	{
		return orientations;
	}
	first_person = &interpolated_first_person[local_player_index];
	if (first_person->tick != interpolation_tick)
	{
		/* the pose drawn last, if that was at the end of the tick just
		before: not one left from before the view was last away from first
		person (zoomed, in a vehicle, dead, in a cinematic), seconds old */
		first_person->has_previous = first_person->tick == interpolation_tick - 1 &&
			first_person->node_count == node_count;
		memcpy(first_person->previous, first_person->latest, sizeof(first_person->previous));
		first_person->tick = interpolation_tick;
		if (first_person_cuts_pending[local_player_index])
		{
			first_person_cut_ticks[local_player_index] = interpolation_tick;
			first_person_cuts_pending[local_player_index] = FALSE;
		}
	}
	memcpy(first_person->latest, orientations, sizeof(*orientations) * (size_t)node_count);
	first_person->node_count = node_count;
	/* (another weapon or graph: the last pose was not this one's) */
	if (first_person->weapon_index != weapon_index || first_person->graph_index != graph_index)
		first_person->has_previous = FALSE;
	first_person->weapon_index = weapon_index;
	first_person->graph_index = graph_index;
	/* (an animation the game cut to, a melee's start: the tick's pose as it
	is, not blended from the last tick's through poses it never had, the gun
	and arm swept across the view; the ticks after it blend again) */
	if (!first_person->has_previous || first_person_cut_ticks[local_player_index] == interpolation_tick)
		return orientations;
	for (node_index = 0; node_index < node_count; node_index++)
	{
		real_orientation const *previous = &first_person->previous[node_index];
		real_orientation const *latest = &first_person->latest[node_index];
		real_orientation *blended = &first_person->blended[node_index];
		real_quaternion to = latest->rotation;
		real dot = previous->rotation.v.i * to.v.i + previous->rotation.v.j * to.v.j +
			previous->rotation.v.k * to.v.k + previous->rotation.w * to.w;
		real length;

		/* (so written that a rotation or position not a number is drawn as
		the tick has it) */
		if (!(dot >= FIRST_PERSON_SNAP_COSINE || dot <= -FIRST_PERSON_SNAP_COSINE) ||
			!(distance_squared(&previous->translation, &latest->translation) <=
				FIRST_PERSON_SNAP_DISTANCE * FIRST_PERSON_SNAP_DISTANCE))
		{
			*blended = *latest;
			continue;
		}
		/* (a quaternion and its negative are the one rotation: the shorter
		way round) */
		if (dot < 0.0f)
		{
			to.v.i = -to.v.i;
			to.v.j = -to.v.j;
			to.v.k = -to.v.k;
			to.w = -to.w;
		}
		blended->rotation.v.i = lerp(previous->rotation.v.i, to.v.i, interpolation_fraction);
		blended->rotation.v.j = lerp(previous->rotation.v.j, to.v.j, interpolation_fraction);
		blended->rotation.v.k = lerp(previous->rotation.v.k, to.v.k, interpolation_fraction);
		blended->rotation.w = lerp(previous->rotation.w, to.w, interpolation_fraction);
		length = (real)sqrt(blended->rotation.v.i * blended->rotation.v.i +
			blended->rotation.v.j * blended->rotation.v.j +
			blended->rotation.v.k * blended->rotation.v.k +
			blended->rotation.w * blended->rotation.w);
		if (!(length > 1e-6f))
		{
			*blended = *latest;
			continue;
		}
		blended->rotation.v.i /= length;
		blended->rotation.v.j /= length;
		blended->rotation.v.k /= length;
		blended->rotation.w /= length;
		translation_blend(&previous->translation, &latest->translation, interpolation_fraction,
			&blended->translation);
		blended->scale = lerp(previous->scale, latest->scale, interpolation_fraction);
	}
	return first_person->blended;
}

/* ---------- particles */

/* (effects.c, in the tick, before objects move) the particle made at the
object's node, fraction of the way through the tick's count: TRUE as it is
held back to be made then (render_interpolation_particles_due), FALSE to be
made now (interpolation off, no earlier pose, too many held) */
boolean render_interpolation_particle_later(
	struct new_particle_data const *data,
	long object_index,
	short node_index,
	real fraction)
{
#ifdef HALO_CONSOLE_NO_PARTICLE_STREAMS
	(void)data;
	(void)object_index;
	(void)node_index;
	(void)fraction;
	return FALSE;
#else
	struct interpolated_object *record;
	struct later_particle *later;
	long absolute_index;

	/* (so written that a fraction not a number is made now) */
	if (!halo_interpolation_enabled() || !interpolated_objects || object_index == NONE ||
		!(fraction > 0.0f && fraction < 1.0f) || later_particle_count >= MAXIMUM_LATER_PARTICLES)
	{
		return FALSE;
	}
	absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(object_index);
	if (absolute_index >= MAXIMUM_INTERPOLATED_OBJECTS)
		return FALSE;
	record = &interpolated_objects[absolute_index];
	if (record->object_index != object_index || record->tick != interpolation_tick ||
		node_index < 0 || node_index >= record->node_count)
	{
		return FALSE;
	}
	later = &later_particles[later_particle_count++];
	later->data = *data;
	later->object_index = object_index;
	later->node_index = node_index;
	/* (the latest snapshot is the pose this tick began from) */
	matrix4x3_inverse_transform_point(record->nodes + record->latest * record->node_capacity + node_index,
		&data->position, &later->node_position);
	later->tick = interpolation_tick + 1;
	later->fraction = fraction;
	return TRUE;
#endif
}

/* (particles.c, each frame before the particles move) the particles held
back that the frame has reached, made at their nodes as drawn this frame */
void render_interpolation_particles_due(void)
{
#ifndef HALO_CONSOLE_NO_PARTICLE_STREAMS
	boolean interpolating = halo_interpolation_enabled() && interpolated_objects;
	real fraction = interpolating ? game_time_get_tick_fraction() : 1.0f;
	short index = 0;

	while (index < later_particle_count)
	{
		struct later_particle *later = &later_particles[index];
		struct interpolated_object *record;

		if (interpolating && (interpolation_tick < later->tick ||
			(interpolation_tick == later->tick && fraction < later->fraction)))
		{
			index++;
			continue;
		}
		/* its node between the last two ticks' poses, as the object is
		drawn in this frame; left where the tick made it when the object is
		gone or drawn as the tick left it */
		record = interpolating ?
			&interpolated_objects[DATUM_INDEX_TO_ABSOLUTE_INDEX(later->object_index)] :
			NULL;
		if (record && record->object_index == later->object_index && record->tick == interpolation_tick &&
			record->has_previous && later->node_index < record->node_count)
		{
			real_point3d previous, latest;

			matrix4x3_transform_point(
				record->nodes + (record->latest ^ 1) * record->node_capacity + later->node_index,
				&later->node_position, &previous);
			matrix4x3_transform_point(
				record->nodes + record->latest * record->node_capacity + later->node_index,
				&later->node_position, &latest);
			/* (so written that a position not a number snaps) */
			if (distance_squared(&previous, &latest) <= OBJECT_SNAP_DISTANCE * OBJECT_SNAP_DISTANCE)
			{
				later->data.position.x = lerp(previous.x, latest.x, fraction);
				later->data.position.y = lerp(previous.y, latest.y, fraction);
				later->data.position.z = lerp(previous.z, latest.z, fraction);
			}
			else
			{
				later->data.position = latest;
			}
		}
		particle_new(&later->data);
		*later = later_particles[--later_particle_count];
	}
#endif
}

/* ---------- time */

/* the ticks from a game time to the frame drawn, continuous between ticks
(a tick behind the simulation, like the objects, and never before then),
for fades and flashes timed in ticks; whole ticks when not interpolating */
real render_interpolation_ticks_since(long now, long then)
{
	real ticks = (real)(now - then);

	if (!interpolation_rendering)
		return ticks;
	ticks += interpolation_fraction - 1.0f;
	return ticks > 0.0f ? ticks : 0.0f;
}

/* game time for animated shaders, continuous between ticks: the time of
the frame drawn (a tick behind the simulation, like the objects) */
real render_interpolation_game_time_sec(long ticks)
{
	real time;

	if (!interpolation_rendering)
		return (real)ticks * (1.0f / TICKS_PER_SECOND);
	time = ((real)ticks - 1.0f + interpolation_fraction) * (1.0f / TICKS_PER_SECOND);
	return time > 0.0f ? time : 0.0f;
}
