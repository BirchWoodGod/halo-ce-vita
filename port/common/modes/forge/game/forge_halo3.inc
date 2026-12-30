/* forge_halo3.inc: a part of forge.c (included at its end, as the other
forge_*.inc). Halo 3 Forge: on a Halo 3 multiplayer
map (Halo 3 mode, forge_maps' halo3 entries) the palette is the map's own -
its Map Variant palettes' vehicles, weapons, equipment, scenery and
teleporters, by Halo 3's display names (h3_forge.h, kept as the level was
made) -, not every tag of the level (the made level carries the kit's
Halo CE stand-ins and its own instanced geometry as objects, which the
crosshair passes: forge_halo3_level_geometry), and the budget
is Halo 3's as well: each kind's most a variant holds ("No more Fusion Coils:
the map allows 4") and the money of the map's Sandbox Budget, at each kind's
price. The object count (game.forge_objects) still holds.

Nothing here runs outside Halo 3 mode: forge_halo3_active is FALSE, and
without HALO_HALO2 (a build with no Halo 2/3 mode) all of it is stubs. */

#ifdef HALO_HALO2
#include "../../../../linux/game/halo2/h3_forge.h"
#include "../../../../linux/game/halo2/h3_forge_ui.h"
#include "../../../../linux/game/halo2/h3_map_variant.h"

/* (forge_halo3_properties.inc) a placed weapon's spare clips (NONE: not a weapon with a magazine) */
static short forge_halo3_spare_clips_now(struct forge_placed const *placed);

/* each palette entry's Halo 3 entry (h3_forge_get), while the palette is
Halo 3's */
static struct
{
	boolean built;
	long entry_of_palette[MAXIMUM_FORGE_PALETTE_TAGS];
} forge_halo3;

/* Halo 3's run-time counts of each palette kind (the creation menu's X on an object: its
help, the map's - "The item will automatically spawn if the number of this type of item ever falls below
the minimum.", "This sets the maximum number of this type of item that can be on the map. This counts
towards your budget."): the minimum, and the maximum reserved over the placed count - the maximum is
never under the placed count (placing one more raises it, deleting one takes it back down unless more were
reserved), and the budget is spent on the maximum, not the placed count. Kept for the map while the
session's Forge games are of it (new rounds, game types), not in the layout's file */
static struct
{
	char map[32];
	unsigned char minimum[MAXIMUM_FORGE_PALETTE_TAGS];
	unsigned char reserved[MAXIMUM_FORGE_PALETTE_TAGS];
	/* (each kind's in-play count logged as it changes, HALO_H3_FORGE_RUN_TIME_LOG=1) */
	short logged[MAXIMUM_FORGE_PALETTE_TAGS];
	/* (a map variant laid over the map: its title, and how many of each kind its own objects - the map's
	objects now - hold, less those the editor took this session; they count as placed, as the variant's
	spending does) */
	char variant[64];
	unsigned char variant_count[MAXIMUM_FORGE_PALETTE_TAGS];
} forge_halo3_run;

/* whether this Forge game's palette and budget are Halo 3's: a Forge game
(or a layout played) of a Halo 3 map whose palette the made level kept */
static boolean forge_halo3_active(
	void)
{
	short map_index;

	if (!forge_globals.game_active || h3_forge_count() <= 0)
		return FALSE;
	map_index = forge_map_of_level(forge_globals.game_map);
	return forge_map_is_halo3(map_index) && !_stricmp(h3_forge_map(), forge_map_short(map_index));
}

/* whether an object is the level's own geometry, not an object of Halo 3's: the made level places each of a Halo 3
map's instanced geometry pieces as an object of its own ("h3\instances\object 45"), which Halo 3's Forge neither
names nor picks up */
static boolean forge_halo3_level_geometry(
	long object_index)
{
	struct object_datum const *object = object_try_and_get(object_index);
	char const *name = object && forge_globals.game_active && h3_forge_count() > 0 ? tag_get_name(object->definition_index) : NULL;

	return name && !_strnicmp(name, "h3\\instances\\", 13);
}

static short forge_halo3_category(
	short palette)
{
	switch (palette)
	{
	case H3_FORGE_VEHICLES:
		return _forge_category_vehicles;
	case H3_FORGE_WEAPONS:
		return _forge_category_weapons;
	case H3_FORGE_EQUIPMENT:
		return _forge_category_equipment;
	default:
		return _forge_category_scenery;
	}
}

/* the palette made of the map's (forge_palette_build's start); FALSE when
the palette is not Halo 3's (then forge_palette_build builds the usual) */
static boolean forge_halo3_palette_build(
	void)
{
	long index;
	short missing = 0, named = 0;

	forge_halo3.built = FALSE;
	if (!forge_halo3_active())
		return FALSE;
	forge_globals.palette_count = 0;
	for (index = 0; index < h3_forge_count() && forge_globals.palette_count < MAXIMUM_FORGE_PALETTE_TAGS; index++)
	{
		struct h3_forge_entry const *h3 = h3_forge_get(index);
		struct forge_palette_entry *entry;
		long tag_index;
		short other;

		if (!h3 || !h3->made_name[0])
			continue;
		tag_index = tag_loaded(h3->made_group, h3->made_name);
		if (tag_index == NONE)
		{
			missing++;
			platform_log("forge: Halo 3's %s (%s) is not in the level as %s: not offered", h3->display, h3->path,
				h3->made_name);
			continue;
		}
		/* (one made tag twice - two entries the sandbox made one weapon of -:
		the first) */
		for (other = 0; other < forge_globals.palette_count && forge_globals.palette[other].tag_index != tag_index; other++)
			;
		if (other < forge_globals.palette_count)
			continue;
		entry = &forge_globals.palette[forge_globals.palette_count];
		forge_halo3.entry_of_palette[forge_globals.palette_count] = index;
		forge_globals.palette_count++;
		entry->tag_index = tag_index;
		entry->category = forge_halo3_category(h3->palette);
		snprintf(entry->name, sizeof(entry->name), "%s", h3->display);
		/* (its display name's words in the map's own strings - "Bubble Shield" -, where the
		locale has them; else the string id made words, as before) */
		{
			char words[FORGE_NAME_SIZE];

			if (h3_forge_ui_string(h3->display_id, words, sizeof(words)))
			{
				snprintf(entry->name, sizeof(entry->name), "%s", words);
				named++;
			}
		}
	}
	forge_halo3.built = TRUE;
	/* (the run-time counts kept while the map, and the map variant laid over it, are the same) */
	{
		/* (main thread only: one copy kept, not on the stack) */
		static struct h3_map_variant_applied applied_copy;
		struct h3_map_variant_applied *applied = &applied_copy;
		boolean have = h3_map_variant_applied_get(h3_forge_map(), applied);
		char const *title = have ? applied->title : "";

		if (_stricmp(forge_halo3_run.map, h3_forge_map()) || strcmp(forge_halo3_run.variant, title))
		{
			short k;
			long v;
			float spent = 0.0f;

			csmemset(&forge_halo3_run, 0, sizeof(forge_halo3_run));
			snprintf(forge_halo3_run.map, sizeof(forge_halo3_run.map), "%s", h3_forge_map());
			snprintf(forge_halo3_run.variant, sizeof(forge_halo3_run.variant), "%s", title);
			for (k = 0; k < MAXIMUM_FORGE_PALETTE_TAGS; k++)
				forge_halo3_run.logged[k] = NONE;
			/* (the variant's kinds: its minimum, the maximum it reserved and how many it holds, each the
			palette's kind of the same tag) */
			for (v = 0; have && v < applied->kind_count; v++)
			{
				struct h3_map_variant_kind const *kind = &applied->kinds[v];

				for (k = 0; k < forge_globals.palette_count; k++)
				{
					struct h3_forge_entry const *h3 = h3_forge_get(forge_halo3.entry_of_palette[k]);

					if (!h3 || _stricmp(h3->path, kind->path))
						continue;
					forge_halo3_run.minimum[k] = kind->minimum;
					forge_halo3_run.reserved[k] = (unsigned char)MAX(kind->maximum, kind->count);
					forge_halo3_run.variant_count[k] = kind->count;
					spent += h3->price * (float)MAX(kind->maximum, kind->count);
					break;
				}
			}
			/* (some of the files' variants reserve more than their budget by this count - the official
			tournament ones: then each kind holds only what it has placed, so the layout can still grow) */
			if (have && applied->budget > 0.0f && spent > applied->budget + 0.001f)
			{
				float reserved = spent;

				spent = 0.0f;
				for (k = 0; k < forge_globals.palette_count; k++)
				{
					struct h3_forge_entry const *h3 = h3_forge_get(forge_halo3.entry_of_palette[k]);

					forge_halo3_run.reserved[k] = forge_halo3_run.variant_count[k];
					if (h3 && h3->price > 0.0f)
						spent += h3->price * (float)forge_halo3_run.variant_count[k];
				}
				platform_log("forge: Halo 3's map variant \"%s\": its maximums come to $%.0f, over its $%.0f budget - its placed counts held instead",
					title, reserved, applied->budget);
			}
			if (have)
			{
				platform_log("forge: Halo 3's map variant \"%s\" on %s: %ld priced kinds, $%.0f of its $%.0f spent", title,
					h3_forge_map(), applied->kind_count, spent, applied->budget);
			}
		}
	}
	/* (tests: HALO_H3_FORGE_RUN_TIME="<name>:<minimum>:<maximum>;..." - a kind's run-time counts as its menu
	would set them) */
	if (getenv("HALO_H3_FORGE_RUN_TIME"))
	{
		char list[256], *entry, *rest = NULL;

		snprintf(list, sizeof(list), "%s", getenv("HALO_H3_FORGE_RUN_TIME"));
		/* (split by hand: strtok_r is not declared on every host the game builds on) */
		for (entry = list; entry; entry = rest)
		{
			char *colon;
			int minimum = 0, maximum = 0;
			short k;

			if ((rest = strchr(entry, ';')) != NULL)
				*rest++ = 0;
			colon = strchr(entry, ':');
			if (!colon || sscanf(colon + 1, "%d:%d", &minimum, &maximum) != 2)
				continue;
			*colon = 0;
			for (k = 0; k < forge_globals.palette_count; k++)
			{
				if (!_stricmp(forge_globals.palette[k].name, entry))
				{
					forge_halo3_run.minimum[k] = (unsigned char)PIN(minimum, 0, 255);
					forge_halo3_run.reserved[k] = (unsigned char)PIN(maximum, 0, 255);
					platform_log("forge: Halo 3's run-time counts of %s (test): minimum %d, maximum %d", entry, minimum, maximum);
				}
			}
		}
	}
	platform_log("forge: Halo 3's palette of %s: %d kinds (%d not in the level, %d named from the map's strings); budget %.0f",
		h3_forge_map(), forge_globals.palette_count, missing, named, h3_forge_budget());
	return TRUE;
}

static boolean forge_halo3_built(
	void)
{
	return forge_halo3.built;
}

/* a tag's Halo 3 entry while the palette is Halo 3's, else NULL */
static struct h3_forge_entry const *forge_halo3_entry_of_tag(
	long tag_index)
{
	short index;

	if (!forge_halo3.built || !forge_halo3_active() || tag_index == NONE)
		return NULL;
	for (index = 0; index < forge_globals.palette_count; index++)
	{
		if (forge_globals.palette[index].tag_index == tag_index)
			return h3_forge_get(forge_halo3.entry_of_palette[index]);
	}
	return NULL;
}

/* a tag's palette index while the palette is Halo 3's, else NONE */
static short forge_halo3_palette_of_tag(
	long tag_index)
{
	short index;

	if (!forge_halo3.built || !forge_halo3_active() || tag_index == NONE)
		return NONE;
	for (index = 0; index < forge_globals.palette_count; index++)
	{
		if (forge_globals.palette[index].tag_index == tag_index)
			return index;
	}
	return NONE;
}

static short forge_halo3_palette_of_tag(long tag_index);

/* how many of a tag the layout places, with a map variant's own of it */
static short forge_halo3_placed_of(
	long tag_index)
{
	short index, count = 0;
	short palette = forge_halo3_palette_of_tag(tag_index);

	if (palette != NONE)
		count = forge_halo3_run.variant_count[palette];

	for (index = 0; index < forge_globals.placed_count && index < FORGE_MAXIMUM_OBJECTS; index++)
	{
		if (!forge_globals.placed[index].ai && forge_globals.placed[index].tag_index == tag_index)
			count++;
	}
	return count;
}

/* a palette kind's run-time maximum: its placed count, or more where more were reserved (never
over the map's most) */
static short forge_halo3_run_maximum(
	short palette,
	short placed)
{
	struct h3_forge_entry const *h3 = palette >= 0 && palette < forge_globals.palette_count ?
		h3_forge_get(forge_halo3.entry_of_palette[palette]) : NULL;
	short maximum = (short)MAX(placed, (short)forge_halo3_run.reserved[palette]);

	if (h3 && h3->maximum > 0)
		maximum = (short)MIN(maximum, (short)MAX(h3->maximum, placed));
	return maximum;
}

/* what the layout's objects cost (a kind not in the map's palettes, one of
the map's own objects taken into the layout, costs nothing), and how many
of a tag it holds. (Each kind at its run-time maximum - its placed
count, or what more is reserved -, as Halo 3's budget counts it) */
static float forge_halo3_spent(
	long tag_index,
	short *of_tag)
{
	float spent = 0.0f;
	short index;

	if (of_tag)
		*of_tag = tag_index != NONE ? forge_halo3_placed_of(tag_index) : 0;
	if (!forge_halo3.built || !forge_halo3_active())
		return 0.0f;
	for (index = 0; index < forge_globals.palette_count; index++)
	{
		struct h3_forge_entry const *h3 = h3_forge_get(forge_halo3.entry_of_palette[index]);
		short placed;

		if (!h3 || h3->price <= 0.0f)
			continue;
		placed = forge_halo3_placed_of(forge_globals.palette[index].tag_index);
		spent += h3->price * (float)forge_halo3_run_maximum(index, placed);
	}
	return spent;
}

/* how many of the layout's objects of a tag are in play now: placed and still there - on its spot
or carried off (a weapon held stays the layout's until it is gone); not the map's own objects of the kind (the
layout's palette budget is the layout's), not one gone (a grenade picked up, a weapon purged) */
static short forge_halo3_in_play(
	long tag_index)
{
	short index, count = 0;

	for (index = 0; index < forge_globals.placed_count && index < FORGE_MAXIMUM_OBJECTS; index++)
	{
		struct forge_placed const *placed = &forge_globals.placed[index];

		if (!placed->ai && placed->tag_index == tag_index && placed->object_index != NONE && object_try_and_get(placed->object_index))
			count++;
	}
	return count;
}

/* a category's item's tag (forge_category_item's), else NONE */
static long forge_halo3_category_item_tag(
	short category,
	short item_index)
{
	if (category < 0 || category >= NUMBER_OF_FORGE_CATEGORIES || item_index < 0 || item_index >= forge_category_item_count(category) ||
		forge_marker_category_first(category) != NONE || category == _forge_category_effects || category == _forge_category_decals)
	{
		return NONE;
	}
	return forge_globals.palette[forge_globals.palette_first[category] + item_index].tag_index;
}

/* (forge_variant_save, a layout just saved on a Halo 3 map) the session as a Halo 3 map variant file beside it,
<name>.mvar - the game's own format, read back as any of the game's variants is (forge variant <title>): each of
the map's objects the session took away, by its placement's place, and each object of the layout of a kind of the
map's palette, placed where the editor put it. HALO_H3_FORGE_SAVE_MVAR=0: not written */
/* a saved layout's file name without its ".hmv" */
static int forge_halo3_name_length(
	char const *file_name)
{
	size_t length = strlen(file_name);

	if (length > 4 && !_stricmp(file_name + length - 4, ".hmv"))
		length -= 4;
	return (int)length;
}

static void forge_halo3_variant_save(
	char const *map_name,
	char const *file_name,
	char const *title,
	char const *author)
{
	static struct h3_map_variant_edit edits[FORGE_MAXIMUM_OBJECTS + FORGE_FILE_MAXIMUM_CANVAS_ENTRIES];
	struct scenario *scenario = global_scenario_index != NONE ? global_scenario_get() : NULL;
	char folder[512], path[700], why[160];
	long count = 0;
	short at, whole = 0;

	if (!forge_halo3.built || !forge_halo3_active() || !scenario ||
		(getenv("HALO_H3_FORGE_SAVE_MVAR") && !atoi(getenv("HALO_H3_FORGE_SAVE_MVAR"))))
	{
		return;
	}
	if (!forge_store_folder(map_name, 1, folder, sizeof(folder)) ||
		snprintf(path, sizeof(path), "%s/%.*s.mvar", folder, forge_halo3_name_length(file_name), file_name) >= (int)sizeof(path))
	{
		return;
	}
	/* the map's objects taken away: each listed placement's place (a category taken away whole is not written) */
	for (at = 0; at < forge_map_objects.canvas.entry_count && count < (long)NUMBEROF(edits); at++)
	{
		struct forge_file_canvas_entry const *entry = &forge_map_objects.canvas.entries[at];
		struct h3_map_variant_edit *edit = &edits[count];
		real_point3d const *where = NULL;

		if (entry->category >= NUMBER_OF_FORGE_CANVAS_CATEGORIES)
			continue;
		if ((forge_map_objects.canvas.categories >> entry->category) & 1)
		{
			whole++;
			continue;
		}
		if (entry->category == _forge_canvas_items)
		{
			if (entry->index < scenario->netgame_equipment.count)
				where = &TAG_BLOCK_GET_ELEMENT(&scenario->netgame_equipment, entry->index, struct scenario_netgame_equipment)->position;
		}
		else if (forge_map_object_types[entry->category] != NONE)
		{
			long element_size;
			struct tag_block *block = scenario_get_object_type_scenario_datums(scenario, forge_map_object_types[entry->category], &element_size);

			if (block && entry->index < block->count && element_size > 0)
				where = &((struct scenario_object_datum const *)tag_block_get_element_with_size(block, entry->index, element_size))->position;
		}
		if (!where)
			continue;
		csmemset(edit, 0, sizeof(*edit));
		edit->kind = _h3_map_variant_edit_removed;
		edit->position[0] = where->x;
		edit->position[1] = where->y;
		edit->position[2] = where->z;
		count++;
	}
	/* the layout's objects of the map's palette's kinds */
	for (at = 0; at < forge_globals.placed_count && at < FORGE_MAXIMUM_OBJECTS && count < (long)NUMBEROF(edits); at++)
	{
		struct forge_placed const *placed = &forge_globals.placed[at];
		struct h3_forge_entry const *h3 = placed->ai ? NULL : forge_halo3_entry_of_tag(placed->tag_index);
		struct h3_map_variant_edit *edit = &edits[count];
		struct forge_transform transform;
		struct object_datum *object;

		if (!h3)
			continue;
		if (placed->has_home)
			transform = placed->home;
		else if (placed->object_index != NONE && (object = object_try_and_get(placed->object_index)) != NULL)
		{
			transform.position = object->object.position;
			transform.forward = object->object.forward;
			transform.up = object->object.up;
		}
		else
			continue;
		csmemset(edit, 0, sizeof(*edit));
		edit->kind = _h3_map_variant_edit_added;
		snprintf(edit->path, sizeof(edit->path), "%s", h3->path);
		edit->position[0] = transform.position.x;
		edit->position[1] = transform.position.y;
		edit->position[2] = transform.position.z;
		edit->forward[0] = transform.forward.i;
		edit->forward[1] = transform.forward.j;
		edit->forward[2] = transform.forward.k;
		edit->up[0] = transform.up.i;
		edit->up[1] = transform.up.j;
		edit->up[2] = transform.up.k;
		/* (Halo 3's teams: 8 none, else the team's number) */
		edit->team = (unsigned char)(placed->team < 0 ? 8 : placed->team);
		edit->spawn_seconds = (unsigned char)MIN(placed->respawn_seconds, 255);
		/* (Halo 3's symmetry and spare clips: forge_halo3_properties.inc) */
		edit->symmetry = placed->halo3.symmetry;
		edit->spare_clips = forge_halo3_spare_clips_now(placed);
		count++;
	}
	if (whole)
		platform_log("forge: Halo 3 map variant: %d categories of the map's objects taken away whole are not written", whole);
	if (!h3_map_variant_save(h3_forge_map(), path, title, author, edits, count, why, (long)sizeof(why)))
		platform_log("forge: Halo 3 map variant: \"%s\" not written as one: %s", title, why);
}

/* (forge_map_object_take) one of the map's objects of a tag taken by the editor: one fewer of a map variant's
own of the kind (moved into the layout, it is the layout's placed one now) */
static void forge_halo3_map_object_taken(
	long tag_index)
{
	short palette = forge_halo3_palette_of_tag(tag_index);

	if (palette != NONE && forge_halo3_run.variant_count[palette] > 0)
		forge_halo3_run.variant_count[palette]--;
}

/* (forge_menu_halo3.inc's item budget) a kind's (a category's item's) run-time numbers: placed
on the map, the run-time minimum and maximum, how many are in play now; FALSE when the kind is not Halo 3's */
boolean forge_halo3_run_time(
	short category,
	short item_index,
	short *placed,
	short *minimum,
	short *maximum,
	short *in_play)
{
	long tag_index = forge_halo3_category_item_tag(category, item_index);
	short palette = forge_halo3_palette_of_tag(tag_index);

	if (palette == NONE)
		return FALSE;
	*placed = forge_halo3_placed_of(tag_index);
	*maximum = forge_halo3_run_maximum(palette, *placed);
	*minimum = (short)MIN((short)forge_halo3_run.minimum[palette], *maximum);
	*in_play = forge_halo3_in_play(tag_index);
	return TRUE;
}

/* a kind's run-time minimum (maximum FALSE) or maximum stepped: the minimum 0 to the maximum,
the maximum the placed count to the map's most (within the budget: a step up costs the kind's price);
FALSE (with the notice said) when it can't go further */
boolean forge_halo3_run_time_step(
	short category,
	short item_index,
	boolean maximum,
	short step)
{
	long tag_index = forge_halo3_category_item_tag(category, item_index);
	short palette = forge_halo3_palette_of_tag(tag_index), placed, most, now;
	struct h3_forge_entry const *h3;

	if (palette == NONE || !step)
		return FALSE;
	h3 = h3_forge_get(forge_halo3.entry_of_palette[palette]);
	placed = forge_halo3_placed_of(tag_index);
	most = forge_halo3_run_maximum(palette, placed);
	if (!maximum)
	{
		now = (short)MIN((short)forge_halo3_run.minimum[palette], most);
		if (now + step < 0 || now + step > most)
			return FALSE;
		forge_halo3_run.minimum[palette] = (unsigned char)(now + step);
		platform_log("forge: Halo 3's run-time minimum of %s: %d", forge_globals.palette[palette].name, now + step);
		return TRUE;
	}
	now = most;
	if (now + step < placed || now + step > 255 || (h3 && h3->maximum > 0 && now + step > h3->maximum))
	{
		if (step > 0 && h3 && h3->maximum > 0)
			forge_notice("No more %s: the map allows %ld.", h3->display, h3->maximum);
		return FALSE;
	}
	if (step > 0 && h3 && h3_forge_budget() > 0.0f && h3->price > 0.0f &&
		forge_halo3_spent(NONE, NULL) + h3->price * step > h3_forge_budget() + 0.001f)
	{
		forge_notice("Over budget: %s costs $%.0f, $%.0f of $%.0f left.", h3->display, h3->price,
			h3_forge_budget() - forge_halo3_spent(NONE, NULL), h3_forge_budget());
		return FALSE;
	}
	forge_halo3_run.reserved[palette] = (unsigned char)(now + step);
	if (forge_halo3_run.minimum[palette] > now + step)
		forge_halo3_run.minimum[palette] = (unsigned char)(now + step);
	platform_log("forge: Halo 3's run-time maximum of %s: %d (%d placed)", forge_globals.palette[palette].name, now + step, placed);
	return TRUE;
}

/* (forge_item_life_update) a placed item gone from its spot, by its kind's run-time counts:
1 when it comes back now (fewer of its kind in play than the run-time minimum), -1 when it waits (as
many in play as the run-time maximum), 0 when its own respawn time says */
static short forge_halo3_run_time_respawn(
	struct forge_placed const *placed)
{
	short palette = placed && !placed->ai ? forge_halo3_palette_of_tag(placed->tag_index) : NONE;
	short count, maximum, minimum, in_play;

	if (palette == NONE)
		return 0;
	count = forge_halo3_placed_of(placed->tag_index);
	maximum = forge_halo3_run_maximum(palette, count);
	minimum = (short)MIN((short)forge_halo3_run.minimum[palette], maximum);
	in_play = forge_halo3_in_play(placed->tag_index);
	if (getenv("HALO_H3_FORGE_RUN_TIME_LOG") && atoi(getenv("HALO_H3_FORGE_RUN_TIME_LOG")) && in_play != forge_halo3_run.logged[palette])
	{
		forge_halo3_run.logged[palette] = in_play;
		platform_log("forge: Halo 3's run-time %s: %d in play (minimum %d, maximum %d, %d placed)", forge_globals.palette[palette].name,
			in_play, minimum, maximum, count);
	}
	if (in_play >= maximum)
		return -1;
	return in_play < minimum ? 1 : 0;
}

/* whether one more of the tag fits Halo 3's budget (forge_place's check,
before the object count's); FALSE with the notice said */
static boolean forge_halo3_room(
	long tag_index,
	boolean quiet)
{
	struct h3_forge_entry const *h3 = forge_halo3_entry_of_tag(tag_index);
	short of_tag;
	float spent;

	if (!h3)
		return TRUE;
	spent = forge_halo3_spent(tag_index, &of_tag);
	if (h3->maximum > 0 && of_tag >= h3->maximum)
	{
		if (!quiet)
			forge_notice("No more %s: the map allows %ld.", h3->display, h3->maximum);
		return FALSE;
	}
	/* (one more within the run-time maximum reserved costs nothing more) */
	{
		short palette = forge_halo3_palette_of_tag(tag_index);

		if (palette != NONE && of_tag < forge_halo3_run_maximum(palette, of_tag))
			return TRUE;
	}
	if (h3_forge_budget() > 0.0f && h3->price > 0.0f && spent + h3->price > h3_forge_budget() + 0.001f)
	{
		if (!quiet)
			forge_notice("Over budget: %s costs $%.0f, $%.0f of $%.0f left.", h3->display, h3->price,
				h3_forge_budget() - spent, h3_forge_budget());
		return FALSE;
	}
	return TRUE;
}

/* the HUD's budget words ("$140 / $1000"), FALSE when not Halo 3's */
static boolean forge_halo3_budget_words(
	char *words,
	int size)
{
	if (!forge_halo3.built || !forge_halo3_active() || h3_forge_budget() <= 0.0f)
		return FALSE;
	snprintf(words, (size_t)size, "$%.0f / $%.0f", forge_halo3_spent(NONE, NULL), h3_forge_budget());
	return TRUE;
}

/* a kind's line for the Forge menu's box (its price and most), FALSE when
none */
static boolean forge_halo3_item_words(
	long tag_index,
	char *words,
	int size)
{
	struct h3_forge_entry const *h3 = forge_halo3_entry_of_tag(tag_index);
	short of_tag;

	if (!h3)
		return FALSE;
	of_tag = forge_halo3_placed_of(tag_index);
	if (h3->maximum > 0)
		snprintf(words, (size_t)size, "$%.0f each, %d of %ld placed", h3->price, of_tag, h3->maximum);
	else
		snprintf(words, (size_t)size, "$%.0f each, %d placed", h3->price, of_tag);
	return TRUE;
}

/* (forge_netgame.inc) the layout's Halo 3 teleporter pads - the
map's Teleporter palette's sender, receiver and two-way node - as working
teleporters: each one placed gives the engine's netgame teleporter flags
(game_engine_update_teleporter's rule, as the layout's teleporter markers
do), on channels of their own after the markers'. (Paired by their
Channel, forge_halo3_teleporter_flags.) */
/* a pad's flag on its top: the engine teleports a unit whose position
(its feet) is within half a unit of the flag, and a pad is stood on, its
top over the object's origin (Construct's sender node: 1.2 units) - so the
first surface down from over it, the pad's own or the ground's */
static void forge_halo3_pad_top(
	real_point3d *position)
{
	struct collision_result collision;
	real_point3d from = *position;
	real_vector3d down = { { 0.0f, 0.0f, -3.0f } };

	from.z += 2.5f;
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit) |
			FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit),
			&from, &down, NONE, &collision))
	{
		*position = collision.point;
	}
}

/* whether a placed object is a Halo 3 teleporter node (its TEAM row Halo 3's Channel) */
static boolean forge_halo3_placed_teleporter(
	struct forge_placed const *placed)
{
	struct h3_forge_entry const *h3;

	if (!placed || placed->ai || !forge_halo3.built || !forge_halo3_active())
		return FALSE;
	h3 = forge_halo3_entry_of_tag(placed->tag_index);
	return h3 && h3->palette == H3_FORGE_TELEPORTERS;
}

/* the Halo 3 teleporter nodes placed as netgame teleporter flags (flags NULL: only counted).
Halo 3's rule (its Forge help: "Teleporter nodes on the same channel are connected"): each
node's Channel (its TEAM row, forge.c; A when neutral) - a channel's senders go to its
receivers, its two-way nodes in pairs both ways. Each channel's links get engine channels of
their own after the markers' (FORGE_NETGAME_TELEPORTER_TEAM + FORGE_TELEPORTER_CHANNELS on) */
static short forge_halo3_teleporter_flags(
	struct scenario_netgame_flag *flags,
	short room)
{
	enum { SENDER, RECEIVER, TWO_WAY, KINDS };
	long pads[FORGE_TELEPORTER_CHANNELS][KINDS][16];
	short counts[FORGE_TELEPORTER_CHANNELS][KINDS];
	short written = 0, k, kind, c;
	short channel = FORGE_NETGAME_TELEPORTER_TEAM + FORGE_TELEPORTER_CHANNELS;

	if (!forge_halo3.built || !forge_halo3_active())
		return 0;
	csmemset(counts, 0, sizeof(counts));
	for (k = 0; k < forge_globals.placed_count && k < FORGE_MAXIMUM_OBJECTS; k++)
	{
		struct forge_placed const *placed = &forge_globals.placed[k];
		struct h3_forge_entry const *h3 = placed->ai ? NULL : forge_halo3_entry_of_tag(placed->tag_index);

		if (!h3 || h3->palette != H3_FORGE_TELEPORTERS || !object_try_and_get(placed->object_index))
			continue;
		kind = strstr(h3->path, "2way") || strstr(h3->path, "two_way") ? TWO_WAY :
			strstr(h3->path, "reciever") || strstr(h3->path, "receiver") ? RECEIVER : SENDER;
		c = (short)(placed->team < 0 ? 0 : placed->team % FORGE_TELEPORTER_CHANNELS);
		if (counts[c][kind] < 16)
			pads[c][kind][counts[c][kind]++] = placed->object_index;
	}
	/* (one flag: the pad's object's place and facing) */
#define FORGE_HALO3_PAD_FLAG(pad_object, flag_type, team) \
	do { \
		if (flags && written < room) \
		{ \
			struct object_datum const *pad = object_get(pad_object); \
			struct scenario_netgame_flag *flag = &flags[written]; \
			csmemset(flag, 0, sizeof(*flag)); \
			flag->position = pad->object.position; \
			forge_halo3_pad_top(&flag->position); \
			flag->facing = arctangent(pad->object.forward.j, pad->object.forward.i); \
			flag->type = (flag_type); \
			flag->team_index = (short)(team); \
		} \
		written++; \
	} while (0)
	for (c = 0; c < FORGE_TELEPORTER_CHANNELS; c++)
	{
		/* (a channel's senders all to its receivers: one engine channel) */
		if (counts[c][SENDER] > 0 && counts[c][RECEIVER] > 0)
		{
			for (k = 0; k < counts[c][SENDER]; k++)
				FORGE_HALO3_PAD_FLAG(pads[c][SENDER][k], _netgame_flag_teleporter_source, channel);
			for (k = 0; k < counts[c][RECEIVER]; k++)
				FORGE_HALO3_PAD_FLAG(pads[c][RECEIVER][k], _netgame_flag_teleporter_target, channel);
			channel++;
		}
		/* (its two-way nodes in pairs, both ways: two engine channels a pair) */
		for (k = 0; k + 1 < counts[c][TWO_WAY]; k += 2, channel += 2)
		{
			FORGE_HALO3_PAD_FLAG(pads[c][TWO_WAY][k], _netgame_flag_teleporter_source, channel);
			FORGE_HALO3_PAD_FLAG(pads[c][TWO_WAY][k + 1], _netgame_flag_teleporter_target, channel);
			FORGE_HALO3_PAD_FLAG(pads[c][TWO_WAY][k + 1], _netgame_flag_teleporter_source, channel + 1);
			FORGE_HALO3_PAD_FLAG(pads[c][TWO_WAY][k], _netgame_flag_teleporter_target, channel + 1);
		}
	}
#undef FORGE_HALO3_PAD_FLAG
	return written;
}

/* (forge_netgame_update) what the pads' flags depend on - each pad's object
and where it stands, to a tenth of a unit -, so that the flags are built
again when one is placed, moved or deleted */
static unsigned long forge_halo3_teleporter_hash(
	void)
{
	static struct scenario_netgame_flag pads[64];
	unsigned long hash = 2166136261UL;
	short count = forge_halo3_teleporter_flags(pads, NUMBEROF(pads)), k;

	for (k = 0; k < count && k < (short)NUMBEROF(pads); k++)
	{
		long words[4] = { (long)(pads[k].position.x * 10.0f), (long)(pads[k].position.y * 10.0f), (long)(pads[k].position.z * 10.0f),
			(long)pads[k].type | ((long)pads[k].team_index << 8) };
		int w;

		for (w = 0; w < 4; w++)
			hash = (hash ^ (unsigned long)words[w]) * 16777619UL;
	}
	return hash ^ (unsigned long)count;
}

/* (forge_draw, the monitor flying on a Halo 3 map) Halo 3 Forge's own HUD,
the map's ui\chud\sandbox (h3_hud.c); FALSE when not drawn */
static boolean forge_halo3_hud_draw(
	short local_player_index)
{
	int h3_hud_sandbox_draw(short local_player_index, unsigned short sandbox_state, float spent, float budget);
	boolean forge_halo3_menus_wanted(void);
	unsigned short state;

	if (!forge_halo3_menus_wanted() || !forge_halo3_active() || !forge_halo3.built)
		return FALSE;
	/* (its reticle: holding one, on one, else the default) */
	state = forge_globals.hud_label_held ? 0x0004 : forge_globals.hud_label[0] ? 0x0002 : 0x0001;
	return h3_hud_sandbox_draw(local_player_index, state, forge_halo3_spent(NONE, NULL), h3_forge_budget()) != 0;
}

/* the FORGE pane's CHANGE GAME TYPE and CHANGE TEAMS (forge_menu_halo3.inc). Halo 3's Forge
game is a game type of its own whose type can be changed - Slayer, Capture the Flag... - for the next
round; this port's Forge game is its "Forge" variant (forge_variant_build: free for all slayer, no
score reached), and the types are the engine's that a layout is played as (forge_play_types), each
kept as a Forge game: no score reached, respawning at once. A new round of another type is a new
game of the map with the layout as it stands now (taken as a save takes it, not written) - the
engine's variant is set as a game starts, so a map reset cannot change it -, the monitor or the
Spartan as before. Teams: the local player put on red or blue in a team type at once (its unit's
team with it, no death), as Halo 3's Forge moves a player. HALO_H3_FORGE_GAME_TYPES=0: neither row */
static struct
{
	char const *words;
	short play_type;      /* (forge_play_types' index; NONE: forge_variant_build's own) */
} const forge_halo3_game_types[] =
{
	{ "Forge", NONE },
	{ "Slayer", 0 },
	{ "Team Slayer", 1 },
	{ "Capture the Flag", 2 },
	{ "King of the Hill", 3 },
	{ "Oddball", 4 },
};

short forge_halo3_game_type_count(void);
char const *forge_halo3_game_type_words(short type);
short forge_halo3_game_type_now(void);
boolean forge_halo3_new_round_as(short type);
short forge_halo3_team_now(void);
boolean forge_halo3_team_set(short team);

short forge_halo3_game_type_count(
	void)
{
	return (short)NUMBEROF(forge_halo3_game_types);
}

char const *forge_halo3_game_type_words(
	short type)
{
	return type >= 0 && type < (short)NUMBEROF(forge_halo3_game_types) ? forge_halo3_game_types[type].words : "";
}

/* the game's type now: its variant's engine and teams against each type's (the Forge variant by its name) */
short forge_halo3_game_type_now(
	void)
{
	struct game_variant const *now = game_engine_get_variant();
	struct game_variant made;
	struct game_variant forge;
	short type;

	if (!now || !forge_globals.game_active)
		return 0;
	forge_variant_build(&forge);
	if (!csmemcmp(now->human_readable_game_description, forge.human_readable_game_description, sizeof(forge.human_readable_game_description)))
		return 0;
	for (type = 1; type < (short)NUMBEROF(forge_halo3_game_types); type++)
	{
		csmemset(&made, 0, sizeof(made));
		forge_play_types[forge_halo3_game_types[type].play_type].build(&made);
		if (made.game_engine_index == now->game_engine_index && !made.universal_variant.teams == !now->universal_variant.teams)
			return type;
	}
	return 0;
}

/* a new round of a type: the same type, the engine's map reset (the round ask's); another, a new game of
the map, the layout as it stands; FALSE if it can't be */
boolean forge_halo3_new_round_as(
	short type)
{
	struct game_variant variant;
	char why[FORGE_STORE_WHY_SIZE];
	short map_index;

	if (type < 0 || type >= (short)NUMBEROF(forge_halo3_game_types) || !forge_globals.game_active || forge_globals.playing)
		return FALSE;
	if (type == forge_halo3_game_type_now())
	{
		forge_globals.round_requested = TRUE;
		return TRUE;
	}
	map_index = forge_map_of_level(forge_globals.game_map);
	if (map_index == NONE)
		return FALSE;
	if (object_try_and_get(forge_globals.held_object_index))
		forge_drop();
	forge_placed_update();
	forge_homes_update();
	why[0] = 0;
	if (!forge_variant_capture(&forge_variant_layout, forge_globals.variant_title[0] ? forge_globals.variant_title : "New Round", NULL,
		TRUE, why, sizeof(why)))
	{
		forge_menu_notice("%s", why[0] ? why : "The layout can't be taken to the new round.");
		return FALSE;
	}
	forge_globals.variant_pending = TRUE;
	if (forge_halo3_game_types[type].play_type == NONE)
		forge_variant_build(&variant);
	else
	{
		struct game_variant forge;

		forge_play_types[forge_halo3_game_types[type].play_type].build(&variant);
		/* (a Forge game still: no score reached, respawning at once) */
		forge_variant_build(&forge);
		variant.universal_variant.score_to_win = forge.universal_variant.score_to_win;
		variant.universal_variant.respawn_time = 0;
		variant.universal_variant.suicide_penalty = 0;
	}
	platform_log("forge: Halo 3's new round as %s: a new game of %s, the layout's %d records", forge_halo3_game_types[type].words,
		forge_globals.game_map, forge_variant_layout.record_count);
	forge_game_ask(map_index, &variant, FALSE);
	return TRUE;
}

/* (forge_menu_halo3.inc: Halo 3's FORGE pane's GO TO EDIT MODE, the Spartan's) the Spartan made the
monitor, as the d-pad's up does; TRUE when it is */
boolean forge_halo3_edit_mode(
	void)
{
	if (forge_globals.active || !forge_globals.game_active || forge_globals.playing)
		return FALSE;
	forge_begin();
	return forge_globals.active;
}

/* the local player's team (0 red, 1 blue), NONE in a game of no teams */
short forge_halo3_team_now(
	void)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (!player || !forge_globals.game_active || !game_engine_has_teams())
		return NONE;
	return (short)(player->team_index == 1 ? 1 : 0);
}

boolean forge_halo3_team_set(
	short team)
{
	long player_index = local_player_get_player_index(0);
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct object_datum *unit;

	if (!player || team < 0 || team > 1 || forge_halo3_team_now() == NONE)
		return FALSE;
	player->team_index = team;
	player->network_player_data.team_index = (char)team;
	unit = player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
	if (unit)
		unit->object.owner_team_index = team;
	platform_log("forge: Halo 3's CHANGE TEAMS: the player on the %s team", team ? "blue" : "red");
	return TRUE;
}

/* (forge_camera_input, a Halo 3 map's monitor) Halo 3's camera settings, its SETTINGS tab's CAMERA SETTINGS
(h3_pause.c; game.forge_camera_*): the speed's scale of the monitor's (Halo 3's 0.3, 0.8, 1.5 and 2 of its normal
0.8), its thrust's scale of the boost (0.5, 1, 1.5), and whether the keep-level button toggles (else it is held).
From summers-aaron/halo-3 fd0106503 interface/c_player_profile.cpp propagate_settings, camera/flying_camera.cpp.
Every other map's monitor: 1, 1, held, and FALSE: no keep-level button */
static boolean forge_halo3_camera_settings(
	real *speed,
	real *thrust,
	boolean *toggle)
{
	char const *word;

	*speed = 1.f;
	*thrust = 1.f;
	*toggle = FALSE;
	if (!forge_halo3_active())
		return FALSE;
	word = config_string("game.forge_camera_speed");
	*speed = (!strcmp(word, "slow") ? 0.3f : !strcmp(word, "fast") ? 1.5f : !strcmp(word, "very_fast") ? 2.f : 0.8f) / 0.8f;
	word = config_string("game.forge_camera_thrust");
	*thrust = !strcmp(word, "slow") ? 0.5f : !strcmp(word, "fast") ? 1.5f : 1.f;
	*toggle = !strcmp(config_string("game.forge_camera_panning"), "toggle");
	return TRUE;
}

#else

static boolean forge_halo3_camera_settings(real *speed, real *thrust, boolean *toggle) { *speed = 1.f; *thrust = 1.f; *toggle = FALSE; return FALSE; }
static boolean forge_halo3_hud_draw(short local_player_index) { (void)local_player_index; return FALSE; }
static short forge_halo3_teleporter_flags(struct scenario_netgame_flag *flags, short room) { (void)flags; (void)room; return 0; }
static boolean forge_halo3_placed_teleporter(struct forge_placed const *placed) { (void)placed; return FALSE; }
static unsigned long forge_halo3_teleporter_hash(void) { return 0; }
static boolean forge_halo3_level_geometry(long object_index) { (void)object_index; return FALSE; }
static boolean forge_halo3_palette_build(void) { return FALSE; }
static boolean forge_halo3_built(void) { return FALSE; }
static boolean forge_halo3_room(long tag_index, boolean quiet) { (void)tag_index; (void)quiet; return TRUE; }
static boolean forge_halo3_budget_words(char *words, int size) { (void)words; (void)size; return FALSE; }
static boolean forge_halo3_item_words(long tag_index, char *words, int size) { (void)tag_index; (void)words; (void)size; return FALSE; }
static short forge_halo3_run_time_respawn(struct forge_placed const *placed) { (void)placed; return 0; }

#endif
