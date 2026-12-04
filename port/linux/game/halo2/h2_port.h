/* H2_PORT.H
	(port) Force-included ahead of each of Halo 2 mode's units
	(port/linux/game/halo2: tools/linux_build.py, HALO2_PORT_HEADER).

	These units come from Project Ark, which built them on its own engine: a
	Halo CE port with a parallel tick, a larger tag cache and fields of its own
	in a few engine structures. What they took from that engine and this one
	does not have (or names otherwise) is given here, so the units move as
	they are. Each entry says what it stands for; PLAN-next lists them. */

#ifndef H2_PORT_H
#define H2_PORT_H

/* (Project Ark's units test HALO_LINUX for the native desktop code paths) */
#ifndef HALO_LINUX
#define HALO_LINUX 1
#endif

/* (Ark's physical_memory_map.h, a desktop build: the PC texture tier -
a Halo 2 level's bitmaps read full size and its shaders given their bump
maps as it loads, h2_texture_sidecar.c) */
#if !defined(HALO_VITA) && !defined(HALO_ANDROID) && !defined(HALO_DEDICATED_SERVER) && !defined(HALO_GXM_NULL) && \
	!defined(HALO_PC_TEXTURE_TIER)
#define HALO_PC_TEXTURE_TIER 1
#endif

/* (Ark's unit_definitions.h, round 9) a made Halo 2 biped's unit definition
unused[0]: it holds a weapon by its graph's grip marker, or by the origin
(h2_biped.c; Ark's units.c weapon grip - not yet hooked in the fork) */
#ifndef H2_UNIT_GUN_MARKER_MAGIC
#define H2_UNIT_GUN_MARKER_MAGIC 0x48324755UL
#define H2_UNIT_GUN_MARKER_ORIGIN_MAGIC 0x4832474FUL
#endif

#include <sys/mman.h>
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS 0x20
#endif

/* (port) Halo 2 mode writes no file: what the units write by an Xbox path is
kept in memory for the run and read back from there (h2_memory_files.c) */
#include <stdio.h>
#undef fopen
#undef remove
#undef rename
FILE *h2_files_fopen(char const *path, char const *mode);
int h2_files_remove(char const *path);
int h2_files_rename(char const *old_path, char const *new_path);
#define fopen h2_files_fopen
#define remove h2_files_remove
#define rename h2_files_rename

/* (Ark's render_epoch.h) a switch's value, read from the environment once a run */
#include <stdlib.h>
#define HALO_ENV_ONCE(name) (__extension__ ({ \
	static int halo_env_read_; \
	static char const *halo_env_value_; \
	if (!halo_env_read_) \
	{ \
		halo_env_value_ = getenv(name); \
		halo_env_read_ = 1; \
	} \
	halo_env_value_; }))

/* changes with every map loaded (halo2_mode.c) */
extern unsigned long halo_map_generation;

/* (Ark's cache_files.c) the loaded map's tag instances: tag_groups.h's */
extern struct cache_file_tag_instance *global_tag_instances;

/* (Ark's halo_port_capacity.h, the desktop tier) the surfaces of one
structure BSP Ark's renderer has room for; this engine's MAXIMUM_SURFACES_PER_STRUCTURE */
#define HALO_PORT_MAXIMUM_SURFACES_PER_STRUCTURE 0x20000

/* (Ark's physical_memory_map.h) the largest tag cache a level may ask for:
Halo 2 mode's 64 MB (TAG_CACHE_MAXIMUM_SIZE is Halo 3 mode's larger one) */
#define TAG_CACHE_LARGE_MAXIMUM_SIZE 0x4000000UL

/* (Ark's bitmap_group.h) a streamed texture's dropped levels, which Ark
keeps in the record's padding: this engine's padding field. Its renderer
does not read them yet (PLAN-next: texture streaming) */
#define levels_dropped mipmap_pad
#define BITMAP_LEVELS_DROPPED_STREAM 0x100

/* (Ark's game_engine.h: Halo 2's Territories, held back: h2_port_stubs.c) */
#define MAXIMUM_TERRITORIES 8
unsigned char territories_active(void); /* (boolean) */
#endif
