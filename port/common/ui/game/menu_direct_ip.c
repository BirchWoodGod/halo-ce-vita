/*
MENU_DIRECT_IP.C

The Chupathingy menus' DIRECT IP on the overlay (issue #1935), in place of
ce/'s direct_ip widgets while display.menus_engine is "overlay": System
Link's DIRECT IP row and its X open it. The same look: the title, the
SERVER ADDRESS and RECENT rows with their values, the help line (how the
join goes once it is under way), JOIN GAME and CANCEL.

It does what the widgets did, with menu_functions.c's code for them:
- SERVER ADDRESS: the keys type an address (Enter keeps it, Escape puts the
  one before back; Ctrl+V pastes); a controller gets the on-screen
  keyboard. An address entered shows as stars, a host name as it is.
- RECENT: A goes through the addresses joined before, by their names.
- JOIN GAME joins the address typed, else the recent one; the join is let
  go of when the screen closes before the game is found.
- CANCEL, B (Back, Escape) go back to System Link.
Up and down move between the rows and the buttons, left and right between
the buttons. The pointer picks, a click is A, a right click B.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#if defined(HALO_GUIDE) && defined(HALO_GAME_BROWSER)

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "input/input.h"
#include "interface/ui_widget.h"
#include "tag_files/tag_groups.h"
#include "text/text_group.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"
#include "../../../linux/game/direct_join.h"

#include <stdio.h>
#include <string.h>

boolean input_get_key(struct key_stroke *key);
void platform_text_field(int typing);
int platform_clipboard_get(char *text, int size);
void pc_menu_direct_ip_open(void);
void pc_menu_direct_ip_frame(void);
void pc_menu_direct_ip_values(char *address, int address_size, char *recent, int recent_size);
void pc_menu_direct_ip_help(char *text, int size);
boolean pc_menu_direct_ip_recent_next(void);
boolean pc_menu_direct_ip_keyboard(void);
void pc_menu_direct_ip_typed(char const *text);
boolean pc_menu_direct_ip_join(void);
long ui_widget_port_active_screen_tag(void);
void platform_log(char const *format, ...);

/* (input.h's key_stroke modifier_flags: Control's, as menu_functions.c has it) */
#define KEY_MODIFIER_CONTROL_BIT 1

enum
{
	SOUND_CURSOR = 1,
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,

	OPEN_SETTLE = 300,

	_choice_address = 0,
	_choice_recent,
	_choice_join,
	_choice_cancel,
	NUMBER_OF_CHOICES,
};

/* the look: direct_ip.xml's places (640 by 480) */
#define ROW_X 54.0f
#define ROW_Y 73.0f
#define ROW_SPACING 30.0f
#define ROW_WIDTH 512.0f
#define ROW_HEIGHT 28.0f
#define LABEL_X 16.3f
#define LABEL_Y 4.0f
#define VALUE_X 255.0f
#define VALUE_WIDTH 230.0f
#define VALUE_Y 3.0f
#define HELP_X 72.0f
#define HELP_Y 321.0f
#define HELP_WIDTH 482.0f
#define HELP_LINE 21.0f
#define TEXT_SIZE 21.2f
#define SMALL_SIZE 15.6f
#define BUTTON_Y 415.0f
#define BUTTON_WIDTH 128.0f
#define BUTTON_HEIGHT 24.0f
#define JOIN_X 380.0f
#define CANCEL_X 510.0f
#define COLOR_TEXT 0x2896FFFF
#define COLOR_HELP 0xCCCCCCFF
#define COLOR_VALUE 0xCCCCCCFF
#define COLOR_BUTTON_TEXT 0xCCCCCCFF
#define COLOR_BUTTON_LIT 0xFFFFFFFF
#define COLOR_SHADOW 0x000000B0

/* its widgets (ce/main_menu.multiplayer_type_select.direct_ip.xml) */
#define WIDGETS "pc\\main_menu\\multiplayer_type_select\\direct_ip\\"
#define OPTIONS_LIST "pc\\main_menu\\multiplayer_type_select\\direct_ip\\direct_ip_options"
#define CAPTIONS_LIST "pc\\strings\\common_button_captions"

static struct
{
	short choice;
	short pointer_x, pointer_y;
	/* the screen of widgets under it (System Link's): gone, it goes too
	(a join found closes the menus for the lobby) */
	long under_tag;
	/* the keys typing into SERVER ADDRESS: the text, and what it was */
	boolean typing;
	char text[DIRECT_JOIN_TEXT_SIZE];
} menu_direct_ip;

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

static void typing_end(
	boolean keep)
{
	struct key_stroke key;

	if (!menu_direct_ip.typing)
		return;
	menu_direct_ip.typing = FALSE;
	platform_text_field(FALSE);
	while (input_get_key(&key))
		;
	if (keep)
		pc_menu_direct_ip_typed(menu_direct_ip.text);
	csmemset(menu_direct_ip.text, 0, sizeof(menu_direct_ip.text));
}

static void typing_insert(
	char const *text)
{
	size_t length = strlen(menu_direct_ip.text);

	for (; *text && length < sizeof(menu_direct_ip.text) - 1; text++)
	{
		if (*text >= ' ' && *text <= '~')
			menu_direct_ip.text[length++] = *text;
	}
	menu_direct_ip.text[length] = '\0';
}

static void direct_ip_open(
	void)
{
	memset(&menu_direct_ip, 0, sizeof(menu_direct_ip));
	menu_direct_ip.under_tag = ui_widget_port_active_screen_tag();
	/* ("direct ip connect init") */
	pc_menu_direct_ip_open();
}

static void direct_ip_close(
	void)
{
	typing_end(FALSE);
	menu_screens_close();
}

static void direct_ip_back(
	void)
{
	ui_play_audio_feedback_sound(SOUND_BACK);
	direct_ip_close();
}

static void direct_ip_accept(
	void)
{
	if (menu_screens_open_time() < OPEN_SETTLE)
		return;
	switch (menu_direct_ip.choice)
	{
	case _choice_address:
		if (menu_direct_ip.typing)
		{
			typing_end(TRUE);
			break;
		}
		if (direct_join_active())
			direct_join_cancel();
		/* (the keys type already; a controller gets the on-screen keyboard) */
		if (ui_overlay_keyboard())
		{
			struct key_stroke key;

			csmemset(menu_direct_ip.text, 0, sizeof(menu_direct_ip.text));
			menu_direct_ip.typing = TRUE;
			while (input_get_key(&key))
				;
			platform_text_field(TRUE);
		}
		else
			pc_menu_direct_ip_keyboard();
		break;
	case _choice_recent:
		pc_menu_direct_ip_recent_next();
		break;
	case _choice_join:
		typing_end(TRUE);
		pc_menu_direct_ip_join();
		break;
	case _choice_cancel:
		direct_ip_back();
		break;
	}
}

static void direct_ip_move(
	short choice)
{
	if (choice == menu_direct_ip.choice)
		return;
	/* (the address typed kept as Enter would, moving off its row) */
	typing_end(TRUE);
	menu_direct_ip.choice = choice;
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

static void direct_ip_press(
	short button)
{
	short choice = menu_direct_ip.choice;

	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		direct_ip_accept();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		/* (Escape while typing puts the address back, as the widgets' field) */
		if (menu_direct_ip.typing)
		{
			typing_end(FALSE);
			ui_play_audio_feedback_sound(SOUND_BACK);
		}
		else
			direct_ip_back();
		break;
	case _gamepad_binary_button_dpad_up:
		direct_ip_move(choice == _choice_address ? _choice_join : choice >= _choice_join ? _choice_recent :
			choice - 1);
		break;
	case _gamepad_binary_button_dpad_down:
		direct_ip_move(choice >= _choice_join ? _choice_address : choice + 1);
		break;
	case _gamepad_binary_button_dpad_left:
	case _gamepad_binary_button_dpad_right:
		if (choice >= _choice_join)
			direct_ip_move(choice == _choice_join ? _choice_cancel : _choice_join);
		break;
	default:
		break;
	}
}

/* each frame before the input: the screen under gone (the lobby opened for
the game joined), the keyboard's words taken, the keys typed */
static boolean direct_ip_process(
	void)
{
	struct key_stroke key;

	if (ui_widget_port_active_screen_tag() != menu_direct_ip.under_tag)
	{
		platform_log("menus: DIRECT IP: the menus under it closed");
		direct_ip_close();
		return TRUE;
	}
	pc_menu_direct_ip_frame();
	if (!menu_direct_ip.typing)
		return FALSE;
	while (input_get_key(&key))
	{
		size_t length = strlen(menu_direct_ip.text);

		if (key.key_code == _key_backspace)
		{
			if (length)
				menu_direct_ip.text[length - 1] = '\0';
		}
		else if (TEST_FLAG(key.modifier_flags, KEY_MODIFIER_CONTROL_BIT) && key.key_code == _key_v)
		{
			char clipboard[DIRECT_JOIN_TEXT_SIZE];

			if (platform_clipboard_get(clipboard, sizeof(clipboard)))
				typing_insert(clipboard);
		}
		else if ((unsigned char)key.ascii_code >= ' ' && (unsigned char)key.ascii_code <= '~')
		{
			char character[2] = { key.ascii_code, 0 };

			typing_insert(character);
		}
	}
	return FALSE;
}

/* what is under a point: a row, a button, or NONE */
static short direct_ip_at(
	short x,
	short y)
{
	short row;

	if (y >= BUTTON_Y && y < BUTTON_Y + BUTTON_HEIGHT)
	{
		if (x >= JOIN_X && x < JOIN_X + BUTTON_WIDTH)
			return _choice_join;
		if (x >= CANCEL_X && x < CANCEL_X + BUTTON_WIDTH)
			return _choice_cancel;
		return NONE;
	}
	if (x < ROW_X || x >= ROW_X + ROW_WIDTH || y < ROW_Y)
		return NONE;
	row = (short)((y - ROW_Y) / ROW_SPACING);
	if (row > _choice_recent || y - ROW_Y - row * ROW_SPACING >= ROW_HEIGHT)
		return NONE;
	return row;
}

static void direct_ip_pointer(
	struct halo_ui_pointer const *pointer)
{
	short choice;

	if (pointer->right_clicks)
	{
		direct_ip_press(_gamepad_analog_button_b);
		return;
	}
	if (pointer->wheel_steps)
		direct_ip_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	if (pointer->moved && !pointer->touch &&
		(pointer->x != menu_direct_ip.pointer_x || pointer->y != menu_direct_ip.pointer_y))
	{
		menu_direct_ip.pointer_x = pointer->x;
		menu_direct_ip.pointer_y = pointer->y;
		choice = direct_ip_at(pointer->x, pointer->y);
		if (choice != NONE)
			direct_ip_move(choice);
	}
	if (!pointer->left_clicks)
		return;
	choice = direct_ip_at(pointer->click_x, pointer->click_y);
	if (choice == NONE)
		return;
	if (choice != menu_direct_ip.choice)
		direct_ip_move(choice);
	direct_ip_accept();
}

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

/* text broken at its spaces to fit width, lines apart from y */
static void wrapped_text(
	char const *text,
	float x,
	float y,
	float width,
	float bottom,
	unsigned int color)
{
	char line[160];
	int used = 0;

	line[0] = '\0';
	while (*text)
	{
		int length = (int)strcspn(text, " ");
		char candidate[160];

		snprintf(candidate, sizeof(candidate), "%s%s%.*s", line, used ? " " : "", length, text);
		if (used && ui_overlay_text_width(UI_FONT_MENU, TEXT_SIZE, candidate) > width)
		{
			if (y + HELP_LINE > bottom)
				return;
			ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, x, y, UI_ALIGN_LEFT, color, line);
			y += HELP_LINE;
			snprintf(line, sizeof(line), "%.*s", length, text);
		}
		else
			snprintf(line, sizeof(line), "%s", candidate);
		used = 1;
		text += length;
		while (*text == ' ')
			text++;
	}
	if (used && y + HELP_LINE <= bottom)
		ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, x, y, UI_ALIGN_LEFT, color, line);
}

static void button_render(
	short choice,
	float x,
	char const *caption)
{
	struct menu_widget_look look;

	menu_picture_in_widget("pc\\bitmaps\\text_button_background", menu_direct_ip.choice == choice ? 1 : 0, x,
		BUTTON_Y, x + BUTTON_WIDTH, BUTTON_Y + BUTTON_HEIGHT, 0xFFFFFFFF);
	/* (JOIN GAME's widget: the buttons' font, box and offsets) */
	if (pc_menu_widget_look(WIDGETS "direct_ip_button_join", &look))
	{
		menu_widget_text(&look, x, BUTTON_Y, menu_direct_ip.choice == choice ? look.focus_color : look.text_color,
			caption);
	}
	else
	{
		shadowed_text(UI_FONT_MENU_SMALL, SMALL_SIZE, x + BUTTON_WIDTH / 2.0f, BUTTON_Y + 3.3f, UI_ALIGN_CENTER,
			menu_direct_ip.choice == choice ? COLOR_BUTTON_LIT : COLOR_BUTTON_TEXT, caption);
	}
}

static void direct_ip_render(
	void)
{
	char label[64], address[DIRECT_JOIN_TEXT_SIZE + 8], recent[DIRECT_JOIN_NAME_SIZE + 16], help[DIRECT_JOIN_STATUS_SIZE];
	struct menu_widget_look look, value_look;
	short row;

	if (!menu_picture("pc\\bitmaps\\gradient", 0, -400.0f, 0.0f, 1440.0f, 0.0f, 0xFFFFFFFF))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x000A2080);
	menu_picture("pc\\main_menu\\multiplayer_type_select\\direct_ip\\header_direct_ip", 0, 35.0f, 11.0f, 605.0f, 0.0f,
		0xFFFFFFFF);
	pc_menu_direct_ip_values(address, sizeof(address), recent, sizeof(recent));
	/* (the keys' text, a caret blinking after it, while they type) */
	if (menu_direct_ip.typing)
	{
		snprintf(address, sizeof(address), "%s%s", menu_direct_ip.text,
			(system_milliseconds() / 500) % 2 ? "_" : "");
	}
	for (row = _choice_address; row <= _choice_recent; row++)
	{
		float top = ROW_Y + row * ROW_SPACING;
		char const *value = row == _choice_address ? address : recent;

		menu_picture_in_widget("pc\\bitmaps\\option_bkds", menu_direct_ip.choice == row ? 1 : 0, ROW_X, top,
			ROW_X + ROW_WIDTH, top + ROW_HEIGHT, 0xFFFFFFFF);
		list_string(OPTIONS_LIST, row, label, sizeof(label));
		/* (as the row's label and value widgets draw them) */
		if (pc_menu_widget_look(WIDGETS "server_address_label", &look) && pc_menu_widget_look(WIDGETS
			"server_address_value_label", &value_look))
		{
			menu_widget_text(&look, ROW_X, top, 0, label);
			menu_widget_text(&value_look, ROW_X + VALUE_X, top + 1.0f, COLOR_VALUE, value);
		}
		else
		{
			ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, ROW_X + LABEL_X, top + LABEL_Y, UI_ALIGN_LEFT, COLOR_TEXT, label);
			ui_overlay_text(UI_FONT_MENU_SMALL,
				menu_screens_fitted_size(UI_FONT_MENU_SMALL, SMALL_SIZE, VALUE_WIDTH - 13.0f, value),
				ROW_X + VALUE_X + (VALUE_WIDTH + 13.0f) / 2.0f, top + 1.5f + VALUE_Y, UI_ALIGN_CENTER, COLOR_VALUE, value);
		}
	}
	pc_menu_direct_ip_help(help, sizeof(help));
	if (pc_menu_widget_look(WIDGETS "direct_ip_help_text", &look))
	{
		menu_text(look.font, look.x0 + look.text_x, look.y0 + look.text_y, look.x1, look.y1, look.justification, TRUE,
			COLOR_HELP, help);
	}
	else
		wrapped_text(help, HELP_X, HELP_Y, HELP_WIDTH, HELP_Y + 79.0f, COLOR_HELP);
	button_render(_choice_join, JOIN_X, "JOIN GAME");
	list_string(CAPTIONS_LIST, 2, label, sizeof(label));
	button_render(_choice_cancel, CANCEL_X, label);
}

struct menu_screen_class const menu_direct_ip_screen =
{
	"pc\\main_menu\\multiplayer_type_select\\direct_ip\\direct_ip_screen",
	"direct_ip",
	FALSE,
	direct_ip_open,
	direct_ip_press,
	direct_ip_pointer,
	direct_ip_render,
	NULL,
	direct_ip_process,
};

#endif
