/*
FORGE_SPAWNS.INC

Forge's markers (included by forge.c, for its statics): the Forge menu's
SPAWNING category places a RESPAWN POINT (where players come back) or an
INITIAL SPAWN (where they start a round), each with a TEAM (any, red,
blue), a GAME TYPE (all, or one of slayer, CTF, oddball, king of the hill,
race, infection) and a facing; TELEPORTERS and OBJECTIVES place their
markers in the same table (forge_netgame.inc).

A marker is no object of the map's: it is drawn (forge_markers.inc: the
see-through marker in its team's color, flat on the ground: a ring, a
chevron where the player faces, an initial spawn's a second ring and a
filled center), for the monitor only, never for the Spartan or in a layout
played; taken (RT), carried and let go like an object, its properties
opened from it (X while holding it: TEAM, GAME TYPE, the kind, YAW),
deleted with Y (held or under the crosshair). It counts in the objects'
budget, at most FORGE_MAXIMUM_SPAWNS of them. The map's own spawns are
drawn gray beside them (read only).

Saved in the layout as version 4's player spawn record (forge_files.h);
read back as the map loads, before anyone spawns, so the round's first
spawns use them; a new round keeps them.

Played (players.c player_spawn, through forge_spawn_location): in a Forge
game or a layout played, a player spawns at one of the layout's points that
fits - its game type, and in a team game its team or any -, the engine's
own rating choosing among them (game_engine_get_starting_location_rating:
the game type's, an enemy or a vehicle close, teammates near, randomness as
find_best_starting_location_index weighs it); a round's first spawn of a
player takes the initial spawns if any fits, else the respawn points. When
none fits, the map's own spawns are used, as before; when some fit but
every one is blocked (an enemy on it), the player waits, as the engine has
one wait, for FORGE_SPAWN_WAIT_TICKS at most before the map's are used.

SPDX-FileCopyrightText: 2026 BirchWoodGod
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- constants */

/* how long a player whose fitting spawn points are all blocked waits before
the map's own are used (game ticks: 3 s) */
#define FORGE_SPAWN_WAIT_TICKS 90

/* the GAME TYPE property's choices, in the window's order: all, then each
game type (its bit, forge_files.h FORGE_FILE_GAME_TYPE_*) */
static struct
{
	unsigned short bits;
	char const *name;
	char const *log_name;
} const forge_spawn_game_types[] =
{
	{ 0, ("ALL"), "all" },
	{ FORGE_FILE_GAME_TYPE_SLAYER, ("SLAYER"), "slayer" },
	{ FORGE_FILE_GAME_TYPE_CTF, ("CTF"), "ctf" },
	{ FORGE_FILE_GAME_TYPE_ODDBALL, ("ODDBALL"), "oddball" },
	{ FORGE_FILE_GAME_TYPE_KING, ("KING OF THE HILL"), "king" },
	{ FORGE_FILE_GAME_TYPE_RACE, ("RACE"), "race" },
};

/* (forge_spawn_kind_names and its log's names: forge.c's, the Forge menu's) */

/* ---------- private code */

static struct forge_spawn *forge_spawn_of_id(
	long id)
{
	short index;

	if (id == NONE || id == 0)
		return NULL;
	for (index = 0; index < forge_globals.spawn_count && index < FORGE_SPAWN_TABLE; index++)
	{
		if (forge_globals.spawns[index].id == id)
			return &forge_globals.spawns[index];
	}
	return NULL;
}

/* the table's markers: the spawn points, teleporters and game type
objects, FORGE_MAXIMUM_SPAWNS of them at most */
static short forge_spawn_points(
	void)
{
	short index;
	short count = 0;

	for (index = 0; index < forge_globals.spawn_count && index < FORGE_SPAWN_TABLE; index++)
		count++;
	return count;
}

static short forge_spawns_of_kind(
	short kind)
{
	short index;
	short count = 0;

	for (index = 0; index < forge_globals.spawn_count && index < FORGE_SPAWN_TABLE; index++)
		count += forge_globals.spawns[index].kind == kind ? 1 : 0;
	return count;
}

/* the GAME TYPE choice of a spawn's bits (NONE: several, from a file) */
static short forge_spawn_game_type_index(
	unsigned short bits)
{
	short index;

	for (index = 0; index < (short)NUMBEROF(forge_spawn_game_types); index++)
	{
		if (forge_spawn_game_types[index].bits == bits)
			return index;
	}
	return NONE;
}

static char const *forge_spawn_game_type_log_name(
	unsigned short bits)
{
	short index = forge_spawn_game_type_index(bits);

	return index != NONE ? forge_spawn_game_types[index].log_name : "several";
}

static char const *forge_spawn_team_log_name(
	signed char team)
{
	return team == 0 ? "red" : team == 1 ? "blue" : "any";
}

/* a spawn's readable name ("Respawn Point, Red"; "Teleporter Sender,
Channel 3"), translated */
static void forge_spawn_name(
	struct forge_spawn const *spawn,
	char *name,
	int size)
{
	char const *kind;

	kind = (forge_spawn_kind_names[spawn->kind % NUMBER_OF_FORGE_MARKER_KINDS]);
	if (forge_spawn_is_effect(spawn) && spawn->effect_tag_index != NONE)
		forge_effect_name(spawn, name, size);
	else if (forge_spawn_is_volume(spawn) || forge_spawn_is_effect(spawn))
		snprintf(name, (size_t)size, "%s", kind);
	else if (forge_spawn_is_teleporter(spawn))
		snprintf(name, (size_t)size, ("%s, Channel %d"), kind, spawn->channel + 1);
	/* (a game type object's: its team, hill, ball or order) */
	else if (spawn->kind == _forge_spawn_flag)
		snprintf(name, (size_t)size, spawn->channel == 0 ? ("%s, Red") : ("%s, Blue"), kind);
	else if (spawn->kind == _forge_spawn_hill)
		snprintf(name, (size_t)size, ("%s, Hill %d"), kind, spawn->channel + 1);
	else if (spawn->kind == _forge_spawn_oddball)
		snprintf(name, (size_t)size, ("%s, Ball %d"), kind, spawn->channel + 1);
	else if (spawn->kind == _forge_spawn_race)
		snprintf(name, (size_t)size, "%s %d", kind, spawn->channel + 1);
	/* (an AI route's point, a patrol area: its route) */
	else if (spawn->kind == _forge_spawn_ai_route || spawn->kind == _forge_spawn_ai_area)
		snprintf(name, (size_t)size, ("%s, Route %d"), kind, spawn->channel + 1);
	else if (spawn->team == 0)
		snprintf(name, (size_t)size, ("%s, Red"), kind);
	else if (spawn->team == 1)
		snprintf(name, (size_t)size, ("%s, Blue"), kind);
	else
		snprintf(name, (size_t)size, "%s", kind);
}

static void forge_spawn_log(
	char const *what,
	struct forge_spawn const *spawn)
{
	if (forge_spawn_is_volume(spawn))
	{
		forge_volume_log(what, spawn);
		return;
	}
	if (forge_spawn_is_effect(spawn))
	{
		forge_effect_log(what, spawn);
		return;
	}
	if (forge_spawn_is_objective(spawn))
	{
		platform_log("forge: %s the %s #%ld (index %d) at %.2f %.2f %.2f facing %.2f %.2f", what,
			forge_spawn_kind_log_names[spawn->kind % NUMBER_OF_FORGE_MARKER_KINDS], spawn->id, spawn->channel,
			spawn->home.position.x, spawn->home.position.y, spawn->home.position.z, spawn->home.forward.i, spawn->home.forward.j);
		return;
	}
	if (spawn->kind == _forge_spawn_ai_route || spawn->kind == _forge_spawn_ai_area)
	{
		platform_log("forge: %s the %s #%ld (route %d, %s %d) at %.2f %.2f %.2f facing %.2f %.2f", what,
			forge_spawn_kind_log_names[spawn->kind % NUMBER_OF_FORGE_MARKER_KINDS], spawn->id, spawn->channel + 1,
			spawn->kind == _forge_spawn_ai_route ? "stop" : "size", spawn->option, spawn->home.position.x,
			spawn->home.position.y, spawn->home.position.z, spawn->home.forward.i, spawn->home.forward.j);
		return;
	}
	if (forge_spawn_is_teleporter(spawn))
	{
		platform_log("forge: %s the %s #%ld (channel %d) at %.2f %.2f %.2f facing %.2f %.2f", what,
			forge_spawn_kind_log_names[spawn->kind % NUMBER_OF_FORGE_MARKER_KINDS], spawn->id, spawn->channel,
			spawn->home.position.x, spawn->home.position.y, spawn->home.position.z, spawn->home.forward.i, spawn->home.forward.j);
		return;
	}
	platform_log("forge: %s the %s #%ld (team %s, game type %s) at %.2f %.2f %.2f facing %.2f %.2f", what,
		forge_spawn_kind_log_names[spawn->kind % NUMBER_OF_FORGE_MARKER_KINDS], spawn->id,
		forge_spawn_team_log_name(spawn->team), forge_spawn_game_type_log_name(spawn->game_types), spawn->home.position.x,
		spawn->home.position.y, spawn->home.position.z, spawn->home.forward.i, spawn->home.forward.j);
}

/* whether a marker of the kind can be added: FALSE when its kind's are the
most (a teleporter past FORGE_FILE_MAXIMUM_TELEPORTERS, a game type object
past FORGE_FILE_MAXIMUM_GAME_OBJECTS or its hill's points full), with the
notice's words when notice */
static boolean forge_marker_kind_room(
	short kind,
	short index,
	boolean notice)
{
	if ((kind == _forge_spawn_teleporter_sender || kind == _forge_spawn_teleporter_receiver) &&
		forge_teleporters_count(NONE, NONE) >= FORGE_FILE_MAXIMUM_TELEPORTERS)
	{
		if (notice)
			forge_notice(("Teleporters full: %d. Delete one to place another."), FORGE_FILE_MAXIMUM_TELEPORTERS);
		return FALSE;
	}
	if ((kind == _forge_spawn_effect && forge_effects_count(kind) >= FORGE_FILE_MAXIMUM_EFFECTS) ||
		(kind == _forge_spawn_decal && forge_effects_count(kind) >= FORGE_FILE_MAXIMUM_DECALS))
	{
		if (notice)
			forge_notice(kind == _forge_spawn_effect ? ("Effects full: %d. Delete one to place another.") :
				("Decals full: %d. Delete one to place another."),
				kind == _forge_spawn_effect ? FORGE_FILE_MAXIMUM_EFFECTS : FORGE_FILE_MAXIMUM_DECALS);
		return FALSE;
	}
	if (kind >= _forge_spawn_volume_kill && kind <= FORGE_LAST_VOLUME_KIND &&
		forge_volumes_count() >= FORGE_FILE_MAXIMUM_VOLUMES)
	{
		if (notice)
			forge_notice(("Volumes full: %d. Delete one to place another."), FORGE_FILE_MAXIMUM_VOLUMES);
		return FALSE;
	}
	if (kind == _forge_spawn_ai_route && forge_spawns_of_kind(_forge_spawn_ai_route) >= FORGE_FILE_MAXIMUM_ROUTE_POINTS)
	{
		if (notice)
			forge_notice(("AI route points full: %d. Delete one to place another."), FORGE_FILE_MAXIMUM_ROUTE_POINTS);
		return FALSE;
	}
	if (kind == _forge_spawn_ai_area && forge_spawns_of_kind(_forge_spawn_ai_area) >= FORGE_FILE_MAXIMUM_AI_AREAS)
	{
		if (notice)
			forge_notice(("Patrol areas full: %d. Delete one to place another."), FORGE_FILE_MAXIMUM_AI_AREAS);
		return FALSE;
	}
	if (kind >= _forge_spawn_flag && kind <= FORGE_LAST_OBJECTIVE_KIND &&
		forge_objectives_count(NONE, NONE) >= FORGE_FILE_MAXIMUM_GAME_OBJECTS)
	{
		if (notice)
			forge_notice(("Game type objects full: %d. Delete one to place another."), FORGE_FILE_MAXIMUM_GAME_OBJECTS);
		return FALSE;
	}
	if (kind == _forge_spawn_hill && index != NONE && forge_objectives_count(_forge_spawn_hill, index) >= FORGE_FILE_MAXIMUM_HILL_POINTS)
	{
		if (notice)
			forge_notice(("Hill %d has %d points: the most."), index + 1, FORGE_FILE_MAXIMUM_HILL_POINTS);
		return FALSE;
	}
	return TRUE;
}

/* a new marker's channel or index: a teleporter's (forge_teleporter_new_
channel), a CTF flag's the team with none yet (red first), a hill point's
the last hill's (a hill of several points), a ball's the first, a race
checkpoint's the next in order */
static short forge_marker_new_index(
	short kind)
{
	short index;

	switch (kind)
	{
	case _forge_spawn_teleporter_sender:
	case _forge_spawn_teleporter_receiver:
		return forge_teleporter_new_channel(kind);
	case _forge_spawn_flag:
		return (short)(forge_objectives_count(_forge_spawn_flag, 0) && !forge_objectives_count(_forge_spawn_flag, 1) ? 1 : 0);
	case _forge_spawn_hill:
		for (index = (short)(forge_globals.spawn_count - 1); index >= 0; index--)
		{
			if (forge_globals.spawns[index].kind == _forge_spawn_hill)
			{
				short hill = forge_globals.spawns[index].channel;

				/* (that hill full: the next) */
				while (hill < FORGE_FILE_MAXIMUM_HILLS - 1 &&
					forge_objectives_count(_forge_spawn_hill, hill) >= FORGE_FILE_MAXIMUM_HILL_POINTS)
				{
					hill++;
				}
				return hill;
			}
		}
		return 0;
	case _forge_spawn_race:
		return (short)MIN(forge_objectives_count(_forge_spawn_race, NONE), FORGE_FILE_MAXIMUM_RACE_CHECKPOINTS - 1);
	case _forge_spawn_ai_route:
	case _forge_spawn_ai_area:
		/* (the last route's: a route's points placed one after another) */
		for (index = (short)(forge_globals.spawn_count - 1); index >= 0; index--)
		{
			if (forge_globals.spawns[index].kind == _forge_spawn_ai_route || forge_globals.spawns[index].kind == _forge_spawn_ai_area)
				return forge_globals.spawns[index].channel;
		}
		return 0;
	}
	return 0;
}

/* a spawn point (a marker of any kind: a teleporter, a game type object
too) added to the layout (id 0: a new id; a network game's client takes the
host's): NULL when there are the most (forge_marker_kind_room) */
static struct forge_spawn *forge_spawn_add(
	long id,
	short kind,
	signed char team,
	unsigned short game_types,
	short channel,
	struct forge_transform const *home)
{
	struct forge_spawn *spawn;
	boolean teleporter = kind == _forge_spawn_teleporter_sender || kind == _forge_spawn_teleporter_receiver;
	boolean objective = kind >= _forge_spawn_flag && kind <= FORGE_LAST_OBJECTIVE_KIND;
	boolean ai_marker = kind == _forge_spawn_ai_route || kind == _forge_spawn_ai_area;
	boolean volume = kind >= _forge_spawn_volume_kill && kind <= FORGE_LAST_VOLUME_KIND;
	boolean effect = kind == _forge_spawn_effect || kind == _forge_spawn_decal;

	if (forge_globals.spawn_count < 0 || forge_globals.spawn_count >= FORGE_SPAWN_TABLE ||
		forge_spawn_points() >= FORGE_MAXIMUM_SPAWNS)
	{
		return NULL;
	}
	if (objective)
		channel = (short)PIN(channel, 0, forge_objective_indices(kind) - 1);
	if (!forge_marker_kind_room(kind, objective ? channel : NONE, FALSE))
		return NULL;
	if (objective)
		channel = (short)PIN(channel, 0, forge_objective_indices(kind) - 1);
	if (!forge_marker_kind_room(kind, objective ? channel : NONE, FALSE))
		return NULL;
	spawn = &forge_globals.spawns[forge_globals.spawn_count++];
	csmemset(spawn, 0, sizeof(*spawn));
	spawn->id = id ? id : ++forge_globals.next_id;
	spawn->kind = (short)(kind >= 0 && kind < NUMBER_OF_FORGE_MARKER_KINDS ? kind : _forge_spawn_respawn);
	/* (a teleporter, a game type object: no team nor game type, its channel
	or index) */
	spawn->team = (signed char)(!teleporter && !objective && !ai_marker && (team == 0 || team == 1) ? team : NONE);
	spawn->game_types = (unsigned short)(teleporter || objective || ai_marker || volume || effect ? 0 : game_types & FORGE_FILE_SPAWN_GAME_TYPES_MASK);
	if (effect)
		forge_effect_set(spawn, NONE, 0);
	spawn->channel = (short)(teleporter ? PIN(channel, 0, FORGE_TELEPORTER_CHANNELS - 1) : objective ? channel :
		ai_marker ? PIN(channel, 0, FORGE_FILE_MAXIMUM_ROUTES - 1) : 0);
	/* (an AI marker's stop or size: a patrol area's middle one, 8 world
	units) */
	spawn->option = (short)(kind == _forge_spawn_ai_area ? 2 : 0);
	spawn->home = *home;
	if (volume)
		forge_volume_defaults(spawn);
	/* (upright, facing along the ground) */
	spawn->home.forward.k = 0.f;
	if (normalize3d(&spawn->home.forward) < 0.0001f)
		spawn->home.forward = *global_forward3d;
	spawn->home.up = *global_up3d;
	return spawn;
}

static void forge_spawn_remove(
	struct forge_spawn *spawn)
{
	short index = (short)(spawn - forge_globals.spawns);

	if (index < 0 || index >= forge_globals.spawn_count)
		return;
	if (forge_globals.held_marker_id == spawn->id)
		forge_globals.held_marker_id = 0;
	/* (an effect's or a decal's: what it shows goes with it) */
	if (forge_spawn_is_effect(spawn))
		forge_effect_release(spawn);
	csmemmove(&forge_globals.spawns[index], &forge_globals.spawns[index + 1],
		(size_t)(forge_globals.spawn_count - index - 1) * sizeof(forge_globals.spawns[0]));
	forge_globals.spawn_count--;
}

static void forge_spawns_clear(
	void)
{
	forge_globals.spawn_count = 0;
	forge_globals.spawns_spawned = 0;
	csmemset(forge_globals.spawn_wait_since, 0, sizeof(forge_globals.spawn_wait_since));
}

/* (the map loaded for a Forge game or a layout played, before anyone
spawns) the layout's player spawns: a version 4 file's only (an older one's
records of that kind were never written, and are skipped as ever); and its
teleporters, a version 5 file's; its game type objects, a version 6
file's */
static void forge_spawns_from_layout(
	struct forge_file_layout const *layout)
{
	short index;
	short taken = 0;
	short teleporters = 0;
	short objectives = 0;
	short ai_markers = 0;
	short volumes = 0;
	short effects = 0;

	if (forge_file_layout_version(layout) < 4)
		return;
	for (index = 0; index < layout->record_count && index < FORGE_FILE_MAXIMUM_RECORDS; index++)
	{
		struct forge_file_record const *record = &layout->records[index];
		struct forge_transform home;
		float angles[3];

		/* (a layout played: a player spawn, a CTF flag or a teleporter for symmetric or asymmetric games only is left
		out of the other's, as Halo 3's map variants place theirs) */
		if (forge_globals.playing && forge_halo3_marker_record_has_symmetry(record) &&
			!forge_halo3_symmetry_placed(record->params[FORGE_FILE_HALO3_PARAM_SYMMETRY]))
		{
			continue;
		}
		/* (a game type object: its type one of the list and its index in
		range, checked by the validator) */
		if (record->kind == _forge_record_flag && forge_file_layout_version(layout) >= 6)
		{
			short kind = record->variant == FORGE_FILE_FLAG_TYPE_CTF ? _forge_spawn_flag :
				record->variant == FORGE_FILE_FLAG_TYPE_HILL ? _forge_spawn_hill :
				record->variant == FORGE_FILE_FLAG_TYPE_ODDBALL ? _forge_spawn_oddball :
				record->variant == FORGE_FILE_FLAG_TYPE_RACE ? _forge_spawn_race : NONE;

			if (kind == NONE)
				continue;
			home.position.x = record->position[0];
			home.position.y = record->position[1];
			home.position.z = record->position[2];
			angles[0] = record->angles[0];
			angles[1] = angles[2] = 0.f;
			forge_facing_from_angles(angles, &home.forward, &home.up);
			if (forge_halo3_marker_from_record(forge_spawn_add(0, kind, NONE, 0, record->team, &home), record))
				objectives++;
			continue;
		}
		/* (an AI route's point, a patrol area: version 12, its route and stop
		or size checked in range by the validator) */
		if ((record->kind == _forge_record_ai_route_point || record->kind == _forge_record_ai_area) &&
			forge_file_layout_version(layout) >= 12)
		{
			struct forge_spawn *marker;

			home.position.x = record->position[0];
			home.position.y = record->position[1];
			home.position.z = record->position[2];
			angles[0] = record->angles[0];
			angles[1] = angles[2] = 0.f;
			forge_facing_from_angles(angles, &home.forward, &home.up);
			marker = forge_spawn_add(0, record->kind == _forge_record_ai_route_point ? _forge_spawn_ai_route : _forge_spawn_ai_area,
				NONE, 0, record->team, &home);
			if (marker)
			{
				marker->option = record->variant;
				ai_markers++;
			}
			continue;
		}
		/* (a volume: version 14's, its type, shape, size, amount and target
		checked in range by the validator) */
		if (record->kind == _forge_record_volume && forge_file_layout_version(layout) >= FORGE_FILE_VOLUMES_VERSION)
		{
			struct forge_spawn *spawn;

			home.position.x = record->position[0];
			home.position.y = record->position[1];
			home.position.z = record->position[2];
			angles[0] = record->angles[0];
			angles[1] = angles[2] = 0.f;
			forge_facing_from_angles(angles, &home.forward, &home.up);
			spawn = forge_spawn_add(0, (short)(_forge_spawn_volume_kill + PIN(record->variant, 0,
				NUMBER_OF_FORGE_FILE_VOLUME_TYPES - 1)), NONE, 0, 0, &home);
			if (spawn)
			{
				forge_volume_from_record(spawn, record);
				volumes++;
			}
			continue;
		}
		/* (an effect or a decal: version 16's, its tag by path) */
		if ((record->kind == _forge_record_effect || record->kind == _forge_record_decal) &&
			forge_file_layout_version(layout) >= FORGE_FILE_EFFECTS_VERSION)
		{
			if (forge_effect_from_record(layout, record))
				effects++;
			continue;
		}
		/* (a teleporter: its channel, checked in range by the validator) */
		if ((record->kind == _forge_record_teleporter_in || record->kind == _forge_record_teleporter_out) &&
			forge_file_layout_version(layout) >= 5)
		{
			home.position.x = record->position[0];
			home.position.y = record->position[1];
			home.position.z = record->position[2];
			angles[0] = record->angles[0];
			angles[1] = angles[2] = 0.f;
			forge_facing_from_angles(angles, &home.forward, &home.up);
			if (forge_halo3_marker_from_record(forge_spawn_add(0, record->kind == _forge_record_teleporter_in ?
				_forge_spawn_teleporter_sender : _forge_spawn_teleporter_receiver, NONE, 0, record->team, &home), record))
			{
				teleporters++;
			}
			continue;
		}
		if (record->kind != _forge_record_player_spawn)
			continue;
		home.position.x = record->position[0];
		home.position.y = record->position[1];
		home.position.z = record->position[2];
		angles[0] = record->angles[0];
		angles[1] = angles[2] = 0.f;
		forge_facing_from_angles(angles, &home.forward, &home.up);
		if (forge_halo3_marker_from_record(forge_spawn_add(0, (record->flags & FORGE_RECORD_SPAWN_INITIAL) ?
			_forge_spawn_initial : _forge_spawn_respawn, record->team, record->game_types, 0, &home), record))
		{
			taken++;
		}
	}
	if (taken)
	{
		platform_log("forge: layout \"%s\": %d player spawn points (%d initial, %d respawn)", layout->title, taken,
			forge_spawns_of_kind(_forge_spawn_initial), forge_spawns_of_kind(_forge_spawn_respawn));
	}
	if (objectives)
	{
		platform_log("forge: layout \"%s\": %d game type objects (%d CTF flags, %d hill points, %d oddball spawns, %d race "
			"checkpoints)", layout->title, objectives, forge_spawns_of_kind(_forge_spawn_flag), forge_spawns_of_kind(_forge_spawn_hill),
			forge_spawns_of_kind(_forge_spawn_oddball), forge_spawns_of_kind(_forge_spawn_race));
	}
	if (volumes)
	{
		platform_log("forge: layout \"%s\": %d volumes (%d kill, %d damage, %d gravity, %d garbage)", layout->title, volumes,
			forge_spawns_of_kind(_forge_spawn_volume_kill), forge_spawns_of_kind(_forge_spawn_volume_damage),
			forge_spawns_of_kind(_forge_spawn_volume_gravity), forge_spawns_of_kind(_forge_spawn_volume_garbage));
	}
	if (effects)
	{
		platform_log("forge: layout \"%s\": %d effects and decals (%d effects, %d decals)", layout->title, effects,
			forge_spawns_of_kind(_forge_spawn_effect), forge_spawns_of_kind(_forge_spawn_decal));
	}
	if (teleporters)
	{
		platform_log("forge: layout \"%s\": %d teleporters (%d senders, %d receivers)", layout->title, teleporters,
			forge_spawns_of_kind(_forge_spawn_teleporter_sender), forge_spawns_of_kind(_forge_spawn_teleporter_receiver));
	}
	if (ai_markers)
	{
		platform_log("forge: layout \"%s\": %d AI route points, %d patrol areas", layout->title,
			forge_spawns_of_kind(_forge_spawn_ai_route), forge_spawns_of_kind(_forge_spawn_ai_area));
	}
}

/* (forge_variant_capture, a save) the spawn points as version 4's records
after the objects', the teleporters as version 5's; how many could not be
(the file full; a sender whose channel has no receiver leads nowhere: not
saved, said) */
static short forge_spawns_capture(
	struct forge_file_layout *layout)
{
	short index;
	short skipped = 0;
	short unpaired = 0;

	for (index = 0; index < forge_globals.spawn_count && index < FORGE_SPAWN_TABLE; index++)
	{
		struct forge_spawn const *spawn = &forge_globals.spawns[index];
		struct forge_file_record *record;
		float angles[3];
		short axis;

		if (spawn->kind == _forge_spawn_teleporter_sender &&
			!forge_teleporters_count(_forge_spawn_teleporter_receiver, spawn->channel))
		{
			unpaired++;
			skipped++;
			continue;
		}

		for (axis = 0; axis < 3; axis++)
		{
			real coordinate = axis == 0 ? spawn->home.position.x : axis == 1 ? spawn->home.position.y : spawn->home.position.z;

			if (!(coordinate > -FORGE_FILE_MAXIMUM_COORDINATE + 1.f && coordinate < FORGE_FILE_MAXIMUM_COORDINATE - 1.f))
				break;
		}
		if (axis < 3 || layout->record_count >= FORGE_FILE_MAXIMUM_RECORDS)
		{
			skipped++;
			continue;
		}
		record = &layout->records[layout->record_count];
		csmemset(record, 0, sizeof(*record));
		record->path_index = FORGE_FILE_NO_PATH;
		/* (a volume: version 14's record; an effect or a decal: version 16's) */
		if (forge_spawn_is_volume(spawn) || forge_spawn_is_effect(spawn))
		{
			if (forge_spawn_is_volume(spawn))
			{
				forge_volume_to_record(spawn, record);
			}
			else if (!forge_effect_to_record(spawn, layout, record))
			{
				csmemset(record, 0, sizeof(*record));
				skipped++;
				continue;
			}
			record->position[0] = spawn->home.position.x;
			record->position[1] = spawn->home.position.y;
			record->position[2] = spawn->home.position.z;
			forge_angles_from_facing(&spawn->home.forward, global_up3d, angles);
			record->angles[0] = angles[0];
			layout->record_count++;
			layout->flags |= FORGE_FILE_FLAG_NETGAME_SPAWNS;
			continue;
		}
		/* (a game type object: version 6's netgame flag record) */
		if (forge_spawn_is_objective(spawn))
		{
			record->kind = _forge_record_flag;
			record->variant = (unsigned char)(spawn->kind == _forge_spawn_flag ? FORGE_FILE_FLAG_TYPE_CTF :
				spawn->kind == _forge_spawn_hill ? FORGE_FILE_FLAG_TYPE_HILL : spawn->kind == _forge_spawn_oddball ?
				FORGE_FILE_FLAG_TYPE_ODDBALL : FORGE_FILE_FLAG_TYPE_RACE);
			record->team = (signed char)PIN(spawn->channel, 0, forge_file_flag_type_indices(record->variant) - 1);
			forge_halo3_marker_capture(spawn, record);
			record->position[0] = spawn->home.position.x;
			record->position[1] = spawn->home.position.y;
			record->position[2] = spawn->home.position.z;
			forge_angles_from_facing(&spawn->home.forward, global_up3d, angles);
			record->angles[0] = angles[0];
			layout->record_count++;
			layout->flags |= FORGE_FILE_FLAG_NETGAME_SPAWNS;
			continue;
		}
		/* (an AI route's point, a patrol area: version 12's) */
		if (spawn->kind == _forge_spawn_ai_route || spawn->kind == _forge_spawn_ai_area)
		{
			record->kind = spawn->kind == _forge_spawn_ai_route ? _forge_record_ai_route_point : _forge_record_ai_area;
			record->team = (signed char)PIN(spawn->channel, 0, FORGE_FILE_MAXIMUM_ROUTES - 1);
			record->variant = (unsigned char)PIN(spawn->option, 0, spawn->kind == _forge_spawn_ai_route ?
				NUMBER_OF_FORGE_FILE_ROUTE_STOPS - 1 : FORGE_FILE_AI_AREA_SIZES - 1);
			record->position[0] = spawn->home.position.x;
			record->position[1] = spawn->home.position.y;
			record->position[2] = spawn->home.position.z;
			forge_angles_from_facing(&spawn->home.forward, global_up3d, angles);
			record->angles[0] = angles[0];
			layout->record_count++;
			layout->flags |= FORGE_FILE_FLAG_NETGAME_SPAWNS;
			continue;
		}
		if (forge_spawn_is_teleporter(spawn))
		{
			record->kind = spawn->kind == _forge_spawn_teleporter_sender ? _forge_record_teleporter_in :
				_forge_record_teleporter_out;
			record->team = (signed char)PIN(spawn->channel, 0, FORGE_FILE_MAXIMUM_TELEPORTER_CHANNELS - 1);
			forge_halo3_marker_capture(spawn, record);
			record->position[0] = spawn->home.position.x;
			record->position[1] = spawn->home.position.y;
			record->position[2] = spawn->home.position.z;
			forge_angles_from_facing(&spawn->home.forward, global_up3d, angles);
			record->angles[0] = angles[0];
			layout->record_count++;
			layout->flags |= FORGE_FILE_FLAG_NETGAME_SPAWNS;
			continue;
		}
		record->kind = _forge_record_player_spawn;
		record->team = spawn->team == 0 || spawn->team == 1 ? spawn->team : -1;
		record->game_types = (unsigned short)(spawn->game_types & FORGE_FILE_SPAWN_GAME_TYPES_MASK);
		record->flags = spawn->kind == _forge_spawn_initial ? FORGE_RECORD_SPAWN_INITIAL : 0;
		forge_halo3_marker_capture(spawn, record);
		record->position[0] = spawn->home.position.x;
		record->position[1] = spawn->home.position.y;
		record->position[2] = spawn->home.position.z;
		forge_angles_from_facing(&spawn->home.forward, global_up3d, angles);
		record->angles[0] = angles[0];
		layout->record_count++;
		layout->flags |= FORGE_FILE_FLAG_NETGAME_SPAWNS;
	}
	if (unpaired)
	{
		platform_log("forge: %d teleporter senders with no receiver on their channel not saved", unpaired);
		forge_notice(("%d teleporter senders have no receiver: not saved"), unpaired);
	}
	return skipped;
}

static void forge_spawn_yaw_step(struct forge_spawn *spawn, short property, short step, boolean held);

/* a spawn point's property stepped (the properties window's rows: team,
the respawn's row its game type, the place at start's its kind, yaw): the
host's and a local game's (a client asks the host: forge_property_apply).
held: its facing the marker's as it is held */
static void forge_spawn_property_apply(
	struct forge_spawn *spawn,
	short property,
	short step,
	boolean held)
{
	/* (Halo 3's rows - a marker's symmetry, a hill's boundary: forge_halo3.inc) */
	if (forge_halo3_marker_property_apply(spawn, property, step))
	{
		forge_spawn_log("properties of", spawn);
		return;
	}
	/* (a volume's: its own rows, its yaw as a marker's) */
	if (forge_spawn_is_volume(spawn) && property != _forge_property_yaw)
	{
		forge_volume_property_apply(spawn, property, step);
		return;
	}
	/* (an AI route's point or a patrol area: its route in the team's row,
	its stop or size in the respawn's, route point or area in the place at
	start's, its yaw) */
	if (spawn->kind == _forge_spawn_ai_route || spawn->kind == _forge_spawn_ai_area)
	{
		short options = spawn->kind == _forge_spawn_ai_route ? NUMBER_OF_FORGE_FILE_ROUTE_STOPS : FORGE_FILE_AI_AREA_SIZES;

		switch (property)
		{
		case _forge_property_team:
			spawn->channel = (short)((spawn->channel + step + FORGE_FILE_MAXIMUM_ROUTES) % FORGE_FILE_MAXIMUM_ROUTES);
			break;
		case _forge_property_respawn:
			spawn->option = (short)((spawn->option + step + options) % options);
			break;
		case _forge_property_place_at_start:
		{
			short kind = spawn->kind == _forge_spawn_ai_route ? _forge_spawn_ai_area : _forge_spawn_ai_route;

			if (!forge_marker_kind_room(kind, NONE, TRUE))
				return;
			spawn->kind = kind;
			spawn->option = (short)(kind == _forge_spawn_ai_area ? 2 : 0);
			break;
		}
		case _forge_property_yaw:
		case _forge_property_reset_rotation:
			forge_spawn_yaw_step(spawn, property, step, held);
			break;
		default:
			return;
		}
		forge_spawn_log("properties of", spawn);
		return;
	}
	/* (an effect's or a decal's: its own rows) */
	if (forge_spawn_is_effect(spawn))
	{
		forge_effect_property_apply(spawn, property, step, held);
		return;
	}
	/* (a teleporter's: its channel in the team's row, sender or receiver in
	the place at start's, its yaw; no game type) */
	if (forge_spawn_is_teleporter(spawn) && property == _forge_property_team)
	{
		spawn->channel = (short)((spawn->channel + step + FORGE_TELEPORTER_CHANNELS) % FORGE_TELEPORTER_CHANNELS);
		forge_spawn_log("properties of", spawn);
		return;
	}
	if (forge_spawn_is_teleporter(spawn) && property == _forge_property_place_at_start)
	{
		spawn->kind = (short)(spawn->kind == _forge_spawn_teleporter_sender ? _forge_spawn_teleporter_receiver :
			_forge_spawn_teleporter_sender);
		forge_spawn_log("properties of", spawn);
		return;
	}
	if (forge_spawn_is_teleporter(spawn) && property == _forge_property_respawn)
		return;
	/* (a game type object's: its index in the team's row - a CTF flag's
	team, a hill's number (one of the most points skipped), a ball's, a
	checkpoint's order -, its yaw; the rest read only) */
	if (forge_spawn_is_objective(spawn) && property == _forge_property_team)
	{
		short indices = forge_objective_indices(spawn->kind);
		short index = spawn->channel;
		short tries;

		for (tries = 0; tries < indices; tries++)
		{
			index = (short)((index + step + indices) % indices);
			if (spawn->kind != _forge_spawn_hill || forge_objectives_count(_forge_spawn_hill, index) < FORGE_FILE_MAXIMUM_HILL_POINTS)
				break;
		}
		spawn->channel = index;
		forge_spawn_log("properties of", spawn);
		return;
	}
	if (forge_spawn_is_objective(spawn) && (property == _forge_property_respawn || property == _forge_property_place_at_start))
		return;
	switch (property)
	{
	case _forge_property_team:
		/* (any, red, blue) */
		spawn->team = (signed char)(((spawn->team + 1 + step + 3) % 3) - 1);
		break;
	case _forge_property_respawn:
	{
		short count = (short)NUMBEROF(forge_spawn_game_types);
		short index = forge_spawn_game_type_index(spawn->game_types);

		/* (several, from a file: ALL first) */
		index = index == NONE ? (short)(step > 0 ? 0 : count - 1) : (short)((index + step + count) % count);
		spawn->game_types = forge_spawn_game_types[index].bits;
		break;
	}
	case _forge_property_place_at_start:
		spawn->kind = (short)(spawn->kind == _forge_spawn_initial ? _forge_spawn_respawn : _forge_spawn_initial);
		break;
	case _forge_property_yaw:
	case _forge_property_reset_rotation:
		forge_spawn_yaw_step(spawn, property, step, held);
		break;
	default:
		return;
	}
	forge_spawn_log("properties of", spawn);
}

/* a spawn point's (or a game mode's marker's) yaw stepped by the rotate
mode's snapping, or reset (property _forge_property_reset_rotation) */
static void forge_spawn_yaw_step(
	struct forge_spawn *spawn,
	short property,
	short step,
	boolean held)
{
	{
		/* (the yaw alone: a player spawns upright) */
		real_vector3d *forward = held ? &forge_globals.held_forward : &spawn->home.forward;
		real stepping = (real)(forge_rotate_snaps[forge_globals.rotate_snap] > 0 ? forge_rotate_snaps[forge_globals.rotate_snap] :
			FORGE_ANGLE_STEP);
		real degrees = property == _forge_property_reset_rotation ? 0.f :
			RADIANS_TO_DEGREES(arctangent(forward->j, forward->i)) / stepping;
		real whole = forge_round(degrees);

		if (property != _forge_property_reset_rotation)
		{
			if (step > 0)
				degrees = (degrees - whole < -0.01f ? whole : whole + 1.f) * stepping;
			else
				degrees = (degrees - whole > 0.01f ? whole : whole - 1.f) * stepping;
		}
		forward->i = cosine(DEGREES_TO_RADIANS(degrees));
		forward->j = sine(DEGREES_TO_RADIANS(degrees));
		forward->k = 0.f;
		if (held)
			forge_globals.held_up = *global_up3d;
	}
}

static void forge_spawn_properties_get(
	struct forge_spawn const *spawn,
	struct forge_properties *properties)
{
	real_vector3d const *forward = spawn->id == forge_globals.held_marker_id ? &forge_globals.held_forward :
		&spawn->home.forward;
	short game_type = forge_spawn_game_type_index(spawn->game_types);

	forge_spawn_name(spawn, properties->name, sizeof(properties->name));
	properties->spawn = TRUE;
	if (forge_spawn_is_volume(spawn))
		forge_volume_properties_get(spawn, properties);
	if (forge_spawn_is_effect(spawn))
	{
		properties->effect = TRUE;
		properties->effect_value = spawn->effect_value;
	}
	properties->spawn_kind = spawn->kind;
	properties->team = spawn->team;
	properties->channel = spawn->channel;
	properties->marker_option = spawn->option;
	properties->yaw = (short)forge_round(RADIANS_TO_DEGREES(arctangent(forward->j, forward->i)));
	forge_halo3_marker_properties_get(spawn, properties);
	/* (a game type object's: whether the game type has it whole - CTF a
	flag of each team, King a hill of three points or more, Race two
	checkpoints or more; a ball's one) */
	if (forge_spawn_is_objective(spawn))
	{
		properties->linked = spawn->kind == _forge_spawn_flag ? forge_objectives_count(_forge_spawn_flag, 0) &&
			forge_objectives_count(_forge_spawn_flag, 1) : spawn->kind == _forge_spawn_hill ?
			forge_objectives_count(_forge_spawn_hill, spawn->channel) >= 3 : spawn->kind == _forge_spawn_race ?
			forge_objectives_count(_forge_spawn_race, NONE) >= 2 : TRUE;
		properties->game_type_name[0] = 0;
		return;
	}
	properties->linked = forge_spawn_is_teleporter(spawn) && forge_teleporters_count((short)(spawn->kind ==
		_forge_spawn_teleporter_sender ? _forge_spawn_teleporter_receiver : _forge_spawn_teleporter_sender), spawn->channel) > 0;
	properties->yaw = (short)forge_round(RADIANS_TO_DEGREES(arctangent(forward->j, forward->i)));
	snprintf(properties->game_type_name, sizeof(properties->game_type_name), "%s",
		game_type != NONE ? (forge_spawn_game_types[game_type].name) : ("SEVERAL"));
}

/* where a spawn point made or let go stands: on the ground under the
point, a little over it (as a character's marker) */
static void forge_spawn_grounded(
	real_point3d *position)
{
	real_vector3d down;
	struct collision_result collision;

	down.i = 0.f;
	down.j = 0.f;
	down.k = -4.f;
	if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit), position,
		&down, NONE, &collision))
	{
		position->z += down.k * collision.t + FORGE_MARKER_CLEARANCE;
	}
}

/* (the Forge menu's SPAWNING, TELEPORTERS, OBJECTIVES) a marker of the kind
placed in front of the camera, facing the way it looks, and held */
static void forge_spawn_choose(
	short kind)
{
	real_point3d position;
	real_vector3d forward;
	struct forge_transform home;
	struct forge_spawn *spawn;
	real distance;

	if (!forge_camera_get(&position, &forward))
		return;
	if (forge_objects_counted() >= forge_objects_budget() || forge_spawn_points() >= FORGE_MAXIMUM_SPAWNS ||
		!forge_marker_kind_room(kind, NONE, FALSE))
	{
		if (!forge_marker_kind_room(kind, NONE, TRUE))
			;
		else if (forge_spawn_points() >= FORGE_MAXIMUM_SPAWNS)
			forge_notice(("Spawn points full: %d. Delete one to place another."), FORGE_MAXIMUM_SPAWNS);
		else
			forge_notice(("Budget full: %d objects. Delete one to place another."), forge_objects_budget());
		return;
	}
	distance = MIN(4.f, forge_structure_distance(&position, &forward) - 1.f);
	distance = MAX(distance, FORGE_MINIMUM_HOLD_DISTANCE);
	home.position.x = position.x + forward.i * distance;
	home.position.y = position.y + forward.j * distance;
	home.position.z = position.z + forward.k * distance;
	forge_spawn_grounded(&home.position);
	home.forward = forward;
	home.forward.k = 0.f;
	if (normalize3d(&home.forward) < 0.0001f)
		home.forward = *global_forward3d;
	home.up = *global_up3d;
#ifdef HALO_HALO2
	/* (a network client: the host places it, and tells everyone - forge_network.inc) */
	if (forge_net_client())
	{
		forge_net_client_ask_marker_place(kind, &home);
		return;
	}
#endif
	spawn = forge_spawn_add(0, kind, NONE, 0, forge_marker_new_index(kind), &home);
	if (!spawn)
		return;
	forge_spawn_log("placed", spawn);
	/* (held as a marker is: carried along the crosshair) */
	forge_globals.held_marker_id = spawn->id;
	forge_globals.held_marker_position = spawn->home.position;
	forge_globals.held_forward = spawn->home.forward;
	forge_globals.held_up = *global_up3d;
	forge_globals.held_distance = distance;
	{
		char name[FORGE_NAME_SIZE];

		forge_spawn_name(spawn, name, sizeof(name));
		forge_notice(("Placed %s"), name);
	}
}

/* a marker deleted (Y on it) */
static void forge_spawn_delete(
	long id)
{
	struct forge_spawn *spawn = forge_spawn_of_id(id);
	char name[FORGE_NAME_SIZE];

	if (!spawn)
		return;
	if (forge_globals.held_marker_id == id)
		forge_globals.held_marker_id = 0;
#ifdef HALO_HALO2
	/* (a network client: asked of the host, which deletes it everywhere) */
	if (forge_net_client())
	{
		forge_net_client_ask_marker_delete(id);
		return;
	}
#endif
	forge_spawn_name(spawn, name, sizeof(name));
	forge_spawn_log("deleted", spawn);
	forge_notice(("Deleted %s"), name);
	forge_spawn_remove(spawn);
	forge_globals.deleted_count++;
}

/* the game type played, as a spawn's bit (0: none known - only spawns for
all fit) */
static unsigned short forge_spawn_game_bit(
	void)
{
	struct game_variant *variant;

	if (!game_engine_running())
		return 0;
	variant = game_engine_get_variant();
	switch (variant ? variant->game_engine_index : NONE)
	{
	case game_engine_ctf: return FORGE_FILE_GAME_TYPE_CTF;
	case game_engine_slayer: return FORGE_FILE_GAME_TYPE_SLAYER;
	case game_engine_oddball: return FORGE_FILE_GAME_TYPE_ODDBALL;
	case game_engine_king: return FORGE_FILE_GAME_TYPE_KING;
	case game_engine_race: return FORGE_FILE_GAME_TYPE_RACE;
	}
	return 0;
}

/* ---------- public code */

short forge_spawn_location(
	long player_index,
	struct player_starting_location *location)
{
	struct player_datum *player;
	unsigned short game_bit;
	boolean teams;
	short absolute;
	boolean first;
	short pass;
	short fitting = 0;
	long now = game_time_get();
	unsigned long spawn_seed;

	/* (a local game's only, as forge_netgame_wanted) */
	if (!forge_globals.game_active || player_index == NONE || !forge_decides())
		return _forge_spawn_location_map;
	player = player_get(player_index);
	absolute = (short)DATUM_INDEX_TO_ABSOLUTE_INDEX(player_index);
	if (absolute < 0 || absolute >= FORGE_SPAWN_PLAYERS)
		return _forge_spawn_location_map;
	/* (none: a campaign mission's own starts, forge_ai.inc, else the map's) */
	if (forge_globals.spawn_count <= 0)
		return forge_campaign_spawn_location(player_index, location);
	game_bit = forge_spawn_game_bit();
	teams = game_engine_running() && game_engine_has_teams();
	first = !(forge_globals.spawns_spawned & (1UL << absolute));
	/* (the draw's own seed, not the game's global one alone: that starts every
	game the same (a host's network game has seed 0) and moves only with other
	draws, so the same spawn came up each time. This is the global seed mixed
	with the game time and the player - the same on every machine, so the pick
	is as deterministic as before - and a respawn's time varies it) */
	spawn_seed = *get_global_random_seed_address() ^ ((unsigned long)now * 2654435761UL) ^
		((unsigned long)(absolute + 1) * 40503UL);
	spawn_seed = spawn_seed * 1664525UL + 1013904223UL;
	/* (a round's first spawn: its initial spawns, else its respawn points) */
	for (pass = first ? 0 : 1; pass < 2; pass++)
	{
		short kind = pass == 0 ? _forge_spawn_initial : _forge_spawn_respawn;
		struct player_starting_location candidate;
		short best = NONE;
		real best_rating = 0.f;
		short pass_fitting = 0;
		short index;

		for (index = 0; index < forge_globals.spawn_count && index < FORGE_SPAWN_TABLE; index++)
		{
			struct forge_spawn const *spawn = &forge_globals.spawns[index];
			real rating;

			if (spawn->kind != kind || (spawn->game_types && !(spawn->game_types & game_bit)) ||
				(teams && spawn->team != NONE && spawn->team != player->team_index))
			{
				continue;
			}
			pass_fitting++;
			csmemset(&candidate, 0, sizeof(candidate));
			candidate.position = spawn->home.position;
			candidate.facing = arctangent(spawn->home.forward.j, spawn->home.forward.i);
			candidate.team_index = (short)(teams && spawn->team != NONE ? spawn->team : player->team_index);
			/* (the game type the spawn fits: the one played) */
			candidate.game_types[0] = (short)(game_engine_running() ? game_engine_get_variant()->game_engine_index : 0);
			/* (the engine's rating, randomized as find_best_starting_location_
			index does) */
			rating = game_engine_get_starting_location_rating(player_index, &candidate) *
				(real)pow((double)real_seed_random_range(&spawn_seed, 0.f, 1.f), 0.5);
			if (rating > best_rating)
			{
				best_rating = rating;
				best = index;
			}
		}
		fitting += pass_fitting;
		if (best != NONE)
		{
			struct forge_spawn const *spawn = &forge_globals.spawns[best];

			csmemset(location, 0, sizeof(*location));
			location->position = spawn->home.position;
			location->facing = arctangent(spawn->home.forward.j, spawn->home.forward.i);
			location->team_index = (short)player->team_index;
			location->game_types[0] = (short)(game_engine_running() ? game_engine_get_variant()->game_engine_index : 0);
			forge_globals.spawns_spawned |= 1UL << absolute;
			forge_globals.spawn_wait_since[absolute] = 0;
			platform_log("forge: player %d (team %d) spawns at the %s #%ld (team %s, game type %s), %d of %d fitting, at %.2f %.2f "
				"%.2f", absolute, (int)player->team_index, forge_spawn_kind_log_names[spawn->kind], spawn->id,
				forge_spawn_team_log_name(spawn->team), forge_spawn_game_type_log_name(spawn->game_types), pass_fitting,
				forge_globals.spawn_count, spawn->home.position.x, spawn->home.position.y, spawn->home.position.z);
			return _forge_spawn_location_found;
		}
	}
	/* (none fits: the map's own spawns; some fit but each is blocked: a
	wait, the map's after FORGE_SPAWN_WAIT_TICKS) */
	if (fitting > 0)
	{
		if (!forge_globals.spawn_wait_since[absolute])
			forge_globals.spawn_wait_since[absolute] = now ? now : 1;
		if (now - forge_globals.spawn_wait_since[absolute] < FORGE_SPAWN_WAIT_TICKS)
			return _forge_spawn_location_wait;
		platform_log("forge: player %d: its %d spawn points blocked for %d s: the map's own spawn", absolute, fitting,
			FORGE_SPAWN_WAIT_TICKS / 30);
	}
	else
	{
		platform_log("forge: player %d (team %d): none of the %d spawn points fits (game type %s): the map's own spawn",
			absolute, (int)player->team_index, forge_globals.spawn_count, forge_spawn_game_type_log_name(game_bit));
	}
	forge_globals.spawns_spawned |= 1UL << absolute;
	forge_globals.spawn_wait_since[absolute] = 0;
	return forge_campaign_spawn_location(player_index, location);
}
