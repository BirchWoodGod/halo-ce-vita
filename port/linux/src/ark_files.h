/*
ARK_FILES.H

Where the player's own files for Project Ark are (ark_files.c), for the mode
(port/linux/game/ark_mode.c): never shipped, never downloaded, read in place.
*/

#ifndef ARK_FILES_H
#define ARK_FILES_H

/* the mode's id (game.pack_menus, --mode) */
#define ARK_FILES_MODE_ID "ark"

/* the data root's folder for them */
#define ARK_FILES_FOLDER "maps_ark"

/* the host folder holding the mode's maps (shared.map and the rest): the
data root's maps_ark if it has them, else their folder in MCC's install in a
Steam library. 1 and the path, or 0 with none here. Looked for once a run. */
int ark_files_folder(char *path, unsigned long size);

/* whether that folder is the data root's own (0: MCC's, or none) */
int ark_files_local(void);

/* Halo 3's maps, for the mode's Halo 3 (its "halo3" id), the same way: the
data root's maps_halo3 if it holds them, else MCC's halo3/maps in a Steam
library. A folder counts once it holds a Halo 3 shared.map: the Xbox 360
disc's (a big-endian cache file, version 11) or MCC's (little-endian,
version 13, with no textures.dat beside it, which Halo 2's folder has),
with one of Halo 3's own levels beside it (MCC's Reach maps have the same
header) */
#define ARK_FILES_HALO3_MODE_ID "halo3"
#define ARK_FILES_HALO3_FOLDER "maps_halo3"
#define ARK_FILES_HALO3_MCC_FOLDER "halo3/maps"
int ark_files_halo3_folder(char *path, unsigned long size);
int ark_files_halo3_local(void);

#endif
