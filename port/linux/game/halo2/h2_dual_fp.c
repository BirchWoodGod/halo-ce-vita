/*
H2_DUAL_FP.C

Halo 2 mode: the left weapon of a dual wielder drawn in first person.

Halo 2 keeps two first-person weapons for each local player, the second for
the left hand: its own first-person model and animations, posed as the right
weapon's are and mirrored onto the left side of the view (with thanks to
Kirk's halo2-decompiled, GPL-3, for how retail does this: the second weapon
shows only the arms model's left arm, its gun mirrored into the left hand).
Here the left weapon's first-person model, which carries both arms, is posed
by its own graph - its ready animation when it is taken, its firing animation
when it fires, its reloads, its idle otherwise, with its ammunition overlay -
then placed as the right weapon is (halo2_first_person_offset) and reflected
across the view's up-forward plane; the reflected right arm's pose is given
to the left arm's nodes and the right arm is not drawn, so a left arm holds
the left weapon (before, the reflected right arm was drawn: a right arm on
the left side. HALO_H2_DUAL_FP_RIGHT_ARM=1: that).

Drawn after the right weapon (first_person_weapons.c's first_person_weapon_draw,
one HALO2 hook), with the same lighting and effect. Only on a Halo 2 level or
a Halo 3 level (whose weapons' graphs carry the same "first_person:dual:" set),
only while the local player's unit holds a left weapon (h2_dual_wield.c).
HALO_H2_DUAL_FP=0: not drawn.
*/

#include "cseries.h"
#include "units/dual_wield.h"

#include "camera/director.h"
#include "game/game.h"
#include "game/players.h"
#include "items/weapon_definitions.h"
#include "interface/first_person_weapons.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "models/models.h"
#include "objects/objects.h"
#include "rasterizer/rasterizer_model_types.h"
#include "render/render.h"
#include "units/units.h"
#include <xtl.h>
#include "rasterizer/xbox/rasterizer_xbox.h"
#include "h2_level_fast.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
/* (first_person_weapons.c) the first-person slot posed and drawn now - the view's local player's, or a Halo 3 film's
Theater view of another player (h3_theater.c) - and the unit posed */
short first_person_weapon_posed_index(void);
short first_person_weapon_drawn_slot(void);
long first_person_weapon_posed_unit(void);
boolean h3_level_direct_loaded(void);
void halo2_first_person_offset(struct weapon_definition const *weapon_definition, struct real_matrix4x3 *node_matrices, long node_count);

enum
{
	DUAL_FP_PLAYERS = 4,
	/* (models.c's render model flag: drawn in first person) */
	DUAL_FP_RENDER_FIRST_PERSON_BIT = 3,
	/* (h2_weapons.c's slot for pitch_and_turn, past this engine's 28) */
	FP_PITCH_AND_TURN_SLOT = 28,
};

/* (first_person_weapons.c's and model_animations.c's layouts, private to them) */
struct dual_fp_graph_weapon_animations
{
	long unused[4];
	struct tag_block animations;
};

struct dual_fp_graph_node
{
	char name[TAG_STRING_LENGTH+1];
	byte reserved0020[0x20];
};

/* how each local player's right weapon moves: its moving animation's frame (NONE: still), the throttle, the turning and
the view's pitch its overlays are played by */
static struct
{
	short moving_frame;
	real_vector2d position;
	real_vector2d turning;
	real pitch;
} fp_sway[DUAL_FP_PLAYERS];

/* each local player's left weapon's pose */
static struct
{
	long weapon_index;
	long animation_slot;     /* _first_person_weapon_animation_*, NONE idle */
	long frame;
	long last_tick;
	short last_rounds;
	short last_magazine_state;
	short remap[MAXIMUM_NODES_PER_ANIMATION];
	boolean remap_valid;
	long remap_model, remap_graph;
	boolean posed;           /* the matrices below are this weapon's, of the last frame it was shown in */
	struct real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION];     /* by the graph's nodes, in the world */
} dual_fp[DUAL_FP_PLAYERS];

static boolean dual_fp_on(void)
{
	static int answer = -1;

	if (answer < 0)
		answer = getenv("HALO_H2_DUAL_FP") && !atoi(getenv("HALO_H2_DUAL_FP")) ? 0 : 1;
	return answer == 1 && (h2_scripts_level_fast() || h3_level_direct_loaded());
}

static boolean dual_fp_logging(void)
{
	static int answer = -1;

	if (answer < 0)
		answer = getenv("HALO_H2_DUAL_WIELD_LOG") && atoi(getenv("HALO_H2_DUAL_WIELD_LOG")) ? 1 : 0;
	return answer == 1;
}

/* (first_person_weapons.c) which of a first-person graph's sets of animations a weapon held by the unit plays: the
second (its "first_person:dual:" animations, h2_weapons.c) while the unit wields two weapons, as Halo 2 plays its
"dual" mode's for both hands - its right weapon's as well as its left's -, else the first */
short h2_dual_fp_set(long unit_index, long set_count)
{
	return set_count > 1 && unit_index != NONE && dual_fp_on() && dual_wield_units_ever &&
		object_try_and_get_and_verify_type(unit_index, _object_mask_unit) && dual_wield_left_weapon(unit_index) != NONE ? 1 : 0;
}

/* (first_person_weapons.c, each update) whether the local player's right weapon, the same as last time, now plays the
other of its sets: a left weapon was taken or dropped */
boolean h2_fp_set_changed(short local, long unit_index, long weapon_index, long set_count)
{
	static struct { long weapon_index; short set; } last[DUAL_FP_PLAYERS];
	short set = h2_dual_fp_set(unit_index, set_count);
	boolean changed;

	if (local < 0 || local >= DUAL_FP_PLAYERS)
		return FALSE;
	changed = last[local].weapon_index == weapon_index && last[local].set != set;
	last[local].weapon_index = weapon_index;
	last[local].set = set;
	return changed;
}

/* ---------- the Elite's first-person set */

/* whether the unit is an Elite with a set of its own for the weapon: Halo 2's weapons hold a second first-person model
and graph, the Elite's arms and poses (h2_weapons.c). A weapon without one (0 or NONE) is held as a Spartan holds it */
static boolean fp_elite_set(struct weapon_definition const *definition, long unit_index)
{
	struct unit_datum *unit;
	char const *name;

	if (unit_index == NONE || !h2_scripts_level_fast() ||
		definition->weapon.port_elite_first_person_model == 0 || definition->weapon.port_elite_first_person_model == NONE ||
		definition->weapon.port_elite_first_person_animations == 0 || definition->weapon.port_elite_first_person_animations == NONE ||
		!(unit = unit_try_and_get(unit_index)))
	{
		return FALSE;
	}
	name = tag_get_name(unit->definition_index);
	return name && (strstr(name, "elite") || strstr(name, "dervish"));
}

long h2_fp_model(struct weapon_definition const *definition, long unit_index)
{
	return fp_elite_set(definition, unit_index) ? definition->weapon.port_elite_first_person_model :
		definition->weapon.interface_definition.first_person_model.index;
}

long h2_fp_animations(struct weapon_definition const *definition, long unit_index)
{
	return fp_elite_set(definition, unit_index) ? definition->weapon.port_elite_first_person_animations :
		definition->weapon.interface_definition.first_person_animations.index;
}

/* ---------- Halo 2's sway rates */

/* (first_person_weapons.c, each update) the rate the first-person weapon's sway follows the player's movement
(kind 0, 1) or turning (2, 3) by, per update: its acceleration (0, 2) or its speed (1, 3). Halo 2 moves its sway as
this engine does - 72 and 15 world units a second for the movement, 27 and 6 for the turning, this engine's 0.08 and
0.5, 0.03 and 0.2 an update -, but a weapon's own "max movement acceleration", "max movement velocity", "max turning
acceleration" and "max turning velocity" in their place where it has them (the rocket launcher, the brute shot and
the flak cannon: 20 each, a heavier, slower sway); with thanks to Kirk's halo2-decompiled, GPL-3, for where they are
read. Elsewhere, and with HALO_H2_FP_SWAY_OLD=1, the engine's own */
real h2_fp_sway_rate(struct weapon_definition const *definition, short kind, real rate)
{
	static int old = -1;
	unsigned long packed;
	real value;
	boolean halo3_mode_active(void);

	if (old < 0)
		old = getenv("HALO_H2_FP_SWAY_OLD") && atoi(getenv("HALO_H2_FP_SWAY_OLD")) ? 1 : 0;
	if (old || !definition || kind < 0 || kind > 3 || !h2_scripts_level_fast() || halo3_mode_active())
		return rate;
	packed = kind < 2 ? definition->weapon.port_first_person_sway_movement : definition->weapon.interface_definition.port_first_person_sway_turning;
	value = (real)((kind & 1 ? packed >> 16 : packed) & 0xFFFF) / 100.0f;
	if (value <= 0.0f)
		return rate;
	/* (seconds to updates: an acceleration over an update's square, a speed over an update) */
	return kind & 1 ? value / 30.0f : value / 900.0f;
}

/* (first_person_weapons.c) the updates a first-person weapon's walk (its moving animation) is blended over: Halo 2
blends it in over 0.1335 s when the player starts to move, and out over 0.267 s when it stops while the weapon is idle
- 3 and 7 updates, its blend counting from the first (this engine: in at once, out over 6). Elsewhere, and with
HALO_H2_FP_SWAY_OLD=1, the engine's own */
short h2_fp_moving_blend(boolean starting, short frames)
{
	static int old = -1;
	boolean halo3_mode_active(void);

	if (old < 0)
		old = getenv("HALO_H2_FP_SWAY_OLD") && atoi(getenv("HALO_H2_FP_SWAY_OLD")) ? 1 : 0;
	if (old || !h2_scripts_level_fast() || halo3_mode_active())
		return frames;
	return starting ? 3 : 7;
}

/* ---------- Halo 2's pitch_and_turn */

/* the overlay "pitch_and_turn", in the slot after this engine's (h2_weapons.c makes it; no other graph has the slot): a
3x3 blend screen, its rows the view's pitch and its columns the rate the view turns at, their reach in the set's unused
words */
static void fp_pitch_and_turn_apply(struct animation_graph *graph, struct dual_fp_graph_weapon_animations const *set, real turning, real pitch,
	real_orientation *orientations)
{
	real const *reach = (real const *)set->unused;
	struct animation_aiming_screen_bounds bounds;
	struct animation *animation;
	short index;

	if (!VALID_INDEX(FP_PITCH_AND_TURN_SLOT, set->animations.count) ||
		(index = animation_graph_animation_index_get(&set->animations)[FP_PITCH_AND_TURN_SLOT].animation_index) == NONE ||
		!VALID_INDEX(index, graph->animations.count))
	{
		return;
	}
	animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation);
	if (animation->frame_count != 9 || animation->node_count != graph->nodes.count ||
		!(reach[0] > 0.0f && reach[1] > 0.0f && reach[2] > 0.0f && reach[3] > 0.0f))
	{
		return;
	}
	bounds.negative_yaw_delta = reach[0];
	bounds.positive_yaw_delta = reach[1];
	bounds.negative_pitch_delta = reach[2];
	bounds.positive_pitch_delta = reach[3];
	bounds.negative_yaw_frame_count = bounds.positive_yaw_frame_count = 1;
	bounds.negative_pitch_frame_count = bounds.positive_pitch_frame_count = 1;
	aiming_screen_apply(animation, &bounds, PIN(turning, -reach[0], reach[1]), PIN(pitch, -reach[2], reach[3]), orientations);
}

/* (first_person_weapons.c) whether a set's turning comes from its overlays: not where it has a pitch_and_turn, which
Halo 2 plays in their place - one without a blend screen too (the Elite's two SMGs), which then moves nothing */
boolean h2_fp_turning_overlays(void const *set)
{
	struct tag_block const *animations = &((struct dual_fp_graph_weapon_animations const *)set)->animations;

	return !h2_scripts_level_fast() || !VALID_INDEX(FP_PITCH_AND_TURN_SLOT, animations->count) ||
		animation_graph_animation_index_get(animations)[FP_PITCH_AND_TURN_SLOT].animation_index == NONE;
}

/* (first_person_weapons.c) the right weapon's pose: its pitch_and_turn, by the player's aim - not the camera, which looks
up over the aim (h2_first_person_view). How it moves is kept for the left weapon's */
void h2_fp_sway(short local, struct animation_graph *graph, void const *set, short moving_frame, real_vector2d const *position,
	real_vector2d const *turning, real_orientation *orientations)
{
	real pitch;

	if (local < 0 || local >= DUAL_FP_PLAYERS || !h2_scripts_level_fast())
		return;
	pitch = player_control_get_facing_angles(local)->pitch;
	fp_sway[local].moving_frame = moving_frame;
	fp_sway[local].position = *position;
	fp_sway[local].turning = *turning;
	fp_sway[local].pitch = pitch;
	fp_pitch_and_turn_apply(graph, (struct dual_fp_graph_weapon_animations const *)set, turning->i, pitch, orientations);
}

/* (first_person_weapons.c) on a Halo 2 level, the blend into a first-person animation as Halo 2's: kind 0 cut (fire,
misfire, overheat, ready, the end of a reload), 1 three updates (melee, reloads: Halo 2's 0.1335 s), 2 seven (the rest,
the grenade throw among them: its 0.267 s), 3 six (put_away: four fifths lowered when the weapon goes, as measured on
the Xbox); elsewhere the engine's own frames. Halo 2 counts a blend's seconds in updates, rounded, less one - its
blend starts at the first of them (with thanks to Kirk's halo2-decompiled, GPL-3, for the counter) -, so 0.1335 s is
three updates and 0.267 s seven, not four and eight. HALO_H2_FP_BLEND=0: the engine's own everywhere */
short h2_fp_blend_frames(short kind, short frames)
{
	static int answer = -1;
	boolean halo3_mode_active(void);

	if (answer < 0)
		answer = getenv("HALO_H2_FP_BLEND") && !atoi(getenv("HALO_H2_FP_BLEND")) ? 0 : 1;
	if (answer != 1 || !h2_scripts_level_fast() || halo3_mode_active())
		return frames;
	return kind == 0 ? 0 : kind == 1 ? 3 : kind == 3 ? 6 : 7;
}

/* the graph's animation for the slot, NONE (its dual wielded set's: the left hand's are the dual set's too) */
static short dual_fp_animation(struct animation_graph *graph, long slot)
{
	struct dual_fp_graph_weapon_animations *animations;

	if (slot < 0 || !graph->first_person_weapon_animations.count)
		return NONE;
	animations = TAG_BLOCK_GET_ELEMENT(&graph->first_person_weapon_animations, graph->first_person_weapon_animations.count > 1 ? 1 : 0,
		struct dual_fp_graph_weapon_animations);
	if (!animations || !VALID_INDEX(slot, animations->animations.count))
		return NONE;
	return animation_graph_animation_index_get(&animations->animations)[slot].animation_index;
}

/* the left weapon moved as the right one is: its graph's own moving animation, overlays and pitch_and_turn by the same
walk, throttle, turning and pitch (h2_fp_sway) */
static void dual_fp_sway_apply(short local, struct animation_graph *graph, real_orientation *orientations)
{
	short index = dual_fp_animation(graph, _first_person_weapon_animation_moving);
	real const amounts[4] = { fp_sway[local].position.i, fp_sway[local].position.j, fp_sway[local].turning.i, fp_sway[local].turning.j };
	/* (the overlays' frames for each amount, above and below nothing: first_person_weapons.c's) */
	static short const frames[4][2] = { { 0, 1 }, { 3, 2 }, { 4, 5 }, { 7, 6 } };
	boolean turning_overlays = h2_fp_turning_overlays(TAG_BLOCK_GET_ELEMENT(&graph->first_person_weapon_animations,
		graph->first_person_weapon_animations.count > 1 ? 1 : 0, struct dual_fp_graph_weapon_animations));
	short k;

	if (index != NONE && fp_sway[local].moving_frame != NONE)
	{
		struct animation *moving = TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation);

		if (moving->node_count == graph->nodes.count && moving->frame_count > 0)
			overlay_animation_apply(moving, (short)(fp_sway[local].moving_frame % moving->frame_count), orientations);
	}
	index = dual_fp_animation(graph, _first_person_weapon_animation_overlays);
	if (index != NONE)
	{
		struct animation *overlays = TAG_BLOCK_GET_ELEMENT(&graph->animations, index, struct animation);

		for (k = 0; k < 4 && overlays->node_count == graph->nodes.count && overlays->frame_count > 7; k++)
		{
			if (amounts[k] != 0.0f && (k < 2 || turning_overlays))
				overlay_animation_apply_scaled(overlays, frames[k][amounts[k] < 0.0f], (real)fabs(amounts[k]), orientations);
		}
	}
	fp_pitch_and_turn_apply(graph, TAG_BLOCK_GET_ELEMENT(&graph->first_person_weapon_animations,
		graph->first_person_weapon_animations.count > 1 ? 1 : 0, struct dual_fp_graph_weapon_animations),
		fp_sway[local].turning.i, fp_sway[local].pitch, orientations);
}

/* the model's nodes by name in the graph's (first_person_weapons.c's table, made again here) */
static boolean dual_fp_remap(long model_index, long graph_index, short *table)
{
	struct model *model = model_definition_get(model_index);
	struct animation_graph *graph = animation_graph_definition_get(graph_index);
	short m, g;

	for (m = 0; m < MIN(model->nodes.count, MAXIMUM_NODES_PER_ANIMATION); m++)
	{
		struct model_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, m, struct model_node);

		table[m] = NONE;
		for (g = 0; g < MIN(graph->nodes.count, MAXIMUM_NODES_PER_ANIMATION); g++)
		{
			if (!csstrcmp(node->name, TAG_BLOCK_GET_ELEMENT(&graph->nodes, g, struct dual_fp_graph_node)->name))
			{
				table[m] = g;
				break;
			}
		}
		if (table[m] == NONE)
			return FALSE;
	}
	return TRUE;
}

/* the left weapon's animation moved on a game update: its firing, reloads and ready start their animations, which
play once; idle otherwise */
static void dual_fp_advance(short local, struct weapon_datum *weapon, struct animation_graph *graph)
{
	short rounds = weapon->weapon.magazines[0].rounds_loaded;
	short magazine_state = weapon->weapon.magazines[0].state;
	long slot = dual_fp[local].animation_slot;
	short animation_index;

	if (magazine_state == _magazine_reloading && dual_fp[local].last_magazine_state != _magazine_reloading)
		slot = dual_fp[local].last_rounds > 0 ? _first_person_weapon_animation_reload_while_full : _first_person_weapon_animation_reload_while_empty;
	else if (rounds < dual_fp[local].last_rounds && magazine_state != _magazine_reloading)
		slot = _first_person_weapon_animation_primary_fire;
	else
		slot = NONE;
	if (slot != NONE && dual_fp_animation(graph, slot) != NONE)
	{
		dual_fp[local].animation_slot = slot;
		dual_fp[local].frame = 0;
		if (dual_fp_logging())
			platform_log("h2 dual fp %ld: local %d left weapon's animation %ld", (long)game_time_get(), (int)local, slot);
	}
	else
	{
		dual_fp[local].frame++;
		animation_index = dual_fp_animation(graph, dual_fp[local].animation_slot != NONE ? dual_fp[local].animation_slot : _first_person_weapon_animation_idle);
		if (animation_index != NONE &&
			dual_fp[local].frame >= TAG_BLOCK_GET_ELEMENT(&graph->animations, animation_index, struct animation)->frame_count)
		{
			dual_fp[local].animation_slot = NONE;
			dual_fp[local].frame = 0;
		}
	}
	dual_fp[local].last_rounds = rounds;
	dual_fp[local].last_magazine_state = magazine_state;
}

/* each matrix placed as its reflection across the view's up-forward plane through the camera */
static void dual_fp_mirror(struct real_matrix4x3 *matrices, short count)
{
	real_vector3d left;
	short n;

	cross_product3d(&render.camera.up, &render.camera.forward, &left);
	normalize3d(&left);

	for (n = 0; n < count; n++)
	{
		struct real_matrix4x3 *m = &matrices[n];
		real_vector3d *vectors[3];
		real along;
		short k;

		vectors[0] = &m->forward, vectors[1] = &m->left, vectors[2] = &m->up;
		for (k = 0; k < 3; k++)
		{
			along = 2.0f * dot_product3d(vectors[k], &left);
			vectors[k]->i -= left.i * along, vectors[k]->j -= left.j * along, vectors[k]->k -= left.k * along;
		}
		/* (the left axis negated back: a right-handed frame, as the left arm's own mesh wants. The gun's are turned
		back into reflections after: dual_fp_reflect_gun) */
		m->left.i = -m->left.i, m->left.j = -m->left.j, m->left.k = -m->left.k;
		along = 2.0f * ((m->position.x - render.camera.position.x) * left.i + (m->position.y - render.camera.position.y) * left.j +
			(m->position.z - render.camera.position.z) * left.k);
		m->position.x -= left.i * along, m->position.y -= left.j * along, m->position.z -= left.k * along;
	}
}

/* a graph node of either arm, by its name */
static boolean dual_fp_arm_node(struct animation_graph *graph, short g)
{
	char const *name = TAG_BLOCK_GET_ELEMENT(&graph->nodes, g, struct dual_fp_graph_node)->name;

	return (name[0] == 'l' || name[0] == 'r') && name[1] == ' ';
}

/* the gun's nodes as true reflections: the left gun is the right one seen in a mirror, its right side turned to the
player, as Halo 2 shows it. Its faces wind the other way round: h2_reflected_draw_begin */
static void dual_fp_reflect_gun(long graph_index, struct real_matrix4x3 *matrices, short count)
{
	struct animation_graph *graph = animation_graph_definition_get(graph_index);
	short g;

	for (g = 0; g < count; g++)
	{
		if (!dual_fp_arm_node(graph, g))
			negate_vector3d(&matrices[g].left, &matrices[g].left);
	}
}

/* the graph's arm nodes of one side ("l " or "r " names: the Halo 2 first-person graphs') drawn as nothing - each
weapon of a pair shows the arm that holds it, as Halo 2 draws only that arm's nodes for its second weapon */
static void dual_fp_hide_arm(long graph_index, struct real_matrix4x3 *matrices, long count, char side)
{
	struct animation_graph *graph = animation_graph_definition_get(graph_index);
	short g;

	for (g = 0; g < MIN(MIN(count, graph->nodes.count), MAXIMUM_NODES_PER_ANIMATION); g++)
	{
		char const *name = TAG_BLOCK_GET_ELEMENT(&graph->nodes, g, struct dual_fp_graph_node)->name;

		if (name[0] == side && name[1] == ' ')
			matrices[g].scale = 0.0f;
	}
}

/* the left arm's nodes ("l " names) given the pose of their right arm partners ("r " and the same name), already
reflected (dual_fp_mirror): the reflected right arm's pose drawn with the left arm's mesh, a left arm. FALSE if the
graph has no such pairs */
static boolean dual_fp_left_arm_from_right(long graph_index, struct real_matrix4x3 *matrices, long count)
{
	struct animation_graph *graph = animation_graph_definition_get(graph_index);
	short l, r, paired = 0;
	short limit = (short)MIN(MIN(count, graph->nodes.count), MAXIMUM_NODES_PER_ANIMATION);

	for (l = 0; l < limit; l++)
	{
		char const *name = TAG_BLOCK_GET_ELEMENT(&graph->nodes, l, struct dual_fp_graph_node)->name;

		if (name[0] != 'l' || name[1] != ' ')
			continue;
		for (r = 0; r < limit; r++)
		{
			char const *other = TAG_BLOCK_GET_ELEMENT(&graph->nodes, r, struct dual_fp_graph_node)->name;

			if (other[0] == 'r' && other[1] == ' ' && !csstrcmp(other + 2, name + 2))
			{
				matrices[l] = matrices[r];
				paired++;
				break;
			}
		}
	}
	return paired > 0;
}

static boolean dual_fp_right_arm_old(void)
{
	static int answer = -1;

	if (answer < 0)
		answer = getenv("HALO_H2_DUAL_FP_RIGHT_ARM") && atoi(getenv("HALO_H2_DUAL_FP_RIGHT_ARM")) ? 1 : 0;
	return answer == 1;
}

/* HALO_H2_FP_POSE_LOG=1: once a game update, the local player's first-person gun as drawn - its first node that is no
arm's ("l "/"r " names): its forward's up/down and sideways angles about the camera, and up/down about the aim (the
camera is pitched over it on foot, h2_first_person_view), with the narrower weapon view (h2_first_person_weapon_view)
taken back out - the angles of the pose itself, as Halo 2 keeps it */
static void fp_pose_log(char const *which, long graph_index, struct real_matrix4x3 const *matrices, long count)
{
	static int answer = -1;
	static long last_tick[2] = { -1, -1 };
	int side = which[0] == 'l';
	struct animation_graph *graph;
	real_vector3d left;
	short g;

	if (answer < 0)
		answer = getenv("HALO_H2_FP_POSE_LOG") && atoi(getenv("HALO_H2_FP_POSE_LOG")) ? 1 : 0;
	if (answer != 1 || graph_index == NONE || render.local_player_index != 0 || last_tick[side] == game_time_get())
		return;
	last_tick[side] = game_time_get();
	graph = animation_graph_definition_get(graph_index);
	cross_product3d(&render.camera.up, &render.camera.forward, &left);
	for (g = 0; g < MIN(MIN(count, graph->nodes.count), MAXIMUM_NODES_PER_ANIMATION); g++)
	{
		char const *name = TAG_BLOCK_GET_ELEMENT(&graph->nodes, g, struct dual_fp_graph_node)->name;

		if (getenv("HALO_H2_FP_POSE_NODE") ? !strcmp(name, getenv("HALO_H2_FP_POSE_NODE")) : !strcmp(name, "gun"))
		{
			real_vector3d const *f = &matrices[g].forward;
			real along = dot_product3d(f, &render.camera.forward) * 1.123f;
			real up = dot_product3d(f, &render.camera.up), side_way = dot_product3d(f, &left);
			float h2_first_person_camera_pitch(short local_player_index);
			real over = h2_first_person_camera_pitch(0);

			platform_log("h2 fp pose %ld: %s gun node '%s' up %.2f deg, sideways %.2f deg about the camera; up %.2f deg about the aim (camera %.2f over it); sway: moving %.3f %.3f, turning %.3f %.3f",
				(long)game_time_get(), which, name,
				atan2f(up, along) * 57.29578f, atan2f(side_way, along) * 57.29578f, atan2f(up, along) * 57.29578f + over * 57.29578f,
				over * 57.29578f, fp_sway[0].position.i, fp_sway[0].position.j, fp_sway[0].turning.i, fp_sway[0].turning.j);
			return;
		}
	}
	for (g = 0; g < MIN(MIN(count, graph->nodes.count), MAXIMUM_NODES_PER_ANIMATION) && game_time_get() % 300 == 0; g++)
		platform_log("h2 fp pose: %s node %d '%s'", which, (int)g, TAG_BLOCK_GET_ELEMENT(&graph->nodes, g, struct dual_fp_graph_node)->name);
}

/* (first_person_weapons.c, HALO2_HOOK_FP_OFFSET: the right weapon's pose) while dual wielding, the right weapon's
other arm not drawn */
void h2_dual_fp_right_arm(struct weapon_definition const *definition, struct real_matrix4x3 *matrices, long count)
{
	long unit_index = first_person_weapon_posed_unit(), graph_index;

	if (unit_index != NONE)
		fp_pose_log("right", h2_fp_animations(definition, unit_index), matrices, count);
	if (!dual_fp_on() || !dual_wield_units_ever || unit_index == NONE || dual_wield_left_weapon(unit_index) == NONE)
		return;
	graph_index = h2_fp_animations(definition, unit_index);
	if (graph_index != NONE)
		dual_fp_hide_arm(graph_index, matrices, count, 'l');
}

/* (first_person_weapons.c, once a frame with the right weapon's pose) the left weapon posed for the frame: what is drawn
of it, and its lights' and effects' markers, by these matrices */
void h2_dual_fp_pose(long unit_index)
{
	short local = first_person_weapon_posed_index();
	long left;
	struct weapon_datum *weapon;
	struct weapon_definition *definition;
	struct animation_graph *graph;
	long model_index, graph_index;
	short animation_index, node_count;
	real_orientation orientations[MAXIMUM_NODES_PER_ANIMATION];
	struct real_matrix4x3 *matrices;

	if (local < 0 || local >= DUAL_FP_PLAYERS)
		return;
	dual_fp[local].posed = FALSE;
	if (!dual_fp_on())
		return;
	matrices = dual_fp[local].matrices;
	left = dual_wield_left_weapon(unit_index);
	if (left == NONE || !(weapon = weapon_try_and_get(left)))
	{
		dual_fp[local].weapon_index = NONE;
		return;
	}
	definition = HALO2_FIRST_PERSON_DEFINITION(weapon);
	model_index = h2_fp_model(definition, unit_index);
	graph_index = h2_fp_animations(definition, unit_index);
	if (model_index == NONE || graph_index == NONE)
		return;
	graph = animation_graph_definition_get(graph_index);

	/* (a new left weapon: its ready animation first, its tables made) */
	if (dual_fp[local].weapon_index != left)
	{
		dual_fp[local].weapon_index = left;
		dual_fp[local].animation_slot = dual_fp_animation(graph, _first_person_weapon_animation_ready) != NONE ?
			_first_person_weapon_animation_ready : NONE;
		dual_fp[local].frame = 0;
		dual_fp[local].last_tick = game_time_get();
		dual_fp[local].last_rounds = weapon->weapon.magazines[0].rounds_loaded;
		dual_fp[local].last_magazine_state = weapon->weapon.magazines[0].state;
		dual_fp[local].remap_valid = FALSE;
		if (dual_fp_logging())
			platform_log("h2 dual fp %ld: local %d draws its left weapon %08lx (%s)", (long)game_time_get(), (int)local,
				(unsigned long)left, tag_get_name(weapon->definition_index));
	}
	if (!dual_fp[local].remap_valid || dual_fp[local].remap_model != model_index || dual_fp[local].remap_graph != graph_index)
	{
		dual_fp[local].remap_valid = dual_fp_remap(model_index, graph_index, dual_fp[local].remap);
		dual_fp[local].remap_model = model_index;
		dual_fp[local].remap_graph = graph_index;
	}
	if (!dual_fp[local].remap_valid)
		return;
	while (dual_fp[local].last_tick < game_time_get())
	{
		dual_fp[local].last_tick++;
		dual_fp_advance(local, weapon, graph);
	}
	if (dual_fp[local].last_tick > game_time_get())
		dual_fp[local].last_tick = game_time_get();

	animation_index = dual_fp_animation(graph, dual_fp[local].animation_slot != NONE ? dual_fp[local].animation_slot : _first_person_weapon_animation_idle);
	if (animation_index == NONE)
		animation_index = dual_fp_animation(graph, _first_person_weapon_animation_idle);
	if (animation_index == NONE)
		return;
	{
		struct animation *animation = TAG_BLOCK_GET_ELEMENT(&graph->animations, animation_index, struct animation);
		short frame = (short)(animation->frame_count > 0 ? dual_fp[local].frame % animation->frame_count : 0);
		short ammunition = dual_fp_animation(graph, _first_person_weapon_animation_ammunition);

		if (animation->node_count > MAXIMUM_NODES_PER_ANIMATION || animation->node_count != graph->nodes.count)
			return;
		animation_get_node_orientations(NULL, animation, frame, orientations);
		if (ammunition != NONE)
		{
			struct animation *overlay = TAG_BLOCK_GET_ELEMENT(&graph->animations, ammunition, struct animation);

			if (overlay->node_count == graph->nodes.count && weapon->weapon.magazines[0].rounds_loaded < overlay->frame_count &&
				weapon->weapon.magazines[0].rounds_loaded >= 0)
			{
				overlay_animation_apply(overlay, weapon->weapon.magazines[0].rounds_loaded, orientations);
			}
		}
		dual_fp_sway_apply(local, graph, orientations);
	}
	node_count = (short)MIN(graph->nodes.count, MAXIMUM_NODES_PER_ANIMATION);
	animation_graph_node_matrices_from_orientations(graph_index, matrices, orientations, &render.camera.position,
		&render.camera.forward, &render.camera.up);
	halo2_first_person_offset(definition, matrices, node_count);
	dual_fp_mirror(matrices, node_count);
	if (!dual_fp_right_arm_old() && dual_fp_left_arm_from_right(graph_index, matrices, node_count))
		dual_fp_hide_arm(graph_index, matrices, node_count, 'r');
	else
		dual_fp_hide_arm(graph_index, matrices, node_count, 'l');
	dual_fp_reflect_gun(graph_index, matrices, node_count);
	fp_pose_log("left", graph_index, matrices, node_count);
	dual_fp[local].posed = TRUE;
}

/* the local player's left weapon if it was posed and is still held, NULL otherwise */
static struct weapon_definition *dual_fp_posed(short local, long unit_index)
{
	long left;

	if (local < 0 || local >= DUAL_FP_PLAYERS || !dual_fp[local].posed || !dual_fp[local].remap_valid || unit_index == NONE ||
		(left = dual_wield_left_weapon(unit_index)) == NONE || left != dual_fp[local].weapon_index || !weapon_try_and_get(left))
	{
		return NULL;
	}
	return weapon_definition_get(weapon_get(left)->definition_index);
}

void h2_dual_fp_draw(long unit_index, struct render_lighting const *lighting, struct render_model_effect const *model_effect)
{
	short local = first_person_weapon_drawn_slot(), n, part;
	struct weapon_definition *definition = dual_fp_posed(local, unit_index);
	struct animation_graph *graph;
	struct real_matrix4x3 model_matrices[MAXIMUM_NODES_PER_ANIMATION];
	struct model *model;
	long model_index;

	if (!definition || (model_index = h2_fp_model(definition, unit_index)) != dual_fp[local].remap_model)
		return;
	model = model_definition_get(model_index);
	graph = animation_graph_definition_get(dual_fp[local].remap_graph);
	/* the reflected gun, then the arm: a draw's faces all wind one way */
	for (part = 0; part < 2; part++)
	{
		for (n = 0; n < MIN(model->nodes.count, MAXIMUM_NODES_PER_ANIMATION); n++)
		{
			model_matrices[n] = dual_fp[local].matrices[dual_fp[local].remap[n]];
			if (dual_fp_arm_node(graph, dual_fp[local].remap[n]) != (part == 1))
				model_matrices[n].scale = 0.0f;
		}
		render_model(model_index, 0.0f, model_matrices, NULL, object_get_change_colors(unit_index),
			object_get_function_values(dual_fp[local].weapon_index), lighting, &render.camera.position, 0.0f, model_effect,
			dual_fp[local].weapon_index, 0, FLAG(DUAL_FP_RENDER_FIRST_PERSON_BIT));
	}
}

/* (rasterizer_xbox.c) whether the skinning now set is a reflected model's: its first shown node's frame left-handed */
static boolean dual_fp_skinning_reflected;

void h2_reflected_skinning(struct real_matrix4x3 const *matrices, short count)
{
	short n;

	dual_fp_skinning_reflected = FALSE;
	if (!dual_wield_units_ever)
		return;
	for (n = 0; n < count && matrices[n].scale == 0.0f; n++)
		;
	if (n < count)
	{
		real_vector3d up;

		cross_product3d(&matrices[n].forward, &matrices[n].left, &up);
		dual_fp_skinning_reflected = dot_product3d(&up, &matrices[n].up) < 0.0f;
	}
}

/* (rasterizer_xbox_draw_primitives.c) a reflected model's triangles wind the other way round: drawn with the culling the
other way round too. The culling to put back after the draw, 0 for none */
unsigned long h2_reflected_draw_begin(boolean model_vertices)
{
	DWORD cull = D3DCULL_NONE;

	if (!dual_fp_skinning_reflected || !model_vertices)
		return 0;
	IDirect3DDevice8_GetRenderState(global_d3d_device, D3DRS_CULLMODE, &cull);
	if (cull != D3DCULL_CW && cull != D3DCULL_CCW)
		return 0;
	IDirect3DDevice8_SetRenderState(global_d3d_device, D3DRS_CULLMODE, cull == D3DCULL_CW ? D3DCULL_CCW : D3DCULL_CW);
	return cull;
}

void h2_reflected_draw_end(unsigned long cull)
{
	if (cull)
		IDirect3DDevice8_SetRenderState(global_d3d_device, D3DRS_CULLMODE, cull);
}

/* (first_person_weapons.c) whether the weapon is the one shown in the local player's left hand */
boolean h2_dual_fp_is_left(short local, long weapon_index)
{
	long player_index;

	if (!dual_wield_units_ever || weapon_index == NONE || local < 0 || local >= DUAL_FP_PLAYERS ||
		dual_fp[local].weapon_index != weapon_index || (player_index = local_player_get_player_index(local)) == NONE)
	{
		return FALSE;
	}
	return dual_fp_posed(local, player_get(player_index)->unit_index) != NULL;
}

/* (first_person_weapons.c) the markers of a weapon shown in a local player's left hand, their nodes numbered from
MAXIMUM_NODES_PER_ANIMATION up (h2_dual_fp_node_matrix); 0 for any other weapon */
short h2_dual_fp_markers(long weapon_index, char const *name, struct object_marker *markers, short maximum_marker_count)
{
	short local, count, n;

	for (local = 0; local < DUAL_FP_PLAYERS; local++)
	{
		if (!h2_dual_fp_is_left(local, weapon_index) ||
			director_get_perspective(local) != _director_perspective_first_person)
		{
			continue;
		}
		count = model_get_marker_by_name(dual_fp[local].remap_model, name, NULL, dual_fp[local].remap,
			(short)MIN(animation_graph_definition_get(dual_fp[local].remap_graph)->nodes.count, MAXIMUM_NODES_PER_ANIMATION),
			dual_fp[local].matrices, FALSE, markers, maximum_marker_count);
		for (n = 0; n < count; n++)
			markers[n].node_index += MAXIMUM_NODES_PER_ANIMATION;
		return count;
	}
	return 0;
}

/* (first_person_weapons.c) the matrix of a node h2_dual_fp_markers numbered: the last one made if the weapon has gone */
struct real_matrix4x3 *h2_dual_fp_node_matrix(short local, short node_index)
{
	return &dual_fp[PIN(local, 0, DUAL_FP_PLAYERS - 1)].matrices[(node_index - MAXIMUM_NODES_PER_ANIMATION) & (MAXIMUM_NODES_PER_ANIMATION - 1)];
}

/* (object_lights.c) a Halo 2 lens flare its tag keeps off first-person weapons (the level builder's mark, its flags' top
bit: the plasma weapons' heat flares), on a weapon a local player holds and sees in first person */
boolean h2_flare_hidden(void const *lens_flare, long object_index)
{
	boolean halo3_mode_active(void);

	return (*(word const *)((byte const *)lens_flare + 0x30) & 0x8000) != 0 && h2_rules_level_fast() && !halo3_mode_active() &&
		object_index != NONE && object_try_and_get_and_verify_type(object_index, _object_mask_weapon) &&
		first_person_weapon_get_local_index(object_index) != NONE;
}
