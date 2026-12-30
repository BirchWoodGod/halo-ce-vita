/*
STEAM_DECK_MODEL.H

Which Steam Deck the game runs on, by the board's name in the firmware's
tables (/sys/class/dmi/id/board_name, which SteamOS and other systems on
the Deck can read without root): Valve's "Jupiter" is the LCD Deck (a 60 Hz
screen), "Galileo" the OLED Deck (90 Hz, HDR). Anything else is no Deck.
The Steam Deck build (configure.py --steam-deck) logs it at the start and
shows it on the Guide's ABOUT page. Its defaults are the same on both: the
FRAME RATE row's DISPLAY follows the screen's rate (60 or 90). The LCD Deck's
rows don't offer FRAME RATE's 90 or HDR's HDR DISPLAY (settings_rows.c), and
a file's 90 or HDR DISPLAY runs as 60 or TONE MAPPED there (port_config.c).
HALO_STEAM_DECK_BOARD gives a board's name in place of the machine's, for
the tests and for trying one Deck's settings on another machine.

No SDL, system or game dependency beyond the C library.
*/

#ifndef __HALO_STEAM_DECK_MODEL_H
#define __HALO_STEAM_DECK_MODEL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	STEAM_DECK_NONE,
	STEAM_DECK_LCD,
	STEAM_DECK_OLED,
};

/* the model a board's name says (its file's first line, its newline
included or not) */
static inline int steam_deck_model_of(const char *board)
{
	size_t length;

	if (!board)
		return STEAM_DECK_NONE;
	length = strcspn(board, "\r\n");
	if (length == 7 && !strncmp(board, "Jupiter", 7))
		return STEAM_DECK_LCD;
	if (length == 7 && !strncmp(board, "Galileo", 7))
		return STEAM_DECK_OLED;
	return STEAM_DECK_NONE;
}

/* this machine's (read once) */
static inline int steam_deck_model(void)
{
	static int model = -1;

	if (model < 0)
	{
		char board[64] = "";
		const char *given = getenv("HALO_STEAM_DECK_BOARD");
		FILE *file = given ? NULL : fopen("/sys/class/dmi/id/board_name", "r");

		if (given)
			snprintf(board, sizeof(board), "%s", given);
		if (file)
		{
			if (!fgets(board, sizeof(board), file))
				board[0] = '\0';
			fclose(file);
		}
		model = steam_deck_model_of(board);
	}
	return model;
}

static inline const char *steam_deck_model_name(int model)
{
	return model == STEAM_DECK_OLED ? "Steam Deck OLED" : model == STEAM_DECK_LCD ? "Steam Deck LCD" : NULL;
}

#endif
