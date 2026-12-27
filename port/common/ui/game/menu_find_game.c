/*
MENU_FIND_GAME.C

FIND GAME, the Multiplayer menu's row under ONLINE GAMES (ui_widget.c), in
both menu sets: matchmaking's search on a screen of the overlay
(menu_screens.c), the same search as the Delta Guide's PARTY. The Guide
does the work (guide.c's guide_match_*): the playlists the site lists, A
on one searches it, CANCEL stops it, and a game found is joined as it is
from PARTY (the screen goes for the join's). B goes back to the
Multiplayer menu; a search goes on without the screen, and the row opens
it again.

The playlists show with how many search each, or why one can't be
searched (Party too big, Missing maps). While a search is on, its lines
are PARTY's (SEARCHING, the playlist and the time, who's searching), with
CANCEL for the party's leader. When it can't search (no playlists heard,
or a party member's copy, whose leader searches) the row's description
says why in a line, and A on it plays the error sound.

A FIND GAME link (halo://find/<playlist>, the site's Play page: browser.c
holds it, from the command line, a second copy, or macOS's open event)
opens the screen once the menus are up, with that playlist chosen; only
the player's A searches it. One the site doesn't list (or this copy can't
play, or that doesn't read) opens it with a short line saying so. The
playlists are waited for a few seconds first, as a copy started for the
link hears them after its menus come up.

The Chupathingy menus draw it as their pages are drawn (the gradient with
its band and bar, the title, NETWORK SETUP's rows, the prompts in the
bar); the Xbox menus as their question box, over the
Multiplayer menu. The pointer picks a row, a click is A, a right click B.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "input/input.h"
#include "interface/ui_widget.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"
#include "../../../linux/game/guide.h"

#include <stdio.h>
#include <string.h>

boolean pc_menus_chupathingy(void);
int config_boolean(char const *name);
long ui_widget_port_active_screen_tag(void);
void platform_log(char const *format, ...);
boolean main_menu_is_active(void);
boolean virtual_keyboard_active(void);

enum
{
	SOUND_CURSOR = 1,
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,
	SOUND_ERROR = 4,

	/* the screen takes no A this soon after it opens */
	OPEN_SETTLE = 300,

	MAXIMUM_ROWS = 8,
	MAXIMUM_TARGETS = 12,

	/* a link's playlists waited for this long, once the menus are up */
	LINK_WAIT = 8000,
};

/* the Chupathingy menus' look: their pages' places (640 by 480) */
#define PAGE_ROW_X 54.0f
#define PAGE_ROW_Y 73.0f
#define PAGE_ROW_SPACING 30.0f
#define PAGE_ROW_WIDTH 512.0f
#define PAGE_ROW_HEIGHT 28.0f
#define PAGE_LABEL_X 16.0f
#define PAGE_LABEL_WIDTH 300.0f
#define PAGE_VALUE_RIGHT 512.0f
#define PAGE_TEXT_SIZE 21.2f
#define PAGE_SMALL_SIZE 15.6f
#define PAGE_HELP_Y 368.0f
/* (the prompts where SETTINGS and SELECT PROFILE have theirs: B's, A's) */
#define PAGE_PROMPT_Y 418.0f
#define PAGE_PROMPT_TEXT 20.7f
#define PAGE_PROMPT_B_X 335.0f
#define PAGE_PROMPT_A_X 473.0f
/* (NETWORK SETUP's row, whose rows these are drawn as: 30 apart from 73,
its label 300 wide from 13 in, its spinner the value's) */
#define PAGE_ROW_WIDGET "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\network_setup\\op_online"
#define PAGE_ROW_FONT "ui\\large_ui"
#define PAGE_ROW_LABEL_ROOM 287.0f
#define PAGE_COLOR_LABEL 0x2E8BFFFF
#define PAGE_COLOR_LABEL_GLOW 0x2E8BFF50
#define PAGE_COLOR_LABEL_OFF 0x4A6A9AFF
#define PAGE_COLOR_VALUE 0xCCCCCCFF
#define PAGE_COLOR_VALUE_OFF 0x8FA6C8FF
#define PAGE_COLOR_LINE 0xE6EEF8FF
#define PAGE_COLOR_NOTE 0xF0A070FF
#define PAGE_COLOR_HELP 0xCCCCCCFF

/* the Xbox menus' look: their question box (as QUIT's and the invite's) */
/* (the box as tall as what it shows, in the middle) */
#define BOX_X 110.0f
#define BOX_WIDTH 420.0f
#define BOX_MINIMUM_HEIGHT 150.0f
#define BOX_HEADER 44.0f
#define BOX_FOOTER 46.0f
#define BOX_ROW_X (BOX_X + 16.0f)
#define BOX_ROW_WIDTH (BOX_WIDTH - 32.0f)
#define BOX_ROW_HEIGHT 26.0f
#define BOX_ROW_SPACING 30.0f
#define BOX_TEXT_SIZE 15.0f
#define BOX_SMALL_SIZE 12.0f
#define BOX_HELP_LINE 17.0f
#define BOX_PROMPT_BUTTON 16.0f
#define BOX_PROMPT_TEXT 12.0f
#define XBOX_SHADE 0x1A1A1AA0
#define XBOX_BOX_TOP 0x0B2350F0
#define XBOX_BOX_BOTTOM 0x030C22F0
#define XBOX_EDGE 0x2896FFFF
#define XBOX_ROW_LIT 0x2896FF40
#define XBOX_TEXT 0x2896FFFF
#define XBOX_TEXT_LIT 0xFFFFFFFF
#define XBOX_TEXT_DIM 0x6FA9E6FF
#define XBOX_TEXT_OFF 0x3F5F86FF
#define XBOX_NOTE 0xF0A070FF

static struct
{
	short choice;
	short pointer_x, pointer_y;
	/* the screen of widgets under it (the Multiplayer menu): gone, it goes
	too */
	long under_tag;
	/* the Xbox menus' look (as the screen opened) */
	boolean xbox_look;
	struct
	{
		float x0, y0, x1, y1;
		/* a row (NONE: a prompt's button) */
		short row;
		short button;
	} targets[MAXIMUM_TARGETS];
	short target_count;
	/* a link's line (NULL: none), until a search */
	char const *link_note;
} menu_find_game;

/* a FIND GAME link taken, until the screen opens for it: 1 with its
playlist's ID, -1 one that didn't read; when the menus were first up for
it (0: not yet) */
static struct
{
	short state;
	char key[48];
	unsigned long ready_time;
	/* for find_game_open: the row, the line */
	short choice;
	char const *note;
	boolean opening;
} find_link;

/* ---------- what it shows */

/* why it can't search, a line; NULL when it can (or shows a search) */
static char const *access_reason(
	short access)
{
	switch (access)
	{
	case _guide_match_not_answering: return "Matchmaking isn't answering right now.";
	case _guide_match_leader_searches: return "Your party leader picks the game.";
	case _guide_match_no_playlists: return "No playlists for your game files yet.";
	default: return NULL;
	}
}

/* Internet play off (network.online): the Chupathingy menus' page says so
in place of the playlists, as the Guide's FRIENDS and PARTY do */
static boolean find_game_offline(
	void)
{
	return !menu_find_game.xbox_look && !config_boolean("network.online") && !guide_match_can_cancel();
}

/* its rows: the playlists, CANCEL alone while the leader's search is on, or
none */
static short rows_count(
	void)
{
	if (guide_match_can_cancel())
		return 1;
	if (find_game_offline() || guide_match_access() != _guide_match_open)
		return 0;
	return (short)MIN(guide_match_playlist_count(), MAXIMUM_ROWS);
}

/* the playlists' rows, or CANCEL's */
static boolean rows_cancel(
	void)
{
	return guide_match_can_cancel();
}

/* the line under the rows: what was refused or sent, else why it can't
search */
static char const *help_line(
	boolean *note)
{
	char const *message = guide_match_message();

	if (find_game_offline())
	{
		*note = FALSE;
		return "Internet play is off.";
	}
	*note = TRUE;
	if (message[0])
		return message;
	if (menu_find_game.link_note && guide_match_access() == _guide_match_open)
		return menu_find_game.link_note;
	*note = FALSE;
	return access_reason(guide_match_access());
}

/* ---------- input */

static void target_add(
	float x0,
	float y0,
	float x1,
	float y1,
	short row,
	short button)
{
	if (menu_find_game.target_count >= MAXIMUM_TARGETS)
		return;
	menu_find_game.targets[menu_find_game.target_count].x0 = x0;
	menu_find_game.targets[menu_find_game.target_count].y0 = y0;
	menu_find_game.targets[menu_find_game.target_count].x1 = x1;
	menu_find_game.targets[menu_find_game.target_count].y1 = y1;
	menu_find_game.targets[menu_find_game.target_count].row = row;
	menu_find_game.targets[menu_find_game.target_count].button = button;
	menu_find_game.target_count++;
}

static void find_game_open(
	void)
{
	boolean xbox_look = !pc_menus_chupathingy();

	memset(&menu_find_game, 0, sizeof(menu_find_game));
	menu_find_game.xbox_look = xbox_look;
	menu_find_game.under_tag = ui_widget_port_active_screen_tag();
	/* (the map sets found again, the playlists asked for: as PARTY's pick) */
	guide_match_refresh();
	/* (opened for a link: its playlist chosen, or its line) */
	if (find_link.opening)
	{
		menu_find_game.choice = (short)MAX(0, find_link.choice);
		menu_find_game.link_note = find_link.note;
		find_link.opening = FALSE;
	}
}

static void find_game_back(
	void)
{
	ui_play_audio_feedback_sound(SOUND_BACK);
	menu_screens_close();
}

static void find_game_accept(
	void)
{
	short count = rows_count();

	if (menu_screens_open_time() < OPEN_SETTLE)
		return;
	if (menu_find_game.choice < 0 || menu_find_game.choice >= count)
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return;
	}
	if (rows_cancel())
	{
		platform_log("Matchmaking: CANCEL from the menus");
		ui_play_audio_feedback_sound(guide_match_cancel() ? SOUND_FORWARD : SOUND_ERROR);
		return;
	}
	if (guide_match_search(menu_find_game.choice))
	{
		platform_log("Matchmaking: a search from the menus");
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		menu_find_game.choice = 0;
		menu_find_game.link_note = NULL;
	}
	else
		ui_play_audio_feedback_sound(SOUND_ERROR);
}

static void find_game_move(
	short choice)
{
	if (choice == menu_find_game.choice)
		return;
	menu_find_game.choice = choice;
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

static void find_game_press(
	short button)
{
	short count = rows_count();

	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		find_game_accept();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		find_game_back();
		break;
	case _gamepad_binary_button_dpad_up:
		if (count > 1)
			find_game_move((short)((menu_find_game.choice + count - 1) % count));
		break;
	case _gamepad_binary_button_dpad_down:
		if (count > 1)
			find_game_move((short)((menu_find_game.choice + 1) % count));
		break;
	default:
		break;
	}
}

/* each frame before the input: gone for the join of a game found (Online
Games joins it), or with the menu under it */
static boolean find_game_process(
	void)
{
	short count;

	if (guide_match_joining())
	{
		platform_log("menus: FIND GAME: the game found is joined");
		menu_screens_close();
		return TRUE;
	}
	if (ui_widget_port_active_screen_tag() != menu_find_game.under_tag)
	{
		platform_log("menus: FIND GAME: the menus under it closed");
		menu_screens_close();
		return TRUE;
	}
	count = rows_count();
	if (menu_find_game.choice >= count)
		menu_find_game.choice = (short)MAX(0, count - 1);
	return FALSE;
}

static void find_game_pointer(
	struct halo_ui_pointer const *pointer)
{
	short index;

	if (pointer->right_clicks)
	{
		find_game_press(_gamepad_analog_button_b);
		return;
	}
	if (pointer->wheel_steps)
		find_game_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	for (index = 0; index < menu_find_game.target_count; index++)
	{
		short x = pointer->left_clicks ? pointer->click_x : pointer->x;
		short y = pointer->left_clicks ? pointer->click_y : pointer->y;

		if (x < menu_find_game.targets[index].x0 || x >= menu_find_game.targets[index].x1 ||
			y < menu_find_game.targets[index].y0 || y >= menu_find_game.targets[index].y1)
		{
			continue;
		}
		if (pointer->left_clicks)
		{
			if (menu_find_game.targets[index].row != NONE)
				menu_find_game.choice = menu_find_game.targets[index].row;
			find_game_press(menu_find_game.targets[index].row != NONE ? _gamepad_analog_button_a :
				menu_find_game.targets[index].button);
			return;
		}
		if (pointer->moved && !pointer->touch && menu_find_game.targets[index].row != NONE &&
			(pointer->x != menu_find_game.pointer_x || pointer->y != menu_find_game.pointer_y))
		{
			menu_find_game.pointer_x = pointer->x;
			menu_find_game.pointer_y = pointer->y;
			find_game_move(menu_find_game.targets[index].row);
		}
	}
}

/* ---------- drawing */

/* text broken at its spaces to fit width, from y; where it ends */
static float wrapped_text(
	int font,
	float size,
	char const *text,
	float x,
	float y,
	float width,
	float line_height,
	unsigned int color,
	boolean draw)
{
	char line[160];
	int used = 0;

	line[0] = '\0';
	while (*text)
	{
		int length = (int)strcspn(text, " ");
		char candidate[160];

		snprintf(candidate, sizeof(candidate), "%s%s%.*s", line, used ? " " : "", length, text);
		if (used && ui_overlay_text_width(font, size, candidate) > width)
		{
			if (draw)
				ui_overlay_text(font, size, x, y, UI_ALIGN_LEFT, color, line);
			y += line_height;
			snprintf(line, sizeof(line), "%.*s", length, text);
		}
		else
			snprintf(line, sizeof(line), "%s", candidate);
		used = 1;
		text += length;
		while (*text == ' ')
			text++;
	}
	if (used)
	{
		if (draw)
			ui_overlay_text(font, size, x, y, UI_ALIGN_LEFT, color, line);
		y += line_height;
	}
	return y;
}

/* a row's label and value (CANCEL's, or a playlist's); whether it can be
used */
static boolean row_text(
	short row,
	char *label,
	int label_size,
	char *value,
	int value_size)
{
	if (rows_cancel())
	{
		snprintf(label, (size_t)label_size, "%s", "CANCEL");
		value[0] = '\0';
		return TRUE;
	}
	return guide_match_playlist(row, label, label_size, value, value_size);
}

/* the prompts: B's word, then A's (NULL: none), ending at right, as the
look draws them; their targets added */
static void prompts_render(
	char const *b_word,
	char const *a_word,
	float y,
	float right)
{
	int const font = UI_FONT_MENU;
	float const button_size = menu_find_game.xbox_look ? BOX_PROMPT_BUTTON : UI_PROMPT_BUTTON_SIZE * 0.9f;
	float const text_size = menu_find_game.xbox_look ? BOX_PROMPT_TEXT : PAGE_PROMPT_TEXT;
	char const *words[2] = { b_word, a_word };
	int const buttons[2] = { UI_BUTTON_B, UI_BUTTON_A };
	short const presses[2] = { _gamepad_analog_button_b, _gamepad_analog_button_a };
	float widths[2] = { 0.0f, 0.0f }, x, total = 0.0f;
	char text[48];
	short index;

	for (index = 0; index < 2; index++)
	{
		if (!words[index])
			continue;
		snprintf(text, sizeof(text), "=%s", words[index]);
		widths[index] = ui_overlay_button_width(buttons[index], button_size) + 2.0f +
			ui_overlay_text_width(font, text_size, text);
		total += widths[index] + (total > 0.0f ? 24.0f : 0.0f);
	}
	x = right - total;
	for (index = 0; index < 2; index++)
	{
		float start = x;

		if (!words[index])
			continue;
		snprintf(text, sizeof(text), "=%s", words[index]);
		x += ui_overlay_button(buttons[index], button_size, x, y + 2.0f, 0xFFFFFFFF) + 2.0f;
		if (menu_find_game.xbox_look)
			x += ui_overlay_text(font, text_size, x, y + (button_size - text_size) * 0.5f + 1.0f, UI_ALIGN_LEFT, XBOX_TEXT, text);
		else
			x += ui_overlay_text_glow(font, text_size, x, y - 1.0f, UI_ALIGN_LEFT, PAGE_COLOR_LABEL, PAGE_COLOR_LABEL_GLOW, text);
		target_add(start - 2.0f, y - 4.0f, x + 2.0f, y + 22.0f, NONE, presses[index]);
		x += 24.0f;
	}
}

/* a prompt on the Chupathingy menus' page, as SETTINGS has it: the
button, then "=WORD", from x; its target added */
static void page_prompt(
	int glyph,
	short press,
	char const *word,
	float x)
{
	float width = ui_overlay_button(glyph, UI_PROMPT_BUTTON_SIZE, x, PAGE_PROMPT_Y + 1.0f, 0xFFFFFFFF) + 2.0f;

	width += ui_overlay_text_glow(UI_FONT_MENU, PAGE_PROMPT_TEXT, x + width, PAGE_PROMPT_Y - 1.0f, UI_ALIGN_LEFT,
		PAGE_COLOR_LABEL, PAGE_COLOR_LABEL_GLOW, "=") - 2.5f;
	width += ui_overlay_text_glow(UI_FONT_MENU, PAGE_PROMPT_TEXT, x + width, PAGE_PROMPT_Y - 1.0f, UI_ALIGN_LEFT,
		PAGE_COLOR_LABEL, PAGE_COLOR_LABEL_GLOW, word);
	target_add(x - 2.0f, PAGE_PROMPT_Y - 4.0f, x + width + 2.0f, PAGE_PROMPT_Y + 20.0f, NONE, press);
}

/* the Chupathingy menus' page */
static void page_render(
	void)
{
	char lines[GUIDE_MATCH_MAXIMUM_LINES][GUIDE_MATCH_LINE_SIZE];
	short line_count = guide_match_status(lines, GUIDE_MATCH_MAXIMUM_LINES);
	short count = rows_count(), row, index;
	float y = PAGE_ROW_Y;
	boolean note;
	char const *help = help_line(&note);

	/* (the settings pages' gradient, with their band and the prompts' bar in
	it, as theirs is the screen's picture; else the band and bar drawn) */
	if (menu_picture("pc\\bitmaps\\gradient", 0, -400.0f, 0.0f, 1440.0f, 0.0f, 0xFFFFFFFF))
		menu_screens_page_title("FIND GAME");
	else
	{
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x000A2080);
		menu_screens_page_frame("FIND GAME");
	}
	/* (the search: its heading and lines, PARTY's) */
	for (index = 0; index < line_count; index++)
	{
		if (!index)
		{
			ui_overlay_text(UI_FONT_MENU, PAGE_TEXT_SIZE, PAGE_ROW_X + PAGE_LABEL_X, y + 4.0f, UI_ALIGN_LEFT,
				PAGE_COLOR_LABEL, lines[index]);
			y += PAGE_ROW_SPACING;
		}
		else
		{
			ui_overlay_text(UI_FONT_MENU_SMALL, PAGE_SMALL_SIZE, PAGE_ROW_X + PAGE_LABEL_X, y, UI_ALIGN_LEFT,
				index == 1 ? PAGE_COLOR_LINE : PAGE_COLOR_VALUE, lines[index]);
			y += 22.0f;
		}
	}
	if (line_count)
		y += 10.0f;
	for (row = 0; row < count; row++)
	{
		char label[96], value[64];
		boolean usable = row_text(row, label, sizeof(label), value, sizeof(value));
		boolean lit = row == menu_find_game.choice;
		/* (a name too long for the label's room: in the overlay's letters,
		made smaller to fit, never cut) */
		boolean fits = menu_text_width(PAGE_ROW_FONT, label) <= PAGE_ROW_LABEL_ROOM;
		struct menu_widget_look look;

		if (pc_menu_widget_look(PAGE_ROW_WIDGET, &look))
		{
			/* (the row as NETWORK SETUP draws its rows: the picture, lit with
			the plasma, the label, the value where a setting's is) */
			menu_screens_row(PAGE_ROW_WIDGET, PAGE_ROW_X, y, lit, fits ? label : "", usable ? 0 : PAGE_COLOR_LABEL_OFF,
				value, usable ? 0 : PAGE_COLOR_VALUE_OFF, FALSE);
		}
		else
		{
			fits = FALSE;
			menu_picture_in_widget("pc\\bitmaps\\option_bkds", lit ? 1 : 0, PAGE_ROW_X, y, PAGE_ROW_X + PAGE_ROW_WIDTH,
				y + PAGE_ROW_HEIGHT, 0xFFFFFFFF);
			if (lit)
				menu_screens_focus_plasma(PAGE_ROW_X, y, PAGE_ROW_X + PAGE_ROW_WIDTH, y + PAGE_ROW_HEIGHT);
			if (value[0])
			{
				ui_overlay_text(UI_FONT_MENU_SMALL, PAGE_SMALL_SIZE, PAGE_ROW_X + PAGE_VALUE_RIGHT, y + 5.5f, UI_ALIGN_RIGHT,
					usable ? PAGE_COLOR_VALUE : PAGE_COLOR_VALUE_OFF, value);
			}
		}
		if (!fits)
		{
			float label_size = menu_screens_fitted_size(UI_FONT_MENU, PAGE_TEXT_SIZE, PAGE_LABEL_WIDTH, label);

			ui_overlay_text(UI_FONT_MENU, label_size, PAGE_ROW_X + PAGE_LABEL_X,
				y + 4.0f + (PAGE_TEXT_SIZE - label_size) * 0.5f, UI_ALIGN_LEFT,
				usable ? PAGE_COLOR_LABEL : PAGE_COLOR_LABEL_OFF, label);
		}
		target_add(PAGE_ROW_X, y, PAGE_ROW_X + PAGE_ROW_WIDTH, y + PAGE_ROW_HEIGHT, row, NONE);
		y += PAGE_ROW_SPACING;
	}
	if (help)
	{
		wrapped_text(UI_FONT_MENU, PAGE_SMALL_SIZE, help, PAGE_ROW_X + PAGE_LABEL_X, MAX(y + 8.0f, PAGE_HELP_Y),
			PAGE_ROW_WIDTH - 2.0f * PAGE_LABEL_X, 20.0f, note ? PAGE_COLOR_NOTE : PAGE_COLOR_HELP, TRUE);
	}
	page_prompt(UI_BUTTON_B, _gamepad_analog_button_b, "BACK", PAGE_PROMPT_B_X);
	if (count)
		page_prompt(UI_BUTTON_A, _gamepad_analog_button_a, rows_cancel() ? "CANCEL" : "SEARCH", PAGE_PROMPT_A_X);
}

/* the Xbox menus' question box, over the Multiplayer menu */
static void box_render(
	void)
{
	char lines[GUIDE_MATCH_MAXIMUM_LINES][GUIDE_MATCH_LINE_SIZE];
	short line_count = guide_match_status(lines, GUIDE_MATCH_MAXIMUM_LINES);
	short count = rows_count(), row, index;
	boolean note;
	char const *help = help_line(&note);
	float height = BOX_HEADER + BOX_FOOTER, top, y;

	/* (its height: the search's lines, the rows and the help) */
	for (index = 0; index < line_count; index++)
		height += index ? 18.0f : 22.0f;
	if (line_count)
		height += 8.0f;
	height += count * BOX_ROW_SPACING;
	if (help)
		height += 6.0f + wrapped_text(UI_FONT_MENU, BOX_SMALL_SIZE, help, 0.0f, 0.0f, BOX_ROW_WIDTH - 16.0f, BOX_HELP_LINE, 0,
			FALSE);
	height = MAX(height, BOX_MINIMUM_HEIGHT);
	top = floorf(240.0f - height * 0.5f);
	y = top + BOX_HEADER;

	ui_overlay_layer(3);
	ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, XBOX_SHADE);
	ui_overlay_gradient(BOX_X, top, BOX_WIDTH, height, 0.0f, XBOX_BOX_TOP, XBOX_BOX_BOTTOM);
	ui_overlay_outline(BOX_X, top, BOX_WIDTH, height, 0.0f, 1.0f, XBOX_EDGE);
	ui_overlay_text(UI_FONT_TITLE, 11.0f, BOX_X + 12.0f, top + 10.0f, UI_ALIGN_LEFT, XBOX_TEXT, "FIND GAME (BETA)");
	ui_overlay_rect(BOX_X + 12.0f, top + 30.0f, BOX_WIDTH - 24.0f, 1.0f, 0.0f, XBOX_EDGE);
	for (index = 0; index < line_count; index++)
	{
		ui_overlay_text(UI_FONT_MENU, index ? BOX_SMALL_SIZE : BOX_TEXT_SIZE, BOX_ROW_X + 8.0f, y, UI_ALIGN_LEFT,
			index ? XBOX_TEXT_DIM : XBOX_TEXT_LIT, lines[index]);
		y += index ? 18.0f : 22.0f;
	}
	if (line_count)
		y += 8.0f;
	for (row = 0; row < count; row++)
	{
		char label[96], value[64];
		boolean usable = row_text(row, label, sizeof(label), value, sizeof(value));
		boolean lit = row == menu_find_game.choice;
		float value_width = value[0] ? ui_overlay_text_width(UI_FONT_MENU, BOX_SMALL_SIZE, value) + 16.0f : 0.0f;
		float label_size = menu_screens_fitted_size(UI_FONT_MENU, BOX_TEXT_SIZE, BOX_ROW_WIDTH - 16.0f - value_width, label);

		if (lit)
		{
			ui_overlay_rect(BOX_ROW_X, y, BOX_ROW_WIDTH, BOX_ROW_HEIGHT, 0.0f, XBOX_ROW_LIT);
			ui_overlay_outline(BOX_ROW_X, y, BOX_ROW_WIDTH, BOX_ROW_HEIGHT, 0.0f, 1.0f, XBOX_EDGE);
		}
		ui_overlay_text(UI_FONT_MENU, label_size, BOX_ROW_X + 8.0f, y + (BOX_ROW_HEIGHT - label_size) * 0.5f, UI_ALIGN_LEFT,
			!usable ? XBOX_TEXT_OFF : lit ? XBOX_TEXT_LIT : XBOX_TEXT, label);
		if (value[0])
		{
			ui_overlay_text(UI_FONT_MENU, BOX_SMALL_SIZE, BOX_ROW_X + BOX_ROW_WIDTH - 8.0f,
				y + (BOX_ROW_HEIGHT - BOX_SMALL_SIZE) * 0.5f, UI_ALIGN_RIGHT, usable ? XBOX_TEXT_DIM : XBOX_TEXT_OFF, value);
		}
		target_add(BOX_ROW_X, y, BOX_ROW_X + BOX_ROW_WIDTH, y + BOX_ROW_HEIGHT, row, NONE);
		y += BOX_ROW_SPACING;
	}
	if (help)
	{
		wrapped_text(UI_FONT_MENU, BOX_SMALL_SIZE, help, BOX_ROW_X + 8.0f, y + 6.0f, BOX_ROW_WIDTH - 16.0f, BOX_HELP_LINE,
			note ? XBOX_NOTE : XBOX_TEXT_DIM, TRUE);
	}
	prompts_render("BACK", count ? (rows_cancel() ? "CANCEL" : "SEARCH") : NULL, top + height - 30.0f,
		BOX_X + BOX_WIDTH - 16.0f);
	ui_overlay_layer(0);
}

static void find_game_render(
	void)
{
	menu_find_game.target_count = 0;
	if (menu_find_game.xbox_look)
		box_render();
	else
		page_render();
}

/* (the Chupathingy menus' covers the menu under it; the Xbox menus' is a box
over it) */
static struct menu_screen_class const menu_find_game_page =
{
	"pc\\chupathingy\\find_game_screen",
	"find_game",
	FALSE,
	find_game_open,
	find_game_press,
	find_game_pointer,
	find_game_render,
	NULL,
	find_game_process,
};

static struct menu_screen_class const menu_find_game_box =
{
	"ui\\shell\\find_game_screen",
	"find_game",
	TRUE,
	find_game_open,
	find_game_press,
	find_game_pointer,
	find_game_render,
	NULL,
	find_game_process,
};

/* ---------- public code */

boolean menu_find_game_open(
	void)
{
	short access = guide_match_access();

	if (access != _guide_match_open && access != _guide_match_busy)
	{
		platform_log("menus: FIND GAME: %s", access_reason(access));
		return FALSE;
	}
	return menu_screens_open_class(pc_menus_chupathingy() ? &menu_find_game_page : &menu_find_game_box);
}

void menu_find_game_link_update(
	boolean menu_open)
{
	struct menu_screen_class const *class = pc_menus_chupathingy() ? &menu_find_game_page : &menu_find_game_box;
	char key[sizeof(find_link.key)];
	short taken = guide_match_take_link(key, (int)sizeof(key));
	unsigned long now = system_milliseconds();
	boolean up;
	short access;

	if (taken)
	{
		find_link.state = taken;
		snprintf(find_link.key, sizeof(find_link.key), "%s", taken > 0 ? key : "");
		find_link.ready_time = 0;
	}
	if (!find_link.state)
		return;
	/* (the menus, not a game; nothing of the overlay's up but the main
	menu, or FIND GAME itself) */
	up = menu_screens_class_up(&menu_find_game_page) || menu_screens_class_up(&menu_find_game_box);
	if (!menu_open || !main_menu_is_active() || virtual_keyboard_active() ||
		(menu_screens_active() && !menu_screens_main_menu_up() && !up))
	{
		return;
	}
	if (!find_link.ready_time)
	{
		find_link.ready_time = now ? now : 1;
		guide_match_refresh();
	}
	access = guide_match_access();
	if (find_link.state > 0 && access == _guide_match_not_answering && now - find_link.ready_time < LINK_WAIT)
		return;
	find_link.choice = find_link.state > 0 ? guide_match_playlist_find(find_link.key) : NONE;
	if (find_link.choice >= MAXIMUM_ROWS)
		find_link.choice = NONE;
	find_link.note = NULL;
	if (access == _guide_match_open && find_link.choice == NONE)
		find_link.note = find_link.state > 0 ? "That playlist isn't available right now." : "That link isn't a playlist.";
	if (find_link.state > 0)
		platform_log("menus: FIND GAME: opened for the link to %s (%s)", find_link.key,
			find_link.choice != NONE ? "chosen" : "not listed");
	else
		platform_log("menus: FIND GAME: opened for a link that doesn't read");
	find_link.state = 0;
	find_link.opening = TRUE;
	if (up)
		find_game_open();
	else if (!menu_screens_open_class(class))
		find_link.opening = FALSE;
}

/* the Multiplayer menu's description of FIND GAME (its text box's lines, as
the Xbox's descriptions break them) */
wchar_t const *menu_find_game_description(
	void)
{
	switch (guide_match_access())
	{
	case _guide_match_busy: return L"Searching for a game.";
	case _guide_match_not_answering: return L"Matchmaking isn't \r\nanswering right now.";
	case _guide_match_leader_searches: return L"Your party leader \r\nsearches for the party.";
	case _guide_match_no_playlists: return L"No playlists for your \r\ngame files yet.";
	default: return L"Pick a playlist and play \r\nwith people online.";
	}
}

#endif
