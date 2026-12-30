/*
FORGE_OPTIONS.INC

A layout's options (included by forge.c, for its statics): two things a layout says about the map as a whole, each
a record of its own in the layout file (forge_files.h), written only when the layout uses it, so that a layout
without them is the version it was.

- MAP BARRIERS: OFF (version 20, kind 25): the map's own kill barriers - on a Halo 3 map its scenario's kill trigger
  volumes - are not applied in a Forge game of the layout or when it is played, so a layout can open up an area the
  map closes. Falling out of the world still kills. On by default: the map as it is.
- LOBBY CAMERA (version 21, kind 26): a place and a direction the layout is looked at from before a player has a
  body in it, set from the monitor's own view. Not set by default: the game's own view.

In a network game both are the host's: a client's change is asked of it, and it tells every machine
(forge_network.inc).

Tests: forge option barriers [on|off] | camera [set|clear] | list.

Design reference only: ElDorito's Forge (no code or data of it used).

SPDX-FileCopyrightText: 2026 BirchWoodGod
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- private code */

static void forge_options_clear(
	void)
{
	csmemset(&forge_options, 0, sizeof(forge_options));
}

static void forge_options_log(
	char const *what)
{
	platform_log("forge: %s: map barriers %s, lobby camera %s", what, forge_options.barriers_off ? "off" : "on",
		forge_options.camera_set ? "set" : "not set");
	if (forge_options.camera_set)
		platform_log("forge: the lobby camera: at %.2f %.2f %.2f, yaw %.1f, pitch %.1f", forge_options.camera_position.x,
			forge_options.camera_position.y, forge_options.camera_position.z, forge_options.camera_yaw * 57.29578f,
			forge_options.camera_pitch * 57.29578f);
}

/* (forge_map_loaded) a layout's options taken from its records (checked by the validator) */
static void forge_options_from_layout(
	struct forge_file_layout const *layout)
{
	short index;

	if (forge_file_layout_version(layout) < FORGE_FILE_BARRIERS_VERSION)
		return;
	for (index = 0; index < layout->record_count && index < FORGE_FILE_MAXIMUM_RECORDS; index++)
	{
		struct forge_file_record const *record = &layout->records[index];

		if (record->kind == _forge_record_barriers_off)
			forge_options.barriers_off = TRUE;
		else if (record->kind == _forge_record_lobby_camera)
		{
			forge_options.camera_set = TRUE;
			forge_options.camera_position.x = record->position[0];
			forge_options.camera_position.y = record->position[1];
			forge_options.camera_position.z = record->position[2];
			forge_options.camera_yaw = record->angles[0];
			forge_options.camera_pitch = record->angles[1];
		}
	}
	if (forge_options.barriers_off || forge_options.camera_set)
		forge_options_log("the layout's options");
}

/* (forge_variant_capture, a save) the options as their records, each only when it is used; how many could not be */
static short forge_options_capture(
	struct forge_file_layout *layout)
{
	short skipped = 0;

	if (forge_options.barriers_off)
	{
		if (layout->record_count >= FORGE_FILE_MAXIMUM_RECORDS)
			skipped++;
		else
		{
			struct forge_file_record *record = &layout->records[layout->record_count++];

			csmemset(record, 0, sizeof(*record));
			record->kind = _forge_record_barriers_off;
			record->path_index = FORGE_FILE_NO_PATH;
			layout->flags |= FORGE_FILE_FLAG_NETGAME_SPAWNS;
		}
	}
	if (forge_options.camera_set)
	{
		if (layout->record_count >= FORGE_FILE_MAXIMUM_RECORDS)
			skipped++;
		else
		{
			struct forge_file_record *record = &layout->records[layout->record_count++];

			csmemset(record, 0, sizeof(*record));
			record->kind = _forge_record_lobby_camera;
			record->path_index = FORGE_FILE_NO_PATH;
			record->position[0] = forge_options.camera_position.x;
			record->position[1] = forge_options.camera_position.y;
			record->position[2] = forge_options.camera_position.z;
			record->angles[0] = forge_file_angle_reduce(forge_options.camera_yaw);
			record->angles[1] = forge_file_angle_reduce(forge_options.camera_pitch);
			layout->flags |= FORGE_FILE_FLAG_NETGAME_SPAWNS;
		}
	}
	return skipped;
}

/* the map's barriers set off or on (a network client: asked of the host) */
static void forge_options_barriers_set(
	boolean off)
{
#ifdef HALO_HALO2
	if (forge_net_client())
	{
		forge_net_client_ask_option(1, off, NULL, 0.f, 0.f);
		return;
	}
#endif
	forge_options.barriers_off = off;
	forge_menu_notice(off ? "Map barriers off: the map's kill barriers don't apply." : "Map barriers on.");
	forge_options_log("options changed");
}

/* the lobby camera set where a view is (a network client: asked of the host), or cleared (position NULL) */
static void forge_options_camera_put(
	real_point3d const *position,
	real yaw,
	real pitch)
{
#ifdef HALO_HALO2
	if (forge_net_client())
	{
		forge_net_client_ask_option(position ? 2 : 3, FALSE, position, yaw, pitch);
		return;
	}
#endif
	forge_options.camera_set = position != NULL;
	if (position)
	{
		forge_options.camera_position = *position;
		forge_options.camera_yaw = yaw;
		forge_options.camera_pitch = pitch;
	}
	forge_menu_notice(position ? "Lobby camera set to this view." : "Lobby camera cleared.");
	forge_options_log("options changed");
}

/* the lobby camera's picture: what the monitor sees as the camera is set, taken as a screenshot is (capture.c) with
none of Forge's own lines or menus drawn in it, into the map's layout folder. It becomes the layout's own at the next
save (forge_options_picture_saved) and is what Halo 3's Forge lobby shows for the layout (halo2/h3_menu.c). Taken on a
Halo 3 map alone: no other lobby shows one. A joined machine takes none: the layout and its picture are the host's
files */
static void forge_options_picture_take(
	void)
{
#if defined(HALO_CAPTURE) && defined(HALO_HALO2)
	void capture_request_screenshot_file(const char *path);
	char path[512];

	if (!forge_halo3_active() || forge_net_client())
		return;
	if (!forge_options.camera_set || forge_menu_map() == NONE ||
		!forge_store_picture_path(forge_map_short(forge_menu_map()), NULL, path, sizeof(path)))
	{
		return;
	}
	capture_request_screenshot_file(path);
	forge_options.picture_new = TRUE;
	forge_options.picture_frames = 3;
	platform_log("forge: the lobby camera's picture asked for: %s", path);
#endif
}

/* (a layout saved as file; from_file: the session's file before, "" none) its lobby camera's picture: the one taken
since the last save, else the picture of the layout it was saved from; none when it has no lobby camera */
static void forge_options_picture_saved(
	char const *map_name,
	char const *from_file,
	char const *file)
{
	if (!forge_options.camera_set)
		forge_store_picture_save(map_name, file, 0);
	else if (forge_options.picture_new && forge_store_picture_save(map_name, file, 1))
		platform_log("forge: the lobby camera's picture saved with %s/%s", map_name, file);
	else if (from_file && from_file[0] && strcmp(from_file, file) && forge_store_picture_copy(map_name, from_file, file))
		platform_log("forge: the lobby camera's picture of %s kept with %s/%s", from_file, map_name, file);
	forge_options.picture_new = FALSE;
}

/* the lobby camera set from the monitor's own view */
static boolean forge_options_camera_here(
	void)
{
	real_point3d camera;
	real_vector3d forward;

	if (!forge_globals.active || !forge_camera_get(&camera, &forward))
	{
		forge_menu_notice("%s", "The lobby camera is set from the monitor's view.");
		return FALSE;
	}
	forge_options_camera_put(&camera, arctangent(forward.j, forward.i), (real)asin((double)PIN(forward.k, -1.f, 1.f)));
	forge_options_picture_take();
	return TRUE;
}

boolean forge_lobby_camera(real_point3d *position, real_vector3d *forward);

/* (forge_update, each frame of a Forge game or a layout played) the lobby camera is the local player's view until
that player's first body: without it the view before a first spawn is the world's origin. The monitor's own view,
and a player who has spawned (the game's dead camera from then on), are left alone */
static void forge_options_camera_update(
	void)
{
	long player_index = local_player_get_player_index(forge_globals.local_player_index);
	boolean body = player_index != NONE && player_get(player_index)->unit_index != NONE;
	real_point3d position;
	real_vector3d forward;

	if (forge_options.picture_frames > 0)
		forge_options.picture_frames--;
	if (body)
		forge_options.spawned = TRUE;
	if (!forge_options.spawned && !forge_globals.active && forge_lobby_camera(&position, &forward))
	{
		if (!forge_options.viewing)
			platform_log("forge: the lobby camera is the view until the player's first spawn (%.2f %.2f %.2f)", position.x,
				position.y, position.z);
		forge_options.viewing = TRUE;
		director_forge_camera(forge_globals.local_player_index, TRUE, &position, &forward);
		return;
	}
	if (forge_options.viewing)
	{
		forge_options.viewing = FALSE;
		/* (the player's own camera again; the monitor's is Forge's) */
		if (!forge_globals.active)
			director_forge_camera(forge_globals.local_player_index, FALSE, NULL, NULL);
		platform_log("forge: the lobby camera's view ended (the player %s)", body ? "spawned" : "has no layout camera now");
	}
}

/* (tests) forge option barriers [on|off] | camera [set|clear] | list */
static boolean forge_options_command(
	char const *rest)
{
	if (!strncmp(rest, "barriers", 8))
	{
		char const *word = rest[8] == ' ' ? rest + 9 : "";

		forge_options_barriers_set(!strcmp(word, "off") ? TRUE : !strcmp(word, "on") ? FALSE : !forge_options.barriers_off);
		return TRUE;
	}
	if (!strcmp(rest, "camera") || !strcmp(rest, "camera set"))
		return forge_options_camera_here();
	if (!strcmp(rest, "camera clear"))
	{
		forge_options_camera_put(NULL, 0.f, 0.f);
		return TRUE;
	}
	if (!strcmp(rest, "list"))
	{
		forge_options_log("options");
		return TRUE;
	}
	return FALSE;
}

/* ---------- public code */

/* (forge_draw, forge_menu.c) a frame the lobby camera's picture is taken from: none of Forge's lines and menus */
boolean forge_picture_frame(
	void)
{
	return forge_options.picture_frames > 0;
}

/* whether the map's own kill barriers are off: a Forge game's or a played layout's option */
boolean forge_map_barriers_off(
	void)
{
	return forge_globals.game_active && forge_options.barriers_off;
}

/* the layout's lobby camera: FALSE when it has none */
boolean forge_lobby_camera(
	real_point3d *position,
	real_vector3d *forward)
{
	real planar;

	if (!forge_globals.game_active || !forge_options.camera_set)
		return FALSE;
	planar = cosine(forge_options.camera_pitch);
	*position = forge_options.camera_position;
	forward->i = cosine(forge_options.camera_yaw) * planar;
	forward->j = sine(forge_options.camera_yaw) * planar;
	forward->k = sine(forge_options.camera_pitch);
	return TRUE;
}
