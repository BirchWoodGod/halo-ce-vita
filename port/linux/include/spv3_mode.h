/*
SPV3_MODE.H

SPV3 (a campaign mod for Halo Custom Edition on OpenSauce) as a mode
(port/common/modes/spv3/game/spv3_mode.c): whether it is on, where its maps are, and
its log. What OpenSauce adds is the OpenSauce module's (opensauce_map.c).
Bring your own copy: none of its files ship.
*/

#ifndef SPV3_MODE_H
#define SPV3_MODE_H

/* the pack id: maps_spv3, game.pack_menus = "spv3" */
#define SPV3_MODE_PACK_ID "spv3"
#define SPV3_MODE_FOLDER "maps_spv3"
/* the save root's folder its profiles and saved games are in */
#define SPV3_MODE_SAVE_FOLDER "spv3"

/* whether SPV3 mode is on: with the spv3 pack's menus (maps_spv3\ui.yelo) */
boolean spv3_mode_active(void);

/* its hooks in the map code (map_kind.h: its maps, resource maps and menus),
registered at the start (shell_xbox.c) */
void spv3_mode_register(void);

/* at the start, in SPV3 mode: its profiles and saved games in a folder of
their own, <save root>/spv3/, apart from Halo's campaign (as Stubbs mode's
are), before the game opens any of its files on those drives */
void spv3_mode_initialize_saves(void);

/* a line in debug.txt, "spv3: ...", in SPV3 mode only */
void spv3_mode_log(char const *format, ...);

/* whether a map named so is SPV3's menus' (ui), played from maps_spv3 as a
Custom Edition map, in SPV3 mode */
boolean spv3_mode_is_ui(char const *map_name);

/* a Custom Edition map opened from path (cache_files_windows.c): for the
ui, whether it is SPV3's own maps_spv3\ui.yelo */
void spv3_mode_note_map_opened(char const *map_name, char const *path);

/* whether the ui open is SPV3's own file (not one the loader fell back to):
only its scripts may change the level (hs.c) */
boolean spv3_mode_own_ui_open(char const *map_name);

/* a level SPV3's ui names with map_name (spv3a10) as this game names it
(spv3a10@ce) into name: FALSE, the name said once in the log, unless it is
a plain name of maps_spv3's .yelo levels */
boolean spv3_mode_level_name(char const *file, char *name, long size);

/* the same, said nowhere: for a level's own scripts, which name the next
level so too (map_name spv3a30 at the end of spv3a10) */
boolean spv3_mode_level_find(char const *file, char *name, long size);

/* a change SPV3 mode made to what a map asks for (a camera point narrowed,
camera_scripting.c; a grenade type passed over, units.c): counted and its
first ones logged, in SPV3 mode, by OpenSauce's map log (opensauce_survey.h) */
void spv3_mode_note_correction(char const *what);

/* at startup, after init.txt, in SPV3 mode: SPV3's maps_spv3\initc.txt run
as its launcher has OpenSauce run it, with the mission and difficulty its
launcher puts there from player 1's last profile's saved game (console.c;
spv3_initc.c) */
void spv3_mode_run_initc(void);

#endif
