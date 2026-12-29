/*
VITA_FOLDER.H

The game folder on the Vita: where Warthog keeps the player's game files -
the maps, the Halo 2 and Halo 3 map files and the levels compiled from them
on a PC (vitamaps), the caches made from them, the shader cache. It was the
data folder on ux0: alone; it can be on the card an SD2Vita mounts as uma0:
(the official memory card staying ux0:), or on imc0: (the PS Vita 2000's and
the PS TV's internal storage), for the players whose ux0: has no room for
the maps. From Halo CE Vita v1.1.3 port/vita/include/vita_folder.h (its
issue #53).

The folder has the same name on each card: the data folder's
(VITA_FOLDER_HOME, "ux0:data/warthog-vita"), so "uma0:data/warthog-vita".

It is chosen once, at start, before the maps are looked for (vita_main.c),
and stays for the run:

1. the player's choice, the GAME FOLDER screen's (setup/setup_folder.c):
   kept in VITA_FOLDER_CHOICE_FILE (one word: auto, ux0, uma0 or imc0), a
   small file in the data folder on ux0:, which every Vita has. A card
   named there that is not mounted falls back to auto (halo.log says so).
2. auto: the first of ux0:, uma0:, imc0: whose folder has game files (an
   Xbox maps/ui.map, or levels compiled on a PC, or a Halo 2 or Halo 3 maps
   folder); else the first of them whose folder exists; else ux0: (a new
   install).

The saves, the settings (config.toml), the logs and the small files the app
keeps its own state in never follow it: they stay in the data folder on
ux0: (Halo CE Vita kept them in the chosen folder), so a player who changes
the game folder, or starts once without the SD2Vita, still has every
profile and setting. Nothing is ever moved or deleted between cards.

The choice logic has no Vita calls in it (host/vita_folder.c; a desktop
test, tests/vita_folder_test.c): the files are looked at with the C
library's stat, as newlib's on the Vita.
*/

#ifndef VITA_FOLDER_H
#define VITA_FOLDER_H

#include <stddef.h>

/* the data folder (build.py's, per build: -dev for a dev build) */
#ifdef VITA_DATA_DIRECTORY
#define VITA_FOLDER_HOME VITA_DATA_DIRECTORY
#else
#define VITA_FOLDER_HOME "ux0:data/warthog-vita"
#endif
/* the player's choice (the GAME FOLDER screen's) */
#define VITA_FOLDER_CHOICE_FILE VITA_FOLDER_HOME "/game_folder.txt"
/* the longest folder name ("imc0:data/" and the data folder's name) */
#define VITA_FOLDER_SIZE 80

enum
{
	VITA_FOLDER_AUTO,
	VITA_FOLDER_UX0,
	VITA_FOLDER_UMA0,
	VITA_FOLDER_IMC0,
	VITA_FOLDER_CHOICES
};

/* the folder chosen (VITA_FOLDER_HOME until vita_folder_start), no
trailing '/' */
const char *vita_folder(void);
/* its device, "uma0:" */
const char *vita_folder_device(void);
/* whether it is the data folder on ux0: (nothing is elsewhere) */
int vita_folder_is_home(void);
/* a file in it: "<folder>/<name>" into path; path */
char *vita_folder_path(char *path, size_t size, const char *name);
/* the folder used from now on (vita_folder_start's; a test's) */
void vita_folder_set(const char *folder);

/* the choice's word ("auto", "ux0", ...); a choice from one (case not
minded, a trailing ':' or white space allowed), -1 for none */
const char *vita_folder_choice_word(int choice);
int vita_folder_choice_parse(const char *text);
/* the folder of a device choice ("uma0:data/warthog-vita"); NULL for auto */
const char *vita_folder_of_choice(int choice);
/* the device of one ("uma0:"); NULL for auto */
const char *vita_folder_device_of_choice(int choice);

/* whether path exists (a file or a folder) */
typedef int (*vita_folder_exists_function)(const char *path, void *context);

/* whether a device choice's card is mounted (ux0: always is) */
int vita_folder_card_present(int choice, vita_folder_exists_function exists, void *context);
/* whether a device choice's folder has game files */
int vita_folder_has_game_files(int choice, vita_folder_exists_function exists, void *context);

/* the choice made: choice (a VITA_FOLDER_* the player made, or AUTO) with
exists to look at the cards; the folder into folder, a line saying why into
why (either may be NULL). Returns the device choice the folder is
(VITA_FOLDER_UX0 ...) */
int vita_folder_choose(int choice, vita_folder_exists_function exists, void *context, char *folder, size_t folder_size,
	char *why, size_t why_size);

/* the player's choice as kept in VITA_FOLDER_CHOICE_FILE (AUTO when there
is none, or it says nothing taken) */
int vita_folder_choice_read(void);
/* kept: nonzero once written (AUTO removes the file) */
int vita_folder_choice_write(int choice);

/* the cards as the C library's stat sees them (vita_folder_exists_function,
context unused). absent: a test's list of devices taken as not mounted
("uma0,imc0"; env.txt's HALO_FOLDER_ABSENT), NULL or "" for none */
int vita_folder_path_exists(const char *path, void *context);
void vita_folder_absent_set(const char *absent);

/* the choice read (asked: a VITA_FOLDER_* in its place, a test's, or -1),
the cards looked at with stat, the folder set and made when it is not the
data folder; why says how (for halo.log). Returns the device choice */
int vita_folder_start(int asked, char *why, size_t why_size);

#endif
