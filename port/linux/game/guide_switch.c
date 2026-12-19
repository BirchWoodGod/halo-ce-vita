/*
GUIDE_SWITCH.C

port, the Halo 2 / Halo 3 build: DELTA's SWITCH GAME (guide_switch.h). One
row, SWITCH GAME, that starts Chupathingy again on the setup screen's Play
section (launcher.c, launcher_restart_to_setup: the same as ADVANCED
SETUP), where the player picks Halo: Combat Evolved, Halo 2 or Halo 3 as at
any start - the setup screen's own list, A to play, X to make that game the
one Chupathingy starts in. Nothing here picks a game of its own.

Each game keeps its own saves and settings as it always has: Halo's
profiles and saved games, Halo 2's ([controls_halo2] in config.toml and its
own campaign saves) and Halo 3's (its profile file in saves/private) are
apart; switching changes none of them.

In a game (a campaign level or a multiplayer game; not Halo 2's or Halo
3's menus, which are levels of their own) the row asks for a second A: the game ends, and the campaign goes back to its last checkpoint
next time. Outside a game one A does it.

The Guide opens with F3, the controller's Guide button, or Back and Start
held together a second (delta_input_rules.h: for when Steam or the desktop
takes the Guide button).
*/

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "guide.h"
/* (launcher.h says whether the setup screen is in this build: HALO_LAUNCHER) */
#include "../src/launcher.h"
#include "guide_switch.h"

#ifdef HALO_GUIDE_SWITCH

#include "../src/ui_overlay.h"

#include <stdio.h>
#include <string.h>

int halo2_mode_game(void);
extern boolean pc_menu_setup_offered(void);
boolean h2_menu_scene(void);
boolean h3_menu_scene(void);

enum
{
	ROW_HEIGHT = 26,
	LINE_HEIGHT = 15,
	PANE_HEIGHT = 112,
};

static struct
{
	/* A pressed once in a game: the next one switches */
	boolean armed;
} guide_switch;

static char const *game_name(void)
{
	switch (halo2_mode_game())
	{
	case 2:
		return "HALO 2";
	case 3:
		return "HALO 3";
	default:
		return "HALO: COMBAT EVOLVED";
	}
}

/* in a game, not a front end: Halo 2's and Halo 3's menus are their main
menu levels (h2_menu.c, h3_menu.c), which the Guide counts as a game */
static boolean playing(boolean in_game)
{
	switch (halo2_mode_game())
	{
	case 2:
		return in_game && !h2_menu_scene();
	case 3:
		return in_game && !h3_menu_scene();
	default:
		return in_game;
	}
}

boolean guide_switch_shown(void)
{
	return pc_menu_setup_offered();
}

void guide_switch_open(void)
{
	guide_switch.armed = FALSE;
}

short guide_switch_rows(void)
{
	return 1;
}

void guide_switch_activate(boolean in_game, void (*message)(char const *text))
{
	in_game = playing(in_game);
	if (in_game && !guide_switch.armed)
	{
		guide_switch.armed = TRUE;
		if (message)
			message("Press A again to leave this game and switch.");
		return;
	}
	guide_switch.armed = FALSE;
	/* (Chupathingy starts again on the setup screen's Play, and this one
	quits) */
	if (!launcher_restart_to_setup() && message)
		message("The setup screen didn't start.");
}

char const *guide_switch_prompt(boolean in_game)
{
	in_game = playing(in_game);
	return in_game && guide_switch.armed ? "CONFIRM" : "SWITCH";
}

void guide_switch_render(float left, float top, float right, float bottom, boolean selected, boolean in_game)
{
	float y = top, x = left + 12;
	char text[96];

	in_game = playing(in_game);

	ui_style_glass(left, y, right - left, PANE_HEIGHT, 8, ui_style_color(UI_COLOR_PANE), ui_style_color(UI_COLOR_ROW_EDGE));
	ui_style_text(UI_TEXT_LABEL, x, y + 8, UI_ALIGN_LEFT, "NOW PLAYING");
	snprintf(text, sizeof(text), "%s", game_name());
	ui_style_text(UI_TEXT_TITLE, x, y + 22, UI_ALIGN_LEFT, text);
	y += 46;
	ui_style_text(UI_TEXT_LINE, x, y, UI_ALIGN_LEFT, "Chupathingy starts again on the setup screen's Play list:");
	ui_style_text(UI_TEXT_LINE, x, y + LINE_HEIGHT, UI_ALIGN_LEFT, "pick Halo: Combat Evolved, Halo 2 or Halo 3 there.");
	ui_style_text(UI_TEXT_LINE, x, y + 2 * LINE_HEIGHT, UI_ALIGN_LEFT, "Each game keeps its own saves and settings.");
	y = top + PANE_HEIGHT + 10;
	ui_style_setting_opens();
	ui_style_setting(left, y, right - left, ROW_HEIGHT, 1.0f, "SWITCH GAME", NULL,
		in_game && guide_switch.armed ? "PRESS A AGAIN" : NULL, selected);
	y += ROW_HEIGHT + 10;
	if (in_game)
		ui_style_text(guide_switch.armed ? UI_TEXT_WARNING : UI_TEXT_STATUS, left + 4, y, UI_ALIGN_LEFT,
			"This game ends: a campaign goes back to its last checkpoint.");
	y += LINE_HEIGHT + 6;
	ui_style_text(UI_TEXT_STATUS, left + 4, MAX(y, bottom - 2 * LINE_HEIGHT), UI_ALIGN_LEFT,
		"In the Play list: up and down pick, A plays, X makes it the default, B goes back.");
	ui_style_text(UI_TEXT_STATUS, left + 4, MAX(y, bottom - 2 * LINE_HEIGHT) + LINE_HEIGHT, UI_ALIGN_LEFT,
		"Open this Guide: the Guide button, or hold Back and Start a second. LB from FRIENDS: here.");
}

#endif
