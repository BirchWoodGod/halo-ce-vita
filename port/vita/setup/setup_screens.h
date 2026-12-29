/*
SETUP_SCREENS.H

What the setup's screens share (setup_flow.c's, used by setup_first.c too):
the buttons read with a held direction repeating, the confirm and back
buttons as the system has them, the prompts along the bottom, and a plain
notice.
*/

#ifndef WARTHOG_VITA_SETUP_SCREENS_H
#define WARTHOG_VITA_SETUP_SCREENS_H

#include "setup.h"

#include <stddef.h>

enum
{
	/* a screen's pause between two reads of the buttons */
	SETUP_PASS_MILLISECONDS = 16,
	/* a held direction repeats after this, then every REPEAT_EVERY */
	SETUP_REPEAT_DELAY = 400,
	SETUP_REPEAT_EVERY = 120,
};

struct setup_input
{
	unsigned int held;
	unsigned long long held_since;
	unsigned long long repeated_at;
};

/* the buttons pressed since the last call (a held direction repeating) */
unsigned int setup_pressed(const struct setup_system *system, struct setup_input *input);
unsigned int setup_confirm_button(const struct setup_system *system);
unsigned int setup_back_button(const struct setup_system *system);
int setup_confirm_glyph(const struct setup_system *system);
int setup_back_glyph(const struct setup_system *system);
/* the prompts along the bottom, from the left */
void setup_prompts(int count, const int *glyph, const char *const *label);
/* the picture shown */
void setup_present(const struct setup_system *system);
/* text in the text face's size, cut short with "..." to fit width */
void setup_draw_fitted(float size, float x, float baseline, float width, unsigned int color, const char *text);
/* a title's line on YOUR GAMES and CHOOSE A GAME ("2 levels ready, 1 to send
again"), and its colour */
struct setup_games;
unsigned int setup_games_title_status(const struct setup_games *games, int title, char *text, size_t size);
/* a notice under a title until the confirm or back button (or milliseconds
without one, 0: none) */
void setup_notice_titled(const struct setup_system *system, const char *title, const char *first, const char *second,
	unsigned long long milliseconds);

#endif
