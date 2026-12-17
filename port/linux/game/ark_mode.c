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

#endif
