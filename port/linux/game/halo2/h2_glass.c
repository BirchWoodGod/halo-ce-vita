/*
H2_GLASS.C

port (h2-build10): Halo 2's breakable glass on a Halo 2 level. Built from the
behaviour spec only (work/spec/h2/breakable-glass.md BG-1..BG-22, answers.md
R9-1); HALO_H2_GLASS=0 = as before (h2-build9: Halo 1's rules).

The level builder (h2_level.c) already writes a Halo 2 BSP's panes as this
engine's breakable surfaces - the structure's own at their pane numbers, then
every placed instance's (an 'inst' mark, its pane among the instance's, the
instance's position and definition in the entry's unused longs) - and splits
the render triangles by pane, so a pane's bit in breakable_surfaces.c's
per-BSP flags (game state: saved with checkpoints, kept per BSP, reset at map
start, the scripts' enable and reset) hides its triangles (structure_render.c).
What is here:

- BG-9..BG-11, BG-13: one test a hit, no damage that adds up: chance = the
  hit's damage (this engine's draw, scaled as it scales it) x the damage
  effect's modifier for the pane's material (the made Halo 2 effects carry
  Halo 2's table there - the brittle_glass column) / 1.0 (globals\glass's
  maximum vitality, BG-8); the pane breaks when the chance is at least a
  uniform random number 0..1.
- BG-12: a blast tests every pane whose polygon (its collision surfaces)
  comes within the effect's outer radius, by the pane's NEAREST point, with
  the damage there (combat-damage.md D-12: lower + (upper - lower) s, s by the
  distance between the inner and outer radius, a hard edge at the outer).
- BG-1, BG-2, BG-16, BG-19: an instance's panes. A hit on a placed instance's
  collision object (h2\instances\N, its pane surfaces flagged breakable with
  their pane among the instance's, material "breakable D") finds the BSP's
  entry for (that instance, that pane) and tests it; a broken pane's surfaces
  leave the object's collision (collision_models.c asks h2_glass_object_*:
  the object's own pane flags, bit = its local pane) - rounds and the player
  pass through.
- BG-15, BG-17: the break's effects, Halo 2's: glass_break_large at the hit
  and globals\glass's particle system over the pane on a 0.25 wu grid - the
  shards, 0.05 to 0.15 wu, each bursting into glass_break_death's small
  fragments as it ends or meets the level (h2_effects.c makes it the effect
  "h2\globals\glass"); this engine's Halo 1 shards (globals' glass
  material) are not played on a Halo 2 level.
- The player's melee meeting an instance's pane (no target needed) breaks it.
- A network game: the host's tests alone break panes. Each break goes to the
  clients as network_coop.c's surface note - in co-op and, on a Halo 2
  level, in a versus game too (the note at the hit as it breaks, three
  ticks' messages; the broken panes again a few at a time in rotation,
  without shards, for a machine that joined since or lost the note). A
  client's own tests break nothing: its random numbers are not the host's.

HALO_H2_GLASS_LOG=1: a line per test and per break, the broken panes after
each change and every ten seconds of a network game.
HALO_H2_GLASS_TEST_BREAK=<seconds> (tests): in a network game, every that
many seconds each machine breaks its lowest intact pane as a hit at its
middle would - the host's breaks, a client's is refused.
*/

#include "cseries.h"
#include "effects/effects.h"
#include "game/game.h"
#include "game/game_globals.h"
#include "math/real_math.h"
#include "objects/damage.h"
#include "objects/damage_effect_definitions.h"
#include "objects/damage_resistances.h"
#include "objects/object_definitions.h"
#include "objects/objects.h"
#include "physics/breakable_surfaces.h"
#include "physics/collision_bsp.h"
#include "physics/collision_bsp_definitions.h"
#include "physics/collision_model_definitions.h"
#include "physics/collision_models.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "structures/structure_bsp_definitions.h"
#include "tag_files/tag_groups.h"

#include "h2_sound.h"

#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef HALO_LINUX
#include "render_epoch.h" /* HALO_ENV_ONCE */
boolean tag_index_is_group(long tag_index, long group_tag);
#endif

#define H2_ALIGN __attribute__((force_align_arg_pointer))

void platform_log(char const *format, ...);
boolean h2_damage_rules(void);
void network_coop_note_surface_broken(short breakable_surface_index, real_point3d const *epicenter);
extern unsigned long halo_map_generation;

enum
{
	GLASS_INSTANCE_MARK = 0x696E7374,  /* 'inst': h2_level.c's H2_BREAKABLE_INSTANCE_MARK */
	GLASS_MAXIMUM_LOCAL = 32,          /* (an instance's panes: retail at most 8, BG-19) */
	GLASS_MAXIMUM_POLYGON = 32,
	GLASS_OBJECT_SLOTS = 4096,
	GLASS_SURFACE_BREAKABLE = 1 << 3,  /* collision_bsp.c's _collision_surface_breakable_bit */
};

/* ---------- the switch */

H2_ALIGN boolean h2_glass_on(void)
{
	static int off = -1;

	if (off < 0)
		off = HALO_ENV_ONCE("HALO_H2_GLASS") && atoi(HALO_ENV_ONCE("HALO_H2_GLASS")) == 0;
	return !off && h2_damage_rules();
}

static boolean glass_log(void)
{
	static int on = -1;

	if (on < 0)
		on = HALO_ENV_ONCE("HALO_H2_GLASS_LOG") && atoi(HALO_ENV_ONCE("HALO_H2_GLASS_LOG")) != 0;
	return on;
}

/* ---------- the BSP's pane table */

static struct structure_breakable_surface *glass_entry(short index)
{
	struct structure_bsp *bsp = global_structure_bsp_get();

	if (!bsp || index < 0 || index >= bsp->breakable_surfaces.count || index >= MAXIMUM_BREAKABLE_SURFACES_PER_MAP)
		return NULL;
	return TAG_BLOCK_GET_ELEMENT(&bsp->breakable_surfaces, index, struct structure_breakable_surface);
}

static boolean glass_entry_is_instance(struct structure_breakable_surface const *entry)
{
	return entry && (unsigned long)entry->unused[0] == GLASS_INSTANCE_MARK;
}

/* (audit M6) a log's words naming an instance pane's placement - its instance number in the BSP's placements (the
level file's 0x2C; level files before 322 carry none) and its pane among the instance's - so retail's bit can be read */
static char const *glass_instance_text(short index)
{
	static char text[64];
	struct structure_breakable_surface const *entry = glass_entry(index);

	if (!glass_entry_is_instance(entry))
		return "";
	snprintf(text, sizeof(text), " (instance %ld, its pane %ld)", (long)entry->unused[6], (long)entry->unused[1]);
	return text;
}

static short glass_pane_count(void)
{
	struct structure_bsp *bsp = global_structure_bsp_get();

	return bsp ? (short)MIN(bsp->breakable_surfaces.count, MAXIMUM_BREAKABLE_SURFACES_PER_MAP) : 0;
}

/* ---------- instance objects: which of the BSP's panes an object's are */

/* the instance definition D whose panes OBJECT's collision carries (its
material "breakable D"), NONE: none */
static long glass_object_definition(long object_index, struct collision_model const **model_out)
{
	struct object_datum *object = object_try_and_get(object_index);
	struct object_definition *definition;
	struct collision_model const *model;
	long k;

	if (!object || (object->object.type != _object_type_scenery && object->object.type != _object_type_machine))
		return NONE;
	definition = object_definition_get(object->definition_index);
	if (!definition || definition->object.collision_model.index == NONE)
		return NONE;
	model = collision_model_definition_get(definition->object.collision_model.index);
	if (!model)
		return NONE;
	for (k = 1; k < model->resistance.materials.count; k++)
	{
		struct damage_resistance_material const *material = TAG_BLOCK_GET_ELEMENT(&model->resistance.materials, k,
			struct damage_resistance_material);

		if (!strncmp(material->name, "breakable ", 10))
		{
			if (model_out)
				*model_out = model;
			return atol(material->name + 10);
		}
	}
	return NONE;
}

/* per object (by its index's slot): the BSP's pane of each of its local
panes, worked out once a BSP and map */
static struct
{
	long object_index;
	short bsp;
	unsigned long generation;
	short count;                       /* (its local panes + 1 past the last; 0 none) */
	short pane[GLASS_MAXIMUM_LOCAL];   /* (NONE: no entry) */
	byte flags[GLASS_MAXIMUM_LOCAL / 8];
} glass_objects[GLASS_OBJECT_SLOTS];

static short glass_object_panes(long object_index, short **panes)
{
	unsigned long slot = ((unsigned long)object_index & 0xFFFFUL) % GLASS_OBJECT_SLOTS;
	struct object_datum *object;
	long definition;
	short count = 0, i, n;

	if (glass_objects[slot].object_index == object_index && glass_objects[slot].bsp == global_structure_bsp_index &&
		glass_objects[slot].generation == halo_map_generation)
	{
		*panes = glass_objects[slot].pane;
		return glass_objects[slot].count;
	}
	glass_objects[slot].object_index = object_index;
	glass_objects[slot].bsp = global_structure_bsp_index;
	glass_objects[slot].generation = halo_map_generation;
	glass_objects[slot].count = 0;
	for (i = 0; i < GLASS_MAXIMUM_LOCAL; i++)
		glass_objects[slot].pane[i] = NONE;
	*panes = glass_objects[slot].pane;
	definition = glass_object_definition(object_index, NULL);
	object = object_try_and_get(object_index);
	if (definition == NONE || !object)
		return 0;
	n = glass_pane_count();
	for (i = 0; i < n; i++)
	{
		struct structure_breakable_surface *entry = glass_entry(i);
		real dx, dy, dz;
		long local;

		if (!glass_entry_is_instance(entry) || entry->unused[5] != definition)
			continue;
		dx = *(real *)&entry->unused[2] - object->object.position.x;
		dy = *(real *)&entry->unused[3] - object->object.position.y;
		dz = *(real *)&entry->unused[4] - object->object.position.z;
		local = entry->unused[1];
		if (dx * dx + dy * dy + dz * dz > 0.05f * 0.05f || local < 0 || local >= GLASS_MAXIMUM_LOCAL)
			continue;
		glass_objects[slot].pane[local] = i;
		if (local + 1 > count)
			count = (short)(local + 1);
	}
	glass_objects[slot].count = count;
	if (count && glass_log())
		platform_log("h2 glass: object %08lx (%s) holds %d panes (definition %ld)", (unsigned long)object_index,
			tag_get_name(object->definition_index), (int)count, definition);
	return count;
}

/* (collision_models.c) how many of OBJECT's local panes its collision tests
filter (0: none - every surface solid) */
H2_ALIGN short h2_glass_object_pane_count(long object_index)
{
	short *panes;

	if (object_index == NONE || !h2_glass_on())
		return 0;
	return glass_object_panes(object_index, &panes);
}

/* (collision_models.c) OBJECT's pane flags: bit L set = its local pane L
intact (the BSP's bit for that pane) */
H2_ALIGN byte const *h2_glass_object_pane_flags(long object_index)
{
	/* (audit L11: read as a long by the collision filter - long-aligned) */
	static byte all[GLASS_MAXIMUM_LOCAL / 8] __attribute__((aligned(4))) = { 0xFF, 0xFF, 0xFF, 0xFF };
	static __thread byte flags[GLASS_MAXIMUM_LOCAL / 8] __attribute__((aligned(4)));
	short *panes, count, k;

	if (object_index == NONE || !h2_glass_on() || (count = glass_object_panes(object_index, &panes)) == 0)
		return all;
	memset(flags, 0, sizeof(flags));
	for (k = 0; k < count; k++)
	{
		if (panes[k] == NONE || breakable_surface_extant(panes[k]))
			flags[k >> 3] |= (byte)(1 << (k & 7));
	}
	return flags;
}

/* the object holding the BSP's instance pane INDEX (and its local pane), NONE none */
static long glass_pane_object(short index, long *local_out)
{
	struct structure_breakable_surface *entry = glass_entry(index);
	struct object_iterator iterator;
	struct object_datum *object;
	real_point3d at;

	if (!glass_entry_is_instance(entry))
		return NONE;
	at.x = *(real *)&entry->unused[2];
	at.y = *(real *)&entry->unused[3];
	at.z = *(real *)&entry->unused[4];
	object_iterator_new(&iterator, _object_mask_scenery | _object_mask_machine, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		short *panes, count;

		if (fabsf(object->object.position.x - at.x) > 0.05f || fabsf(object->object.position.y - at.y) > 0.05f ||
			fabsf(object->object.position.z - at.z) > 0.05f)
			continue;
		count = glass_object_panes(iterator.index, &panes);
		if (entry->unused[1] >= 0 && entry->unused[1] < count && panes[entry->unused[1]] == index)
		{
			*local_out = entry->unused[1];
			return iterator.index;
		}
	}
	return NONE;
}

/* ---------- polygons */

/* a surface's polygon (its edge ring), world space through MATRIX (NULL: as is); its vertex count */
static short glass_surface_polygon(struct collision_bsp const *bsp, long surface_index, real_matrix4x3 const *matrix,
	real_point3d points[GLASS_MAXIMUM_POLYGON])
{
	struct collision_surface const *surface;
	long edge_index;
	short count = 0;

	if (!collision_bsp_valid_surface_index(bsp, surface_index))
		return 0;
	surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);
	edge_index = surface->first_edge_index;
	if (!collision_surface_edge_ring_continues(bsp, edge_index, 0))
		return 0;
	do
	{
		struct collision_edge const *edge = TAG_BLOCK_GET_ELEMENT(&bsp->edges, edge_index, struct collision_edge);
		boolean reverse = edge->surface_indices[1] == surface_index;
		real_point3d const *point = &TAG_BLOCK_GET_ELEMENT(&bsp->vertices, edge->vertex_indices[!reverse], struct collision_vertex)->point;

		if (matrix)
			matrix4x3_transform_point(matrix, point, &points[count]);
		else
			points[count] = *point;
		count++;
		edge_index = edge->edge_indices[reverse];
	}
	while (edge_index != surface->first_edge_index && count < GLASS_MAXIMUM_POLYGON &&
		collision_surface_edge_ring_continues(bsp, edge_index, count));
	return count;
}

static real glass_segment_distance(real_point3d const *p, real_point3d const *a, real_point3d const *b)
{
	real_vector3d ab, ap;
	real t, length;
	real_point3d q;

	vector_from_points3d(a, b, &ab);
	vector_from_points3d(a, p, &ap);
	length = dot_product3d(&ab, &ab);
	t = length > 0.0f ? PIN(dot_product3d(&ap, &ab) / length, 0.0f, 1.0f) : 0.0f;
	point_from_line3d(a, &ab, t, &q);
	return distance3d(p, &q);
}

/* the distance from P to the (convex) polygon's nearest point */
static real glass_polygon_distance(real_point3d const *p, real_point3d const *points, short count)
{
	real_vector3d a, b, n;
	real best = 1e30f, plane, length;
	boolean inside = TRUE;
	short k;

	if (count < 3)
		return best;
	vector_from_points3d(&points[0], &points[1], &a);
	vector_from_points3d(&points[0], &points[2], &b);
	cross_product3d(&a, &b, &n);
	length = magnitude3d(&n);
	for (k = 0; k < count; k++)
	{
		real_point3d const *c = &points[k], *d = &points[(k + 1) % count];
		real_vector3d edge, to, side;
		real distance = glass_segment_distance(p, c, d);

		if (distance < best)
			best = distance;
		vector_from_points3d(c, d, &edge);
		vector_from_points3d(c, p, &to);
		cross_product3d(&edge, &to, &side);
		if (length > 0.0f && dot_product3d(&side, &n) < 0.0f)
			inside = FALSE;
	}
	if (inside && length > 0.0f)
	{
		real_vector3d to;

		vector_from_points3d(&points[0], p, &to);
		plane = fabsf(dot_product3d(&to, &n) / length);
		if (plane < best)
			best = plane;
	}
	return best;
}

/* the BSP's pane INDEX's nearest point to P (structure surfaces, or its
instance object's); also its middle and a seed point for the shards */
static real glass_pane_distance(short index, real_point3d const *p)
{
	struct structure_breakable_surface *entry = glass_entry(index);
	real best = 1e30f;
	real_point3d points[GLASS_MAXIMUM_POLYGON];

	if (!entry)
		return best;
	if (!glass_entry_is_instance(entry))
	{
		struct collision_bsp *bsp = global_collision_bsp_get();
		long s;

		for (s = 0; bsp && s < bsp->surfaces.count; s++)
		{
			struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, s, struct collision_surface);
			short count;
			real d;

			if (!(surface->flags & GLASS_SURFACE_BREAKABLE) || surface->breakable_surface_index != index)
				continue;
			count = glass_surface_polygon(bsp, s, NULL, points);
			d = glass_polygon_distance(p, points, count);
			if (d < best)
				best = d;
		}
	}
	else
	{
		long local = NONE, object_index = glass_pane_object(index, &local);
		struct collision_model_instance instance;

		if (object_index != NONE && collision_model_instance_new(&instance, object_index) && instance.node_count > 0)
		{
			struct collision_node const *node = TAG_BLOCK_GET_ELEMENT(&instance.model->nodes, 0, struct collision_node);
			struct collision_bsp const *bsp = node->bsps.count > 0 ? TAG_BLOCK_GET_ELEMENT(&node->bsps, 0, struct collision_bsp) : NULL;
			long s;

			for (s = 0; bsp && s < bsp->surfaces.count; s++)
			{
				struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, s, struct collision_surface);
				short count;
				real d;

				if (!(surface->flags & GLASS_SURFACE_BREAKABLE) || surface->breakable_surface_index != local)
					continue;
				count = glass_surface_polygon(bsp, s, &instance.matrices[0], points);
				d = glass_polygon_distance(p, points, count);
				if (d < best)
					best = d;
			}
		}
	}
	return best;
}

/* ---------- the log's broken panes (one machine's against another's) */

static void glass_log_state(void)
{
	char text[1100];
	short index, count = glass_pane_count(), broken = 0;
	size_t used = 0;

	if (!glass_log())
		return;
	text[0] = 0;
	for (index = 0; index < count; index++)
	{
		if (breakable_surface_extant(index))
			continue;
		broken++;
		if (used + 8 < sizeof(text))
			used += (size_t)snprintf(text + used, sizeof(text) - used, " %d", (int)index);
	}
	platform_log("h2 glass: tick %ld state: %d of %d panes broken:%s", (long)game_time_get(), (int)broken, (int)count, text);
}

/* ---------- the break */

static void glass_effect_at(long definition, real_point3d const *point, real_vector3d const *direction)
{
	char const *locations[1] = { "" };
	real_vector3d forward = *direction;

	if (normalize3d(&forward) == 0.0f)
		forward = *global_up3d;
	effect_new_unattached_from_markers(definition, NONE, NULL, 1, locations, point, &forward, 1.0f, 1.0f, NULL, NULL, FALSE);
}

/* the pane's shards: globals\glass's particles on a 0.25 wu grid over each
of its polygons (at most 48 places a pane), each moving along the hit's way
and outward from it, the break sound at the hit (BG-17) */
static void glass_break_effects(short index, real_point3d const *hit, real_vector3d const *direction)
{
	struct structure_breakable_surface *entry = glass_entry(index);
	long shards = tag_loaded('effe', "h2\\globals\\glass");
	long impact = tag_loaded('effe', "h2\\effects\\impact\\impact_bullet_large\\brittle_glass");
	real_point3d points[GLASS_MAXIMUM_POLYGON];
	short emitted = 0;

	h2_sound_play_at("materials\\brittle\\glass\\glass_break_large", hit);
	/* (the props resting on the pane fall: ragdolls_props.c) */
	if (entry)
		ragdolls_props_note_surface_broken(&entry->centroid, entry->bounding_radius);
	if (impact != NONE)
		glass_effect_at(impact, hit, direction);
	if (shards == NONE)
		return;
	{
		struct collision_bsp const *bsp = NULL;
		real_matrix4x3 const *matrix = NULL;
		long local = index, s;
		struct collision_model_instance instance;

		if (glass_entry_is_instance(entry))
		{
			long object_index = glass_pane_object(index, &local);

			if (object_index != NONE && collision_model_instance_new(&instance, object_index) && instance.node_count > 0)
			{
				struct collision_node const *node = TAG_BLOCK_GET_ELEMENT(&instance.model->nodes, 0, struct collision_node);

				bsp = node->bsps.count > 0 ? TAG_BLOCK_GET_ELEMENT(&node->bsps, 0, struct collision_bsp) : NULL;
				matrix = &instance.matrices[0];
			}
		}
		else
			bsp = global_collision_bsp_get();
		for (s = 0; bsp && s < bsp->surfaces.count && emitted < 48; s++)
		{
			struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, s, struct collision_surface);
			short count, k;
			real_vector3d u, v, n;
			real lu, lv, a, b, umin = 1e30f, umax = -1e30f, vmin = 1e30f, vmax = -1e30f;

			if (!(surface->flags & GLASS_SURFACE_BREAKABLE) || surface->breakable_surface_index != local)
				continue;
			count = glass_surface_polygon(bsp, s, matrix, points);
			if (count < 3)
				continue;
			vector_from_points3d(&points[0], &points[1], &u);
			vector_from_points3d(&points[0], &points[2], &v);
			cross_product3d(&u, &v, &n);
			cross_product3d(&n, &u, &v);
			lu = normalize3d(&u);
			lv = normalize3d(&v);
			if (lu == 0.0f || lv == 0.0f)
				continue;
			for (k = 0; k < count; k++)
			{
				real_vector3d to;

				vector_from_points3d(&points[0], &points[k], &to);
				umin = MIN(umin, dot_product3d(&to, &u));
				umax = MAX(umax, dot_product3d(&to, &u));
				vmin = MIN(vmin, dot_product3d(&to, &v));
				vmax = MAX(vmax, dot_product3d(&to, &v));
			}
			for (a = umin + 0.125f; a < umax && emitted < 48; a += 0.25f)
			{
				for (b = vmin + 0.125f; b < vmax && emitted < 48; b += 0.25f)
				{
					real_point3d at = points[0];

					point_from_line3d(&at, &u, a, &at);
					point_from_line3d(&at, &v, b, &at);
					if (glass_polygon_distance(&at, points, count) > 0.01f)
						continue;
					{
						real_vector3d way = *direction, outward;

						normalize3d(&way);
						vector_from_points3d(hit, &at, &outward);
						if (normalize3d(&outward) != 0.0f)
							add_vectors3d(&way, &outward, &way);
						glass_effect_at(shards, &at, &way);
					}
					emitted++;
				}
			}
		}
	}
}

/* the BSP's pane INDEX broken: its bit, Halo 2's effects, the co-op clients told */
static void glass_break(short index, real_point3d const *hit, real_vector3d const *direction, char const *why)
{
	long *flags = (long *)breakable_surface_flags_get();

	if (index < 0 || index >= MAXIMUM_BREAKABLE_SURFACES_PER_MAP || !breakable_surface_extant(index))
		return;
	/* (a network game's client: the host's test decides, and its break comes
	as network_coop.c's note - this machine's random numbers are its own) */
	if (game_connection() == _game_connection_network_client)
	{
		if (glass_log())
			platform_log("h2 glass: tick %ld pane %d not broken here (%s): the host decides", (long)game_time_get(), (int)index, why);
		return;
	}
	breakable_surface_get(index)->vitality = 0.0f;
	BIT_VECTOR_SET_FLAG(flags, index, FALSE);
	if (glass_log())
		platform_log("h2 glass: tick %ld pane %d broken (%s) at %.2f %.2f %.2f", (long)game_time_get(), (int)index, why,
			hit->x, hit->y, hit->z);
	glass_break_effects(index, hit, direction);
	network_coop_note_surface_broken(index, hit);
	glass_log_state();
}

/* (breakable_surfaces.c, a networked break on a co-op client) the shards
Halo 2's; TRUE: played here */
H2_ALIGN boolean h2_glass_break_effect(short index, struct damage_data const *damage)
{
	if (!h2_glass_on() || !damage)
		return FALSE;
	if (glass_log())
		platform_log("h2 glass: tick %ld pane %d broken (the host's) at %.2f %.2f %.2f", (long)game_time_get(), (int)index,
			damage->epicenter.x, damage->epicenter.y, damage->epicenter.z);
	glass_break_effects(index, &damage->epicenter, &damage->direction);
	glass_log_state();
	return TRUE;
}

/* (network_coop.c, a client) the host's pane INDEX, broken some time ago
(its rotation, for a machine that joined since or lost the note): its bit
alone, no shards; TRUE: done here (FALSE: not a Halo 2 level's - the
engine's own break) */
H2_ALIGN boolean h2_glass_net_set_broken(short index)
{
	if (!h2_glass_on())
		return FALSE;
	if (glass_entry(index) && breakable_surface_extant(index))
	{
		breakable_surface_get(index)->vitality = 0.0f;
		BIT_VECTOR_SET_FLAG((long *)breakable_surface_flags_get(), index, FALSE);
		if (glass_log())
			platform_log("h2 glass: tick %ld pane %d broken (the host's, from its rotation)", (long)game_time_get(), (int)index);
		glass_log_state();
	}
	return TRUE;
}

/* (network_coop.c, each machine after each tick of a network game) the
tests' break and the log's broken panes */
H2_ALIGN void h2_glass_net_tick(void)
{
	static int interval = -1;
	long time = game_time_get();

	if (interval < 0)
	{
		char const *text = HALO_ENV_ONCE("HALO_H2_GLASS_TEST_BREAK");

		interval = text ? (int)(atof(text) * 30.0) : 0;
		if (interval < 0)
			interval = 0;
	}
	if ((!interval && !glass_log()) || !h2_glass_on() || time <= 0)
		return;
	if (interval && time % interval == 0)
	{
		short index, count = glass_pane_count();

		for (index = 0; index < count && !breakable_surface_extant(index); index++)
			;
		if (index < count)
			glass_break(index, &glass_entry(index)->centroid, global_up3d, "test");
	}
	if (glass_log() && time % 300 == 0)
		glass_log_state();
}

/* BG-9: one test - the hit's points x the effect's modifier for MATERIAL_TYPE / 1.0 against random */
static boolean glass_test(struct damage_data const *damage, real points, short material_type, short index, char const *why)
{
	struct damage_effect_definition *definition;
	real factor = 1.0f, chance, roll;

	if (!tag_index_is_group(damage->definition_index, DAMAGE_EFFECT_DEFINITION_TAG))
		return FALSE;
	definition = damage_effect_definition_get(damage->definition_index);
	if (material_type >= 0 && material_type < NUMBER_OF_MATERIAL_TYPES)
		factor = definition->damage.material_modifiers[material_type];
	chance = points * factor / 1.0f;
	roll = real_random();
	if (glass_log())
		platform_log("h2 glass: tick %ld pane %d %s by %s: %.2f points x %.2f (material %d) = %.3f vs %.3f%s", (long)game_time_get(),
			(int)index, why, tag_get_name(damage->definition_index), points, factor, (int)material_type, chance, roll,
			chance >= roll ? " BREAKS" : "");
	return chance >= roll;
}

/* a hit's points as this engine draws them (damage.c's lerp by the damage's scale) */
static real glass_hit_points(struct damage_data const *damage)
{
	struct damage_definition const *definition = &damage_effect_definition_get(damage->definition_index)->damage;
	real draw = real_random_range(definition->damage_lower_bound, definition->damage_upper_bound);

	return ((1.0f - damage->scale) * definition->damage_minimum + draw * damage->scale) * damage->multiplier;
}

/* the pane's material type: its seed surface's structure collision material (the structure's), its object's (an instance's) */
static short glass_pane_material(short index)
{
	struct structure_breakable_surface *entry = glass_entry(index);
	struct structure_bsp *structure = global_structure_bsp_get();
	struct collision_bsp *bsp = global_collision_bsp_get();

	if (!entry)
		return NONE;
	if (!glass_entry_is_instance(entry))
	{
		struct collision_surface const *surface;

		if (!bsp || !collision_bsp_valid_surface_index(bsp, entry->collision_surface_index))
			return NONE;
		surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, entry->collision_surface_index, struct collision_surface);
		if (surface->material_index < 0 || surface->material_index >= structure->collision_materials.count)
			return NONE;
		return TAG_BLOCK_GET_ELEMENT(&structure->collision_materials, surface->material_index,
			struct structure_collision_material)->runtime_physics_material_type;
	}
	{
		long local = NONE, object_index = glass_pane_object(index, &local);
		struct collision_model const *model = NULL;

		if (object_index == NONE || glass_object_definition(object_index, &model) == NONE || !model ||
			model->resistance.materials.count < 2)
			return NONE;
		return TAG_BLOCK_GET_ELEMENT(&model->resistance.materials, 1, struct damage_resistance_material)->material_type;
	}
}

/* (breakable_surfaces.c's breakable_surface_damage, the structure's pane
hit by a round or a melee) TRUE: Halo 2's rule decided it */
H2_ALIGN boolean h2_glass_damage(short index, struct damage_data *damage, long seed_surface_index)
{
	(void)seed_surface_index;
	if (!h2_glass_on())
		return FALSE;
	if (glass_log())
		platform_log("h2 glass: tick %ld structure pane %d hit (of %d, intact %d, effect %s)", (long)game_time_get(), (int)index,
			(int)glass_pane_count(), index >= 0 && index < MAXIMUM_BREAKABLE_SURFACES_PER_MAP ? (int)breakable_surface_extant(index) : -1,
			tag_index_is_group(damage->definition_index, DAMAGE_EFFECT_DEFINITION_TAG) ? tag_get_name(damage->definition_index) : "none");
	if (index == NONE || index < 0 || index >= MAXIMUM_BREAKABLE_SURFACES_PER_MAP || !breakable_surface_extant(index) ||
		!tag_index_is_group(damage->definition_index, DAMAGE_EFFECT_DEFINITION_TAG))
		return TRUE;
	if (glass_test(damage, glass_hit_points(damage), damage->material_type, index, "hit"))
		glass_break(index, &damage->epicenter, &damage->direction, "hit");
	return TRUE;
}

/* (projectiles.c, a round that struck an object) an instance's pane struck: Halo 2's test */
H2_ALIGN void h2_glass_object_hit(struct collision_result const *collision, struct damage_data const *damage)
{
	short *panes, count;

	if (!collision || collision->type != _collision_result_object || !(collision->flags & GLASS_SURFACE_BREAKABLE) ||
		!h2_glass_on())
		return;
	count = glass_object_panes(collision->object_index, &panes);
	if (collision->breakable_surface_index >= count || panes[collision->breakable_surface_index] == NONE ||
		!breakable_surface_extant(panes[collision->breakable_surface_index]))
		return;
	{
		struct damage_data hit = *damage;

		hit.epicenter = collision->point;
		if (glass_test(&hit, glass_hit_points(&hit), collision->material_type, panes[collision->breakable_surface_index], "instance hit"))
			glass_break(panes[collision->breakable_surface_index], &collision->point, &damage->direction, "instance hit");
	}
}

/* (breakable_surfaces.c's breakable_surface_damage_area_of_effect) BG-12:
every pane whose nearest point is within the outer radius, tested with the
damage there; TRUE: Halo 2's rule decided it */
H2_ALIGN boolean h2_glass_area(struct damage_data const *damage)
{
	struct damage_effect_definition *definition;
	real outer, inner, lower, upper;
	short index, count;
	real nearest[MAXIMUM_BREAKABLE_SURFACES_PER_MAP];
	short material[MAXIMUM_BREAKABLE_SURFACES_PER_MAP];

	if (!h2_glass_on())
		return FALSE;
	if (!tag_index_is_group(damage->definition_index, DAMAGE_EFFECT_DEFINITION_TAG))
		return TRUE;
	definition = damage_effect_definition_get(damage->definition_index);
	outer = definition->cutoff_radius;
	inner = MIN(definition->falloff_radius, outer);
	lower = definition->damage.damage_lower_bound;
	upper = definition->damage.damage_upper_bound;
	if ((lower == 0.0f && upper == 0.0f) || outer <= 0.0f)
		return TRUE;
	/* (the structure's panes by their collision surfaces - a BSP's pane table can be empty at run time (03b's bsp 1);
	the instances' by the table) */
	for (index = 0; index < MAXIMUM_BREAKABLE_SURFACES_PER_MAP; index++)
	{
		nearest[index] = 1e30f;
		material[index] = NONE;
	}
	{
		struct collision_bsp *bsp = global_collision_bsp_get();
		struct structure_bsp *structure = global_structure_bsp_get();
		real_point3d points[GLASS_MAXIMUM_POLYGON];
		long surface_index;

		for (surface_index = 0; bsp && surface_index < bsp->surfaces.count; surface_index++)
		{
			struct collision_surface const *surface = TAG_BLOCK_GET_ELEMENT(&bsp->surfaces, surface_index, struct collision_surface);
			short pane = surface->breakable_surface_index, n;
			real d;

			if (!(surface->flags & GLASS_SURFACE_BREAKABLE) || glass_entry_is_instance(glass_entry(pane)) ||
				!breakable_surface_extant(pane))
				continue;
			n = glass_surface_polygon(bsp, surface_index, NULL, points);
			if (n < 3 || distance3d(&points[0], &damage->epicenter) > outer + 30.0f)
				continue;
			d = glass_polygon_distance(&damage->epicenter, points, n);
			if (d < nearest[pane])
			{
				nearest[pane] = d;
				if (structure && surface->material_index >= 0 && surface->material_index < structure->collision_materials.count)
					material[pane] = TAG_BLOCK_GET_ELEMENT(&structure->collision_materials, surface->material_index,
						struct structure_collision_material)->runtime_physics_material_type;
			}
		}
	}
	count = glass_pane_count();
	for (index = 0; index < count; index++)
	{
		struct structure_breakable_surface *entry = glass_entry(index);

		if (!glass_entry_is_instance(entry) || !breakable_surface_extant(index) ||
			distance3d(&entry->centroid, &damage->epicenter) > entry->bounding_radius + outer + 0.5f)
			continue;
		nearest[index] = glass_pane_distance(index, &damage->epicenter);
		material[index] = glass_pane_material(index);
	}
	for (index = 0; index < MAXIMUM_BREAKABLE_SURFACES_PER_MAP; index++)
	{
		real distance = nearest[index], s, points;

		if (glass_log() && distance > outer && distance <= outer + 1.0f && breakable_surface_extant(index))
			platform_log("h2 glass: pane %d nearest %.3f wu of the blast: out of reach (outer %.2f)%s", (int)index, distance, outer,
				glass_instance_text(index));
		if (distance > outer || !breakable_surface_extant(index))
			continue;
		s = outer > inner ? PIN((outer - distance) / (outer - inner), 0.0f, 1.0f) : 1.0f;
		points = (lower + (upper - lower) * s) * damage->multiplier;
		if (glass_log())
			platform_log("h2 glass: pane %d nearest %.3f wu of the blast, outer %.2f inner %.2f%s", (int)index, distance, outer, inner,
				glass_instance_text(index));
		if (glass_test(damage, points, material[index], index, "blast"))
			glass_break(index, &damage->epicenter, &damage->direction, "blast");
	}
	return TRUE;
}

/* ---------- the player's melee (units.c's unit_cause_player_melee_damage)

Its rays meet an instance's pane (an object): the one nearest the aim's
middle is kept; with the strike's damage it is tested as a hit (BG-13) when
no biped or vehicle is the strike's target. */
static struct { boolean set; long object_index; long local; real_point3d point; long rank; real t; } glass_melee;

H2_ALIGN void h2_glass_melee_begin(void)
{
	glass_melee.set = FALSE;
}

H2_ALIGN void h2_glass_melee_ray(struct collision_result const *collision, long rank)
{
	if (!collision || collision->type != _collision_result_object || !(collision->flags & GLASS_SURFACE_BREAKABLE) ||
		!h2_glass_on())
		return;
	if (glass_melee.set && (rank > glass_melee.rank || (rank == glass_melee.rank && collision->t >= glass_melee.t)))
		return;
	glass_melee.set = TRUE;
	glass_melee.object_index = collision->object_index;
	glass_melee.local = collision->breakable_surface_index;
	glass_melee.point = collision->point;
	glass_melee.rank = rank;
	glass_melee.t = collision->t;
}

H2_ALIGN void h2_glass_melee_apply(struct damage_data const *damage, long target_object_index)
{
	struct object_datum *target = target_object_index != NONE ? object_try_and_get(target_object_index) : NULL;
	short *panes, count;

	if (glass_log())
		platform_log("h2 glass: tick %ld melee strike: a pane ray %s, target %08lx", (long)game_time_get(), glass_melee.set ? "met" : "none",
			(unsigned long)target_object_index);
	if (!glass_melee.set || !h2_glass_on())
		return;
	glass_melee.set = FALSE;
	if (target && TEST_FLAG(_object_mask_unit, target->object.type))
		return;
	count = glass_object_panes(glass_melee.object_index, &panes);
	if (glass_melee.local < count && panes[glass_melee.local] != NONE && breakable_surface_extant(panes[glass_melee.local]))
	{
		struct damage_data hit = *damage;
		struct object_datum *object = object_try_and_get(glass_melee.object_index);
		short material = NONE;
		struct collision_model const *model = NULL;

		if (object && glass_object_definition(glass_melee.object_index, &model) != NONE && model && model->resistance.materials.count > 1)
			material = TAG_BLOCK_GET_ELEMENT(&model->resistance.materials, 1, struct damage_resistance_material)->material_type;
		hit.epicenter = glass_melee.point;
		if (glass_test(&hit, glass_hit_points(&hit), material, panes[glass_melee.local], "melee"))
			glass_break(panes[glass_melee.local], &glass_melee.point, &damage->direction, "melee");
	}
}
