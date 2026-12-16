/*
MAP_PACK_FOLDERS.H

The map packs' folders that "Make the folders" makes beside the Xbox's,
Custom Edition's, Halo PC's and HaloMD's (map_pack_folders.c), in
assets_halo: cex (Halo CE+ Xbox), spv3 (SPV3), mcc (Halo MCC custom maps)
and os (OpenSauce maps), each with a README.txt that says what goes there.
The setup screen's step (launcher.c) and the message boxes' (sdl_platform.c)
both make them.
*/

#ifndef MAP_PACK_FOLDERS_H
#define MAP_PACK_FOLDERS_H

#define MAP_PACK_FOLDER_COUNT 4
#define MAP_PACK_FOLDERS_README "README.txt"

/* makes each folder in root's assets_halo, and its README.txt if it has
none. A folder there already, in any case, in its new place or its old one
(maps_cex beside assets_halo), is kept as it is, its README.txt too; one
whose older name is there is not made (cex beside maps_ceplus or maps_ce+,
mcc beside GulchCE's mcc_maps, which the game reads only when there is no
Halo MCC folder of ours). Returns how many folders are there now, made or
kept. */
int map_pack_folders_make(const char *root);

#endif
