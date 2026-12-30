/*
STUBBS_MODE.H

Stubbs the Zombie's maps as a preliminary mode (port/common/modes/stubbs/game/stubbs_mode.c):
whether it is on, and its maps' tags read as Halo's. Each part of the mode
has a header and a file of its own, so work on one never touches another's:
- stubbs_campaign.h: its levels and their order (stubbs_campaign.c);
- stubbs_player.h: the camera, the HUD and the image effects
(stubbs_player.c, stubbs_image_effects.c);
- stubbs_functions.h: its script functions (stubbs_functions.c);
- stubbs_multiplayer.h: the two-player game (stubbs_multiplayer.c).
*/

#ifndef STUBBS_MODE_H
#define STUBBS_MODE_H

/* the pack id: maps_stubbs, game.pack_menus = "stubbs" */
#define STUBBS_MODE_PACK_ID "stubbs"

/* where Stubbs's Xbox maps' tags are linked (Halo's: 0x803A6000) */
#define STUBBS_XBOX_TAG_CACHE_BASE 0x8038B000UL

/* whether Stubbs mode is on: with the stubbs pack's menus */
boolean stubbs_mode_active(void);

/* its hooks in the map code (map_kind.h: its layout, its own data and its
campaign), registered at the start (shell_xbox.c) */
void stubbs_mode_register(void);

/* the tag cache's address: Stubbs's in Stubbs mode, else halo_base */
unsigned long stubbs_mode_tag_cache_base(unsigned long halo_base);

/* port: the Shadowrun prototype's layout (shadowrun_mode.c), else Halo's
as given: the tag cache's whole size (both of its builds' caches), the
open map's tag cache past its start (its 2005 build's, 0x2EE000 higher),
and the game state's address (above the 2005 build's structure bsps) */
unsigned long stubbs_mode_tag_cache_region_size(unsigned long halo_size);
unsigned long stubbs_mode_tag_cache_offset(void);
unsigned long stubbs_mode_game_state_base(unsigned long halo_base);

/* port: whether Halo's own maps here (the data folder's maps\ui.map) are
the Asia release's, asked once: the tag cache is then that release's
larger one and the game state starts above it (physical_memory_map.h).
Never in Stubbs or Shadowrun mode */
boolean stubbs_mode_asia_maps(void);

/* a line in debug.txt, in Stubbs mode only */
void stubbs_mode_log(char const *format, ...);

/* Stubbs's tags just read (Xbox maps) rewritten where Halo's differ, before
the schema check: nothing outside Stubbs mode */
void stubbs_mode_convert_tags(void *tag_cache, unsigned long tag_data_size);

/* a unit seat's paired actions as Stubbs's animation graph has them (the
moves two units play together), kept as stubbs_mode_convert_tags rewrites
its seats in Halo's layout, which has no place for them: TRUE with their
block's element count and its address (Xbox), FALSE for none */
boolean stubbs_mode_animation_seat_pairs(long graph_index, short seat_index, unsigned long *count,
	unsigned long *address);

/* whether the map just read still has its script nodes in Stubbs's
numbering: TRUE once after each stubbs_mode_convert_tags in Stubbs mode
(hs_compile.c renumbers them as the scripts are first postprocessed, and
not again when the same map is reset or reverted) */
boolean stubbs_mode_script_types_pending(void);

/* how stubbs_mode_convert_tags reads the open map's file (cache_files.c):
TRUE once size bytes at offset are in buffer */
void stubbs_mode_set_file_reader(boolean (*read)(long offset, long size, void *buffer));

/* a Stubbs structure BSP just read (its header at bsp_base, size bytes)
rewritten where Halo's differs, before its schema check */
void stubbs_mode_convert_structure_bsp(void *bsp_base, unsigned long size);

/* Stubbs's scripted flee's panic types (ai_begin_flee and
ai_begin_flee_with_cower_chance, source/ai/action_flee.c): past Halo's own,
the first the retail game's number for it, the second ours for a flee told
to cower (one that never looks for a place to run to) */
enum
{
	STUBBS_PANIC_SCRIPTED = 19,
	STUBBS_PANIC_SCRIPTED_COWER,
};

#endif
