/*
H3_SETTLE.C

A console's Halo 3 level, a few seconds into its game: what its first frames
read from the level's map is read, so the map's Xbox 360 tag translation is
let go (h3_cache.c keeps the last one parked for the same map's next cache,
for the whole match: 17-23 MB of user RAM on the Vita, one block outside the
window).

The level's load, its HUD, scoreboard, waypoints, medals and Forge strings
open the map and close it in the first frames; in play only the pause screen
opens it again (h3_pause_ui.inc reads its screens once a level), so they are
read here first. A level whose sound pack is open has the sound read Halo 3's
sound tags all match: what it reads is kept in its mirror first and its cache
closed (h3_sound.c, h3_sound_mirror.c; HALO_H3_SOUND_MIRROR=0 keeps it open).

HALO_H3_UNPARK=0 in the environment (env.txt on the Vita) leaves the
translation parked, as before.
*/

#include "cseries.h"
#include "h3_cache.h"

#include <stdlib.h>

void platform_log(char const *format, ...);
boolean h3_level_direct_loaded(void);
boolean h3_pause_ui_available(boolean campaign);
long h3_sounds_cache_release(void);
boolean game_engine_running(void);
long game_time_get(void);
extern long global_scenario_index;
extern unsigned long halo_map_generation;

/* the game's ticks into a level's game before it is settled: the first
frames' reads are done well within them */
#define H3_SETTLE_TICKS 150

/* (halo2_mode.c, each pass of a Halo 3 game's main loop) */
void h3_level_settle_update(void)
{
#ifdef HALO_CONSOLE
	static unsigned long settled = (unsigned long)-1;
	static int wanted = -1;

	if (wanted < 0)
	{
		char const *setting = getenv("HALO_H3_UNPARK");

		wanted = !(setting && !atoi(setting));
	}
	if (!wanted || settled == halo_map_generation || global_scenario_index == NONE || !h3_level_direct_loaded() ||
		!game_engine_running() || game_time_get() < H3_SETTLE_TICKS)
	{
		return;
	}
	settled = halo_map_generation;
	h3_pause_ui_available(FALSE);
	/* (a level playing its sound pack: the sound's reads kept in its mirror, its cache closed, h3_sound.c) */
	{
		long mirror_kb = h3_sounds_cache_release();

		if (mirror_kb >= 0)
			platform_log("h3 settle: the sound's reads of the map kept apart (%ld KB): its cache closed", mirror_kb);
	}
#ifdef H3_CACHE_UNPARK
	{
		long freed_kb = h3_cache_translation_unpark();

		if (freed_kb >= 0)
			platform_log("h3 settle: the level's map translation let go (%ld KB)", freed_kb);
		else
			platform_log("h3 settle: the level's map translation is held by an open cache: kept");
	}
#else
	platform_log("h3 settle: the pause screen read; this build keeps the map's translation parked");
#endif
#endif
}
