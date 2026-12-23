/*
MENU_PROFILES.C

The Chupathingy menus' PROFILES (SELECT PROFILE) on the overlay (issue
#1935), in place of chupathingy/profiles.xml's widgets while
display.menus_engine is "overlay", with the questions and the notice that
belong to it. The same look: the title, the list of profiles in the Xbox's
list items (Create New Profile after them, and DELTA where Delta Profile
shows), the panel beside them with the card of the row chosen, and the
prompts (Y=CREATE NEW, X=DELETE, B=BACK, A=SELECT). A profile's card has
its name, its Spartan in its color, its controls, the difficulty it
finished the campaign on, its current level and its "Delta:" line; DELTA's
has the Delta Profile summary beside player 1's Spartan.

The rows do what their widgets did (menu_functions.c runs the same list):
- A on a profile makes it player 1's ("profile manager select") and goes
  back to the main menu.
- A on Create New Profile asks first (the ATTENTION question, "empty player
  profile slot", OK or CANCEL); its OK, or Y anywhere, opens the virtual
  keyboard on a free name, and the profile is made with the name typed and
  made player 1's (CREATING notice, then the list on it). Unlike the
  widgets' (which named the campaign's first level for a game the Profiles
  screen never starts), nothing else changes.
- A on DELTA opens Delta Profile's screen; PROFILES comes back after it.
- X on a profile asks ("Are you sure you wish to delete this profile?") and
  deletes it on A; B cancels.
- B goes back to the main menu.
The widgets drew their questions over a black screen (theirs replaced the
list); these are drawn over the list, under the shade, as QUIT's is. The
pointer picks a row, a click is A, a right click B, the wheel moves the
choice.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "input/input.h"
#include "interface/event_manager.h"
#include "interface/ui_widget.h"
#include "interface/virtual_keyboard.h"
#include "tag_files/tag_groups.h"
#include "text/text_group.h"
#include "../src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"

#include <stdio.h>
#include <string.h>

void platform_log(char const *format, ...);

enum
{
	SOUND_CURSOR = 1,
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,
	SOUND_ERROR = 4,

	OPEN_SETTLE = 300,
	/* the creating notice: up this long, then fading this long (its
	widget's auto_close and auto_close_fade) */
	CREATING_SHOWN = 1000,
	CREATING_FADE = 500,

	MAXIMUM_ROWS = 11,
};

enum
{
	_mode_list,
	/* the ATTENTION question of Create New Profile */
	_mode_empty,
	_mode_delete,
	_mode_keyboard,
	_mode_creating,
};

enum
{
	_button_ok,
	_button_cancel,
};

/* the look: profiles.xml's places (640 by 480) */
#define ROW_X 51.0f
#define ROW_Y 78.0f
#define ROW_SPACING 30.0f
#define ROW_WIDTH 232.0f
#define ROW_HEIGHT 32.0f
#define ROW_TEXT_X 13.0f
#define ROW_TEXT_Y 5.0f
#define TEXT_SIZE 21.2f
#define SMALL_SIZE 15.6f
#define SMALL_LINE 17.0f
#define PANEL_X 275.0f
#define PANEL_Y 78.0f
#define PANEL_WIDTH 320.0f
#define PANEL_HEIGHT 362.0f
#define KIND_X 294.0f
#define KIND_Y 88.0f
#define NAME_X (363.0f + 147.0f / 2.0f)
#define NAME_Y 112.0f
#define SPARTAN_X 298.0f
#define SPARTAN_Y 140.0f
#define SPARTAN_WIDTH 112.0f
#define SPARTAN_HEIGHT 136.0f
#define DATA_X 430.0f
#define DATA_Y 142.0f
#define DATA_VALUE_X 6.0f
#define HELP_X 294.0f
#define HELP_Y 330.0f
#define DELTA_LINE_Y 300.0f
#define DELTA_X 400.0f
#define DELTA_WIDTH 180.0f
#define DELTA_TITLE_Y 124.0f
#define PROMPT_Y 418.0f
#define PROMPT_TEXT 20.7f
#define DIALOG_X 192.0f
#define DIALOG_Y 176.0f
#define DIALOG_HEADER_X 205.0f
#define DIALOG_HEADER_Y 180.0f
#define DIALOG_TEXT_X 205.0f
#define DIALOG_TEXT_Y 212.0f
#define DIALOG_LINE 21.0f
#define BUTTON_X 194.0f
#define BUTTON_Y 309.0f
#define BUTTON_WIDTH 128.0f
#define BUTTON_HEIGHT 24.0f
#define COLOR_TEXT 0x2896FFFF
#define COLOR_WHITE 0xFFFFFFFF
#define COLOR_BUTTON_TEXT 0xCCCCCCFF
#define COLOR_SHADOW 0x000000B0

#define HEADER "pc\\main_menu\\player_profiles_select\\header_select_profile"
/* the widgets the screen of widgets draws its text with (chupathingy/
profiles.xml, ce/main_menu.player_profiles_select.xml) */
#define PROFILES "pc\\chupathingy\\profiles\\"
#define SELECT "pc\\main_menu\\player_profiles_select\\"
#define LEVELS_LIST "pc\\main_menu\\map_list"
#define DIFFICULTIES_LIST "pc\\main_menu\\player_profiles_select\\difficulty_names"
#define CAPTIONS_LIST "pc\\strings\\common_button_captions"

static short const delta_row_top[MENU_PROFILE_DELTA_ROWS] = { 150, 172, 189, 206, 223 };

static struct
{
	short mode;
	unsigned long mode_time;
	short first;
	short button;
	/* the places, for the pointer: the rows shown, the prompts, the
	questions' */
	short rows_shown;
	float create[4], remove[4], back[4], select[4];
	float cancel[4], ok[4];
	short pointer_x, pointer_y;
} menu_profiles;

/* a string of the game's lists, in ASCII (its "\r\n" as "\n") */
static void list_string(
	char const *list,
	short index,
	char *text,
	int size)
{
	long tag = tag_loaded('ustr', list);
	wchar_t const *string = tag != NONE ? unicode_string_list_get_string(tag, index) : NULL;
	int used = 0;

	for (; string && *string && used < size - 1; string++)
	{
		if (*string != '\r')
			text[used++] = *string < 0x80 ? (char)*string : '?';
	}
	if (size > 0)
		text[used] = '\0';
}

static void mode_set(
	short mode)
{
	menu_profiles.mode = mode;
	menu_profiles.mode_time = system_milliseconds();
	menu_profiles.button = _button_ok;
	memset(menu_profiles.cancel, 0, sizeof(menu_profiles.cancel));
	memset(menu_profiles.ok, 0, sizeof(menu_profiles.ok));
	event_manager_flush();
}

static unsigned long mode_age(
	void)
{
	return system_milliseconds() - menu_profiles.mode_time;
}

/* the first row shown kept so the one chosen is on the list */
static void rows_scroll(
	void)
{
	short items = pc_menu_profiles_items();
	short chosen = pc_menu_profiles_chosen();

	if (chosen < menu_profiles.first)
		menu_profiles.first = chosen;
	else if (chosen >= menu_profiles.first + MAXIMUM_ROWS)
		menu_profiles.first = (short)(chosen - MAXIMUM_ROWS + 1);
	menu_profiles.first = (short)PIN(menu_profiles.first, 0, MAX(0, items - MAXIMUM_ROWS));
}

static void profiles_open(
	void)
{
	memset(&menu_profiles, 0, sizeof(menu_profiles));
	pc_menu_profiles_open();
	menu_profiles.first = (short)MAX(0, pc_menu_profiles_chosen() - MAXIMUM_ROWS / 2);
	rows_scroll();
	mode_set(_mode_list);
}

/* back from Delta Profile's screen */
static void profiles_resume(
	void)
{
	rows_scroll();
	mode_set(_mode_list);
}

static void profiles_back(
	void)
{
	ui_play_audio_feedback_sound(SOUND_BACK);
	menu_screens_close();
}

/* Create New Profile: the keyboard on a free name */
static void create_begin(
	void)
{
	if (!ui_widget_port_new_profile_begin(menu_screens_controller()))
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		mode_set(_mode_list);
		return;
	}
	mode_set(_mode_keyboard);
}

static void row_accept(
	void)
{
	struct menu_profile_card card;

	if (menu_screens_open_time() < OPEN_SETTLE)
		return;
	pc_menu_profiles_card(&card);
	switch (card.kind)
	{
	case _menu_profile_row_profile:
		if (!pc_menu_profiles_select(menu_screens_controller()))
		{
			ui_play_audio_feedback_sound(SOUND_ERROR);
			break;
		}
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		menu_screens_close();
		break;
	case _menu_profile_row_new:
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		mode_set(_mode_empty);
		break;
	case _menu_profile_row_delta:
		if (pc_menu_profiles_delta_open())
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		else
			ui_play_audio_feedback_sound(SOUND_ERROR);
		break;
	}
}

static void row_move(
	short direction)
{
	short items = pc_menu_profiles_items();
	short chosen = (short)(pc_menu_profiles_chosen() + direction);

	if (chosen < 0 || chosen >= items)
		return;
	pc_menu_profiles_choose(chosen);
	rows_scroll();
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

static void list_press(
	short button)
{
	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		row_accept();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		profiles_back();
		break;
	case _gamepad_analog_button_y:
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		create_begin();
		break;
	case _gamepad_analog_button_x:
		/* ("request del player profile": a profile's row only) */
		if (pc_menu_profiles_delete_request())
		{
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			mode_set(_mode_delete);
		}
		break;
	case _gamepad_binary_button_dpad_up:
	case _gamepad_binary_button_dpad_down:
		row_move(button == _gamepad_binary_button_dpad_up ? -1 : 1);
		break;
	default:
		break;
	}
}

static void empty_press(
	short button)
{
	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		if (mode_age() < OPEN_SETTLE)
			break;
		if (menu_profiles.button == _button_cancel)
		{
			ui_play_audio_feedback_sound(SOUND_BACK);
			mode_set(_mode_list);
			break;
		}
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		create_begin();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		ui_play_audio_feedback_sound(SOUND_BACK);
		mode_set(_mode_list);
		break;
	case _gamepad_binary_button_dpad_left:
	case _gamepad_binary_button_dpad_right:
	case _gamepad_binary_button_dpad_up:
	case _gamepad_binary_button_dpad_down:
		menu_profiles.button = menu_profiles.button == _button_ok ? _button_cancel : _button_ok;
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		break;
	default:
		break;
	}
}

static void delete_press(
	short button)
{
	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		if (mode_age() < OPEN_SETTLE)
			break;
		/* ("final del player profile") */
		if (pc_menu_profiles_delete())
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		/* (the list read again, on player 1's profile, as the widgets' list
		is when it comes back) */
		pc_menu_profiles_open();
		rows_scroll();
		mode_set(_mode_list);
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		/* ("cancel profile delete") */
		pc_menu_profiles_delete_cancel();
		ui_play_audio_feedback_sound(SOUND_BACK);
		mode_set(_mode_list);
		break;
	default:
		break;
	}
}

static void profiles_press(
	short button)
{
	switch (menu_profiles.mode)
	{
	case _mode_list:
		list_press(button);
		break;
	case _mode_empty:
		empty_press(button);
		break;
	case _mode_delete:
		delete_press(button);
		break;
	default:
		/* (the keyboard's, and the notice's: its B does nothing) */
		break;
	}
}

/* each frame before the input: while the keyboard is up it takes it; once
it closed, the profile made (the notice, then the list on it) or not */
static boolean profiles_process(
	void)
{
	if (menu_profiles.mode == _mode_keyboard)
	{
		short made;

		if (virtual_keyboard_active())
			return TRUE;
		made = ui_widget_port_new_profile_finish();
		if (made == NONE)
		{
			mode_set(_mode_list);
			return TRUE;
		}
		if (!made)
		{
			platform_log("menus: PROFILES: the new profile wasn't made");
			menu_screens_close();
			return TRUE;
		}
		/* (the list read again, on the profile made: player 1's now) */
		pc_menu_profiles_open();
		rows_scroll();
		mode_set(_mode_creating);
		return TRUE;
	}
	if (menu_profiles.mode == _mode_creating)
	{
		if (mode_age() >= CREATING_SHOWN + CREATING_FADE)
			mode_set(_mode_list);
		return TRUE;
	}
	return FALSE;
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

	if (x < ROW_X || x >= ROW_X + ROW_WIDTH || y < ROW_Y)
		return NONE;
	row = (short)((y - ROW_Y) / ROW_SPACING);
	if (row >= menu_profiles.rows_shown || y >= ROW_Y + row * ROW_SPACING + ROW_HEIGHT)
		return NONE;
	return (short)(menu_profiles.first + row);
}

static void profiles_pointer(
	struct halo_ui_pointer const *pointer)
{
	short row;

	if (pointer->right_clicks)
	{
		profiles_press(_gamepad_analog_button_b);
		return;
	}
	if (menu_profiles.mode == _mode_empty || menu_profiles.mode == _mode_delete)
	{
		if (!pointer->left_clicks)
			return;
		if (inside(menu_profiles.cancel, pointer->click_x, pointer->click_y))
		{
			menu_profiles.button = _button_cancel;
			profiles_press(menu_profiles.mode == _mode_delete ? _gamepad_analog_button_b : _gamepad_analog_button_a);
		}
		else if (inside(menu_profiles.ok, pointer->click_x, pointer->click_y))
		{
			menu_profiles.button = _button_ok;
			profiles_press(_gamepad_analog_button_a);
		}
		return;
	}
	if (menu_profiles.mode != _mode_list)
		return;
	if (pointer->wheel_steps)
		row_move(pointer->wheel_steps > 0 ? -1 : 1);
	if (pointer->moved && !pointer->touch &&
		(pointer->x != menu_profiles.pointer_x || pointer->y != menu_profiles.pointer_y))
	{
		menu_profiles.pointer_x = pointer->x;
		menu_profiles.pointer_y = pointer->y;
		row = row_at(pointer->x, pointer->y);
		if (row != NONE && row != pc_menu_profiles_chosen())
		{
			pc_menu_profiles_choose(row);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
	}
	if (!pointer->left_clicks)
		return;
	if (inside(menu_profiles.create, pointer->click_x, pointer->click_y))
		list_press(_gamepad_analog_button_y);
	else if (inside(menu_profiles.remove, pointer->click_x, pointer->click_y))
		list_press(_gamepad_analog_button_x);
	else if (inside(menu_profiles.back, pointer->click_x, pointer->click_y))
		list_press(_gamepad_analog_button_b);
	else if (inside(menu_profiles.select, pointer->click_x, pointer->click_y))
		list_press(_gamepad_analog_button_a);
	else if ((row = row_at(pointer->click_x, pointer->click_y)) != NONE)
	{
		pc_menu_profiles_choose(row);
		list_press(_gamepad_analog_button_a);
	}
}

/* text with "\n" between its lines, line apart; a line wider than width
broken at its last space that fits */
static void text_lines(
	int font,
	float size,
	float x,
	float y,
	float line,
	float width,
	int align,
	unsigned int color,
	char const *text)
{
	char shown[160];
	int used = 0;

	shown[0] = '\0';
	for (;;)
	{
		int length = (int)strcspn(text, " \n");
		char candidate[160];

		snprintf(candidate, sizeof(candidate), "%s%s%.*s", shown, used ? " " : "", length, text);
		if (used && ui_overlay_text_width(font, size, candidate) > width)
		{
			ui_overlay_text(font, size, x, y, align, color, shown);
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
		ui_overlay_text(font, size, x, y, align, color, shown);
		y += line;
		shown[0] = '\0';
		used = 0;
		if (!*text)
			break;
		text++;
	}
}

/* a prompt as the menus' bar has it: the button, then "=WORD"; its place */
static void prompt(
	int glyph,
	char const *word,
	float x,
	float box[4])
{
	float width = ui_overlay_button(glyph, UI_PROMPT_BUTTON_SIZE, x, PROMPT_Y + 1.0f, COLOR_WHITE) + 2.0f;

	width += ui_overlay_text_glow(UI_FONT_MENU, PROMPT_TEXT, x + width, PROMPT_Y - 1.0f, UI_ALIGN_LEFT, COLOR_TEXT,
		0x2896FF50, "=") - 2.5f;
	width += ui_overlay_text_glow(UI_FONT_MENU, PROMPT_TEXT, x + width, PROMPT_Y - 1.0f, UI_ALIGN_LEFT, COLOR_TEXT,
		0x2896FF50, word);
	box[0] = x - 2.0f;
	box[1] = PROMPT_Y - 4.0f;
	box[2] = x + width + 2.0f;
	box[3] = PROMPT_Y + 20.0f;
}

/* text as its widget draws it, at x, y (its offset there), color 0 its own;
the overlay's own where the widget is missing */
static void widget_text(
	char const *widget,
	float x,
	float y,
	unsigned int color,
	char const *text,
	int font,
	float size,
	float fallback_x,
	float fallback_y,
	int align)
{
	struct menu_widget_look look;

	if (!pc_menu_widget_look(widget, &look) || !menu_widget_text(&look, x, y, color, text))
		ui_overlay_text(font, size, fallback_x, fallback_y, align, color ? color : COLOR_TEXT, text);
}

static void card_render(
	void)
{
	struct menu_profile_card card;
	char text[96];

	pc_menu_profiles_card(&card);
	widget_text(PROFILES "kind", KIND_X, KIND_Y, 0, card.kind == _menu_profile_row_delta ? "DELTA" : "HALO PROFILE",
		UI_FONT_MENU, TEXT_SIZE, KIND_X, KIND_Y, UI_ALIGN_LEFT);
	if (card.color != NONE)
	{
		menu_picture_in_widget("ui\\shell\\bitmaps\\colors_sm", card.color, SPARTAN_X, SPARTAN_Y,
			SPARTAN_X + SPARTAN_WIDTH, SPARTAN_Y + SPARTAN_HEIGHT, COLOR_WHITE);
	}
	switch (card.kind)
	{
	case _menu_profile_row_profile:
	{
		float y = DATA_Y;

		widget_text(SELECT "player_profile_right_name", NAME_X - 147.0f / 2.0f, NAME_Y, 0, card.name, UI_FONT_MENU,
			TEXT_SIZE, NAME_X, NAME_Y, UI_ALIGN_CENTER);
		widget_text(SELECT "joystick_controls_label", DATA_X, y, 0, "Controls:", UI_FONT_MENU, TEXT_SIZE, DATA_X, y,
			UI_ALIGN_LEFT);
		widget_text(SELECT "joystick_controls", DATA_X + DATA_VALUE_X, y + 21.0f, 0, card.inverted ? "Inverted" : "Default",
			UI_FONT_MENU_SMALL, SMALL_SIZE, DATA_X + DATA_VALUE_X, y + 21.0f, UI_ALIGN_LEFT);
		if (card.difficulty != NONE)
		{
			list_string(DIFFICULTIES_LIST, card.difficulty, text, sizeof(text));
			widget_text(SELECT "skill_level_label", DATA_X, y + 44.0f, 0, "Difficulty:", UI_FONT_MENU, TEXT_SIZE, DATA_X,
				y + 44.0f, UI_ALIGN_LEFT);
			widget_text(SELECT "skill_level", DATA_X + DATA_VALUE_X, y + 65.0f, 0, text, UI_FONT_MENU_SMALL, SMALL_SIZE,
				DATA_X + DATA_VALUE_X, y + 65.0f, UI_ALIGN_LEFT);
		}
		widget_text(SELECT "current_level_label", DATA_X, y + 89.0f, 0, "Current Level:", UI_FONT_MENU, TEXT_SIZE, DATA_X,
			y + 89.0f, UI_ALIGN_LEFT);
		list_string(LEVELS_LIST, card.level, text, sizeof(text));
		/* (wrapped in its box, as the widget's text is) */
		{
			struct menu_widget_look look;

			if (pc_menu_widget_look(SELECT "current_level", &look))
				menu_text(look.font, DATA_X + DATA_VALUE_X + look.x0, y + 111.0f + look.y0, DATA_X + DATA_VALUE_X + look.x1,
					y + 111.0f + look.y1, look.justification, TRUE, look.text_color, text);
			else
				text_lines(UI_FONT_MENU_SMALL, SMALL_SIZE, DATA_X + DATA_VALUE_X, y + 111.0f, SMALL_LINE, 150.0f,
					UI_ALIGN_LEFT, COLOR_TEXT, text);
		}
		if (card.delta_line[0])
		{
			widget_text(PROFILES "delta_line", HELP_X, DELTA_LINE_Y, 0, card.delta_line, UI_FONT_MENU_SMALL, SMALL_SIZE,
				HELP_X, DELTA_LINE_Y, UI_ALIGN_LEFT);
		}
		widget_text(PROFILES "help", HELP_X, HELP_Y, 0, "Choose a profile.", UI_FONT_MENU, TEXT_SIZE, HELP_X, HELP_Y,
			UI_ALIGN_LEFT);
		break;
	}
	case _menu_profile_row_new:
		widget_text(SELECT "empty_profile_slot_text", DATA_X, DATA_Y, 0, "Create New\nPlayer Profile", UI_FONT_MENU_SMALL,
			SMALL_SIZE, DATA_X + 75.0f, DATA_Y, UI_ALIGN_CENTER);
		widget_text(PROFILES "help", HELP_X, HELP_Y, 0, "Choose a profile.", UI_FONT_MENU, TEXT_SIZE, HELP_X, HELP_Y,
			UI_ALIGN_LEFT);
		break;
	case _menu_profile_row_delta:
	{
		short row;

		if (card.delta_title[0])
		{
			widget_text(PROFILES "delta_title", DELTA_X, DELTA_TITLE_Y, 0, card.delta_title, UI_FONT_MENU, TEXT_SIZE,
				DELTA_X, DELTA_TITLE_Y, UI_ALIGN_LEFT);
		}
		for (row = 0; row < card.delta_rows; row++)
		{
			char label[32], value[32];

			snprintf(label, sizeof(label), PROFILES "delta_label_%d", row);
			snprintf(value, sizeof(value), PROFILES "delta_value_%d", row);
			widget_text(label, DELTA_X, delta_row_top[row], 0, card.delta_label[row], UI_FONT_MENU_SMALL, SMALL_SIZE,
				DELTA_X, delta_row_top[row], UI_ALIGN_LEFT);
			if (card.delta_value[row][0])
			{
				widget_text(value, DELTA_X, delta_row_top[row], 0, card.delta_value[row], UI_FONT_MENU_SMALL, SMALL_SIZE,
					DELTA_X + DELTA_WIDTH, delta_row_top[row], UI_ALIGN_RIGHT);
			}
		}
		break;
	}
	}
}

/* the ATTENTION question's OK and CANCEL, as the Xbox's text buttons */
static void button_render(
	short button,
	float x,
	short caption,
	float box[4])
{
	char text[32];
	boolean lit = menu_profiles.button == button;

	menu_picture_in_widget("pc\\bitmaps\\text_button_background", 0, x, BUTTON_Y, x + BUTTON_WIDTH,
		BUTTON_Y + BUTTON_HEIGHT, COLOR_WHITE);
	if (lit)
	{
		menu_picture_in_widget("pc\\bitmaps\\text_button_background", 1, x, BUTTON_Y, x + BUTTON_WIDTH,
			BUTTON_Y + BUTTON_HEIGHT, COLOR_WHITE);
	}
	list_string(CAPTIONS_LIST, caption, text, sizeof(text));
	/* (as the Xbox's text buttons draw their captions: in the small font,
	centered, two units down) */
	menu_text_at(TRUE, x + BUTTON_WIDTH / 2.0f, BUTTON_Y + 2.0f, BUTTON_WIDTH, UI_ALIGN_CENTER,
		lit ? COLOR_WHITE : COLOR_BUTTON_TEXT, text);
	box[0] = x;
	box[1] = BUTTON_Y;
	box[2] = x + BUTTON_WIDTH;
	box[3] = BUTTON_Y + BUTTON_HEIGHT;
}

/* the ATTENTION question (error/confirm_empty_profile and its OK and
CANCEL buttons) */
static void empty_render(
	void)
{
	if (!menu_picture("pc\\bitmaps\\semi_transparent_grey", 0, -400.0f, 0.0f, 1440.0f, 480.0f, COLOR_WHITE))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x00000080);
	menu_picture("pc\\bitmaps\\alert_bkd", 0, DIALOG_X, DIALOG_Y, 280.0f, 0.0f, COLOR_WHITE);
	/* (error/confirm_empty_profile's header and text box, chupathingy's
	question widgets' places: 201, 180 and from 201, 212) */
	menu_text_at(FALSE, DIALOG_HEADER_X - 4.0f, DIALOG_HEADER_Y, 150.0f, UI_ALIGN_LEFT, COLOR_TEXT, "ATTENTION:");
	menu_text_at(FALSE, DIALOG_TEXT_X - 4.0f, DIALOG_TEXT_Y, 271.0f, UI_ALIGN_LEFT, COLOR_TEXT,
		"You have selected an\nempty player profile\nslot. Would you like to\ncreate a new profile?");
	button_render(_button_ok, BUTTON_X, 1, menu_profiles.ok);
	button_render(_button_cancel, BUTTON_X + BUTTON_WIDTH, 2, menu_profiles.cancel);
}

/* the creating notice (error/warning_creating_player_profile_screen) */
static void creating_render(
	void)
{
	unsigned long shown = mode_age();
	unsigned int alpha = 0xFF;
	unsigned int color;

	if (shown > CREATING_SHOWN)
		alpha = shown >= CREATING_SHOWN + CREATING_FADE ? 0 :
			(unsigned int)(0xFF * (CREATING_SHOWN + CREATING_FADE - shown) / CREATING_FADE);
	color = (COLOR_TEXT & 0xFFFFFF00) | alpha;
	if (!menu_picture("pc\\bitmaps\\semi_transparent_grey", 0, -400.0f, 0.0f, 1440.0f, 480.0f, 0xFFFFFF00 | alpha))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x00000080 * alpha / 0xFF);
	menu_picture("pc\\bitmaps\\alert_bkd", 0, DIALOG_X, DIALOG_Y, 256.0f, 0.0f, 0xFFFFFF00 | alpha);
	menu_text_at(FALSE, DIALOG_HEADER_X - 4.0f, DIALOG_HEADER_Y, 150.0f, UI_ALIGN_LEFT, color, "SAVING...");
	menu_text_at(FALSE, DIALOG_TEXT_X - 4.0f, DIALOG_TEXT_Y, 247.0f, UI_ALIGN_LEFT, color,
		"Creating player profile...\none moment please.");
}

extern struct menu_screen_class const menu_profiles_screen;

static void profiles_render(
	void)
{
	short items, row, pass;
	char text[96];

	/* (the keyboard covers the screen while it's up) */
	if (menu_profiles.mode == _mode_keyboard)
		return;
	if (!menu_picture("pc\\bitmaps\\gradient", 0, -400.0f, 0.0f, 1440.0f, 0.0f, COLOR_WHITE))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x000A2080);
	menu_picture(HEADER, 0, 35.0f, 11.0f, 605.0f, 0.0f, COLOR_WHITE);
	items = pc_menu_profiles_items();
	rows_scroll();
	menu_profiles.rows_shown = (short)MIN(items - menu_profiles.first, MAXIMUM_ROWS);
	/* (the row chosen drawn after the others, its frame on top: the rows
	are 32 high and 30 apart, and the next row covered its bottom edge) */
	for (pass = 0; pass < 2; pass++)
	for (row = 0; row < menu_profiles.rows_shown; row++)
	{
		short item = (short)(menu_profiles.first + row);
		boolean lit = item == pc_menu_profiles_chosen();
		float top = ROW_Y + row * ROW_SPACING;

		if (lit != (pass == 1))
			continue;
		menu_picture_in_widget(row ? "pc\\bitmaps\\list_item_bkd" : "pc\\bitmaps\\list_item_bkd_top", lit ? 1 : 0, ROW_X,
			top, ROW_X + ROW_WIDTH, top + ROW_HEIGHT, COLOR_WHITE);
		if (lit)
			menu_screens_focus_plasma(ROW_X, top, ROW_X + ROW_WIDTH, top + ROW_HEIGHT);
		pc_menu_profiles_row(item, text, sizeof(text));
		widget_text(PROFILES "list_item_text", ROW_X, top, 0, text, UI_FONT_MENU, TEXT_SIZE, ROW_X + ROW_TEXT_X,
			top + ROW_TEXT_Y, UI_ALIGN_LEFT);
	}
	/* (the panel over the list's rows, as the widgets draw it after them,
	and the Xbox's plasma over it) */
	menu_picture_in_widget("pc\\bitmaps\\list_field", 0, PANEL_X, PANEL_Y, PANEL_X + PANEL_WIDTH, PANEL_Y + PANEL_HEIGHT,
		COLOR_WHITE);
	menu_screens_panel_plasma(PANEL_X + 2.0f, PANEL_Y + 2.0f, 310.0f, 318.0f);
	card_render();
	{
		struct menu_profile_card card;
		boolean deletable;
		char const *words[4] = { "create_new", "delete", "back", "select" };
		float places[4][4];

		/* (X=DELETE on a profile's row alone: Create New Profile's and
		DELTA's have nothing to delete) */
		pc_menu_profiles_card(&card);
		deletable = card.kind == _menu_profile_row_profile;
		if (!deletable)
			words[1] = NULL;
		memset(menu_profiles.remove, 0, sizeof(menu_profiles.remove));
		if (menu_screens_prompts(menu_profiles_screen.tag_name, words, 4, places))
		{
			memcpy(menu_profiles.create, places[0], sizeof(places[0]));
			if (deletable)
				memcpy(menu_profiles.remove, places[1], sizeof(places[1]));
			memcpy(menu_profiles.back, places[2], sizeof(places[2]));
			memcpy(menu_profiles.select, places[3], sizeof(places[3]));
		}
		else
		{
			prompt(UI_BUTTON_Y, "CREATE NEW", 18.0f, menu_profiles.create);
			if (deletable)
				prompt(UI_BUTTON_X, "DELETE", 206.0f, menu_profiles.remove);
			prompt(UI_BUTTON_B, "BACK", 335.0f, menu_profiles.back);
			prompt(UI_BUTTON_A, "SELECT", 473.0f, menu_profiles.select);
		}
	}
	switch (menu_profiles.mode)
	{
	case _mode_empty:
		empty_render();
		break;
	case _mode_delete:
		menu_screens_question("ATTENTION",
			"Are you sure you wish\nto delete this profile?\nAll your progress and\nsettings will be lost.", "CANCEL", "OK",
			280.0f, menu_profiles.cancel, menu_profiles.ok, 0xFF);
		break;
	case _mode_creating:
		creating_render();
		break;
	default:
		break;
	}
}

struct menu_screen_class const menu_profiles_screen =
{
	"pc\\chupathingy\\profiles\\screen",
	"profiles",
	FALSE,
	profiles_open,
	profiles_press,
	profiles_pointer,
	profiles_render,
	profiles_resume,
	profiles_process,
};

#endif
