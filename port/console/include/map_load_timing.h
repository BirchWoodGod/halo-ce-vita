/*
MAP_LOAD_TIMING.H

Where a console's map load spends its time, a few lines in the log for each
load (port/console/game/map_load_timing.c), on with
HALO_CONSOLE_LOAD_TIMING (halo_console_features.h). Times only: nothing in
the load changes. A load is the time from the game asking for a map
(game_precache_map) to the first frame drawn of it, in these steps:

- the copy into its cache file, when it is in none (the map unpacked from
  the maps folder: cache_files_decompress_windows.c), with what the copy's
  reads, unpacking and writes each took;
- the scenario's load (game_load: its tags and BSP read and made ready);
- the game's start (the objects placed, the players made);
- the first frame.

The reads from the cache file (tags, BSPs, and the textures and sounds the
game reads as it plays) are counted as they are done, and the first ten
seconds of play have a line of their own.
*/

#ifndef __MAP_LOAD_TIMING_H
#define __MAP_LOAD_TIMING_H

/* the game asks for a map, blocking (the loading screen): in_cache_file
when it is in a cache file already */
void map_load_timing_begin(const char *map_name, int in_cache_file);

/* a copy into cache file slot begins (cache_files_precache_map_begin) */
void map_load_timing_copy_begin(const char *map_name, short slot, long size);

/* a copy ended (the copy's thread): the map file's bytes read and the
cache file's written, and the milliseconds of each part; failed when the
copy did not finish */
void map_load_timing_copy_end(long read_bytes, long written_bytes, unsigned long total_ms,
	unsigned long read_ms, unsigned long unpack_ms, unsigned long write_ms,
	unsigned long waited_ms, int failed);

/* a step of the load is over: "loading screen", "scenario", "started" */
void map_load_timing_step(const char *step);

/* one read from the cache file, done (the cache file thread): its bytes,
its performance-counter ticks, and whether the game waited for it */
void map_load_timing_read(unsigned long bytes, long long ticks, int blocking);

/* a frame is presented (main_present_frame) */
void map_load_timing_frame(void);

/* the performance counter, for map_load_timing_read's ticks */
long long map_load_timing_now(void);

#endif
