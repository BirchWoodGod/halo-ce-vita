/*
SETUP_FOLDER.C

GAME FOLDER (setup.h): where Warthog looks for the player's game files - the
memory card (ux0:), the card an SD2Vita mounts as uma0:, or imc0: (the PS TV's
and the Vita 2000's internal storage) - or AUTOMATIC, the first of them that
has game files. The host shows it from the settings' GAME FOLDER row and from
the first start's maps screens (host/vita_setup.c), and keeps the choice
(host/vita_folder.c).

Each card's row says what is there and how much room it has; a card that is
not mounted stays in the list, dimmed, and cannot be chosen. Under the list
the screen says what Warthog will look for and where. Choosing never moves or
deletes a file: the player copies the folders, and the saves and settings
stay on the memory card whatever is chosen. Nothing here keeps the system
awake: the screen waits for the player as a menu does.
*/

#include "setup.h"
#include "setup_draw.h"
#include "setup_screens.h"
#include "setup_words.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	FOLDER_ROW_TOP = 158,
	FOLDER_ROW_HEIGHT = 50,
};

struct folder_screen
{
	const struct setup_system *system;
	const struct setup_folder *folder;
	struct setup_input input;
	long long free_bytes[SETUP_FOLDER_ROWS];
	int focus;
};

static const char *const row_names[SETUP_FOLDER_ROWS] = { WORDS_FOLDER_AUTO, WORDS_FOLDER_UX0, WORDS_FOLDER_UMA0,
	WORDS_FOLDER_IMC0 };

static int row_can(const struct setup_folder *folder, int row)
{
	return row == SETUP_FOLDER_AUTO || folder->cards[row].present;
}

/* the card AUTOMATIC would use: the first mounted one with game files, else
the memory card */
static int auto_card(const struct setup_folder *folder)
{
	int row;

	for (row = SETUP_FOLDER_AUTO + 1; row < SETUP_FOLDER_ROWS; row++)
	{
		if (folder->cards[row].present && folder->cards[row].has_files)
			return row;
	}
	return SETUP_FOLDER_AUTO + 1;
}

/* a size in MB with its thousands (1,774 MB) */
static void megabytes(long long bytes, char *text, size_t size)
{
	const long long mb = bytes >> 20;

	if (mb >= 1000)
		snprintf(text, size, "%lld,%03lld MB", mb / 1000, mb % 1000);
	else
		snprintf(text, size, "%lld MB", mb);
}

/* a row's line beside its name, and its colour */
static unsigned int row_status(const struct folder_screen *screen, int row, char *text, size_t size)
{
	const struct setup_folder *folder = screen->folder;
	char room[48] = "";

	if (row == SETUP_FOLDER_AUTO)
	{
		snprintf(text, size, WORDS_FOLDER_AUTO_NOW, folder->cards[auto_card(folder)].device);
		return SETUP_COLOR_STATUS;
	}
	if (!folder->cards[row].present)
	{
		snprintf(text, size, "%s", WORDS_FOLDER_NOT_THERE);
		return SETUP_COLOR_TEXT_DIM;
	}
	if (screen->free_bytes[row] >= 0)
	{
		char free_text[32];

		megabytes(screen->free_bytes[row], free_text, sizeof(free_text));
		snprintf(room, sizeof(room), WORDS_FOLDER_FREE, free_text);
	}
	snprintf(text, size, "%s%s", folder->cards[row].has_files ? WORDS_FOLDER_HAS_FILES : WORDS_FOLDER_NO_FILES, room);
	return folder->cards[row].has_files ? SETUP_COLOR_GOOD : SETUP_COLOR_STATUS;
}

static void folder_draw(struct folder_screen *screen)
{
	const struct setup_system *system = screen->system;
	const struct setup_folder *folder = screen->folder;
	const int can = row_can(folder, screen->focus);
	const int glyph[] = { setup_confirm_glyph(system), setup_back_glyph(system) };
	const char *const label[] = { WORDS_BUTTON_CHOOSE, WORDS_BUTTON_BACK };
	char text[400];
	float baseline;
	int row;

	if (!setup_draw_begin(system->version))
		return;
	setup_draw_title(60.0f, 104.0f, SETUP_ALIGN_LEFT, WORDS_FOLDER_TITLE);
	setup_draw_text(SETUP_FONT_TEXT, 21.0f, 62.0f, 134.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM, WORDS_FOLDER_UNDER);
	setup_draw_panel(40, 146, SETUP_WIDTH - 80, FOLDER_ROW_HEIGHT * SETUP_FOLDER_ROWS + 16);
	for (row = 0; row < SETUP_FOLDER_ROWS; row++)
	{
		const int top = FOLDER_ROW_TOP + row * FOLDER_ROW_HEIGHT;
		const unsigned int color = row_status(screen, row, text, sizeof(text));
		float x;

		if (row == screen->focus)
			setup_draw_selection(52, top - 4, SETUP_WIDTH - 104, FOLDER_ROW_HEIGHT - 6);
		x = setup_draw_text(SETUP_FONT_TEXT, 25.0f, 72.0f, (float)top + 27.0f, SETUP_ALIGN_LEFT, row_can(folder, row) ?
			SETUP_COLOR_TEXT : SETUP_COLOR_TEXT_DIM, row_names[row]);
		if (row == folder->choice)
			setup_draw_text(SETUP_FONT_TEXT, 17.0f, 72.0f + x + 12.0f, (float)top + 26.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_LABEL,
				WORDS_FOLDER_CHOSEN);
		setup_draw_fitted(19.0f, 470.0f, (float)top + 26.0f, SETUP_WIDTH - 470.0f - 76.0f, color, text);
	}
	if (!can)
	{
		snprintf(text, sizeof(text), WORDS_FOLDER_WHY_NOT_THERE, folder->cards[screen->focus].device);
		setup_draw_wrapped(SETUP_FONT_TEXT, 20.0f, 62.0f, 396.0f, SETUP_WIDTH - 124, 24.0f, SETUP_COLOR_WARNING, text);
	}
	else
	{
		const int card = screen->focus == SETUP_FOLDER_AUTO ? auto_card(folder) : screen->focus;

		snprintf(text, sizeof(text), screen->focus == SETUP_FOLDER_AUTO ? WORDS_FOLDER_WILL_AUTO : WORDS_FOLDER_WILL,
			folder->cards[card].folder);
		baseline = setup_draw_wrapped(SETUP_FONT_TEXT, 20.0f, 62.0f, 396.0f, SETUP_WIDTH - 124, 24.0f, SETUP_COLOR_TEXT,
			text);
		setup_draw_wrapped(SETUP_FONT_TEXT, 18.0f, 62.0f, baseline + 2.0f, SETUP_WIDTH - 124, 22.0f, SETUP_COLOR_STATUS,
			WORDS_FOLDER_NOTHING_MOVED);
	}
	setup_draw_text(SETUP_FONT_TEXT, 17.0f, 62.0f, 476.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM, WORDS_FOLDER_SAVES_STAY);
	setup_prompts(can ? 2 : 1, can ? glyph : glyph + 1, can ? label : label + 1);
	setup_present(system);
}

int setup_game_folder(const struct setup_system *system, const struct setup_folder *folder)
{
	struct folder_screen *screen = calloc(1, sizeof(*screen));
	char line[300];
	int dirty = 1, chosen = -1, row;

	if (!screen)
		return -1;
	screen->system = system;
	screen->folder = folder;
	screen->focus = folder->choice >= 0 && folder->choice < SETUP_FOLDER_ROWS && row_can(folder, folder->choice) ?
		folder->choice : SETUP_FOLDER_AUTO;
	for (row = SETUP_FOLDER_AUTO + 1; row < SETUP_FOLDER_ROWS; row++)
	{
		char status[200];

		screen->free_bytes[row] = folder->cards[row].present && system->free_space ?
			system->free_space(folder->cards[row].folder) : -1;
		row_status(screen, row, status, sizeof(status));
		snprintf(line, sizeof(line), "setup: game folder: %s %s: %s%s", folder->cards[row].device, folder->cards[row].folder,
			status, row == folder->choice ? " (the player's choice)" : "");
		if (system->log)
			system->log(line);
	}
	screen->input.held = system->buttons();
	for (;;)
	{
		unsigned int fresh;

		if (dirty)
			folder_draw(screen);
		dirty = 0;
		system->sleep_ms(SETUP_PASS_MILLISECONDS);
		fresh = setup_pressed(system, &screen->input);
		if ((fresh & SETUP_BUTTON_UP) && screen->focus > 0)
			screen->focus--, dirty = 1;
		if ((fresh & SETUP_BUTTON_DOWN) && screen->focus < SETUP_FOLDER_ROWS - 1)
			screen->focus++, dirty = 1;
		if (fresh & setup_back_button(system))
			break;
		if ((fresh & setup_confirm_button(system)) && row_can(folder, screen->focus))
		{
			chosen = screen->focus;
			break;
		}
	}
	if (chosen >= 0 && chosen != folder->choice)
	{
		const int card = chosen == SETUP_FOLDER_AUTO ? auto_card(folder) : chosen;
		char first[300];

		snprintf(first, sizeof(first), WORDS_FOLDER_DONE, folder->cards[card].folder);
		setup_notice_titled(system, WORDS_FOLDER_TITLE, first, WORDS_FOLDER_NOTHING_MOVED, 0);
	}
	else
		chosen = -1;
	snprintf(line, sizeof(line), "setup: game folder: %s", chosen < 0 ? "left as it was" : row_names[chosen]);
	if (system->log)
		system->log(line);
	free(screen);
	return chosen;
}
