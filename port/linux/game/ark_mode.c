/*
ARK_MODE.C

Project Ark, an early mode beside Vanilla, the packs, Stubbs and SPV3. Bring
your own copy: none of its files ship. They are read from the player's own
MCC install (Halo: The Master Chief Collection on Steam), from a maps_ark
folder beside maps or in place (port/linux/src/ark_files.c).

The mode is picked as a pack's menus are (game.pack_menus = "ark": the setup
screen's Play list, --mode ark, HALO_PACK_MENUS), but it has no ui.map, so
map_pack_menus() stays empty and the menus are the game's own. Built only with
HALO_ARK (configure.py --ark).

Everything here is an early first look, off unless picked: stock Halo, Custom
Edition, MCC's Halo 1 maps and the packs never take these paths. Offline and
split screen only for now, as Stubbs mode is.

Halo 3 is the mode's second game, picked by its "halo3" id (--mode halo3,
launcher.mode = "halo3" or HALO_PACK_MENUS=halo3): the player's own Halo 3
maps, MCC's or the Xbox 360 disc's, from a maps_halo3 folder beside maps or
MCC's install (ark_files.c). Nothing of it loads yet: docs/ark-halo3.md.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "halo_join_reasons.h"
#include "ark_mode.h"
#include "ark_names.h"
#if defined(HALO_ARK)
#include "map_loaders.h"
#include "h3_level.h"
#endif

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#if defined(HALO_ARK)

#define ARK_JOIN_FROM_ARK_MODE ARK_MODE_DISPLAY_NAME " doesn't join online games yet. " \
	"Pick another mode in the setup screen to play online."

char const *config_string(char const *name);
int ark_files_folder(char *path, unsigned long size);
void platform_log(char const *format, ...);
void platform_show_message(char const *title, char const *text);

#define ARK_JOIN_FROM_HALO3 ARK_HALO3_DISPLAY_NAME " doesn't join online games yet. " \
	"Pick another mode in the setup screen to play online."

int ark_files_halo3_folder(char *path, unsigned long size);
void h3_cache_check_folder(char const *host_folder, char const *maps_directory);

int ark_mode_game(
	void)
{
	static int game = -1;

	if (game < 0)
	{
		char const *value = config_string("game.pack_menus");

		game = _ark_game_none;
		/* (the id, or its folder's name) */
		if (ARK_MODE_PLAYABLE && value &&
			(!_stricmp(value, ARK_MODE_PACK_ID) || !_stricmp(value, ARK_MODE_FOLDER)))
		{
			if (ark_files_folder(NULL, 1024))
			{
				game = _ark_game_halo2;
				platform_log("ark: the mode is on (an early look: offline and split screen)");
			}
			else
				platform_log("ark: the mode is picked, but its files are not here (a " ARK_MODE_FOLDER
					" folder, or MCC's install): playing Halo");
		}
		/* (Halo 3's: picked by its id whether or not its Play list row is
		offered yet, ARK_HALO3_PLAYABLE, so its levels can be worked on) */
		else if (value && (!_stricmp(value, ARK_MODE_HALO3_PACK_ID) || !_stricmp(value, ARK_MODE_HALO3_FOLDER)))
		{
			char folder[1024];

			if (ark_files_halo3_folder(folder, sizeof(folder)))
			{
				game = _ark_game_halo3;
				platform_log("ark: " ARK_HALO3_DISPLAY_NAME " is on (an early look: offline and split screen), "
					"its maps in %s", folder);
				/* (HALO_ARK_H3_CHECK=1: each of its maps read once, a line on
				what was read - h3_cache_check.c) */
				h3_cache_check_folder(folder, ARK_MODE_HALO3_MAPS_PATH);
			}
			else
				platform_log("ark: " ARK_HALO3_DISPLAY_NAME " is picked, but its maps are not here (a "
					ARK_MODE_HALO3_FOLDER " folder, or MCC's install): playing Halo");
		}
	}
	return game;
}

boolean ark_mode_active(
	void)
{
	return ark_mode_game() != _ark_game_none;
}

boolean ark_mode_halo3_active(
	void)
{
	return ark_mode_game() == _ark_game_halo3;
}

void ark_mode_log(
	char const *format,
	...)
{
	char text[512];
	va_list arguments;

	if (!ark_mode_active())
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "ark: %s", text);
}

boolean ark_mode_join_refused(
	char const *map_name)
{
	if (!ark_mode_active())
		return FALSE;
	platform_log("ark: not joining the game on %s: the mode joins no online games yet", map_name ? map_name : "?");
	platform_show_message(JOIN_FAILED_TITLE, ark_mode_halo3_active() ? ARK_JOIN_FROM_HALO3 : ARK_JOIN_FROM_ARK_MODE);
	return TRUE;
}

boolean ark_mode_remote_machine_refused(
	void)
{
	if (!ark_mode_active())
		return FALSE;
	platform_log("ark: refusing a machine from elsewhere: the mode hosts no online games yet");
	return TRUE;
}

/* ---------- a level made as it loads */

/* the map's file name in the game's folder: the last part of a level's path
(levels\\multi\\guardian\\guardian), less "@halo3" (the pack notation the
menus' rows use); NULL outside Halo 3, or for another pack's map */
static char const *ark_mode_file_name(
	char const *map_name,
	char *buffer,
	size_t size)
{
	char const *name = map_name;
	char const *separator;
	char const *at;
	size_t length;

	if (!ark_mode_halo3_active() || !map_name || !map_name[0])
		return NULL;
	if ((separator = strrchr(map_name, '\\')) != NULL)
		name = separator + 1;
	at = strchr(name, '@');
	if (!at)
		length = strlen(name);
	else if (!_stricmp(at + 1, ARK_MODE_HALO3_PACK_ID))
		length = (size_t)(at - name);
	else
		return NULL;
	if (!length || length >= size)
		return NULL;
	memcpy(buffer, name, length);
	buffer[length] = 0;
	return buffer;
}

/* whether the file at source is a Halo 3 map the mode reads */
static boolean ark_mode_halo3_format(
	char const *source)
{
	short format = map_format_of_file(source);

	/* (MCC's, or the Xbox 360 disc's: read as MCC's, h3_x360.h) */
	return format == _map_format_halo3_mcc || format == _map_format_halo3_xbox360;
}

/* a cache header's name (0x20, 32 bytes) the map's as the game names it:
<file>@halo3 for a menus' row (its slot found by that name) */
static void ark_mode_header_name(
	void *header,
	char const *map_name)
{
	char const *name = map_name;
	char const *separator;

	if ((separator = strrchr(map_name, '\\')) != NULL)
		name = separator + 1;
	if (strchr(name, '@') && strlen(name) < 32)
	{
		memset((char *)header + 0x20, 0, 32);
		memcpy((char *)header + 0x20, name, strlen(name));
	}
}

boolean ark_mode_map_path(
	char const *map_name,
	char *path,
	long size)
{
	char source[300], why[MAP_LOADER_WHY_SIZE], file[64];
	char const *name = ark_mode_file_name(map_name, file, sizeof(file));

	if (!name || snprintf(source, sizeof(source), "%s%s.map", ARK_MODE_HALO3_MAPS_PATH, name) >= (int)sizeof(source) ||
		!ark_mode_halo3_format(source))
	{
		return FALSE;
	}
	if (!map_loaders_resolve(ARK_MODE_HALO3_MAPS_PATH, name, path, size, why, sizeof(why)))
	{
		ark_mode_log("halo3: %s could not be made playable: %s", name, why);
		platform_log("ark: halo3: %s could not be made playable: %s", name, why);
		path[0] = 0;
	}
	return TRUE;
}

boolean ark_mode_map_installed(
	char const *map_name)
{
	char source[300], file[64];
	char const *name = ark_mode_file_name(map_name, file, sizeof(file));

	return name && snprintf(source, sizeof(source), "%s%s.map", ARK_MODE_HALO3_MAPS_PATH, name) < (int)sizeof(source) &&
		ark_mode_halo3_format(source);
}

boolean ark_mode_direct_header(
	char const *map_name,
	void *header)
{
	char file[64];
	char const *name = ark_mode_file_name(map_name, file, sizeof(file));

	return name && h3_level_direct_header(name, header);
}

boolean ark_mode_direct_read(
	unsigned long offset,
	unsigned long size,
	void *buffer)
{
	return ark_mode_halo3_active() && h3_level_direct_read(offset, size, buffer);
}

void ark_mode_direct_unload(
	char const *map_name)
{
	char file[64];
	char const *name = ark_mode_file_name(map_name, file, sizeof(file));

	if (name)
		h3_level_direct_unload_named(name);
}

boolean ark_mode_direct_make(
	char const *map_name,
	void *tags,
	unsigned long room,
	void *header,
	char *why,
	long why_size)
{
	char file[64];
	char const *name = ark_mode_file_name(map_name, file, sizeof(file));
	boolean made;

	if (!name)
	{
		snprintf(why, (size_t)why_size, "%s is no Halo 3 map's name", map_name ? map_name : "?");
		return FALSE;
	}
	/* (a level whose cache slot was kept from an earlier load - the main
	menu's after a game - was not resolved again: prepared here as its
	resolve would have) */
	{
		static unsigned char probe[0x800];
		char path[300];

		if (!h3_level_direct_header(name, probe))
		{
			platform_log("ark: halo3: %s: its slot kept from an earlier load, prepared again", name);
			ark_mode_map_path(map_name, path, sizeof(path));
		}
	}
	made = h3_level_direct_make(name, (unsigned char *)tags, room, header, why, why_size);
	if (made)
	{
		unsigned long came_to;

		ark_mode_header_name(header, map_name);
		/* (the room it came to, for its next make this run: header 0x730) */
		memcpy(&came_to, (unsigned char const *)header + 0x730, sizeof(came_to));
		h3_level_direct_room_remember(name, came_to);
	}
	platform_log("ark: halo3: %s %s in memory from the player's map, nothing written%s%s", map_name,
		made ? "made" : "not made", made || !why[0] ? "" : ": ", made ? "" : why);
	return made;
}

#else

/* (a build without the mode: nothing here, and nothing called) */

int ark_mode_game(
	void)
{
	return 0;
}

boolean ark_mode_active(
	void)
{
	return FALSE;
}

boolean ark_mode_halo3_active(
	void)
{
	return FALSE;
}

void ark_mode_log(
	char const *format,
	...)
{
	(void)format;
}

boolean ark_mode_join_refused(
	char const *map_name)
{
	(void)map_name;
	return FALSE;
}

boolean ark_mode_remote_machine_refused(
	void)
{
	return FALSE;
}


boolean ark_mode_map_path(
	char const *map_name,
	char *path,
	long size)
{
	(void)map_name;
	(void)path;
	(void)size;
	return FALSE;
}

boolean ark_mode_map_installed(
	char const *map_name)
{
	(void)map_name;
	return FALSE;
}

boolean ark_mode_direct_header(
	char const *map_name,
	void *header)
{
	(void)map_name;
	(void)header;
	return FALSE;
}

boolean ark_mode_direct_read(
	unsigned long offset,
	unsigned long size,
	void *buffer)
{
	(void)offset;
	(void)size;
	(void)buffer;
	return FALSE;
}

void ark_mode_direct_unload(
	char const *map_name)
{
	(void)map_name;
}

boolean ark_mode_direct_make(
	char const *map_name,
	void *tags,
	unsigned long room,
	void *header,
	char *why,
	long why_size)
{
	(void)map_name;
	(void)tags;
	(void)room;
	(void)header;
	(void)why;
	(void)why_size;
	return FALSE;
}

#endif
