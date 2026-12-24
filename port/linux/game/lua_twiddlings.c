/*
LUA_TWIDDLINGS.C

Twiddlings (lua_twiddlings.h): Chimera Lua scripts' read_* and write_*,
which name Halo PC's addresses, translated to this game's memory. This
game's memory is not Halo PC's: its objects and players are laid out as the
Xbox's, the 64-bit builds keep the Xbox's memory in a window of their own,
and nothing lives at haloce.exe's addresses. So no address a script gives is
used as it is. Each is resolved by the twiddlings table to one of:
  - the tag cache: a Custom Edition map's tags are read to Halo PC's
    addresses (0x40440000 up, cache_files.c), and Halo PC's tags are laid
    out as the Xbox's, so a tag's field is at the address a script expects.
    Reads and writes, as on Halo PC (until the map loads again). The tag
    index is the exception: this game's loader keeps the instances
    elsewhere, so Halo PC's (right after the header) are read from them,
    and get_tag gives Halo PC's addresses. Three
    things are not as Halo PC had them: gbxmodels made Xbox models
    (ce_models.c), the HUD's high-resolution scale flags (ce_hud.c) and the
    BSPs' vertices (ce_bsp.c);
  - an Xbox map's tag index alone (while a game runs): its instances (a
    tag's group, id and path), so get_tag and spawn_object work as on a
    Custom Edition map, at the Xbox's addresses. Its tag data is laid out as
    the Xbox has it, not as Halo PC, so it reads 0 and is refused to write;
  - a named Halo PC global the game has as a variable of its own (the
    difficulty, the players' look rates, the first-person camera, the
    checkpoint count, the players' digital forward throttle, which
    haloce.exe's set_digital_forward_throttle sets: input_abstraction.c):
    read and written through it; or that it makes from its own (the game
    variant's name and game type, Race's globals): read alone. The retail
    Halo PC's addresses of those two, which scripts try before Custom
    Edition's, read 0;
  - the objects and players a script is given (get_object, get_player) and
    Halo PC's object table: lua_twiddlings_objects.c;
  - while an OpenSauce map is loaded, what OpenSauce puts in haloce.exe's
    memory (the f0 to f5 script globals): lua_opensauce.c, apart;
  - anything else: reads give 0 and writes are refused, each address logged
    once.

The setting lua.twiddlings turns it all off (every read 0, every write
refused), to try a script without its memory access.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifdef HALO_LUA

#include "cseries.h"
#include "cache/cache_files.h"
#include "camera/director.h"
#include "game/game.h"
#include "map_kind.h"
#include "game/game_engine.h"
#include "game/game_engine_race.h"
#include "game/players.h"
#include "hs/hs.h"
#include "input/input_abstraction.h"
#include "physics/physics.h"
#include "saved games/game_state.h"

#include "lua_internal.h"
#include "lua_opensauce.h"
#include "lua_twiddlings.h"

#include <stdio.h>
#include <string.h>

/* (port/linux/src/port_config.c) */

/* (game.c) */
extern struct game_variant game_variant_global;

/* (hs_compile.c) */
boolean hs_macro_function_parse(short function_index, long expression_index);
int config_boolean(char const *name);

/* ---------- constants */

/* Halo PC's tag index (as Halo PC and this game read a Custom Edition
map): the header at the tag cache's base, its instances 0x20 bytes each */
#define TAG_HEADER_INSTANCES_OFFSET 0x0
#define TAG_HEADER_COUNT_OFFSET 0xC
#define TAG_INSTANCE_SIZE 0x20
#define TAG_INSTANCE_GROUP_OFFSET 0x0
#define TAG_INSTANCE_INDEX_OFFSET 0xC
#define TAG_INSTANCE_NAME_OFFSET 0x10
/* where Halo PC has the tag index: right after the header. This game's
loader keeps the instances elsewhere (the header says where), so a script's
address in Halo PC's index is moved onto them */
#define PC_TAG_INSTANCES_OFFSET 0x28
/* where a map's tag paths may be (Chimera's map_is_protected: the stock
tag cache's size, past which tag paths are not looked for) */
#define TWIDDLINGS_TAG_PATH_REGION 0x01700000u
#define TWIDDLINGS_TAG_PATH_LENGTH 256u
/* a Custom Edition map's models are gbxmodels; this game's loader makes
them models (ce_models.c), group and all, so the tag index answers Halo PC's
group for them and get_tag finds them by it */
#define PC_GBXMODEL_GROUP 'mod2'
#define CONVERTED_MODEL_GROUP 'mode'

/* ---------- types */

enum twiddlings_access
{
	_twiddlings_read,
	_twiddlings_write
};

/* a named Halo PC global, or count of them stride bytes apart (one a local
player): the access is handed the element's index and its offset in it */
struct twiddlings_global
{
	unsigned int address;
	unsigned int stride;
	unsigned short count;
	unsigned short size;
	char const *name;
	boolean (*access)(enum twiddlings_access access, short index, unsigned int offset, void *value,
		unsigned int size);
};

/* ---------- prototypes */

static boolean twiddlings_difficulty(enum twiddlings_access access, short index, unsigned int offset, void *value,
	unsigned int size);
static boolean twiddlings_look_yaw_rate(enum twiddlings_access access, short index, unsigned int offset,
	void *value, unsigned int size);
static boolean twiddlings_look_pitch_rate(enum twiddlings_access access, short index, unsigned int offset,
	void *value, unsigned int size);
static boolean twiddlings_camera(enum twiddlings_access access, short index, unsigned int offset, void *value,
	unsigned int size);
static boolean twiddlings_save_hash(enum twiddlings_access access, short index, unsigned int offset, void *value,
	unsigned int size);
static boolean twiddlings_digital_forward_throttle(enum twiddlings_access access, short index, unsigned int offset,
	void *value, unsigned int size);
static boolean twiddlings_game_variant(enum twiddlings_access access, short index, unsigned int offset, void *value,
	unsigned int size);
static boolean twiddlings_race(enum twiddlings_access access, short index, unsigned int offset, void *value,
	unsigned int size);
static boolean twiddlings_retail_game_variant(enum twiddlings_access access, short index, unsigned int offset,
	void *value, unsigned int size);
static boolean twiddlings_retail_race(enum twiddlings_access access, short index, unsigned int offset, void *value,
	unsigned int size);
static boolean twiddlings_gravity(enum twiddlings_access access, short index, unsigned int offset, void *value,
	unsigned int size);
static void twiddlings_set_digital_forward_throttle_evaluate(short function_index, long thread_index,
	boolean initialize);
static void twiddlings_get_digital_forward_throttle_evaluate(short function_index, long thread_index,
	boolean initialize);

/* ---------- globals */

/* haloce.exe's script functions a script's execute_script may call (their
arguments and results as haloce.exe 1.0.10 defines them): only from
execute_script, never a map's scripts (lua_scripting_hs_function) */
static struct
{
	struct hs_function_definition definition;
	short other_parameters[1];
} twiddlings_set_digital_forward_throttle_definition =
{
	{ _hs_type_void, 0, "set_digital_forward_throttle", hs_macro_function_parse,
		twiddlings_set_digital_forward_throttle_evaluate, "sets a local player's digital forward throttle (Halo PC's)",
		NULL, 2, { _hs_type_short_integer } }, { _hs_type_real }
};
static struct hs_function_definition twiddlings_get_digital_forward_throttle_definition =
{
	_hs_type_real, 0, "get_digital_forward_throttle", hs_macro_function_parse,
	twiddlings_get_digital_forward_throttle_evaluate, "a local player's digital forward throttle (Halo PC's)",
	NULL, 1, { _hs_type_short_integer }
};
static struct hs_function_definition *const twiddlings_hs_functions[] =
{
	&twiddlings_set_digital_forward_throttle_definition.definition,
	&twiddlings_get_digital_forward_throttle_definition,
};

/* Halo PC's game variant: its name (24 characters) and game type */
#define PC_GAME_VARIANT_SIZE 0xD8
#define PC_GAME_VARIANT_NAME_LENGTH 24
#define PC_GAME_VARIANT_GAME_TYPE_OFFSET 0x30
/* Halo PC's race globals: a long, then three 16-player arrays of longs, the
rally flag between the second and third */
#define PC_RACE_GLOBALS_SIZE 0xCC
#define PC_RACE_PLAYERS 16
#define PC_RACE_FIRST_FLAG_OFFSET 0x04
#define PC_RACE_LAP_FLAGS_OFFSET 0x44
#define PC_RACE_RALLY_FLAG_OFFSET 0x84
#define PC_RACE_TEAM_LAPS_OFFSET 0x88

/* the twiddlings table's named globals: Halo CE 1.0.10's haloce.exe
addresses scripts name, and what they are here. See the design notes for
how each was identified */
static struct twiddlings_global const twiddlings_globals[] =
{
	/* the game's difficulty (a short in the game's options) */
	{ 0x006C7980 + 0x1A6, 0, 1, sizeof(short), "game difficulty", twiddlings_difficulty },
	/* each local player's look rates (player0_look_yaw_rate and the rest) */
	{ 0x006AAACC, 0x85C, MAXIMUM_NUMBER_OF_LOCAL_PLAYERS, sizeof(real), "look yaw rate", twiddlings_look_yaw_rate },
	{ 0x006AAAD0, 0x85C, MAXIMUM_NUMBER_OF_LOCAL_PLAYERS, sizeof(real), "look pitch rate", twiddlings_look_pitch_rate },
	/* the first local player's camera update (the director's at 0x647490,
	its update function at +8: OpenSauce's s_director_data), which scripts
	compare with the first-person camera's, 0x4476C0 */
	{ 0x00647498, 0, 1, sizeof(unsigned int), "camera update", twiddlings_camera },
	/* a word in the main thread's stack on Halo PC (its stack is 0x90000 to
	0x190000 there), never a global: it happens to change as a checkpoint
	saves, so scripts read it to tell. Here it is the count of checkpoints
	saved */
	{ 0x0018DCC0, 0, 1, sizeof(unsigned int), "checkpoint saves", twiddlings_save_hash },
	/* each local player's digital forward throttle (Halo PC's input
	preferences, as get_ and set_digital_forward_throttle have them) */
	{ 0x006ABB38, 0x85C, MAXIMUM_NUMBER_OF_LOCAL_PLAYERS, sizeof(real), "digital forward throttle",
		twiddlings_digital_forward_throttle },
	/* the game's variant (haloce.exe copies the network game's 0xD8 bytes
	there at 0x45CC7D): its name, 24 characters, and at 0x30 its game type,
	1 CTF to 5 Race, as this game numbers them. Read alone */
	{ 0x0068CC48, 0, 1, PC_GAME_VARIANT_SIZE, "game variant", twiddlings_game_variant },
	/* Race's globals (haloce.exe's race engine, 0x4704E2 on): the flags of a
	whole lap, each player's first flag and flags touched this lap, the rally
	flag and each team's laps. Read alone */
	{ 0x0064C1C0, 0, 1, PC_RACE_GLOBALS_SIZE, "race globals", twiddlings_race },
	/* the same two in the retail Halo PC's haloce.exe (not Custom
	Edition's), which scripts try first: nothing of Custom Edition's is
	there, so they read 0 (logged once) and the scripts go on to the ones
	above */
	{ 0x006F1C88, 0, 1, PC_GAME_VARIANT_SIZE, "retail Halo PC's game variant",
		twiddlings_retail_game_variant },
	{ 0x0087A520, 0, 1, PC_RACE_GLOBALS_SIZE, "retail Halo PC's race globals",
		twiddlings_retail_race },
	/* the gravity (haloce.exe's physics globals' first, as the game's
	physics.c global_gravity: 0.003565, a world unit a tick a tick), which
	forge scripts change for a game on the server and, told over rcon, on
	each player's game alike. Back as it was when the map ends */
	{ 0x00637BE4, 0, 1, sizeof(real), "gravity", twiddlings_gravity },
};

/* the gravity a script may set, at most (ten times Halo's own) */
#define TWIDDLINGS_MAXIMUM_GRAVITY 0.035651792f

/* the gravity as the map began, while a script has changed it */
static boolean twiddlings_gravity_changed = FALSE;
static real twiddlings_gravity_before = 0.0f;

/* Halo PC's first-person camera update function (haloce.exe 1.0.10) */
#define PC_FIRST_PERSON_CAMERA_UPDATE 0x004476C0u

/* ---------- private code */

static boolean twiddlings_enabled(
	void)
{
	return config_boolean("lua.twiddlings");
}

/* the Xbox address of a pointer into the game's memory, as a script sees
addresses: 32 bits */
static unsigned int twiddlings_address_of(
	void const *pointer)
{
	return (unsigned int)POINTER_BITS(XBOX_ADDRESS(pointer));
}

static void *twiddlings_pointer(
	unsigned int address)
{
	return XBOX_POINTER(void, address);
}

/* the tag cache's Halo PC addresses: a Custom Edition map's alone */
static boolean twiddlings_tag_cache(
	unsigned int *base,
	unsigned int *end)
{
#ifdef HALO_CUSTOM_EDITION
	unsigned long size = 0;
	void *cache;

	if (!cache_file_tags_are_ce())
		return FALSE;
	cache = cache_files_tag_cache(&size);
	if (!cache || !size)
		return FALSE;
	*base = twiddlings_address_of(cache);
	*end = *base + (unsigned int)size;
	return TRUE;
#else
	(void)base;
	(void)end;
	return FALSE;
#endif
}

/* the tag cache a script may look the tag INDEX up in: a Custom Edition
map's (all of it, twiddlings_tag_cache) or an Xbox map's, while a game is
running. An Xbox map's tags are laid out as the Xbox has them, not Halo PC,
so its tag data is not a script's to read or write: the index's instances (a
tag's group, id and path: get_tag, spawn_object) and its paths alone */
static boolean twiddlings_tag_index_cache(
	unsigned int *base,
	unsigned int *end)
{
	unsigned long size = 0;
	void *cache;

	if (twiddlings_tag_cache(base, end))
		return TRUE;
	if (!map_kind_is(MAP_KIND_XBOX) || map_kind_is(MAP_KIND_HALO_PC | MAP_KIND_MCC) || !game_time_initialized())
		return FALSE;
	cache = cache_files_tag_cache(&size);
	if (!cache || !size)
		return FALSE;
	*base = twiddlings_address_of(cache);
	*end = *base + (unsigned int)size;
	return TRUE;
}

/* the tag index's instances, as this game has them, and their count */
static boolean twiddlings_tag_index(
	unsigned int *instances,
	unsigned int *count)
{
	unsigned int base, end;

	if (!twiddlings_tag_index_cache(&base, &end))
		return FALSE;
	*instances = *(unsigned int const *)twiddlings_pointer(base + TAG_HEADER_INSTANCES_OFFSET);
	*count = *(unsigned int const *)twiddlings_pointer(base + TAG_HEADER_COUNT_OFFSET);
	return *instances != 0;
}

/* Halo PC's tag index (its header's instances pointer, and the instances
at base + 0x28), moved onto this game's: TRUE when the address is there */
static boolean twiddlings_tag_index_read(
	unsigned int address,
	void *value,
	unsigned int size)
{
	unsigned int base, end, instances, count, first;

	if (!twiddlings_tag_index_cache(&base, &end) || !twiddlings_tag_index(&instances, &count))
		return FALSE;
	/* the header's instances pointer: Halo PC's */
	if (address == base + TAG_HEADER_INSTANCES_OFFSET && size == sizeof(unsigned int))
	{
		unsigned int pc_instances = base + PC_TAG_INSTANCES_OFFSET;

		memcpy(value, &pc_instances, sizeof(pc_instances));
		return TRUE;
	}
	first = base + PC_TAG_INSTANCES_OFFSET;
	if (instances == first || address < first || (address - first) / TAG_INSTANCE_SIZE >= count ||
		(address - first) % TAG_INSTANCE_SIZE + size > TAG_INSTANCE_SIZE)
	{
		return FALSE;
	}
	memcpy(value, twiddlings_pointer(instances + (address - first)), size);
	if ((address - first) % TAG_INSTANCE_SIZE == TAG_INSTANCE_GROUP_OFFSET && size == sizeof(unsigned int))
	{
		unsigned int group;

		memcpy(&group, value, sizeof(group));
		if (group == (unsigned int)CONVERTED_MODEL_GROUP)
		{
			group = PC_GBXMODEL_GROUP;
			memcpy(value, &group, sizeof(group));
		}
	}
	return TRUE;
}

/* the host pointer of [address, address + size) when all of it is in the
tag cache, else NULL */
static void *twiddlings_tag_cache_pointer(
	unsigned int address,
	unsigned int size)
{
	unsigned int base, end;

	if (!twiddlings_tag_cache(&base, &end))
		return NULL;
	if (address < base || address >= end || size > end - address)
		return NULL;
	return twiddlings_pointer(address);
}

static struct twiddlings_global const *twiddlings_global_at(
	unsigned int address,
	unsigned int size,
	short *index,
	unsigned int *offset)
{
	short global;

	for (global = 0; global < (short)NUMBEROF(twiddlings_globals); global++)
	{
		struct twiddlings_global const *entry = &twiddlings_globals[global];
		unsigned int stride = entry->stride ? entry->stride : entry->size;
		unsigned int relative;

		if (address < entry->address)
			continue;
		relative = address - entry->address;
		if (relative / stride >= entry->count)
			continue;
		if (relative % stride + size > entry->size)
			continue;
		*index = (short)(relative / stride);
		*offset = relative % stride;
		return entry;
	}
	return NULL;
}

static boolean twiddlings_access_global(
	enum twiddlings_access access,
	unsigned int address,
	void *value,
	unsigned int size)
{
	short index = 0;
	unsigned int offset = 0;
	struct twiddlings_global const *entry = twiddlings_global_at(address, size, &index, &offset);

	if (!entry)
		return FALSE;
	return entry->access(access, index, offset, value, size);
}

static boolean twiddlings_difficulty(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	short difficulty;

	(void)index;
	if (access == _twiddlings_write)
		return FALSE;
	if (!game_time_initialized())
		return FALSE;
	difficulty = game_difficulty_level_get();
	memcpy(value, (byte const *)&difficulty + offset, size);
	return TRUE;
}

static boolean twiddlings_real(
	real *variable,
	enum twiddlings_access access,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	if (offset || size != sizeof(real))
		return FALSE;
	if (access == _twiddlings_read)
		memcpy(value, variable, sizeof(real));
	else
		memcpy(variable, value, sizeof(real));
	return TRUE;
}

static boolean twiddlings_gravity(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	real gravity;

	(void)index;
	if (offset || size != sizeof(real))
		return FALSE;
	if (access == _twiddlings_read)
		return twiddlings_real(&global_gravity, access, offset, value, size);
	memcpy(&gravity, value, sizeof(gravity));
	if (!(gravity >= 0.0f && gravity <= TWIDDLINGS_MAXIMUM_GRAVITY))
		return FALSE;
	if (!twiddlings_gravity_changed)
	{
		twiddlings_gravity_before = global_gravity;
		twiddlings_gravity_changed = TRUE;
	}
	global_gravity = gravity;
	return TRUE;
}

void twiddlings_map_unload(
	void)
{
	if (twiddlings_gravity_changed)
	{
		global_gravity = twiddlings_gravity_before;
		twiddlings_gravity_changed = FALSE;
	}
}

static boolean twiddlings_look_yaw_rate(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	return twiddlings_real(&player_look_yaw_rate[index], access, offset, value, size);
}

static boolean twiddlings_look_pitch_rate(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	return twiddlings_real(&player_look_pitch_rate[index], access, offset, value, size);
}

static boolean twiddlings_camera(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	unsigned int update = 0;

	(void)index;
	if (access == _twiddlings_write)
		return FALSE;
	if (game_time_initialized() && director_port_first_person(0))
		update = PC_FIRST_PERSON_CAMERA_UPDATE;
	memcpy(value, (byte const *)&update + offset, size);
	return TRUE;
}

static boolean twiddlings_save_hash(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	unsigned int saves = (unsigned int)game_state_port_checkpoints_saved();

	(void)index;
	if (access == _twiddlings_write)
		return FALSE;
	memcpy(value, (byte const *)&saves + offset, size);
	return TRUE;
}

static boolean twiddlings_digital_forward_throttle(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	/* (the movement keys' throttle, as set_digital_forward_throttle sets it:
	input_abstraction.c) */
	real throttle = input_abstraction_script_movement_get(index, _input_script_digital_forward_throttle);
	boolean result = twiddlings_real(&throttle, access, offset, value, size);

	if (result && access == _twiddlings_write)
		input_abstraction_script_movement_set(index, _input_script_digital_forward_throttle, throttle);
	return result;
}

/* a Halo PC structure's bytes made here (PC's layout, filled from this
game's), read from at offset */
static boolean twiddlings_read_made(
	void const *made,
	unsigned int made_size,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	if (offset + size > made_size)
		return FALSE;
	memcpy(value, (byte const *)made + offset, size);
	return TRUE;
}

static boolean twiddlings_game_variant(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	byte made[PC_GAME_VARIANT_SIZE];
	struct game_variant const *variant = &game_variant_global;
	int game_type = (int)variant->game_engine_index;
	short character;

	(void)index;
	if (access == _twiddlings_write || !game_time_initialized())
		return FALSE;
	memset(made, 0, sizeof(made));
	for (character = 0; character < PC_GAME_VARIANT_NAME_LENGTH &&
		character < (short)NUMBEROF(variant->human_readable_game_description); character++)
	{
		unsigned short code = (unsigned short)variant->human_readable_game_description[character];

		memcpy(made + character * sizeof(code), &code, sizeof(code));
	}
	memcpy(made + PC_GAME_VARIANT_GAME_TYPE_OFFSET, &game_type, sizeof(game_type));
	/* (the name and the game type alone: the rest of Halo PC's variant, its
	options, is not given) */
	if (offset + size > PC_GAME_VARIANT_GAME_TYPE_OFFSET + sizeof(game_type))
		return FALSE;
	return twiddlings_read_made(made, sizeof(made), offset, value, size);
}

static boolean twiddlings_race(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	byte made[PC_RACE_GLOBALS_SIZE];
	long const *first_flags, *lap_flags, *team_laps;
	unsigned long lap_completed;
	long rally;
	unsigned int field;
	short player;

	(void)index;
	if (access == _twiddlings_write || !game_time_initialized() || !game_engine_running() ||
		game_variant_global.game_engine_index != game_engine_race)
	{
		return FALSE;
	}
	game_engine_race_get_state(&first_flags, &lap_flags, &team_laps, &lap_completed, &rally);
	memset(made, 0, sizeof(made));
	field = (unsigned int)lap_completed;
	memcpy(made, &field, sizeof(field));
	for (player = 0; player < PC_RACE_PLAYERS; player++)
	{
		field = (unsigned int)first_flags[player];
		memcpy(made + PC_RACE_FIRST_FLAG_OFFSET + player * sizeof(field), &field, sizeof(field));
		field = (unsigned int)lap_flags[player];
		memcpy(made + PC_RACE_LAP_FLAGS_OFFSET + player * sizeof(field), &field, sizeof(field));
		field = (unsigned int)team_laps[player];
		memcpy(made + PC_RACE_TEAM_LAPS_OFFSET + player * sizeof(field), &field, sizeof(field));
	}
	field = (unsigned int)rally;
	memcpy(made + PC_RACE_RALLY_FLAG_OFFSET, &field, sizeof(field));
	/* (the fields after the teams' laps are not given) */
	if (offset + size > PC_RACE_TEAM_LAPS_OFFSET + PC_RACE_PLAYERS * sizeof(field))
		return FALSE;
	return twiddlings_read_made(made, sizeof(made), offset, value, size);
}

/* an address of the retail Halo PC's haloce.exe, not Custom Edition's:
reads give 0 (said once), writes are refused */
static boolean twiddlings_not_custom_edition(
	char const *name,
	enum twiddlings_access access,
	void *value,
	unsigned int size)
{
	char key[96];

	if (access == _twiddlings_write)
		return FALSE;
	snprintf(key, sizeof(key), "twiddlings %s", name);
	lua_log_once(key, "twiddlings: a read in %s, not Custom Edition's: 0", name);
	memset(value, 0, size);
	return TRUE;
}

static boolean twiddlings_retail_game_variant(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	(void)index;
	(void)offset;
	return twiddlings_not_custom_edition("the retail Halo PC's game variant (0x6F1C88)", access, value, size);
}

static boolean twiddlings_retail_race(
	enum twiddlings_access access,
	short index,
	unsigned int offset,
	void *value,
	unsigned int size)
{
	(void)index;
	(void)offset;
	return twiddlings_not_custom_edition("the retail Halo PC's race globals (0x87A520)", access, value, size);
}

/* a local player's index as a script gives it: FALSE (logged) when none */
static boolean twiddlings_local_player_index(
	char const *function,
	long value,
	short *index)
{
	char key[96];

	if (value >= 0 && value < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
	{
		*index = (short)value;
		return TRUE;
	}
	snprintf(key, sizeof(key), "twiddlings %s %ld", function, value);
	lua_log_once(key, "execute_script: %s: there is no local player %ld", function, value);
	return FALSE;
}

static void twiddlings_set_digital_forward_throttle_evaluate(
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	short index;

	if (!arguments)
		return;
	if (twiddlings_local_player_index("set_digital_forward_throttle", (long)(short)arguments[0], &index))
	{
		real throttle;

		memcpy(&throttle, &arguments[1], sizeof(real));
		input_abstraction_script_movement_set(index, _input_script_digital_forward_throttle, throttle);
	}
	hs_return(thread_index, 0);
}

static void twiddlings_get_digital_forward_throttle_evaluate(
	short function_index,
	long thread_index,
	boolean initialize)
{
	long *arguments = hs_macro_function_evaluate(function_index, thread_index, initialize);
	union { real value; long bits; } result;
	short index;

	if (!arguments)
		return;
	result.bits = 0;
	result.value = 0.f;
	if (twiddlings_local_player_index("get_digital_forward_throttle", (long)(short)arguments[0], &index))
		result.value = input_abstraction_script_movement_get(index, _input_script_digital_forward_throttle);
	hs_return(thread_index, result.bits);
}

static void twiddlings_refused(
	enum twiddlings_access access,
	unsigned int address)
{
	char key[48];

	snprintf(key, sizeof(key), "twiddlings %c %08x", access == _twiddlings_read ? 'r' : 'w', address);
	/* (a few bytes past 0: a field of a tag or object the script didn't
	find, get_tag's 0 for one that isn't there under the API scripts as old
	as SPV3's ask for. It reads 0, said as such) */
	if (access == _twiddlings_read && address < 0x1000)
		lua_log_once(key, "twiddlings: read at 0x%08x, a field of nothing (a tag or object the script didn't find): 0",
			address);
	else if (access == _twiddlings_read)
		lua_log_once(key, "twiddlings: unknown read at 0x%08x", address);
	else
		lua_log_once(key, "twiddlings: write refused at 0x%08x", address);
}

/* ---------- public code */

boolean twiddlings_read(
	unsigned int address,
	void *value,
	unsigned int size)
{
	void *pointer;
	int result;

	memset(value, 0, size);
	if (!twiddlings_enabled())
	{
		lua_log_once("twiddlings off", "twiddlings: off (lua.twiddlings), so every read is 0");
		return FALSE;
	}
	if (twiddlings_tag_index_read(address, value, size))
		return TRUE;
	pointer = twiddlings_tag_cache_pointer(address, size);
	if (pointer)
	{
		memcpy(value, pointer, size);
		return TRUE;
	}
	if (twiddlings_access_global(_twiddlings_read, address, value, size))
		return TRUE;
	result = twiddlings_objects_access(FALSE, address, value, size);
	if (result < 0)
		result = twiddlings_opensauce_access(FALSE, address, value, size);
	if (result > 0)
		return TRUE;
	memset(value, 0, size);
	if (result < 0)
		twiddlings_refused(_twiddlings_read, address);
	return FALSE;
}

boolean twiddlings_write(
	unsigned int address,
	void const *value,
	unsigned int size)
{
	void *pointer;
	byte copy[8];
	int result;

	if (!twiddlings_enabled())
	{
		lua_log_once("twiddlings off w", "twiddlings: off (lua.twiddlings), so every write is refused");
		return FALSE;
	}
	{
		byte ignored[8];

		/* (the tag index is read alone) */
		if (size <= sizeof(ignored) && twiddlings_tag_index_read(address, ignored, size))
		{
			twiddlings_refused(_twiddlings_write, address);
			return FALSE;
		}
	}
	pointer = twiddlings_tag_cache_pointer(address, size);
	if (pointer)
	{
		unsigned int base, end;

		/* (a map's own script, sandboxed, leaves the tag header alone: the
		tag index's place, count and scenario, which the game reads) */
		if (lua_running_script && lua_running_script->sandbox && twiddlings_tag_cache(&base, &end) &&
			address < base + PC_TAG_INSTANCES_OFFSET && address + size > base)
		{
			twiddlings_refused(_twiddlings_write, address);
			return FALSE;
		}
		memcpy(pointer, value, size);
		return TRUE;
	}
	if (size <= sizeof(copy))
	{
		memcpy(copy, value, size);
		if (twiddlings_access_global(_twiddlings_write, address, copy, size))
			return TRUE;
		result = twiddlings_objects_access(TRUE, address, copy, size);
		if (result < 0)
			result = twiddlings_opensauce_access(TRUE, address, copy, size);
		if (result > 0)
			return TRUE;
		if (!result)
			return FALSE;
	}
	twiddlings_refused(_twiddlings_write, address);
	return FALSE;
}

boolean twiddlings_read_string(
	unsigned int address,
	char *text,
	unsigned int size)
{
	unsigned int base, end, length;
	char const *source;

	text[0] = 0;
	if (!size)
		return FALSE;
	if (twiddlings_enabled() && (!twiddlings_tag_cache(&base, &end) || address < base || address >= end))
	{
		/* (an object's or a player's: a byte at a time, as they translate) */
		char character = 0;

		if (twiddlings_objects_access(FALSE, address, &character, 1) > 0)
		{
			length = 0;
			while (character && length + 1 < size)
			{
				text[length++] = character;
				if (twiddlings_objects_access(FALSE, address + length, &character, 1) <= 0)
					break;
			}
			text[length] = 0;
			return TRUE;
		}
	}
	if (!twiddlings_enabled() || !twiddlings_tag_index_cache(&base, &end) || address < base || address >= end)
	{
		twiddlings_refused(_twiddlings_read, address);
		return FALSE;
	}
	source = (char const *)twiddlings_pointer(address);
	for (length = 0; length + 1 < size && address + length < end && source[length]; length++)
		text[length] = source[length];
	text[length] = 0;
	return TRUE;
}

boolean twiddlings_write_string(
	unsigned int address,
	char const *text)
{
	unsigned int length = (unsigned int)strlen(text) + 1;
	void *pointer = twiddlings_enabled() ? twiddlings_tag_cache_pointer(address, length) : NULL;

	if (!pointer)
	{
		twiddlings_refused(_twiddlings_write, address);
		return FALSE;
	}
	{
		unsigned int base, end;

		/* (a map's own script leaves the tag header alone, as in
		twiddlings_write) */
		if (lua_running_script && lua_running_script->sandbox && twiddlings_tag_cache(&base, &end) &&
			address < base + PC_TAG_INSTANCES_OFFSET && address + length > base)
		{
			twiddlings_refused(_twiddlings_write, address);
			return FALSE;
		}
	}
	memcpy(pointer, text, length);
	return TRUE;
}

unsigned int twiddlings_tag_instance_address(
	long tag_index)
{
	unsigned int base, end, instances, count, absolute_index, instance;

	if (tag_index == NONE || !twiddlings_tag_index_cache(&base, &end) || !twiddlings_tag_index(&instances, &count))
		return 0;
	absolute_index = (unsigned int)tag_index & 0xFFFF;
	if (absolute_index >= count)
		return 0;
	instance = instances + absolute_index * TAG_INSTANCE_SIZE;
	/* (an index without a salt, as Chimera takes one) */
	if (((unsigned int)tag_index & 0xFFFF0000) &&
		*(unsigned int const *)twiddlings_pointer(instance + TAG_INSTANCE_INDEX_OFFSET) != (unsigned int)tag_index)
	{
		return 0;
	}
	/* (the instance where Halo PC has it: twiddlings_tag_index_read) */
	return base + PC_TAG_INSTANCES_OFFSET + absolute_index * TAG_INSTANCE_SIZE;
}

boolean twiddlings_tag_index_count(
	unsigned int *count,
	long *scenario_tag_index)
{
	unsigned int base, end, instances;

	if (!twiddlings_tag_index_cache(&base, &end) || !twiddlings_tag_index(&instances, count))
		return FALSE;
#ifdef HALO_CUSTOM_EDITION
	/* (the map's own, not the menus' the game added: cache_files.h) */
	if (cache_file_tags_are_ce() && *count > (unsigned int)cache_file_ce_own_tag_count())
		*count = (unsigned int)cache_file_ce_own_tag_count();
#endif
	*scenario_tag_index = (long)*(int const *)twiddlings_pointer(base + 0x4);
	return TRUE;
}

boolean twiddlings_tag_data_read(
	unsigned int address,
	void *value,
	unsigned int size)
{
	void *pointer = twiddlings_tag_cache_pointer(address, size);

	if (!pointer)
	{
		memset(value, 0, size);
		return FALSE;
	}
	memcpy(value, pointer, size);
	return TRUE;
}

boolean twiddlings_tag_entry(
	unsigned int index,
	unsigned long *group,
	unsigned int *data,
	char const **path)
{
	unsigned int base, end, instances, count, instance, name, at, last;

	if (!twiddlings_tag_index_cache(&base, &end) || !twiddlings_tag_index(&instances, &count) || index >= count)
		return FALSE;
	instance = instances + index * TAG_INSTANCE_SIZE;
	*group = *(unsigned int const *)twiddlings_pointer(instance + TAG_INSTANCE_GROUP_OFFSET);
	if (*group == (unsigned long)CONVERTED_MODEL_GROUP)
		*group = PC_GBXMODEL_GROUP;
	*data = *(unsigned int const *)twiddlings_pointer(instance + 0x14);
	name = *(unsigned int const *)twiddlings_pointer(instance + TAG_INSTANCE_NAME_OFFSET);
	*path = NULL;
	/* (paths in the first 0x1700000 bytes alone, as Chimera looks: no
	longer a walk than that) */
	last = end - base > TWIDDLINGS_TAG_PATH_REGION ? base + TWIDDLINGS_TAG_PATH_REGION : end;
	if (name < base || name >= last)
		return TRUE;
	/* (and no path longer than 256 bytes) */
	if (last - name > TWIDDLINGS_TAG_PATH_LENGTH)
		last = name + TWIDDLINGS_TAG_PATH_LENGTH;
	for (at = name; at < last; at++)
	{
		if (!*(char const *)twiddlings_pointer(at))
		{
			*path = (char const *)twiddlings_pointer(name);
			break;
		}
	}
	return TRUE;
}

unsigned int twiddlings_tag_instance_address_by_name(
	unsigned long group_tag,
	char const *path)
{
	unsigned int base, end, instances, count, index;

	if (!twiddlings_tag_index_cache(&base, &end) || !twiddlings_tag_index(&instances, &count))
		return 0;
	for (index = 0; index < count; index++)
	{
		unsigned int instance = instances + index * TAG_INSTANCE_SIZE;
		unsigned int name = *(unsigned int const *)twiddlings_pointer(instance + TAG_INSTANCE_NAME_OFFSET);
		unsigned int group = *(unsigned int const *)twiddlings_pointer(instance + TAG_INSTANCE_GROUP_OFFSET);
		char text[256];

		if (group == (unsigned int)CONVERTED_MODEL_GROUP)
			group = PC_GBXMODEL_GROUP;
		if (group != (unsigned int)group_tag || name < base || name >= end)
			continue;
		if (!twiddlings_read_string(name, text, sizeof(text)))
			continue;
		if (!_stricmp(text, path))
			return base + PC_TAG_INSTANCES_OFFSET + index * TAG_INSTANCE_SIZE;
	}
	return 0;
}

struct hs_function_definition *twiddlings_hs_function(
	short index)
{
	return index >= 0 && index < (short)NUMBEROF(twiddlings_hs_functions) ? twiddlings_hs_functions[index] : NULL;
}

short twiddlings_hs_function_find(
	char const *name)
{
	short index;

	for (index = 0; index < (short)NUMBEROF(twiddlings_hs_functions); index++)
	{
		if (!_stricmp(name, twiddlings_hs_functions[index]->name))
			return index;
	}
	return NONE;
}

#endif
