/* tools/test_menu_profile_cards.py's program: port/linux/game/
menu_profile_cards.h's places, printed one to a line.

	menu_profile_cards_test rows
	menu_profile_cards_test at <x> <y> <rows shown>
	menu_profile_cards_test first <first> <chosen> <items>
	menu_profile_cards_test portrait <empty 0|1>
	menu_profile_cards_test panel <controls lines> <difficulty lines> <level lines> <delta 0|1>
	menu_profile_cards_test title <text> */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "menu_profile_cards.h"

static void print_box(char const *name, struct profile_card_box const *box)
{
	printf("%s %g %g %g %g\n", name, box->x0, box->y0, box->x1, box->y1);
}

int main(int argc, char **argv)
{
	struct profile_card_box box, picture, source, text;
	int row;

	if (argc < 2)
		return 2;
	if (!strcmp(argv[1], "rows"))
	{
		for (row = 0; row < PROFILE_CARDS_ROWS; row++)
		{
			profile_card_row(row, &box);
			print_box("row", &box);
		}
		profile_card_panel_box(&box);
		print_box("panel", &box);
		return 0;
	}
	if (!strcmp(argv[1], "at") && argc == 5)
	{
		printf("%d\n", profile_card_row_at((float)atof(argv[2]), (float)atof(argv[3]), atoi(argv[4])));
		return 0;
	}
	if (!strcmp(argv[1], "first") && argc == 5)
	{
		printf("%d\n", profile_cards_first(atoi(argv[2]), atoi(argv[3]), atoi(argv[4])));
		return 0;
	}
	if (!strcmp(argv[1], "portrait") && argc == 3)
	{
		profile_card_row(0, &box);
		profile_card_portrait(&box, atoi(argv[2]), &picture, &source, &text);
		print_box("card", &box);
		print_box("picture", &picture);
		print_box("source", &source);
		print_box("text", &text);
		return 0;
	}
	if (!strcmp(argv[1], "panel") && argc == 6)
	{
		struct profile_card_panel panel;
		int lines[PROFILE_PANEL_DATA];

		for (row = 0; row < PROFILE_PANEL_DATA; row++)
			lines[row] = atoi(argv[2 + row]);
		profile_card_panel_layout(lines, atoi(argv[5]), &panel);
		print_box("title", &panel.title);
		print_box("picture", &panel.picture);
		for (row = 0; row < PROFILE_PANEL_DATA; row++)
		{
			if (!panel.shown[row])
				continue;
			print_box("label", &panel.label[row]);
			print_box("value", &panel.value[row]);
		}
		if (panel.shown_delta)
			print_box("delta", &panel.delta);
		return 0;
	}
	if (!strcmp(argv[1], "title") && argc == 3)
	{
		char out[64];

		profile_card_title_case(argv[2], out, sizeof(out));
		printf("%s\n", out);
		return 0;
	}
	return 2;
}
