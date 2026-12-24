/*
OPENSAUCE_INITC.C

OpenSauce's initc.txt (opensauce_initc.h). OpenSauce's game (Kornner Studios,
GPL-3.0-or-later: Halo1_CE/Game/GameState.cpp) runs initc.txt at startup
where the game runs init.txt, a file of console commands beside the game, so
that its players' settings for it are their own; c20 ("Startup arguments and
init.txt") says the same. Here it runs after init.txt, the same way and with
the same trust (console_execute_initial_commands), from where OpenSauce maps
are: an OpenSauce mod's folder when its menus are played (maps_<pack>), else
maps_os. SPV3 mode runs SPV3's as it always has (spv3_initc.c), and a
dedicated server none, as OpenSauce's never did.

It is the player's own file, as init.txt is: nothing the game fetches or
imports writes one (map downloads write <name>.map alone, the Android
importer maps and Lua scripts alone, SPV3's installer only SPV3's own from
its release; tools/test_opensauce_initc.py holds them to it).
*/

#include "cseries.h"
#include "opensauce_initc.h"
#include "opensauce_maps.h"
#include "spv3_mode.h"

#if defined(OPENSAUCE_MAPS) && !defined(HALO_SERVER)
#include "errors.h"
#include "main/console.h"

#include <stdio.h>

void opensauce_initc_run(
	void)
{
	char const *pack;
	char folder[48];
	char path[96];
	FILE *file;

	if (spv3_mode_active())
		return;
	pack = opensauce_maps_pack();
	if (pack)
		snprintf(folder, sizeof(folder), "maps_%s", pack);
	else
		snprintf(folder, sizeof(folder), "%s", OPENSAUCE_MAPS_FOLDER);
	snprintf(path, sizeof(path), "d:\\%s\\initc.txt", folder);
	file = fopen(path, "r");
	if (!file)
		return;
	fclose(file);
	error(_error_silent, "OpenSauce: running %s's initc.txt (%s)", folder, path);
	console_execute_initial_commands(path);
}

#else

void opensauce_initc_run(
	void)
{
	return;
}

#endif
