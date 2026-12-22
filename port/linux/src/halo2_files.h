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

/* MCC's folder of them, in its install */
#define HALO2_FILES_MCC_FOLDER "halo2/h2_maps_win64_dx11"

/* the host folder holding Halo 2's maps (shared.map and the rest): the data
root's maps_halo2 if it has them, else MCC's own folder in a Steam library.
1 and the path, or 0 with none here. Looked for once a run. */
int halo2_files_folder(char *path, unsigned long size);

/* whether that folder is the data root's own (0: MCC's, or none) */
int halo2_files_local(void);

/* the Halo CE map Halo 2 mode makes its kit of Halo 1 effects and sounds
from (port/linux/game/halo2/h2_level.c's kit_open), and the sentence
shown when no copy of it is here */
#define HALO2_FILES_KIT_MAP "bloodgulch.map"
#define HALO2_FILES_KIT_NEEDED "Halo 2 mode needs a bloodgulch.map from Halo CE, Custom Edition or MCC."

/* MCC's own install folder (the one holding halo1, halo2 ...) in a Steam
library: 1 and the path, or 0 with none. Looked for once a run. */
int halo2_files_mcc_install(char *path, unsigned long size);

/* whether a map the kit can be made from is here: bloodgulch.map in the
Xbox maps folder, the Custom Edition maps folder, the data root's mcc
folder or MCC's own Halo CE maps in a Steam library */
int halo2_files_kit_source(void);

/* Halo 3's the same way (Halo 3 mode, the halo3 id): the data root's
maps_halo3 (a copy of, or links to, MCC's halo3/maps with its info folder),
else MCC's own halo3/maps; a folder counts once it holds Halo 3's shared.map
and one of its own levels */
#define HALO3_FILES_MODE_ID "halo3"
#define HALO3_FILES_FOLDER "maps_halo3"
#define HALO3_FILES_MCC_FOLDER "halo3/maps"
int halo3_files_folder(char *path, unsigned long size);
int halo3_files_local(void);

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
