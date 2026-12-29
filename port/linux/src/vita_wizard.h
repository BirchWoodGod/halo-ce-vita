/*
VITA_WIZARD.H

Setup's Vita page: a step-by-step guide that takes a player from the Halo
games they own on this computer to levels playing on their Vita.

	where are your games   Steam's MCC (asked first, then found: the app's own
	                       finder, steam_workshop.c, and the usual Steam folders
	                       of each system) and the player's Xbox / Xbox 360
	                       files (a folder they pick, or the ones already in the
	                       data folder); per game, which of them is used
	pick levels            the games' levels, ticked
	make                   chupathingy --make-vita-maps (h3_vita_maps.c), one
	                       copy per game, only the levels not made yet
	find the Vita          its memory card as a drive of this computer (asked
	                       first, then looked for among the removable drives),
	                       or the Vita itself over Wi-Fi
	send                   the install file, the game files the Vita reads and
	                       the made levels: only what the Vita does not have
	                       (made_delta.h), with sizes and the time left
	done                   what to do on the Vita

The parts, so that all but the last are tested without a window
(tools/test_vita_wizard.py):

	vita_wizard.c          finding and checking: Steam's library list, an MCC
	                       install's games, a picked folder's game and file
	                       set, a drive that is a Vita's card; the plan of what
	                       to send and the send itself, to a folder or over a
	                       connection (struct vw_target); what is remembered
	vita_wizard_text.c     every sentence the screens show, by id
	vita_wizard_flow.c     the screens: which comes next, their rows
	vita_wizard_net.c      the Vita over Wi-Fi: its file server as a target,
	                       and the search for it on the local network
	vita_wizard_linux.c,
	win32_vita_wizard.c,
	macos_vita_wizard.c    each system's removable drives and Steam folders
	vita_wizard_page.c     the page in Setup (launcher.c): the maker's process,
	                       the worker thread, the app's own finders

Nothing is written anywhere but the data folder's own files (the made
levels, vita-setup.txt) and, once the player has said which card or Vita is
theirs, Warthog's own folder on it (data/warthog-vita, or the test builds'
data/warthog-vita-dev). The games' files are only read.
*/

#ifndef __HALO_LINUX_VITA_WIZARD_H
#define __HALO_LINUX_VITA_WIZARD_H

enum
{
	VW_PATH = 1024,
	VW_NAME = 64,
	VW_WHY = 240,
	VW_MAXIMUM_SOURCES = 24,
	VW_MAXIMUM_LEVELS = 96,
	VW_MAXIMUM_CARDS = 8,
	/* a job's levels: the ticked ones and Halo's own maps; a plan's items: each level, its map, and the games' small
	files (their fonts, their levels' names) */
	VW_MAXIMUM_JOB_LEVELS = VW_MAXIMUM_LEVELS + 40,
	VW_MAXIMUM_ITEMS = 2 * VW_MAXIMUM_JOB_LEVELS + 256,
	VW_MAXIMUM_ROOTS = 24,
	VW_MAXIMUM_ROWS = VW_MAXIMUM_LEVELS + 8,
	/* the Vita's file server's port (VitaShell's) */
	VW_VITA_PORT = 1337
};

/* the folder in the data folder that --make-vita-maps fills (MAPS' MAKE VITA MAPS and the Vita page's) */
#define VW_MADE_FOLDER "warthog-vita-maps"

/* the games (ODST is found and named, not offered: the Vita has no build of it) */
enum
{
	VW_GAME_HALO1,
	VW_GAME_HALO2,
	VW_GAME_HALO3,
	VW_GAME_COUNT
};

/* a game's set of files */
enum
{
	VW_SET_NONE,
	VW_SET_XBOX,
	VW_SET_XBOX360,
	VW_SET_MCC
};

/* where a set of files was found */
enum
{
	VW_FROM_APP,    /* the data folder's own (Setup's MAPS page) */
	VW_FROM_STEAM,  /* an MCC install in a Steam library */
	VW_FROM_PICKED  /* a folder the player picked */
};

struct vw_source
{
	int game, set, from;
	/* the folder of its .map files */
	char folder[VW_PATH];
	/* its levels (Halo 1: its maps) */
	int level_count;
	unsigned long long bytes;
	/* the files it lacks that the game needs, by name (", " between); "" none */
	char missing[160];
};

struct vw_level
{
	int game;
	/* the map file's name less .map, as on disk; the name players know it by */
	char name[VW_NAME], shown[VW_NAME];
	unsigned long long bytes;
	int mission;
	int ticked;
};

/* ---------- small things */

const char *vw_game_name(int game);
/* the title's folder in vitamaps ("halo2", "halo3"); NULL for Halo 1, which needs no made levels */
const char *vw_game_title(int game);
const char *vw_set_word(int set);
void vw_join(char *out, int size, const char *folder, const char *name);
int vw_is_folder(const char *path);
int vw_is_file(const char *path);
/* a file's size; 0 when it is not there */
unsigned long long vw_file_size(const char *path);
/* a size as players read it: "680 MB", "1.8 GB" */
void vw_size_text(unsigned long long bytes, char *out, int size);
/* a time as players read it: "less than a minute", "about 3 minutes" */
void vw_time_text(double seconds, char *out, int size);

/* ---------- Steam */

/* the "path" values of a libraryfolders.vdf's text: how many were written */
int vw_vdf_libraries(const char *text, int length, char (*paths)[VW_PATH], int maximum);
/* the MCC installs of the Steam folders given (each a Steam folder or a library: itself, and the libraries its
steamapps/libraryfolders.vdf or config/libraryfolders.vdf names), each once: how many were written */
int vw_steam_mcc_installs(char (*roots)[VW_PATH], int root_count, char (*installs)[VW_PATH], int maximum);

/* ---------- sources */

/* the games whose files a folder holds: itself, its maps folder, or an MCC install's game folders (halo1/maps,
halo2/h2_maps_win64_dx11, halo3/maps). How many were written; 0 with why (for the player) when none */
int vw_folder_sources(const char *folder, int from, struct vw_source *sources, int maximum, char *why, int why_size);
/* whether MCC's install has Halo 3: ODST's maps (named on the found screen, not offered) */
int vw_install_has_odst(const char *install);
/* a source's levels, missions after the multiplayer levels, each by name: how many were written */
int vw_source_levels(const struct vw_source *source, struct vw_level *levels, int maximum);

/* ---------- the Vita's memory card as a drive */

struct vw_card
{
	/* the drive's folder (the card's own first folder: what the Vita calls ux0:) */
	char root[VW_PATH];
	char label[VW_NAME];
	unsigned long long free_bytes, total_bytes;
	/* Warthog (and the test builds' Warthog Dev) installed; their data folders there */
	int has_app, has_dev_app, has_data, has_dev_data;
	/* other things only a Vita's card has (its id file, its apps' folders) */
	int marks;
};

/* whether a drive's folder is a Vita's memory card: it has the card's app and data folders and one more thing only
a Vita writes, or Warthog's own folders */
int vw_card_check(const char *root, struct vw_card *card);
/* Warthog's data folder on the card for this player, relative to the card ("data/warthog-vita"): the test builds'
when only they are there */
const char *vw_card_data_folder(const struct vw_card *card);

/* ---------- a place to send to: a folder (the card) or a connection (the Vita's file server) */

typedef int (*vw_progress_proc)(void *context, unsigned long long bytes);

struct vw_target
{
	void *context;
	/* the card's own folder is settled by this computer after a send (0: by the Vita, when it opens the level) */
	int settles_here;
	/* a file read whole (malloc'd, a 0 after its bytes); NULL when it is not there */
	unsigned char *(*get)(struct vw_target *target, const char *path, unsigned int *size);
	/* a local file put as path: whole, under another name first, so that a file is never there in part. progress is
	told the bytes as they go and returns 0 to stop */
	int (*put)(struct vw_target *target, const char *local, const char *path, vw_progress_proc progress, void *context);
	int (*put_bytes)(struct vw_target *target, const void *bytes, unsigned int size, const char *path);
	int (*make_folder)(struct vw_target *target, const char *path);
	int (*remove)(struct vw_target *target, const char *path);
	/* a file's size where the target can tell without reading it (a folder's); else NULL */
	int (*size)(struct vw_target *target, const char *path, unsigned long long *size);
	void (*close)(struct vw_target *target);
	/* why the last call failed, for the log */
	char why[VW_WHY];
	/* every path is below this (the data folder: "<card>/data/warthog-vita/", "ux0:/data/warthog-vita/") */
	char root[VW_PATH];
	/* the card's folder itself, for made_delta_settle (a folder target's) */
	char local_root[VW_PATH];
};

/* the card's data folder as a target; the folder is made on the first write, not here */
void vw_folder_target(struct vw_target *target, const char *card_root, const char *data_folder);
/* (vita_wizard_net.c) the Vita's file server as a target: 1 connected, 0 with why in target->why */
int vw_net_target(struct vw_target *target, const char *address, int port, const char *data_folder);
/* (vita_wizard_net.c) what answers as a Vita's file server: 1 and whether Warthog is installed there */
struct vw_vita
{
	char address[VW_NAME];
	int port;
	int has_app, has_dev_app;
};
int vw_net_probe(const char *address, int port, struct vw_vita *vita, char *why, int why_size);
/* (vita_wizard_net.c) the local network searched for a Vita (this computer's own /24, every address at once): how
many were written. stop: set to give up early. HALO_VITA_WIZARD_FIND (a test's): "address:port,..." asked instead */
int vw_net_find(struct vw_vita *found, int maximum, volatile int *stop);
/* (vita_wizard_net.c) this computer's address on the local network less its last number ("192.168.1."); "" none */
void vw_net_prefix(char *out, int size);

/* ---------- the plan: what the Vita lacks, and the send */

enum
{
	VW_ITEM_APP,       /* the install file, for the first install */
	VW_ITEM_GAME_FILE, /* one of the player's own game files that the Vita reads */
	VW_ITEM_LEVEL,     /* a made level */
	VW_ITEM_SOUNDS     /* the sounds every Halo 3 level shares (vitamaps/halo3/sounds/: the engine's h3_sound_pack.h) */
};

enum
{
	VW_ITEM_SAME,
	VW_ITEM_NEW,
	VW_ITEM_CHANGED
};

struct vw_item
{
	int kind, state, game;
	/* a level: its name; a game file: its path below the data folder */
	char name[VW_PATH / 4], shown[VW_NAME];
	char local[VW_PATH];
	unsigned long long bytes, send_bytes;
	int sent, failed;
};

struct vw_job
{
	/* the folder --make-vita-maps fills */
	char made[VW_PATH];
	/* the install file (warthog.vpk); "" none here */
	char package[VW_PATH];
	/* each game's source, and whether its files go to the Vita */
	struct vw_source sources[VW_GAME_COUNT];
	int has_source[VW_GAME_COUNT];
	struct vw_level levels[VW_MAXIMUM_JOB_LEVELS];
	int level_count;
	/* whether the Vita has Warthog installed already (then no install file is sent) */
	int vita_has_app;
};

struct vw_plan
{
	struct vw_item items[VW_MAXIMUM_ITEMS];
	int count;
	int new_count, changed_count, same_count;
	unsigned long long send_bytes, room_bytes;
};

/* where a game's own files go on the Vita, below its data folder ("maps", "maps_halo2_xbox"); NULL none */
const char *vw_vita_folder(int game, int set);
/* what the Vita lacks of the job: the target's lists are read, nothing is written. 0 with why */
int vw_plan_build(const struct vw_job *job, struct vw_target *target, struct vw_plan *plan, char *why, int why_size);

struct vw_send_progress
{
	/* written by the send, read by the screen */
	volatile int item;
	volatile unsigned long long done_bytes;
	volatile int stop;
};

/* the plan sent. Every file is whole or not there; a level's files are put in place only once all of them are there
and checked (made_delta_settle: by this computer for a card, by the Vita over Wi-Fi). 1 all sent; 0 with why */
int vw_plan_send(const struct vw_job *job, struct vw_target *target, struct vw_plan *plan, struct vw_send_progress *progress,
	char *why, int why_size);

/* ---------- what is remembered (vita-setup.txt in the data folder): "key value" lines */

struct vw_memory
{
	char path[VW_PATH];
	char *text;
};

void vw_memory_read(struct vw_memory *memory, const char *path);
const char *vw_memory_get(const struct vw_memory *memory, const char *key, char *out, int size);
void vw_memory_set(struct vw_memory *memory, const char *key, const char *value);
/* every key with this beginning forgotten */
void vw_memory_forget(struct vw_memory *memory, const char *prefix);
/* written whole beside itself, then put in place */
int vw_memory_write(const struct vw_memory *memory);
void vw_memory_free(struct vw_memory *memory);

/* ---------- each system's own (vita_wizard_linux.c, win32_vita_wizard.c, macos_vita_wizard.c) */

/* the removable drives mounted now: their folders and the names the system shows them by; how many were written.
Only asked once the player has said yes */
int vw_os_drives(char (*roots)[VW_PATH], char (*labels)[VW_NAME], int maximum);
/* the folders Steam may be in on this system, beyond the app's own finder's: how many were written */
int vw_os_steam_roots(char (*roots)[VW_PATH], int maximum);
/* whether MCC is rare on this system (macOS: its Steam has no MCC), so the player's own files are offered first */
int vw_os_own_files_first(void);

/* ---------- the app's own (vita_wizard_page.c; a test's stand-ins) */

/* the which-th MCC install the app's finder knows (steam_workshop_mcc_install) */
int vw_app_mcc_install(int which, char *path, int size);
/* the sets of files in the data folder (halo2_files.h): how many were written */
int vw_app_sources(struct vw_source *sources, int maximum);
/* the name players know a level by, from the player's own files ("" none found) */
void vw_app_level_name(const struct vw_source *source, const char *name, char *shown, int size);
/* the install file beside the app or in the data folder: 1 and its path */
int vw_app_package(char *path, int size);

/* ---------- the words (vita_wizard_text.c) */

enum
{
	VW_TEXT_HEADING,
	VW_TEXT_STEP,
	VW_TEXT_STEP_GAMES,
	VW_TEXT_STEP_LEVELS,
	VW_TEXT_STEP_MAKE,
	VW_TEXT_STEP_FIND,
	VW_TEXT_STEP_SEND,
	VW_TEXT_STEP_DONE,
	VW_TEXT_NEXT,
	VW_TEXT_BACK,
	VW_TEXT_OTHER_OPTIONS,
	VW_TEXT_OTHER_OPTIONS_HELP,
	VW_TEXT_TRY_AGAIN,
	VW_TEXT_TRY_AGAIN_HELP,
	VW_TEXT_STOP,
	VW_TEXT_WORKING,
	VW_TEXT_WORKING_HELP,
	VW_TEXT_YES_LOOK,
	VW_TEXT_GAMES_ASK,
	VW_TEXT_GAMES_ASK_OWN_FIRST,
	VW_TEXT_GAMES_YES_HELP,
	VW_TEXT_GAMES_NO,
	VW_TEXT_GAMES_NO_HELP,
	VW_TEXT_GAMES_FOUND,
	VW_TEXT_GAMES_FOUND_NONE,
	VW_TEXT_GAMES_NEXT_HELP,
	VW_TEXT_GAMES_NEXT_NONE_HELP,
	VW_TEXT_GAME_FROM_STEAM,
	VW_TEXT_GAME_FROM_APP,
	VW_TEXT_GAME_FROM_PICKED,
	VW_TEXT_GAME_NOT_FOUND,
	VW_TEXT_GAME_HELP,
	VW_TEXT_GAME_HELP_SWITCH,
	VW_TEXT_GAME_HELP_MISSING,
	VW_TEXT_GAME_HELP_NONE,
	VW_TEXT_GAME_HELP_NONE_HALO1,
	VW_TEXT_GAMES_ODST,
	VW_TEXT_OTHER_GAMES,
	VW_TEXT_PICK_XBOX,
	VW_TEXT_PICK_XBOX_HELP,
	VW_TEXT_PICK_IMAGE,
	VW_TEXT_PICK_IMAGE_HELP,
	VW_TEXT_PICK_MCC,
	VW_TEXT_PICK_MCC_HELP,
	VW_TEXT_LOOK_STEAM,
	VW_TEXT_LOOK_STEAM_HELP,
	VW_TEXT_PICK_XBOX_DIALOG,
	VW_TEXT_PICK_IMAGE_DIALOG,
	VW_TEXT_PICK_MCC_DIALOG,
	VW_TEXT_PICKED_ADDED,
	VW_TEXT_PICKED_NOTHING,
	VW_TEXT_LEVELS,
	VW_TEXT_LEVELS_NEXT_VALUE,
	VW_TEXT_LEVELS_NEXT_HELP,
	VW_TEXT_LEVELS_NONE,
	VW_TEXT_LEVELS_ALL,
	VW_TEXT_LEVELS_NO_MISSIONS,
	VW_TEXT_LEVELS_ALL_HELP,
	VW_TEXT_LEVEL_HELP,
	VW_TEXT_LEVEL_MISSION_HELP,
	VW_TEXT_HALO1_ROW,
	VW_TEXT_HALO1_HELP,
	VW_TEXT_MAKE,
	VW_TEXT_MAKE_NOW,
	VW_TEXT_MAKE_LEFT,
	VW_TEXT_MAKE_STOP_HELP,
	VW_TEXT_MAKE_FAILED,
	VW_TEXT_MAKE_FAILED_DO,
	VW_TEXT_MAKE_SKIP,
	VW_TEXT_MAKE_SKIP_HELP,
	VW_TEXT_MAKE_NO_START,
	VW_TEXT_MAKE_NO_START_DO,
	VW_TEXT_WAY,
	VW_TEXT_WAY_CARD,
	VW_TEXT_WAY_CARD_HELP,
	VW_TEXT_WAY_CABLE,
	VW_TEXT_WAY_CABLE_HELP,
	VW_TEXT_WAY_WIFI,
	VW_TEXT_WAY_WIFI_HELP,
	VW_TEXT_CARD_ASK,
	VW_TEXT_CABLE_ASK,
	VW_TEXT_CARD_YES_HELP,
	VW_TEXT_CARD_FOUND,
	VW_TEXT_CARD_FOUND_MANY,
	VW_TEXT_CARD_USE,
	VW_TEXT_CARD_USE_ONE,
	VW_TEXT_CARD_USE_ONE_HELP,
	VW_TEXT_CARD_USE_HELP,
	VW_TEXT_CARD_HAS_APP,
	VW_TEXT_CARD_NO_APP,
	VW_TEXT_LOOK_AGAIN,
	VW_TEXT_CARD_NONE,
	VW_TEXT_CARD_NONE_DO,
	VW_TEXT_OTHER_CARD,
	VW_TEXT_CARD_PICK,
	VW_TEXT_CARD_PICK_HELP,
	VW_TEXT_CARD_PICK_DIALOG,
	VW_TEXT_CARD_PICK_WRONG,
	VW_TEXT_CARD_PICK_WRONG_DO,
	VW_TEXT_USE_WIFI,
	VW_TEXT_USE_WIFI_HELP,
	VW_TEXT_USE_CARD,
	VW_TEXT_USE_CARD_HELP,
	VW_TEXT_WIFI_ASK,
	VW_TEXT_WIFI_YES_HELP,
	VW_TEXT_WIFI_TYPE_ROW,
	VW_TEXT_WIFI_TYPE_ROW_HELP,
	VW_TEXT_WIFI_LOOKING,
	VW_TEXT_WIFI_FOUND,
	VW_TEXT_WIFI_USE,
	VW_TEXT_WIFI_USE_HELP,
	VW_TEXT_WIFI_NONE,
	VW_TEXT_WIFI_NONE_DO,
	VW_TEXT_WIFI_TYPE,
	VW_TEXT_WIFI_ADDRESS,
	VW_TEXT_WIFI_ADDRESS_HELP,
	VW_TEXT_WIFI_CONNECT,
	VW_TEXT_WIFI_NO_ANSWER,
	VW_TEXT_WIFI_NO_ANSWER_DO,
	VW_TEXT_OTHER_WIFI,
	VW_TEXT_CHECKING,
	VW_TEXT_PLAN,
	VW_TEXT_PLAN_UPDATE,
	VW_TEXT_PLAN_ROOM,
	VW_TEXT_PLAN_NOTHING,
	VW_TEXT_PLAN_SEND,
	VW_TEXT_PLAN_SEND_HELP,
	VW_TEXT_PLAN_SEND_HELP_WIFI,
	VW_TEXT_PLAN_NEW,
	VW_TEXT_PLAN_CHANGED,
	VW_TEXT_PLAN_APP,
	VW_TEXT_PLAN_APP_HELP,
	VW_TEXT_PLAN_GAME_FILES,
	VW_TEXT_PLAN_GAME_FILES_HELP,
	VW_TEXT_PLAN_LEVEL_HELP,
	VW_TEXT_PLAN_SOUNDS,
	VW_TEXT_PLAN_SOUNDS_HELP,
	VW_TEXT_PLAN_SOUNDS_WORDS,
	VW_TEXT_PLAN_NO_ROOM,
	VW_TEXT_PLAN_NO_ROOM_DO,
	VW_TEXT_PLAN_FAILED,
	VW_TEXT_PLAN_FAILED_DO_CARD,
	VW_TEXT_PLAN_FAILED_DO_WIFI,
	VW_TEXT_SEND,
	VW_TEXT_SEND_LEFT,
	VW_TEXT_SEND_STOP_HELP,
	VW_TEXT_SEND_STOPPED,
	VW_TEXT_SEND_STOPPED_DO,
	VW_TEXT_SEND_FAILED_CARD,
	VW_TEXT_SEND_FAILED_CARD_DO,
	VW_TEXT_SEND_FAILED_WIFI,
	VW_TEXT_SEND_FAILED_WIFI_DO,
	VW_TEXT_DONE,
	VW_TEXT_DONE_NOTHING,
	VW_TEXT_DONE_CARD_1,
	VW_TEXT_DONE_WIFI_1,
	VW_TEXT_DONE_INSTALL,
	VW_TEXT_DONE_PLAY,
	VW_TEXT_DONE_NO_PACKAGE,
	VW_TEXT_DONE_ROW,
	VW_TEXT_DONE_ROW_HELP,
	VW_TEXT_UPDATE,
	VW_TEXT_UPDATE_REMAKE,
	VW_TEXT_UPDATE_NOTHING,
	VW_TEXT_UPDATE_ROW,
	VW_TEXT_UPDATE_ROW_HELP,
	VW_TEXT_UPDATE_CHANGE,
	VW_TEXT_UPDATE_CHANGE_HELP,
	VW_TEXT_UPDATE_RESTART,
	VW_TEXT_UPDATE_RESTART_HELP,
	VW_TEXT_ERROR_HEADING,
	VW_TEXT_KIT_MISSING,
	VW_TEXT_KIT_MISSING_DO,
	VW_TEXT_COUNT
};

/* a sentence by its id; "" for an id out of range. Those with %s or %d say so in vita_wizard_text.c */
const char *vw_text(int id);
/* the words no screen may show (a test holds every sentence against them); NULL-ended */
extern const char *const vw_text_never[];

/* ---------- the screens (vita_wizard_flow.c) */

enum
{
	VW_SCREEN_GAMES_ASK,
	VW_SCREEN_GAMES,
	VW_SCREEN_GAMES_OTHER,
	VW_SCREEN_LEVELS,
	VW_SCREEN_MAKE,
	VW_SCREEN_WAY,
	VW_SCREEN_CARD_ASK,
	VW_SCREEN_CARD,
	VW_SCREEN_CARD_OTHER,
	VW_SCREEN_WIFI_ASK,
	VW_SCREEN_WIFI_LOOKING,
	VW_SCREEN_WIFI,
	VW_SCREEN_WIFI_TYPE,
	VW_SCREEN_WIFI_OTHER,
	VW_SCREEN_CHECKING,
	VW_SCREEN_PLAN,
	VW_SCREEN_SEND,
	VW_SCREEN_DONE,
	VW_SCREEN_UPDATE,
	VW_SCREEN_ERROR,
	VW_SCREEN_COUNT
};

enum
{
	VW_ACT_NONE,
	VW_ACT_NEXT,
	VW_ACT_BACK,
	VW_ACT_OTHER,
	VW_ACT_RETRY,
	VW_ACT_STOP,
	VW_ACT_YES,
	VW_ACT_NO,
	VW_ACT_GAME,        /* argument: the game; left and right its sources */
	VW_ACT_PICK_XBOX,
	VW_ACT_PICK_IMAGE,
	VW_ACT_PICK_MCC,
	VW_ACT_LOOK_AGAIN,
	VW_ACT_LEVEL,       /* argument: the level */
	VW_ACT_LEVELS_ALL,
	VW_ACT_HALO1,
	VW_ACT_SKIP,
	VW_ACT_WAY_CARD,
	VW_ACT_WAY_CABLE,
	VW_ACT_WAY_WIFI,
	VW_ACT_USE_CARD,    /* argument: the card */
	VW_ACT_PICK_CARD,
	VW_ACT_USE_VITA,    /* argument: the Vita */
	VW_ACT_TYPE,
	VW_ACT_ADDRESS,
	VW_ACT_CONNECT,
	VW_ACT_SEND,
	VW_ACT_DONE,
	VW_ACT_UPDATE,
	VW_ACT_CHANGE,
	VW_ACT_RESTART,
	VW_ACT_INFO         /* a line of the plan: nothing to press */
};

struct vw_row
{
	int action, argument;
	char label[72], value[72], help[320];
	char tag[8];
	int cycles, gap, good, dim;
};

struct vw_view
{
	int screen;
	/* "STEP 2 OF 6: PICK YOUR LEVELS" */
	char heading[96];
	/* the screen's question or what it is doing, a few lines */
	char text[1280];
	/* a bar: thousandths, -1 none; the line under it */
	int progress;
	char progress_text[160];
	struct vw_row rows[VW_MAXIMUM_ROWS];
	int row_count;
	/* the row picked when the screen opens */
	int first;
};

/* what the screens need done for them off their own thread, and the maker's process */
struct vw_jobs
{
	void *context;
	/* work started on another thread; 0 if one is still at it */
	int (*start)(void *context, void (*work)(void *argument), void *argument);
	int (*busy)(void *context);
	/* waits for that work's end */
	void (*wait)(void *context);
	/* the maker (--make-vita-maps FOLDER LEVEL...), with these in its environment ("NAME=VALUE", NULL-ended) */
	int (*make_start)(void *context, const char *folder, const char *const *levels, int count, const char *const *environment);
	/* a line of its output; 0 none now */
	int (*make_line)(void *context, char *line, int size);
	/* 1 while it runs; else 0 and its exit status */
	int (*make_running)(void *context, int *exit_status);
	void (*make_stop)(void *context);
	/* the system's folder (or file) dialog; its answer comes to vw_flow_picked */
	void (*pick)(void *context, int action, const char *text);
	/* a disc image's maps taken into the data folder, as MAPS' ADD MAPS FROM A FILE does; vw_flow_imported after */
	void (*import_image)(void *context, const char *path);
	double (*seconds)(void *context);
	/* the build's own mark: a level made by another build is made again */
	const char *build;
	/* whether a Halo CE map the makers need is here (halo2_files_kit_source) */
	int (*kit_ready)(void *context);
};

struct vw_flow;

struct vw_flow *vw_flow_open(const struct vw_jobs *jobs, const char *data_root);
void vw_flow_close(struct vw_flow *flow);
void vw_flow_view(struct vw_flow *flow, struct vw_view *view);
void vw_flow_act(struct vw_flow *flow, int action, int argument);
void vw_flow_cycle(struct vw_flow *flow, int action, int argument, int step);
/* 0 when there is no screen before this one (the page is left) */
int vw_flow_back(struct vw_flow *flow);
/* the jobs looked at: call every frame */
void vw_flow_tick(struct vw_flow *flow);
void vw_flow_picked(struct vw_flow *flow, int action, const char *path);
void vw_flow_imported(struct vw_flow *flow);
/* a key typed on the address screen (a digit, '.', or 8 for backspace) */
void vw_flow_typed(struct vw_flow *flow, int key);
/* whether leaving now stops something (a make or a send is running): leaving stops it safely */
int vw_flow_working(const struct vw_flow *flow);
/* the screen's and the last message's line under the rows ("" none; good: not a warning) */
const char *vw_flow_status(const struct vw_flow *flow, int *good);

#endif
