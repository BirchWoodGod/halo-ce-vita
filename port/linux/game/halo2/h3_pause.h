/*
H3_PAUSE.H

Halo 3's own pause menu on a Halo 3 level: its start menu's frame, its GAME
and SETTINGS panes and its question box (ui\halox\start_menu\, ui\halox\dialog\
of the level's own map), in this engine's pause menu's place. What it does is
h3_pause.c's; how it is read and drawn h3_pause_ui.inc's (h3_forge_ui.c).
*/

#ifndef H3_PAUSE_H
#define H3_PAUSE_H

enum
{
	H3_PAUSE_TAB_GAME,
	H3_PAUSE_TAB_SETTINGS,
	NUMBER_OF_H3_PAUSE_TABS
};

#define H3_PAUSE_ROWS 8
#define H3_PAUSE_NAME 64

struct h3_pause_ui_view
{
	boolean campaign;
	short tab;
	short row_count, focus;
	/* each row's id in the pane's list ("leave_game") and its words */
	char ids[H3_PAUSE_ROWS][32];
	char rows[H3_PAUSE_ROWS][H3_PAUSE_NAME];
	/* a setting row's value, at the row's right ("NORMAL"); "" none */
	char values[H3_PAUSE_ROWS][H3_PAUSE_NAME];
	/* the player's name and colour (0xRRGGBB), on the frame's strip */
	wchar_t player_name[32];
	unsigned long player_color;
	/* the player's emblem's six numbers (h3_appearance.h), drawn in the strip's emblem place; FALSE none known */
	boolean has_emblem;
	unsigned char emblem[6];
	/* the question asked over it: its two answers, "" none asked */
	char title[H3_PAUSE_NAME], message[160];
	char answers[2][H3_PAUSE_NAME];
	short answer;
};

/* ---------- h3_pause_ui.inc */

/* whether this level's pause menu can be drawn: from its map's screens, or
in their manner where the map has none; FALSE off a Halo 3 level */
boolean h3_pause_ui_available(boolean campaign);
/* the menu's words by their string id's name ("leave_game"), the map's own
where it has them; FALSE for one it does not know */
boolean h3_pause_ui_words(char const *id, char *out, int size);
boolean h3_pause_ui_draw(struct h3_pause_ui_view const *view);
/* the mouse's targets of the last frame drawn (h3_menu_pointer.h): a tab's, a row's, an answer's, each its index */
enum
{
	H3_PAUSE_TARGET_TAB,
	H3_PAUSE_TARGET_ROW,
	H3_PAUSE_TARGET_ANSWER,
};
struct h3_pointer *h3_pause_ui_pointer(void);

/* ---------- h3_pause.c */

/* START on a Halo 3 level: TRUE when the menu is up (opened, or already) */
boolean h3_pause_open(void);
boolean h3_pause_open_controller(short controller);
/* each pass of the main loop */
void h3_pause_update(void);
/* the menu drawn over the game, in the HUD's place; FALSE when not up */
int h3_pause_draw(void);
/* whether the menu has that controller: the player stands still under it */
boolean h3_pause_has_controller(short gamepad_index);
/* (ui_widget.c, through halo2_mode.c) the mouse while the menu is up: TRUE when it took it */
struct halo_ui_pointer;
boolean h3_pause_pointer_take(struct halo_ui_pointer *pointer);

#endif
