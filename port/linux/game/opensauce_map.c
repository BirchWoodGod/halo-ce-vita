/*
OPENSAUCE_MAP.C

OpenSauce's maps, in a module of their own (opensauce.h). OpenSauce (by
Kornner Studios) builds Custom Edition caches with a header of its own in
the stock header's padding at 0x70, and tags of its own groups; this is what
the game makes of them, and only for a map that has the header:

- the header is read as the map loads (opensauce_map_opened);
- its tags are checked against OpenSauce's layout rather than Halo PC's
  (tag_schema_opensauce.c, cache_files.c), so OpenSauce's groups are walked
  and checked like any other, not passed over;
- its project_yellow tag (the scenario's first reference, which OpenSauce
  takes from the scenario's unused one) and project_yellow_globals are read:
  the gravity scale is honored, as OpenSauce honors it, and the scripted
  widget lists are kept for the scripts (opensauce_map_scripted_widget); the
  rest is logged, once a map, with what is and is not supported yet.

Whether a map's header may be read at all (its memory upgrades need the
larger tag window) is still SPV3 mode's call (spv3_mode.c). A map without
the header is never touched here.

Formats from OpenSauce's source (GPL-3.0-or-later), read as facts:
cache_files_structures_yelo.hpp, project_yellow_scenario_definitions.hpp,
project_yellow_global_definitions.hpp, GameState.cpp for what of
project_yellow it honors at run time (the gravity scale, when it is above
0 and not 1), and UIWidgets.cpp for how a scripted widget is found (by name,
the scenario's list before the globals', one with a definition). No code of
it is here.
*/

#ifdef HALO_CUSTOM_EDITION

#include "cseries.h"
#include "errors.h"
#include "ce_map_checks.h"
#include "opensauce.h"
#include "opensauce_scripts.h"
#include "opensauce_postprocess.h"
#include "opensauce_transforms.h"
#include "opensauce_bsp_sets.h"
#include "opensauce_shader_extensions.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "scenario/scenario.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "content_bytes.h"
#include "content_map_header.h"
#include "map_kind.h"

/* ---------- constants */

enum
{
	OPENSAUCE_VERSION_OFFSET = 0x04,
	OPENSAUCE_FLAGS_OFFSET = 0x06,
	OPENSAUCE_TAG_VERSIONS_OFFSET = 0x08,
	OPENSAUCE_UPGRADE_AMOUNT_OFFSET = 0x0C,
	OPENSAUCE_MOD_NAME_OFFSET = 0x40,

	/* project_yellow's and project_yellow_globals' fields read here
	(tag_schema_opensauce.c's structures, checked by then) */
	YELO_VERSION_OFFSET = 0x00,
	YELO_GLOBALS_OFFSET = 0x04,
	YELO_GAME_GLOBALS_OFFSET = 0x14,
	YELO_SCRIPTED_WIDGETS_OFFSET = 0x68,
	YELO_GRAVITY_SCALE_OFFSET = 0x84,
	YELO_PLAYER_SPEED_SCALE_OFFSET = 0x88,
	YELO_NETWORKING_FLAGS_OFFSET = 0xA0,
	YELO_GAMEPLAY_FLAGS_OFFSET = 0xB8,
	/* its gameplay flags': prohibit multi-team vehicles */
	_yelo_gameplay_prohibit_multiteam_vehicles_bit = 0,
	YELO_SIZE = 0x138,
	GELO_FLAGS_OFFSET = 0x02,
	/* its flags (project_yellow_globals_flags): the HUD's three hidden
	when zoomed, the stun jumping penalty, and grenade chain reactions in
	multiplayer, which OpenSauce's own code leaves undone (a TODO there),
	so here too */
	_gelo_hide_health_when_zoomed_bit = 0,
	_gelo_hide_shield_when_zoomed_bit,
	_gelo_hide_motion_sensor_when_zoomed_bit,
	_gelo_stun_jumping_penalty_bit,
	_gelo_grenade_chain_reactions_in_multiplayer_bit,
	GELO_SCRIPTED_WIDGETS_OFFSET = 0x98,
	GELO_PLAYER_UNITS_OFFSET = 0xA4,
	GELO_SCRIPTING_OFFSET = 0xC4,
	GELO_SIZE = 0x120,
	/* a scripted widget (struct opensauce_scripted_widget): its name, then
	its ui_widget_definition's reference */
	SCRIPTED_WIDGET_NAME_SIZE = 32,
	SCRIPTED_WIDGET_DEFINITION_OFFSET = 0x20,
	SCRIPTED_WIDGET_SIZE = 0x4C,
	/* a ui_widget_definition's root (ui_widget.c checks its size) */
	UI_WIDGET_DEFINITION_SIZE = 0x3EC,
	SCRIPTING_FUNCTIONS_OFFSET = 0x00,
	SCRIPTING_GLOBALS_OFFSET = 0x0C,
};

/* the game's gravity (physics.c), and OpenSauce's range for its scale */
#define OPENSAUCE_GRAVITY_SCALE_MAXIMUM 2.0f

/* ---------- structures */

/* a Custom Edition tag instance (cache_files.c's) */
struct opensauce_tag_instance
{
	unsigned long group_tag;
	unsigned long parent_group_tags[2];
	unsigned long tag_index;
	unsigned long name;
	unsigned long address;
	unsigned long indexed;
	unsigned long pad;
};

typedef char verify_opensauce_tag_instance_size[sizeof(struct opensauce_tag_instance) == 0x20 ? 1 : -1];

/* ---------- globals */

extern real global_gravity;

static struct
{
	boolean active;
	struct opensauce_header header;
	char map_name[64];
	/* the gravity as it was, put back when the map unloads. It is the
	physics' global, not the game state's, as OpenSauce keeps it
	(GameState.cpp resets it at each map; its physics globals are the
	engine's): a checkpoint's revert leaves it as the scripts last set it */
	boolean gravity_changed;
	real gravity_before;
	/* (camouflage past 1 said once a map) */
	boolean camouflage_logged;
	/* Halo PC's master, music and effects gains, as the map's scripts set
	them (opensauce_map_set_sound_gain), on any map: 1 until they do */
	real sound_gains[NUMBER_OF_OPENSAUCE_SOUND_GAINS];
	boolean sound_gains_set;
	/* the loaded map's tags, project_yellow and project_yellow_globals,
	for the scripted widgets (opensauce_map_scripted_widget): NULL until
	its tags are checked, and again once it unloads */
	struct opensauce_tag_instance const *tag_instances;
	long tag_count;
	byte const *yelo_root;
	byte const *gelo_root;
	/* how many tags of each group OpenSauce's game reads none of the map
	has (opensauce_map_held_groups): held as they are */
	long held_counts[NUMBER_OF_OPENSAUCE_HELD_GROUPS];
} opensauce_globals;

/* OpenSauce's groups its game reads none of: its tools' alone (their
definitions are in shared/Halo1/CheApe, and nothing in Halo1_CE takes them;
gelc's not even there). A map may carry them; they are left as they are,
counted, and said once a map */
static struct
{
	unsigned long group_tag;
	char const *name;
} const opensauce_map_held_groups[NUMBER_OF_OPENSAUCE_HELD_GROUPS] =
{
	{ 'gelc', "project_yellow_globals_cv" },
	{ 'eqhi', "equipment_hud_interface" },
	{ 'unic', "multilingual_unicode_string_list" },
	{ 'sily', "text_value_pair_definition" },
	{ 'sidy', "string_id_yelo" },
};

static char const *const opensauce_flag_names[NUMBER_OF_OPENSAUCE_HEADER_FLAGS] =
{
	"uses_memory_upgrades",
	"uses_mod_data_files",
	"is_protected",
	"uses_game_state_upgrades",
	"has_compression_params",
};

/* ---------- private code */

static void opensauce_log(
	char const *format,
	...)
{
	char text[512];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	error(_error_silent, "OpenSauce map %s: %s", opensauce_globals.map_name, text);
}

/* the instance of a tag handle, if it is one of a tag of group whose root
is size bytes in the tags */
static struct opensauce_tag_instance const *opensauce_tag_get(
	struct opensauce_tag_instance const *instances,
	long tag_count,
	unsigned long tag_index,
	unsigned long group_tag,
	unsigned long size)
{
	unsigned long index = tag_index & 0xFFFF;
	struct opensauce_tag_instance const *instance;

	if (tag_index == 0xFFFFFFFFUL || index >= (unsigned long)tag_count)
		return NULL;
	instance = &instances[index];
	/* (its root all within the loaded map's tags, ce_map_checks.c's
	ce_loaded_pointer: on every build, its tags checked or not, and on a 64
	MB console, whose tag cache's last megabyte is no memory) */
	if (instance->tag_index != tag_index || instance->group_tag != group_tag ||
		!ce_loaded_pointer(instance->address, size))
	{
		return NULL;
	}
	return instance;
}

/* a tag reference's handle (struct tag_reference: its index at 0x0C) */
static unsigned long opensauce_reference_index(
	byte const *root,
	long offset)
{
	return content_u32(root + offset + 0x0C);
}

/* a tag block's count (struct tag_block: its count first) */
static long opensauce_block_count(
	byte const *root,
	long offset)
{
	return (long)content_u32(root + offset);
}

/* the map's project_yellow_globals' flags (0 for none) */
static word opensauce_gelo_flags(
	void)
{
	word flags = 0;

	if (opensauce_globals.active && opensauce_globals.gelo_root)
		memcpy(&flags, opensauce_globals.gelo_root + GELO_FLAGS_OFFSET, sizeof(flags));
	return flags;
}

static void opensauce_gravity_restore(
	void)
{
	if (opensauce_globals.gravity_changed)
	{
		global_gravity = opensauce_globals.gravity_before;
		opensauce_globals.gravity_changed = FALSE;
	}
}

/* the game's own gravity (physics.c's), whatever a map set it to */
#define OPENSAUCE_STOCK_GRAVITY 0.0035651792f

/* ---------- public code */

boolean opensauce_header_read(
	void const *cache_header,
	struct opensauce_header *header)
{
	byte const *yelo = (byte const *)cache_header + OPENSAUCE_HEADER_OFFSET;
	unsigned short flags;

	if (!content_map_has_opensauce(cache_header))
		return FALSE;
	if (header)
	{
		memset(header, 0, sizeof(*header));
		memcpy(&header->version, yelo + OPENSAUCE_VERSION_OFFSET, sizeof(header->version));
		memcpy(&flags, yelo + OPENSAUCE_FLAGS_OFFSET, sizeof(flags));
		header->flags = flags;
		header->project_yellow_version = yelo[OPENSAUCE_TAG_VERSIONS_OFFSET];
		header->project_yellow_globals_version = yelo[OPENSAUCE_TAG_VERSIONS_OFFSET + 1];
		memcpy(&header->memory_upgrade_amount, yelo + OPENSAUCE_UPGRADE_AMOUNT_OFFSET,
			sizeof(header->memory_upgrade_amount));
		memcpy(header->mod_name, yelo + OPENSAUCE_MOD_NAME_OFFSET, sizeof(header->mod_name) - 1);
		header->mod_name[sizeof(header->mod_name) - 1] = 0;
	}
	return TRUE;
}

char const *opensauce_header_flag_name(
	short bit)
{
	return bit >= 0 && bit < NUMBER_OF_OPENSAUCE_HEADER_FLAGS ? opensauce_flag_names[bit] : "(unknown)";
}

void opensauce_map_opened(
	void const *cache_header,
	char const *map_name)
{
	opensauce_gravity_restore();
	/* (whether it is OpenSauce's is the map's kind, decided as it opened:
	map_kind.c, which leaves it Custom Edition's in a build without the tag
	validator, a console's) */
	opensauce_globals.active = map_kind_is(MAP_KIND_OPENSAUCE) &&
		opensauce_header_read(cache_header, &opensauce_globals.header);
	snprintf(opensauce_globals.map_name, sizeof(opensauce_globals.map_name), "%s", map_name ? map_name : "");
	if (opensauce_globals.active)
	{
		opensauce_log("OpenSauce header v%d, flags 0x%04x, memory upgrade %.2f, tag versions %u/%u, mod name '%s': "
			"its tags are checked against OpenSauce's layout", (int)opensauce_globals.header.version,
			(unsigned int)opensauce_globals.header.flags, (double)opensauce_globals.header.memory_upgrade_amount,
			(unsigned int)opensauce_globals.header.project_yellow_version,
			(unsigned int)opensauce_globals.header.project_yellow_globals_version, opensauce_globals.header.mod_name);
	}
}

boolean opensauce_map_active(
	void)
{
	return map_kind_is(MAP_KIND_OPENSAUCE);
}

struct opensauce_header const *opensauce_map_header(
	void)
{
	return opensauce_globals.active ? &opensauce_globals.header : NULL;
}

void opensauce_map_tags_loaded(
	void *tag_instances,
	long tag_count,
	unsigned long scenario_tag_index)
{
	struct opensauce_tag_instance const *instances = tag_instances;
	struct opensauce_tag_instance const *scenario, *yelo, *gelo;
	byte const *yelo_root, *gelo_root;
	real gravity_scale, player_speed_scale;

	if (!opensauce_globals.active || !instances || tag_count <= 0)
		return;
	/* (the groups OpenSauce's game reads none of: held, and said) */
	{
		long tag, held;

		memset(opensauce_globals.held_counts, 0, sizeof(opensauce_globals.held_counts));
		for (tag = 0; tag < tag_count; tag++)
		{
			for (held = 0; held < NUMBER_OF_OPENSAUCE_HELD_GROUPS; held++)
			{
				if (instances[tag].group_tag == opensauce_map_held_groups[held].group_tag)
					opensauce_globals.held_counts[held]++;
			}
		}
		for (held = 0; held < NUMBER_OF_OPENSAUCE_HELD_GROUPS; held++)
		{
			if (opensauce_globals.held_counts[held])
			{
				opensauce_log("%ld %s tag%s: held as %s (OpenSauce's game reads none of it either)",
					opensauce_globals.held_counts[held], opensauce_map_held_groups[held].name,
					opensauce_globals.held_counts[held] == 1 ? "" : "s",
					opensauce_globals.held_counts[held] == 1 ? "it is" : "they are");
			}
		}
	}
	/* (its post-processing tags: opensauce_postprocess.c) */
	opensauce_postprocess_tags_loaded(tag_instances, tag_count);
	/* (its scripts' runtime values: opensauce_scripts.c) */
	opensauce_scripts_map_loaded();
#ifdef OPENSAUCE_TRANSFORMS
	/* (its actor variant transforms: opensauce_transforms.c) */
	opensauce_transforms_tags_loaded(tag_instances, tag_count);
#endif
#ifdef OPENSAUCE_BSP_SETS
	/* (its BSPs' lightmap and sky sets: opensauce_bsp_sets.c) */
	opensauce_bsp_sets_tags_loaded(tag_instances, tag_count, scenario_tag_index);
#endif
#ifdef OPENSAUCE_SHADER_EXTENSIONS
	/* (its model shaders' extensions: opensauce_shader_extensions.c) */
	opensauce_shader_extensions_tags_loaded(tag_instances, tag_count);
#endif
	/* (the scenario's first reference, its unused structure bsp's, is
	OpenSauce's project_yellow: not in the scenario's schema, so checked
	here) */
	scenario = opensauce_tag_get(instances, tag_count, scenario_tag_index, 'scnr', 0x10);
	yelo = scenario ? opensauce_tag_get(instances, tag_count,
		opensauce_reference_index(xbox_pointer(scenario->address), 0), 'yelo', YELO_SIZE) : NULL;
	if (!yelo)
	{
		opensauce_log("no project_yellow tag: nothing of OpenSauce's settings to read");
		return;
	}
	yelo_root = xbox_pointer(yelo->address);
	opensauce_globals.tag_instances = instances;
	opensauce_globals.tag_count = tag_count;
	opensauce_globals.yelo_root = yelo_root;
	memcpy(&gravity_scale, yelo_root + YELO_GRAVITY_SCALE_OFFSET, sizeof(gravity_scale));
	memcpy(&player_speed_scale, yelo_root + YELO_PLAYER_SPEED_SCALE_OFFSET, sizeof(player_speed_scale));
	/* (the gameplay flags' one, prohibit multi-team vehicles, is this game's
	rule whatever the map asks: a player never boards a vehicle an enemy is
	in, units.c's unit_can_enter_seat. The networking flags have none
	OpenSauce defines, and the player speed scale only its tools check) */
	opensauce_log("project_yellow v%d: %ld scripted widgets, gameplay flags 0x%lx%s, networking flags 0x%lx%s, "
		"game globals override %s (built into the map by OpenSauce's tools), player speed scale %.3f%s",
		(int)*(short const *)(yelo_root + YELO_VERSION_OFFSET),
		opensauce_block_count(yelo_root, YELO_SCRIPTED_WIDGETS_OFFSET),
		(unsigned long)content_u32(yelo_root + YELO_GAMEPLAY_FLAGS_OFFSET),
		TEST_FLAG(content_u32(yelo_root + YELO_GAMEPLAY_FLAGS_OFFSET), _yelo_gameplay_prohibit_multiteam_vehicles_bit) ?
			" (prohibit multi-team vehicles: always so here)" : "",
		(unsigned long)content_u32(yelo_root + YELO_NETWORKING_FLAGS_OFFSET),
		content_u32(yelo_root + YELO_NETWORKING_FLAGS_OFFSET) ? " (none OpenSauce defines: nothing to do)" : "",
		opensauce_reference_index(yelo_root, YELO_GAME_GLOBALS_OFFSET) != 0xFFFFFFFFUL ? "set" : "none",
		(double)player_speed_scale,
		player_speed_scale != 1.0f ? " (OpenSauce's game reads none at run time: its tools check it, so neither does "
		"this one)" : "");

	/* the gravity scale, as OpenSauce honors it: above 0 and not 1, up to
	its tag's 2 */
	if (gravity_scale > 0.0f && gravity_scale != 1.0f && gravity_scale <= OPENSAUCE_GRAVITY_SCALE_MAXIMUM)
	{
		opensauce_globals.gravity_before = global_gravity;
		opensauce_globals.gravity_changed = TRUE;
		global_gravity *= gravity_scale;
		opensauce_log("gravity scaled by %.3f, as its project_yellow asks", (double)gravity_scale);
	}
	else if (gravity_scale != 1.0f && gravity_scale != 0.0f)
		opensauce_log("gravity scale %.3f is outside OpenSauce's (0, 2]: gravity left as it is", (double)gravity_scale);

	gelo = opensauce_tag_get(instances, tag_count, opensauce_reference_index(yelo_root, YELO_GLOBALS_OFFSET), 'gelo',
		GELO_SIZE);
	if (gelo)
	{
		long scripting_count;

		gelo_root = xbox_pointer(gelo->address);
		opensauce_globals.gelo_root = gelo_root;
		scripting_count = opensauce_block_count(gelo_root, GELO_SCRIPTING_OFFSET);
		opensauce_log("project_yellow_globals: flags 0x%04x (the HUD hidden when zoomed and the stun jumping "
			"penalty honored; grenade chain reactions in multiplayer left undone, as OpenSauce leaves them), "
			"%ld scripted widgets, %ld multiplayer player units (not used), %s OpenSauce script definitions "
			"(scripts resolve by name)",
			(unsigned int)opensauce_gelo_flags(),
			opensauce_block_count(gelo_root, GELO_SCRIPTED_WIDGETS_OFFSET),
			opensauce_block_count(gelo_root, GELO_PLAYER_UNITS_OFFSET),
			scripting_count > 0 ? "has" : "no");
	}
}

void opensauce_map_set_gravity_scale(
	float scale)
{
	if (!opensauce_globals.active)
		return;
	if (!opensauce_globals.gravity_changed)
	{
		opensauce_globals.gravity_before = global_gravity;
		opensauce_globals.gravity_changed = TRUE;
	}
	global_gravity = OPENSAUCE_STOCK_GRAVITY * scale;
	opensauce_log("gravity scaled by %.3f by its scripts (physics_set_gravity)", (double)scale);
}

long opensauce_map_hud_hidden_when_zoomed(
	short local_player_index)
{
	word flags = opensauce_gelo_flags();
	long hidden = 0;

	if (!(flags & (FLAG(_gelo_hide_health_when_zoomed_bit) | FLAG(_gelo_hide_shield_when_zoomed_bit) |
		FLAG(_gelo_hide_motion_sensor_when_zoomed_bit))))
	{
		return 0;
	}
	/* (zoomed: any zoom level, as OpenSauce reads the player's) */
	if (local_player_index == NONE || player_control_get_zoom_level(local_player_index) < 0)
		return 0;
	SET_FLAG(hidden, _opensauce_hud_hidden_health_bit, TEST_FLAG(flags, _gelo_hide_health_when_zoomed_bit));
	SET_FLAG(hidden, _opensauce_hud_hidden_shield_bit, TEST_FLAG(flags, _gelo_hide_shield_when_zoomed_bit));
	SET_FLAG(hidden, _opensauce_hud_hidden_motion_sensor_bit,
		TEST_FLAG(flags, _gelo_hide_motion_sensor_when_zoomed_bit));
	return hidden;
}

boolean opensauce_map_stun_jumping_penalty(
	void)
{
	return TEST_FLAG(opensauce_gelo_flags(), _gelo_stun_jumping_penalty_bit) != 0;
}

float opensauce_map_drawn_camouflage(
	float amount)
{
	if (!opensauce_globals.active || (amount >= 0.0f && amount <= 1.0f))
		return amount;
	if (!opensauce_globals.camouflage_logged)
	{
		opensauce_globals.camouflage_logged = TRUE;
		opensauce_log("a unit's active camouflage is %.2f, past 1 (its scripts set it so): drawn fully on, the unit "
			"keeping its value as it fades", (double)amount);
	}
	return amount < 0.0f ? 0.0f : 1.0f;
}

/* the widget of that name in a scripted widget list (a tag block of them at
offset in root): its definition's tag index, or NONE */
static long opensauce_scripted_widget_in(
	byte const *root,
	long offset,
	char const *name)
{
	long count, index;
	byte const *elements;

	if (!root)
		return NONE;
	count = opensauce_block_count(root, offset);
	/* (the block's elements all within the map's tags, as a tag's root) */
	elements = count > 0 && count < 0x10000 ?
		ce_loaded_pointer(content_u32(root + offset + 4), (unsigned long)count * SCRIPTED_WIDGET_SIZE) : NULL;
	if (!elements)
		return NONE;
	for (index = 0; index < count; index++)
	{
		byte const *widget = elements + index * SCRIPTED_WIDGET_SIZE;
		unsigned long tag_index;

		if (strncmp((char const *)widget, name, SCRIPTED_WIDGET_NAME_SIZE) != 0)
			continue;
		tag_index = opensauce_reference_index(widget, SCRIPTED_WIDGET_DEFINITION_OFFSET);
		if (opensauce_tag_get(opensauce_globals.tag_instances, opensauce_globals.tag_count, tag_index, 'DeLa',
			UI_WIDGET_DEFINITION_SIZE))
		{
			return (long)tag_index;
		}
	}
	return NONE;
}

long opensauce_map_scripted_widget(
	char const *name)
{
	long tag_index;

	if (!opensauce_globals.active || !opensauce_globals.tag_instances || !name || !name[0])
		return NONE;
	/* (the scenario's list first, then the globals', as OpenSauce looks) */
	tag_index = opensauce_scripted_widget_in(opensauce_globals.yelo_root, YELO_SCRIPTED_WIDGETS_OFFSET, name);
	if (tag_index == NONE)
		tag_index = opensauce_scripted_widget_in(opensauce_globals.gelo_root, GELO_SCRIPTED_WIDGETS_OFFSET, name);
	return tag_index;
}

boolean opensauce_map_tag_is_group(
	long tag_index,
	unsigned long group_tag)
{
	if (!opensauce_globals.active || !opensauce_globals.tag_instances || tag_index == NONE)
		return FALSE;
	return opensauce_tag_get(opensauce_globals.tag_instances, opensauce_globals.tag_count,
		(unsigned long)tag_index, group_tag, 4) != NULL;
}

unsigned long opensauce_map_gameplay_flags(
	void)
{
	if (!opensauce_globals.active || !opensauce_globals.yelo_root)
		return 0;
	return content_u32(opensauce_globals.yelo_root + YELO_GAMEPLAY_FLAGS_OFFSET);
}

long opensauce_map_held_tag_count(
	unsigned long group_tag)
{
	long held;

	if (!opensauce_globals.active)
		return 0;
	for (held = 0; held < NUMBER_OF_OPENSAUCE_HELD_GROUPS; held++)
	{
		if (opensauce_map_held_groups[held].group_tag == group_tag)
			return opensauce_globals.held_counts[held];
	}
	return 0;
}

boolean opensauce_map_four_grenades(
	void)
{
	struct game_globals *globals;

	if (!opensauce_globals.active || !opensauce_globals.tag_instances)
		return FALSE;
	globals = scenario_get_game_globals();
	return globals && globals->grenades.count > 2;
}

void opensauce_map_set_sound_gain(
	short gain_index,
	float gain)
{
	static char const *const names[NUMBER_OF_OPENSAUCE_SOUND_GAINS] = { "master", "music", "effects" };
	short index;

	if (gain_index < 0 || gain_index >= NUMBER_OF_OPENSAUCE_SOUND_GAINS)
		return;
	/* (Halo PC's range: 0 to 1, and anything else of it NaN taken as 1) */
	if (!(gain >= 0.0f))
		gain = gain < 0.0f ? 0.0f : 1.0f;
	if (gain > 1.0f)
		gain = 1.0f;
	if (!opensauce_globals.sound_gains_set)
	{
		for (index = 0; index < NUMBER_OF_OPENSAUCE_SOUND_GAINS; index++)
			opensauce_globals.sound_gains[index] = 1.0f;
		opensauce_globals.sound_gains_set = TRUE;
	}
	if (opensauce_globals.sound_gains[gain_index] != gain)
		error(_error_silent, "this map's scripts: %s gain %.2f (sound_set_%s_gain)", names[gain_index], (double)gain,
			names[gain_index]);
	opensauce_globals.sound_gains[gain_index] = gain;
}

float opensauce_map_script_sound_gain(
	short gain_index)
{
	if (gain_index < 0 || gain_index >= NUMBER_OF_OPENSAUCE_SOUND_GAINS || !opensauce_globals.sound_gains_set)
		return 1.0f;
	return opensauce_globals.sound_gains[gain_index];
}

float opensauce_map_sound_gain(
	boolean music)
{
	return opensauce_map_script_sound_gain(_opensauce_sound_gain_master) *
		opensauce_map_script_sound_gain(music ? _opensauce_sound_gain_music : _opensauce_sound_gain_effects);
}

void opensauce_map_unloaded(
	void)
{
	opensauce_globals.sound_gains_set = FALSE;
	opensauce_gravity_restore();
	opensauce_globals.tag_instances = NULL;
	opensauce_globals.tag_count = 0;
	opensauce_globals.yelo_root = NULL;
	opensauce_globals.gelo_root = NULL;
	if (opensauce_globals.active)
	{
		opensauce_scripts_map_unloaded();
		opensauce_postprocess_map_unloaded();
#ifdef OPENSAUCE_TRANSFORMS
		opensauce_transforms_map_unloaded();
#endif
#ifdef OPENSAUCE_BSP_SETS
		opensauce_bsp_sets_map_unloaded();
#endif
#ifdef OPENSAUCE_SHADER_EXTENSIONS
		opensauce_shader_extensions_map_unloaded();
#endif
	}
	opensauce_globals.active = FALSE;
	opensauce_globals.camouflage_logged = FALSE;
	memset(opensauce_globals.held_counts, 0, sizeof(opensauce_globals.held_counts));
}

#endif

/* ---------- its hooks in the map code (map_kind.h), and its menus' scripts

On every build, whether or not it reads OpenSauce maps: the map code asks
these hooks (map_kind.c, map_families.c, map_packs.c, ce_map_checks.c,
ce_resources.c) rather than OpenSauce by name, and what a build without
OpenSauce's maps says of them (opensauce_maps.h's, opensauce_survey.h's and
opensauce_mod_sets.h's calls, fixed there) is the same as before. */

#include "cseries.h"
#include "halo_map_packs.h"
#include "map_kind.h"
#include "opensauce.h"
#include "opensauce_maps.h"
#include "opensauce_mod_sets.h"
#include "opensauce_survey.h"
#include "spv3_mode.h"

#include <string.h>

#ifdef HALO_CUSTOM_EDITION
#ifndef HALO_CONSOLE_NO_TAG_VALIDATE
/* whether a verified Halo PC cache's header has OpenSauce's: a build
without the tag validator, a console's, can't check a map's tags against
OpenSauce's layout, and plays its OpenSauce maps as Custom Edition maps */
static boolean opensauce_map_kind_header_is(
	void const *cache_header)
{
	return opensauce_header_read(cache_header, NULL);
}
#endif

/* a Custom Edition map's checks start (ce_map_checks.c): the tag cache's
size is this map's while it is checked, and no mod data set is asked for
until its header names one */
static void opensauce_map_kind_check_started(
	char const *map_name)
{
	opensauce_maps_check_started();
	opensauce_mod_set_check_started(map_name);
}

/* whether what the map's OpenSauce header asks for can be met: a mod data
set's name, for the stock resource maps' check (opensauce_mod_sets.c), and
the memory upgrades, read with the larger tag window, and nothing else
(opensauce_maps.c) */
static boolean opensauce_map_kind_header_accepts(
	char const *map_name,
	void const *header,
	unsigned long size,
	unsigned short flags)
{
	if ((flags & (1 << _opensauce_header_uses_mod_data_files_bit)) &&
		!opensauce_mod_set_header((unsigned char const *)header, size))
	{
		return FALSE;
	}
	return opensauce_maps_accepts_header(map_name, flags);
}

/* whether a map whose OpenSauce header asks for flags may load in the
session played now (opensauce_maps_online_rule) */
static short opensauce_map_kind_online_rule(
	char const *map_name,
	unsigned short flags,
	boolean multiplayer)
{
	struct opensauce_maps_session session;

	opensauce_maps_session_now(&session);
	switch (opensauce_maps_online_rule(map_name, flags, multiplayer, &session))
	{
	case _opensauce_online_allowed:
		return _map_kind_online_allowed;
	case _opensauce_online_wait:
		return _map_kind_online_wait;
	case _opensauce_online_needs_host_file:
		return _map_kind_online_needs_host_file;
	default:
		return _map_kind_online_refused;
	}
}

/* the checks end: the tag cache's size is the map loaded's again, and the
map's mod data set its own if it passed */
static void opensauce_map_kind_check_done(
	boolean passed)
{
	opensauce_maps_check_done();
	opensauce_mod_set_check_done(passed);
}

static void opensauce_map_kind_checked(
	char const *map_name,
	char const *refusal)
{
	opensauce_survey_checked(map_name, refusal);
}

static unsigned long opensauce_map_kind_tag_cache_size(
	unsigned long size)
{
	return opensauce_maps_tag_cache_size(size);
}

static char const *opensauce_map_kind_stock_resource_set(
	void)
{
	return opensauce_mod_set_stock();
}

static void opensauce_map_kind_resource_miss(
	char const *kind,
	char const *tag_name)
{
	opensauce_survey_note_resource_miss(kind, tag_name);
}
#endif

void opensauce_map_register(
	void)
{
	static struct map_kind_mode mode;

	mode.kind = MAP_KIND_OPENSAUCE;
#ifdef HALO_CUSTOM_EDITION
#ifndef HALO_CONSOLE_NO_TAG_VALIDATE
	mode.header_is = opensauce_map_kind_header_is;
#endif
#ifdef OPENSAUCE_MAPS
	/* (with an OpenSauce mod's menus, its maps and resource maps first:
	maps_<pack>; and any OpenSauce map's, maps_os, after Custom Edition's
	own places, its campaigns listed too) */
	mode.map_path_first = opensauce_maps_pack_map_path;
	mode.map_path_last = opensauce_maps_folder_map_path;
	mode.campaign_folder = OPENSAUCE_MAPS_FOLDER;
	mode.resource_path = opensauce_maps_pack_resource;
	mode.header_local_only = opensauce_maps_header_local_only;
	mode.pack_present = opensauce_maps_pack_present;
#endif
	mode.tag_cache_size = opensauce_map_kind_tag_cache_size;
	mode.check_started = opensauce_map_kind_check_started;
	mode.header_accepts = opensauce_map_kind_header_accepts;
	mode.online_rule = opensauce_map_kind_online_rule;
	mode.check_done = opensauce_map_kind_check_done;
	mode.checked = opensauce_map_kind_checked;
#ifdef OPENSAUCE_SURVEY
	mode.survey_tags_limit = OPENSAUCE_TAG_CACHE_SIZE;
	mode.survey_wanted = opensauce_survey_wanted;
	mode.survey = opensauce_survey_map;
#endif
	mode.stock_resource_set = opensauce_map_kind_stock_resource_set;
	mode.resource_miss = opensauce_map_kind_resource_miss;
#endif
	map_kind_mode_register(&mode);
}

short opensauce_maps_menus_level_rule(
	char const *map_name)
{
	if (!map_name || strcmp(map_name, "ui"))
		return _opensauce_menus_may_not_change_level;
	/* (the known pack's fingerprinted ui.map is the menus played only when
	no OpenSauce mod's ui.yelo is: opensauce_maps.c) */
	if (map_pack_menus_known() && !opensauce_maps_pack())
		return _opensauce_menus_known_pack;
	if (spv3_mode_own_ui_open(map_name))
		return _opensauce_menus_spv3;
	return _opensauce_menus_may_not_change_level;
}
