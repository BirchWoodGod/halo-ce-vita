/*
SETUP_PICK.C

CHOOSE A GAME (setup.h): the one screen where the player picks Halo: Combat
Evolved, Halo 2 or Halo 3, as the desktop's setup screen has its Play list.
The host shows it at a start when more than one game can be started, and
whenever a game's menus ask for it (host/vita_setup.c: the settings' SWITCH
GAME row, Other Games in Halo 2 and Halo 3, the Guide's SWITCH GAME).

Each game's line is YOUR GAMES' (setup_games.c's scan, read only). A game
that cannot be started stays in the list, dimmed, and under the list the
screen says what is the matter and the one thing to do. Nothing here keeps
the system awake: the screen waits for the player as a menu does.
*/

#include "setup.h"
#include "setup_draw.h"
#include "setup_games.h"
#include "setup_screens.h"
#include "setup_words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	PICK_ROW_TOP = 158,
	PICK_ROW_HEIGHT = 62,
};

struct pick_screen
{
	const struct setup_system *system;
	const struct setup_pick *pick;
	struct setup_games games;
	struct setup_input input;
	int focus;
};

/* (build.py: an early access label beside Halo 3, the campaigns off) */
#ifndef VITA_H3_EARLY_ACCESS
#define VITA_H3_EARLY_ACCESS 0
#endif
#ifndef VITA_CAMPAIGN_OFF
#define VITA_CAMPAIGN_OFF 0
#endif
/* (build.py --vita-modes-setup soon: Halo 2 and Halo 3 listed, not started, until the PC's setup page is out) */
#ifndef VITA_MODES_SETUP_SOON
#define VITA_MODES_SETUP_SOON 0
#endif

static const char *const game_names[SETUP_PICK_GAMES] = { WORDS_GAME_HALO, WORDS_GAME_HALO2, WORDS_GAME_HALO3 };

int setup_pick_startable(const struct setup_pick *pick, const struct setup_games *games, int game)
{
	if (game == SETUP_PICK_HALO)
		return games->halo_ready;
	if (VITA_MODES_SETUP_SOON)
		return 0;
	return pick->in_app[game] && games->modes && games->ready[game == SETUP_PICK_HALO2 ? SETUP_GAMES_HALO2 :
		SETUP_GAMES_HALO3] > 0;
}

/* a game's line beside its name, and its colour */
static unsigned int game_status(const struct pick_screen *screen, int game, char *text, size_t size)
{
	const struct setup_games *games = &screen->games;
	const int title = game == SETUP_PICK_HALO2 ? SETUP_GAMES_HALO2 : SETUP_GAMES_HALO3;

	if (game == SETUP_PICK_HALO)
	{
		snprintf(text, size, "%s", games->halo_ready ? WORDS_GAME_READY : WORDS_GAME_HALO_MISSING);
		return games->halo_ready ? SETUP_COLOR_GOOD : SETUP_COLOR_BAD;
	}
	if (VITA_MODES_SETUP_SOON)
	{
		snprintf(text, size, "%s", WORDS_PICK_SETUP_SOON);
		return SETUP_COLOR_TEXT_DIM;
	}
	if (!screen->pick->in_app[game] || !games->modes)
	{
		snprintf(text, size, "%s", WORDS_PICK_NOT_IN_APP);
		return SETUP_COLOR_TEXT_DIM;
	}
	return setup_games_title_status(games, title, text, size);
}

/* why the game cannot be started (what), and the one thing to do */
static void game_why(const struct pick_screen *screen, int game, char *what, size_t what_size, const char **todo)
{
	const struct setup_games *games = &screen->games;
	const int title = game == SETUP_PICK_HALO2 ? SETUP_GAMES_HALO2 : SETUP_GAMES_HALO3;

	if (game == SETUP_PICK_HALO)
	{
		snprintf(what, what_size, "%s", WORDS_PICK_WHY_HALO_MISSING);
		*todo = WORDS_PICK_DO_HALO_MISSING;
	}
	else if (VITA_MODES_SETUP_SOON)
	{
		snprintf(what, what_size, WORDS_PICK_WHY_SETUP_SOON, game_names[game]);
		*todo = WORDS_PICK_DO_SETUP_SOON;
	}
	else if (!screen->pick->in_app[game] || !games->modes)
	{
		snprintf(what, what_size, WORDS_PICK_WHY_NOT_IN_APP, game_names[game]);
		*todo = WORDS_PICK_DO_FULL_APP;
	}
	else if (games->send_again[title] || games->no_map[title])
	{
		snprintf(what, what_size, WORDS_PICK_WHY_NONE_READY, game_names[game]);
		*todo = WORDS_PICK_DO_SEND_AGAIN;
	}
	else
	{
		snprintf(what, what_size, WORDS_PICK_WHY_NO_LEVELS, game_names[game]);
		*todo = WORDS_PICK_DO_SEND;
	}
}

static void pick_look(struct pick_screen *screen)
{
	char line[300];
	int game;

	setup_games_scan(screen->pick->places, &screen->games);
	for (game = 0; game < SETUP_PICK_GAMES; game++)
	{
		char status[200];

		game_status(screen, game, status, sizeof(status));
		snprintf(line, sizeof(line), "setup: choose a game: %s: %s (%s)", game_names[game], status,
			setup_pick_startable(screen->pick, &screen->games, game) ? "can be started" : "cannot be started");
		if (screen->system->log)
			screen->system->log(line);
	}
}

static void pick_draw(struct pick_screen *screen)
{
	const struct setup_system *system = screen->system;
	const int startable = setup_pick_startable(screen->pick, &screen->games, screen->focus);
	const int glyph[] = { setup_confirm_glyph(system), SETUP_GLYPH_TRIANGLE };
	const char *const label[] = { WORDS_BUTTON_PLAY, WORDS_BUTTON_YOUR_GAMES };
	char text[240];
	int game;

	if (!setup_draw_begin(system->version))
		return;
	setup_draw_title(60.0f, 104.0f, SETUP_ALIGN_LEFT, WORDS_PICK_TITLE);
	setup_draw_text(SETUP_FONT_TEXT, 21.0f, 62.0f, 134.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM, WORDS_PICK_UNDER);
	setup_draw_panel(40, 146, SETUP_WIDTH - 80, PICK_ROW_HEIGHT * SETUP_PICK_GAMES + 16);
	for (game = 0; game < SETUP_PICK_GAMES; game++)
	{
		const int top = PICK_ROW_TOP + game * PICK_ROW_HEIGHT;
		const int can = setup_pick_startable(screen->pick, &screen->games, game);
		const unsigned int color = game_status(screen, game, text, sizeof(text));

		if (game == screen->focus)
			setup_draw_selection(52, top - 4, SETUP_WIDTH - 104, PICK_ROW_HEIGHT - 6);
		setup_draw_text(SETUP_FONT_TEXT, 28.0f, 72.0f, (float)top + 33.0f, SETUP_ALIGN_LEFT, can ? SETUP_COLOR_TEXT :
			SETUP_COLOR_TEXT_DIM, game_names[game]);
#if VITA_H3_EARLY_ACCESS
		/* (an early access build: said beside Halo 3's name) */
		if (game == SETUP_PICK_HALO3)
			setup_draw_text(SETUP_FONT_TEXT, 19.0f, 176.0f, (float)top + 31.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_LABEL,
				WORDS_PICK_EARLY_ACCESS);
#endif
		setup_draw_fitted(21.0f, 420.0f, (float)top + 31.0f, SETUP_WIDTH - 420.0f - 76.0f, color, text);
	}
	if (startable)
	{
		snprintf(text, sizeof(text), "%s: %s", game_names[screen->focus], WORDS_PICK_READY_HINT);
		setup_draw_text(SETUP_FONT_TEXT, 20.0f, 62.0f, 382.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_STATUS, text);
#if VITA_CAMPAIGN_OFF
		/* (the campaigns off in this build: what Halo 2 and Halo 3 have in it) */
		if (screen->focus != SETUP_PICK_HALO)
			setup_draw_text(SETUP_FONT_TEXT, 20.0f, 62.0f, 408.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT,
				WORDS_PICK_MULTIPLAYER_ONLY);
#endif
	}
	else
	{
		const char *todo = "";

		game_why(screen, screen->focus, text, sizeof(text), &todo);
		setup_draw_text(SETUP_FONT_TEXT, 20.0f, 62.0f, 382.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_WARNING, text);
		setup_draw_wrapped(SETUP_FONT_TEXT, 20.0f, 62.0f, 408.0f, SETUP_WIDTH - 124, 24.0f, SETUP_COLOR_TEXT, todo);
	}
	setup_draw_wrapped(SETUP_FONT_TEXT, 17.0f, 62.0f, 462.0f, SETUP_WIDTH - 124, 20.0f, SETUP_COLOR_TEXT_DIM,
		WORDS_PICK_LATER);
	setup_prompts(startable ? 2 : 1, startable ? glyph : glyph + 1, startable ? label : label + 1);
	setup_present(system);
}

int setup_pick_game(const struct setup_system *system, const struct setup_pick *pick)
{
	struct pick_screen *screen = calloc(1, sizeof(*screen));
	int dirty = 1, chosen = SETUP_PICK_HALO, game;

	if (!screen)
		return chosen;
	screen->system = system;
	screen->pick = pick;
	pick_look(screen);
	/* (the bar on the game played last when it can be started, else on the
	first that can) */
	screen->focus = pick->first >= 0 && pick->first < SETUP_PICK_GAMES ? pick->first : SETUP_PICK_HALO;
	for (game = 0; game < SETUP_PICK_GAMES && !setup_pick_startable(pick, &screen->games, screen->focus); game++)
	{
		if (setup_pick_startable(pick, &screen->games, game))
			screen->focus = game;
	}
	screen->input.held = system->buttons();
	for (;;)
	{
		unsigned int fresh;

		if (dirty)
			pick_draw(screen);
		dirty = 0;
		system->sleep_ms(SETUP_PASS_MILLISECONDS);
		fresh = setup_pressed(system, &screen->input);
		if ((fresh & SETUP_BUTTON_UP) && screen->focus > 0)
			screen->focus--, dirty = 1;
		if ((fresh & SETUP_BUTTON_DOWN) && screen->focus < SETUP_PICK_GAMES - 1)
			screen->focus++, dirty = 1;
		if (fresh & SETUP_BUTTON_TRIANGLE)
		{
			setup_your_games(system, pick->places, 0);
			pick_look(screen);
			screen->input.held = system->buttons();
			dirty = 1;
		}
		if ((fresh & setup_confirm_button(system)) && setup_pick_startable(pick, &screen->games, screen->focus))
		{
			chosen = screen->focus;
			break;
		}
	}
	free(screen);
	return chosen;
}
