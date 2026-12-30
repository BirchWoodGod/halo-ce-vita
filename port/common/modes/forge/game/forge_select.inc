/*
FORGE_SELECT.INC

Forge's multi-select (included by forge.c, for its statics; game.forge_multi_select, off by default: Halo 3's
Forge, and this engine's Forge as it was, hold one object at a time). With it on, the monitor keeps a selection of
the layout's objects (by their layout ids), drawn with an outline only the monitor sees, and Back held with a
button changes it:
	Back + A	the object under the crosshair (or the one held) selected, or deselected
	Back + X	every object of the kind under the crosshair selected
	Back + Y	every object of that kind deselected
	Back + RB	everything within FORGE_SELECT_RADIUS of the crosshair selected
	Back + B	the selection inverted (the layout's other objects selected, these not)
	Back + LB	the selection cleared
(tests: forge select aim|kind|unkind|radius|invert|clear|grab|copy|delete|list). Taking, turning, copying and deleting one of the
selection then takes, turns, copies and deletes all of it: the others are carried with the one held, each where it
was from it (forge_select_carry_*); a copy copies them all, refused whole when the budget (the object count, or a
Halo 3 map's own money and kinds' most) would not take every copy; undo and redo take a group's steps as one
(forge_undo_group_*). A network client asks the host for each object, its askings marked as one group
(forge_network.inc), so that the host's history keeps them as one step too.

Design reference only: ElDorito's Forge (no code or data of it used).

SPDX-FileCopyrightText: 2026 BirchWoodGod
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- constants */

/* the radius Back + RB selects within (world units); the outline's bars' half width */
#define FORGE_SELECT_RADIUS 5.f
#define FORGE_SELECT_LINE 0.025f
#define FORGE_SELECT_TRIANGLES (FORGE_SELECT_MOST * 24)

/* ---------- private code */

static boolean forge_select_enabled(
	void)
{
	return config_boolean("game.forge_multi_select") != 0;
}

static short forge_select_find(
	long id)
{
	short index;

	for (index = 0; index < forge_globals.select.count; index++)
		if (forge_globals.select.ids[index] == id)
			return index;
	return NONE;
}

static boolean forge_select_add_id(
	long id)
{
	if (id == NONE || forge_select_find(id) != NONE)
		return FALSE;
	if (forge_globals.select.count >= FORGE_SELECT_MOST)
	{
		forge_notice("Selection full: %d objects", FORGE_SELECT_MOST);
		return FALSE;
	}
	forge_globals.select.ids[forge_globals.select.count++] = id;
	return TRUE;
}

static boolean forge_select_remove_id(
	long id)
{
	short index = forge_select_find(id);

	if (index == NONE)
		return FALSE;
	forge_globals.select.ids[index] = forge_globals.select.ids[--forge_globals.select.count];
	return TRUE;
}

/* (each frame) the ids no longer in the layout let go; a network client's copies not there yet are kept */
static void forge_select_prune(
	void)
{
	short index;

	for (index = 0; index < forge_globals.select.count;)
	{
		long id = forge_globals.select.ids[index];
		short placed;

		for (placed = 0; placed < forge_globals.placed_count && forge_globals.placed[placed].id != id; placed++)
			;
		if (placed < forge_globals.placed_count)
		{
			index++;
			continue;
		}
		/* (gone by an undo, which a redo brings back with its id: kept while the history names it) */
		for (placed = 0; placed < forge_globals.undo_count && forge_globals.undo[placed].id != id; placed++)
			;
		if (placed < forge_globals.undo_count)
		{
			index++;
			continue;
		}
#ifdef HALO_HALO2
		/* (a client's asked-for copy, not heard of yet: kept a while) */
		if (forge_net_client() && system_milliseconds() - forge_globals.select.asked_since < 5000)
		{
			index++;
			continue;
		}
#endif
		forge_globals.select.ids[index] = forge_globals.select.ids[--forge_globals.select.count];
	}
}

static long forge_select_object_of(
	short index)
{
	long id = forge_globals.select.ids[index];
	short placed;

	for (placed = 0; placed < forge_globals.placed_count; placed++)
	{
		if (forge_globals.placed[placed].id == id)
			return forge_object_alive(forge_globals.placed[placed].object_index) ? forge_globals.placed[placed].object_index : NONE;
	}
	return NONE;
}

static boolean forge_select_has_object(
	long object_index)
{
	struct forge_placed *placed = object_index != NONE ? forge_placed_of_object(object_index) : NULL;

	return placed && forge_select_find(placed->id) != NONE;
}

/* whether an action on the object is the selection's: multi-select on, the object one of a selection of more */
static boolean forge_select_group_of(
	long object_index)
{
	short alive = 0;
	short index;

	if (!forge_select_enabled() || forge_globals.select.count < 2 || !forge_select_has_object(object_index))
		return FALSE;
	for (index = 0; index < forge_globals.select.count && alive < 2; index++)
		alive += forge_select_object_of(index) != NONE;
	return alive > 1;
}

static void forge_select_said(
	char const *what)
{
	forge_notice("%s: %d selected", what, forge_globals.select.count);
	platform_log("forge: select: %s, %d selected", what, forge_globals.select.count);
}

/* the object Back's buttons act on: the one held, else the one under the crosshair (one of the map's own taken into
the layout, as a grab takes it) */
static long forge_select_aimed(
	boolean take)
{
	long object_index = forge_target_object();

	if (object_index == NONE || forge_object_is_players(object_index))
		return NONE;
	if (!forge_placed_of_object(object_index))
	{
		if (!take || !forge_map_object_take(object_index, TRUE) || !forge_placed_of_object(object_index))
			return NONE;
	}
	return object_index;
}

static void forge_select_aim(
	void)
{
	long object_index = forge_select_aimed(TRUE);
	struct forge_placed *placed = object_index != NONE ? forge_placed_of_object(object_index) : NULL;

	if (!placed)
	{
		forge_notice("%s", "Nothing to select");
		return;
	}
	if (!forge_select_remove_id(placed->id))
		forge_select_add_id(placed->id);
	forge_select_said(forge_select_find(placed->id) != NONE ? "Selected" : "Deselected");
}

/* every object of the aimed one's kind selected (add) or deselected */
static void forge_select_kind(
	boolean add)
{
	long object_index = forge_select_aimed(add);
	struct forge_placed *aimed = object_index != NONE ? forge_placed_of_object(object_index) : NULL;
	long tag_index;
	short index;

	if (!aimed)
	{
		forge_notice("%s", "No kind to select");
		return;
	}
	tag_index = aimed->tag_index;
	for (index = 0; index < forge_globals.placed_count; index++)
	{
		struct forge_placed const *placed = &forge_globals.placed[index];

		if (placed->tag_index != tag_index || !forge_object_alive(placed->object_index))
			continue;
		if (add)
			forge_select_add_id(placed->id);
		else
			forge_select_remove_id(placed->id);
	}
	forge_select_said(add ? "Kind selected" : "Kind deselected");
}

/* everything of the layout within FORGE_SELECT_RADIUS of the crosshair's object, else of where it meets the map */
static void forge_select_radius(
	void)
{
	long object_index = forge_target_object();
	real_point3d center;
	real_point3d camera;
	real_vector3d forward;
	short index;

	if (!forge_camera_get(&camera, &forward))
		return;
	if (object_try_and_get(object_index))
		center = object_get(object_index)->object.position;
	else
	{
		real distance = MIN(forge_structure_distance(&camera, &forward), 30.f);

		center.x = camera.x + forward.i * distance;
		center.y = camera.y + forward.j * distance;
		center.z = camera.z + forward.k * distance;
	}
	for (index = 0; index < forge_globals.placed_count; index++)
	{
		struct forge_placed const *placed = &forge_globals.placed[index];
		struct object_datum *object = forge_object_alive(placed->object_index) ? object_get(placed->object_index) : NULL;

		if (object && !placed->ai && distance_squared3d(&object->object.position, &center) <=
			FORGE_SELECT_RADIUS * FORGE_SELECT_RADIUS)
		{
			forge_select_add_id(placed->id);
		}
	}
	forge_select_said("Selected nearby");
}

static void forge_select_invert(
	void)
{
	long was[FORGE_SELECT_MOST];
	short count = forge_globals.select.count;
	short index;
	short k;

	csmemcpy(was, forge_globals.select.ids, sizeof(was[0]) * (size_t)count);
	forge_globals.select.count = 0;
	for (index = 0; index < forge_globals.placed_count; index++)
	{
		struct forge_placed const *placed = &forge_globals.placed[index];

		for (k = 0; k < count && was[k] != placed->id; k++)
			;
		if (k >= count && !placed->ai && forge_object_alive(placed->object_index))
			forge_select_add_id(placed->id);
	}
	forge_select_said("Selection inverted");
}

static void forge_select_clear(
	boolean quiet)
{
	forge_globals.select.count = 0;
	forge_globals.select.carried_count = 0;
	forge_globals.select.carried_for = NONE;
	if (!quiet)
		forge_select_said("Selection cleared");
}

/* (forge_pad_get) Back held with multi-select on, the monitor's: the buttons Back's (taken from the others) */
static void forge_select_pad(
	struct forge_pad *pad)
{
	static short const buttons[] =
	{
		_gamepad_analog_button_a, _gamepad_analog_button_b, _gamepad_analog_button_x, _gamepad_analog_button_y,
		_gamepad_analog_button_white, _gamepad_analog_button_black,
	};
	short index;

	if (!forge_globals.active || !pad->down[_gamepad_binary_button_back] || !forge_select_enabled())
		return;
	for (index = 0; index < (short)NUMBEROF(buttons); index++)
	{
		pad->select[buttons[index]] = pad->down[buttons[index]];
		pad->down[buttons[index]] = FALSE;
	}
}

/* (forge_update, the menu closed) Back's buttons pressed */
static void forge_select_update(
	struct forge_pad const *pad)
{
	short button;
	boolean pressed[NUMBER_OF_GAMEPAD_BUTTONS];

	for (button = 0; button < NUMBER_OF_GAMEPAD_BUTTONS; button++)
	{
		pressed[button] = pad->select[button] && !forge_globals.select.was_down[button];
		forge_globals.select.was_down[button] = pad->select[button];
	}
	forge_select_prune();
	if (!forge_select_enabled())
	{
		if (forge_globals.select.count)
			forge_select_clear(TRUE);
		return;
	}
	if (pressed[_gamepad_analog_button_a])
		forge_select_aim();
	if (pressed[_gamepad_analog_button_x])
		forge_select_kind(TRUE);
	if (pressed[_gamepad_analog_button_y])
		forge_select_kind(FALSE);
	if (pressed[_gamepad_analog_button_black])
		forge_select_radius();
	if (pressed[_gamepad_analog_button_b])
		forge_select_invert();
	if (pressed[_gamepad_analog_button_white])
		forge_select_clear(FALSE);
}

/* ---- the selection carried with the object held: each of the others where it was from it, turned with it */

static void forge_select_basis(
	real_vector3d const *forward,
	real_vector3d const *up,
	real_vector3d *left)
{
	left->i = up->j * forward->k - up->k * forward->j;
	left->j = up->k * forward->i - up->i * forward->k;
	left->k = up->i * forward->j - up->j * forward->i;
}

static void forge_select_to_local(
	real_vector3d const *v,
	real_vector3d const *forward,
	real_vector3d const *left,
	real_vector3d const *up,
	real_vector3d *local)
{
	local->i = dot_product3d(v, forward);
	local->j = dot_product3d(v, left);
	local->k = dot_product3d(v, up);
}

static void forge_select_from_local(
	real_vector3d const *local,
	real_vector3d const *forward,
	real_vector3d const *left,
	real_vector3d const *up,
	real_vector3d *v)
{
	v->i = local->i * forward->i + local->j * left->i + local->k * up->i;
	v->j = local->i * forward->j + local->j * left->j + local->k * up->j;
	v->k = local->i * forward->k + local->j * left->k + local->k * up->k;
}

/* (forge_held_object_place, a new hold of one of a selection) the others, where they are from it now */
static void forge_select_carry_begin(
	long held_object_index)
{
	struct object_datum *held = object_get(held_object_index);
	real_vector3d left;
	short index;

	forge_globals.select.carried_for = held_object_index;
	forge_globals.select.carried_count = 0;
	forge_select_basis(&held->object.forward, &held->object.up, &left);
	for (index = 0; index < forge_globals.select.count; index++)
	{
		long object_index = forge_select_object_of(index);
		struct forge_select_carried *carried;
		struct object_datum *object;
		real_vector3d offset;

		if (object_index == NONE || object_index == held_object_index ||
			forge_globals.select.carried_count >= FORGE_SELECT_MOST)
		{
			continue;
		}
		object = object_get(object_index);
		carried = &forge_globals.select.carried[forge_globals.select.carried_count++];
		carried->id = forge_globals.select.ids[index];
		carried->object_index = object_index;
		forge_transform_get(object_index, &carried->from);
		offset.i = object->object.position.x - held->object.position.x;
		offset.j = object->object.position.y - held->object.position.y;
		offset.k = object->object.position.z - held->object.position.z;
		forge_select_to_local(&offset, &held->object.forward, &left, &held->object.up, &carried->offset);
		forge_select_to_local(&object->object.forward, &held->object.forward, &left, &held->object.up, &carried->forward);
		forge_select_to_local(&object->object.up, &held->object.forward, &left, &held->object.up, &carried->up);
	}
	platform_log("forge: select: carrying %d more with the one held", forge_globals.select.carried_count);
}

/* (each frame, the held one placed) the others placed from it */
static void forge_select_carry_update(
	void)
{
	struct object_datum *held = object_try_and_get(forge_globals.held_object_index);
	real_vector3d left;
	short index;

	if (!held || forge_globals.select.carried_for != forge_globals.held_object_index)
		return;
	forge_select_basis(&held->object.forward, &held->object.up, &left);
	for (index = 0; index < forge_globals.select.carried_count; index++)
	{
		struct forge_select_carried const *carried = &forge_globals.select.carried[index];
		struct object_datum *object = object_try_and_get(carried->object_index);
		real_vector3d offset, forward, up;
		real_point3d position;

		if (!object || !forge_object_alive(carried->object_index))
			continue;
		forge_select_from_local(&carried->offset, &held->object.forward, &left, &held->object.up, &offset);
		forge_select_from_local(&carried->forward, &held->object.forward, &left, &held->object.up, &forward);
		forge_select_from_local(&carried->up, &held->object.forward, &left, &held->object.up, &up);
		position.x = held->object.position.x + offset.i;
		position.y = held->object.position.y + offset.j;
		position.z = held->object.position.z + offset.k;
		object_set_position(carried->object_index, &position, &forward, &up);
		object->object.translational_velocity = *global_zero_vector3d;
		object->object.angular_velocity = *global_zero_vector3d;
	}
}

/* (forge_drop) the others let go where they are, each a step of the drop's group (a copy's: placings); a network
client's asked of the host */
static void forge_select_carry_end(
	boolean placing)
{
	short index;

	for (index = 0; index < forge_globals.select.carried_count; index++)
	{
		struct forge_select_carried const *carried = &forge_globals.select.carried[index];
		struct object_datum *object = object_try_and_get(carried->object_index);

		if (!object || !forge_object_alive(carried->object_index))
			continue;
		if (placing)
			forge_undo_record(_forge_undo_place, carried->object_index, NULL);
		else
			forge_undo_record(_forge_undo_move, carried->object_index, &carried->from);
		SET_FLAG(object->object.flags, _object_at_rest_bit, FALSE);
		forge_item_unburied(carried->object_index);
		forge_settle(carried->object_index);
#ifdef HALO_HALO2
		if (forge_net_client())
			forge_net_client_ask_move(carried->object_index);
#endif
	}
	if (forge_globals.select.carried_count)
		platform_log("forge: select: let go of %d more with the one held", forge_globals.select.carried_count);
	forge_globals.select.carried_count = 0;
	forge_globals.select.carried_for = NONE;
}

/* ---- the selection's group actions */

/* a step group begun: the steps recorded until its end are undone and redone as one */
static void forge_undo_group_begin(
	void)
{
	if (++forge_globals.undo_group_next == 0)
		forge_globals.undo_group_next = 1;
	forge_globals.undo_group = forge_globals.undo_group_next;
#ifdef HALO_HALO2
	forge_net_client_group_begin();
#endif
}

static void forge_undo_group_end(
	void)
{
	forge_globals.undo_group = 0;
#ifdef HALO_HALO2
	forge_net_client_group_end();
#endif
}

/* (forge_delete, one of a selection) all of it deleted, one step */
static void forge_select_delete(
	void)
{
	long objects[FORGE_SELECT_MOST];
	short count = 0;
	short index;

	for (index = 0; index < forge_globals.select.count; index++)
	{
		long object_index = forge_select_object_of(index);

		if (object_index != NONE)
			objects[count++] = object_index;
	}
	forge_select_clear(TRUE);
	forge_undo_group_begin();
	for (index = 0; index < count; index++)
		forge_delete_one(objects[index]);
	forge_undo_group_end();
	forge_notice("Deleted %d objects", count);
	platform_log("forge: select: deleted %d objects", count);
}

/* (forge_duplicate, one of a selection) a copy of each, where each is, with its properties: the copies the selection
now, the target's held (the others carried with it), all of them one step once let go. Refused whole when the
budget would not take them all (none placed then) */
static void forge_select_copy(
	long target_index)
{
	long objects[FORGE_SELECT_MOST];
	long copies[FORGE_SELECT_MOST];
	short count = 0;
	short placed_count = 0;
	short index;
	short refusal = _forge_place_ok;
	long held_copy = NONE;
	real distance = forge_globals.held_distance;
	real_point3d camera;
	real_vector3d forward;

	if (object_try_and_get(forge_globals.held_object_index))
		forge_drop();
	for (index = 0; index < forge_globals.select.count; index++)
	{
		long object_index = forge_select_object_of(index);

		if (object_index != NONE && forge_placed_of_object(object_index) && !forge_placed_of_object(object_index)->ai)
			objects[count++] = object_index;
	}
	if (!count)
		return;
	if (forge_camera_get(&camera, &forward) && object_try_and_get(target_index))
	{
		real_vector3d to;

		to.i = object_get(target_index)->object.position.x - camera.x;
		to.j = object_get(target_index)->object.position.y - camera.y;
		to.k = object_get(target_index)->object.position.z - camera.z;
		distance = PIN(dot_product3d(&to, &forward), FORGE_MINIMUM_HOLD_DISTANCE, FORGE_MAXIMUM_HOLD_DISTANCE);
	}
#ifdef HALO_HALO2
	/* (a network client: the host asked for each copy, as one group; the host hands it the target's to hold and
	the others to select - forge_network.inc. The object count checked here first: the host's money is its own) */
	if (forge_net_client())
	{
		forge_placed_update();
		if (forge_objects_counted() + count > forge_objects_budget())
		{
			forge_notice("Can't copy %d objects: %d of %d placed", count, forge_objects_counted(), forge_objects_budget());
			return;
		}
		forge_select_clear(TRUE);
		forge_globals.select.asked_since = system_milliseconds();
		forge_undo_group_begin();
		for (index = 0; index < count; index++)
		{
			struct forge_transform transform;

			forge_transform_get(objects[index], &transform);
			/* (with the original's properties: the host makes the copy with them) */
			forge_net_ask_properties = forge_placed_of_object(objects[index]);
			forge_net_client_ask_copy(object_get(objects[index])->definition_index, &transform, objects[index] != target_index);
			forge_net_ask_properties = NULL;
		}
		forge_undo_group_end();
		forge_notice("Copying %d objects", count);
		return;
	}
#endif
	for (index = 0; index < count; index++)
	{
		struct forge_placed original = *forge_placed_of_object(objects[index]);
		struct forge_transform transform;
		struct forge_placed *copy;

		forge_transform_get(objects[index], &transform);
		copies[index] = forge_place(original.tag_index, &transform.position, &transform.forward, &transform.up, TRUE, &refusal);
		if (copies[index] == NONE)
			break;
		placed_count++;
		copy = forge_placed_of_object(copies[index]);
		if (copy)
		{
			copy->team = original.team;
			copy->flags = original.flags;
			copy->respawn_seconds = original.respawn_seconds;
			copy->ai_team = original.ai_team;
			copy->halo3 = original.halo3;
			forge_halo3_spare_clips_apply(copy);
		}
		if (objects[index] == target_index)
			held_copy = copies[index];
	}
	/* (one would not go: none of them) */
	if (placed_count < count)
	{
		for (index = 0; index < placed_count; index++)
		{
			forge_placed_forget_object(copies[index]);
			object_delete(copies[index]);
			forge_globals.spawned_count--;
		}
		forge_placed_update();
		forge_notice(refusal == _forge_place_budget ? "Can't copy %d objects: over the budget" :
			"Can't copy %d objects: one can't be placed", count);
		platform_log("forge: select: copy of %d refused (%s, %d would go)", count,
			refusal == _forge_place_budget ? "budget" : "not placed", placed_count);
		return;
	}
	forge_select_clear(TRUE);
	for (index = 0; index < count; index++)
		forge_select_add_id(forge_placed_of_object(copies[index]) ? forge_placed_of_object(copies[index])->id : NONE);
	if (held_copy == NONE)
		held_copy = copies[0];
	forge_globals.held_object_index = held_copy;
	forge_globals.held_distance = distance;
	forge_globals.held_forward = object_get(held_copy)->object.forward;
	forge_globals.held_up = object_get(held_copy)->object.up;
	forge_globals.held_spawned = TRUE;
	forge_globals.select.copying = TRUE;
	forge_transform_get(held_copy, &forge_globals.held_from);
	forge_notice("Copied %d objects", count);
	platform_log("forge: select: copied %d objects", count);
}

/* (render, the monitor's window) the selection's outlines: a box round each, of bars facing the camera */
static void forge_select_bar(
	struct forge_marker_vertex *vertices,
	long *count,
	real_point3d const *camera,
	real_point3d const *a,
	real_point3d const *b,
	unsigned long color)
{
	real_vector3d along, to, side;
	real_point3d a0, a1, b0, b1;

	real line;

	along.i = b->x - a->x, along.j = b->y - a->y, along.k = b->z - a->z;
	to.i = 0.5f * (a->x + b->x) - camera->x, to.j = 0.5f * (a->y + b->y) - camera->y, to.k = 0.5f * (a->z + b->z) - camera->z;
	/* (as wide on screen near or far) */
	line = MAX(FORGE_SELECT_LINE * 0.2f, magnitude3d(&to) * 0.0016f);
	side.i = along.j * to.k - along.k * to.j;
	side.j = along.k * to.i - along.i * to.k;
	side.k = along.i * to.j - along.j * to.i;
	if (normalize3d(&side) < 0.000001f || *count + 6 > FORGE_SELECT_TRIANGLES * 3)
		return;
	a0 = *a, a1 = *a, b0 = *b, b1 = *b;
	a0.x += side.i * line, a0.y += side.j * line, a0.z += side.k * line;
	a1.x -= side.i * line, a1.y -= side.j * line, a1.z -= side.k * line;
	b0.x += side.i * line, b0.y += side.j * line, b0.z += side.k * line;
	b1.x -= side.i * line, b1.y -= side.j * line, b1.z -= side.k * line;
	vertices[*count].point = a0, vertices[(*count)++].color = color;
	vertices[*count].point = a1, vertices[(*count)++].color = color;
	vertices[*count].point = b0, vertices[(*count)++].color = color;
	vertices[*count].point = b0, vertices[(*count)++].color = color;
	vertices[*count].point = a1, vertices[(*count)++].color = color;
	vertices[*count].point = b1, vertices[(*count)++].color = color;
}

static void forge_select_render(
	void)
{
	static struct forge_marker_vertex vertices[FORGE_SELECT_TRIANGLES * 3];
	long count = 0;
	long buffer;
	real_point3d camera;
	real_vector3d look;
	short index;

	if (!forge_globals.active || !forge_globals.select.count || !forge_select_enabled() || !forge_camera_get(&camera, &look))
		return;
	for (index = 0; index < forge_globals.select.count; index++)
	{
		long object_index = forge_select_object_of(index);
		struct object_datum *object = object_index != NONE ? object_get(object_index) : NULL;
		real_vector3d forward, up, left;
		real_point3d corners[8];
		real_point3d low, high;
		short corner;
		short edge;
		static unsigned char const edges[12][2] =
		{
			{ 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 }, { 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 },
		};

		if (!object)
			continue;
		forward = object->object.forward;
		up = object->object.up;
		forge_select_basis(&forward, &up, &left);
		/* (its own box: its collision model's, as the magnets' - forge_magnets.inc) */
		forge_magnet_box(object->definition_index, &low, &high);
		for (corner = 0; corner < 8; corner++)
		{
			real fx = (corner & 1) ? high.x : low.x, ly = (corner & 2) ? high.y : low.y, uz = (corner & 4) ? high.z : low.z;

			corners[corner].x = object->object.position.x + forward.i * fx + left.i * ly + up.i * uz;
			corners[corner].y = object->object.position.y + forward.j * fx + left.j * ly + up.j * uz;
			corners[corner].z = object->object.position.z + forward.k * fx + left.k * ly + up.k * uz;
		}
		for (edge = 0; edge < 12; edge++)
		{
			forge_select_bar(vertices, &count, &camera, &corners[edges[edge][0]], &corners[edges[edge][1]],
				object_index == forge_globals.held_object_index ? 0xF0FFE070 : 0xE0FFB020);
		}
	}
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

/* (tests) forge select aim|kind|unkind|radius|invert|clear|grab|copy|delete|list */
static boolean forge_select_command(
	char const *rest)
{
	short index;

	if (!forge_select_enabled())
	{
		platform_log("forge: select: off (game.forge_multi_select)");
		return FALSE;
	}
	if (!strcmp(rest, "aim"))
		forge_select_aim();
	else if (!strcmp(rest, "kind"))
		forge_select_kind(TRUE);
	else if (!strcmp(rest, "unkind"))
		forge_select_kind(FALSE);
	else if (!strcmp(rest, "radius"))
		forge_select_radius();
	else if (!strcmp(rest, "invert"))
		forge_select_invert();
	else if (!strcmp(rest, "clear"))
		forge_select_clear(FALSE);
	/* (a copy, a delete, of what is held or under the crosshair, as the buttons do) */
	else if (!strcmp(rest, "copy") || !strcmp(rest, "delete") || !strcmp(rest, "grab"))
	{
		long first = forge_globals.select.count ? forge_select_object_of(0) : NONE;

		/* (grab: the first of the selection held; copy and delete: what is held, else the first) */
		if (!strcmp(rest, "grab"))
		{
			if (first == NONE)
				return FALSE;
			if (object_try_and_get(forge_globals.held_object_index))
				forge_drop();
			forge_grab(first);
		}
		else if (!strcmp(rest, "copy"))
		{
			if (!object_try_and_get(forge_globals.held_object_index) && first != NONE)
				forge_grab(first);
			forge_duplicate();
		}
		else
			forge_delete(object_try_and_get(forge_globals.held_object_index) ? forge_globals.held_object_index : first);
	}
	else if (!strcmp(rest, "list"))
	{
		for (index = 0; index < forge_globals.select.count; index++)
		{
			long object_index = forge_select_object_of(index);
			struct object_datum *object = object_index != NONE ? object_get(object_index) : NULL;

			platform_log("forge: select: %d: id %ld %s at %.2f %.2f %.2f", index, forge_globals.select.ids[index],
				object ? forge_tag_leaf(object->definition_index) : "(not here)", object ? object->object.position.x : 0.f,
				object ? object->object.position.y : 0.f, object ? object->object.position.z : 0.f);
		}
		platform_log("forge: select: %d selected", forge_globals.select.count);
	}
	else
		return FALSE;
	return TRUE;
}
