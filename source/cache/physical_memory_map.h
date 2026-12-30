/*
PHYSICAL_MEMORY_MAP.H

header included in hcex build.
*/

#ifndef __PHYSICAL_MEMORY_MAP_H
#define __PHYSICAL_MEMORY_MAP_H
#pragma once

/* ---------- constants */

/* port: the tag cache's size, which the loader checks a map's tag data and
structure bsps against (cache_files.c) */
#ifdef HALO_HALO2
/* (Halo 2 mode's levels, tags and structure bsp together, need a larger one,
64 MB - Halo 3 mode's 96 MB, more in the 64-bit desktop clients:
halo_port_capacity.h -, decided before the first allocation:
port/linux/game/halo2_mode.c. TAG_CACHE_LARGEST_SIZE sizes what is sized
once, for any mode: Halo 3 mode's. TAG_CACHE_MAXIMUM_SIZE is this run's
mode's own, what is committed and protected: Halo's the Japanese release's
(below), which ends below Halo's game state, Halo 2 mode's 64 MB and Halo 3
mode's 96 MB, each below its own game state - committing Halo 3's 96 MB in
Halo 2 mode or Halo's ran into their game states) */
unsigned long halo2_mode_tag_cache_size(unsigned long halo_size);
#define TAG_CACHE_SIZE (halo2_mode_tag_cache_size(0x1600000UL))
#define TAG_CACHE_MAXIMUM_SIZE (halo2_mode_tag_cache_size(0x1648000UL))
#if defined(HALO_CONSOLE_HALO2_TAG_CACHE_SIZE)
/* (a console with a smaller Halo 2 mode cache: Halo 3 mode's is no larger
there, halo2_mode.h) */
#define TAG_CACHE_LARGEST_SIZE (HALO_CONSOLE_HALO2_TAG_CACHE_SIZE)
#elif defined(HALO_VITA_CONSOLE)
/* (the Vita's largest is Halo 2 mode's 64 MB: its Halo 3 mode's is 56 MB,
halo2_mode.h) */
#define TAG_CACHE_LARGEST_SIZE 0x4000000
#else
#include "halo_port_capacity.h"
#define TAG_CACHE_LARGEST_SIZE HALO_PORT_H3_TAG_CACHE_SIZE
#endif
#else
#define TAG_CACHE_SIZE 0x1600000
#endif

/* port: the most a released build's maps use of it, at the same address:
the Japanese release's (01.03.14.0009), whose executable made it 0x48000
bytes (288 KB) larger, its maps' structure bsps loading to the top of that
(cache_files.c, cache_files_build_tag_cache_size). The desktops and Android
commit it, which ends below their game state (halo_port_capacity.h); the
consoles keep the Xbox's 22 MB (HALO_CONSOLE_XBOX_TAG_CACHE,
halo_console_features.h), and refuse those maps plainly */
#ifdef HALO_HALO2
/* (Halo 2 mode's: above) */
#elif defined(HALO_CONSOLE_XBOX_TAG_CACHE)
#define TAG_CACHE_MAXIMUM_SIZE TAG_CACHE_SIZE
#else
#define TAG_CACHE_MAXIMUM_SIZE 0x1648000
#endif
#ifndef TAG_CACHE_LARGEST_SIZE
/* (the most it can be, for what is sized at build time) */
#define TAG_CACHE_LARGEST_SIZE TAG_CACHE_MAXIMUM_SIZE
#endif

/* port: the Asia release's (01.12.09.0135, English and Chinese), whose
executable made it 0x7D000 bytes (500 KB) larger: its maps' structure bsps
load to the top of that, 0x81A23000, which is past where the desktops'
game state starts (0x81A00000, halo_port_capacity.h). A desktop whose own
maps are that release's commits this much and puts its game state
TAG_CACHE_ASIA_GAME_STATE_SHIFT higher, from start to end
(port/common/modes/stubbs/game/stubbs_mode.c, stubbs_mode_asia_maps); the others, and
the consoles, refuse those maps plainly */
#define TAG_CACHE_ASIA_SIZE 0x167D000
#define TAG_CACHE_ASIA_GAME_STATE_SHIFT 0x40000

/* port: the sound cache's size (the Xbox's 4 MB); a platform may define its
own, and the cache's pages follow it (xbox_sound_cache.c). A console that
answers for its memory class (halo_console_memory.h) has it at run time:
the Xbox's 4 MB, more on a console above its baseline */
#ifdef HALO_CONSOLE_MEMORY_CLASS
unsigned long physical_memory_get_sound_cache_size(void);

#define SOUND_CACHE_SIZE physical_memory_get_sound_cache_size()
#endif
#if !defined(SOUND_CACHE_SIZE) && defined(HALO_PORT_SOUND_CACHE_SIZE)
/* (the desktop builds': halo_port_capacity.h) */
#define SOUND_CACHE_SIZE HALO_PORT_SOUND_CACHE_SIZE
#endif
#ifndef SOUND_CACHE_SIZE
#define SOUND_CACHE_SIZE HALO_PORT_XBOX_SOUND_CACHE_SIZE
#endif
/* (and the sounds it holds at once: the Xbox's 512, or the platform's) */
#ifdef HALO_PORT_SOUND_CACHE_SOUNDS
#define SOUND_CACHE_MAXIMUM_SOUNDS HALO_PORT_SOUND_CACHE_SOUNDS
#else
#define SOUND_CACHE_MAXIMUM_SOUNDS HALO_PORT_XBOX_SOUND_CACHE_SOUNDS
#endif

/* ---------- macros */

/* ---------- structures */

/* ---------- prototypes/PHYSICAL_MEMORY_MAP.C */

void physical_memory_allocate(void);
void physical_memory_verify(void);
void physical_memory_free(void);

void *physical_memory_get_game_state_base_address(void);
void *physical_memory_get_tag_cache_base_address(void);
void *physical_memory_get_texture_cache_base_address(void);
void *physical_memory_get_sound_cache_base_address(void);

/* ---------- globals */

/* ---------- public code */

#endif // __PHYSICAL_MEMORY_MAP_H
