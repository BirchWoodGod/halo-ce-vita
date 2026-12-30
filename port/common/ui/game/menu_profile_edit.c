/*
MENU_PROFILE_EDIT.C

The Chupathingy menus' CHANGE NAME and CHANGE COLOR on the overlay (issue
#1935), in place of ce/'s name_edit and color_edit widgets while
display.menus_engine is "overlay". SETTINGS' rows open them, and SETTINGS
comes back when they close.

CHANGE NAME is the virtual keyboard on the profile's name, as "player
profile change name" opens it: the keyboard draws itself and covers the
screen, so the screen under it (profile_name_screen, a gradient and a title
the keyboard hides) drew nothing of its own, and closed as the keyboard did.
This does the same with no widgets.

CHANGE COLOR (MULTIPLAYER COLOR) looks as its widgets did: the title, the
list of the game's colors (11 rows of 18: it scrolls at its ends) with the
arrows on the color chosen, the panel with its name and the Spartan in it,
the OK and BACK buttons and the current profile's name. A (Start, Enter) on
a color or OK sets it on the profile being edited ("color picker select
color") and goes back; BACK, B (Back, Escape) go back with it unchanged.
Down past the last color goes to the buttons, left and right between them;
down from them goes back to the first color. The pointer picks a row or a
button, a click is A, a right click B, the wheel moves the choice.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "input/input.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "interface/virtual_keyboard.h"
#include "saved games/player_profile.h"
#include "tag_files/tag_groups.h"
#include "text/text_group.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"

#include <stdio.h>
#include <string.h>

boolean ui_widget_port_run_function(char const *name);
void pc_menu_current_profile_name(char *text, int size);
boolean pc_menu_profile_edit_begin(void);
char const *config_string(char const *name);
void platform_log(char const *format, ...);

enum
{
	SOUND_CURSOR = 1,
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,
	SOUND_ERROR = 4,

	OPEN_SETTLE = 300,

	COLOR_COUNT = 18,
	COLOR_ROWS = 11,

	/* the choices after the colors: the buttons */
	_choice_ok = COLOR_COUNT,
	_choice_back,
};

/* ---------- CHANGE NAME */

static void name_open(
	void)
{
	/* ("player profile change name": from SETTINGS' row it already ran;
	debug.menu_open's "settings/name" begins editing as the row's screen) */
	if (!player_ui_get_edit_player_profile() && !strcmp(config_string("debug.menu_open"), "settings/name"))
		pc_menu_profile_edit_begin();
	if (!virtual_keyboard_active() && !ui_widget_port_run_function("player profile change name"))
	{
		platform_log("menus: CHANGE NAME: the keyboard didn't open");
		menu_screens_close();
	}
}

/* each frame before the input (none while the keyboard is up: it takes it
first): the keyboard done, the screen goes too, as profile_name_screen
closed itself */
static boolean name_process(
	void)
{
	if (!virtual_keyboard_active())
		menu_screens_close();
	return TRUE;
}

static void name_press(
	short button)
{
	(void)button;
}

static void name_pointer(
	struct halo_ui_pointer const *pointer)
{
	(void)pointer;
}

static void name_render(
	void)
{
	/* (the keyboard covers it) */
}

struct menu_screen_class const menu_name_screen =
{
	"pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\name_edit\\profile_name_screen",
	"settings/name",
	FALSE,
	name_open,
	name_press,
	name_pointer,
	name_render,
	NULL,
	name_process,
};

/* ---------- CHANGE COLOR */

/* the look: color_edit.xml's places (640 by 480) */
#define LIST_X 20.0f
#define LIST_Y 73.0f
#define ROW_SPACING 30.0f
#define ROW_WIDTH 390.0f
#define ROW_HEIGHT 28.0f
#define ROW_TEXT_X (LIST_X + 25.0f)
#define ROW_TEXT_WIDTH 330.0f
#define ROW_TEXT_Y 3.0f
#define TEXT_SIZE 21.2f
#define SMALL_SIZE 15.6f
#define PANEL_X 400.0f
#define PANEL_Y 73.0f
#define NAME_X 437.0f
#define NAME_Y 87.0f
#define NAME_WIDTH 147.0f
#define SPARTAN_X 443.0f
#define SPARTAN_Y 108.0f
#define SPARTAN_WIDTH 143.0f
#define SPARTAN_HEIGHT 294.0f
#define BUTTON_Y 415.0f
#define BUTTON_WIDTH 128.0f
#define BUTTON_HEIGHT 24.0f
#define OK_X 380.0f
#define BACK_X 510.0f
#define PROFILE_X 14.0f
#define PROFILE_Y 446.0f
#define COLOR_TEXT 0x2896FFFF
#define COLOR_BUTTON_TEXT 0xCCCCCCFF
#define COLOR_BUTTON_LIT 0xFFFFFFFF
#define COLOR_SHADOW 0x000000B0
#define COLOR_PROFILE 0xCCCCCCFF

#define COLOR_WIDGETS "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\"
#define COLORS_LIST "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\colors_list"
#define CAPTIONS_LIST "pc\\strings\\common_button_captions"

static struct
{
	/* the color on the first row, and the choice: a color or a button */
	short first;
	short choice;
	/* the color the panel shows (the last chosen: the buttons keep it) */
	short color;
	short pointer_x, pointer_y;
} menu_color;

/* a string of our lists, in ASCII */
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
		text[used++] = *string < 0x80 ? (char)*string : '?';
	if (size > 0)
		text[used] = '\0';
}

/* the first row kept so the choice is on the list, off its ends while
there are colors past them (as the widgets' list moved) */
static void color_scroll(
	void)
{
	short color = menu_color.choice;

	if (color >= COLOR_COUNT)
		return;
	menu_color.color = color;
	if (color < menu_color.first)
		menu_color.first = color;
	else if (color >= menu_color.first + COLOR_ROWS)
		menu_color.first = (short)(color - COLOR_ROWS + 1);
}

static void color_open(
	void)
{
	struct player_profile *profile;

	/* (debug.menu_open's "settings/color", to look at it: editing begun as
	SETTINGS has it) */
	if (!player_ui_get_edit_player_profile() && !strcmp(config_string("debug.menu_open"), "settings/color"))
		pc_menu_profile_edit_begin();
	profile = player_ui_get_edit_player_profile();
	memset(&menu_color, 0, sizeof(menu_color));
	if (!profile)
	{
		platform_log("menus: CHANGE COLOR with no profile being edited: closed");
		menu_screens_close();
		return;
	}
	/* ("color picker menu initialize": on the profile's color, in the
	list's middle where it can be) */
	menu_color.color = menu_color.choice = (short)PIN(profile->primary_color_index, 0, COLOR_COUNT - 1);
	menu_color.first = (short)PIN(menu_color.color - COLOR_ROWS / 2, 0, COLOR_COUNT - COLOR_ROWS);
}

static void color_back(
	void)
{
	ui_play_audio_feedback_sound(SOUND_BACK);
	menu_screens_close();
}

static void color_accept(
	void)
{
	struct player_profile *profile = player_ui_get_edit_player_profile();

	if (menu_screens_open_time() < OPEN_SETTLE)
		return;
	if (menu_color.choice == _choice_back)
	{
		color_back();
		return;
	}
	/* ("color picker select color", then back) */
	if (!profile)
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return;
	}
	profile->primary_color_index = menu_color.color;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	menu_screens_close();
}

static void color_move(
	short choice)
{
	if (choice == menu_color.choice)
		return;
	menu_color.choice = choice;
	color_scroll();
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

static void color_press(
	short button)
{
	short choice = menu_color.choice;

	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		color_accept();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		color_back();
		break;
	case _gamepad_binary_button_dpad_up:
		color_move(choice >= COLOR_COUNT ? COLOR_COUNT - 1 : choice > 0 ? choice - 1 : _choice_ok);
		break;
	case _gamepad_binary_button_dpad_down:
		color_move(choice >= COLOR_COUNT ? 0 : choice < COLOR_COUNT - 1 ? choice + 1 : _choice_ok);
		break;
	case _gamepad_binary_button_dpad_left:
	case _gamepad_binary_button_dpad_right:
		if (choice >= COLOR_COUNT)
			color_move(choice == _choice_ok ? _choice_back : _choice_ok);
		break;
	default:
		break;
	}
}

/* what is under a point: a color (on its row), a button, or NONE */
static short color_at(
	short x,
	short y)
{
	short row;

	if (y >= BUTTON_Y && y < BUTTON_Y + BUTTON_HEIGHT)
	{
		if (x >= OK_X && x < OK_X + BUTTON_WIDTH)
			return _choice_ok;
		if (x >= BACK_X && x < BACK_X + BUTTON_WIDTH)
			return _choice_back;
		return NONE;
	}
	if (x < LIST_X || x >= LIST_X + ROW_WIDTH || y < LIST_Y)
		return NONE;
	row = (short)((y - LIST_Y) / ROW_SPACING);
	if (row >= COLOR_ROWS || y - LIST_Y - row * ROW_SPACING >= ROW_HEIGHT)
		return NONE;
	return (short)(menu_color.first + row);
}

static void color_pointer(
	struct halo_ui_pointer const *pointer)
{
	short choice;

	if (pointer->right_clicks)
	{
		color_back();
		return;
	}
	if (pointer->wheel_steps)
		color_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	if (pointer->moved && !pointer->touch &&
		(pointer->x != menu_color.pointer_x || pointer->y != menu_color.pointer_y))
	{
		menu_color.pointer_x = pointer->x;
		menu_color.pointer_y = pointer->y;
		/* (a row at the list's ends doesn't move it: the wheel does) */
		choice = color_at(pointer->x, pointer->y);
		if (choice != NONE && choice != menu_color.choice)
		{
			menu_color.choice = choice;
			if (choice < COLOR_COUNT)
				menu_color.color = choice;
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
	}
	if (!pointer->left_clicks)
		return;
	choice = color_at(pointer->click_x, pointer->click_y);
	if (choice == NONE)
		return;
	menu_color.choice = choice;
	if (choice < COLOR_COUNT)
		menu_color.color = choice;
	color_accept();
}

/* text with the widgets' drop shadow under it */
static void shadowed_text(
	int font,
	float size,
	float x,
	float y,
	int align,
	unsigned int color,
	char const *text)
{
	ui_overlay_text(font, size, x + 1.0f, y + 1.0f, align, COLOR_SHADOW, text);
	ui_overlay_text(font, size, x, y, align, color, text);
}

/* a bitmap as a widget from x, y, width by height draws it: one to a texel
from its top left, stretched to the widget where the widget is larger, cut
where it is smaller (the arrows: 16 by 16 in a widget 6 by 28) */
static void widget_picture(
	char const *name,
	short index,
	float x,
	float y,
	float width,
	float height)
{
	short bitmap_width, bitmap_height;
	float across = 1.0f, down = 1.0f;

	if (!menu_picture_size(name, index, &bitmap_width, &bitmap_height) || bitmap_width <= 0 || bitmap_height <= 0)
		return;
	if (width < bitmap_width)
		across = width / bitmap_width;
	if (height < bitmap_height)
		down = height / bitmap_height;
	menu_picture_part(name, index, 0.0f, 0.0f, across, down, x, y, width, height, 0xFFFFFFFF);
}

static void button_render(
	short choice,
	float x,
	short caption)
{
	char text[32];

	menu_picture_in_widget("pc\\bitmaps\\text_button_background", 0, x, BUTTON_Y, x + BUTTON_WIDTH,
		BUTTON_Y + BUTTON_HEIGHT, 0xFFFFFFFF);
	/* (the button chosen: its lit frame over it) */
	if (menu_color.choice == choice)
	{
		menu_picture_in_widget("pc\\bitmaps\\text_button_background", 1, x, BUTTON_Y, x + BUTTON_WIDTH,
			BUTTON_Y + BUTTON_HEIGHT, 0xFFFFFFFF);
	}
	list_string(CAPTIONS_LIST, caption, text, sizeof(text));
	/* (as OK's widget draws its caption: white, the menus' white) */
	{
		struct menu_widget_look look;

		if (pc_menu_widget_look(COLOR_WIDGETS "color_select_button_ok", &look))
			menu_widget_text(&look, x, BUTTON_Y, menu_color.choice == choice ? look.focus_color : look.text_color, text);
		else
			shadowed_text(UI_FONT_MENU_SMALL, SMALL_SIZE, x + BUTTON_WIDTH / 2.0f, BUTTON_Y + 3.3f, UI_ALIGN_CENTER,
				menu_color.choice == choice ? COLOR_BUTTON_LIT : COLOR_BUTTON_TEXT, text);
	}
}

static void color_render(
	void)
{
	short row;
	char text[64];

	if (!menu_picture("pc\\bitmaps\\gradient", 0, -400.0f, 0.0f, 1440.0f, 0.0f, 0xFFFFFFFF))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x000A2080);
	menu_picture_in_widget("pc\\bitmaps\\sel_list_desc_bkd", 0, PANEL_X, PANEL_Y, PANEL_X + 240.0f, PANEL_Y + 405.0f,
		0xFFFFFFFF);
	for (row = 0; row < COLOR_ROWS; row++)
	{
		float top = LIST_Y + row * ROW_SPACING;
		short color = (short)(menu_color.first + row);

		menu_picture_in_widget(row ? "pc\\bitmaps\\sel_list_item_bkd" : "pc\\bitmaps\\sel_list_item_bkd_top", 0, LIST_X,
			top, LIST_X + ROW_WIDTH, top + ROW_HEIGHT, 0xFFFFFFFF);
		list_string(COLORS_LIST, color, text, sizeof(text));
		/* (as the row's text widget, new_select's list_item_text, draws it) */
		menu_text_at(FALSE, ROW_TEXT_X + ROW_TEXT_WIDTH / 2.0f, top + ROW_TEXT_Y, ROW_TEXT_WIDTH, UI_ALIGN_CENTER,
			COLOR_TEXT, text);
		if (color == menu_color.choice)
		{
			short arrow;

			menu_screens_focus_plasma(LIST_X, top, LIST_X + ROW_WIDTH, top + ROW_HEIGHT);

			for (arrow = 0; arrow < 3; arrow++)
			{
				widget_picture("pc\\bitmaps\\arrow_sm_right", 0, LIST_X + 8.0f + 6.0f * arrow, top + 4.0f, 6.0f, ROW_HEIGHT);
				widget_picture("pc\\bitmaps\\arrow_sm_left", 0, LIST_X + 355.0f + 6.0f * arrow, top + 4.0f, 6.0f, ROW_HEIGHT);
			}
		}
	}
	/* (the panel: the color's name over the Spartan in it) */
	menu_picture_in_widget("pc\\bitmaps\\spinner_list_3_wide_item_background", 0, 428.0f, 77.0f, 590.0f, 403.0f,
		0xFFFFFFFF);
	list_string(COLORS_LIST, menu_color.color, text, sizeof(text));
	menu_text_at(FALSE, NAME_X + NAME_WIDTH / 2.0f, NAME_Y, NAME_WIDTH, UI_ALIGN_CENTER, COLOR_TEXT, text);
	menu_picture_in_widget("ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\"
		"player_color_marine_large", menu_color.color, SPARTAN_X, SPARTAN_Y, SPARTAN_X + SPARTAN_WIDTH,
		SPARTAN_Y + SPARTAN_HEIGHT, 0xFFFFFFFF);
	menu_picture("pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\header_profile_color", 0,
		35.0f, 11.0f, 605.0f, 0.0f, 0xFFFFFFFF);
	button_render(_choice_ok, OK_X, 1);
	button_render(_choice_back, BACK_X, 0);
	pc_menu_current_profile_name(text, sizeof(text));
	{
		struct menu_widget_look look;

		/* (the main menu's current profile name's widget) */
		if (pc_menu_widget_look("pc\\main_menu\\current_profile_name", &look))
			menu_widget_text(&look, 0.0f, 0.0f, 0, text);
		else
			shadowed_text(UI_FONT_MENU, TEXT_SIZE, PROFILE_X, PROFILE_Y, UI_ALIGN_LEFT, COLOR_PROFILE, text);
	}
}

struct menu_screen_class const menu_color_screen =
{
	"pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\color_select_screen",
	"settings/color",
	FALSE,
	color_open,
	color_press,
	color_pointer,
	color_render,
	NULL,
	NULL,
};

#endif
