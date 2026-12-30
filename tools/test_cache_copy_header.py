"""A map is copied to one of the cache slots (z:\\cache00N.map) before it is
played, and the copy writes the map's header last. A copy stopped before that
(cache_files_precache_map_end, when another map is asked for) left the slot
with the header of the map it held before, over that map's data partly
overwritten. The slot was then found for the old map again
(cached_map_file_read_header, cached_map_files_find_map) and its load failed:
"the cache file ... is damaged: its tag header's signature is wrong".

cache_files_precache_map_begin now clears the slot's header on its drive
before the copy starts (cached_map_file_write_blank_header), so a stopped
copy leaves a slot that holds no map. A slot whose header can't be written is
closed and takes no copy (cached_map_files_find_free_map passes it over).

The functions are taken from source/cache/cache_files_windows.c and compiled
with stand-ins over a disc of six slots in memory."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
CACHE = (ROOT / "source" / "cache" / "cache_files_windows.c").read_text(encoding="utf-8")

FUNCTIONS = (
    "cached_map_file_get",
    "cached_map_file_invalidate",
    "cached_map_files_find_map",
    "cached_map_block_on_async_request",
    "cached_map_file_read_header",
    "cached_map_files_find_free_map",
    "cache_files_precache_map_begin",
    "cache_files_precache_map_end",
)
# (new with the fix: a tree without it builds the test without it, and fails)
OPTIONAL = ("cached_map_file_write_blank_header",)


def function(source, name):
    match = re.search(r"^(?:static )?[a-z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    if not match:
        return None
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
typedef int boolean;
#define TRUE 1
#define FALSE 0
#define NONE -1
#define _stricmp strcasecmp
#define match_assert(file, line, x) ((void)0)
#define match_vassert(file, line, x, message) ((void)0)
#define csprintf(buffer, ...) (snprintf(buffer, sizeof(buffer), __VA_ARGS__), buffer)
static char temporary[256];
enum { _error_silent };
static void error(int kind, char const *format, ...) { (void)kind; (void)format; }
static void platform_log(char const *format, ...) { (void)format; }

typedef void *HANDLE;
#define INVALID_HANDLE_VALUE ((HANDLE)(long)-1)
typedef struct { unsigned long low, high; } FILETIME;
typedef struct { unsigned long Internal, Offset, OffsetHigh; HANDLE hEvent; } OVERLAPPED;
typedef void (*LPOVERLAPPED_COMPLETION_ROUTINE)(void);
#define WAIT_IO_COMPLETION 0xC0
static unsigned long SleepEx(unsigned long ms, boolean alertable) { (void)ms; (void)alertable; return 0; }
static unsigned long GetLastError(void) { return 0; }
static long CompareFileTime(FILETIME const *a, FILETIME const *b)
{
	return a->low < b->low ? -1 : a->low > b->low ? 1 : 0;
}
enum { _scenario_type_solo, _scenario_type_multiplayer, _scenario_type_main_menu };

#define HEADER_SIGNATURE 0x68656164
struct cache_file_header
{
	unsigned long head;
	long file_length;
	short scenario_type;
	char name[32];
	char pad[2048 - 44];
};
struct cached_map_file
{
	HANDLE file;
	FILETIME last_modification_date;
	struct cache_file_header header;
};
enum { NUMBER_OF_CACHED_MAP_FILES = 6 };
struct cache_file_runtime_globals
{
	short open_map_file_index;
	boolean copy_in_progress;
	short copying_to_map_file_index;
	char copying_to_map_file_name[64];
	struct cached_map_file cached_map_files[NUMBER_OF_CACHED_MAP_FILES];
};
static struct cache_file_runtime_globals cache_file_globals;

/* ---------- the disc: six slots in memory */

enum { SLOT_BYTES = 8192 };
struct slot
{
	unsigned char bytes[SLOT_BYTES];
	boolean writes_fail;
	boolean closed;
};
static struct slot slots[NUMBER_OF_CACHED_MAP_FILES];

static boolean CloseHandle(HANDLE file) { ((struct slot *)file)->closed = TRUE; return TRUE; }
static void GetFileTime(HANDLE file, FILETIME *date, void *a, void *b) { (void)file; (void)date; (void)a; (void)b; }
static void cache_file_blocking_io_completion_routine(void) {}

/* a request completes at once: TRUE, or 2 (failed) as the port's completion says */
static boolean cached_map_issue_async_read(HANDLE file, OVERLAPPED *overlapped, void *buffer, long size,
	long offset, volatile boolean *completion_flag, LPOVERLAPPED_COMPLETION_ROUTINE routine)
{
	(void)overlapped; (void)routine;
	memcpy(buffer, ((struct slot *)file)->bytes + offset, size);
	*completion_flag = TRUE;
	return TRUE;
}
static int header_writes;
static boolean cached_map_issue_async_write(HANDLE file, OVERLAPPED *overlapped, void *buffer, long size,
	long offset, volatile boolean *completion_flag, LPOVERLAPPED_COMPLETION_ROUTINE routine)
{
	struct slot *slot = file;

	(void)overlapped; (void)routine;
	if (slot->closed)
		return FALSE;
	if (offset == 0)
		header_writes++;
	if (slot->writes_fail)
	{
		*completion_flag = 2;
		return TRUE;
	}
	memcpy(slot->bytes + offset, buffer, size);
	*completion_flag = TRUE;
	return TRUE;
}

static boolean cache_file_header_verify(struct cache_file_header const *header, char const *path, boolean quiet)
{
	(void)path; (void)quiet;
	return header->head == HEADER_SIGNATURE && header->name[0];
}
static void cached_map_file_get_path(short index, char *path) { sprintf(path, "z:\\cache%03d.map", index); }
static void cached_map_file_set_modification_date(short index) { (void)index; }
static void cached_map_file_name_family(short index, char const *name) { (void)index; (void)name; }
static long cached_map_file_get_size(short index) { (void)index; return SLOT_BYTES; }
static HANDLE cached_map_file_get_handle(short index);

/* ---------- the rest of the game */

static char const *tag_name_strip_path(char const *name)
{
	char const *last = strrchr(name, '\\');

	return last ? last + 1 : name;
}
static char const *mcc_level_name(char const *name) { (void)name; return NULL; }
static boolean mcc_cache_require(char const *name, int flags) { (void)name; (void)flags; return FALSE; }
static boolean mcc_cache_available(char const *name) { (void)name; return FALSE; }
static void map_family_parse(char const *name, char *file, int size) { snprintf(file, size, "%s", name); }
static boolean shadowrun_mode_map_file(char const *map, char *file, long size) { (void)map; (void)file; (void)size; return FALSE; }
static int damaged_errors, map_errors;
static void display_error_damaged_media(void) { damaged_errors++; }
static void cache_files_display_map_error(char const *name) { (void)name; map_errors++; }
static boolean bink_playback_stop_for_texture_cache(void) { return FALSE; }
static char copy_buffer[64];
static void *texture_cache_steal_memory(long size) { (void)size; return copy_buffer; }
static void texture_cache_return_memory(void) {}
static long cache_copy_buffer_size(boolean copy_map) { (void)copy_map; return sizeof(copy_buffer); }
static HANDLE copying_to;
static void cache_copy_begin(void *buffer, long size, HANDLE file, long file_size, char const *path)
{
	(void)buffer; (void)size; (void)file_size; (void)path;
	copying_to = file;
}
static void cache_copy_end(void) { copying_to = NULL; }
static void cache_file_get_map_path(char const *name, char *path) { sprintf(path, "d:\\maps\\%s.map", name); }

/* the maps on the DVD */
static boolean cache_file_read_header_from_dvd(char const *name, struct cache_file_header *header)
{
	static char const *const maps[] = { "bloodgulch", "chillout", "dangercanyon", "putput" };
	int index;

	for (index = 0; index < 4; index++)
	{
		if (!_stricmp(name, maps[index]))
		{
			memset(header, 0, sizeof(*header));
			header->head = HEADER_SIGNATURE;
			header->file_length = 4096;
			header->scenario_type = _scenario_type_multiplayer;
			snprintf(header->name, sizeof(header->name), "%s", maps[index]);
			return TRUE;
		}
	}
	return FALSE;
}

/* (prototypes, as the file has them) */
static struct cached_map_file *cached_map_file_get(short map_file_index);
static void cached_map_file_invalidate(short map_file_index);
static short cached_map_files_find_map(const char *map_name);
static void cached_map_file_read_header(short map_file_index);
static short cached_map_files_find_free_map(long file_length, short scenario_type);
static boolean cached_map_file_write_blank_header(short map_file_index);
boolean cache_files_precache_map_loaded(const char *map_name)
{
	return cached_map_files_find_map(tag_name_strip_path(map_name)) != NONE;
}

@FUNCTIONS@

static HANDLE cached_map_file_get_handle(short index) { return cached_map_file_get(index)->file; }

/* ---------- the cases */

/* a slot holding a map, on the drive and in memory, copied on day `day` */
static void slot_holds(short index, char const *name, unsigned long day)
{
	struct cached_map_file *map_file = cached_map_file_get(index);
	struct cache_file_header header;

	cache_file_read_header_from_dvd(name, &header);
	memset(slots[index].bytes, 'A' + index, SLOT_BYTES);
	memcpy(slots[index].bytes, &header, sizeof(header));
	map_file->header = header;
	map_file->last_modification_date.low = day;
}

/* the copy, as far as it got: the map's data, and its header last when it finished */
static void copy_writes(char const *name, boolean finished)
{
	struct slot *slot = copying_to;
	struct cache_file_header header;

	memset(slot->bytes + sizeof(header), 'z', SLOT_BYTES / 2);
	if (finished)
	{
		cache_file_read_header_from_dvd(name, &header);
		memcpy(slot->bytes, &header, sizeof(header));
	}
}

static void disc_reset(void)
{
	short index;

	memset(slots, 0, sizeof(slots));
	memset(&cache_file_globals, 0, sizeof(cache_file_globals));
	cache_file_globals.open_map_file_index = NONE;
	cache_file_globals.copying_to_map_file_index = NONE;
	for (index = 0; index < NUMBER_OF_CACHED_MAP_FILES; index++)
	{
		cache_file_globals.cached_map_files[index].file = &slots[index];
		cache_file_globals.cached_map_files[index].last_modification_date.low = 100 + index;
	}
	header_writes = damaged_errors = map_errors = 0;
	copying_to = NULL;
}

#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)

/* a copy stopped before its header: the slot holds no map, the old one isn't found in it */
static int stopped_copy(void)
{
	disc_reset();
	slot_holds(3, "bloodgulch", 1);
	CHECK(cached_map_files_find_map("bloodgulch") == 3);
	CHECK(cache_files_precache_map_begin("levels\\test\\chillout\\chillout", TRUE));
	CHECK(copying_to == &slots[3]);
	copy_writes("chillout", FALSE);
	cache_files_precache_map_end();
	/* (before the fix: found in slot 3, over chillout's data, and its load was damaged) */
	CHECK(cached_map_files_find_map("bloodgulch") == NONE);
	CHECK(cached_map_files_find_map("chillout") == NONE);
	CHECK(!cache_files_precache_map_loaded("levels\\test\\bloodgulch\\bloodgulch"));
	/* and on the drive too, for the next run */
	CHECK(((struct cache_file_header *)slots[3].bytes)->head != HEADER_SIGNATURE);
	return 0;
}

/* a copy that finishes: the slot holds the new map, as before */
static int finished_copy(void)
{
	disc_reset();
	slot_holds(3, "bloodgulch", 1);
	CHECK(cache_files_precache_map_begin("levels\\test\\chillout\\chillout", TRUE));
	copy_writes("chillout", TRUE);
	cache_files_precache_map_end();
	CHECK(cached_map_files_find_map("chillout") == 3);
	CHECK(cached_map_files_find_map("bloodgulch") == NONE);
	return 0;
}

/* a slot whose header can't be written: no copy into it, it's closed, and the next map takes another */
static int header_write_fails(void)
{
	disc_reset();
	slot_holds(3, "bloodgulch", 1);
	slot_holds(4, "dangercanyon", 2);
	slots[3].writes_fail = TRUE;
	CHECK(!cache_files_precache_map_begin("levels\\test\\chillout\\chillout", TRUE));
	CHECK(copying_to == NULL);
	CHECK(!cache_file_globals.copy_in_progress);
	CHECK(damaged_errors == 1);
	CHECK(slots[3].closed);
	CHECK(cached_map_files_find_map("bloodgulch") == NONE);
	CHECK(cache_files_precache_map_begin("levels\\test\\chillout\\chillout", TRUE));
	CHECK(copying_to == &slots[4]);
	return 0;
}

/* a map already in its slot: nothing written */
static int already_cached(void)
{
	disc_reset();
	slot_holds(3, "bloodgulch", 1);
	CHECK(cache_files_precache_map_begin("levels\\test\\bloodgulch\\bloodgulch", TRUE));
	CHECK(header_writes == 0);
	CHECK(copying_to == NULL);
	CHECK(cached_map_files_find_map("bloodgulch") == 3);
	return 0;
}

int main(int argc, char **argv)
{
	static struct { char const *name; int (*run)(void); } const cases[] = {
		{ "stopped_copy", stopped_copy },
		{ "finished_copy", finished_copy },
		{ "header_write_fails", header_write_fails },
		{ "already_cached", already_cached },
	};
	unsigned index;

	for (index = 0; index < sizeof(cases) / sizeof(cases[0]); index++)
	{
		if (argc > 1 && strcmp(argv[1], cases[index].name))
			continue;
		if (cases[index].run())
		{
			printf("%s failed\n", cases[index].name);
			return 1;
		}
	}
	printf("ok\n");
	return 0;
}
"""


@pytest.fixture(scope="module")
def harness(tmp_path_factory):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    bodies = []
    for name in FUNCTIONS:
        body = function(CACHE, name)
        assert body, name
        bodies.append(body)
    for name in OPTIONAL:
        body = function(CACHE, name)
        bodies.append(body or "static boolean %s(short index) { (void)index; return TRUE; }\n" % name)
    folder = tmp_path_factory.mktemp("cache_copy_header")
    source = folder / "cache_copy_header.c"
    source.write_text(HARNESS.replace("@FUNCTIONS@", "\n".join(bodies)), encoding="utf-8")
    binary = folder / "cache_copy_header"
    subprocess.run([cc, "-std=c99", "-O1", "-Wno-unused-function", "-o", str(binary), str(source)], check=True)
    return binary


@pytest.mark.parametrize("case", ["stopped_copy", "finished_copy", "header_write_fails", "already_cached"])
def test_cache_copy_header(harness, case):
    result = subprocess.run([str(harness), case], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout
