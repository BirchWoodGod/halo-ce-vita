/*
SETUP_FIRST.C

The first start's screens after the maps are found (setup.h), each one also
opened later from the game's settings:

	YOUR GAMES             what is ready to play on this card
	                       (setup_games.c): Halo CE, and each Halo 2 and
	                       Halo 3 level compiled on a PC, ready, to send
	                       again or without its map; with none, what to do
	                       on the PC, and this Vita's Wi-Fi address for it
	COPY YOUR OLD SAVES?   the profiles of the Halo apps that came before
	                       (save_import.c), ticked to copy; then the copy,
	                       and what was and was not carried over

Halo CE never waits on any of it: every screen has a way on. Their words
are setup_words.h's.
*/

#include "save_import.h"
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
	GAMES_VISIBLE_LEVELS = 5,
	GAMES_LEVEL_HEIGHT = 26,
	SAVES_VISIBLE_ROWS = 4,
	SAVES_ROW_HEIGHT = 52,
	SAVES_LIST_TOP = 172,
	/* a notice that only tells goes on by itself after this */
	TOLD_MILLISECONDS = 20000,
};

static void log_text(const struct setup_system *system, const char *line)
{
	if (system->log)
		system->log(line);
}

/* ---------- YOUR GAMES */

struct games_screen
{
	const struct setup_system *system;
	const struct setup_games_places *places;
	struct setup_games games;
	struct setup_input input;
	int top;
	int wifi;
	char address[64];
};

static const char *const title_names[SETUP_GAMES_TITLES] = { WORDS_GAME_HALO2, WORDS_GAME_HALO3 };

/* a title's line: "2 levels ready, 1 to send again" */
unsigned int setup_games_title_status(const struct setup_games *games, int title, char *text, size_t size)
{
	const int ready = games->ready[title], again = games->send_again[title], no_map = games->no_map[title];
	const int closed = games->closed[title];
	size_t length = 0;

	text[0] = 0;
#if defined(VITA_MODES_SETUP_SOON) && VITA_MODES_SETUP_SOON
	/* (a build whose Halo 2 and Halo 3 wait for the PC's setup page: build.py --vita-modes-setup soon) */
	snprintf(text, size, "%s", WORDS_PICK_SETUP_SOON);
	return SETUP_COLOR_TEXT_DIM;
#endif
	if (!games->modes)
	{
		snprintf(text, size, "%s", WORDS_GAME_NOT_IN_VERSION);
		return SETUP_COLOR_TEXT_DIM;
	}
	if (!ready && !again && !no_map && !closed)
	{
		snprintf(text, size, "%s", WORDS_GAME_NO_LEVELS);
		return SETUP_COLOR_TEXT_DIM;
	}
	if (ready)
		length += (size_t)snprintf(text + length, size - length, WORDS_COUNT_READY, ready, ready == 1 ? WORDS_LEVEL :
			WORDS_LEVELS);
	if (again && length < size)
		length += (size_t)snprintf(text + length, size - length, length ? ", " WORDS_COUNT_SEND_AGAIN :
			WORDS_COUNT_SEND_AGAIN, again);
	if (no_map && length < size)
		length += (size_t)snprintf(text + length, size - length, length ? ", " WORDS_COUNT_NO_MAP : WORDS_COUNT_NO_MAP,
			no_map);
	if (closed && length < size)
		snprintf(text + length, size - length, length ? ", " WORDS_COUNT_CLOSED : WORDS_COUNT_CLOSED, closed);
	return again || no_map ? SETUP_COLOR_WARNING : ready ? SETUP_COLOR_GOOD : SETUP_COLOR_TEXT_DIM;
}

static void games_look(struct games_screen *screen)
{
	const struct setup_games *games = &screen->games;
	char line[400];
	int index;

	setup_games_scan(screen->places, &screen->games);
	screen->top = 0;
	screen->wifi = screen->system->wifi_address && screen->system->wifi_address(screen->address,
		(int)sizeof(screen->address));
	snprintf(line, sizeof(line), "setup: your games: Halo CE %s; Halo 2: %d ready, %d to send again, %d without a map; "
		"Halo 3: %d, %d, %d%s; Wi-Fi %s", games->halo_ready ? "ready" : "not found", games->ready[SETUP_GAMES_HALO2],
		games->send_again[SETUP_GAMES_HALO2], games->no_map[SETUP_GAMES_HALO2], games->ready[SETUP_GAMES_HALO3],
		games->send_again[SETUP_GAMES_HALO3], games->no_map[SETUP_GAMES_HALO3], games->modes ? "" :
		" (a build without their modes)", screen->wifi ? screen->address : "not connected");
	log_text(screen->system, line);
	for (index = 0; index < games->count; index++)
	{
		const struct setup_games_level *level = &games->levels[index];

		snprintf(line, sizeof(line), "setup: your games: %s %s (%s): %s", title_names[level->title], level->folder,
			level->name, level->state == SETUP_LEVEL_READY ? "ready" : level->state == SETUP_LEVEL_SEND_AGAIN ?
			"made for another version" : level->state == SETUP_LEVEL_CLOSED ? "closed in this build" :
			"its map is not on the card");
		log_text(screen->system, line);
	}
}

static void games_draw_none(const struct games_screen *screen)
{
	static const char *const steps[] = { WORDS_PC_STEP_1, WORDS_PC_STEP_2, WORDS_PC_STEP_3 };
	char text[400];
	float baseline;
	int index;

	baseline = setup_draw_wrapped(SETUP_FONT_TEXT, 20.0f, 66.0f, 284.0f, SETUP_WIDTH - 132, 24.0f, SETUP_COLOR_TEXT,
		WORDS_NONE_LEAD);
	baseline += 8.0f;
	for (index = 0; index < 3; index++, baseline += 25.0f)
	{
		snprintf(text, sizeof(text), "%d", index + 1);
		setup_draw_text(SETUP_FONT_TEXT, 21.0f, 74.0f, baseline, SETUP_ALIGN_LEFT, SETUP_COLOR_LABEL, text);
		setup_draw_text(SETUP_FONT_TEXT, 21.0f, 100.0f, baseline, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT, steps[index]);
	}
	baseline += 4.0f;
	if (screen->wifi)
	{
		snprintf(text, sizeof(text), WORDS_WIFI_UP, screen->address);
		setup_draw_text(SETUP_FONT_TEXT, 20.0f, 66.0f, baseline, SETUP_ALIGN_LEFT, SETUP_COLOR_GOOD, text);
	}
	else
	{
		setup_draw_fitted(19.0f, 66.0f, baseline, SETUP_WIDTH - 132.0f, SETUP_COLOR_WARNING, WORDS_WIFI_DOWN);
		baseline += 23.0f;
		setup_draw_text(SETUP_FONT_TEXT, 19.0f, 66.0f, baseline, SETUP_ALIGN_LEFT, SETUP_COLOR_STATUS, WORDS_WIFI_CARD);
	}
}

static void games_draw_levels(struct games_screen *screen)
{
	const struct setup_games *games = &screen->games;
	const int again = games->send_again[SETUP_GAMES_HALO2] + games->send_again[SETUP_GAMES_HALO3];
	const int no_map = games->no_map[SETUP_GAMES_HALO2] + games->no_map[SETUP_GAMES_HALO3];
	char text[400];
	float baseline = 420.0f;
	int row;

	if (screen->top > games->count - GAMES_VISIBLE_LEVELS)
		screen->top = games->count - GAMES_VISIBLE_LEVELS;
	if (screen->top < 0)
		screen->top = 0;
	for (row = 0; row < GAMES_VISIBLE_LEVELS && screen->top + row < games->count; row++)
	{
		const struct setup_games_level *level = &games->levels[screen->top + row];
		const float at = 282.0f + (float)(row * GAMES_LEVEL_HEIGHT);

		setup_draw_fitted(21.0f, 66.0f, at, 300.0f, SETUP_COLOR_TEXT, level->name);
		setup_draw_text(SETUP_FONT_TEXT, 19.0f, 380.0f, at, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM,
			title_names[level->title]);
		if (level->state == SETUP_LEVEL_CLOSED)
		{
			const char *why = NULL;

			setup_games_level_closed(level->title, level->folder, -1, &why);
			setup_draw_fitted(19.0f, 500.0f, at, SETUP_WIDTH - 500.0f - 60.0f, SETUP_COLOR_TEXT_DIM, why ? why : "");
			continue;
		}
		setup_draw_text(SETUP_FONT_TEXT, 19.0f, 500.0f, at, SETUP_ALIGN_LEFT, level->state == SETUP_LEVEL_READY ?
			SETUP_COLOR_GOOD : SETUP_COLOR_WARNING, level->state == SETUP_LEVEL_READY ? WORDS_LEVEL_READY :
			level->state == SETUP_LEVEL_SEND_AGAIN ? WORDS_LEVEL_SEND_AGAIN : WORDS_LEVEL_NO_MAP);
	}
	if (screen->top > 0)
		setup_draw_text(SETUP_FONT_TEXT, 16.0f, SETUP_WIDTH - 60.0f, 278.0f, SETUP_ALIGN_RIGHT, SETUP_COLOR_FAINT,
			WORDS_MORE_ABOVE);
	if (screen->top + GAMES_VISIBLE_LEVELS < games->count)
		setup_draw_text(SETUP_FONT_TEXT, 16.0f, SETUP_WIDTH - 60.0f, 386.0f, SETUP_ALIGN_RIGHT, SETUP_COLOR_FAINT,
			WORDS_MORE_BELOW);
	setup_draw_rectangle(64, 398, SETUP_WIDTH - 128, 1, SETUP_COLOR_SEPARATOR);
	if (again || no_map)
	{
		setup_draw_fitted(19.0f, 66.0f, baseline, SETUP_WIDTH - 132.0f, SETUP_COLOR_WARNING, no_map ? WORDS_NO_MAP_WHY :
			WORDS_SEND_AGAIN_WHY);
		baseline += 23.0f;
	}
	setup_draw_text(SETUP_FONT_TEXT, 19.0f, 66.0f, baseline, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT, again || no_map ?
		WORDS_SEND_HOW : WORDS_ADD_HOW);
	baseline += 23.0f;
	if (screen->wifi)
	{
		snprintf(text, sizeof(text), WORDS_WIFI_UP, screen->address);
		setup_draw_text(SETUP_FONT_TEXT, 19.0f, 66.0f, baseline, SETUP_ALIGN_LEFT, SETUP_COLOR_GOOD, text);
	}
	else
		setup_draw_fitted(19.0f, 66.0f, baseline, SETUP_WIDTH - 132.0f, SETUP_COLOR_STATUS, again || no_map ?
			WORDS_WIFI_DOWN : WORDS_WIFI_CARD);
}

static void games_draw(struct games_screen *screen)
{
	const struct setup_system *system = screen->system;
	const struct setup_games *games = &screen->games;
	const int glyph[] = { setup_confirm_glyph(system), SETUP_GLYPH_TRIANGLE };
	const char *const label[] = { WORDS_BUTTON_CONTINUE, WORDS_BUTTON_LOOK_AGAIN };
	char text[200];
	int title;

	if (!setup_draw_begin(system->version))
		return;
	setup_draw_title(60.0f, 104.0f, SETUP_ALIGN_LEFT, WORDS_GAMES_TITLE);
	setup_draw_text(SETUP_FONT_TEXT, 21.0f, 62.0f, 134.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM, WORDS_GAMES_UNDER);
	setup_draw_panel(40, 146, SETUP_WIDTH - 80, 100);
	setup_draw_text(SETUP_FONT_TEXT, 23.0f, 66.0f, 177.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT, WORDS_GAME_HALO);
	setup_draw_text(SETUP_FONT_TEXT, 21.0f, 380.0f, 177.0f, SETUP_ALIGN_LEFT, games->halo_ready ? SETUP_COLOR_GOOD :
		SETUP_COLOR_BAD, games->halo_ready ? WORDS_GAME_READY : WORDS_GAME_HALO_MISSING);
	for (title = 0; title < SETUP_GAMES_TITLES; title++)
	{
		const float baseline = 206.0f + (float)(title * 29);
		const unsigned int color = setup_games_title_status(games, title, text, sizeof(text));

		setup_draw_text(SETUP_FONT_TEXT, 23.0f, 66.0f, baseline, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT, title_names[title]);
		setup_draw_text(SETUP_FONT_TEXT, 21.0f, 380.0f, baseline, SETUP_ALIGN_LEFT, color, text);
	}
	if (games->modes)
	{
		setup_draw_panel(40, 254, SETUP_WIDTH - 80, 226);
		if (games->count)
			games_draw_levels(screen);
		else
		{
			games_draw_none(screen);
			setup_draw_text(SETUP_FONT_TEXT, 17.0f, 66.0f, 468.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM,
				games->halo_ready ? WORDS_GAMES_LATER_HALO : WORDS_GAMES_LATER);
		}
	}
	else
		setup_draw_text(SETUP_FONT_TEXT, 19.0f, 62.0f, 284.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM, WORDS_GAMES_LATER);
	setup_prompts(2, glyph, label);
	setup_present(system);
}

void setup_your_games(const struct setup_system *system, const struct setup_games_places *places,
	unsigned long long milliseconds)
{
	struct games_screen *screen = calloc(1, sizeof(*screen));
	unsigned long long start = system->now_ms();
	int dirty = 1;

	if (!screen)
		return;
	screen->system = system;
	screen->places = places;
	games_look(screen);
	screen->input.held = system->buttons();
	for (;;)
	{
		unsigned int fresh;

		if (dirty)
			games_draw(screen);
		dirty = 0;
		system->sleep_ms(SETUP_PASS_MILLISECONDS);
		fresh = setup_pressed(system, &screen->input);
		if (fresh)
			start = system->now_ms();
		if (fresh & (setup_confirm_button(system) | setup_back_button(system)))
			break;
		if (milliseconds && system->now_ms() - start >= milliseconds)
		{
			log_text(system, "setup: your games: nobody at the buttons, going on");
			break;
		}
		if (fresh & SETUP_BUTTON_TRIANGLE)
		{
			log_text(system, "setup: your games: looking again");
			games_look(screen);
			dirty = 1;
		}
		if ((fresh & SETUP_BUTTON_UP) && screen->top > 0)
			screen->top--, dirty = 1;
		if ((fresh & SETUP_BUTTON_DOWN) && screen->top + GAMES_VISIBLE_LEVELS < screen->games.count)
			screen->top++, dirty = 1;
	}
	free(screen);
}

/* ---------- the old saves */

struct saves_screen
{
	const struct setup_system *system;
	struct save_import *import;
	struct setup_input input;
	int selected;
	int top;
	int nothing_ticked;
	unsigned long long awake_at;
};

static const char *profile_note(const struct save_import_profile *profile)
{
	return !profile->valid ? WORDS_SAVES_UNREADABLE : profile->clash ? WORDS_SAVES_CLASH : profile->twin >= 0 ?
		WORDS_SAVES_TWICE : "";
}

static void tick_box(int x, int y, int ticked, unsigned int color)
{
	setup_draw_rectangle(x, y, 22, 2, color);
	setup_draw_rectangle(x, y + 20, 22, 2, color);
	setup_draw_rectangle(x, y, 2, 22, color);
	setup_draw_rectangle(x + 20, y, 2, 22, color);
	if (ticked)
		setup_draw_rectangle(x + 5, y + 5, 12, 12, SETUP_COLOR_GOOD);
}

static void saves_draw(struct saves_screen *screen)
{
	const struct setup_system *system = screen->system;
	const struct save_import *import = screen->import;
	const int glyph[] = { setup_confirm_glyph(system), SETUP_GLYPH_SQUARE, setup_back_glyph(system) };
	const char *const label[] = { WORDS_BUTTON_COPY, WORDS_BUTTON_TICK, WORDS_BUTTON_NOT_NOW };
	char text[200];
	int row;

	if (!setup_draw_begin(system->version))
		return;
	setup_draw_title(60.0f, 104.0f, SETUP_ALIGN_LEFT, WORDS_SAVES_TITLE);
	setup_draw_text(SETUP_FONT_TEXT, 21.0f, 62.0f, 134.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM, WORDS_SAVES_UNDER);
	setup_draw_panel(40, 146, SETUP_WIDTH - 80, SAVES_VISIBLE_ROWS * SAVES_ROW_HEIGHT + 16);
	if (screen->selected < screen->top)
		screen->top = screen->selected;
	if (screen->selected >= screen->top + SAVES_VISIBLE_ROWS)
		screen->top = screen->selected - SAVES_VISIBLE_ROWS + 1;
	for (row = 0; row < SAVES_VISIBLE_ROWS && screen->top + row < import->profile_count; row++)
	{
		const struct save_import_profile *profile = &import->profiles[screen->top + row];
		const int y = 154 + row * SAVES_ROW_HEIGHT;
		const char *note = profile_note(profile);

		if (screen->top + row == screen->selected)
			setup_draw_selection(48, y + 1, SETUP_WIDTH - 96, SAVES_ROW_HEIGHT - 2);
		tick_box(64, y + 8, profile->picked, profile->valid ? SETUP_COLOR_LABEL : SETUP_COLOR_FAINT);
		setup_draw_fitted(24.0f, 102.0f, (float)y + 26.0f, 380.0f, profile->valid ? SETUP_COLOR_TEXT : SETUP_COLOR_FAINT,
			profile->name);
		snprintf(text, sizeof(text), WORDS_SAVES_FROM, import->sources[profile->source].app);
		setup_draw_text(SETUP_FONT_TEXT, 20.0f, 500.0f, (float)y + 26.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_STATUS, text);
		if (*note)
			setup_draw_fitted(17.0f, 102.0f, (float)y + 45.0f, SETUP_WIDTH - 170.0f, profile->valid ? SETUP_COLOR_WARNING :
				SETUP_COLOR_BAD, note);
	}
	if (screen->top > 0)
		setup_draw_text(SETUP_FONT_TEXT, 16.0f, SETUP_WIDTH - 60.0f, 168.0f, SETUP_ALIGN_RIGHT, SETUP_COLOR_FAINT,
			WORDS_MORE_ABOVE);
	if (screen->top + SAVES_VISIBLE_ROWS < import->profile_count)
		setup_draw_text(SETUP_FONT_TEXT, 16.0f, SETUP_WIDTH - 60.0f, 362.0f, SETUP_ALIGN_RIGHT, SETUP_COLOR_FAINT,
			WORDS_MORE_BELOW);
	if (screen->nothing_ticked)
		setup_draw_text(SETUP_FONT_TEXT, 20.0f, 62.0f, 406.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_WARNING,
			WORDS_SAVES_NONE_TICKED);
	else
		setup_draw_text(SETUP_FONT_TEXT, 20.0f, 62.0f, 406.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT, WORDS_SAVES_NOTE_1);
	setup_draw_text(SETUP_FONT_TEXT, 20.0f, 62.0f, 434.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT, WORDS_SAVES_NOTE_2);
	setup_prompts(3, glyph, label);
	setup_present(system);
}

static void copying_draw(const struct setup_system *system, int done, int total)
{
	char text[64];

	if (!setup_draw_begin(system->version))
		return;
	setup_draw_title(60.0f, 120.0f, SETUP_ALIGN_LEFT, WORDS_COPYING_TITLE);
	setup_draw_panel(40, 204, SETUP_WIDTH - 80, 170);
	setup_draw_progress(66, 268, SETUP_WIDTH - 132, 30, total ? (float)done / (float)total : 0.0f);
	snprintf(text, sizeof(text), "%d / %d", done, total);
	setup_draw_text(SETUP_FONT_TEXT, 22.0f, 66.0f, 332.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_STATUS, text);
	setup_draw_text(SETUP_FONT_TEXT, 19.0f, 66.0f, 440.0f, SETUP_ALIGN_LEFT, SETUP_COLOR_TEXT_DIM, WORDS_COPYING_KEEP);
	setup_present(system);
}

/* (save_import_system.progress) the bar, and the system kept awake */
static void copying_progress(void *context, int done, int total)
{
	struct saves_screen *screen = context;
	const unsigned long long now = screen->system->now_ms();

	copying_draw(screen->system, done, total);
	if (screen->system->keep_awake && now - screen->awake_at >= 1000)
	{
		screen->system->keep_awake();
		screen->awake_at = now;
	}
}

/* names joined: "Chief, Bob" */
static void names_of(const struct save_import *import, int copied, char *text, size_t size)
{
	size_t length = 0;
	int index;

	text[0] = 0;
	for (index = 0; index < import->profile_count && length + 4 < size; index++)
	{
		const struct save_import_profile *profile = &import->profiles[index];

		/* (copied; or valid, in Warthog already, and left alone) */
		if (copied ? profile->result == SAVE_IMPORT_PROFILE_NOT_COPIED : !(profile->valid && profile->clash &&
			profile->result == SAVE_IMPORT_PROFILE_NOT_COPIED))
			continue;
		length += (size_t)snprintf(text + length, size - length, "%s%s", length ? ", " : "", profile->name);
	}
}

static void copied_screen(struct saves_screen *screen)
{
	const struct setup_system *system = screen->system;
	const struct save_import *import = screen->import;
	const int glyph[] = { setup_confirm_glyph(system) };
	const char *const label[] = { WORDS_BUTTON_CONTINUE };
	char names[400], text[600];
	unsigned long long start = system->now_ms();
	float baseline = 166.0f;
	int index;

	if (setup_draw_begin(system->version))
	{
		setup_draw_title(60.0f, 104.0f, SETUP_ALIGN_LEFT, WORDS_COPIED_TITLE);
		setup_draw_panel(40, 130, SETUP_WIDTH - 80, 346);
		names_of(import, 1, names, sizeof(names));
		snprintf(text, sizeof(text), WORDS_COPIED_NAMES, names);
		baseline = setup_draw_wrapped(SETUP_FONT_TEXT, 22.0f, 66.0f, baseline, SETUP_WIDTH - 132, 28.0f, SETUP_COLOR_GOOD,
			text);
		for (index = 0; index < import->profile_count; index++)
		{
			if (import->profiles[index].result != SAVE_IMPORT_PROFILE_REPLACED)
				continue;
			snprintf(text, sizeof(text), WORDS_COPIED_REPLACED, import->profiles[index].name);
			baseline = setup_draw_wrapped(SETUP_FONT_TEXT, 19.0f, 66.0f, baseline, SETUP_WIDTH - 132, 24.0f,
				SETUP_COLOR_STATUS, text);
		}
		names_of(import, 0, names, sizeof(names));
		if (names[0])
		{
			snprintf(text, sizeof(text), WORDS_COPIED_SKIPPED, names);
			baseline = setup_draw_wrapped(SETUP_FONT_TEXT, 19.0f, 66.0f, baseline, SETUP_WIDTH - 132, 24.0f,
				SETUP_COLOR_STATUS, text);
		}
		if (import->settings_converted)
		{
			snprintf(text, sizeof(text), WORDS_COPIED_SETTINGS, import->settings_converted);
			baseline = setup_draw_wrapped(SETUP_FONT_TEXT, 19.0f, 66.0f, baseline, SETUP_WIDTH - 132, 24.0f,
				SETUP_COLOR_STATUS, text);
		}
		baseline = setup_draw_wrapped(SETUP_FONT_TEXT, 20.0f, 66.0f, baseline + 8.0f, SETUP_WIDTH - 132, 26.0f,
			SETUP_COLOR_TEXT, WORDS_COPIED_MIDDLE);
		if (import->forge_left || import->buttons_left || import->settings_left)
		{
			setup_draw_rectangle(64, (int)baseline - 12, SETUP_WIDTH - 128, 1, SETUP_COLOR_SEPARATOR);
			baseline += 10.0f;
			setup_draw_text(SETUP_FONT_TEXT, 19.0f, 66.0f, baseline, SETUP_ALIGN_LEFT, SETUP_COLOR_WARNING, WORDS_NOT_CARRIED);
			baseline += 24.0f;
			if (import->forge_left)
			{
				snprintf(text, sizeof(text), "- " WORDS_NOT_CARRIED_FORGE, import->forge_left, import->forge_left == 1 ?
					WORDS_FORGE_MAP : WORDS_FORGE_MAPS);
				setup_draw_fitted(18.0f, 78.0f, baseline, SETUP_WIDTH - 150.0f, SETUP_COLOR_TEXT_DIM, text);
				baseline += 23.0f;
			}
			if (import->buttons_left)
			{
				setup_draw_fitted(18.0f, 78.0f, baseline, SETUP_WIDTH - 150.0f, SETUP_COLOR_TEXT_DIM,
					"- " WORDS_NOT_CARRIED_BUTTONS);
				baseline += 23.0f;
			}
			if (import->settings_left)
			{
				setup_draw_fitted(18.0f, 78.0f, baseline, SETUP_WIDTH - 150.0f, SETUP_COLOR_TEXT_DIM,
					"- " WORDS_NOT_CARRIED_SETTINGS);
			}
		}
		setup_prompts(1, glyph, label);
		setup_present(system);
	}
	screen->input.held = system->buttons();
	while (!(setup_pressed(system, &screen->input) & (setup_confirm_button(system) | setup_back_button(system))) &&
		system->now_ms() - start < TOLD_MILLISECONDS)
		system->sleep_ms(SETUP_PASS_MILLISECONDS);
}

/* the copy, with the bar up and the system held awake for as long: 1 done */
static int saves_copy(struct saves_screen *screen, const struct save_import_system *save_system)
{
	const struct setup_system *system = screen->system;
	struct save_import_system with_progress = *save_system;
	int result;

	with_progress.progress = copying_progress;
	with_progress.context = screen;
	if (system->busy)
		system->busy(1);
	screen->awake_at = system->now_ms();
	copying_draw(system, 0, 1);
	result = save_import_copy(screen->import, &with_progress);
	if (system->busy)
		system->busy(0);
	if (result == SAVE_IMPORT_OK)
	{
		copied_screen(screen);
		return 1;
	}
	setup_notice_titled(system, WORDS_FAILED_TITLE, result == SAVE_IMPORT_NO_SPACE ? WORDS_FAILED_SPACE :
		result == SAVE_IMPORT_READ_FAILED ? WORDS_FAILED_READ : result == SAVE_IMPORT_CHECK_FAILED ? WORDS_FAILED_CHECK :
		WORDS_FAILED_WRITE, result == SAVE_IMPORT_NO_SPACE ? WORDS_FAILED_SPACE_DO : WORDS_FAILED_DO, TOLD_MILLISECONDS);
	return 0;
}

int setup_old_saves(const struct setup_system *system, struct save_import *import,
	const struct save_import_system *save_system, int asked, unsigned long long milliseconds)
{
	struct saves_screen screen;
	unsigned long long start = system->now_ms();
	int dirty = 1, index;

	memset(&screen, 0, sizeof(screen));
	screen.system = system;
	screen.import = import;
	if (!save_import_scan(import, save_system))
	{
		if (asked)
			setup_notice_titled(system, WORDS_SAVES_NONE_TITLE, WORDS_SAVES_NONE_FIRST, WORDS_SAVES_NONE_SECOND,
				TOLD_MILLISECONDS);
		return 0;
	}
	screen.input.held = system->buttons();
	for (;;)
	{
		unsigned int fresh;

		if (dirty)
			saves_draw(&screen);
		dirty = 0;
		system->sleep_ms(SETUP_PASS_MILLISECONDS);
		fresh = setup_pressed(system, &screen.input);
		if (fresh)
			start = system->now_ms();
		if (milliseconds && system->now_ms() - start >= milliseconds)
		{
			log_text(system, "setup: old saves: nobody at the buttons, asked again at the next start");
			return 0;
		}
		if ((fresh & SETUP_BUTTON_UP) && screen.selected > 0)
			screen.selected--, dirty = 1;
		if ((fresh & SETUP_BUTTON_DOWN) && screen.selected + 1 < import->profile_count)
			screen.selected++, dirty = 1;
		if (fresh & SETUP_BUTTON_SQUARE)
		{
			save_import_pick(import, screen.selected, !import->profiles[screen.selected].picked);
			screen.nothing_ticked = 0;
			dirty = 1;
		}
		if (fresh & setup_back_button(system))
		{
			log_text(system, "setup: old saves: not now");
			setup_notice_titled(system, WORDS_NOT_NOW_TITLE, WORDS_NOT_NOW_FIRST, WORDS_NOT_NOW_SECOND, TOLD_MILLISECONDS);
			return 1;
		}
		if (fresh & setup_confirm_button(system))
		{
			int picked = 0;

			for (index = 0; index < import->profile_count; index++)
				picked += import->profiles[index].picked;
			if (!picked)
			{
				screen.nothing_ticked = 1;
				dirty = 1;
				continue;
			}
			return saves_copy(&screen, save_system);
		}
	}
}
