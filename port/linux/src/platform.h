/*
PLATFORM.H

Shared internals of the Linux platform layer, which implements the Xbox SDK
(XAPI, Direct3D 8, DirectSound, XNet, ...) and MSVC runtime interfaces that
the game calls. Files including this header are compiled with the game's
ABI and see the XDK declarations, so every definition is type-checked
against the SDK prototype it replaces.
*/

#ifndef __HALO_LINUX_PLATFORM_H
#define __HALO_LINUX_PLATFORM_H

/* The host's own declarations come first. The XDK's Winsock names and
types (select, fd_set, timeval, ...) are then moved out of glibc's way while
the SDK headers are read, exactly as game code sees them. */
#include <pthread.h>
#include <stdlib.h>
#include <sys/select.h>
#include <sys/time.h>

/* as cseries_windows.h does, so xtl.h also declares the debug keyboard */
#define DEBUG_KEYBOARD
#include "halo_linux_winsock_names.h"
#include <xtl.h>
#include <xbdm.h>
#include <d3d8perf.h>
#define HALO_LINUX_WINSOCK_NAMES_UNDEFINE
#include "halo_linux_winsock_names.h"
#undef HALO_LINUX_WINSOCK_NAMES_UNDEFINE
#include "build_identity.h"
#include "port_folders.h"

/* ---------- logging */

/* prints PLATFORM_LOG_PREFIX <message> to stderr (build_identity.h) */
void platform_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

/* nonzero: each line platform_log writes is on the disk before it returns,
until 0 (xbox_kernel.c) */
void platform_log_durable(int on);

/* from now on platform_log writes standard error alone, no log file (the
dedicated server's --version, cmd and token: server_platform.c) */
void platform_log_stderr_only(void);

/* reports an SDK entry point the Linux port does not implement, once per
name; the caller then behaves as a failing or empty call */
void platform_unimplemented(const char *name);

#define PLATFORM_UNIMPLEMENTED() platform_unimplemented(__func__)

/* ---------- thread-local variables

A console whose executables have no thread-local storage
(HALO_CONSOLE_NO_THREAD_LOCAL, halo_console_features.h) keeps the platform
layer's variables of each thread in a block its port gives each thread for
each key (platform_thread_local: zeroed the first time; key is a static of
the caller's, NULL until then). PLATFORM_THREAD_LOCAL_SLOT(type, name)
declares name_slot(), the calling thread's variable. */

#ifdef HALO_CONSOLE_NO_THREAD_LOCAL
void *platform_thread_local(void **key, unsigned long size);
#define PLATFORM_THREAD_LOCAL_SLOT(type, name) \
	static void *name##_key; \
	static type *name##_slot(void) \
	{ \
		return (type *)platform_thread_local(&name##_key, sizeof(type)); \
	}
#endif

/* ---------- errors */

/* translate errno into a Win32 error code and store it as GetLastError() */
DWORD platform_set_last_error_from_errno(int error_number);

/* ---------- handles */

enum platform_handle_type
{
	_platform_handle_file = 1,
	_platform_handle_event,
	_platform_handle_mutex,
	_platform_handle_thread,
	_platform_handle_find,
	_platform_handle_signature,
	_platform_handle_other,
};

/* Every HANDLE the layer returns points at one of these. Waitable objects
(events, mutexes, threads) share the embedded lock and condition. */
struct platform_handle
{
	unsigned long signature;
	long type;
	pthread_mutex_t lock;
	pthread_cond_t condition;
	BOOL signaled;
	BOOL manual_reset;
	/* mutexes */
	pthread_t owner;
	long recursion;
	/* type specific data */
	void *data;
	void (*destroy)(struct platform_handle *handle);
};

struct platform_handle *platform_handle_new(long type, void *data,
	void (*destroy)(struct platform_handle *handle));
/* returns NULL (and sets ERROR_INVALID_HANDLE) unless handle has this type */
struct platform_handle *platform_handle_get(HANDLE handle, long type);
/* marks a waitable handle signaled and wakes waiters */
void platform_handle_signal(struct platform_handle *handle);

/* ---------- asynchronous procedure calls (ReadFileEx completions) */

typedef void (*platform_apc_routine)(void *context0, void *context1, void *context2);
/* queue a routine for the calling thread's next alertable wait */
void platform_queue_apc(platform_apc_routine routine, void *context0, void *context1, void *context2);
/* run the calling thread's queued routines; returns how many ran */
long platform_run_apcs(void);

/* ---------- paths */

/* Translate an Xbox path (d:\maps\a10.map, t:\..., u:\..., z:\...) into a
host path below the data root. Components are matched case-insensitively
against what exists on disk, as the Xbox file system is case-insensitive. */
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
const char *platform_data_root(void);
/* the platform layer's files by Xbox path, for the port's own code (the
Win32 calls the game makes, CreateDirectoryA and FindFirstFileA, are these):
a folder made, 0, else -1 with errno; whether a file (not a folder) is
there; a folder's entries whose names match a pattern (the path's last
part, '*' and '?' as Win32's), the next one's name into name, 0 at the end.
(A file by its host path, one platform_translate_path gave, is opened with
platform_host_fopen, xbox_files.c) */
int platform_make_folder(const char *xbox_path);
int platform_file_exists(const char *xbox_path);
void *platform_find_open(const char *xbox_pattern);
int platform_find_next(void *find, char *name, unsigned long size);
void platform_find_close(void *find);
/* on the desktop, when the data root has no maps folder: offers to copy it
out of an Xbox disc image into destination (sdl_platform.c; the launcher's
Welcome, launcher.c), and quits if the player declines; nonzero once
destination has one. The player may point at a maps folder elsewhere:
destination (size bytes) is then that folder's */
BOOL platform_offer_game_data(char *destination, unsigned long size);
/* what the data root's maps folder holds, which should be the Xbox maps
(sdl_platform.c tells the player when it is not, rather than the game
failing on Halo PC's ui.map) */
enum
{
	_maps_folder_xbox,
	/* its ui.map is Halo PC's (retail's, version 7, or Custom Edition's, 609) */
	_maps_folder_halo_pc,
	/* it has no ui.map (or one that is not a map) */
	_maps_folder_no_ui,
};
#define PLATFORM_MAPS_FOLDER_NAMED 4
struct platform_maps_folder
{
	int state;
	/* the data root, whole */
	char root[1024];
	/* its folder of the Xbox maps, whole, where it is: assets_halo/maps, or
	maps where that stayed (game_assets.h) */
	char maps_folder[1100];
	/* its ui.map's version as its header has it (0: none), and its family
	(content_map_header.h's content_map_family) */
	long ui_version;
	int ui_family;
	/* Halo PC maps in maps/ itself (not named <name>@ce.map, <name>@md.map
	or <name>@pc.map): how many, and the first PLATFORM_MAPS_FOLDER_NAMED's
	names */
	long stray_pc_maps;
	char stray_names[256];
	/* and in maps_ce, maps_md and maps_pc (and the older maps/ce, md_maps
	and OpenCE's custom_maps) */
	long pc_maps_beside;
};
void platform_maps_folder_check(struct platform_maps_folder *maps);
/* a folder of a data root (root) by the name the game's paths give it
(maps, maps_ce, maps_<pack>: port/linux/game/game_assets.h): its path, in
its game's folder (assets_halo/ce), else in its old place when only that is
there (a console's: root/<name>), into path; 1 if it is there. The game's
paths (d:\maps_ce\...) find it so themselves (platform_translate_path) */
int platform_assets_folder(const char *root, const char *name, char *path, unsigned long size);
/* ... made, with its game's folder, when it isn't there: 1 if it is now */
int platform_assets_folder_make(const char *root, const char *name, char *path, unsigned long size);
/* the older folders of Halo PC maps that can be moved into their new ones
beside maps (maps/ce to maps_ce, md_maps to maps_md: halo_map_families.h),
each one's move described on a line of description (size bytes): how many.
A folder is movable when its new one does not exist yet and neither it nor
the folder it is in is a link (whose folder may be elsewhere, a player's own
or another game's). OpenCE's custom_maps is read but never moved: it is
OpenCE's, and may be shared with an OpenCE install. */
int platform_old_map_folders(char *description, unsigned long size);
/* moves them, each folder whole (a rename: nothing is copied or deleted, and
one that cannot be moved stays where it is), and logs each: how many moved */
int platform_old_map_folders_move(void);
/* the macOS application's folder for its data and settings, when the game
runs as an application (ChupathingyCE.app): ~/Library/Application
Support/ChupathingyCE, made if need be, into path; on Linux, when the game
runs as an AppImage or a packaged install (or from a folder it cannot write
that has no maps/ of its own; config.toml is placed the same way by its own
presence, port_config.c), the save root's usual place
(HALO_SAVE_ROOT, else $XDG_DATA_HOME/chupathingyce or
~/.local/share/chupathingyce); 0 otherwise
(and on other systems). An application's own files are not written: it is
signed, and may be where its player cannot write, and an AppImage is
mounted read-only (port_config.c) */
int platform_app_folder(char *path, unsigned long size);
/* whether the game is a packaged install, which a package manager updates:
built as one, HALO_PACKAGED in the environment, or a file named "packaged"
beside the executable (packaged_install.h); 0 on Android and the consoles */
int platform_packaged(void);
const char *platform_save_root(void);
/* the folder of the save root the Xbox drives (all but d:\) are in from now
on: "stubbs" puts u:\, z:\ and the others in <save root>/stubbs/, so a
mode's profiles and saved games stay apart from Halo's (Stubbs mode:
port/linux/game/stubbs_campaign.c). Empty or NULL (the start): the save root
itself. Set before the game opens a file on those drives */
void platform_save_drive_folder(const char *folder);

/* the games whose content is in a folder of their own in the data root,
assets_<game> (one folder per game, its maps in assets_<game>/maps), by
the map pack id the game reads them as (maps_<pack>, still read where
assets_<game>/maps is not): the game's name for the index'th, NULL past
the last. xbox_files.c keeps the list, so every game's move shares it */
const char *platform_game_assets_game(int index, const char **pack);

/* whether the data root has assets_<game>/maps for a pack id (the game's
name in game, its size game_size), else FALSE */
int platform_game_assets_present(const char *pack, char *game, unsigned long game_size);
/* whether Stubbs the Zombie's maps folder holds its PC release's maps,
which the game can't play, rather than the Xbox's (xbox_files.c) */
int platform_stubbs_pc_maps(void);
/* one of the game's own folders (port_folders.h: data/ and logs/ in the
data root, cache/ and private/ in the save root, or paths.logs and
paths.cache), made if need be */
const char *platform_folder(enum port_folder folder);
/* the logs folder before the data root is known, as near as can be told
without asking the player anything (Windows' halo.log and crash reporter
start before the game does), made if need be; 0 when there is none */
int platform_logs_folder_early(char *path, unsigned long size);
/* whether the logs follow a named save root (port_folders.h): the desktops
only. Android and iOS (their apps name both roots), the consoles and the
dedicated server (Docker's HALO_SAVE_ROOT, start-server.bat's) keep logs/
beside maps/. */
#if defined(HALO_ANDROID) || defined(HALO_SERVER) || defined(HALO_CONSOLE) || defined(HALO_XBOX_CONSOLE) || \
	defined(HALO_XBOX360_CONSOLE) || defined(HALO_WIIU_CONSOLE) || defined(HALO_SWITCH_CONSOLE) || \
	defined(HALO_CONSOLE_GL_LAYER) || defined(HALO_CONSOLE_CONFIG_IN_DATA_ROOT)
#define PLATFORM_LOGS_FOLLOW_SAVES 0
#else
#define PLATFORM_LOGS_FOLLOW_SAVES 1
#endif
#ifdef HALO_GAME_BROWSER
/* a web page opened in the web browser (from any thread: the main thread
opens it) */
void platform_open_url(const char *url);
/* text input from the system's keyboard on (secret 0: a name, 1: a
password, hidden and never learned; -1 off), and the text typed since
(UTF-8), wiped once taken: its length */
void platform_text_input(int secret);
int platform_text_take(char *out, int size);
#endif

/* ---------- contiguous ("physical") memory

The Xbox maps physical memory at virtual 0x80000000 + P. The layer commits
that window of the Xbox address space (cseries/xbox_address.h) at start-up and
hands out page-granular blocks from it, so the physical/virtual arithmetic
the game and Direct3D rely on keeps working. PLATFORM_CONTIGUOUS_BASE is an
Xbox address.

With HALO_WINDOW_REBASE (cseries/xbox_address.h) the window is wherever the
host put it, and PLATFORM_CONTIGUOUS_BASE is that address: the layer's own
arithmetic on the window (its pages, its protection, the renderer's mirror)
is in host addresses, as in the other 32-bit builds, and only what crosses
into the game's data goes through xbox_pointer and xbox_address. The size
is as large as the host found room for (platform_contiguous_size), from
PLATFORM_CONTIGUOUS_MINIMUM, this build's own, which the host's window has
to be at least, to PLATFORM_CONTIGUOUS_MAXIMUM, which sizes the tables the
layer keeps for each page of the window. In the other builds the size is
this build's, and the maximum the same. */

#ifdef HALO_WINDOW_REBASE
#define PLATFORM_CONTIGUOUS_BASE (platform_contiguous_base)
#else
#define PLATFORM_CONTIGUOUS_BASE 0x80000000U
#endif
#ifdef HALO_WINDOW_REBASE
#define PLATFORM_CONTIGUOUS_SIZE (platform_contiguous_size)
#if defined(HALO_ANDROID) && !defined(HALO_64BIT)
/* the Switch's guest: a 128 MB development kit's, or the 256 MB the host
holds for it at its pinned address (port/switch/host/host_memory.c), the
extra going to the texture cache (halo_port_capacity.h) */
#define PLATFORM_CONTIGUOUS_MINIMUM 0x08000000UL
#define PLATFORM_CONTIGUOUS_MAXIMUM 0x10000000UL
#elif defined(HALO_CONSOLE_WINDOW_MAXIMUM)
/* a console that puts the window where it finds room
(halo_console_features.h): a development kit's 128 MB at least */
#define PLATFORM_CONTIGUOUS_MINIMUM 0x08000000UL
#define PLATFORM_CONTIGUOUS_MAXIMUM HALO_CONSOLE_WINDOW_MAXIMUM
#else
/* the Linux build's test of a moved window: the desktop's size, always */
#define PLATFORM_CONTIGUOUS_MINIMUM 0x20000000UL
#define PLATFORM_CONTIGUOUS_MAXIMUM 0x20000000UL
#endif
#elif (defined(HALO_ANDROID) && !defined(HALO_64BIT)) || defined(HALO_WINDOW_TRANSLATED)
/* a 128 MB development kit's: Android's guest image is linked just above it
(port/android/include/halo_android_abi.h); the Xbox 360's window is the
console's own memory (cseries/xbox_address.h), less on a console that ends
its window lower (HALO_CONSOLE_WINDOW_HIGH) */
#ifdef HALO_CONSOLE_WINDOW_HIGH
#define PLATFORM_CONTIGUOUS_SIZE ((HALO_CONSOLE_WINDOW_HIGH) - 0x80000000U)
#else
#define PLATFORM_CONTIGUOUS_SIZE 0x08000000U
#endif
#define PLATFORM_CONTIGUOUS_MAXIMUM PLATFORM_CONTIGUOUS_SIZE
#else
/* the desktop builds' (Linux, macOS, Windows) and the native 64-bit
Android build's: four times a 128 MB development kit's, for their larger
texture cache (halo_port_capacity.h), and eight times in the 64-bit builds,
whose window is in their own Xbox address space and backed only where it is
written (xbox_memory.c): the 64-bit desktop clients and Android's, not
iOS and tvOS (their memory limits) or a console port; the same test as
halo_port_capacity.h's texture cache but for the dedicated server, and
port/windows/src/win32_memory_watch.c has the same. The 64-bit dedicated
server has it in a build with the modes, where its Halo 3 tag cache is the
clients' (halo_port_capacity.h, a Halo 3 level's room: 256 MB, which with
its 256 MB texture cache does not fit 512 MB), and 512 MB otherwise */
#if defined(HALO_64BIT) && (!defined(HALO_SERVER) || defined(HALO_HALO2)) && !defined(HALO_CONSOLE) && \
	!defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_GL_LAYER) && !defined(HALO_IOS) && !defined(HALO_TVOS)
#define PLATFORM_CONTIGUOUS_SIZE 0x40000000U
#else
#define PLATFORM_CONTIGUOUS_SIZE 0x20000000U
#endif
#define PLATFORM_CONTIGUOUS_MAXIMUM PLATFORM_CONTIGUOUS_SIZE
#endif
#define PLATFORM_ANY_PHYSICAL_ADDRESS 0xffffffffU

#ifdef HALO_WINDOW_TRANSLATED
/* the console's: reserves size bytes of address space, uncommitted (the
memory mapping calls commit them), and returns where; NULL if it cannot */
void *platform_xbox_window_reserve(unsigned int size);
/* a host pointer's Xbox address, unchecked */
#define PLATFORM_XBOX_OFFSET(pointer) \
	((unsigned long long)(unsigned int)((uintptr_t)(pointer) - xbox_address_space_base))
#elif defined(HALO_64BIT)
#define PLATFORM_XBOX_OFFSET(pointer) ((unsigned long long)(uintptr_t)(pointer) - XBOX_ADDRESS_SPACE_BASE)
#endif

/* Custom Edition maps (Halo PC's, version 609: cache_files_windows.c, CE
maps) are linked to a tag cache of their own, outside the Xbox window: their
tags at 0x40440000 and their structure BSPs at its top. The layer maps it
at start-up (xbox_memory.c): in the 64-bit build's Xbox address space, below
its heap (xbox_heap.c); in a 32-bit build, at that host address (on
Android, in the range the host reserved for it: halo_android_abi.h). Nonzero
once it is mapped: a Custom Edition map is not opened without it
(cache_files_windows.c) */
#define PLATFORM_CE_TAG_CACHE_BASE 0x40440000U
#define PLATFORM_CE_TAG_CACHE_SIZE 0x01700000U
/* and right above it, up to the 64-bit build's heap (xbox_heap.c), room for
what the port makes of a map's models and level (their converted parts,
strips and buffers: ce_resources.c), which Halo PC kept outside its tag
cache: used once the room between a map's tags and its BSP runs out.
Mapped with the tag cache where the address space has room for it;
platform_ce_conversion_room is its size then, else 0. Never on a console,
or a build with the console's limits (halo_port_limits.h): the console's
memory has no room for it */
#include "halo_port_limits.h"
#if defined(HALO_PORT_CONSOLE_LIMITS) || defined(HALO_CONSOLE_LIMITS)
#define PLATFORM_CE_CONVERSION_ROOM_SIZE 0U
#else
#define PLATFORM_CE_CONVERSION_ROOM_SIZE 0x004c0000U
#endif
#ifdef HALO_CUSTOM_EDITION
extern int platform_ce_tag_cache_ready;
extern unsigned int platform_ce_conversion_room;
#endif

/* the host's page size, which protection works in (4 KB or more) */
extern unsigned int platform_host_page_size;

/* returns NULL on failure; physical_address places the block exactly */
void *platform_contiguous_alloc(unsigned long size, unsigned long alignment,
	unsigned long physical_address, DWORD protect);
void platform_contiguous_free(void *address);
BOOL platform_is_contiguous(const void *address);
#if defined(HALO_CONSOLE_GPU_RESOURCE_HOOKS) || defined(HALO_CONSOLE_NO_WRITE_WATCH)
/* the length of the contiguous block starting at address, or 0 (a console's
resource locks, d3d8_resources.c) */
unsigned long platform_contiguous_block_size(const void *address);
#endif
/* write guest memory like DMA does, ignoring its page protection */
void platform_contiguous_write(void *destination, const void *source, size_t size);
/* whether a physical address is in a vertex buffer the game made as dynamic
(D3DUSAGE_DYNAMIC: rewritten each frame; d3d8_resources.c) */
BOOL d3d8_dynamic_vertex_data(unsigned long address);
#ifdef HALO_WINDOW_REBASE
/* A physical address is an offset into the window, but the game also hands
these the window's addresses, as the data was linked or as they are where
the window is, which on the Xbox setting bit 31 made the same. The three are
told apart as on the Xbox: an offset is less than the window's size, and
every address in the window is at least that, because the window starts on
a whole number of its size; xbox_pointer then moves a linked address and
leaves one already moved. */
#define PLATFORM_PHYSICAL_TO_VIRTUAL(physical) \
	((unsigned long)(physical) < PLATFORM_CONTIGUOUS_SIZE ? \
		(void *)(PLATFORM_CONTIGUOUS_BASE + (unsigned long)(physical)) : xbox_pointer(physical))
#define PLATFORM_VIRTUAL_TO_PHYSICAL(address) \
	((unsigned long)xbox_pointer(address) - PLATFORM_CONTIGUOUS_BASE)
/* an address in the window, in the terms PLATFORM_CONTIGUOUS_BASE is in */
#define PLATFORM_WINDOW_ADDRESS(pointer) ((unsigned long)(pointer))
#else
#define PLATFORM_PHYSICAL_TO_VIRTUAL(physical) xbox_pointer((unsigned long)(physical) | PLATFORM_CONTIGUOUS_BASE)
#define PLATFORM_VIRTUAL_TO_PHYSICAL(address) ((unsigned long)XBOX_ADDRESS(address) & ~PLATFORM_CONTIGUOUS_BASE)
/* an address in the window, in the terms PLATFORM_CONTIGUOUS_BASE is in */
#define PLATFORM_WINDOW_ADDRESS(pointer) ((unsigned long)XBOX_ADDRESS(pointer))
#endif

/* ---------- the game's heap (xbox_heap.c), in the Xbox address space */

void *xbox_heap_allocate(size_t size, BOOL zero);
void xbox_heap_free(void *pointer);
size_t xbox_heap_capacity(void *pointer);
#ifdef HALO_WINDOW_TRANSLATED
/* a console whose heap is a part of its window: who gives a block when the
heap is full, before the game is halted (xbox_heap.c). take: size bytes,
16-byte aligned, inside the window, or NULL; owns: whether a block is one
of its own (asked at every free, so without a lock); size: a block's
bytes; give: the block back */
struct xbox_heap_lender
{
	void *(*take)(size_t size);
	int (*owns)(void const *pointer);
	size_t (*size)(void *pointer);
	void (*give)(void *pointer);
};
void xbox_heap_set_lender(struct xbox_heap_lender const *lender);
#endif

/* debug.fixed_step (xbox_kernel.c): whether the performance counter moves a
thirtieth of a second at each frame presented, and the present that moves
it (d3d8_gl.c) */
int platform_fixed_step(void);
void platform_fixed_step_frame(void);

/* ---------- guest memory write tracking (memory_watch.c)

Pages of the contiguous window that the renderer has cached (textures) are
write-protected; the first write marks them written and unprotects them.
Page generations let a cache entry tell whether any of its pages changed
since it was built. Tracking works in host pages; ranges are given as Xbox
addresses. */

void memory_watch_initialize(void);
void memory_watch_protect(unsigned long address, unsigned long size);
/* newest write generation of any page in the range */
unsigned long memory_watch_generation(unsigned long address, unsigned long size);
/* changes whenever any page's generation does: while it stays the same, so
do all generations */
unsigned long memory_watch_serial(void);
/* call before the host itself (read(), the kernel) writes into the range */
void memory_watch_prepare_write(void *address, unsigned long size);
/* the range was remapped or reprotected: treat it as written and unwatched */
void memory_watch_forget(void *address, unsigned long size);

/* ---------- time */

/* the platform layer's own, for the port's code (the Win32 calls the game
makes, Sleep and QueryPerformanceCounter, are its imitation of the Xbox's):
the calling thread waits milliseconds; a monotonic clock in microseconds,
which debug.fixed_step doesn't hold (xbox_kernel.c) */
void platform_sleep_ms(unsigned long milliseconds);
unsigned long long platform_microseconds(void);

/* sleep until a CLOCK_MONOTONIC deadline (clock_nanosleep with
TIMER_ABSTIME, which macOS lacks) */
static inline void platform_sleep_until(const struct timespec *deadline)
{
#ifndef __APPLE__
	clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, deadline, NULL);
#else
	for (;;)
	{
		struct timespec now, remaining;

		clock_gettime(CLOCK_MONOTONIC, &now);
		remaining.tv_sec = deadline->tv_sec - now.tv_sec;
		remaining.tv_nsec = deadline->tv_nsec - now.tv_nsec;
		if (remaining.tv_nsec < 0)
		{
			remaining.tv_nsec += 1000000000L;
			remaining.tv_sec--;
		}
		if (remaining.tv_sec < 0)
			return;
		if (nanosleep(&remaining, NULL) == 0)
			return;
	}
#endif
}

/* 100 ns intervals since 1601-01-01, as FILETIME uses */
void platform_unix_time_to_filetime(unsigned long seconds, unsigned long nanoseconds, FILETIME *file_time);
void platform_filetime_to_unix_time(const FILETIME *file_time, unsigned long *seconds, unsigned long *nanoseconds);

#endif
