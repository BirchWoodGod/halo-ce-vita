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

/* (Ark's unit_definitions.h) a made Halo 2 biped's unit definition
unused[0]: it holds a weapon by its graph's grip marker, or by the origin
(h2_biped.c; Ark's units.c weapon grip - not yet hooked in the fork) */
#ifndef H2_UNIT_GUN_MARKER_MAGIC
#define H2_UNIT_GUN_MARKER_MAGIC 0x48324755UL
#define H2_UNIT_GUN_MARKER_ORIGIN_MAGIC 0x4832474FUL
#endif

#include <sys/mman.h>
#ifndef MAP_ANONYMOUS
#ifdef MAP_ANON
#define MAP_ANONYMOUS MAP_ANON
#else
#define MAP_ANONYMOUS 0x20
#endif
#endif

#include <stdint.h> /* (uintptr_t: a pointer kept as a whole number) */
#ifdef _WIN32
/* (64-bit Windows: the C runtime's names for what the units call by
POSIX's, beside the platform layer's POSIX headers, port/windows/include/posix) */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define strtok_r strtok_s
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
char *h2_port_realpath(char const *path, char *resolved);
#define realpath h2_port_realpath
static __inline int h2_port_setenv(char const *name, char const *value, int overwrite)
{
	if (!overwrite && getenv(name))
		return 0;
	return _putenv_s(name, value) ? -1 : 0;
}
#define setenv h2_port_setenv
/* (a folder made: Windows' mkdir takes no mode) */
#define H2_MKDIR(path) mkdir(path)
#define usleep(us) Sleep((unsigned long)((us) + 999) / 1000)
__declspec(dllimport) void __stdcall Sleep(unsigned long milliseconds);
#elif defined(__APPLE__) || defined(HALO_64BIT)
/* (macOS's and 64-bit Linux's game units build in strict C, which hides the
C library's POSIX functions these units call: their own prototypes, which
the library has whatever the mode) */
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
char *strtok_r(char *string, char const *separators, char **rest);
int strcasecmp(char const *a, char const *b);
int strncasecmp(char const *a, char const *b, size_t count);
int setenv(char const *name, char const *value, int overwrite);
int mkdir(char const *path, mode_t mode);
unsigned long long strtoull(char const *string, char **end, int base);
FILE *fmemopen(void *buffer, size_t size, char const *mode);
#define H2_MKDIR(path) mkdir((path), 0775)
#include <unistd.h>
#if defined(__linux__)
/* (a recursive lock's kind: glibc's, which strict C leaves undeclared) */
#include <pthread.h>
int pthread_mutexattr_settype(pthread_mutexattr_t *attributes, int kind);
#endif
#ifndef _SC_PAGESIZE
#define _SC_PAGESIZE 29
#endif
#endif

#ifndef H2_MKDIR
#define H2_MKDIR(path) mkdir((path), 0775)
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
#ifdef _WIN32
/* (a kept file's stream writes its bytes back as it closes: h2_host_compat.c) */
#undef fclose
int h2_host_fclose(FILE *stream);
#define fclose h2_host_fclose
#endif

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

/* a switch's value from the environment for code that runs every tick or
frame, or in a loop: read once, then again only when the settings change
(halo_settings_generation), as the HUD's are (h2_hud.c). getenv walks the
whole environment, and a Halo 3 campaign tick asked it thousands of times */
extern volatile unsigned long halo_settings_generation;
#define HALO_ENV_TICK(name) (__extension__ ({ \
	static unsigned long halo_env_generation_; \
	static char const *halo_env_value_; \
	unsigned long halo_env_now_ = __atomic_load_n(&halo_settings_generation, __ATOMIC_ACQUIRE); \
	if (__atomic_load_n(&halo_env_generation_, __ATOMIC_ACQUIRE) != halo_env_now_) \
	{ \
		__atomic_store_n(&halo_env_value_, getenv(name), __ATOMIC_RELAXED); \
		__atomic_store_n(&halo_env_generation_, halo_env_now_, __ATOMIC_RELEASE); \
	} \
	__atomic_load_n(&halo_env_value_, __ATOMIC_RELAXED); }))

/* changes with every map loaded (halo2_mode.c) */
extern unsigned long halo_map_generation;

/* (Ark's cache_files.c) the loaded map's tag instances: tag_groups.h's */
extern struct cache_file_tag_instance *global_tag_instances;

/* (Ark's halo_port_capacity.h, the desktop tier) the surfaces of one
structure BSP Ark's renderer has room for; this engine's MAXIMUM_SURFACES_PER_STRUCTURE */
#define HALO_PORT_MAXIMUM_SURFACES_PER_STRUCTURE 0x20000
/* (render.h's MAXIMUM_SURFACES_PER_STRUCTURE in a build with the modes: the surfaces a structure BSP may hold.
Halo 3 mode's level maker adds instances up to it: Longshore with every instance is about 361000) */
#include "halo_port_capacity.h"
#define HALO_PORT_MAXIMUM_SURFACES_PER_STRUCTURE_HELD HALO_PORT_H3_SURFACES_PER_STRUCTURE

/* (Ark's physical_memory_map.h) the largest tag cache a level may ask for:
Halo 2 mode's 64 MB (TAG_CACHE_MAXIMUM_SIZE is Halo 3 mode's larger one) */
#define TAG_CACHE_LARGE_MAXIMUM_SIZE 0x4000000UL

/* (Ark's bitmap_group.h) a streamed texture's dropped levels, which Ark
keeps in the record's padding: this engine's padding field. Its renderer
does not read them yet (PLAN-next: texture streaming) */
#define levels_dropped mipmap_pad
#define BITMAP_LEVELS_DROPPED_STREAM 0x100

/* (Ark's game_engine.h: Halo 2's Territories, h2_territories.c) */
#define MAXIMUM_TERRITORIES 8
unsigned char territories_active(void); /* (boolean) */
unsigned char assault_active(void); /* (boolean): h2_assault.c */
/* (64-bit) a pointer into the Xbox address space as the 32-bit address the
data hold, and back (cseries/xbox_address.h; the same value on a 32-bit
build). Expanded where used, after cseries.h */
#define H2_XA(pointer) ((unsigned long)(__UINTPTR_TYPE__)XBOX_ADDRESS(pointer))
#define H2_XP(address) xbox_pointer((unsigned long)(address))
/* (calloc in the Xbox address space - the game's heap, xbox_heap.c - for
what a 32-bit field of the game's structures points to; freed with the
game's free) */
void *h2_window_calloc(unsigned long count, unsigned long size);

#if defined(__linux__) && (defined(HALO_MUSL) || defined(__BIONIC__))
/* (musl, the static server's C library, and bionic, Android's: no
64-suffixed file calls as glibc has them - musl has none, bionic declares
its own with off64_t, which the units' declarations would clash with - and
no glibc heap tuning; h2_host_compat.c's, under the names the units
declare) */
#define pread64 h2_host_pread64
#define pwrite64 h2_host_pwrite64
#define ftruncate64 h2_host_ftruncate64
#define fallocate64 h2_host_fallocate64
#define mallopt h2_host_mallopt
#if defined(__ANDROID_API__) && __ANDROID_API__ < 30
/* (a C library older than its memfd_create: the kernel's own call) */
#define H2_HOST_MEMFD_SYSCALL 1
#define memfd_create h2_host_memfd_create
#endif
#if defined(__BIONIC__)
/* (bionic: fopencookie only from Android 12L on, by funopen here; no
pthread_setattr_default_np) */
#define fopencookie h2_host_fopencookie
#define pthread_setattr_default_np h2_host_pthread_setattr_default_np
#endif
#endif

#if !defined(__linux__)
/* (a host without Linux's anonymous memory files, fopencookie and glibc's
heap calls: h2_host_compat.c's, under the names the units declare) */
#define memfd_create h2_host_memfd_create
#define pread64 h2_host_pread64
#define pwrite64 h2_host_pwrite64
#define ftruncate64 h2_host_ftruncate64
#define fallocate64 h2_host_fallocate64
#define close h2_host_close
#define fopencookie h2_host_fopencookie
#define mallopt h2_host_mallopt
#define pthread_setattr_default_np h2_host_pthread_setattr_default_np
int h2_host_close(int fd);
#endif

/* (64-bit: the units' C heap in the Xbox address space, h2_heap.h) */
#include "h2_heap.h"

#endif
