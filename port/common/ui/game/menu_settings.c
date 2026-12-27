/*
MENU_SETTINGS.C

The Chupathingy menus' SETTINGS (EDIT PROFILE SETTINGS) on the overlay
(issue #1935), in place of chupathingy/settings.xml's widgets while
display.menus_engine is "overlay", and the saving question it shows after
SAVE CHANGES (ce/error.xml's warning_saving_file_screen). The same look: the
title, the rows in the Xbox's list items, the panel beside them with the
row's picture, its words and the profile's name, the line above SAVE
CHANGES, and B=CANCEL and A=SELECT.

The rows do what their widgets did:
- CHANGE NAME opens the virtual keyboard on the profile's name and CHANGE
  COLOR its colors (menu_profile_edit.c); SETTINGS comes back after.
- CONTROLS SETUP (menu_controls.c), VIDEO, AUDIO and NETWORK SETUP open
  their pages (menu_screens.c), and SETTINGS comes back when they close.
- ADVANCED SETUP (as "port setup open", only where the menus have it) and
  ABOUT (as "port about open": the Guide's About).
- SAVE CHANGES saves the profile if it changed (the saving question for a
  second, then back to the screen SETTINGS came from) or ends editing.
B ends editing ("player profile end editing") and goes back. It isn't
opened unless a profile is being edited ("close if not editing profile").
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "input/input.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "saved games/player_profile.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"
#include "halo_ui_map_list.h"

#include <stdio.h>
#include <string.h>

boolean ui_widget_port_run_function(char const *name);
boolean pc_menu_setup_shown(void);
boolean pc_menu_setup_open(void);
void guide_about_open(void);
void pc_menu_settings_about_text(char *text, int size);
short pc_menu_settings_gamepad_frame(void);
short pc_menu_settings_pc_frame(short frame);
short pc_menu_settings_save(void);
boolean menu_screens_open_in_place_of(char const *tag_name);
void platform_log(char const *format, ...);
char const *config_string(char const *name);

enum
{
	SOUND_CURSOR = 1,
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,
	SOUND_ERROR = 4,

	OPEN_SETTLE = 300,
	/* the saving question: up this long, then fading this long (its
	widget's auto_close and auto_close_fade) */
	SAVING_SHOWN = 1000,
	SAVING_FADE = 500,

	MAXIMUM_ROWS = 9,
};

enum
{
	_row_name,
	_row_color,
	_row_controls,
	_row_video,
	_row_audio,
	_row_network,
	_row_setup,
	_row_about,
	_row_save,
	NUMBER_OF_ROWS
};

/* the widgets (chupathingy/settings.xml, ce/main_menu.settings_select...) */
#define PROFILE_EDIT "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\"
#define SETTINGS "pc\\chupathingy\\settings\\"

/* the look: settings.xml's places (640 by 480) */
#define ROW_X 51.0f
#define ROW_TEXT_X 17.0f
#define ROW_TEXT_Y 5.0f
#define ROW_SAVE_Y 368.0f
#define TEXT_SIZE 21.2f
#define PANEL_X 275.0f
#define PANEL_Y 78.0f
#define PICTURE_X 288.0f
#define PICTURE_Y 85.0f
#define PICTURE_WIDTH 279.0f
#define PICTURE_HEIGHT 202.0f
#define WORDS_X 298.0f
#define WORDS_Y 290.0f
#define WORDS_LINE 21.0f
#define NAME_X 442.0f
#define NAME_Y 353.0f
#define ABOUT_SIZE 15.0f
#define ABOUT_LINE 20.0f
/* (ABOUT's words: under the picture's helmet, as settings.xml's about_text) */
#define ABOUT_TOP 112.0f
#define PROMPT_Y 418.0f
#define PROMPT_TEXT 20.7f
#define COLOR_TEXT 0x2896FFFF
#define COLOR_LIT 0xFFFFFFFF
#define COLOR_NAME 0xFFFFFFFF

static struct
{
	char const *label;
	/* the row's widget: the list item's top, its picture's frame, its words */
	float top;
	short frame;
	char const *words;
	char const *bitmap;
	/* the row's widget (its text's font, color and offsets) */
	char const *widget;
} const rows[NUMBER_OF_ROWS] =
{
	{ "CHANGE NAME", 78.0f, 0, "Rename this profile.\n\n", "pc\\bitmaps\\list_item_bkd_top", PROFILE_EDIT "name_profile_item" },
	{ "CHANGE COLOR", 111.0f, 1, "Change the current profile's\nfree-for-all multiplayer color.\n", "pc\\bitmaps\\list_item_bkd", PROFILE_EDIT "color_profile_item" },
	{ "CONTROLS SETUP", 144.0f, 2, "Change the keyboard, mouse\nand controller settings.\n", "pc\\bitmaps\\list_item_bkd", SETTINGS "controls_item" },
	{ "VIDEO SETUP", 177.0f, 3, "Adjust the video and\ninterface settings.\n", "pc\\bitmaps\\list_item_bkd", SETTINGS "display_item" },
	{ "AUDIO SETUP", 210.0f, 4, "Adjust the audio settings.\n\n", "pc\\bitmaps\\list_item_bkd", SETTINGS "audio_settings_item" },
	{ "NETWORK SETUP", 243.0f, 5, "Adjust the network, chat\nand privacy settings.\n", "pc\\bitmaps\\list_item_bkd", SETTINGS "online_item" },
	{ "ADVANCED SETUP", 276.0f, 6, "Opens the setup screen.\nChupathingy restarts.\n", "pc\\bitmaps\\list_item_bkd", SETTINGS "setup_entry" },
	{ "ABOUT", 309.0f, 7, "\n\n", "pc\\bitmaps\\list_item_bkd", PROFILE_EDIT "about_item" },
	{ "SAVE CHANGES", ROW_SAVE_Y, 8, "Save the changes made\nto this profile.\n", "pc\\chupathingy\\settings\\list_item_bkd_bottom", SETTINGS "save_item" },
};

/* the pages and screens the rows open */
#define NAME_SCREEN "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\name_edit\\profile_name_screen"
#define COLOR_SCREEN "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\color_select_screen"
#define CONTROLS_SCREEN "pc\\chupathingy\\settings\\controls_setup_screen"
#define VIDEO_PAGE "pc\\chupathingy\\settings\\video_settings_screen"
#define AUDIO_PAGE "pc\\chupathingy\\settings\\audio_settings_screen"
#define NETWORK_PAGE "pc\\chupathingy\\settings\\network_setup_screen"
#define PICTURES "pc\\chupathingy\\settings\\pictures"

static struct
{
	short row;
	/* the rows' places and the prompts', for the pointer */
	float row_top[NUMBER_OF_ROWS];
	float cancel[4], select[4];
	short pointer_x, pointer_y;
	/* the saving question's start */
	unsigned long saving_time;
} menu_settings;

/* whether a row shows: ADVANCED SETUP where the menus have it */
static boolean row_shown(
	short row)
{
	return row != _row_setup || pc_menu_setup_shown();
}

/* a row's place: the rows after ADVANCED SETUP a place higher without it,
SAVE CHANGES at the bottom whatever is above it */
static float row_top(
	short row)
{
	if (row == _row_save || row_shown(_row_setup) || row < _row_setup)
		return rows[row].top;
	return rows[row - 1].top;
}

static short row_step(
	short row,
	short direction)
{
	short next = row;

	do
		next = (short)((next + direction + NUMBER_OF_ROWS) % NUMBER_OF_ROWS);
	while (!row_shown(next) && next != row);
	return next;
}

static void settings_open(
	void)
{
	menu_settings.row = _row_name;
	/* (debug.menu_open's "settings", to look at it: editing begun as the
	main menu's row begins it) */
	if (!player_ui_get_edit_player_profile() && !strcmp(config_string("debug.menu_open"), "settings"))
		ui_widget_port_run_function("profile set edit begin");
	/* ("close if not editing profile": nothing to edit, nothing to show) */
	if (!player_ui_get_edit_player_profile())
	{
		platform_log("menus: SETTINGS with no profile being edited: closed");
		menu_screens_close();
	}
}

static void settings_back(
	void)
{
	ui_widget_port_run_function("player profile end editing");
	ui_play_audio_feedback_sound(SOUND_BACK);
	menu_screens_close();
}

static void settings_choose(
	void)
{
	if (menu_screens_open_time() < OPEN_SETTLE)
		return;
	switch (menu_settings.row)
	{
	case _row_name:
		/* (on the overlay: the keyboard, menu_profile_edit.c; else its
		widgets) */
		if (!menu_screens_open_in_place_of(NAME_SCREEN) &&
			(!menu_screens_open_widget(NAME_SCREEN) || !ui_widget_port_run_function("player profile change name")))
		{
			ui_play_audio_feedback_sound(SOUND_ERROR);
		}
		break;
	case _row_color:
		if (!menu_screens_open_in_place_of(COLOR_SCREEN) && !menu_screens_open_widget(COLOR_SCREEN))
			ui_play_audio_feedback_sound(SOUND_ERROR);
		else
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		break;
	case _row_controls:
		/* (its page on the overlay, else its widgets where the build has no
		such page) */
		if (!menu_screens_open_in_place_of(CONTROLS_SCREEN) && !menu_screens_open_widget(CONTROLS_SCREEN))
			ui_play_audio_feedback_sound(SOUND_ERROR);
		else
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		break;
	case _row_video:
	case _row_audio:
	case _row_network:
		if (menu_screens_open_in_place_of(menu_settings.row == _row_video ? VIDEO_PAGE :
			menu_settings.row == _row_audio ? AUDIO_PAGE : NETWORK_PAGE))
		{
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		}
		break;
	case _row_setup:
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		/* ("port setup open") */
		pc_menu_setup_open();
		break;
	case _row_about:
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		/* (what "port about open" does: the About screen in the Guide, which
		B closes back to SETTINGS) */
		guide_about_open();
		break;
	case _row_save:
	{
		short saved = pc_menu_settings_save();

		if (saved < 0)
			break;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		menu_screens_close();
		/* (the saving question, then back to where SETTINGS came from, as
		the widgets' was: SETTINGS closed itself once editing ended) */
		if (saved > 0)
			menu_screens_open_in_place_of("pc\\error\\warning_saving_file_screen");
		break;
	}
	}
}

static void settings_press(
	short button)
{
	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		settings_choose();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		settings_back();
		break;
	case _gamepad_binary_button_dpad_up:
	case _gamepad_binary_button_dpad_down:
		menu_settings.row = row_step(menu_settings.row, button == _gamepad_binary_button_dpad_up ? -1 : 1);
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		break;
	default:
		break;
	}
}

static boolean inside(
	float const box[4],
	short x,
	short y)
{
	return box[2] > box[0] && x >= box[0] && x < box[2] && y >= box[1] && y < box[3];
}

/* the row under a point, NONE none */
static short row_at(
	short x,
	short y)
{
	short row;

	if (x < ROW_X || x >= ROW_X + 232.0f)
		return NONE;
	for (row = 0; row < NUMBER_OF_ROWS; row++)
	{
		if (row_shown(row) && y >= row_top(row) && y < row_top(row) + 32.0f)
			return row;
	}
	return NONE;
}

static void settings_pointer(
	struct halo_ui_pointer const *pointer)
{
	short row;

	if (pointer->right_clicks)
	{
		settings_back();
		return;
	}
	if (pointer->wheel_steps)
		settings_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	if (pointer->moved && !pointer->touch &&
		(pointer->x != menu_settings.pointer_x || pointer->y != menu_settings.pointer_y))
	{
		menu_settings.pointer_x = pointer->x;
		menu_settings.pointer_y = pointer->y;
		row = row_at(pointer->x, pointer->y);
		if (row != NONE && row != menu_settings.row)
		{
			menu_settings.row = row;
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
	}
	if (!pointer->left_clicks)
		return;
	if (inside(menu_settings.cancel, pointer->click_x, pointer->click_y))
	{
		settings_back();
		return;
	}
	row = row_at(pointer->click_x, pointer->click_y);
	if (row != NONE)
		menu_settings.row = row;
	if (row != NONE || inside(menu_settings.select, pointer->click_x, pointer->click_y))
		settings_choose();
}

/* text with "\n" between its lines, at size, line apart; a line wider than
width broken at its last space that fits */
static void text_lines(
	char const *text,
	float x,
	float y,
	float size,
	float line,
	float width,
	float bottom,
	unsigned int color)
{
	char shown[160];
	int used = 0;

	shown[0] = '\0';
	for (;;)
	{
		/* the next word (up to a space, a line's end or the text's) */
		int length = (int)strcspn(text, " \n");
		char candidate[160];

		snprintf(candidate, sizeof(candidate), "%s%s%.*s", shown, used ? " " : "", length, text);
		if (used && ui_overlay_text_width(UI_FONT_MENU, size, candidate) > width)
		{
			if (y + line > bottom)
				return;
			ui_overlay_text(UI_FONT_MENU, size, x, y, UI_ALIGN_LEFT, color, shown);
			y += line;
			snprintf(shown, sizeof(shown), "%.*s", length, text);
		}
		else
			snprintf(shown, sizeof(shown), "%s", candidate);
		used = 1;
		text += length;
		if (*text == ' ')
		{
			text++;
			continue;
		}
		/* (a line past the bottom is cut, as the widget's box cuts it) */
		if (y + line > bottom)
			return;
		ui_overlay_text(UI_FONT_MENU, size, x, y, UI_ALIGN_LEFT, color, shown);
		y += line;
		shown[0] = '\0';
		used = 0;
		if (!*text)
			break;
		text++;
	}
}

/* a prompt as the menus' bar has it: the button, then "=WORD"; its place */
static float prompt(
	int glyph,
	char const *word,
	float x,
	float box[4])
{
	float width = ui_overlay_button(glyph, UI_PROMPT_BUTTON_SIZE, x, PROMPT_Y + 1.0f, 0xFFFFFFFF) + 2.0f;

	width += ui_overlay_text_glow(UI_FONT_MENU, PROMPT_TEXT, x + width, PROMPT_Y - 1.0f, UI_ALIGN_LEFT, COLOR_TEXT,
		0x2896FF50, "=") - 2.5f;
	width += ui_overlay_text_glow(UI_FONT_MENU, PROMPT_TEXT, x + width, PROMPT_Y - 1.0f, UI_ALIGN_LEFT, COLOR_TEXT,
		0x2896FF50, word);
	box[0] = x - 2.0f;
	box[1] = PROMPT_Y - 4.0f;
	box[2] = x + width + 2.0f;
	box[3] = PROMPT_Y + 20.0f;
	return width;
}

extern struct menu_screen_class const menu_settings_screen;

static void settings_render(
	void)
{
	struct player_profile *profile = player_ui_get_edit_player_profile();
	struct menu_widget_look look;
	short row, pass, frame, picture_x = 0, picture_y = 0;
	char name[64], words[256];

	/* (the screen's gradient, the menus' title, the panel) */
	/* (a widget draws its bitmap at its own size, or stretched to the
	widget where the widget is larger: the gradient 512 high and the
	window's width, the title 605 wide) */
	if (!menu_picture("pc\\bitmaps\\gradient", 0, -400.0f, 0.0f, 1440.0f, 0.0f, 0xFFFFFFFF))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x000A2080);
	menu_picture("pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\header_edit_profile_settings", 0,
		35.0f, 11.0f, 605.0f, 0.0f, 0xFFFFFFFF);
	/* (the row chosen drawn after the others and after the panel: its frame
	on top of the next row's picture, and its end over the panel's edge, as
	the widgets join a list's chosen item to its panel) */
	for (pass = 0; pass < 2; pass++)
	{
		if (pass == 1)
		{
			/* (the panel over the list's rows, as the widgets draw it after them) */
			menu_picture_in_widget("pc\\bitmaps\\list_field", 0, PANEL_X, PANEL_Y, PANEL_X + 320.0f, PANEL_Y + 362.0f,
				0xFFFFFFFF);
			/* (the Xbox's plasma over its panels; its top left corner square
			where the first row, chosen, joins it there) */
			menu_screens_joined_panel_plasma(PANEL_X + 2.0f, PANEL_Y + 2.0f, 310.0f, 318.0f,
				row_shown(menu_settings.row) && row_top(menu_settings.row) <= PANEL_Y, FALSE);
			menu_picture("pc\\bitmaps\\blue", 0, 64.0f, 364.0f, 192.0f, 2.0f, 0xFFFFFFFF);
		}
		for (row = 0; row < NUMBER_OF_ROWS; row++)
		{
			boolean lit = row == menu_settings.row;
			float top = row_top(row);

			if (!row_shown(row) || lit != (pass == 1))
				continue;
			menu_picture(rows[row].bitmap, lit ? 1 : 0, ROW_X, top, 0.0f, 0.0f, 0xFFFFFFFF);
			if (lit)
				/* (on to the row's end, under the panel's edge: the row's
				picture is drawn over the panel's plasma there) */
				menu_screens_tab_plasma(ROW_X, top, ROW_X + 232.0f, top + 32.0f);
			/* (its widget's text, white with the focus) */
			if (!pc_menu_widget_look(rows[row].widget, &look) ||
				!menu_widget_text(&look, 0.0f, top - look.y0, lit ? look.focus_color : 0, rows[row].label))
			{
				ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, ROW_X + ROW_TEXT_X, top + ROW_TEXT_Y, UI_ALIGN_LEFT,
					lit ? COLOR_LIT : COLOR_TEXT, rows[row].label);
			}
		}
	}
	/* the row's picture (CONTROLS': the profile's button settings), and
	ABOUT's words in its place */
	frame = menu_settings.row == _row_controls ? pc_menu_settings_gamepad_frame() : rows[menu_settings.row].frame;
	/* (the description's picture, where its widget has it in the description;
	Halo PC's picture of the row instead, from the player's ui.map, as the
	widgets draw it: one to a texel from its top left, cut at the picture's
	edges) */
	{
		char const *child;
		short pc_frame = pc_menu_settings_pc_frame(frame);
		boolean placed = pc_menu_widget_look(SETTINGS "picture", &look) &&
			pc_menu_widget_child(SETTINGS "description", 1, &child, &picture_x, &picture_y);

		if (pc_frame != NONE)
		{
			menu_picture_bitmap(ui_map_list_picture(pc_frame), pc_frame, (short)PICTURE_WIDTH, (short)PICTURE_HEIGHT,
				placed ? look.x0 + picture_x : PICTURE_X, placed ? look.y0 + picture_y : PICTURE_Y, PICTURE_WIDTH,
				PICTURE_HEIGHT, 0xFFFFFFFF);
		}
		else if (placed)
		{
			menu_widget_picture(&look, frame, picture_x, picture_y, 0xFFFFFFFF);
		}
		else
		{
			menu_picture_in_widget(PICTURES, frame, PICTURE_X, PICTURE_Y, PICTURE_X + PICTURE_WIDTH,
				PICTURE_Y + PICTURE_HEIGHT, 0xFFFFFFFF);
		}
	}
	if (menu_settings.row == _row_about)
	{
		char about[640];

		pc_menu_settings_about_text(about, sizeof(about));
		if (!pc_menu_widget_look(SETTINGS "about_text", &look) || !menu_widget_text(&look, picture_x, picture_y, 0, about))
			text_lines(about, PICTURE_X + 6.0f, PICTURE_Y + ABOUT_TOP, ABOUT_SIZE, ABOUT_LINE, 270.0f, PICTURE_Y + PICTURE_HEIGHT,
				COLOR_TEXT);
	}
	/* (the row's words and "Current Profile:": its description's string) */
	if (!pc_menu_widget_look(SETTINGS "description_text", &look) ||
		!pc_menu_widget_string(SETTINGS "description_text", rows[menu_settings.row].frame, words, (int)sizeof(words)) ||
		!menu_widget_text(&look, 0.0f, 0.0f, 0, words))
	{
		text_lines(rows[menu_settings.row].words, WORDS_X, WORDS_Y, TEXT_SIZE, WORDS_LINE, 296.0f, 480.0f, COLOR_TEXT);
		ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, WORDS_X, WORDS_Y + 3.0f * WORDS_LINE, UI_ALIGN_LEFT, COLOR_TEXT,
			"Current Profile:");
	}
	name[0] = '\0';
	if (profile)
	{
		short index;

		for (index = 0; index < (short)sizeof(name) - 1 && profile->player_name[index]; index++)
			name[index] = profile->player_name[index] < 0x80 ? (char)profile->player_name[index] : '?';
		name[index] = '\0';
	}
	if (!pc_menu_widget_look(PROFILE_EDIT "profile_label", &look) ||
		!menu_widget_text(&look, NAME_X - 10.0f, NAME_Y, 0, name))
	{
		ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, NAME_X, NAME_Y, UI_ALIGN_LEFT, COLOR_NAME, name);
	}
	/* (where the widgets' prompts are drawn: their key caps move them) */
	{
		char const *const words[2] = { "cancel", "select" };
		float places[2][4];

		if (menu_screens_prompts(menu_settings_screen.tag_name, words, 2, places))
		{
			memcpy(menu_settings.cancel, places[0], sizeof(places[0]));
			memcpy(menu_settings.select, places[1], sizeof(places[1]));
		}
		else
		{
			prompt(UI_BUTTON_B, "CANCEL", 330.0f, menu_settings.cancel);
			prompt(UI_BUTTON_A, "SELECT", 474.0f, menu_settings.select);
		}
	}
}

struct menu_screen_class const menu_settings_screen =
{
	"pc\\chupathingy\\settings\\profile_edit_screen",
	"settings",
	FALSE,
	settings_open,
	settings_press,
	settings_pointer,
	settings_render,
	NULL,
	NULL,
};

/* ---------- the saving question: ce/error.xml's warning_saving_file_screen */

static void saving_open(
	void)
{
	menu_settings.saving_time = 0;
}

static void saving_press(
	short button)
{
	/* (its B and BACK do nothing; it closes itself) */
	(void)button;
}

static void saving_pointer(
	struct halo_ui_pointer const *pointer)
{
	(void)pointer;
}

static void saving_render(
	void)
{
	unsigned long shown = menu_screens_open_time();
	unsigned int alpha = 0xFF;

	if (shown >= SAVING_SHOWN + SAVING_FADE)
	{
		menu_screens_close();
		return;
	}
	if (shown > SAVING_SHOWN)
		alpha = (unsigned int)(0xFF * (SAVING_SHOWN + SAVING_FADE - shown) / SAVING_FADE);
	if (!menu_picture("pc\\bitmaps\\semi_transparent_grey", 0, -400.0f, 0.0f, 1440.0f, 480.0f, 0xFFFFFF00 | alpha))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x00000080 * alpha / 0xFF);
	menu_picture_in_widget("pc\\bitmaps\\alert_bkd", 0, 192.0f, 176.0f, 448.0f, 336.0f, 0xFFFFFF00 | alpha);
	/* (its header's widget at 201, 180; its text box's text from 201, 212) */
	menu_text_at(FALSE, 201.0f, 180.0f, 170.0f, UI_ALIGN_LEFT, (COLOR_TEXT & 0xFFFFFF00) | alpha, "SAVING...");
	menu_text_at(FALSE, 201.0f, 212.0f, 247.0f, UI_ALIGN_LEFT, (COLOR_TEXT & 0xFFFFFF00) | alpha,
		"Saving... one moment\nplease.");
}

struct menu_screen_class const menu_saving_screen =
{
	"pc\\error\\warning_saving_file_screen",
	"saving",
	FALSE,
	saving_open,
	saving_press,
	saving_pointer,
	saving_render,
	NULL,
	NULL,
};

#endif
