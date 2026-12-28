/* forge_menu_halo3.inc: a part of forge_menu.c (included at its end).
Halo 3's own Forge screens (halo2/h3_forge_ui.c): on a
Halo 3 multiplayer map the Forge menu's OBJECTS and PROPERTIES are drawn
with the map's sandbox screens (the object creation menu, the object
properties menu) - filled from the same state this menu keeps and driven by
the same input - in place of this menu's panel. LAYOUTS, SKY AND FOG and
OPTIONS have no Halo 3 screen and stay this menu's.

Nothing here runs outside Halo 3 mode (forge_menu_halo3_shown is FALSE),
and without HALO_HALO2 (a build with no Halo 2/3 mode) all of it is stubs. */

#ifdef HALO_HALO2
#include "../../../../linux/game/halo2/h3_forge_ui.h"
#include "input/input.h"
#include "game/game.h"
#include "../../../../linux/src/p2p.h"
#include "../../../../linux/src/port_config.h"

boolean halo3_mode_active(void);

/* Halo 3's creation menu's categories (its datasource's, in its order) and
the port's Forge category each one is */
static struct
{
	char const *name;
	short category;
} const forge_menu_halo3_categories[] =
{
	{ "category_weapons", _forge_category_weapons },
	{ "category_vehicles", _forge_category_vehicles },
	{ "category_equipment", _forge_category_equipment },
	{ "category_scenery", _forge_category_scenery },
	{ "category_teleporters", _forge_category_teleporters },
	{ "category_spawners", _forge_category_spawning },
	{ "category_goals", _forge_category_objectives },
};

/* the creation menu's category (its index), and whether the budget
summary (X) is up, its row */
static struct
{
	short category;
	boolean summary;
	short summary_row;
	/* the budget summary of one object (X on it: Halo 3's PLACED ON MAP ... TOTAL COST), its
	category and row */
	boolean item_summary;
	short item_category, item_row;
	/* the FORGE pane's own row (its rows: GO TO PLAYER MODE, SAVE CHANGES, SAVE AS NEW MAP...,
	START NEW ROUND, END GAME, then the layouts - LAYOUTS' rows from its second) */
	short editor_row;
	/* SAVE AS NEW MAP...'s name screen up, the name typed */
	boolean naming;
	char name[FORGE_FILE_TITLE_SIZE];
	/* the name screen's keyboard: its focused key, capitals or not */
	short key_row, key_column;
	boolean capitals;
	/* CHANGE GAME TYPE's choice for the next round (forge_halo3.inc's types), if one is chosen */
	short game_type;
	boolean game_type_chosen;
	/* Privacy's choice while this machine hosts an internet game: invite only (not listed) */
	boolean invite_only, invite_only_read;
	/* the FORGE pane opened by Start, as Halo 3's start menu (the monitor's or the Spartan's) */
	boolean pause_pane;
} forge_menu_halo3;

/* (h3_pause.c) Halo 3's pause menu opened on its SETTINGS tab */
boolean h3_pause_open_settings(void);
/* (forge_halo3.inc) the Spartan made the monitor again */
boolean forge_halo3_edit_mode(void);
boolean forge_halo3_menus_wanted(void);
static boolean forge_menu_halo3_pane_rows(void);

/* (h3_menu.c) the front end opens on the Forge lobby when its level is loaded next (Halo 3's END
GAME goes back to the lobby; LEAVE GAME to the main menu) */
void h3_menu_return_to_forge_lobby(boolean wanted);

/* (forge_halo3.inc's) the game types and teams */
short forge_halo3_game_type_count(void);
char const *forge_halo3_game_type_words(short type);
short forge_halo3_game_type_now(void);
boolean forge_halo3_new_round_as(short type);
short forge_halo3_team_now(void);
boolean forge_halo3_team_set(short team);
/* (forge_halo3.inc's) a kind's run-time counts, and a step of its minimum or maximum */
boolean forge_halo3_run_time(short category, short item_index, short *placed, short *minimum, short *maximum, short *in_play);
boolean forge_halo3_run_time_step(short category, short item_index, boolean maximum, short step);

/* the FORGE pane's rows before the layouts, and LAYOUTS' row of a pane row */
enum
{
	/* Halo 3's order (game_editor\sidebar_items): Privacy first, LEAVE GAME before END GAME */
	_h3_editor_privacy = 0,
	_h3_editor_player_mode,
	_h3_editor_save,
	_h3_editor_save_new,
	_h3_editor_new_round,
	_h3_editor_game_type,
	_h3_editor_teams,
	_h3_editor_leave,
	_h3_editor_end_game,
	NUMBER_OF_H3_EDITOR_ACTIONS
};

/* the name screen's on-screen keyboard, for a controller: Halo 3 named a map variant on the
Xbox 360's own keyboard (the system's, not on the disc): this one is the nearest in the screen's look -
the letters in order, the digits, a few marks, then SPACE, DELETE, ABC (capitals on and off) and DONE across the last row;
the d-pad moves, A types the key, X deletes, Y a space, B cancels, Start (Enter) is done; the keyboard
types too. HALO_H3_FORGE_KEYBOARD=0: the older screen (the keyboard alone) */
static char const *const forge_menu_halo3_key_rows[] = { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ-'.!", "1234567890" };
enum
{
	H3_KEY_LETTER_ROWS = 4,
	H3_KEY_ROWS = 5,
	/* the last row's keys, each so many columns wide */
	_h3_key_space = 0,
	_h3_key_delete,
	_h3_key_caps,
	_h3_key_done,
	NUMBER_OF_H3_KEYS_LAST
};
static unsigned char const forge_menu_halo3_key_spans[NUMBER_OF_H3_KEYS_LAST] = { 4, 2, 2, 2 };

static boolean forge_menu_halo3_keyboard(
	void)
{
	char const *setting = getenv("HALO_H3_FORGE_KEYBOARD");

	return !(setting && !atoi(setting));
}

/* whether the pane has CHANGE GAME TYPE and CHANGE TEAMS (HALO_H3_FORGE_GAME_TYPES=0: not -
their rows say so and do nothing) */
static boolean forge_menu_halo3_game_types(
	void)
{
	char const *setting = getenv("HALO_H3_FORGE_GAME_TYPES");

	return !(setting && !atoi(setting));
}

/* the last row's key under a column, and its first column */
static short forge_menu_halo3_last_key(
	short column)
{
	short key, first = 0;

	for (key = 0; key < NUMBER_OF_H3_KEYS_LAST; key++)
	{
		first = (short)(first + forge_menu_halo3_key_spans[key]);
		if (column < first)
			return key;
	}
	return NUMBER_OF_H3_KEYS_LAST - 1;
}

static short forge_menu_halo3_last_key_column(
	short key)
{
	short k, first = 0;

	for (k = 0; k < key; k++)
		first = (short)(first + forge_menu_halo3_key_spans[k]);
	return first;
}

/* a character added to the name, a space too; FALSE when full */
static boolean forge_menu_halo3_name_add(
	char c)
{
	size_t length = strlen(forge_menu_halo3.name);

	if (length + 1 >= sizeof(forge_menu_halo3.name))
		return FALSE;
	forge_menu_halo3.name[length] = c;
	forge_menu_halo3.name[length + 1] = 0;
	return TRUE;
}

static void forge_menu_halo3_naming_end(boolean keep);

/* the name screen's controls: the keyboard's, B cancels, Start is done */
static void forge_menu_halo3_keyboard_handle(
	unsigned int pressed)
{
	short *row = &forge_menu_halo3.key_row, *column = &forge_menu_halo3.key_column;
	size_t length = strlen(forge_menu_halo3.name);
	boolean done = (pressed & GUIDE_INPUT_START) != 0;

	if (pressed & GUIDE_INPUT_B)
	{
		forge_menu_halo3_naming_end(FALSE);
		return;
	}
	if (pressed & (GUIDE_INPUT_UP | GUIDE_INPUT_DOWN))
	{
		short was = *row;

		*row = (short)((*row + ((pressed & GUIDE_INPUT_UP) ? H3_KEY_ROWS - 1 : 1)) % H3_KEY_ROWS);
		/* (onto the last row: the key under the column; off it: that key's first column) */
		if (was == H3_KEY_ROWS - 1 && *row != was)
			*column = forge_menu_halo3_last_key_column(*column);
		sound(SOUND_CURSOR);
	}
	if (pressed & (GUIDE_INPUT_LEFT | GUIDE_INPUT_RIGHT))
	{
		if (*row == H3_KEY_ROWS - 1)
		{
			short key = forge_menu_halo3_last_key(*column);

			key = (short)((key + ((pressed & GUIDE_INPUT_LEFT) ? NUMBER_OF_H3_KEYS_LAST - 1 : 1)) % NUMBER_OF_H3_KEYS_LAST);
			*column = forge_menu_halo3_last_key_column(key);
		}
		else
			*column = (short)((*column + ((pressed & GUIDE_INPUT_LEFT) ? H3_FORGE_UI_KEY_COLUMNS - 1 : 1)) % H3_FORGE_UI_KEY_COLUMNS);
		sound(SOUND_CURSOR);
	}
	if (pressed & GUIDE_INPUT_X)
	{
		if (length)
			forge_menu_halo3.name[length - 1] = 0;
		sound(length ? SOUND_CURSOR : SOUND_ERROR);
	}
	if (pressed & GUIDE_INPUT_Y)
		sound(forge_menu_halo3_name_add(' ') ? SOUND_CURSOR : SOUND_ERROR);
	if (pressed & GUIDE_INPUT_A)
	{
		if (*row < H3_KEY_LETTER_ROWS)
		{
			char c = forge_menu_halo3_key_rows[*row][PIN(*column, 0, H3_FORGE_UI_KEY_COLUMNS - 1)];

			if (!forge_menu_halo3.capitals && c >= 'A' && c <= 'Z')
				c = (char)(c - 'A' + 'a');
			sound(forge_menu_halo3_name_add(c) ? SOUND_CURSOR : SOUND_ERROR);
		}
		else
		{
			switch (forge_menu_halo3_last_key(*column))
			{
			case _h3_key_space:
				sound(forge_menu_halo3_name_add(' ') ? SOUND_CURSOR : SOUND_ERROR);
				break;
			case _h3_key_delete:
				if (length)
					forge_menu_halo3.name[length - 1] = 0;
				sound(length ? SOUND_CURSOR : SOUND_ERROR);
				break;
			case _h3_key_caps:
				forge_menu_halo3.capitals = !forge_menu_halo3.capitals;
				sound(SOUND_CURSOR);
				break;
			default:
				done = TRUE;
				break;
			}
		}
	}
	if (done)
	{
		length = strlen(forge_menu_halo3.name);
		while (length && forge_menu_halo3.name[length - 1] == ' ')
			forge_menu_halo3.name[--length] = 0;
		if (!length)
			sound(SOUND_ERROR);
		else
			forge_menu_halo3_naming_end(TRUE);
	}
}

/* the keyboard as h3_forge_ui.c draws it */
static void forge_menu_halo3_keyboard_view(
	struct h3_forge_ui_keyboard *keyboard)
{
	static char const *const last[NUMBER_OF_H3_KEYS_LAST] = { "SPACE", "DELETE", "ABC", "DONE" };
	short r, c;

	memset(keyboard, 0, sizeof(*keyboard));
	keyboard->row_count = H3_KEY_ROWS;
	keyboard->focus_row = forge_menu_halo3.key_row;
	keyboard->focus_column = forge_menu_halo3.key_column;
	for (r = 0; r < H3_KEY_LETTER_ROWS; r++)
	{
		for (c = 0; c < H3_FORGE_UI_KEY_COLUMNS; c++)
		{
			char k = forge_menu_halo3_key_rows[r][c];

			if (!forge_menu_halo3.capitals && k >= 'A' && k <= 'Z')
				k = (char)(k - 'A' + 'a');
			keyboard->keys[r][c][0] = k;
			keyboard->span[r][c] = 1;
		}
	}
	for (c = 0; c < NUMBER_OF_H3_KEYS_LAST; c++)
	{
		short column = forge_menu_halo3_last_key_column(c);

		snprintf(keyboard->keys[H3_KEY_ROWS - 1][column], sizeof(keyboard->keys[0][0]), "%s", c == _h3_key_caps && forge_menu_halo3.capitals ?
			"abc" : last[c]);
		keyboard->span[H3_KEY_ROWS - 1][column] = forge_menu_halo3_key_spans[c];
	}
	/* (the focus on the last row: its key's first column) */
	if (keyboard->focus_row == H3_KEY_ROWS - 1)
		keyboard->focus_column = forge_menu_halo3_last_key_column(forge_menu_halo3_last_key(keyboard->focus_column));
	snprintf(keyboard->legend[0], sizeof(keyboard->legend[0]), "Type");
	snprintf(keyboard->legend[1], sizeof(keyboard->legend[1]), "Delete");
	snprintf(keyboard->legend[2], sizeof(keyboard->legend[2]), "Space");
	snprintf(keyboard->legend[3], sizeof(keyboard->legend[3]), "Cancel");
	snprintf(keyboard->legend[4], sizeof(keyboard->legend[4]), "Done");
}
#define H3_EDITOR_END_GAME_ARMED 30000
#define H3_EDITOR_LEAVE_ARMED 30001

/* Privacy's value, as Halo 3's start menu words it (<lobby-privacy/>: "Offline", "System link",
"Open", "Invite only" - the pane's strings) and whether it may be changed here: a local game is Offline (no
one can join it), a game on the LAN System link (anyone on the LAN can, as Halo 3's), only the host of an
internet game chooses between Open (listed in the server browser) and Invite only (reached by its invite) -
the port's Server Setup PUBLIC, p2p_set_hosting_public */
static boolean forge_menu_halo3_privacy(
	char *words,
	int size)
{
	short connection = (short)game_connection();
	boolean internet = FALSE;

#ifdef HALO_GAME_BROWSER
	internet = connection == _game_connection_network_server && p2p_hosting_internet();
#endif
	if (internet && !forge_menu_halo3.invite_only_read)
	{
		forge_menu_halo3.invite_only = !config_boolean("network.host_public");
		forge_menu_halo3.invite_only_read = TRUE;
	}
	snprintf(words, (size_t)size, "%s", connection == _game_connection_local ? "Offline" : !internet ? "System link" :
		forge_menu_halo3.invite_only ? "Invite only" : "Open");
	return internet;
}

static short forge_menu_halo3_layouts_row(
	short row)
{
	return row == _h3_editor_save ? _layouts_save : row == _h3_editor_save_new ? _layouts_save_new :
		(short)(row - NUMBER_OF_H3_EDITOR_ACTIONS + NUMBER_OF_LAYOUTS_ACTIONS);
}

/* the name screen's typing: the keys typed since the last frame (forge_menu_update) */
static void forge_menu_halo3_type(
	void)
{
	struct key_stroke key;

	if (!forge_menu_halo3.naming)
		return;
	if (!forge_menu_halo3_shown() || forge_menu.tab != _game_tab_layouts)
	{
		forge_menu_halo3.naming = FALSE;
		platform_text_field(FALSE);
		return;
	}
	while (input_get_key(&key))
	{
		size_t length = strlen(forge_menu_halo3.name);

		if (key.key_code == _key_backspace)
		{
			if (length)
				forge_menu_halo3.name[length - 1] = 0;
		}
		else if (key.ascii_code >= ' ' && key.ascii_code < 127 && length + 1 < sizeof(forge_menu_halo3.name))
		{
			forge_menu_halo3.name[length] = key.ascii_code;
			forge_menu_halo3.name[length + 1] = 0;
		}
	}
}

/* the menu closed: its name screen with it (the text field given up) */
static void forge_menu_halo3_closed(
	void)
{
	if (forge_menu_halo3.naming)
		platform_text_field(FALSE);
	forge_menu_halo3.naming = FALSE;
	forge_menu_halo3.pause_pane = FALSE;
}

static boolean forge_menu_halo3_pause_pane(
	void)
{
	return forge_menu.screen == _screen_game && forge_menu_halo3.pause_pane;
}

/* the name screen closed: the name saved as a new layout (keep) or not */
static void forge_menu_halo3_naming_end(
	boolean keep)
{
	struct key_stroke key;

	forge_menu_halo3.naming = FALSE;
	platform_text_field(FALSE);
	while (input_get_key(&key))
		;
	if (keep)
	{
		forge_menu_ask(_forge_menu_ask_save_new, 0, 0, forge_menu_halo3.name);
		platform_log("forge: Halo 3's SAVE AS NEW MAP...: \"%s\"", forge_menu_halo3.name);
		sound(SOUND_FORWARD);
	}
	else
		sound(SOUND_BACK);
}

/* the FORGE pane's controls: its own rows (player mode, save, save as - its name screen -, new
round, end game - pressed twice) and the layouts' (A load, Y delete, as LAYOUTS'); TRUE when taken */
static boolean forge_menu_halo3_editor_handle(
	unsigned int pressed)
{
	short map_index = forge_menu.view.map_index;
	/* (its own rows, the map's layouts, then the Xbox 360 file rows as LAYOUTS has them) */
	short rows = (short)(NUMBER_OF_H3_EDITOR_ACTIONS + (map_index != NONE ? map_entry_count(map_index) : 0) + layouts_x360_count());
	short *row = &forge_menu_halo3.editor_row;

	if (forge_menu_halo3.naming && forge_menu_halo3_keyboard())
	{
		forge_menu_halo3_keyboard_handle(pressed);
		return TRUE;
	}
	if (forge_menu_halo3.naming)
	{
		if (pressed & (GUIDE_INPUT_A | GUIDE_INPUT_START))
		{
			size_t length = strlen(forge_menu_halo3.name);

			while (length && forge_menu_halo3.name[length - 1] == ' ')
				forge_menu_halo3.name[--length] = 0;
			if (!length)
				sound(SOUND_ERROR);
			else
				forge_menu_halo3_naming_end(TRUE);
		}
		else if (pressed & GUIDE_INPUT_B)
			forge_menu_halo3_naming_end(FALSE);
		return TRUE;
	}
	*row = (short)PIN(*row, 0, rows - 1);
	if (pressed & (GUIDE_INPUT_UP | GUIDE_INPUT_DOWN))
	{
		if (step_row(row, rows, (short)((pressed & GUIDE_INPUT_UP) ? -1 : 1)))
		{
			disarm();
			sound(SOUND_CURSOR);
		}
		return TRUE;
	}
	/* (Privacy - left, right and A change it where it may be changed) */
	if ((pressed & (GUIDE_INPUT_LEFT | GUIDE_INPUT_RIGHT | GUIDE_INPUT_A)) && *row == _h3_editor_privacy)
	{
		char words[32];

		if (!forge_menu_halo3_privacy(words, sizeof(words)))
		{
			platform_log("forge: Halo 3's Privacy: %s (not changed here)", words);
			sound(SOUND_ERROR);
			return TRUE;
		}
		forge_menu_halo3.invite_only = !forge_menu_halo3.invite_only;
		p2p_set_hosting_public(!forge_menu_halo3.invite_only);
		forge_menu_halo3_privacy(words, sizeof(words));
		platform_log("forge: Halo 3's Privacy: %s", words);
		sound(SOUND_CURSOR);
		return TRUE;
	}
	/* (CHANGE GAME TYPE and CHANGE TEAMS are spinners, Halo 3's: left and right change them) */
	if ((pressed & (GUIDE_INPUT_LEFT | GUIDE_INPUT_RIGHT)) && (*row == _h3_editor_game_type || *row == _h3_editor_teams))
	{
		short step = (short)((pressed & GUIDE_INPUT_LEFT) ? -1 : 1);

		if (!forge_menu_halo3_game_types())
			sound(SOUND_ERROR);
		else if (*row == _h3_editor_game_type)
		{
			short count = forge_halo3_game_type_count();
			short type = !forge_menu_halo3.game_type_chosen ? forge_halo3_game_type_now() : forge_menu_halo3.game_type;

			forge_menu_halo3.game_type = (short)((type + step + count) % count);
			forge_menu_halo3.game_type_chosen = TRUE;
			platform_log("forge: Halo 3's CHANGE GAME TYPE: %s next round", forge_halo3_game_type_words(forge_menu_halo3.game_type));
			sound(SOUND_CURSOR);
		}
		else
		{
			short team = forge_halo3_team_now();

			sound(team != NONE && forge_halo3_team_set((short)(1 - team)) ? SOUND_CURSOR : SOUND_ERROR);
		}
		return TRUE;
	}
	if (pressed & GUIDE_INPUT_A)
	{
		switch (*row)
		{
		case _h3_editor_game_type:
		case _h3_editor_teams:
			/* (A on a spinner: its next value; the game type's taken as a new round now) */
			if (!forge_menu_halo3_game_types())
				sound(SOUND_ERROR);
			else if (*row == _h3_editor_teams)
			{
				short team = forge_halo3_team_now();

				sound(team != NONE && forge_halo3_team_set((short)(1 - team)) ? SOUND_CURSOR : SOUND_ERROR);
			}
			else
			{
				short type = !forge_menu_halo3.game_type_chosen ? forge_halo3_game_type_now() : forge_menu_halo3.game_type;

				platform_log("forge: Halo 3's CHANGE GAME TYPE: a new round as %s", forge_halo3_game_type_words(type));
				forge_menu_halo3.game_type_chosen = FALSE;
				sound(forge_halo3_new_round_as(type) ? SOUND_FORWARD : SOUND_ERROR);
				close_screen();
			}
			return TRUE;
		case _h3_editor_player_mode:
			/* (the Spartan's pane, opened by Start: GO TO EDIT MODE) */
			if (!forge_menu.view.monitor)
			{
				platform_log("forge: Halo 3's GO TO EDIT MODE");
				sound(forge_halo3_edit_mode() ? SOUND_FORWARD : SOUND_ERROR);
				close_screen();
				return TRUE;
			}
			platform_log("forge: Halo 3's GO TO PLAYER MODE");
			forge_menu_ask(_forge_menu_ask_spartan, 0, 0, NULL);
			sound(SOUND_FORWARD);
			close_screen();
			return TRUE;
		case _h3_editor_save_new:
		{
			struct key_stroke key;

			new_title(forge_menu_halo3.name, sizeof(forge_menu_halo3.name));
			forge_menu_halo3.naming = TRUE;
			forge_menu_halo3.key_row = 0;
			forge_menu_halo3.key_column = 0;
			forge_menu_halo3.capitals = FALSE;
			while (input_get_key(&key))
				;
			platform_text_field(TRUE);
			sound(SOUND_FORWARD);
			platform_log("forge: Halo 3's name screen (SAVE AS NEW MAP...)");
			return TRUE;
		}
		case _h3_editor_new_round:
			platform_log("forge: Halo 3's START NEW ROUND");
			/* (the game type CHANGE GAME TYPE chose, if another) */
			if (forge_menu_halo3_game_types() && forge_menu_halo3.game_type_chosen &&
				forge_menu_halo3.game_type != forge_halo3_game_type_now())
			{
				short type = forge_menu_halo3.game_type;

				forge_menu_halo3.game_type_chosen = FALSE;
				sound(forge_halo3_new_round_as(type) ? SOUND_FORWARD : SOUND_ERROR);
				close_screen();
				return TRUE;
			}
			forge_menu_halo3.game_type_chosen = FALSE;
			forge_menu_ask(_forge_menu_ask_round, 0, 0, NULL);
			sound(SOUND_FORWARD);
			close_screen();
			return TRUE;
		case _h3_editor_end_game:
			if (!armed(H3_EDITOR_END_GAME_ARMED, GUIDE_INPUT_A))
			{
				forge_menu.armed_tab = forge_menu.tab;
				forge_menu.armed_row = H3_EDITOR_END_GAME_ARMED;
				forge_menu.armed_button = GUIDE_INPUT_A;
				sound(SOUND_CURSOR);
				return TRUE;
			}
			disarm();
			platform_log("forge: Halo 3's END GAME: to the Forge lobby");
			/* (Halo 3's END GAME ends the round for everyone and goes back to the lobby) */
			h3_menu_return_to_forge_lobby(TRUE);
			forge_menu_ask(_forge_menu_ask_end_game, 0, 0, NULL);
			sound(SOUND_FORWARD);
			close_screen();
			return TRUE;
		case _h3_editor_leave:
			/* (LEAVE GAME, pressed twice as END GAME - this player leaves the game and the party,
			to the main menu; a local game ends with it) */
			if (!armed(H3_EDITOR_LEAVE_ARMED, GUIDE_INPUT_A))
			{
				forge_menu.armed_tab = forge_menu.tab;
				forge_menu.armed_row = H3_EDITOR_LEAVE_ARMED;
				forge_menu.armed_button = GUIDE_INPUT_A;
				sound(SOUND_CURSOR);
				return TRUE;
			}
			disarm();
			platform_log("forge: Halo 3's LEAVE GAME: to the main menu");
			h3_menu_return_to_forge_lobby(FALSE);
			forge_menu_ask(_forge_menu_ask_end_game, 0, 0, NULL);
			sound(SOUND_FORWARD);
			close_screen();
			return TRUE;
		}
	}
	if (pressed & (GUIDE_INPUT_A | GUIDE_INPUT_Y))
	{
		short layouts_row = forge_menu_halo3_layouts_row(*row);

		if ((pressed & GUIDE_INPUT_Y) && *row < NUMBER_OF_H3_EDITOR_ACTIONS)
			return TRUE;
		forge_menu.list_row[_game_tab_layouts] = layouts_row;
		game_layouts_choose(layouts_row, (pressed & GUIDE_INPUT_A) ? GUIDE_INPUT_A : GUIDE_INPUT_Y);
		return TRUE;
	}
	/* (opened by Start, Halo 3's start menu: B and Start close it, the bumpers go to its SETTINGS tab -
h3_pause.c's, whose LB comes back here) */
	if (forge_menu_halo3.pause_pane && (pressed & (GUIDE_INPUT_B | GUIDE_INPUT_START)))
	{
		sound(SOUND_BACK);
		close_screen();
		return TRUE;
	}
	if (forge_menu_halo3.pause_pane && (pressed & (GUIDE_INPUT_LEFT_BUMPER | GUIDE_INPUT_RIGHT_BUMPER)))
	{
		close_screen();
		if (!h3_pause_open_settings())
			sound(SOUND_ERROR);
		return TRUE;
	}
	/* (B, the bumpers: LAYOUTS', game_handle) */
	return FALSE;
}

/* (h3_pause.c, Start in a Forge game on a Halo 3 map) Halo 3's start menu in Forge: its FORGE pane
(start_menu_game_editor) - for the monitor and the Spartan alike, as Halo 3's (its row GO TO PLAYER MODE,
for the Spartan GO TO EDIT MODE: summers-aaron/halo-3, interface/gui_screens/start_menu/panes/game_editor/
start_menu_game_editor.cpp, c_start_menu_game_editor::initialize_datasource) -, its SETTINGS tab h3_pause.c's.
TRUE when opened (FALSE: no Forge game, or game.forge_halo3_menus off: Halo 3's pause menu as in any game) */
boolean forge_menu_halo3_pause_open(
	void)
{
	if (!forge_halo3_menus_wanted() || !forge_menu_halo3_pane_rows() || !h3_forge_ui_available() || !ui_overlay_available() ||
		guide_active() || forge_menu.screen != _screen_none)
	{
		return FALSE;
	}
	forge_menu_view_get(&forge_menu.view);
	if (!forge_menu.view.session || forge_menu.view.map_index == NONE)
		return FALSE;
	opened(_screen_game);
	game_tab_go(_game_tab_layouts);
	entries_read(forge_menu.view.map_index);
	forge_menu.entries_status_time = forge_menu.view.status_time;
	forge_menu_halo3.pause_pane = TRUE;
	forge_menu_halo3.naming = FALSE;
	forge_menu_halo3.editor_row = forge_menu.view.monitor ? _h3_editor_save : _h3_editor_player_mode;
	sound(SOUND_FORWARD);
	platform_log("forge: Start: Halo 3's FORGE pane (%s)", forge_menu.view.monitor ? "the monitor" : "the Spartan");
	return TRUE;
}

/* whether Halo 3's own Forge screens, hints and HUD are wanted (game.forge_halo3_menus; off: the port's
panel, prompt bar and lines on Halo 3 maps too) */
boolean forge_halo3_menus_wanted(
	void)
{
	return halo3_mode_active() && config_boolean("game.forge_halo3_menus");
}

/* whether this frame's Forge menu is Halo 3's screens */
static boolean forge_menu_halo3_shown(
	void)
{
	if (forge_menu.screen != _screen_game || !forge_halo3_menus_wanted())
		return FALSE;
	if (forge_menu.tab != _game_tab_objects && forge_menu.tab != _game_tab_properties && forge_menu.tab != _game_tab_layouts)
		return FALSE;
	return h3_forge_ui_available();
}

static short forge_menu_halo3_category_count(
	void)
{
	short count = h3_forge_ui_category_count();

	return (short)MIN(count > 0 ? count : (short)NUMBEROF(forge_menu_halo3_categories), (short)NUMBEROF(forge_menu_halo3_categories));
}

/* the port's category of Halo 3's (index), its datasource name and header */
static short forge_menu_halo3_category_of(
	short index,
	char *name,
	int name_size,
	char *header,
	int header_size)
{
	short k;
	char own[48], words[96];

	index = (short)PIN(index, 0, NUMBEROF(forge_menu_halo3_categories) - 1);
	if (!h3_forge_ui_category(index, own, sizeof(own), words, sizeof(words)))
	{
		snprintf(own, sizeof(own), "%s", forge_menu_halo3_categories[index].name);
		snprintf(words, sizeof(words), "%s", forge_category_name(forge_menu_halo3_categories[index].category));
	}
	if (name)
		snprintf(name, (size_t)name_size, "%s", own);
	if (header)
		snprintf(header, (size_t)header_size, "%s", words);
	for (k = 0; k < (short)NUMBEROF(forge_menu_halo3_categories); k++)
	{
		if (!strcmp(own, forge_menu_halo3_categories[k].name))
			return forge_menu_halo3_categories[k].category;
	}
	return forge_menu_halo3_categories[index].category;
}

/* the creation menu's category taken: the port's OBJECTS on its objects */
static void forge_menu_halo3_category_go(
	short index)
{
	short count = forge_menu_halo3_category_count();

	forge_menu_halo3.category = (short)((index % count + count) % count);
	forge_menu.list_row[_game_tab_objects] = forge_menu_halo3_category_of(forge_menu_halo3.category, NULL, 0, NULL, 0);
	forge_menu.pane = TRUE;
	forge_menu.pane_row = 0;
	forge_menu.pane_first = 0;
}

/* an object's price ($10) and how many more of it may be placed (Halo 3's #), from
forge_halo3.inc's words ("$10 each, 1 of 4 placed"); FALSE when none */
static boolean forge_menu_halo3_item_numbers(
	struct forge_item const *item,
	int *price,
	int *left)
{
	int placed = 0, most = 0;

	*price = 0;
	*left = -1;
	if (item->cost[0] && sscanf(item->cost, "$%d each, %d of %d", price, &placed, &most) == 3)
	{
		*left = MAX(most - placed, 0);
		return TRUE;
	}
	return item->cost[0] && sscanf(item->cost, "$%d each, %d", price, &placed) == 2;
}

/* what a category's objects cost (each one placed at its price) */
static int forge_menu_halo3_category_spent(
	short category)
{
	short items = forge_category_item_count(category), index;
	int spent = 0;

	for (index = 0; index < items; index++)
	{
		struct forge_item item;
		int price, left;

		if (forge_category_item(category, index, &item) && forge_menu_halo3_item_numbers(&item, &price, &left))
			spent += price * item.placed;
	}
	return spent;
}

/* whether the FORGE pane has its own rows (HALO_H3_FORGE_PANE_ROWS=0: the older pane) */
static boolean forge_menu_halo3_pane_rows(
	void)
{
	char const *setting = getenv("HALO_H3_FORGE_PANE_ROWS");

	return !(setting && !atoi(setting));
}

/* an object's own budget summary: Halo 3's rows (the map's words; what each says, its help) */
enum
{
	_h3_item_budget_placed = 0,
	_h3_item_budget_minimum,
	_h3_item_budget_maximum,
	_h3_item_budget_allowed,
	_h3_item_budget_cost,
	NUMBER_OF_H3_ITEM_BUDGET_ROWS
};

static struct
{
	char const *words, *help;
} const forge_menu_halo3_item_budget[NUMBER_OF_H3_ITEM_BUDGET_ROWS] =
{
	{ "Placed on Map", "This displays how many of this type of item are currently placed on the map." },
	{ "Run-time Minimum", "The item will automatically spawn if the number of this type of item ever falls below the minimum." },
	{ "Run-time Maximum", "This sets the maximum number of this type of item that can be on the map.  This counts towards your budget." },
	{ "Maximum Allowed", "This displays the maximum number of this type of item that can ever be on the map." },
	{ "Total Cost", "This displays the total amount of budget that you are using for this type of item." },
};

/* the words as the map has them (else this list's, which are the map's as read) */
static void forge_menu_halo3_words(
	char const *words,
	char *out,
	int size)
{
	if (!h3_forge_ui_words(words, out, size))
		snprintf(out, (size_t)size, "%s", words);
}

/* the object properties screen's rows: Halo 3's, in Halo 3's order (the screen's datasource's: Respawn Rate,
Spare Clips, Team, Teleporter Channel, On Map at Start, Symmetry, the shape and its sizes, Spawn Order), each
the port's row it is - those an object or a marker has (Halo 3's show_only_necessary_fields: a weapon's spare
clips, a hill's shape and spawn order, no symmetry on a hill or a ball) -, then the port's own rows that Halo 3
has no such row for (rotation, physics, AI: as the port names them, in Halo 3's capitals).
HALO_H3_FORGE_PROPERTY_ROWS=0: the port's rows in its order, its words */
enum { H3_PROPERTY_ROWS = 24 };

struct forge_menu_halo3_property_row
{
	short port_row;
	/* (Halo 3's: its name, "" the port's own row) */
	char name[32];
	char words[48], help[128];
};

static char const *forge_menu_halo3_property_name(
	struct forge_properties const *properties,
	short port_row)
{
	short property = forge_property_of_row(port_row);

	if (properties->effect || properties->volume)
		return NULL;
	/* (Halo 3's rows the engine's own have no field for: forge_halo3_properties.inc) */
	switch (property)
	{
	case _forge_property_spare_clips:
		return "spare_clips";
	case _forge_property_symmetry:
		return "symmetry";
	case _forge_property_shape:
		return "shape_type";
	case _forge_property_shape_width:
		return properties->shape == _forge_shape_box ? "shape_width" : "shape_radius";
	case _forge_property_shape_depth:
		return "shape_depth";
	case _forge_property_shape_top:
		return "shape_top";
	case _forge_property_shape_bottom:
		return "shape_bottom";
	}
	if (properties->spawn)
	{
		boolean teleporter = properties->spawn_kind == _forge_spawn_teleporter_sender ||
			properties->spawn_kind == _forge_spawn_teleporter_receiver;

		if (property != _forge_property_team)
			return NULL;
		if (teleporter)
			return "teleporter_channel";
		/* (a hill's number: Halo 3's spawn order) */
		if (properties->spawn_kind == _forge_spawn_hill)
			return "spawn_order";
		return properties->spawn_kind >= _forge_spawn_flag && properties->spawn_kind <= FORGE_LAST_OBJECTIVE_KIND ? NULL : "team_affiliation";
	}
	switch (property)
	{
	case _forge_property_team:
		return properties->halo3_teleporter ? "teleporter_channel" : properties->character ? NULL : "team_affiliation";
	case _forge_property_respawn:
		return "respawn_rate";
	case _forge_property_place_at_start:
		return "on_map_at_start";
	}
	return NULL;
}

static short forge_menu_halo3_property_rows(
	struct forge_menu_halo3_property_row *rows)
{
	struct forge_properties properties;
	short port_count = forge_property_count(), count = 0, h, r;
	boolean taken[H3_PROPERTY_ROWS];
	char const *setting = getenv("HALO_H3_FORGE_PROPERTY_ROWS");
	boolean own = !(setting && !atoi(setting));

	if (!forge_properties_get(&properties) || port_count <= 0)
		return 0;
	port_count = (short)MIN(port_count, H3_PROPERTY_ROWS);
	memset(taken, 0, sizeof(taken));
	/* (Halo 3's, its order) */
	for (h = 0; own; h++)
	{
		char name[32], words[48], help[128];

		if (!h3_forge_ui_property(h, name, sizeof(name), words, sizeof(words), help, sizeof(help)))
			break;
		for (r = 0; r < port_count; r++)
		{
			char const *mine = forge_menu_halo3_property_name(&properties, r);

			if (!taken[r] && mine && !strcmp(mine, name) && words[0])
			{
				taken[r] = TRUE;
				rows[count].port_row = r;
				snprintf(rows[count].name, sizeof(rows[0].name), "%s", name);
				snprintf(rows[count].words, sizeof(rows[0].words), "%s", words);
				snprintf(rows[count].help, sizeof(rows[0].help), "%s", help);
				count++;
				break;
			}
		}
	}
	/* (the port's own) */
	for (r = 0; r < port_count; r++)
	{
		char label[48], value[32];
		short c;

		if (taken[r])
			continue;
		rows[count].port_row = r;
		rows[count].name[0] = 0;
		rows[count].help[0] = 0;
		forge_property_text(r, label, sizeof(label), value, sizeof(value));
		/* ("PLACE AT START" "Place At Start": Halo 3's rows' capitals) */
		for (c = 0; label[c]; c++)
			if (own && c > 0 && label[c - 1] != ' ' && label[c] >= 'A' && label[c] <= 'Z')
				label[c] = (char)(label[c] - 'A' + 'a');
		snprintf(rows[count].words, sizeof(rows[0].words), "%s", label);
		count++;
	}
	return count;
}

/* a Halo 3 row's value in the multiplayer globals' words (the port's value as Halo 3 counts it: the
respawn in seconds, the team - its designator, 8 neutral -, the channel, whether placed at start - 1 yes,
0 no, as Halo 3's c_gui_property_value_datasource::initialize gives !(placement flags & 2) -); FALSE: the
port's words */
static boolean forge_menu_halo3_property_value(
	char const *name,
	struct forge_properties const *properties,
	char *out,
	int size)
{
	long value;

	if (!strcmp(name, "respawn_rate"))
		value = properties->respawn_seconds;
	else if (!strcmp(name, "on_map_at_start"))
		value = properties->place_at_start ? 1 : 0;
	else if (!strcmp(name, "teleporter_channel"))
		value = properties->channel;
	else if (!strcmp(name, "team_affiliation"))
		value = properties->team == NONE ? 8 : properties->team;
	else if (!strcmp(name, "symmetry"))
		value = properties->symmetry;
	else if (!strcmp(name, "shape_type"))
		value = properties->shape;
	/* (numbers, as Halo 3 shows them: the clips and orders whole, the sizes to two places) */
	else if (!strcmp(name, "spare_clips") || !strcmp(name, "spawn_order"))
	{
		snprintf(out, (size_t)size, "%d", !strcmp(name, "spare_clips") ? properties->spare_clips : properties->channel);
		return TRUE;
	}
	else if (!strncmp(name, "shape_", 6))
	{
		short index = !strcmp(name, "shape_depth") ? 1 : !strcmp(name, "shape_top") ? 2 : !strcmp(name, "shape_bottom") ? 3 : 0;

		snprintf(out, (size_t)size, "%.2f", (double)properties->shape_size[index]);
		return TRUE;
	}
	else
		return FALSE;
	return h3_forge_ui_property_value(name, value, out, size);
}

/* (handle, the menu open on a Halo 3 map) Halo 3's controls on its screens:
the creation menu's bumpers its categories, X the budget summary, Y the
port's LAYOUTS (and its other tabs); TRUE when taken */
static boolean forge_menu_halo3_handle(
	unsigned int pressed)
{
	if (!forge_menu_halo3_shown())
	{
		forge_menu_halo3.summary = FALSE;
		return FALSE;
	}
	/* (LAYOUTS: Halo 3's FORGE pane - its own rows, then the layouts driven as this menu's LAYOUTS: A
	saves or loads, Y deletes. HALO_H3_FORGE_PANE_ROWS=0: the older pane, the save rows and the layouts alone) */
	if (forge_menu.tab == _game_tab_layouts)
	{
		forge_menu_halo3.summary = FALSE;
		if (forge_menu_halo3_pane_rows())
			return forge_menu_halo3_editor_handle(pressed);
		return FALSE;
	}
	if (pressed & GUIDE_INPUT_Y)
	{
		forge_menu_halo3.summary = FALSE;
		game_tab_go(_game_tab_layouts);
		forge_menu_halo3.editor_row = _h3_editor_save;
		forge_menu_halo3.naming = FALSE;
		sound(SOUND_FORWARD);
		return TRUE;
	}
	if (forge_menu_halo3.summary)
	{
		if (pressed & (GUIDE_INPUT_B | GUIDE_INPUT_X))
		{
			forge_menu_halo3.summary = FALSE;
			sound(SOUND_BACK);
		}
		else if ((pressed & (GUIDE_INPUT_LEFT | GUIDE_INPUT_RIGHT)) && forge_menu_halo3.item_summary)
		{
			/* (RUN-TIME MINIMUM and MAXIMUM are spinners, Halo 3's: left and right change them) */
			boolean changed = FALSE;

			if (forge_menu_halo3.summary_row == _h3_item_budget_minimum || forge_menu_halo3.summary_row == _h3_item_budget_maximum)
			{
				changed = forge_halo3_run_time_step(forge_menu_halo3.item_category, forge_menu_halo3.item_row,
					forge_menu_halo3.summary_row == _h3_item_budget_maximum,
					(short)((pressed & GUIDE_INPUT_LEFT) ? -1 : 1));
			}
			sound(changed ? SOUND_CURSOR : SOUND_ERROR);
		}
		else if (pressed & (GUIDE_INPUT_UP | GUIDE_INPUT_DOWN))
		{
			if (step_row(&forge_menu_halo3.summary_row, forge_menu_halo3.item_summary ? NUMBER_OF_H3_ITEM_BUDGET_ROWS :
				forge_menu_halo3_category_count(), (short)((pressed & GUIDE_INPUT_UP) ? -1 : 1)))
			{
				sound(SOUND_CURSOR);
			}
		}
		return TRUE;
	}
	if (pressed & GUIDE_INPUT_X)
	{
		forge_menu_halo3.summary = TRUE;
		forge_menu_halo3.summary_row = 0;
		/* (X on an object of the creation menu - its own budget, as Halo 3's; else the categories'.
		HALO_H3_FORGE_ITEM_BUDGET=0: the categories' always) */
		forge_menu_halo3.item_summary = forge_menu.tab == _game_tab_objects && forge_menu.pane &&
			forge_menu.pane_row < forge_category_item_count(forge_menu.list_row[_game_tab_objects]) &&
			!(getenv("HALO_H3_FORGE_ITEM_BUDGET") && !atoi(getenv("HALO_H3_FORGE_ITEM_BUDGET")));
		forge_menu_halo3.item_category = forge_menu.list_row[_game_tab_objects];
		forge_menu_halo3.item_row = forge_menu.pane_row;
		sound(SOUND_FORWARD);
		platform_log("forge: Halo 3's budget summary%s", forge_menu_halo3.item_summary ? " of an object" : "");
		return TRUE;
	}
	if (forge_menu.tab == _game_tab_properties && (pressed & (GUIDE_INPUT_UP | GUIDE_INPUT_DOWN)))
	{
		/* (up and down through Halo 3's order of the rows; left, right and A stay the port's, on its row) */
		struct forge_menu_halo3_property_row rows[H3_PROPERTY_ROWS];
		short count = forge_menu_halo3_property_rows(rows), k, focus = 0;

		if (count <= 0)
			return FALSE;
		for (k = 0; k < count; k++)
			if (rows[k].port_row == forge_menu.list_row[_game_tab_properties])
				focus = k;
		if (step_row(&focus, count, (short)((pressed & GUIDE_INPUT_UP) ? -1 : 1)))
			sound(SOUND_CURSOR);
		forge_menu.list_row[_game_tab_properties] = rows[focus].port_row;
		return TRUE;
	}
	if (forge_menu.tab != _game_tab_objects)
	{
		/* (PROPERTIES: the bumpers do nothing on Halo 3's screen) */
		return (pressed & (GUIDE_INPUT_LEFT_BUMPER | GUIDE_INPUT_RIGHT_BUMPER)) != 0;
	}
	/* (the creation menu: always a category's objects) */
	if (!forge_menu.pane || forge_menu.list_row[_game_tab_objects] !=
		forge_menu_halo3_category_of(forge_menu_halo3.category, NULL, 0, NULL, 0))
	{
		forge_menu_halo3_category_go(forge_menu_halo3.category);
	}
	if (pressed & (GUIDE_INPUT_LEFT_BUMPER | GUIDE_INPUT_RIGHT_BUMPER | GUIDE_INPUT_LEFT | GUIDE_INPUT_RIGHT))
	{
		forge_menu_halo3_category_go((short)(forge_menu_halo3.category + ((pressed & (GUIDE_INPUT_LEFT_BUMPER | GUIDE_INPUT_LEFT)) ? -1 : 1)));
		sound(SOUND_CURSOR);
		platform_log("forge: Halo 3's creation menu: %s", forge_category_name(forge_menu.list_row[_game_tab_objects]));
		return TRUE;
	}
	if (pressed & GUIDE_INPUT_B)
	{
		sound(SOUND_BACK);
		close_screen();
		return TRUE;
	}
	if ((pressed & GUIDE_INPUT_A) && forge_menu.pane_row >= forge_category_item_count(forge_menu.list_row[_game_tab_objects]))
	{
		sound(SOUND_ERROR);
		return TRUE;
	}
	/* (up, down and A: OBJECTS' pane's, game_handle) */
	return FALSE;
}

/* (forge.c's forge_draw, the menu open) Halo 3's screen drawn: TRUE when it was */
boolean forge_menu_halo3_draw(
	void)
{
	static struct h3_forge_ui_view view;
	short row;

	if (!forge_menu_halo3_shown())
		return FALSE;
	memset(&view, 0, sizeof(view));
	{
		float spent = 0.0f, budget = 0.0f;

		if (sscanf(forge_menu.view.money, "$%f / $%f", &spent, &budget) == 2)
			view.spent = spent, view.budget = budget;
	}
	if (forge_menu_halo3.summary && forge_menu_halo3.item_summary)
	{
		/* (an object's own budget - Halo 3's rows: placed on the map, the run-time minimum (0: none
		kept spawning) and maximum (as many as placed: this port's Forge keeps no run-time counts), the most
		allowed and what they cost; the box its name and the focused row's help) */
		struct forge_item item;
		int price = 0, left = -1, values[NUMBER_OF_H3_ITEM_BUDGET_ROWS];

		view.screen = H3_FORGE_UI_BUDGET;
		view.focus = forge_menu_halo3.summary_row;
		if (!forge_category_item(forge_menu_halo3.item_category, forge_menu_halo3.item_row, &item))
		{
			forge_menu_halo3.summary = FALSE;
			return FALSE;
		}
		forge_menu_halo3_item_numbers(&item, &price, &left);
		values[_h3_item_budget_placed] = item.placed;
		values[_h3_item_budget_minimum] = 0;
		values[_h3_item_budget_maximum] = item.placed;
		values[_h3_item_budget_allowed] = left >= 0 ? left + item.placed : item.placed;
		values[_h3_item_budget_cost] = price * item.placed;
		/* (the run-time counts, forge_halo3.inc's - read each frame, so they follow what is placed
		and deleted; the cost is the run-time maximum's) */
		{
			short placed, minimum, maximum, in_play;

			if (forge_halo3_run_time(forge_menu_halo3.item_category, forge_menu_halo3.item_row, &placed, &minimum, &maximum, &in_play))
			{
				values[_h3_item_budget_placed] = placed;
				values[_h3_item_budget_minimum] = minimum;
				values[_h3_item_budget_maximum] = maximum;
				values[_h3_item_budget_cost] = price * maximum;
			}
		}
		for (row = 0; row < NUMBER_OF_H3_ITEM_BUDGET_ROWS; row++)
		{
			char words[H3_FORGE_UI_NAME];
			short c;

			forge_menu_halo3_words(forge_menu_halo3_item_budget[row].words, words, sizeof(words));
			for (c = 0; words[c]; c++)
				words[c] = (char)(words[c] >= 'a' && words[c] <= 'z' ? words[c] - 'a' + 'A' : words[c]);
			snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "%s", words);
			if (row == _h3_item_budget_cost)
				snprintf(view.values[view.row_count], sizeof(view.values[0]), "$%d", values[row]);
			else if (row == _h3_item_budget_allowed && left < 0)
				snprintf(view.values[view.row_count], sizeof(view.values[0]), "-");
			else
				snprintf(view.values[view.row_count], sizeof(view.values[0]), "%d", values[row]);
			view.row_count++;
		}
		snprintf(view.item, sizeof(view.item), "%s", item.name);
		forge_menu_halo3_words(forge_menu_halo3_item_budget[view.focus].help, view.description, sizeof(view.description));
		return h3_forge_ui_draw(&view);
	}
	if (forge_menu_halo3.summary)
	{
		/* (the budget summary: each category's money, the box the focused one's) */
		view.screen = H3_FORGE_UI_BUDGET;
		view.focus = forge_menu_halo3.summary_row;
		for (row = 0; row < forge_menu_halo3_category_count() && view.row_count < H3_FORGE_UI_ROWS; row++)
		{
			char header[96];
			short category = forge_menu_halo3_category_of(row, NULL, 0, header, sizeof(header));
			char *open = strchr(header, '<');

			if (open)
				*open = 0;
			snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "%s", header);
			snprintf(view.values[view.row_count], sizeof(view.values[0]), "$%d", forge_menu_halo3_category_spent(category));
			if (row == view.focus)
				snprintf(view.item, sizeof(view.item), "%s", header);
			view.row_count++;
		}
		if (view.budget > 0.0f)
			snprintf(view.description, sizeof(view.description), "$%.0f of the map's $%.0f spent, $%.0f left.", view.spent, view.budget,
				view.budget - view.spent);
		return h3_forge_ui_draw(&view);
	}
	if (forge_menu.tab == _game_tab_layouts)
	{
		/* (Halo 3's start menu FORGE pane: its own words for this menu's SAVE and SAVE AS NEW -
		"SAVE CHANGES", "SAVE AS NEW MAP..." -, then the map's layouts to load; its controls diagram) */
		short map_index = forge_menu.view.map_index;
		short count = map_index != NONE ? map_entry_count(map_index) : 0, k;
		char name[48], text[96];

		boolean own = forge_menu_halo3_pane_rows();
		/* (its own rows, Halo 3's order - Privacy, GO TO PLAYER MODE, SAVE CHANGES, SAVE AS
		NEW MAP..., START NEW ROUND, CHANGE GAME TYPE, CHANGE TEAMS, LEAVE GAME, END GAME;
		the names game_editor\sidebar_items gives them) */
		static struct { char const *name, *words; } const own_rows[NUMBER_OF_H3_EDITOR_ACTIONS] =
		{
			{ "in_game_change_network_privacy", "Privacy (<lobby-privacy/>)" },
			{ "exit_editor_mode", "GO TO PLAYER MODE" }, { "save_map", "SAVE CHANGES" }, { "save_map_as", "SAVE AS NEW MAP..." },
			{ "reset_map", "START NEW ROUND" }, { "change_gametype", "CHANGE GAME TYPE" }, { "change_teams", "CHANGE TEAMS" },
			{ "leave_editor", "LEAVE GAME" }, { "end_session", "END GAME" },
		};
		short first = own ? NUMBER_OF_H3_EDITOR_ACTIONS : NUMBER_OF_LAYOUTS_ACTIONS;

		/* (the name screen: Halo 3's words, the name typed) */
		if (own && forge_menu_halo3.naming)
		{
			char title[64], line[96];

			forge_menu_halo3_words("MAP VARIANT NAME", title, sizeof(title));
			forge_menu_halo3_words("Enter a name for your map variant.", line, sizeof(line));
			if (forge_menu_halo3_keyboard())
			{
				struct h3_forge_ui_keyboard keyboard;

				forge_menu_halo3_keyboard_view(&keyboard);
				return h3_forge_ui_keyboard_draw(title, line, forge_menu_halo3.name, (system_milliseconds() / 500) % 2 == 0, &keyboard);
			}
			return h3_forge_ui_name_draw(title, line, forge_menu_halo3.name, (system_milliseconds() / 500) % 2 == 0);
		}
		view.screen = H3_FORGE_UI_EDITOR;
		view.focus = own ? forge_menu_halo3.editor_row : forge_menu.list_row[_game_tab_layouts];
		if (own)
		{
			for (k = 0; k < NUMBER_OF_H3_EDITOR_ACTIONS; k++)
				snprintf(view.rows[k], sizeof(view.rows[0]), "%s", own_rows[k].words);
			if (!forge_menu.view.monitor)
				snprintf(view.rows[_h3_editor_player_mode], sizeof(view.rows[0]), "GO TO EDIT MODE");
		}
		else
		{
			snprintf(view.rows[0], sizeof(view.rows[0]), "SAVE CHANGES");
			snprintf(view.rows[1], sizeof(view.rows[1]), "SAVE AS NEW MAP...");
		}
		for (k = 0; h3_forge_ui_editor_item(k, name, sizeof(name), text, sizeof(text)); k++)
		{
			short j;

			if (!text[0])
				continue;
			if (!own && !strcmp(name, "save_map"))
				snprintf(view.rows[0], sizeof(view.rows[0]), "%s", text);
			else if (!own && !strcmp(name, "save_map_as"))
				snprintf(view.rows[1], sizeof(view.rows[1]), "%s", text);
			for (j = 0; own && j < NUMBER_OF_H3_EDITOR_ACTIONS; j++)
			{
				/* (the Spartan's: GO TO EDIT MODE, the sidebar's enter_editor_mode) */
				char const *wanted = j == _h3_editor_player_mode && !forge_menu.view.monitor ? "enter_editor_mode" : own_rows[j].name;

				if (!strcmp(name, wanted))
					snprintf(view.rows[j], sizeof(view.rows[0]), "%s", text);
			}
		}
		/* (the spinners' values after their words - the game type the next round's, the team the
		player's; between arrows while focused) */
		if (own && forge_menu_halo3_game_types())
		{
			short type = !forge_menu_halo3.game_type_chosen ? forge_halo3_game_type_now() : forge_menu_halo3.game_type;
			short team = forge_halo3_team_now();
			char words[H3_FORGE_UI_NAME], value[48];
			short j;

			for (j = _h3_editor_game_type; j <= _h3_editor_teams; j++)
			{
				if (j == _h3_editor_game_type)
					forge_menu_halo3_words(forge_halo3_game_type_words(type), value, sizeof(value));
				else
					snprintf(value, sizeof(value), "%s", team == NONE ? "No Teams" : team ? "Blue Team" : "Red Team");
				snprintf(words, sizeof(words), "%s", view.rows[j]);
				/* (the list's width holds about 28 characters: a long value alone between its arrows) */
				if (j == view.focus && strlen(words) + strlen(value) + 6 > 28)
					snprintf(view.rows[j], sizeof(view.rows[0]), "< %s >", value);
				else if (j == view.focus)
					snprintf(view.rows[j], sizeof(view.rows[0]), "%s  < %s >", words, value);
				else if (strlen(words) + strlen(value) + 2 > 28 && !strncmp(words, "CHANGE ", 7))
					snprintf(view.rows[j], sizeof(view.rows[0]), "%s: %s", words + 7, value);
				else
					snprintf(view.rows[j], sizeof(view.rows[0]), "%s: %s", words, value);
			}
		}
		/* (Privacy's token, its value) */
		if (own)
		{
			char state[32], value[32], words[H3_FORGE_UI_NAME], *token;

			forge_menu_halo3_privacy(state, sizeof(state));
			forge_menu_halo3_words(state, value, sizeof(value));
			snprintf(words, sizeof(words), "%s", view.rows[_h3_editor_privacy]);
			if ((token = strstr(words, "<lobby-privacy/>")) != NULL)
			{
				*token = 0;
				snprintf(view.rows[_h3_editor_privacy], sizeof(view.rows[0]), "%s%s%s", words, value, token + strlen("<lobby-privacy/>"));
			}
		}
		if (own && armed(H3_EDITOR_LEAVE_ARMED, GUIDE_INPUT_A))
		{
			char words[H3_FORGE_UI_NAME];

			snprintf(words, sizeof(words), "%s", view.rows[_h3_editor_leave]);
			snprintf(view.rows[_h3_editor_leave], sizeof(view.rows[0]), "CONFIRM: %s", words);
		}
		if (own && armed(H3_EDITOR_END_GAME_ARMED, GUIDE_INPUT_A))
		{
			char words[H3_FORGE_UI_NAME];

			snprintf(words, sizeof(words), "%s", view.rows[_h3_editor_end_game]);
			snprintf(view.rows[_h3_editor_end_game], sizeof(view.rows[0]), "CONFIRM: %s", words);
		}
		view.row_count = first;
		for (k = 0; k < count && view.row_count < H3_FORGE_UI_ROWS; k++)
		{
			struct forge_store_entry const *entry = map_entry(map_index, k);
			short row = (short)(NUMBER_OF_LAYOUTS_ACTIONS + k);

			if (!entry)
				break;
			snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "%s%s", armed(row, GUIDE_INPUT_Y) ? "CONFIRM DELETE: " :
				armed(row, GUIDE_INPUT_A) ? "CONFIRM LOAD: " : forge_menu.view.file[0] && !strcmp(entry->file_name, forge_menu.view.file) ?
				"* " : "", entry->title);
			view.row_count++;
		}
		/* (a player's own Xbox 360 files - this engine's rows, in its own words: Halo 3's lists have none for them) */
		for (k = 0; k < layouts_x360_count() && view.row_count < H3_FORGE_UI_ROWS; k++)
		{
			short row = (short)(NUMBER_OF_LAYOUTS_ACTIONS + count + k);

			if (k == _layouts_x360_import)
				snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "IMPORT XBOX 360 FILES");
			else if (k == _layouts_x360_export)
				snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "EXPORT FOR XBOX 360");
			else if (armed(row, GUIDE_INPUT_Y))
				snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "CONFIRM: START ON IT");
			else
				snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "360 MAP: %.18s", forge_menu.view.x360_map[0] ?
					forge_menu.view.x360_map : "NONE");
			view.row_count++;
		}
		return h3_forge_ui_draw(&view);
	}
	if (forge_menu.tab == _game_tab_properties)
	{
		struct forge_properties properties;

		view.screen = H3_FORGE_UI_PROPERTIES;
		view.focus = forge_menu.list_row[_game_tab_properties];
		if (forge_properties_get(&properties))
		{
			snprintf(view.description, sizeof(view.description), "%s", properties.name);
			if (properties.has_position)
				snprintf(view.description, sizeof(view.description), "%s, at %.1f %.1f %.1f", properties.name, properties.position[0],
					properties.position[1], properties.position[2]);
		}
		{
			struct forge_menu_halo3_property_row rows[H3_PROPERTY_ROWS];
			short count = forge_menu_halo3_property_rows(rows);

			for (row = 0; row < count && view.row_count < H3_FORGE_UI_ROWS; row++)
			{
				char label[48], words[sizeof(view.values[0])];

				forge_property_text(rows[row].port_row, label, sizeof(label), view.values[view.row_count], sizeof(view.values[0]));
				snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "%s", rows[row].words);
				/* (Halo 3's words for the value where the map has them - Never, Yes, Neutral -; else the port's: a number) */
				if (rows[row].name[0] && forge_menu_halo3_property_value(rows[row].name, &properties, words, sizeof(words)))
					snprintf(view.values[view.row_count], sizeof(view.values[0]), "%s", words);
				if (rows[row].port_row == forge_menu.list_row[_game_tab_properties])
				{
					view.focus = view.row_count;
					/* (the focused row's help in the screen's help text, Halo 3's) */
					if (rows[row].help[0])
						snprintf(view.description, sizeof(view.description), "%s", rows[row].help);
				}
				view.row_count++;
			}
		}
		if (!view.row_count)
			snprintf(view.description, sizeof(view.description), "Nothing held.");
		return h3_forge_ui_draw(&view);
	}
	view.screen = H3_FORGE_UI_CREATE;
	{
		short category = forge_menu_halo3_category_of(forge_menu_halo3.category, view.group, sizeof(view.group), view.title, sizeof(view.title));
		short items = forge_category_item_count(category);
		struct forge_item item;

		/* (the menu opened on another category - this menu's own -: Halo 3's of it) */
		if (forge_menu.list_row[_game_tab_objects] != category || !forge_menu.pane)
		{
			short k;

			for (k = 0; k < forge_menu_halo3_category_count(); k++)
				if (forge_menu_halo3_category_of(k, NULL, 0, NULL, 0) == forge_menu.list_row[_game_tab_objects])
					break;
			forge_menu_halo3_category_go(k < forge_menu_halo3_category_count() ? k : forge_menu_halo3.category);
			category = forge_menu_halo3_category_of(forge_menu_halo3.category, view.group, sizeof(view.group), view.title, sizeof(view.title));
			items = forge_category_item_count(category);
		}
		view.focus = forge_menu.pane_row;
		for (row = 0; row < items && view.row_count < H3_FORGE_UI_ROWS; row++)
		{
			int price, left;

			if (!forge_category_item(category, row, &item))
				break;
			snprintf(view.rows[view.row_count], sizeof(view.rows[0]), "%s", item.name);
			if (forge_menu_halo3_item_numbers(&item, &price, &left))
			{
				snprintf(view.values[view.row_count], sizeof(view.values[0]), "$%d", price);
				if (left >= 0)
					snprintf(view.counts[view.row_count], sizeof(view.counts[0]), "%d", left);
			}
			else if (item.placed)
				snprintf(view.counts[view.row_count], sizeof(view.counts[0]), "%d", item.placed);
			view.row_count++;
		}
	}
	return h3_forge_ui_draw(&view);
}

/* (forge_menu_draw_prompts, the monitor's hints on a Halo 3 map) one line in Halo 3's style - its
legends' font and colour, a controller's buttons as Halo 3's own glyphs (U+E100 A, E101 B, E102 X,
E103 Y, E104 LB, E105 RB, E106 LT, E107 RT, E10A/E10B the d-pad's left/right, E10C Start, E10D
Back, E10F the right stick's click, E111 the right stick: the order its strings show, " Place",
" Delete", " Item Menu", " Fly Up", "Look / Rotate Item ") or the keyboard's key in brackets,
the words Halo 3's where it has them ("Pick Up", "Drop", "Item Menu", player and edit mode) - in
place of the port's bar of button pills. TRUE when drawn. HALO_H3_FORGE_HINTS=0: the port's bar */
static boolean forge_menu_halo3_prompts_draw(
	struct forge_hud_prompt const *prompts,
	short count)
{
	static wchar_t const glyphs[NUMBER_OF_UI_BUTTONS] =
	{
		0xE100, 0xE101, 0xE102, 0xE103, 0xE10C, 0xE106, 0xE107, 0xE104, 0xE105, 0xE10A, 0xE10B, 0xE10D,
	};
	static struct { char const *port; char const *halo3; } const words[] =
	{
		{ "GRAB", "Pick Up" }, { "LET GO", "Drop" }, { "FORGE MENU", "Item Menu" }, { "+ RS: SPARTAN", "Player Mode" },
		{ "+ RS: MONITOR", "Edit Mode" }, { "RS: NUDGE", "Nudge" }, { "RS: ROTATE", "Rotate" },
		{ "D-PAD UP: SPARTAN", "Player Mode" }, { "D-PAD UP: MONITOR", "Edit Mode" },
	};
	char const *setting = getenv("HALO_H3_FORGE_HINTS");
	char mapped[64];
	wchar_t line[192];
	long length = 0;
	boolean keyboard;
	short index;

	if (!forge_halo3_menus_wanted() || (setting && !atoi(setting)) || !h3_forge_ui_available())
		return FALSE;
	keyboard = ui_overlay_keyboard() != 0;
	for (index = 0; index < count && length < (long)NUMBEROF(line) - 48; index++)
	{
		char const *word = prompts[index].word, *source, *start;
		char shown[64];
		boolean upper = TRUE;
		short w;

		if (!word)
			continue;
		if (length)
		{
			line[length++] = ' ';
			line[length++] = ' ';
			line[length++] = ' ';
		}
		if (keyboard && prompts[index].key != NONE && halo_forge_key_shown(prompts[index].key, shown, sizeof(shown)))
		{
			char cap[24];
			char const *c;

			key_cap(shown, cap, sizeof(cap));
			line[length++] = '[';
			for (c = cap; *c && length < (long)NUMBEROF(line) - 40; c++)
				line[length++] = (wchar_t)(unsigned char)*c;
			line[length++] = ']';
		}
		else
		{
			if (prompts[index].button >= 0 && prompts[index].button < NUMBER_OF_UI_BUTTONS)
				line[length++] = glyphs[prompts[index].button];
			/* (the stick's: its click with Back, or the stick; the d-pad's up, U+E108 - Halo 3's monitor and
			Spartan switch) */
			if (!strncmp(word, "+ RS: ", 6))
				line[length++] = 0xE10F;
			else if (!strncmp(word, "RS: ", 4))
				line[length++] = 0xE111;
			else if (!strncmp(word, "D-PAD UP: ", 10))
				line[length++] = 0xE108;
		}
		line[length++] = ' ';
		source = word;
		for (w = 0; w < (short)NUMBEROF(words); w++)
			if (!strcmp(word, words[w].port))
				source = words[w].halo3;
		/* (Halo 3's words as the map stores them, where it has them) */
		if (source != word && h3_forge_ui_words(source, mapped, sizeof(mapped)) && mapped[0])
			source = mapped;
		if (source == word)
		{
			if (!strncmp(source, "+ RS: ", 6))
				source += 6;
			else if (!strncmp(source, "RS: ", 4))
				source += 4;
		}
		/* (the port's capitals as Halo 3's words: "SPEED: SLOW" "Speed: Slow";
		the first letter is the start of whichever text is copied - the word,
		a part of it, or Halo 3's word from the table, whose byte before is
		not ours to read) */
		for (start = source; *source && length < (long)NUMBEROF(line) - 8; source++)
		{
			unsigned char c = (unsigned char)*source;

			if (source == start || source[-1] == ' ' || source[-1] == '/' || source[-1] == '(')
				upper = TRUE;
			line[length++] = (wchar_t)(!upper && c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
			upper = FALSE;
		}
	}
	line[length] = 0;
	return h3_forge_ui_hints_draw(line);
}

#else

static boolean forge_menu_halo3_prompts_draw(struct forge_hud_prompt const *prompts, short count) { (void)prompts; (void)count; return FALSE; }
static boolean forge_menu_halo3_shown(void) { return FALSE; }
static boolean forge_menu_halo3_handle(unsigned int pressed) { (void)pressed; return FALSE; }
boolean forge_menu_halo3_draw(void) { return FALSE; }
static void forge_menu_halo3_type(void) { }
static void forge_menu_halo3_closed(void) { }

#endif
