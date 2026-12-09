/*
SHADOWRUN_MODE.C

The Shadowrun prototype (FASA's, built on Halo's engine; build
02.03.22.0274) played as a map pack whose folder is maps_s with
game.pack_menus = "s". Bring your own copy: none of its files ship.

Its Xbox maps are Xbox cache files (version 5) whose tags are linked 0xA000
above Halo's, for a 0x197D000 byte tag cache: content_map_header.h knows
the build, and with this mode on the tag cache is placed there
(physical_memory_map.c). Its game type is game_engine_shadowrun
(source/game/game_engine_shadowrun.c).

Everything here is a first look, and only with the s pack's own menus:
stock Halo, Custom Edition and the other packs never take these paths.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "halo_map_packs.h"
#include "map_kind.h"
#include "shadowrun_mode.h"

#include <stdarg.h>
#include <stdio.h>

boolean shadowrun_mode_active(
	void)
{
#if !defined(HALO_MAP_LIST) || defined(HALO_CONSOLE_NO_STUBBS)
	/* (the consoles leave the other games' modes out: Stubbs' gate) */
	return FALSE;
#else
	static int active = -1;

	if (active < 0)
	{
		char const *pack = map_pack_menus();

		active = pack && !_stricmp(pack, SHADOWRUN_MODE_PACK_ID);
	}
	return active ? TRUE : FALSE;
#endif
}

void shadowrun_mode_initialize_saves(
	void)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
	void platform_save_drive_folder(char const *folder);

	if (!shadowrun_mode_active())
		return;
	platform_save_drive_folder(SHADOWRUN_MODE_SAVE_FOLDER);
#endif
}

void shadowrun_mode_log(
	char const *format,
	...)
{
	char text[512];
	va_list arguments;

	if (!shadowrun_mode_active())
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "shadowrun: %s", text);
}

/* ---------- its hooks in the map code (map_kind.h) */

/* whether the s pack has its menus in a folder of its own,
assets_shadowrun/maps (port/linux/src/xbox_files.c), where no maps_s has */
static boolean shadowrun_mode_pack_present(
	char const *pack)
{
#if defined(HALO_MAP_LIST) && !defined(HALO_CONSOLE_NO_STUBBS)
	int platform_game_assets_present(const char *pack, char *game, unsigned long game_size);
	char game[64];

	return pack && !_stricmp(pack, SHADOWRUN_MODE_PACK_ID) &&
		platform_game_assets_present(pack, game, sizeof(game)) ? TRUE : FALSE;
#else
	(void)pack;
	return FALSE;
#endif
}

void shadowrun_mode_register(
	void)
{
	static struct map_kind_mode mode;

	mode.kind = MAP_KIND_SHADOWRUN;
	mode.active = shadowrun_mode_active;
	mode.pack_present = shadowrun_mode_pack_present;
	/* (its levels, sp2 and the multiplayer maps, are its own game's, never
	in Halo's list of the packs' campaigns) */
	mode.own_campaign_pack = SHADOWRUN_MODE_PACK_ID;
	map_kind_mode_register(&mode);
}
