/*
SPV3_MODE.C

SPV3 mode: SPV3 is a campaign mod for Halo Custom Edition by the SPV3 team,
played on OpenSauce (Kornner Studios). It is played as a map pack whose
folder is maps_spv3 (assets_halo/spv3 on disk, game_assets.h), holding the
files SPV3's installer puts in its maps folder (its missions' .yelo files,
ui.yelo, and its own bitmaps.map, sounds.map and loc.map), with
game.pack_menus = "spv3". The release it is checked against is SPV3 3.3.0,
the one the setup screen's ADD SPV3 installs (port/linux/src/
spv3_installer.c). Bring your own copy: none of its files ship, and none is
ever sent to another player.

SPV3's maps are Custom Edition caches (version 609) built with OpenSauce's
tools: OpenSauce's header in the cache header's padding (at 0x70) asks for
its memory upgrades, which the game reads for any OpenSauce map with the
larger window mapped (a 64-bit desktop build with an SPV3 install:
xbox_heap.c, opensauce_maps.c). With this mode on, the Custom Edition loader
reads them so:

- maps_spv3\<name>.yelo is <name>@ce (map_families.c), and ui.yelo the menus;
- maps_spv3's resource maps are read before maps_ce's (map_families.c);
- every map is read with OpenSauce's tag cache size (opensauce_maps.c), as
  this mode always read them.

What OpenSauce adds is the OpenSauce module's, for any OpenSauce map
(opensauce_map.c and the files beside it), not this file's: its script
functions and globals (opensauce_scripts.c), post-processing
(opensauce_postprocess.c), actor variant transforms
(opensauce_transforms.c), unit extensions (opensauce_units.c), BSP lightmap
and sky sets (opensauce_bsp_sets.c), and shader extensions and directional
lightmaps (opensauce_shader_extensions.c; the bgfx renderers draw those
two, OpenGL doesn't). What it still has no code for is passed over as Halo
PC's engine would pass over it, and logged. Everything about a map is
logged once, with a "spv3:" prefix in SPV3 mode (debug.txt), by OpenSauce's
map log (opensauce_survey.c), which logs any OpenSauce map: the survey, any
script the game lacks, resource misses and the loader's corrections.

SPV3 mode keeps its profiles and saved games apart from Halo's campaign, as
Stubbs mode does: the Xbox drives (u:\, z:\ ...) are <save root>/spv3/ while
it is on (platform_save_drive_folder). A profile has a single savegame.bin,
so with one folder an SPV3 checkpoint would take the place of a Halo
campaign game in progress, and the other way round. A first start in SPV3
mode finds no profiles there and SPV3's menus make one; Halo's own profiles
stay where they are, untouched.

OpenSauce's formats and limits are read from its source (GPL-3.0) as facts
(cache_files_structures_yelo.hpp, blam_memory_upgrades.hpp); no code of it
is here.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "halo_map_packs.h"
#include "map_kind.h"
#include "opensauce_survey.h"
#include "spv3_mode.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------- public code */

boolean spv3_mode_active(
	void)
{
/* (only the 64-bit desktop builds map the larger tag window its maps need,
as the launcher offers the mode there alone: xbox_heap.c, launcher.c. The
consoles, the original Xbox among them, have map packs but never this) */
#if !defined(HALO_MAP_LIST) || !defined(HALO_64BIT) || defined(HALO_WINDOW_TRANSLATED) || \
	defined(HALO_XBOX_CONSOLE) || defined(HALO_CONSOLE)
	return FALSE;
#else
	static int active = -1;

	if (active < 0)
	{
		char const *pack = map_pack_menus();

		active = pack && !_stricmp(pack, SPV3_MODE_PACK_ID);
	}
	return active ? TRUE : FALSE;
#endif
}

void spv3_mode_initialize_saves(
	void)
{
#if defined(HALO_MAP_LIST) && defined(HALO_64BIT) && !defined(HALO_WINDOW_TRANSLATED) && \
	!defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE)
	void platform_save_drive_folder(char const *folder);

	if (!spv3_mode_active())
		return;
	/* (said in the log by spv3_mode_run_initc, once the log is up) */
	platform_save_drive_folder(SPV3_MODE_SAVE_FOLDER);
#endif
}

void spv3_mode_log(
	char const *format,
	...)
{
	char text[768];
	va_list arguments;

	if (!spv3_mode_active())
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "spv3: %s", text);
}

static boolean spv3_file_exists(
	char const *path)
{
	HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	CloseHandle(file);
	return TRUE;
}

/* whether the folder of a pack is SPV3's and has its ui.yelo */
static boolean spv3_mode_pack_present(
	char const *pack)
{
	char path[256];

	if (!pack || _stricmp(pack, SPV3_MODE_PACK_ID))
		return FALSE;
	snprintf(path, sizeof(path), "d:\\%s\\ui.yelo", SPV3_MODE_FOLDER);
	return spv3_file_exists(path);
}

/* the path of maps_spv3\<file>.yelo (or .map) into path: FALSE if SPV3 mode
is off or it is not there */
static boolean spv3_mode_map_path(
	char const *file,
	char *path,
	long size)
{
	static char const *const endings[] = { ".yelo", ".map" };
	long index;

	if (!spv3_mode_active() || !file || !file[0] || strpbrk(file, "\\/:@"))
		return FALSE;
	for (index = 0; index < (long)NUMBEROF(endings); index++)
	{
		if (snprintf(path, (size_t)size, "d:\\%s\\%s%s", SPV3_MODE_FOLDER, file, endings[index]) < (int)size &&
			spv3_file_exists(path))
		{
			return TRUE;
		}
	}
	path[0] = 0;
	return FALSE;
}

/* SPV3's own resource map (maps_spv3\bitmaps.map and the rest, which its
maps' resources are offsets into) into path, in SPV3 mode: FALSE, said in
the log, when it isn't there, and Custom Edition's places are read instead
(map_families.c) */
static boolean spv3_mode_resource_path(
	char const *name,
	char *path,
	long size)
{
	if (!spv3_mode_active())
		return FALSE;
	snprintf(path, (size_t)size, "d:\\%s\\%s.map", SPV3_MODE_FOLDER, name);
	if (spv3_file_exists(path))
		return TRUE;
	spv3_mode_log("%s.map is not in %s: Custom Edition's places are read instead", name, SPV3_MODE_FOLDER);
	return FALSE;
}

boolean spv3_mode_is_ui(
	char const *map_name)
{
	return map_name && !_stricmp(map_name, "ui") && spv3_mode_active();
}

/* (whether the ui open now is SPV3's own file, maps_spv3\ui.yelo, and not
another ui the loader fell back to: spv3_mode_note_map_opened) */
static boolean spv3_own_ui_open;

void spv3_mode_note_map_opened(
	char const *map_name,
	char const *path)
{
	char own[256];

	if (!spv3_mode_is_ui(map_name))
		return;
	snprintf(own, sizeof(own), "d:\\%s\\ui.yelo", SPV3_MODE_FOLDER);
	spv3_own_ui_open = path && !_stricmp(path, own);
	if (!spv3_own_ui_open)
		spv3_mode_log("ui: %s is not %s: its scripts may not change the level", path ? path : "(none)", own);
}

boolean spv3_mode_own_ui_open(
	char const *map_name)
{
	return spv3_mode_is_ui(map_name) && spv3_own_ui_open;
}

/* the lines the player reads when SPV3's menus start a level whose file
isn't in maps_spv3, into text (size characters), in the error dialog's
short lines: the file's name on a line of its own */
static void spv3_level_missing_text(
	char const *file,
	wchar_t *text,
	long size)
{
	char line[160];
	long index;

	snprintf(line, sizeof(line), "SPV3 can't find\r\n%.40s.yelo\r\nAdd SPV3 again in\r\nSetup to repair it.", file);
	for (index = 0; line[index] && index < size - 1; index++)
		text[index] = (wchar_t)(unsigned char)line[index];
	text[index] = 0;
}

/* SPV3's menus started a level whose file isn't there (a hand install
missing a level, or another version's ui.yelo beside these levels): the
player is told in the game's own error dialog. The name was only dropped
before, with a line in the log, and the menus waited on LOADING for a level
that never came. The menus start again from the top (the main menu loaded
again, as a map that doesn't load goes back to it: main.c), so the player
isn't left on LOADING once the dialog is closed */
static void spv3_level_missing(
	char const *file)
{
	void display_error_text_deferred(wchar_t const *text, short local_player_index);
	void main_goto_main_menu(void);
	/* (the dialog reads it after this returns) */
	static wchar_t text[160];

	spv3_level_missing_text(file, text, (long)NUMBEROF(text));
	display_error_text_deferred(text, NONE);
	main_goto_main_menu();
}

/* (a level's name: letters, digits and underscores, which no path,
family or pack suffix is made of; not the menus') */
static boolean spv3_level_name_valid(
	char const *file)
{
	size_t length = file ? strlen(file) : 0;
	size_t index;
	boolean valid = length > 0 && length < 32 && _stricmp(file, "ui");

	for (index = 0; valid && index < length; index++)
	{
		char c = file[index];

		valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
	}
	return valid;
}

boolean spv3_mode_level_find(
	char const *file,
	char *name,
	long size)
{
	char path[256];

	if (size > 0)
		name[0] = 0;
	if (spv3_level_name_valid(file) && spv3_mode_active() &&
		snprintf(path, sizeof(path), "d:\\%s\\%s.yelo", SPV3_MODE_FOLDER, file) < (int)sizeof(path) &&
		spv3_file_exists(path) &&
		snprintf(name, (size_t)size, "%s@ce", file) < (int)size)
	{
		return TRUE;
	}
	if (size > 0)
		name[0] = 0;
	return FALSE;
}

boolean spv3_mode_level_name(
	char const *file,
	char *name,
	long size)
{
	static char dropped[16][32];
	static long dropped_count;
	long logged;

	if (spv3_mode_level_find(file, name, size))
		return TRUE;
	/* (a level's name with no file: the player is told, each time) */
	if (spv3_level_name_valid(file) && spv3_mode_active())
		spv3_level_missing(file);
	/* (each name dropped is said once in the log) */
	for (logged = 0; logged < dropped_count; logged++)
	{
		if (!strncmp(dropped[logged], file ? file : "", sizeof(dropped[0]) - 1))
			return FALSE;
	}
	if (dropped_count < (long)NUMBEROF(dropped))
	{
		snprintf(dropped[dropped_count], sizeof(dropped[0]), "%s", file ? file : "");
		dropped_count++;
	}
	spv3_mode_log("ui: map_name %.64s is not a level in %s: dropped", file ? file : "", SPV3_MODE_FOLDER);
	return FALSE;
}

/* ---------- the log of its maps */

void spv3_mode_note_correction(
	char const *what)
{
	if (spv3_mode_active())
		opensauce_survey_note_correction(what);
}

/* ---------- its hooks in the map code (map_kind.h) */

void spv3_mode_register(
	void)
{
	static struct map_kind_mode mode;

	mode.kind = MAP_KIND_SPV3;
	mode.active = spv3_mode_active;
	/* (its maps first, maps_spv3\<file>.yelo, and its own resource maps) */
	mode.map_path_first = spv3_mode_map_path;
	mode.resource_path = spv3_mode_resource_path;
	/* (its menus are its ui.yelo, a Custom Edition map) */
	mode.pack_present = spv3_mode_pack_present;
	map_kind_mode_register(&mode);
}
