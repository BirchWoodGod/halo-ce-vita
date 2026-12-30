/*
HUD_NAV_POINTS.C

symbols in this file:
000C5240 0080:
	_find_nav_point (0000)
000C52C0 0070:
	_get_nav_point_datum (0000)
000C5330 0040:
	_hud_initialize_nav_points (0000)
000C5370 0020:
	_hud_initialize_nav_points_for_new_map (0000)
000C5390 0010:
	_hud_dispose_nav_points_from_old_map (0000)
000C53A0 0010:
	_hud_dispose_nav_points (0000)
000C53B0 00f0:
	_code_000c53b0 (0000)
000C54A0 0020:
	_hud_activate_nav_point_with_game_engine_flag (0000)
000C54C0 0020:
	_hud_activate_nav_point_with_flag (0000)
000C54E0 0020:
	_hud_activate_nav_point_with_object (0000)
000C5500 0070:
	_code_000c5500 (0000)
000C5570 0030:
	_hud_activate_team_nav_point_with_game_engine_flag (0000)
000C55A0 0030:
	_hud_activate_team_nav_point_with_flag (0000)
000C55D0 0030:
	_hud_activate_team_nav_point_with_object (0000)
000C5600 0070:
	_code_000c5600 (0000)
000C5670 0030:
	_hud_activate_global_nav_point_with_game_engine_flag (0000)
000C56A0 0070:
	_code_000c56a0 (0000)
000C5710 0020:
	_hud_deactivate_nav_point_with_game_engine_flag (0000)
000C5730 0020:
	_hud_deactivate_nav_point_with_flag (0000)
000C5750 0020:
	_hud_deactivate_nav_point_with_object (0000)
000C5770 0060:
	_code_000c5770 (0000)
000C57D0 0020:
	_hud_deactivate_team_nav_point_with_flag (0000)
000C57F0 0020:
	_hud_deactivate_team_nav_point_with_object (0000)
000C5810 0030:
	_hud_unit_activate_nav_point_with_flag (0000)
000C5840 0030:
	_hud_unit_activate_nav_point_with_object (0000)
000C5870 0030:
	_hud_unit_deactivate_nav_point_with_flag (0000)
000C58A0 0030:
	_hud_unit_deactivate_nav_point_with_object (0000)
000C58D0 0110:
	_hud_get_nav_point_render_type (0000)
000C59E0 0660:
	_custom_render_nav_point (0000)
000C6040 0190:
	_hud_render_nav_points (0000)
000C61D0 0230:
	_code_000c61d0 (0000)
000C6400 0030:
	_hud_update_nav_points (0000)
00270134 0019:
	??_C@_0BJ@MJDIOPPI@could?5not?5find?5nav?5point?$AA@ (0000)
00270150 000f:
	??_C@_0P@MOLLEBG@nav_point_data?$AA@ (0000)
00270160 004a:
	??_C@_0EK@HLGJFFJP@local_player_index?$DO?$DN0?$CG?$CGlocal_pla@ (0000)
002701AC 002a:
	??_C@_0CK@OOCBMBAL@c?3?2halo?2SOURCE?2interface?2hud_nav@ (0000)
002701D8 000f:
	??_C@_0P@FGJPNLAM@hud?5nav?5points?$AA@ (0000)
002701E8 0020:
	??_C@_0CA@LFILMGD@Could?5not?5add?5another?5nav?5point?$AA@ (0000)
00270208 0008:
	__real@4010000000000000 (0000)
00270210 0008:
	__real@4024000000000000 (0000)
00270218 0004:
	__real@3f28f5c3 (0000)
0027021C 0004:
	__real@3ea8f5c3 (0000)
00270220 0004:
	__real@4043126f (0000)
00270224 0014:
	??_C@_0BE@OJIBABCH@waypoint_type?$CB?$DNNONE?$AA@ (0000)
00270238 0008:
	__real@3fe6666666666666 (0000)
00453ABC 0004:
	_nav_point_data (0000)
*/

/* ---------- headers */

#include "mcc_hud_draw.h"
#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "game_state.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "networking/network_connection.h"
#include "memory/data.h"
#include "physics/collisions.h"
#include "physics/collision_usage.h"
#include "math/integer_math.h"
#include "math/real_math.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmap_utilities.h"
#include "cache/texture_cache.h"
#include "tag_files/tag_groups.h"
#include "interface/hud.h"
#include "interface/hud_definitions.h"
#include "bitmaps/bitmap_color_conversion.h"
#include "interface/hud_draw.h"
#include "objects/object_types.h"
#include "render/render.h"
#include "render/render_cameras_internal.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "units/units.h"
#ifdef HALO_64BIT
#include "cseries/errors.h"
#endif
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "mcc_campaign.h"
#include "memory/crc.h"
#include "game/game.h"
#include "game_state_tail.h" /* port: port/linux/include/game_state_tail.h */

/* ---------- constants */

enum
{
	MAXIMUM_NUMBER_OF_NAV_POINTS = 4
};

enum
{
	_hud_nav_point_type_flag,
	_hud_nav_point_type_object,
	_hud_nav_point_type_game_engine_flag
};

enum waypoint_type
{
	_waypoint_on_screen,
	_waypoint_off_screen,
	_waypoint_occluded,
	NUMBER_OF_WAYPOINT_TYPES
};

enum hud_waypoint_arrow_flags
{
	_hud_waypoint_dont_rotate_offscreen_bit,
	NUMBER_OF_HUD_WAYPOINT_ARROW_FLAGS
};

enum hud_number_show_flags
{
	_hud_number_show_all_leading_zeros_bit,
	_hud_number_show_only_when_zoomed_bit,
	_hud_number_show_trailing_m_bit,
	NUMBER_OF_HUD_NUMBER_SHOW_FLAGS
};

/* ---------- structures */

struct number_hud_element_definition
{
	struct hud_placement_definition placement;
	struct hud_color_definition colors;
	byte digits;
	byte number_flags;
	byte fractional_digits;
	byte pad;
	long unused[3];
};

struct hud_waypoint_arrow
{
	char name[0x20];
	long unused0[2];
	unsigned long color;
	real opacity;
	real fade;
	short sequence_indices[3];
	short pad;
	long unused1[4];
	unsigned long flags;
	long unused2[6];
};

struct hud_nav_point_datum
{
	short nav_index;
	short type : 4;
	short screen_type : 4;
	float z_offset;
	long reference_index;
};

struct hud_nav_point_player_datum
{
	struct hud_nav_point_datum nav_points[MAXIMUM_NUMBER_OF_NAV_POINTS];
};

/* port: a script shows up to 64 nav points to each local player, not the
Xbox's 4: campaign, co-op and a custom map's scripts can mark more places at
once (a multiplayer game's goals are the game engine's, not these). The
Xbox's 4 stay where they were, in the game state's "hud nav points" of its
size, so the allocation checksum and every older saved game are as they
were; the 60 more of each local player are in the game state's unused tail
(port/linux/include/game_state_tail.h), which every checkpoint, revert and
saved game carries. A slot past the 4 is taken only when the 4 are full, so
a map whose scripts show no more than 4 (every Xbox map) keeps its nav
points where the Xbox did, and nothing changes for it.

A saved game whose tail lacks the magic word, or whose stamp (the game time
and the 4 slots' checksum, written as it was saved) does not match it, was
saved by a build without the 60 (or carried a stale tail through one): it
loads with them empty. With no room in the tail, they are this file's own,
emptied at every load. The console keeps the Xbox's game state, so it keeps
the Xbox's 4. */
#ifndef HALO_XBOX_CONSOLE
#define HUD_NAV_POINT_EXTRA_SLOTS 60
#else
#define HUD_NAV_POINT_EXTRA_SLOTS 0
#endif

enum
{
	HUD_NAV_POINT_SLOTS = MAXIMUM_NUMBER_OF_NAV_POINTS + HUD_NAV_POINT_EXTRA_SLOTS,
};

/* (the game state's "hud nav points" keeps the Xbox's size) */
typedef char hud_nav_point_data_size_assert[
	sizeof(struct hud_nav_point_player_datum) * MAXIMUM_NUMBER_OF_LOCAL_PLAYERS == 0xC0 ? 1 : -1];

#if HUD_NAV_POINT_EXTRA_SLOTS
enum
{
	HUD_NAV_POINT_EXTRAS_MAGIC = 0x6E617678, /* 'navx' */
};

struct hud_nav_point_extras
{
	unsigned long magic;
	unsigned long size;
	/* (at the last save: the game time, and the Xbox slots' checksum) */
	long saved_time;
	unsigned long saved_checksum;
	struct hud_nav_point_datum nav_points[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS][HUD_NAV_POINT_EXTRA_SLOTS];
};

typedef char hud_nav_point_extras_fit[
	GAME_STATE_TAIL_NAV_POINTS_OFFSET + sizeof(struct hud_nav_point_extras) <= GAME_STATE_TAIL_HEAD_BYTES ? 1 : -1];
#endif

struct hud_nav_object_datum
{
	byte unused[0xB6];
	word damage_flags;
};

#define hud_nav_object_try_and_get(object_index) \
	((struct hud_nav_object_datum *)object_try_and_get_and_verify_type((object_index), _object_mask_all))

/* ---------- prototypes */

static void hud_update_nav_point_local_player(
	short local_player_index);

/* ---------- globals */
#ifdef HALO_64BIT

extern struct hud_globals_definition *hud_globals;
#endif

static struct hud_nav_point_player_datum *nav_point_data;

#if HUD_NAV_POINT_EXTRA_SLOTS
/* port: the slots past the Xbox's 4 (above): in the tail, or else
nav_point_extras_own */
static struct hud_nav_point_extras *nav_point_extras;
static struct hud_nav_point_extras nav_point_extras_own;
#endif

/* ---------- private code */

/* port: find_nav_point's search, with no error for a nav point the map's
HUD does not have */
short hud_nav_point_index(
	char const *name)
{
	short nav_index = NONE;

	if (hud_globals)
	{
		short index;

		for (index = 0; index<hud_globals->waypoint.arrows.count; index++)
		{
			struct hud_waypoint_arrow *arrow = TAG_BLOCK_GET_ELEMENT(
				&hud_globals->waypoint.arrows, index, struct hud_waypoint_arrow);

			if (!_stricmp(name, arrow->name))
			{
				nav_index = index;
				break;
			}
		}
	}

	return nav_index;
}

short find_nav_point(
	char const *name)
{
	/* port: its search is hud_nav_point_index's */
	short nav_index = hud_nav_point_index(name);

	if (nav_index==NONE)
	{
		error(2, "could not find nav point");
	}

	return nav_index;
}

#ifdef HALO_GAME_BROWSER
/* port: a waypoint arrow's color (its tag's), for a game type's HUD to show
a team in its arrows' colors (game_engine_bomb.c); FALSE for none */
boolean hud_nav_point_color(
	char const *name,
	unsigned long *color)
{
	short index;

	for (index = 0; hud_globals && index < hud_globals->waypoint.arrows.count; index++)
	{
		struct hud_waypoint_arrow *arrow = TAG_BLOCK_GET_ELEMENT(
			&hud_globals->waypoint.arrows, index, struct hud_waypoint_arrow);

		if (!_stricmp(name, arrow->name))
		{
			*color = arrow->color | 0xFF000000;
			return TRUE;
		}
	}
	return FALSE;
}
#endif

struct hud_nav_point_player_datum *get_nav_point_datum(
	short local_player_index)
{
	match_assert("c:\\halo\\SOURCE\\interface\\hud_nav_points.c", 95, local_player_index>=0&&local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);
	match_assert("c:\\halo\\SOURCE\\interface\\hud_nav_points.c", 96, nav_point_data);

	return &nav_point_data[local_player_index];
}

/* port: a local player's nav point slot: the Xbox's 4 first, then the rest
(above); NULL past the last */
static struct hud_nav_point_datum *hud_nav_point_slot(
	short local_player_index,
	short slot)
{
	if (slot < MAXIMUM_NUMBER_OF_NAV_POINTS)
		return &get_nav_point_datum(local_player_index)->nav_points[slot];
#if HUD_NAV_POINT_EXTRA_SLOTS
	if (slot < HUD_NAV_POINT_SLOTS && nav_point_extras)
		return &nav_point_extras->nav_points[local_player_index][slot - MAXIMUM_NUMBER_OF_NAV_POINTS];
#endif
	return NULL;
}

#if HUD_NAV_POINT_EXTRA_SLOTS
static void hud_nav_point_extras_clear(
	void)
{
	csmemset(nav_point_extras, NONE, sizeof(*nav_point_extras));
	nav_point_extras->magic = HUD_NAV_POINT_EXTRAS_MAGIC;
	nav_point_extras->size = sizeof(*nav_point_extras);
	nav_point_extras->saved_time = NONE;
	nav_point_extras->saved_checksum = 0;
}

static unsigned long hud_nav_point_retail_checksum(
	void)
{
	unsigned long checksum;

	crc_new(&checksum);
	crc_checksum_buffer(&checksum, nav_point_data, 0xC0);
	return checksum;
}

/* the slots' place: in the tail past OpenSauce's (game_state_tail.h), once
the game state's allocations are all made */
static void hud_nav_point_extras_place(
	void)
{
	unsigned long used = 0, capacity = 0, offset;
	byte *image = game_state_port_cpu_region(&used, &capacity);
	struct hud_nav_point_extras *place = NULL;

	offset = GAME_STATE_TAIL_HEAD(used) + GAME_STATE_TAIL_NAV_POINTS_OFFSET;
	if (image && used <= capacity && offset <= capacity && sizeof(struct hud_nav_point_extras) <= capacity - offset)
		place = (struct hud_nav_point_extras *)(image + offset);
	if (place != nav_point_extras)
	{
		if (!place)
		{
			error(_error_silent, "hud: no room in the game state's tail: nav points past %d aren't kept "
				"with a checkpoint", MAXIMUM_NUMBER_OF_NAV_POINTS);
		}
		nav_point_extras = place ? place : &nav_point_extras_own;
	}
}
#endif

static void hud_activate_nav_point(
	short nav_index,
	long player_index,
	short type,
	long reference_index,
	float vertical_offset)
{
	if (player_index!=NONE)
	{
		short local_player_index = player_get(player_index)->local_player_index;

		if (local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS &&
			reference_index!=NONE && nav_index!=NONE)
		{
			short empty_index = NONE;
			short index;
			struct hud_nav_point_datum *nav_point;

			/* port: every slot (above); an empty one of the Xbox's 4 as
			the Xbox took it (the last), else the first empty past them */
			for (index = 0; (nav_point = hud_nav_point_slot(local_player_index, index))!=NULL; index++)
			{
				if (nav_point->type==type && nav_point->reference_index==reference_index)
				{
					nav_point->nav_index = nav_index;
					nav_point->z_offset = vertical_offset;

					return;
				}

				if (nav_point->type==NONE &&
					(index<MAXIMUM_NUMBER_OF_NAV_POINTS || empty_index==NONE))
				{
					empty_index = index;
				}
			}

			if (empty_index!=NONE)
			{
				nav_point = hud_nav_point_slot(local_player_index, empty_index);

				nav_point->type = type;
				nav_point->reference_index = reference_index;
				nav_point->nav_index = nav_index;
				nav_point->z_offset = vertical_offset;
			}
			else
			{
				error(2, "Could not add another nav point");
			}
		}
	}

	return;
}

static void hud_activate_team_nav_point(
	short nav_index,
	short team_index,
	short type,
	long reference_index,
	float vertical_offset)
{
	struct data_iterator player_iterator;
	struct player_datum *player;

	data_iterator_new(&player_iterator, player_data);

	while ((player = data_iterator_next(&player_iterator))!=NULL)
	{
		if (player->local_player_index!=NONE && team_index==player->team_index)
		{
			hud_activate_nav_point(nav_index, player_iterator.datum_index, type,
				reference_index, vertical_offset);
		}
	}

	return;
}

static void hud_activate_global_nav_point(
	short nav_index,
	short type,
	short reference_index,
	float vertical_offset)
{
	struct data_iterator player_iterator;
	struct player_datum *player;

	data_iterator_new(&player_iterator, player_data);

	while ((player = data_iterator_next(&player_iterator))!=NULL)
	{
		if (player->local_player_index!=NONE)
		{
			hud_activate_nav_point(nav_index, player_iterator.datum_index, type,
				reference_index, vertical_offset);
		}
	}

	return;
}

static void hud_deactivate_nav_point(
	long player_index,
	short type,
	long reference_index)
{
	if (player_index!=NONE)
	{
		short local_player_index = player_get(player_index)->local_player_index;

		if (local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS &&
			reference_index!=NONE)
		{
			short index;
			struct hud_nav_point_datum *nav_point;

			for (index = 0; (nav_point = hud_nav_point_slot(local_player_index, index))!=NULL; index++)
			{
				if (nav_point->type==type && nav_point->reference_index==reference_index)
				{
					nav_point->type = NONE;
					nav_point->reference_index = NONE;
					nav_point->nav_index = NONE;

					break;
				}
			}
		}
	}

	return;
}

static void hud_deactivate_team_nav_point(
	short team_index,
	short type,
	long reference_index)
{
	struct data_iterator player_iterator;
	struct player_datum *player;

	data_iterator_new(&player_iterator, player_data);

	while ((player = data_iterator_next(&player_iterator))!=NULL)
	{
		if (player->local_player_index!=NONE && team_index==player->team_index)
		{
			hud_deactivate_nav_point(player_iterator.datum_index, type, reference_index);
		}
	}

	return;
}

/* ---------- public code */

void hud_initialize_nav_points(
	void)
{
	nav_point_data = game_state_malloc("hud nav points", NULL, 0xC0);
	match_assert("c:\\halo\\SOURCE\\interface\\hud_nav_points.c", 106, nav_point_data);

	return;
}

void hud_initialize_nav_points_for_new_map(
	void)
{
	csmemset(nav_point_data, NONE, 0xC0);
#if HUD_NAV_POINT_EXTRA_SLOTS
	hud_nav_point_extras_place();
	hud_nav_point_extras_clear();
#endif

	return;
}

/* port: the stamp a load checks (above), as a checkpoint or saved game is
written (game_state.c) */
void hud_nav_points_game_state_saving(
	void)
{
#if HUD_NAV_POINT_EXTRA_SLOTS
	if (nav_point_extras && nav_point_data)
	{
		nav_point_extras->saved_time = game_time_initialized() ? game_time_get() : NONE;
		nav_point_extras->saved_checksum = hud_nav_point_retail_checksum();
	}
#endif
}

/* port: the slots past the 4 as a checkpoint or saved game left them: kept
when its tail has them, stamped as this game state; else empty (above) */
void hud_nav_points_game_state_loaded(
	void)
{
#if HUD_NAV_POINT_EXTRA_SLOTS
	if (!nav_point_extras || !nav_point_data)
		return;
	if (nav_point_extras == &nav_point_extras_own)
	{
		hud_nav_point_extras_clear();
		return;
	}
	if (nav_point_extras->magic != HUD_NAV_POINT_EXTRAS_MAGIC ||
		nav_point_extras->size != sizeof(*nav_point_extras) ||
		nav_point_extras->saved_time != (game_time_initialized() ? game_time_get() : NONE) ||
		nav_point_extras->saved_checksum != hud_nav_point_retail_checksum())
	{
		error(_error_silent, "hud: the saved game has no nav points past %d of this build's: they start empty",
			MAXIMUM_NUMBER_OF_NAV_POINTS);
		hud_nav_point_extras_clear();
		return;
	}
	{
		struct scenario *scenario = global_scenario_get();
		short local_player_index;
		short slot;

		/* (a stamped one is this build's, but its references are checked
		as any saved game's would be) */
		for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
		{
			for (slot = 0; slot < HUD_NAV_POINT_EXTRA_SLOTS; slot++)
			{
				struct hud_nav_point_datum *nav_point = &nav_point_extras->nav_points[local_player_index][slot];
				boolean valid = nav_point->type==NONE ||
					(hud_globals && nav_point->nav_index>=0 && nav_point->nav_index<hud_globals->waypoint.arrows.count &&
					(nav_point->type==_hud_nav_point_type_object ||
					(nav_point->type==_hud_nav_point_type_flag && scenario &&
						nav_point->reference_index>=0 && nav_point->reference_index<scenario->cutscene_flags.count) ||
					(nav_point->type==_hud_nav_point_type_game_engine_flag && nav_point->reference_index>=0)));

				if (!valid)
				{
					nav_point->type = NONE;
					nav_point->reference_index = NONE;
					nav_point->nav_index = NONE;
				}
			}
		}
	}
#endif
}

void hud_dispose_nav_points_from_old_map(
	void)
{
	return;
}

void hud_dispose_nav_points(
	void)
{
	return;
}

void hud_activate_nav_point_with_game_engine_flag(
	short nav_index,
	long player_index,
	short flag_index,
	float vertical_offset)
{
	hud_activate_nav_point(nav_index, player_index, _hud_nav_point_type_game_engine_flag, flag_index, vertical_offset);

	return;
}

void hud_activate_nav_point_with_flag(
	short nav_index,
	long player_index,
	short flag_index,
	float vertical_offset)
{
	hud_activate_nav_point(nav_index, player_index, _hud_nav_point_type_flag, flag_index, vertical_offset);

	return;
}

void hud_activate_nav_point_with_object(
	short nav_index,
	long player_index,
	long object_index,
	float vertical_offset)
{
	hud_activate_nav_point(nav_index, player_index, _hud_nav_point_type_object, object_index, vertical_offset);

	return;
}

void hud_activate_team_nav_point_with_game_engine_flag(
	short nav_index,
	short team_index,
	short flag_index,
	float vertical_offset)
{
	hud_activate_team_nav_point(nav_index, team_index, _hud_nav_point_type_game_engine_flag, flag_index, vertical_offset);

	return;
}

void hud_activate_team_nav_point_with_flag(
	short nav_index,
	short team_index,
	short flag_index,
	float vertical_offset)
{
	network_coop_note_nav_point(_coop_nav_point_team_flag, nav_index, team_index, flag_index, vertical_offset);
	hud_activate_team_nav_point(nav_index, team_index, _hud_nav_point_type_flag, flag_index, vertical_offset);

	return;
}

void hud_activate_team_nav_point_with_object(
	short nav_index,
	short team_index,
	long object_index,
	float vertical_offset)
{
	network_coop_note_nav_point(_coop_nav_point_team_object, nav_index, team_index, object_index, vertical_offset);
	hud_activate_team_nav_point(nav_index, team_index, _hud_nav_point_type_object, object_index, vertical_offset);

	return;
}

void hud_activate_global_nav_point_with_game_engine_flag(
	short nav_index,
	short flag_index,
	float vertical_offset)
{
	hud_activate_global_nav_point(nav_index, _hud_nav_point_type_game_engine_flag, flag_index, vertical_offset);

	return;
}

void hud_deactivate_nav_point_with_game_engine_flag(
	long player_unit_index,
	short flag_index)
{
	hud_deactivate_nav_point(player_unit_index, _hud_nav_point_type_game_engine_flag, flag_index);

	return;
}

void hud_deactivate_nav_point_with_flag(
	long player_unit_index,
	short flag_index)
{
	hud_deactivate_nav_point(player_unit_index, _hud_nav_point_type_flag, flag_index);

	return;
}

void hud_deactivate_nav_point_with_object(
	long player_unit_index,
	long object_index)
{
	hud_deactivate_nav_point(player_unit_index, _hud_nav_point_type_object, object_index);

	return;
}

void hud_deactivate_team_nav_point_with_flag(
	short team_index,
	short flag_index)
{
	network_coop_note_nav_point(_coop_nav_point_team_flag, NONE, team_index, flag_index, 0.0f);
	hud_deactivate_team_nav_point(team_index, _hud_nav_point_type_flag, flag_index);

	return;
}

void hud_deactivate_team_nav_point_with_object(
	short team_index,
	long object_index)
{
	network_coop_note_nav_point(_coop_nav_point_team_object, NONE, team_index, object_index, 0.0f);
	hud_deactivate_team_nav_point(team_index, _hud_nav_point_type_object, object_index);

	return;
}

void hud_unit_activate_nav_point_with_flag(
	short nav_index,
	long unit_index,
	short flag_index,
	float vertical_offset)
{
	long player_index = player_index_from_unit_index(unit_index);

	network_coop_note_nav_point(_coop_nav_point_unit_flag, nav_index, unit_index, flag_index, vertical_offset);
	if (player_index!=NONE)
	{
		hud_activate_nav_point(nav_index, player_index, _hud_nav_point_type_flag, flag_index, vertical_offset);
	}

	return;
}

void hud_unit_activate_nav_point_with_object(
	short nav_index,
	long unit_index,
	long object_index,
	float vertical_offset)
{
	long player_index = player_index_from_unit_index(unit_index);

	network_coop_note_nav_point(_coop_nav_point_unit_object, nav_index, unit_index, object_index, vertical_offset);
	if (player_index!=NONE)
	{
		hud_activate_nav_point(nav_index, player_index, _hud_nav_point_type_object, object_index, vertical_offset);
	}

	return;
}

void hud_unit_deactivate_nav_point_with_flag(
	long unit_index,
	short flag_index)
{
	long player_index = player_index_from_unit_index(unit_index);

	network_coop_note_nav_point(_coop_nav_point_unit_flag, NONE, unit_index, flag_index, 0.0f);
	if (player_index!=NONE)
	{
		hud_deactivate_nav_point(player_index, _hud_nav_point_type_flag, flag_index);
	}

	return;
}

void hud_unit_deactivate_nav_point_with_object(
	long unit_index,
	long object_index)
{
	long player_index = player_index_from_unit_index(unit_index);

	network_coop_note_nav_point(_coop_nav_point_unit_object, NONE, unit_index, object_index, 0.0f);
	if (player_index!=NONE)
	{
		hud_deactivate_nav_point(player_index, _hud_nav_point_type_object, object_index);
	}

	return;
}

short hud_get_nav_point_render_type(
	short local_player_index,
	real_point3d const *head,
	real_point3d const *position,
	long reference_object_index)
{
	struct collision_result result;
	real_vector3d vector;
	long player_unit_index;
	short render_type;

	match_assert("c:\\halo\\SOURCE\\interface\\hud_nav_points.c", 510, global_current_collision_user_depth < MAXIMUM_COLLISION_USER_STACK_DEPTH);
	global_current_collision_users[global_current_collision_user_depth++] = 20;

	player_unit_index = local_player_get_player_index(local_player_index)==NONE ?
		NONE :
		player_get(local_player_get_player_index(local_player_index))->unit_index;

	vector.i = position->x-head->x;
	vector.j = position->y-head->y;
	vector.k = position->z-head->z;

	if (collision_test_vector(_collision_test_for_line_of_sight_flags, head, &vector,
			player_unit_index, &result) &&
		(result.type!=3 || result.object_index!=reference_object_index))
	{
		render_type = 2;
	}
	else
	{
		render_type = 0;
	}

	match_assert("c:\\halo\\SOURCE\\interface\\hud_nav_points.c", 528, global_current_collision_user_depth > 1);
	--global_current_collision_user_depth;

	return render_type;
}

#ifdef HALO_CUSTOM_EDITION
#include "opensauce.h"

boolean hud_numbers_unscaled_size(short characters, real *width, real *height);

/* port: an OpenSauce map's waypoints (SPV3's), often several close
together, stacked their distance labels into one block no one could read.
On those maps alone, a frame's labels are held while its waypoints are drawn
(hud_render_nav_points), then drawn nearest first, leaving out each that
would cover one already drawn. Every other map draws each label with its
arrow, as the Xbox did. */
enum
{
	HUD_NAV_POINT_LABELS_MAXIMUM = HUD_NAV_POINT_SLOTS,
	/* (three digits, the point, one more digit and the "m") */
	HUD_NAV_POINT_LABEL_CHARACTERS = 6,
};

struct hud_nav_point_label
{
	struct hud_absolute_placement_definition placement;
	struct number_hud_element_definition numbers;
	short value;
	short decimal_value;
	real distance;
};

static struct
{
	boolean holding;
	short count;
	struct hud_nav_point_label labels[HUD_NAV_POINT_LABELS_MAXIMUM];
} hud_nav_point_labels;

static void hud_nav_point_labels_draw(
	short local_player_index)
{
	struct hud_nav_point_label *labels = hud_nav_point_labels.labels;
	short count = hud_nav_point_labels.count;
	short drawn[HUD_NAV_POINT_LABELS_MAXIMUM];
	short drawn_count = 0;
	short index;
	real width = 0.0f;
	real height = 0.0f;
	boolean sized = hud_numbers_unscaled_size(HUD_NAV_POINT_LABEL_CHARACTERS, &width, &height);

	hud_nav_point_labels.holding = FALSE;
	hud_nav_point_labels.count = 0;
	/* (nearest first) */
	for (index = 1; index < count; index++)
	{
		struct hud_nav_point_label label = labels[index];
		short at = index;

		while (at > 0 && labels[at - 1].distance > label.distance)
		{
			labels[at] = labels[at - 1];
			at--;
		}
		labels[at] = label;
	}
	for (index = 0; index < count; index++)
	{
		struct hud_nav_point_label const *label = &labels[index];
		short other;

		for (other = 0; sized && other < drawn_count; other++)
		{
			struct hud_nav_point_label const *shown = &labels[drawn[other]];

			if (fabs((real)(label->numbers.placement.offset.x - shown->numbers.placement.offset.x)) < width &&
				fabs((real)(label->numbers.placement.offset.y - shown->numbers.placement.offset.y)) < height)
			{
				break;
			}
		}
		if (sized && other < drawn_count)
			continue;
		hud_draw_numbers(local_player_index, &label->placement, &label->numbers, label->value,
			label->decimal_value, 0, 0, 0.0f);
		drawn[drawn_count++] = index;
	}
}
#endif

/* port: a nav point's arrow and its sprite for a view: the arrow's own, or,
when it has none for that view, the fallback's (its sprite, bounds and
style together); NULL for neither */
static struct hud_waypoint_arrow *hud_nav_point_arrow(
	short nav_index,
	short waypoint_type,
	char const *fallback_name,
	struct bitmap_data const **bitmap,
	real_rectangle2d const **clip)
{
	long bitmap_group_index = hud_globals->waypoint.arrow_bitmap.index;

	while (nav_index >= 0 && nav_index < hud_globals->waypoint.arrows.count)
	{
		struct hud_waypoint_arrow *arrow = TAG_BLOCK_GET_ELEMENT(
			&hud_globals->waypoint.arrows, nav_index, struct hud_waypoint_arrow);

		*bitmap = NULL;
		*clip = NULL;
		hud_retrieve_bitmap_and_bounding_rect(bitmap_group_index, arrow->sequence_indices[waypoint_type], 0, bitmap, clip);
		if (*bitmap && *clip)
			return arrow;
		if (!fallback_name)
			break;
		nav_index = hud_nav_point_index(fallback_name);
		fallback_name = NULL;
	}
	return NULL;
}

void custom_render_nav_point(
	short local_player_index,
	real_point3d const *position,
	short nav_index,
	short waypoint_type)
{
	/* port: a goal's with an arrow in every view, its own alone */
	hud_render_nav_point(local_player_index, position, nav_index, waypoint_type, FALSE, NULL);
}

void hud_render_nav_point(
	short local_player_index,
	real_point3d const *position,
	short nav_index,
	short waypoint_type,
	boolean in_view_only,
	char const *fallback_name)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	struct hud_waypoint_arrow *arrow;
	real_point3d view_point;
	real distance;
	real arrow_scale;
	real_point2d screen_position;
	real horizontal_radius;
	real vertical_radius;
	real vertical_component;
	real horizontal_component;
	real radius_product;
	real theta;
	/* port: an arrow at the screen's edge's turn, for a fallback arrow's own
	rotation flag */
	real edge_theta = 0.0f;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	arrow = TAG_BLOCK_GET_ELEMENT(
		&hud_globals->waypoint.arrows,
		nav_index,
		struct hud_waypoint_arrow);
	view_point = *position;

	{
		long unit_index = local_player_get_player_index(local_player_index)==NONE ?
			NONE :
			player_get(local_player_get_player_index(local_player_index))->unit_index;
		real_point3d cam_pos;
		real delta_x;
		real delta_y;
		real delta_z;

		unit_get_camera_position(unit_index, &cam_pos);

		delta_x = position->x-cam_pos.x;
		delta_y = position->y-cam_pos.y;
		delta_z = position->z-cam_pos.z;
		distance = square_root(
			delta_x*delta_x + (delta_y*delta_y + delta_z*delta_z));
	}

	if (distance>15.0f)
	{
		arrow_scale = 0.5f;
	}
	else
	{
		arrow_scale = (real)pow(
			1.0f-distance*(1.0f/15.0f),
			0.7) + 0.5f;
	}
#ifdef HALO_CUSTOM_EDITION
	arrow_scale *= hud_bitmap_group_scale(hud_globals->waypoint.arrow_bitmap.index);
#endif

	matrix4x3_transform_point(
		&render.frustum.world_to_view,
		&view_point,
		&view_point);

	if (waypoint_type==_waypoint_off_screen ||
		!render_camera_view_to_screen(
			&render.camera,
			&render.frustum,
			&view_point,
			&screen_position))
	{
		screen_position.x = view_point.x;
		screen_position.y = -view_point.y;
		waypoint_type = _waypoint_off_screen;
	}
	else
	{
		screen_position.x -= (real)(
			((render.camera.viewport_bounds.x1-render.camera.viewport_bounds.x0)/2) +
			render.camera.viewport_bounds.x0);
		screen_position.y -= (real)(
			((render.camera.viewport_bounds.y1-render.camera.viewport_bounds.y0)/2) +
			render.camera.viewport_bounds.y0);
	}

	horizontal_radius =
		((real)(render.camera.window_bounds.x1-render.camera.window_bounds.x0) -
		(hud_globals->waypoint.right_offset+hud_globals->waypoint.left_offset))*0.5f;
	vertical_radius =
		((real)(render.camera.window_bounds.y1-render.camera.window_bounds.y0) -
		(hud_globals->waypoint.bottom_offset+hud_globals->waypoint.top_offset))*0.5f;
	radius_product = vertical_radius*horizontal_radius;
	vertical_component = vertical_radius*screen_position.x;
	horizontal_component = horizontal_radius*screen_position.y;
	theta = 0.0f;

	if (waypoint_type==_waypoint_off_screen ||
		radius_product*radius_product <=
		vertical_component*vertical_component + horizontal_component*horizontal_component)
	{
		real scale = square_root(
			(radius_product*radius_product) /
			(vertical_component*vertical_component + horizontal_component*horizontal_component));

		waypoint_type = _waypoint_off_screen;
		screen_position.x *= scale;
		screen_position.y *= scale;

		edge_theta = -arctangent(screen_position.x, screen_position.y);
		if (!TEST_FLAG(arrow->flags, _hud_waypoint_dont_rotate_offscreen_bit))
		{
			theta = edge_theta;
		}
	}

	screen_position.x += (real)(
		(render.camera.viewport_bounds.x1-render.camera.viewport_bounds.x0)/2);
	screen_position.y += (real)(
		(render.camera.viewport_bounds.y1-render.camera.viewport_bounds.y0)/2);

	match_assert(
		"c:\\halo\\SOURCE\\interface\\hud_nav_points.c",
		615,
		waypoint_type!=NONE);

	/* port: a goal in view only has no arrow at the screen's edge */
	if (in_view_only && waypoint_type==_waypoint_off_screen)
		return;
	HALO2({ extern short h2_hud_nav_point_arrow(char const *); extern int h2_hud_nav_point_draw(short, short, short, real, real, real, real); short h2_arrow = h2_hud_nav_point_arrow(arrow->name); if (h2_arrow != NONE) { h2_hud_nav_point_draw(local_player_index, h2_arrow, waypoint_type, screen_position.x, screen_position.y, waypoint_type==_waypoint_off_screen ? edge_theta : 0.0f, distance); return; } /* port: a Halo 2 level's multiplayer goal as Halo 2's waypoint arrow of its kind, no distance (h2_hud.c) */ })

	{
		long bitmap_group_index = hud_globals->waypoint.arrow_bitmap.index;
		struct bitmap_data const *bitmap = NULL;
		real_rectangle2d const *clip = NULL;

		/* port: with a fallback, the first of the arrow and it that has a
		sprite for the view, at its own rotation */
		if (fallback_name)
		{
			struct hud_waypoint_arrow *chosen = hud_nav_point_arrow(nav_index, waypoint_type, fallback_name,
				&bitmap, &clip);

			if (!chosen)
				return;
			if (chosen != arrow)
			{
				arrow = chosen;
				theta = waypoint_type==_waypoint_off_screen &&
					!TEST_FLAG(arrow->flags, _hud_waypoint_dont_rotate_offscreen_bit) ? edge_theta : 0.0f;
			}
		}
		else
		{
			hud_retrieve_bitmap_and_bounding_rect(
				bitmap_group_index,
				arrow->sequence_indices[waypoint_type],
				0,
				&bitmap,
				&clip);
		}

		if (bitmap && _texture_cache_bitmap_get_hardware_format(
			(struct bitmap_data *)bitmap, FALSE, TRUE))
		{
			point2d point;
			real_rgb_color rgb_temp;
			byte alpha;
			real fade;

#ifndef HALO_CUSTOM_EDITION
			arrow_scale *= mcc_hud_bitmap_scale(bitmap_group_index);
#endif
			/* port: (with Custom Edition's, the arrow's group scale is
			hud_bitmap_group_scale's above, an MCC map's too: MCC's stock
			arrows are twice the Xbox's with the 0.5 HUD scale. Its MCC scale
			on top of that drew them at a quarter of their size) */
			point.x = (short)(long)screen_position.x;
			point.y = (short)(long)screen_position.y;
			alpha = (byte)PIN(fast_ftol_C(arrow->opacity)*255, 0, 255);
			pixel32_to_real_rgb_color(arrow->color, &rgb_temp);
			fade = 1.0f-arrow->fade;
			rgb_temp.red *= PIN(fade, 0.0f, 1.0f);
			rgb_temp.green *= PIN(fade, 0.0f, 1.0f);
			rgb_temp.blue *= PIN(fade, 0.0f, 1.0f);

			hud_draw_bitmap_direct(
				bitmap,
				_hud_anchor_center,
				&point,
				clip,
				arrow_scale,
				theta,
				((pixel32)alpha<<24) | real_rgb_color_to_pixel32(&rgb_temp),
				FALSE);

			if (waypoint_type!=_waypoint_off_screen)
			{
				struct number_hud_element_definition numbers;
				struct hud_absolute_placement_definition placement;
				real decimal_modulus;
				real bitmap_extent;

				distance *= 3.0480001f;
				csmemset(&placement, 0, sizeof(placement));
				csmemset(&numbers, 0, sizeof(numbers));

				placement.corner = _hud_anchor_top_left;
				numbers.colors.color =
					((pixel32)alpha<<24) | real_rgb_color_to_pixel32(&rgb_temp);
				numbers.colors.flash_color =
					((pixel32)alpha<<24) | real_rgb_color_to_pixel32(&rgb_temp);
				numbers.digits = 3;
				numbers.fractional_digits = 1;
				numbers.number_flags =
					FLAG(_hud_number_show_all_leading_zeros_bit) |
					FLAG(_hud_number_show_trailing_m_bit);

				bitmap_extent =
					((clip->x1-clip->x0)*(real)bitmap->width)*0.5f;
				numbers.placement.offset.x = (short)(long)(
					bitmap_extent*arrow_scale*0.33000001f + (real)point.x);
				bitmap_extent =
					((clip->y1-clip->y0)*(real)bitmap->height)*0.5f;
				numbers.placement.offset.y = (short)(long)(
					bitmap_extent*arrow_scale*0.66000003f + (real)point.y);
				numbers.placement.offset.x -= render.camera.window_bounds.x0;
				numbers.placement.offset.x += render.camera.viewport_bounds.x0;
				numbers.placement.offset.y -= render.camera.window_bounds.y0;
				numbers.placement.offset.y += render.camera.viewport_bounds.y0;
				/* port: a point on the screen beside the arrow, not an
				element anchored to a corner: an MCC map's corner frame
				(mcc_hud_anchor_point) would move it up and left */
#if !defined(HALO_MCC) || HALO_MCC
				numbers.placement.pad = MCC_HUD_NATIVE_FRAME;
#endif

				decimal_modulus = (real)pow(10.0, 4.0);
				{
					short decimal_value = (short)fast_ftol(
						(real)fmod(
							fabs(decimal_modulus*distance),
							decimal_modulus));

#ifdef HALO_CUSTOM_EDITION
					if (hud_nav_point_labels.holding)
					{
						if (hud_nav_point_labels.count < HUD_NAV_POINT_LABELS_MAXIMUM)
						{
							struct hud_nav_point_label *label =
								&hud_nav_point_labels.labels[hud_nav_point_labels.count++];

							label->placement = placement;
							label->numbers = numbers;
							label->value = (short)fast_ftol_C(distance);
							label->decimal_value = decimal_value;
							label->distance = distance;
						}
					}
					else
#endif
					hud_draw_numbers(
						local_player_index,
						&placement,
						&numbers,
						(short)fast_ftol_C(distance),
						decimal_value,
						0,
						0,
						0.0f);
				}
			}
		}
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_nav_points.c", 675);

	return;
}

void hud_render_nav_points(
	short local_player_index)
{
	if (local_player_index!=NONE &&
		(local_player_get_player_index(local_player_index)==NONE ?
			NONE :
			player_get(local_player_get_player_index(local_player_index))->unit_index)!=NONE &&
		hud_globals->waypoint.arrow_bitmap.index!=NONE)
	{
		short nav_point_index;
		struct hud_nav_point_datum *nav_point;
#ifdef HALO_CUSTOM_EDITION
		hud_nav_point_labels.holding = opensauce_map_active();
		hud_nav_point_labels.count = 0;
#endif
		for (nav_point_index = 0;
			(nav_point = hud_nav_point_slot(local_player_index, nav_point_index))!=NULL;
			nav_point_index++)
		{
			real_point3d position = { 0 };

			if (nav_point->nav_index==NONE ||
				nav_point->reference_index==NONE ||
				nav_point->type==NONE)
			{
				nav_point->type = NONE;
				continue;
			}

			switch (nav_point->type)
			{
			case _hud_nav_point_type_flag:
				position = TAG_BLOCK_GET_ELEMENT(
					&global_scenario_get()->cutscene_flags,
					nav_point->reference_index,
					struct scenario_cutscene_flag)->position;
				break;

			case _hud_nav_point_type_object:
				if (!hud_nav_object_try_and_get(nav_point->reference_index))
					continue;

				{
					real radius;
					object_get_bounding_sphere(
						nav_point->reference_index,
						&position,
						&radius);
					/* port: over the object as it is drawn between ticks, not
					where the last tick left it (a step behind or ahead of a
					moving ally or vehicle in most frames);
					port/linux/game/render_interpolation.c */
					render_interpolation_object_point(nav_point->reference_index, &position);
				}
				break;

			case _hud_nav_point_type_game_engine_flag:
				{
					real_point3d goal_position;
					position = *game_engine_get_goal_position(
						&goal_position,
						(short)nav_point->reference_index);
				}
				break;

			default:
				match_assert("c:\\halo\\SOURCE\\interface\\hud_nav_points.c", 725, !"unreachable");
				break;
			}

			position.z += nav_point->z_offset;
			/* port: a point added with no body keeps the cleared screen
			kind. A spawn can land after that update and before this draw,
			and NONE is not one of the arrow's sequences. */
			if (nav_point->screen_type==NONE)
			{
				long unit_index = local_player_get_player_index(local_player_index)==NONE ?
					NONE :
					player_get(local_player_get_player_index(local_player_index))->unit_index;

				if (unit_index==NONE)
					continue;

				{
					real_point3d head_position;

					unit_get_head_position(unit_index, &head_position);
					nav_point->screen_type = hud_get_nav_point_render_type(
						local_player_index,
						&head_position,
						&position,
						nav_point->type==_hud_nav_point_type_object ?
							nav_point->reference_index : NONE);
				}
			}
			custom_render_nav_point(
				local_player_index,
				&position,
				nav_point->nav_index,
				nav_point->screen_type);
		}
#ifdef HALO_CUSTOM_EDITION
		if (hud_nav_point_labels.holding)
			hud_nav_point_labels_draw(local_player_index);
#endif
	}

	game_engine_render_nav_points(local_player_index);
	HALO2({ extern void h3_hud_waypoints_players(short local_player_index); h3_hud_waypoints_players(local_player_index); /* port: a Halo 3 level's teammates' waypoints (h3_hud_waypoints.c) */ })
	/* port: MCC campaign markers have separate state (mcc_campaign.c). */
	{
		mcc_campaign_render(local_player_index);
	}

	return;
}

static void hud_update_nav_point_local_player(
	short local_player_index)
{
	long return_eip = get_return_eip();
	long stack_buffer[STACK_BUFFER_LENGTH];
	struct hud_nav_point_datum *nav_point;
	long unit_index;
	short nav_point_index;

	csmemset(stack_buffer, 0x62, sizeof(stack_buffer));

	unit_index = local_player_get_player_index(local_player_index)==NONE ?
		NONE :
		player_get(local_player_get_player_index(local_player_index))->unit_index;

	for (nav_point_index = 0;
		(nav_point = hud_nav_point_slot(local_player_index, nav_point_index))!=NULL;
		nav_point_index++)
	{
		if (nav_point->nav_index==NONE ||
			nav_point->reference_index==NONE ||
			nav_point->type==NONE)
		{
			nav_point->type = NONE;
			continue;
		}

		if (unit_index!=NONE)
		{
			long reference_object_index = NONE;
			real_point3d head_position;
			real_point3d position;

			unit_get_head_position(unit_index, &head_position);

			switch (nav_point->type)
			{
			case _hud_nav_point_type_flag:
				position = TAG_BLOCK_GET_ELEMENT(
					&global_scenario_get()->cutscene_flags,
					nav_point->reference_index,
					struct scenario_cutscene_flag)->position;
				break;

			case _hud_nav_point_type_object:
				{
					struct hud_nav_object_datum *object =
						hud_nav_object_try_and_get(nav_point->reference_index);

					reference_object_index = nav_point->reference_index;
					if (!object || TEST_FLAG(object->damage_flags, _object_dead_bit))
					{
						nav_point->type = NONE;
						nav_point->reference_index = NONE;
						nav_point->nav_index = NONE;
						continue;
					}

					{
						real radius;
						object_get_bounding_sphere(
							reference_object_index,
							&position,
							&radius);
					}
				}
				break;

			case _hud_nav_point_type_game_engine_flag:
				{
					real_point3d goal_position;
					position = *game_engine_get_goal_position(
						&goal_position,
						(short)nav_point->reference_index);
				}
				break;

			default:
				break;
			}

			position.z += nav_point->z_offset;
			nav_point->screen_type = hud_get_nav_point_render_type(
				local_player_index,
				&head_position,
				&position,
				reference_object_index);
		}
	}

	match_assert_stack_frame("c:\\halo\\SOURCE\\interface\\hud_nav_points.c", 496);

	return;
}

void hud_update_nav_points(
	void)
{
	short local_player_index = local_player_get_next(NONE);

	while (local_player_index!=NONE)
	{
		hud_update_nav_point_local_player(local_player_index);
		local_player_index = local_player_get_next(local_player_index);
	}

	return;
}
