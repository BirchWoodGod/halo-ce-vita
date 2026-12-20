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
one HALO2 hook), with the same lighting and effect. Only on a Halo 2 level,
only while the local player's unit holds a left weapon (h2_dual_wield.c).
HALO_H2_DUAL_FP=0: not drawn.
*/

#include "cseries.h"
#include "units/dual_wield.h"

#include "game/game.h"
#include "game/players.h"
#include "items/weapon_definitions.h"
#include "items/weapons.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "models/models.h"
#include "objects/objects.h"
#include "rasterizer/rasterizer_model_types.h"
#include "render/render.h"
#include "units/units.h"
#include "h2_level_fast.h"

#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
void halo2_first_person_offset(struct weapon_definition const *weapon_definition, struct real_matrix4x3 *node_matrices, long node_count);

enum
{
	DUAL_FP_PLAYERS = 4,
	/* (models.c's render model flag: drawn in first person) */
	DUAL_FP_RENDER_FIRST_PERSON_BIT = 3,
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
} dual_fp[DUAL_FP_PLAYERS];

static boolean dual_fp_on(void)
{
	static int answer = -1;

	if (answer < 0)
		answer = getenv("HALO_H2_DUAL_FP") && !atoi(getenv("HALO_H2_DUAL_FP")) ? 0 : 1;
	return answer == 1 && h2_scripts_level_fast();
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

/* (first_person_weapons.c) on a Halo 2 level, the blend into a first-person animation as Halo 2's: kind 0 cut (fire,
misfire, overheat, ready, the end of a reload), 1 four updates (melee, reloads), 2 eight (the rest); elsewhere the
engine's own frames. HALO_H2_FP_BLEND=0: the engine's own everywhere */
short h2_fp_blend_frames(short kind, short frames)
{
	static int answer = -1;
	boolean halo3_mode_active(void);

	if (answer < 0)
		answer = getenv("HALO_H2_FP_BLEND") && !atoi(getenv("HALO_H2_FP_BLEND")) ? 0 : 1;
	if (answer != 1 || !h2_scripts_level_fast() || halo3_mode_active())
		return frames;
	return kind == 0 ? 0 : kind == 1 ? 4 : 8;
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
		/* (the left axis negated back: each node's frame stays right-handed, so the faces keep their winding - this
		engine's model pass culls by winding, and a reflected frame drew the weapon inside out. Halo 2 reflects the
		model itself; here a symmetric weapon looks the same, its parts on their own sides) */
		m->left.i = -m->left.i, m->left.j = -m->left.j, m->left.k = -m->left.k;
		along = 2.0f * ((m->position.x - render.camera.position.x) * left.i + (m->position.y - render.camera.position.y) * left.j +
			(m->position.z - render.camera.position.z) * left.k);
		m->position.x -= left.i * along, m->position.y -= left.j * along, m->position.z -= left.k * along;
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

/* (first_person_weapons.c, HALO2_HOOK_FP_OFFSET: the right weapon's pose) while dual wielding, the right weapon's
other arm not drawn */
void h2_dual_fp_right_arm(struct weapon_definition const *definition, struct real_matrix4x3 *matrices, long count)
{
	long player_index, unit_index;

	if (render.local_player_index < 0 || !dual_fp_on() || !dual_wield_units_ever ||
		definition->weapon.interface_definition.first_person_animations.index == NONE ||
		(player_index = local_player_get_player_index(render.local_player_index)) == NONE ||
		(unit_index = player_get(player_index)->unit_index) == NONE || dual_wield_left_weapon(unit_index) == NONE)
	{
		return;
	}
	dual_fp_hide_arm(definition->weapon.interface_definition.first_person_animations.index, matrices, count, 'l');
}

void h2_dual_fp_draw(long unit_index, struct render_lighting const *lighting, struct render_model_effect const *model_effect)
{
	short local = render.local_player_index;
	long left;
	struct weapon_datum *weapon;
	struct weapon_definition *definition;
	struct animation_graph *graph;
	long model_index, graph_index;
	short animation_index, node_count, n;
	real_orientation orientations[MAXIMUM_NODES_PER_ANIMATION];
	struct real_matrix4x3 matrices[MAXIMUM_NODES_PER_ANIMATION], model_matrices[MAXIMUM_NODES_PER_ANIMATION];

	if (local < 0 || local >= DUAL_FP_PLAYERS || !dual_fp_on())
		return;
	left = dual_wield_left_weapon(unit_index);
	if (left == NONE || !(weapon = weapon_try_and_get(left)))
	{
		dual_fp[local].weapon_index = NONE;
		return;
	}
	definition = weapon_definition_get(weapon->definition_index);
	model_index = definition->weapon.interface_definition.first_person_model.index;
	graph_index = definition->weapon.interface_definition.first_person_animations.index;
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
	{
		struct model *model = model_definition_get(model_index);

		for (n = 0; n < MIN(model->nodes.count, MAXIMUM_NODES_PER_ANIMATION); n++)
			model_matrices[n] = matrices[dual_fp[local].remap[n]];
	}
	render_model(model_index, 0.0f, model_matrices, NULL, object_get_change_colors(unit_index), object_get_function_values(left),
		lighting, &render.camera.position, 0.0f, model_effect, left, 0, FLAG(DUAL_FP_RENDER_FIRST_PERSON_BIT));
}
