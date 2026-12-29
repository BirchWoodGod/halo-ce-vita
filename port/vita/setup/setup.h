/*
SETUP.H

The first start's screens (setup_flow.c, drawn by setup_draw.c): before the
game, when the data folder has no Xbox maps, the game files on the memory
card are found and offered - Halo CE Vita's maps read where they are, or a
disc image's maps copied into the data folder - and when there are none the
player is told what to put where. The same screens show the updater's
question, its progress and a failure (the console hooks of the game's
port/linux/include/halo_console_features.h, HALO_CONSOLE_SETUP_SCREENS:
host/vita_setup.c).

Plain C over a small system interface (struct setup_system), so the screens
and the flow are the same in the Linux test (tests/setup_test.c), which
draws them into PNG files and presses the buttons from a script. The
picture is 960x544, four bytes a pixel in the Vita's display order (R, G,
B, A in memory).
*/

#ifndef WARTHOG_VITA_SETUP_H
#define WARTHOG_VITA_SETUP_H

#define SETUP_WIDTH 960
#define SETUP_HEIGHT 544

/* the buttons, as setup_system.buttons gives them held */
enum
{
	SETUP_BUTTON_UP = 1 << 0,
	SETUP_BUTTON_DOWN = 1 << 1,
	SETUP_BUTTON_LEFT = 1 << 2,
	SETUP_BUTTON_RIGHT = 1 << 3,
	SETUP_BUTTON_CROSS = 1 << 4,
	SETUP_BUTTON_CIRCLE = 1 << 5,
	SETUP_BUTTON_TRIANGLE = 1 << 6,
	SETUP_BUTTON_SQUARE = 1 << 7,
	SETUP_BUTTON_START = 1 << 8,
};

struct setup_system
{
	/* shows the picture (SETUP_WIDTH x SETUP_HEIGHT, rows from the top) */
	void (*present)(const unsigned char *pixels);
	/* the buttons held now (SETUP_BUTTON_*) */
	unsigned int (*buttons)(void);
	unsigned long long (*now_ms)(void);
	void (*sleep_ms)(unsigned int milliseconds);
	/* the free bytes of the device that holds path, or -1 if it can't say */
	long long (*free_space)(const char *path);
	/* a copy running (on) or done: the system kept from sleeping and its
	home button held off for it */
	void (*busy)(int on);
	/* called about once a second while a copy runs */
	void (*keep_awake)(void);
	void (*log)(const char *line);
	/* this Vita's Wi-Fi address as text ("192.168.1.23"); 0 when it is not
	connected (or NULL: never) */
	int (*wifi_address)(char *text, int size);
	/* the system's confirm button is circle (Japan's), not cross */
	int circle_confirms;
	/* the version shown in the corner */
	const char *version;
};

/* where the flow looks (paths without a closing slash) */
struct setup_places
{
	/* the app's data folder, whose maps folder the game reads first and
	where a disc image's maps are copied */
	const char *data_folder;
	/* other maps folders read where they are (another app's), in order: a
	folder, then the name the screen gives its maps ("Halo CE Vita's
	maps"), maps_folder_count pairs */
	const char *const *maps_folders;
	int maps_folder_count;
	/* folders looked in for disc images (.iso, .xiso), in order */
	const char *const *image_folders;
	int image_folder_count;
	/* the file the player's choice of a maps folder elsewhere is kept in */
	const char *choice_file;
	/* the card the data folder is on when that is not the memory card
	("uma0:"), named where a screen says how much room a copy needs; NULL
	on the memory card */
	const char *card;
	/* the screens offer GAME FOLDER (square): this Vita has another card
	the game's files could be on */
	int folder_offered;
};

enum
{
	/* the data folder has the maps (found, or copied in now) */
	SETUP_MAPS_OWN,
	/* the maps are read from another folder (maps_root) */
	SETUP_MAPS_ELSEWHERE,
	/* the player quit */
	SETUP_MAPS_QUIT,
	/* the player asked for GAME FOLDER (places.folder_offered): the host
	shows it and looks for the maps again */
	SETUP_MAPS_FOLDER,
};

/* the maps found (or offered and copied, or chosen); maps_root the folder
for SETUP_MAPS_ELSEWHERE. No screen is shown when the data folder has the
maps or a kept choice still holds them */
int setup_find_maps(const struct setup_system *system, const struct setup_places *places, char *maps_root,
	int maps_root_size);

/* whether folder/ui.map is an Xbox map ("head", cache version 5, "foot") */
int setup_folder_has_xbox_maps(const char *folder);

/* the updater's screens (console_setup_update_question and the others) */
int setup_update_question(const struct setup_system *system, const char *latest, const char *current);
void setup_notice(const struct setup_system *system, const char *first, const char *second);
void *setup_progress_open(const struct setup_system *system);
void setup_progress_show(void *screen, float fraction, const char *title, const char *line);
void setup_progress_close(void *screen);

/* YOUR GAMES (setup_first.c): what is ready to play on the card, each Halo 2
and Halo 3 level compiled on a PC by its name and state, and what to do on
the PC when there are none; until the confirm button, or milliseconds
without one (0: none). Nothing is written */
struct setup_games_places;
void setup_your_games(const struct setup_system *system, const struct setup_games_places *places,
	unsigned long long milliseconds);

/* CHOOSE A GAME (setup_pick.c): Halo: Combat Evolved, Halo 2 and Halo 3,
each with what the card has for it; the bar moves over all three, and the
confirm button starts the one it is on when that game can be started - the
others say why not and the one thing to do. Triangle opens YOUR GAMES and
comes back. It waits for the player (nothing keeps the system awake). */
enum
{
	SETUP_PICK_HALO,
	SETUP_PICK_HALO2,
	SETUP_PICK_HALO3,
	SETUP_PICK_GAMES
};

struct setup_pick
{
	const struct setup_games_places *places;
	/* whether this app has a program that plays the game at all (a test
	version may hold one of Halo 2 and Halo 3 alone) */
	int in_app[SETUP_PICK_GAMES];
	/* the game the bar starts on (the one played last) */
	int first;
};

struct setup_games;
/* whether the game can be started: in the app, and something of it ready */
int setup_pick_startable(const struct setup_pick *pick, const struct setup_games *games, int game);
/* the game chosen (SETUP_PICK_*) */
int setup_pick_game(const struct setup_system *system, const struct setup_pick *pick);

/* COPY YOUR OLD SAVES? (setup_first.c): the profiles the older Halo apps
left on the card (save_import.h: import names the apps' folders and
Warthog's), each ticked or not, copied on the confirm button with the system
held awake, and what was and was not carried over said after. asked: opened
from the settings, so finding nothing is said too. 1 once the player has
answered (copied, or not now); 0 when there was nothing, nobody answered in
milliseconds (0: no limit) or the copy failed, and the next start may ask
again */
struct save_import;
struct save_import_system;
int setup_old_saves(const struct setup_system *system, struct save_import *import,
	const struct save_import_system *save_system, int asked, unsigned long long milliseconds);

/* GAME FOLDER (setup_folder.c): the card Warthog looks for the player's game
files on - the memory card, an SD2Vita's uma0:, imc0: - or automatic. Each
card with what it has and its free space; one that is not mounted is shown
so and cannot be chosen. The screen says what will be looked for and where;
nothing is moved, deleted or written here (the host keeps the choice).
Returns the row chosen when it is not folder->choice, else -1 (back, or the
same again) */
enum
{
	SETUP_FOLDER_AUTO,
	SETUP_FOLDER_UX0,
	SETUP_FOLDER_UMA0,
	SETUP_FOLDER_IMC0,
	SETUP_FOLDER_ROWS
};

struct setup_folder
{
	/* the player's choice now (a row) */
	int choice;
	/* the cards, by row (SETUP_FOLDER_AUTO's is not used) */
	struct
	{
		/* "uma0:", and Warthog's folder on it ("uma0:data/warthog-vita") */
		const char *device, *folder;
		/* the card is mounted; its folder has game files */
		int present, has_files;
	} cards[SETUP_FOLDER_ROWS];
};

int setup_game_folder(const struct setup_system *system, const struct setup_folder *folder);

/* the screens' memory given back (the picture, the letters) */
void setup_release(void);

#endif
