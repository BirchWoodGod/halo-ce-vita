/*
ARK_DIRECT.H

The engine's calls into the mode whose levels are made in memory as they load
(the map cache and the tag load: source/cache/cache_files.c,
cache_files_windows.c). One build has one such mode: Halo 2 mode
(HALO_HALO2, port/linux/game/halo2_mode.c) or Project Ark's earlier mode
(HALO_ARK, port/linux/game/ark_mode.c), never both (configure.py). Without
either, ARK_DIRECT_LEVELS is undefined and the calls compile away.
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
#elif defined(HALO_ARK)
#include "ark_mode.h"
#define ARK_DIRECT_LEVELS 1
#define ark_direct_map_path ark_mode_map_path
#define ark_direct_map_installed ark_mode_map_installed
#define ark_direct_header ark_mode_direct_header
#define ark_direct_read ark_mode_direct_read
#define ark_direct_unload ark_mode_direct_unload
#define ark_direct_make ark_mode_direct_make
#endif

#endif
