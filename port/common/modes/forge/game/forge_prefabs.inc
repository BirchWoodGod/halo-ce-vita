/*
FORGE_PREFABS.INC

Forge's prefabs (included by forge.c, for its statics): a few of the layout's objects saved as a small file of
their own - a title, an author, each object by its tag's path with its place from the group's base (the middle of
its objects, at the lowest one's height), its facing and its properties - and placed again where the monitor aims, on the same map or on another that has those
objects. A prefab is a layout file (forge_files.h: version 18, the header's prefab flag) of no map, kept in the
Forge folder's "prefabs" folder, read through the same validator as every layout: a damaged one is refused whole,
with why. An object the map does not have is skipped and the log says which; the rest are placed, all of them or -
when the budget would not take every one - none.

What is saved: the selection (forge_select.inc), or with none the object held or under the crosshair. What is
placed is one step of the undo history, and the selection afterwards. A network client asks the host for each
object with its properties, as one group, which the host places whole or not at all (forge_network.inc); the files
are each machine's own.

Tests: forge prefab save <title> | place <title or file> | delete <title or file> | list.

Design reference only: ElDorito's Forge (no code or data of it used).

SPDX-FileCopyrightText: 2026 BirchWoodGod
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- globals */

/* (forge_variant_capture) only the selection's objects taken: a prefab's capture */
static boolean forge_prefab_capturing;
/* (forge_variant_capture, a prefab's) with no selection, the one object taken */
static long forge_prefab_capture_id = NONE;

static struct forge_file_layout forge_prefab_layout;
static struct forge_store_entry forge_prefab_entries[FORGE_STORE_MAXIMUM_LISTED];

/* ---------- private code */

/* (forge_variant_capture) whether a prefab's capture takes this object */
static boolean forge_prefab_takes(
	struct forge_placed const *placed)
{
	if (placed->ai)
		return FALSE;
	if (forge_prefab_capture_id != NONE)
		return placed->id == forge_prefab_capture_id;
	return forge_select_find(placed->id) != NONE;
}

/* where the monitor aims: where the crosshair meets the map or an object on it, at most 30 world units away; with
nothing there, as far as the monitor holds things, on what is under that point (as a marker let go) */
static boolean forge_prefab_anchor(
	real_point3d *anchor)
{
	unsigned long flags = FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
		FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) |
		FLAG(_collision_test_objects_machines_bit) | FLAG(_collision_test_objects_controls_bit);
	long player_index = local_player_get_player_index(forge_globals.local_player_index);
	long ignored = forge_globals.unit_index != NONE ? forge_globals.unit_index :
		player_index != NONE ? player_get(player_index)->unit_index : NONE;
	struct collision_result collision;
	real_point3d camera;
	real_vector3d forward, along, down;

	if (!forge_camera_get(&camera, &forward))
		return FALSE;
	along.i = forward.i * 30.f;
	along.j = forward.j * 30.f;
	along.k = forward.k * 30.f;
	if (collision_test_vector(flags, &camera, &along, ignored, &collision))
	{
		anchor->x = camera.x + along.i * collision.t;
		anchor->y = camera.y + along.j * collision.t;
		anchor->z = camera.z + along.k * collision.t;
		return TRUE;
	}
	anchor->x = camera.x + forward.i * forge_globals.held_distance;
	anchor->y = camera.y + forward.j * forge_globals.held_distance;
	anchor->z = camera.z + forward.k * forge_globals.held_distance;
	down.i = down.j = 0.f;
	down.k = -4.f;
	if (collision_test_vector(flags, anchor, &down, ignored, &collision))
		anchor->z += down.k * collision.t;
	return TRUE;
}

/* the prefabs saved, by title; how many */
static short forge_prefab_list(
	void)
{
	int count = forge_store_list(FORGE_FILE_PREFAB_MAP_NAME, forge_prefab_entries, FORGE_STORE_MAXIMUM_LISTED);

	return (short)(count > 0 ? count : 0);
}

/* a prefab's file by its file name ("crates.hmv", "crates") or its title; FALSE when there is none */
static boolean forge_prefab_file_of(
	char const *word,
	char *file_name,
	int size)
{
	short count = forge_prefab_list();
	short index;

	for (index = 0; index < count; index++)
	{
		struct forge_store_entry const *entry = &forge_prefab_entries[index];
		size_t stem = strlen(entry->file_name) > strlen(FORGE_FILE_EXTENSION) ?
			strlen(entry->file_name) - strlen(FORGE_FILE_EXTENSION) : 0;

		if (!strcmp(entry->file_name, word) || (strlen(word) == stem && !strncmp(entry->file_name, word, stem)) ||
			(!entry->damaged && !_stricmp(entry->title, word)))
		{
			snprintf(file_name, (size_t)size, "%s", entry->file_name);
			return TRUE;
		}
	}
	return FALSE;
}

/* the selection (or the object held or aimed at) saved as a prefab titled title; what came of it said */
static boolean forge_prefab_save(
	char const *title_text)
{
	char title[FORGE_FILE_TITLE_SIZE];
	char why[FORGE_STORE_WHY_SIZE];
	char saved[FORGE_FILE_NAME_SIZE];
	real_point3d anchor;
	short index;
	boolean captured;

	snprintf(title, sizeof(title), "%s", title_text ? title_text : "");
	why[0] = 0;
	if (!title[0] || !forge_file_text_valid(title, (int)sizeof(title)))
	{
		forge_menu_notice("%s", "That name can't be used.");
		return FALSE;
	}
	forge_prefab_capture_id = NONE;
	forge_select_prune();
	if (!forge_select_enabled() || !forge_globals.select.count)
	{
		long object_index = forge_target_object();
		struct forge_placed *placed = object_index != NONE ? forge_placed_of_object(object_index) : NULL;

		if (!placed || placed->ai)
		{
			forge_menu_notice("%s", "Select the objects to save as a prefab first.");
			platform_log("forge: prefab \"%s\" not saved: nothing selected, held or aimed at", title);
			return FALSE;
		}
		forge_prefab_capture_id = placed->id;
	}
	forge_prefab_capturing = TRUE;
	captured = forge_variant_capture(&forge_prefab_layout, title, NULL, FALSE, why, sizeof(why));
	forge_prefab_capturing = FALSE;
	forge_prefab_capture_id = NONE;
	if (!captured || !forge_prefab_layout.record_count)
	{
		forge_menu_notice("%s", captured ? "Nothing of the selection can be saved as a prefab." : why);
		platform_log("forge: prefab \"%s\" not saved: %s", title, captured ? "no object of the selection can be saved" : why);
		return FALSE;
	}
	if (forge_prefab_layout.record_count > FORGE_FILE_MAXIMUM_PREFAB_RECORDS)
		forge_prefab_layout.record_count = FORGE_FILE_MAXIMUM_PREFAB_RECORDS;
	/* (the group's base: the middle of its objects, at the lowest one's height - what is put where the monitor aims
	when it is placed) */
	anchor.x = anchor.y = 0.f;
	anchor.z = forge_prefab_layout.records[0].position[2];
	for (index = 0; index < forge_prefab_layout.record_count; index++)
	{
		struct forge_file_record const *record = &forge_prefab_layout.records[index];

		anchor.x += record->position[0] / (real)forge_prefab_layout.record_count;
		anchor.y += record->position[1] / (real)forge_prefab_layout.record_count;
		anchor.z = MIN(anchor.z, record->position[2]);
	}
	/* (a prefab is of no map: its folder's name in the map's place, each object's place from its base, nothing of
	the map's own objects or of other maps') */
	csmemset(forge_prefab_layout.map_name, 0, sizeof(forge_prefab_layout.map_name));
	snprintf(forge_prefab_layout.map_name, sizeof(forge_prefab_layout.map_name), "%s", FORGE_FILE_PREFAB_MAP_NAME);
	forge_prefab_layout.map_hash = 0;
	forge_prefab_layout.pack_count = 0;
	forge_prefab_layout.flags = FORGE_FILE_FLAG_PREFAB;
	forge_prefab_layout.version = 0;
	for (index = 0; index < forge_prefab_layout.record_count; index++)
	{
		struct forge_file_record *record = &forge_prefab_layout.records[index];

		record->position[0] -= anchor.x;
		record->position[1] -= anchor.y;
		record->position[2] -= anchor.z;
		if (fabs(record->position[0]) > FORGE_FILE_PREFAB_MAXIMUM_OFFSET ||
			fabs(record->position[1]) > FORGE_FILE_PREFAB_MAXIMUM_OFFSET ||
			fabs(record->position[2]) > FORGE_FILE_PREFAB_MAXIMUM_OFFSET)
		{
			forge_menu_notice("%s", "The selection is too far apart to save as a prefab.");
			platform_log("forge: prefab \"%s\" not saved: an object is more than %.0f world units from the group's base", title,
				FORGE_FILE_PREFAB_MAXIMUM_OFFSET);
			return FALSE;
		}
	}
	if (!forge_store_save(&forge_prefab_layout, NULL, saved, sizeof(saved), why, sizeof(why)))
	{
		forge_menu_notice("%s", why[0] ? why : "The prefab was not saved.");
		platform_log("forge: prefab \"%s\" not saved: %s", title, why);
		return FALSE;
	}
	forge_menu_notice("Prefab \"%s\" saved: %d objects.", title, forge_prefab_layout.record_count);
	platform_log("forge: prefab \"%s\" saved as %s/%s, %d objects, %d kinds, from %.2f %.2f %.2f", title,
		FORGE_FILE_PREFAB_MAP_NAME, saved, forge_prefab_layout.record_count, forge_prefab_layout.path_count, anchor.x,
		anchor.y, anchor.z);
	return TRUE;
}

/* a path's tag among the palette's (the browser's tags: nothing else is ever placed); NONE */
static long forge_prefab_tag(
	struct forge_file_path const *path)
{
	short entry;

	for (entry = 0; entry < forge_globals.palette_count; entry++)
	{
		long tag_index = forge_globals.palette[entry].tag_index;
		char const *name = tag_get_name(tag_index);

		if ((unsigned int)tag_get_group_tag(tag_index) == path->group_tag && name && !_stricmp(name, path->path))
			return tag_index;
	}
	return NONE;
}

/* a record's properties on the object placed from it */
static void forge_prefab_properties(
	struct forge_placed *placed,
	struct forge_file_record const *record)
{
	placed->team = record->team;
	placed->flags = (unsigned char)(record->flags & (FORGE_RECORD_PLACE_AT_START | FORGE_RECORD_PHYSICS_MASK));
	placed->respawn_seconds = record->respawn_seconds;
	forge_halo3_object_from_record(&placed->halo3, record);
	forge_halo3_spare_clips_apply(placed);
	forge_physics_apply(placed);
}

/* a prefab placed where the monitor aims: every object the map has, or - past the budget - none; one step */
static boolean forge_prefab_place(
	char const *file_name)
{
	static long objects[FORGE_FILE_MAXIMUM_PREFAB_RECORDS];
	long tags[FORGE_FILE_MAXIMUM_PATHS];
	char why[FORGE_STORE_WHY_SIZE];
	struct forge_file_layout *layout = &forge_prefab_layout;
	struct structure_bsp *structure = global_structure_bsp_get();
	real_point3d anchor;
	short index;
	short placed_count = 0;
	short missing = 0;
	short outside = 0;
	short refusal = _forge_place_ok;
	boolean failed = FALSE;

	why[0] = 0;
	if (!forge_globals.active || !forge_prefab_anchor(&anchor))
	{
		forge_menu_notice("%s", "A prefab is placed by the monitor.");
		return FALSE;
	}
	if (!forge_store_load(FORGE_FILE_PREFAB_MAP_NAME, file_name, layout, why, sizeof(why)) ||
		!(layout->flags & FORGE_FILE_FLAG_PREFAB))
	{
		forge_menu_notice("Prefab refused: %s", why[0] ? why : "not a prefab");
		platform_log("forge: prefab %s refused: %s", file_name, why[0] ? why : "not a prefab");
		return FALSE;
	}
	forge_palette_ready();
	for (index = 0; index < layout->path_count && index < FORGE_FILE_MAXIMUM_PATHS; index++)
	{
		tags[index] = forge_prefab_tag(&layout->paths[index]);
		if (tags[index] == NONE)
			platform_log("forge: prefab \"%s\": %s is not on this map: its objects are skipped", layout->title,
				layout->paths[index].path);
	}
	if (object_try_and_get(forge_globals.held_object_index))
		forge_drop();
#ifdef HALO_HALO2
	if (forge_net_client())
	{
		forge_select_clear(TRUE);
		forge_globals.select.asked_since = system_milliseconds();
	}
#endif
	forge_undo_group_begin();
	for (index = 0; index < layout->record_count && index < FORGE_FILE_MAXIMUM_PREFAB_RECORDS && !failed; index++)
	{
		struct forge_file_record const *record = &layout->records[index];
		struct forge_transform transform;

		if (record->kind != _forge_record_object || record->path_index >= layout->path_count ||
			tags[record->path_index] == NONE)
		{
			missing++;
			continue;
		}
		transform.position.x = anchor.x + record->position[0];
		transform.position.y = anchor.y + record->position[1];
		transform.position.z = anchor.z + record->position[2];
		if (structure && (transform.position.x < structure->world_bounds.x0 - FORGE_WORLD_BOUNDS_MARGIN ||
			transform.position.x > structure->world_bounds.x1 + FORGE_WORLD_BOUNDS_MARGIN ||
			transform.position.y < structure->world_bounds.y0 - FORGE_WORLD_BOUNDS_MARGIN ||
			transform.position.y > structure->world_bounds.y1 + FORGE_WORLD_BOUNDS_MARGIN ||
			transform.position.z < structure->world_bounds.z0 - FORGE_WORLD_BOUNDS_MARGIN ||
			transform.position.z > structure->world_bounds.z1 + FORGE_WORLD_BOUNDS_MARGIN))
		{
			outside++;
			continue;
		}
		forge_facing_from_angles(record->angles, &transform.forward, &transform.up);
#ifdef HALO_HALO2
		/* (a network client: each asked of the host with its properties, the group placed whole or not at all
		there) */
		if (forge_net_client())
		{
			struct forge_placed properties;

			csmemset(&properties, 0, sizeof(properties));
			properties.team = record->team;
			properties.flags = record->flags;
			properties.respawn_seconds = record->respawn_seconds;
			forge_halo3_object_from_record(&properties.halo3, record);
			forge_net_ask_properties = &properties;
			forge_net_client_ask_copy(tags[record->path_index], &transform, TRUE);
			forge_net_ask_properties = NULL;
			placed_count++;
			continue;
		}
#endif
		objects[placed_count] = forge_place(tags[record->path_index], &transform.position, &transform.forward, &transform.up,
			TRUE, &refusal);
		if (objects[placed_count] == NONE)
		{
			failed = TRUE;
			break;
		}
		if (forge_placed_of_object(objects[placed_count]))
			forge_prefab_properties(forge_placed_of_object(objects[placed_count]), record);
		placed_count++;
	}
#ifdef HALO_HALO2
	if (forge_net_client())
	{
		forge_undo_group_end();
		forge_menu_notice("Placing prefab \"%s\": %d objects", layout->title, placed_count);
		platform_log("forge: prefab \"%s\": asked the host for %d objects at %.2f %.2f %.2f (%d not on this map, %d outside it)",
			layout->title, placed_count, anchor.x, anchor.y, anchor.z, missing, outside);
		return placed_count > 0;
	}
#endif
	/* (one would not go: none of them) */
	if (failed)
	{
		for (index = 0; index < placed_count; index++)
		{
			forge_placed_forget_object(objects[index]);
			object_delete(objects[index]);
			forge_globals.spawned_count--;
		}
		forge_placed_update();
		forge_undo_group_end();
		forge_menu_notice(refusal == _forge_place_budget ? "Can't place prefab \"%s\": over the budget" :
			"Can't place prefab \"%s\": an object can't be placed", layout->title);
		platform_log("forge: prefab \"%s\" not placed (%s, %d of %d would go)", layout->title,
			refusal == _forge_place_budget ? "budget" : "not placed", placed_count, layout->record_count);
		return FALSE;
	}
	if (placed_count)
		forge_select_clear(TRUE);
	for (index = 0; index < placed_count; index++)
	{
		struct object_datum *object = object_get(objects[index]);

		forge_undo_record(_forge_undo_place, objects[index], NULL);
		SET_FLAG(object->object.flags, _object_at_rest_bit, FALSE);
		forge_settle(objects[index]);
		if (forge_select_enabled() && forge_placed_of_object(objects[index]))
			forge_select_add_id(forge_placed_of_object(objects[index])->id);
	}
	forge_undo_group_end();
	if (missing || outside)
		forge_menu_notice("Prefab \"%s\": %d placed, %d skipped", layout->title, placed_count, missing + outside);
	else
		forge_menu_notice("Prefab \"%s\": %d placed", layout->title, placed_count);
	platform_log("forge: prefab \"%s\" placed at %.2f %.2f %.2f: %d placed, %d skipped (%d not on this map, %d outside it)",
		layout->title, anchor.x, anchor.y, anchor.z, placed_count, missing + outside, missing, outside);
	return placed_count > 0;
}

static boolean forge_prefab_delete(
	char const *file_name)
{
	if (!forge_store_delete(FORGE_FILE_PREFAB_MAP_NAME, file_name))
	{
		forge_menu_notice("%s", "That prefab can't be deleted.");
		return FALSE;
	}
	forge_menu_notice("%s", "Prefab deleted.");
	platform_log("forge: prefab %s deleted", file_name);
	return TRUE;
}

/* (tests) forge prefab save <title> | place <title or file> | delete <title or file> | list */
static boolean forge_prefab_command(
	char const *rest)
{
	char file_name[FORGE_FILE_NAME_SIZE];

	if (!strncmp(rest, "save ", 5))
		return forge_prefab_save(rest + 5);
	if (!strncmp(rest, "place ", 6) || !strncmp(rest, "delete ", 7))
	{
		boolean place = rest[0] == 'p';
		char const *word = rest + (place ? 6 : 7);

		if (!forge_prefab_file_of(word, file_name, sizeof(file_name)))
		{
			/* (a file the list does not show - a damaged one by its name: read, and refused with why) */
			snprintf(file_name, sizeof(file_name), "%s%s", word, strstr(word, FORGE_FILE_EXTENSION) ? "" : FORGE_FILE_EXTENSION);
		}
		return place ? forge_prefab_place(file_name) : forge_prefab_delete(file_name);
	}
	if (!strcmp(rest, "list"))
	{
		short count = forge_prefab_list();
		short index;

		for (index = 0; index < count; index++)
		{
			struct forge_store_entry const *entry = &forge_prefab_entries[index];

			platform_log("forge: prefab %d: %s \"%s\"%s%s, %d objects%s", index, entry->file_name,
				entry->damaged ? "" : entry->title, entry->author[0] ? " by " : "", entry->author, entry->objects,
				entry->damaged ? " (damaged: refused)" : "");
		}
		platform_log("forge: %d prefabs", count);
		return TRUE;
	}
	return FALSE;
}
