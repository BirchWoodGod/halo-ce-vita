/*
MENU_GAME_SETUP.C

The Chupathingy menus' GAME SETUP and game type editor on the overlay
(issue #1935), drawn in place of chupathingy/host_setup.xml's widgets while
display.menus_engine is "overlay". The same look: the title, the rows (each
label in the menus' blue, its value between arrows where left and right
change it, a text field's text as it is typed), the row chosen lit, the
help of the row chosen (or a message, "Name the game type first."), the
editor's tabs (GENERAL, PLAYERS, WEAPONS, VEHICLES, INDICATORS, the page's
lit) and the prompts: X=DEFAULTS, Y=EDIT GAME TYPE (none for co-op),
B=BACK and A=ACCEPT on GAME SETUP; X=DEFAULTS, the bumpers' =PAGE, B=BACK
and A=SAVE on the editor's pages.

The screens of widgets stay up under it and still do the work, as the main
menu's does (menu_main.c): each button goes to them as the controller
pressed it, so every row does what it did (a name typed, a value changed,
HOST RULES opened, the game type edited and saved, START GAME opening the
lobby), with the same checks and history, and menu_functions.c fills their
rows each frame; this file draws what it filled them with
(pc_menu_host_view). It is up whenever one of those screens is the screen
up and nothing else of the overlay's is (menu_screens.c opens it), and goes
when another screen of widgets opens over it. The pointer picks a row, a
click on a value steps it (left of its middle back), on another row is A,
on a tab opens its page, on a prompt presses its button; a right click is
B, the wheel moves the choice.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "input/input.h"
#include "interface/ui_widget.h"
#include "tag_files/tag_files.h"
#include "tag_files/tag_groups.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

short ui_widget_port_screen_row_focused(void);
void ui_widget_port_screen_row_focus(short index);
boolean ui_widget_port_screen_press(short button);
long ui_widget_port_active_screen_tag(void);

enum
{
	SOUND_CURSOR = 1,

	MAXIMUM_TARGETS = 24,
};

/* the look: host_setup.xml's places (640 by 480) */
#define ROW_X 54.0f
#define ROW_WIDTH 512.0f
#define ROW_HEIGHT 28.0f
#define SETUP_ROWS_Y 73.0f
#define SETUP_SPACING 30.0f
#define EDIT_ROWS_Y 100.0f
#define EDIT_SPACING 24.0f
#define LABEL_X 16.3f
#define LABEL_Y 4.0f
/* (a value between arrows: the row's spinner, from 303 to 490 of the row
and its arrows just outside; a value with none, its text box) */
#define SPINNER_X 303.0f
#define SPINNER_Y 3.0f
#define SPINNER_WIDTH 187.0f
#define ARROW_TOP 7.0f
#define ARROW_BOTTOM 19.0f
#define ARROW_WIDTH 6.0f
#define SHOWN_X 281.0f
#define SHOWN_Y 5.0f
#define SHOWN_WIDTH 232.0f
#define TEXT_SIZE 21.2f
#define TAB_SIZE 15.9f
#define HELP_X 71.0f
#define HELP_Y 346.0f
#define HELP_WIDTH 500.0f
#define HELP_LINE 21.0f
#define HELP_BOTTOM 406.0f
#define TABS_X 54.0f
#define TABS_Y 72.0f
#define TAB_SPACING 103.0f
#define TAB_WIDTH 100.0f
#define TAB_HEIGHT 22.0f
#define TAB_TEXT_Y 4.8f
#define PROMPT_Y 414.0f
#define PROMPT_HEIGHT 22.0f
#define PROMPT_TEXT 20.7f
#define PROMPT_WORD_X 22.0f
#define PROMPT_TEXT_Y 0.5f
#define PROMPT_EQUALS_KERN 2.5f
#define COLOR_TEXT 0x2896FFFF
#define COLOR_VALUE 0xCCCCCCFF
#define COLOR_SHOWN 0xDCDCDCFF
#define COLOR_HELP 0xCCCCCCFF
#define COLOR_TAB_ON 0xCCCCCCFF
#define COLOR_TAB_OFF 0x8FA6C8FF

#define SCREENS "pc\\chupathingy\\host\\"
#define PROMPTS "pc\\chupathingy\\prompts\\"

static char const *const page_screens[NUMBER_OF_MENU_HOST_PAGES + 1] =
{
	"edit_general", "edit_players", "edit_weapons", "edit_vehicles", "edit_indicators", "setup_screen",
};

static char const *const tab_names[NUMBER_OF_MENU_HOST_PAGES] =
{
	"general", "players", "weapons", "vehicles", "indicators",
};

/* a place the pointer can use: a row's (slot), a tab's (page) or a
prompt's (button) */
struct target
{
	float x0, y0, x1, y1;
	short slot;
	short page;
	short button;
};

static struct
{
	short pointer_x, pointer_y;
	short target_count;
	struct target targets[MAXIMUM_TARGETS];
} menu_game_setup;

/* the page of the screen up (_menu_host_page_setup: GAME SETUP), NONE when
it is none of these */
static short page_up(
	void)
{
	long tag = ui_widget_port_active_screen_tag();
	char const *name = tag != NONE ? tag_get_name(tag) : NULL;
	size_t length = strlen(SCREENS);
	short page;

	if (!name || _strnicmp(name, SCREENS, length))
		return NONE;
	for (page = 0; page <= NUMBER_OF_MENU_HOST_PAGES; page++)
	{
		if (!_stricmp(name + length, page_screens[page]))
			return page;
	}
	return NONE;
}

/* (menu_screens.c, each frame nothing of the overlay's is up) whether to
open it: GAME SETUP or a page of the editor is the screen up */
boolean menu_game_setup_should_open(
	void)
{
	return page_up() != NONE;
}

static void game_setup_open(
	void)
{
	menu_game_setup.pointer_x = menu_game_setup.pointer_y = 0;
	menu_game_setup.target_count = 0;
}

static void game_setup_press(
	short button)
{
	ui_widget_port_screen_press(button);
}

/* each frame before the input: gone once none of its screens is the screen
up (the lobby START GAME opened, the screen GAME SETUP was opened from) */
static boolean game_setup_process(
	void)
{
	if (page_up() == NONE)
	{
		menu_screens_close();
		return TRUE;
	}
	return FALSE;
}

static void add_target(
	float x0,
	float y0,
	float x1,
	float y1,
	short slot,
	short page,
	short button)
{
	struct target *target;

	if (menu_game_setup.target_count >= MAXIMUM_TARGETS)
		return;
	target = &menu_game_setup.targets[menu_game_setup.target_count++];
	target->x0 = x0;
	target->y0 = y0;
	target->x1 = x1;
	target->y1 = y1;
	target->slot = slot;
	target->page = page;
	target->button = button;
}

static struct target const *target_at(
	short x,
	short y)
{
	short index;

	for (index = 0; index < menu_game_setup.target_count; index++)
	{
		struct target const *target = &menu_game_setup.targets[index];

		if (x >= target->x0 && x < target->x1 && y >= target->y0 && y < target->y1)
			return target;
	}
	return NULL;
}

static void game_setup_pointer(
	struct halo_ui_pointer const *pointer)
{
	struct target const *target;

	if (pointer->right_clicks)
	{
		game_setup_press(_gamepad_analog_button_b);
		return;
	}
	if (pointer->wheel_steps)
		game_setup_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	if (pointer->moved && !pointer->touch &&
		(pointer->x != menu_game_setup.pointer_x || pointer->y != menu_game_setup.pointer_y))
	{
		menu_game_setup.pointer_x = pointer->x;
		menu_game_setup.pointer_y = pointer->y;
		target = target_at(pointer->x, pointer->y);
		if (target && target->slot != NONE && target->slot != ui_widget_port_screen_row_focused())
		{
			ui_widget_port_screen_row_focus(target->slot);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
	}
	if (!pointer->left_clicks || !(target = target_at(pointer->click_x, pointer->click_y)))
		return;
	if (target->page != NONE)
	{
		pc_menu_host_page_open(target->page);
		return;
	}
	if (target->button != NONE)
	{
		game_setup_press(target->button);
		return;
	}
	/* (a value between arrows steps, left of its middle back; another row
	is A) */
	if (target->slot != ui_widget_port_screen_row_focused())
		ui_widget_port_screen_row_focus(target->slot);
	if (target->x1 - target->x0 < ROW_WIDTH)
	{
		game_setup_press(pointer->click_x < ROW_X + SPINNER_X + SPINNER_WIDTH * 0.5f ? _gamepad_binary_button_dpad_left :
			_gamepad_binary_button_dpad_right);
		return;
	}
	game_setup_press(_gamepad_analog_button_a);
}

/* the help, broken at its spaces to fit, a "%a-button" in it drawn as the
A button */
static void help_render(
	char const *help)
{
	static char const a_button[] = "%a-button";
	struct menu_widget_look look;
	float line, top, space;
	short lines = 0;

	/* (as the help widget draws it: its lines, the A button drawn in the
	text where it has "%a-button") */
	if (!pc_menu_widget_look(SCREENS "help", &look) || !look.font)
		return;
	line = menu_text_line_height(look.font);
	space = menu_text_width(look.font, "x x") - menu_text_width(look.font, "xx") + 2.0f;
	top = look.y0 + look.text_y;
	while (*help && top + (lines + 1) * line <= look.y1 + 0.5f)
	{
		float x = look.x0 + look.text_x, y = top + lines * line;
		size_t length = strcspn(help, "\r\n");
		char text[256];

		snprintf(text, sizeof(text), "%.*s", (int)MIN(length, sizeof(text) - 1), help);
		{
			char *piece = text;

			while (*piece)
			{
				char *button = strstr(piece, a_button);

				if (button)
					*button = 0;
				/* (a space after the button: the same gap as before it, to
				the next word's first character) */
				if (piece != text && *piece == ' ')
				{
					piece++;
					x += space - (menu_text_end(look.font, piece) - menu_text_width(look.font, piece));
				}
				if (*piece)
				{
					size_t piece_length = strlen(piece);

					menu_text(look.font, x, y, look.x1, y + line, 0, FALSE, look.text_color, piece);
					/* (to its last character's end: a space before the
					button, which that leaves out, added back) */
					x += menu_text_end(look.font, piece);
					if (button && piece[piece_length - 1] == ' ')
						x += space;
				}
				if (!button)
					break;
				x += ui_overlay_button(UI_BUTTON_A, UI_PROMPT_BUTTON_SIZE, x, y + 1.0f, 0xFFFFFFFF);
				piece = button + sizeof(a_button) - 1;
			}
		}
		help += length;
		if (*help == '\r')
			help++;
		if (*help == '\n')
			help++;
		lines++;
	}
}

/* the prompts as host_setup.xml has them: each button's picture
right-aligned in the 20 wide from its x, its "=WORD" (if any) at x + 22.
A key cap wider than the picture (ENTER's) reaches left, and every piece of
the line before it moves left by as much, as the widgets' footers do
(ui_widget.c's ui_widget_port_key_cap_shift) */
struct prompt
{
	int glyph;
	short button;
	float x;
	char const *word;
};

static void prompts_render(
	struct prompt const *prompts,
	short count)
{
	float overflow[8];
	short index, other;

	for (index = 0; index < count && index < (short)NUMBEROF(overflow); index++)
		overflow[index] = MAX(0.0f, ceilf(ui_overlay_button_width(prompts[index].glyph, UI_PROMPT_BUTTON_SIZE) - 20.0f));
	for (index = 0; index < count && index < (short)NUMBEROF(overflow); index++)
	{
		struct prompt const *prompt = &prompts[index];
		float width = ui_overlay_button_width(prompt->glyph, UI_PROMPT_BUTTON_SIZE);
		float shift = 0.0f, x, right;

		for (other = 0; other < count && other < (short)NUMBEROF(overflow); other++)
		{
			if (prompts[other].x > prompt->x + 1.0f)
				shift += overflow[other];
		}
		x = prompt->x - shift;
		ui_overlay_button(prompt->glyph, UI_PROMPT_BUTTON_SIZE, x + 20.0f - width,
			PROMPT_Y + (PROMPT_HEIGHT - UI_PROMPT_BUTTON_SIZE) * 0.5f, 0xFFFFFFFF);
		right = x + 20.0f;
		if (prompt->word)
		{
			right = x + PROMPT_WORD_X;
			right += ui_overlay_text(UI_FONT_MENU, PROMPT_TEXT, right, PROMPT_Y + PROMPT_TEXT_Y, UI_ALIGN_LEFT, COLOR_TEXT,
				"=") - PROMPT_EQUALS_KERN;
			right += ui_overlay_text(UI_FONT_MENU, PROMPT_TEXT, right, PROMPT_Y + PROMPT_TEXT_Y, UI_ALIGN_LEFT, COLOR_TEXT,
				prompt->word);
		}
		add_target(x + 20.0f - width - 2.0f, PROMPT_Y - 2.0f, right + 2.0f, PROMPT_Y + PROMPT_HEIGHT + 2.0f, NONE, NONE,
			prompt->button);
	}
}

/* a page's screen of widgets, by its tag's name */
static char const *page_screen_name(
	short page)
{
	static char name[96];

	snprintf(name, sizeof(name), SCREENS "%s", page_screens[page]);
	return name;
}

/* a screen of widgets' frame as menu_screens_widget_frame draws it (its own
picture and its pictures alone), but of its titles only title: GAME SETUP
has two, its own and HOST RULES' (the widgets show the one of them
visible). FALSE when it has no picture */
static boolean frame_render(
	char const *tag_name,
	char const *title)
{
	struct menu_widget_look look;
	short child;

	if (!tag_name || !pc_menu_widget_look(tag_name, &look) || !look.bitmap)
		return FALSE;
	menu_widget_picture(&look, 0, 0.0f, 0.0f, 0xFFFFFFFF);
	for (child = 0; child < look.child_count; child++)
	{
		struct menu_widget_look child_look;
		char const *name;
		char const *base;
		short x, y;

		if (!pc_menu_widget_child(tag_name, child, &name, &x, &y) || !pc_menu_widget_look(name, &child_look) ||
			!child_look.bitmap || child_look.font || child_look.child_count ||
			!_strnicmp(name, PROMPTS, sizeof(PROMPTS) - 1))
		{
			continue;
		}
		base = strrchr(name, '\\');
		base = base ? base + 1 : name;
		if (!_strnicmp(base, "header_", 7) && _stricmp(base, title))
			continue;
		menu_widget_picture(&child_look, 0, x, y, 0xFFFFFFFF);
	}
	return TRUE;
}

static void game_setup_render(
	void)
{
	struct menu_host_view view;
	short page = page_up();
	boolean setup = page == _menu_host_page_setup;
	float rows_y = setup ? SETUP_ROWS_Y : EDIT_ROWS_Y;
	float spacing = setup ? SETUP_SPACING : EDIT_SPACING;
	char const *title;
	short slot;

	menu_game_setup.target_count = 0;
	/* (the rows as the widgets were last filled: none until they are, for
	this page) */
	pc_menu_host_view(&view);
	title = !setup ? "header_edit_game_type" : view.page != page ? "header_game_setup" :
		view.rules ? "header_host_rules" : view.bots ? "header_bots" : "header_game_setup";
	if (page == NONE || !frame_render(page_screen_name(page), title))
	{
		if (!menu_picture("pc\\bitmaps\\gradient", 0, -400.0f, 0.0f, 1440.0f, 0.0f, 0xFFFFFFFF))
			ui_overlay_rect(-400.0f, 0.0f, 1440.0f, 480.0f, 0.0f, 0x000A2080);
		menu_picture(!setup ? "pc\\main_menu\\multiplayer_type_select\\host_setup\\header_edit_game_type" :
			view.page == page && view.rules ? "pc\\chupathingy\\host\\header_host_rules" :
			view.page == page && view.bots ? "pc\\chupathingy\\host\\header_bots" :
			"pc\\main_menu\\multiplayer_type_select\\host_setup\\header_game_setup", 0, 35.0f, 11.0f, 0.0f, 0.0f,
			0xFFFFFFFF);
	}
	if (page == NONE)
		return;
	if (!setup)
	{
		for (slot = 0; slot < NUMBER_OF_MENU_HOST_PAGES; slot++)
		{
			float x = TABS_X + slot * TAB_SPACING;

			menu_picture_in_widget(slot == page ? "pc\\chupathingy\\host\\tab_on" : "pc\\chupathingy\\host\\tab_off", 0,
				x, TABS_Y, x + TAB_WIDTH, TABS_Y + TAB_HEIGHT, 0xFFFFFFFF);
			{
				struct menu_widget_look look;
				char name[64];

				/* (the tab's widget: tab_general_on, tab_general_off...) */
				snprintf(name, sizeof(name), SCREENS "tab_%s_%s", tab_names[slot], slot == page ? "on" : "off");
				if (pc_menu_widget_look(name, &look))
					menu_widget_text(&look, x, TABS_Y, 0, NULL);
			}
			if (slot != page)
				add_target(x, TABS_Y, x + TAB_WIDTH, TABS_Y + TAB_HEIGHT, NONE, slot, NONE);
		}
	}
	if (view.page == page)
	{
		short pass;

		/* (the row focused drawn after the others, its frame on top: the
		game type editor's rows are 24 apart and 28 high, and the next row
		covered its bottom edge; the pointer's targets stay in the rows'
		order) */
		for (pass = 0; pass < 2; pass++)
		for (slot = 0; slot < view.slot_count; slot++)
		{
			float top = rows_y + slot * spacing;
			boolean lit = slot == view.focused;

			if (!view.shown[slot])
				continue;
			if (pass == 0)
			{
				if (view.arrows[slot])
				{
					/* (the value's half steps it, the label's is A) */
					add_target(ROW_X + SPINNER_X - 12.0f, top, ROW_X + ROW_WIDTH, top + ROW_HEIGHT, slot, NONE, NONE);
				}
				add_target(ROW_X, top, ROW_X + ROW_WIDTH, top + ROW_HEIGHT, slot, NONE, NONE);
			}
			if (lit != (pass == 1))
				continue;
			/* (a row as its widgets draw it: row_0's picture, label and
			spinner, or the value shown in its place) */
			menu_screens_row(SCREENS "row_0", ROW_X, top, lit, view.label[slot], 0,
				view.arrows[slot] ? view.value[slot] : NULL, 0, view.arrows[slot]);
			if (!view.arrows[slot] && view.value[slot][0])
			{
				struct menu_widget_look look;
				char const *shown;
				short x, y;

				if (pc_menu_widget_child(SCREENS "row_0", 2, &shown, &x, &y) && pc_menu_widget_look(shown, &look))
					menu_widget_text(&look, ROW_X + x, top + y, 0, view.value[slot]);
			}
		}
		help_render(view.help);
	}
	/* (the prompts of the page's screen of widgets, where it has them) */
	{
		char const *const words[] = { "defaults", "back", "accept", "save", "white", "page", "edit_game_type" };
		short const buttons[] = { _gamepad_analog_button_x, _gamepad_analog_button_b, _gamepad_analog_button_a,
			_gamepad_analog_button_a, _gamepad_analog_button_white, _gamepad_analog_button_black, _gamepad_analog_button_y };
		short const count = (short)(setup ? (view.cooperative ? 3 : 7) : 6);
		char const *shown[7];
		float places[7][4];
		short word;

		for (word = 0; word < (short)NUMBEROF(words); word++)
			shown[word] = word < count && (setup ? word < 3 || word == 6 : word != 2) ? words[word] : NULL;
		if (menu_screens_prompts(page_screen_name(page), shown, (short)NUMBEROF(words), places))
		{
			for (word = 0; word < (short)NUMBEROF(words); word++)
			{
				if (shown[word] && places[word][2] > places[word][0])
					add_target(places[word][0] - 2.0f, places[word][1] - 2.0f, places[word][2] + 2.0f,
						places[word][3] + 2.0f, NONE, NONE, buttons[word]);
			}
			return;
		}
	}
	if (setup)
	{
		struct prompt const prompts[] =
		{
			{ UI_BUTTON_X, _gamepad_analog_button_x, 47.0f, "DEFAULTS" },
			{ UI_BUTTON_B, _gamepad_analog_button_b, 410.0f, "BACK" },
			{ UI_BUTTON_A, _gamepad_analog_button_a, 516.0f, "ACCEPT" },
			/* (co-op has no game type to edit) */
			{ UI_BUTTON_Y, _gamepad_analog_button_y, 199.0f, "EDIT GAME TYPE" },
		};

		prompts_render(prompts, (short)(NUMBEROF(prompts) - (view.cooperative ? 1 : 0)));
	}
	else
	{
		struct prompt const prompts[] =
		{
			{ UI_BUTTON_X, _gamepad_analog_button_x, 54.0f, "DEFAULTS" },
			{ UI_BUTTON_LEFT_SHOULDER, _gamepad_analog_button_white, 206.0f, NULL },
			{ UI_BUTTON_RIGHT_SHOULDER, _gamepad_analog_button_black, 228.0f, "PAGE" },
			{ UI_BUTTON_B, _gamepad_analog_button_b, 372.0f, "BACK" },
			{ UI_BUTTON_A, _gamepad_analog_button_a, 478.0f, "SAVE" },
		};

		prompts_render(prompts, (short)NUMBEROF(prompts));
	}
}

struct menu_screen_class const menu_game_setup_screen =
{
	SCREENS "setup_screen",
	"game_setup",
	FALSE,
	game_setup_open,
	game_setup_press,
	game_setup_pointer,
	game_setup_render,
	NULL,
	game_setup_process,
};

#endif
