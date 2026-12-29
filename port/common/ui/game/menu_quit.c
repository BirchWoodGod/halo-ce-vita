/*
MENU_QUIT.C

The Chupathingy menus' QUIT question on the overlay (issue #1935), in
place of chupathingy/quit.xml's widgets while display.menus_engine is
"overlay": the Xbox's question box (ui.map's alert box over the shade),
"ARE YOU SURE?", the question, and B=CANCEL and A=OK in the box. The main
menu's QUIT row and its B open it (menu_screens.c's table); the Xbox's
main menu's QUIT row (ui_widget.c) opens it over that menu.

A (Start, Enter) quits, as "main menu quit game" did; B (Back, Escape)
goes back to the main menu. A click on a prompt is its button; a right
click is B.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "input/input.h"
#include "interface/ui_widget.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"

#include <stdio.h>
#include <string.h>

void platform_request_quit(void);

enum
{
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,

	/* the screen takes no A this soon after it opens */
	OPEN_SETTLE = 300,
};

/* the look: quit.xml's places (640 by 480) */
#define BOX_X 192.0f
#define BOX_Y 176.0f
#define HEADER_X 205.0f
#define HEADER_Y 180.0f
#define TEXT_X (BOX_X + 13.0f)
#define TEXT_Y (BOX_Y + 36.0f)
#define TEXT_SIZE 21.2f
#define TEXT_LINE 21.0f
#define PROMPT_Y 310.0f
#define PROMPT_SIZE 15.6f
#define CANCEL_X 227.0f
#define OK_X 349.0f
#define COLOR_TEXT 0x2896FFFF
/* QUIT's widgets (chupathingy/quit.xml): its header's, its box's (and its
text's) and its prompts', which every question draws as it does */
#define QUESTION_HEADER "pc\\error\\header_are_you_sure"
#define QUESTION_HEADER_X 201.0f
#define QUESTION_HEADER_Y 180.0f
#define QUESTION_BOX "pc\\chupathingy\\quit_text_box"
#define QUESTION_PROMPTS "pc\\chupathingy\\dialog_prompts"

static struct
{
	/* the prompts' places, for the pointer */
	float cancel[4], ok[4];
} menu_quit;

static void quit_open(
	void)
{
	memset(&menu_quit, 0, sizeof(menu_quit));
}

static void quit_press(
	short button)
{
	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		if (menu_screens_open_time() < OPEN_SETTLE)
			break;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		platform_request_quit();
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		ui_play_audio_feedback_sound(SOUND_BACK);
		menu_screens_close();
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

static void quit_pointer(
	struct halo_ui_pointer const *pointer)
{
	if (pointer->right_clicks)
	{
		quit_press(_gamepad_analog_button_b);
		return;
	}
	if (!pointer->left_clicks)
		return;
	if (inside(menu_quit.cancel, pointer->click_x, pointer->click_y))
		quit_press(_gamepad_analog_button_b);
	else if (inside(menu_quit.ok, pointer->click_x, pointer->click_y))
		quit_press(_gamepad_analog_button_a);
}

/* a small prompt as the box's: the button, then "=WORD"; its place */
static void prompt(
	int glyph,
	char const *word,
	float x,
	float box[4],
	unsigned int alpha)
{
	unsigned int color = (COLOR_TEXT & 0xFFFFFF00) | alpha;
	float width = ui_overlay_button(glyph, UI_PROMPT_BUTTON_SIZE_SMALL, x, PROMPT_Y + 3.5f, 0xFFFFFF00 | alpha) + 1.0f;

	/* (the "=" close to the word, as the widgets' pictures have it) */
	width += ui_overlay_text(UI_FONT_MENU, PROMPT_SIZE, x + width, PROMPT_Y + 1.5f, UI_ALIGN_LEFT, color, "=") - 2.5f;
	width += ui_overlay_text(UI_FONT_MENU, PROMPT_SIZE, x + width, PROMPT_Y + 1.5f, UI_ALIGN_LEFT, color, word);
	box[0] = x - 2.0f;
	box[1] = PROMPT_Y - 3.0f;
	box[2] = x + width + 2.0f;
	box[3] = PROMPT_Y + 18.0f;
}

/* the question's small prompts as QUIT's dialog_prompts draws them: B's
and A's pictures drawn as the device's small key caps (menu_tags.c), and
their words' widgets ("=CANCEL", "=OK") with the words given; a key cap
wider than its picture moves the pieces left of it left as far
(ui_widget.c's ui_widget_port_key_cap_shift). Their places given back;
FALSE without the widgets */
static boolean question_prompts(
	char const *cancel_word,
	char const *ok_word,
	float cancel[4],
	float ok[4],
	unsigned int alpha)
{
	struct menu_widget_look looks[4];
	short x[4], y[4], piece;
	float overflow[2];
	char const *words[2] = { cancel_word, ok_word };
	int const buttons[2] = { UI_BUTTON_B, UI_BUTTON_A };
	float *boxes[2] = { cancel, ok };

	for (piece = 0; piece < 4; piece++)
	{
		char const *name;

		if (!pc_menu_widget_child(QUESTION_PROMPTS, piece, &name, &x[piece], &y[piece]) ||
			!pc_menu_widget_look(name, &looks[piece]) || (piece % 2 ? !looks[piece].font : !looks[piece].bitmap))
		{
			return FALSE;
		}
	}
	for (piece = 0; piece < 2; piece++)
	{
		float left = floorf(x[piece * 2] + looks[piece * 2].x1 - ui_overlay_button_width(buttons[piece],
			UI_PROMPT_BUTTON_SIZE_SMALL));

		overflow[piece] = words[piece] ? MAX(0.0f, x[piece * 2] + looks[piece * 2].x0 - left) : 0.0f;
	}
	for (piece = 0; piece < 2; piece++)
	{
		/* (B's pieces move for A's cap, to their right) */
		float shift = piece ? 0.0f : overflow[1];
		char text[48];

		if (!words[piece])
			continue;
		menu_widget_picture(&looks[piece * 2], 0, x[piece * 2] - shift, y[piece * 2], 0xFFFFFF00 | alpha);
		snprintf(text, sizeof(text), "=%s", words[piece]);
		menu_widget_text(&looks[piece * 2 + 1], x[piece * 2 + 1] - shift, y[piece * 2 + 1],
			(looks[piece * 2 + 1].text_color & 0xFFFFFF00) | alpha, text);
		boxes[piece][0] = x[piece * 2] - shift + looks[piece * 2].x0 - overflow[piece] - 2.0f;
		boxes[piece][1] = y[piece * 2] + looks[piece * 2].y0 - 3.0f;
		boxes[piece][2] = x[piece * 2 + 1] - shift + looks[piece * 2 + 1].x0 + looks[piece * 2 + 1].text_x +
			menu_text_width(looks[piece * 2 + 1].font, text) + 2.0f;
		boxes[piece][3] = y[piece * 2] + looks[piece * 2].y1 + 3.0f;
	}
	return TRUE;
}

void menu_screens_question(
	char const *header,
	char const *text,
	char const *cancel_word,
	char const *ok_word,
	float width,
	float cancel[4],
	float ok[4],
	unsigned int alpha)
{
	unsigned int color = (COLOR_TEXT & 0xFFFFFF00) | alpha;
	float y = TEXT_Y;
	struct menu_widget_look header_look, box_look;


	/* (the shade over the screen under it, then the box: ui.map's, else
	ours) */
	if (!menu_picture("ui\\shell\\bitmaps\\semi_transparent_grey", 0, -400.0f, 0.0f, 1440.0f, 480.0f, 0xFFFFFF00 | alpha))
		ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x00000080 * alpha / 0xFF);
	/* (at its own size, as the widget draws it, or stretched across a
	wider widget) */
	if (!menu_picture("ui\\shell\\bitmaps\\alert_bkd", 0, BOX_X, BOX_Y, width, 0.0f, 0xFFFFFF00 | alpha))
		menu_picture("pc\\bitmaps\\alert_bkd", 0, BOX_X, BOX_Y, width, 0.0f, 0xFFFFFF00 | alpha);
	/* (the header and the text as QUIT's widgets draw them: its header's and
	its box's, chupathingy/quit.xml) */
	if (pc_menu_widget_look(QUESTION_HEADER, &header_look) && pc_menu_widget_look(QUESTION_BOX, &box_look))
	{
		menu_widget_text(&header_look, QUESTION_HEADER_X, QUESTION_HEADER_Y, color, header);
		if (text)
			menu_widget_text(&box_look, BOX_X, BOX_Y, color, text);
		text = NULL;
	}
	else
		ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, HEADER_X, HEADER_Y, UI_ALIGN_LEFT, color, header);
	while (text && *text)
	{
		char line[128];
		size_t length = strcspn(text, "\n");

		snprintf(line, sizeof(line), "%.*s", (int)length, text);
		ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, TEXT_X, y, UI_ALIGN_LEFT, color, line);
		y += TEXT_LINE;
		text += length;
		if (*text)
			text++;
	}
	if (!question_prompts(cancel_word, ok_word, cancel, ok, alpha))
	{
		if (cancel_word)
			prompt(UI_BUTTON_B, cancel_word, CANCEL_X, cancel, alpha);
		if (ok_word)
			prompt(UI_BUTTON_A, ok_word, OK_X, ok, alpha);
	}
}

static void quit_render(
	void)
{
	menu_screens_question("ARE YOU SURE?", "Are you sure you want\nto quit Chupathingy?", "CANCEL", "OK", 0.0f, menu_quit.cancel,
		menu_quit.ok, 0xFF);
}

/* the same question over the Xbox's main menu (its QUIT row, ui_widget.c):
the menus drawn under it */
static struct menu_screen_class const menu_quit_box =
{
	"ui\\shell\\quit_box",
	"quit_box",
	TRUE,
	quit_open,
	quit_press,
	quit_pointer,
	quit_render,
	NULL,
	NULL,
};

boolean menu_quit_open(
	void)
{
	return menu_screens_open_class(&menu_quit_box);
}

struct menu_screen_class const menu_quit_screen =
{
	"pc\\chupathingy\\quit_screen",
	"quit",
	FALSE,
	quit_open,
	quit_press,
	quit_pointer,
	quit_render,
	NULL,
	NULL,
};

#endif
