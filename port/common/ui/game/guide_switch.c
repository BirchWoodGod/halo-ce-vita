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
#include "../../../linux/game/guide.h"
/* (launcher.h says whether the setup screen is in this build: HALO_LAUNCHER) */
#include "../../../linux/src/launcher.h"
#include "../../../linux/game/guide_switch.h"
#include "titles.h"

#ifdef HALO_GUIDE_SWITCH

#include "../../../linux/src/ui_overlay.h"

#include <stdio.h>
#include <string.h>

int halo2_mode_game(void);
extern boolean pc_menu_setup_offered(void);
boolean h2_menu_scene(void);
boolean h3_menu_scene(void);
boolean main_menu_is_active(void);
#ifdef HALO_CONSOLE_GAME_PICKER
int launcher_restart_to_setup(void);
int console_game_picker_offered(void);
#endif

enum
{
	ROW_HEIGHT = 26,
	LINE_HEIGHT = 15,
	PANE_HEIGHT = 56,
};

static struct
{
	/* A pressed once in a game: the next one switches */
	boolean armed;
} guide_switch;

/* NOW PLAYING: the title this copy plays (titles.h), named as the setup
screen's list and the game list name it */
static char const *game_name(void)
{
	static char name[64];
	char const *plain;
	int index;

	switch (title_current())
	{
	case TITLE_HALO2:
		return "HALO 2 (BETA)";
	case TITLE_HALO3:
		return "HALO 3 (BETA)";
	case TITLE_HALO3ODST:
		return "HALO 3: ODST (ALPHA)";
	case TITLE_STUBBS:
		return "STUBBS THE ZOMBIE (EARLY)";
	case TITLE_HALO1:
		return "HALO: COMBAT EVOLVED";
	default:
		plain = titles_plain_name(title_current());
		for (index = 0; plain[index] && index < (int)sizeof(name) - 1; index++)
			name[index] = (char)(plain[index] >= 'a' && plain[index] <= 'z' ? plain[index] - 32 : plain[index]);
		name[index] = 0;
		return name;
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

/* (guide.c, debug.delta_open) the title's own front end is up, or a game:
Halo 2's and Halo 3's main menus load after this engine's, and the Guide
opened before them was closed by their load */
boolean guide_switch_front_end_up(void)
{
	switch (halo2_mode_game())
	{
	case 2:
		return !main_menu_is_active() || h2_menu_scene();
	case 3:
		return !main_menu_is_active() || h3_menu_scene();
	default:
		return TRUE;
	}
}

boolean guide_switch_shown(void)
{
#ifdef HALO_CONSOLE_GAME_PICKER
	/* (a console: its port's picker, when it has more than one game to offer) */
	return console_game_picker_offered() != 0;
#else
	return pc_menu_setup_offered();
#endif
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
			message("Press again to switch.");
		return;
	}
	guide_switch.armed = FALSE;
	/* (Chupathingy starts again on the setup screen's Play, and this one
	quits) */
	if (!launcher_restart_to_setup() && message)
#ifdef HALO_CONSOLE_GAME_PICKER
		message("The list of games could not be opened.");
#else
		message("The setup screen didn't start.");
#endif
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
	y = top + PANE_HEIGHT + 10;
	ui_style_setting_opens();
	ui_style_setting(left, y, right - left, ROW_HEIGHT, 1.0f, "SWITCH GAME", NULL,
		in_game && guide_switch.armed ? "CONFIRM" : NULL, selected);
	y += ROW_HEIGHT + 10;
	if (in_game)
		ui_style_text(guide_switch.armed ? UI_TEXT_WARNING : UI_TEXT_STATUS, left + 4, y, UI_ALIGN_LEFT, "You'll leave this game.");
	(void)bottom;
}

#endif
