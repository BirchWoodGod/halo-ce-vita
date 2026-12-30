/* forge_halo3_properties.inc: a part of forge.c (included at its end,
after forge_halo3.inc). Halo 3's object properties that the engine's own
rows have no field for, as Halo 3's map variants keep them and its object
properties screen offers them (the map's sandbox property values, its
multiplayer globals' jmrq tag, give each one's values and words):

- SPARE CLIPS, a weapon's: the clips it comes with past the one loaded.
  Unset, it is the weapon's own (the reserve it comes with, over the
  magazine's size); set, the weapon is placed with a full magazine and that
  many more. A weapon with no magazine (one that runs on a charge) has no
  such row.
- SYMMETRY, an object's, a player spawn's, a CTF flag's or a teleporter's:
  placed in every game, in games with symmetric rules only, or in
  asymmetric ones only (One Flag, One Bomb, Infection, Juggernaut,
  one-sided VIP: h3_gametypes_rules_symmetric). A Forge game places every
  one; a layout played leaves out the other kind's.
- SHAPE, a hill's: a cylinder or a box around the hill point, its radius
  or width, a box's depth, its top and bottom (world units, in half steps).
  A hill with a shape is a hill of its own, its boundary made netgame
  points as the map's own hills' are (forge_netgame.inc); a hill with none
  is its points, as before. Its SPAWN ORDER is its hill number (the
  engine's INDEX row): King moves through the hills in that order, a shared
  order in the layout's order, as Halo 3's area sets sort theirs.

They are saved in the layout (forge_files.h version 17), in the Halo 3 map
variant written beside it, and told over the network with the rest of an
object or a marker (forge_network.inc). Every other map leaves them as they
start, and has no such rows.

How each one behaves follows summers-aaron/halo-3 at fd0106503:
interface/gui_screens/sandbox_editor/gui_screen_object_properties_menu.cpp
(show_only_necessary_fields, handle_list_item_chosen),
scenario/scenario_map_variant.cpp (apply_multiplayer_properties: the
weapon's rounds; setup_object_properties: a weapon's spare clips from its
reserve), game/game_engine.cpp (an object of the other kind of game not
made), game/game_engine_area_set.cpp (the areas' order). */

/* ---------- the layout's file (every build) */

static void forge_halo3_object_capture(
	struct forge_halo3_object const *halo3,
	unsigned long group_tag,
	struct forge_file_record *record)
{
	record->params[FORGE_FILE_HALO3_PARAM_SYMMETRY] = (unsigned char)(halo3->symmetry < NUMBER_OF_FORGE_SYMMETRIES ?
		halo3->symmetry : _forge_symmetry_every_game);
	record->params[FORGE_FILE_HALO3_PARAM_SPARE_CLIPS] = (unsigned char)(group_tag != WEAPON_DEFINITION_TAG ||
		halo3->spare_clips == FORGE_SPARE_CLIPS_OWN ? 0 : MIN(halo3->spare_clips, FORGE_FILE_HALO3_MAXIMUM_SPARE_CLIPS) + 1);
}

static void forge_halo3_object_from_record(
	struct forge_halo3_object *halo3,
	struct forge_file_record const *record)
{
	unsigned char symmetry = record->params[FORGE_FILE_HALO3_PARAM_SYMMETRY];
	unsigned char spare_clips = record->params[FORGE_FILE_HALO3_PARAM_SPARE_CLIPS];

	halo3->symmetry = (unsigned char)(symmetry < NUMBER_OF_FORGE_SYMMETRIES ? symmetry : _forge_symmetry_every_game);
	halo3->spare_clips = (unsigned char)(spare_clips ? spare_clips - 1 : FORGE_SPARE_CLIPS_OWN);
}

/* whether a marker kind has a symmetry: a player spawn, a CTF flag, a
teleporter (Halo 3's rows: a hill's and a ball's have none) */
static boolean forge_halo3_marker_kind_symmetry(
	short kind)
{
	return kind == _forge_spawn_respawn || kind == _forge_spawn_initial || kind == _forge_spawn_flag ||
		kind == _forge_spawn_teleporter_sender || kind == _forge_spawn_teleporter_receiver;
}

static boolean forge_halo3_marker_record_has_symmetry(
	struct forge_file_record const *record)
{
	return record->kind == _forge_record_player_spawn || record->kind == _forge_record_teleporter_in ||
		record->kind == _forge_record_teleporter_out ||
		(record->kind == _forge_record_flag && record->variant == FORGE_FILE_FLAG_TYPE_CTF);
}

/* (forge_spawns_from_layout) a marker just made from a record (NULL: none
made) given the record's Halo 3 properties; TRUE when one was made */
static boolean forge_halo3_marker_from_record(
	struct forge_spawn *spawn,
	struct forge_file_record const *record)
{
	unsigned char const *params = record->params;
	short index;

	if (!spawn)
		return FALSE;
	if (forge_halo3_marker_kind_symmetry(spawn->kind) && params[FORGE_FILE_HALO3_PARAM_SYMMETRY] < NUMBER_OF_FORGE_SYMMETRIES)
		spawn->symmetry = params[FORGE_FILE_HALO3_PARAM_SYMMETRY];
	if (spawn->kind == _forge_spawn_hill && (params[FORGE_FILE_HALO3_PARAM_SHAPE] == _forge_shape_cylinder ||
		params[FORGE_FILE_HALO3_PARAM_SHAPE] == _forge_shape_box))
	{
		spawn->shape = params[FORGE_FILE_HALO3_PARAM_SHAPE];
		for (index = 0; index < FORGE_SHAPE_SIZES; index++)
			spawn->shape_size[index] = (unsigned char)MIN(params[FORGE_FILE_HALO3_PARAM_SHAPE_SIZE + index],
				FORGE_FILE_HALO3_MAXIMUM_SHAPE_SIZE);
		if (spawn->shape != _forge_shape_box)
			spawn->shape_size[1] = 0;
	}
	return TRUE;
}

static void forge_halo3_marker_capture(
	struct forge_spawn const *spawn,
	struct forge_file_record *record)
{
	short index;

	if (forge_halo3_marker_kind_symmetry(spawn->kind) && spawn->symmetry < NUMBER_OF_FORGE_SYMMETRIES)
		record->params[FORGE_FILE_HALO3_PARAM_SYMMETRY] = spawn->symmetry;
	if (spawn->kind == _forge_spawn_hill && (spawn->shape == _forge_shape_cylinder || spawn->shape == _forge_shape_box))
	{
		record->params[FORGE_FILE_HALO3_PARAM_SHAPE] = spawn->shape;
		for (index = 0; index < FORGE_SHAPE_SIZES; index++)
		{
			record->params[FORGE_FILE_HALO3_PARAM_SHAPE_SIZE + index] = (unsigned char)(index == 1 && spawn->shape != _forge_shape_box ? 0 :
				MIN(spawn->shape_size[index], FORGE_FILE_HALO3_MAXIMUM_SHAPE_SIZE));
		}
	}
}

#ifdef HALO_HALO2

/* ---------- Halo 3 maps */

/* (the values both file sets' sandbox property values give, used only where the map's tag can't be read: the
symmetry 0 to 2, spare clips 0 to 2, spawn order 0 to 10, the shapes a cylinder and a box; the sizes 0 to 30 world
units, a box's width and depth 0 to 60) */
enum
{
	FORGE_HALO3_STAND_IN_SPARE_CLIPS = 3,
	FORGE_HALO3_STAND_IN_SPAWN_ORDERS = 11,
	FORGE_HALO3_STAND_IN_SIZE = 30,
	FORGE_HALO3_STAND_IN_WIDE_SIZE = 60,
};

/* a weapon's magazine (NULL: not a weapon, or none - one that runs on a charge) */
static struct weapon_magazine_definition const *forge_halo3_magazine(
	long tag_index)
{
	struct weapon_definition const *definition;

	if (tag_index == NONE || tag_get_group_tag(tag_index) != WEAPON_DEFINITION_TAG)
		return NULL;
	definition = weapon_definition_get(tag_index);
	if (!definition || definition->weapon.magazines.count <= 0)
		return NULL;
	{
		struct weapon_magazine_definition const *magazine = TAG_BLOCK_GET_ELEMENT(&definition->weapon.magazines, 0,
			struct weapon_magazine_definition);

		return magazine && magazine->rounds_loaded_maximum > 0 ? magazine : NULL;
	}
}

/* a placed weapon's spare clips now: as set, else its own - its object's reserve over the magazine's size (Halo 3's
setup_object_properties), or the weapon's as it comes with no object; NONE for no such row */
static short forge_halo3_spare_clips_now(
	struct forge_placed const *placed)
{
	struct weapon_magazine_definition const *magazine = placed->ai ? NULL : forge_halo3_magazine(placed->tag_index);
	struct object_datum *object;

	if (!magazine)
		return NONE;
	if (placed->halo3.spare_clips != FORGE_SPARE_CLIPS_OWN)
		return placed->halo3.spare_clips;
	object = object_try_and_get(placed->object_index);
	if (object && object->definition_index == placed->tag_index)
		return (short)(((struct weapon_datum *)object)->weapon.magazines[0].rounds_total / magazine->rounds_loaded_maximum);
	return (short)(MAX(magazine->rounds_total_initial - MIN(magazine->rounds_total_initial, magazine->rounds_loaded_maximum), 0) /
		magazine->rounds_loaded_maximum);
}

/* (a weapon placed, made again or given its clips) its rounds as its spare clips say: a full magazine and that many
more, within what the magazine holds in all (Halo 3's apply_multiplayer_properties); the weapon's own unset */
static void forge_halo3_spare_clips_apply(
	struct forge_placed *placed)
{
	struct weapon_magazine_definition const *magazine;
	struct object_datum *object;
	struct weapon_magazine *rounds;

	if (placed->halo3.spare_clips == FORGE_SPARE_CLIPS_OWN || placed->ai ||
		!(magazine = forge_halo3_magazine(placed->tag_index)) || !(object = object_try_and_get(placed->object_index)) ||
		object->definition_index != placed->tag_index)
	{
		return;
	}
	rounds = &((struct weapon_datum *)object)->weapon.magazines[0];
	rounds->rounds_loaded = magazine->rounds_loaded_maximum;
	rounds->rounds_total = (short)MIN((long)placed->halo3.spare_clips * magazine->rounds_loaded_maximum,
		(long)MAX(magazine->rounds_total_maximum, 0));
}

static boolean forge_halo3_symmetry_placed(
	unsigned char symmetry)
{
	if (symmetry == _forge_symmetry_every_game || symmetry >= NUMBER_OF_FORGE_SYMMETRIES || !forge_halo3_active())
		return TRUE;
	return h3_gametypes_rules_symmetric() ? symmetry == _forge_symmetry_symmetric : symmetry == _forge_symmetry_asymmetric;
}

/* a list's next value (Halo 3's, the map's; else 0 to count - 1 round) */
static long forge_halo3_value_step(
	char const *name,
	long value,
	short step,
	long count)
{
	long next;

	if (h3_forge_ui_property_step(name, value, step, &next))
		return next;
	return ((value + (step < 0 ? -1 : 1)) % count + count) % count;
}

/* a shape's size row's Halo 3 name (a cylinder's width its radius) */
static char const *forge_halo3_size_name(
	short property,
	short shape)
{
	switch (property)
	{
	case _forge_property_shape_width: return shape == _forge_shape_box ? "shape_width" : "shape_radius";
	case _forge_property_shape_depth: return "shape_depth";
	case _forge_property_shape_top: return "shape_top";
	}
	return "shape_bottom";
}

/* a size stepped by a half (half world units), within the map's range */
static unsigned char forge_halo3_size_step(
	short property,
	short shape,
	unsigned char size,
	short step)
{
	float minimum = 0.f;
	float maximum = (float)(property == _forge_property_shape_depth || (property == _forge_property_shape_width &&
		shape == _forge_shape_box) ? FORGE_HALO3_STAND_IN_WIDE_SIZE : FORGE_HALO3_STAND_IN_SIZE);
	long next;

	h3_forge_ui_property_range(forge_halo3_size_name(property, shape), &minimum, &maximum);
	next = PIN((long)size + (step < 0 ? -1 : 1), (long)(minimum * 2.f), (long)(maximum * 2.f));
	return (unsigned char)PIN(next, 0, FORGE_FILE_HALO3_MAXIMUM_SHAPE_SIZE);
}

static boolean forge_halo3_object_property_apply(
	struct forge_placed *placed,
	short property,
	short step)
{
	switch (property)
	{
	case _forge_property_spare_clips:
	{
		short now = forge_halo3_spare_clips_now(placed);

		if (now == NONE)
			return TRUE;
		placed->halo3.spare_clips = (unsigned char)PIN(forge_halo3_value_step("spare_clips", now, step,
			FORGE_HALO3_STAND_IN_SPARE_CLIPS), 0, FORGE_FILE_HALO3_MAXIMUM_SPARE_CLIPS);
		forge_halo3_spare_clips_apply(placed);
		platform_log("forge: #%ld's spare clips %d", placed->id, (int)placed->halo3.spare_clips);
		return TRUE;
	}
	case _forge_property_symmetry:
		if (placed->ai)
			return TRUE;
		placed->halo3.symmetry = (unsigned char)PIN(forge_halo3_value_step("symmetry", placed->halo3.symmetry, step,
			NUMBER_OF_FORGE_SYMMETRIES), 0, NUMBER_OF_FORGE_SYMMETRIES - 1);
		platform_log("forge: #%ld's symmetry %d", placed->id, (int)placed->halo3.symmetry);
		return TRUE;
	case _forge_property_shape:
	case _forge_property_shape_width:
	case _forge_property_shape_depth:
	case _forge_property_shape_top:
	case _forge_property_shape_bottom:
		return TRUE;
	}
	return FALSE;
}

static void forge_halo3_properties_none(
	struct forge_properties *properties)
{
	properties->halo3 = FALSE;
	properties->symmetry = NONE;
	properties->spare_clips = NONE;
	properties->shape = NONE;
}

static void forge_halo3_object_properties_get(
	struct forge_placed const *placed,
	struct forge_properties *properties)
{
	forge_halo3_properties_none(properties);
	if (!forge_halo3_active() || placed->ai)
		return;
	properties->halo3 = TRUE;
	properties->symmetry = placed->halo3.symmetry;
	properties->spare_clips = forge_halo3_spare_clips_now(placed);
}

static void forge_halo3_marker_properties_get(
	struct forge_spawn const *spawn,
	struct forge_properties *properties)
{
	short index;

	forge_halo3_properties_none(properties);
	if (!forge_halo3_active())
		return;
	properties->halo3 = TRUE;
	if (forge_halo3_marker_kind_symmetry(spawn->kind))
		properties->symmetry = spawn->symmetry;
	if (spawn->kind == _forge_spawn_hill)
	{
		properties->shape = spawn->shape;
		for (index = 0; index < FORGE_SHAPE_SIZES; index++)
			properties->shape_size[index] = (real)spawn->shape_size[index] * 0.5f;
	}
}

static boolean forge_halo3_marker_property_apply(
	struct forge_spawn *spawn,
	short property,
	short step)
{
	if (!forge_halo3_active())
		return property >= _forge_property_spare_clips && property < NUMBER_OF_FORGE_PROPERTIES;
	/* (a hill's SPAWN ORDER: its number, round Halo 3's orders, past any already holding the most points) */
	if (property == _forge_property_team && spawn->kind == _forge_spawn_hill)
	{
		long order = spawn->channel;
		short tries;

		for (tries = 0; tries < FORGE_FILE_MAXIMUM_HILLS; tries++)
		{
			order = forge_halo3_value_step("spawn_order", order, step, FORGE_HALO3_STAND_IN_SPAWN_ORDERS);
			if (order >= 0 && order < FORGE_FILE_MAXIMUM_HILLS &&
				forge_objectives_count(_forge_spawn_hill, (short)order) < FORGE_FILE_MAXIMUM_HILL_POINTS)
			{
				break;
			}
		}
		if (order >= 0 && order < FORGE_FILE_MAXIMUM_HILLS)
			spawn->channel = (short)order;
		return TRUE;
	}
	switch (property)
	{
	case _forge_property_spare_clips:
		return TRUE;
	case _forge_property_symmetry:
		if (forge_halo3_marker_kind_symmetry(spawn->kind))
		{
			spawn->symmetry = (unsigned char)PIN(forge_halo3_value_step("symmetry", spawn->symmetry, step,
				NUMBER_OF_FORGE_SYMMETRIES), 0, NUMBER_OF_FORGE_SYMMETRIES - 1);
		}
		return TRUE;
	case _forge_property_shape:
		/* (Halo 3's shapes, the map's list; a new shape's sizes as Halo 3 sets them: 1 world unit across and up, none
		down) */
		if (spawn->kind == _forge_spawn_hill)
		{
			long shape = spawn->shape ? spawn->shape : (step > 0 ? _forge_shape_box : _forge_shape_cylinder);
			long next;

			if (!h3_forge_ui_property_step("shape_type", shape, step, &next))
				next = shape == _forge_shape_cylinder ? _forge_shape_box : _forge_shape_cylinder;
			if (next != _forge_shape_cylinder && next != _forge_shape_box)
				next = _forge_shape_cylinder;
			spawn->shape = (unsigned char)next;
			csmemset(spawn->shape_size, 0, sizeof(spawn->shape_size));
			spawn->shape_size[0] = 2;
			spawn->shape_size[2] = 2;
			if (next == _forge_shape_box)
				spawn->shape_size[1] = 2;
		}
		return TRUE;
	case _forge_property_shape_width:
	case _forge_property_shape_depth:
	case _forge_property_shape_top:
	case _forge_property_shape_bottom:
		if (spawn->kind == _forge_spawn_hill && spawn->shape && (property != _forge_property_shape_depth || spawn->shape == _forge_shape_box))
		{
			unsigned char *size = &spawn->shape_size[property - _forge_property_shape_width];

			*size = forge_halo3_size_step(property, spawn->shape, *size, step);
		}
		return TRUE;
	}
	return FALSE;
}

/* (the engine's panel, forge_property_text) a Halo 3 row's label and value */
static void forge_halo3_property_text(
	struct forge_properties const *properties,
	short property,
	char *label,
	int label_size,
	char *value,
	int value_size)
{
	static char const *const symmetry[NUMBER_OF_FORGE_SYMMETRIES] = { "EVERY GAME", "SYMMETRIC", "ASYMMETRIC" };
	char words[48];

	switch (property)
	{
	case _forge_property_spare_clips:
		snprintf(label, (size_t)label_size, "%s", "SPARE CLIPS");
		snprintf(value, (size_t)value_size, "%d", properties->spare_clips);
		return;
	case _forge_property_symmetry:
		snprintf(label, (size_t)label_size, "%s", "SYMMETRY");
		if (h3_forge_ui_property_value("symmetry", properties->symmetry, words, sizeof(words)))
			snprintf(value, (size_t)value_size, "%s", words);
		else
			snprintf(value, (size_t)value_size, "%s", symmetry[PIN(properties->symmetry, 0, NUMBER_OF_FORGE_SYMMETRIES - 1)]);
		return;
	case _forge_property_shape:
		snprintf(label, (size_t)label_size, "%s", "SHAPE");
		if (properties->shape && h3_forge_ui_property_value("shape_type", properties->shape, words, sizeof(words)))
			snprintf(value, (size_t)value_size, "%s", words);
		else
			snprintf(value, (size_t)value_size, "%s", properties->shape == _forge_shape_box ? "BOX" :
				properties->shape == _forge_shape_cylinder ? "CYLINDER" : "POINTS");
		return;
	case _forge_property_shape_width:
	case _forge_property_shape_depth:
	case _forge_property_shape_top:
	case _forge_property_shape_bottom:
		snprintf(label, (size_t)label_size, "%s", property == _forge_property_shape_width ?
			(properties->shape == _forge_shape_box ? "WIDTH" : "RADIUS") : property == _forge_property_shape_depth ? "DEPTH" :
			property == _forge_property_shape_top ? "TOP" : "BOTTOM");
		snprintf(value, (size_t)value_size, "%.2f", (double)properties->shape_size[property - _forge_property_shape_width]);
		return;
	}
}

/* (tests: forge objects, forge spawns) an object's or a marker's Halo 3 properties, logged */
static void forge_halo3_object_log(
	short index,
	struct forge_placed const *placed)
{
	struct object_datum *object = object_try_and_get(placed->object_index);
	struct weapon_magazine_definition const *magazine = placed->ai ? NULL : forge_halo3_magazine(placed->tag_index);

	if (!forge_halo3_active())
		return;
	if (magazine && object && object->definition_index == placed->tag_index)
	{
		platform_log("forge: object %d: symmetry %d, spare clips %d (%s), rounds %d + %d", index, (int)placed->halo3.symmetry,
			(int)forge_halo3_spare_clips_now(placed), placed->halo3.spare_clips == FORGE_SPARE_CLIPS_OWN ? "own" : "set",
			(int)((struct weapon_datum *)object)->weapon.magazines[0].rounds_loaded,
			(int)((struct weapon_datum *)object)->weapon.magazines[0].rounds_total);
	}
	else
		platform_log("forge: object %d: symmetry %d", index, (int)placed->halo3.symmetry);
}

static void forge_halo3_marker_log(
	struct forge_spawn const *spawn)
{
	if (!forge_halo3_active())
		return;
	platform_log("forge: marker #%ld: symmetry %d, shape %d, sizes %.1f %.1f %.1f %.1f, spawn order %d", spawn->id,
		(int)spawn->symmetry, (int)spawn->shape, spawn->shape_size[0] * 0.5f, spawn->shape_size[1] * 0.5f,
		spawn->shape_size[2] * 0.5f, spawn->shape_size[3] * 0.5f, spawn->kind == _forge_spawn_hill ? (int)spawn->channel : -1);
}

#else

static void forge_halo3_object_log(short index, struct forge_placed const *placed) { (void)index; (void)placed; }
static void forge_halo3_marker_log(struct forge_spawn const *spawn) { (void)spawn; }
static void forge_halo3_spare_clips_apply(struct forge_placed *placed) { (void)placed; }
static boolean forge_halo3_symmetry_placed(unsigned char symmetry) { (void)symmetry; return TRUE; }
static boolean forge_halo3_object_property_apply(struct forge_placed *placed, short property, short step)
{
	(void)placed;
	(void)step;
	return property >= _forge_property_spare_clips && property < NUMBER_OF_FORGE_PROPERTIES;
}
static void forge_halo3_object_properties_get(struct forge_placed const *placed, struct forge_properties *properties)
{
	(void)placed;
	properties->halo3 = FALSE;
	properties->symmetry = properties->spare_clips = properties->shape = NONE;
}
static void forge_halo3_marker_properties_get(struct forge_spawn const *spawn, struct forge_properties *properties)
{
	(void)spawn;
	properties->halo3 = FALSE;
	properties->symmetry = properties->spare_clips = properties->shape = NONE;
}
static boolean forge_halo3_marker_property_apply(struct forge_spawn *spawn, short property, short step)
{
	(void)spawn;
	(void)step;
	return property >= _forge_property_spare_clips && property < NUMBER_OF_FORGE_PROPERTIES;
}
static void forge_halo3_property_text(struct forge_properties const *properties, short property, char *label,
	int label_size, char *value, int value_size)
{
	(void)properties;
	(void)property;
	(void)label;
	(void)label_size;
	(void)value;
	(void)value_size;
}

#endif
