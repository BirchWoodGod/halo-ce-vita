/*
GAME_STATE_XBOX.C

symbols in this file:
001AFBB0 0160:
	_game_state_allocate_buffer (0000)
001AFD10 0040:
	_game_state_free_buffer (0000)
001AFD50 00d0:
	_game_state_create_or_open_file (0000)
001AFE20 0040:
	_game_state_close_file (0000)
001AFE60 00e0:
	_game_state_write_to_file (0000)
001AFF40 0120:
	_game_state_read_from_file (0000)
001B0060 0090:
	_game_state_write_core (0000)
001B00F0 0080:
	_game_state_read_core_header (0000)
001B0170 00a0:
	_game_state_read_core (0000)
001B0210 0010:
	_game_state_get_persistent_storage_filename (0000)
001B0220 0020:
	_game_state_get_persistent_storage_path (0000)
001B0240 0030:
	_delete_persistent_storage (0000)
001B0270 0190:
	_game_state_open_persistent_storage (0000)
001B0400 01b0:
	_game_state_read_header_from_persistent_storage (0000)
001B05B0 0160:
	_game_state_write_to_persistent_storage (0000)
001B0710 00b0:
	_game_state_read_from_persistent_storage (0000)
001B07C0 0020:
	_game_state_create_persistent_storage (0000)
002A8084 001f:
	??_C@_0BP@IDAHEHI@?$CIunsigned?5long?$CJresult?$DN?$DNaddress?$AA@ (0000)
002A80A4 001e:
	??_C@_0BO@BBKFFHIP@?$CB?$CIgpu_size?$CG?$CICPU_PAGE_SIZE?91?$CJ?$CJ?$AA@ (0000)
002A80C4 001e:
	??_C@_0BO@BHHCKDPL@?$CB?$CIcpu_size?$CG?$CICPU_PAGE_SIZE?91?$CJ?$CJ?$AA@ (0000)
002A80E4 000b:
	??_C@_0L@JBLOLKNC@gpu_size?$DO0?$AA@ (0000)
002A80F0 000b:
	??_C@_0L@CBGHMJFA@cpu_size?$DO0?$AA@ (0000)
002A80FC 002a:
	??_C@_0CK@FIOMLFFF@?$CBxbox_game_state_globals?4buffer_@ (0000)
002A8128 002d:
	??_C@_0CN@KDCMADJG@c?3?2halo?2SOURCE?2saved?5games?2game_@ (0000)
002A8158 0029:
	??_C@_0CJ@FFFLELDG@xbox_game_state_globals?4buffer_a@ (0000)
002A8184 002e:
	??_C@_0CO@BEKHBMJJ@couldn?8t?5open?5or?5create?5saved?5ga@ (0000)
002A81B4 0010:
	??_C@_0BA@MOOKLLKO@z?3?2savegame?4bin?$AA@ (0000)
002A81C4 0023:
	??_C@_0CD@DDMIEKAL@?$CBxbox_game_state_globals?4file_op@ (0000)
002A81E8 0022:
	??_C@_0CC@CLCLOOEI@xbox_game_state_globals?4file_ope@ (0000)
002A820C 0025:
	??_C@_0CF@BLHGLGEN@couldn?8t?5write?5saved?5game?5file?5?$CI@ (0000)
002A8234 0024:
	??_C@_0CE@CPCCDNFP@couldn?8t?5read?5saved?5game?5file?5?$CI?$CD@ (0000)
002A8258 0048:
	??_C@_0EI@JODPNGEB@xbox_game_state_globals?4file_val@ (0000)
002A82A0 000b:
	??_C@_0L@BACPNKLN@d?3?2core?2?$CFs?$AA@ (0000)
002A82AC 0008:
	??_C@_07ELALHFFD@d?3?2core?$AA@ (0000)
002A82B4 0036:
	??_C@_0DG@PGBLNDAA@game?5state?5has?5been?5corrupted?5?$CIt@ (0000)
002A82EC 000d:
	??_C@_0N@KAKGDJDL@savegame?4bin?$AA@ (0000)
002A82FC 0030:
	??_C@_0DA@GAKEGFCK@couldn?8t?5open?5or?5create?5persiste@ (0000)
002A832C 0028:
	??_C@_0CI@LDKKAEDE@couldn?8t?5resize?5persistent?5stora@ (0000)
002A8354 0033:
	??_C@_0DD@EGEEEGAD@couldn?8t?5read?5header?5from?5persis@ (0000)
002A8388 0026:
	??_C@_0CG@JDCOBIBA@checksum?5failed?5on?5persistent?5st@ (0000)
002A83B0 002c:
	??_C@_0CM@LDKGDBEH@failed?5to?5write?5to?5persistent?5st@ (0000)
002A83DC 0021:
	??_C@_0CB@GFGKONGF@header_size?$DMsizeof?$CIsaved_header?$CJ@ (0000)
002A8400 002d:
	??_C@_0CN@DOEIAHAD@failed?5to?5read?5from?5persistent?5s@ (0000)
004D27D0 0014:
	_xbox_game_state_globals (0000)
*/

/* ---------- headers */

#include "cache/physical_memory_map.h"
#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "interface/player_ui.h"
#include "main/main.h"
#include "memory/crc.h"
#include "saved games/game_state.h"
#include "sound/sound_manager.h"
#include <xtl.h>

/* ---------- constants */

enum
{
	CPU_PAGE_SIZE = 0x1000,
#ifndef HALO_XBOX_CONSOLE
	/* the native builds' larger game state (halo_port_capacity.h); the saved
	game files only need to hold it */
	GAME_STATE_SIZE = HALO_PORT_GAME_STATE_SIZE,
	GAME_STATE_FILE_SIZE = HALO_PORT_GAME_STATE_SIZE
#else
	GAME_STATE_SIZE = HALO_PORT_GAME_STATE_SIZE,
	/* (the Xbox's file is the game state and 0x3B000 more) */
	GAME_STATE_FILE_SIZE = HALO_PORT_GAME_STATE_SIZE + 0x3B000
#endif
};

/* ---------- structures */

struct xbox_game_state_globals_prefix
{
	boolean buffer_allocated;
	byte reserved001[3];
	void *buffer;
	long buffer_size;
	boolean file_open;
	boolean file_valid_for_read;
	byte reserved00E[2];
	HANDLE handle;
};
#ifndef HALO_64BIT

typedef char verify_xbox_game_state_buffer_offset[
	offsetof(struct xbox_game_state_globals_prefix, buffer) == 0x4 ? 1 : -1];
typedef char verify_xbox_game_state_file_open_offset[
	offsetof(struct xbox_game_state_globals_prefix, file_open) == 0xC ? 1 : -1];
typedef char verify_xbox_game_state_handle_offset[
	offsetof(struct xbox_game_state_globals_prefix, handle) == 0x10 ? 1 : -1];
typedef char verify_xbox_game_state_globals_prefix_size[
	sizeof(struct xbox_game_state_globals_prefix) == 0x14 ? 1 : -1];
#endif

/* ---------- prototypes */

static void game_state_header_terminate(
	void *header,
	long header_size);
static HANDLE game_state_open_persistent_storage(
	const char *directory);

/* ---------- globals */

static struct xbox_game_state_globals_prefix xbox_game_state_globals = { 0 };

/* port: the persistent storage's zeroes and its checksum's reads, which
retail kept on the stack (16 KB and 128 KB). With the calls under them that
was 144 KB of stack in one place, more than a Wii U application's main
thread has, and the campaign froze after its map loaded. One buffer serves
both: the zeroes are written before the reads begin. The original Xbox keeps
retail's stack buffers: its 512 KB stack has room for them. */
#define PERSISTENT_STORAGE_BUFFER_SIZE (128*1024)
#ifndef HALO_XBOX_CONSOLE
static byte persistent_storage_buffer[PERSISTENT_STORAGE_BUFFER_SIZE];
#endif


#ifdef HALO_XBOX_CONSOLE
/* the console has no room beside the game state (3.3 MB on a 64 MB box), so a
saved game is read straight into the game state in chunks, as retail did, and
checked where it lies (game_state_image_accept takes an image that is the live
state). A file that is refused leaves the state unusable: the callers start the
map over (revert) or have already refused the file by its header and checksum. */
static boolean game_state_read_in_place(
	HANDLE file,
	long size)
{
	enum { CHUNK_SIZE = 128*1024 };
	byte *base = xbox_game_state_globals.buffer;
	long offset;

	if (size != xbox_game_state_globals.buffer_size ||
		SetFilePointer(file, 0, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
		return FALSE;
	for (offset = 0; offset < size; offset += CHUNK_SIZE)
	{
		unsigned long bytes_read;
		long chunk = MIN(CHUNK_SIZE, size - offset);

		if (!ReadFile(file, base + offset, chunk, &bytes_read, NULL) || bytes_read != chunk)
			return FALSE;
	}

	return game_state_image_accept(base, size);
}
#else
/* port: the native builds read a saved game beside the game state and take
it once checked (game_state_image_accept). The block it is read into is made
at the first read and kept: a revert, a core and the saved game each made
and freed one of the game state's whole size (16 MB on the consoles), which
a console's heap may not have in one piece by then. Only a campaign reads
one, so the most the game holds is no more than before. It is let go when a
map that is not a campaign's starts, and at the end
(game_state_image_buffer_release). */
static void *game_state_image;
static long game_state_image_size;

#ifdef HALO_CONSOLE_STATE_IN_PLACE
/* port: a console whose heap has no room for a second game state (the Vita:
its 20 MB state in a 48 MB heap) reads a saved game straight into the game
state, as the original Xbox does (game_state_read_in_place): the "image" is
the game state itself, which game_state_image_accept checks where it lies.
A file refused after its read leaves the state unusable, and the map starts
over (game_state_revert, game_state_read_from_persistent_storage). The saved
game a campaign map starts from is checked first, its checksum read through a
small buffer, and read over the game state only when it is taken
(game_state_take_persistent_storage_image) */
static boolean game_state_image_in_place(
	void const *image)
{
	return image && image == xbox_game_state_globals.buffer;
}
#endif

#line 213
static void *game_state_image_buffer(
	long size)
{
#ifdef HALO_CONSOLE_STATE_IN_PLACE
	return size == xbox_game_state_globals.buffer_size ? xbox_game_state_globals.buffer : NULL;
#else
#line 216
	if (size > game_state_image_size)
	{
		/* (the game's free takes no NULL: debug_memory.c) */
		if (game_state_image)
			free(game_state_image);
		game_state_image = malloc(size);
		game_state_image_size = game_state_image ? size : 0;
	}

	return game_state_image;
#endif
#line 226
}

void game_state_image_buffer_release(
	void)
{
	if (game_state_image)
		free(game_state_image);
	game_state_image = NULL;
	game_state_image_size = 0;
}
#endif

/* ---------- public code */

void *game_state_allocate_buffer(
	unsigned long address,
	unsigned long cpu_size,
	unsigned long gpu_size)
{
	void *result;

	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		46,
		!xbox_game_state_globals.buffer_allocated);
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		48,
		address);
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		49,
		cpu_size>0);
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		50,
		gpu_size>0);
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		53,
		!(cpu_size&(CPU_PAGE_SIZE-1)));
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		54,
		!(gpu_size&(CPU_PAGE_SIZE-1)));

	result = physical_memory_get_game_state_base_address();
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		58,
		result);
#ifdef HALO_ADDRESS_TRANSLATED
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		59,
		(unsigned long)xbox_address(result)==address);
#else
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		59,
		(unsigned long)result==address);
#endif

	XPhysicalProtect(
#ifdef HALO_ADDRESS_TRANSLATED
		xbox_pointer(address+cpu_size),
#else
		(void *)(address+cpu_size),
#endif
		gpu_size,
		PAGE_READWRITE|PAGE_WRITECOMBINE);

	xbox_game_state_globals.buffer_allocated = TRUE;
#ifdef HALO_ADDRESS_TRANSLATED
	xbox_game_state_globals.buffer = xbox_pointer(address);
#else
	xbox_game_state_globals.buffer = (void *)address;
#endif
	xbox_game_state_globals.buffer_size = cpu_size+gpu_size;

	return result;
}

void game_state_free_buffer(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		75,
		xbox_game_state_globals.buffer_allocated);
	XPhysicalFree(xbox_game_state_globals.buffer);
	xbox_game_state_globals.buffer_allocated = FALSE;

	return;
}

void game_state_create_or_open_file(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		86,
		xbox_game_state_globals.buffer_allocated);
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		87,
		!xbox_game_state_globals.file_open);

	xbox_game_state_globals.handle = CreateFileA("z:\\savegame.bin",
		GENERIC_READ|GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
		FILE_FLAG_NO_BUFFERING|FILE_FLAG_SEQUENTIAL_SCAN, NULL);
	if (xbox_game_state_globals.handle != INVALID_HANDLE_VALUE &&
		SetFilePointer(xbox_game_state_globals.handle, GAME_STATE_FILE_SIZE, NULL,
			FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
		SetEndOfFile(xbox_game_state_globals.handle))
	{
		xbox_game_state_globals.file_open = TRUE;
	}
	else
	{
		match_vassert(
			"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
			97,
			FALSE,
			csprintf(temporary, "couldn't open or create saved game file (#%d)",
				GetLastError()));
	}

	return;
}

void game_state_close_file(
	void)
{
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		106,
		xbox_game_state_globals.file_open);
	CloseHandle(xbox_game_state_globals.handle);
	xbox_game_state_globals.file_open = FALSE;

	return;
}

boolean game_state_write_to_file(
	void)
{
	unsigned long bytes_written;
	boolean result = FALSE;

	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		120,
		xbox_game_state_globals.buffer_allocated);
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		121,
		xbox_game_state_globals.file_open);

	if (SetFilePointer(xbox_game_state_globals.handle, 0, NULL, FILE_BEGIN) !=
			INVALID_SET_FILE_POINTER &&
		WriteFile(xbox_game_state_globals.handle, xbox_game_state_globals.buffer,
			xbox_game_state_globals.buffer_size, &bytes_written, NULL) &&
		bytes_written == xbox_game_state_globals.buffer_size)
	{
		xbox_game_state_globals.file_valid_for_read = TRUE;
		result = TRUE;
	}
	else
	{
		match_vassert(
			"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
			132,
			FALSE,
			csprintf(temporary, "couldn't write saved game file (#%d)", GetLastError()));
	}

	return result;
}

boolean game_state_read_from_file(
	void)
{
	boolean result = FALSE;
#ifndef HALO_XBOX_CONSOLE
	unsigned long bytes_read;
	void *image;
#endif

	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		144,
		xbox_game_state_globals.buffer_allocated);
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		145,
		xbox_game_state_globals.file_open);
	match_assert(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		146,
		xbox_game_state_globals.file_valid_for_read || recover_saved_games_hack);

#ifdef HALO_XBOX_CONSOLE
	if (game_state_read_in_place(xbox_game_state_globals.handle,
			xbox_game_state_globals.buffer_size))
	{
		result = TRUE;
	}
	else
	{
		match_vassert(
			"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
			156,
			FALSE,
			csprintf(temporary, "couldn't read saved game file (#%d)", GetLastError()));
	}
#else
	/* port: read beside the game state, and taken once checked */
	image = game_state_image_buffer(xbox_game_state_globals.buffer_size);
	if (image &&
		SetFilePointer(xbox_game_state_globals.handle, 0, NULL, FILE_BEGIN) !=
			INVALID_SET_FILE_POINTER &&
		ReadFile(xbox_game_state_globals.handle, image,
			xbox_game_state_globals.buffer_size, &bytes_read, NULL) &&
		bytes_read == xbox_game_state_globals.buffer_size &&
		game_state_image_accept(image, xbox_game_state_globals.buffer_size))
	{
		result = TRUE;
	}
	else
	{
#if defined(HALO_SWITCH_CONSOLE) || defined(HALO_CONSOLE_STATE_IN_PLACE)
		/* port: a file that cannot be read, or an image that is not taken
		(game_state_image_accept: a saved game of another build, or one
		written with the window elsewhere), is not the end of the game:
		game_state_revert starts the map over on FALSE, as it says. The
		assert below is live in this build (the desktop's release builds
		drop it), and halted the game before the revert could. */
		error(_error_silent, "couldn't read saved game file (#%d): the map starts over", GetLastError());
#else
#line 410
		match_vassert(
			"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
			156,
			FALSE,
			csprintf(temporary, "couldn't read saved game file (#%d)", GetLastError()));
#endif
#line 415
	}
#endif

	return result;
}

boolean game_state_write_core(
	const char *name,
	void *buffer,
	long buffer_size)
{
	char path[1024];
	HANDLE file;
	unsigned long bytes_written;
	boolean result = FALSE;

	CreateDirectoryA("d:\\core", NULL);
	sprintf(path, "d:\\core\\%s", name);
	file = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
		NULL);
	if (file != INVALID_HANDLE_VALUE)
	{
		if (WriteFile(file, buffer, buffer_size, &bytes_written, NULL) &&
			bytes_written == buffer_size)
		{
			result = TRUE;
		}
	}
	CloseHandle(file);

	return result;
}

boolean game_state_read_core_header(
	const char *name,
	void *header,
	long header_size)
{
	char path[1024];
	HANDLE file;
	unsigned long bytes_read;
	boolean result = FALSE;

	sprintf(path, "d:\\core\\%s", name);
	file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
		NULL);
	if (file != INVALID_HANDLE_VALUE)
	{
		if (ReadFile(file, header, header_size, &bytes_read, NULL) &&
			bytes_read == header_size)
		{
			game_state_header_terminate(header, header_size);
			result = TRUE;
		}
	}
	CloseHandle(file);

	return result;
}

void game_state_read_core(
	const char *name,
	void *buffer,
	long buffer_size)
{
#ifdef HALO_XBOX_CONSOLE
	HANDLE file;
	char path[1024];

	sprintf(path, "d:\\core\\%s", name);
	file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
		NULL);
	/* port: evaluated in every build (match_vassert_evaluated): the read is
	the work, and a console's build without asserts never read the core */
	match_vassert_evaluated(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		226,
		file != INVALID_HANDLE_VALUE && game_state_read_in_place(file, buffer_size),
		"game state has been corrupted (thank you, come again)");
	(void)buffer;
	if (file != INVALID_HANDLE_VALUE)
		CloseHandle(file);

	return;
#else
	char path[1024];
	HANDLE file;
	unsigned long bytes_read;
	void *image = game_state_image_buffer(buffer_size);

	sprintf(path, "d:\\core\\%s", name);
	file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
		NULL);
	/* port: read beside the game state, and taken once checked; evaluated
	in every build (match_vassert_evaluated): the read is the work, and a
	console's build without asserts never read the core */
	match_vassert_evaluated(
		"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
		226,
		image && file != INVALID_HANDLE_VALUE &&
			ReadFile(file, image, buffer_size, &bytes_read, NULL) &&
			bytes_read == buffer_size &&
			game_state_image_accept(image, buffer_size),
		"game state has been corrupted (thank you, come again)");
	(void)buffer;
	CloseHandle(file);

	return;
#endif
}

const char *game_state_get_persistent_storage_filename(
	void)
{
	return "savegame.bin";
}

static __inline boolean game_state_get_persistent_storage_path(
	char *path)
{
	boolean result;

#if !defined(HALO_XBOX_CONSOLE) && !defined(HALO_CONSOLE_NO_NETWORK_TEST)
	boolean determinism_campaign_active(void);

	if (determinism_campaign_active())
	{
		strcpy(path, "u:\\bench\\");
		return TRUE;
	}
#endif
	result = HALO2_ELSE((HALO2_MODE() ? halo2_profile_directory(path) : player_ui_get_path_to_local_player_profile_directory(0, path) != FALSE), player_ui_get_path_to_local_player_profile_directory(0, path) != FALSE);

	return result;
}

static void delete_persistent_storage(
	void)
{
	char path[256];

	if (game_state_get_persistent_storage_path(path))
		DeleteFileA(path);

	return;
}

static HANDLE game_state_open_persistent_storage(
	const char *directory)
{
	char path[256];
	enum { ZEROES_SIZE = 16*1024 };
#ifdef HALO_XBOX_CONSOLE
	byte zeroes[ZEROES_SIZE];
#else
	/* (retail's 16 KB of zeroes) */
	byte *zeroes = persistent_storage_buffer;
#endif
	HANDLE file;
	unsigned long bytes_written;
	boolean success = FALSE;

	if (directory || game_state_get_persistent_storage_path(path))
	{
		if (directory)
		{
			strcpy(path, directory);
		}
		else
		{
			game_state_get_persistent_storage_path(path);
		}
		strcat(path, HALO2_ELSE((HALO2_MODE() ? halo2_save_file_name() : "savegame.bin"), "savegame.bin"));

		file = CreateFileA(path, GENERIC_READ|GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0,
			NULL);
		if (file != INVALID_HANDLE_VALUE)
		{
			success = TRUE;
			if (GetFileSize(file, NULL) != GAME_STATE_FILE_SIZE)
			{
				memset(zeroes, 0, ZEROES_SIZE);
				if (!WriteFile(file, zeroes, ZEROES_SIZE, &bytes_written, NULL) ||
					bytes_written != ZEROES_SIZE ||
					SetFilePointer(file, GAME_STATE_FILE_SIZE, NULL, FILE_BEGIN) ==
						INVALID_SET_FILE_POINTER ||
					!SetEndOfFile(file))
				{
					match_vassert(
						"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
						491,
						FALSE,
						csprintf(temporary,
							"couldn't resize persistent storage \"%s\"", path));
					delete_persistent_storage();
					CloseHandle(file);
					success = FALSE;
				}
			}
		}
		else
		{
			match_vassert(
				"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
				498,
				FALSE,
				csprintf(temporary, "couldn't open or create persistent storage \"%s\"",
					path));
		}
	}

	return success ? file : INVALID_HANDLE_VALUE;
}

/* port: the strings of a header read from a file end in it (the file is
anyone's) */
static void game_state_header_terminate(
	void *header,
	long header_size)
{
	if (header_size == sizeof(struct game_state_header))
	{
		struct game_state_header *game_state_header = header;

		game_state_header->map_name[NUMBEROF(game_state_header->map_name) - 1] = 0;
		game_state_header->build_number[NUMBEROF(game_state_header->build_number) - 1] = 0;
	}
}

boolean game_state_read_header_from_persistent_storage(
	void *header,
	unsigned long *header_checksum,
	long header_size,
	long buffer_size,
	boolean *corrupted)
{
#ifdef HALO_XBOX_CONSOLE
	byte buffer[PERSISTENT_STORAGE_BUFFER_SIZE];
#else
	byte *buffer = persistent_storage_buffer;
#endif
	HANDLE file;
	unsigned long checksum;
	unsigned long stored_checksum;
	unsigned long bytes_read;
	long remaining_size;
	long read_size;
	boolean result;

	file = game_state_open_persistent_storage(NULL);
	result = FALSE;
	if (corrupted)
		*corrupted = FALSE;

	if (file != INVALID_HANDLE_VALUE)
	{
		if (SetFilePointer(file, 0, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
			!ReadFile(file, header, header_size, &bytes_read, NULL) ||
			bytes_read != header_size)
		{
			game_state_header_terminate(header, header_size);
			match_vassert(
				"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
				298,
				FALSE,
				csprintf(temporary,
					"couldn't read header from persistent storage (#%d)",
					GetLastError()));
			delete_persistent_storage();
		}
		else
		{
			game_state_header_terminate(header, header_size);
			stored_checksum = *header_checksum;

			crc_new(&checksum);
			*header_checksum = 0;
			crc_checksum_buffer(&checksum, header, header_size);

			remaining_size = buffer_size-header_size;
			while (remaining_size>0)
			{
				read_size = MIN(PERSISTENT_STORAGE_BUFFER_SIZE, remaining_size);
				if (ReadFile(file, buffer, read_size, &bytes_read, NULL) &&
					bytes_read == read_size)
				{
					crc_checksum_buffer(&checksum, buffer, read_size);
				}
				sound_idle();
				remaining_size -= read_size;
			}

			if (checksum == stored_checksum)
			{
				result = TRUE;
			}
			else
			{
				if (corrupted && stored_checksum)
					*corrupted = TRUE;
				error(_error_silent, "checksum failed on persistent storage");
			}
		}
		CloseHandle(file);
	}

	return result;
}

void game_state_write_to_persistent_storage(
	void *buffer,
	unsigned long *header_checksum,
	long header_size,
	long buffer_size)
{
	byte saved_header[2048];
	HANDLE file;
	unsigned long checksum;
	unsigned long bytes_written;

	file = game_state_open_persistent_storage(NULL);
	if (file != INVALID_HANDLE_VALUE)
	{
		*header_checksum = 0;

		crc_new(&checksum);
		crc_checksum_buffer(&checksum, buffer, GAME_STATE_SIZE);
		*header_checksum = checksum;

		match_assert(
			"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
			333,
			header_size<sizeof(saved_header));

		memcpy(saved_header, buffer, header_size);
		memset(buffer, 0, header_size);

		if (SetFilePointer(file, 0, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
			!WriteFile(file, buffer, buffer_size, &bytes_written, NULL) ||
			bytes_written != buffer_size ||
			SetFilePointer(file, 0, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
			!WriteFile(file, saved_header, header_size, &bytes_written, NULL) ||
			bytes_written != header_size)
		{
			match_vassert(
				"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
				351,
				FALSE,
				csprintf(temporary, "failed to write to persistent storage (#%d)",
					GetLastError()));
			delete_persistent_storage();
		}

		memcpy(buffer, saved_header, header_size);
		CloseHandle(file);
	}

	return;
}

void game_state_read_from_persistent_storage(
	void *buffer,
	long buffer_size)
{
	HANDLE file;
#ifndef HALO_XBOX_CONSOLE
	unsigned long bytes_read;
#endif

	file = game_state_open_persistent_storage(NULL);
	if (file != INVALID_HANDLE_VALUE)
	{
#ifdef HALO_XBOX_CONSOLE
		if (!game_state_read_in_place(file, buffer_size))
		{
			match_vassert(
				"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
				383,
				FALSE,
				csprintf(temporary, "failed to read from persistent storage (#%d)",
					GetLastError()));
			delete_persistent_storage();
			/* port: the file was read over the game state before it was
			refused (game_state_read_in_place): the map starts over, as a
			revert's refused file does (game_state_revert) */
			main_reset_map();
		}
		(void)buffer;
#else
		/* port: read beside the game state, and taken once checked */
		void *image = game_state_image_buffer(buffer_size);

		if (!image ||
			SetFilePointer(file, 0, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
			!ReadFile(file, image, buffer_size, &bytes_read, NULL) ||
			bytes_read != buffer_size ||
			!game_state_image_accept(image, buffer_size))
		{
			match_vassert(
				"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
				383,
				FALSE,
				csprintf(temporary, "failed to read from persistent storage (#%d)",
					GetLastError()));
			delete_persistent_storage();
#ifdef HALO_CONSOLE_STATE_IN_PLACE
			/* (read over the game state: the map starts over) */
			if (game_state_image_in_place(image))
				main_reset_map();
#endif
#line 866
		}
		(void)buffer;
#endif
		CloseHandle(file);
	}

	return;
}

void game_state_create_persistent_storage(
	const char *path)
{
	HANDLE handle;

	handle = game_state_open_persistent_storage(path);
	if (handle != INVALID_HANDLE_VALUE)
		CloseHandle(handle);

	return;
}

/* port: the saved game's header alone, read without making the file or
reading on. FALSE for no file, or one of another size (one never written
whole, which holds no saved game). */
boolean game_state_read_persistent_storage_header(
	void *header,
	long header_size)
{
	char path[256];

	if (!game_state_get_persistent_storage_path(path))
		return FALSE;
	return game_state_read_persistent_storage_header_in(path, header, header_size);
}

/* port: as game_state_read_persistent_storage_header, the saved game in a
profile's folder given (its path, ending in a backslash or not), not player
1's active profile's (SPV3's launcher's resume, spv3_mode.c) */
boolean game_state_read_persistent_storage_header_in(
	char const *directory,
	void *header,
	long header_size)
{
	char path[256];
	HANDLE file;
	unsigned long bytes_read;
	boolean result = FALSE;
	size_t length = directory ? strlen(directory) : 0;

	/* port: room for the longest name a profile's save has (ODST's, h2_port_stubs.c) */
	if (!length || length + sizeof("\\savegame_odst.bin") > sizeof(path))
		return FALSE;
	strcpy(path, directory);
	if (path[length - 1] != '\\')
		strcat(path, "\\");
	strcat(path, HALO2_ELSE((HALO2_MODE() ? halo2_save_file_name() : "savegame.bin"), "savegame.bin"));
	file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return FALSE;
	if (GetFileSize(file, NULL) == GAME_STATE_FILE_SIZE &&
		ReadFile(file, header, header_size, &bytes_read, NULL) &&
		bytes_read == header_size)
	{
		game_state_header_terminate(header, header_size);
		result = TRUE;
	}
	CloseHandle(file);

	return result;
}

#ifndef HALO_XBOX_CONSOLE
/* port: the saved game read once, into the image's block, and checked
there: its checksum is the one game_state_write_to_persistent_storage made,
of the whole state with the checksum's own field as zero. Retail read the
file twice, once for the checksum (game_state_read_header_from_persistent_storage)
and once to take it. The image, or NULL. */
void *game_state_read_persistent_storage_image(
	long checksum_offset,
	long buffer_size)
{
	enum { CHUNK_SIZE = 1024*1024 };
	char path[256];
	HANDLE file;
	byte *image;
	unsigned long stored_checksum;
	unsigned long checksum;
	long offset;
	void *result = NULL;

	if (!game_state_get_persistent_storage_path(path))
		return NULL;
	strcat(path, HALO2_ELSE((HALO2_MODE() ? halo2_save_file_name() : "savegame.bin"), "savegame.bin"));
	file = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return NULL;
	image = game_state_image_buffer(buffer_size);
#ifdef HALO_CONSOLE_STATE_IN_PLACE
	if (game_state_image_in_place(image))
	{
		/* only checked here, through a small buffer, as retail did; read
		over the game state once it is taken (game_state_take_persistent_storage_image) */
		struct game_state_header header;

		CloseHandle(file);
		if (checksum_offset < 0 || checksum_offset + (long)sizeof(unsigned long) > (long)sizeof(header) ||
			!game_state_read_header_from_persistent_storage(&header,
				(unsigned long *)((char *)&header + checksum_offset), sizeof(header), buffer_size, NULL))
			return NULL;
		return image;
	}
#endif
#line 943
	for (offset = 0; image && offset < buffer_size; offset += CHUNK_SIZE)
	{
		unsigned long bytes_read;
		long chunk = MIN(CHUNK_SIZE, buffer_size - offset);

		if (!ReadFile(file, image + offset, chunk, &bytes_read, NULL) || bytes_read != chunk)
			break;
		/* (the sound goes on between the reads, as in retail's checksum) */
		sound_idle();
	}
	CloseHandle(file);
	if (image && offset >= buffer_size)
	{
		memcpy(&stored_checksum, image + checksum_offset, sizeof(stored_checksum));
		memset(image + checksum_offset, 0, sizeof(stored_checksum));
		crc_new(&checksum);
		crc_checksum_buffer(&checksum, image, buffer_size);
		memcpy(image + checksum_offset, &stored_checksum, sizeof(stored_checksum));
		if (checksum == stored_checksum)
			result = image;
		else
			error(_error_silent, "checksum failed on persistent storage");
	}

	return result;
}

/* port: an image read and checked above, taken as the game state; one that
is refused is gone, as game_state_read_from_persistent_storage's is */
void game_state_take_persistent_storage_image(
	void *image,
	long buffer_size)
{
#ifdef HALO_CONSOLE_STATE_IN_PLACE
	if (game_state_image_in_place(image))
	{
		/* (checked, not read yet: game_state_read_persistent_storage_image) */
		game_state_read_from_persistent_storage(image, buffer_size);
		return;
	}
#endif
#line 976
	if (!game_state_image_accept(image, buffer_size))
	{
		match_vassert(
			"c:\\halo\\SOURCE\\saved games\\game_state_xbox.c",
			383,
			FALSE,
			csprintf(temporary, "failed to read from persistent storage (#%d)",
				GetLastError()));
		delete_persistent_storage();
	}

	return;
}
#endif

/* ---------- private code */
