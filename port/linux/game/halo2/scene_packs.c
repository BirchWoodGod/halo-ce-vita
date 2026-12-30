/*
SCENE_PACKS.C

Scene packs in the running game (scene_packs.h, which says how they are
wanted and used; the pack itself, its builder and checks: scene_pack.c).

Where a pack is: its recipe in app0:packs/<name>.txt (halo_packs_file_read),
its file in t:\packs\<name>.pack (the save root's t folder: on the Vita
ux0:data/haloce-vita/saves/t/packs). A pack file is used only if its recipe's
hash, its builder's version and its source map's identity (the recipe's map
it was built from, still in the maps folder: its header and size) are what
they are now; otherwise, or if it is missing, it is built again.

Nothing heavy on the game thread: one worker thread (below the game's) does
every pack's checks, builds, reads and validation, one job at a time, with
the tag cache's free room as its scratch (a multiplayer map's 7 MB of tag
data would not fit the Vita's C heap beside a session's): from the top of
the room between the map's tags (and the packs loaded) and the lowest
structure bsp's place.
- A job for a pack wanted now (scene_packs_want): the pack checked, built
  if it must be (with the other packs waiting for a build that name the
  same map: one read of it for all, scene_pack_build_many), then read into
  the room's start and checked there as any pack is (scene_pack_load_file:
  the file opened once, its tags read once and checked as read, its data's
  CRC through the handle that serves its reads later), given the tag
  indices, salt and file offsets the game's table will give it: staged.
- A prebuild's job (scene_packs_prebuild): every prebuild's checks, then
  the builds of one map's read (the map most of them name), paced (a
  millisecond each 128 KB, waiting while the game's own reads are pending:
  cache_files_reads_pending), paused while a map is copied to the cache
  partition, in a network game or away from the main menu; a pack wanted
  meanwhile that it is not building stops it (built again later).
- A build reads the cache partition's decompressed copy of its map when
  there is one of it (cache_files_cached_copy_open: its header the map's,
  byte for byte, with a checksum; a copy begun into its cache file meanwhile
  is seen and the build made again from the map), in place of inflating the
  compressed map twice.

At the top of a frame (scene_packs_update, main.c) the job done is joined
and its staged pack put in the game (pack_commit): given other indices if
the table changed since (scene_pack_rebase_again), its vertex and index
buffers registered as the map's are, then the table (a copy with the pack's
tags after it) put in place, the table first, then its count
(cache_files_set_tag_instances) - no read, no check: "the game thread's part"
it logs (0.01 ms on x86). A pack that fails its check is deleted and built
once more, then given up. The bytes the packs hold are
reserved, after the map's tags as after its structure bsps (a PC, a level with
no room after its tags): a structure bsp's load does not clear them, nor a
build's scratch (scene_packs_free_room_clear), its check does not take them
for scratch (cache_files.c, tag_validate.c), and a bsp whose place would
overlap the ones after the tags is refused. The game thread's time in the packs' work
is logged once it reaches 16 ms ("scene packs: game thread: ...").

Unloading (scenario_tags_unload, before the menus' tags and the map's go):
a build stopped and waited for, every pack's buffers deregistered and file
closed, the table before the packs put back, the tables made freed.

Reads (scene_packs_read, cache_files_windows.c): a file offset from
SCENE_PACK_FILE_BASE is a pack's (each loaded pack's pixels and samples have
the offsets after the one loaded before it, all within
SCENE_PACK_FILE_RANGE_BYTES, up to MAXIMUM_LOADED_SCENE_PACKS packs), served
from its file under a lock, zeros when the file cannot be read: a bitmap's
by the cache file thread, as a map's are (a texture's read on the render's
thread held its frame for the memory card's time), others at once.
scene_packs_textures_ready begins a loaded pack's bitmaps' reads and says
when they are in (a menu scene waits for them: no stand-ins).

A recipe is app0:packs/<name>.txt, or one the game made and registered
(scene_packs_recipe_register: the player models from Custom Edition maps,
player_models.c). A pack of a Custom Edition map (its recipe's cemap lines:
scene_pack_ce.c) is built and loaded as any; one whose map is not in the
maps folder, or is another version of it, fails at once with the reason
(scene_packs_recipe_available says so before it is wanted).

HALO_SCENE_PACKS=0 turns them off (nothing is wanted, built or loaded).
HALO_SCENE_PACKS_SHARE_CARD=0: the Forge lobby's builds held for a map's
copy to the cache partition as the others are (the lobby says what they
wait for), not sharing the memory card with it.
HALO_TEST_SLOW_IO=<KB/s>[:all] (tests, not the Vita's or a release build):
the packs' reads and writes (with :all, their source maps' too) paced to a
slow memory card's rate on the thread that makes them.
*/

/* ---------- headers */

#include "cseries.h"
#include "cseries_windows.h"
#include "cache/cache_files.h"
#include "cache/physical_memory_map.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "game/game.h"
#include "game/players.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/unit_definitions.h"
#include "units/vehicle_definitions.h"
#include "physics/physics_definitions.h"
#include "models/model_definitions.h"
#include "game/game_globals.h"
#include "objects/object_types.h"
#include "bitmaps/bitmap_group.h"
#include "cache/texture_cache.h"
#include "sound/sound_definitions.h"

#include "custom_edition_cache.h"
#include "halo_menus.h"
#include "scene_pack.h"
#include "scene_pack_ce.h"
#include "scene_packs.h"
#include "mcc_sound.h"
#include "mcc_content.h"
#include "scene_pack_room.h"
#include "scene_pack_recipes.h"
#include "tag_schema.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "h2_level.h"

void platform_log(char const *format, ...);
void platform_heap_usage(unsigned long *in_use, unsigned long *capacity);
unsigned long long vita_host_time_us(void);
void memory_watch_prepare_write(void *address, unsigned long size);
long cache_file_tag_data_size(void);
void *cache_files_tag_instances(long *count);
void cache_files_set_tag_instances(void *instances, long count);
void tag_validate_reserve_after_tags(unsigned long bytes);
void tag_validate_reserve_after_bsps(unsigned long offset);
struct scenario_structure_bsp_reference;
unsigned long h2_world_structure_bsp_room(struct scenario_structure_bsp_reference const *reference);
boolean sound_cache_sound_in_use(struct sound_permutation *sound);
int halo_main_menu_idle(void);
FILE *cache_files_cached_copy_open(char const *map, unsigned long *token);
boolean cache_files_cached_copy_unchanged(unsigned long token);
#ifdef HALO_VITA
void vita_host_thread_priority_set(int priority);
#endif
void halo_progress_heartbeat(void);
char const *custom_edition_maps_level_title(char const *level_name);
int halo_file_identity(const char *xbox_path, unsigned long *size, unsigned long *seconds, unsigned long *nanoseconds);
boolean custom_edition_maps_turned_off(char const *name);
void sound_cache_sound_delete(struct sound_permutation *sound);
boolean unit_get_seat_entrance_point(long unit_index, long target_unit_index, short seat_index, real_point3d *entry_position,
	real_point3d *exit_position, real_point3d *seat_transform);

/* ---------- constants */

enum
{
	/* the loaded packs' file offsets, from SCENE_PACK_FILE_BASE: each pack's
	from where the one loaded before it ends, at this alignment, all of them
	within SCENE_PACK_FILE_RANGE_BYTES (past 0x7FFFFFFF a file offset is
	negative to the game) */
	SCENE_PACK_RANGE_ALIGNMENT = 0x10000,
	SCENE_PACK_FILE_RANGE_BYTES = 0x10000000,
	/* the tag cache room left between the packs and the structure bsp */
	SCENE_PACK_ALIGNMENT = 16,
	BUILD_THREAD_STACK_BYTES = 256 * 1024,
	TAG_INSTANCE_BYTES = 32,
};

#define SCENE_PACKS_FOLDER "t:\\packs"

/* ---------- structures */

struct scene_pack_slot
{
	short state;
	/* (a load that failed is built once more) */
	boolean rebuilt;
	/* (the worker's) its build failed for want of memory: built again when
	it is next wanted after being let go (a player model chosen again),
	the memory then perhaps there */
	boolean build_short;
	boolean wanted_now;
	char name[SCENE_PACK_NAME_SIZE];
	char path[96];
	struct scene_pack_recipe *recipe;
	struct scene_pack_info info;
	struct scene_pack_build_result build;
	boolean built;
	/* (packs_prepare) the recipe's maps a build found lacking one of its
	tags (a bit each, the recipe's order): the next build tries the others */
	unsigned long maps_lacking;
	unsigned long long ready_us;
	/* loaded: its tags in the tag cache (bytes of them), its tags' first
	index in the game's table, its file range's slot, its file */
	unsigned char *tags;
	unsigned long bytes;
	long first_index;
	long count;
	/* its pixels' and samples' file offsets, from SCENE_PACK_FILE_BASE */
	unsigned long file_base;
	FILE *file;
	char why[SCENE_PACK_WHY_SIZE];
	/* (Forge's lobby: scene_packs_prebuild) built, not loaded */
	boolean build_only;
	/* (scene_packs_want_built) loaded if it is built, never built for this */
	boolean load_only;
	/* (scene_packs_release) to be let go, loaded, once it is the last
	loaded and nothing uses it; a load that waits for room (said once) */
	boolean release_wanted;
	boolean waiting_said;
	/* (the worker's) its tags read, checked (as scene_pack_load_file
	checks a pack) and given the tag indices, salt and file offsets the
	game's table would give them next (staged_...), at tags, its file open
	(file): put in the game at the top of the next frame (pack_commit),
	there and then, or let go (pack_unstage) */
	boolean staged;
	long staged_first_index;
	long staged_salt;
	unsigned long staged_file_base;
	/* (the worker's) its load found no room: not tried again until the
	packs' room or tables change (what they were then) */
	boolean full;
	unsigned long full_reserved;
	short full_tables;
	/* (the worker's) its load refused it: deleted and built once more by
	the game thread */
	boolean refused;
	/* (the worker's) its build's progress while it builds, NULL otherwise */
	long volatile const *progress;
	/* when it was wanted (to be loaded), for the time it took */
	unsigned long long wanted_us;
	/* (scene_packs_want_in_memory: command mode's build-out) built in
	memory, never a file: its path SCENE_PACK_MEMORY_PREFIX's, its whole
	pack here once built (memory_size bytes), its reads from them */
	boolean memory;
	unsigned char *memory_bytes;
	unsigned long memory_size;
	/* (scene_packs_load_in_memory where the memory cannot hold the pixels:
	SCENE_PACK_SOURCE_PREFIX) its pixels and samples left in its source
	map's decompressed copy: memory_bytes holds its header, tags and first
	held_bytes of data, the rest read piece by piece from the copy
	(source_file, opened as it is built; source_token says it is still that
	copy) */
	boolean in_source;
	unsigned long held_bytes;
	struct scene_pack_source_piece *pieces;
	long piece_count;
	FILE *source_file;
	unsigned long source_token;
};

/* ---------- globals */

static struct
{
	struct scene_pack_slot packs[MAXIMUM_SCENE_PACK_SLOTS];
	short pack_count;
	/* the tag cache's bytes after the map's tags the loaded packs hold, and
	the file offsets they hold (from SCENE_PACK_FILE_BASE) */
	unsigned long reserved;
	unsigned long file_used;
	/* the table before the packs (the map's and the menus' tags), and the
	ones made since */
	void *original_instances;
	long original_count;
	void *tables[MAXIMUM_LOADED_SCENE_PACKS];
	short table_count;
	/* the worker (one job at a time): its thread, its scratch in the tag
	cache (the free room), whether it should stop */
	pthread_t thread;
	boolean thread_running;
	unsigned char *scratch;
	unsigned long scratch_size;
	int volatile cancel;
	int volatile read_lock;
	/* the salt the next pack's tags are given at least (a pack let go: the
	next one's indices are its, never its tag indices) */
	long next_salt;
	/* the worker's job: the slots it checks and builds (their indices), the
	slot it then loads (NONE: none), whether it is a prebuild's (low: paced,
	paused while the game reads or plays), the game's table and file range
	as the slot loaded will find them (its indices, salt and file offsets,
	whether the table and range have room), done; stopped to make way for a
	pack wanted now (preempted: its slots built again later) */
	struct
	{
		short slots[MAXIMUM_SCENE_PACK_SLOTS];
		short slot_count;
		short load;
		int volatile low;
		long first_index;
		long salt;
		unsigned long file_base;
		boolean table_room;
		unsigned long file_room;
		int volatile done;
		boolean preempted;
	} job;
	/* the game thread's word to the worker: its builds pause (a map being
	copied to the cache partition, a network game joined; a prebuild's
	also while the game reads) */
	int volatile pause_builds;
	int volatile pause_prebuilds;
	/* (a PC, a Halo 2 level: tag_cache_room) the packs are past the structure
	bsps' place, not after the tags: those of reserved loaded before that
	(reserved_before_bsps of it) stay after the tags, the rest from after_bsps_first */
	boolean after_bsps;
	unsigned long reserved_before_bsps;
	unsigned char *after_bsps_first;
	/* (the game thread's) a map's copy under way that shares the memory
	card with the builds wanted now (the Forge lobby's: their reads paced,
	not paused), and until when they are wanted now
	(scene_packs_prebuilds_wanted_now) */
	int volatile card_shared;
	unsigned long long wanted_now_until_us;
	/* (the worker's) its build waits in a pause this moment */
	int volatile held;
} scene_packs = { { { 0 } }, 0, 0, 0, NULL, 0, { NULL }, 0, 0, FALSE };

/* the worker's builds' results (its slots' progress points into them) */
static struct scene_pack_build_result scene_packs_build_results[MAXIMUM_SCENE_PACK_SLOTS];
/* (the worker thread's) whether this thread is the worker */
static __thread boolean scene_packs_on_worker = FALSE;

/* (each map's tags loaded counts one: a character made on another map
is gone with it, menu_scene_objects.c) */
static unsigned long scene_packs_epoch = 1;

/* recipes made by the game rather than read from app0:packs, by name
(scene_pack_recipes.h) */
typedef char scene_pack_recipes_name_size_assert[SCENE_PACK_RECIPES_NAME_SIZE == SCENE_PACK_NAME_SIZE ? 1 : -1];

static struct scene_pack_recipes scene_packs_made_recipes;
static int volatile scene_packs_made_recipes_lock;

static void made_recipes_take(void)
{
	while (__atomic_exchange_n(&scene_packs_made_recipes_lock, 1, __ATOMIC_ACQUIRE))
		SwitchToThread();
}

static void made_recipes_give(void)
{
	__atomic_store_n(&scene_packs_made_recipes_lock, 0, __ATOMIC_RELEASE);
}

/* a recipe's text: a made one's, else app0:packs/<name>.txt's (the caller
lets it go with halo_menus_file_free... or free: *made says which) */
static unsigned char *recipe_text(char const *name, unsigned long *size, boolean *made)
{
	char file_name[SCENE_PACK_NAME_SIZE + 8];
	unsigned long text_size = 0;
	char const *text;

	*made = FALSE;
	made_recipes_take();
	text = scene_pack_recipes_find(&scene_packs_made_recipes, name, &text_size);
	if (text)
	{
		unsigned char *copy = malloc(text_size + 1);

		if (copy)
		{
			memcpy(copy, text, text_size);
			copy[text_size] = 0;
			*size = text_size;
			*made = TRUE;
		}
		made_recipes_give();
		return copy;
	}
	made_recipes_give();
	snprintf(file_name, sizeof(file_name), "%s.txt", name);
	return halo_packs_file_read(file_name, size);
}

static void recipe_text_free(unsigned char *text, boolean made)
{
	if (!text)
		return;
	if (made)
		free(text);
	else
		halo_menus_file_free(text);
}

boolean scene_packs_recipe_register(
	char const *name,
	char const *text)
{
	unsigned long size = text ? (unsigned long)strlen(text) : 0;
	char *copy, *replaced = NULL;
	boolean kept;

	if (!name || !*name || strlen(name) >= SCENE_PACK_NAME_SIZE || !size || size > SCENE_PACK_MAXIMUM_RECIPE_BYTES)
		return FALSE;
	copy = malloc(size + 1);
	if (!copy)
		return FALSE;
	memcpy(copy, text, size + 1);
	made_recipes_take();
	kept = scene_pack_recipes_put(&scene_packs_made_recipes, name, copy, size, &replaced) != 0;
	made_recipes_give();
	if (!kept)
		free(copy);
	if (replaced)
		free(replaced);
	return kept;
}

/* ---------- private code */

/* (tests: HALO_TEST_SLOW_IO=<KB/s>[:all], never on the Vita or in a
release build) the packs' own reads and writes - a pack's load, its
pixels' reads, a build's writes; with :all, a build's reads of its source
map too - paced to that rate on the thread that makes them, as a slow
memory card would: a game thread that waits for one shows it (its frame,
below) */
static void slow_io_pace(unsigned long bytes, boolean source)
{
#if !defined(HALO_VITA) && !defined(HALO_RELEASE)
	static long rate = -1;
	static boolean all = FALSE;
	static __thread unsigned long long owed_us;

	if (rate < 0)
	{
		char const *setting = getenv("HALO_TEST_SLOW_IO");

		rate = setting ? atol(setting) : 0;
		all = setting && strstr(setting, ":all") != NULL;
		if (rate > 0)
			platform_log("scene packs: HALO_TEST_SLOW_IO: the packs' reads and writes%s at %ld KB/s",
				all ? ", and their source maps'," : "", rate);
	}
	if (rate <= 0 || (source && !all))
		return;
	owed_us += (unsigned long long)bytes * 1000000ull / ((unsigned long long)rate * 1024ull);
	if (owed_us >= 1000)
	{
		Sleep((DWORD)(owed_us / 1000));
		owed_us %= 1000;
	}
#else
	(void)bytes;
	(void)source;
#endif
}

/* the game's cache partition's decompressed copies of the maps
(cache_files_windows.c), which a build reads in place of inflating a map */
static struct scene_pack_copy_source const scene_packs_copy_source =
{
	cache_files_cached_copy_open,
	cache_files_cached_copy_unchanged
};

/* the game thread's time in the packs' work, once it is long enough to be
a frame's hitch: logged ("scene packs: game thread: ...") */
#define GAME_THREAD_LOG_US 16000ull

/* the builds wanted now (scene_packs_prebuilds_wanted_now) for this long
after the last ask; and, the memory card shared with a map's copy, the
build's pause after each 128 KB of its reads and writes (the card reads
128 KB in ~13 ms on the Vita, and the copy's 32 KB writes take ~43 ms each:
a turn for the copy between the build's reads, the build slowed by a
quarter at most) */
#define PREBUILDS_WANTED_NOW_US 1000000ull
#define SHARED_CARD_PAUSE_MS 4

static void game_thread_time(char const *what, char const *name, unsigned long long started)
{
	unsigned long long spent = vita_host_time_us() - started;

	if (spent >= GAME_THREAD_LOG_US)
		platform_log("scene packs: game thread: %s%s%s took %.1f ms", what, name ? " " : "", name ? name : "",
			(double)spent / 1000.0);
}

static boolean scene_packs_enabled(void)
{
	char const *setting = getenv("HALO_SCENE_PACKS");

	return !setting || !*setting || (strcmp(setting, "0") && _stricmp(setting, "false"));
}

char const *scene_packs_state_name(
	short state)
{
	static char const *const names[NUMBER_OF_SCENE_PACK_STATES] =
	{
		"none", "building", "ready", "loaded", "failed"
	};

	return state >= 0 && state < NUMBER_OF_SCENE_PACK_STATES ? names[state] : "?";
}

static short state_get(struct scene_pack_slot const *slot)
{
	return __atomic_load_n(&slot->state, __ATOMIC_ACQUIRE);
}

static void state_set(struct scene_pack_slot *slot, short state)
{
	__atomic_store_n(&slot->state, state, __ATOMIC_RELEASE);
}

static struct scene_pack_slot *slot_find(char const *name)
{
	short index;

	for (index = 0; index < scene_packs.pack_count; index++)
	{
		if (!strcmp(scene_packs.packs[index].name, name))
			return &scene_packs.packs[index];
	}
	return NULL;
}

/* the tag cache: its base, where the map's tags and the packs end, and where
the room for more ends (the lowest structure bsp's place) */
/* (a PC) less room than this after a map's tags: the packs go after its bsps */
#define SCENE_PACK_LEAST_ROOM (1024UL * 1024UL)

unsigned long scene_packs_reserved_bytes(void);

/* whether packs may be put beside the map loaded: an Xbox map, or (an
install from MCC alone, its levels and menus) one of MCC's own maps the
Custom Edition loader loaded (custom_edition_cache_packs_allowed: its
offsets below the packs'); never another Custom Edition map */
static boolean packs_beside_map_allowed(void)
{
	return !custom_edition_cache_tags_loaded() || custom_edition_cache_packs_allowed(SCENE_PACK_FILE_BASE);
}

static unsigned char *tag_cache_room_xbox(unsigned char **room_end);

static unsigned char *tag_cache_room(unsigned char **room_end)
{
	/* (MCC's own map, loaded by the Custom Edition loader into a tag cache
	of its own, its structure bsps in it: the game's tag cache is free
	then, the packs and their builds' scratch all of it) */
	if (custom_edition_cache_tags_loaded())
	{
		unsigned char *cache = physical_memory_get_tag_cache_base_address();

		*room_end = cache + TAG_CACHE_SIZE;
		return cache + scene_packs.reserved;
	}
	return tag_cache_room_xbox(room_end);
}

static unsigned char *tag_cache_room_xbox(unsigned char **room_end)
{
	unsigned char *base = physical_memory_get_tag_cache_base_address();
	unsigned char *start = base + ((cache_file_tag_data_size() + SCENE_PACK_ALIGNMENT - 1) & ~(SCENE_PACK_ALIGNMENT - 1)) +
		scene_packs.reserved;
	unsigned char *end = base + TAG_CACHE_SIZE;
	unsigned char *bsp_end = NULL;
	/* (the try: no scenario yet is expected here - global_scenario_get
	asserts one, which on the main thread, not the tick's, was logged as
	"render assertion skipped (torn read?)" each time FORGE START loaded
	a map, insider.21) */
	struct scenario *scenario = global_scenario_try_and_get();

	/* (as a map loads - Forge's and the player models' packs load as its
	tags are read, before the scenario is the game's - its own scenario
	tag: the only one of the map's tags; without it the room would run
	over the structure bsp's place, and the bsp then refused) */
	if (!scenario)
	{
		struct tag_iterator iterator;
		long scenario_index;

		tag_iterator_new(&iterator, SCENARIO_TAG);
		scenario_index = tag_iterator_next(&iterator);
		if (scenario_index != NONE && tag_get_group_tag(scenario_index) == SCENARIO_TAG)
			scenario = (struct scenario *)tag_get(SCENARIO_TAG, scenario_index);
	}
	if (scenario)
	{
		long index;

		for (index = 0; index < scenario->structure_bsp_references.count; index++)
		{
			struct scenario_structure_bsp_reference const *reference = TAG_BLOCK_GET_ELEMENT(
				&scenario->structure_bsp_references, index, struct scenario_structure_bsp_reference);
			unsigned char *place = H2_XP(reference->base_address);
			/* (and a Halo 2 level's room after it for its collision BSP read
			from the map: h2_world.h) */
			unsigned long room = h2_world_structure_bsp_room(reference);

			if (place >= base && place < end)
				end = place;

			if (place >= base && place + reference->file_size + room > bsp_end)
				bsp_end = place + reference->file_size + room;
		}
	}
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
	/* (a Halo 2 level's structure bsps follow its tags with no room between:
	a PC's packs go after the biggest of them. The bytes after the tags are
	then not the packs', scene_packs_reserved_bytes) */
	if (bsp_end && (scene_packs.after_bsps || (unsigned long)(end - start) < SCENE_PACK_LEAST_ROOM))
	{
		if (!scene_packs.after_bsps)
		{
			scene_packs.after_bsps = TRUE;
			scene_packs.reserved_before_bsps = scene_packs.reserved;
			scene_packs.after_bsps_first = base + (((unsigned long)(bsp_end - base) + SCENE_PACK_ALIGNMENT - 1) & ~(SCENE_PACK_ALIGNMENT - 1));
		}
		start = scene_packs.after_bsps_first + (scene_packs.reserved - scene_packs.reserved_before_bsps);
		end = base + TAG_CACHE_SIZE;
	}
#endif
	*room_end = end > start ? end : start;
	return start;
}

/* the folder a recipe's maps are in (h2levels: the Halo 2 levels this machine
built, not the maps folder) */
static char const *recipe_directory(struct scene_pack_recipe const *recipe)
{
	/* (Halo 2's own folder, else the old t:\\h2 when the kit is there alone:
	a card set up before) */
	if (recipe->h2_levels)
	{
		FILE *file = fopen(H2_LEVEL_FOLDER "\\h2kit.pack", "rb");

		if (!file && (file = fopen(H2_LEVEL_FOLDER_OLD "\\h2kit.pack", "rb")) != NULL)
		{
			fclose(file);
			return H2_LEVEL_FOLDER_OLD "\\";
		}
		if (file)
			fclose(file);
		return H2_LEVEL_FOLDER "\\";
	}
	/* (MCC's own Halo CE maps, the maps folder having none of its Xbox
	maps: scene_pack_recipe_mcc_fallback) */
	if (recipe->mcc_maps)
		return MCC_CONTENT_MAPS_DIRECTORY;
	return cache_files_map_directory();
}

/* (a recipe as parsed) its Xbox maps MCC's own when the maps folder has none
of them and the Halo content folder's halo1\maps has (an install from MCC
alone): logged once a recipe */
static void recipe_mcc_fallback(struct scene_pack_recipe *recipe)
{
	if (scene_pack_recipe_mcc_fallback(recipe, cache_files_map_directory(), MCC_CONTENT_MAPS_DIRECTORY))
	{
		static char logged[MAXIMUM_SCENE_PACK_SLOTS][SCENE_PACK_NAME_SIZE];
		short index;

		for (index = 0; index < MAXIMUM_SCENE_PACK_SLOTS && logged[index][0] && strcmp(logged[index], recipe->name); index++)
			;
		if (index < MAXIMUM_SCENE_PACK_SLOTS && !logged[index][0])
		{
			snprintf(logged[index], sizeof(logged[index]), "%s", recipe->name);
			platform_log("scene packs: %s: no Xbox map of its in the maps folder: built from MCC's own %s.map%s",
				recipe->name, recipe->custom_edition_maps[0].name, recipe->custom_edition_map_count > 1 ? " (or the next)" : "");
		}
	}
}

/* the slot's pack file checked against its recipe and source map now (its
header, scene_pack_open; its source map, the one it was built from, still
one of the recipe's and of the same identity): TRUE if it may be loaded */
/* a slot's pack opened to be read: its file, or (built in memory) its
bytes as a file - fmemopen; a temporary file of the system's elsewhere
(Windows: none of fmemopen; never the memory card's). NULL if it cannot be */
static FILE *slot_open_read(struct scene_pack_slot const *slot)
{
	if (!slot->memory)
		return fopen(slot->path, "rb");
	if (!slot->memory_bytes || !slot->memory_size)
		return NULL;
#ifdef _WIN32
	{
		FILE *file = tmpfile();

		if (file && (fwrite(slot->memory_bytes, 1, slot->memory_size, file) != slot->memory_size || fflush(file) ||
			fseek(file, 0, SEEK_SET)))
		{
			fclose(file);
			file = NULL;
		}
		return file;
	}
#else
	return fmemopen(slot->memory_bytes, slot->memory_size, "rb");
#endif
}

/* a slot's pack built in memory let go */
static void slot_memory_free(struct scene_pack_slot *slot)
{
	if (slot->memory_bytes)
		free(slot->memory_bytes);
	slot->memory_bytes = NULL;
	slot->memory_size = 0;
	if (slot->pieces)
		free(slot->pieces);
	slot->pieces = NULL;
	slot->piece_count = 0;
	slot->held_bytes = 0;
	if (slot->source_file)
		fclose(slot->source_file);
	slot->source_file = NULL;
}

/* a slot's pack's header checked (one left in its source: its bytes hold
only its first held_bytes of data) */
static boolean slot_open_file(struct scene_pack_slot const *slot, FILE *file, struct scene_pack_info *info, char *why,
	long why_size)
{
	if (slot->in_source)
		return scene_pack_open_file_held(file, slot->held_bytes, info, why, why_size);
	return scene_pack_open_file(file, info, why, why_size);
}

static boolean pack_current_into(struct scene_pack_slot const *slot, struct scene_pack_info *info, char *why,
	long why_size)
{
	unsigned long long source_hash;
	char map[SCENE_PACK_NAME_SIZE];

	/* (built in memory: current while its bytes are there - made this map's
	load, from the source map as it is) */
	if (slot->memory)
	{
		FILE *file = slot_open_read(slot);
		boolean opened;

		if (!file)
		{
			snprintf(why, (size_t)why_size, "it is not built yet");
			return FALSE;
		}
		opened = slot_open_file(slot, file, info, why, why_size);
		fclose(file);
		if (opened && (info->recipe_hash != slot->recipe->hash || info->builder_version != SCENE_PACK_BUILDER_VERSION))
		{
			snprintf(why, (size_t)why_size, "its recipe or builder changed");
			return FALSE;
		}
		return opened;
	}
	if (!scene_pack_open(slot->path, info, why, why_size))
		return FALSE;
	if (info->recipe_hash != slot->recipe->hash || info->builder_version != SCENE_PACK_BUILDER_VERSION)
	{
		snprintf(why, (size_t)why_size, "its recipe or builder changed");
		return FALSE;
	}
	/* (an Xbox map's: any of the recipe's maps it was built from, as it was;
	a Custom Edition map's: the first there of the identity it gives) */
	if (slot->recipe->custom_edition_map_count ?
		(!scene_pack_source_check(slot->recipe, recipe_directory(slot->recipe), map, sizeof(map), &source_hash, NULL, 0) ||
			strcmp(map, info->source_map)) :
		!scene_pack_source_identity(slot->recipe, recipe_directory(slot->recipe), info->source_map, &source_hash))
	{
		snprintf(why, (size_t)why_size, "its source map changed");
		return FALSE;
	}
	if (source_hash != info->source_hash)
	{
		snprintf(why, (size_t)why_size, "its source map changed");
		return FALSE;
	}
	return TRUE;
}

/* tag_validate.c told what is not its scratch: the packs' bytes after the tags,
and (a PC) from where the room after the bsps is free; while a build runs its
scratch is not free either */
static void validate_room_tell(void)
{
	unsigned long before = scene_packs_reserved_bytes(), top = 0;
#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
	unsigned char *base = physical_memory_get_tag_cache_base_address();

	if (scene_packs.after_bsps)
		top = (unsigned long)(scene_packs.after_bsps_first - base) + (scene_packs.reserved - scene_packs.reserved_before_bsps);
	if (scene_packs.thread_running && scene_packs.scratch && scene_packs.scratch_size)
	{
		if (scene_packs.after_bsps)
			top = TAG_CACHE_SIZE;
		else
			before = (unsigned long)(scene_packs.scratch + scene_packs.scratch_size - base) - (unsigned long)cache_file_tag_data_size();
	}
#endif
	/* (MCC's own map by the Custom Edition loader: the packs are in the game's
	tag cache, the map's tags and bsps in their own; nothing of theirs) */
	if (custom_edition_cache_tags_loaded())
		before = top = 0;
	tag_validate_reserve_after_tags(before);
	tag_validate_reserve_after_bsps(top);
}

static boolean pack_current(struct scene_pack_slot *slot)
{
	return pack_current_into(slot, &slot->info, slot->why, sizeof(slot->why));
}

static void stamp_remove(struct scene_pack_slot const *slot);
static void stamp_write(struct scene_pack_slot const *slot);

/* (the worker; or the caller of scene_packs_load_now) a build's end, for
a slot: logged, and the pack built checked as any (pack_current) */
static boolean pack_built(struct scene_pack_slot *slot, struct scene_pack_build_result const *result, boolean built,
	short others)
{
	slot->build = *result;
	slot->progress = NULL;
	if (!built)
	{
		snprintf(slot->why, sizeof(slot->why), "%s", result->why[0] ? result->why : "it could not be built");
		{ void platform_contiguous_census(const char *when); platform_contiguous_census("a pack not built"); }
		platform_log("scene packs: %s: not built: %s", slot->name, slot->why);
		slot->build_short = strstr(slot->why, "no memory") != NULL || strstr(slot->why, "no room") != NULL;
		return FALSE;
	}
	slot->built = TRUE;
	/* (built in memory: its bytes kept, nothing written) */
	if (slot->memory)
	{
		slot_memory_free(slot);
		slot->memory_bytes = result->memory;
		slot->memory_size = result->memory_size;
		/* (its data left in the source's copy: the pieces, and the copy
		opened for its reads) */
		if (slot->in_source)
		{
			slot->pieces = result->pieces;
			slot->piece_count = result->piece_count;
			slot->held_bytes = result->held_bytes;
			slot->source_file = cache_files_cached_copy_open(result->map, &slot->source_token);
			if (!slot->source_file)
			{
				snprintf(slot->why, sizeof(slot->why), "the copy of %s it reads its pixels from is gone", result->map);
				platform_log("scene packs: %s: not built: %s", slot->name, slot->why);
				slot_memory_free(slot);
				return FALSE;
			}
			platform_log("scene packs: %s: its %lu KB of pixels and samples left in %s's copy (%ld pieces; %lu KB held)",
				slot->name, (result->data_bytes - result->held_bytes) / 1024, result->map, result->piece_count,
				result->memory_size / 1024);
		}
	}
	stamp_remove(slot);
	platform_log("scene packs: %s: built from %s in %.1f ms%s: %ld tags (%ld references left out), %lu KB of tags, "
		"%lu KB of pixels and samples, %lu KB file (%.1f MB of the map read%s)", slot->name, result->map,
		(double)result->microseconds / 1000.0, others ? " with other packs in the same read" : "", result->tag_count,
		result->stripped_count, result->tag_bytes / 1024, result->data_bytes / 1024, result->file_bytes / 1024,
		(double)result->source_bytes / (1024.0 * 1024.0), others ? ", for all of them" : "");
	if (!pack_current(slot))
	{
		platform_log("scene packs: %s: the pack built cannot be opened: %s", slot->name, slot->why);
		return FALSE;
	}
	/* (its data's CRC was made from the bytes as the build wrote them, the
	header's says it: its record kept now, its load not reading its data
	whole again - 30 MB, 9 s on the Vita for the menus' backdrop; its tags
	are checked at its load as ever) */
	stamp_write(slot);
	return TRUE;
}

/* the index of a map among a recipe's maps, or 32 if it is not one */
static short recipe_map_index(struct scene_pack_recipe const *recipe, char const *map)
{
	short index;

	for (index = 0; index < recipe->map_count && index < 32; index++)
	{
		if (!strcmp(recipe->maps[index], map))
			return index;
	}
	return 32;
}

/* how many of a slot's recipe's maps have not been found lacking a tag */
static short recipe_maps_left(struct scene_pack_slot const *slot)
{
	short index, left = 0;

	for (index = 0; index < slot->recipe->map_count && index < 32; index++)
	{
		if (!(slot->maps_lacking & (1UL << index)))
			left++;
	}
	return left;
}

/* the map a build of the lead slot (of slots[], those needing a build)
reads: of the lead's recipe's maps there, one read in place (its maps
folder file not compressed, or the game's decompressed copy of it:
scene_pack_source_seekable) first, then (shared: not for a pack wanted now,
which a larger map's read would delay) the one most of the others also
name (one read for them all), then the recipe's order. FALSE if none */
static boolean build_map_choose(struct scene_pack_slot *const *slots, short count, short lead, boolean shared, char *map,
	long map_size)
{
	struct scene_pack_recipe const *recipe = slots[lead]->recipe;
	char const *directory = recipe_directory(recipe);
	long best_score = -1;
	short index, other;

	for (index = 0; index < recipe->map_count; index++)
	{
		unsigned long long hash;
		long score;

		if (index < 32 && (slots[lead]->maps_lacking & (1UL << index)))
			continue;
		if (!scene_pack_source_identity(recipe, directory, recipe->maps[index], &hash))
			continue;
		score = scene_pack_source_seekable(directory, recipe->maps[index]) ? 1000 : 0;
		for (other = 0; shared && other < count; other++)
		{
			if (other != lead && slots[other] && !slots[other]->recipe->custom_edition_map_count &&
				scene_pack_source_identity(slots[other]->recipe, directory, recipe->maps[index], &hash))
			{
				score++;
			}
		}
		if (score > best_score)
		{
			best_score = score;
			snprintf(map, (size_t)map_size, "%s", recipe->maps[index]);
		}
	}
	return best_score >= 0;
}

/* whether two recipes of Custom Edition maps (or MCC's own) name the same
maps, in the same order, in the same folder: their packs are made of the
same map, which one read serves (scene_pack_build_custom_edition_shared) */
static boolean recipes_share_custom_edition_maps(
	struct scene_pack_recipe const *a,
	struct scene_pack_recipe const *b)
{
	short index;

	if (!a->custom_edition_map_count || a->custom_edition_map_count != b->custom_edition_map_count ||
		strcmp(recipe_directory(a), recipe_directory(b)))
	{
		return FALSE;
	}
	for (index = 0; index < a->custom_edition_map_count; index++)
	{
		if (strcmp(a->custom_edition_maps[index].name, b->custom_edition_maps[index].name) ||
			a->custom_edition_maps[index].file_size != b->custom_edition_maps[index].file_size ||
			a->custom_edition_maps[index].checksum != b->custom_edition_maps[index].checksum)
		{
			return FALSE;
		}
	}
	return TRUE;
}

/* (the worker; or the caller of scene_packs_load_now) the slots' packs
checked, and those not current built - those that can share one read of a
map in one (scene_pack_build_many), the first's group first; each slot
ready, or failed (its why). only_first: the first slot's group alone, the
others left needing it (*left: how many). shared: a map the most others
also name chosen first (a prebuild's: one read for them all), else the
first slot's own choice (a pack wanted now: no larger read for it) */
/* (the menus' backdrop's build) a big buffer - its source map's tag data,
its structure bsp, the pack it makes - in the memory window (the physical
memory the game's caches come from), which has room at the main menu, not
the C heap the system's libraries share, which on the Vita has not: NULL
(then the C heap) for a small one or when the window has no room */
/* The build's part of the window is bounded: a block is given only if
PACK_WINDOW_RESERVE stays free beside it in one piece, for the game's own
blocks meanwhile (insider.25: a tester's build from an a30.map read in
place took the window to 114368 KB of 114688, its structure bsp's 6 MB and
its tags' blob of 6 MB and 8 MB at once - the blob is grown in place now,
pack_window_grow). A build refused its room fails ("no room in the memory
window": the backdrop's dark screen says it cannot come), never the C
heap's (scene_pack_big_only) */
enum
{
	PACK_WINDOW_MINIMUM = 256 * 1024,
	PACK_WINDOW_PAGE = 4096,
	PACK_WINDOW_RESERVE = 2 * 1024 * 1024
};

void *platform_contiguous_alloc(unsigned long size, unsigned long alignment, unsigned long physical_address, DWORD protect);
void platform_contiguous_free(void *address);
BOOL platform_is_contiguous(const void *address);
unsigned long platform_contiguous_largest_free(void);
void *platform_contiguous_grow_down(void *address, unsigned long size);

/* whether the window has room for more bytes of the build's, the reserve
left (the first time it has not said in the log) */
static boolean pack_window_room(unsigned long more)
{
	static __thread boolean said;
	unsigned long largest = platform_contiguous_largest_free();

	if (largest >= more && largest - more >= PACK_WINDOW_RESERVE)
		return TRUE;
	if (!said)
		platform_log("scene packs: the memory window has %lu KB free in one piece: %lu KB more for a build would leave "
			"less than %lu KB", largest / 1024, more / 1024, (unsigned long)PACK_WINDOW_RESERVE / 1024);
	said = TRUE;
	return FALSE;
}

/* (the worker's) the build's blocks: their bytes now, their most at once,
and the least the window had free in one piece meanwhile - said at the
build's end (packs_prepare) */
static unsigned long pack_window_held, pack_window_held_most, pack_window_free_least;

static unsigned long pack_window_rounded(unsigned long size)
{
	return (size + PACK_WINDOW_PAGE - 1) & ~(unsigned long)(PACK_WINDOW_PAGE - 1);
}

static void pack_window_note(long change)
{
	unsigned long largest = platform_contiguous_largest_free();

	pack_window_held += (unsigned long)change;
	pack_window_held_most = MAX(pack_window_held_most, pack_window_held);
	pack_window_free_least = MIN(pack_window_free_least, largest);
}

/* (scene_pack_heap_room) whether the C heap has size bytes and 8 MB over:
the system's libraries and the renderer share it, so the backdrop's build takes
from it only what leaves that much */
static boolean pack_heap_room(unsigned long size)
{
	unsigned long in_use, capacity;

	platform_heap_usage(&in_use, &capacity);
	return capacity > in_use && capacity - in_use >= size + 8ul * 1024 * 1024;
}

static void *pack_window_alloc(unsigned long size)
{
	void *data;

	if (size < PACK_WINDOW_MINIMUM)
		return NULL;
	size = pack_window_rounded(size);
	if (!pack_window_room(size))
		return NULL;
	/* (0xFFFFFFFF: anywhere; 4: PAGE_READWRITE) */
	data = platform_contiguous_alloc(size, PACK_WINDOW_PAGE, 0xFFFFFFFFUL, 4);
	if (data)
		pack_window_note((long)size);
	return data;
}

/* (scene_pack_big_grow) a block of pack_window_alloc's grown down into the
free pages below it, its bytes moved to its new start */
static void *pack_window_grow(void *data, unsigned long size, unsigned long new_size)
{
	unsigned char *grown;

	if (!platform_is_contiguous(data) || new_size <= size || !pack_window_room(new_size - size))
		return NULL;
	grown = platform_contiguous_grow_down(data, new_size);
	if (grown && grown != data)
		memmove(grown, data, size);
	if (grown)
		pack_window_note((long)(pack_window_rounded(new_size) - pack_window_rounded(size)));
	return grown;
}

static void pack_window_free(void *data, unsigned long size)
{
	if (data && platform_is_contiguous(data))
	{
		platform_contiguous_free(data);
		pack_window_note(-(long)pack_window_rounded(size));
	}
	else
		free(data);
}

boolean (*scene_packs_build_gate)(char const *name, char *why, long why_size) = NULL;

static void packs_prepare(struct scene_pack_slot **slots, short count, unsigned char *scratch, unsigned long scratch_size,
	boolean only_first, boolean shared, short *left)
{
	struct scene_pack_slot *need[MAXIMUM_SCENE_PACK_SLOTS];
	short index;

	if (left)
		*left = 0;
	for (index = 0; index < count; index++)
	{
		need[index] = NULL;
		if (!slots[index] || scene_packs.cancel)
			continue;
		if (pack_current(slots[index]))
		{
			state_set(slots[index], _scene_pack_state_ready);
			continue;
		}
		/* (a look of another machine's in a game: built in a lobby alone) */
		if (slots[index]->load_only)
		{
			platform_log("scene packs: %s: not built here: %s", slots[index]->name, slots[index]->why);
			state_set(slots[index], _scene_pack_state_failed);
			continue;
		}
		if (scene_packs_build_gate && !scene_packs_build_gate(slots[index]->name, slots[index]->why, sizeof(slots[index]->why)))
		{
			platform_log("scene packs: %s: not built: %s", slots[index]->name, slots[index]->why);
			state_set(slots[index], _scene_pack_state_failed);
			continue;
		}
		need[index] = slots[index];
	}
	for (;;)
	{
		struct scene_pack_recipe const *recipes[MAXIMUM_SCENE_PACK_SLOTS];
		char const *paths[MAXIMUM_SCENE_PACK_SLOTS];
		struct scene_pack_slot *group[MAXIMUM_SCENE_PACK_SLOTS];
		short group_slot_index[MAXIMUM_SCENE_PACK_SLOTS];
		char map[SCENE_PACK_NAME_SIZE];
		short lead, group_count = 0;
		boolean built;
		boolean retried = FALSE;

		for (lead = 0; lead < count && !need[lead]; lead++)
			;
		if (lead == count || scene_packs.cancel)
			break;
		CreateDirectoryA(SCENE_PACKS_FOLDER, NULL);
		/* (a Custom Edition map's: with the others waiting whose maps are the
		same list in the same folder - command_covenant's and
		command_dropships' b40 -, the map read and converted once for them:
		scene_pack_build_custom_edition_shared) */
		if (need[lead]->recipe->custom_edition_map_count)
		{
			struct scene_pack_slot *slot = need[lead];
			struct scene_pack_recipe const *shared_recipes[MAXIMUM_SCENE_PACK_SLOTS];
			char const *shared_paths[MAXIMUM_SCENE_PACK_SLOTS];
			struct scene_pack_slot *shared_slots[MAXIMUM_SCENE_PACK_SLOTS];
			short shared_count = 0;
			short member;

			need[lead] = NULL;
			shared_slots[shared_count] = slot;
			shared_recipes[shared_count] = slot->recipe;
			shared_paths[shared_count++] = slot->path;
			for (index = lead + 1; index < count; index++)
			{
				struct scene_pack_recipe const *other = need[index] ? need[index]->recipe : NULL;

				if (!other || !recipes_share_custom_edition_maps(slot->recipe, other))
					continue;
				shared_slots[shared_count] = need[index];
				shared_recipes[shared_count] = other;
				shared_paths[shared_count++] = need[index]->path;
				need[index] = NULL;
			}
			for (member = 0; member < shared_count; member++)
			{
				platform_log("scene packs: %s: building it (%s)%s", shared_slots[member]->name, shared_slots[member]->why,
					shared_count > 1 ? (member ? ", the map read for the pack before it" : ", its map read once for the next") : "");
				scene_packs_build_results[member].progress = 0;
				shared_slots[member]->progress = &scene_packs_build_results[member].progress;
			}
			/* (its map's tags - 6 to 8 MB, and 4 MB of room past them - and
			the pack's blob in the memory window, as the backdrop's build
			has them, the C heap only when the window has no room: behind
			the live backdrop the tag cache has 9 MB free and the Vita's C
			heap 14 MB, in pieces - 1.1.1 RC2's model packs "not built:
			there is no memory for the pack", or for the map's tags) */
			scene_pack_big_alloc = pack_window_alloc;
			scene_pack_big_free = pack_window_free;
			scene_pack_big_grow = pack_window_grow;
			scene_pack_big_only = FALSE;
			scene_pack_scratch_alloc = pack_window_alloc;
			scene_pack_scratch_free = pack_window_free;
			pack_window_held = pack_window_held_most = 0;
			pack_window_free_least = platform_contiguous_largest_free();
			built = scene_pack_build_custom_edition_shared(shared_recipes, shared_count, recipe_directory(slot->recipe),
				shared_paths, scratch, scratch_size, &scene_packs.cancel, scene_packs_build_results);
			if (pack_window_held_most)
			{
				platform_log("scene packs: %s's build: %lu KB of the memory window at most at once, %lu KB of it free "
					"in one piece at the least", slot->name, pack_window_held_most / 1024, pack_window_free_least / 1024);
			}
			scene_pack_scratch_alloc = NULL;
			scene_pack_scratch_free = NULL;
			scene_pack_big_alloc = NULL;
			scene_pack_big_free = NULL;
			scene_pack_big_grow = NULL;
			(void)built;
			for (member = 0; member < shared_count; member++)
			{
				/* (stopped to make way for another: built again later) */
				if (scene_packs.cancel && scene_packs.job.preempted)
				{
					shared_slots[member]->progress = NULL;
					state_set(shared_slots[member], _scene_pack_state_failed);
					continue;
				}
				state_set(shared_slots[member], pack_built(shared_slots[member], &scene_packs_build_results[member],
					!scene_packs_build_results[member].why[0], (short)(shared_count - 1)) ? _scene_pack_state_ready :
					_scene_pack_state_failed);
			}
			if (only_first)
				break;
			continue;
		}
		if (!build_map_choose(need, count, lead, shared, map, sizeof(map)))
		{
			struct scene_pack_slot *slot = need[lead];

			need[lead] = NULL;
			snprintf(slot->why, sizeof(slot->why), "none of its maps (%s...) is in the maps folder", slot->recipe->maps[0]);
			platform_log("scene packs: %s: not built: %s", slot->name, slot->why);
			state_set(slot, _scene_pack_state_failed);
			if (only_first)
				break;
			continue;
		}
		for (index = lead; index < count; index++)
		{
			unsigned long long hash;

			if (need[index] && !need[index]->recipe->custom_edition_map_count &&
				!(recipe_map_index(need[index]->recipe, map) < 32 &&
					(need[index]->maps_lacking & (1UL << recipe_map_index(need[index]->recipe, map)))) &&
				scene_pack_source_identity(need[index]->recipe, recipe_directory(need[index]->recipe), map, &hash))
			{
				group[group_count] = need[index];
				group_slot_index[group_count] = index;
				recipes[group_count] = need[index]->recipe;
				paths[group_count] = need[index]->path;
				need[index]->progress = &scene_packs_build_results[group_count].progress;
				scene_packs_build_results[group_count].progress = 0;
				platform_log("scene packs: %s: building it (%s) from %s%s", need[index]->name, need[index]->why, map,
					scene_pack_source_seekable(recipe_directory(need[index]->recipe), map) ? ", read in place" : "");
				group_count++;
				need[index] = NULL;
			}
		}
		/* (the menus' backdrop's build - its structure bsp and the pack it
		makes, 10 MB and more - in the memory window, which has room at the
		main menu, not the C heap, which on the Vita has not) */
		for (index = 0; index < group_count && !recipes[index]->backdrop; index++)
			;
		if (index < group_count)
		{
			scene_pack_big_alloc = pack_window_alloc;
			scene_pack_big_free = pack_window_free;
			scene_pack_big_grow = pack_window_grow;
			scene_pack_big_only = TRUE;
			scene_pack_heap_room = pack_heap_room;
		}
		/* (a source map's tag data larger than the tag cache's free room -
the menus' backdrop loaded beside the menus takes 8.7 MB of it - read into
the memory window, not the C heap) */
		scene_pack_scratch_alloc = pack_window_alloc;
		scene_pack_scratch_free = pack_window_free;
		pack_window_held = pack_window_held_most = 0;
		pack_window_free_least = platform_contiguous_largest_free();
		built = scene_pack_build_many(recipes, group_count, map, recipe_directory(recipes[0]), paths, scratch, scratch_size,
			&scene_packs.cancel, scene_packs_build_results);
		if (pack_window_held_most)
		{
			platform_log("scene packs: %s's build: %lu KB of the memory window at most at once, %lu KB of it free in one "
				"piece at the least", group[0]->name, pack_window_held_most / 1024, pack_window_free_least / 1024);
		}
		scene_pack_scratch_alloc = NULL;
		scene_pack_scratch_free = NULL;
		scene_pack_big_alloc = NULL;
		scene_pack_big_free = NULL;
		scene_pack_big_grow = NULL;
		scene_pack_big_only = FALSE;
		scene_pack_heap_room = NULL;
		(void)built;
		for (index = 0; index < group_count; index++)
		{
			boolean this_built = !scene_packs_build_results[index].why[0];

			/* (stopped to make way for another: built again later) */
			if (scene_packs.cancel && scene_packs.job.preempted)
			{
				group[index]->progress = NULL;
				continue;
			}
			/* (the map lacks one of its tags - a recipe's maps hold its tags
			in the order they are named, but the map chosen first is the one
			read in place, not always the first named - another of its maps
			is tried before it fails) */
			if (!this_built && !strncmp(scene_packs_build_results[index].why, "the map has no ", 15) &&
				recipe_map_index(group[index]->recipe, map) < 32)
			{
				short tried = recipe_map_index(group[index]->recipe, map);

				group[index]->maps_lacking |= 1UL << tried;
				if (recipe_maps_left(group[index]) > 0)
				{
					platform_log("scene packs: %s: %s lacks a tag of it (%s): another of its maps next", group[index]->name,
						map, scene_packs_build_results[index].why);
					group[index]->progress = NULL;
					need[group_slot_index[index]] = group[index];
					retried = TRUE;
					continue;
				}
			}
			state_set(group[index], pack_built(group[index], &scene_packs_build_results[index], this_built,
				(short)(group_count - 1)) ? _scene_pack_state_ready : _scene_pack_state_failed);
		}
		if (only_first && !retried)
			break;
	}
	for (index = 0; left && index < count; index++)
	{
		if (need[index])
			(*left)++;
	}
}

/* ---------- a pack's data checked once

A pack's data (its pixels and samples: up to 36 MB, covenant_ai's) is read
whole for its CRC once: after it is built, or the first time it is loaded
(or, for a prebuild, in the background), a record of the file then checked
is kept beside it (t:\packs\<name>.ok: its size and time, as the file
system gives them, and its header's CRCs). A later load whose file has that
size, time and header reads its tags and checks them as ever (their CRC,
their move, the tag check) but not its data again - the first Forge game
with every pack on read 60 MB from the memory card at Forge's start, no
frame for well over 8 s. A file written again (a build, a copy, a damage
that rewrites it) has another time or size: checked whole again. */

static void stamp_path(struct scene_pack_slot const *slot, char *path, long size)
{
	snprintf(path, (size_t)size, "%s.ok", slot->path);
}

/* the pack file's size and time, as the file system gives them: FALSE if
it cannot say */
static boolean pack_file_identity(struct scene_pack_slot const *slot, unsigned long *size, unsigned long *seconds,
	unsigned long *nanoseconds)
{
	return halo_file_identity(slot->path, size, seconds, nanoseconds) == 0;
}

/* whether the pack file (its header in slot->info) is the one whose data
was checked: its record there and the same */
static boolean stamp_valid(struct scene_pack_slot const *slot)
{
	char path[128];
	char text[160];
	unsigned long size, seconds, nanoseconds;
	unsigned long stamp_size = 0, stamp_seconds = 0, stamp_nanoseconds = 0, stamp_data_crc = 0, stamp_tags_crc = 0;
	FILE *file;
	size_t length;

	/* (built in memory: no record, its data checked at its load) */
	if (slot->memory || !pack_file_identity(slot, &size, &seconds, &nanoseconds))
		return FALSE;
	stamp_path(slot, path, sizeof(path));
	file = fopen(path, "rb");
	if (!file)
		return FALSE;
	length = fread(text, 1, sizeof(text) - 1, file);
	fclose(file);
	text[length] = 0;
	return sscanf(text, "HCEVPACKOK %lu %lu %lu %lx %lx", &stamp_size, &stamp_seconds, &stamp_nanoseconds, &stamp_data_crc,
		&stamp_tags_crc) == 5 && stamp_size == size && stamp_seconds == seconds && stamp_nanoseconds == nanoseconds &&
		size == slot->info.file_size && stamp_data_crc == slot->info.data_crc && stamp_tags_crc == slot->info.tags_crc;
}

/* the record of the pack file whose data was just checked (as its header in
slot->info says) */
static void stamp_write(struct scene_pack_slot const *slot)
{
	char path[128];
	unsigned long size, seconds, nanoseconds;
	FILE *file;

	if (slot->memory)
		return;
	stamp_path(slot, path, sizeof(path));
	if (!pack_file_identity(slot, &size, &seconds, &nanoseconds) || size != slot->info.file_size)
	{
		remove(path);
		return;
	}
	file = fopen(path, "wb");
	if (!file)
		return;
	fprintf(file, "HCEVPACKOK %lu %lu %lu %08lx %08lx\n", size, seconds, nanoseconds, slot->info.data_crc, slot->info.tags_crc);
	fclose(file);
}

static void stamp_remove(struct scene_pack_slot const *slot)
{
	char path[128];

	if (slot->memory)
		return;
	stamp_path(slot, path, sizeof(path));
	remove(path);
}

/* (the worker, a prebuild's job) the pack's data checked now if it has no
record yet, in the background, so that its load is quick when it is
wanted: FALSE if it is damaged (deleted, to be built again) */
static boolean pack_data_verify(struct scene_pack_slot *slot)
{
	FILE *file;
	boolean good;

	if (stamp_valid(slot) || slot->in_source)
		return TRUE;
	file = slot_open_read(slot);
	good = file && scene_pack_open_file(file, &slot->info, slot->why, sizeof(slot->why)) &&
		scene_pack_data_check(file, &slot->info, slot->why, sizeof(slot->why));
	if (file)
		fclose(file);
	if (scene_packs.cancel)
		return TRUE;
	if (good)
	{
		stamp_write(slot);
		platform_log("scene packs: %s: its data checked in the background (%lu KB)", slot->name, slot->info.data_size / 1024);
	}
	else
	{
		platform_log("scene packs: %s: refused: %s", slot->name, slot->why);
		stamp_remove(slot);
		if (slot->memory)
			slot_memory_free(slot);
		else
			remove(slot->path);
	}
	return good;
}

/* (the worker; or the caller of scene_packs_load_now) the slot's pack,
built and current, read into room (room_size bytes) and checked there (the
pack opened once, its tags read once and checked as read, its data's CRC by
the same handle, which then serves its reads: scene_pack_load_file), given
the job's tag indices, salt and file offsets: staged. Otherwise full (no
room: the tag cache, the table, the file range) or refused (damaged) */
static void pack_stage(struct scene_pack_slot *slot, unsigned char *room, unsigned long room_size)
{
	unsigned long long started = vita_host_time_us();
	FILE *file;
	long count;
	boolean data_checked, loaded;

	slot->full = slot->refused = FALSE;
	file = slot_open_read(slot);
	if (!file || !slot_open_file(slot, file, &slot->info, slot->why, sizeof(slot->why)))
	{
		if (file)
			fclose(file);
		else
			snprintf(slot->why, sizeof(slot->why), "it cannot be read");
		slot->refused = TRUE;
		return;
	}
	if (slot->info.recipe_hash != slot->recipe->hash || slot->info.builder_version != SCENE_PACK_BUILDER_VERSION)
	{
		fclose(file);
		snprintf(slot->why, sizeof(slot->why), "it changed after it was checked");
		slot->refused = TRUE;
		return;
	}
	if (slot->info.tags_size > room_size || !scene_packs.job.table_room || slot->info.data_size > scene_packs.job.file_room)
	{
		fclose(file);
		snprintf(slot->why, sizeof(slot->why), slot->info.tags_size > room_size ? "the tag cache has %lu KB free for its %lu KB" :
			!scene_packs.job.table_room ? "as many packs as a map takes are loaded (%lu, %lu)" :
			"the packs loaded hold as many pixels and samples as the game reads (%lu, %lu)", room_size / 1024,
			slot->info.tags_size / 1024);
		slot->full = TRUE;
		return;
	}
	/* (one left in its source: its data is the copy's, read as it is
	wanted) */
	data_checked = stamp_valid(slot) || slot->in_source;
	/* (the menus' backdrop's holds a structure bsp and a scenario's copy:
	menu_backdrop.c) */
	tag_validate_pack_allow_structure(slot->recipe->backdrop);
	/* (a Halo 2 model's graph, of a level this machine made: as that level is) */
	tag_validate_allow_tool_maximums(slot->recipe->h2_levels);
	loaded = scene_pack_load_file_checked(file, &slot->info, room, data_checked, slot->why, sizeof(slot->why));
	tag_validate_allow_tool_maximums(FALSE);
	tag_validate_pack_allow_structure(FALSE);
	if (!loaded)
	{
		fclose(file);
		csmemset(room, 0xCD, slot->info.tags_size);
		slot->refused = TRUE;
		return;
	}
	/* (a look's: the stamp's time is the pack's last use, its own the identity the
	stamp records: player_looks.c's oldest go first) */
	if (!data_checked || !strncmp(slot->name, "h3_", 3))
		stamp_write(slot);
	scene_pack_instances(room, &count);
	if (count <= 0 || scene_packs.job.first_index < 0 || scene_packs.job.first_index > 0x7FFF - count)
	{
		fclose(file);
		csmemset(room, 0xCD, slot->info.tags_size);
		snprintf(slot->why, sizeof(slot->why), "the map's %ld tags and its %ld are too many for a tag table",
			scene_packs.job.first_index, count);
		slot->refused = TRUE;
		return;
	}
	scene_pack_rebase(room, scene_packs.job.first_index, scene_packs.job.salt, (long)scene_packs.job.file_base);
	slot->tags = room;
	slot->file = file;
	slot->staged_first_index = scene_packs.job.first_index;
	slot->staged_salt = scene_packs.job.salt;
	slot->staged_file_base = scene_packs.job.file_base;
	slot->staged = TRUE;
	platform_log("scene packs: %s: read and checked on the %s in %.1f ms (%lu KB of tags, %lu KB of pixels and samples%s)",
		slot->name, scene_packs_on_worker ? "worker" : "game thread", (double)(vita_host_time_us() - started) / 1000.0,
		slot->info.tags_size / 1024, slot->info.data_size / 1024,
		data_checked ? ", checked before: the file unchanged since" : ", checked whole");
}

/* a staged pack let go (not to be loaded now): its tag cache room the free
room's again, its file closed */
static void pack_unstage(struct scene_pack_slot *slot)
{
	if (!slot->staged)
		return;
	csmemset(slot->tags, 0xCD, slot->info.tags_size);
	if (slot->file)
		fclose(slot->file);
	slot->file = NULL;
	slot->tags = NULL;
	slot->staged = FALSE;
}

/* (the worker thread) its job: its slots checked and built (the slot it
loads, and those sharing a read with it, first), that slot staged, then
the others built */
static void *worker_thread(void *context)
{
	struct scene_pack_slot *slots[MAXIMUM_SCENE_PACK_SLOTS];
	struct scene_pack_slot *load = scene_packs.job.load != NONE ? &scene_packs.packs[scene_packs.job.load] : NULL;
	short index, left = 0;

	(void)context;
	(void)left;
	scene_packs_on_worker = TRUE;
#ifdef HALO_VITA
	/* (below the game's threads; a prebuild's lower still) */
	vita_host_thread_priority_set(scene_packs.job.low ? 191 : 175);
#endif
	for (index = 0; index < scene_packs.job.slot_count; index++)
		slots[index] = &scene_packs.packs[scene_packs.job.slots[index]];
	/* (a slot to load: built, with those that share its read, if it must
	be - it is the job's first slot then -, and staged, the job done (the
	others' builds the next job's, once it is loaded); else every slot's
	builds) */
	if (load)
	{
		if (state_get(load) == _scene_pack_state_building && scene_packs.job.slot_count && slots[0] == load)
			packs_prepare(slots, scene_packs.job.slot_count, scene_packs.scratch, scene_packs.scratch_size, TRUE, FALSE, &left);
		if (!scene_packs.cancel && state_get(load) == _scene_pack_state_ready)
			pack_stage(load, scene_packs.scratch, scene_packs.scratch_size);
	}
	else if (scene_packs.job.slot_count)
	{
		/* (a prebuild's job: its first slot's read alone, those sharing it
		with it; the next read the next job's - a pack built meanwhile is
		loaded between them) */
		packs_prepare(slots, scene_packs.job.slot_count, scene_packs.scratch, scene_packs.scratch_size, scene_packs.job.low,
			TRUE, NULL);
		/* (a prebuild's: the data of each pack ready checked now, in the
		background, if it never was: its load is then quick) */
		for (index = 0; scene_packs.job.low && index < scene_packs.job.slot_count && !scene_packs.cancel; index++)
		{
			if (state_get(slots[index]) == _scene_pack_state_ready && !pack_data_verify(slots[index]))
				state_set(slots[index], _scene_pack_state_building);
		}
	}
	__atomic_store_n(&scene_packs.job.done, TRUE, __ATOMIC_RELEASE);
	return NULL;
}

/* (scene_pack_io_hook) a build's or a load's read or write done: paced in
the tests (slow_io_pace; the harness's card, HALO_IO_THROTTLE_KBPS, held for
it as for the game's own calls); on the worker, paused while the game wants
it to (a map copied to the cache partition, a network game; a prebuild also
while the game's own reads are waiting), and every build's and load's reads
and writes on the worker given the card's turns: after each GIVE_WAY_BYTES
read or GIVE_WAY_WRITE_BYTES written a pause, then a wait while another
thread's file call is under way or just ended
(platform_file_foreground_busy, as a map copy's pieces wait: xbox_files.c),
up to GIVE_WAY_WAIT_MS. The memory card serves one request at a time:
insider.25's backdrop build from an a30.map read in place, at the card's
full speed, held the game thread's file calls (117 looks at the maps'
attributes, 1200 ms in one frame) and then, in one 9 MB write of its tags,
the network thread's (which held its lock, the game thread waiting on it)
for over 8 s - the watchdog. Each pause also counts as progress for the
watchdog (halo_progress_heartbeat): a build moving */
enum
{
	/* (a memory card's. A PC's disk serves everyone at once: 16 KB at a time, 2 ms
	each, were 2 s of a look's 30 MB pack) */
#ifdef HALO_VITA
	GIVE_WAY_BYTES = 64 * 1024,
	GIVE_WAY_WRITE_BYTES = 16 * 1024,
#else
	GIVE_WAY_BYTES = 4 * 1024 * 1024,
	GIVE_WAY_WRITE_BYTES = 1024 * 1024,
#endif
	GIVE_WAY_PAUSE_MS = 2,
	GIVE_WAY_WAIT_MS = 40
};

void platform_file_card_hold(unsigned long long bytes, int write);
int platform_file_foreground_busy(void);

static void worker_io(unsigned long bytes, boolean source, boolean write)
{
	static __thread unsigned long since_yield, since_give_way;
	int cache_files_reads_pending(void);

	slow_io_pace(bytes, source);
	platform_file_card_hold(bytes, write);
	/* (a pack read on the game thread - scene_packs_load_now at a map's
	load - is progress, not a hang: the Vita's watchdog) */
	if (!scene_packs_on_worker)
	{
		halo_progress_heartbeat();
		return;
	}
	/* (a pack wanted now pauses only its source map's reads, the heavy
	part: its own pack's few megabytes are read meanwhile, its scene not
	held for a whole map's copy) */
	while (!scene_packs.cancel && ((__atomic_load_n(&scene_packs.pause_builds, __ATOMIC_ACQUIRE) &&
		(source || scene_packs.job.low)) ||
		(scene_packs.job.low && __atomic_load_n(&scene_packs.pause_prebuilds, __ATOMIC_ACQUIRE))))
	{
		__atomic_store_n(&scene_packs.held, 1, __ATOMIC_RELEASE);
		Sleep(20);
	}
	__atomic_store_n(&scene_packs.held, 0, __ATOMIC_RELEASE);
	/* (every build's and load's on the worker: the card's turns - a
	write's sooner, the card's writes as slow as 750 KB/s) */
	since_give_way += write ? bytes * (GIVE_WAY_BYTES / GIVE_WAY_WRITE_BYTES) : bytes;
	if (since_give_way >= GIVE_WAY_BYTES)
	{
		long waited = 0;

		since_give_way = 0;
		halo_progress_heartbeat();
		Sleep(GIVE_WAY_PAUSE_MS);
		while (!scene_packs.cancel && waited < GIVE_WAY_WAIT_MS && platform_file_foreground_busy())
		{
			Sleep(1);
			waited++;
		}
	}
	if (scene_packs.job.low || __atomic_load_n(&scene_packs.card_shared, __ATOMIC_ACQUIRE))
	{
		since_yield += bytes;
		if (since_yield >= 128 * 1024)
		{
			since_yield = 0;
			/* (the game's reads first: a texture or a sound waiting) */
			while (!scene_packs.cancel && scene_packs.job.low && cache_files_reads_pending())
				Sleep(4);
			Sleep(1);
			/* (the card shared with a map's copy: a turn for the copy's
			32 KB pieces (xbox_files.c) after each 128 KB, the copy never
			stopped for the build) */
			if (__atomic_load_n(&scene_packs.card_shared, __ATOMIC_ACQUIRE))
				Sleep(SHARED_CARD_PAUSE_MS);
		}
	}
}

/* the worker waited for (stopped first if stop) */
static void build_thread_join(boolean stop)
{
	short index;

	if (!scene_packs.thread_running)
		return;
	if (stop)
		scene_packs.cancel = TRUE;
	pthread_join(scene_packs.thread, NULL);
	/* (its scratch the free room's again, but a pack it staged) */
	if (scene_packs.scratch && scene_packs.scratch_size)
	{
		struct scene_pack_slot *load = scene_packs.job.load != NONE ? &scene_packs.packs[scene_packs.job.load] : NULL;
		unsigned long staged = load && load->staged ?
			(load->info.tags_size + SCENE_PACK_ALIGNMENT - 1) & ~(unsigned long)(SCENE_PACK_ALIGNMENT - 1) : 0;

		if (stop && load)
		{
			pack_unstage(load);
			staged = 0;
		}
		if (scene_packs.scratch_size > staged)
			csmemset(scene_packs.scratch + staged, 0xCD, scene_packs.scratch_size - staged);
	}
	/* (a job stopped to make way: what it had not built, to build again) */
	for (index = 0; index < scene_packs.job.slot_count; index++)
	{
		struct scene_pack_slot *slot = &scene_packs.packs[scene_packs.job.slots[index]];

		slot->progress = NULL;
		if (scene_packs.job.preempted && state_get(slot) == _scene_pack_state_building)
			platform_log("scene packs: %s: its build makes way for a pack wanted now", slot->name);
	}
	scene_packs.thread_running = FALSE;
	scene_packs.held = FALSE;
	scene_packs.cancel = FALSE;
	scene_packs.scratch = NULL;
	scene_packs.scratch_size = 0;
	scene_packs.job.slot_count = 0;
	scene_packs.job.load = NONE;
	scene_packs.job.done = FALSE;
	scene_packs.job.preempted = FALSE;
	validate_room_tell();
}

/* the game's table and file range as the next pack loaded finds them: its
first tag index, its salt, its file offsets, whether there is room */
static void table_next(long *first_index, long *salt, unsigned long *file_base, boolean *table_room, unsigned long *file_room)
{
	long existing_count = 0, index, highest = 0;
	void *existing = cache_files_tag_instances(&existing_count);

	for (index = 0; existing && index < existing_count; index++)
	{
		long instance_salt = (long)(*(unsigned long *)((unsigned char *)existing + index * TAG_INSTANCE_BYTES + 12) >> 16);

		if (instance_salt > highest)
			highest = instance_salt;
	}
	highest = MAX((highest + 1) & 0x7FFF, scene_packs.next_salt);
	if (highest <= 0 || highest > 0x7FFF)
		highest = 1;
	*first_index = existing ? existing_count : NONE;
	*salt = highest;
	*file_base = scene_packs.file_used;
	*table_room = existing && scene_packs.table_count < MAXIMUM_LOADED_SCENE_PACKS;
	*file_room = SCENE_PACK_FILE_RANGE_BYTES - scene_packs.file_used;
}

/* whether a slot is wanted loaded now (not a prebuild's, not let go) */
static boolean slot_wanted_loaded(struct scene_pack_slot const *slot)
{
	return !slot->build_only && !slot->release_wanted;
}

/* whether a ready slot's load may be tried (not waiting for room that has
not changed since) */
static boolean slot_load_due(struct scene_pack_slot const *slot)
{
	return !slot->full || slot->full_reserved != scene_packs.reserved || slot->full_tables != scene_packs.table_count;
}

/* the worker given its next job, if it is free: the first pack wanted
loaded (with the builds that can share its read), else every prebuild
(paced, paused while the game is busy) */
static void build_thread_start(void)
{
	short index, load = NONE;
	pthread_attr_t attributes;
	unsigned char *room, *room_end;
	boolean low = TRUE;

	if (scene_packs.thread_running)
		return;
	scene_packs.job.slot_count = 0;
	for (index = 0; index < scene_packs.pack_count && load == NONE; index++)
	{
		struct scene_pack_slot *slot = &scene_packs.packs[index];
		short state = state_get(slot);

		if (slot_wanted_loaded(slot) && (state == _scene_pack_state_building ||
			(state == _scene_pack_state_ready && slot_load_due(slot))))
		{
			load = index;
		}
	}
	if (load != NONE)
	{
		low = FALSE;
		if (state_get(&scene_packs.packs[load]) == _scene_pack_state_building)
			scene_packs.job.slots[scene_packs.job.slot_count++] = load;
	}
	for (index = 0; index < scene_packs.pack_count; index++)
	{
		if (index != load && state_get(&scene_packs.packs[index]) == _scene_pack_state_building)
			scene_packs.job.slots[scene_packs.job.slot_count++] = index;
	}
	/* (a prebuild alone waits while the game is busy) */
	if (load == NONE && (!scene_packs.job.slot_count || scene_packs.pause_prebuilds || scene_packs.pause_builds))
	{
		scene_packs.job.slot_count = 0;
		return;
	}
	room = tag_cache_room(&room_end);
	scene_packs.scratch = room;
	scene_packs.scratch_size = (unsigned long)(room_end - room);
	scene_packs.job.load = load;
	scene_packs.job.low = low;
	scene_packs.job.done = FALSE;
	scene_packs.job.preempted = FALSE;
	table_next(&scene_packs.job.first_index, &scene_packs.job.salt, &scene_packs.job.file_base, &scene_packs.job.table_room,
		&scene_packs.job.file_room);
	scene_packs.cancel = FALSE;
	pthread_attr_init(&attributes);
	pthread_attr_setstacksize(&attributes, BUILD_THREAD_STACK_BYTES);
	if (pthread_create(&scene_packs.thread, &attributes, worker_thread, NULL) == 0)
	{
		scene_packs.thread_running = TRUE;
		validate_room_tell();
	}
	else
	{
		for (index = 0; index < scene_packs.job.slot_count; index++)
		{
			struct scene_pack_slot *slot = &scene_packs.packs[scene_packs.job.slots[index]];

			snprintf(slot->why, sizeof(slot->why), "no thread to build it");
			state_set(slot, _scene_pack_state_failed);
		}
		if (load != NONE)
		{
			snprintf(scene_packs.packs[load].why, sizeof(scene_packs.packs[load].why), "no thread to load it");
			state_set(&scene_packs.packs[load], _scene_pack_state_failed);
		}
		scene_packs.job.slot_count = 0;
		scene_packs.job.load = NONE;
		scene_packs.scratch = NULL;
		scene_packs.scratch_size = 0;
	}
	pthread_attr_destroy(&attributes);
}

/* (the game thread, the top of a frame) a staged pack put in the game: its
indices made the table's now if the table changed since it was staged, its
buffers registered, the table grown, its bytes reserved. Cheap: no read,
no check (the worker made them). TRUE if loaded; FALSE, unstaged, if the
table has no room for it now */
static boolean pack_commit(struct scene_pack_slot *slot)
{
	unsigned long long started = vita_host_time_us();
	unsigned char *room, *room_end;
	long first_index, salt, existing_count, count;
	unsigned long file_base, file_room;
	boolean table_room;
	void *existing;
	unsigned char *table, *instances;

	room = tag_cache_room(&room_end);
	table_next(&first_index, &salt, &file_base, &table_room, &file_room);
	existing = cache_files_tag_instances(&existing_count);
	instances = scene_pack_instances(slot->tags, &count);
	/* (packs let go since it was staged: the room begins lower now - read
	there again, by the next job) */
	if (slot->tags != room)
	{
		pack_unstage(slot);
		return FALSE;
	}
	if (!existing || !table_room || slot->info.data_size > file_room ||
		existing_count > 0x7FFF - count || !(table = malloc((unsigned long)(existing_count + count) * TAG_INSTANCE_BYTES)))
	{
		snprintf(slot->why, sizeof(slot->why), "the game's table or tag cache changed before it could be loaded");
		slot->full = TRUE;
		slot->full_reserved = scene_packs.reserved;
		slot->full_tables = scene_packs.table_count;
		pack_unstage(slot);
		return FALSE;
	}
	if (first_index != slot->staged_first_index || salt != slot->staged_salt || file_base != slot->staged_file_base)
	{
		platform_log("scene packs: %s: given indices %ld (salt %ld) again, not %ld (salt %ld)", slot->name, first_index, salt,
			slot->staged_first_index, slot->staged_salt);
		scene_pack_rebase_again(slot->tags, slot->staged_first_index, first_index, salt,
			(long)file_base - (long)slot->staged_file_base);
	}
	scene_packs.next_salt = (salt + 1) & 0x7FFF;
	memcpy(table, existing, (unsigned long)existing_count * TAG_INSTANCE_BYTES);
	memcpy(table + existing_count * TAG_INSTANCE_BYTES, instances, (unsigned long)count * TAG_INSTANCE_BYTES);
	tags_header_register_vertex_and_index_buffers((struct cache_file_tag_header *)slot->tags);
	slot->staged = FALSE;
	slot->full = FALSE;
	slot->bytes = (slot->info.tags_size + SCENE_PACK_ALIGNMENT - 1) & ~(SCENE_PACK_ALIGNMENT - 1);
	slot->first_index = existing_count;
	slot->count = count;
	slot->file_base = file_base;
	scene_packs.file_used = (file_base + slot->info.data_size + SCENE_PACK_RANGE_ALIGNMENT - 1) &
		~(unsigned long)(SCENE_PACK_RANGE_ALIGNMENT - 1);
	if (!scene_packs.original_instances)
	{
		scene_packs.original_instances = existing;
		scene_packs.original_count = existing_count;
	}
	scene_packs.tables[scene_packs.table_count++] = table;
	scene_packs.reserved += slot->bytes;
	validate_room_tell();
	state_set(slot, _scene_pack_state_loaded);
	cache_files_set_tag_instances(table, existing_count + count);
	platform_log("scene packs: %s: loaded from %s in %.2f ms (the game thread's part): %ld tags (%ld to %ld of the "
		"table), %lu KB of the tag cache (%lu KB held by packs, %lu KB free after them), %lu KB of pixels and samples in "
		"its file", slot->name, slot->info.source_map, (double)(vita_host_time_us() - started) / 1000.0,
		count, existing_count, existing_count + count - 1, slot->bytes / 1024,
		scene_packs.reserved / 1024, (unsigned long)(room_end - room - slot->bytes) / 1024, slot->info.data_size / 1024);
	if (slot->wanted_us)
		platform_log("scene packs: %s: loaded %.1f ms after it was wanted", slot->name,
			(double)(vita_host_time_us() - slot->wanted_us) / 1000.0);
	return TRUE;
}

/* (the game thread) a slot whose worker's load refused it: deleted, built
once more, then given up */
static void slot_refused(struct scene_pack_slot *slot)
{
	slot->refused = FALSE;
	platform_log("scene packs: %s: refused: %s", slot->name, slot->why);
	stamp_remove(slot);
	if (slot->memory)
		slot_memory_free(slot);
	else
		remove(slot->path);
	if (!slot->rebuilt)
	{
		slot->rebuilt = TRUE;
		state_set(slot, _scene_pack_state_building);
	}
	else
	{
		state_set(slot, _scene_pack_state_failed);
	}
}

static void packs_release(void);

/* (the game thread) the worker's job done: its staged pack loaded (or let
go, not wanted now), its refusals and waits seen to */
static void job_finish(void)
{
	short load = scene_packs.job.load;
	struct scene_pack_slot *slot = load != NONE ? &scene_packs.packs[load] : NULL;

	build_thread_join(FALSE);
	/* (the packs let go meanwhile go first: a model passed in the preview
	is let go before the next is put above it) */
	packs_release();
	if (!slot)
		return;
	if (slot->staged)
	{
		if (slot_wanted_loaded(slot))
			pack_commit(slot);
		else
			pack_unstage(slot);
	}
	else if (slot->refused)
	{
		slot_refused(slot);
	}
	else if (slot->full)
	{
		slot->full_reserved = scene_packs.reserved;
		slot->full_tables = scene_packs.table_count;
		if (!slot->waiting_said)
			platform_log("scene packs: %s: waits: %s", slot->name, slot->why);
		slot->waiting_said = TRUE;
	}
}

/* whether a Custom Edition recipe's map is one the player turned off (the
settings panel's Modded maps: HALO_MAPS_DISABLED), and why: its pack is
neither offered nor built nor loaded */
static boolean recipe_turned_off(struct scene_pack_recipe const *recipe, char *why, long why_size)
{
	char map[SCENE_PACK_NAME_SIZE];

	if (!recipe->custom_edition_map_count ||
		!scene_pack_source_check(recipe, cache_files_map_directory(), map, sizeof(map), NULL, NULL, 0) ||
		!custom_edition_maps_turned_off(map))
	{
		return FALSE;
	}
	if (why && why_size > 0)
		snprintf(why, (size_t)why_size, "%s.map is turned off (the settings' Modded maps)", map);
	return TRUE;
}

/* a slot for the pack of that recipe (its recipe read), or NULL */
static struct scene_pack_slot *slot_new(char const *name)
{
	struct scene_pack_slot *slot;
	unsigned char *text;
	unsigned long size = 0;
	char why[SCENE_PACK_WHY_SIZE];
	boolean made;

	if (scene_packs.pack_count >= MAXIMUM_SCENE_PACK_SLOTS || !name || strlen(name) >= SCENE_PACK_NAME_SIZE)
		return NULL;
	slot = &scene_packs.packs[scene_packs.pack_count++];
	memset(slot, 0, sizeof(*slot));
	snprintf(slot->name, sizeof(slot->name), "%s", name);
	text = recipe_text(name, &size, &made);
	slot->recipe = malloc(sizeof(struct scene_pack_recipe));
	if (!text || !slot->recipe || !scene_pack_recipe_parse((char const *)text, (long)size, slot->recipe, why, sizeof(why)) ||
		strcmp(slot->recipe->name, name))
	{
		snprintf(slot->why, sizeof(slot->why), "%s", !text ? "its recipe cannot be read" :
			slot->recipe && slot->recipe->name[0] && strcmp(slot->recipe->name, name) ? "its recipe is another pack's" : why);
		state_set(slot, _scene_pack_state_failed);
		platform_log("scene packs: %s: %s", name, slot->why);
	}
	else if ((recipe_mcc_fallback(slot->recipe), recipe_turned_off(slot->recipe, slot->why, sizeof(slot->why))))
	{
		state_set(slot, _scene_pack_state_failed);
		platform_log("scene packs: %s: %s", name, slot->why);
	}
	else
	{
		snprintf(slot->path, sizeof(slot->path), "%s\\%s.pack", SCENE_PACKS_FOLDER, name);
		state_set(slot, _scene_pack_state_building);
	}
	recipe_text_free(text, made);
	return slot;
}

/* whether a loaded pack may go now: no object made of its tags (an object
deleted goes at the objects' next update), none of its sounds playing */
static boolean pack_unused(struct scene_pack_slot const *slot)
{
	struct object_iterator iterator;
	struct object_datum *object;
	unsigned char *instances;
	long count, index;

	object_iterator_new(&iterator, _object_mask_all, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long absolute = object->definition_index & 0xFFFF;

		if (object->definition_index != NONE && absolute >= slot->first_index && absolute < slot->first_index + slot->count)
			return FALSE;
	}
	instances = scene_pack_instances(slot->tags, &count);
	for (index = 0; index < count; index++)
	{
		unsigned char const *instance = instances + index * TAG_INSTANCE_BYTES;

		if (*(unsigned long const *)instance == SOUND_DEFINITION_TAG)
		{
			struct sound_definition *sound = sound_definition_get((long)*(unsigned long const *)(instance + 12));
			long range, permutation;

			for (range = 0; range < sound->pitch_ranges.count; range++)
			{
				struct sound_pitch_range *pitch_range = TAG_BLOCK_GET_ELEMENT(&sound->pitch_ranges, range,
					struct sound_pitch_range);

				for (permutation = 0; permutation < pitch_range->permutations.count; permutation++)
				{
					if (sound_cache_sound_in_use(TAG_BLOCK_GET_ELEMENT(&pitch_range->permutations, permutation,
						struct sound_permutation)))
					{
						return FALSE;
					}
				}
			}
		}
	}
	return TRUE;
}

/* the last loaded pack let go (unused: pack_unused), at the top of a frame:
its pixels and samples out of the caches, its buffers deregistered, the
table before it put back, its tag cache room and file range given back,
its slot freed (wanted again, it is loaded again from its file) */
static void pack_unload(short slot_index)
{
	struct scene_pack_slot *slot = &scene_packs.packs[slot_index];
	unsigned char *instances;
	long count, index;

	instances = scene_pack_instances(slot->tags, &count);
	for (index = 0; index < count; index++)
	{
		unsigned char const *instance = instances + index * TAG_INSTANCE_BYTES;
		unsigned long group_tag = *(unsigned long const *)instance;
		long tag_index = (long)*(unsigned long const *)(instance + 12);

		if (group_tag == BITMAP_GROUP_TAG)
		{
			struct bitmap_group *group = bitmap_group_get(tag_index);
			long bitmap;

			for (bitmap = 0; bitmap < group->bitmaps.count; bitmap++)
				texture_cache_bitmap_delete(TAG_BLOCK_GET_ELEMENT(&group->bitmaps, bitmap, struct bitmap_data));
		}
		else if (group_tag == SOUND_DEFINITION_TAG)
		{
			struct sound_definition *sound = sound_definition_get(tag_index);
			long range, permutation;

			for (range = 0; range < sound->pitch_ranges.count; range++)
			{
				struct sound_pitch_range *pitch_range = TAG_BLOCK_GET_ELEMENT(&sound->pitch_ranges, range,
					struct sound_pitch_range);

				for (permutation = 0; permutation < pitch_range->permutations.count; permutation++)
					sound_cache_sound_delete(TAG_BLOCK_GET_ELEMENT(&pitch_range->permutations, permutation,
						struct sound_permutation));
			}
		}
	}
	tags_header_deregister_vertex_and_index_buffers((struct cache_file_tag_header *)slot->tags);
	/* (the table before it: the one made for the pack loaded before, or the
	map's own) */
	scene_packs.table_count--;
	cache_files_set_tag_instances(scene_packs.table_count ? scene_packs.tables[scene_packs.table_count - 1] :
		scene_packs.original_instances, slot->first_index);
	free(scene_packs.tables[scene_packs.table_count]);
	scene_packs.tables[scene_packs.table_count] = NULL;
	if (!scene_packs.table_count)
	{
		scene_packs.original_instances = NULL;
		scene_packs.original_count = 0;
	}
	while (__atomic_exchange_n(&scene_packs.read_lock, 1, __ATOMIC_ACQUIRE))
		SwitchToThread();
	if (slot->file)
		fclose(slot->file);
	slot->file = NULL;
	__atomic_store_n(&scene_packs.read_lock, 0, __ATOMIC_RELEASE);
	scene_packs.reserved -= slot->bytes;
	if (scene_packs.reserved_before_bsps > scene_packs.reserved)
		scene_packs.reserved_before_bsps = scene_packs.reserved;
	scene_packs.file_used = slot->file_base;
	validate_room_tell();
	csmemset(slot->tags, 0xCD, slot->bytes);
	platform_log("scene packs: %s: let go (%lu KB of the tag cache given back, %lu KB held by packs)", slot->name,
		slot->bytes / 1024, scene_packs.reserved / 1024);
	if (slot->recipe)
		free(slot->recipe);
	slot_memory_free(slot);
	memmove(slot, slot + 1, (size_t)(scene_packs.pack_count - slot_index - 1) * sizeof(*slot));
	scene_packs.pack_count--;
	memset(&scene_packs.packs[scene_packs.pack_count], 0, sizeof(*slot));
}

/* the packs asked to go let go, the last loaded first, while the last one
loaded is one of them and unused */
static void packs_release(void)
{
	for (;;)
	{
		short index, last = NONE;

		for (index = 0; index < scene_packs.pack_count; index++)
		{
			struct scene_pack_slot const *slot = &scene_packs.packs[index];

			if (state_get(slot) == _scene_pack_state_loaded &&
				(last == NONE || slot->first_index > scene_packs.packs[last].first_index))
			{
				last = index;
			}
		}
		if (last == NONE || !scene_packs.packs[last].release_wanted || !pack_unused(&scene_packs.packs[last]))
			return;
		pack_unload(last);
	}
}

/* ---------- public code */

static short pack_want(
	char const *name,
	boolean load_only)
{
	struct scene_pack_slot *slot;
	long count;

	if (!scene_packs_enabled() || !name || !*name || cache_file_tag_data_size() <= 0 ||
		!packs_beside_map_allowed() || !cache_files_tag_instances(&count))
	{
		return _scene_pack_state_none;
	}
	slot = slot_find(name);
	if (!slot)
	{
		slot = slot_new(name);
		if (!slot)
			return _scene_pack_state_failed;
		slot->load_only = load_only;
		build_thread_start();
	}
	/* (one whose build had no memory, let go and wanted again: built
	again - the memory may be there now; once a want, never in a loop) */
	if (!slot_wanted_loaded(slot) && slot->build_short && state_get(slot) == _scene_pack_state_failed)
	{
		slot->build_short = FALSE;
		platform_log("scene packs: %s: building it again (before: %s)", name, slot->why);
		snprintf(slot->why, sizeof(slot->why), "its build had no memory before");
		slot->progress = NULL;
		state_set(slot, _scene_pack_state_building);
		slot->build_only = FALSE;
		slot->release_wanted = FALSE;
		slot->wanted_us = vita_host_time_us();
		build_thread_start();
		return state_get(slot);
	}
	/* (one built only, wanted now: loaded as any; one asked to go kept) */
	if (!slot_wanted_loaded(slot) || !slot->wanted_us)
	{
		slot->wanted_us = vita_host_time_us();
		/* (a prebuild under way that is not building this one stops to make
		way for it; one that is, goes on at the pace of a pack wanted now) */
		if (scene_packs.thread_running && scene_packs.job.low && state_get(slot) != _scene_pack_state_loaded)
		{
			short index;
			boolean in_job = FALSE;

			for (index = 0; index < scene_packs.job.slot_count; index++)
				in_job |= &scene_packs.packs[scene_packs.job.slots[index]] == slot;
			if (in_job)
			{
				scene_packs.job.low = FALSE;
			}
			else
			{
				scene_packs.job.preempted = TRUE;
				scene_packs.cancel = TRUE;
			}
		}
	}
	slot->build_only = FALSE;
	slot->release_wanted = FALSE;
	return state_get(slot);
}

short scene_packs_want(
	char const *name)
{
	return pack_want(name, FALSE);
}

short scene_packs_want_built(
	char const *name)
{
	return pack_want(name, TRUE);
}

static boolean scene_packs_in_source_wanted(void);

/* whether a pack built in memory leaves its pixels and samples in its
source map's copy: the Vita's (its memory cannot hold Command's ~96 MB); a
PC keeps them in RAM. HALO_PACKS_IN_SOURCE=1 (or 0) says which (tests) */
boolean scene_packs_in_source(
	void)
{
	return scene_packs_in_source_wanted();
}

static boolean scene_packs_in_source_wanted(
	void)
{
	char const *wanted = getenv("HALO_PACKS_IN_SOURCE");

	if (wanted && *wanted)
		return atoi(wanted) != 0;
#if defined(HALO_VITA) || defined(HALO_GXM_NULL)
	return TRUE;
#else
	return FALSE;
#endif
}

boolean scene_packs_load_in_memory(
	char const *name)
{
	struct scene_pack_slot *slot;
	long count;

	if (!scene_packs_enabled() || !name || !*name || cache_file_tag_data_size() <= 0 ||
		!packs_beside_map_allowed() || !cache_files_tag_instances(&count))
	{
		return FALSE;
	}
	slot = slot_find(name);
	if (!slot)
	{
		slot = slot_new(name);
		if (!slot)
			return FALSE;
		/* (a Custom Edition map's recipe is built alone, to a file: not this
		way) */
		if (state_get(slot) == _scene_pack_state_building && slot->recipe->custom_edition_map_count)
		{
			snprintf(slot->why, sizeof(slot->why), "a Custom Edition map's pack is not built in memory");
			state_set(slot, _scene_pack_state_failed);
		}
		else if (state_get(slot) == _scene_pack_state_building)
		{
			char path[sizeof(slot->path)];

			slot->memory = TRUE;
			slot->in_source = scene_packs_in_source_wanted();
			snprintf(path, sizeof(path), "%s%s", slot->in_source ? SCENE_PACK_SOURCE_PREFIX : SCENE_PACK_MEMORY_PREFIX,
				slot->path);
			snprintf(slot->path, sizeof(slot->path), "%s", path);
		}
	}
	else if (!slot->memory)
	{
		platform_log("scene packs: %s: wanted in memory, but it is a file's", name);
		return FALSE;
	}
	return scene_packs_load_now(name);
}

boolean scene_packs_file_present(
	char const *name)
{
	char path[96];
	FILE *file;

	snprintf(path, sizeof(path), "%s\\%s.pack", SCENE_PACKS_FOLDER, name);
	file = fopen(path, "rb");
	if (file)
		fclose(file);
	return file != NULL;
}

void scene_packs_release(
	char const *name)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;

	if (slot && !slot->release_wanted)
	{
		slot->release_wanted = TRUE;
		/* (one not loaded yet goes at once: never loaded) */
		if (state_get(slot) == _scene_pack_state_ready)
			slot->build_only = TRUE;
	}
}

short scene_packs_prebuild(
	char const *name)
{
	struct scene_pack_slot *slot;
	long count;

	if (!scene_packs_enabled() || !name || !*name || cache_file_tag_data_size() <= 0 ||
		!packs_beside_map_allowed() || !cache_files_tag_instances(&count))
	{
		return _scene_pack_state_none;
	}
	slot = slot_find(name);
	if (!slot)
	{
		slot = slot_new(name);
		if (!slot)
			return _scene_pack_state_failed;
		slot->build_only = TRUE;
		/* (its job begun at the top of the next frame, scene_packs_update,
		with every prebuild asked for meanwhile: those sharing a map's read
		share it) */
	}
	return state_get(slot);
}

short scene_packs_table_places(
	void)
{
	return (short)(MAXIMUM_LOADED_SCENE_PACKS - scene_packs.table_count);
}

short scene_packs_status(
	char const *name,
	long *progress,
	char *why,
	long why_size)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;
	short state;

	if (progress)
		*progress = 0;
	if (why && why_size > 0)
		why[0] = 0;
	if (!slot)
		return _scene_pack_state_none;
	state = state_get(slot);
	if (progress)
	{
		long volatile const *building = slot->progress;

		*progress = state == _scene_pack_state_building ? (building ? PIN(*building, 0, 99) : 0) :
			state == _scene_pack_state_failed ? 0 : 100;
	}
	if (why && why_size > 0 && state == _scene_pack_state_failed)
		snprintf(why, (size_t)why_size, "%s", slot->why);
	return state;
}

boolean scene_packs_building_now(
	char const *name)
{
	struct scene_pack_slot const *slot = name ? slot_find(name) : NULL;

	return slot && scene_packs.thread_running && state_get(slot) == _scene_pack_state_building && slot->progress;
}

static void pauses_set(void);

void scene_packs_prebuilds_wanted_now(
	void)
{
	scene_packs.wanted_now_until_us = vita_host_time_us() + PREBUILDS_WANTED_NOW_US;
	/* (at once: the lobby's first frame says no wait that is over) */
	pauses_set();
}

boolean scene_packs_builds_held(
	char *map,
	long map_size,
	long *copy_progress)
{
	char name[64];
	real progress = 0.0f;
	short index;
	boolean building = FALSE;

	if (map && map_size > 0)
		map[0] = 0;
	if (copy_progress)
		*copy_progress = 0;
	for (index = 0; index < scene_packs.pack_count && !building; index++)
		building = state_get(&scene_packs.packs[index]) == _scene_pack_state_building;
	/* (held: the worker in a pause, or its job not begun for one) */
	if (!building || !cache_files_precache_copy_progress(name, sizeof(name), &progress) ||
		!(scene_packs.thread_running ? __atomic_load_n(&scene_packs.held, __ATOMIC_ACQUIRE) :
			scene_packs.pause_builds || scene_packs.pause_prebuilds))
	{
		return FALSE;
	}
	if (map && map_size > 0)
		snprintf(map, (size_t)map_size, "%s", custom_edition_maps_level_title(name));
	if (copy_progress)
		*copy_progress = PIN((long)(progress * 100.0f), 0, 99);
	return TRUE;
}

char const *scene_packs_owner(
	long tag_index)
{
	short index;
	long absolute = tag_index & 0xFFFF;

	if (tag_index == NONE)
		return NULL;
	for (index = 0; index < scene_packs.pack_count; index++)
	{
		struct scene_pack_slot const *slot = &scene_packs.packs[index];

		if (state_get(slot) == _scene_pack_state_loaded && absolute >= slot->first_index &&
			absolute < slot->first_index + slot->count)
		{
			return slot->name;
		}
	}
	return NULL;
}

/* a recipe read and parsed (app0:packs/<name>.txt), into recipe: FALSE if
it cannot be */
static boolean recipe_read(char const *name, struct scene_pack_recipe *recipe)
{
	unsigned char *text;
	unsigned long size = 0;
	char why[SCENE_PACK_WHY_SIZE];
	boolean parsed;
	boolean made;

	if (!name || strlen(name) >= SCENE_PACK_NAME_SIZE)
		return FALSE;
	text = recipe_text(name, &size, &made);
	if (!text)
		return FALSE;
	parsed = scene_pack_recipe_parse((char const *)text, (long)size, recipe, why, sizeof(why)) && !strcmp(recipe->name, name);
	if (parsed)
		recipe_mcc_fallback(recipe);
	recipe_text_free(text, made);
	return parsed;
}

unsigned long long scene_packs_recipe_hash(
	char const *name)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;
	struct scene_pack_recipe *recipe;
	unsigned long long hash = 0;

	if (slot && slot->recipe && state_get(slot) != _scene_pack_state_failed)
		return slot->recipe->hash;
	recipe = malloc(sizeof(*recipe));
	if (recipe && recipe_read(name, recipe))
		hash = recipe->hash;
	if (recipe)
		free(recipe);
	return hash;
}

boolean scene_packs_recipe_available(
	char const *name,
	char *why,
	long why_size)
{
	struct scene_pack_recipe *recipe = malloc(sizeof(*recipe));
	boolean available = FALSE;

	if (why && why_size > 0)
		why[0] = 0;
	if (recipe && recipe_read(name, recipe))
		available = scene_pack_source_check(recipe, recipe_directory(recipe), NULL, 0, NULL, why, why_size) &&
			!recipe_turned_off(recipe, why, why_size);
	else if (why && why_size > 0)
		snprintf(why, (size_t)why_size, "its recipe cannot be read");
	if (recipe)
		free(recipe);
	return available;
}

boolean scene_packs_recipe_covered(
	char const *name)
{
	struct scene_pack_recipe *recipe = malloc(sizeof(*recipe));
	boolean covered = FALSE;
	short index;

	if (recipe && recipe_read(name, recipe) && recipe->root_count > 0)
	{
		covered = TRUE;
		for (index = 0; index < recipe->root_count; index++)
		{
			if (scene_pack_recipe_root_is_multiplayer_unit(&recipe->roots[index]) ||
				tag_loaded((long)recipe->roots[index].group_tag, recipe->roots[index].path) == NONE)
			{
				covered = FALSE;
			}
		}
	}
	if (recipe)
		free(recipe);
	return covered;
}

boolean scene_packs_recipe_has_tag_named(
	char const *name,
	char const *tag_name)
{
	struct scene_pack_recipe *recipe = malloc(sizeof(*recipe));
	boolean has = FALSE;
	short index;

	if (recipe && tag_name && tag_name[0] && recipe_read(name, recipe))
	{
		for (index = 0; index < recipe->root_count && !has; index++)
		{
			char const *path = recipe->roots[index].path;
			char const *slash = strrchr(path, '\\');

			has = !_stricmp(slash ? slash + 1 : path, tag_name);
		}
	}
	if (recipe)
		free(recipe);
	return has;
}

boolean scene_packs_file_current(
	char const *name)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;
	struct scene_pack_info info;
	char why[SCENE_PACK_WHY_SIZE];
	short state;

	if (!slot)
		return FALSE;
	state = state_get(slot);
	if (state == _scene_pack_state_ready || state == _scene_pack_state_loaded)
		return TRUE;
	/* (the slot's own fields are the worker's while it checks or builds the
	pack: its file read here into locals, and the recipe, read only) */
	return pack_current_into(slot, &info, why, sizeof(why));
}

boolean scene_packs_load_now(
	char const *name)
{
	struct scene_pack_slot *slot;
	short state = scene_packs_want(name);
	short tries;

	if (state == _scene_pack_state_none || !(slot = slot_find(name)))
		return FALSE;
	/* (here, now: the worker's job finished first - one that is not this
	slot's stopped -, then this one's build and load on this thread) */
	for (tries = 0; tries < 3 && (state == _scene_pack_state_building || state == _scene_pack_state_ready); tries++)
	{
		unsigned char *room, *room_end;
		short index;
		boolean in_job = scene_packs.job.load != NONE && &scene_packs.packs[scene_packs.job.load] == slot;

		for (index = 0; index < scene_packs.job.slot_count; index++)
			in_job |= &scene_packs.packs[scene_packs.job.slots[index]] == slot;
		if (scene_packs.thread_running)
		{
			if (!in_job)
			{
				scene_packs.job.preempted = TRUE;
				scene_packs.cancel = TRUE;
			}
			scene_packs.job.low = FALSE;
			/* (the game thread waits for this job now: never paused for a
			map's copy or a network game meanwhile - a joiner's map load in a
			network Forge game waited for a build its own wait paused, for
			ever; the next frame's update pauses builds again) */
			__atomic_store_n(&scene_packs.pause_builds, FALSE, __ATOMIC_RELEASE);
			__atomic_store_n(&scene_packs.pause_prebuilds, FALSE, __ATOMIC_RELEASE);
			job_finish();
		}
		state = state_get(slot);
		if (state == _scene_pack_state_loaded || state == _scene_pack_state_failed)
			break;
		room = tag_cache_room(&room_end);
		if (state == _scene_pack_state_building)
		{
			struct scene_pack_slot *slots[MAXIMUM_SCENE_PACK_SLOTS];
			short slot_count = 0;

			slots[slot_count++] = slot;
			/* (a Custom Edition map's: and the packs asked for, not built yet,
			that are made of the same map - Command's build-out asks for its
			three first: command_covenant's and command_dropships' b40 read
			once) */
			for (index = 0; slot->recipe->custom_edition_map_count && index < scene_packs.pack_count; index++)
			{
				struct scene_pack_slot *other = &scene_packs.packs[index];

				if (other != slot && other->recipe && state_get(other) == _scene_pack_state_building &&
					recipes_share_custom_edition_maps(slot->recipe, other->recipe))
				{
					slots[slot_count++] = other;
				}
			}
			packs_prepare(slots, slot_count, room, (unsigned long)(room_end - room), TRUE, FALSE, NULL);
		}
		if (state_get(slot) != _scene_pack_state_ready)
			break;
		table_next(&scene_packs.job.first_index, &scene_packs.job.salt, &scene_packs.job.file_base,
			&scene_packs.job.table_room, &scene_packs.job.file_room);
		slot->full = FALSE;
		pack_stage(slot, room, (unsigned long)(room_end - room));
		if (slot->staged)
			pack_commit(slot);
		else if (slot->refused)
			slot_refused(slot);
		else
			break;
		state = state_get(slot);
	}
	build_thread_start();
	return state_get(slot) == _scene_pack_state_loaded;
}

/* (scene_packs_textures_ready) the bytes of a pack's pixels whose reads may be
under way at once. Each texture cache block taken for a read evicts the
least recently used ones, and a block still being read is evicted only once
its read is done - under the cache lock (texture_cache_delete_block_proc). The
live backdrop's 14 MB of pictures, all asked for in one frame, filled the
whole cache with reads under way: each later frame's asks evicted the
blocks begun the frame before and waited for the memory card, the menus at
4 to 10 frames a second for five seconds (insider.25, Cass, the return
from a multiplayer game). A few at a time, the blocks evicted are old ones
whose reads are done, and the game thread never waits for the card */
#define SCENE_PACK_TEXTURE_READS_BYTES (1536 * 1024)
/* (xbox_texture_cache.c's _bitmap_cached_bit: a bitmap the texture cache
reads; one without it has its pixels in place) */
#define SCENE_PACK_BITMAP_CACHED_BIT 7
#define SCENE_PACK_BITMAP_BEGUN(data) \
	(!TEST_FLAG((data)->flags, SCENE_PACK_BITMAP_CACHED_BIT) || (data)->cache_block_index != NONE)

/* whether a pack's tag instance is a bitmap the step looks at (only: the tags
named, NULL all of them) */
static boolean textures_bitmap_named(
	unsigned char const *instance,
	long const *only,
	short only_count)
{
	short index;

	if (*(unsigned long const *)instance != BITMAP_GROUP_TAG)
		return FALSE;
	if (!only)
		return TRUE;
	for (index = 0; index < only_count; index++)
	{
		if (only[index] == *(long const *)(instance + 12))
			return TRUE;
	}
	return FALSE;
}

/* each of a loaded pack's bitmaps: in, its read under way, or begun now while
SCENE_PACK_TEXTURE_READS_BYTES allow; the bytes in and in all */
static boolean scene_packs_textures_step(
	struct scene_pack_slot *slot,
	long const *only,
	short only_count,
	long *in_bytes,
	long *total_bytes)
{
	void *_texture_cache_bitmap_get_hardware_format(struct bitmap_data *bitmap, boolean block, boolean load);
	unsigned char *instances;
	long count, index, reading = 0;
	boolean ready = TRUE;

	*in_bytes = *total_bytes = 0;
	instances = scene_pack_instances(slot->tags, &count);
	/* (those under way first: the room left for new ones) */
	for (index = 0; index < count; index++)
	{
		unsigned char const *instance = instances + index * TAG_INSTANCE_BYTES;

		if (textures_bitmap_named(instance, only, only_count))
		{
			struct bitmap_group *group = bitmap_group_get((long)*(unsigned long const *)(instance + 12));
			long bitmap;

			for (bitmap = 0; bitmap < group->bitmaps.count; bitmap++)
			{
				struct bitmap_data *data = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, bitmap, struct bitmap_data);

				if (data->pixels_size <= 0)
					continue;
				*total_bytes += data->pixels_size;
				/* (begun before - its block taken: in, or read now; the
				lookup touches it, so it is not the next evicted) */
				if (SCENE_PACK_BITMAP_BEGUN(data))
				{
					if (_texture_cache_bitmap_get_hardware_format(data, FALSE, FALSE))
						*in_bytes += data->pixels_size;
					else
					{
						reading += data->pixels_size;
						ready = FALSE;
					}
				}
				else
					ready = FALSE;
			}
		}
	}
	if (ready)
		return TRUE;
	for (index = 0; index < count && reading < SCENE_PACK_TEXTURE_READS_BYTES; index++)
	{
		unsigned char const *instance = instances + index * TAG_INSTANCE_BYTES;

		if (textures_bitmap_named(instance, only, only_count))
		{
			struct bitmap_group *group = bitmap_group_get((long)*(unsigned long const *)(instance + 12));
			long bitmap;

			for (bitmap = 0; bitmap < group->bitmaps.count && reading < SCENE_PACK_TEXTURE_READS_BYTES; bitmap++)
			{
				struct bitmap_data *data = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, bitmap, struct bitmap_data);

				if (data->pixels_size <= 0 || SCENE_PACK_BITMAP_BEGUN(data))
					continue;
				/* (its read begun, none waited for; in at once if it was
				read in place) */
				if (_texture_cache_bitmap_get_hardware_format(data, FALSE, TRUE))
					*in_bytes += data->pixels_size;
				/* (one the cache would not take - none begun - counts for
				nothing) */
				else if (data->cache_block_index != NONE)
					reading += data->pixels_size;
			}
		}
	}
	return FALSE;
}

boolean scene_packs_textures_ready(
	char const *name)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;
	long in_bytes, total_bytes;

	if (!slot || state_get(slot) != _scene_pack_state_loaded)
		return FALSE;
	return scene_packs_textures_step(slot, NULL, 0, &in_bytes, &total_bytes);
}

boolean scene_packs_textures_ready_of(
	char const *name,
	long const *bitmaps,
	short bitmap_count)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;
	long in_bytes, total_bytes;

	if (!slot || state_get(slot) != _scene_pack_state_loaded)
		return FALSE;
	return scene_packs_textures_step(slot, bitmaps, bitmap_count, &in_bytes, &total_bytes);
}

long scene_packs_textures_percent(
	char const *name)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;
	unsigned char *instances;
	long count, index;
	long long in_bytes = 0, total_bytes = 0;

	if (!slot || state_get(slot) != _scene_pack_state_loaded)
		return -1;
	instances = scene_pack_instances(slot->tags, &count);
	for (index = 0; index < count; index++)
	{
		unsigned char const *instance = instances + index * TAG_INSTANCE_BYTES;

		if (*(unsigned long const *)instance == BITMAP_GROUP_TAG)
		{
			void *_texture_cache_bitmap_get_hardware_format(struct bitmap_data *bitmap, boolean block, boolean load);
			struct bitmap_group *group = bitmap_group_get((long)*(unsigned long const *)(instance + 12));
			long bitmap;

			for (bitmap = 0; bitmap < group->bitmaps.count; bitmap++)
			{
				struct bitmap_data *data = TAG_BLOCK_GET_ELEMENT(&group->bitmaps, bitmap, struct bitmap_data);

				if (data->pixels_size <= 0)
					continue;
				total_bytes += data->pixels_size;
				if (SCENE_PACK_BITMAP_BEGUN(data) && _texture_cache_bitmap_get_hardware_format(data, FALSE, FALSE))
					in_bytes += data->pixels_size;
			}
		}
	}
	return total_bytes ? (long)(in_bytes * 100 / total_bytes) : 100;
}

long scene_packs_tag(
	char const *name,
	unsigned long group_tag,
	char const *path)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;
	long index, count;

	if (!slot || state_get(slot) != _scene_pack_state_loaded)
		return NONE;
	index = scene_pack_find(slot->tags, group_tag, path);
	if (index == NONE)
		return NONE;
	return (long)*(unsigned long *)((unsigned char *)scene_pack_instances(slot->tags, &count) +
		index * TAG_INSTANCE_BYTES + 12);
}

short scene_packs_roots(
	char const *name,
	long *tag_indices,
	short most)
{
	struct scene_pack_slot *slot = name ? slot_find(name) : NULL;
	unsigned char *instances;
	long count;
	short index;

	if (!slot || state_get(slot) != _scene_pack_state_loaded)
		return 0;
	instances = scene_pack_instances(slot->tags, &count);
	for (index = 0; index < most && index < slot->info.root_count && index < count; index++)
		tag_indices[index] = (long)*(unsigned long *)(instances + index * TAG_INSTANCE_BYTES + 12);
	return index;
}

/* (port) MCC's own maps' sound effects for a pack of one (scene_pack_ce.h):
the bank opened and the conversion pointed at it, as the game loads such a
map (custom_edition_cache.c) */
static struct mcc_sound_source scene_packs_mcc_sounds;

static boolean scene_packs_mcc_sound_open(unsigned long combined_offset, unsigned long bank_bytes, char *reason,
	long reason_size)
{
	if (!mcc_sound_open(&scene_packs_mcc_sounds, (uint32_t)combined_offset, (uint32_t)bank_bytes, reason, reason_size))
		return FALSE;
	custom_edition_cache_convert_mcc_sounds(&scene_packs_mcc_sounds);
	return TRUE;
}

static void scene_packs_mcc_sound_close(void)
{
	custom_edition_cache_convert_mcc_sounds(NULL);
	mcc_sound_close();
}

void scene_packs_mcc_sound_hooks(void)
{
	scene_pack_ce_mcc_sound_open = scene_packs_mcc_sound_open;
	scene_pack_ce_mcc_sound_close = scene_packs_mcc_sound_close;
	scene_pack_ce_mcc_celt_read = mcc_sound_celt_read;
}

static void scene_packs_update_internal(void);

void scene_packs_update(
	void)
{
	unsigned long long started = vita_host_time_us();

	if (!scene_pack_io_hook)
	{
		scene_pack_io_hook = worker_io;
		scene_pack_copy_source = &scene_packs_copy_source;
		scene_packs_mcc_sound_hooks();
		scene_packs.job.load = NONE;
	}
	scene_packs_update_internal();
	game_thread_time("the frame's update", NULL, started);
#if !defined(HALO_VITA) && !defined(HALO_RELEASE)
	/* (tests, the harness: HALO_TEST_BUILD_FILE_PROBE=n) while a pack is
	built, the game thread looks at a map's attributes n times a frame, as
	insider.25's settings panel did (117 looks in one frame): with the card
	made like the Vita's (HALO_IO_THROTTLE_KBPS), the frame-hitch and
	frame-timing lines say how long the build's reads and writes kept it */
	{
		static long probes = -1;
		short index;

		if (probes < 0)
			probes = getenv("HALO_TEST_BUILD_FILE_PROBE") ? atol(getenv("HALO_TEST_BUILD_FILE_PROBE")) : 0;
		for (index = 0; probes > 0 && index < scene_packs.pack_count; index++)
		{
			if (state_get(&scene_packs.packs[index]) == _scene_pack_state_building)
			{
				long probe;

				for (probe = 0; probe < probes; probe++)
					GetFileAttributesA("d:\\maps\\wizard.map");
				break;
			}
		}
	}
#endif
}

/* (the game thread) the worker's pauses: a map copied to the cache
partition, a network game; a prebuild's also away from the main menu at
rest. Builds wanted now - the Forge lobby's, the player waiting for them -
share the card with a map's copy instead: their reads paced (worker_io),
the game thread's calls behind neither (the copy's pieces give way to them,
xbox_files.c; the builds' are one read's) */
static void pauses_set(void)
{
	static int share = -1;
	int halo_main_menu_loaded(void);
	boolean copying = cache_files_precache_in_progress();
	/* (a network game under way; its lobby, at the main menu, builds as
	the main menu does: a network Forge game's joiner's packs prebuilt there,
	forge_net.inc) */
	boolean network = game_connection() != _game_connection_local && !halo_main_menu_loaded();
	boolean wanted_now = vita_host_time_us() < scene_packs.wanted_now_until_us;
	boolean shared;

	/* (HALO_SCENE_PACKS_SHARE_CARD=0, env.txt: held for the copy as any,
	the lobby saying so) */
	if (share < 0)
	{
		char const *setting = getenv("HALO_SCENE_PACKS_SHARE_CARD");

		share = !setting || strcmp(setting, "0");
	}
	wanted_now = wanted_now && share;
	shared = copying && wanted_now && !network;
	if (shared != (boolean)scene_packs.card_shared)
		platform_log("scene packs: the builds wanted now %s the memory card with a map's copy",
			shared ? "share" : "no longer share");
	__atomic_store_n(&scene_packs.card_shared, shared, __ATOMIC_RELEASE);
	if (wanted_now)
		copying = FALSE;
	/* (a PC's disk has room for a build beside a network game: the player's own
	look, chosen too late for the lobby. Another machine's is built in the lobby
	alone: player_looks.c) */
#ifdef HALO_VITA
	__atomic_store_n(&scene_packs.pause_builds, copying || network, __ATOMIC_RELEASE);
#else
	__atomic_store_n(&scene_packs.pause_builds, copying, __ATOMIC_RELEASE);
#endif
	__atomic_store_n(&scene_packs.pause_prebuilds, copying || network || !halo_main_menu_loaded(), __ATOMIC_RELEASE);
}

static void scene_packs_update_internal(
	void)
{
	if (!scene_packs.pack_count)
		return;
	pauses_set();
	if (scene_packs.thread_running && __atomic_load_n(&scene_packs.job.done, __ATOMIC_ACQUIRE))
		job_finish();
	/* (a build takes the free room for its scratch: loads and releases
	wait for it) */
	if (scene_packs.thread_running)
		return;
	packs_release();
	build_thread_start();
}

void scene_packs_unloaded(
	void)
{
	short index;
	unsigned long long started = vita_host_time_us();
	boolean stopped = scene_packs.thread_running;

	build_thread_join(TRUE);
	/* (what a look's build, or any, held the map's end for) */
	if (stopped)
		platform_log("scene packs: the worker stopped for the map's end in %.1f ms", (double)(vita_host_time_us() - started) / 1000.0);
	scene_packs_epoch++;
	for (index = 0; index < scene_packs.pack_count; index++)
	{
		struct scene_pack_slot *slot = &scene_packs.packs[index];

		pack_unstage(slot);
		if (state_get(slot) == _scene_pack_state_loaded)
			tags_header_deregister_vertex_and_index_buffers((struct cache_file_tag_header *)slot->tags);
		while (__atomic_exchange_n(&scene_packs.read_lock, 1, __ATOMIC_ACQUIRE))
			SwitchToThread();
		if (slot->file)
			fclose(slot->file);
		slot->file = NULL;
		__atomic_store_n(&scene_packs.read_lock, 0, __ATOMIC_RELEASE);
		if (slot->recipe)
			free(slot->recipe);
		slot_memory_free(slot);
	}
	if (scene_packs.original_instances)
		cache_files_set_tag_instances(scene_packs.original_instances, scene_packs.original_count);
	for (index = 0; index < scene_packs.table_count; index++)
		free(scene_packs.tables[index]);
	if (scene_packs.pack_count)
		platform_log("scene packs: the map's %d packs gone (%lu KB of the tag cache given back)", scene_packs.pack_count,
			scene_packs.reserved / 1024);
	memset(&scene_packs.packs, 0, sizeof(scene_packs.packs));
	scene_packs.pack_count = 0;
	scene_packs.reserved = 0;
	scene_packs.after_bsps = FALSE;
	scene_packs.reserved_before_bsps = 0;
	scene_packs.after_bsps_first = NULL;
	scene_packs.file_used = 0;
	scene_packs.original_instances = NULL;
	scene_packs.original_count = 0;
	scene_packs.table_count = 0;
	scene_packs.next_salt = 0;
	scene_packs.job.load = NONE;
	scene_packs.job.slot_count = 0;
	validate_room_tell();
}

unsigned long scene_packs_map_epoch(
	void)
{
	return scene_packs_epoch;
}

unsigned long scene_packs_reserved_bytes(
	void)
{
	return scene_packs.after_bsps ? scene_packs.reserved_before_bsps : scene_packs.reserved;
}

void scene_packs_free_room_clear(
	void)
{
	unsigned char *base = physical_memory_get_tag_cache_base_address();
	unsigned char *tags_end = base + cache_file_tag_data_size();
	struct scene_pack_room_range kept[SCENE_PACK_ROOM_KEPT_RANGES];

	memset(kept, 0, sizeof(kept));
	kept[0].first = tags_end;
	kept[0].end = tags_end + ((cache_file_tag_data_size() + SCENE_PACK_ALIGNMENT - 1) & ~(SCENE_PACK_ALIGNMENT - 1)) -
		cache_file_tag_data_size() + scene_packs_reserved_bytes();
	if (scene_packs.after_bsps)
	{
		kept[1].first = scene_packs.after_bsps_first;
		kept[1].end = scene_packs.after_bsps_first + (scene_packs.reserved - scene_packs.reserved_before_bsps);
	}
	/* (the worker's scratch: its build goes on through a switch) */
	if (scene_packs.thread_running && scene_packs.scratch)
	{
		kept[2].first = scene_packs.scratch;
		kept[2].end = scene_packs.scratch + scene_packs.scratch_size;
	}
	/* (h3vita: a direct Halo 3 level's BSP, made where the loader reads it
	to - after the tags - and served from there: not filled over) */
	{
		boolean h3_level_direct_in_place_range(unsigned char **first, unsigned char **end);
		unsigned char *first, *end;

		if (h3_level_direct_in_place_range(&first, &end))
		{
			kept[3].first = first;
			kept[3].end = end;
		}
	}
	scene_pack_room_fill(tags_end, base + TAG_CACHE_SIZE, kept, SCENE_PACK_ROOM_KEPT_RANGES, 0xCD);
}

boolean scene_packs_offset(
	long offset)
{
	return (unsigned long)offset >= SCENE_PACK_FILE_BASE &&
		(unsigned long)offset - SCENE_PACK_FILE_BASE < SCENE_PACK_FILE_RANGE_BYTES;
}

/* (scene_packs_read, under its lock) a pack left in its source: its data
from local on, size bytes - the bytes it holds, then each piece's from the
source map's copy while that is still the copy it was built from */
static boolean slot_source_read(
	struct scene_pack_slot *slot,
	unsigned long local,
	unsigned long size,
	unsigned char *buffer)
{
	if (local < slot->held_bytes)
	{
		unsigned long chunk = MIN(size, slot->held_bytes - local);

		if (fseek(slot->file, (long)(slot->info.data_offset + local), SEEK_SET) ||
			fread(buffer, 1, (size_t)chunk, slot->file) != (size_t)chunk)
		{
			return FALSE;
		}
		local += chunk;
		buffer += chunk;
		size -= chunk;
	}
	if (size && (!slot->source_file || !cache_files_cached_copy_unchanged(slot->source_token)))
		return FALSE;
	while (size)
	{
		long first = 0, last = slot->piece_count - 1, found = NONE;
		struct scene_pack_source_piece const *piece;
		unsigned long chunk;

		/* (the piece holding local: pieces are in their offsets' order, end
		to end) */
		while (first <= last)
		{
			long middle = (first + last) / 2;

			if (local < slot->pieces[middle].offset)
				last = middle - 1;
			else if (local >= slot->pieces[middle].offset + slot->pieces[middle].size)
				first = middle + 1;
			else
			{
				found = middle;
				break;
			}
		}
		if (found == NONE)
			return FALSE;
		piece = &slot->pieces[found];
		chunk = MIN(size, piece->offset + piece->size - local);
		if (fseek(slot->source_file, (long)(piece->source + (local - piece->offset)), SEEK_SET) ||
			fread(buffer, 1, (size_t)chunk, slot->source_file) != (size_t)chunk)
		{
			return FALSE;
		}
		local += chunk;
		buffer += chunk;
		size -= chunk;
	}
	return TRUE;
}

boolean scene_packs_read(
	long offset,
	long size,
	void *buffer)
{
	unsigned long relative = (unsigned long)offset - SCENE_PACK_FILE_BASE;
	boolean read = FALSE;
	short index;

	if ((unsigned long)offset < SCENE_PACK_FILE_BASE || relative >= SCENE_PACK_FILE_RANGE_BYTES)
		return FALSE;
	if (size > 0)
		memory_watch_prepare_write(buffer, (unsigned long)size);
	if (size > 0)
		slow_io_pace((unsigned long)size, FALSE);
	while (__atomic_exchange_n(&scene_packs.read_lock, 1, __ATOMIC_ACQUIRE))
		SwitchToThread();
	for (index = 0; index < scene_packs.pack_count; index++)
	{
		struct scene_pack_slot *slot = &scene_packs.packs[index];

		unsigned long local = relative - slot->file_base;

		if (state_get(slot) == _scene_pack_state_loaded && slot->file && size >= 0 && relative >= slot->file_base &&
			local <= slot->info.data_size && (unsigned long)size <= slot->info.data_size - local)
		{
			if (slot->in_source)
				read = slot_source_read(slot, local, (unsigned long)size, (unsigned char *)buffer);
			else
				read = !fseek(slot->file, (long)(slot->info.data_offset + local), SEEK_SET) &&
					fread(buffer, 1, (size_t)size, slot->file) == (size_t)size;
			break;
		}
	}
	__atomic_store_n(&scene_packs.read_lock, 0, __ATOMIC_RELEASE);
	if (!read && size > 0)
	{
		platform_log("scene packs: cannot read %ld bytes at %08lx", size, (unsigned long)offset);
		csmemset(buffer, 0, size);
	}
	return TRUE;
}

/* (tests: "pack vehicle") a vehicle tag's seats, vehicle fields and physics
(the field names of the tag's definition: Invader's vehicle and physics) */
static void vehicle_tag_report(
	char const *name)
{
	struct tag_iterator iterator;
	long tag_index;
	size_t name_length = strlen(name);

	tag_iterator_new(&iterator, VEHICLE_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		char const *tag_name = tag_get_name(tag_index);
		size_t tag_length = tag_name ? strlen(tag_name) : 0;
		struct unit_definition *definition;
		unsigned char const *vehicle;
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		long vehicle_index = NONE;
		struct object_iterator objects;
		struct object_datum *object;
		long seat;

		if (tag_get_group_tag(tag_index) != VEHICLE_DEFINITION_TAG || tag_length <= name_length ||
			strcmp(tag_name + tag_length - name_length, name) || tag_name[tag_length - name_length - 1] != '\\')
			continue;
		definition = tag_get(UNIT_DEFINITION_TAG, tag_index);
		vehicle = (unsigned char const *)definition + sizeof(struct unit_definition);
		object_iterator_new(&objects, _object_mask_vehicle, 0);
		while ((object = object_iterator_next(&objects)) != NULL)
			if (object->definition_index == tag_index)
				vehicle_index = objects.index;
		platform_log("scene packs: vehicle %s (%08lx): model %s, animations %s, collision %s, physics %s", tag_name,
			(unsigned long)tag_index,
			definition->object.model.index != NONE ? tag_get_name(definition->object.model.index) : "none",
			definition->object.animation_graph.index != NONE ? tag_get_name(definition->object.animation_graph.index) : "none",
			definition->object.collision_model.index != NONE ? tag_get_name(definition->object.collision_model.index) : "none",
			definition->object.physics.index != NONE ? tag_get_name(definition->object.physics.index) : "none");
		platform_log("scene packs: vehicle: unit flags %08lx, team %d, seat acceleration %.3f %.3f %.3f, powered seats %ld, weapons %ld",
			(unsigned long)definition->unit.flags, definition->unit.default_team, definition->unit.acceleration_scale.i,
			definition->unit.acceleration_scale.j, definition->unit.acceleration_scale.k,
			(long)definition->unit.powered_seats.count, (long)definition->unit.initial_weapons.count);
		for (seat = 0; seat < definition->unit.powered_seats.count; seat++)
		{
			real const *powered = (real const *)TAG_BLOCK_GET_ELEMENT(&definition->unit.powered_seats, seat,
				struct powered_seat_definition);

			platform_log("scene packs: vehicle: powered seat %ld: up %.3f s, down %.3f s", seat, powered[1], powered[2]);
		}
		for (seat = 0; seat < definition->unit.seats.count; seat++)
		{
			struct unit_seat *element = TAG_BLOCK_GET_ELEMENT(&definition->unit.seats, seat, struct unit_seat);
			real_point3d entry, exit;

			platform_log("scene packs: vehicle: seat %ld: %s, flags %04lx, marker %s, acceleration %.3f %.3f %.3f, yaw %.1f pitch %.1f, "
				"camera %s, huds %ld, yaw %.2f..%.2f%s%s", seat, element->label, (unsigned long)element->flags, element->marker_name,
				element->acceleration_scale.i, element->acceleration_scale.j, element->acceleration_scale.k, element->yaw_rate,
				element->pitch_rate, element->camera.marker_name, (long)element->seat_huds.count, element->yaw_minimum,
				element->yaw_maximum,
				vehicle_index == NONE || !player || player->unit_index == NONE ? "" :
					!unit_has_animation_to_enter_seat(player->unit_index, vehicle_index, (short)seat) ?
					", the player has no animation for it" :
					unit_get_seat_entrance_point(player->unit_index, vehicle_index, (short)seat, &entry, &exit, NULL) ?
					", the player can take it" : ", the player has no way in (no entrance)",
				element->built_in_actor_reference.index != NONE ? ", built-in actor" : "");
			if (vehicle_index != NONE && player && player->unit_index != NONE &&
				unit_get_seat_entrance_point(player->unit_index, vehicle_index, (short)seat, &entry, &exit, NULL))
			{
				struct object_datum *placed = object_get(vehicle_index);
				real dx = entry.x - placed->object.position.x, dy = entry.y - placed->object.position.y;

				platform_log("scene packs: vehicle: seat %ld: its entrance %.2f above the vehicle's origin, %.2f from it; the seat %.2f above",
					seat, entry.z - placed->object.position.z, sqrtf(dx * dx + dy * dy), exit.z - placed->object.position.z);
			}
		}
		if (vehicle_index != NONE && definition->object.model.index != NONE)
		{
			struct model *model = tag_get('mode', definition->object.model.index);
			struct object_datum *placed = object_get(vehicle_index);
			long marker;

			for (marker = 0; marker < model->markers.count; marker++)
			{
				struct model_marker *element = TAG_BLOCK_GET_ELEMENT(&model->markers, marker, struct model_marker);
				struct object_marker found;
				real_vector3d offset;

				if (object_get_marker_by_name(vehicle_index, element->name, &found, 1) < 1)
					continue;
				vector_from_points3d(&placed->object.position, &found.matrix.position, &offset);
				platform_log("scene packs: vehicle: marker %.31s: forward %.2f left %.2f up %.2f", element->name,
					dot_product3d(&offset, &placed->object.forward), offset.i * -placed->object.forward.j + offset.j * placed->object.forward.i,
					offset.k);
			}
		}
		{
			unsigned long flags = *(unsigned long const *)vehicle;
			short type = *(short const *)(vehicle + 4);
			real const *speed = (real const *)(vehicle + 8);
			real const *slide = (real const *)(vehicle + 0x40);
			real const *ai = (real const *)(vehicle + 0x90);
			short const *functions = (short const *)(vehicle + 0x2C);

			platform_log("scene packs: vehicle: flags %08lx, type %d, speed forward %.3f reverse %.3f acceleration %.4f deceleration %.4f, "
				"turn left %.2f right %.2f, wheel %.3f, turn rate %.2f, blur %.2f, functions %d %d %d %d", flags, type, speed[0],
				speed[1], speed[2], speed[3], speed[4], speed[5], speed[6], speed[7], speed[8], functions[0], functions[1],
				functions[2], functions[3]);
			platform_log("scene packs: vehicle: slide left %.3f right %.3f acceleration %.4f deceleration %.4f, flipping %.3f..%.3f, "
				"fixed gun %.3f %.3f", slide[0], slide[1], slide[2], slide[3], slide[4], slide[5], *(real const *)(vehicle + 0x70),
				*(real const *)(vehicle + 0x74));
			platform_log("scene packs: vehicle: ai sideslip %.2f destination %.2f avoidance %.2f pathfinding %.2f charge %.2f "
				"strafing %.2f oversteering %.2f steering %.3f throttle %.2f move %.2f", ai[0], ai[1], ai[2], ai[3], ai[4], ai[5],
				ai[6], ai[7], ai[8], ai[9]);
		}
		if (definition->object.physics.index != NONE)
		{
			struct physics_definition *physics = physics_definition_get(definition->object.physics.index);
			long point;

			platform_log("scene packs: vehicle: physics radius %.3f moment %.3f mass %.2f center %.3f %.3f %.3f density %.3f "
				"gravity %.3f, ground friction %.3f depth %.3f damp %.3f k1 %.3f k0 %.3f, water friction %.3f depth %.3f density %.3f, "
				"air friction %.4f, moments %.1f %.1f %.1f", physics->radius, physics->moment, physics->mass,
				physics->center_of_mass.x, physics->center_of_mass.y, physics->center_of_mass.z, physics->density,
				physics->gravity_scale, physics->ground_friction, physics->ground_depth, physics->ground_damp_fraction,
				physics->ground_normal_k1, physics->ground_normal_k0, physics->water_friction, physics->water_depth,
				physics->water_density, physics->air_friction, physics->xx_moment, physics->yy_moment, physics->zz_moment);
			for (point = 0; point < physics->powered_mass_points.count; point++)
			{
				unsigned char const *element = (unsigned char const *)xbox_pointer(physics->powered_mass_points.address) + point * 0x80;
				real const *values = (real const *)(element + 0x24);

				platform_log("scene packs: vehicle: powered mass point %ld: %.31s, flags %02lx, antigrav strength %.3f offset %.3f "
					"height %.3f damp %.3f k1 %.3f k0 %.3f", point, (char const *)element,
					(unsigned long)*(unsigned long const *)(element + 0x20), values[0], values[1], values[2], values[3], values[4],
					values[5]);
			}
			for (point = 0; point < physics->mass_points.count; point++)
			{
				struct mass_point_definition *element = TAG_BLOCK_GET_ELEMENT(&physics->mass_points, point,
					struct mass_point_definition);

				platform_log("scene packs: vehicle: mass point %ld: %.31s, powered %d, node %d, mass %.3f (relative %.3f), density %.3f "
					"(relative %.3f), at %.3f %.3f %.3f, friction %d %.3f %.3f, radius %.3f", point, element->name,
					element->powered_mass_point_index, element->model_node_index, element->mass, element->relative_mass,
					element->density, element->relative_density, element->position.x, element->position.y, element->position.z,
					element->friction_type, element->friction_parallel_scale, element->friction_perpendicular_scale,
					element->radius);
			}
		}
	}
}

/* the console's (hs.c, init.txt, HALO_TEST_COMMANDS):
  pack want <name>    wanted with this map (built on a thread, loaded at a
                      frame's top)
  pack load <name>    loaded now (built here first if it must be)
  pack list           every pack's state, and a loaded one's tags' range
Each logs what it did ("scene packs: ..."). */
boolean scene_packs_command(
	char const *arguments)
{
	char word[16];
	char name[SCENE_PACK_NAME_SIZE];
	short index;

	word[0] = name[0] = 0;
	if (sscanf(arguments, "%15s %31s", word, name) < 1)
		return FALSE;
	if (!strcmp(word, "want") && name[0])
	{
		platform_log("scene packs: %s wanted: %s", name, scene_packs_state_name(scene_packs_want(name)));
		return TRUE;
	}
	if (!strcmp(word, "load") && name[0])
	{
		boolean loaded = scene_packs_load_now(name);
		struct scene_pack_slot *slot = slot_find(name);

		platform_log("scene packs: %s %s%s%s", name, loaded ? "loaded" : "not loaded", loaded || !slot ? "" : ": ",
			loaded || !slot ? "" : slot->why);
		return TRUE;
	}
	/* (tests) "pack hash": each loaded pack's tags as they are now: a hash, and
	how many of their bytes are a cleared tag cache's (a switch of structure
	bsps must change neither) */
	if (!strcmp(word, "hash"))
	{
		short index;

		for (index = 0; index < scene_packs.pack_count; index++)
		{
			struct scene_pack_slot const *slot = &scene_packs.packs[index];
			unsigned long hash = 2166136261UL, cleared = 0, at;

			if (state_get(slot) != _scene_pack_state_loaded)
				continue;
			for (at = 0; at < slot->bytes; at++)
			{
				hash = ((hash ^ slot->tags[at]) * 16777619UL) & 0xFFFFFFFFUL;
				cleared += slot->tags[at] == 0xCD;
			}
			platform_log("scene packs: %s: hash %08lx, %lu of %lu bytes cleared, at +%lu KB", slot->name, hash, cleared, slot->bytes,
				(unsigned long)(slot->tags - (unsigned char *)physical_memory_get_tag_cache_base_address()) / 1024);
		}
		return TRUE;
	}
	/* (tests) "pack spawn <name> [<tag index of its recipe>] [ride]": that
	tag of a loaded pack (a unit, a vehicle, an item) made 3 world units in
	front of the first local player, a vehicle ridden at once with ride */
	if (!strcmp(word, "spawn") && name[0])
	{
		long roots[SCENE_PACK_MAXIMUM_ROOTS];
		int root = 0;
		char ride[8];
		short count = scene_packs_roots(name, roots, SCENE_PACK_MAXIMUM_ROOTS);
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		struct object_placement_data placement;
		long object_index;

		ride[0] = 0;
		sscanf(arguments, "%*s %*s %d %7s", &root, ride);
		if (root < 0 || root >= count || !unit)
		{
			platform_log("scene packs: spawn %s %d: not loaded, no such tag, or no player", name, root);
			return TRUE;
		}
		object_placement_data_new(&placement, roots[root], NONE);
		SET_FLAG(placement.flags, _new_object_never_automatically_delete_bit, TRUE);
		placement.forward = unit->object.forward;
		placement.forward.k = 0.f;
		normalize3d(&placement.forward);
		placement.up = *global_up3d;
		placement.position.x = unit->object.position.x + placement.forward.i * 3.f;
		placement.position.y = unit->object.position.y + placement.forward.j * 3.f;
		placement.position.z = unit->object.position.z + 0.5f;
		object_index = object_new(&placement);
		platform_log("scene packs: spawn %s: %s at %.2f %.2f %.2f: %s", name, tag_get_name(roots[root]),
			placement.position.x, placement.position.y, placement.position.z, object_index != NONE ? "made" : "not made");
		if (object_index != NONE && !strcmp(ride, "ride"))
		{
			boolean entered = unit_enter_seat(player->unit_index, object_index, 0);

			platform_log("scene packs: spawn %s: the player %s its seat 0", name, entered ? "is in" : "could not enter");
		}
		return TRUE;
	}
	/* (tests) "pack vehicle <name>": the vehicle tags whose name ends in
	\<name>: their seats, their vehicle fields and their physics, and for
	the first local player, which seats his animations can take (one of the
	tag's vehicles must be in the world for that) */
	if (!strcmp(word, "vehicle") && name[0])
	{
		vehicle_tag_report(name);
		return TRUE;
	}
	/* (tests) "pack approach <seat>": the first local player, on foot, put
	where he gets into that seat of the nearest vehicle (its entrance, as
	his animations have it), facing the vehicle, and the seat the game's
	own search finds for him there (unit_find_nearby_seat: what his action
	button takes) said */
	if (!strcmp(word, "approach") && name[0])
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		struct object_iterator iterator;
		struct object_datum *object;
		long nearest = NONE;
		real nearest_distance = 1e9f;
		short seat = (short)atoi(name), found = NONE, state;
		real_point3d entry, exit;

		if (!unit || unit->object.parent_object_index != NONE)
		{
			platform_log("scene packs: approach: no player on foot");
			return TRUE;
		}
		object_iterator_new(&iterator, _object_mask_vehicle, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			real distance = distance_squared3d(&object->object.position, &unit->object.position);

			if (distance < nearest_distance)
			{
				nearest_distance = distance;
				nearest = iterator.index;
			}
		}
		if (nearest == NONE || !unit_get_seat_entrance_point(player->unit_index, nearest, seat, &entry, &exit, NULL))
		{
			platform_log("scene packs: approach: no entrance to seat %d", seat);
			return TRUE;
		}
		{
			struct object_datum *vehicle = object_get(nearest);
			real_vector3d forward;

			vector_from_points3d(&entry, &vehicle->object.position, &forward);
			forward.k = 0.f;
			if (normalize3d(&forward) == 0.f)
				forward = vehicle->object.forward;
			object_set_position(player->unit_index, &entry, &forward, global_up3d);
		}
		state = unit_find_nearby_seat(player->unit_index, nearest, &found);
		platform_log("scene packs: approach: the player at seat %d's entrance of %s (%.2f %.2f %.2f): the nearby seat is %d (%s)", seat,
			tag_get_name(object_get(nearest)->definition_index), entry.x, entry.y, entry.z, found,
			state == _unit_nearby_seat_available ? "free" : state == _unit_nearby_seat_occupied ? "taken" : "none");
		return TRUE;
	}
	/* (tests) "pack where": the first local player's unit, the vehicle it
	is in, where, and its vitality */
	if (!strcmp(word, "where"))
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		struct object_datum *vehicle = unit && unit->object.parent_object_index != NONE ?
			object_try_and_get(unit->object.parent_object_index) : NULL;

		if (!unit)
		{
			platform_log("scene packs: where: no player");
			return TRUE;
		}
		platform_log("scene packs: where: the player at %.2f %.2f %.2f, body %.2f shield %.2f, in %s%s%s", unit->object.position.x,
			unit->object.position.y, unit->object.position.z, unit->object.body_vitality, unit->object.shield_vitality,
			vehicle ? tag_get_name(vehicle->definition_index) : "no vehicle", vehicle ? " at " : "", "");
		if (vehicle)
			platform_log("scene packs: where: the vehicle at %.2f %.2f %.2f, velocity %.2f %.2f %.2f", vehicle->object.position.x,
				vehicle->object.position.y, vehicle->object.position.z, vehicle->object.translational_velocity.i,
				vehicle->object.translational_velocity.j, vehicle->object.translational_velocity.k);
		return TRUE;
	}
	/* (tests) "pack ride": the first local player into seat 0 of the nearest
	vehicle */
	if (!strcmp(word, "ride"))
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		struct object_iterator iterator;
		struct object_datum *object;
		long nearest = NONE;
		real nearest_distance = 1e9f;

		if (!unit)
			return TRUE;
		object_iterator_new(&iterator, _object_mask_vehicle, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			real distance = distance_squared3d(&object->object.position, &unit->object.position);

			if (distance < nearest_distance)
			{
				nearest_distance = distance;
				nearest = iterator.index;
			}
		}
		platform_log("scene packs: ride: %s %s", nearest != NONE ? tag_get_name(object_get(nearest)->definition_index) : "no vehicle",
			nearest != NONE && unit_enter_seat(player->unit_index, nearest, 0) ? "entered" : "not entered");
		return TRUE;
	}
	/* (tests) "pack board <count>": that many bipeds of the map's own
	multiplayer unit made beside the first local player's vehicle and put in
	its seats after the driver's (passengers); "pack riders": the units in
	the player's vehicle, by seat, and where */
	if (!strcmp(word, "board") || !strcmp(word, "riders"))
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		long vehicle_index = unit ? unit->object.parent_object_index : NONE;
		struct object_datum *vehicle = vehicle_index != NONE ? object_try_and_get(vehicle_index) : NULL;

		if (!vehicle)
		{
			platform_log("scene packs: %s: the player is in no vehicle", word);
			return TRUE;
		}
		if (!strcmp(word, "board"))
		{
			struct game_globals *globals = scenario_get_game_globals();
			struct game_globals_multiplayer_information *information = globals && globals->multiplayer_information.count ?
				TAG_BLOCK_GET_ELEMENT(&globals->multiplayer_information, 0, struct game_globals_multiplayer_information) : NULL;
			long biped_tag = information ? information->unit.index : NONE;
			int wanted = atoi(name), made = 0;
			short seat;
			struct unit_definition *definition = (struct unit_definition *)tag_get('unit', vehicle->definition_index);

			for (seat = 1; biped_tag != NONE && definition && seat < definition->unit.seats.count && made < wanted; seat++)
			{
				struct object_placement_data placement;
				long biped_index;

				object_placement_data_new(&placement, biped_tag, NONE);
				placement.position = vehicle->object.position;
				placement.position.z += 2.f + (real)made;
				biped_index = object_new(&placement);
				if (biped_index == NONE)
					break;
				if (unit_enter_seat(biped_index, vehicle_index, seat))
				{
					made++;
					platform_log("scene packs: board: a passenger in seat %d", seat);
				}
				else
				{
					object_delete(biped_index);
				}
			}
			platform_log("scene packs: board: %d passengers aboard %s", made, tag_get_name(vehicle->definition_index));
		}
		else
		{
			struct object_iterator iterator;
			struct object_datum *object;
			long riders = 0;

			object_iterator_new(&iterator, _object_mask_unit, 0);
			while ((object = object_iterator_next(&iterator)) != NULL)
			{
				struct unit_datum *rider = (struct unit_datum *)object;

				if (object->object.parent_object_index == vehicle_index && iterator.index != vehicle_index)
				{
					riders++;
					/* (a rider's place is its vehicle's frame's) */
					platform_log("scene packs: riders: seat %d: %s%s at %.2f %.2f %.2f in it", rider->unit.parent_seat_index,
						iterator.index == player->unit_index ? "the player, " : "", tag_get_name(object->definition_index),
						object->object.position.x, object->object.position.y, object->object.position.z);
				}
			}
			platform_log("scene packs: riders: %ld in %s at %.2f %.2f %.2f", riders, tag_get_name(vehicle->definition_index),
				vehicle->object.position.x, vehicle->object.position.y, vehicle->object.position.z);
		}
		return TRUE;
	}
	/* (tests) "pack census": projectiles, units alive and dead, vehicles */
	if (!strcmp(word, "census"))
	{
		struct object_iterator iterator;
		struct object_datum *object;
		long projectiles = 0, alive = 0, dead = 0, vehicles = 0;

		object_iterator_new(&iterator, _object_mask_projectile, 0);
		while (object_iterator_next(&iterator))
			projectiles++;
		object_iterator_new(&iterator, _object_mask_unit, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			if (object->object.type == _object_type_vehicle)
				vehicles++;
			else if (TEST_FLAG(object->object.damage_flags, _object_dead_bit))
				dead++;
			else
				alive++;
		}
		platform_log("scene packs: census: %ld projectiles, %ld characters alive, %ld dead, %ld vehicles", projectiles, alive,
			dead, vehicles);
		return TRUE;
	}
	/* (tests) "pack preview [colour|off]": the Customization screen's preview
	(menu_scene_objects.c) */
	if (!strcmp(word, "preview"))
	{
		if (!strcmp(name, "off"))
			menu_scene_spartan_hide();
		else if (name[0] && !strcmp(name, "camera"))
			platform_log("scene packs: preview: %s", menu_scene_spartan_show("multiplayer -40 -1.8 15.5 0 0", "1.6 -0.3 -0.4 -10",
				NONE) ? "shown" : "no scene");
		else if (name[0] && menu_scene_spartan_show(NULL, NULL, (short)atoi(name)) == FALSE)
			menu_scene_spartan_color((short)atoi(name));
		else if (!name[0])
			platform_log("scene packs: preview: %s", menu_scene_spartan_show(NULL, NULL, NONE) ? "shown" : "no scene");
		return TRUE;
	}
	if (!strcmp(word, "list"))
	{
		for (index = 0; index < scene_packs.pack_count; index++)
		{
			struct scene_pack_slot const *slot = &scene_packs.packs[index];

			platform_log("scene packs: %s: %s, %ld tags from %ld, %lu KB of the tag cache%s%s", slot->name,
				scene_packs_state_name(state_get(slot)), slot->count, slot->first_index, slot->bytes / 1024,
				slot->why[0] ? "; " : "", slot->why);
		}
		platform_log("scene packs: %d packs, %lu KB of the tag cache held", scene_packs.pack_count,
			scene_packs.reserved / 1024);
		return TRUE;
	}
	return FALSE;
}
