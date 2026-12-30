/*
LUA_SCRIPTING.C

Mods' Lua scripts written for Chimera's Lua API (lua_scripting.h), so that
what modders wrote for Chimera carries over: SPV3's HUD, legs and skulls,
a map's own script (Bigass's), and anyone's own. On unless lua.scripts
(CHIMERA SCRIPTS) is off, but for SPV3 mode's own, which run either way.

Where scripts are, in the data folder (the one holding maps/), as Chimera
lays out its chimera\lua folder, so a player's Halo PC scripts can be copied
over as they are:
  chimera\lua\scripts\global\*.lua   loaded at the first map, kept for the run
  chimera\lua\global\*.lua           the same (Chimera's older layout)
  chimera\lua\scripts\map\<map>.lua  loaded with that map, closed after it
  chimera\lua\modules\               what require and loadfile find
  chimera\lua\data\                  what io.open reads and writes
The same folders under lua\ (this game's first layout) are read too. Global
scripts load in the order of their names, the case ignored (as Windows
lists them for Chimera); a name already loaded is not loaded again. A
map's own script, which Chimera puts in the map's cache header (its
address in the tag data at 0x310, its size at 0x314), runs when the player
has no script of that map's name, sandboxed as Chimera does, on any map:
Chimera runs it only for the maps its list names, or for every map with
its memory.load_embedded_lua; here the one setting decides. The map is
named in the log by its SHA-256, never by the header's checksum, which map
tools can set to anything. Native plugins (.dll) are never loaded. (Where
a map's own script lies, and which script a map gets, are Chimera's:
lua_chimera_api_embedded_script.)
And a map pack's own (game.pack_menus, as "spv3"), loaded while its menus
are in use, the same folders under lua\<pack>\. SPV3 mode's own (lua\spv3\,
which the setup screen's installer fills) run in that mode even with
lua.scripts off, sandboxed the same, since SPV3 is made to play with them;
then only the installer's files, unchanged. Each script has a Lua state
of its own (Lua 5.4, port/third_party/lua) and Chimera's API
(lua_chimera_api.c); its memory reads and writes go through Twiddlings
(lua_twiddlings.c).

What a script may do is less than Chimera gives its global scripts, which
may do anything a program may:
  - no C modules, no bytecode, no debug library, no os.execute, os.exit,
    os.remove, os.rename or os.tmpname, no io.popen;
  - require, loadfile and dofile find .lua files under its modules folder
    alone, a name's case ignored (Windows' file names are: SPV3 asks for
    "cmt" and has "CMT"), a leading lua\ dropped (as the game folder was
    theirs);
  - io.open opens files under its data folder alone; os.getenv gives
    USERPROFILE and APPDATA as Windows paths, which io.open finds in the
    data folder's profile\ (SPV3 keeps its resume file and settings there);
  - its Lua memory is held to 64 MB;
  - what it prints (console_out, print) has any public IP address taken
    out, in the console and in debug.txt.
Lua 5.1 and LuaJIT idioms older scripts use are there (bit, math.pow, unpack,
loadstring, table.getn and the like: lua_compat_shims).
A map's own script gets Chimera's map sandbox on top: no io, load,
loadfile, dofile or require. Each script loaded is named in debug.txt, and
what a script asks for that the game does not do is logged once there,
"lua: ...", and each distinct error once.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifdef HALO_LUA

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "cache/cache_files.h"
#include "interface/terminal.h"
#include "hs/hs.h"

#include "lua_internal.h"
#include "lua_opensauce.h"
#include "lua_sapp.h"
#include "lua_scripting.h"
#include "lua_twiddlings.h"
#include "spv3_mode.h"
#include "../src/posix.h"
#include "../src/spv3_installer.h"
#ifdef HALO_CUSTOM_EDITION
#include "halo_map_families.h"
#endif
#include "../../third_party/lua/lualib.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (port/linux/src/port_config.c) */
int config_boolean(char const *name);
char const *config_string(char const *name);

void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
/* (port/linux/src/log_address.h) */
#define LOG_ADDRESS_SIZE 56
const char *log_address_peer(const unsigned char *bytes, int length, int port, char *text, int size);
/* (port/linux/src/map_file_hash.h) */
int map_file_hash_both(const char *path, unsigned char *hash, unsigned char *sha256);

/* ---------- constants */

#define LUA_SCRIPT_MEMORY_LIMIT (64u * 1024u * 1024u)
#define LUA_SCRIPT_FILE_LIMIT (4u * 1024u * 1024u)
/* the most a data folder holds before a script's writes are refused */
#define LUA_SCRIPT_DATA_LIMIT (64u * 1024u * 1024u)
/* ... and the deepest its folders go, and the most files and folders it
holds (lua_folder_size) */
#define LUA_DATA_FOLDER_DEPTH 16
#define LUA_DATA_FOLDER_ENTRIES 10000
#define LUA_LOG_ONCE_SLOTS 2048
#define LUA_ROOT "d:\\lua"
/* Chimera's own folder, as Halo PC has it beside its maps */
#define LUA_CHIMERA_ROOT "d:\\chimera\\lua"
/* the global scripts of one folder, at most */
#define LUA_MAXIMUM_FOLDER_SCRIPTS 64
/* the Windows folders a script is told it has (os.getenv) */
#define LUA_VIRTUAL_PROFILE "C:\\Users\\Player"
#define LUA_VIRTUAL_APPDATA "C:\\Users\\Player\\AppData\\Roaming"
/* how long a call into a script may run (lua_script_pcall): its chunk's
first run, and any other call; checked every so many of its instructions
(milliseconds of the script's own time: lua_clock) */
#define LUA_LOAD_TIME_LIMIT 5000u
#define LUA_CALL_TIME_LIMIT 1000u
/* ... and all its calls between two ticks (callbacks, frames, timers),
but its map's load */
#define LUA_TICK_TIME_BUDGET 20u
/* (a tick's time, at 30 a second: the budget's) */
#define LUA_TICK_MILLISECONDS 33u
#define LUA_HOOK_INSTRUCTIONS 10000
/* the objects a script may pose between two ticks (lua_scripting_object_posed) */
#define LUA_MAXIMUM_POSED_OBJECTS 16
/* execute_script's functions: Halo PC's, then OpenSauce's */
#define LUA_HS_HALO_PC_FIRST LUA_HS_FUNCTION_FIRST
#define LUA_HS_OPENSAUCE_FIRST (LUA_HS_FUNCTION_FIRST + 0x40)
#define LUA_HS_FUNCTION_END (LUA_HS_FUNCTION_FIRST + 0x100)

/* ---------- globals */

struct lua_script lua_scripts[LUA_MAXIMUM_SCRIPTS];
int lua_script_count = 0;
boolean lua_execute_script_running = FALSE;
struct lua_script *lua_running_script = NULL;

/* the objects scripts posed since the last tick */
static long lua_posed_objects[LUA_MAXIMUM_POSED_OBJECTS];
static short lua_posed_object_count = 0;
/* whether a script posed an object since the map loaded
(lua_scripting_map_poses_objects) */
static boolean lua_map_poses_objects = FALSE;

static struct
{
	boolean announced;
	boolean globals_loaded;
	/* while lua_scripting_map_load runs */
	boolean map_loading;
	char pack[32];
	/* SPV3 mode's own scripts running without lua.scripts: only the files
	the installer writes, unchanged, are read (lua_read_file) */
	boolean known_files_only;
	/* hashes of what lua_log_once has logged */
	unsigned long long logged[LUA_LOG_ONCE_SLOTS];
	int logged_count;
	boolean logged_full;
} lua_globals;

/* ---------- logging */

static unsigned long long lua_hash(
	char const *text)
{
	unsigned long long hash = 1469598103934665603ULL;

	while (*text)
	{
		hash ^= (unsigned char)*text++;
		hash *= 1099511628211ULL;
	}
	return hash ? hash : 1;
}

/* TRUE the first time key is seen */
static boolean lua_first_time(
	char const *key)
{
	unsigned long long hash = lua_hash(key);
	int slot = (int)(hash % LUA_LOG_ONCE_SLOTS);
	int probe;

	for (probe = 0; probe < LUA_LOG_ONCE_SLOTS; probe++)
	{
		unsigned long long *entry = &lua_globals.logged[(slot + probe) % LUA_LOG_ONCE_SLOTS];

		if (*entry == hash)
			return FALSE;
		if (!*entry)
		{
			if (lua_globals.logged_count + 1 >= LUA_LOG_ONCE_SLOTS)
				break;
			*entry = hash;
			lua_globals.logged_count++;
			return TRUE;
		}
	}
	if (!lua_globals.logged_full)
	{
		lua_globals.logged_full = TRUE;
		error(_error_silent, "lua: too many different things to log: no more are");
	}
	return FALSE;
}

static boolean lua_word_character(
	char character)
{
	return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
		(character >= '0' && character <= '9') || character == '_';
}

static int lua_hex_digit(
	char character)
{
	if (character >= '0' && character <= '9')
		return character - '0';
	if (character >= 'a' && character <= 'f')
		return character - 'a' + 10;
	if (character >= 'A' && character <= 'F')
		return character - 'A' + 10;
	return -1;
}

/* an IPv4 address at text: its length (0: none), its bytes */
static size_t lua_ipv4_at(
	char const *text,
	unsigned char bytes[4])
{
	size_t used = 0;
	int part;

	for (part = 0; part < 4; part++)
	{
		int value = 0, digits = 0;

		if (part)
		{
			if (text[used] != '.')
				return 0;
			used++;
		}
		while (text[used] >= '0' && text[used] <= '9' && digits < 4)
		{
			value = value * 10 + (text[used++] - '0');
			digits++;
		}
		if (!digits || digits > 3 || value > 255)
			return 0;
		bytes[part] = (unsigned char)value;
	}
	if (lua_word_character(text[used]) || (text[used] == '.' && text[used + 1] >= '0' && text[used + 1] <= '9'))
		return 0;
	return used;
}

/* an IPv6 address at text (eight groups, or fewer with one "::"): its
length (0: none), its bytes */
static size_t lua_ipv6_at(
	char const *text,
	unsigned char bytes[16])
{
	unsigned short groups[8];
	int count = 0, gap = -1;
	size_t used = 0;

	if (text[0] == ':' && text[1] == ':')
	{
		gap = 0;
		used = 2;
	}
	while (count < 8)
	{
		unsigned int value = 0;
		int digits = 0;
		unsigned char ipv4[4];
		size_t dotted;

		/* (its last 32 bits written as IPv4's, as ::ffff:8.8.8.8) */
		if (count <= 6 && (count || gap == 0) && (dotted = lua_ipv4_at(text + used, ipv4)) != 0)
		{
			groups[count++] = (unsigned short)(ipv4[0] << 8 | ipv4[1]);
			groups[count++] = (unsigned short)(ipv4[2] << 8 | ipv4[3]);
			used += dotted;
			break;
		}
		while (digits < 5 && lua_hex_digit(text[used]) >= 0)
		{
			value = value * 16 + (unsigned int)lua_hex_digit(text[used++]);
			digits++;
		}
		if (!digits)
			break;
		if (digits > 4)
			return 0;
		groups[count++] = (unsigned short)value;
		if (text[used] == ':' && text[used + 1] == ':' && gap < 0)
		{
			gap = count;
			used += 2;
		}
		else if (text[used] == ':' && lua_hex_digit(text[used + 1]) >= 0)
		{
			used++;
		}
		else
		{
			break;
		}
	}
	/* (an end of a sentence after it is no part of it) */
	if (!count || (gap < 0 && count != 8) || (gap >= 0 && count > 7) || lua_word_character(text[used]) ||
		text[used] == ':' || (text[used] == '.' && text[used + 1] >= '0' && text[used + 1] <= '9'))
	{
		return 0;
	}
	memset(bytes, 0, 16);
	{
		int index, at = 0;

		for (index = 0; index < count; index++)
		{
			if (index == gap)
				at += 8 - count;
			bytes[2 * at] = (unsigned char)(groups[index] >> 8);
			bytes[2 * at + 1] = (unsigned char)groups[index];
			at++;
		}
	}
	return used;
}

void lua_redact(
	char *text,
	size_t size)
{
	size_t length = strlen(text), used = 0, written = 0;
	size_t capacity = length + LOG_ADDRESS_SIZE * (length / 3 + 1) + 1;
	char *out = (char *)malloc(capacity);

	if (!out)
		return;
	while (used < length)
	{
		char previous = used ? text[used - 1] : ' ';
		unsigned char bytes[16];
		size_t found = 0;
		int address_length = 0;
		int port = -1;
		boolean bracket = FALSE;

		/* (an IPv4 address after anything but a digit or a dot, IP:8.8.8.8
and player_8.8.8.8 too; an IPv6 one after anything but a hexadecimal
digit, a colon or a dot) */
		if (!(previous >= '0' && previous <= '9') && previous != '.' &&
			(found = lua_ipv4_at(text + used, bytes)) != 0)
		{
			address_length = 4;
		}
		else if (lua_hex_digit(previous) < 0 && previous != ':' && previous != '.')
		{
			{
				bracket = text[used] == '[';
				if ((found = lua_ipv6_at(text + used + bracket, bytes)) != 0 && (!bracket || text[used + 1 + found] == ']'))
				{
					address_length = 16;
					found += bracket ? 2 : 0;
				}
				else
				{
					found = 0;
				}
			}
		}
		/* (loopback and unspecified, no one's, as they are) */
		if (found)
		{
			static unsigned char const zero[16] = { 0 };
			static unsigned char const loopback6[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };

			if (address_length == 4 ? bytes[0] == 127 || !memcmp(bytes, zero, 4) :
				!memcmp(bytes, zero, 16) || !memcmp(bytes, loopback6, 16))
			{
				memcpy(out + written, text + used, found);
				written += found;
				used += found;
				continue;
			}
		}
		if (found)
		{
			char tag[LOG_ADDRESS_SIZE];

			/* (its port, written after it: an IPv6 address's only bracketed) */
			if (text[used + found] == ':' && (address_length == 4 || bracket) && text[used + found + 1] >= '0' &&
				text[used + found + 1] <= '9')
			{
				size_t at = used + found + 1;
				long value = 0;

				while (text[at] >= '0' && text[at] <= '9' && value <= 65535)
					value = value * 10 + (text[at++] - '0');
				if (value <= 65535 && !lua_word_character(text[at]))
				{
					port = (int)value;
					found = at - used;
				}
			}
			log_address_peer(bytes, address_length, port, tag, sizeof(tag));
			memcpy(out + written, tag, strlen(tag));
			written += strlen(tag);
			used += found;
			continue;
		}
		out[written++] = text[used++];
	}
	out[written] = 0;
	snprintf(text, size, "%s", out);
	free(out);
}

void lua_log(
	char const *format,
	...)
{
	char text[1024];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	lua_redact(text, sizeof(text));
	error(_error_silent, "lua: %s", text);
}

void lua_log_once(
	char const *key,
	char const *format,
	...)
{
	char text[1024];
	va_list arguments;

	if (!lua_first_time(key))
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	lua_redact(text, sizeof(text));
	error(_error_silent, "lua: %s", text);
}

void lua_log_error(
	lua_State *state,
	char const *where)
{
	char const *message = lua_tostring(state, -1);
	char key[1200];

	snprintf(key, sizeof(key), "error %s %s", where, message ? message : "(no message)");
	lua_log_once(key, "%s: error: %s", where, message ? message : "(no message)");
	lua_pop(state, 1);
}

void lua_console_line(
	real_argb_color const *color,
	char const *text)
{
	char line[1024];

	snprintf(line, sizeof(line), "%s", text);
	lua_redact(line, sizeof(line));
	terminal_printf(color, "%s", line);
	error(_error_silent, "lua: console: %s", line);
}

/* ---------- scripts */

struct lua_script *lua_script_from_state(
	lua_State *state)
{
	int index;
	void *user = NULL;

	lua_getallocf(state, &user);
	for (index = 0; index < lua_script_count; index++)
	{
		if (&lua_scripts[index] == user)
			return &lua_scripts[index];
	}
	/* (every state is one of ours) */
	return &lua_scripts[0];
}

/* the clock a script's time is held to, in microseconds (wrapping): the
game thread's processor time where the system has a fine one, so that a
script isn't charged for the time the machine gave other programs (a
loaded machine stopped SPV3's scripts for time they never ran); else the
wall clock */
static unsigned int lua_clock(
	void)
{
	static int processor = -1;
	posix_ulong microseconds;

	if (processor != 0)
	{
		processor = posix_thread_processor_microseconds(&microseconds);
		if (processor)
			return (unsigned int)microseconds;
	}
	return (unsigned int)system_milliseconds() * 1000u;
}

/* the count hook (every LUA_HOOK_INSTRUCTIONS, and of a stopped script
every instruction, so that a pcall of its own cannot keep it going): an
error once the call has run past its time */
static void lua_time_hook(
	lua_State *state,
	lua_Debug *debug)
{
	struct lua_script *script = lua_script_from_state(state);

	(void)debug;
	if (script->stopped || (script->deadline && (int)(lua_clock() - script->deadline) > 0))
	{
		if (!script->stopped)
		{
			script->stopped = TRUE;
			lua_sethook(state, lua_time_hook, LUA_MASKCOUNT, 1);
		}
		luaL_error(state, "ran too long: stopped");
	}
}

int lua_script_pcall(
	lua_State *state,
	int arguments,
	int results)
{
	struct lua_script *script = lua_script_from_state(state);
	boolean outermost = !script->deadline;
	struct lua_script *was_running = lua_running_script;
	/* (a tick's budget: the calls between two ticks, not a script's first
	run nor its map's load, which may set up much) */
	boolean budgeted = script->loaded && !lua_globals.map_loading;
	unsigned long now = system_milliseconds();
	unsigned int started = lua_clock(), limit = 0;
	boolean by_budget = FALSE;
	int result;

	if (script->stopped)
	{
		lua_pop(state, arguments + 1);
		lua_pushstring(state, "stopped");
		return LUA_ERRRUN;
	}
	/* (a new tick's worth of time, a new budget, ticks or not: a paused
	game's frames too; what the last took, for the log when it closes) */
	if (outermost && budgeted && (unsigned long)(now - script->window_start) >= LUA_TICK_MILLISECONDS)
	{
		if (script->tick_spent > script->tick_peak)
			script->tick_peak = script->tick_spent;
		script->time_spent += script->tick_spent;
		script->ticks++;
		script->tick_spent = 0;
		script->window_start = now;
	}
	if (outermost)
	{
		limit = (script->loaded ? LUA_CALL_TIME_LIMIT : LUA_LOAD_TIME_LIMIT) * 1000u;
		if (budgeted && LUA_TICK_TIME_BUDGET * 1000u - script->tick_spent < limit)
		{
			limit = script->tick_spent < LUA_TICK_TIME_BUDGET * 1000u ? LUA_TICK_TIME_BUDGET * 1000u - script->tick_spent : 0;
			by_budget = TRUE;
		}
		script->deadline = started + limit;
		if (!script->deadline)
			script->deadline = 1;
	}
	lua_running_script = script;
	result = lua_pcall(state, arguments, results, 0);
	lua_running_script = was_running;
	if (outermost)
	{
		script->deadline = 0;
		if (budgeted)
			script->tick_spent += lua_clock() - started;
	}
	if (script->stopped && outermost)
	{
		char key[LUA_SCRIPT_NAME_LENGTH + 16];

		snprintf(key, sizeof(key), "stopped %s", script->name);
		if (by_budget)
		{
			lua_log_once(key, "%s: used more than %u ms in a tick: stopped, and closed at the next tick",
				script->name, LUA_TICK_TIME_BUDGET);
		}
		else
		{
			lua_log_once(key, "%s: ran for more than %u ms at once: stopped, and closed at the next tick",
				script->name, limit / 1000u);
		}
		script->loaded = FALSE;
	}
	return result;
}

/* Lua's own allocator (lauxlib.c's, with the host's C library, not the
game's memory: this unit's malloc is the game's) */
static lua_Alloc lua_host_allocate = NULL;

/* the state's allocator: Lua's own, held to LUA_SCRIPT_MEMORY_LIMIT */
static void *lua_allocate(
	void *user,
	void *block,
	size_t old_size,
	size_t new_size)
{
	struct lua_script *script = (struct lua_script *)user;
	void *result;

	if (!block)
		old_size = 0;
	if (!new_size)
	{
		lua_host_allocate(NULL, block, old_size, 0);
		script->memory -= (unsigned int)old_size;
		return NULL;
	}
	if (new_size > old_size && new_size - old_size > LUA_SCRIPT_MEMORY_LIMIT - script->memory)
	{
		lua_log_once(script->name, "%s: is over its %u MB of memory", script->name, LUA_SCRIPT_MEMORY_LIMIT >> 20);
		return NULL;
	}
	result = lua_host_allocate(NULL, block, old_size, new_size);
	if (result)
		script->memory = script->memory - (unsigned int)old_size + (unsigned int)new_size;
	return result;
}

/* a whole file at an Xbox path (d:\...), NUL terminated, or NULL; free() it */
static char *lua_read_file(
	char const *xbox_path,
	unsigned int *size)
{
	FILE *file;
	char *buffer;
	long length;

	/* (the game's fopen takes an Xbox path: port/linux/include/stdio.h) */
	file = fopen(xbox_path, "rb");
	if (!file)
		return NULL;
	if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 ||
		(unsigned long)length > LUA_SCRIPT_FILE_LIMIT || fseek(file, 0, SEEK_SET) != 0)
	{
		fclose(file);
		return NULL;
	}
	buffer = (char *)malloc((size_t)length + 1);
	if (buffer && fread(buffer, 1, (size_t)length, file) != (size_t)length)
	{
		free(buffer);
		buffer = NULL;
	}
	fclose(file);
	if (buffer)
	{
		buffer[length] = 0;
		*size = (unsigned int)length;
		/* (without lua.scripts, SPV3 mode reads only SPV3's own files as
		the installer wrote them: d:\lua\spv3\... must be one of its list,
		at its size and SHA-256) */
		if (lua_globals.known_files_only)
		{
			char const *relative = xbox_path;

			if (!_strnicmp(relative, "d:\\", 3) || !_strnicmp(relative, "d:/", 3))
				relative += 3;
			if (!spv3_installer_known_lua(relative, buffer, (unsigned long long)length))
			{
				char key[LUA_PATH_LENGTH * 2 + 16];

				snprintf(key, sizeof(key), "unknown %s", relative);
				lua_log_once(key, "%s: not one of SPV3's own files as installed (lua.scripts is off): not run",
					relative);
				free(buffer);
				return NULL;
			}
		}
	}
	return buffer;
}

char *lua_script_read_file(
	char const *xbox_path,
	unsigned int *size)
{
	return lua_read_file(xbox_path, size);
}

/* a relative path a script gave (a module's, a file's), checked and made
an Xbox path under folder: FALSE for one that would leave it */
static boolean lua_jail_path(
	char const *folder,
	char const *relative,
	char *path,
	size_t size)
{
	size_t length = strlen(folder);
	char const *cursor;
	char previous = 0;

	if (!relative[0] || relative[0] == '/' || relative[0] == '\\' || strchr(relative, ':'))
		return FALSE;
	if (length + 1 + strlen(relative) + 1 > size)
		return FALSE;
	memcpy(path, folder, length);
	path[length++] = '\\';
	for (cursor = relative; *cursor; cursor++)
	{
		char character = *cursor == '/' ? '\\' : *cursor;

		/* (no .. anywhere) */
		if (character == '.' && previous == '.')
			return FALSE;
		previous = character;
		path[length++] = character;
	}
	path[length] = 0;
	return TRUE;
}

static void lua_make_folders(char const *xbox_path);

/* whether each name in a relative path is one Windows can have: none of
its devices (CON, PRN, AUX, NUL, COM1 to COM9, LPT1 to LPT9, with or
without an extension), and none ending in a dot or a space ("." and ".."
are the jail's to refuse) */
static boolean lua_portable_names(
	char const *relative)
{
	static char const *const devices[] = { "con", "prn", "aux", "nul" };
	char const *start = relative;

	while (*start)
	{
		char name[8];
		size_t length = strcspn(start, "/\\"), base = 0;
		short index;

		if (length && (start[length - 1] == '.' || start[length - 1] == ' ') &&
			!(length == 1 && start[0] == '.') && !(length == 2 && start[0] == '.' && start[1] == '.'))
		{
			return FALSE;
		}
		/* (its name before any extension, in lower case) */
		while (base < length && start[base] != '.' && base < sizeof(name) - 1)
		{
			name[base] = (char)(start[base] >= 'A' && start[base] <= 'Z' ? start[base] + 32 : start[base]);
			base++;
		}
		name[base] = 0;
		if (base == 3 || base == 4)
		{
			for (index = 0; index < (short)NUMBEROF(devices); index++)
			{
				if (base == 3 && !strcmp(name, devices[index]))
					return FALSE;
			}
			if (base == 4 && (!strncmp(name, "com", 3) || !strncmp(name, "lpt", 3)) && name[3] >= '1' &&
				name[3] <= '9')
			{
				return FALSE;
			}
		}
		start += length;
		if (*start)
			start++;
	}
	return TRUE;
}

boolean lua_script_data_path(
	lua_State *state,
	char const *relative,
	char *path,
	size_t size)
{
	struct lua_script *script = lua_script_from_state(state);
	char folder[LUA_PATH_LENGTH + LUA_SCRIPT_NAME_LENGTH + 32];
	char name[LUA_SCRIPT_NAME_LENGTH];
	size_t length;

	snprintf(name, sizeof(name), "%s", script->name);
	length = strlen(name);
	if (length > 4 && name[length - 4] == '.')
		name[length - 4] = 0;
	if (script->data[0])
	{
		snprintf(folder, sizeof(folder), "%s", script->data);
	}
	else
	{
		snprintf(folder, sizeof(folder), "%s\\data\\%s\\%s", script->root,
			script->kind == _lua_script_map ? "map" : "global", name);
	}
	lua_make_folders(folder);
	CreateDirectoryA(folder, NULL);
	if (!relative[0] || !strcmp(relative, ".") || !strcmp(relative, "./") || !strcmp(relative, ".\\"))
	{
		if (strlen(folder) + 1 > size)
			return FALSE;
		snprintf(path, size, "%s", folder);
		return TRUE;
	}
	if (!lua_portable_names(relative))
		return FALSE;
	/* (no deeper than 16 folders down: the folder's quota counts no further) */
	{
		char const *cursor;
		int depth = 0;

		for (cursor = relative; *cursor; cursor++)
			depth += *cursor == '/' || *cursor == '\\';
		if (depth > 16)
			return FALSE;
	}
	return lua_jail_path(folder, relative, path, size);
}

/* the leading lua\ of a path relative to the game folder dropped */
static char const *lua_strip_game_folder(
	char const *path)
{
	if (!_strnicmp(path, "lua/", 4) || !_strnicmp(path, "lua\\", 4))
		return path + 4;
	if (!_strnicmp(path, "./lua/", 6) || !_strnicmp(path, ".\\lua\\", 6))
		return path + 6;
	return path;
}

static int lua_load_jailed_file(
	lua_State *state,
	char const *relative)
{
	struct lua_script *script = lua_script_from_state(state);
	char folder[LUA_PATH_LENGTH + 16], path[LUA_PATH_LENGTH * 2], chunk_name[LUA_PATH_LENGTH];
	unsigned int size = 0;
	char *text;
	int result;

	if (script->modules[0])
		snprintf(folder, sizeof(folder), "%s", script->modules);
	else
		snprintf(folder, sizeof(folder), "%s\\modules", script->root);
	if (!lua_jail_path(folder, lua_strip_game_folder(relative), path, sizeof(path)))
	{
		lua_pushnil(state);
		lua_pushfstring(state, "%s: not in the script's modules folder", relative);
		return 2;
	}
	text = lua_read_file(path, &size);
	if (!text)
	{
		lua_pushnil(state);
		lua_pushfstring(state, "%s: not found", relative);
		return 2;
	}
	snprintf(chunk_name, sizeof(chunk_name), "@%s", relative);
	result = luaL_loadbufferx(state, text, size, chunk_name, "t");
	free(text);
	if (result != LUA_OK)
	{
		lua_pushnil(state);
		lua_insert(state, -2);
		return 2;
	}
	return 1;
}

/* loadfile(path): a .lua file under the modules folder, as text */
static int lua_jailed_loadfile(
	lua_State *state)
{
	return lua_load_jailed_file(state, luaL_checkstring(state, 1));
}

/* dofile(path): the same, run */
static int lua_jailed_dofile(
	lua_State *state)
{
	if (lua_load_jailed_file(state, luaL_checkstring(state, 1)) != 1)
		return luaL_error(state, "%s", lua_tostring(state, -1));
	lua_call(state, 0, LUA_MULTRET);
	return lua_gettop(state) - 1;
}

/* load(chunk, [name], [mode], [env]): Lua's, text alone */
static int lua_text_load(
	lua_State *state)
{
	int arguments = lua_gettop(state);

	lua_pushvalue(state, lua_upvalueindex(1));
	lua_pushvalue(state, 1);
	if (arguments >= 2)
		lua_pushvalue(state, 2);
	else
		lua_pushnil(state);
	lua_pushstring(state, "t");
	if (arguments >= 4)
		lua_pushvalue(state, 4);
	lua_call(state, arguments >= 4 ? 4 : 3, 2);
	return 2;
}

/* require's searcher: name.lua or name\init.lua under the modules folder
(a dot is a folder) */
static int lua_module_searcher(
	lua_State *state)
{
	char const *name = luaL_checkstring(state, 1);
	char relative[LUA_PATH_LENGTH];
	size_t index, length = strlen(name);
	int result;

	if (length + 10 >= sizeof(relative))
		return 0;
	for (index = 0; index <= length; index++)
		relative[index] = name[index] == '.' ? '\\' : name[index];
	strcat(relative, ".lua");
	result = lua_load_jailed_file(state, relative);
	if (result == 1)
	{
		lua_pushstring(state, relative);
		return 2;
	}
	lua_pop(state, 2);
	relative[length] = 0;
	strcat(relative, "\\init.lua");
	result = lua_load_jailed_file(state, relative);
	if (result == 1)
	{
		lua_pushstring(state, relative);
		return 2;
	}
	lua_pop(state, 2);
	lua_pushfstring(state, "\n\tno module %s in the script's modules folder", name);
	return 1;
}

/* os.getenv(name): the Windows folders a script is told it has, nothing else */
static int lua_getenv(
	lua_State *state)
{
	char const *name = luaL_checkstring(state, 1);

	if (!_stricmp(name, "USERPROFILE"))
		lua_pushstring(state, LUA_VIRTUAL_PROFILE);
	else if (!_stricmp(name, "APPDATA"))
		lua_pushstring(state, LUA_VIRTUAL_APPDATA);
	else
		lua_pushnil(state);
	return 1;
}

static int lua_refused(
	lua_State *state)
{
	char const *name = lua_tostring(state, lua_upvalueindex(1));
	char key[96];

	snprintf(key, sizeof(key), "refused %s", name);
	lua_log_once(key, "%s: %s is not allowed: it does nothing", lua_script_from_state(state)->name, name);
	lua_pushnil(state);
	return 1;
}

/* makes each folder of an Xbox path's (not its last part) */
static void lua_make_folders(
	char const *xbox_path)
{
	char partial[LUA_PATH_LENGTH * 2];
	size_t index;

	for (index = 0; xbox_path[index] && index + 1 < sizeof(partial); index++)
	{
		if (xbox_path[index] == '\\' && index > 3)
		{
			memcpy(partial, xbox_path, index);
			partial[index] = 0;
			CreateDirectoryA(partial, NULL);
		}
	}
}

/* the bytes of the files in a folder and the folders in it, stopping once
past limit; a folder deeper than LUA_DATA_FOLDER_DEPTH, or more than
LUA_DATA_FOLDER_ENTRIES files and folders, counts as past it */
static unsigned long long lua_folder_size(
	char const *folder,
	int depth,
	unsigned long long limit,
	long *entries)
{
	WIN32_FIND_DATAA data;
	char pattern[LUA_PATH_LENGTH * 2 + 8];
	HANDLE find;
	unsigned long long total = 0;

	if (depth > LUA_DATA_FOLDER_DEPTH)
		return limit + 1;
	snprintf(pattern, sizeof(pattern), "%s\\*", folder);
	find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		if (!strcmp(data.cFileName, ".") || !strcmp(data.cFileName, ".."))
			continue;
		if (++*entries > LUA_DATA_FOLDER_ENTRIES)
		{
			total = limit + 1;
			break;
		}
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			char inside[LUA_PATH_LENGTH * 2 + 8];

			snprintf(inside, sizeof(inside), "%s\\%s", folder, data.cFileName);
			total += lua_folder_size(inside, depth + 1, limit, entries);
		}
		else
		{
			total += ((unsigned long long)data.nFileSizeHigh << 32) | data.nFileSizeLow;
		}
	} while (total <= limit && FindNextFileA(find, &data));
	CloseHandle(find);
	return total;
}

/* whether a script's data folder (an Xbox path) holds more than a script
may write (64 MB): its writes are refused then */
static boolean lua_data_folder_full(
	char const *folder)
{
	long entries = 0;

	return lua_folder_size(folder, 0, LUA_SCRIPT_DATA_LIMIT, &entries) > LUA_SCRIPT_DATA_LIMIT;
}

/* the folders a relative path goes down */
static int lua_path_depth(
	char const *relative)
{
	int depth = 0;

	for (; *relative; relative++)
	{
		if (*relative == '/' || *relative == '\\')
			depth++;
	}
	return depth;
}

/* io.open(path, [mode]): a file under the script's data folder; a path
under the Windows folders os.getenv gives is under its profile\ */
static int lua_jailed_open(
	lua_State *state)
{
	struct lua_script *script = lua_script_from_state(state);
	char const *given = luaL_checkstring(state, 1);
	char const *mode = luaL_optstring(state, 2, "r");
	char folder[LUA_PATH_LENGTH + 32], path[LUA_PATH_LENGTH * 2], host_path[1024];
	char const *relative = given;
	size_t profile = strlen(LUA_VIRTUAL_PROFILE);
	boolean writes = strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+');
	char data_folder[LUA_PATH_LENGTH + 16];

	/* (a SAPP script's own data folder: lua_sapp.c) */
	if (script->data[0])
		snprintf(data_folder, sizeof(data_folder), "%s", script->data);
	else
		snprintf(data_folder, sizeof(data_folder), "%s\\data", script->root);
	snprintf(folder, sizeof(folder), "%s", data_folder);
	if (!_strnicmp(given, LUA_VIRTUAL_PROFILE, profile) && (given[profile] == '\\' || given[profile] == '/'))
	{
		snprintf(folder, sizeof(folder), "%s\\profile", data_folder);
		relative = given + profile + 1;
	}
	/* (a name Windows keeps for a device, or cannot have, is refused on
	every system: a script and its files play the same on each) */
	if (!lua_portable_names(relative))
	{
		char key[LUA_PATH_LENGTH + 16];

		snprintf(key, sizeof(key), "open name %s", given);
		lua_log_once(key, "%s: io.open: %s has a name a file cannot have on every system: refused", script->name,
			given);
		lua_pushnil(state);
		lua_pushfstring(state, "%s: not a file name every system can have", given);
		return 2;
	}
	if (!lua_jail_path(folder, relative, path, sizeof(path)) || lua_path_depth(relative) > LUA_DATA_FOLDER_DEPTH)
	{
		char key[LUA_PATH_LENGTH + 16];

		snprintf(key, sizeof(key), "open %s", given);
		lua_log_once(key, "%s: io.open: %s is outside the script's data folder: refused", script->name, given);
		lua_pushnil(state);
		lua_pushfstring(state, "%s: outside the script's data folder", given);
		return 2;
	}
	if (writes)
	{
		if (lua_data_folder_full(data_folder))
		{
			char key[LUA_SCRIPT_NAME_LENGTH + 16];

			snprintf(key, sizeof(key), "full %s", script->name);
			lua_log_once(key, "%s: io.open: its data folder holds more than %u MB: no more writes", script->name,
				LUA_SCRIPT_DATA_LIMIT >> 20);
			lua_pushnil(state);
			lua_pushstring(state, "the script's data folder is full");
			return 2;
		}
		lua_make_folders(path);
	}
	platform_translate_path(path, host_path, sizeof(host_path));
	lua_pushvalue(state, lua_upvalueindex(1));
	lua_pushstring(state, host_path);
	lua_pushstring(state, mode);
	lua_call(state, 2, 3);
	return 3;
}

/* setmetatable(table, metatable): Lua's, but a metatable with a __gc (a
finalizer) is refused. Lua runs finalizers with hooks off, when it
collects, outside any call into the script: one that never returned would
hang the game where the time limit cannot reach. A table marked without a
__gc is never finalized, though one is added later */
static int lua_guarded_setmetatable(
	lua_State *state)
{
	if (lua_istable(state, 2))
	{
		lua_pushstring(state, "__gc");
		lua_rawget(state, 2);
		if (!lua_isnil(state, -1))
			return luaL_error(state, "setmetatable: a __gc metamethod is not allowed here");
		lua_pop(state, 1);
	}
	lua_pushvalue(state, lua_upvalueindex(1));
	lua_insert(state, 1);
	lua_call(state, lua_gettop(state) - 1, LUA_MULTRET);
	return lua_gettop(state);
}

/* print(...): into debug.txt */
static int lua_print(
	lua_State *state)
{
	int arguments = lua_gettop(state), index;
	luaL_Buffer buffer;

	luaL_buffinit(state, &buffer);
	for (index = 1; index <= arguments; index++)
	{
		if (index > 1)
			luaL_addchar(&buffer, '\t');
		luaL_tolstring(state, index, NULL);
		luaL_addvalue(&buffer);
	}
	luaL_pushresult(&buffer);
	lua_log("%s: %s", lua_script_from_state(state)->name, lua_tostring(state, -1));
	return 0;
}

static void lua_set_field_nil(
	lua_State *state,
	char const *table,
	char const *field)
{
	lua_getglobal(state, table);
	if (lua_istable(state, -1))
	{
		lua_pushnil(state);
		lua_setfield(state, -2, field);
	}
	lua_pop(state, 1);
}

static void lua_set_field_refused(
	lua_State *state,
	char const *table,
	char const *field)
{
	char name[64];

	snprintf(name, sizeof(name), "%s.%s", table, field);
	lua_getglobal(state, table);
	lua_pushstring(state, name);
	lua_pushcclosure(state, lua_refused, 1);
	lua_setfield(state, -2, field);
	lua_pop(state, 1);
}

/* Lua 5.1 / LuaJIT idioms Chimera's scripts use, in Lua (run once as a state opens) */
static char const lua_compat_shims[] =
	"local tonumber, type, error, floor, mtype, tointeger, fmod = tonumber, type, error, math.floor, math.type, math.tointeger, math.fmod\n"
	"local format, sub, upper, rep = string.format, string.sub, string.upper, string.rep\n"
	"local M = 0xFFFFFFFF\n"
	"local function int(x)\n"
	"  local n = tonumber(x)\n"
	"  if n == nil then error(\"bad argument #1 (number expected, got \" .. type(x) .. \")\", 3) end\n"
	"  if mtype(n) == \"float\" then\n"
	"    if n ~= n or n == math.huge or n == -math.huge then return 0 end\n"
	"    n = floor(n + 0.5)\n"
	"    n = tointeger(fmod(n, 4294967296.0)) or 0\n"
	"  end\n"
	"  return n & M\n"
	"end\n"
	"local function signed(u) if u >= 0x80000000 then return u - 0x100000000 end return u end\n"
	"local bit = {}\n"
	"function bit.tobit(x) return signed(int(x)) end\n"
	"function bit.bnot(x) return signed(~int(x) & M) end\n"
	"function bit.band(x, ...) local r = int(x) for i = 1, select(\"#\", ...) do r = r & int((select(i, ...))) end return signed(r) end\n"
	"function bit.bor(x, ...) local r = int(x) for i = 1, select(\"#\", ...) do r = r | int((select(i, ...))) end return signed(r) end\n"
	"function bit.bxor(x, ...) local r = int(x) for i = 1, select(\"#\", ...) do r = r ~ int((select(i, ...))) end return signed(r) end\n"
	"function bit.lshift(x, n) return signed((int(x) << (int(n) & 31)) & M) end\n"
	"function bit.rshift(x, n) return signed(int(x) >> (int(n) & 31)) end\n"
	"function bit.arshift(x, n) return signed(signed(int(x)) // (1 << (int(n) & 31)) & M) end\n"
	"function bit.rol(x, n) local u, k = int(x), int(n) & 31 return signed(((u << k) | (u >> (32 - k))) & M) end\n"
	"function bit.ror(x, n) local u, k = int(x), int(n) & 31 return signed(((u >> k) | (u << (32 - k))) & M) end\n"
	"function bit.bswap(x) local u = int(x) return signed(((u & 0xFF) << 24) | ((u & 0xFF00) << 8) | ((u >> 8) & 0xFF00) | (u >> 24)) end\n"
	"function bit.tohex(x, n)\n"
	"  n = n == nil and 8 or signed(int(n))\n"
	"  local text = format(\"%08x\", int(x))\n"
	"  if n < 0 then n = -n text = upper(text) end\n"
	"  if n > 8 then n = 8 end\n"
	"  return sub(text, 9 - n)\n"
	"end\n"
	"_G.bit = bit\n"
	"local b32 = {}\n"
	"local function u(x) return int(x) end\n"
	"function b32.bnot(x) return ~u(x) & M end\n"
	"function b32.band(...) local r = M for i = 1, select(\"#\", ...) do r = r & u((select(i, ...))) end return r end\n"
	"function b32.bor(...) local r = 0 for i = 1, select(\"#\", ...) do r = r | u((select(i, ...))) end return r end\n"
	"function b32.bxor(...) local r = 0 for i = 1, select(\"#\", ...) do r = r ~ u((select(i, ...))) end return r end\n"
	"function b32.btest(...) return b32.band(...) ~= 0 end\n"
	"function b32.lshift(x, n) n = tointeger(n) or floor(n) if n < 0 then return b32.rshift(x, -n) end if n >= 32 then return 0 end return (u(x) << n) & M end\n"
	"function b32.rshift(x, n) n = tointeger(n) or floor(n) if n < 0 then return b32.lshift(x, -n) end if n >= 32 then return 0 end return u(x) >> n end\n"
	"function b32.arshift(x, n)\n"
	"  n = tointeger(n) or floor(n)\n"
	"  if n < 0 then return b32.lshift(x, -n) end\n"
	"  local v = u(x)\n"
	"  if n >= 32 then return v >= 0x80000000 and M or 0 end\n"
	"  return (signed(v) // (1 << n)) & M\n"
	"end\n"
	"function b32.lrotate(x, n) local v, k = u(x), (tointeger(n) or floor(n)) & 31 return ((v << k) | (v >> (32 - k))) & M end\n"
	"function b32.rrotate(x, n) return b32.lrotate(x, -(tointeger(n) or floor(n))) end\n"
	"local function field(f, w) w = w or 1 if f < 0 then error(\"field cannot be negative\", 3) end if w <= 0 then error(\"width must be positive\", 3) end if f + w > 32 then error(\"trying to access non-existent bits\", 3) end return (1 << w) - 1 end\n"
	"function b32.extract(x, f, w) local mask = field(f, w) return (u(x) >> f) & mask end\n"
	"function b32.replace(x, v, f, w) local mask = field(f, w) return (u(x) & ~(mask << f) & M) | ((u(v) & mask) << f) end\n"
	"_G.bit32 = b32\n"
	"unpack = unpack or table.unpack\n"
	"math.pow = math.pow or function(x, y) return x ^ y end\n"
	"math.mod = math.mod or math.fmod\n"
	"math.log10 = math.log10 or function(x) return math.log(x, 10) end\n"
	"math.ldexp = math.ldexp or function(m, e) return m * 2.0 ^ e end\n"
	"math.atan2 = math.atan2 or function(y, x) return math.atan(y, x) end\n"
	"math.cosh = math.cosh or function(x) return (math.exp(x) + math.exp(-x)) / 2 end\n"
	"math.sinh = math.sinh or function(x) return (math.exp(x) - math.exp(-x)) / 2 end\n"
	"math.tanh = math.tanh or function(x) local a, b = math.exp(x), math.exp(-x) return (a - b) / (a + b) end\n"
	"math.frexp = math.frexp or function(x)\n"
	"  if x == 0 or x ~= x or x == math.huge or x == -math.huge then return x, 0 end\n"
	"  local e = floor(math.log(math.abs(x), 2)) + 1\n"
	"  local m = x / 2.0 ^ e\n"
	"  if math.abs(m) >= 1 then m = m / 2 e = e + 1 elseif math.abs(m) < 0.5 then m = m * 2 e = e - 1 end\n"
	"  return m, e\n"
	"end\n"
	"string.gfind = string.gfind or string.gmatch\n"
	"table.getn = table.getn or function(t) return #t end\n"
	"table.maxn = table.maxn or function(t) local n = 0 for k in pairs(t) do if type(k) == \"number\" and k > n then n = k end end return n end\n"
	"table.foreach = table.foreach or function(t, f) for k, v in pairs(t) do local r = f(k, v) if r ~= nil then return r end end end\n"
	"table.foreachi = table.foreachi or function(t, f) for i = 1, #t do local r = f(i, t[i]) if r ~= nil then return r end end end\n";

/* Lua 5.1's getfenv and setfenv, for the functions a script has (its own
state's: no other script's environment is in reach). A function's
environment is its _ENV upvalue; setfenv gives the function an upvalue of its
own (not the chunk's, which every function of the script shares) */
static boolean lua_fenv_function(
	lua_State *state,
	int index)
{
	lua_Debug debug;

	if (lua_isfunction(state, index))
	{
		lua_pushvalue(state, index);
		return TRUE;
	}
	if (lua_isnoneornil(state, index) || (lua_isinteger(state, index) && lua_tointeger(state, index) == 0))
		return FALSE;
	/* (a level: 1 is the function that calls getfenv) */
	luaL_argcheck(state, lua_isinteger(state, index) && lua_tointeger(state, index) > 0, index,
		"function or level expected");
	if (!lua_getstack(state, (int)lua_tointeger(state, index), &debug))
		luaL_argerror(state, index, "invalid level");
	lua_getinfo(state, "f", &debug);
	return TRUE;
}

/* the _ENV upvalue of the function on the top of the stack: its number, or 0 */
static int lua_fenv_upvalue(
	lua_State *state)
{
	int index;
	char const *name;

	for (index = 1; (name = lua_getupvalue(state, -1, index)) != NULL; index++)
	{
		lua_pop(state, 1);
		if (!strcmp(name, "_ENV"))
			return index;
	}
	return 0;
}

static int lua_getfenv(
	lua_State *state)
{
	int upvalue;

	if (!lua_fenv_function(state, 1) || lua_iscfunction(state, -1) || !(upvalue = lua_fenv_upvalue(state)))
	{
		lua_pushglobaltable(state);
		return 1;
	}
	lua_getupvalue(state, -1, upvalue);
	return 1;
}

static int lua_setfenv(
	lua_State *state)
{
	int upvalue;

	luaL_checktype(state, 2, LUA_TTABLE);
	if (!lua_fenv_function(state, 1))
	{
		/* (setfenv(0, t) changed the running thread's: not here) */
		return luaL_error(state, "setfenv: cannot set the global environment");
	}
	if (lua_iscfunction(state, -1) || !(upvalue = lua_fenv_upvalue(state)))
		return luaL_error(state, "setfenv: cannot change the environment of that function");
	/* a function with t as its own _ENV, whose upvalue is joined to */
	if (luaL_loadstring(state, "local _ENV = ...; return function() return _ENV end") != LUA_OK)
		return lua_error(state);
	lua_pushvalue(state, 2);
	lua_call(state, 1, 1);
	lua_upvaluejoin(state, -2, upvalue, -1, 1);
	lua_pop(state, 1);
	return 1;
}

/* the libraries, as the header says */
static void lua_open_sandboxed(
	lua_State *state,
	boolean sandbox)
{
	static luaL_Reg const libraries[] =
	{
		{ LUA_GNAME, luaopen_base },
		{ LUA_LOADLIBNAME, luaopen_package },
		{ LUA_COLIBNAME, luaopen_coroutine },
		{ LUA_TABLIBNAME, luaopen_table },
		{ LUA_IOLIBNAME, luaopen_io },
		{ LUA_OSLIBNAME, luaopen_os },
		{ LUA_STRLIBNAME, luaopen_string },
		{ LUA_MATHLIBNAME, luaopen_math },
		{ LUA_UTF8LIBNAME, luaopen_utf8 },
	};
	static char const *const io_removed[] = { "popen", "lines", "input", "output", "read", "write", "tmpfile", "close" };
	static char const *const os_removed[] = { "exit", "remove", "rename", "tmpname", "setlocale" };
	short index;

	for (index = 0; index < (short)NUMBEROF(libraries); index++)
	{
		luaL_requiref(state, libraries[index].name, libraries[index].func, 1);
		lua_pop(state, 1);
	}

	/* base: no files but the modules folder's, text alone */
	lua_register(state, "loadfile", lua_jailed_loadfile);
	lua_register(state, "dofile", lua_jailed_dofile);
	lua_register(state, "print", lua_print);
	lua_getglobal(state, "setmetatable");
	lua_pushcclosure(state, lua_guarded_setmetatable, 1);
	lua_setglobal(state, "setmetatable");
	/* (and an open file's metatable, whose __gc a script could otherwise
	set to its own function, is not given out) */
	if (luaL_getmetatable(state, LUA_FILEHANDLE) == LUA_TTABLE)
	{
		lua_pushboolean(state, 0);
		lua_setfield(state, -2, "__metatable");
	}
	lua_pop(state, 1);
	lua_getglobal(state, "load");
	lua_pushcclosure(state, lua_text_load, 1);
	lua_setglobal(state, "load");
	/* (Lua 5.1's loadstring, the same text-only load; a map's own script
	has neither) */
	lua_getglobal(state, "load");
	lua_setglobal(state, "loadstring");
	lua_register(state, "getfenv", lua_getfenv);
	lua_register(state, "setfenv", lua_setfenv);
	if (luaL_dostring(state, lua_compat_shims) != LUA_OK)
		lua_pop(state, 1);

	/* package: the modules folder's searcher after the preloaded */
	lua_getglobal(state, LUA_LOADLIBNAME);
	lua_pushstring(state, "");
	lua_setfield(state, -2, "path");
	lua_pushstring(state, "");
	lua_setfield(state, -2, "cpath");
	lua_pushnil(state);
	lua_setfield(state, -2, "loadlib");
	lua_getfield(state, -1, "searchers");
	lua_rawgeti(state, -1, 1);
	lua_newtable(state);
	lua_insert(state, -2);
	lua_rawseti(state, -2, 1);
	lua_pushcfunction(state, lua_module_searcher);
	lua_rawseti(state, -2, 2);
	lua_setfield(state, -3, "searchers");
	lua_pop(state, 2);

	/* io: open alone, in the data folder */
	lua_getglobal(state, LUA_IOLIBNAME);
	lua_getfield(state, -1, "open");
	lua_pushcclosure(state, lua_jailed_open, 1);
	lua_setfield(state, -2, "open");
	lua_pop(state, 1);
	for (index = 0; index < (short)NUMBEROF(io_removed); index++)
		lua_set_field_nil(state, LUA_IOLIBNAME, io_removed[index]);

	/* os: the time, and the Windows folders */
	lua_getglobal(state, LUA_OSLIBNAME);
	lua_pushcfunction(state, lua_getenv);
	lua_setfield(state, -2, "getenv");
	lua_pop(state, 1);
	lua_set_field_refused(state, LUA_OSLIBNAME, "execute");
	for (index = 0; index < (short)NUMBEROF(os_removed); index++)
		lua_set_field_nil(state, LUA_OSLIBNAME, os_removed[index]);

	/* a map's own script: Chimera's map sandbox (lua_script.cpp), and
package too, whose loaded table still holds io and the searchers that
load files (Chimera leaves it) */
	if (sandbox)
	{
		static char const *const removed[] = { "io", "dofile", "getfenv", "setfenv", "load", "loadfile", "loadstring", "require",
			"package" };

		for (index = 0; index < (short)NUMBEROF(removed); index++)
		{
			lua_pushnil(state);
			lua_setglobal(state, removed[index]);
		}
		lua_set_field_nil(state, LUA_OSLIBNAME, "execute");
		/* (and out of the registry's loaded modules, which only the
		debug library, not given, would reach) */
		lua_getfield(state, LUA_REGISTRYINDEX, LUA_LOADED_TABLE);
		lua_pushnil(state);
		lua_setfield(state, -2, LUA_IOLIBNAME);
		lua_pushnil(state);
		lua_setfield(state, -2, LUA_LOADLIBNAME);
		lua_pop(state, 1);
	}
}

static void lua_script_close(
	struct lua_script *script)
{
	if (script->state)
	{
		if (script->loaded && script->callbacks[_lua_callback_unload].function[0])
		{
			lua_getglobal(script->state, script->callbacks[_lua_callback_unload].function);
			if (lua_script_pcall(script->state, 0, 0) != LUA_OK)
				lua_log_error(script->state, script->name);
		}
		/* (its API's own: a SAPP script's OnScriptUnload, lua_sapp.c) */
		if (script->close)
			script->close(script);
		lua_close(script->state);
	}
	memset(script, 0, sizeof(*script));
}

/* closes the scripts of a kind (or, number_of_lua_script_kinds, the
stopped ones: lua_script_pcall; or -1 - index, the one at index), keeping
the others in order */
static void lua_close_kind(
	int kind)
{
	int index, kept = 0;

	for (index = 0; index < lua_script_count; index++)
	{
		if (kind < 0 ? index == -1 - kind : kind == number_of_lua_script_kinds ? lua_scripts[index].stopped :
			(int)lua_scripts[index].kind == kind)
		{
			lua_log("%s: closed (its calls took %u ms over %u ticks' time, at most %u ms in one)", lua_scripts[index].name,
				(unsigned int)(lua_scripts[index].time_spent / 1000u), (unsigned int)lua_scripts[index].ticks,
				(unsigned int)(lua_scripts[index].tick_peak / 1000u));
			lua_script_close(&lua_scripts[index]);
			continue;
		}
		if (kept != index)
		{
			/* (the state's allocator names its script: moved with it) */
			lua_scripts[kept] = lua_scripts[index];
			lua_setallocf(lua_scripts[kept].state, lua_allocate, &lua_scripts[kept]);
			memset(&lua_scripts[index], 0, sizeof(lua_scripts[index]));
		}
		kept++;
	}
	lua_script_count = kept;
}

void lua_script_close_kind(
	int kind)
{
	if (kind >= 0 && kind < number_of_lua_script_kinds)
		lua_close_kind(kind);
}

void lua_script_close_index(
	int index)
{
	if (index >= 0 && index < lua_script_count)
		lua_close_kind(-1 - index);
}

/* a script from its text (size bytes, NUL terminated): its own state, the
API, and its chunk run; FALSE if it did not load (logged) */
static boolean lua_script_load_text(
	char const *root,
	char const *name,
	char const *where,
	enum lua_script_kind kind,
	boolean sandbox,
	char const *text,
	unsigned int size)
{
	return lua_script_load_api(root, name, where, kind, sandbox, text, size, lua_chimera_api_register,
		lua_chimera_api_run) != NULL;
}

struct lua_script *lua_script_load_api(
	char const *root,
	char const *name,
	char const *where,
	enum lua_script_kind kind,
	boolean sandbox,
	char const *text,
	unsigned int size,
	void (*register_api)(lua_State *state),
	boolean (*run)(struct lua_script *script, char const *chunk, unsigned int size))
{
	struct lua_script *script;

	if (lua_script_count >= LUA_MAXIMUM_SCRIPTS)
	{
		lua_log("%s: not loaded: %d scripts already are", where, LUA_MAXIMUM_SCRIPTS);
		return NULL;
	}
	script = &lua_scripts[lua_script_count++];
	memset(script, 0, sizeof(*script));
	csstrncpy(script->name, name, LUA_SCRIPT_NAME_LENGTH - 1);
	csstrncpy(script->root, root, LUA_PATH_LENGTH - 1);
	script->kind = kind;
	script->sandbox = sandbox;
	script->version = LUA_CHIMERA_API_VERSION;
	if (!lua_host_allocate)
	{
		lua_State *probe = luaL_newstate();

		if (probe)
		{
			lua_host_allocate = lua_getallocf(probe, NULL);
			lua_close(probe);
		}
	}
	script->state = lua_host_allocate ? lua_newstate(lua_allocate, script) : NULL;
	if (!script->state)
	{
		lua_log("%s: no memory for it", where);
		lua_script_count--;
		return NULL;
	}
	lua_sethook(script->state, lua_time_hook, LUA_MASKCOUNT, LUA_HOOK_INSTRUCTIONS);
	lua_open_sandboxed(script->state, script->sandbox);
	register_api(script->state);
	lua_log("%s: loading (%u bytes%s)", where, size, sandbox ? ", sandboxed" : "");
	if (!run(script, text, size))
	{
		if (script->close)
			script->close(script);
		lua_close(script->state);
		memset(script, 0, sizeof(*script));
		lua_script_count--;
		return NULL;
	}
	lua_log("%s: loaded", where);
	return script;
}

static void lua_script_load(
	char const *root,
	char const *file_path,
	char const *name,
	enum lua_script_kind kind)
{
	unsigned int size = 0;
	char *text;
	char const *where = file_path;

	/* (named in the log by its place in the data folder) */
	if (!_strnicmp(where, "d:\\", 3))
		where += 3;
	if (lua_script_count >= LUA_MAXIMUM_SCRIPTS)
	{
		lua_log("%s: not loaded: %d scripts already are", where, LUA_MAXIMUM_SCRIPTS);
		return;
	}
	text = lua_read_file(file_path, &size);
	if (!text)
	{
		lua_log("%s: could not be read", where);
		return;
	}
	/* (debug.lua_sandbox_all: tools/test_lua_sandbox.py tries a map's own
	scripts' limits with scripts from the folders) */
	lua_script_load_text(root, name, where, kind, config_boolean("debug.lua_sandbox_all") ? TRUE : FALSE, text, size);
	free(text);
}

/* whether a script of this name (any case) is loaded */
static boolean lua_script_loaded(
	char const *name)
{
	int index;

	for (index = 0; index < lua_script_count; index++)
	{
		if (!_stricmp(lua_scripts[index].name, name))
			return TRUE;
	}
	return FALSE;
}

static int lua_compare_names(
	void const *a,
	void const *b)
{
	return _stricmp((char const *)a, (char const *)b);
}

/* every .lua file in folder (under root), in the order of their names, the
case ignored (as Windows lists them for Chimera); one whose name is loaded
already (from another folder) is not loaded again */
static void lua_load_global_folder(
	char const *root,
	char const *folder,
	enum lua_script_kind kind)
{
	static char names[LUA_MAXIMUM_FOLDER_SCRIPTS][LUA_SCRIPT_NAME_LENGTH];
	WIN32_FIND_DATAA data;
	char pattern[LUA_PATH_LENGTH + 32];
	HANDLE find;
	int count = 0, index;

	snprintf(pattern, sizeof(pattern), "%s\\%s\\*.lua", root, folder);
	find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return;
	do
	{
		size_t length = strlen(data.cFileName);

		if (length <= 4 || _stricmp(data.cFileName + length - 4, ".lua"))
			continue;
		if (length >= LUA_SCRIPT_NAME_LENGTH)
		{
			lua_log("%s\\%s\\%s: not loaded: its name is too long", root + 3, folder, data.cFileName);
			continue;
		}
		if (count >= LUA_MAXIMUM_FOLDER_SCRIPTS)
		{
			lua_log("%s\\%s: more than %d scripts: the rest are not loaded", root + 3, folder,
				LUA_MAXIMUM_FOLDER_SCRIPTS);
			break;
		}
		snprintf(names[count++], LUA_SCRIPT_NAME_LENGTH, "%s", data.cFileName);
	} while (FindNextFileA(find, &data));
	CloseHandle(find);
	qsort(names, (size_t)count, sizeof(names[0]), lua_compare_names);
	for (index = 0; index < count; index++)
	{
		char path[LUA_PATH_LENGTH * 2];

		snprintf(path, sizeof(path), "%s\\%s\\%s", root, folder, names[index]);
		if (lua_script_loaded(names[index]))
		{
			lua_log("%s: not loaded: a script of its name already is", path + 3);
			continue;
		}
		lua_script_load(root, path, names[index], kind);
	}
}

/* every .lua file in root\scripts\global */
static void lua_load_global_scripts(
	char const *root,
	enum lua_script_kind kind)
{
	lua_load_global_folder(root, "scripts\\global", kind);
}

/* the player's script for the map (root\scripts\map\<map>.lua): whether
there is one */
static boolean lua_load_map_script(
	char const *root,
	char const *map)
{
	char path[LUA_PATH_LENGTH * 2], name[LUA_SCRIPT_NAME_LENGTH];
	unsigned int size;
	char *text;

	snprintf(path, sizeof(path), "%s\\scripts\\map\\%s.lua", root, map);
	text = lua_read_file(path, &size);
	if (!text)
		return FALSE;
	free(text);
	snprintf(name, sizeof(name), "%s.lua", map);
	if (lua_script_loaded(name))
	{
		lua_log("%s: not loaded: a script of its name already is", path + 3);
		return TRUE;
	}
	lua_script_load(root, path, name, _lua_script_map);
	return TRUE;
}

/* the map's own script (lua_chimera_api_embedded_script), run sandboxed,
the map named by its file's SHA-256, never the header's checksum: map tools
can set that to anything */
static void lua_load_embedded_script(
	char const *map)
{
	char name[LUA_SCRIPT_NAME_LENGTH], where[LUA_SCRIPT_NAME_LENGTH + 80];
	unsigned int size = 0;
	char *text = lua_chimera_api_embedded_script(map, &size);

	if (!text)
		return;
	snprintf(where, sizeof(where), "map %s's own script", map);
#ifdef HALO_CUSTOM_EDITION
	{
		char file[64], path[LUA_PATH_LENGTH];
		unsigned char hash[64], sha256[32];
		short family = map_family_parse(cache_file_loaded_map_name(), file, sizeof(file));

		if (family != _map_family_xbox && map_family_find(family, file, path, sizeof(path)) &&
			map_file_hash_both(path, hash, sha256))
		{
			snprintf(where, sizeof(where), "map %s's own script (map sha256 %02x%02x%02x%02x%02x%02x%02x%02x...)",
				map, sha256[0], sha256[1], sha256[2], sha256[3], sha256[4], sha256[5], sha256[6], sha256[7]);
		}
	}
#endif
	/* (as Chimera names it: <map>.map, its data folder data\map\<map>) */
	snprintf(name, sizeof(name), "%s.map", map);
	lua_script_load_text(LUA_CHIMERA_ROOT, name, where, _lua_script_map, TRUE, text, size);
	free(text);
}

static boolean lua_enabled(
	void)
{
#ifdef HALO_SERVER
	/* (the dedicated server runs SAPP's scripts alone, lua_sapp.c: a map's
	Chimera script is for its players' games, never the server's) */
	return FALSE;
#else
	return config_boolean("lua.scripts");
#endif
}

/* the pack whose menus are in use (game.pack_menus), "" for none */
static void lua_current_pack(
	char *pack,
	size_t size)
{
	char const *value = config_string("game.pack_menus");
	size_t index;

	snprintf(pack, size, "%s", value);
	for (index = 0; pack[index]; index++)
	{
		char character = pack[index];

		if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
			(character >= '0' && character <= '9') || character == '_' || character == '-'))
		{
			pack[0] = 0;
			return;
		}
	}
}

/* ---------- public code */

static void lua_scripting_map_load_scripts(void);

void lua_scripting_map_load(
	void)
{
	lua_map_poses_objects = FALSE;
	/* (its calls are not held to a tick's budget: lua_script_pcall) */
	lua_globals.map_loading = TRUE;
	lua_scripting_map_load_scripts();
	lua_globals.map_loading = FALSE;
}

static void lua_scripting_map_load_scripts(
	void)
{
	char pack[sizeof(lua_globals.pack)];
	char map[0x20 + 1];
	int index;
	boolean all = lua_enabled();

	lua_chimera_api_map_changed();
#ifdef HALO_SERVER
	(void)pack;
	(void)map;
	(void)index;
	(void)all;
	lua_sapp_map_load();
	return;
#endif

	/* (SPV3 mode's own scripts run in that mode without lua.scripts: the
	pack's alone, not the player's global or map ones) */
	lua_current_pack(pack, sizeof(pack));
	if (!all && !(spv3_mode_active() && !strcmp(pack, "spv3")))
		pack[0] = 0;
	lua_globals.known_files_only = !all;
	if (!all && !pack[0])
	{
		if (lua_script_count)
		{
			lua_close_kind(_lua_script_map);
			lua_close_kind(_lua_script_pack);
			lua_close_kind(_lua_script_global);
			lua_globals.globals_loaded = FALSE;
			lua_globals.pack[0] = 0;
		}
		return;
	}
	if (!lua_globals.announced)
	{
		lua_globals.announced = TRUE;
		lua_log("on: %s, Chimera's Lua API %.3f, scripts from the data folder's %s", LUA_RELEASE,
			LUA_CHIMERA_API_VERSION, all ? "chimera\\lua and lua, and maps' own" :
			"lua\\spv3 (SPV3 mode's own; lua.scripts is off)");
	}
	if (all && !lua_globals.globals_loaded)
	{
		lua_globals.globals_loaded = TRUE;
		/* (Chimera's folder, its older layout's, then this game's first) */
		lua_load_global_scripts(LUA_CHIMERA_ROOT, _lua_script_global);
		lua_load_global_folder(LUA_CHIMERA_ROOT, "global", _lua_script_global);
		lua_load_global_scripts(LUA_ROOT, _lua_script_global);
	}
	else if (!all && lua_globals.globals_loaded)
	{
		lua_close_kind(_lua_script_global);
		lua_globals.globals_loaded = FALSE;
	}
	if (strcmp(pack, lua_globals.pack))
	{
		lua_close_kind(_lua_script_pack);
		snprintf(lua_globals.pack, sizeof(lua_globals.pack), "%s", pack);
		if (pack[0])
		{
			char root[LUA_PATH_LENGTH];

			snprintf(root, sizeof(root), "%s\\%s", LUA_ROOT, pack);
			lua_load_global_scripts(root, _lua_script_pack);
		}
	}

	/* the map's own, by the name its scripts see */
	lua_close_kind(_lua_script_map);
	map[0] = 0;
	{
		/* (the cache header's name, as Chimera's: the scenario's) */
		void const *header = cache_file_loaded_header();

		if (header)
		{
			memcpy(map, (char const *)header + 0x20, 0x20);
			map[0x20] = 0;
		}
	}
	if (map[0] && !strpbrk(map, "\\/:."))
	{
		/* (the player's own script for the map, else the map's own, as
		Chimera chooses) */
		if (all && !lua_load_map_script(LUA_CHIMERA_ROOT, map) && !lua_load_map_script(LUA_ROOT, map))
			lua_load_embedded_script(map);
		if (lua_globals.pack[0])
		{
			char root[LUA_PATH_LENGTH];

			snprintf(root, sizeof(root), "%s\\%s", LUA_ROOT, lua_globals.pack);
			lua_load_map_script(root, map);
		}
	}

	lua_opensauce_map_load();
	for (index = 0; index < lua_script_count; index++)
	{
		if (lua_scripts[index].kind != _lua_script_sapp)
			lua_chimera_api_refresh(lua_scripts[index].state);
	}
	if (lua_script_count)
		lua_log("map %s: %d script(s), calling map load", map, lua_script_count);
	lua_chimera_api_call(_lua_callback_map_load);
}

void lua_scripting_map_unload(
	void)
{
	lua_sapp_map_unload();
	lua_chimera_text_clear();
	twiddlings_map_unload();
	if (lua_script_count)
		lua_close_kind(_lua_script_map);
	lua_map_poses_objects = FALSE;
	lua_chimera_api_map_unload();
}

void lua_scripting_pretick(
	void)
{
	int index, stopped;

	/* (a tick poses every object anew) */
	lua_posed_object_count = 0;
	if (!lua_script_count)
		return;

	/* (scripts that ran too long: lua_script_pcall) */
	for (index = 0, stopped = 0; index < lua_script_count; index++)
		stopped |= lua_scripts[index].stopped;
	if (stopped)
	{
		lua_close_kind(number_of_lua_script_kinds);
		if (!lua_script_count)
			return;
	}
	for (index = 0; index < lua_script_count; index++)
	{
		/* (a SAPP script's globals are its own) */
		if (lua_scripts[index].kind != _lua_script_sapp)
			lua_chimera_api_refresh(lua_scripts[index].state);
	}
	lua_chimera_api_call(_lua_callback_pretick);
}

void lua_scripting_tick(
	void)
{
	lua_sapp_tick();
	if (!lua_script_count)
		return;
	lua_opensauce_tick();
	lua_chimera_api_timers();
	lua_chimera_api_call(_lua_callback_tick);
}

void lua_scripting_preframe(
	void)
{
	/* (draw_text's texts last a frame: the scripts ask again in this one) */
	lua_chimera_text_clear();
	if (lua_script_count)
		lua_chimera_api_call(_lua_callback_preframe);
}

void lua_scripting_frame(
	void)
{
	if (!lua_script_count)
		return;
	lua_chimera_api_timers();
	lua_chimera_api_call(_lua_callback_frame);
}

boolean lua_scripting_command(
	char const *command)
{
	if (!lua_script_count)
		return TRUE;
	return lua_chimera_api_call_allow(_lua_callback_command, command);
}

boolean lua_scripting_rcon_message(
	char const *text)
{
	if (!lua_script_count)
		return TRUE;
	return lua_chimera_api_call_allow(_lua_callback_rcon_message, text);
}

boolean lua_scripting_precamera_wanted(
	void)
{
	int index;

	for (index = 0; index < lua_script_count; index++)
	{
		if (lua_scripts[index].loaded && lua_scripts[index].callbacks[_lua_callback_precamera].function[0])
			return TRUE;
	}
	return FALSE;
}

void lua_scripting_precamera(
	float position[3],
	float *field_of_view,
	float forward[3],
	float up[3])
{
	if (lua_script_count)
		lua_chimera_api_precamera(position, field_of_view, forward, up);
}

struct hs_function_definition *lua_scripting_hs_function(
	short index)
{
	if (index < LUA_HS_FUNCTION_FIRST || index >= LUA_HS_FUNCTION_END)
		return NULL;
	if (index < LUA_HS_OPENSAUCE_FIRST)
		return twiddlings_hs_function((short)(index - LUA_HS_HALO_PC_FIRST));
	return lua_opensauce_hs_function((short)(index - LUA_HS_OPENSAUCE_FIRST));
}

/* what a sandboxed script (a map's own) may not name in execute_script:
what crashes or quits the game, saves or loads cores, checkpoints and
saved games, writes files, changes the profile, the controls, the mods or
the game's speed, ends or skips the game, recompiles scripts, joins or
leaves games, or runs a server (each a whole name, or a prefix ending in _) */
static char const *const lua_sandbox_refused_names[] =
{
	"crash", "quit", "core_", "connect", "disconnect", "map_name", "multiplayer_map_name", "map_reset", "sv_",
	"profile_", "starting_profile", "delete_save_game_files", "game_save", "game_save_", "game_revert",
	"checkpoint_save", "checkpoint_load", "console_dump_to_file", "sound_cache_dump_to_file", "debug_memory",
	"debug_memory_", "debug_camera_save", "debug_camera_load", "radiosity_save", "message_metrics_dump",
	"objects_dump_memory", "network_client_dump", "network_server_dump", "network_game_start_now",
	"fast_setup_network_server", "cheats_load", "config_one_control", "mods_reload", "recording_",
	"cutscene_recording", "script_doc", "script_recompile", "game_won", "game_lost", "game_skip_ticks", "game_speed",
};

boolean lua_scripting_hs_function_refused(
	char const *name)
{
	short index;

	if (!lua_execute_script_running || !name || !lua_running_script || !lua_running_script->sandbox)
		return FALSE;
	for (index = 0; index < (short)NUMBEROF(lua_sandbox_refused_names); index++)
	{
		char const *refused = lua_sandbox_refused_names[index];
		size_t length = strlen(refused);

		if (refused[length - 1] == '_' ? !_strnicmp(name, refused, length) : !_stricmp(name, refused))
		{
			char key[96];

			snprintf(key, sizeof(key), "sandbox script %s", refused);
			lua_log_once(key, "%s: execute_script: %s is not allowed in a map's own script: skipped",
				lua_running_script->name, name);
			return TRUE;
		}
	}
	/* (and what the map's own scripts may not call or set: hs.c's lists) */
	if (hs_name_denied_to_map_scripts(name))
	{
		char key[96];

		snprintf(key, sizeof(key), "sandbox script %.64s", name);
		lua_log_once(key, "%s: execute_script: %.64s is not allowed in a map's own script: skipped",
			lua_running_script->name, name);
		return TRUE;
	}
	return FALSE;
}

short lua_scripting_hs_function_find(
	char const *name)
{
	short index;

	if (!lua_execute_script_running || !name)
		return NONE;
	/* (OpenSauce's only on its maps: lua_opensauce.c) */
	index = lua_opensauce_hs_function_find(name);
	if (index != NONE && index < LUA_HS_FUNCTION_END - LUA_HS_OPENSAUCE_FIRST)
		return (short)(LUA_HS_OPENSAUCE_FIRST + index);
	index = twiddlings_hs_function_find(name);
	if (index != NONE && index < LUA_HS_OPENSAUCE_FIRST - LUA_HS_HALO_PC_FIRST)
		return (short)(LUA_HS_HALO_PC_FIRST + index);
	return NONE;
}

void lua_scripting_note_posed(
	long object_index)
{
	short index;

	lua_map_poses_objects = TRUE;
	for (index = 0; index < lua_posed_object_count; index++)
	{
		if (lua_posed_objects[index] == object_index)
			return;
	}
	if (lua_posed_object_count < LUA_MAXIMUM_POSED_OBJECTS)
	{
		lua_posed_objects[lua_posed_object_count++] = object_index;
		return;
	}
	lua_log_once("posed full", "more than %d objects posed by scripts in a tick: the rest are drawn as the ticks left "
		"them", LUA_MAXIMUM_POSED_OBJECTS);
}

boolean lua_scripting_map_poses_objects(
	void)
{
	return lua_map_poses_objects;
}

boolean lua_scripting_object_posed(
	long object_index)
{
	short index;

	for (index = 0; index < lua_posed_object_count; index++)
	{
		if (lua_posed_objects[index] == object_index)
			return TRUE;
	}
	return FALSE;
}

#endif
