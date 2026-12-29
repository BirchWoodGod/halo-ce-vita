/*
MENU_MAIN.C

The Chupathingy menus' main menu on the overlay (issue #1935), drawn in
place of chupathingy/main_menu.xml's widgets while display.menus_engine is
"overlay". The same look: the Halo logo (with its duct tape when the Konami
code put it on), the rows (CAMPAIGN, MULTIPLAYER, PROFILES, SETTINGS, DELTA
with delta.menu_item, and QUIT) as the main menu's pictures, the row chosen
lit, and the version under them.

The main menu's screen of widgets stays up under it and still does the
work: each button is handed to it as the controller pressed it, so a row
opens what it opened (the Xbox's CAMPAIGN and MULTIPLAYER screens, or
PROFILES, SETTINGS and QUIT drawn on the overlay), with the same checks and
the same history. This screen is up whenever that main menu is the screen
up and nothing else of the overlay's is (menu_screens.c opens it), and goes
when another screen of widgets opens over it; for a frame it steps aside
when the menus' own work for the main menu is due (attract mode starting,
an error to show), which only the screen of widgets does. It also steps
aside while Online Games is up over the main menu (a game found, a party's
leader followed or an invite joined from outside it), whose join only goes
on while it takes the frame. The pointer picks a row, a click is A, a right
click B.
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

#include <stdio.h>
#include <string.h>

short ui_widget_port_screen_rows(long *tags, short maximum);
short ui_widget_port_screen_row_focused(void);
void ui_widget_port_screen_row_focus(short index);
boolean ui_widget_port_screen_press(short button);
long ui_widget_port_active_screen_tag(void);
boolean main_menu_screen_is_active(void);
void attract_mode_reset_timer(void);
void main_version_box_drawn(void);
boolean pc_menu_konami_event(boolean button, short index, short value);
void pc_menu_konami_keys(void);
boolean pc_menu_duct_tape_logo(int *drop);
boolean ui_widget_port_main_menu_work(void);
boolean virtual_keyboard_active(void);
#ifdef HALO_GAME_BROWSER
boolean browser_screen_active(void);
#endif

enum
{
	MAXIMUM_ROWS = 8,
};

/* the look: main_menu.xml's places (640 by 480) */
#define ROWS_X 192.0f
#define ROWS_Y 247.0f
#define ROW_SPACING 36.0f
#define ROW_WIDTH 256.0f
#define ROW_HEIGHT 33.0f
#define LOGO_Y 28.0f

#define MAIN_MENU "pc\\chupathingy\\main_menu"

static struct
{
	char const *tag;
	char const *bitmap;
	float x_offset;
} const row_looks[] =
{
	{ "pc\\chupathingy\\main_menu_campaign", "pc\\main_menu\\menu_load_campaign", 2.0f },
	{ "pc\\chupathingy\\main_menu_multiplayer", "pc\\main_menu\\menu_multiplayer", 0.0f },
	{ "pc\\chupathingy\\main_menu_profiles", "pc\\main_menu\\menu_profile", 0.0f },
	{ "pc\\chupathingy\\main_menu_settings", "pc\\main_menu\\menu_settings", 0.0f },
	{ "pc\\chupathingy\\main_menu_delta", "pc\\chupathingy\\main_menu\\menu_delta", 0.0f },
	{ "pc\\chupathingy\\main_menu_quit", "pc\\main_menu\\menu_quit", 0.0f },
};

static struct
{
	short pointer_x, pointer_y;
	/* stepped aside for a frame: the menus' own work for the main menu
	(attract mode, an error) is due */
	boolean held;
} menu_main;

/* whether the screen up is the Chupathingy main menu (its screen of
widgets) */
boolean menu_main_shown(
	void)
{
	long tag = ui_widget_port_active_screen_tag();
	char const *name = tag != NONE ? tag_get_name(tag) : NULL;

	return name && !_stricmp(name, MAIN_MENU) && main_menu_screen_is_active();
}

/* (menu_screens.c, each frame nothing of the overlay's is up) whether to
open it: the main menu is up, and it didn't just step aside */
boolean menu_main_should_open(
	void)
{
	if (menu_main.held)
	{
		menu_main.held = FALSE;
		return FALSE;
	}
#ifdef HALO_GAME_BROWSER
	if (browser_screen_active())
		return FALSE;
#endif
#ifdef HALO_HALO2
	/* (Halo 2 mode: this engine's main menu only Halo 2's front end's
	stand-in, halo2_mode.c) */
	{
		extern int halo2_mode_shell_hidden(void);

		if (halo2_mode_shell_hidden())
			return FALSE;
	}
#endif
	return menu_main_shown();
}

static void main_open(
	void)
{
	menu_main.pointer_x = menu_main.pointer_y = 0;
}

static void main_press(
	short button)
{
	/* (the Konami code's presses, seen first; its B and A kept from the
	menu: B would ask to quit, A open a row) */
	if (pc_menu_konami_event(TRUE, button, 1))
		return;
	ui_widget_port_screen_press(button);
}

/* each frame before the input: gone once the main menu isn't the screen
up (a screen of widgets a row opened); the keyboard's B and A letters for
the Konami code */
static boolean main_process(
	void)
{
	if (!menu_main_shown())
	{
		menu_screens_close();
		return TRUE;
	}
#ifdef HALO_GAME_BROWSER
	/* (Online Games opened over it: its join waits for its frame) */
	if (browser_screen_active())
	{
		menu_screens_close();
		return TRUE;
	}
#endif
	if (ui_widget_port_main_menu_work())
	{
		menu_main.held = TRUE;
		menu_screens_close();
		return TRUE;
	}
	pc_menu_konami_keys();
	return FALSE;
}

static short row_at(
	short x,
	short y,
	short count)
{
	short row;

	if (x < ROWS_X || x >= ROWS_X + ROW_WIDTH || y < ROWS_Y)
		return NONE;
	row = (short)((y - ROWS_Y) / ROW_SPACING);
	return row < count && y < ROWS_Y + row * ROW_SPACING + ROW_HEIGHT ? row : NONE;
}

static void main_pointer(
	struct halo_ui_pointer const *pointer)
{
	long tags[MAXIMUM_ROWS];
	short count = ui_widget_port_screen_rows(tags, MAXIMUM_ROWS);
	short row;

	if (pointer->right_clicks)
	{
		main_press(_gamepad_analog_button_b);
		return;
	}
	if (pointer->wheel_steps)
		main_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	if (pointer->moved && !pointer->touch && (pointer->x != menu_main.pointer_x || pointer->y != menu_main.pointer_y))
	{
		menu_main.pointer_x = pointer->x;
		menu_main.pointer_y = pointer->y;
		/* (the mouse moving is the player here, as a button is: attract
		mode's countdown from the start) */
		attract_mode_reset_timer();
		row = row_at(pointer->x, pointer->y, count);
		if (row != NONE && row != ui_widget_port_screen_row_focused())
		{
			ui_widget_port_screen_row_focus(row);
			ui_play_audio_feedback_sound(1);
		}
	}
	if (pointer->left_clicks && (row = row_at(pointer->click_x, pointer->click_y, count)) != NONE)
	{
		ui_widget_port_screen_row_focus(row);
		main_press(_gamepad_analog_button_a);
	}
}

static void main_render(
	void)
{
	long tags[MAXIMUM_ROWS];
	short count = ui_widget_port_screen_rows(tags, MAXIMUM_ROWS);
	short focused = ui_widget_port_screen_row_focused();
	short row;
	int drop = 0;
	boolean tape;

	/* (nothing while the on-screen keyboard is up over it, PROFILES' name
	for a first profile: the menus take no input then, so this screen stays
	open under the keyboard, and the overlay is drawn after it) */
	if (virtual_keyboard_active())
		return;
	tape = pc_menu_duct_tape_logo(&drop);
	/* (the logo, and the tape over it: the Konami code's) */
	menu_picture_in_widget("pc\\main_menu\\halo_logo", 0, 0.0f, LOGO_Y + drop, 640.0f, LOGO_Y + drop + 256.0f, 0xFFFFFFFF);
	if (tape)
	{
		menu_picture_in_widget("pc\\chupathingy\\main_menu\\duct_tape", 0, 0.0f, LOGO_Y + drop, 640.0f,
			LOGO_Y + drop + 256.0f, 0xFFFFFFFF);
	}
	for (row = 0; row < count; row++)
	{
		char const *name = tags[row] != NONE ? tag_get_name(tags[row]) : NULL;
		short look;

		for (look = 0; name && look < (short)NUMBEROF(row_looks); look++)
		{
			if (!_stricmp(name, row_looks[look].tag))
			{
				float x = ROWS_X + row_looks[look].x_offset, y = ROWS_Y + row * ROW_SPACING;

				menu_picture_in_widget(row_looks[look].bitmap, row == focused ? 1 : 0, x, y, x + ROW_WIDTH, y + ROW_HEIGHT,
					0xFFFFFFFF);
				break;
			}
		}
	}
	/* (the version under the rows: main.c draws it while the main menu's
	box asks for it) */
	main_version_box_drawn();
}

struct menu_screen_class const menu_main_screen =
{
	MAIN_MENU,
	"main",
	FALSE,
	main_open,
	main_press,
	main_pointer,
	main_render,
	NULL,
	main_process,
};

#endif
