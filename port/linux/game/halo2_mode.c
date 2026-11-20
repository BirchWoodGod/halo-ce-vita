/*
HALO2_MODE.C

An early look at Halo 2's maps on this engine, as a mode beside Vanilla, the
packs, Stubbs and SPV3. Bring your own copy: none of its files ship. The
maps are MCC's (Halo: The Master Chief Collection on Steam), read from a
maps_halo2 folder beside maps or in place from MCC's install
(port/linux/src/halo2_files.c).

The mode is picked as a pack's menus are (game.pack_menus = "halo2": the
setup screen's Play list, --mode halo2, HALO_PACK_MENUS), but it has no
ui.map, so map_pack_menus() stays empty and the menus are the game's own.
The Halo 2 code itself is in port/linux/game/halo2 (h2_*.c, from Project
Ark), built only with HALO_HALO2 (configure.py --halo2).

Everything here is an early first look, off unless picked: stock Halo,
Custom Edition, MCC's Halo 1 maps and the packs never take these paths.
Offline and split screen only for now, as Stubbs mode is.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "halo_join_reasons.h"
#include "halo2_mode.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define HALO2_JOIN_FROM_HALO2_MODE "Halo 2 mode doesn't join online games yet. " \
	"Pick another mode in the setup screen to play online."

char const *config_string(char const *name);
int halo2_files_folder(char *path, unsigned long size);
void platform_log(char const *format, ...);
void platform_show_message(char const *title, char const *text);

boolean halo2_mode_active(
	void)
{
#if !defined(HALO_HALO2)
	return FALSE;
#else
	static int active = -1;

	if (active < 0)
	{
		char const *value = config_string("game.pack_menus");

		/* (the id, or its folder's name) */
		active = value && (!_stricmp(value, HALO2_MODE_PACK_ID) || !_stricmp(value, HALO2_MODE_FOLDER));
		if (active && !halo2_files_folder(NULL, 1024))
		{
			platform_log("halo2: the mode is picked, but no Halo 2 files are here (a " HALO2_MODE_FOLDER
				" folder, or MCC's install): playing Halo");
			active = 0;
		}
		if (active)
			platform_log("halo2: Halo 2 mode is on (an early look: offline and split screen)");
	}
	return active ? TRUE : FALSE;
#endif
}

void halo2_mode_log(
	char const *format,
	...)
{
	char text[512];
	va_list arguments;

	if (!halo2_mode_active())
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "halo2: %s", text);
}

#ifdef HALO_HALO2
#include "halo2/map_loaders.h"

extern unsigned long halo_map_generation;
extern unsigned long halo_scenario_generation;
#endif

boolean halo2_mode_map_path(
	char const *map_name,
	char *path,
	long size)
{
#ifdef HALO_HALO2
	char source[300], why[MAP_LOADER_WHY_SIZE];
	short format;

	if (!halo2_mode_active() || !map_name || !map_name[0] || strchr(map_name, '@') ||
		snprintf(source, sizeof(source), "%s%s.map", HALO2_MODE_MAPS_PATH, map_name) >= (int)sizeof(source))
	{
		return FALSE;
	}
	format = map_format_of_file(source);
	if (format != _map_format_halo2_mcc && format != _map_format_halo2_xbox)
		return FALSE;
	if (!map_loaders_resolve(HALO2_MODE_MAPS_PATH, map_name, path, size, why, sizeof(why)))
	{
		halo2_mode_log("%s could not be made playable: %s", map_name, why);
		platform_log("halo2: %s could not be made playable: %s", map_name, why);
		path[0] = 0;
	}
	return TRUE;
#else
	(void)map_name;
	(void)path;
	(void)size;
	return FALSE;
#endif
}

unsigned long halo2_mode_tag_cache_size(
	unsigned long halo_size)
{
#ifdef HALO_HALO2
	/* (TAG_CACHE_MAXIMUM_SIZE: physical_memory_map.h) */
	return halo2_mode_active() ? 0x4000000UL : halo_size;
#else
	return halo_size;
#endif
}

unsigned long halo2_mode_game_state_base(
	unsigned long halo_base)
{
#ifdef HALO_HALO2
	/* (the tag cache 0x803A6000 to 0x843A6000; Project Ark's place) */
	return halo2_mode_active() ? 0x84400000UL : halo_base;
#else
	return halo_base;
#endif
}

boolean halo2_mode_map_installed(
	char const *map_name)
{
#ifdef HALO_HALO2
	char const *name = map_name;
	char const *separator;
	char source[300];
	short format;

	if (!halo2_mode_active() || !map_name || !map_name[0] || strchr(map_name, '@'))
		return FALSE;
	/* (levels\test\zanzibar\zanzibar: its last part) */
	if ((separator = strrchr(map_name, '\\')) != NULL)
		name = separator + 1;
	if (!name[0] || snprintf(source, sizeof(source), "%s%s.map", HALO2_MODE_MAPS_PATH, name) >= (int)sizeof(source))
		return FALSE;
	format = map_format_of_file(source);
	return format == _map_format_halo2_mcc || format == _map_format_halo2_xbox;
#else
	(void)map_name;
	return FALSE;
#endif
}

void halo2_mode_map_loaded(
	void)
{
#ifdef HALO_HALO2
	halo_map_generation++;
	halo_scenario_generation++;
#endif
}

boolean halo2_mode_join_refused(
	char const *map_name)
{
	if (!halo2_mode_active())
		return FALSE;
	platform_log("halo2: not joining the game on %s: Halo 2 mode joins no online games yet", map_name ? map_name : "?");
	platform_show_message(JOIN_FAILED_TITLE, HALO2_JOIN_FROM_HALO2_MODE);
	return TRUE;
}

boolean halo2_mode_remote_machine_refused(
	void)
{
	if (!halo2_mode_active())
		return FALSE;
	platform_log("halo2: refusing a machine from elsewhere: Halo 2 mode hosts no online games yet");
	return TRUE;
}
