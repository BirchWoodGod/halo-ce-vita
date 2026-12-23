/*
HALO2_FILES.H

Where the player's own Halo 2 files are (halo2_files.c), for Halo 2 mode
(port/linux/game/halo2_mode.c): never shipped, never downloaded, read in
place.
*/

#ifndef HALO2_FILES_H
#define HALO2_FILES_H

/* the mode's id (game.pack_menus, --mode) */
#define HALO2_FILES_MODE_ID "halo2"

/* the data root's folder for them */
#define HALO2_FILES_FOLDER "maps_halo2"

/* the data root's folders for them by set of files (the older single
folder above still read, holding either set) */
#define HALO2_FILES_FOLDER_MCC "maps_halo2_mcc"
#define HALO2_FILES_FOLDER_XBOX "maps_halo2_xbox"

/* the sets of files, as a game's listing names them (its announcement's
files field: docs/delta/list.md) and HALO_FILES_SET picks one of several */
#define HALO2_FILES_SET_MCC "mcc"
#define HALO2_FILES_SET_XBOX "xbox"
#define HALO2_FILES_SET_XBOX360 "xbox360"

/* MCC's folder of them, in its install */
#define HALO2_FILES_MCC_FOLDER "halo2/h2_maps_win64_dx11"

/* the host folder holding Halo 2's maps (shared.map and the rest): the data
root's maps_halo2 if it has them, else MCC's own folder in a Steam library.
1 and the path, or 0 with none here. Looked for once a run. */
int halo2_files_folder(char *path, unsigned long size);

/* whether that folder is the data root's own (0: MCC's, or none) */
int halo2_files_local(void);

/* whether that folder is the data root's older maps_halo2 itself, which
the mode's game paths name (0: they are translated to the found folder) */
int halo2_files_in_place(void);

/* the found folder's set of files (HALO2_FILES_SET_*), NULL for none */
const char *halo2_files_set(void);

/* the Halo CE map Halo 2 mode makes its kit of Halo 1 effects and sounds
from (port/linux/game/halo2/h2_level.c's kit_open), Halo 3 mode's too, and
the sentences shown when it is not here (folder: where the Xbox maps go,
game_assets.h's GAME_ASSETS_SHOWN_XBOX). Halo 3 mode needs no ui.map:
without it its main menu's map is bloodgulch.map or one of Halo 3's own
levels, halo2_mode.c's halo3_mode_without_ui_map */
#define HALO2_FILES_KIT_MAP "bloodgulch.map"
#define HALO2_FILES_KIT_NEEDED(folder) "Halo 2 needs bloodgulch.map from your Halo Xbox maps, in " folder "."
#define HALO3_FILES_HALO_NEEDED(folder) "Halo 3 needs bloodgulch.map from your Halo Xbox maps, in " folder "."

/* MCC's own install folder (the one holding halo1, halo2 ...) in a Steam
library: 1 and the path, or 0 with none. Looked for once a run. */
int halo2_files_mcc_install(char *path, unsigned long size);

/* whether a map the kit can be made from is here: bloodgulch.map in the
Xbox maps folder (this build makes the kit from the Xbox map alone: its
Custom Edition and MCC reader, scene_pack_ce, is not in it) */
int halo2_files_kit_source(void);

/* Halo 3's the same way (Halo 3 mode, the halo3 id): the data root's
maps_halo3 (a copy of, or links to, MCC's halo3/maps with its info folder),
else MCC's own halo3/maps; a folder counts once it holds Halo 3's shared.map
and one of its own levels */
#define HALO3_FILES_MODE_ID "halo3"
#define HALO3_FILES_FOLDER "maps_halo3"
#define HALO3_FILES_MCC_FOLDER "halo3/maps"
#define HALO3_FILES_FOLDER_MCC "maps_halo3_mcc"
#define HALO3_FILES_FOLDER_XBOX360 "maps_halo3_xbox360"
int halo3_files_folder(char *path, unsigned long size);
int halo3_files_local(void);
int halo3_files_in_place(void);
const char *halo3_files_set(void);

/* Halo 3: ODST's the same way (its halo3odst id; not on the Play list):
the data root's maps_halo3odst, else MCC's own halo3odst/maps; a folder
counts once it holds a Halo 3 shared.map and one of ODST's own levels.
ODST's maps are Halo 3's engine's, so Halo 3 mode plays them: with ODST's
id picked, halo3_files_folder (and _missing) give ODST's folder, and
halo3_files_local is 0 (the mode's maps_halo3 paths always translated) */
#define HALO3ODST_FILES_MODE_ID "halo3odst"
#define HALO3ODST_FILES_FOLDER "maps_halo3odst"
#define HALO3ODST_FILES_MCC_FOLDER "halo3odst/maps"
int halo3odst_files_picked(void);
int halo3odst_files_folder(char *path, unsigned long size);
const char *halo3odst_files_missing(void);

/* what the found folder lacks that the game uses, by file name (", "
between; "" for nothing, or no folder): mainmenu.map (MCC's Halo 3 has
none), textures.dat (MCC's Halo 2's level textures). Logged as it is found */
const char *halo2_files_missing(void);
const char *halo3_files_missing(void);

/* the next ask looks again (a download of MCC's files just put them in) */
void halo2_files_forget(void);

#endif
