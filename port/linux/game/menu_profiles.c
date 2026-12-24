/*
MENU_PROFILES.C

The Chupathingy menus' PROFILES (SELECT PROFILE) on the overlay (issue
#1935), in place of chupathingy/profiles.xml's widgets while
display.menus_engine is "overlay", with the questions and the notice that
belong to it. The title, the list as cards (menu_profile_cards.h: five at
a time, each profile's with its Spartan's head and shoulders in its color
and its name, then Create New Profile's with the outline and its question
mark, and DELTA's where Delta Profile shows), the panel beside them joined
to the card chosen, and the prompts (Y=CREATE NEW, X=DELETE, B=BACK,
A=SELECT). A profile's panel has its name, its whole Spartan, its controls
(its button layout's name), the difficulty it finished the campaign on, its
current level and its "Delta:" line; DELTA's has the Delta Profile summary
under player 1's Spartan.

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
#include "../src/controller_layout.h"
#include "menu_profile_cards.h"
#include "halo_delta_mark.h"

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

/* the look: the cards' places are menu_profile_cards.h's (640 by 480) */
#define TEXT_SIZE 21.2f
#define SMALL_SIZE 15.6f
#define LARGE_FONT "ui\\large_ui"
#define SMALL_FONT "ui\\small_ui"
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
/* a card's name, and the panel's values (the Xbox card's pale blue) */
#define COLOR_NAME 0x58B8FFFF
#define COLOR_VALUE 0xBDDFFFFF
#define COLOR_EDGE 0x4F9DFFFF
#define COLOR_GLOW 0x3D8BFFFF
/* (a lit panel's fill, ui_overlay_panel's, and its corners) */
#define COLOR_LIT_TOP 0x0B2A5EF0
#define COLOR_LIT_BOTTOM 0x061740F4
#define JOIN_RADIUS 7.0f
#define SPARTAN "ui\\shell\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\player_color_marine_large"
/* (its last frame: Create New Profile's outline) */
#define SPARTAN_EMPTY 18

#define HEADER "pc\\main_menu\\player_profiles_select\\header_select_profile"
/* the widgets the screen of widgets draws its text with (chupathingy/
profiles.xml, ce/main_menu.player_profiles_select.xml) */
#define PROFILES "pc\\chupathingy\\profiles\\"
#define SELECT "pc\\main_menu\\player_profiles_select\\"
#define LEVELS_LIST "pc\\main_menu\\map_list"
#define DIFFICULTIES_LIST "pc\\main_menu\\player_profiles_select\\difficulty_names"
#define CAPTIONS_LIST "pc\\strings\\common_button_captions"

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
	menu_profiles.first = (short)profile_cards_first(menu_profiles.first, pc_menu_profiles_chosen(),
		pc_menu_profiles_items());
}

static void profiles_open(
	void)
{
	memset(&menu_profiles, 0, sizeof(menu_profiles));
	pc_menu_profiles_open();
	menu_profiles.first = (short)MAX(0, pc_menu_profiles_chosen() - PROFILE_CARDS_ROWS / 2);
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
	int row = profile_card_row_at(x, y, menu_profiles.rows_shown);

	return row < 0 ? NONE : (short)(menu_profiles.first + row);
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

/* text in a menu font (LARGE_FONT, SMALL_FONT) from box's top, aligned
(UI_ALIGN_*) and wrapped in it when wrap, as the menus' text widgets draw
it; the overlay's own where the font is missing */
static void card_text(
	char const *font,
	struct profile_card_box const *box,
	int align,
	boolean wrap,
	unsigned int color,
	char const *text)
{
	short justification = align == UI_ALIGN_CENTER ? 2 : align == UI_ALIGN_RIGHT ? 1 : 0;
	boolean small = !strcmp(font, SMALL_FONT);
	float x = align == UI_ALIGN_CENTER ? (box->x0 + box->x1) / 2.0f : align == UI_ALIGN_RIGHT ? box->x1 : box->x0;

	if (!menu_text(font, box->x0, box->y0, box->x1, box->y1, justification, wrap, color, text))
	{
		int ui_font = small ? UI_FONT_MENU_SMALL : UI_FONT_MENU;
		float size = menu_screens_fitted_size(ui_font, small ? SMALL_SIZE : TEXT_SIZE, box->x1 - box->x0, text);

		ui_overlay_text(ui_font, size, x, box->y0, align, color, text);
	}
}

/* the lines a value takes in its box: 1, or 2 when menu_text wraps it (it
breaks a line wider than the box, less 2) */
static int value_lines(
	char const *text)
{
	struct profile_card_box box;

	if (!text[0])
		return 0;
	profile_card_panel_box(&box);
	return menu_text_width(SMALL_FONT, text) > box.x1 - box.x0 - 2.0f * PROFILE_VALUE_MARGIN - 2.0f ? 2 : 1;
}

/* the Spartan of color (SPARTAN_EMPTY: Create New Profile's outline), the
share of its art source gives (texels), in box */
static void spartan_render(
	short color,
	struct profile_card_box const *source,
	struct profile_card_box const *box)
{
	short width, height;

	if (box->x1 <= box->x0 || box->y1 <= box->y0 || !menu_picture_size(SPARTAN, color, &width, &height) || width <= 0 ||
		height <= 0)
	{
		return;
	}
	menu_picture_part(SPARTAN, color, source->x0 / width, source->y0 / height, source->x1 / width, source->y1 / height,
		box->x0, box->y0, box->x1 - box->x0, box->y1 - box->y0, COLOR_WHITE);
}

/* the Delta mark (halo_delta_mark.h's triangle, the verified names' mark)
in a soft glow of the menus' blue, as the menus' DELTA is drawn: MARK_SIZE
pixels square, the mark MARK_HEIGHT high in its middle. Two looks: lit (the
row chosen: white, its glow brighter) and not, made the first time */
enum
{
	MARK_SIZE = 128,
	MARK_HEIGHT = 56,
	MARK_GLOW = 9,
	MARK_ART_KEY = 0x44454C54
};

static unsigned char *delta_mark_pixels(
	boolean lit)
{
	static unsigned char pixels[2][MARK_SIZE * MARK_SIZE * 4];
	static boolean made[2];
	static unsigned char coverage[MARK_SIZE * MARK_SIZE];
	static float glow[2][MARK_SIZE * MARK_SIZE];
	unsigned int mark = lit ? 0xFFFFFF : 0x9FD2FF, halo = 0x3D8BFF;
	float strength = lit ? 1.0f : 0.55f;
	int width = halo_delta_mark_width(MARK_HEIGHT), x, y, pass, i;

	if (made[lit])
		return pixels[lit];
	memset(coverage, 0, sizeof(coverage));
	halo_delta_mark_draw(coverage + (MARK_SIZE - MARK_HEIGHT) / 2 * MARK_SIZE + (MARK_SIZE - width) / 2, width,
		MARK_HEIGHT, MARK_SIZE);
	/* (the glow: the mark blurred, a box blur three times each way) */
	for (i = 0; i < MARK_SIZE * MARK_SIZE; i++)
		glow[0][i] = coverage[i] / 255.0f;
	for (pass = 0; pass < 6; pass++)
	{
		float const *from = glow[pass & 1];
		float *to = glow[!(pass & 1)];
		int across = pass < 3;

		for (y = 0; y < MARK_SIZE; y++)
		for (x = 0; x < MARK_SIZE; x++)
		{
			float sum = 0.0f;
			int step;

			for (step = -MARK_GLOW; step <= MARK_GLOW; step++)
			{
				int u = across ? x + step : x, v = across ? y : y + step;

				if (u >= 0 && v >= 0 && u < MARK_SIZE && v < MARK_SIZE)
					sum += from[v * MARK_SIZE + u];
			}
			to[y * MARK_SIZE + x] = sum / (2 * MARK_GLOW + 1);
		}
	}
	/* (the mark over its glow: straight alpha) */
	for (i = 0; i < MARK_SIZE * MARK_SIZE; i++)
	{
		float m = coverage[i] / 255.0f, g = glow[0][i] * 2.2f * strength, alpha;
		int channel;

		if (g > 1.0f)
			g = 1.0f;
		alpha = m + g * (1.0f - m);
		for (channel = 0; channel < 3; channel++)
		{
			int shift = 16 - 8 * channel;
			float value = alpha > 0.0f ? (((mark >> shift) & 0xFF) * m + ((halo >> shift) & 0xFF) * g * (1.0f - m)) / alpha : 0.0f;

			pixels[lit][i * 4 + channel] = (unsigned char)(value > 255.0f ? 255.0f : value + 0.5f);
		}
		pixels[lit][i * 4 + 3] = (unsigned char)(alpha * 255.0f + 0.5f);
	}
	made[lit] = TRUE;
	return pixels[lit];
}

/* the Delta mark, height high, its middle at x, y */
static void delta_mark_render(
	float x,
	float y,
	float height,
	boolean lit)
{
	float size = height * MARK_SIZE / MARK_HEIGHT;

	ui_overlay_art(MARK_ART_KEY + lit, delta_mark_pixels(lit), MARK_SIZE, MARK_SIZE, x - size / 2.0f, y - size / 2.0f,
		size, size, COLOR_WHITE);
}

/* the panel's Spartan, whole, in its box (as tall as the panel leaves it) */
static void panel_spartan(
	short color,
	struct profile_card_panel const *panel)
{
	struct profile_card_box source;

	profile_card_box_set(&source, 0, 0, PROFILE_ART_WIDTH, PROFILE_ART_HEIGHT);
	spartan_render(color, &source, &panel->picture);
}

/* the panel of the row chosen */
static void card_render(
	void)
{
	struct menu_profile_card card;
	struct profile_card_panel panel;
	int lines[PROFILE_PANEL_DATA] = { 0 };
	char values[PROFILE_PANEL_DATA][96];
	static char const *const labels[PROFILE_PANEL_DATA] = { "Controls:", "Difficulty:", "Current Level:" };
	short row;

	pc_menu_profiles_card(&card);
	memset(values, 0, sizeof(values));
	switch (card.kind)
	{
	case _menu_profile_row_profile:
		profile_card_title_case(controller_layout_preset_title(card.button_preset), values[0], sizeof(values[0]));
		/* (none finished yet: Normal, as the Xbox's card shows it) */
		list_string(DIFFICULTIES_LIST, card.difficulty != NONE ? card.difficulty : 1, values[1], sizeof(values[1]));
		list_string(LEVELS_LIST, card.level, values[2], sizeof(values[2]));
		for (row = 0; row < PROFILE_PANEL_DATA; row++)
		{
			char *end;

			/* (the Xbox's names break where its narrow box needed: "The
			Pillar of\nAutumn"; here one line, wrapped where the panel is too
			narrow) */
			char *to = values[row];

			for (end = values[row]; *end; end++)
			{
				char c = *end == '\n' ? ' ' : *end;

				if (c != ' ' || (to > values[row] && to[-1] != ' '))
					*to++ = c;
			}
			*to = '\0';
			lines[row] = value_lines(values[row]);
		}
		profile_card_panel_layout(lines, card.delta_line[0] != 0, &panel);
		card_text(LARGE_FONT, &panel.title, UI_ALIGN_CENTER, FALSE, COLOR_TEXT, card.name);
		panel_spartan(card.color, &panel);
		for (row = 0; row < PROFILE_PANEL_DATA; row++)
		{
			if (!panel.shown[row])
				continue;
			card_text(LARGE_FONT, &panel.label[row], UI_ALIGN_CENTER, FALSE, COLOR_TEXT, labels[row]);
			card_text(SMALL_FONT, &panel.value[row], UI_ALIGN_CENTER, TRUE, COLOR_VALUE, values[row]);
		}
		if (panel.shown_delta)
			card_text(SMALL_FONT, &panel.delta, UI_ALIGN_CENTER, FALSE, COLOR_TEXT, card.delta_line);
		break;
	case _menu_profile_row_new:
		profile_card_panel_layout(lines, FALSE, &panel);
		card_text(LARGE_FONT, &panel.title, UI_ALIGN_CENTER, FALSE, COLOR_TEXT, "Create New Profile");
		panel_spartan(SPARTAN_EMPTY, &panel);
		break;
	case _menu_profile_row_delta:
	{
		float y;

		/* (its rows under the Delta mark, each a label at the left and its
		value at the right) */
		for (row = 0; row < card.delta_rows && row < PROFILE_PANEL_DATA; row++)
			lines[row] = 1;
		profile_card_panel_layout(lines, FALSE, &panel);
		card_text(LARGE_FONT, &panel.title, UI_ALIGN_CENTER, FALSE, COLOR_TEXT, card.delta_title[0] ? card.delta_title :
			"DELTA");
		{
			struct profile_card_box box;
			float height = panel.picture.y1 - panel.picture.y0;

			/* (the mark large, in the Spartan's place) */
			profile_card_panel_box(&box);
			if (height > 0.0f)
			{
				delta_mark_render((box.x0 + box.x1) / 2.0f, (panel.picture.y0 + panel.picture.y1) / 2.0f,
					MIN(height * 0.6f, 64.0f), TRUE);
			}
		}
		y = panel.picture.y1 + 6.0f;
		for (row = 0; row < card.delta_rows; row++)
		{
			struct profile_card_box box;

			profile_card_box_set(&box, panel.title.x0, y, panel.title.x1, y + PROFILE_VALUE_LINE);
			card_text(SMALL_FONT, &box, UI_ALIGN_LEFT, FALSE, COLOR_TEXT, card.delta_label[row]);
			if (card.delta_value[row][0])
				card_text(SMALL_FONT, &box, UI_ALIGN_RIGHT, FALSE, COLOR_VALUE, card.delta_value[row]);
			y += PROFILE_VALUE_LINE;
		}
		break;
	}
	}
}

/* a row's card (lit: the one chosen) */
static void row_render(
	short item,
	short row,
	boolean lit)
{
	struct profile_card_box card, picture, source, text;
	short color = pc_menu_profiles_row_color(item);
	boolean empty = pc_menu_profiles_row_kind(item) == _menu_profile_row_new;
	char name[96];
	float line;

	profile_card_row(row, &card);
	/* (the one chosen: its shape is drawn with the panel's, joined_render) */
	if (!lit)
		ui_overlay_panel(card.x0, card.y0, card.x1 - card.x0, card.y1 - card.y0, FALSE);
	else
	{
		struct profile_card_box panel;

		/* (its plasma on to the panel's, the two one: the plasma is anchored
		to the screen, and the card's ends square where the panel's starts,
		neither over the other) */
		profile_card_panel_box(&panel);
		menu_screens_tab_plasma(card.x0, card.y0, panel.x0 + 2.0f, card.y1);
	}
	profile_card_portrait(&card, empty, &picture, &source, &text);
	if (pc_menu_profiles_row_kind(item) == _menu_profile_row_delta)
		delta_mark_render((picture.x0 + picture.x1) / 2.0f, (picture.y0 + picture.y1) / 2.0f, 34.0f, lit);
	else if (color != NONE || empty)
		spartan_render(empty ? SPARTAN_EMPTY : color, &source, &picture);
	pc_menu_profiles_row(item, name, sizeof(name));
	/* (the name in the middle of the card's height) */
	line = menu_text_line_height(LARGE_FONT);
	if (line <= 0.0f)
		line = TEXT_SIZE;
	text.y0 = (card.y0 + card.y1 - line) / 2.0f;
	text.y1 = text.y0 + line;
	card_text(LARGE_FONT, &text, UI_ALIGN_CENTER, FALSE, lit ? COLOR_WHITE : COLOR_NAME, name);
}

/* a color, its alpha times share */
static unsigned int color_faded(
	unsigned int color,
	float share)
{
	float alpha = (float)(color & 0xFF) * share;

	return (color & 0xFFFFFF00) | (unsigned int)(alpha < 0.0f ? 0.0f : alpha > 255.0f ? 255.0f : alpha);
}

/* the color share of the way from a to b (each channel) */
static unsigned int color_between(
	unsigned int a,
	unsigned int b,
	float share)
{
	unsigned int color = 0;
	int shift;

	for (shift = 0; shift < 32; shift += 8)
	{
		float from = (float)((a >> shift) & 0xFF), to = (float)((b >> shift) & 0xFF);

		color |= (unsigned int)(from + (to - from) * share + 0.5f) << shift;
	}
	return color;
}

/* a lit panel as ui_overlay_panel draws one (its outer glow, its fill from
top to bottom, its inner glow and its edge), its fill's colors given */
static void lit_shape(
	struct profile_card_box const *box,
	unsigned int top,
	unsigned int bottom)
{
	float x = box->x0, y = box->y0, width = box->x1 - box->x0, height = box->y1 - box->y0;
	int ring;

	for (ring = 1; ring <= 4; ring++)
	{
		ui_overlay_outline(x - ring, y - ring, width + 2 * ring, height + 2 * ring, JOIN_RADIUS + ring, 1.0f,
			color_faded(COLOR_GLOW, 0.28f / (float)ring));
	}
	ui_overlay_gradient(x, y, width, height, JOIN_RADIUS, top, bottom);
	for (ring = 1; ring <= 3; ring++)
	{
		ui_overlay_outline(x + ring, y + ring, width - 2 * ring, height - 2 * ring, JOIN_RADIUS - ring, 1.0f,
			color_faded(COLOR_GLOW, 0.16f / (float)ring));
	}
	ui_overlay_outline(x, y, width, height, JOIN_RADIUS, 1.0f, COLOR_EDGE);
}

/* the panel and the card chosen as one shape: both lit, in one fill from the
panel's top to its bottom, the card's right end and the panel's left edge
covered where they meet (its corners' too) by the fill between the card's
top and bottom edges, and those edges, their inner glow and the glow
outside them carried across (the panel's corner square where the card is
the top or bottom one) */
static void joined_render(
	short row)
{
	struct profile_card_box card, panel;
	float height, from, to;
	unsigned int top, bottom;
	int ring, side;

	profile_card_row(row, &card);
	profile_card_panel_box(&panel);
	height = panel.y1 - panel.y0;
	top = color_between(COLOR_LIT_TOP, COLOR_LIT_BOTTOM, (card.y0 - panel.y0) / height);
	bottom = color_between(COLOR_LIT_TOP, COLOR_LIT_BOTTOM, (card.y1 - panel.y0) / height);
	lit_shape(&panel, COLOR_LIT_TOP, COLOR_LIT_BOTTOM);
	lit_shape(&card, top, bottom);
	/* (the fill there solid: what it covers is drawn in the same colors, as
	the fill is all but solid) */
	from = card.x1 - JOIN_RADIUS - 1.0f;
	to = panel.x0 + JOIN_RADIUS + 1.0f;
	ui_overlay_gradient(from, card.y0 + 1.0f, to - from, card.y1 - card.y0 - 2.0f, 0.0f, top | 0xFF, bottom | 0xFF);
	/* (the card's top and bottom edges, their inner glow below and above
	them and the glow outside, carried to the panel's left edge, which
	turns there; where the card is the top or bottom one, on into the
	panel's own top or bottom edge, its corner gone) */
	for (side = 0; side < 2; side++)
	{
		boolean along = side ? card.y1 >= panel.y1 : card.y0 <= panel.y0;
		float edge = side ? card.y1 - 1.0f : card.y0;
		float inward = side ? -1.0f : 1.0f;
		float end = along ? to : panel.x0 + 1.0f;

		for (ring = 1; ring <= 3; ring++)
		{
			ui_overlay_rect(from, edge + inward * ring, (along ? to : panel.x0) - from, 1.0f, 0.0f,
				color_faded(COLOR_GLOW, 0.16f / (float)ring));
		}
		ui_overlay_rect(from, edge, end - from, 1.0f, 0.0f, COLOR_EDGE);
		/* (from where the card's corner's glow leaves it, to where the
		panel's comes to it, or the panel's left edge's) */
		for (ring = 1; ring <= 4; ring++)
		{
			float outside_from = card.x1 - JOIN_RADIUS + 4.0f;
			float outside_end = along ? panel.x0 + JOIN_RADIUS - 4.0f : panel.x0 - ring;

			ui_overlay_rect(outside_from, edge - inward * ring, outside_end - outside_from, 1.0f, 0.0f,
				color_faded(COLOR_GLOW, 0.28f / (float)ring));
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

	/* (the keyboard covers the screen while it's up) */
	if (menu_profiles.mode == _mode_keyboard)
		return;
	if (!menu_picture("pc\\bitmaps\\gradient", 0, -400.0f, 0.0f, 1440.0f, 0.0f, COLOR_WHITE))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x000A2080);
	menu_picture(HEADER, 0, 35.0f, 11.0f, 605.0f, 0.0f, COLOR_WHITE);
	items = pc_menu_profiles_items();
	rows_scroll();
	menu_profiles.rows_shown = (short)MIN(items - menu_profiles.first, PROFILE_CARDS_ROWS);
	/* (the panel first, joined to the card chosen in one shape, then the
	cards over it) */
	{
		struct profile_card_box panel;
		short joined_row = NONE;

		profile_card_panel_box(&panel);
		for (row = 0; row < menu_profiles.rows_shown; row++)
		{
			if (menu_profiles.first + row == pc_menu_profiles_chosen())
			{
				joined_render(row);
				joined_row = row;
			}
		}
		if (joined_row == NONE)
			ui_overlay_panel(panel.x0, panel.y0, panel.x1 - panel.x0, panel.y1 - panel.y0, FALSE);
		/* (its left corners square where the card chosen joins it there,
		the first card shown or the last) */
		menu_screens_joined_panel_plasma(panel.x0 + 2.0f, panel.y0 + 2.0f, panel.x1 - panel.x0 - 4.0f,
			panel.y1 - panel.y0 - 4.0f, joined_row == 0, joined_row == PROFILE_CARDS_ROWS - 1);
	}
	for (pass = 0; pass < 2; pass++)
	for (row = 0; row < menu_profiles.rows_shown; row++)
	{
		short item = (short)(menu_profiles.first + row);
		boolean lit = item == pc_menu_profiles_chosen();

		if (lit != (pass == 1))
			continue;
		row_render(item, row, lit);
	}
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
