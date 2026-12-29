/*
ARK_DIRECT.H

The engine's calls into the mode whose levels are made in memory as they load
(the map cache and the tag load: source/cache/cache_files.c,
cache_files_windows.c): Halo 2 mode's (HALO_HALO2,
port/linux/game/halo2_mode.c), Project Ark's Halo 2 and Halo 3. Without it,
ARK_DIRECT_LEVELS is undefined and the calls compile away.
*/

#ifndef ARK_DIRECT_H
#define ARK_DIRECT_H

#if defined(HALO_HALO2)
#include "halo2_mode.h"
#define ARK_DIRECT_LEVELS 1
#define ark_direct_map_path halo2_mode_map_path
#define ark_direct_map_installed halo2_mode_map_installed
#define ark_direct_header halo2_mode_direct_header
#define ark_direct_read halo2_mode_direct_read
#define ark_direct_unload halo2_mode_direct_unload
#define ark_direct_make halo2_mode_direct_make
#endif

#endif
