/*
FORGE_MAGNETS.INC

Forge's magnets (included by forge.c, for its statics; game.forge_magnets, off by default: Halo 3's Forge has
none). While the monitor holds an object, its snap points and those of the layout's objects near it are compared;
the closest pair within the strength (game.forge_magnet_strength) is shown (game.forge_magnets_shown: a mark at
each point and a bar between) and, when the object is let go, the held one is moved by what parts them, so that the
two points meet - blocks edge to edge without nudging. A selection carried with it (forge_select.inc) snaps by its
points too and moves with it.

An object's snap points come from its own files: the box round its collision model's vertices (its definition's
collision model, each node's BSPs; the object's own space), its corners, its edges' middles and its faces' middles;
an object of no collision model the cube inside its bounding sphere. Nothing is sent: a network client's object let
go is asked of the host where the magnet put it (forge_network.inc).

Design reference only: ElDorito's Forge (no code or data of it used).

SPDX-FileCopyrightText: 2026 BirchWoodGod
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- constants */

enum
{
	FORGE_MAGNET_POINTS = 26,
	FORGE_MAGNET_CACHE = 96,
	/* (the objects compared with what is held, at most) */
	FORGE_MAGNET_NEAR_MOST = 32,
	FORGE_MAGNET_TRIANGLES = 64,
};

/* ---------- globals */

static struct
{
	/* the boxes of the kinds asked for (their collision models' vertices'), in their own space */
	struct
	{
		long tag_index;
		real_point3d low;
		real_point3d high;
	} boxes[FORGE_MAGNET_CACHE];
	short box_count;
	/* this frame's closest pair: the held one's point (on the object held, or one carried with it), the other's */
	boolean paired;
	real_point3d from;
	real_point3d to;
	long to_object_index;
} forge_magnets;

/* ---------- private code */

static boolean forge_magnets_enabled(
	void)
{
	return config_boolean("game.forge_magnets") != 0;
}

/* how close a pair snaps (world units): game.forge_magnet_strength "weak", "medium" (the default) or "strong" */
static real forge_magnet_strength(
	void)
{
	char const *strength = config_string("game.forge_magnet_strength");

	return !strcmp(strength, "weak") ? 0.2f : !strcmp(strength, "strong") ? 0.8f : 0.4f;
}

/* a kind's box, its own space: its collision model's vertices', else the cube inside its bounding radius */
static void forge_magnet_box(
	long definition_index,
	real_point3d *low,
	real_point3d *high)
{
	struct object_definition const *definition = object_definition_get(definition_index);
	long collision_index = definition->object.collision_model.index;
	boolean any = FALSE;
	short index;

	for (index = 0; index < forge_magnets.box_count; index++)
	{
		if (forge_magnets.boxes[index].tag_index == definition_index)
		{
			*low = forge_magnets.boxes[index].low;
			*high = forge_magnets.boxes[index].high;
			return;
		}
	}
	low->x = low->y = low->z = 0.f;
	high->x = high->y = high->z = 0.f;
	if (collision_index != NONE)
	{
		struct collision_model *model = collision_model_definition_get(collision_index);
		long node_index;

		for (node_index = 0; node_index < model->nodes.count; node_index++)
		{
			struct collision_node *node = TAG_BLOCK_GET_ELEMENT(&model->nodes, node_index, struct collision_node);
			long bsp_index;

			/* (the root's and its children's in place: a block's, a crate's single node) */
			for (bsp_index = 0; bsp_index < node->bsps.count; bsp_index++)
			{
				struct collision_bsp *bsp = TAG_BLOCK_GET_ELEMENT(&node->bsps, bsp_index, struct collision_bsp);
				long vertex_index;

				for (vertex_index = 0; vertex_index < bsp->vertices.count; vertex_index++)
				{
					real_point3d const *point = &TAG_BLOCK_GET_ELEMENT(&bsp->vertices, vertex_index, struct collision_vertex)->point;

					if (!any)
					{
						*low = *point;
						*high = *point;
						any = TRUE;
						continue;
					}
					low->x = MIN(low->x, point->x), low->y = MIN(low->y, point->y), low->z = MIN(low->z, point->z);
					high->x = MAX(high->x, point->x), high->y = MAX(high->y, point->y), high->z = MAX(high->z, point->z);
				}
			}
		}
	}
	if (!any)
	{
		real half = MAX(definition->object.bounding_radius * 0.577f, 0.05f);

		low->x = low->y = low->z = -half;
		high->x = high->y = high->z = half;
		low->z += definition->object.bounding_offset.z;
		high->z += definition->object.bounding_offset.z;
	}
	if (forge_magnets.box_count < FORGE_MAGNET_CACHE)
	{
		forge_magnets.boxes[forge_magnets.box_count].tag_index = definition_index;
		forge_magnets.boxes[forge_magnets.box_count].low = *low;
		forge_magnets.boxes[forge_magnets.box_count].high = *high;
		forge_magnets.box_count++;
	}
	platform_log("forge: magnets: %s's box %.2f %.2f %.2f to %.2f %.2f %.2f (%s)", forge_tag_leaf(definition_index), low->x, low->y,
		low->z, high->x, high->y, high->z, any ? "its collision model" : "its bounding radius");
}

/* an object's snap points in the world: its box's corners, edges' middles and faces' middles */
static short forge_magnet_points(
	long object_index,
	real_point3d *points)
{
	struct object_datum *object = object_get(object_index);
	real_vector3d left;
	real_point3d low, high;
	short count = 0;
	short x, y, z;

	forge_magnet_box(object->definition_index, &low, &high);
	forge_select_basis(&object->object.forward, &object->object.up, &left);
	for (x = 0; x < 3; x++)
	{
		for (y = 0; y < 3; y++)
		{
			for (z = 0; z < 3; z++)
			{
				real fx = x == 0 ? low.x : x == 1 ? 0.5f * (low.x + high.x) : high.x;
				real ly = y == 0 ? low.y : y == 1 ? 0.5f * (low.y + high.y) : high.y;
				real uz = z == 0 ? low.z : z == 1 ? 0.5f * (low.z + high.z) : high.z;
				real_point3d *point;

				/* (not the middle of it) */
				if (x == 1 && y == 1 && z == 1)
					continue;
				point = &points[count++];
				point->x = object->object.position.x + object->object.forward.i * fx + left.i * ly + object->object.up.i * uz;
				point->y = object->object.position.y + object->object.forward.j * fx + left.j * ly + object->object.up.j * uz;
				point->z = object->object.position.z + object->object.forward.k * fx + left.k * ly + object->object.up.k * uz;
			}
		}
	}
	return count;
}

/* whether the object moves with the one held (it, or one of the selection carried with it) */
static boolean forge_magnet_moving(
	long object_index)
{
	short index;

	if (object_index == forge_globals.held_object_index)
		return TRUE;
	if (forge_globals.select.carried_for != forge_globals.held_object_index)
		return FALSE;
	for (index = 0; index < forge_globals.select.carried_count; index++)
		if (forge_globals.select.carried[index].object_index == object_index)
			return TRUE;
	return FALSE;
}

/* (each frame, what is held placed) the closest pair of the held ones' points and their neighbours' within the
strength */
static void forge_magnets_update(
	void)
{
	real strength = forge_magnet_strength();
	real best = strength * strength;
	long moving[FORGE_SELECT_MOST + 1];
	short moving_count = 0;
	short index;
	short m;

	forge_magnets.paired = FALSE;
	if (!forge_magnets_enabled() || !object_try_and_get(forge_globals.held_object_index))
		return;
	moving[moving_count++] = forge_globals.held_object_index;
	if (forge_globals.select.carried_for == forge_globals.held_object_index)
	{
		for (index = 0; index < forge_globals.select.carried_count && moving_count < (short)NUMBEROF(moving); index++)
			if (forge_object_alive(forge_globals.select.carried[index].object_index))
				moving[moving_count++] = forge_globals.select.carried[index].object_index;
	}
	for (m = 0; m < moving_count; m++)
	{
		struct object_datum *held = object_get(moving[m]);
		real_point3d held_points[FORGE_MAGNET_POINTS];
		short held_count = forge_magnet_points(moving[m], held_points);
		short near_count = 0;

		for (index = 0; index < forge_globals.placed_count && near_count < FORGE_MAGNET_NEAR_MOST; index++)
		{
			long other_index = forge_globals.placed[index].object_index;
			struct object_datum *other;
			real reach;
			real_point3d other_points[FORGE_MAGNET_POINTS];
			short other_count;
			short a, b;

			if (!forge_object_alive(other_index) || forge_magnet_moving(other_index) || forge_globals.placed[index].ai)
				continue;
			other = object_get(other_index);
			reach = held->object.bounding_sphere_radius + other->object.bounding_sphere_radius + strength;
			if (distance_squared3d(&held->object.bounding_sphere_center, &other->object.bounding_sphere_center) > reach * reach)
				continue;
			near_count++;
			other_count = forge_magnet_points(other_index, other_points);
			for (a = 0; a < held_count; a++)
			{
				for (b = 0; b < other_count; b++)
				{
					real d = distance_squared3d(&held_points[a], &other_points[b]);

					if (d < best)
					{
						best = d;
						forge_magnets.paired = TRUE;
						forge_magnets.from = held_points[a];
						forge_magnets.to = other_points[b];
						forge_magnets.to_object_index = other_index;
					}
				}
			}
		}
	}
}

/* (forge_drop, before it is let go) the pair met: what is held, and what is carried with it, moved by what parts
them */
static void forge_magnets_apply(
	void)
{
	real_vector3d delta;
	short index;

	forge_magnets_update();
	if (!forge_magnets.paired)
		return;
	delta.i = forge_magnets.to.x - forge_magnets.from.x;
	delta.j = forge_magnets.to.y - forge_magnets.from.y;
	delta.k = forge_magnets.to.z - forge_magnets.from.z;
	for (index = -1; index < (forge_globals.select.carried_for == forge_globals.held_object_index ?
		forge_globals.select.carried_count : 0); index++)
	{
		long object_index = index < 0 ? forge_globals.held_object_index : forge_globals.select.carried[index].object_index;
		struct object_datum *object = object_try_and_get(object_index);
		real_point3d position;

		if (!object || !forge_object_alive(object_index))
			continue;
		position.x = object->object.position.x + delta.i;
		position.y = object->object.position.y + delta.j;
		position.z = object->object.position.z + delta.k;
		object_set_position(object_index, &position, &object->object.forward, &object->object.up);
	}
	platform_log("forge: magnets: met %s at %.3f %.3f %.3f (moved %.3f %.3f %.3f)",
		forge_object_alive(forge_magnets.to_object_index) ? forge_tag_leaf(object_get(forge_magnets.to_object_index)->definition_index) : "?",
		forge_magnets.to.x, forge_magnets.to.y, forge_magnets.to.z, delta.i, delta.j, delta.k);
	forge_magnets.paired = FALSE;
}

/* (render, the monitor's window) the pair shown: a small cross at each point, a bar between */
static void forge_magnets_render(
	void)
{
	static struct forge_marker_vertex vertices[FORGE_MAGNET_TRIANGLES * 3];
	long count = 0;
	long buffer;
	real_point3d camera;
	real_vector3d look;
	short end;

	if (!forge_globals.active || !forge_magnets.paired || !forge_magnets_enabled() ||
		!config_boolean("game.forge_magnets_shown") || !forge_camera_get(&camera, &look))
	{
		return;
	}
	for (end = 0; end < 2; end++)
	{
		real_point3d const *point = end ? &forge_magnets.to : &forge_magnets.from;
		short axis;

		for (axis = 0; axis < 3; axis++)
		{
			real_point3d a = *point, b = *point;
			real size = 0.12f;

			if (axis == 0)
				a.x -= size, b.x += size;
			else if (axis == 1)
				a.y -= size, b.y += size;
			else
				a.z -= size, b.z += size;
			forge_select_bar(vertices, &count, &camera, &a, &b, end ? 0xF040E0FF : 0xF0FFFFFF);
		}
	}
	forge_select_bar(vertices, &count, &camera, &forge_magnets.from, &forge_magnets.to, 0xC040E0FF);
	if (count < 3)
		return;
	buffer = rasterizer_dynamic_vertices_new(_rasterizer_vertex_type_debug, count);
	if (buffer == NONE)
		return;
	{
		void *locked;

		rasterizer_globals.current_lock_operation = _rasterizer_lock_debug;
		locked = rasterizer_dynamic_vertices_lock(buffer);
		if (locked)
		{
			csmemcpy(locked, vertices, (size_t)count * sizeof(vertices[0]));
			rasterizer_dynamic_vertices_unlock(buffer);
			rasterizer_debug_drawing_begin(FALSE);
			rasterizer_draw_dynamic_vertices(0, count / 3, buffer, 3);
			rasterizer_debug_drawing_end();
		}
		rasterizer_globals.current_lock_operation = _rasterizer_lock_none;
	}
	rasterizer_dynamic_vertices_delete(buffer);
}

/* (forge_map_loaded) the last map's kinds forgotten */
static void forge_magnets_reset(
	void)
{
	forge_magnets.box_count = 0;
	forge_magnets.paired = FALSE;
}

/* (tests) forge magnets beside <gap>: what is held put beside the layout's first object, facing as it faces, the
held one's box's low side gap world units off the other's high side along the other's left (a nudge of the hold,
kept while the camera stays); forge magnets: this frame's pair logged */
static boolean forge_magnets_command(
	char const *rest)
{
	struct object_datum *held = object_try_and_get(forge_globals.held_object_index);
	struct object_datum *other = NULL;
	long other_index = NONE;
	short index;

	if (!strncmp(rest, "beside", 6))
	{
		real gap = (real)atof(rest + 6);
		real_point3d other_low, other_high, held_low, held_high, camera, target, place;
		real_vector3d forward, left;

		for (index = 0; index < forge_globals.placed_count && !other; index++)
		{
			other_index = forge_globals.placed[index].object_index;
			if (forge_object_alive(other_index) && other_index != forge_globals.held_object_index)
				other = object_get(other_index);
		}
		if (!held || !other || !forge_camera_get(&camera, &forward))
			return FALSE;
		forge_magnet_box(other->definition_index, &other_low, &other_high);
		forge_magnet_box(held->definition_index, &held_low, &held_high);
		forge_select_basis(&other->object.forward, &other->object.up, &left);
		target.x = other->object.position.x + left.i * (other_high.y - held_low.y + gap);
		target.y = other->object.position.y + left.j * (other_high.y - held_low.y + gap);
		target.z = other->object.position.z + left.k * (other_high.y - held_low.y + gap);
		place.x = camera.x + forward.i * forge_globals.held_distance;
		place.y = camera.y + forward.j * forge_globals.held_distance;
		place.z = camera.z + forward.k * forge_globals.held_distance;
		forge_globals.held_forward = other->object.forward;
		forge_globals.held_up = other->object.up;
		forge_globals.nudge_object = forge_globals.held_object_index;
		forge_globals.held_nudge.i = target.x - place.x;
		forge_globals.held_nudge.j = target.y - place.y;
		forge_globals.held_nudge.k = target.z - place.z;
		platform_log("forge: magnets: held %s put %.2f beside %s (at %.3f %.3f %.3f)", forge_tag_leaf(held->definition_index), gap,
			forge_tag_leaf(other->definition_index), target.x, target.y, target.z);
		return TRUE;
	}
	if (!rest[0])
	{
		forge_magnets_update();
		if (forge_magnets.paired)
		{
			platform_log("forge: magnets: pair %.3f %.3f %.3f to %.3f %.3f %.3f (%.3f apart)", forge_magnets.from.x, forge_magnets.from.y,
				forge_magnets.from.z, forge_magnets.to.x, forge_magnets.to.y, forge_magnets.to.z,
				distance3d(&forge_magnets.from, &forge_magnets.to));
		}
		else
			platform_log("forge: magnets: no pair (%s)", forge_magnets_enabled() ? "none near enough" : "off");
		return TRUE;
	}
	return FALSE;
}
