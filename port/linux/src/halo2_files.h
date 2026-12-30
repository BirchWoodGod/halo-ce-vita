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

/* the Play picks, one for each set of files (game.pack_menus, --mode,
launcher.mode): each plays its own set alone, from its own folder (MCC's
also from MCC's install). The bare ids above (and their folders' names)
still name the game alone: its files then as found, MCC's first */
#define HALO2_FILES_MODE_ID_MCC "halo2_mcc"
#define HALO2_FILES_MODE_ID_XBOX "halo2_xbox"

/* a pick's id: 2 for Halo 2's, 3 for Halo 3's, 0 for neither; its set in
set (HALO2_FILES_SET_*, NULL for a bare id) */
int halo2_files_pick(const char *id, const char **set);
/* the pick of a game (2 or 3) for a set, and its folder in the data root;
NULL for none */
const char *halo2_files_pick_id(int game, const char *set);
const char *halo2_files_set_folder_name(int game, const char *set);
/* whether a game's (2 or 3) files of a set are here: 1 and their folder
(the data root's, or MCC's install for MCC's), 0 for none */
int halo2_files_set_folder(int game, const char *set, char *path, unsigned long size);
/* what that set's folder lacks that the game uses (halo2_files_missing's
words: "mainmenu.map, info"), "" for nothing or no folder */
const char *halo2_files_set_missing(int game, const char *set);
/* whether that folder is one the player put in the data folder (0: MCC's
install, a Steam library's, or none) */
int halo2_files_set_local(int game, const char *set);
/* when a game's (2 or 3) files of a set (NULL: of none) are not here, why,
for the player: "Looked in maps_halo3: no shared.map." ("" when they are) */
const char *halo2_files_none_why(int game, const char *set);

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

/* whether that folder has every map of the Xbox's map packs (Containment
to Tombstone: MCC's files have them all); the matchmaking set "h2packs" */
int halo2_files_map_packs(void);
#define HALO2_FILES_SET_MAP_PACKS "h2packs"

/* the matchmaking set a Halo 3 copy (0.9.3b on) says beside its set of
files: it plays a game on the other set's files on the maps measured to
play the same (delta_content_other_set_playable), and its server lets
such joiners in. 0.9.3a copies never say it, so the site matches them only
with their own set */
#define HALO3_FILES_SET_CROSS "h3cross"

/* the Halo CE map Halo 2 mode makes its kit of Halo 1 effects and sounds
from (port/linux/game/halo2/h2_level.c's kit_open), Halo 3 mode's too, and
the sentences shown when it is not here (folder: where the Xbox maps go,
game_assets.h's GAME_ASSETS_SHOWN_XBOX). Halo 3 mode needs no ui.map:
without it its main menu's map is bloodgulch.map or one of Halo 3's own
levels, halo2_mode.c's halo3_mode_without_ui_map */
#define HALO2_FILES_KIT_MAP "bloodgulch.map"
#define HALO2_FILES_KIT_NEEDED(folder) "Halo 2 needs Halo's bloodgulch.map: from your Xbox maps in " folder \
	", or Custom Edition's, or MCC's."
#define HALO3_FILES_HALO_NEEDED(folder) "Halo 3 needs Halo's bloodgulch.map: from your Xbox maps in " folder \
	", or Custom Edition's, or MCC's."

/* MCC's own install folder (the one holding halo1, halo2 ...) in a Steam
library: 1 and the path, or 0 with none. Looked for once a run. */
int halo2_files_mcc_install(char *path, unsigned long size);

/* whether a map the kit can be made from is here: bloodgulch.map in the
Xbox maps folder, else Custom Edition's in its maps folder, else MCC's own
Halo 1 map (the data root's mcc folder or MCC's install), each checked by
its header as kit_open takes it (Custom Edition's and MCC's through the
kit reader, scene_pack_ce.c) */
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
#define HALO3_FILES_MODE_ID_MCC "halo3_mcc"
#define HALO3_FILES_MODE_ID_XBOX360 "halo3_xbox360"
/* Halo 3's own levels by their files' names, its campaign's and its
multiplayer maps': none is the name of another game's level (Halo 2's
zanzibar, lockout and midship, which Halo 3 reused, are left out). A Halo 3
folder holds one of these (halo2_files.c), and
so does a Halo 3 disc image's maps folder (xiso.c) */
#define HALO3_FILES_LEVELS \
	"010_jungle.map", "020_base.map", "030_outskirts.map", "040_voi.map", "050_floodvoi.map", \
	"070_waste.map", "100_citadel.map", "110_hc.map", "120_halo.map", \
	"armory.map", "bunkerworld.map", "chill.map", "chillout.map", "construct.map", "cyberdyne.map", \
	"deadlock.map", "descent.map", "docks.map", "fortress.map", "ghosttown.map", "guardian.map", \
	"isolation.map", "riverworld.map", "salvation.map", "sandbox.map", "shrine.map", "sidewinder.map", \
	"snowbound.map", "spacecamp.map", "warehouse.map"
int halo3_files_folder(char *path, unsigned long size);
int halo3_files_local(void);
int halo3_files_in_place(void);
const char *halo3_files_set(void);

/* Halo 3: ODST's the same way (its halo3odst id; on the Play list only with these files):
the data root's maps_halo3odst (or maps_halo3odst_xbox360), else MCC's own halo3odst/maps; a folder
counts once it holds a Halo 3 shared.map and one of ODST's own levels.
ODST's maps are Halo 3's engine's, so Halo 3 mode plays them: with ODST's
id picked, halo3_files_folder (and _missing) give ODST's folder, and
halo3_files_local is 0 (the mode's maps_halo3 paths always translated) */
#define HALO3ODST_FILES_MODE_ID "halo3odst"
#define HALO3ODST_FILES_FOLDER "maps_halo3odst"
/* (ODST's Xbox 360 files - the disc's maps, build 13895 - may be in a folder of
their own beside it, as Halo 3's are; either folder may hold either set) */
#define HALO3ODST_FILES_FOLDER_XBOX360 "maps_halo3odst_xbox360"
#define HALO3ODST_FILES_MCC_FOLDER "halo3odst/maps"
int halo3odst_files_picked(void);
int halo3odst_files_folder(char *path, unsigned long size);
const char *halo3odst_files_missing(void);

/* what the found folder lacks that the game uses, by file name (", "
between; "" for nothing, or no folder): mainmenu.map (MCC's Halo 3 has
none), textures.dat (MCC's Halo 2's level textures), info (Halo 3's folder
of its maps' names and pictures). Logged as it is found */
const char *halo2_files_missing(void);
const char *halo3_files_missing(void);

/* (the client's start, xbox_files.c: never a dedicated server's) the older
single folders (maps_halo2, maps_halo3 beside maps; halo2, halo3 and those
in assets_halo) moved into their set's folder beside maps, each leaving a
link at its old name; never over a folder there, logged */
void halo2_files_move_sets(const char *root);

/* the next ask looks again (a download of MCC's files just put them in) */
void halo2_files_forget(void);

/* ---------- one Play row for each game (Halo 2, Halo 3)

Each game has one row on PLAY. It plays one set of the game's files: the
one [halo2] menus or [halo3] menus names ("xbox" or "mcc"; Halo 3's
"xbox360" or "mcc"), where those files are here, else the other set that
is here. The four picks by set (halo2_xbox and the rest) stay as ids: the
row plays the pick it stands for, and a pick named (--mode,
HALO_PACK_MENUS, an older launcher.mode) plays its own set */

/* the setting that picks a game's (2 or 3) set: "halo2.menus" or
"halo3.menus"; NULL for neither */
const char *halo2_files_menus_key(int game);
/* the set a game's (2 or 3) row plays now (HALO2_FILES_SET_*), and its
pick's id */
const char *halo2_files_row_set(int game);
const char *halo2_files_row_pick(int game);
/* how many of a game's sets of files are here (0, 1 or 2): with 2 its
menus setting is offered */
int halo2_files_row_choices(int game);

/* (plain C, no files: tools/test_launcher_game_rows.py compiles it) the
set a row plays: 1 for MCC's, 0 for the base set's (the Xbox's or the
Xbox 360's). wanted_mcc: the setting names MCC's; base_here, mcc_here:
those files are here. With neither here, the base set's (its row then
says where the files go) */
int halo2_files_row_choose(int wanted_mcc, int base_here, int mcc_here);

#endif
