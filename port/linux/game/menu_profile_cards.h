/*
MENU_PROFILE_CARDS.H

The Chupathingy menus' SELECT PROFILE as cards (menu_profiles.c draws it):
the list's rows as cards, each with its profile's Spartan in its color (the
head and shoulders) and its name, Create New Profile's with the outline
and its question mark; and beside them the panel of the row chosen, its
name, its whole Spartan, and its Controls, Difficulty and Current Level.
The places, in the menus' 640 by 480, are chester's filmstrip of profiles
(OpenCE, relicensed GPL-3 under his grant): five rows 56 high between 86
and 394, from 20 to 389, the panel from 400 to 620. Here as plain numbers,
drawn by our overlay, so the layout can be checked without the game
(tools/test_menu_profile_cards.py).
*/

#ifndef MENU_PROFILE_CARDS_H
#define MENU_PROFILE_CARDS_H

enum
{
	PROFILE_CARDS_TOP = 86,
	PROFILE_CARDS_BOTTOM = 480 - PROFILE_CARDS_TOP,
	PROFILE_CARDS_ROWS = 5,
	PROFILE_CARD_HEIGHT = 56,
	PROFILE_CARD_LEFT = 20,
	PROFILE_CARD_RIGHT = 389,
	PROFILE_PANEL_LEFT = 400,
	PROFILE_PANEL_RIGHT = 620,
	/* the Spartan's art: the first 143 by 294 texels of each frame of
	player_color_marine_large, its last frame the outline of Create New
	Profile, its question mark on the chest, 44 texels further down than
	a Spartan's head */
	PROFILE_ART_WIDTH = 143,
	PROFILE_ART_HEIGHT = 294,
	PROFILE_ART_PORTRAIT = 82,
	PROFILE_ART_EMPTY_TOP = 44,
	/* the panel's text: a label's line, a value's, the space after a value */
	PROFILE_LABEL_LINE = 18,
	PROFILE_VALUE_LINE = 17,
	PROFILE_VALUE_GAP = 7,
	PROFILE_VALUE_LINES = 2,
	/* a value's box, this far in from the panel's sides (a label's: 8) */
	PROFILE_VALUE_MARGIN = 4,
	PROFILE_PANEL_DATA = 3,
};

struct profile_card_box
{
	float x0, y0, x1, y1;
};

/* the panel of the row chosen laid out: its title's box, its Spartan's,
and each line of data's label and value (shown[i] 0: none) and the
"Delta:" line's (shown_delta) */
struct profile_card_panel
{
	struct profile_card_box title;
	struct profile_card_box picture;
	int shown[PROFILE_PANEL_DATA];
	struct profile_card_box label[PROFILE_PANEL_DATA];
	struct profile_card_box value[PROFILE_PANEL_DATA];
	int shown_delta;
	struct profile_card_box delta;
};

static void profile_card_box_set(struct profile_card_box *box, float x0, float y0, float x1, float y1)
{
	box->x0 = x0;
	box->y0 = y0;
	box->x1 = x1;
	box->y1 = y1;
}

/* the row-th card shown (0 to PROFILE_CARDS_ROWS - 1), spread evenly from
the top to the bottom */
static void profile_card_row(int row, struct profile_card_box *box)
{
	int travel = PROFILE_CARDS_BOTTOM - PROFILE_CARDS_TOP - PROFILE_CARD_HEIGHT;
	int top = PROFILE_CARDS_TOP + (row * travel + (PROFILE_CARDS_ROWS - 1) / 2) / (PROFILE_CARDS_ROWS - 1);

	profile_card_box_set(box, PROFILE_CARD_LEFT, (float)top, PROFILE_CARD_RIGHT, (float)(top + PROFILE_CARD_HEIGHT));
}

/* the row shown at x, y; -1 none */
static int profile_card_row_at(float x, float y, int rows_shown)
{
	int row;

	for (row = 0; row < rows_shown && row < PROFILE_CARDS_ROWS; row++)
	{
		struct profile_card_box box;

		profile_card_row(row, &box);
		if (x >= box.x0 && x < box.x1 && y >= box.y0 && y < box.y1)
			return row;
	}
	return -1;
}

/* the first row shown, so the one chosen is on the list */
static int profile_cards_first(int first, int chosen, int items)
{
	if (chosen < first)
		first = chosen;
	else if (chosen >= first + PROFILE_CARDS_ROWS)
		first = chosen - PROFILE_CARDS_ROWS + 1;
	if (first > items - PROFILE_CARDS_ROWS)
		first = items - PROFILE_CARDS_ROWS;
	return first < 0 ? 0 : first;
}

static void profile_card_panel_box(struct profile_card_box *box)
{
	profile_card_box_set(box, PROFILE_PANEL_LEFT, PROFILE_CARDS_TOP, PROFILE_PANEL_RIGHT, PROFILE_CARDS_BOTTOM);
}

/* a card's Spartan, its head and shoulders, at its left (empty: Create New
Profile's outline, around its question mark), the share of the frame
drawn in texels (source), and where its name goes (text) */
static void profile_card_portrait(struct profile_card_box const *card, int empty, struct profile_card_box *picture,
	struct profile_card_box *source, struct profile_card_box *text)
{
	float top = empty ? PROFILE_ART_EMPTY_TOP : 0;

	profile_card_box_set(source, 0, top, PROFILE_ART_WIDTH, top + PROFILE_ART_PORTRAIT);
	profile_card_box_set(picture, card->x0 + 5, card->y0 + 2, card->x0 + 96, card->y1 - 2);
	profile_card_box_set(text, card->x0 + 96, card->y0, card->x1 - 8, card->y1);
}

/* the panel laid out for the lines its data takes (lines[i]: the value's,
0 none) and the "Delta:" line (delta): the title, the Spartan (as tall as
fits, at most 132 high, as wide as its art is for that), then the data,
then the "Delta:" line at the panel's bottom */
static void profile_card_panel_layout(int const lines[PROFILE_PANEL_DATA], int delta, struct profile_card_panel *panel)
{
	struct profile_card_box box;
	float x, y, needed = 0, height, width, bottom;
	int i;

	profile_card_panel_box(&box);
	x = (box.x0 + box.x1) / 2;
	bottom = box.y1 - 4;
	profile_card_box_set(&panel->title, box.x0 + 8, box.y0 + 8, box.x1 - 8, box.y0 + 34);
	for (i = 0; i < PROFILE_PANEL_DATA; i++)
	{
		int shown = lines[i] < PROFILE_VALUE_LINES ? lines[i] : PROFILE_VALUE_LINES;

		if (shown > 0)
			needed += PROFILE_LABEL_LINE + shown * PROFILE_VALUE_LINE + PROFILE_VALUE_GAP;
	}
	if (delta)
		needed += PROFILE_VALUE_LINE;
	height = bottom - needed - 2 - (box.y0 + 36);
	if (height > 132)
		height = 132;
	if (height < 0)
		height = 0;
	width = height * PROFILE_ART_WIDTH / PROFILE_ART_HEIGHT;
	profile_card_box_set(&panel->picture, x - width / 2, box.y0 + 36, x + width / 2, box.y0 + 36 + height);
	y = panel->picture.y1 + 2;
	for (i = 0; i < PROFILE_PANEL_DATA; i++)
	{
		int shown = lines[i] < PROFILE_VALUE_LINES ? lines[i] : PROFILE_VALUE_LINES;

		panel->shown[i] = shown > 0;
		if (shown <= 0)
		{
			profile_card_box_set(&panel->label[i], 0, 0, 0, 0);
			profile_card_box_set(&panel->value[i], 0, 0, 0, 0);
			continue;
		}
		profile_card_box_set(&panel->label[i], box.x0 + 8, y, box.x1 - 8, y + PROFILE_LABEL_LINE);
		y += PROFILE_LABEL_LINE;
		profile_card_box_set(&panel->value[i], box.x0 + PROFILE_VALUE_MARGIN, y, box.x1 - PROFILE_VALUE_MARGIN,
			y + shown * PROFILE_VALUE_LINE);
		y += shown * PROFILE_VALUE_LINE + PROFILE_VALUE_GAP;
	}
	panel->shown_delta = delta;
	if (delta)
		profile_card_box_set(&panel->delta, box.x0 + 8, bottom - PROFILE_VALUE_LINE, box.x1 - 8, bottom);
	else
		profile_card_box_set(&panel->delta, 0, 0, 0, 0);
}

/* a layout's name as the Xbox's card words it ("BUMPER JUMPER": "Bumper
Jumper"), a word's first letter kept as it is, the rest made small */
static void profile_card_title_case(char const *text, char *out, int size)
{
	int used = 0, first = 1;

	for (; text && *text && used < size - 1; text++)
	{
		char c = *text;

		if (!first && c >= 'A' && c <= 'Z')
			c = (char)(c - 'A' + 'a');
		first = c == ' ' || c == '-' || c == '/';
		out[used++] = c;
	}
	if (size > 0)
		out[used] = '\0';
}

#endif
