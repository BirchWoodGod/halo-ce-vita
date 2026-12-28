/*
MENU_MAP_SELECT.C

SELECT MAP, the multiplayer map picker, with its maps in sets (the Xbox's,
Custom Edition's, HaloMD's, Halo PC's, MCC's, each map pack's:
ui_map_list_set_count) and a map's details from its own file (map_facts.h).

In the Chupathingy menus it is drawn on the overlay, in place of the Xbox's
three cards: the title, the sets as tabs (LB and RB step through them, a
click picks one), the set's maps as a list, and the map chosen's details
beside it: its picture, its name, its set and tag, the players its own text
recommends, its spawn points, the vehicles it places (in the game type of
the game being set up, else in any), the game types its flags make room
for, its size and author, and whether every player needs it; with the
prompts Y=SEARCH, LB RB=SET, B=BACK and A=SELECT. The Xbox's screen of
widgets stays up under it and does the work, as the main menu's does
(menu_main.c): the row chosen is its list's, and A, B, Y, LB and RB go to it
(ui_widget.c: the search's keyboard, the set stepped to, the map chosen),
with the same checks. Up and down move the choice, left and right and the
triggers a page. The pointer picks a row, and a click on it is A; a click
on a tab opens its set, on a prompt presses its button; the wheel moves the
choice, a right click is B.

In the Xbox's menus the cards stay as the Xbox drew them, and the set's name
(with LB and RB beside it) and Y=SEARCH are drawn over them
(menu_map_select_xbox_render); a click on either does what its button does.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "input/input.h"
#include "interface/ui_widget.h"
#include "game/game_engine.h"
#include "networking/network_game_globals.h"
#include "networking/network_game_manager.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "../../../linux/src/guide_layout.h"
#include "../../../linux/src/map_facts.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_map_list.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

boolean ui_widget_port_screen_press(short button);
long ui_widget_port_active_screen_tag(void);
boolean ui_widget_port_map_select_up(void);
boolean ui_widget_port_error_due(void);
short ui_widget_port_map_select_count(void);
short ui_widget_port_map_select_chosen(void);
void ui_widget_port_map_select_choose(short row);
char const *ui_widget_port_map_select_search(void);
long ui_widget_port_map_select_picture_tag(void);
short ui_widget_port_map_select_sets(short *sets, short maximum);
boolean ui_widget_port_map_select_set_choose(short set);
boolean pc_menus_chupathingy(void);
boolean virtual_keyboard_active(void);
int config_boolean(char const *name);
unsigned long system_milliseconds(void);

enum
{
	SOUND_CURSOR = 1,

	MAXIMUM_SETS = 32,
	MAXIMUM_TARGETS = 48,
	/* (a map's details asked for again this often while they are read) */
	FACTS_POLL = 120,
};

/* the look (the menus' 640 by 480): the Chupathingy pages' title, band and
bar (menu_screens_page_frame), the tabs as GAME SETUP's editor has them,
the list on the left and the details on the right */
#define TABS_X 54.0f
#define TABS_Y 74.0f
#define TABS_RIGHT 586.0f
#define TAB_HEIGHT 22.0f
#define TAB_GAP 4.0f
#define TAB_TEXT 14.5f
#define TAB_PADDING 14.0f
#define TAB_MINIMUM 74.0f
/* (the smallest the tabs' words get when many sets don't fit) */
#define TAB_TEXT_SMALLEST 11.5f
#define TAB_KEY_GAP 8.0f
#define TAB_MARK_GAP 20.0f
#define TAB_RADIUS 5.0f
#define COLOR_TAB_TOP 0x0E2650D8
#define COLOR_TAB_BOTTOM 0x081834D8
#define COLOR_TAB_EDGE 0x2E8BFF70
#define COLOR_TAB_LIT_TOP 0x3F86E8FF
#define COLOR_TAB_LIT_BOTTOM 0x1C4FA8FF
#define COLOR_TAB_LIT_EDGE 0x9CCBFFFF
#define LIST_X 54.0f
#define LIST_Y 104.0f
#define LIST_WIDTH 250.0f
#define LIST_BOTTOM 398.0f
#define ROW_HEIGHT 21.0f
#define ROW_SPACING 23.0f
#define ROW_TEXT 15.5f
#define ROW_TAG_TEXT 11.0f
#define DETAIL_X 318.0f
#define DETAIL_RIGHT 586.0f
#define DETAIL_Y 104.0f
#define PICTURE_WIDTH 132.0f
#define PICTURE_HEIGHT 109.0f
/* (the maps' pictures: 140 by 116 at their bitmaps' top left, as the cards
and Online Games draw them) */
#define PICTURE_ART_WIDTH 140
#define PICTURE_ART_HEIGHT 116
#define NAME_TEXT 17.0f
#define SET_TEXT 11.5f
#define BLURB_TEXT 11.5f
#define FACT_TEXT 12.0f
#define FACT_LINE 15.0f
#define FACTS_Y 224.0f
#define FACT_LABEL_WIDTH 92.0f
#define PROMPT_Y 414.0f
#define PROMPT_HEIGHT 22.0f
#define PROMPT_TEXT 20.7f
/* (the "=" as near its button and its word as the pages of widgets have it) */
#define PROMPT_WORD_X 20.5f
#define PROMPT_EQUALS_KERN 4.0f
/* (a key cap's "=" as far from it as the pages of widgets have it: they
draw the cap to the right of its 20 wide place, the "=" 2 past it) */
#define PROMPT_KEY_CAP_GAP 2.5f

#define COLOR_TEXT 0x2896FFFF
#define COLOR_VALUE 0xCCCCCCFF
#define COLOR_LIT 0xFFFFFFFF
#define COLOR_DIM 0x8FA6C8FF
#define COLOR_ROW 0x0A1A3399
#define COLOR_ROW_LIT 0x16408CCC
#define COLOR_OUTLINE 0x2E8BFFFF

#define MAP_SELECT_SCREEN "ui\\shell\\main_menu\\multiplayer_type_select\\mp_map_select\\mp_map_select_screen"

/* a place the pointer can use: a row's, a tab's (its set) or a prompt's
(its button) */
struct target
{
	float x0, y0, x1, y1;
	short row;
	short set;
	short button;
};

/* the details of the map chosen, as read last */
struct details
{
	char map[64];
	char path[256];
	char author[64];
	boolean author_read;
	int state;
	unsigned long asked;
	struct map_facts facts;
};

static struct
{
	short pointer_x, pointer_y;
	short first;
	short target_count;
	struct target targets[MAXIMUM_TARGETS];
	/* (the list's scroll bar, as last drawn, for the mouse) */
	struct guide_scroll_bar bar;
	struct details details;
	/* (the Xbox's menus: their prompts' and set name's places) */
	short xbox_target_count;
	struct target xbox_targets[4];
} menu_map_select;

/* ---------- the map chosen's details */

static char const *const vehicle_names[MAP_FACTS_VEHICLE_KINDS][2] =
{
	{ "Warthog", "Warthogs" },
	{ "Rocket Warthog", "Rocket Warthogs" },
	{ "Ghost", "Ghosts" },
	{ "Scorpion", "Scorpions" },
	{ "Banshee", "Banshees" },
	{ "Turret", "Turrets" },
	{ "other", "others" },
};

static char const *const game_type_names[MAP_FACTS_GAME_TYPES] =
{
	"Slayer", "CTF", "King", "Oddball", "Race",
};

/* the details of the row's map, read again when it is another map (its
facts asked for while they are read, never waited for) */
static struct details const *details_of(
	short row)
{
	struct details *details = &menu_map_select.details;
	char **names = ui_map_list_names();
	char const *map = names && row >= 0 ? names[row] : NULL;

	if (!map)
		return NULL;
	if (strcmp(details->map, map))
	{
		memset(details, 0, sizeof(*details));
		snprintf(details->map, sizeof(details->map), "%s", map);
		if (!ui_map_list_row_path(row, details->path, sizeof(details->path)))
			details->path[0] = 0;
		details->state = MAP_FACTS_NONE;
		details->asked = 0;
		if (details->path[0])
		{
			details->state = map_facts_get(details->path, &details->facts);
			details->asked = system_milliseconds();
		}
	}
	else if (details->state == MAP_FACTS_LOADING && system_milliseconds() - details->asked >= FACTS_POLL)
	{
		details->state = map_facts_get(details->path, &details->facts);
		details->asked = system_milliseconds();
	}
	/* (a pack's map's author, from the library: its file's fingerprint,
	read once) */
	if (!details->author_read)
	{
		details->author_read = TRUE;
		ui_map_list_row_author(row, details->author, sizeof(details->author));
	}
	return details;
}

/* the game type of the game being set up (its lobby's), or NONE before
there is one */
static short game_type_now(
	void)
{
	struct network_game *game = network_game_get_game();

	if (!game)
		return NONE;
	switch (game->variant.game_engine_index)
	{
	case game_engine_slayer: return MAP_FACTS_SLAYER;
	case game_engine_ctf: return MAP_FACTS_CTF;
	case game_engine_king: return MAP_FACTS_KING;
	case game_engine_oddball: return MAP_FACTS_ODDBALL;
	case game_engine_race: return MAP_FACTS_RACE;
	default: return NONE;
	}
}

/* the players the map's own text recommends ("2-8 players": "2-8"); FALSE
when it says none */
static boolean players_recommended(
	char const *text,
	char *players,
	int size)
{
	char const *at;

	for (at = strstr(text, " players"); at; at = strstr(at + 1, " players"))
	{
		char const *start = at;

		while (start > text && ((start[-1] >= '0' && start[-1] <= '9') || start[-1] == '-'))
			start--;
		if (start < at && start[0] >= '0' && start[0] <= '9')
		{
			snprintf(players, (size_t)size, "%.*s", (int)(at - start), start);
			return TRUE;
		}
	}
	return FALSE;
}

/* the map's text without what the details show anyway (its players and
"Supports vehicles"): its tagline */
static void tagline(
	char const *text,
	char *line,
	int size)
{
	char const *end = strstr(text, "\r\n\r\n");
	int length = end ? (int)(end - text) : (int)strlen(text);
	int index, out = 0;

	for (index = 0; index < length && out < size - 1; index++)
	{
		char character = text[index];

		if (character == '\r')
			continue;
		if (character == '\n')
			character = ' ';
		/* (one space where a line broke after one) */
		if (character == ' ' && out && line[out - 1] == ' ')
			continue;
		line[out++] = character;
	}
	line[out] = 0;
	/* (a line that is only the players or the vehicles, or only says what
	the set's line says, "A HaloMD map": none) */
	if (strstr(line, " players") || strstr(line, "spawn points") || !strcmp(line, "Supports vehicles") ||
		(!strncmp(line, "A Halo", 6) && strlen(line) > 4 && !strcmp(line + strlen(line) - 4, " map")))
	{
		line[0] = 0;
	}
}

static void vehicles_text(
	int const *counts,
	char *text,
	int size)
{
	int kind, used = 0;

	text[0] = 0;
	for (kind = 0; kind < MAP_FACTS_VEHICLE_KINDS && used < size - 1; kind++)
	{
		if (counts[kind] > 0)
		{
			used += snprintf(text + used, (size_t)(size - used), "%s%d %s", used ? ", " : "", counts[kind],
				vehicle_names[kind][counts[kind] != 1]);
		}
	}
	if (!text[0])
		snprintf(text, (size_t)size, "%s", "None");
}

static void size_text(
	unsigned int bytes,
	char *text,
	int size)
{
	if (bytes >= 1024u * 1024u)
		snprintf(text, (size_t)size, "%.1f MB", (double)bytes / (1024.0 * 1024.0));
	else
		snprintf(text, (size_t)size, "%u KB", (bytes + 1023u) / 1024u);
}

/* ---------- drawing */

static void add_target(
	float x0,
	float y0,
	float x1,
	float y1,
	short row,
	short set,
	short button)
{
	struct target *target;

	if (menu_map_select.target_count >= MAXIMUM_TARGETS)
		return;
	target = &menu_map_select.targets[menu_map_select.target_count++];
	target->x0 = x0;
	target->y0 = y0;
	target->x1 = x1;
	target->y1 = y1;
	target->row = row;
	target->set = set;
	target->button = button;
}

/* text broken at its spaces into lines width wide, at most lines of them
(the last one's words that don't fit made smaller, never cut): the lines
drawn */
static short text_wrapped(
	int font,
	float size,
	float x,
	float y,
	float width,
	float line,
	short lines,
	unsigned int color,
	char const *text)
{
	short drawn = 0;

	while (*text && drawn < lines)
	{
		char piece[256];
		int length = 0, fits = 0;

		while (*text == ' ')
			text++;
		/* (as many words as fit; a word wider than the line alone) */
		for (;;)
		{
			int next = length;

			while (text[next] && text[next] != ' ')
				next++;
			snprintf(piece, sizeof(piece), "%.*s", next, text);
			if (fits && ui_overlay_text_width(font, size, piece) > width)
				break;
			fits = length = next;
			if (!text[next])
				break;
			length = next + 1;
		}
		if (drawn == lines - 1)
			fits = (int)strlen(text);
		snprintf(piece, sizeof(piece), "%.*s", fits, text);
		ui_overlay_text(font, drawn == lines - 1 ? menu_screens_fitted_size(font, size, width, piece) : size, x,
			y + drawn * line, UI_ALIGN_LEFT, color, piece);
		text += fits;
		drawn++;
	}
	return drawn;
}

/* the row's map's picture in the box, its shape kept: an Xbox map's frame
of the cards' bitmap, or the list's own (Halo PC's pictures; an MCC map has
the unknown level's) */
static void picture_render(
	short row,
	float x,
	float y,
	float width,
	float height)
{
	short frame = ui_map_list_picture_index(row);
	struct bitmap_data *bitmap;
	boolean drawn = FALSE;

	ui_overlay_rect(x, y, width, height, 4.0f, 0x0A1A33FF);
	/* (the map has none of its own: the site's, once had; the unknown
	level's picture until then, and if the site has none) */
	if (ui_map_list_site_picture(frame) != NONE)
	{
		unsigned char const *pixels;
		int art_width, art_height, serial;

		if (ui_map_list_site_picture_pixels(frame, &pixels, &art_width, &art_height, &serial))
		{
			float scale = MIN(width / (float)art_width, height / (float)art_height);
			float drawn_width = (float)art_width * scale, drawn_height = (float)art_height * scale;

			ui_overlay_picture(serial, pixels, art_width, art_height, x + (width - drawn_width) * 0.5f,
				y + (height - drawn_height) * 0.5f, drawn_width, drawn_height, 0xFFFFFFFF);
			ui_overlay_outline(x, y, width, height, 4.0f, 1.0f, 0x2E8BFF80);
			return;
		}
		frame = ui_map_list_unknown_picture();
	}
	if (ui_map_list_mcc_picture(frame) != NONE)
		frame = ui_map_list_unknown_picture();
	bitmap = ui_map_list_picture(frame);
	if (bitmap)
		drawn = menu_picture_bitmap(bitmap, frame, PICTURE_ART_WIDTH, PICTURE_ART_HEIGHT, x, y, width, height, 0xFFFFFFFF);
	if (!drawn)
	{
		long tag = ui_widget_port_map_select_picture_tag();
		char const *name = tag != NONE ? tag_get_name(tag) : NULL;
		short bitmap_width, bitmap_height;

		/* (the art at the frame's top left, as the cards show it) */
		if (name && menu_picture_size(name, frame, &bitmap_width, &bitmap_height) && bitmap_width > 0 && bitmap_height > 0)
		{
			menu_picture_part(name, frame, 0.0f, 0.0f, MIN(1.0f, (float)PICTURE_ART_WIDTH / bitmap_width),
				MIN(1.0f, (float)PICTURE_ART_HEIGHT / bitmap_height), x, y, width, height, 0xFFFFFFFF);
		}
	}
	ui_overlay_outline(x, y, width, height, 4.0f, 1.0f, 0x2E8BFF80);
}

/* whether the list is split screen's: its game's (CHANGE MAP in the lobby),
or the Split Screen menu's own before the game is made */
static boolean split_screen_list(
	void)
{
	long tag = ui_widget_port_active_screen_tag();
	char const *name = tag != NONE ? tag_get_name(tag) : NULL;

	if (network_game_is_splitscreen_local())
		return TRUE;
	return !global_network_game_server_get() && name && strstr(name, "\\split_screen\\");
}

/* a fact's row: its label, and its value wrapped to lines (at most two);
the next row's top */
static float fact_render(
	float y,
	char const *label,
	char const *value)
{
	float x = DETAIL_X + FACT_LABEL_WIDTH;
	short lines;

	ui_overlay_text(UI_FONT_MENU, FACT_TEXT, DETAIL_X, y, UI_ALIGN_LEFT, COLOR_TEXT, label);
	lines = text_wrapped(UI_FONT_MENU, FACT_TEXT, x, y, DETAIL_RIGHT - x, FACT_LINE, 2, COLOR_VALUE, value);
	return y + FACT_LINE * MAX(1, lines) + 3.0f;
}

static void details_render(
	short row)
{
	struct details const *details = details_of(row);
	char name[96], text[256], line[160], value[160], set_name[48] = "", tag[16];
	float x = DETAIL_X + PICTURE_WIDTH + 10.0f, y;
	short set = ui_map_list_row_set(row), game_type;
	struct map_facts const *facts;
	boolean read;

	if (!details)
		return;
	facts = &details->facts;
	read = details->state == MAP_FACTS_READY && facts->scenario_read;
	picture_render(row, DETAIL_X, DETAIL_Y, PICTURE_WIDTH, PICTURE_HEIGHT);
	/* (beside the picture: the name, the set and tag, the tagline) */
	ui_map_list_row_title(row, name, sizeof(name));
	y = DETAIL_Y + text_wrapped(UI_FONT_MENU, NAME_TEXT, x, DETAIL_Y, DETAIL_RIGHT - x, NAME_TEXT + 2.0f, 2, COLOR_LIT,
		name) * (NAME_TEXT + 2.0f) + 4.0f;
	if (set != NONE)
	{
		ui_map_list_set_names(set, set_name, sizeof(set_name), tag, sizeof(tag));
		if (tag[0])
			snprintf(line, sizeof(line), "%s  %s", tag, set_name);
		else
			snprintf(line, sizeof(line), "%s", set_name);
		y += text_wrapped(UI_FONT_MENU, SET_TEXT, x, y, DETAIL_RIGHT - x, SET_TEXT + 3.0f, 2, COLOR_TEXT, line) *
			(SET_TEXT + 3.0f) + 6.0f;
	}
	ui_map_list_row_description(row, text, sizeof(text));
	tagline(text, line, sizeof(line));
	/* (a pack's map's text is its pack's name, which its set's line has) */
	if (set != NONE && !strcmp(line, set_name))
		line[0] = 0;
	if (line[0] && y < DETAIL_Y + PICTURE_HEIGHT - BLURB_TEXT)
	{
		text_wrapped(UI_FONT_MENU, BLURB_TEXT, x, y, DETAIL_RIGHT - x, BLURB_TEXT + 3.0f,
			(short)MAX(1, (DETAIL_Y + PICTURE_HEIGHT - y) / (BLURB_TEXT + 3.0f)), COLOR_VALUE, line);
	}
	/* (under it, the facts: only those known, none as a placeholder) */
	y = FACTS_Y;
	if (set == UI_MAP_LIST_SET_CAMPAIGN)
	{
		fact_render(y, "MODE", "Co-op");
		return;
	}
	if (players_recommended(text, value, sizeof(value)))
		y = fact_render(y, "PLAYERS", value);
	if (read && facts->spawns > 0)
	{
		snprintf(value, sizeof(value), "%d", facts->spawns);
		y = fact_render(y, "SPAWNS", value);
	}
	if (read)
	{
		game_type = game_type_now();
		vehicles_text(game_type != NONE ? facts->vehicles[game_type] : facts->vehicles_any, value, sizeof(value));
		y = fact_render(y, "VEHICLES", value);
	}
	if (read)
	{
		short type;
		int used = 0;

		value[0] = 0;
		for (type = 0; type < MAP_FACTS_GAME_TYPES; type++)
		{
			if (facts->game_types & (1u << type))
				used += snprintf(value + used, sizeof(value) - (size_t)used, "%s%s", used ? ", " : "", game_type_names[type]);
		}
		y = fact_render(y, "GAME TYPES", value);
	}
	if (details->author[0])
		y = fact_render(y, "AUTHOR", details->author);
	if (details->state == MAP_FACTS_READY && facts->file_size)
	{
		size_text(facts->file_size, value, sizeof(value));
		y = fact_render(y, "SIZE", value);
	}
	/* (whether the players who join need the file: the Xbox's maps and
	Halo PC's own every player has; a Custom Edition map the host shares,
	network.map_share, goes to them. Nobody joins a split screen game: no
	line there) */
	if (split_screen_list())
		return;
	if (ui_map_list_row_stock(row))
		snprintf(value, sizeof(value), "%s", "Not needed");
	else if (strstr(details->map, "@ce") && !strchr(details->map, '\\') && config_boolean("network.map_share"))
		snprintf(value, sizeof(value), "%s", "Sent by you");
	else
		snprintf(value, sizeof(value), "%s", "Every player needs it");
	fact_render(y, "DOWNLOAD", value);
}

/* the sets as tabs, LB and RB right beside the first and last, the row of
them in the middle of the band; the set shown lit. Every tab is as tall as
the others. Too many to fit at their size: their words a little smaller,
then as many whole tabs as fit around the one shown, with a mark on the side
that has more; never one cut. With a search, what it looks for. */
static float tab_width(
	char const *name,
	float size,
	float padding)
{
	return MAX(TAB_MINIMUM * size / TAB_TEXT, ui_overlay_text_width(UI_FONT_MENU, size, name) + padding * 2.0f);
}

static void tabs_render(
	void)
{
	short sets[MAXIMUM_SETS], count = ui_widget_port_map_select_sets(sets, MAXIMUM_SETS);
	short viewed = ui_map_list_set_viewed(), index, chosen, first, last;
	char const *search = ui_widget_port_map_select_search();
	float widths[MAXIMUM_SETS], size = TAB_TEXT, padding = TAB_PADDING, room, total, x, left_gap, right_gap, shown_room;
	float left_key = ui_overlay_button_width(UI_BUTTON_LEFT_SHOULDER, UI_PROMPT_BUTTON_SIZE);
	float right_key = ui_overlay_button_width(UI_BUTTON_RIGHT_SHOULDER, UI_PROMPT_BUTTON_SIZE);
	char names[MAXIMUM_SETS][48], tag[16];
	unsigned int key_color = count > 1 ? 0xFFFFFFFF : 0xFFFFFF60;

	if (search[0])
	{
		char line[96];

		snprintf(line, sizeof(line), "SEARCH: %s", search);
		ui_overlay_text(UI_FONT_MENU, menu_screens_fitted_size(UI_FONT_MENU, TAB_TEXT, TABS_RIGHT - TABS_X, line), TABS_X,
			TABS_Y + 3.0f, UI_ALIGN_LEFT, COLOR_LIT, line);
		return;
	}
	if (!count)
		return;
	for (index = 0; index < count; index++)
	{
		char *character;

		ui_map_list_set_names(sets[index], names[index], sizeof(names[index]), tag, sizeof(tag));
		for (character = names[index]; *character; character++)
		{
			if (*character >= 'a' && *character <= 'z')
				*character = (char)(*character - 'a' + 'A');
		}
	}
	/* (the room between the bumpers at their widest; the tabs' words made
	smaller, to a point, when all of them don't fit) */
	room = TABS_RIGHT - TABS_X - left_key - right_key - TAB_KEY_GAP * 2.0f;
	for (;;)
	{
		for (total = 0.0f, index = 0; index < count; index++)
		{
			widths[index] = tab_width(names[index], size, padding);
			total += widths[index] + (index ? TAB_GAP : 0.0f);
		}
		if (total <= room || size <= TAB_TEXT_SMALLEST)
			break;
		size = MAX(TAB_TEXT_SMALLEST, size - 0.5f);
		padding = TAB_PADDING * size / TAB_TEXT;
	}
	/* (still too many: the whole tabs that fit, the one shown among them) */
	for (chosen = 0; chosen < count && sets[chosen] != viewed; chosen++)
		;
	if (chosen == count)
		chosen = 0;
	first = 0;
	/* (room for the marks of the tabs not shown, when some aren't) */
	shown_room = room - (total > room ? (TAB_MARK_GAP - TAB_KEY_GAP) * 2.0f : 0.0f);
	for (;;)
	{

		for (total = 0.0f, last = first; last < count && total + widths[last] <= shown_room; last++)
			total += widths[last] + TAB_GAP;
		total -= TAB_GAP;
		if (chosen < last || first == chosen)
			break;
		first++;
	}
	/* (the bumpers right beside the tabs, all of it in the band's middle; a
	side with more tabs than shown has room for its mark) */
	left_gap = first > 0 ? TAB_MARK_GAP : TAB_KEY_GAP;
	right_gap = last < count ? TAB_MARK_GAP : TAB_KEY_GAP;
	x = TABS_X + (TABS_RIGHT - TABS_X - (left_key + left_gap + total + right_gap + right_key)) * 0.5f;
	ui_overlay_button(UI_BUTTON_LEFT_SHOULDER, UI_PROMPT_BUTTON_SIZE, x, TABS_Y + (TAB_HEIGHT - UI_PROMPT_BUTTON_SIZE) * 0.5f,
		key_color);
	add_target(x - 2.0f, TABS_Y, x + left_key + 2.0f, TABS_Y + TAB_HEIGHT, NONE, NONE, _gamepad_analog_button_white);
	if (first > 0)
	{
		ui_overlay_text(UI_FONT_MENU, TAB_TEXT, x + left_key + left_gap * 0.5f, TABS_Y + (TAB_HEIGHT - TAB_TEXT) * 0.5f,
			UI_ALIGN_CENTER, COLOR_TEXT, "<");
	}
	x += left_key + left_gap;
	for (index = first; index < last; index++)
	{
		boolean lit = index == chosen;

		/* (each tab drawn alike, lit or not, so that all are as tall and
		on one line) */
		if (lit)
		{
			ui_overlay_gradient(x, TABS_Y, widths[index], TAB_HEIGHT, TAB_RADIUS, COLOR_TAB_LIT_TOP, COLOR_TAB_LIT_BOTTOM);
			ui_overlay_outline(x, TABS_Y, widths[index], TAB_HEIGHT, TAB_RADIUS, 1.0f, COLOR_TAB_LIT_EDGE);
		}
		else
		{
			ui_overlay_gradient(x, TABS_Y, widths[index], TAB_HEIGHT, TAB_RADIUS, COLOR_TAB_TOP, COLOR_TAB_BOTTOM);
			ui_overlay_outline(x, TABS_Y, widths[index], TAB_HEIGHT, TAB_RADIUS, 1.0f, COLOR_TAB_EDGE);
			add_target(x, TABS_Y, x + widths[index], TABS_Y + TAB_HEIGHT, NONE, sets[index], NONE);
		}
		ui_overlay_text(UI_FONT_MENU, size, x + widths[index] * 0.5f, TABS_Y + (TAB_HEIGHT - size) * 0.5f, UI_ALIGN_CENTER,
			lit ? COLOR_LIT : COLOR_DIM, names[index]);
		x += widths[index] + (index + 1 < last ? TAB_GAP : 0.0f);
	}
	if (last < count)
	{
		ui_overlay_text(UI_FONT_MENU, TAB_TEXT, x + right_gap * 0.5f, TABS_Y + (TAB_HEIGHT - TAB_TEXT) * 0.5f,
			UI_ALIGN_CENTER, COLOR_TEXT, ">");
	}
	x += right_gap;
	ui_overlay_button(UI_BUTTON_RIGHT_SHOULDER, UI_PROMPT_BUTTON_SIZE, x, TABS_Y + (TAB_HEIGHT - UI_PROMPT_BUTTON_SIZE) * 0.5f,
		key_color);
	add_target(x - 2.0f, TABS_Y, x + right_key + 2.0f, TABS_Y + TAB_HEIGHT, NONE, NONE, _gamepad_analog_button_black);
}

static short rows_shown(
	void)
{
	return (short)((LIST_BOTTOM - LIST_Y + (ROW_SPACING - ROW_HEIGHT)) / ROW_SPACING);
}

static void list_render(
	short chosen,
	short count)
{
	short shown = rows_shown(), row;
	boolean searching = ui_widget_port_map_select_search()[0] != 0;

	if (chosen < menu_map_select.first)
		menu_map_select.first = chosen;
	else if (chosen >= menu_map_select.first + shown)
		menu_map_select.first = (short)(chosen - shown + 1);
	menu_map_select.first = (short)MAX(0, MIN(menu_map_select.first, MAX(0, count - shown)));
	for (row = menu_map_select.first; row < count && row < menu_map_select.first + shown; row++)
	{
		float y = LIST_Y + (row - menu_map_select.first) * ROW_SPACING;
		boolean lit = row == chosen;
		char name[96], set_name[48], tag[16];
		float tag_width = 0.0f;
		short set = ui_map_list_row_set(row);

		ui_overlay_rect(LIST_X, y, LIST_WIDTH, ROW_HEIGHT, ROW_HEIGHT * 0.5f, lit ? COLOR_ROW_LIT : COLOR_ROW);
		if (lit)
		{
			menu_screens_focus_plasma(LIST_X, y, LIST_X + LIST_WIDTH, y + ROW_HEIGHT);
			ui_overlay_outline(LIST_X, y, LIST_WIDTH, ROW_HEIGHT, ROW_HEIGHT * 0.5f, 1.5f, COLOR_OUTLINE);
		}
		/* (a search's rows come from every set: each with its tag) */
		if (searching && set != NONE)
		{
			ui_map_list_set_names(set, set_name, sizeof(set_name), tag, sizeof(tag));
			if (tag[0])
			{
				tag_width = ui_overlay_text_width(UI_FONT_MENU, ROW_TAG_TEXT, tag) + 8.0f;
				ui_overlay_text(UI_FONT_MENU, ROW_TAG_TEXT, LIST_X + LIST_WIDTH - 10.0f, y + 4.5f, UI_ALIGN_RIGHT, COLOR_DIM,
					tag);
			}
		}
		ui_map_list_row_title(row, name, sizeof(name));
		ui_overlay_text(UI_FONT_MENU, menu_screens_fitted_size(UI_FONT_MENU, ROW_TEXT, LIST_WIDTH - 24.0f - tag_width, name),
			LIST_X + 12.0f, y + 2.0f, UI_ALIGN_LEFT, lit ? COLOR_LIT : COLOR_TEXT, name);
		add_target(LIST_X, y, LIST_X + LIST_WIDTH, y + ROW_HEIGHT, row, NONE, NONE);
	}
	/* (more rows than fit: where the window is, as a thin bar the mouse
	drags, or clicks above or below its thumb for a page) */
	menu_map_select.bar.track.x = LIST_X + LIST_WIDTH + 4.0f;
	menu_map_select.bar.track.y = LIST_Y;
	menu_map_select.bar.track.width = 3.0f;
	menu_map_select.bar.track.height = shown * ROW_SPACING - (ROW_SPACING - ROW_HEIGHT);
	menu_map_select.bar.count = count;
	menu_map_select.bar.shown = shown;
	if (guide_layout_scroll_thumb(menu_map_select.bar.track, count, shown, menu_map_select.first, 12.0f,
		&menu_map_select.bar.thumb))
	{
		struct guide_rect const *track = &menu_map_select.bar.track, *thumb = &menu_map_select.bar.thumb;
		/* (under the pointer or dragged: wider and brighter) */
		float wide = menu_map_select.bar.hover ? 2.0f : 0.0f;

		ui_overlay_rect(track->x, track->y, track->width, track->height, 1.5f, 0x2E8BFF30);
		ui_overlay_rect(thumb->x - wide * 0.5f, thumb->y, thumb->width + wide, thumb->height, 1.5f + wide * 0.5f,
			menu_map_select.bar.hover ? 0x6FB4FFFF : 0x2E8BFFC0);
	}
}

/* a prompt as GAME SETUP's: the button's glyph from x (a key cap as wide
as its key), "=WORD" after it; its width (measure: nothing drawn) */
static float prompt_render(
	int glyph,
	short button,
	float x,
	char const *word,
	boolean measure)
{
	float width = ui_overlay_button_width(glyph, UI_PROMPT_BUTTON_SIZE);
	float right = x + width, equals = ui_overlay_text_width(UI_FONT_MENU, PROMPT_TEXT, "=") - PROMPT_EQUALS_KERN;
	float gap = PROMPT_WORD_X - 20.0f + (ui_overlay_keyboard() ? PROMPT_KEY_CAP_GAP : 0.0f);

	if (word)
		right += gap + equals + ui_overlay_text_width(UI_FONT_MENU, PROMPT_TEXT, word);
	if (measure)
		return right - x;
	ui_overlay_button(glyph, UI_PROMPT_BUTTON_SIZE, x, PROMPT_Y + (PROMPT_HEIGHT - UI_PROMPT_BUTTON_SIZE) * 0.5f, 0xFFFFFFFF);
	if (word)
	{
		float at = x + width + gap;

		ui_overlay_text(UI_FONT_MENU, PROMPT_TEXT, at, PROMPT_Y + 0.5f, UI_ALIGN_LEFT, COLOR_TEXT, "=");
		ui_overlay_text(UI_FONT_MENU, PROMPT_TEXT, at + equals, PROMPT_Y + 0.5f, UI_ALIGN_LEFT, COLOR_TEXT, word);
	}
	add_target(x - 2.0f, PROMPT_Y - 2.0f, right + 2.0f, PROMPT_Y + PROMPT_HEIGHT + 2.0f, NONE, NONE, button);
	return right - x;
}

/* Y=SEARCH and LB RB=SET from the left, B=BACK and A=SELECT to the right
(a wide key cap moves the words, never over the next prompt) */
static void prompts_render(
	boolean sets)
{
	float x = 47.0f, right = 593.0f;

	x += prompt_render(UI_BUTTON_Y, _gamepad_analog_button_y, x, "SEARCH", FALSE) + 18.0f;
	if (sets)
	{
		x += prompt_render(UI_BUTTON_LEFT_SHOULDER, _gamepad_analog_button_white, x, NULL, FALSE) + 3.0f;
		prompt_render(UI_BUTTON_RIGHT_SHOULDER, _gamepad_analog_button_black, x, "SET", FALSE);
	}
	right -= prompt_render(UI_BUTTON_A, _gamepad_analog_button_a, 0.0f, "SELECT", TRUE);
	prompt_render(UI_BUTTON_A, _gamepad_analog_button_a, right, "SELECT", FALSE);
	right -= 18.0f + prompt_render(UI_BUTTON_B, _gamepad_analog_button_b, 0.0f, "BACK", TRUE);
	prompt_render(UI_BUTTON_B, _gamepad_analog_button_b, right, "BACK", FALSE);
}

static void map_select_render(
	void)
{
	short count = ui_widget_port_map_select_count(), chosen = ui_widget_port_map_select_chosen();
	short sets[MAXIMUM_SETS];
	boolean offered = ui_widget_port_map_select_sets(sets, MAXIMUM_SETS) > 1;

	menu_map_select.target_count = 0;
	/* (no bar until the list draws one) */
	menu_map_select.bar.thumb.height = 0.0f;
	/* (the search's keyboard is a page of its own, over this one) */
	if (virtual_keyboard_active())
		return;
	menu_screens_page_frame("SELECT MAP");
	tabs_render();
	if (count > 0 && chosen >= 0 && chosen < count)
	{
		list_render(chosen, count);
		details_render(chosen);
	}
	prompts_render(offered);
}

/* ---------- the screen */

boolean menu_map_select_should_open(
	void)
{
	return ui_widget_port_map_select_up() && !virtual_keyboard_active() && !ui_widget_port_error_due();
}

static void map_select_open(
	void)
{
	menu_map_select.pointer_x = menu_map_select.pointer_y = 0;
	menu_map_select.target_count = 0;
	menu_map_select.first = 0;
	memset(&menu_map_select.bar, 0, sizeof(menu_map_select.bar));
	menu_map_select.details.map[0] = 0;
}

static void choose(
	short row)
{
	short count = ui_widget_port_map_select_count();

	if (count <= 0)
		return;
	row = (short)PIN(row, 0, count - 1);
	if (row != ui_widget_port_map_select_chosen())
	{
		ui_widget_port_map_select_choose(row);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
}

static void map_select_press(
	short button)
{
	short count = ui_widget_port_map_select_count(), chosen = ui_widget_port_map_select_chosen();
	short page = (short)(rows_shown() - 1);

	switch (button)
	{
	/* (up and down a row, around the ends as the cards go) */
	case _gamepad_binary_button_dpad_up:
		if (count > 1)
		{
			ui_widget_port_map_select_choose((short)((chosen + count - 1) % count));
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
		break;
	case _gamepad_binary_button_dpad_down:
		if (count > 1)
		{
			ui_widget_port_map_select_choose((short)((chosen + 1) % count));
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
		break;
	/* (a page) */
	case _gamepad_binary_button_dpad_left:
	case _gamepad_analog_button_left_trigger:
		choose((short)(chosen - page));
		break;
	case _gamepad_binary_button_dpad_right:
	case _gamepad_analog_button_right_trigger:
		choose((short)(chosen + page));
		break;
	/* (the rest as the screen of widgets has them: the map chosen, back,
	the search's keyboard, the sets) */
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
	case _gamepad_analog_button_b:
	case _gamepad_analog_button_y:
	case _gamepad_analog_button_white:
	case _gamepad_analog_button_black:
		ui_widget_port_screen_press(button);
		break;
	default:
		break;
	}
}

/* each frame before the input: gone once Select Map isn't the screen up
(the map chosen, back, the search's keyboard over it) */
static boolean map_select_process(
	void)
{
	/* (or an error's dialog is due, a map that can't be played: the screen
	of widgets takes the frame to open it) */
	if (!menu_map_select_should_open() || ui_widget_port_error_due())
	{
		menu_screens_close();
		return TRUE;
	}
	return FALSE;
}

static struct target const *target_at(
	struct target const *targets,
	short count,
	short x,
	short y)
{
	short index;

	for (index = 0; index < count; index++)
	{
		if (x >= targets[index].x0 && x < targets[index].x1 && y >= targets[index].y0 && y < targets[index].y1)
			return &targets[index];
	}
	return NULL;
}

/* the list's scroll bar under the mouse: a press on its thumb drags it, one
above or below it pages (guide_layout_scroll_bar_pointer). The map chosen
stays among the rows shown: the nearest one, when the window moves off it.
TRUE when the press was the bar's, or the thumb is being dragged */
static boolean bar_pointer(
	struct halo_ui_pointer const *pointer)
{
	int taken = 0, scroll;

	if (pointer->touch)
	{
		menu_map_select.bar.hover = menu_map_select.bar.dragging = 0;
		return FALSE;
	}
	scroll = guide_layout_scroll_bar_pointer(&menu_map_select.bar, menu_map_select.first, pointer->x, pointer->y,
		pointer->left_down, pointer->left_clicks > 0, pointer->click_x, pointer->click_y, &taken);
	if (scroll >= 0)
	{
		short chosen = ui_widget_port_map_select_chosen();
		short last = (short)(scroll + menu_map_select.bar.shown - 1);

		menu_map_select.first = (short)scroll;
		if (chosen < scroll)
			ui_widget_port_map_select_choose((short)scroll);
		else if (chosen > last)
			ui_widget_port_map_select_choose(last);
	}
	return taken || menu_map_select.bar.dragging;
}

static void map_select_pointer(
	struct halo_ui_pointer const *pointer)
{
	struct target const *target;

	/* (the bar's press or drag: not the rows' hover or click under it) */
	if (bar_pointer(pointer))
	{
		menu_map_select.pointer_x = pointer->x;
		menu_map_select.pointer_y = pointer->y;
		return;
	}
	if (pointer->right_clicks)
	{
		map_select_press(_gamepad_analog_button_b);
		return;
	}
	if (pointer->wheel_steps)
		map_select_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	if (pointer->moved && !pointer->touch &&
		(pointer->x != menu_map_select.pointer_x || pointer->y != menu_map_select.pointer_y))
	{
		menu_map_select.pointer_x = pointer->x;
		menu_map_select.pointer_y = pointer->y;
		target = target_at(menu_map_select.targets, menu_map_select.target_count, pointer->x, pointer->y);
		if (target && target->row != NONE)
			choose(target->row);
	}
	if (!pointer->left_clicks ||
		!(target = target_at(menu_map_select.targets, menu_map_select.target_count, pointer->click_x, pointer->click_y)))
	{
		return;
	}
	if (target->set != NONE)
	{
		if (ui_widget_port_map_select_set_choose(target->set))
			ui_play_audio_feedback_sound(SOUND_CURSOR);
	}
	else if (target->button != NONE)
		map_select_press(target->button);
	/* (a row: chosen, and a click on it is A) */
	else if (target->row != NONE)
	{
		ui_widget_port_map_select_choose(target->row);
		map_select_press(_gamepad_analog_button_a);
	}
}

struct menu_screen_class const menu_map_select_screen =
{
	MAP_SELECT_SCREEN,
	"map_select",
	FALSE,
	map_select_open,
	map_select_press,
	map_select_pointer,
	map_select_render,
	NULL,
	map_select_process,
};

/* ---------- the Xbox's menus: the set's name and Y=SEARCH over the cards */

/* the place of the Xbox's footer's prompts (the cards' screen's, in the
menus' 640 by 480): Y=SEARCH under the first card, apart from its B=BACK
and A=SELECT at the right */
#define XBOX_PROMPT_Y 414.0f
#define XBOX_SEARCH_LEFT 75.0f
#define XBOX_SET_RIGHT 586.0f
#define XBOX_SET_Y 46.0f
#define XBOX_TEXT 18.0f
#define XBOX_SET_TEXT 15.0f
#define XBOX_FONT "ui\\large_ui"

static boolean xbox_extras_shown(
	void)
{
	return !pc_menus_chupathingy() && ui_overlay_available() && !menu_screens_active() && !virtual_keyboard_active() &&
		ui_widget_port_map_select_up();
}

static void xbox_target(
	float x0,
	float y0,
	float x1,
	float y1,
	short button)
{
	struct target *target;

	if (menu_map_select.xbox_target_count >= (short)NUMBEROF(menu_map_select.xbox_targets))
		return;
	target = &menu_map_select.xbox_targets[menu_map_select.xbox_target_count++];
	target->x0 = x0;
	target->y0 = y0;
	target->x1 = x1;
	target->y1 = y1;
	target->row = NONE;
	target->set = NONE;
	target->button = button;
}

void menu_map_select_xbox_render(
	void)
{
	short sets[MAXIMUM_SETS], count;
	char const *search;
	char line[96], set_name[48], tag[16];
	float width, x;

	menu_map_select.xbox_target_count = 0;
	if (!xbox_extras_shown())
		return;
	count = ui_widget_port_map_select_sets(sets, MAXIMUM_SETS);
	search = ui_widget_port_map_select_search();
	/* (the set's name at the title's right, LB and RB around it; a search's
	words in its place) */
	if (search[0])
		snprintf(line, sizeof(line), "SEARCH: %s", search);
	else if (count)
	{
		char *character;

		ui_map_list_set_names(ui_map_list_set_viewed(), set_name, sizeof(set_name), tag, sizeof(tag));
		snprintf(line, sizeof(line), "%s", set_name);
		for (character = line; *character; character++)
		{
			if (*character >= 'a' && *character <= 'z')
				*character = (char)(*character - 'a' + 'A');
		}
	}
	else
		line[0] = 0;
	if (line[0])
	{
		float right = XBOX_SET_RIGHT, left;
		float button_width = ui_overlay_button_width(UI_BUTTON_RIGHT_SHOULDER, UI_PROMPT_BUTTON_SIZE);

		if (count > 1 && !search[0])
		{
			right -= button_width;
			ui_overlay_button(UI_BUTTON_RIGHT_SHOULDER, UI_PROMPT_BUTTON_SIZE, right, XBOX_SET_Y, 0xFFFFFFFF);
			xbox_target(right - 2.0f, XBOX_SET_Y - 2.0f, XBOX_SET_RIGHT + 2.0f, XBOX_SET_Y + UI_PROMPT_BUTTON_SIZE + 2.0f,
				_gamepad_analog_button_black);
			right -= 8.0f;
		}
		width = menu_text_width(XBOX_FONT, line);
		if (width <= 0.0f)
			width = ui_overlay_text_width(UI_FONT_MENU, XBOX_SET_TEXT, line);
		/* (its right edge a little short of RB's: its glyphs' shadows reach
		past their cells) */
		right -= 4.0f;
		left = right - width;
		if (!menu_text(XBOX_FONT, right - 400.0f, XBOX_SET_Y - 1.0f, right, XBOX_SET_Y + 24.0f, 1, FALSE, COLOR_TEXT, line))
			ui_overlay_text(UI_FONT_MENU, XBOX_SET_TEXT, right, XBOX_SET_Y, UI_ALIGN_RIGHT, COLOR_TEXT, line);
		if (count > 1 && !search[0])
		{
			x = left - 8.0f - ui_overlay_button_width(UI_BUTTON_LEFT_SHOULDER, UI_PROMPT_BUTTON_SIZE);
			ui_overlay_button(UI_BUTTON_LEFT_SHOULDER, UI_PROMPT_BUTTON_SIZE, x, XBOX_SET_Y, 0xFFFFFFFF);
			xbox_target(x - 2.0f, XBOX_SET_Y - 2.0f, left - 4.0f, XBOX_SET_Y + UI_PROMPT_BUTTON_SIZE + 2.0f,
				_gamepad_analog_button_white);
		}
	}
	/* (Y=SEARCH in the footer, left of B=BACK, as the Xbox's prompts are
	drawn) */
	{
		char const *word = "=SEARCH";
		float word_width = menu_text_width(XBOX_FONT, word);
		float glyph = ui_overlay_button_width(UI_BUTTON_Y, UI_PROMPT_BUTTON_SIZE);
		float left;

		if (word_width <= 0.0f)
			word_width = ui_overlay_text_width(UI_FONT_MENU, XBOX_TEXT, word);
		left = XBOX_SEARCH_LEFT;
		ui_overlay_button(UI_BUTTON_Y, UI_PROMPT_BUTTON_SIZE, left, XBOX_PROMPT_Y + 2.0f, 0xFFFFFFFF);
		if (!menu_text(XBOX_FONT, left + glyph + 3.0f, XBOX_PROMPT_Y, left + glyph + 3.0f + word_width + 12.0f,
			XBOX_PROMPT_Y + 25.0f, 0, FALSE, COLOR_TEXT, word))
		{
			ui_overlay_text(UI_FONT_MENU, XBOX_TEXT, left + glyph + 3.0f, XBOX_PROMPT_Y, UI_ALIGN_LEFT, COLOR_TEXT, word);
		}
		xbox_target(left - 2.0f, XBOX_PROMPT_Y - 2.0f, left + glyph + 3.0f + word_width + 2.0f, XBOX_PROMPT_Y + 24.0f,
			_gamepad_analog_button_y);
	}
}

boolean menu_map_select_xbox_pointer(
	struct halo_ui_pointer const *pointer)
{
	struct target const *target;

	if (!pointer->left_clicks || !xbox_extras_shown() ||
		!(target = target_at(menu_map_select.xbox_targets, menu_map_select.xbox_target_count, pointer->click_x,
			pointer->click_y)))
	{
		return FALSE;
	}
	ui_widget_port_screen_press(target->button);
	return TRUE;
}

#endif
