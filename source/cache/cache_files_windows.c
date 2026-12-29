/*
CACHE_FILES_WINDOWS.C

symbols in this file:
001ABD40 0050:
	_cache_files_dispose (0000)
001ABD90 01a0:
	_cached_map_issue_async_request (0000)
001ABF30 0030:
	_cached_map_block_on_async_request (0000)
001ABF60 0040:
	_cache_request_get (0000)
001ABFA0 0060:
	_cache_request_next_free_index (0000)
001AC000 0080:
	_cache_requests_flush (0000)
001AC080 0010:
	_cache_files_precache_set_priority (0000)
001AC090 0010:
	_cache_files_precache_in_progress (0000)
001AC0A0 0030:
	_cache_files_precache_is_copying_map (0000)
001AC0D0 0030:
	_cache_files_precache_map_queue_end (0000)
001AC100 0040:
	_cached_map_file_get (0000)
001AC140 0040:
	_cached_map_file_invalidate (0000)
001AC180 0040:
	_cached_map_file_get_handle (0000)
001AC1C0 0050:
	_cached_map_file_get_size (0000)
001AC210 0020:
	_cached_map_file_get_path (0000)
001AC230 0010:
	_cache_file_windows_thread_wake (0000)
001AC240 0090:
	_cache_file_read_io_completion_routine@12 (0000)
001AC2D0 0070:
	_cache_file_blocking_io_completion_routine@12 (0000)
001AC340 0020:
	_cache_file_get_map_path (0000)
001AC360 0010:
	_IDirect3DVertexBuffer8_IsBusy@4 (0000)
001AC370 0010:
	_IDirect3DVertexBuffer8_BlockUntilNotBusy@4 (0000)
001AC380 0010:
	_IDirect3DVertexBuffer8_Register@8 (0000)
001AC390 0010:
	_IDirect3DIndexBuffer8_IsBusy@4 (0000)
001AC3A0 0010:
	_IDirect3DIndexBuffer8_BlockUntilNotBusy@4 (0000)
001AC3B0 0020:
	_cache_file_close (0000)
001AC3D0 0150:
	_cache_file_read (0000)
001AC520 0050:
	_cache_file_promote_read (0000)
001AC570 0090:
	_cache_file_read_header_from_dvd (0000)
001AC600 0020:
	_cached_map_issue_async_read (0000)
001AC620 0020:
	_cached_map_issue_async_write (0000)
001AC640 0060:
	_cache_file_block_until_not_busy (0000)
001AC6A0 0060:
	_tags_header_register_vertex_and_index_buffers (0000)
001AC700 00b0:
	_tags_header_deregister_vertex_and_index_buffers (0000)
001AC7B0 0070:
	_structure_bsp_header_register_vertex_buffers (0000)
001AC820 0070:
	_structure_bsp_header_deregister_vertex_buffers (0000)
001AC890 0060:
	_cached_map_files_delete (0000)
001AC8F0 00f0:
	_cache_files_verify_language (0000)
001AC9E0 00b0:
	_cache_files_precache_map_status (0000)
001ACA90 0070:
	_cached_map_file_set_modification_date (0000)
001ACB00 0190:
	_cached_map_file_read_header (0000)
001ACC90 0060:
	_cached_map_files_find_map (0000)
001ACCF0 0190:
	_cached_map_files_find_free_map (0000)
001ACE80 0130:
	_cache_file_windows_thread_proc (0000)
001ACFB0 0120:
	_cache_file_open (0000)
001AD0D0 02f0:
	_cache_files_open_cache_files (0000)
001AD3C0 0030:
	_cache_files_precache_map_loaded (0000)
001AD3F0 0130:
	_cache_files_precache_map_begin (0000)
001AD520 0060:
	_cache_files_precache_map_end (0000)
001AD580 0080:
	_cache_file_windows_thread_create (0000)
001AD600 0060:
	_cache_files_initialize (0000)
002A71F8 002d:
	??_C@_0CN@LGGFIMDL@cache_file_globals?4open_map_file@ (0000)
002A7228 002b:
	??_C@_0CL@CIGLGOJJ@c?3?2halo?2SOURCE?2cache?2cache_files@ (0000)
002A7254 0020:
	??_C@_0CA@OGKEMPOH@Read?1WriteFileEx?$CI?$CJ?5returned?5?$CD?$CFd?$AA@ (0000)
002A7274 0013:
	??_C@_0BD@PLJFCFLH@completion_routine?$AA@ (0000)
002A7288 0010:
	??_C@_0BA@LMKACIBF@completion_flag?$AA@ (0000)
002A7298 000b:
	??_C@_0L@GFMJGGB@overlapped?$AA@ (0000)
002A72A4 001b:
	??_C@_0BL@LMFIEMFC@file?$CB?$DNINVALID_HANDLE_VALUE?$AA@ (0000)
002A72C0 0017:
	??_C@_0BH@MFHBKAIA@async_request_function?$AA@ (0000)
002A72D8 0046:
	??_C@_0EG@KCENDOIE@request_index?$DO?$DN0?5?$CG?$CG?5request_inde@ (0000)
002A7320 002d:
	??_C@_0CN@BGBLHKIB@cache_file_globals?4open_map_file@ (0000)
002A7350 0024:
	??_C@_0CE@EPABAAJM@cache_file_globals?4copy_in_progr@ (0000)
002A7374 003f:
	??_C@_0DP@INCJNNMP@map_file_index?$DO?$DN0?5?$CG?$CG?5map_file_in@ (0000)
002A73B4 0011:
	??_C@_0BB@JJFBACKB@z?3?2cache?$CF03d?4map?$AA@ (0000)
002A73C8 0024:
	??_C@_0CE@EPGEPEPL@finished_request?9?$DOoverlapped?4hEv@ (0000)
002A73EC 002a:
	??_C@_0CK@GKGPAPGO@bytes_transferred?$DN?$DNfinished_requ@ (0000)
002A7418 001a:
	??_C@_0BK@GBNCJMGM@error_code?$DN?$DNERROR_SUCCESS?$AA@ (0000)
002A7434 0013:
	??_C@_0BD@BDBACLGP@overlapped?9?$DOhEvent?$AA@ (0000)
002A7448 0009:
	??_C@_08DCOLLFMA@?$CFs?$CFs?4map?$AA@ (0000)
002A7454 000a:
	??_C@_09GPIOEEJE@offset?$DO?$DN0?$AA@ (0000)
002A7460 001a:
	??_C@_0BK@OLOIOEMB@completion_flag_reference?$AA@ (0000)
002A747C 002c:
	??_C@_0CM@KBEGNHBI@?$CBIDirect3DIndexBuffer8_IsBusy?$CIin@ (0000)
002A74A8 002e:
	??_C@_0CO@CGLHMLAM@?$CBIDirect3DVertexBuffer8_IsBusy?$CIv@ (0000)
002A74D8 0015:
	??_C@_0BF@COEFPJKL@z?3?2last_language?4dat?$AA@ (0000)
002A74F0 002b:
	??_C@_0CL@NILOOFC@couldn?8t?5read?5header?5from?5cache?5@ (0000)
002A751C 003c:
	??_C@_0DM@LINBCMFH@cache_file_globals?4open_map_file@ (0000)
002A7558 0017:
	??_C@_0BH@BPIEKPLM@?$CBbest_request?9?$DOrunning?$AA@ (0000)
002A7570 0015:
	??_C@_0BF@DANPCANK@map_file_index?$CB?$DNNONE?$AA@ (0000)
002A7588 000e:
	??_C@_0O@OLMPCHGI@scenario_name?$AA@ (0000)
002A7598 002d:
	??_C@_0CN@LAKIIMED@couldn?8t?5open?5or?5create?5new?5cach@ (0000)
002A75C8 0026:
	??_C@_0CG@BLEGAMFF@setup?5for?5new?5cache?5file?5failed?5@ (0000)
002A75F0 0014:
	??_C@_0BE@KLDNFNMA@full?5path?5name?5?8?$CFs?8?$AA@ (0000)
002A7604 0022:
	??_C@_0CC@PCGPBKMC@couldn?8t?5find?5map?5?8?$CFs?8?5on?5the?5DV@ (0000)
002A7628 0020:
	??_C@_0CA@GMOAPCML@starting?5precaching?5of?5map?5?8?$CFs?8?$AA@ (0000)
002A7648 001a:
	??_C@_0BK@MIGLNFOL@cache_file_globals?4thread?$AA@ (0000)
002A7664 001f:
	??_C@_0BP@DJCANAAM@cache_file_globals?4sleep_event?$AA@ (0000)
002A7684 001c:
	??_C@_0BM@POLGJDBF@cache_file_globals?4requests?$AA@ (0000)
004CDFF8 307c:
	_cache_file_globals (0000)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "cache/cache_files.h"
#include "cache/cache_files_decompress_windows.h"
#include "cache/texture_cache.h"
#include "bink/bink_playback.h" /* port: bink_playback_stop_for_texture_cache */
#include "interface/ui_widget.h"
#include "interface/missing_maps_screen.h" /* port: a console with no ui.map */
#ifdef HALO_CUSTOM_EDITION
#include "main/console.h"
#endif
/* port: the map families' names and files (port/linux/game/map_families.c):
a pack's Xbox maps, <file>@<pack>, are read from maps_<pack> */
#include "halo_map_families.h"
#include "halo_join_reasons.h"
#include "shadowrun_mode.h" /* port: an alias's file, shadowrun_mode_map_file */
#include "tag_files/files.h"
#include "tag_files/tag_files.h"
#include "scenario/scenario_definitions.h"
#include "rasterizer/rasterizer.h"
#include "mcc_cache.h" /* independent MCC reads and namespace */

#include <xtl.h>

/* ---------- constants */

enum
{
	MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS = 512,
	NUMBER_OF_CACHED_MAP_FILES = 6,
	CACHE_FILE_SECTOR_SIZE = 512,
	MAXIMUM_CACHE_FILES = 20,
	CACHE_FILE_THREAD_STACK_SIZE = 0x4000,

	SOLO_CACHE_FILE_MAXIMUM_SIZE = 0x11600000,
	MAIN_MENU_CACHE_FILE_MAXIMUM_SIZE = 0x02300000,
	MULTIPLAYER_CACHE_FILE_MAXIMUM_SIZE = 0x02F00000,
};

/* ---------- macros */

#define CACHE_FILE_BUILD_STRING "01.01.14.2342"

/* ---------- structures */

struct cache_file_tag_instance;

#ifdef HALO_64BIT
/* cache files hold arrays of Direct3D resource headers */
typedef char d3d_vertex_buffer_size_assert[sizeof(D3DVertexBuffer) == 0xC ? 1 : -1];
typedef char d3d_index_buffer_size_assert[sizeof(D3DIndexBuffer) == 0xC ? 1 : -1];
typedef char d3d_texture_size_assert[sizeof(D3DTexture) == 0x14 ? 1 : -1];

/* read from the cache file: Xbox addresses (as in cache_files.c) */
#endif
struct cache_file_tag_header
{
	XPTR(struct cache_file_tag_instance) tag_instances;
	long scenario_tag_index;
	unsigned long checksum;
	long tag_count;
	long vertex_buffer_count;
	XPTR(D3DVertexBuffer) vertex_buffers;
	long index_buffer_count;
	XPTR(D3DIndexBuffer) index_buffers;
	unsigned long signature;
};

struct cache_file_structure_bsp_header
{
	XPTR(void) base_address;
	long vertex_buffer_count;
	XPTR(D3DVertexBuffer) vertex_buffers;
	long lightmap_vertex_buffer_count;
	XPTR(D3DVertexBuffer) lightmap_vertex_buffers;
	unsigned long signature;
};

struct cache_file_header
{
	unsigned long header_signature;
	long version;
	long file_length;
	byte reservedC[4];
	long tag_data_offset;
	long tag_data_size;
	byte reserved18[8];
	char name[0x20];
	char build[0x20];
	short scenario_type;
	short pad62;
	unsigned long checksum;
	byte reserved68[0x794];
	unsigned long footer_signature;
};

struct cached_map_file
{
	HANDLE file;
	FILETIME last_modification_date;
	struct cache_file_header header;
};

struct cache_file_request
{
	OVERLAPPED overlapped;
	long size;
	void *buffer;
	boolean blocking;
	boolean pending;
	boolean running;
	byte pad1F;
};

/* port: (cached_map_issue_async_request) how long a request the system is
short of resources for is tried again before it fails */
#define CACHED_MAP_ISSUE_RETRY_MILLISECONDS 5000

typedef BOOL (WINAPI *cached_map_async_request_proc)(
	HANDLE file,
	void *buffer,
	unsigned long size,
	OVERLAPPED *overlapped,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine);

struct cache_file_runtime_globals
{
	struct cached_map_file cached_map_files[NUMBER_OF_CACHED_MAP_FILES];
	boolean copy_in_progress;
	byte reserved3049;
	short copying_to_map_file_index;
	char copying_to_map_file_name[32];
	short open_map_file_index;
	short blocking_request_index;
	HANDLE sleep_event;
	HANDLE thread;
	struct cache_file_request *requests;
};

typedef char verify_cache_file_header_size[
	sizeof(struct cache_file_header) == 0x800 ? 1 : -1];
#ifndef HALO_64BIT
typedef char verify_cached_map_file_size[
	sizeof(struct cached_map_file) == 0x80C ? 1 : -1];
typedef char verify_cached_map_file_name_offset[
	offsetof(
		struct cached_map_file,
		header.name) == 0x2C ? 1 : -1];
typedef char verify_cache_file_request_size[
	sizeof(struct cache_file_request) == 0x20 ? 1 : -1];
typedef char verify_cache_file_request_blocking_offset[
	offsetof(
		struct cache_file_request,
		blocking) == 0x1C ? 1 : -1];
typedef char verify_cache_file_request_pending_offset[
	offsetof(
		struct cache_file_request,
		pending) == 0x1D ? 1 : -1];
typedef char verify_cache_file_copy_in_progress_offset[
	offsetof(
		struct cache_file_runtime_globals,
		copy_in_progress) == 0x3048 ? 1 : -1];
typedef char verify_cache_file_copying_map_index_offset[
	offsetof(
		struct cache_file_runtime_globals,
		copying_to_map_file_index) == 0x304A ? 1 : -1];
typedef char verify_cache_file_copying_map_name_offset[
	offsetof(
		struct cache_file_runtime_globals,
		copying_to_map_file_name) == 0x304C ? 1 : -1];
typedef char verify_cache_file_open_map_index_offset[
	offsetof(
		struct cache_file_runtime_globals,
		open_map_file_index) == 0x306C ? 1 : -1];
typedef char verify_cache_file_requests_offset[
	offsetof(
		struct cache_file_runtime_globals,
		requests) == 0x3078 ? 1 : -1];

#endif
/* ---------- prototypes */

static void cache_file_get_map_path(
	const char *map_name,
	char *path);
static boolean cache_file_read_header_from_dvd(
	const char *map_name,
	struct cache_file_header *header);
static boolean cache_file_read_header_checked( /* port */
	const char *map_name,
	struct cache_file_header *header,
	boolean fatal);
static short cached_map_files_find_free_map(
	long file_length,
	short scenario_type);
static long cached_map_file_get_size(
	short map_file_index);
static HANDLE cached_map_file_get_handle(
	short map_file_index);

static void CALLBACK cache_file_blocking_io_completion_routine(
	unsigned long error_code,
	unsigned long bytes_transferred,
	OVERLAPPED *overlapped);
static boolean cached_map_issue_async_request(
	cached_map_async_request_proc async_request_function,
	HANDLE file,
	OVERLAPPED *overlapped,
	void *buffer,
	long size,
	long offset,
	volatile boolean *completion_flag,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine);
static boolean cached_map_issue_async_read(
	HANDLE file,
	OVERLAPPED *overlapped,
	void *buffer,
	long size,
	long offset,
	volatile boolean *completion_flag,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine);
static boolean cached_map_issue_async_write(
	HANDLE file,
	OVERLAPPED *overlapped,
	void *buffer,
	long size,
	long offset,
	volatile boolean *completion_flag,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine);
static boolean cached_map_block_on_async_request(
	boolean issued,
	volatile boolean const *completion_flag);
static void cached_map_file_get_path(
	short map_file_index,
	char *path);
static void cached_map_file_set_modification_date(
	short map_file_index);
static void cached_map_file_read_header(
	short map_file_index);
static boolean cached_map_file_write_blank_header(
	short map_file_index);
static void cached_map_file_name_family(
	short map_file_index,
	char const *map_name);
static void cached_map_files_delete(
	short map_file_index);
static void cache_files_verify_language(
	void);
static void cache_files_open_cache_files(
	void);
static void CALLBACK cache_file_read_io_completion_routine(
	unsigned long error_code,
	unsigned long bytes_transferred,
	OVERLAPPED *overlapped);
static void cache_file_windows_thread_proc(
	void);
static void cache_file_windows_thread_create(
	void);
static struct cache_file_request *cache_request_get(
	short request_index);
static short cache_request_next_free_index(
	void);
static void cache_file_windows_thread_wake(
	void);
static void cache_requests_flush(
	void);
static struct cached_map_file *cached_map_file_get(
	short map_file_index);
static void cached_map_file_invalidate(
	short map_file_index);
static short cached_map_files_find_map(
	const char *map_name);

/* ---------- globals */

static struct cache_file_runtime_globals cache_file_globals;

#if defined(HALO_ARK) || defined(HALO_HALO2)
#include "ark_direct.h" /* port: Halo 2 mode's or Project Ark's levels made as they load */
#endif
#ifdef ARK_DIRECT_LEVELS
/* port: a Project Ark level (Halo 3's) is made in memory as it loads, from
the player's own map read in place (port/linux/game/ark_mode.c): its slot holds the
header the mode made, and no file of it - nothing is copied into the slot's
cache file, nor read from it. Its reads are the mode's (the level's virtual
file); its tags are made into the tag cache (cache_files.c) */
static boolean direct_slots[NUMBER_OF_CACHED_MAP_FILES];
/* (a precache that took a direct level: over at once, nothing copied) */
static boolean direct_precache;

/* the slot no longer holds a direct level (another map is copied into it) */
static void direct_slot_release(
	short map_file_index)
{
	if (map_file_index < 0 || map_file_index >= NUMBER_OF_CACHED_MAP_FILES || !direct_slots[map_file_index])
		return;
	ark_direct_unload(cached_map_file_get(map_file_index)->header.name);
	direct_slots[map_file_index] = FALSE;
	memset(&cached_map_file_get(map_file_index)->header, 0, sizeof(struct cache_file_header));
}
#endif

#ifdef HALO_CUSTOM_EDITION
/* port: the maps past the Xbox's (halo_map_families.h): Halo PC's Custom
Edition maps (version 609), played as <name>@ce, HaloMD's (Halo PC
retail's version 7), played as <name>@md, and Halo PC retail's own maps
(version 7), played as <name>@pc, each found in its family's folders
(port/linux/game/map_families.c). Such a map is read where it is, not
copied into one of the Xbox's cache slots and decompressed (it is not
compressed): it has a slot of its own, after theirs, which every read goes
through as theirs do (cache_files.c loads its tags into its own tag cache,
platform.h) */
#include "halo_map_families.h"
#ifdef HALO_CE_MCC_MAPS
#include "content_map_header.h" /* port: the cache versions */
#endif
#include "spv3_mode.h" /* port: port/linux/game/spv3_mode.c */
#include "opensauce_maps.h" /* port: port/linux/game/opensauce_maps.c */
#ifdef HALO_CONSOLE_LOAD_TIMING
#include "map_load_timing.h" /* port: port/console/game/map_load_timing.c */
#endif

#define CE_MAP_FILE_INDEX NUMBER_OF_CACHED_MAP_FILES

static struct cached_map_file ce_map_file;
static char ce_map_name[64];
/* the file of the map the game has open in that slot (cache_file_open), kept
open until it closes: a host checks the map it will play before it loads it
(ce_map_open), which takes the slot from the menus' map. When that game never
starts, the menus' map is still the one loaded, and its reads stay in its own
file (an OpenSauce mod's menus are a map of the slot too: SPV3's ui.yelo) */
static HANDLE ce_loaded_map_file;
/* and its version: a check of another map (ce_map_open) sets
ce_map_cache_version to that map's while it reads it, then back to this
while the map loaded is still the one in use */
static long ce_loaded_map_version;
/* each request's file, if not the map's: a Custom Edition map's resource
map, for its indexed tags' pixels and samples (port/linux/game/ce_resources.c) */
static HANDLE ce_request_files[MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS];
/* (a decoded sound's read, told when it finishes: ce_resources.c) */
static long ce_request_sound_reads[MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS];
HANDLE ce_resources_file_for_tag(long tag_index, long offset);
boolean ce_resources_sound_read(long tag_index, long *offset, long size, long *read);
void ce_resources_sound_read_finished(long read);
boolean ce_map_check(HANDLE file, char const *map_name, long file_length, long tag_data_offset,
	long tag_data_size);
boolean ce_map_check_stale(void);
long ce_map_header_file_length(long version, long file_length, long tag_data_offset, long tag_data_size,
	unsigned long file_size);
/* the map open's checksum as Halo PC computes it (port/linux/game/ce_map_checks.c) */
boolean ce_map_checked_crc32(unsigned long *crc);
void ce_map_checked_crc32_forget(void);
/* the version of the map checked or loaded (port/linux/game/ce_resources.c) */
extern long ce_map_cache_version;

/* ce_map_cache_version once a check is over: the loaded map's while one is
in use (ce_loaded_map_file), else the version of the map in the slot */
static void ce_map_version_restore(
	void)
{
	if (ce_loaded_map_file)
		ce_map_cache_version = ce_loaded_map_version;
	else if (ce_map_file.file)
		ce_map_cache_version = ce_map_file.header.version;
}
/* the last map refused (ce_map_check), its size and checksum */
static char ce_refused_map_name[64];
static unsigned long ce_refused_map_size;
static unsigned long ce_refused_map_checksum;
/* the last map whose header's length was read as its file's (ce_map_open),
said once */
static char ce_lengthened_map_name[64];
/* and what the game tells the player about it (ce_map_check's message) */
static char ce_refused_map_message[320];
char const *ce_map_refusal_message(void);
boolean ce_map_refusal_retry(void);
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
/* a 64 MB console's: its tag cache the Xbox's (port/xbox's xbox_ce_files.c),
a map opened unchecked, and one refused as it loaded */
extern int platform_ce_alias;
static boolean ce_map_unchecked;
static boolean ce_map_refused_open;
#endif

static boolean ce_map_name_is(
	const char *map_name)
{
	/* (a pack's Xbox map, <file>@<pack>, is the Xbox loader's: not one of these.
	SPV3's menus are a Custom Edition map, maps_spv3\ui.yelo: spv3_mode.c; so
	are another OpenSauce mod's, maps_<pack>\ui.yelo: opensauce_maps.c) */
	return !map_family_is_xbox_format(map_family_parse(map_name, NULL, 0)) || spv3_mode_is_ui(map_name) ||
		opensauce_maps_pack_is_ui(map_name);
}

/* the map named <name>@ce, @md or @pc opened in its slot (once): FALSE if
there is none, or it is not one, or it is refused (ce_map_check). The map
open before stays open until another is accepted */
static boolean ce_map_open(
	const char *map_name)
{
	char path[256], file_name[64];
	unsigned long bytes_read = 0;
	struct cache_file_header header;
	unsigned long file_size;
	HANDLE file;
	short family;

#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
	/* (one refused as it loaded: its slot let go of) */
	if (ce_map_refused_open && ce_map_file.file)
	{
		if (ce_map_file.file != ce_loaded_map_file)
			CloseHandle(ce_map_file.file);
		ce_map_file.file = NULL;
		ce_map_name[0] = 0;
	}
	ce_map_refused_open = FALSE;
#endif
	/* (the map open, unless a load found it changed since it was checked:
	then it is opened and checked again, port/linux/game/ce_map_checks.c) */
	if (ce_map_file.file && !_stricmp(ce_map_name, map_name) && !ce_map_check_stale() &&
		opensauce_maps_header_online_allows(map_name, &ce_map_file.header))
	{
		return TRUE;
	}
	if (strlen(map_name) >= sizeof(ce_map_name) - 1)
		return FALSE;
	/* (its tag cache, which the platform layer maps at start-up: xbox_memory.c) */
	{
		extern int platform_ce_tag_cache_ready;

		if (!platform_ce_tag_cache_ready)
		{
			error(_error_silent, "Custom Edition map %s: no tag cache for it", map_name);
			return FALSE;
		}
	}
	family = map_family_parse(map_name, file_name, sizeof(file_name));
	/* (SPV3's menus, or another OpenSauce mod's: its ui.yelo, read as a
	Custom Edition map) */
	if (spv3_mode_is_ui(map_name) || opensauce_maps_pack_is_ui(map_name))
	{
		family = _map_family_custom_edition;
		snprintf(file_name, sizeof(file_name), "ui");
	}
	if (!map_family_find(family, file_name, path, sizeof(path)))
	{
		/* (an MCC map is in the folder: said so, once, not "damaged") */
		if (map_family_find_mcc(family, file_name, path, sizeof(path)) && _stricmp(ce_refused_map_name, map_name))
		{
			error(_error_silent, "%s map %s refused: %s. %s", map_family_kind(family), map_name,
				MAP_REASON_MCC_UNSUPPORTED, path);
			console_warning("%s map %s: %s", map_family_kind(family), map_name, MAP_REASON_MCC_UNSUPPORTED);
			snprintf(ce_refused_map_message, sizeof(ce_refused_map_message), "%s.", MAP_REASON_MCC_UNSUPPORTED);
			memset(ce_refused_map_name, 0, sizeof(ce_refused_map_name));
			strncpy(ce_refused_map_name, map_name, sizeof(ce_refused_map_name) - 1);
			ce_refused_map_size = 0;
			ce_refused_map_checksum = 0;
		}
		return FALSE;
	}
	/* (Custom Edition's resource maps, which every such map reads: without
	them, or with Halo PC's own in their place, it is refused before it is
	read, saying what it needs, and asked again the next time, since the
	player may have added them since: map_family_resources_ready logs each
	place it looked) */
	if (!map_family_resources_ready(ce_refused_map_message, sizeof(ce_refused_map_message)))
	{
		error(_error_silent, "%s map %s refused: Custom Edition's resource maps are missing or not Custom Edition's",
			map_family_kind(family), map_name);
		console_warning("%s map %s: %s", map_family_kind(family), map_name, MAP_REASON_CE_RESOURCES);
		memset(ce_refused_map_name, 0, sizeof(ce_refused_map_name));
		strncpy(ce_refused_map_name, map_name, sizeof(ce_refused_map_name) - 1);
		ce_refused_map_size = 0;
		ce_refused_map_checksum = 0;
		return FALSE;
	}
	file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	memset(&header, 0, sizeof(header));
	file_size = GetFileSize(file, NULL);
	if (!ReadFile(file, &header, sizeof(header), &bytes_read, NULL))
		bytes_read = 0;
#ifdef HALO_CE_MCC_MAPS
	/* (an MCC map among Halo PC's, cache version 13: read as Halo PC's from
	here, its tags moved from where it links them and its BSPs' vertices
	read from their own block as it loads: map_families.c, ce_bsp.c) */
	if (bytes_read == sizeof(header) && family == _map_family_halo_pc && header.version == CONTENT_MAP_VERSION_MCC)
		header.version = CONTENT_MAP_VERSION_HALO_PC;
#endif
	/* (a map built by Invader may give its length as 0, which Halo PC's
	engine did not read: beavercreek_rev_beta's; the file's own then, which
	every offset in it is checked against: ce_map_check) */
	if (bytes_read == sizeof(header) && !header.file_length && file_size <= 0x7fffffff)
		header.file_length = (long)file_size;
	/* (one whose header gives a length short of where its tag data ends,
	within the file, as a mod tool that grew the file left it: the file's
	own then too, as Halo PC's engine read it, said once. The checks that
	follow are the usual ones, against that length) */
	if (bytes_read == sizeof(header) && file_size != INVALID_FILE_SIZE)
	{
		long file_length = ce_map_header_file_length(header.version, header.file_length, header.tag_data_offset,
			header.tag_data_size, file_size);

		if (file_length != header.file_length)
		{
			if (_stricmp(ce_lengthened_map_name, map_name))
			{
				error(_error_silent, "%s map %s: its header gives its length as %ld bytes, but its tag data ends "
					"at %ld; read as the file's %ld bytes", map_family_kind(family), map_name, header.file_length,
					header.tag_data_offset + header.tag_data_size, file_length);
				memset(ce_lengthened_map_name, 0, sizeof(ce_lengthened_map_name));
				strncpy(ce_lengthened_map_name, map_name, sizeof(ce_lengthened_map_name) - 1);
			}
			header.file_length = file_length;
		}
	}
	/* (a map refused already, unchanged: refused again, quietly) */
	if (!_stricmp(ce_refused_map_name, map_name) && ce_refused_map_size == file_size &&
		ce_refused_map_checksum == header.checksum)
	{
		CloseHandle(file);
		return FALSE;
	}
	/* (its family's version, as it was when it was found: map_family_find) */
	if (bytes_read != sizeof(header) || !cache_file_header_verify(&header, path, FALSE) ||
		header.version != map_family_cache_version(family))
	{
		error(_error_silent, "%s map %s refused: %s is not a cache file of this version",
			map_family_kind(family), map_name, path);
		console_warning("%s map %s refused: not a cache file of this version", map_family_kind(family), map_name);
		snprintf(ce_refused_map_message, sizeof(ce_refused_map_message),
			"The %s map %.63s can't be played: it isn't a map this game can read.", map_family_kind(family), file_name);
	}
	/* every offset, count and size in it that the port reads checked, before
	it has a slot (port/linux/game/ce_map_checks.c). A 64 MB console checks it
	as it loads instead (ce_map_check_deferred): its tag cache is the Xbox's,
	which the menus' map is in until then */
	else if ((ce_map_cache_version = header.version,
#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
		(platform_ce_alias && (ce_map_unchecked = TRUE) && (ce_map_checked_crc32_forget(), TRUE)) ||
#endif
		ce_map_check(file, map_name, header.file_length, header.tag_data_offset, header.tag_data_size)))
	{
		if (ce_map_file.file && ce_map_file.file != ce_loaded_map_file)
			CloseHandle(ce_map_file.file);
		ce_refused_map_name[0] = 0;
		ce_map_file.file = file;
		ce_map_file.header = header;
		memset(ce_map_name, 0, sizeof(ce_map_name));
		strncpy(ce_map_name, map_name, sizeof(ce_map_name) - 1);
		error(_error_silent, "%s map %s: %s, build %.32s", map_family_kind(family), map_name, path,
			ce_map_file.header.build);
		/* (its checksum as Halo PC computes it, against the one its header
		gives, which a map tool can set to anything: said when they differ.
		HaloMD's maps mostly give none, 0. The header's is still the one sent
		and compared online) */
		{
			unsigned long crc;

			if (ce_map_checked_crc32(&crc) && ce_map_file.header.checksum &&
				crc != (unsigned long)(unsigned int)ce_map_file.header.checksum)
			{
				error(_error_silent, "%s map %s: its checksum is %08lx; its header says %08lx",
					map_family_kind(family), map_name, crc, (unsigned long)(unsigned int)ce_map_file.header.checksum);
			}
		}
		/* (SPV3's ui: whether it is its own file, spv3_mode.c) */
		spv3_mode_note_map_opened(map_name, path);
		/* (a map still in use, until this one loads: cache_file_open) */
		ce_map_version_restore();
		return TRUE;
	}
	/* (one to ask about again, an OpenSauce map whose host's file is not
	known yet: not kept as refused, ce_map_checks.c) */
	if (ce_map_refusal_retry())
	{
		ce_map_version_restore();
		CloseHandle(file);
		return FALSE;
	}
	/* (the map open before stays open, and its version the one loaded) */
	ce_map_version_restore();
	if (!ce_map_file.file)
	{
		strncpy(ce_refused_map_message, ce_map_refusal_message(), sizeof(ce_refused_map_message) - 1);
		ce_refused_map_message[sizeof(ce_refused_map_message) - 1] = 0;
	}
	memset(ce_refused_map_name, 0, sizeof(ce_refused_map_name));
	strncpy(ce_refused_map_name, map_name, sizeof(ce_refused_map_name) - 1);
	ce_refused_map_size = file_size;
	ce_refused_map_checksum = header.checksum;
	CloseHandle(file);
	return FALSE;
}

#ifdef HALO_CONSOLE_CE_SHARED_TAG_CACHE
/* the map open in its slot checked, if it was opened unchecked (a 64 MB
console: above), as it loads (cache_files.c, its tag cache made the Xbox's):
FALSE, and the map refused as ce_map_open refuses one, if it is refused */
boolean ce_map_check_deferred(
	void)
{
	struct cache_file_header const *header = &ce_map_file.header;

	if (!ce_map_unchecked || !ce_map_file.file)
		return TRUE;
	ce_map_unchecked = FALSE;
	ce_map_cache_version = header->version;
	if (ce_map_check(ce_map_file.file, ce_map_name, header->file_length, header->tag_data_offset,
		header->tag_data_size))
	{
		return TRUE;
	}
	strncpy(ce_refused_map_message, ce_map_refusal_message(), sizeof(ce_refused_map_message) - 1);
	ce_refused_map_message[sizeof(ce_refused_map_message) - 1] = 0;
	memset(ce_refused_map_name, 0, sizeof(ce_refused_map_name));
	strncpy(ce_refused_map_name, ce_map_name, sizeof(ce_refused_map_name) - 1);
	ce_refused_map_size = GetFileSize(ce_map_file.file, NULL);
	ce_refused_map_checksum = header->checksum;
	/* (closed once the load lets go of it: cache_file_close, then the next open) */
	ce_map_refused_open = TRUE;
	return FALSE;
}
#endif

/* the map open in that slot, or NULL: its own sounds' samples are read
from it as its tags load (port/linux/game/ce_resources.c) */
HANDLE cache_files_ce_map_file(
	void)
{
	if (cache_file_globals.open_map_file_index == CE_MAP_FILE_INDEX && ce_loaded_map_file)
		return ce_loaded_map_file;
	return ce_map_file.file && ce_map_file.file != INVALID_HANDLE_VALUE ? ce_map_file.file : NULL;
}

/* port: whether a Custom Edition, HaloMD or Halo PC map (<name>@ce, ...) is
there and not refused, opened as loading it would (ce_map_open); TRUE for
any other map. The dedicated server asks before it plays one: a map refused
as it loads stops on the damaged disc error (port/linux/host/dedicated.c) */
boolean cache_files_map_can_open(
	const char *map_name)
{
	char const *name = tag_name_strip_path(map_name);

	return !ce_map_name_is(name) || ce_map_open(name);
}
#endif

/* ---------- public code */

void tags_header_register_vertex_and_index_buffers(
	struct cache_file_tag_header *header)
{
	/* port: a long, as the buffers' counts are (a short wrapped on a count
	past 0x7FFF, and the loop never ended) */
	long index;

	for (index = 0; index < header->vertex_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DVertexBuffer *vertex_buffer = &XBOX_POINTER(D3DVertexBuffer, header->vertex_buffers)[index];
#else
		D3DVertexBuffer *vertex_buffer = &header->vertex_buffers[index];
#endif

		vertex_buffer->Common = D3DCOMMON_TYPE_VERTEXBUFFER | 1;
		IDirect3DVertexBuffer8_Register(vertex_buffer, NULL);
	}

	for (index = 0; index < header->index_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DIndexBuffer *index_buffer = &XBOX_POINTER(D3DIndexBuffer, header->index_buffers)[index];
#else
		D3DIndexBuffer *index_buffer = &header->index_buffers[index];
#endif

		index_buffer->Common = D3DCOMMON_TYPE_INDEXBUFFER | 1;
	}

	return;
}

#ifdef HALO_HALO2
/* (port, Halo 3 mode: cache_files.c's halo_tags_header_register_buffers) a
tag header's vertex and index buffers from first, count of them, registered
again - a Halo 3 mission's part's models' buffers, written over those of the
part before (Project Ark's h3_level_parts.inc) */
void halo_tags_header_register_buffers_in(
	struct cache_file_tag_header *header,
	long first,
	long count)
{
	long index;

	if (!header || first < 0 || count <= 0)
		return;
	for (index = first; index < first + count && index < header->vertex_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DVertexBuffer *vertex_buffer = &XBOX_POINTER(D3DVertexBuffer, header->vertex_buffers)[index];
#else
		D3DVertexBuffer *vertex_buffer = &header->vertex_buffers[index];
#endif

		vertex_buffer->Common = D3DCOMMON_TYPE_VERTEXBUFFER | 1;
		IDirect3DVertexBuffer8_Register(vertex_buffer, NULL);
	}
	for (index = first; index < first + count && index < header->index_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		XBOX_POINTER(D3DIndexBuffer, header->index_buffers)[index].Common = D3DCOMMON_TYPE_INDEXBUFFER | 1;
#else
		header->index_buffers[index].Common = D3DCOMMON_TYPE_INDEXBUFFER | 1;
#endif
	}
}
#endif

void tags_header_deregister_vertex_and_index_buffers(
	struct cache_file_tag_header *header)
{
	/* port: a long, as the buffers' counts are (a short wrapped on a count
	past 0x7FFF, and the loop never ended) */
	long index;

	for (index = 0; index < header->vertex_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DVertexBuffer *vertex_buffer = &XBOX_POINTER(D3DVertexBuffer, header->vertex_buffers)[index];
#else
		D3DVertexBuffer *vertex_buffer = &header->vertex_buffers[index];
#endif

		IDirect3DVertexBuffer8_BlockUntilNotBusy(vertex_buffer);
		match_assert(
			"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
			523,
			!IDirect3DVertexBuffer8_IsBusy(vertex_buffer));
	}

	for (index = 0; index < header->index_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DIndexBuffer *index_buffer = &XBOX_POINTER(D3DIndexBuffer, header->index_buffers)[index];
#else
		D3DIndexBuffer *index_buffer = &header->index_buffers[index];
#endif

		IDirect3DIndexBuffer8_BlockUntilNotBusy(index_buffer);
		match_assert(
			"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
			536,
			!IDirect3DIndexBuffer8_IsBusy(index_buffer));
	}

	return;
}

void structure_bsp_header_register_vertex_buffers(
	struct cache_file_structure_bsp_header *header)
{
	/* port: a long, as the buffers' counts are (a short wrapped on a count
	past 0x7FFF, and the loop never ended) */
	long index;

	for (index = 0; index < header->vertex_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DVertexBuffer *vertex_buffer = &XBOX_POINTER(D3DVertexBuffer, header->vertex_buffers)[index];
#else
		D3DVertexBuffer *vertex_buffer = &header->vertex_buffers[index];
#endif

		vertex_buffer->Common = D3DCOMMON_TYPE_VERTEXBUFFER | 1;
		IDirect3DVertexBuffer8_Register(vertex_buffer, NULL);
	}

	for (index = 0; index < header->lightmap_vertex_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DVertexBuffer *vertex_buffer = &XBOX_POINTER(D3DVertexBuffer, header->lightmap_vertex_buffers)[index];
#else
		D3DVertexBuffer *vertex_buffer = &header->lightmap_vertex_buffers[index];
#endif

		vertex_buffer->Common = D3DCOMMON_TYPE_VERTEXBUFFER | 1;
		IDirect3DVertexBuffer8_Register(vertex_buffer, NULL);
	}

	return;
}

void structure_bsp_header_deregister_vertex_buffers(
	struct cache_file_structure_bsp_header *header)
{
	/* port: a long, as the buffers' counts are (a short wrapped on a count
	past 0x7FFF, and the loop never ended) */
	long index;

	rasterizer_globals.current_lock_operation = _rasterizer_lock_bsp_switch;

	for (index = 0; index < header->vertex_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DVertexBuffer *vertex_buffer = &XBOX_POINTER(D3DVertexBuffer, header->vertex_buffers)[index];
#else
		D3DVertexBuffer *vertex_buffer = &header->vertex_buffers[index];
#endif

		IDirect3DVertexBuffer8_BlockUntilNotBusy(vertex_buffer);
	}

	for (index = 0; index < header->lightmap_vertex_buffer_count; index++)
	{
#ifdef HALO_ADDRESS_TRANSLATED
		D3DVertexBuffer *vertex_buffer = &XBOX_POINTER(D3DVertexBuffer, header->lightmap_vertex_buffers)[index];
#else
		D3DVertexBuffer *vertex_buffer = &header->lightmap_vertex_buffers[index];
#endif

		IDirect3DVertexBuffer8_BlockUntilNotBusy(vertex_buffer);
	}

	rasterizer_globals.current_lock_operation = _rasterizer_lock_none;

	return;
}

void cache_files_dispose(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		207,
		cache_file_globals.open_map_file_index==NONE);
	match_free(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		209,
		cache_file_globals.requests);

	return;
}

void cache_files_precache_set_priority(
	boolean blocking)
{
	cache_copy_set_priority(blocking);

	return;
}

boolean cache_files_precache_in_progress(
	void)
{
	return cache_file_globals.copy_in_progress;
}

boolean cache_files_precache_is_copying_map(
	const char *map_name)
{
	if (cache_file_globals.copying_to_map_file_index != NONE &&
		strcmp(
			cache_file_globals.copying_to_map_file_name,
			tag_name_strip_path(map_name)) == 0)
	{
		return TRUE;
	}

	return FALSE;
}

boolean cache_files_precache_map_loaded(
	const char *map_name)
{
	if (mcc_level_name(map_name))
		return mcc_cache_available(map_name);
	return cached_map_files_find_map(tag_name_strip_path(map_name)) != NONE;
}

/* (the port's, port/linux/src/sdl_platform.c) */
void platform_log(char const *format, ...);

/* port: the damaged disc error for a map that could not be read; for a
Custom Edition map that was refused (ce_map_open), its reason in its place */
void cache_files_display_map_error(
	const char *map_name)
{
#ifdef HALO_CUSTOM_EDITION
	char const *name = tag_name_strip_path(map_name);

	if (ce_map_name_is(name) && !_stricmp(ce_refused_map_name, name) && ce_refused_map_message[0])
	{
		wchar_t text[NUMBEROF(ce_refused_map_message)];
		short index;

		platform_log("%s", ce_refused_map_message);
		for (index = 0; ce_refused_map_message[index] && index < NUMBEROF(text) - 1; index++)
			text[index] = (wchar_t)(unsigned char)ce_refused_map_message[index];
		text[index] = 0;
		display_error_damaged_media_text(text);
		return;
	}
#endif
	display_error_damaged_media();

	return;
}

/* port: whether a map can be loaded: in the cache already (a Custom Edition
map opened and not refused: cached_map_files_find_map), or one the precache
would copy. A map named at the console (map_name), in init.txt or by another
machine is asked about before the game it would end is left: the Xbox's
precache took a map it could not find for a damaged disc and stopped the game
for good (display_error_damaged_media, main_loop_of_death). Why a map is
refused goes to debug.txt. An MCC level is left to its own checks
(mcc_cache_require, #1149). Based on work by goatbutt and the OpenH1 team. */
boolean cache_files_map_loadable(
	const char *map_name,
	char *reason,
	long reason_size)
{
	const char *cache_map_name;
	struct cache_file_header header;
	char header_file[64];

	if (reason && reason_size > 0)
		reason[0] = 0;
	if (!map_name || !map_name[0])
	{
		error(_error_silent, "no map named");
		return FALSE;
	}
#ifdef HALO_HALO2
	/* (Halo 2 or Halo 3 mode: that game's maps and Halo's own ui map, its
	menus' level, alone, as a dedicated server in the mode takes; a Halo 1
	map named at the console or in init.txt would play with the mode's hooks
	on: halo2_mode.c) */
	if (halo2_mode_refuses_map(map_name, reason, reason_size))
		return FALSE;
#endif
	if (mcc_level_name(map_name))
		return TRUE;
	if (cache_files_precache_map_loaded(map_name))
		return TRUE;
	cache_map_name = tag_name_strip_path(map_name);
#ifdef HALO_CUSTOM_EDITION
	if (ce_map_name_is(cache_map_name))
	{
		/* (refused as it was opened: ce_map_open said why) */
		if (reason && reason_size > 0 && !_stricmp(ce_refused_map_name, cache_map_name) && ce_refused_map_message[0])
		{
			strncpy(reason, ce_refused_map_message, (size_t)reason_size - 1);
			reason[reason_size - 1] = 0;
		}
		error(_error_silent, "couldn't open map '%s' (%s)", cache_map_name, map_name);
		return FALSE;
	}
#endif
	if (!cache_map_name[0] || !cache_file_read_header_checked(cache_map_name, &header, FALSE))
	{
		error(_error_silent, "couldn't find map '%s' (%s), or it is no map this build runs", cache_map_name, map_name);
		return FALSE;
	}
	map_family_parse(cache_map_name, header_file, sizeof(header_file));
	/* (a map read from another's file, Shadowrun mode's carousel_r6: that
	file's name in its header) */
	shadowrun_mode_map_file(header_file, header_file, sizeof(header_file));
	if (_stricmp(header.name, header_file) != 0 || strlen(cache_map_name) >= sizeof(header.name))
	{
		error(_error_silent, "map '%s' names itself '%s' in its header: refused", cache_map_name, header.name);
		return FALSE;
	}
	if (cached_map_files_find_free_map(header.file_length, header.scenario_type) == NONE)
	{
		error(_error_silent, "no cache file can hold map '%s' (%08x bytes, type %d)",
			cache_map_name, header.file_length, header.scenario_type);
		return FALSE;
	}

	return TRUE;
}

boolean cache_files_precache_map_begin(
	const char *map_name,
	boolean copy_map)
{
	const char *cache_map_name = tag_name_strip_path(map_name);

	if (mcc_level_name(map_name))
		return mcc_cache_require(map_name, 0);
	if (!cache_files_precache_map_loaded(map_name))
	{
		struct cache_file_header header;
		char path[256];

		if (cache_file_read_header_from_dvd(cache_map_name, &header))
		{
			long buffer_size = cache_copy_buffer_size(copy_map);
			short map_file_index = cached_map_files_find_free_map(
				header.file_length,
				header.scenario_type);
			void *buffer;
			struct cached_map_file *map_file;

			/* port: the cache file slots are found by the name in their
			header (cached_map_files_find_map): a map file whose header names
			another map would be copied again each time it was asked for, for
			ever */
			/* (a pack's map, <file>@<pack>, names itself <file>: its slot is
			named <file>@<pack> once it is copied, cached_map_file_name_family) */
			char header_file[64];

			map_family_parse(cache_map_name, header_file, sizeof(header_file));
			shadowrun_mode_map_file(header_file, header_file, sizeof(header_file));
			if (_stricmp(header.name, header_file) != 0 || strlen(cache_map_name) >= sizeof(header.name))
			{
				error(_error_silent, "map '%s' names itself '%s' in its header: refused", cache_map_name, header.name);
				platform_log("map %s.map names itself '%s' in its header; a map's name must be its file's",
					cache_map_name, header.name);
				if (copy_map)
				{
					display_error_damaged_media();
				}

				return FALSE;
			}

			/* port: a map no cache file holds (of no type the cache files are
			for, or too big for its type's) is not precached; the texture
			cache's memory is taken only once one does */
			if (map_file_index == NONE)
			{
				error(_error_silent, "no cache file can hold map '%s' (%08x bytes, type %d)",
					cache_map_name, header.file_length, header.scenario_type);
				if (copy_map)
				{
					display_error_damaged_media();
				}

				return FALSE;
			}
#ifdef ARK_DIRECT_LEVELS
			/* (a Project Ark level: its header in the slot, nothing copied) */
			direct_slot_release(map_file_index);
			if (ark_direct_header(cache_map_name, &header))
			{
				SYSTEMTIME system_time;

				map_file = cached_map_file_get(map_file_index);
				memcpy(&map_file->header, &header, sizeof(struct cache_file_header));
				/* (named in memory as the game names it - <file>@halo3 for a
				menus' row - so that it is found by that name: its file is
				never written, cached_map_file_name_family) */
				if (strlen(cache_map_name) < sizeof(map_file->header.name))
				{
					memset(map_file->header.name, 0, sizeof(map_file->header.name));
					strncpy(map_file->header.name, cache_map_name, sizeof(map_file->header.name) - 1);
				}
				GetSystemTime(&system_time);
				SystemTimeToFileTime(&system_time, &map_file->last_modification_date);
				direct_slots[map_file_index] = TRUE;
				direct_precache = TRUE;
				cache_file_globals.copy_in_progress = TRUE;
				cache_file_globals.copying_to_map_file_index = map_file_index;
				strncpy(cache_file_globals.copying_to_map_file_name, cache_map_name,
					sizeof(cache_file_globals.copying_to_map_file_name) - 1);
				cache_file_globals.copying_to_map_file_name[sizeof(cache_file_globals.copying_to_map_file_name) - 1] = 0;
				platform_log("map cache: %s is a Project Ark level made as it loads (cache file %d: no file, no copy)",
					cache_map_name, (int)map_file_index);

				return TRUE;
			}
#endif
			/* port: the slot names no map on its drive until the copy is
			done. The copy writes the map's header last; one stopped before
			that (cache_files_precache_map_end, when another map is asked
			for) left the header of the map the slot held before over data
			partly overwritten, and that map was then found in the slot
			again (cached_map_file_read_header, cached_map_files_find_map)
			and its load failed as damaged */
			if (!cached_map_file_write_blank_header(map_file_index))
			{
				error(_error_silent, "cache file %d couldn't be cleared for map '%s': not copied",
					map_file_index, cache_map_name);
				if (copy_map)
				{
					display_error_damaged_media();
				}

				return FALSE;
			}
			/* port: one taker of the texture cache's memory at a time: a
			movie holding it (the intro, still playing as a game starts) is
			stopped first (bink_playback_stop_for_texture_cache) */
			if (bink_playback_stop_for_texture_cache())
				error(_error_silent, "map copy: stopped the movie that held the texture cache's memory");
			buffer = texture_cache_steal_memory(buffer_size);
			map_file = cached_map_file_get(map_file_index);

			memset(
				&map_file->header,
				0,
				sizeof(struct cache_file_header));
			cache_file_globals.copy_in_progress = TRUE;
			cache_file_globals.copying_to_map_file_index = map_file_index;
			strncpy(
				cache_file_globals.copying_to_map_file_name,
				cache_map_name,
				sizeof(cache_file_globals.copying_to_map_file_name) - 1);
			cache_file_globals.copying_to_map_file_name[
				sizeof(cache_file_globals.copying_to_map_file_name) - 1] = 0;
			cache_file_get_map_path(cache_map_name, path);
#ifdef HALO_SWITCH_CONSOLE
			/* port: (port/linux/src/xbox_files.c) a cache file about to be
			written over with a new map: the Switch, which keeps them in
			memory, lets the old one's go first */
			{
				extern void platform_file_discard(HANDLE handle);

				platform_file_discard(cached_map_file_get_handle(map_file_index));
			}
#endif
			error(_error_silent, "starting precaching of map '%s'", cache_map_name);
#ifdef HALO_CONSOLE_LOAD_TIMING
			map_load_timing_copy_begin(cache_map_name, map_file_index, header.file_length);
#endif
			cache_copy_begin(
				buffer,
				buffer_size,
				cached_map_file_get_handle(map_file_index),
				cached_map_file_get_size(map_file_index),
				path);
		}
		else
		{
			error(_error_silent, "couldn't find map '%s' on the DVD", cache_map_name);
			error(_error_silent, "full path name '%s'", map_name);
#ifdef HALO_CONSOLE_MISSING_MAPS_SCREEN
			/* port: no ui.map: the error screen is in it, so a console
			showed nothing (#1344); a plain screen of its own says so */
			if (!_stricmp(cache_map_name, "ui"))
				missing_maps_screen(map_name);
#endif
			if (copy_map)
			{
				cache_files_display_map_error(map_name);
			}

			return FALSE;
		}
	}

	return TRUE;
}

void cache_files_initialize(
	void)
{
	cache_file_globals.open_map_file_index = NONE;
	cache_file_globals.requests = match_malloc(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		187,
		MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS * sizeof(struct cache_file_request));
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		188,
		cache_file_globals.requests);
	cache_file_windows_thread_create();
	cache_files_verify_language();
	cache_files_open_cache_files();
	cache_copy_initialize();

	return;
}

void cache_files_precache_map_end(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1031,
		cache_file_globals.copy_in_progress);
	/* port: with no copy, there is no slot to finish: its index is NONE,
	and its header read from no file was #1149's hang */
	if (!cache_file_globals.copy_in_progress)
	{
		error(_error_silent, "cache file: no map was being precached; nothing to finish");
		return;
	}
#ifdef ARK_DIRECT_LEVELS
	/* (a direct level's: nothing was copied, its header is the slot's) */
	if (direct_precache)
	{
		direct_precache = FALSE;
		cache_file_globals.copy_in_progress = FALSE;
		cache_file_globals.copying_to_map_file_index = NONE;
		return;
	}
#endif
	cache_copy_end();
	texture_cache_return_memory();
	cached_map_file_set_modification_date(cache_file_globals.copying_to_map_file_index);
	cached_map_file_read_header(cache_file_globals.copying_to_map_file_index);
	cached_map_file_name_family(cache_file_globals.copying_to_map_file_index,
		cache_file_globals.copying_to_map_file_name);
	cache_file_globals.copy_in_progress = FALSE;
	cache_file_globals.copying_to_map_file_index = NONE;

	return;
}

#ifdef HALO_CONSOLE_CACHE_FILES_BY_USE
/* port: a map loaded from the cache file it is in has the file's date set to
now, as a copy into it does (cached_map_file_set_modification_date): the
cache file a new map is copied over is the one of its kind used longest ago
(cached_map_files_find_free_map), so a map played again and again is not
copied again after two others. Kept on the drive with the file's time. Which
file is taken is all that changes */
void cache_files_precache_map_used(
	const char *map_name)
{
	const char *cache_map_name = tag_name_strip_path(map_name);
	short map_file_index;

	if (mcc_level_name(map_name) || !cache_map_name[0])
		return;
	/* (the Xbox's cache files only, by name, as cached_map_files_find_map
	finds them, without its Custom Edition map's open) */
	for (map_file_index = 0; map_file_index < NUMBER_OF_CACHED_MAP_FILES; map_file_index++)
	{
		struct cached_map_file *map_file = cached_map_file_get(map_file_index);

		if (map_file->file != INVALID_HANDLE_VALUE && map_file->file != NULL &&
			map_file->header.name[0] && _stricmp(cache_map_name, map_file->header.name) == 0)
		{
			cached_map_file_set_modification_date(map_file_index);
			break;
		}
	}

	return;
}
#endif

/* port: a copy that failed, ended with its slot holding no map (its header
cleared), so that what the copy wrote is never taken for the map: a refused
map's (game_precache_new_map_refusable), where the Xbox stopped for good */
void cache_files_precache_map_abandon(
	void)
{
	short map_file_index = cache_file_globals.copying_to_map_file_index;

	if (!cache_file_globals.copy_in_progress)
		return;
	cache_files_precache_map_end();
	if (map_file_index != NONE)
	{
		struct cached_map_file *map_file = cached_map_file_get(map_file_index);

#ifdef ARK_DIRECT_LEVELS
		direct_slot_release(map_file_index);
#endif
		memset(&map_file->header, 0, sizeof(struct cache_file_header));
		memset(&map_file->last_modification_date, 0, sizeof(FILETIME));
	}

	return;
}

void cache_files_precache_map_queue_end(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1022,
		cache_file_globals.copy_in_progress);
#ifdef ARK_DIRECT_LEVELS
	if (direct_precache)
		return;
#endif
	cache_copy_queue_end();

	return;
}

void cache_file_promote_read(
	short request_index)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		614,
		request_index>=0 && request_index<MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS);
	cache_file_globals.requests[request_index].blocking = TRUE;

	return;
}

void cache_file_block_until_not_busy(
	void)
{
	boolean busy;
	short request_index;

	do
	{
		SleepEx(0, TRUE);
		busy = FALSE;
		for (request_index = 0;
			request_index < MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS;
			request_index++)
		{
			match_assert(
				"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
				614,
				request_index>=0 && request_index<MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS);
			if (cache_file_globals.requests[request_index].pending)
			{
				busy = TRUE;
			}
		}
	}
	while (busy);

	return;
}

void cache_file_close(
	void)
{
	if (cache_file_globals.open_map_file_index != NONE)
	{
		cache_requests_flush();
		cache_file_globals.open_map_file_index = NONE;
	}
#ifdef HALO_CUSTOM_EDITION
	/* port: (ce_loaded_map_file) the map's file let go of, unless it is
	still the one in the slot */
	if (ce_loaded_map_file && ce_loaded_map_file != ce_map_file.file)
		CloseHandle(ce_loaded_map_file);
	ce_loaded_map_file = NULL;
#endif

	return;
}

#ifdef ARK_DIRECT_LEVELS
/* (port, cache_files.c) whether the open map is a Project Ark level made as
it loads: its tags are made, not read */
boolean cache_file_open_is_direct(
	void)
{
	return cache_file_globals.open_map_file_index >= 0 &&
		cache_file_globals.open_map_file_index < NUMBER_OF_CACHED_MAP_FILES &&
		direct_slots[cache_file_globals.open_map_file_index];
}

/* (port, cache_files.c) the open direct level's header, made whole by its
make: its slot's too */
void cache_file_open_direct_header_set(
	struct cache_file_header const *header)
{
	if (cache_file_open_is_direct())
		memcpy(&cached_map_file_get(cache_file_globals.open_map_file_index)->header, header,
			sizeof(struct cache_file_header));
}
#endif

boolean cache_file_open(
	const char *scenario_name,
	struct cache_file_header *header)
{
	short map_file_index = cached_map_files_find_map(scenario_name);

	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		220,
		scenario_name);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		221,
		header);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		223,
		cache_file_globals.open_map_file_index==NONE);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		224,
		map_file_index!=NONE);
	/* port: a map in no cache file is not opened (its index would be
	NONE's, before the cache files) */
	if (map_file_index == NONE)
	{
		error(_error_silent, "the map '%s' is in no cache file", scenario_name);

		return FALSE;
	}
	memset(
		cache_file_globals.requests,
		0,
		MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS * sizeof(struct cache_file_request));
	cache_file_globals.open_map_file_index = map_file_index;
#ifdef HALO_CUSTOM_EDITION
	/* port: (ce_loaded_map_file) */
	if (ce_loaded_map_file && ce_loaded_map_file != ce_map_file.file)
		CloseHandle(ce_loaded_map_file);
	ce_loaded_map_file = map_file_index == CE_MAP_FILE_INDEX ? ce_map_file.file : NULL;
	if (ce_loaded_map_file)
		ce_map_cache_version = ce_loaded_map_version = ce_map_file.header.version;
#endif
	memcpy(
		header,
		&cached_map_file_get(map_file_index)->header,
		sizeof(struct cache_file_header));

	return TRUE;
}

#ifdef HALO_CONSOLE_TICK_OVERLAP
/* port: one request at a time, with a tick beside the render
(port/linux/include/tick_overlap.h): the tick's sounds' reads and the
render's textures' share the requests */
static short cache_file_read_one(
	long tag_index,
	long offset,
	long size,
	void *buffer,
	boolean *completion_flag_reference,
	boolean blocking);

short cache_file_read(
	long tag_index,
	long offset,
	long size,
	void *buffer,
	boolean *completion_flag_reference,
	boolean blocking)
{
	static RTL_CRITICAL_SECTION lock;
	static boolean lock_made;
	short result;

	/* (made at the first read, the first map's loading, before the tick
	thread runs beside anything) */
	if (!lock_made)
	{
		InitializeCriticalSection(&lock);
		lock_made = TRUE;
	}
	EnterCriticalSection(&lock);
	result = cache_file_read_one(tag_index, offset, size, buffer, completion_flag_reference, blocking);
	LeaveCriticalSection(&lock);
	return result;
}

static short cache_file_read_one(
#else
short cache_file_read(
#endif
	long tag_index,
	long offset,
	long size,
	void *buffer,
	boolean *completion_flag_reference,
	boolean blocking)
{
	short request_index;
	struct cache_file_request *request;

	/* port: an MCC map's reads are served at once, with no request of the
	cache thread's (which could all be another map's still): a request index
	that names none in flight */
	if (mcc_cache_tags_loaded())
	{
		*completion_flag_reference = mcc_cache_read(tag_index, offset, size, buffer) ? TRUE :
			(boolean)_cache_file_read_failed;
		return 0;
	}
#ifndef HALO_CONSOLE_NO_FORGE
	/* port: Forge's AI characters' pixels and samples, kept from the
	campaign map they came from (port/linux/game/forge_ai_tags.c), served at
	once as an MCC map's are */
	{
		extern boolean forge_ai_tags_read(long tag_index, long offset, long size, void *buffer, boolean *read);
		boolean read;

		if (forge_ai_tags_read(tag_index, offset, size, buffer, &read))
		{
			*completion_flag_reference = read ? TRUE : (boolean)_cache_file_read_failed;
			return 0;
		}
	}
#endif
#ifdef HALO_HALO2
	/* port: a Halo 2 mode level's bitmap left in the player's textures.dat,
	or made full size on demand: served at once, as an MCC map's reads are
	(port/linux/game/halo2_mode.c) */
	{
		boolean read;

		if (halo2_mode_bitmap_read(tag_index, offset, size, buffer, &read))
		{
			*completion_flag_reference = read ? TRUE : (boolean)_cache_file_read_failed;
			return 0;
		}
	}
#endif
	request_index = cache_request_next_free_index();
	request = cache_request_get(request_index);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		269,
		cache_file_globals.open_map_file_index!=NONE);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		272,
		buffer);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		273,
		completion_flag_reference);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		276,
		offset>=0);
	/* port: the offset and size are the map's (a texture's or sound's,
	which nothing checks): a negative one is no read, failed at once (a
	negative size read the file to its end over what follows the buffer) */
	if (offset < 0 || size < 0)
	{
		error(_error_silent, "cache file read of %08x bytes at %08x refused", size, offset);
		*completion_flag_reference = _cache_file_read_failed;

		return NONE;
	}
	if (size & (CACHE_FILE_SECTOR_SIZE - 1)
#ifdef HALO_CUSTOM_EDITION
		/* (a Custom Edition map is read as it is, to its end, not in the
		Xbox's whole sectors) */
		&& cache_file_globals.open_map_file_index != CE_MAP_FILE_INDEX
#endif
		)
	{
		size = (size | (CACHE_FILE_SECTOR_SIZE - 1)) + 1;
	}
#ifdef HALO_CUSTOM_EDITION
	/* port: a decoded sound's samples read at their place in the decoded
	sounds' file, decoded into it first if they are not there
	(ce_resources.c); one that cannot be is a failed read */
	ce_request_sound_reads[request_index] = NONE;
	if (cache_file_globals.open_map_file_index == CE_MAP_FILE_INDEX &&
		!ce_resources_sound_read(tag_index, &offset, size, &ce_request_sound_reads[request_index]))
	{
		*completion_flag_reference = _cache_file_read_failed;

		return NONE;
	}
#endif
	*completion_flag_reference = FALSE;
#ifdef HALO_CUSTOM_EDITION
	ce_request_files[request_index] = cache_file_globals.open_map_file_index == CE_MAP_FILE_INDEX
		? ce_resources_file_for_tag(tag_index, offset) : NULL;
#endif
	memset(
		&request->overlapped,
		0,
		sizeof(OVERLAPPED));
	request->overlapped.hEvent = (HANDLE)completion_flag_reference;
	request->size = size;
	request->overlapped.OffsetHigh = 0;
	request->overlapped.Offset = offset;
	request->buffer = buffer;
	request->pending = TRUE;
	request->blocking = blocking;
	request->running = FALSE;
	cache_file_windows_thread_wake();
	/* (the original Xbox's own kernel has no fixed step) */
#if !defined(HALO_CONSOLE_NO_DRAW_HASH) && !defined(HALO_XBOX_CONSOLE)
	/* port: debug.fixed_step (the draw hash's repeatable runs,
	tools/draw_hash.py and tools/safety_net.py): every read is done before
	it returns, as from a disc that takes no time. A texture the game asks
	for without waiting is otherwise drawn from the frame its read happened
	to finish by, which depends on how busy the machine is: two runs of one
	build drew a few early ticks differently (a10's first ticks left out
	the draws of a texture still loading) */
	{
		extern int platform_fixed_step(void);

		if (platform_fixed_step())
		{
			request->blocking = TRUE;
			while (!*(volatile boolean *)completion_flag_reference)
				SwitchToThread();
			CACHE_FILE_READ_SEEN();
		}
	}
#endif

	return request_index;
}

short cache_files_precache_map_status(
	real *progress)
{
	short status = _cached_map_file_failed;

	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		984,
		cache_file_globals.copy_in_progress);
#ifdef ARK_DIRECT_LEVELS
	if (direct_precache)
	{
		if (progress)
			*progress = 1.0f;
		return _cached_map_file_success;
	}
#endif
	switch (cache_copy_get_status(progress))
	{
		case _cache_copy_bad_file_failure:
		case _cache_copy_read_failure:
			status = _cached_map_file_failed;
			break;

		case _cache_copy_write_failure:
			cached_map_file_invalidate(cache_file_globals.copying_to_map_file_index);
			status = _cached_map_file_failed;
			break;

		case _cache_copy_in_progress:
			status = _cached_map_file_in_progress;
			break;

		case _cache_copy_finished:
			status = _cached_map_file_success;
			break;

		default:
			match_vassert("c:\\halo\\SOURCE\\cache\\cache_files_windows.c", 1013, FALSE, NULL);
			break;
	}

	return status;
}

/* ---------- private code */

#ifdef HALO_CONSOLE_CACHE_SCREEN
/* port: a new cache file made long a little at a time, with a screen between
(halo_console_features.h): on the Steam Link's FAT32 one long step is a minute
of zeros written with nothing shown */
void console_cache_screen(unsigned long long done, unsigned long long total);
void console_cache_screen_done(void);

static unsigned long long cache_screen_done;
static unsigned long long cache_screen_total;
static boolean cache_screen_shown = FALSE;

static void cache_screen_extend(
	HANDLE file,
	long size)
{
	const long step = 0x200000;
	long length;

	for (length = step; length < size; length += step)
	{
		if (SetFilePointer(file, length, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
			!SetEndOfFile(file))
		{
			break;
		}
		cache_screen_shown = TRUE;
		console_cache_screen(cache_screen_done + (unsigned long long)length, cache_screen_total);
	}
	return;
}
#endif

static void cached_map_files_delete(
	short map_file_index)
{
	char path[256];

	while (++map_file_index < MAXIMUM_CACHE_FILES)
	{
		cached_map_file_get_path(map_file_index, path);
		DeleteFileA(path);
	}

	SetLastError(ERROR_SUCCESS);

	return;
}

static void cache_files_verify_language(
	void)
{
	struct file_reference reference;
	long file_language;
	long language = XGetLanguage();
	long last_language = NONE;

	if (file_reference_create_from_path(&reference, "z:\\last_language.dat", FALSE))
	{
		if (file_open(&reference, FLAG(_permission_read_bit)))
		{
			if (file_read(&reference, sizeof(long), &file_language))
			{
				last_language = file_language;
			}
			file_close(&reference);
		}
	}

	if (last_language != language)
	{
		short map_file_index;

		for (map_file_index = NONE;
			map_file_index < NUMBER_OF_CACHED_MAP_FILES;
			map_file_index++)
		{
			cached_map_files_delete(map_file_index);
		}
	}

	if (file_reference_create_from_path(&reference, "z:\\last_language.dat", FALSE))
	{
		if (file_create(&reference))
		{
			if (file_open(&reference, FLAG(_permission_write_bit)))
			{
				file_write(&reference, sizeof(long), &language);
				file_close(&reference);
			}
		}
	}

	return;
}

#ifdef HALO_CONSOLE_WAIT_POLL
/* port: the steps of making a cache file, in the console's log (where a
console stopped, and in what) */
#define CACHE_FILE_TRACE(...) console_trace(__VA_ARGS__)
#else
#define CACHE_FILE_TRACE(...) ((void)0)
#endif

#ifdef HALO_XBOX_CONSOLE
static boolean cached_map_file_current(
	struct cached_map_file *map_file,
	const char *cache_map_name);
#endif

static void cache_files_open_cache_files(
	void)
{
	struct cache_file_header blank_header;
	struct cache_file_header dvd_header;
	char path[256];
	OVERLAPPED overlapped;
	boolean deleted_stale_cache_files = FALSE;
	volatile boolean completion_flag;
	boolean valid;
	short map_file_index;

	cached_map_files_delete(NUMBER_OF_CACHED_MAP_FILES);
#ifdef HALO_CONSOLE_CACHE_SCREEN
	for (map_file_index = 0;
		map_file_index < NUMBER_OF_CACHED_MAP_FILES;
		map_file_index++)
	{
		cache_screen_total += (unsigned long long)cached_map_file_get_size(map_file_index);
	}
#endif
	for (map_file_index = 0;
		map_file_index < NUMBER_OF_CACHED_MAP_FILES;
		map_file_index++)
	{
		struct cached_map_file *map_file = cached_map_file_get(map_file_index);
		long size;
		HANDLE file;

		valid = FALSE;
		cached_map_file_get_path(map_file_index, path);
		size = cached_map_file_get_size(map_file_index);
		CACHE_FILE_TRACE("cache file %d: CreateFile %s", map_file_index, path);
		file = CreateFileA(
			path,
			GENERIC_READ | GENERIC_WRITE,
			0,
			NULL,
			OPEN_ALWAYS,
			FILE_FLAG_NO_BUFFERING | FILE_FLAG_OVERLAPPED,
			NULL);
		if (file != INVALID_HANDLE_VALUE)
		{
			CACHE_FILE_TRACE("cache file %d: created or opened, length %lu, wanted %ld", map_file_index,
				GetFileSize(file, NULL), size);
			if (GetLastError() == ERROR_ALREADY_EXISTS &&
				GetFileSize(file, NULL) == (unsigned long)size)
			{
				valid = TRUE;
			}
			else
			{
				if (!deleted_stale_cache_files)
				{
					cached_map_files_delete(map_file_index);
					deleted_stale_cache_files = TRUE;
				}

				completion_flag = FALSE;
				CACHE_FILE_TRACE("cache file %d: header write issued", map_file_index);
				completion_flag = cached_map_block_on_async_request(
					cached_map_issue_async_write(
						file,
						&overlapped,
						&blank_header,
						sizeof(struct cache_file_header),
						0,
						&completion_flag,
						cache_file_blocking_io_completion_routine),
					&completion_flag);
				CACHE_FILE_TRACE("cache file %d: header write done (%d)", map_file_index, (int)completion_flag);
#ifdef HALO_CONSOLE_CACHE_SCREEN
				if (completion_flag)
				{
					cache_screen_extend(file, size);
				}
#endif
				if (completion_flag &&
					SetFilePointer(file, size, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
					(CACHE_FILE_TRACE("cache file %d: SetEndOfFile", map_file_index), SetEndOfFile(file)))
				{
					CACHE_FILE_TRACE("cache file %d: SetEndOfFile done", map_file_index);
					valid = TRUE;
				}
				else
				{
					valid = FALSE;
					match_vassert(
						"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
						811,
						FALSE,
						csprintf(temporary, "setup for new cache file failed (#%d)", GetLastError()));
				}
			}
		}
		else
		{
			match_vassert(
				"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
				823,
				FALSE,
				csprintf(temporary, "couldn't open or create new cache file (#%d)", GetLastError()));
		}

		if (!valid && file != INVALID_HANDLE_VALUE)
		{
			CloseHandle(file);
			file = INVALID_HANDLE_VALUE;
		}

		map_file->file = file;
#ifdef HALO_CONSOLE_CACHE_SCREEN
		cache_screen_done += (unsigned long long)size;
#endif
		if (valid)
		{
#ifdef HALO_64BIT
			char *cache_map_name;
#else
			char *cache_map_name = cached_map_file_get(map_file_index)->header.name;
#endif

			CACHE_FILE_TRACE("cache file %d: header read issued", map_file_index);
			cached_map_file_read_header(map_file_index);
			CACHE_FILE_TRACE("cache file %d: header read done", map_file_index);
#ifdef HALO_64BIT
			cache_map_name = map_file->header.name;
#endif
#ifdef HALO_XBOX_CONSOLE
			/* (the native builds keep a copied map whatever build made it;
			the checksum below still has to match the original's) */
			if (strcmp(map_file->header.build, CACHE_FILE_BUILD_STRING) != 0)
			{
				valid = FALSE;
			}
#endif
			if (cache_file_read_header_from_dvd(cache_map_name, &dvd_header) &&
				map_file->header.checksum == dvd_header.checksum &&
				valid)
			{
#ifdef HALO_XBOX_CONSOLE
				if (cached_map_file_current(map_file, cache_map_name))
#endif
				{
					continue;
				}
			}
		}

		memset(
			&map_file->header,
			0,
			sizeof(struct cache_file_header));
	}

#ifdef HALO_CONSOLE_CACHE_SCREEN
	if (cache_screen_shown)
	{
		console_cache_screen_done();
	}
#endif

	return;
}

#ifdef HALO_XBOX_CONSOLE
/* port: a cache file is kept only if it is a copy of the map in D:\maps as
it is now: a cache left by another build or mod (same name and header) is
told by the map having been written after the cache, or by it being shorter
than its header says. Said once a map in debug.txt. */
static boolean cached_map_file_current(
	struct cached_map_file *map_file,
	const char *cache_map_name)
{
	char path[256];
	HANDLE file;
	boolean current = TRUE;

	cache_file_get_map_path(cache_map_name, path);
	file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file != INVALID_HANDLE_VALUE)
	{
		FILETIME written;
		unsigned long size = GetFileSize(file, NULL);

		if (size == INVALID_FILE_SIZE || size < (unsigned long)map_file->header.file_length)
		{
			current = FALSE;
		}
		else if (GetFileTime(file, NULL, NULL, &written) &&
			CompareFileTime(&written, &map_file->last_modification_date) > 0)
		{
			current = FALSE;
		}
		CloseHandle(file);
		if (!current)
			error(_error_silent, "cached map '%s' is not a copy of the map in D:\\maps now: copied again",
				cache_map_name);
	}

	return current;
}
#endif

static void CALLBACK cache_file_read_io_completion_routine(
	unsigned long error_code,
	unsigned long bytes_transferred,
	OVERLAPPED *overlapped)
{
	struct cache_file_request *finished_request = (struct cache_file_request *)overlapped;

	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1387,
		error_code==ERROR_SUCCESS);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1388,
		bytes_transferred==finished_request->size);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1389,
		finished_request->overlapped.hEvent);
	/* port: a read that failed or came up short completes as failed: what
	waits on it stops waiting, and a caller that checks (the map's tags and
	bsps) sees it, instead of taking what is in its buffer for the map. The
	buffer's data is made visible to the game's thread first */
	CACHE_FILE_READ_PUBLISH();
	*(volatile boolean *)finished_request->overlapped.hEvent =
		error_code == ERROR_SUCCESS && bytes_transferred == (unsigned long)finished_request->size ?
			TRUE :
			_cache_file_read_failed;
#ifdef HALO_CUSTOM_EDITION
	{
		long *sound_read = &ce_request_sound_reads[finished_request - cache_request_get(0)];

		ce_resources_sound_read_finished(*sound_read);
		*sound_read = NONE;
	}
#endif
	finished_request->pending = FALSE;
	finished_request->running = FALSE;

	return;
}

static void cache_file_windows_thread_proc(
	void)
{
	while (TRUE)
	{
		while (WaitForSingleObjectEx(
			cache_file_globals.sleep_event,
			INFINITE,
			TRUE) == WAIT_IO_COMPLETION)
			;

		while (TRUE)
		{
			struct cache_file_request *best_request = NULL;
			short request_index;
			HANDLE file;

			for (request_index = 0;
				request_index < MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS;
				request_index++)
			{
				struct cache_file_request *request = cache_request_get(request_index);

#ifdef HALO_CONSOLE_READ_PRIORITY
				/* port: a read the game waits for first (cache_file_promote_read),
				then the lowest in the file. Retail kept the first pending read
				unless a later one was lower in the file and not waited for, so
				a texture the frame waited on sat behind every predicted read
				queued before it: on slow storage, megabytes of them at a level's
				start. Only the order of the reads changes (from Lord
				BirchWood's Vita port) */
				if (request->pending &&
					!request->running &&
					(!best_request ||
						(request->blocking && !best_request->blocking) ||
						(!request->blocking == !best_request->blocking &&
							request->overlapped.Offset < best_request->overlapped.Offset)))
				{
					best_request = request;
				}
#else
				if (request->pending &&
					!request->running &&
					(!best_request ||
						(best_request->blocking > request->blocking &&
						best_request->overlapped.Offset > request->overlapped.Offset)))
				{
					best_request = request;
				}
#endif
			}

			if (!best_request)
			{
				break;
			}

#ifdef ARK_DIRECT_LEVELS
			/* (a direct level's: from its virtual file, here, and done) */
			if (cache_file_globals.open_map_file_index >= 0 &&
				cache_file_globals.open_map_file_index < NUMBER_OF_CACHED_MAP_FILES &&
				direct_slots[cache_file_globals.open_map_file_index])
			{
				boolean read;

				best_request->running = TRUE;
				read = ark_direct_read((unsigned long)best_request->overlapped.Offset,
					(unsigned long)best_request->size, best_request->buffer);
				*(volatile boolean *)best_request->overlapped.hEvent = read ? TRUE : _cache_file_read_failed;
				best_request->running = FALSE;
				best_request->pending = FALSE;
				continue;
			}
#endif
			file = cached_map_file_get_handle(cache_file_globals.open_map_file_index);
#ifdef HALO_CUSTOM_EDITION
			/* (a Custom Edition map's indexed tag's pixels or samples: its
			resource map) */
			if (ce_request_files[best_request - cache_request_get(0)])
				file = ce_request_files[best_request - cache_request_get(0)];
#endif
			match_assert(
				"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
				1327,
				!best_request->running);
			best_request->running = TRUE;
#ifdef HALO_CONSOLE_LOAD_TIMING
			/* (the port's reads are done as they are issued: xbox_files.c's
			ReadFileEx) */
			{
				long long read_start = map_load_timing_now();
#endif
			/* port: a read that could not be issued completes as failed at
			once, as one that failed does, rather than leaving its request
			running with nothing to finish it */
			if (!cached_map_issue_async_read(
				file,
				&best_request->overlapped,
				best_request->buffer,
				best_request->size,
				best_request->overlapped.Offset,
				(volatile boolean *)best_request->overlapped.hEvent,
				cache_file_read_io_completion_routine))
			{
				cache_file_read_io_completion_routine((unsigned long)best_request->overlapped.Internal, 0,
					&best_request->overlapped);
			}
#ifdef HALO_CONSOLE_LOAD_TIMING
				map_load_timing_read((unsigned long)best_request->size, map_load_timing_now() - read_start,
					best_request->blocking);
			}
#endif
		}
	}

	return;
}

static void cache_file_windows_thread_create(
	void)
{
	cache_file_globals.sleep_event = CreateEventA(NULL, FALSE, FALSE, NULL);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1253,
		cache_file_globals.sleep_event);
	cache_file_globals.thread = CreateThread(
		NULL,
		CACHE_FILE_THREAD_STACK_SIZE,
		(LPTHREAD_START_ROUTINE)cache_file_windows_thread_proc,
		NULL,
		0,
		NULL);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1257,
		cache_file_globals.thread);

	return;
}

static void cache_file_get_map_path(
	const char *map_name,
	char *path)
{
	/* port: no more than the callers' paths hold (256; the name can be a
	host's, over the network). One that doesn't fit is no path (no file is
	found), not a cut one (another file could be). */
	enum
	{
		MAXIMUM_MAP_PATH_LENGTH = 256,
	};
	/* (a pack's map, <file>@<pack>, is maps_<pack>'s <file>.map: map_family_xbox_path) */
	if (!map_family_xbox_path(map_name, path, MAXIMUM_MAP_PATH_LENGTH))
	{
		error(_error_silent, "map path for '%.64s' is too long", map_name);
		path[0] = 0;
	}
#ifdef ARK_DIRECT_LEVELS
	/* (Project Ark: a map of the game it plays, prepared to be made as it
	loads: port/linux/game/ark_mode.c) */
	else
		ark_direct_map_path(map_name, path, MAXIMUM_MAP_PATH_LENGTH);
#endif

	return;
}

/* port: (with fatal FALSE, a file that is no cache file is refused without
its assertion: cache_files_map_loadable) */
static boolean cache_file_read_header_checked(
	const char *map_name,
	struct cache_file_header *header,
	boolean fatal)
{
	boolean result = FALSE;
	char path[256];
	HANDLE file;

	cache_file_get_map_path(map_name, path);
#ifdef ARK_DIRECT_LEVELS
	/* (a Project Ark level: its header made by the mode, read from no file) */
	if (ark_direct_header(map_name, header))
	{
		return TRUE;
	}
#endif
	file = CreateFileA(
		path,
		GENERIC_READ,
		FILE_SHARE_READ,
		NULL,
		OPEN_EXISTING,
		0,
		NULL);
	if (file != INVALID_HANDLE_VALUE)
	{
		unsigned long bytes_read;

		if (ReadFile(
			file,
			header,
			sizeof(struct cache_file_header),
			&bytes_read,
			NULL) &&
			bytes_read == sizeof(struct cache_file_header) &&
			cache_file_header_verify(header, path, fatal))
		{
			result = TRUE;
		}
		CloseHandle(file);
	}

	return result;
}

static boolean cache_file_read_header_from_dvd(
	const char *map_name,
	struct cache_file_header *header)
{
	return cache_file_read_header_checked(map_name, header, TRUE);
}

static short cached_map_files_find_free_map(
	long file_length,
	short scenario_type)
{
	short best_map_file_index = NONE;
	struct cached_map_file *best_map_file;
	short first_map_file_index;
	short last_map_file_index;
	short map_file_index;

	switch (scenario_type)
	{
		case _scenario_type_solo:
			first_map_file_index = 0;
			last_map_file_index = 1;
			break;

		case _scenario_type_multiplayer:
			first_map_file_index = 3;
			last_map_file_index = 5;
			break;

		case _scenario_type_main_menu:
			first_map_file_index = 2;
			last_map_file_index = 2;
			break;

		/* port: the type is the map's header's, and a release build's assertion
		goes on: a type no cache file is for finds none */
		default:
			match_vassert("c:\\halo\\SOURCE\\cache\\cache_files_windows.c", 1172, FALSE, NULL);
			return NONE;
	}

#ifdef HALO_CONSOLE_OVERSIZED_MAPS
find_in_range:
#endif
	for (map_file_index = first_map_file_index;
		map_file_index <= last_map_file_index;
		map_file_index++)
	{
		if (cache_file_globals.open_map_file_index != map_file_index)
		{
			struct cached_map_file *map_file = cached_map_file_get(map_file_index);

			/* port: a slot whose file was closed (a failed write,
			cached_map_file_invalidate) takes no copy until the next run */
			if (map_file->file != INVALID_HANDLE_VALUE && map_file->file != NULL &&
				cached_map_file_get_size(map_file_index) > file_length)
			{
				if (best_map_file_index == NONE ||
					cached_map_file_get_size(map_file_index) < cached_map_file_get_size(best_map_file_index) ||
					CompareFileTime(
						&best_map_file->last_modification_date,
						&map_file->last_modification_date) > 0)
				{
					best_map_file_index = map_file_index;
					best_map_file = map_file;
				}
			}
		}
	}

#ifdef HALO_CONSOLE_OVERSIZED_MAPS
	/* port: a map larger than its type's cache files (a map pack's
	multiplayer maps, past retail's 47 MB) is copied to a campaign map's,
	which hold 278 MB; the utility partition has no room for larger ones
	(the six take 732 MB of its 750). A retail map always fits its own */
	if (best_map_file_index == NONE && first_map_file_index != 0)
	{
		error(_error_silent, "map of %08x bytes is larger than its type's cache files (%08lx bytes): it takes a campaign map's",
			file_length, (unsigned long)cached_map_file_get_size(first_map_file_index));
		first_map_file_index = 0;
		last_map_file_index = 1;
		goto find_in_range;
	}
#endif

	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1200,
		/* port: or no slot can take the map */
		best_map_file_index == NONE || cache_file_globals.open_map_file_index!=best_map_file_index);

	return best_map_file_index;
}

static long cached_map_file_get_size(
	short map_file_index)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1232,
		map_file_index>=0 && map_file_index<NUMBER_OF_CACHED_MAP_FILES);
	if (map_file_index <= 1)
	{
		return SOLO_CACHE_FILE_MAXIMUM_SIZE;
	}

	return (map_file_index <= 2)
		? MAIN_MENU_CACHE_FILE_MAXIMUM_SIZE
		: MULTIPLAYER_CACHE_FILE_MAXIMUM_SIZE;
}

static HANDLE cached_map_file_get_handle(
	short map_file_index)
{
#ifdef HALO_CUSTOM_EDITION
	/* port: (ce_loaded_map_file) */
	if (map_file_index == CE_MAP_FILE_INDEX && ce_loaded_map_file)
		return ce_loaded_map_file;
#endif
	return cached_map_file_get(map_file_index)->file;
}

static void CALLBACK cache_file_blocking_io_completion_routine(
	unsigned long error_code,
	unsigned long bytes_transferred,
	OVERLAPPED *overlapped)
{
	CACHE_FILE_TRACE("cache file io completion: error %lu, %lu bytes", error_code, bytes_transferred);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1405,
		error_code==ERROR_SUCCESS);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1406,
		overlapped->hEvent);
	/* port: a request that failed completes as failed (not TRUE): what
	waits on it stops waiting and sees it (cached_map_block_on_async_request) */
	CACHE_FILE_READ_PUBLISH();
	*(volatile boolean *)overlapped->hEvent = error_code == ERROR_SUCCESS ? TRUE : (boolean)_cache_file_read_failed;

	return;
}

static boolean cached_map_issue_async_request(
	cached_map_async_request_proc async_request_function,
	HANDLE file,
	OVERLAPPED *overlapped,
	void *buffer,
	long size,
	long offset,
	volatile boolean *completion_flag,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		390,
		async_request_function);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		391,
		file!=INVALID_HANDLE_VALUE);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		392,
		overlapped);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		393,
		buffer);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		394,
		completion_flag);
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		395,
		completion_routine);
	memset(
		overlapped,
		0,
		sizeof(OVERLAPPED));
	overlapped->Offset = offset;
	overlapped->OffsetHigh = 0;
	overlapped->hEvent = (HANDLE)completion_flag;
	/* port: a request that can't be issued (a closed or bad file: #1149's
	missing MCC level once left a slot of none read here) fails instead of
	being tried for ever, and one the system is short of resources for is
	tried again for CACHED_MAP_ISSUE_RETRY_MILLISECONDS at most. The caller
	sees FALSE: nothing was issued, so no completion will come */
	{
#ifndef HALO_CONSOLE_IO_RETRY_FOREVER
		unsigned long first_try = GetTickCount();
#endif

		while (TRUE)
		{
			unsigned long error_code;

#ifdef HALO_CONSOLE_WAIT_POLL
			console_wait_poll();
#endif
			SleepEx(0, TRUE);
			SetLastError(ERROR_SUCCESS);
			if (async_request_function(
				file,
				buffer,
				size,
				overlapped,
				completion_routine))
			{
				break;
			}

			error_code = GetLastError();
			/* (the original Xbox tries a short one for as long as it takes:
			HALO_CONSOLE_IO_RETRY_FOREVER) */
			if (!(error_code==ERROR_NOT_ENOUGH_MEMORY || error_code==ERROR_NO_SYSTEM_RESOURCES ||
					error_code==ERROR_INVALID_USER_BUFFER)
#ifndef HALO_CONSOLE_IO_RETRY_FOREVER
				|| GetTickCount() - first_try >= CACHED_MAP_ISSUE_RETRY_MILLISECONDS
#endif
				)
			{
				error(_error_silent, "cache file: a %ld-byte request at %ld could not be issued (#%lu): failed",
					size, offset, error_code);
				overlapped->Internal = error_code ? error_code : ERROR_INVALID_HANDLE;
				return FALSE;
			}
			Sleep(1);
		}
	}

	return TRUE;
}

static boolean cached_map_issue_async_read(
	HANDLE file,
	OVERLAPPED *overlapped,
	void *buffer,
	long size,
	long offset,
	volatile boolean *completion_flag,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine)
{
	return cached_map_issue_async_request(
		ReadFileEx,
		file,
		overlapped,
		buffer,
		size,
		offset,
		completion_flag,
		completion_routine);
}

static boolean cached_map_issue_async_write(
	HANDLE file,
	OVERLAPPED *overlapped,
	void *buffer,
	long size,
	long offset,
	volatile boolean *completion_flag,
	LPOVERLAPPED_COMPLETION_ROUTINE completion_routine)
{
	return cached_map_issue_async_request(
		(cached_map_async_request_proc)WriteFileEx,
		file,
		overlapped,
		buffer,
		size,
		offset,
		completion_flag,
		completion_routine);
}

static boolean cached_map_block_on_async_request(
	boolean issued,
	volatile boolean const *completion_flag)
{
	boolean completed;

	/* (a request that could not be issued has nothing to wait for:
	cached_map_issue_async_request said so, and its flag was not set) */
	if (!issued)
		return FALSE;
	while (!*completion_flag)
	{
#ifdef HALO_CONSOLE_WAIT_POLL
		console_wait_poll();
#endif
		if (SleepEx(5000, TRUE) != WAIT_IO_COMPLETION)
		{
			break;
		}
	}
	completed = *completion_flag == TRUE;

	return completed;
}

static void cached_map_file_get_path(
	short map_file_index,
	char *path)
{
	sprintf(path, "z:\\cache%03d.map", map_file_index);

	return;
}

static void cached_map_file_set_modification_date(
	short map_file_index)
{
	struct cached_map_file *map_file = cached_map_file_get(map_file_index);
	SYSTEMTIME system_time;

	GetSystemTime(&system_time);
	SystemTimeToFileTime(&system_time, &map_file->last_modification_date);
	SetFileTime(map_file->file, &map_file->last_modification_date, NULL, NULL);

	return;
}

static void cached_map_file_read_header(
	short map_file_index)
{
	struct cached_map_file *map_file = cached_map_file_get(map_file_index);
	char path[256];
	OVERLAPPED overlapped;
	volatile boolean completion_flag;

	cached_map_file_get_path(map_file_index, path);
	GetFileTime(map_file->file, &map_file->last_modification_date, NULL, NULL);
	completion_flag = FALSE;
	if (cached_map_block_on_async_request(
		cached_map_issue_async_read(
			map_file->file,
			&overlapped,
			&map_file->header,
			sizeof(struct cache_file_header),
			0,
			&completion_flag,
			cache_file_blocking_io_completion_routine),
		&completion_flag))
	{
		if (!cache_file_header_verify(&map_file->header, path, FALSE))
		{
			memset(&map_file->header, 0, sizeof(struct cache_file_header));
			memset(&map_file->last_modification_date, 0, sizeof(FILETIME));
		}
	}
	else
	{
		match_vassert(
			"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
			1121,
			FALSE,
			csprintf(temporary, "couldn't read header from cache file (#%d)", GetLastError()));
		cached_map_file_invalidate(map_file_index);
	}

	return;
}

/* port: a slot's header cleared on its drive and in memory, as a new cache
file's is (cache_files_open_cache_files): the slot then holds no map. A
slot whose header can't be written is closed and takes no copy */
static boolean cached_map_file_write_blank_header(
	short map_file_index)
{
	struct cached_map_file *map_file = cached_map_file_get(map_file_index);
	OVERLAPPED overlapped;
	volatile boolean completion_flag;

	memset(&map_file->header, 0, sizeof(struct cache_file_header));
	if (map_file->file == INVALID_HANDLE_VALUE || map_file->file == NULL)
		return FALSE;
	completion_flag = FALSE;
	if (!cached_map_block_on_async_request(
		cached_map_issue_async_write(
			map_file->file,
			&overlapped,
			&map_file->header,
			sizeof(struct cache_file_header),
			0,
			&completion_flag,
			cache_file_blocking_io_completion_routine),
		&completion_flag))
	{
		cached_map_file_invalidate(map_file_index);
		return FALSE;
	}

	return TRUE;
}

/* port: a slot that a pack's map (<file>@<pack>: halo_map_families.h) was
copied into is named <file>@<pack>, in its header in memory and on the cache
drive, so that it is found by that name (cached_map_files_find_map) and
never taken for the retail map, or another pack's, of the same file's name,
in this run or the next (cache_files_open_cache_files checks it against
maps_<pack>'s file then). The header's name is its bytes alone, the same in
either byte order */
static void cached_map_file_name_family(
	short map_file_index,
	char const *map_name)
{
	struct cached_map_file *map_file = cached_map_file_get(map_file_index);
	struct cache_file_header raw;
	OVERLAPPED overlapped;
	volatile boolean completion_flag;

	/* (and a map read from another's file, as it is asked for:
	shadowrun_mode_map_file; its slot would be the other's) */
	if ((map_family_parse(map_name, NULL, 0) == _map_family_xbox && !shadowrun_mode_map_file(map_name, NULL, 0)) ||
		!map_file->header.name[0] ||
		strlen(map_name) >= sizeof(map_file->header.name))
	{
		return;
	}
	completion_flag = FALSE;
	completion_flag = cached_map_block_on_async_request(
		cached_map_issue_async_read(map_file->file, &overlapped, &raw, sizeof(raw), 0, &completion_flag,
			cache_file_blocking_io_completion_routine),
		&completion_flag);
	if (completion_flag)
	{
		memset(raw.name, 0, sizeof(raw.name));
		strncpy(raw.name, map_name, sizeof(raw.name) - 1);
		completion_flag = FALSE;
		completion_flag = cached_map_block_on_async_request(
			cached_map_issue_async_write(map_file->file, &overlapped, &raw, sizeof(raw), 0, &completion_flag,
				cache_file_blocking_io_completion_routine),
			&completion_flag);
	}
	if (!completion_flag)
	{
		error(_error_silent, "cached map '%s': its slot could not be named for its family", map_name);
		memset(&map_file->header, 0, sizeof(map_file->header));
		return;
	}
	memset(map_file->header.name, 0, sizeof(map_file->header.name));
	strncpy(map_file->header.name, map_name, sizeof(map_file->header.name) - 1);
	/* (the header written is the copy's: its date stays the copy's, which
	cached_map_file_current compares the pack's file with) */
	return;
}

static struct cache_file_request *cache_request_get(
	short request_index)
{
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		614,
		request_index>=0 && request_index<MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS);

	return cache_file_globals.requests + request_index;
}

static short cache_request_next_free_index(
	void)
{
	boolean out_of_requests = FALSE;

	while (TRUE)
	{
		short request_index;

		for (request_index = 0;
			request_index < MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS;
			request_index++)
		{
			if (!cache_request_get(request_index)->pending)
			{
				return request_index;
			}
		}

		/* every request slot is busy: remember that we blocked and scan again
		until the elevator thread retires one of them */
		if (!out_of_requests)
		{
			out_of_requests = TRUE;
		}
	}

	return NONE;
}

static void cache_file_windows_thread_wake(
	void)
{
	SetEvent(cache_file_globals.sleep_event);

	return;
}

static void cache_requests_flush(
	void)
{
	short request_index;

	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		651,
		cache_file_globals.open_map_file_index!=NONE);
	for (request_index = 0;
		request_index < MAXIMUM_SIMULTANEOUS_CACHE_REQUESTS;
		request_index++)
	{
		volatile struct cache_file_request *request = cache_request_get(request_index);

		while (request->pending)
			;
	}

	return;
}

static struct cached_map_file *cached_map_file_get(
	short map_file_index)
{
#ifdef HALO_CUSTOM_EDITION
	if (map_file_index == CE_MAP_FILE_INDEX)
		return &ce_map_file;
#endif
	match_assert(
		"c:\\halo\\SOURCE\\cache\\cache_files_windows.c",
		1208,
		map_file_index>=0 && map_file_index<NUMBER_OF_CACHED_MAP_FILES);

	return cache_file_globals.cached_map_files + map_file_index;
}

static void cached_map_file_invalidate(
	short map_file_index)
{
	struct cached_map_file *map_file = cached_map_file_get(map_file_index);

	/* port: the handle is closed, not just forgotten (a cache slot that
	failed its header read or a copy's write kept its file open) */
	if (map_file->file != INVALID_HANDLE_VALUE && map_file->file != NULL)
	{
		CloseHandle(map_file->file);
	}
	map_file->file = INVALID_HANDLE_VALUE;

	return;
}

static short cached_map_files_find_map(
	const char *map_name)
{
	short map_file_index;

#ifdef HALO_CUSTOM_EDITION
	/* port: a Custom Edition map, in its own slot (above) */
	if (ce_map_name_is(map_name))
		return ce_map_open(map_name) ? CE_MAP_FILE_INDEX : NONE;
#endif

	for (map_file_index = 0;
		map_file_index < NUMBER_OF_CACHED_MAP_FILES;
		map_file_index++)
	{
		if (_stricmp(
			map_name,
			cached_map_file_get(map_file_index)->header.name) == 0)
		{
			return map_file_index;
		}
	}

	return NONE;
}
