/*
H2_CE_PAUSE_LISTS.C

(port) A Custom Edition Halo 1 map's pause menus, which the kit takes for
Halo 2 and Halo 3 modes' own, trimmed to what the game runs: BirchWood's
trims (moved from Halo 2's former cache_file_formats.c, f8265a563), read
through the kit reader's tags (h2_ce_map.h). Offsets: ui_widget_definition
(c20 agrees).
*/

#include "cseries.h"

#include "h2_ce_map.h"

#include <string.h>

enum
{
	TAG_BLOCK_COUNT_OFFSET = 0x00,
	TAG_REFERENCE_INDEX_OFFSET = 0x0c,
	TAG_INSTANCE_GROUP = 0x00,
	/* a widget's child widgets: each a reference to its widget, then its
	place (the vertical one at 0x36) */
	UI_WIDGET_DEFINITION_BYTES = 0x3ec,
	UI_WIDGET_CHILD_WIDGETS_OFFSET = 0x3e0,
	UI_WIDGET_CHILD_BYTES = 0x50,
	UI_WIDGET_CHILD_VERTICAL_OFFSET = 0x36,
};

#define WIDGET_GROUP ((uint32_t)'D' << 24 | (uint32_t)'e' << 16 | (uint32_t)'L' << 8 | (uint32_t)'a')

/* the multiplayer pause menu's list, and the Xbox's two items of it */
#define MULTIPLAYER_PAUSE_LIST_NAME "ui\\shell\\multiplayer_game\\pause_game\\mp_pause_list"
#define MULTIPLAYER_PAUSE_RESUME_NAME "resume_game_button"
#define MULTIPLAYER_PAUSE_QUIT_NAME "quit_netgame_button"
/* the campaign pause menu's list, and its SAVE LAST CHECKPOINT */
#define SOLO_PAUSE_LIST_NAME "ui\\shell\\solo_game\\pause_game\\pause_list"
#define SOLO_PAUSE_SAVE_CHECKPOINT_NAME "save_checkpoint_button"

/* whether a tag's name ends in `item` (the last part of its path) */
static int tag_name_item_is(
	char const *name,
	char const *item)
{
	char const *last = strrchr(name, '\\');

	return !strcmp(last ? last + 1 : name, item);
}

/* Halo PC's multiplayer pause menu has its game options and settings
between the Xbox's resume and quit, and they open screens of Halo PC's
functions (none here, widget_pc_functions_clear). The list keeps the Xbox's
two, moved to the middle of its box of rows. */
static void multiplayer_pause_list_convert(
	struct h2_ce_map_tags const *tags,
	uint8_t *widget,
	struct h2_ce_pause_list_report *report)
{
	uint8_t *block = widget + UI_WIDGET_CHILD_WIDGETS_OFFSET;
	uint32_t children_found;
	uint8_t *children = h2_ce_tags_block(tags, block, UI_WIDGET_CHILD_BYTES, &children_found);
	int32_t child_count = (int32_t)children_found;
	int16_t row;
	int32_t child_index;
	int32_t kept = 0;

	if (!children || child_count < 2)
	{
		return;
	}
	/* (the rows' spacing, from the first two) */
	row = (int16_t)((int16_t)h2_ce_u16(children + UI_WIDGET_CHILD_BYTES + UI_WIDGET_CHILD_VERTICAL_OFFSET) -
		(int16_t)h2_ce_u16(children + UI_WIDGET_CHILD_VERTICAL_OFFSET));
	for (child_index = 0; child_index < child_count; child_index++)
	{
		uint8_t *child = children + (uint32_t)child_index * UI_WIDGET_CHILD_BYTES;
		uint32_t handle = h2_ce_u32(child + TAG_REFERENCE_INDEX_OFFSET);
		char const *name = h2_ce_tags_name(tags, (int32_t)(handle & 0xFFFF));

		if (name && (tag_name_item_is(name, MULTIPLAYER_PAUSE_RESUME_NAME) || tag_name_item_is(name, MULTIPLAYER_PAUSE_QUIT_NAME)))
		{
			if (kept != child_index)
				memmove(children + (uint32_t)kept * UI_WIDGET_CHILD_BYTES, child, UI_WIDGET_CHILD_BYTES);
			kept++;
		}
	}
	if (kept == 0 || kept == child_count)
	{
		return;
	}
	for (child_index = 0; child_index < kept; child_index++)
	{
		h2_ce_put_u16(children + (uint32_t)child_index * UI_WIDGET_CHILD_BYTES + UI_WIDGET_CHILD_VERTICAL_OFFSET,
			(uint16_t)(row * (child_index + (child_count - kept) / 2)));
	}
	h2_ce_put_u32(block + TAG_BLOCK_COUNT_OFFSET, (uint32_t)kept);
	report->pause_menu_trimmed = 1;

	return;
}

/* Halo PC's campaign pause menu (RESUME GAME, SAVE LAST CHECKPOINT, LOAD
LAST CHECKPOINT, RESTART LEVEL, CHANGE SETTINGS, QUIT) saves the last
checkpoint with a function of Halo PC's own (none here: the row did
nothing). Its QUIT is the Xbox's save and quit (pause game return to main
menu), which saves the checkpoint (game_state_save_to_persistent_storage):
SAVE LAST CHECKPOINT is taken out, the rows under it moved up, and the
rows moved down half a row for each taken out, to stay in the middle of
their box (the owner, insider.19). */
static void solo_pause_list_convert(
	struct h2_ce_map_tags const *tags,
	uint8_t *widget,
	struct h2_ce_pause_list_report *report)
{
	uint8_t *block = widget + UI_WIDGET_CHILD_WIDGETS_OFFSET;
	uint32_t children_found;
	uint8_t *children = h2_ce_tags_block(tags, block, UI_WIDGET_CHILD_BYTES, &children_found);
	int32_t child_count = (int32_t)children_found;
	int16_t row;
	int16_t first;
	int32_t child_index;
	int32_t kept = 0;

	if (!children || child_count < 2)
	{
		return;
	}
	/* (the rows' spacing, from the first two, and the first's place) */
	first = (int16_t)h2_ce_u16(children + UI_WIDGET_CHILD_VERTICAL_OFFSET);
	row = (int16_t)((int16_t)h2_ce_u16(children + UI_WIDGET_CHILD_BYTES + UI_WIDGET_CHILD_VERTICAL_OFFSET) - first);
	for (child_index = 0; child_index < child_count; child_index++)
	{
		uint8_t *child = children + (uint32_t)child_index * UI_WIDGET_CHILD_BYTES;
		uint32_t handle = h2_ce_u32(child + TAG_REFERENCE_INDEX_OFFSET);
		char const *name = h2_ce_tags_name(tags, (int32_t)(handle & 0xFFFF));

		if (!name || !tag_name_item_is(name, SOLO_PAUSE_SAVE_CHECKPOINT_NAME))
		{
			if (kept != child_index)
				memmove(children + (uint32_t)kept * UI_WIDGET_CHILD_BYTES, child, UI_WIDGET_CHILD_BYTES);
			kept++;
		}
	}
	if (kept == 0 || kept == child_count)
	{
		return;
	}
	for (child_index = 0; child_index < kept; child_index++)
	{
		h2_ce_put_u16(children + (uint32_t)child_index * UI_WIDGET_CHILD_BYTES + UI_WIDGET_CHILD_VERTICAL_OFFSET,
			(uint16_t)(first + row * child_index + row * (child_count - kept) / 2));
	}
	h2_ce_put_u32(block + TAG_BLOCK_COUNT_OFFSET, (uint32_t)kept);
	report->solo_pause_save_removed = 1;

	return;
}

void h2_ce_pause_lists_trim(
	struct h2_ce_map_tags const *tags,
	struct h2_ce_pause_list_report *report)
{
	int32_t index;

	memset(report, 0, sizeof(*report));
	for (index = 0; index < tags->tag_count; index++)
	{
		unsigned char *instance = h2_ce_tags_instance(tags, index);
		unsigned char *widget;
		char const *name;

		if (!instance)
			return;
		if (h2_ce_u32(instance + TAG_INSTANCE_GROUP) != WIDGET_GROUP ||
			!(widget = h2_ce_tags_root(tags, index, UI_WIDGET_DEFINITION_BYTES)) || !(name = h2_ce_tags_name(tags, index)))
		{
			continue;
		}
		if (!strcmp(name, MULTIPLAYER_PAUSE_LIST_NAME))
			multiplayer_pause_list_convert(tags, widget, report);
		else if (!strcmp(name, SOLO_PAUSE_LIST_NAME))
			solo_pause_list_convert(tags, widget, report);
	}
}
