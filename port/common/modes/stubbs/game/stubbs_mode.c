/*
STUBBS_MODE.C

A first look at Stubbs the Zombie's maps on this engine (2005, Wideload, on
the Halo engine), played as a map pack whose folder is maps_stubbs with
game.pack_menus = "stubbs". Bring your own copy: none of its files ship.

Stubbs's Xbox maps are Xbox cache files (version 5, build "400"), compressed
as Halo's are, with Halo's tag header. Their tags are linked for a tag cache
at 0x8038B000, 0x1B000 below Halo's (0x803A6000), so with this mode on the
tag cache is placed there (physical_memory_map.c). The native builds keep
their game state above the tag cache (halo_port_capacity.h), so the room
below it is free.

Everything here is a preliminary first look, in every build, and only with
the stubbs pack's own menus: stock Halo, Custom Edition and the other
packs never take these paths.
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "errors.h"
#include "halo_map_packs.h"
#include "tag_files/tag_files.h"
#include "../../../../linux/game/tag_schema.h"
#include "structures/structure_bsp_definitions.h"
#include "physics/collision_model_definitions.h"
#include "scenario/scenario_definitions.h"
#include "units/unit_definitions.h"
#include "ai/actor_definitions.h"
#include "models/model_animation_definitions.h"
#include "stubbs_mode.h"
#include "shadowrun_mode.h"
#include "../../../../linux/game/content_map_header.h"
#include "cache/physical_memory_map.h"
#include "map_kind.h"
#include "stubbs_engine.h" /* (its special attacks, before the rewrite) */
#include "stubbs_possession.h" /* (its possession seat, before the rewrite) */
#include "stubbs_player.h" /* (its HUD's shown special attacks) */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

boolean stubbs_mode_active(
	void)
{
#if !defined(HALO_MAP_LIST) || defined(HALO_CONSOLE_NO_STUBBS)
	return FALSE;
#else
	static int active = -1;

	if (active < 0)
	{
		char const *pack = map_pack_menus();

		active = pack && !_stricmp(pack, STUBBS_MODE_PACK_ID);
	}
	return active ? TRUE : FALSE;
#endif
}

unsigned long stubbs_mode_tag_cache_base(
	unsigned long halo_base)
{
	/* the Shadowrun prototype's maps are linked 0xA000 above Halo's
	(shadowrun_mode.c) */
	if (shadowrun_mode_active())
		return CONTENT_MAP_TAG_BASE_SHADOWRUN;
	return stubbs_mode_active() ? STUBBS_XBOX_TAG_CACHE_BASE : halo_base;
}

/* port: Halo's own maps are the Asia release's (01.12.09.0135): told by
the menus' map, which every data folder has and the game loads first. Its
header is not compressed, so its first sector says */
boolean stubbs_mode_asia_maps(
	void)
{
#if !defined(HALO_MAP_LIST) || defined(HALO_XBOX_CONSOLE) || defined(HALO_CONSOLE_XBOX_TAG_CACHE)
	return FALSE;
#else
	static int asia = -1;

	if (asia < 0)
	{
		extern void platform_log(const char *format, ...);
		unsigned char header[CONTENT_MAP_BUILD_OFFSET + CONTENT_MAP_STRING_SIZE];
		struct content_map_info info;
		FILE *file;

		asia = 0;
		if (!stubbs_mode_active() && !shadowrun_mode_active())
		{
			/* (the game's own path: stdio.h's fopen finds the data folder's) */
			file = fopen("d:\\maps\\ui.map", "rb");
			if (file)
			{
				if (fread(header, 1, sizeof(header), file) == sizeof(header) &&
					content_map_probe(header, sizeof(header), &info) &&
					info.family == CONTENT_MAP_FAMILY_XBOX && info.build == CONTENT_MAP_BUILD_ASIA)
				{
					asia = 1;
					platform_log("maps: the Asia release's: a %lu KB tag cache, the game state %lu KB higher",
						(unsigned long)TAG_CACHE_ASIA_SIZE / 1024, (unsigned long)TAG_CACHE_ASIA_GAME_STATE_SHIFT / 1024);
				}
				fclose(file);
			}
		}
	}
	return asia ? TRUE : FALSE;
#endif
}

unsigned long stubbs_mode_tag_cache_region_size(
	unsigned long halo_size)
{
	if (shadowrun_mode_active())
		return SHADOWRUN_MODE_TAG_CACHE_REGION_SIZE;
	return stubbs_mode_asia_maps() && halo_size < TAG_CACHE_ASIA_SIZE ? TAG_CACHE_ASIA_SIZE : halo_size;
}

unsigned long stubbs_mode_tag_cache_offset(
	void)
{
	return shadowrun_mode_active() ? shadowrun_mode_tag_cache_offset() : 0;
}

unsigned long stubbs_mode_game_state_base(
	unsigned long halo_base)
{
	if (shadowrun_mode_active())
		return SHADOWRUN_MODE_GAME_STATE_BASE;
	return stubbs_mode_asia_maps() ? halo_base + TAG_CACHE_ASIA_GAME_STATE_SHIFT : halo_base;
}

void stubbs_mode_log(
	char const *format,
	...)
{
	char text[512];
	va_list arguments;

	if (!stubbs_mode_active())
		return;
	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "stubbs mode: %s", text);
}

/* ---------- Stubbs's units, as Halo's

Stubbs's unit definitions (bipd, vehi) are 0x174 bytes longer than Halo's:
the object part (0x17C bytes) is Halo's, the biped and vehicle parts after
the unit part are Halo's, and the unit part has fields of Stubbs's own
among Halo's. Each is rewritten in place, in Halo's layout (it is longer,
so it fits): Halo's fields copied from where Stubbs has them, as far as
they are known, the rest zero. Stubbs's blocks after the grenades are not
where Halo has them: his powered seats and initial weapons are at 0x3C0
and 0x3CC (Halo's 0x2CC and 0x2D8), in Halo's elements (the retail game's
unit_update reads the powered seats there, 0x44 bytes each, and its unit
placement the weapons, 0x24 bytes each, the tag reference first), and his
seats are stubbs_unit_seats_convert's */

enum
{
	HALO_UNIT_SIZE = 0x2F0,
	STUBBS_UNIT_SIZE = 0x464,
	STUBBS_UNIT_GROWTH = STUBBS_UNIT_SIZE - HALO_UNIT_SIZE,
	HALO_BIPED_SIZE = 0x4F4,
	HALO_VEHICLE_SIZE = 0x3F0,
};

static struct
{
	unsigned long halo_offset;
	unsigned long stubbs_offset;
	unsigned long size;
} const stubbs_unit_fields[] =
{
	/* flags; Stubbs has 32 bytes of its own after them (a string: Sigmmma's
	reclaimer, GPL-3.0, stubbs/defs/unit.py) */
	{ 0x17C, 0x17C, 0x04 },
	/* default team, constant sound, child damage fraction */
	{ 0x180, 0x1A0, 0x08 },
	/* integrated light toggle effect to the camera's tracks */
	{ 0x188, 0x1A8, 0x78 },
	/* acceleration scale to feign death repeat chance (Stubbs has 0x44
	bytes of its own after the camera's tracks) */
	{ 0x200, 0x264, 0x4C },
	/* spawned actor variant to the melee damage and blip type */
	{ 0x24C, 0x2B0, 0x5C },
	/* HUDs and dialogue variants */
	{ 0x2A8, 0x30C, 0x18 },
	/* grenade velocity, type and count */
	{ 0x2C0, 0x324, 0x08 },
	/* the powered seats and initial weapons blocks: without the powered
	seats a vehicle's driver seat had no power, and a vehicle's force
	(the scout's, scaled by it) was none: a30's sod-o-mobile did not move */
	{ 0x2CC, 0x3C0, 0x18 },
};

typedef char stubbs_unit_powered_seats_offset_assert[
	offsetof(struct unit_definition, unit.powered_seats) == 0x2CC &&
	offsetof(struct unit_definition, unit.initial_weapons) == 0x2D8 ? 1 : -1];

/* an actor variant: Stubbs's is 0x4C bytes longer than Halo's. Up to its
major upgrade it is Halo's; then it has 0x64 bytes of its own (two more
actor variant references, at 0x34 and 0x70, and two reals at 0x44) where
Halo has 0x18 unused, and from its movement switching on it is Halo's again,
0x4C bytes on: its weapon at 0xB0 (Halo's 0x64), its equipment at 0x20C
(Halo's 0x1C0). So found in all 148 actor variants of the twelve levels
(Sigmmma's reclaimer, GPL-3.0, reads Stubbs's as Halo's) */
enum
{
	HALO_ACTOR_VARIANT_SIZE = 0x238,
	STUBBS_ACTOR_VARIANT_SIZE = 0x284,
	ACTOR_VARIANT_STUBBS_OWN_OFFSET = 0x34,
	HALO_ACTOR_VARIANT_MOVEMENT_OFFSET = 0x4C,
	STUBBS_ACTOR_VARIANT_MOVEMENT_OFFSET = 0x98,
};
typedef char stubbs_actor_variant_size_assert[
	sizeof(struct actor_variant_definition) == HALO_ACTOR_VARIANT_SIZE &&
	offsetof(struct actor_variant_definition, movement_switching) == HALO_ACTOR_VARIANT_MOVEMENT_OFFSET &&
	STUBBS_ACTOR_VARIANT_SIZE - STUBBS_ACTOR_VARIANT_MOVEMENT_OFFSET ==
		HALO_ACTOR_VARIANT_SIZE - HALO_ACTOR_VARIANT_MOVEMENT_OFFSET ? 1 : -1];

enum
{
	STUBBS_ACTOR_VARIANT_WEAPON_OFFSET = 0xB0,
};

/* FALSE (left as it is) unless Stubbs's weapon reference is where his
layout has it: a weap reference, or none */
static boolean stubbs_actor_variant_convert(unsigned char *definition)
{
	unsigned long group;
	long index;

	memcpy(&group, definition + STUBBS_ACTOR_VARIANT_WEAPON_OFFSET, 4);
	memcpy(&index, definition + STUBBS_ACTOR_VARIANT_WEAPON_OFFSET + 0x0C, 4);
	if (group != 'weap' && index != NONE)
		return FALSE;
	memmove(definition + HALO_ACTOR_VARIANT_MOVEMENT_OFFSET, definition + STUBBS_ACTOR_VARIANT_MOVEMENT_OFFSET,
		HALO_ACTOR_VARIANT_SIZE - HALO_ACTOR_VARIANT_MOVEMENT_OFFSET);
	memset(definition + ACTOR_VARIANT_STUBBS_OWN_OFFSET, 0,
		HALO_ACTOR_VARIANT_MOVEMENT_OFFSET - ACTOR_VARIANT_STUBBS_OWN_OFFSET);
	return TRUE;
}

/* the tags being converted (stubbs_mode_convert_tags) */
static unsigned char *stubbs_tags_base;
static unsigned long stubbs_tags_size;

/* the tag header and the tag index (offsets into the tags, end past the
last byte), which no tag's data may overlap: a map that has a tag there
would have the conversion rewrite its index under it */
enum
{
	STUBBS_TAG_HEADER_SIZE = 0x24,
};
static unsigned long stubbs_tags_index_start;
static unsigned long stubbs_tags_index_end;

static unsigned char *stubbs_tags_at(unsigned char *base, unsigned long size, unsigned long address,
	unsigned long length)
{
	unsigned long offset = address - STUBBS_XBOX_TAG_CACHE_BASE;

	if (address < STUBBS_XBOX_TAG_CACHE_BASE || offset > size || length > size - offset)
		return NULL;
	return base + offset;
}

/* the tag index's count elements, at instances */
static unsigned char *stubbs_index(unsigned char *base, unsigned long size, unsigned long instances,
	unsigned long count)
{
	return stubbs_tags_at(base, size, instances, count * 0x20);
}

/* a tag's data: in the tags, and clear of their header and index */
static unsigned char *stubbs_host(unsigned char *base, unsigned long size, unsigned long address,
	unsigned long length)
{
	unsigned char *host = stubbs_tags_at(base, size, address, length);
	unsigned long offset = address - STUBBS_XBOX_TAG_CACHE_BASE;

	if (!host || offset < STUBBS_TAG_HEADER_SIZE ||
		(offset < stubbs_tags_index_end && offset + length > stubbs_tags_index_start))
	{
		return NULL;
	}
	return host;
}

/* Stubbs's unit's melee: a block of his own at 0x330 (reclaimer reads it as
Halo's powered seats; its elements are 0xD0 bytes, each with a jpt!
reference at 0x20: a10's Stubbs has nine, his punches and combo blows, the
civilians one each), where Halo has one melee damage reference. The first
element's goes in Halo's, so the player's blow and the AI's do damage */
enum
{
	STUBBS_UNIT_MELEE_BLOCK_OFFSET = 0x330,
	STUBBS_UNIT_MELEE_ELEMENT_SIZE = 0xD0,
	STUBBS_UNIT_MELEE_DAMAGE_OFFSET = 0x20,
	HALO_UNIT_MELEE_DAMAGE_OFFSET = 0x288,
};
typedef char stubbs_unit_melee_damage_offset_assert[
	offsetof(struct unit_definition, unit.melee_damage) == HALO_UNIT_MELEE_DAMAGE_OFFSET ? 1 : -1];

static void stubbs_unit_melee_convert(unsigned char *definition, unsigned char const *stubbs)
{
	unsigned long count, address;
	unsigned char *element;
	unsigned long group;

	memcpy(&count, stubbs + STUBBS_UNIT_MELEE_BLOCK_OFFSET, 4);
	memcpy(&address, stubbs + STUBBS_UNIT_MELEE_BLOCK_OFFSET + 4, 4);
	if (count < 1 || count > 64)
		return;
	element = stubbs_host(stubbs_tags_base, stubbs_tags_size, address, STUBBS_UNIT_MELEE_ELEMENT_SIZE);
	if (!element)
		return;
	memcpy(&group, element + STUBBS_UNIT_MELEE_DAMAGE_OFFSET, 4);
	if (group != 'jpt!')
		return;
	memcpy(definition + HALO_UNIT_MELEE_DAMAGE_OFFSET, element + STUBBS_UNIT_MELEE_DAMAGE_OFFSET, 0x10);
}

/* the unit's seats: Stubbs's block (at 0x3D8 of his unit part) has Halo's
0x11C-byte elements, their flags dword split in two: the low word is
Stubbs's seat type (0 a seat, 1 the hand's "possess" seat on a human's
head) and the high word Halo's seat flags (driver, gunner, third person
camera and the rest). Without the seats no one could ride a Stubbs vehicle
(the dam's electrodes, Monday's desk, the sod-o-mobile). The block is
pointed to from Halo's place and each element's flags put in Halo's
order; a possess seat is marked invisible, so no player enters it as a
seat (stubbs_possession.c attaches the hand to it) */
enum
{
	STUBBS_UNIT_SEATS_BLOCK_OFFSET = 0x3D8,
	HALO_UNIT_SEATS_BLOCK_OFFSET = 0x2E4,
	STUBBS_UNIT_SEAT_ELEMENT_SIZE = 0x11C,
	STUBBS_UNIT_SEAT_TYPE_POSSESS = 1,
	MAXIMUM_STUBBS_UNIT_SEATS_CONVERTED = 16,
};

static void stubbs_unit_seats_convert(unsigned char *definition, unsigned char const *stubbs)
{
	unsigned long count, address, index;
	unsigned char *seats;

	memcpy(&count, stubbs + STUBBS_UNIT_SEATS_BLOCK_OFFSET, 4);
	memcpy(&address, stubbs + STUBBS_UNIT_SEATS_BLOCK_OFFSET + 4, 4);
	if (!count || count > MAXIMUM_STUBBS_UNIT_SEATS_CONVERTED)
		return;
	seats = stubbs_host(stubbs_tags_base, stubbs_tags_size, address, count * STUBBS_UNIT_SEAT_ELEMENT_SIZE);
	if (!seats)
		return;
	for (index = 0; index < count; index++)
	{
		unsigned char *seat = seats + index * STUBBS_UNIT_SEAT_ELEMENT_SIZE;
		unsigned short type, flags;
		unsigned long halo_flags;

		memcpy(&type, seat, 2);
		memcpy(&flags, seat + 2, 2);
		halo_flags = flags;
		if (type == STUBBS_UNIT_SEAT_TYPE_POSSESS)
			halo_flags |= 1; /* (_unit_seat_invisible_bit) */
		memcpy(seat, &halo_flags, 4);
	}
	memcpy(definition + HALO_UNIT_SEATS_BLOCK_OFFSET, stubbs + STUBBS_UNIT_SEATS_BLOCK_OFFSET, 12);
	stubbs_mode_log("unit seats: %lu kept (%s%s)", count, (char const *)seats + 4,
		count > 1 ? ", ..." : "");
}

/* a vehicle's type: Stubbs has nine, Halo seven (tank, jeep, boat, plane,
scout, fighter, turret). The retail game's vehicle_update runs its type 8
(a30's sod-o-mobile, b10's and b30's) on the scout's physics, the same
case as its type 4, and its vehicle_find_pathfinding_surface_index puts
both on the ground alike. Its type 7 runs the turret's physics after a
push of its own (not done here). Halo's tag check made each a tank, on
the tank's physics. Each is given the Halo type the retail game runs it
as */
enum
{
	HALO_VEHICLE_TYPE_OFFSET = 0x2F4,
	HALO_VEHICLE_TYPE_ALIEN_SCOUT = 4,
	HALO_VEHICLE_TYPE_TURRET = 6,
	STUBBS_VEHICLE_TYPE_PUSHED_TURRET = 7,
	STUBBS_VEHICLE_TYPE_SCOUT = 8,
};
typedef char stubbs_vehicle_type_offset_assert[
	HALO_VEHICLE_TYPE_OFFSET == HALO_UNIT_SIZE + 4 ? 1 : -1];

static void stubbs_vehicle_type_convert(unsigned char *definition)
{
	short type;

	memcpy(&type, definition + HALO_VEHICLE_TYPE_OFFSET, 2);
	if (type == STUBBS_VEHICLE_TYPE_SCOUT)
		type = HALO_VEHICLE_TYPE_ALIEN_SCOUT;
	else if (type == STUBBS_VEHICLE_TYPE_PUSHED_TURRET)
		type = HALO_VEHICLE_TYPE_TURRET;
	else
		return;
	stubbs_mode_log("a vehicle of Stubbs's type %d runs as Halo's type %d", type == HALO_VEHICLE_TYPE_ALIEN_SCOUT ?
		STUBBS_VEHICLE_TYPE_SCOUT : STUBBS_VEHICLE_TYPE_PUSHED_TURRET, type);
	memcpy(definition + HALO_VEHICLE_TYPE_OFFSET, &type, 2);
}

static void stubbs_unit_convert(unsigned char *definition, unsigned long halo_part_size)
{
	static unsigned char stubbs[STUBBS_UNIT_SIZE + 0x400];
	size_t index;

	memcpy(stubbs, definition, STUBBS_UNIT_SIZE + halo_part_size);
	memset(definition + 0x17C, 0, HALO_UNIT_SIZE - 0x17C);
	for (index = 0; index < sizeof(stubbs_unit_fields) / sizeof(*stubbs_unit_fields); index++)
		memcpy(definition + stubbs_unit_fields[index].halo_offset, stubbs + stubbs_unit_fields[index].stubbs_offset,
			stubbs_unit_fields[index].size);
	memcpy(definition + HALO_UNIT_SIZE, stubbs + STUBBS_UNIT_SIZE, halo_part_size);
	stubbs_unit_melee_convert(definition, stubbs);
	stubbs_unit_seats_convert(definition, stubbs);
}

/* an animation graph's unit seats: Stubbs's are 0x80 bytes, Halo's 0x64 and
the same as the first 0x64 of Stubbs's (Stubbs adds a block and padding) */
enum
{
	ANIMATION_GRAPH_UNITS_OFFSET = 0x0C,
	HALO_ANIMATION_UNIT_SEAT_SIZE = 0x64,
	STUBBS_ANIMATION_UNIT_SEAT_SIZE = 0x80,
	/* its animations: Stubbs's are 0xBC bytes, Halo's 0xB4, Stubbs having
	8 bytes of padding after the key frames, at 0x38 (Sigmmma's reclaimer,
	GPL-3.0, stubbs/defs/antr.py) */
	ANIMATION_GRAPH_ANIMATIONS_OFFSET = 0x74,
	HALO_ANIMATION_SIZE = 0xB4,
	STUBBS_ANIMATION_SIZE = 0xBC,
	STUBBS_ANIMATION_INSERT_OFFSET = 0x38,
	/* Halo's loop frame (a short at 0x2E) is, in Stubbs's, the number of
	the animation's permutation, the N of its name's "&N" (every one of
	a10's 793 animations: it is 0 on all the others, airborne ones too).
	As a loop frame it made those loop and never end, a punch striking
	on every lap; Stubbs's animations loop as Halo's with none */
	HALO_ANIMATION_LOOP_FRAME_OFFSET = 0x2E,
	/* a unit seat's weapons (0xBC, as Halo's): Halo's animations block (of
	animation indices) is, in Stubbs, a block of 0x1C-byte sets, each with
	such a block at 0x10 (reclaimer: animations_extended). The first set's
	is taken as Halo's */
	ANIMATION_UNIT_SEAT_WEAPONS_OFFSET = 0x58,
	ANIMATION_UNIT_WEAPON_SIZE = 0xBC,
	ANIMATION_UNIT_WEAPON_ANIMATIONS_OFFSET = 0x98,
	/* and its aiming screen (0x18 bytes: yaw and pitch per frame, frame
	counts): Halo's at 0x60 with 0x20 unused after it, Stubbs's after the
	0x20 at 0x80 (reclaimer: the weapon's pad, then right_yaw_per_frame) */
	HALO_ANIMATION_UNIT_WEAPON_AIMING_OFFSET = 0x60,
	STUBBS_ANIMATION_UNIT_WEAPON_AIMING_OFFSET = 0x80,
	ANIMATION_UNIT_WEAPON_AIMING_SIZE = 0x18,
	STUBBS_ANIMATION_SET_SIZE = 0x1C,
	STUBBS_ANIMATION_SET_ANIMATIONS_OFFSET = 0x10,
	STUBBS_ANIMATION_INSERT_SIZE = 0x08,
};

/* Stubbs's animations' frame data is in the map file, not its tags (the
Xbox streamed it): each one's data (a tag_data, Halo's at 0xA0) has a size
and a file offset and no address. It is read into one block of the game's
heap (which is in the Xbox address space) and the addresses set */
enum
{
	HALO_ANIMATION_DATA_OFFSET = 0xA0,
	TAG_DATA_SIZE_OFFSET = 0x00,
	TAG_DATA_FILE_OFFSET_OFFSET = 0x08,
	TAG_DATA_ADDRESS_OFFSET = 0x0C,
	/* (the most frame data read for one map: a map file holds far less. A
	sum past it is no map's, and its frame data is not read; the cap keeps
	the sum from wrapping 32 bits, as sizes near 2 GB each would) */
	MAXIMUM_STUBBS_ANIMATION_DATA = 0x10000000,
};

static void *stubbs_animation_data;
static unsigned long stubbs_animation_data_bytes;
static boolean (*stubbs_file_read)(long offset, long size, void *buffer);

/* An animation can share another one's frame data (the same frames under
two names, or in another graph): Halo's unused translation words (Halo's
layout, 0x64 and 0x68) hold the owning graph's tag handle and the owner's
index in it, -1 when the animation has data of its own. A sharing
animation's file offset is not one (a small number the game never reads),
so its data is the owner's, and its own frame size, flags and compressed
offset read it. Halo's maps hold 0 there, but this is only ever Stubbs's
(stubbs_mode_convert_tags) */
enum
{
	ANIMATION_SHARED_GRAPH_OFFSET = 0x64,
	ANIMATION_SHARED_INDEX_OFFSET = 0x68,
	MAXIMUM_SHARED_ANIMATION_DEPTH = 4,
};

static unsigned long stubbs_tags_instances;
static unsigned long stubbs_tags_count;

static boolean stubbs_animation_shares_data(unsigned char *animation)
{
	short index;

	memcpy(&index, animation + ANIMATION_SHARED_INDEX_OFFSET, 2);
	return index != -1;
}

/* the animation whose data a sharing one reads (NULL: none the tags have) */
static unsigned char *stubbs_animation_data_owner(unsigned char *animation)
{
	int depth;

	for (depth = 0; depth < MAXIMUM_SHARED_ANIMATION_DEPTH && stubbs_animation_shares_data(animation); depth++)
	{
		unsigned long handle, group, address, animation_count, animations_address;
		short index;
		unsigned char *instance, *graph, *animations;

		memcpy(&handle, animation + ANIMATION_SHARED_GRAPH_OFFSET, 4);
		memcpy(&index, animation + ANIMATION_SHARED_INDEX_OFFSET, 2);
		instance = stubbs_index(stubbs_tags_base, stubbs_tags_size, stubbs_tags_instances, stubbs_tags_count);
		if (!instance || index < 0 || (handle & 0xFFFF) >= stubbs_tags_count)
			return NULL;
		instance += (handle & 0xFFFF) * 0x20;
		memcpy(&group, instance, 4);
		memcpy(&address, instance + 0x14, 4);
		if (group != 'antr' || !(graph = stubbs_host(stubbs_tags_base, stubbs_tags_size, address, 0x80)))
			return NULL;
		memcpy(&animation_count, graph + ANIMATION_GRAPH_ANIMATIONS_OFFSET, 4);
		memcpy(&animations_address, graph + ANIMATION_GRAPH_ANIMATIONS_OFFSET + 4, 4);
		if ((unsigned long)index >= animation_count || animation_count > 0x1000 ||
			!(animations = stubbs_host(stubbs_tags_base, stubbs_tags_size, animations_address,
				animation_count * HALO_ANIMATION_SIZE)))
		{
			return NULL;
		}
		animation = animations + index * HALO_ANIMATION_SIZE;
	}
	return stubbs_animation_shares_data(animation) ? NULL : animation;
}

static unsigned long stubbs_animation_data_size(unsigned char *animation)
{
	long data_size, address;

	memcpy(&data_size, animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_SIZE_OFFSET, 4);
	memcpy(&address, animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_ADDRESS_OFFSET, 4);
	return data_size > 0 && !address && !stubbs_animation_shares_data(animation) ? (unsigned long)data_size : 0;
}

/* a sharing animation reads its owner's data (after the owners' are read);
one whose owner the tags don't have, or whose owner's data wasn't read,
plays no data, as the Xbox's game does (its size made 0: data with a size
and no address would refuse the map, tag_validate.c) */
static unsigned long stubbs_animation_data_share(unsigned char *animation, unsigned char *into)
{
	unsigned char *owner;
	long data_size, owner_size = 0;
	unsigned long address = 0;

	(void)into;
	memcpy(&data_size, animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_SIZE_OFFSET, 4);
	if (data_size <= 0 || !stubbs_animation_shares_data(animation))
		return 0;
	if ((owner = stubbs_animation_data_owner(animation)) != NULL)
	{
		memcpy(&owner_size, owner + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_SIZE_OFFSET, 4);
		memcpy(&address, owner + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_ADDRESS_OFFSET, 4);
	}
	if (!address || owner_size < data_size)
	{
		long none = 0;

		memcpy(animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_SIZE_OFFSET, &none, 4);
		memcpy(animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_ADDRESS_OFFSET, &none, 4);
		return 0;
	}
	memcpy(animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_ADDRESS_OFFSET, &address, 4);
	return 1;
}

/* a sharing animation still with a size and no data, its size made 0 as
stubbs_animation_data_share does: 1 if it was. (Tags that overlap each
other can have a later rewrite land on an animation already shared) */
static unsigned long stubbs_animation_data_unshared_clear(unsigned char *animation, unsigned char *into)
{
	long data_size, address, none = 0;

	(void)into;
	memcpy(&data_size, animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_SIZE_OFFSET, 4);
	memcpy(&address, animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_ADDRESS_OFFSET, 4);
	if (data_size <= 0 || address || !stubbs_animation_shares_data(animation))
		return 0;
	memcpy(animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_SIZE_OFFSET, &none, 4);
	return 1;
}

static unsigned long stubbs_animation_data_read(unsigned char *animation, unsigned char *into)
{
	unsigned long data_size = stubbs_animation_data_size(animation);
	long file_offset;
	unsigned long address;

	if (!data_size)
		return 0;
	memcpy(&file_offset, animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_FILE_OFFSET_OFFSET, 4);
	if (!stubbs_file_read || !stubbs_file_read(file_offset, (long)data_size, into))
		return 0;
	address = (unsigned long)(__UINTPTR_TYPE__)xbox_address(into);
	memcpy(animation + HALO_ANIMATION_DATA_OFFSET + TAG_DATA_ADDRESS_OFFSET, &address, 4);
	return (data_size + 15) & ~15UL;
}

static void stubbs_weapon_class_animations_order(unsigned char *base, unsigned long size, unsigned char *block,
	unsigned char *sets, unsigned long set_count);

/* an animation graph's sounds: Stubbs's may name an effect instead of a
sound (390 in the twelve levels: footsteps' dust, the zombies' gore), which
Halo's graphs never do. Each one's effect is kept in the element's unused
long and its reference made none, so the graph is Halo's; the unit plays the
effect where Halo would play the sound (stubbs_engine_animation_effect). The
others' unused long is made none */
enum
{
	ANIMATION_GRAPH_SOUND_REFERENCES_OFFSET = 0x54,
	ANIMATION_GRAPH_SOUND_REFERENCE_SIZE = 0x14,
	ANIMATION_GRAPH_SOUND_REFERENCE_EFFECT_OFFSET = 0x10,
};
typedef char stubbs_animation_sound_references_offset_assert[
	offsetof(struct animation_graph, sound_references) == ANIMATION_GRAPH_SOUND_REFERENCES_OFFSET ? 1 : -1];

static boolean stubbs_tag_is(unsigned char *base, unsigned long size, long handle, unsigned long group)
{
	unsigned char *instance;
	unsigned long instance_group;
	long instance_handle;

	if (handle == NONE || (unsigned long)(handle & 0xFFFF) >= stubbs_tags_count)
		return FALSE;
	instance = stubbs_tags_at(base, size, stubbs_tags_instances + (unsigned long)(handle & 0xFFFF) * 0x20, 0x20);
	if (!instance)
		return FALSE;
	memcpy(&instance_group, instance, 4);
	memcpy(&instance_handle, instance + 0x0C, 4);
	return instance_group == group && instance_handle == handle;
}

static long stubbs_animation_effects_convert(unsigned char *base, unsigned long size, unsigned char *graph)
{
	unsigned long count, address, index;
	unsigned char *references;
	long effects = 0;

	memcpy(&count, graph + ANIMATION_GRAPH_SOUND_REFERENCES_OFFSET, 4);
	memcpy(&address, graph + ANIMATION_GRAPH_SOUND_REFERENCES_OFFSET + 4, 4);
	references = count && count <= 0x1000 ?
		stubbs_host(base, size, address, count * ANIMATION_GRAPH_SOUND_REFERENCE_SIZE) : NULL;
	for (index = 0; references && index < count; index++)
	{
		unsigned char *reference = references + index * ANIMATION_GRAPH_SOUND_REFERENCE_SIZE;
		unsigned long group;
		long handle, effect = NONE;

		memcpy(&group, reference, 4);
		memcpy(&handle, reference + 0x0C, 4);
		if (group == 'effe' && stubbs_tag_is(base, size, handle, 'effe'))
		{
			unsigned long sound_group = 'snd!';
			long none = NONE;

			effect = handle;
			memcpy(reference, &sound_group, 4);
			memcpy(reference + 0x0C, &none, 4);
			effects++;
		}
		memcpy(reference + ANIMATION_GRAPH_SOUND_REFERENCE_EFFECT_OFFSET, &effect, 4);
	}
	return effects;
}

static long stubbs_animation_effects;

/* an animation graph's unit damage animations: Halo's are 4 types (soft
ping, hard ping, soft kill, hard kill) of 4 directions of 11 parts, 176;
Stubbs's 6 types, 264: soft ping, hard ping, then two of his own (a melee
ping, "m-ping", and one no graph fills), then the soft and hard kills. So
read from the names of a10's. Halo's four are taken from Stubbs's places */
enum
{
	HALO_UNIT_DAMAGE_ANIMATION_COUNT = 176,
	STUBBS_UNIT_DAMAGE_ANIMATION_COUNT = 264,
	UNIT_DAMAGE_ANIMATIONS_PER_TYPE = 44,
	ANIMATION_GRAPH_UNIT_DAMAGE_ANIMATIONS_OFFSET = 0x3C,
};
typedef char stubbs_unit_damage_animations_assert[
	offsetof(struct animation_graph, unit_damage_animations) == ANIMATION_GRAPH_UNIT_DAMAGE_ANIMATIONS_OFFSET &&
	HALO_UNIT_DAMAGE_ANIMATION_COUNT == 4 * UNIT_DAMAGE_ANIMATIONS_PER_TYPE &&
	STUBBS_UNIT_DAMAGE_ANIMATION_COUNT == 6 * UNIT_DAMAGE_ANIMATIONS_PER_TYPE ? 1 : -1];

static long stubbs_unit_damage_animations_convert(unsigned char *base, unsigned long size, unsigned char *graph)
{
	static unsigned char const stubbs_types[4] = { 0, 1, 4, 5 };
	unsigned long count, address, index;
	unsigned char *list;

	memcpy(&count, graph + ANIMATION_GRAPH_UNIT_DAMAGE_ANIMATIONS_OFFSET, 4);
	memcpy(&address, graph + ANIMATION_GRAPH_UNIT_DAMAGE_ANIMATIONS_OFFSET + 4, 4);
	if (count != STUBBS_UNIT_DAMAGE_ANIMATION_COUNT ||
		(list = stubbs_host(base, size, address, count * 2)) == NULL)
	{
		return 0;
	}
	/* (each Halo entry from one at or past its own place: in place, in order) */
	for (index = 0; index < HALO_UNIT_DAMAGE_ANIMATION_COUNT; index++)
		memmove(list + index * 2, list + (stubbs_types[index / UNIT_DAMAGE_ANIMATIONS_PER_TYPE] *
			UNIT_DAMAGE_ANIMATIONS_PER_TYPE + index % UNIT_DAMAGE_ANIMATIONS_PER_TYPE) * 2, 2);
	count = HALO_UNIT_DAMAGE_ANIMATION_COUNT;
	memcpy(graph + ANIMATION_GRAPH_UNIT_DAMAGE_ANIMATIONS_OFFSET, &count, 4);
	return 1;
}

static long stubbs_unit_damage_animations;

/* a unit seat's paired actions: Stubbs's animation unit seats (0x80 bytes)
have a block at 0x64 that Halo's (0x64 bytes) lack, the moves two units
play together (his finishing moves and stealth kills, the limb tears, the
possession's), each element naming its pair and its part in it. Its block
is kept here as the seats are rewritten (its elements stay where the tags
have them), for each graph's seat that has one */
enum
{
	STUBBS_ANIMATION_UNIT_SEAT_PAIRS_OFFSET = 0x64,
	MAXIMUM_STUBBS_SEAT_PAIRS_KEPT = 1024,
};

static struct
{
	long graph_index;
	short seat_index;
	unsigned long count;
	unsigned long address;
} stubbs_seat_pairs[MAXIMUM_STUBBS_SEAT_PAIRS_KEPT];
static long stubbs_seat_pair_count;

boolean stubbs_mode_animation_seat_pairs(
	long graph_index,
	short seat_index,
	unsigned long *count,
	unsigned long *address)
{
	long index;

	for (index = 0; index < stubbs_seat_pair_count; index++)
	{
		if (stubbs_seat_pairs[index].graph_index == graph_index && stubbs_seat_pairs[index].seat_index == seat_index)
		{
			*count = stubbs_seat_pairs[index].count;
			*address = stubbs_seat_pairs[index].address;
			return TRUE;
		}
	}
	return FALSE;
}

static long stubbs_animation_convert(unsigned char *base, unsigned long size, unsigned long address, long graph_index)
{
	unsigned char *graph = stubbs_host(base, size, address, 0x80);
	unsigned char *seats;
	unsigned long count, seats_address, index;

	if (!graph)
		return 0;
	stubbs_animation_effects += stubbs_animation_effects_convert(base, size, graph);
	stubbs_unit_damage_animations += stubbs_unit_damage_animations_convert(base, size, graph);
	memcpy(&count, graph + ANIMATION_GRAPH_UNITS_OFFSET, 4);
	memcpy(&seats_address, graph + ANIMATION_GRAPH_UNITS_OFFSET + 4, 4);
	{
		unsigned long animation_count, animations_address;
		unsigned char *animations;

		memcpy(&animation_count, graph + ANIMATION_GRAPH_ANIMATIONS_OFFSET, 4);
		memcpy(&animations_address, graph + ANIMATION_GRAPH_ANIMATIONS_OFFSET + 4, 4);
		animations = animation_count && animation_count <= 0x1000 ?
			stubbs_host(base, size, animations_address, animation_count * STUBBS_ANIMATION_SIZE) : NULL;
		for (index = 0; animations && index < animation_count; index++)
		{
			unsigned char *from = animations + index * STUBBS_ANIMATION_SIZE;
			unsigned char *to = animations + index * HALO_ANIMATION_SIZE;

			memmove(to, from, STUBBS_ANIMATION_INSERT_OFFSET);
			memmove(to + STUBBS_ANIMATION_INSERT_OFFSET,
				from + STUBBS_ANIMATION_INSERT_OFFSET + STUBBS_ANIMATION_INSERT_SIZE,
				HALO_ANIMATION_SIZE - STUBBS_ANIMATION_INSERT_OFFSET);
			memset(to + HALO_ANIMATION_LOOP_FRAME_OFFSET, 0, 2);
		}
	}
	if (!count || count > 0x1000)
		return 1;
	seats = stubbs_host(base, size, seats_address, count * STUBBS_ANIMATION_UNIT_SEAT_SIZE);
	if (!seats)
		return 0;
	/* (each seat's paired actions kept before the seat is rewritten) */
	for (index = 0; index < count && stubbs_seat_pair_count < MAXIMUM_STUBBS_SEAT_PAIRS_KEPT; index++)
	{
		unsigned char const *seat = seats + index * STUBBS_ANIMATION_UNIT_SEAT_SIZE;
		unsigned long pair_count, pairs_address;

		memcpy(&pair_count, seat + STUBBS_ANIMATION_UNIT_SEAT_PAIRS_OFFSET, 4);
		memcpy(&pairs_address, seat + STUBBS_ANIMATION_UNIT_SEAT_PAIRS_OFFSET + 4, 4);
		if (!pair_count || index > 0x7FFF)
			continue;
		stubbs_seat_pairs[stubbs_seat_pair_count].graph_index = graph_index;
		stubbs_seat_pairs[stubbs_seat_pair_count].seat_index = (short)index;
		stubbs_seat_pairs[stubbs_seat_pair_count].count = pair_count;
		stubbs_seat_pairs[stubbs_seat_pair_count++].address = pairs_address;
	}
	for (index = 0; index < count; index++)
		memmove(seats + index * HALO_ANIMATION_UNIT_SEAT_SIZE, seats + index * STUBBS_ANIMATION_UNIT_SEAT_SIZE,
			HALO_ANIMATION_UNIT_SEAT_SIZE);
	for (index = 0; index < count; index++)
	{
		unsigned char *seat = seats + index * HALO_ANIMATION_UNIT_SEAT_SIZE;
		unsigned long weapon_count, weapons_address, weapon_index;
		unsigned char *weapons;

		memcpy(&weapon_count, seat + ANIMATION_UNIT_SEAT_WEAPONS_OFFSET, 4);
		memcpy(&weapons_address, seat + ANIMATION_UNIT_SEAT_WEAPONS_OFFSET + 4, 4);
		weapons = weapon_count && weapon_count < 0x100 ?
			stubbs_host(base, size, weapons_address, weapon_count * ANIMATION_UNIT_WEAPON_SIZE) : NULL;
		for (weapon_index = 0; weapons && weapon_index < weapon_count; weapon_index++)
		{
			unsigned char *weapon = weapons + weapon_index * ANIMATION_UNIT_WEAPON_SIZE;
			unsigned char *block = weapon + ANIMATION_UNIT_WEAPON_ANIMATIONS_OFFSET;
			unsigned long set_count, sets_address;
			unsigned char *first_set;

			/* (its aiming screen where Halo reads it, Halo's unused bytes
			after it cleared) */
			memmove(weapon + HALO_ANIMATION_UNIT_WEAPON_AIMING_OFFSET, weapon + STUBBS_ANIMATION_UNIT_WEAPON_AIMING_OFFSET,
				ANIMATION_UNIT_WEAPON_AIMING_SIZE);
			memset(weapon + HALO_ANIMATION_UNIT_WEAPON_AIMING_OFFSET + ANIMATION_UNIT_WEAPON_AIMING_SIZE, 0,
				ANIMATION_UNIT_WEAPON_ANIMATIONS_OFFSET - HALO_ANIMATION_UNIT_WEAPON_AIMING_OFFSET -
				ANIMATION_UNIT_WEAPON_AIMING_SIZE);

			memcpy(&set_count, block, 4);
			memcpy(&sets_address, block + 4, 4);
			first_set = set_count ? stubbs_host(base, size, sets_address, STUBBS_ANIMATION_SET_SIZE) : NULL;
			if (first_set)
			{
				memmove(block, first_set + STUBBS_ANIMATION_SET_ANIMATIONS_OFFSET, 12);
				stubbs_weapon_class_animations_order(base, size, block,
					set_count < 0x100 ? stubbs_host(base, size, sets_address, set_count * STUBBS_ANIMATION_SET_SIZE) : NULL,
					set_count);
			}
			else
				memset(block, 0, 12);
		}
	}
	return 1;
}

/* a weapon class's animations in Halo's order. Stubbs's classes have up to 69
of their own order (some fewer, the same order cut short: the vehicles'
seats 67, the zombies' maimed seat 68, the head 61), one set of them for
each way of moving (the sets, in order: standing, forward, back, left,
right, then the four diagonals),
where Halo has one list of 55 with a slot for each direction. Their order is
read from the names of a10's classes ("stand unarmed idle", "... move b",
"... melee s-l"); slots Halo has and Stubbs doesn't are left empty, which
Halo plays as idle. His sprint takes Halo's sliding-front slot, which Halo
never plays by itself (stubbs_player.c plays it); his other own ones (shove,
attack-n, whistle and more) have no slot in Halo's list yet. */
enum
{
	STUBBS_WEAPON_CLASS_ANIMATION_COUNT = 69,
	STUBBS_WEAPON_CLASS_ANIMATION_COUNT_FEWEST = 61,
	HALO_WEAPON_CLASS_ANIMATION_COUNT = 55,
	STUBBS_SET_STANDING = 0,
	STUBBS_SET_FORWARD,
	STUBBS_SET_BACK,
	STUBBS_SET_LEFT,
	STUBBS_SET_RIGHT,
	STUBBS_SET_COUNT_USED,
};

static struct
{
	unsigned char halo_slot;
	unsigned char stubbs_set;
	unsigned char stubbs_slot;
} const stubbs_weapon_class_animation_slots[] =
{
	{ 0, STUBBS_SET_STANDING, 0 }, /* idle */
	{ 2, STUBBS_SET_STANDING, 1 }, /* turning left */
	{ 3, STUBBS_SET_STANDING, 2 }, /* turning right */
	{ 4, STUBBS_SET_FORWARD, 20 }, /* diving, by direction */
	{ 5, STUBBS_SET_BACK, 20 },
	{ 6, STUBBS_SET_LEFT, 20 },
	{ 7, STUBBS_SET_RIGHT, 20 },
	{ 8, STUBBS_SET_FORWARD, 3 }, /* moving, by direction */
	{ 12, STUBBS_SET_FORWARD, 13 }, /* sliding front: his sprint (Halo never slides on its own: stubbs_player.c) */
	{ 19, STUBBS_SET_STANDING, 5 }, /* land mine (Halo never plays it): stunned, a human knocked out (stubbs_horde.c) */
	/* (his special attacks and the rest of his own moves, in slots Halo's
	bipeds have but never play on their own, where unit_animation_start_action
	and the throw can play them: stubbs_engine.c) */
	{ 20, STUBBS_SET_STANDING, 50 }, /* throw grenade: attack-1, the gut grenade */
	{ 21, STUBBS_SET_STANDING, 54 }, /* disarm: attack-2, the hand thrown */
	{ 22, STUBBS_SET_STANDING, 58 }, /* drop: attack-3, the head thrown */
	{ 24, STUBBS_SET_STANDING, 56 }, /* put away: regrow-2, the hand back */
	{ 32, STUBBS_SET_STANDING, 45 }, /* signal move: shove */
	{ 33, STUBBS_SET_STANDING, 67 }, /* signal attack: whistle */
	{ 34, STUBBS_SET_STANDING, 68 }, /* warn: wave */
	{ 46, STUBBS_SET_STANDING, 46 }, /* melee continuous: attack-0, flatulence */
	{ 52, STUBBS_SET_STANDING, 39 }, /* unused11: his combo's second blow (stubbs_player.c) */
	{ 53, STUBBS_SET_STANDING, 40 }, /* unused12: his combo's third blow */
	{ 54, STUBBS_SET_STANDING, 60 }, /* unused13: regrow-3, his head grown back (stubbs_engine.c) */
	{ 9, STUBBS_SET_BACK, 3 },
	{ 10, STUBBS_SET_LEFT, 3 },
	{ 11, STUBBS_SET_RIGHT, 3 },
	{ 16, STUBBS_SET_STANDING, 7 }, /* airborne */
	{ 17, STUBBS_SET_STANDING, 8 }, /* landing soft */
	{ 18, STUBBS_SET_STANDING, 9 }, /* landing hard */
	{ 23, STUBBS_SET_STANDING, 16 }, /* ready */
	{ 25, STUBBS_SET_STANDING, 14 }, /* aiming still */
	{ 26, STUBBS_SET_FORWARD, 14 }, /* aiming moving */
	{ 27, STUBBS_SET_STANDING, 21 }, /* surprise front */
	{ 28, STUBBS_SET_STANDING, 22 }, /* surprise back */
	{ 29, STUBBS_SET_STANDING, 23 }, /* berserk */
	{ 39, STUBBS_SET_STANDING, 32 }, /* melee attack (Stubbs's 39 is his second combo blow) */
	{ 40, STUBBS_SET_STANDING, 43 }, /* celebrate */
	{ 41, STUBBS_SET_STANDING, 44 }, /* panic */
	{ 42, STUBBS_SET_STANDING, 34 }, /* melee airborne */
};

static void stubbs_weapon_class_animations_order(unsigned char *base, unsigned long size, unsigned char *block,
	unsigned char *sets, unsigned long set_count)
{
	short slots[STUBBS_SET_COUNT_USED][STUBBS_WEAPON_CLASS_ANIMATION_COUNT];
	short halo[HALO_WEAPON_CLASS_ANIMATION_COUNT];
	unsigned long set_index, count, address;
	unsigned char *list;
	size_t index;

	memcpy(&count, block, 4);
	memcpy(&address, block + 4, 4);
	/* (only Stubbs's own order: anything else is left as it is) */
	if (!sets || count < STUBBS_WEAPON_CLASS_ANIMATION_COUNT_FEWEST || count > STUBBS_WEAPON_CLASS_ANIMATION_COUNT)
		return;
	list = stubbs_host(base, size, address, count * 2);
	if (!list)
		return;
	for (set_index = 0; set_index < STUBBS_SET_COUNT_USED; set_index++)
	{
		unsigned long set_animation_count = 0, set_address = 0;
		unsigned char *set_list = NULL;

		if (set_index < set_count)
		{
			memcpy(&set_animation_count, sets + set_index * STUBBS_ANIMATION_SET_SIZE + STUBBS_ANIMATION_SET_ANIMATIONS_OFFSET, 4);
			memcpy(&set_address, sets + set_index * STUBBS_ANIMATION_SET_SIZE + STUBBS_ANIMATION_SET_ANIMATIONS_OFFSET + 4, 4);
			if (set_animation_count == count)
				set_list = stubbs_host(base, size, set_address, set_animation_count * 2);
		}
		/* (a direction it lacks: the standing set's; the slots past a
		shorter list's end: none) */
		for (index = 0; index < STUBBS_WEAPON_CLASS_ANIMATION_COUNT; index++)
			slots[set_index][index] = -1;
		if (set_list)
			memcpy(slots[set_index], set_list, count * 2);
		else if (set_index)
			memcpy(slots[set_index], slots[STUBBS_SET_STANDING], sizeof(slots[set_index]));
		else
			memcpy(slots[set_index], list, count * 2);
	}
	for (index = 0; index < HALO_WEAPON_CLASS_ANIMATION_COUNT; index++)
		halo[index] = -1;
	for (index = 0; index < sizeof(stubbs_weapon_class_animation_slots) / sizeof(*stubbs_weapon_class_animation_slots); index++)
		halo[stubbs_weapon_class_animation_slots[index].halo_slot] =
			slots[stubbs_weapon_class_animation_slots[index].stubbs_set][stubbs_weapon_class_animation_slots[index].stubbs_slot];
	memcpy(list, halo, sizeof(halo));
	count = HALO_WEAPON_CLASS_ANIMATION_COUNT;
	memcpy(block, &count, 4);
}

/* an uncompressed animation's default data: Halo's holds each node's
rotation (8 bytes), translation (12) and scale (4) only where the animation
does not animate it; some of Stubbs's hold all three for every node. Those
are packed as Halo's, in place */
static unsigned long stubbs_animation_defaults_pack(unsigned char *animation, unsigned char *into)
{
	short node_count, node;
	unsigned short flags;
	unsigned long translation[2], rotation[2], scale, address;
	long size, expected = 0;
	unsigned char *defaults, *from, *to;

	(void)into;
	memcpy(&node_count, animation + 0x2C, 2);
	memcpy(&flags, animation + 0x3A, 2);
	memcpy(translation, animation + 0x5C, 8);
	memcpy(rotation, animation + 0x6C, 8);
	memcpy(&scale, animation + 0x7C, 4);
	memcpy(&size, animation + 0x8C, 4);
	memcpy(&address, animation + 0x8C + TAG_DATA_ADDRESS_OFFSET, 4);
	if ((flags & 1) || node_count <= 0 || node_count > 64 || size != node_count * 24 ||
		!(defaults = stubbs_host(stubbs_tags_base, stubbs_tags_size, address, (unsigned long)size)))
	{
		return 0;
	}
	for (node = 0; node < node_count; node++)
	{
		expected += (rotation[node / 32] >> (node % 32) & 1) ? 0 : 8;
		expected += (translation[node / 32] >> (node % 32) & 1) ? 0 : 12;
		expected += node < 32 && (scale >> node & 1) ? 0 : 4;
	}
	if (expected == size)
		return 0;
	from = to = defaults;
	for (node = 0; node < node_count; node++)
	{
		if (!(rotation[node / 32] >> (node % 32) & 1))
			memmove(to, from, 8), to += 8;
		from += 8;
		if (!(translation[node / 32] >> (node % 32) & 1))
			memmove(to, from, 12), to += 12;
		from += 12;
		if (!(node < 32 && (scale >> node & 1)))
			memmove(to, from, 4), to += 4;
		from += 4;
	}
	memcpy(animation + 0x8C, &expected, 4);
	return 1;
}

static unsigned long stubbs_animation_data_measure(unsigned char *animation, unsigned char *into)
{
	(void)into;
	return stubbs_animation_data_size(animation);
}

/* each animation of every graph (in Halo's layout by now), passed to visit;
the sum of what it returns */
static unsigned long stubbs_animations_each(unsigned char *base, unsigned long size, unsigned long instances,
	unsigned long count, unsigned long (*visit)(unsigned char *animation, unsigned char *into), unsigned char *into)
{
	unsigned long index, total = 0;

	for (index = 0; index < count; index++)
	{
		unsigned char *instance = stubbs_index(base, size, instances, count) + index * 0x20;
		unsigned long group, address, animation_count, animations_address, animation_index;
		unsigned char *graph, *animations;

		memcpy(&group, instance, 4);
		memcpy(&address, instance + 0x14, 4);
		if (group != 'antr' || !(graph = stubbs_host(base, size, address, 0x80)))
			continue;
		memcpy(&animation_count, graph + ANIMATION_GRAPH_ANIMATIONS_OFFSET, 4);
		memcpy(&animations_address, graph + ANIMATION_GRAPH_ANIMATIONS_OFFSET + 4, 4);
		if (!animation_count || animation_count > 0x1000 ||
			!(animations = stubbs_host(base, size, animations_address, animation_count * HALO_ANIMATION_SIZE)))
		{
			continue;
		}
		for (animation_index = 0; animation_index < animation_count; animation_index++)
		{
			unsigned long used = visit(animations + animation_index * HALO_ANIMATION_SIZE, into ? into + total : NULL);

			if (visit == stubbs_animation_data_measure)
			{
				/* (saturates just past the most, never wraps) */
				used = used > MAXIMUM_STUBBS_ANIMATION_DATA ? MAXIMUM_STUBBS_ANIMATION_DATA + 1UL : (used + 15) & ~15UL;
				total = total > MAXIMUM_STUBBS_ANIMATION_DATA ? total : total + used;
			}
			else
			{
				total += used;
			}
		}
	}
	return total;
}

/* ---------- sound classes

Stubbs's sounds use classes that are unused slots in Halo's (sound_classes.c:
20, 48 and others; their names are not known), which halt the game. Each is
played as the nearest named class below it */
enum
{
	SOUND_CLASS_OFFSET = 0x04,
};

extern char const *sound_class_names[];

static boolean stubbs_sound_class_convert(unsigned char *field)
{
	short sound_class, halo_class;

	memcpy(&sound_class, field, 2);
	halo_class = sound_class < 0 ? 0 : sound_class > 50 ? 50 : sound_class;
	while (halo_class > 0 && !sound_class_names[halo_class][0])
		halo_class--;
	if (halo_class == sound_class)
		return FALSE;
	memcpy(field, &halo_class, 2);
	return TRUE;
}

/* ---------- blocks whose elements are longer in Stubbs

A block's elements rewritten in place from Stubbs's size to Halo's (never
longer), Halo's fields copied from where Stubbs has them, the rest zero.
Layouts from Sigmmma's reclaimer (GPL-3.0), stubbs/defs, against its
hek/defs for Halo's */

struct stubbs_copy
{
	unsigned short halo_offset;
	unsigned short stubbs_offset;
	unsigned short size;
};

struct stubbs_element_layout
{
	unsigned short halo_size;
	unsigned short stubbs_size;
	struct stubbs_copy const *copies;
	short copy_count;
};


/* the block (count, address) at block, its elements repacked: their new
address (the same) or NULL if it is not in the tags */
static unsigned char *stubbs_block_repack(unsigned char *block, struct stubbs_element_layout const *layout,
	unsigned long *count_out)
{
	static unsigned char element[0x1000];
	unsigned long count, address, index;
	unsigned char *elements;
	short copy;

	*count_out = 0;
	memcpy(&count, block, 4);
	memcpy(&address, block + 4, 4);
	if (!count || count > 0x10000 ||
		!(elements = stubbs_host(stubbs_tags_base, stubbs_tags_size, address, count * layout->stubbs_size)) ||
		layout->stubbs_size > sizeof(element))
	{
		return NULL;
	}
	for (index = 0; index < count; index++)
	{
		memcpy(element, elements + index * layout->stubbs_size, layout->stubbs_size);
		memset(elements + index * layout->halo_size, 0, layout->halo_size);
		for (copy = 0; copy < layout->copy_count; copy++)
			memcpy(elements + index * layout->halo_size + layout->copies[copy].halo_offset,
				element + layout->copies[copy].stubbs_offset, layout->copies[copy].size);
	}
	*count_out = count;
	return elements;
}

/* a collision model's materials, regions and their permutations (stubbs/defs/coll.py) */
static struct stubbs_copy const stubbs_collision_material_copies[] =
{
	{ 0x00, 0x00, 0x30 }, /* name, flags, type, shield leak and multiplier */
	{ 0x3C, 0x4C, 0x04 }, /* body damage multiplier */
};
static struct stubbs_copy const stubbs_collision_region_copies[] =
{
	{ 0x00, 0x00, 0x24 }, /* name, flags */
	{ 0x28, 0x38, 0x04 }, /* damage threshold */
	{ 0x2C, 0x60, 0x08 }, /* stun time, lower and upper (in Halo's unused bytes: stubbs_horde.c) */
	{ 0x38, 0x88, 0x10 }, /* destroyed effect (Stubbs adds garbage and a weapon) */
	{ 0x48, 0xD4, 0x0C }, /* permutations */
};
static struct stubbs_copy const stubbs_collision_permutation_copies[] =
{
	{ 0x00, 0x00, 0x20 }, /* name */
};
static struct stubbs_element_layout const stubbs_collision_material = { 0x48, 0x90, stubbs_collision_material_copies, 2 };
static struct stubbs_element_layout const stubbs_collision_region = { 0x54, 0xE0, stubbs_collision_region_copies, 5 };
static struct stubbs_element_layout const stubbs_collision_permutation = { 0x20, 0x80, stubbs_collision_permutation_copies, 1 };

/* a scenario's cutscene titles: Stubbs's are 0x104 bytes, Halo's 0x60, the
same through the fade times (0x50). Stubbs's then has a bitmap reference at
0x50, and the rest is zero in every retail map: a title with a bitmap and no
text is a picture drawn over the screen (a10's newspaper, the film
countdown's frames). The reference goes in Halo's unused bytes at 0x50
(cinematics.c draws it) */
static struct stubbs_copy const stubbs_cutscene_title_copies[] =
{
	{ 0x00, 0x00, 0x60 },
};
static struct stubbs_element_layout const stubbs_cutscene_title = { 0x60, 0x104, stubbs_cutscene_title_copies, 1 };

static void stubbs_scenario_convert(unsigned char *scenario)
{
	unsigned long count;

	stubbs_block_repack(scenario + offsetof(struct scenario, cutscene_chapter_titles), &stubbs_cutscene_title, &count);
	stubbs_mode_log("%lu cutscene titles rewritten in Halo's layout", count);
}

/* a region's limb, for the limb tear (stubbs_horde.c): Stubbs's region has
the limb it is (0 none, 1 the left arm, 2 the right, 3 the head) at 0x26,
how likely a tear takes it at 0x44 and the weapon the torn limb becomes at
0x78. They go in Halo's region's unused bytes: the limb at 0x24, the
likelihood at 0x26 (in thousandths) and the weapon's tag index at 0x34 */
enum
{
	STUBBS_COLLISION_REGION_LIMB_OFFSET = 0x26,
	STUBBS_COLLISION_REGION_TEAR_WEIGHT_OFFSET = 0x44,
	STUBBS_COLLISION_REGION_LIMB_WEAPON_INDEX_OFFSET = 0x84,
	HALO_COLLISION_REGION_LIMB_OFFSET = 0x24,
	HALO_COLLISION_REGION_TEAR_WEIGHT_OFFSET = 0x26,
	HALO_COLLISION_REGION_LIMB_WEAPON_INDEX_OFFSET = 0x34,
	MAXIMUM_STUBBS_COLLISION_REGIONS = 64,
	STUBBS_COLLISION_PERMUTATION_LIMB_NAME_OFFSET = 0x20,
	STUBBS_COLLISION_LIMB_PERMUTATION_NAME_SIZE = 0x20,
	STUBBS_COLLISION_MAXIMUM_LIMB_PERMUTATIONS = 64,
};

/* a region's permutations, and the names of the limb's: Stubbs's
permutation has at 0x20 the name of the permutation the torn limb's weapon
takes (an arm in a jacket, in a T-shirt). Halo's permutation is the name
alone, so the block is a quarter of the room Stubbs's had: the limb names go
in the room after it, the permutation count's names of 0x20 bytes, where
the limb tear finds them (stubbs_horde.c) */
static void stubbs_collision_limb_permutations_keep(unsigned char *block)
{
	char names[STUBBS_COLLISION_MAXIMUM_LIMB_PERMUTATIONS][STUBBS_COLLISION_LIMB_PERMUTATION_NAME_SIZE];
	unsigned char *elements;
	unsigned long count, address, index;

	memset(names, 0, sizeof(names));
	memcpy(&count, block, 4);
	memcpy(&address, block + 4, 4);
	elements = count && count <= STUBBS_COLLISION_MAXIMUM_LIMB_PERMUTATIONS ?
		stubbs_host(stubbs_tags_base, stubbs_tags_size, address, count * stubbs_collision_permutation.stubbs_size) :
		NULL;
	for (index = 0; elements && index < count; index++)
	{
		memcpy(names[index], elements + index * stubbs_collision_permutation.stubbs_size +
			STUBBS_COLLISION_PERMUTATION_LIMB_NAME_OFFSET, sizeof(names[index]));
		names[index][sizeof(names[index]) - 1] = 0;
	}
	elements = stubbs_block_repack(block, &stubbs_collision_permutation, &count);
	if (elements && count <= STUBBS_COLLISION_MAXIMUM_LIMB_PERMUTATIONS)
		memcpy(elements + count * stubbs_collision_permutation.halo_size, names, count * sizeof(names[0]));
}

static void stubbs_collision_convert(unsigned char *model)
{
	unsigned char *regions;
	unsigned long count, index;
	unsigned long stubbs_count, stubbs_address;
	unsigned char const *stubbs_regions;
	struct
	{
		short limb;
		short tear_weight;
		long weapon_index;
	} limbs[MAXIMUM_STUBBS_COLLISION_REGIONS];

	stubbs_block_repack(model + offsetof(struct collision_model, resistance.materials), &stubbs_collision_material, &count);
	memset(limbs, 0, sizeof(limbs));
	memcpy(&stubbs_count, model + offsetof(struct collision_model, resistance.regions), 4);
	memcpy(&stubbs_address, model + offsetof(struct collision_model, resistance.regions) + 4, 4);
	stubbs_regions = stubbs_count && stubbs_count <= MAXIMUM_STUBBS_COLLISION_REGIONS ?
		stubbs_host(stubbs_tags_base, stubbs_tags_size, stubbs_address, stubbs_count * stubbs_collision_region.stubbs_size) :
		NULL;
	for (index = 0; stubbs_regions && index < stubbs_count; index++)
	{
		unsigned char const *region = stubbs_regions + index * stubbs_collision_region.stubbs_size;
		real weight;

		memcpy(&limbs[index].limb, region + STUBBS_COLLISION_REGION_LIMB_OFFSET, 2);
		memcpy(&weight, region + STUBBS_COLLISION_REGION_TEAR_WEIGHT_OFFSET, 4);
		memcpy(&limbs[index].weapon_index, region + STUBBS_COLLISION_REGION_LIMB_WEAPON_INDEX_OFFSET, 4);
		limbs[index].tear_weight = weight > 0.f && weight <= 32.f ? (short)(weight * 1000.f + 0.5f) : 0;
	}
	regions = stubbs_block_repack(model + offsetof(struct collision_model, resistance.regions), &stubbs_collision_region,
		&count);
	for (index = 0; regions && index < count; index++)
	{
		unsigned char *region = regions + index * stubbs_collision_region.halo_size;

		if (stubbs_regions && index < stubbs_count)
		{
			memcpy(region + HALO_COLLISION_REGION_LIMB_OFFSET, &limbs[index].limb, 2);
			memcpy(region + HALO_COLLISION_REGION_TEAR_WEIGHT_OFFSET, &limbs[index].tear_weight, 2);
			memcpy(region + HALO_COLLISION_REGION_LIMB_WEAPON_INDEX_OFFSET, &limbs[index].weapon_index, 4);
		}
		stubbs_collision_limb_permutations_keep(region + 0x48);
	}
}

/* ---------- Stubbs's weapon HUDs

Halo's weapon HUD interface (wphi) has its screen effects block at 0xAC (the
scope's mask, convolution and night vision). Stubbs's has a long there and,
from 0xB0, a reference to one of its image effects (imef) instead, so a
sniper HUD's reads as a block at 'imef' and the map can't be played (c10,
c40). Its count is cleared: no screen effect, and the reference is left as
it is for the image effects later */

#define WPHI_SCREEN_EFFECTS_OFFSET 0xAC
#define WPHI_SIZE 0x17C

static boolean stubbs_weapon_hud_convert(unsigned char *definition)
{
	unsigned long group;
	long none = 0;

	memcpy(&group, definition + WPHI_SCREEN_EFFECTS_OFFSET + 4, 4);
	if (group != 'imef')
		return FALSE;
	memcpy(definition + WPHI_SCREEN_EFFECTS_OFFSET, &none, 4);
	return TRUE;
}

/* (stubbs_mode_script_types_pending) */
static boolean stubbs_script_types_pending;

boolean stubbs_mode_script_types_pending(
	void)
{
	boolean pending = stubbs_script_types_pending;

	stubbs_script_types_pending = FALSE;
	return pending;
}

void stubbs_mode_set_file_reader(
	boolean (*read)(long offset, long size, void *buffer))
{
	stubbs_file_read = read;
}

void stubbs_mode_convert_tags(
	void *tag_cache,
	unsigned long tag_data_size)
{
	unsigned char *base = tag_cache;
	unsigned long instances, count, index;
	long converted[2] = { 0, 0 };
	long converted_animations = 0;
	long converted_collision = 0;
	long converted_sounds = 0;
	long converted_weapon_huds = 0;
	long converted_actor_variants = 0;

	stubbs_animation_effects = 0;
	stubbs_unit_damage_animations = 0;
	stubbs_seat_pair_count = 0;

	/* (none left over from a map whose scripts never ran) */
	stubbs_script_types_pending = FALSE;
	if (!stubbs_mode_active() || tag_data_size < 0x28)
		return;
	memcpy(&instances, base, 4);
	memcpy(&count, base + 0x0C, 4);
	stubbs_tags_base = base;
	stubbs_tags_size = tag_data_size;
	stubbs_tags_instances = instances;
	stubbs_tags_count = count;
	/* (nothing clear of an index past the tags: it is checked below) */
	stubbs_tags_index_start = 0;
	stubbs_tags_index_end = tag_data_size;
	/* (this map's units noted afresh, not added to the last map's: their
	pointers are into the tag cache this map replaced, so they go even when
	this map's tags turn out not to be Stubbs's) */
	stubbs_engine_tags_new_map();
	stubbs_possession_tags_new_map();
	stubbs_player_tags_new_map();
	/* (no more tags than a tag index holds: a count past it would wrap the
	32-bit size of the index checked below) */
	if (count > 0xFFFF || !stubbs_index(base, tag_data_size, instances, count))
	{
		stubbs_mode_log("the tag header is not Stubbs's: nothing converted");
		return;
	}
	/* (the map's script nodes are Stubbs's numbering until hs_compile.c
	renumbers them, once; a Halo map read in Stubbs mode has Halo's) */
	stubbs_script_types_pending = TRUE;
	stubbs_tags_index_start = instances - STUBBS_XBOX_TAG_CACHE_BASE;
	stubbs_tags_index_end = stubbs_tags_index_start + count * 0x20;
	for (index = 0; index < count; index++)
	{
		unsigned char *instance = stubbs_index(base, tag_data_size, instances, count) + index * 0x20;
		unsigned long group, address;
		unsigned long halo_part = 0;
		unsigned char *definition;
		int kind;

		memcpy(&group, instance, 4);
		memcpy(&address, instance + 0x14, 4);
		if (group == 'scnr')
		{
			unsigned char *scenario = stubbs_host(base, tag_data_size, address, sizeof(struct scenario));

			if (scenario)
				stubbs_scenario_convert(scenario);
			continue;
		}
		if (group == 'snd!')
		{
			unsigned char *sound = stubbs_host(base, tag_data_size, address, 8);

			if (sound && stubbs_sound_class_convert(sound + SOUND_CLASS_OFFSET))
				converted_sounds++;
			continue;
		}
		if (group == 'coll')
		{
			unsigned char *model = stubbs_host(base, tag_data_size, address, sizeof(struct collision_model));

			if (model)
			{
				stubbs_collision_convert(model);
				converted_collision++;
			}
			continue;
		}
		if (group == 'antr')
		{
			long graph_index;

			memcpy(&graph_index, instance + 0x0C, 4);
			converted_animations += stubbs_animation_convert(base, tag_data_size, address, graph_index);
			continue;
		}
		if (group == 'actv')
		{
			unsigned char *variant = stubbs_host(base, tag_data_size, address, STUBBS_ACTOR_VARIANT_SIZE);

			if (variant && stubbs_actor_variant_convert(variant))
				converted_actor_variants++;
			continue;
		}
		if (group == 'wphi')
		{
			unsigned char *hud = stubbs_host(base, tag_data_size, address, WPHI_SIZE);

			if (hud && stubbs_weapon_hud_convert(hud))
				converted_weapon_huds++;
			continue;
		}
		if (group == 'bipd')
			halo_part = HALO_BIPED_SIZE - HALO_UNIT_SIZE, kind = 0;
		else if (group == 'vehi')
			halo_part = HALO_VEHICLE_SIZE - HALO_UNIT_SIZE, kind = 1;
		else
			continue;
		definition = stubbs_host(base, tag_data_size, address, STUBBS_UNIT_SIZE + halo_part);
		if (!definition)
			continue;
		stubbs_engine_note_unit_definition(instance, definition, base, tag_data_size);
		stubbs_possession_note_unit_definition(instance, definition, base, tag_data_size);
		stubbs_player_note_unit_definition(instance, definition, base, tag_data_size);
		stubbs_unit_convert(definition, halo_part);
		if (kind == 1)
			stubbs_vehicle_type_convert(definition);
		converted[kind]++;
	}
	stubbs_mode_log("%ld bipeds and %ld vehicles rewritten in Halo's unit layout", converted[0], converted[1]);
	stubbs_mode_log("%ld animation graphs rewritten in Halo's layout", converted_animations);
	stubbs_mode_log("%ld unit seats' paired actions kept", stubbs_seat_pair_count);
	stubbs_mode_log("%ld animation sounds that are effects played as effects", stubbs_animation_effects);
	stubbs_mode_log("%ld graphs' damage animations rewritten in Halo's order", stubbs_unit_damage_animations);
	stubbs_mode_log("%ld sounds of classes Halo lacks played as the nearest class before", converted_sounds);
	stubbs_mode_log("%ld collision models' materials and regions rewritten in Halo's layout", converted_collision);
	stubbs_mode_log("%ld weapon HUDs' image effects left out of their screen effects", converted_weapon_huds);
	stubbs_mode_log("%ld actor variants rewritten in Halo's layout", converted_actor_variants);
	{
		unsigned long needed = stubbs_animations_each(base, tag_data_size, instances, count,
			stubbs_animation_data_measure, NULL);
		unsigned long read;

		if (stubbs_animation_data)
		{
			system_free(stubbs_animation_data);
			stubbs_animation_data = NULL;
		}
		if (needed > MAXIMUM_STUBBS_ANIMATION_DATA)
		{
			stubbs_mode_log("animation frame data: more than %lu bytes, not read", (unsigned long)MAXIMUM_STUBBS_ANIMATION_DATA);
			needed = 0;
		}
		if (needed)
			stubbs_animation_data = system_calloc(1, (long)needed + 16);
		stubbs_animation_data_bytes = stubbs_animation_data ? needed : 0;
		read = stubbs_animation_data ? stubbs_animations_each(base, tag_data_size, instances, count,
			stubbs_animation_data_read, stubbs_animation_data) : 0;
		stubbs_mode_log("animation frame data: %lu bytes in the map file, %lu read", needed, read);
		stubbs_mode_log("%lu animations' default data packed as Halo's",
			stubbs_animations_each(base, tag_data_size, instances, count, stubbs_animation_defaults_pack, NULL));
		/* (last: nothing after it rewrites an animation) */
		stubbs_mode_log("%lu animations read the frame data of another they share it with",
			stubbs_animations_each(base, tag_data_size, instances, count, stubbs_animation_data_share, NULL));
		/* (none left with a size and no data, which would refuse the map:
		each pass only clears sizes, so it ends; a map's tags need none) */
		while (stubbs_animations_each(base, tag_data_size, instances, count, stubbs_animation_data_unshared_clear, NULL))
			;
	}
}

/* whether size bytes at address are in the animation frame data Stubbs mode
read from the map file (tag_validate.c asks through the mode's owns_data) */
static boolean stubbs_mode_owns_data(
	void const *address,
	long size)
{
	unsigned char const *start = stubbs_animation_data;

	return stubbs_mode_active() && start && size >= 0 && (unsigned char const *)address >= start &&
		(unsigned long)((unsigned char const *)address - start) <= stubbs_animation_data_bytes &&
		(unsigned long)size <= stubbs_animation_data_bytes - (unsigned long)((unsigned char const *)address - start);
}

/* ---------- Stubbs's structure BSPs, as Halo's

A cluster's 12 bytes where Halo has its surface indices are something else
in Stubbs (Sigmmma's reclaimer, GPL-3.0, stubbs/defs/sbsp.py: "different
data here than surface indices"): left empty. Stubbs's 24 bytes of floats
where Halo has padding are left as they are */
enum
{
	CLUSTER_SIZE = 0x68,
	CLUSTER_SURFACE_INDICES_OFFSET = 0x44,
};

void stubbs_mode_convert_structure_bsp(
	void *bsp_base,
	unsigned long size)
{
	unsigned char *base = bsp_base;
	unsigned long bsp_address, clusters_count, clusters_address, base_address, index;
	unsigned char *bsp, *clusters;

	if (!stubbs_mode_active() || size < 0x18)
		return;
	base_address = (unsigned long)(__UINTPTR_TYPE__)xbox_address(base);
	memcpy(&bsp_address, base, 4);
	if (bsp_address < base_address || bsp_address - base_address > size - sizeof(struct structure_bsp))
		return;
	bsp = base + (bsp_address - base_address);
	memcpy(&clusters_count, bsp + offsetof(struct structure_bsp, clusters), 4);
	memcpy(&clusters_address, bsp + offsetof(struct structure_bsp, clusters) + 4, 4);
	if (clusters_address < base_address || clusters_count > 8192 ||
		clusters_address - base_address > size || clusters_count * CLUSTER_SIZE > size - (clusters_address - base_address))
	{
		return;
	}
	clusters = base + (clusters_address - base_address);
	for (index = 0; index < clusters_count; index++)
		memset(clusters + index * CLUSTER_SIZE + CLUSTER_SURFACE_INDICES_OFFSET, 0, 12);
	stubbs_mode_log("structure bsp: %lu clusters' surface indices left empty", clusters_count);
}

/* ---------- its hooks in the map code (map_kind.h) */

void stubbs_mode_register(
	void)
{
	static struct map_kind_mode mode;

	mode.kind = MAP_KIND_STUBBS;
	mode.active = stubbs_mode_active;
	/* (its animation data, read into a block of its own) */
	mode.owns_data = stubbs_mode_owns_data;
	/* (its levels are its own campaign's, not a pack's: on every build, as
	its folder is the pack id's whether or not the mode can be played) */
	mode.own_campaign_pack = STUBBS_MODE_PACK_ID;
	map_kind_mode_register(&mode);
}
