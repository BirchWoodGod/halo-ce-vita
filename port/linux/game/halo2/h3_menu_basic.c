/*
H3_MENU_BASIC.C

Halo 3 mode's front end for a player whose Halo 3 files hold no mainmenu.map
(MCC's Halo 3 ships none; the Xbox 360's front end, h3_menu.c, is drawn from
that map's own screens). With none, this engine's main menu stays up - its
level, ui.map - and over it, in its lobby's place (halo2_mode.c's lobby
hooks: this engine's own menus hidden and not pressed under it), custom games
alone are offered:

- the main screen: HOST GAME, FIND GAME;
- the custom games lobby, this engine's network game under it as under the
  Xbox 360's (h3_net.c): GAME, MAP, the full front end's options (SCORE TO
  WIN - CAPTURES or DETONATIONS -, TIME LIMIT, FRIENDLY FIRE; this port's
  BOTS and BOT SKILL, the settings mpbots.count and mpbots.skill), START GAME
  for its host, the roster; a joined machine sees its host's game and options;
- the maps, from the files themselves: each maps\info\<name>.mapinfo whose
  map is in the folder and is a multiplayer level (its name and description
  as the file gives them, English);
- the games heard on the local network, one joined with A;
- the game list's games of Halo 3 (ONLINE GAMES, where the build has the
  game list), one joined by its invite;
- HOST ONLINE GAME: the lobby hosted for the internet and announced on the
  game list, as this engine's own menus announce a game they host (h3_net.c);
- DIRECT IP: a game joined by its host's address, typed or one of those
  kept, as this engine's own DIRECT IP joins one (direct_join.c);
- a refused join's reason in a dialog of its own, read with A or B;
- CONTROLS: this engine's controls page on Halo 3's keys and layout
  (menu_controls.c), where the build has it;
- PROFILE: the player's profile - one made if there is none -, as the
  Xbox 360's front end keeps it (h3_menu.c): which profile plays (another
  one picked, or a new one made), its name, and its look in the player's one
  store of each game's profile (h3_appearance.h, title_profile.h: the same
  fields the full front end writes) - the Spartan or the Elite, the three
  armour colours (the profile colours of the files' globals), the emblem's
  icon and background. Armour parts the full front end chose are kept.

A game picked in another title's game list, or an invite link opened, opens
the lobby on that game (h3_net.c's invite join).

A console whose port's own screens pick the game (HALO_CONSOLE_GAME_PICKER,
halo_console_features.h) has this front end whatever its files hold - the
Xbox 360's is not in its build -, and with it:

- B on the main screen asks the port for its picker (launcher_restart_to_setup)
  in place of this engine's menus, which are another game's there;
- a level the port says cannot be started (console_level_refused: sent by
  another version, or without the map it was made from) is listed dimmed with
  the port's reason, and is not chosen;
- CAMPAIGN, a dimmed row with the port's words for a campaign none of whose
  missions are on the console.

Halo 3: ODST (halo3odst_mode_active, an Alpha, offline): the main screen's rows are CAMPAIGN (its levels that play,
each from its start) and FIREFIGHT (the ten arenas, h3_survival.c), then CONTROLS and PROFILE; no custom games.
Halo 3 on MCC's files: CAMPAIGN first (its missions whose files are here, Sierra 117 on), as the 360's main menu has
it, then the custom games' rows.

B on the main screen: this engine's own menus, until the game is started
again (as B on the Xbox 360's main menu).
HALO_TEST_H3_MENU="d,a,w,h,...": scripted presses, as h3_menu.c's.

Drawn with the overlay's text where there is one, else in this engine's
interface font.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"
#include "cseries.h"
#include "h3_level.h"
#include "h3_net.h"
#include "h3_survival.h"
#include "h3_coop.h"
#include "main/main.h"
#include "halo2_mode.h"
#include "mpbots.h"
#include "h3_appearance.h"
#include "h3_armor.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "camera/director.h"
#include "physics/collisions.h"
#include "game/game_engine.h"
#include "tag_files/tag_groups.h"
#include "h3_cache.h"
#include "h3_sound1.h"
#include "networking/network_game_globals.h"
#include "h3_fx_tags.h"
#include "player_models.h"
#include "../title_profile.h"
#include "interface/player_ui.h"
#include "saved games/player_profile.h"
#include "saved games/saved_game_files.h"
#include "h3_menu_basic_look.h"
#include "h3_match.h"
#include "h3_social.h"
#include "h3_film.h"
#include "h3_online.h"
#include "../../src/delta_services/delta_config_files.h"
#include "game/game.h"
#include "input/input.h"
#include "interface/interface.h"
#include "interface/ui_widget.h"
#include "text/draw_string.h"
#include "rasterizer/rasterizer.h"
#include "../../src/ui_overlay.h"
#include "halo_join_reasons.h"
#include "h3_menu_pointer.h"
#if defined(HALO_GAME_BROWSER)
#include "../../src/browser.h"
#include "titles.h"
#include "workshop_map_list.h"
#endif

#ifndef _WIN32
#include <dirent.h>
#else
#include "cseries_windows.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

boolean h3_menu_basic_active(void);
boolean h3_menu_basic_shown(void);
void h3_menu_basic_update(void);
int h3_menu_basic_draw(void const *bounds);
char const *h3_menu_basic_map_title(char const *file);
unsigned char const *h3_menu_basic_map_picture(char const *file, int *width, int *height, int *serial);
/* (Chupathingy's own front end, halo3/h3_front_screens.inc and h3_front_scene.inc, included below) */
boolean h3_front_ours(void);
char const *h3_front_scene_map(void);
boolean h3_front_scene_up(void);
boolean h3_menu_basic_pointer_take(struct halo_ui_pointer *pointer);

#if defined(HALO_GXM_NULL)

boolean h3_menu_basic_active(void) { return FALSE; }
int h3_menu_basic_choice_open(char const *title, char const *message, char const *const *words, int count) { (void)title; (void)message; (void)words; (void)count; return 0; }
int h3_menu_basic_choice_answer(void) { return NONE; }
void h3_menu_basic_choice_text(char const *message) { (void)message; }
void h3_menu_basic_choice_close(void) {}
boolean h3_menu_basic_shown(void) { return FALSE; }
short h3_menu_basic_online_where(void) { return 0; }
void h3_menu_basic_update(void) {}
int h3_menu_basic_draw(void const *bounds) { (void)bounds; return FALSE; }
boolean h3_menu_basic_pointer_take(struct halo_ui_pointer *pointer) { (void)pointer; return FALSE; }
char const *h3_menu_basic_map_title(char const *file) { (void)file; return NULL; }
unsigned char const *h3_menu_basic_map_picture(char const *file, int *width, int *height, int *serial) { (void)file; *width = *height = *serial = 0; return NULL; }
boolean h3_front_ours(void) { return FALSE; }
char const *h3_front_scene_map(void) { return NULL; }
boolean h3_front_scene_up(void) { return FALSE; }
int h3_front_frame_wanted(void) { return FALSE; }
void h3_front_frame_taken(unsigned char const *pixels, long width, long height, int bgra) { (void)pixels; (void)width; (void)height; (void)bgra; }

#else

void platform_log(char const *format, ...);
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
unsigned long system_milliseconds(void);
boolean halo3_mode_active(void);
boolean h3_menu_wanted(void);
/* (halo2_files.h) the set of Halo 3's files in use: "mcc", "xbox360"; NULL for none */
const char *halo3_files_set(void);
boolean halo2_mode_join_invite(char const *link, int open);
void draw_quad(rectangle2d *rectangle, pixel32 color);
const char *config_string(char const *name);
int config_write_string(char const *name, char const *value);
int h3_menu_brightness_step(int delta);
/* (h2_workshop_join.c) whether a join's Workshop map is being offered: it says what happens to the join itself */
int h2_workshop_join_busy(void);

#ifdef HALO_CONSOLE_GAME_PICKER
#define BASIC_GAME_PICKER 1
int launcher_restart_to_setup(void);
int console_level_refused(int title, char const *level, char *why, unsigned long why_size);
int console_level_without_map(int title, int index, char *level, unsigned long level_size, char *name, unsigned long name_size);
char const *console_campaign_missing_words(void);
#ifdef HALO_CONSOLE_LEVELS_CLOSED
int console_level_closed(int title, char const *level, int campaign, char *why, unsigned long why_size);
#endif
#else
#define BASIC_GAME_PICKER 0
#endif

enum
{
	_basic_screen_main,
	_basic_screen_lobby,
	_basic_screen_maps,
	_basic_screen_browser,
	_basic_screen_online,
	_basic_screen_profile,
	_basic_screen_campaign,
	_basic_screen_firefight,
	_basic_screen_direct,
	/* (MATCHMAKING: Delta's Halo 3 playlists, the 360's flow - h3_match.c) */
	_basic_screen_matchmaking,
	_basic_screen_playlists,
	/* (FRIENDS: Delta's friends, a player's card - h3_social.c) */
	_basic_screen_friends,
	_basic_screen_player,
	/* (FRIENDS' clan row: the clan's roster) */
	_basic_screen_clan,
	/* (THEATER: its lobby - FILM, START FILM, SAVE FILM - and SELECT FILM, the films this engine records: h3_film.h) */
	_basic_screen_theater,
	_basic_screen_films,
	/* (Chupathingy's own front end's screens, h3_front_screens.inc: the campaign lobby and its SELECT MISSION and SELECT
	DIFFICULTY, JOIN GAME, the Forge lobby, SETTINGS' CONTROLS and DISPLAY tabs - APPEARANCE is PROFILE -,
	SELECT GAME TYPE; its THEATER is the Theater above, h3_film.h) */
	_basic_screen_campaign3,
	_basic_screen_missions,
	_basic_screen_difficulty,
	_basic_screen_join,
	_basic_screen_forge,
	_basic_screen_controls,
	_basic_screen_display,
	_basic_screen_games,
	NUMBER_OF_BASIC_SCREENS,

	_basic_up = 0,
	_basic_down,
	_basic_left,
	_basic_right,
	_basic_accept,
	_basic_back,
	/* (LB / RB, Q / E: SETTINGS' tabs, Chupathingy's own front end's) */
	_basic_tab_left,
	_basic_tab_right,
	NUMBER_OF_BASIC_INPUTS,

	_basic_main_host = 0,
	_basic_main_find,
	_basic_main_online,
	_basic_main_controls,
	_basic_main_profile,
	_basic_main_campaign,
	_basic_main_firefight,
	_basic_main_host_online,
	_basic_main_direct,
	_basic_main_matchmaking,
	_basic_main_console_campaign,   /* (a console's picker: CAMPAIGN, dimmed, the port's words) */
	_basic_main_forge,
	_basic_main_theater,
	_basic_main_friends,
	/* (Chupathingy's own front end's CLAN: FRIENDS' clan row on the main menu) */
	_basic_main_clan,
	/* (Chupathingy's own front end's main menu: h3_front_screens.inc) */
	_basic_main_custom,
	_basic_main_join,
	_basic_main_settings,
	_basic_main_quit,
	NUMBER_OF_BASIC_MAIN_ROWS,

	/* (the Theater lobby's rows: FILM, START FILM, SAVE FILM - a recent film kept with the saved films) */
	_basic_theater_film = 0,
	_basic_theater_start,
	_basic_theater_save,
	NUMBER_OF_BASIC_THEATER_ROWS,
	BASIC_FILMS = 64,

	/* (MATCHMAKING's rows, the 360 matchmaking lobby's: NETWORK, PLAYLIST, START MATCHMAKING - STOP SEARCHING while it
	searches) */
	_basic_match_network = 0,
	_basic_match_playlist,
	_basic_match_start,
	NUMBER_OF_BASIC_MATCH_ROWS,

	_basic_profile_which = 0,
	_basic_profile_new,
	_basic_profile_name,
	_basic_profile_model,
	/* (the armour worn on each of the four parts: the multiplayer bipeds' own permutations, read from the files) */
	_basic_profile_helmet,
	_basic_profile_left,
	_basic_profile_right,
	_basic_profile_chest,
	_basic_profile_primary,
	_basic_profile_secondary,
	_basic_profile_detail,
	_basic_profile_emblem,
	_basic_profile_emblem_background,
	_basic_profile_brightness,
	NUMBER_OF_BASIC_PROFILE_ROWS,

	BASIC_PROFILES = 16,
	BASIC_COLORS = 32,
	/* (the emblem's choices, as numbers: the full front end's lists hold fewer, its own clamps them) */
	BASIC_EMBLEM_ICONS = 64,
	BASIC_EMBLEM_BACKGROUNDS = 32,

	_basic_lobby_game = 0,
	_basic_lobby_map,
	_basic_lobby_score,
	_basic_lobby_time_limit,
	_basic_lobby_friendly_fire,
	_basic_lobby_bots,
	_basic_lobby_bot_skill,
	_basic_lobby_start,
	NUMBER_OF_BASIC_LOBBY_ROWS,

	/* (the stock maps and map packs', then the Workshop's: workshop_map_list.h) */
#if defined(HALO_VITA)
	/* (the Vita lists no Workshop maps: one row's room, 250 KB less of its static memory) */
	BASIC_WORKSHOP_MOST = 1,
#else
	BASIC_WORKSHOP_MOST = WORKSHOP_MAP_LIST_MOST,
#endif
	BASIC_MAXIMUM_MAPS = 64 + BASIC_WORKSHOP_MOST,
	BASIC_LISTED_GAMES = 9,
	BASIC_ONLINE_GAMES = 32,
	BASIC_ROWS_SHOWN = 12,
	/* (a line under a list: a refusal's reason, a game's files line - two lines' worth, wrapped) */
	BASIC_NOTE = 200,
	BASIC_REPEAT_FIRST_MS = 400,
	BASIC_REPEAT_MS = 120,
	BASIC_STICK_PUSH = 20000,
	BASIC_STICK_LET_GO = 12000,
};

/* the games offered: this engine's variant of that name set on the host's server (h3_net.c), with the score choices of
the full front end's OPTIONS (h3_menu_net.inc's h3o_scores: Slayer kills, Oddball and King seconds held, captures,
detonations) and Halo 3's built-in variant's score to win first */
enum { BASIC_SCORES = 14 };
static long const basic_kills[BASIC_SCORES] = { 5, 10, 15, 20, 25, 30, 40, 50, 75, 100, 150, 200, 250, 0 };
static long const basic_counts[BASIC_SCORES] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0 };
static long const basic_points[BASIC_SCORES] = { 25, 50, 75, 100, 150, 200, 250, 300, 500, 0 };
/* (Infection ends by its rounds, not its score: the one value is the variant's own) */
static long const basic_infection[BASIC_SCORES] = { 1000, 0 };
static struct
{
	char const *label;
	char const *variant;
	boolean teams;
	char const *score_label;
	long const *scores;
	long score;
} const basic_games[] =
{
	{ "SLAYER", "slayer", FALSE, "SCORE TO WIN", basic_kills, 25 },
	{ "TEAM SLAYER", "team_slayer", TRUE, "SCORE TO WIN", basic_kills, 50 },
	{ "CAPTURE THE FLAG", "ctf", TRUE, "CAPTURES TO WIN", basic_counts, 3 },
	{ "ODDBALL", "oddball", FALSE, "SCORE TO WIN", basic_points, 50 },
	{ "TEAM ODDBALL", "team_oddball", TRUE, "SCORE TO WIN", basic_points, 100 },
	{ "KING OF THE HILL", "king", FALSE, "SCORE TO WIN", basic_points, 100 },
	{ "TEAM KING", "team_king", TRUE, "SCORE TO WIN", basic_points, 150 },
	{ "ASSAULT", "bomb", TRUE, "DETONATIONS TO WIN", basic_counts, 3 },
	{ "TERRITORIES", "territories", TRUE, "SCORE TO WIN", basic_points, 300 },
	{ "JUGGERNAUT", "juggernaut", FALSE, "SCORE TO WIN", basic_counts, 10 },
	{ "INFECTION", "infection", TRUE, "SCORE TO WIN", basic_infection, 1000 },
	{ "VIP", "vip", TRUE, "SCORE TO WIN", basic_counts, 10 },
	/* (Halo 3's built-in variants read from the level - h3_gametypes.c: the score is a round's) */
	{ "ROCKETS", "rockets", FALSE, "SCORE TO WIN", basic_kills, 25 },
	{ "ELIMINATION", "elimination", TRUE, "KILLS TO WIN A ROUND", basic_kills, 5 },
	{ "ONE FLAG", "one_flag", TRUE, "CAPTURES TO WIN A ROUND", basic_counts, 1 },
};
#define BASIC_GAMES 15
/* (TIME LIMIT's minutes, 0 no limit; BOT SKILL's names, mpbots.skill's) */
static short const basic_time_limits[] = { 0, 1, 2, 3, 4, 5, 8, 10, 15, 20, 25, 30, 45, 60 };
static char const *const basic_skills[] = { "easy", "normal", "heroic", "legendary" };

/* Halo 3: ODST (halo3odst_mode_active): offline, its own rows on the main screen, CAMPAIGN and FIREFIGHT, in place of
the custom games'. The campaign's levels that play here, in the game's order (c100, the drop, and c200, the epilogue,
are cinematics alone: left out), and the ten Firefight arenas - eight levels' own, two on sc130 and two on h100, each
started at its insertion point (NONE: the level's first Firefight start, where the level has one arena. The two-arena
levels' are named: their scripts' survival_mode_a and _b, by the insertion point each wakes - sc130's 4 and 5, h100's
7 and 8 -, in maps\info's order; the level's first Firefight start is sc130's Alpha Site's and h100's Crater
(Night)'s). Names as the files' maps\info give them. A
row shows only when its level's file is in the player's ODST files */
static struct
{
	char const *file;
	char const *title;
} const basic_odst_levels[] =
{
	{ "h100", "Mombasa Streets" }, { "sc100", "Tayari Plaza" }, { "sc110", "Uplift Reserve" },
	{ "sc120", "Kizingo Blvd." }, { "sc130", "ONI Alpha Site" }, { "sc140", "NMPD HQ" },
	{ "sc150", "Kikowani Stn." }, { "l200", "Data Hive" }, { "l300", "Coastal Highway" },
};
static struct
{
	char const *file;
	char const *title;
	short insertion;
} const basic_odst_arenas[] =
{
	{ "sc100", "Crater", NONE }, { "sc110", "Lost Platoon", NONE }, { "sc120", "Rally Point", NONE },
	{ "sc130", "Security Zone", 4 }, { "sc130", "Alpha Site", 5 }, { "sc140", "Windward", NONE },
	{ "l200", "Chasm Ten", NONE }, { "l300", "Last Exit", NONE }, { "h100", "Crater (Night)", 7 },
	{ "h100", "Rally (Night)", 8 },
};
/* Halo 3's campaign on MCC's files (whose maps have no mainmenu.map, so no front end of Halo 3's own: its CAMPAIGN
row is this one's), the missions in the game's order, as the 360's SELECT MISSION names them (005_intro, Arrival, and
130_epilogue are cinematics alone: left out). A row shows only when its mission's file is in the player's files; each
is started as HALO_H3_START_MISSION and Halo 3's own front end start one, levels\solo\<file>\<file> */
static struct
{
	char const *file;
	char const *title;
} const basic_h3_levels[] =
{
	{ "010_jungle", "Sierra 117" }, { "020_base", "Crow's Nest" }, { "030_outskirts", "Tsavo Highway" },
	{ "040_voi", "The Storm" }, { "050_floodvoi", "Floodgate" }, { "070_waste", "The Ark" },
	{ "100_citadel", "The Covenant" }, { "110_hc", "Cortana" }, { "120_halo", "Halo" },
};
enum
{
	BASIC_ODST_LEVELS = sizeof(basic_odst_levels) / sizeof(basic_odst_levels[0]),
	BASIC_ODST_ARENAS = sizeof(basic_odst_arenas) / sizeof(basic_odst_arenas[0]),
	BASIC_H3_LEVELS = sizeof(basic_h3_levels) / sizeof(basic_h3_levels[0]),
	/* (either game's campaign rows: the room for them) */
	BASIC_CAMPAIGN_ROOM = BASIC_ODST_LEVELS > BASIC_H3_LEVELS ? BASIC_ODST_LEVELS : BASIC_H3_LEVELS,
};

/* a game of the game list (ONLINE GAMES' row) */
struct basic_online
{
	char invite[80];
	char name[40];
	char map[48];
	short players, maximum;
	/* (people and bots apart, where its host's listing says its bots) */
	short bots;
	boolean closed;
	/* (it has a password: joined once the password line's opens its invite) */
	boolean locked;
	/* (its files' tag, "MCC" or "360": joined with this copy's own files,
	whichever they are - the join's own check says when they can't be) */
	char files[8];
};

struct basic_map
{
	char file[32];
	char title[100];         /* UTF-8, at most 32 characters of the file's */
	char description[400];   /* UTF-8, at most 128 */
	char refused[160];       /* (a console's picker) why it cannot be started, in the port's words; none: it can */
	/* (port) an MCC Workshop map's: its row in basic_workshop, + 1 (0: none) */
	short workshop;
};

/* (port) the installed Workshop maps the game can play, listed after the others (maps_read) */
static struct workshop_map_entry basic_workshop[BASIC_WORKSHOP_MOST];

static struct
{
	boolean looked, without_menu_map;
	/* (the map list opened by FORGE: the map picked starts Halo 3's Forge of it) */
	boolean forge_pick;
	boolean maps_read;
	boolean on;               /* shown this frame: this engine's main menu up, the front end wanted */
	short screen;
	short focus[NUMBER_OF_BASIC_SCREENS];
	short game, map;
	/* the options: each game's score to win (0: not chosen yet, its default) */
	long score[BASIC_GAMES];
	short time_limit;
	boolean no_friendly_fire;
	struct basic_map maps[BASIC_MAXIMUM_MAPS];
	short map_count;
	struct h3_net_listed listed[BASIC_LISTED_GAMES];
	long listed_count;
	struct basic_online online[BASIC_ONLINE_GAMES];
	long online_count;
	unsigned long online_at;
	boolean held[NUMBER_OF_BASIC_INPUTS];
	unsigned long next_repeat[NUMBER_OF_BASIC_INPUTS];
	boolean pushed[NUMBER_OF_BASIC_INPUTS];
	unsigned long shown_at;
	char note[BASIC_NOTE];
	unsigned long note_at;
	/* (a note that stays until the next press: why a join failed) */
	boolean note_stays;
	/* ONLINE GAMES: a locked row's password being typed; a join asked for, until its lobby opens; the lobby opened by
	an invite's join, and whether its host's game was reached - ONLINE GAMES again with the reason when it is not */
	struct h3_net_password password;
	unsigned long online_join_asked;
	boolean online_lobby, online_reached;
	/* (the lobby's game a match's - joined by the Guide for MATCHMAKING's search -: headed MATCHMAKING LOBBY, and
	MATCHMAKING again if it is gone) */
	boolean matched;
	/* DIRECT IP: the address being typed (wiped as it is entered); whether its host was being looked for last frame;
	the lobby opened by its join - DIRECT IP again when its game is not reached */
	struct h3_net_password address;
	boolean direct_looking, direct_lobby;
	/* a refused join's reason, shown over the screen until A or B reads it */
	boolean dialog_on;
	char dialog[400];
	/* (the dialog's title: NULL for a refused join's, JOIN_FAILED_TITLE) */
	char const *dialog_title;
	/* (PROFILE: the profile colours, read once from the files' globals; the name being typed) */
	boolean colors_read;
	unsigned long colors[BASIC_COLORS];
	short color_count;
	boolean naming;
	char name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH];
	short name_at;
	boolean keys_held[40];
	/* (ODST's, or Halo 3's on MCC's files: which levels' files are here, read once; the rows shown, as indices of the
	tables above - basic_odst_levels, or basic_h3_levels -) */
	boolean odst_read;
	boolean odst_here[BASIC_CAMPAIGN_ROOM];
	short odst_levels[BASIC_CAMPAIGN_ROOM], odst_level_count;
	short odst_arenas[BASIC_ODST_ARENAS], odst_arena_count;
	/* (THEATER: the films listed - recent first, then the saved, each newest first -, the lobby's film by its folder
	and file, NONE none) */
	struct h3_film_entry films[BASIC_FILMS];
	short film_count, film_chosen, film_chosen_folder;
	char film_chosen_file[256];
} basic;

/* (Chupathingy's own front end: its screens' presses and drawing, h3_front_screens.inc; its background,
h3_front_scene.inc) */
static boolean front_accept(void);
static boolean front_back(void);
static boolean front_move(short input, short rows);
static short front_row_count(void);
static short front_main_rows(short *rows);
static int front_draw(boolean scene);
static void h3fs_camera_update(unsigned long now);
static boolean h3fs_stills_draw(float left, float right, unsigned long now);
static void h3fs_sounds_keep(void);
static void h3fs_sound(short which);
static void h3fs_returned(void);
static float h3fs_fade_now(void);
static void h3fs_remember_played(void);
static boolean front_quit_asked(void);
static void front_quit_answer(boolean quit);
static void front_tab_step(short delta);
static boolean front_maps_for_forge(void);
static boolean front_campaign_here(void);
static boolean front_lobby_kept_campaign(void);
/* (a press on Chupathingy's own front end: the screen, the focus, the dialogs and the note before it; the press, and
whether it changed a value sideways) */
struct front_press
{
	short screen, focus, input;
	boolean dialog, quit, side;
	unsigned long note_at;
};
static void front_press_sound(struct front_press const *before);
/* (h3_menu_basic_choice_open) a question of the game's own over the screen (h2_workshop_join.c's): its title, message
and up to three answers, one focused; its answer kept for the asker - NONE until there is one, the answer's row, or
count for B */
static struct
{
	boolean open;
	short count;
	short focus;
	short answer;
	char title[64];
	char message[256];
	char words[3][24];
} basic_choice = { FALSE, 0, 0, NONE, "", "", { "", "", "" } };

/* the mouse (h3_menu_pointer.h): what each frame drew that can be pointed at - a row of the screen's list (its index,
the screen's focus as the d-pad moves it), an answer of the question, the dialog, the prompts' A and B. A hover
focuses the row as the d-pad would, a click presses A on it (on a setting's arrows, left or right), a right click B,
the wheel up and down; the presses are read as the pad's, below */
enum
{
	_basic_target_row,
	_basic_target_answer,
	_basic_target_dialog,
	_basic_target_accept,
	_basic_target_back,
};

static struct h3_pointer basic_pointer;

/* ---------- private code: the maps */

static long utf8_put(char *out, long at, long size, unsigned long c)
{
	if (c < 0x80 && at + 1 < size)
		out[at++] = (char)c;
	else if (c >= 0x80 && c < 0x800 && at + 2 < size)
	{
		out[at++] = (char)(0xC0 | (c >> 6));
		out[at++] = (char)(0x80 | (c & 0x3F));
	}
	else if (c >= 0x800 && at + 3 < size)
	{
		out[at++] = (char)(0xE0 | (c >> 12));
		out[at++] = (char)(0x80 | ((c >> 6) & 0x3F));
		out[at++] = (char)(0x80 | (c & 0x3F));
	}
	return at;
}

/* big-endian UTF-16 (at most `most` characters, to its zero) as UTF-8 */
static void utf8_of_be16(unsigned char const *in, long most, char *out, long size)
{
	long k, at = 0;

	for (k = 0; k < most; k++)
	{
		unsigned long c = ((unsigned long)in[2 * k] << 8) | in[2 * k + 1];

		if (!c)
			break;
		/* (a line break in a description: a space) */
		at = utf8_put(out, at, size, c == '\r' || c == '\n' ? ' ' : c);
	}
	out[at] = 0;
}

static void utf8_of_wide(wchar_t const *in, long most, char *out, long size)
{
	long k, at = 0;

	for (k = 0; k < most && in[k]; k++)
		at = utf8_put(out, at, size, (unsigned long)in[k] & 0xFFFF);
	out[at] = 0;
}

/* a map of the info folder (suffix ".mapinfo"), or of the maps folder itself (".map": a copy of the files without
their info folder): listed if its .map is one of Halo 3's multiplayer levels here. Its .mapinfo (the same file on the
Xbox 360's disc and in MCC: big-endian, 'levl' at 0x30) names it in English at 0x44, 32 characters, and describes it
at 0x344, 128; without one, the name the game shows for it */
static void map_found(char const *file_name, char const *suffix)
{
	size_t length = strlen(file_name), suffix_length = strlen(suffix);
	struct basic_map *map;
	char path[300];
	unsigned char data[0x444];
	FILE *file;

	if (length <= suffix_length || length - suffix_length >= sizeof(map->file) ||
		_stricmp(file_name + length - suffix_length, suffix) || basic.map_count >= BASIC_MAXIMUM_MAPS)
	{
		return;
	}
	map = &basic.maps[basic.map_count];
	memset(map, 0, sizeof(*map));
	memcpy(map->file, file_name, length - suffix_length);
	if (!halo2_mode_multiplayer_map(map->file))
		return;
	/* (a custom map: its own name and description, from its package - never a stock map's of its file's name) */
	if (halo2_mode_custom_map_text(map->file, map->title, (long)sizeof(map->title), map->description,
		(long)sizeof(map->description)))
	{
		basic.map_count++;
		return;
	}
	snprintf(map->title, sizeof(map->title), "%s", map->file);
	{
		/* (MCC's three newer levels' files hold "$..." placeholders, not names: the names MCC shows; and the
		names of the Xbox 360's and MCC's multiplayer maps, for files with no info folder) */
		static char const *const named[][2] =
		{
			{ "s3d_edge", "Edge" }, { "s3d_turf", "Icebox" }, { "s3d_waterfall", "Waterfall" },
			{ "armory", "Rat's Nest" }, { "bunkerworld", "Standoff" }, { "chill", "Narrows" },
			{ "chillout", "Cold Storage" }, { "construct", "Construct" }, { "cyberdyne", "The Pit" },
			{ "deadlock", "High Ground" }, { "descent", "Assembly" }, { "docks", "Longshore" },
			{ "fortress", "Citadel" }, { "ghosttown", "Ghost Town" }, { "guardian", "Guardian" },
			{ "isolation", "Isolation" }, { "lockout", "Blackout" }, { "midship", "Heretic" },
			{ "riverworld", "Valhalla" }, { "salvation", "Epitaph" }, { "sandbox", "Sandbox" },
			{ "shrine", "Sandtrap" }, { "sidewinder", "Avalanche" }, { "snowbound", "Snowbound" },
			{ "spacecamp", "Orbital" }, { "warehouse", "Foundry" }, { "zanzibar", "Last Resort" }
		};
		short n;

		for (n = 0; n < (short)NUMBEROF(named); n++)
			if (!_stricmp(named[n][0], map->file))
				snprintf(map->title, sizeof(map->title), "%s", named[n][1]);
	}
	snprintf(path, sizeof(path), "%sinfo\\%s.mapinfo", H3_MAPS_FOLDER, map->file);
	if ((file = fopen(path, "rb")) != NULL)
	{
		if (fread(data, 1, sizeof(data), file) == sizeof(data) && !memcmp(data + 0x30, "levl", 4))
		{
			/* (a name left as its "$..." placeholder, as some of MCC's files have it: the file's name, no description) */
			if ((data[0x44] || data[0x45]) && !(data[0x44] == 0 && data[0x45] == '$'))
			{
				utf8_of_be16(data + 0x44, 0x20, map->title, sizeof(map->title));
				utf8_of_be16(data + 0x344, 0x80, map->description, sizeof(map->description));
			}
		}
		fclose(file);
	}
	basic.map_count++;
}

/* (the folder's .map files once the info folder has named the stock maps) a custom map's, which no info file names:
listed by its own name, its package's (halo2_mode_custom_map_text) */
static void custom_map_found(char const *file_name, char const *suffix)
{
	size_t length = strlen(file_name), suffix_length = strlen(suffix);
	char file[32];
	short k;

	if (length <= suffix_length || length - suffix_length >= sizeof(file))
		return;
	memcpy(file, file_name, length - suffix_length);
	file[length - suffix_length] = 0;
	if (!halo2_mode_map_custom(file))
		return;
	for (k = 0; k < basic.map_count; k++)
	{
		if (!_stricmp(basic.maps[k].file, file))
			return;
	}
	map_found(file_name, suffix);
}

static int map_compare(void const *a, void const *b)
{
	return _stricmp(((struct basic_map const *)a)->title, ((struct basic_map const *)b)->title);
}

/* each file of a folder of Halo 3's files (folder: its game path, ending in a separator) with suffix, map_found */
static void maps_list(char const *folder, char const *suffix, void (*found)(char const *file_name, char const *suffix))
{
#ifdef _WIN32
	/* (the port's FindFirstFileA takes the game's path and finds its folder itself, xbox_files.c: never a host path;
	its handle closed with CloseHandle, the XDK's FindClose) */
	char pattern[300];
	WIN32_FIND_DATAA data;
	HANDLE find;

	snprintf(pattern, sizeof(pattern), "%s*%s", folder, suffix);
	if ((find = FindFirstFileA(pattern, &data)) != INVALID_HANDLE_VALUE)
	{
		do
			found(data.cFileName, suffix);
		while (FindNextFileA(find, &data));
		CloseHandle(find);
	}
#else
	char host[1024];
	DIR *directory;
	struct dirent *entry;

	platform_translate_path(folder, host, sizeof(host));
	directory = opendir(host);
	while (directory && (entry = readdir(directory)) != NULL)
		found(entry->d_name, suffix);
	if (directory)
		closedir(directory);
#endif
}

/* whether the Halo 3 files' folder has a folder of that name (info, fonts, images) */
static boolean maps_folder_has(char const *name)
{
	char path[300];

#ifdef _WIN32
	{
		/* (any file in it, through the port's FindFirstFileA as maps_list's) */
		WIN32_FIND_DATAA data;
		HANDLE find;

		snprintf(path, sizeof(path), "%s%s\\*", H3_MAPS_FOLDER, name);
		if ((find = FindFirstFileA(path, &data)) == INVALID_HANDLE_VALUE)
			return FALSE;
		CloseHandle(find);
		return TRUE;
	}
#else
	snprintf(path, sizeof(path), "%s%s", H3_MAPS_FOLDER, name);
	{
		char host[1024];
		DIR *directory;

		platform_translate_path(path, host, sizeof(host));
		if ((directory = opendir(host)) == NULL)
			return FALSE;
		closedir(directory);
		return TRUE;
	}
#endif
}

static short map_of_file(char const *name);

/* a UTF-8 text into out, cut at a whole character */
static void utf8_copy(char *out, size_t size, char const *text)
{
	size_t length = strlen(text);

	if (length >= size)
	{
		length = size - 1;
		while (length > 0 && ((unsigned char)text[length] & 0xC0) == 0x80)
			length--;
	}
	memcpy(out, text, length);
	out[length] = 0;
}

/* (port) the Workshop's maps after the others, in their list's order (halo2_mode_workshop_maps: the ones the game
can't play and their authors' opted out left out) */
static void workshop_maps_add(void)
{
	int count = halo2_mode_workshop_maps(3, basic_workshop, BASIC_WORKSHOP_MOST), k;

	for (k = 0; k < count && basic.map_count < BASIC_MAXIMUM_MAPS; k++)
	{
		struct basic_map *map = &basic.maps[basic.map_count];
		struct workshop_map_entry const *entry = &basic_workshop[k];

		if (strlen(entry->level) >= sizeof(map->file))
			continue;
		memset(map, 0, sizeof(*map));
		snprintf(map->file, sizeof(map->file), "%s", entry->level);
		utf8_copy(map->title, sizeof(map->title), entry->name[0] ? entry->name : entry->stem);
		utf8_copy(map->description, sizeof(map->description), entry->description);
		map->workshop = (short)(k + 1);
		basic.map_count++;
	}
}

static void maps_read(void)
{
	boolean named_by_files = FALSE;
	short k;

	if (basic.maps_read)
		return;
	basic.maps_read = TRUE;
	basic.map_count = 0;
	maps_list(H3_MAPS_FOLDER "info\\", ".mapinfo", map_found);
	/* (files copied without their info folder: the maps themselves, by their names) */
	if (!basic.map_count)
	{
		named_by_files = TRUE;
		maps_list(H3_MAPS_FOLDER, ".map", map_found);
		platform_log("h3 menu: the Halo 3 files have no maps\\info%s%s: the maps listed by their files%s",
			maps_folder_has("fonts") ? "" : ", no fonts", maps_folder_has("images") ? "" : ", no images",
			maps_folder_has("fonts") && maps_folder_has("images") ? "" :
			" (without fonts, this engine's font; without images, no map pictures)");
	}
	else
		maps_list(H3_MAPS_FOLDER, ".map", custom_map_found);
#if BASIC_GAME_PICKER
	/* (the port's word on each level, and the levels sent to it whose map is not in the files: listed, not started) */
	for (k = 0; k < basic.map_count; k++)
	{
		if (!console_level_refused(3, basic.maps[k].file, basic.maps[k].refused, sizeof(basic.maps[k].refused)))
			basic.maps[k].refused[0] = 0;
	}
#ifdef HALO_CONSOLE_LEVELS_CLOSED
	/* (and the levels the console's build keeps closed and unlisted: off the list) */
	{
		short kept = 0;

		for (k = 0; k < basic.map_count; k++)
		{
			if (console_level_closed(3, basic.maps[k].file, 0, NULL, 0) == 2)
			{
				platform_log("h3 menu: basic: %s left off the map list (closed in this build)", basic.maps[k].file);
				continue;
			}
			if (kept != k)
				basic.maps[kept] = basic.maps[k];
			kept++;
		}
		basic.map_count = kept;
	}
#endif
	for (k = 0; basic.map_count < BASIC_MAXIMUM_MAPS; k++)
	{
		struct basic_map *map = &basic.maps[basic.map_count];

		memset(map, 0, sizeof(*map));
		if (!console_level_without_map(3, k, map->file, sizeof(map->file), map->title, sizeof(map->title)))
			break;
		if (map_of_file(map->file) != NONE)
			continue;
#ifdef HALO_CONSOLE_LEVELS_CLOSED
		if (console_level_closed(3, map->file, 0, NULL, 0) == 2)
			continue;
#endif
		if (!console_level_refused(3, map->file, map->refused, sizeof(map->refused)))
			continue;
		basic.map_count++;
	}
#endif
	qsort(basic.maps, (size_t)basic.map_count, sizeof(basic.maps[0]), map_compare);
	workshop_maps_add();
	/* (the lobby's first map: Valhalla where it is there, as a new lobby's on the Xbox 360 is its own first; never one
	that cannot be started) */
	basic.map = NONE;
	for (k = 0; k < basic.map_count; k++)
	{
		if (basic.maps[k].refused[0])
			continue;
		if (basic.map == NONE || !strcmp(basic.maps[k].file, "riverworld"))
			basic.map = k;
	}
	platform_log("h3 menu: the basic front end: %d multiplayer maps named by %s", (int)basic.map_count,
		named_by_files ? "their files" : "maps\\info");
}

/* the campaign's levels in this mode: ODST's, else Halo 3's - their count, and a level's file and title */
static short campaign_levels(void)
{
	return halo3odst_mode_active() ? BASIC_ODST_LEVELS : BASIC_H3_LEVELS;
}

static char const *campaign_file(short k)
{
	return halo3odst_mode_active() ? basic_odst_levels[k].file : basic_h3_levels[k].file;
}

static char const *campaign_title(short k)
{
	return halo3odst_mode_active() ? basic_odst_levels[k].title : basic_h3_levels[k].title;
}

/* a file of the folder: which of the campaign's levels it is */
static void odst_found(char const *file_name, char const *suffix)
{
	size_t length = strlen(file_name), suffix_length = strlen(suffix);
	short k;

	if (length <= suffix_length || _stricmp(file_name + length - suffix_length, suffix))
		return;
	for (k = 0; k < campaign_levels(); k++)
	{
		if (strlen(campaign_file(k)) == length - suffix_length && !_strnicmp(campaign_file(k), file_name, length - suffix_length))
			basic.odst_here[k] = TRUE;
	}
}

static boolean odst_level_here(char const *file)
{
	short k;

	for (k = 0; k < campaign_levels(); k++)
	{
		if (!strcmp(campaign_file(k), file))
			return basic.odst_here[k];
	}
	return FALSE;
}

/* the campaign's rows (ODST's, or Halo 3's) and ODST's Firefight rows: those whose levels are in the files */
static void odst_read(void)
{
	short k;

	if (basic.odst_read)
		return;
	basic.odst_read = TRUE;
	memset(basic.odst_here, 0, sizeof(basic.odst_here));
	maps_list(H3_MAPS_FOLDER, ".map", odst_found);
	basic.odst_level_count = basic.odst_arena_count = 0;
	for (k = 0; k < campaign_levels(); k++)
		if (basic.odst_here[k])
			basic.odst_levels[basic.odst_level_count++] = k;
	if (!halo3odst_mode_active())
	{
		platform_log("h3 menu: basic: Halo 3: %d campaign missions in the files", (int)basic.odst_level_count);
		return;
	}
	for (k = 0; k < BASIC_ODST_ARENAS; k++)
		if (odst_level_here(basic_odst_arenas[k].file))
			basic.odst_arenas[basic.odst_arena_count++] = k;
	platform_log("h3 menu: basic: Halo 3: ODST: %d campaign levels, %d Firefight arenas in the files", (int)basic.odst_level_count,
		(int)basic.odst_arena_count);
}

/* (ODST) a level started from the menu: the campaign's from its start, or a Firefight arena (h3_survival.c), on Normal */
static void odst_start(char const *file, boolean firefight, short insertion, char const *title)
{
	char level[128];

	/* (Halo 3's missions are its levels\solo\ ones, as its own front end starts them) */
	if (halo3odst_mode_active())
		snprintf(level, sizeof(level), "levels\\atlas\\%s\\%s", file, file);
	else
		snprintf(level, sizeof(level), "levels\\solo\\%s\\%s", file, file);
	h3_survival_pick(firefight, insertion);
	/* (the campaign: a local player for the first controller and each one joined on CAMPAIGN's screen - split screen
	co-op, h3_coop.c -; Firefight one, as before) */
	if (firefight)
		h3_coop_solo_start();
	else
		h3_coop_lobby_start();
	platform_log("h3 menu: basic: %s %s: %s (%s)", halo3odst_mode_active() ? "ODST" : "Halo 3", firefight ? "FIREFIGHT" : "CAMPAIGN",
		level, title);
	main_set_difficulty(_game_difficulty_level_normal);
	main_set_map_name(level);
}

static short map_of_file(char const *name)
{
	char const *file = name ? strrchr(name, '\\') : NULL;
	short k;

	for (k = 0; name && k < basic.map_count; k++)
	{
		if (!_stricmp(basic.maps[k].file, file ? file + 1 : name))
			return k;
	}
	return NONE;
}

/* (a co-op game's) whether a campaign level's map is in this machine's Halo 3 files */
static boolean basic_campaign_map_here(char const *file)
{
	char path[160];
	FILE *map;

	snprintf(path, sizeof(path), H3_MAPS_FOLDER "%s.map", file);
	map = fopen(path, "rb");
	if (map)
		fclose(map);
	return map != NULL;
}

/* ---------- public code: a map's name and picture for this engine's lobby (browser_screen.c)

After a game started outside Halo 3's front end (a split screen game this engine's lobby made) the lobby's card
named the map by its file, "CYBERDYNE", on a plain card. Its name is the menus' (maps\info's, else the names
above) and its picture the one Halo 3's loading screen and pause show, maps\images\m_<file>.blf (a JPEG in its
"mapi" chunk: size at 0x40, data at 0x44), read once a map */

#if defined(HALO_GAME_BROWSER)
unsigned char *posix_ui_image_decode(const unsigned char *data, int size, int *width, int *height);
unsigned char *posix_ui_image_decode_up_to(const unsigned char *data, int size, int largest, int *width, int *height);
void posix_ui_image_free(unsigned char *pixels);
char const *h3_maps_directory_of(char const *name);
#endif

char const *h3_menu_basic_map_title(char const *file)
{
	short k;

	if (!halo3_mode_active() || !file || !file[0])
		return NULL;
	maps_read();
	k = map_of_file(file);
	return k != NONE ? basic.maps[k].title : NULL;
}

unsigned char const *h3_menu_basic_map_picture(char const *file, int *width, int *height, int *serial)
{
#if defined(HALO_GAME_BROWSER)
	static struct
	{
		char file[32];
		unsigned char *pixels;
		int width, height, serial;
	} picture;
	static int serials;

	*width = *height = *serial = 0;
	if (!halo3_mode_active() || !file || !file[0] || strlen(file) >= sizeof(picture.file) || map_of_file(file) == NONE)
		return NULL;
	if (_stricmp(picture.file, file))
	{
		char path[512];
		unsigned char header[0x44], *data = NULL;
		unsigned long size;
		FILE *in;

		if (picture.pixels)
			posix_ui_image_free(picture.pixels);
		memset(&picture, 0, sizeof(picture));
		snprintf(picture.file, sizeof(picture.file), "%s", file);
		snprintf(path, sizeof(path), "%simages\\m_%s.blf", h3_maps_directory_of(file), file);
		/* (port: a Workshop map's, its item's own picture) */
		if (basic.maps[map_of_file(file)].workshop)
		{
			picture.pixels = workshop_map_list_picture(&basic_workshop[basic.maps[map_of_file(file)].workshop - 1], 1024,
				posix_ui_image_decode_up_to, &picture.width, &picture.height);
		}
		else if ((in = fopen(path, "rb")) != NULL)
		{
			if (fread(header, 1, sizeof(header), in) == sizeof(header) && !memcmp(header + 0x30, "mapi", 4) &&
				(size = ((unsigned long)header[0x40] << 24) | ((unsigned long)header[0x41] << 16) |
				((unsigned long)header[0x42] << 8) | header[0x43]) > 0 && size < (4UL << 20) &&
				(data = malloc(size)) != NULL && fread(data, 1, size, in) == size)
			{
				picture.pixels = posix_ui_image_decode(data, (int)size, &picture.width, &picture.height);
			}
			fclose(in);
		}
		/* (this engine's free halts on NULL: none read without the file) */
		if (data)
			free(data);
		if (picture.pixels && (picture.width <= 0 || picture.height <= 0 || picture.width > 2048 || picture.height > 2048))
		{
			posix_ui_image_free(picture.pixels);
			picture.pixels = NULL;
		}
		/* (a serial of its own for each picture read, ui_overlay_picture's) */
		picture.serial = 0x48330000 + (++serials & 0xFFFF);
		platform_log("h3 menu: the lobby's picture of %s: %dx%d%s", file, picture.width, picture.height,
			picture.pixels ? "" : " (none)");
	}
	if (!picture.pixels)
		return NULL;
	*width = picture.width;
	*height = picture.height;
	*serial = picture.serial;
	return picture.pixels;
#else
	(void)file;
	*width = *height = *serial = 0;
	return NULL;
#endif
}

/* ---------- private code: the game list */

/* whether this build lists the game list's games */
static boolean online_offered(void)
{
#if defined(HALO_GAME_BROWSER)
	return TRUE;
#else
	return FALSE;
#endif
}

/* while ONLINE GAMES is up the hosts' public listings are followed, as this engine's own game list follows them
(browser.h): a game with a password is heard there alone - the list never has it - and listed locked */
static void online_follow(boolean on)
{
#if defined(HALO_GAME_BROWSER)
	static boolean following;

	if (following != on)
	{
		following = on;
		browser_follow_listings(on);
	}
#else
	(void)on;
#endif
}

/* ONLINE GAMES' rows, each second: the game list's games this copy plays as its own title - Halo 3's -, as Halo 2
mode's front end lists Halo 2's */
static void online_fill(void)
{
#if defined(HALO_GAME_BROWSER)
	static struct browser_game games[BROWSER_MAXIMUM_GAMES];
	unsigned long now = system_milliseconds();
	int count, k;

	if (basic.online_at && now - basic.online_at < 1000)
		return;
	basic.online_at = now | 1;
	basic.online_count = 0;
	count = browser_get_games(games, BROWSER_MAXIMUM_GAMES);
	for (k = 0; k < count && basic.online_count < BASIC_ONLINE_GAMES; k++)
	{
		struct basic_online *row = &basic.online[basic.online_count];
		short map;
		long c;

		if ((games[k].version & TITLES_CLOSED_VERSION) || !browser_game_shown(&games[k]) ||
			!halo2_mode_multiplayer_map(games[k].map))
			continue;
		memset(row, 0, sizeof(*row));
		snprintf(row->invite, sizeof(row->invite), "%s", games[k].invite);
		for (c = 0; c < (long)sizeof(row->name) - 1 && c < BROWSER_NAME_LENGTH && games[k].name[c]; c++)
			row->name[c] = games[k].name[c] >= 32 && games[k].name[c] < 127 ? (char)games[k].name[c] : '?';
		map = map_of_file(games[k].map);
		snprintf(row->map, sizeof(row->map), "%s", map != NONE ? basic.maps[map].title : games[k].map);
		/* (its people and its bots apart. A host's public listing says its bots among its players; the game list
		counts people alone - a server waiting with its bots is "0" there - and its roster names the bots too) */
		row->bots = (short)(games[k].bots > 0 && games[k].bots <= games[k].players ? games[k].bots : 0);
		row->players = (short)(games[k].players - row->bots);
		if (!row->bots && games[k].roster_count > games[k].players)
			row->bots = (short)(games[k].roster_count - games[k].players);
		row->maximum = games[k].maximum_players;
		row->closed = games[k].joins_locked;
		row->locked = games[k].locked;
		snprintf(row->files, sizeof(row->files), "%s", browser_files_tag(games[k].files) ? browser_files_tag(games[k].files) : "");
		basic.online_count++;
	}
#else
	basic.online_count = 0;
#endif
}

/* ---------- private code: the lobby */

static void lobby_game(struct h3_net_game *out)
{
	memset(out, 0, sizeof(*out));
	if (basic.map >= 0 && basic.map < basic.map_count)
		snprintf(out->map, sizeof(out->map), "levels\\multi\\%s\\%s", basic.maps[basic.map].file, basic.maps[basic.map].file);
	snprintf(out->variant, sizeof(out->variant), "%s", basic_games[basic.game].variant);
	out->teams = basic_games[basic.game].teams;
	out->score_to_win = basic.score[basic.game] ? basic.score[basic.game] : basic_games[basic.game].score;
	out->time_limit = basic.time_limit;
	out->no_friendly_fire = basic.no_friendly_fire;
}

static short skill_index(void)
{
	char const *skill = config_string("mpbots.skill");
	short k;

	for (k = 0; skill && k < (short)NUMBEROF(basic_skills); k++)
		if (!strcmp(skill, basic_skills[k]))
			return k;
	return 1;
}

/* a lobby row's value one choice on (delta 1) or back (-1), the host's; TRUE if the row has values */
static boolean option_change(short row, short delta)
{
	struct h3_net_game game;
	short k, count;

	switch (row)
	{
	case _basic_lobby_game:
		basic.game = (short)((basic.game + delta + BASIC_GAMES) % BASIC_GAMES);
		break;
	case _basic_lobby_score:
	{
		long const *scores = basic_games[basic.game].scores;
		long now = basic.score[basic.game] ? basic.score[basic.game] : basic_games[basic.game].score;

		for (count = 0; count < BASIC_SCORES && scores[count]; count++)
			;
		for (k = 0; k < count && scores[k] != now; k++)
			;
		k = (short)(k >= count ? 0 : (k + delta + count) % count);
		basic.score[basic.game] = scores[k];
		break;
	}
	case _basic_lobby_time_limit:
		count = (short)NUMBEROF(basic_time_limits);
		for (k = 0; k < count && basic_time_limits[k] != basic.time_limit; k++)
			;
		k = (short)(k >= count ? 0 : (k + delta + count) % count);
		basic.time_limit = basic_time_limits[k];
		break;
	case _basic_lobby_friendly_fire:
		basic.no_friendly_fire = (boolean)!basic.no_friendly_fire;
		break;
	case _basic_lobby_bots:
	{
		/* (from none to the most the build lets join: MPBOTS_WANTED_MOST, a handheld's fewer) */
#ifdef MPBOTS_WANTED_MOST
		long const most = MPBOTS_WANTED_MOST;
#else
		long const most = MPBOTS_MAXIMUM;
#endif
		long bots = (mpbots_wanted_count() + delta + most + 1) % (most + 1);
		char text[8];

		snprintf(text, sizeof(text), "%ld", bots);
		platform_log("h3 menu: basic: bots %ld (%s)", bots, config_write_string("mpbots.count", text) ? "written" : "not written");
		break;
	}
	case _basic_lobby_bot_skill:
		k = (short)((skill_index() + delta + (short)NUMBEROF(basic_skills)) % (short)NUMBEROF(basic_skills));
		platform_log("h3 menu: basic: bot skill %s (%s)", basic_skills[k], config_write_string("mpbots.skill", basic_skills[k]) ?
			"written" : "not written");
		break;
	default:
		return FALSE;
	}
	lobby_game(&game);
	h3_net_set_game(&game);
	platform_log("h3 menu: basic: %s, score to win %ld, time limit %d, friendly fire %s", game.variant, game.score_to_win,
		(int)game.time_limit, game.no_friendly_fire ? "off" : "on");
	return TRUE;
}

#define BASIC_NO_NETWORK_ONLINE "Hosting an online game needs a network connection."
#define BASIC_NO_NETWORK_LOCAL "No network: a local game, for this machine's players and bots."
#define BASIC_NETWORK_LOST "The network connection was lost."
#define BASIC_NO_NETWORK_TITLE "No network"

/* this front end's own dialog (not a refused join's): over the screen until A or B reads it */
static void dialog_show(char const *title, char const *text)
{
	snprintf(basic.dialog, sizeof(basic.dialog), "%s", text);
	basic.dialog_title = title;
	basic.dialog_on = TRUE;
	platform_log("h3 menu: basic: dialog (%s): %s", title, text);
}

static void note(char const *text)
{
	snprintf(basic.note, sizeof(basic.note), "%s", text);
	basic.note_at = system_milliseconds();
	basic.note_stays = FALSE;
}

/* (a join's failure: read at the player's pace, shown until the next press) */
static void note_stay(char const *text)
{
	note(text);
	basic.note_stays = TRUE;
}

/* ONLINE GAMES: a row's game joined by its invite - the row's own, or the one its password opened */
static void online_join(short row, char const *invite)
{
	struct basic_online const *game = &basic.online[row];

	/* (joined by its invite, as one picked in another title's list: the lobby opens once the join has begun) */
	platform_log("h3 menu: basic: joining the listed game \"%s\"", game->name);
	if (!halo2_mode_join_invite(invite, 0))
		note_stay("That game could not be joined.");
	else
	{
		note("Joining the game...");
		basic.online_join_asked = system_milliseconds() | 1;
	}
}

/* ---------- private code: the profile */

boolean menus_campaign_profile_ensure(void);
char const *h3_maps_directory_of(char const *name);

/* the profile that plays: the one in use, else the one last used or the only one (player_models.c); with make, one made
when there is none (as Halo 2's EDIT PROFILE and the full front end make one) */
static long profile_now(boolean make)
{
	long index = player_models_first_profile();

	if (index == NONE && make && menus_campaign_profile_ensure())
		index = player_models_first_profile();
	return index;
}

static void profile_name_of(long index, char *name, size_t size)
{
	struct player_profile profile;
	size_t k;

	name[0] = 0;
	if (index == NONE || !player_profile_get(index, &profile))
		return;
	for (k = 0; k + 1 < size && k < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH && profile.player_name[k]; k++)
		name[k] = profile.player_name[k] >= 0x20 && profile.player_name[k] < 0x7F ? (char)profile.player_name[k] : '?';
	name[k] = 0;
}

void halo2_mode_profile_remember(void);

/* the profile made player 1's, the one that plays (its name, controls and look), and remembered for the next start */
static void profile_use(long index)
{
	struct player_profile profile;
	char name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH];

	if (index == NONE || !player_profile_get(index, &profile))
		return;
	player_ui_set_active_player_profile(0, index, &profile);
	halo2_mode_profile_remember();
	profile_name_of(index, name, sizeof(name));
	platform_log("h3 menu: basic: profile %ld (\"%s\") plays", index, name);
}

/* PROFILE's first row: the next or the last of the profiles here */
static void profile_step(short delta)
{
	long indices[BASIC_PROFILES], now = profile_now(FALSE);
	word count = BASIC_PROFILES;
	short k;

	player_profiles_enumerate_available_to_local_player_index(0, &count, indices, FALSE);
	if (!count)
	{
		profile_use(profile_now(TRUE));
		return;
	}
	for (k = 0; k < (short)count && indices[k] != now; k++)
		;
	k = (short)(k >= (short)count ? 0 : (k + delta + (short)count) % (short)count);
	profile_use(indices[k]);
}

/* NEW PROFILE: one made with the first unused untitled name ("New001", else "Player 1": h2_port_stubs.c), and played */
static void profile_new(void)
{
	long halo2_mode_profile_new(void);
	long index = halo2_mode_profile_new();

	if (index == NONE)
	{
		note("A new profile could not be made.");
		return;
	}
	platform_log("h3 menu: basic: a new profile %ld made", index);
	profile_use(index);
	note("Profile made. Name it below.");
}

/* the profile colours: the files' globals' (MCC's matg, its block at 0x470 - the Xbox 360's at 0x188, where the full front
end reads them from its mainmenu.map -: 30 of 0xC, red, green and blue, Steel first), from the first multiplayer map that
opens; none: the new profile's colour alone */
static void colors_read(void)
{
	short k;

	if (basic.colors_read)
		return;
	basic.colors_read = TRUE;
	basic.color_count = 0;
	for (k = 0; k < basic.map_count && !basic.color_count; k++)
	{
		char why[160];
		struct h3_cache *cache = h3_cache_open(h3_maps_directory_of(basic.maps[k].file), basic.maps[k].file, why, sizeof(why));
		long tag, count = 0, i;
		struct h3_cache_tag t;
		unsigned long elements = 0;

		if (!cache)
			continue;
		tag = h3_cache_find_tag(cache, 'matg', NULL);
		if (tag != NONE && h3_cache_tag_get(cache, tag, &t) && t.address && h3_cache_block(cache, t.address + 0x470, 0xC, &count, &elements) &&
			count > 0 && count <= BASIC_COLORS)
		{
			for (i = 0; i < count; i++)
			{
				unsigned long rgb = 0;
				int c;

				for (c = 0; c < 3; c++)
				{
					float v = h3_cache_readf(cache, elements + 0xC * (unsigned long)i + 4 * (unsigned long)c);

					rgb = (rgb << 8) | (unsigned long)(255.0f * (v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v) + 0.5f);
				}
				basic.colors[basic.color_count++] = rgb;
			}
		}
		h3_cache_close(cache);
		platform_log("h3 menu: basic: %d profile colours from %s's globals", (int)basic.color_count, basic.maps[k].file);
		break;
	}
	if (!basic.color_count)
	{
		struct h3_appearance a;

		h3_appearance_default(&a);
		basic.colors[basic.color_count++] = ((unsigned long)a.colors[0][0] << 16) | ((unsigned long)a.colors[0][1] << 8) | a.colors[0][2];
	}
}

/* the profile colour nearest an armour colour */
static short color_nearest(uint8_t const rgb[3])
{
	short best = 0, k;
	long best_distance = -1;

	for (k = 0; k < basic.color_count; k++)
	{
		long dr = (long)((basic.colors[k] >> 16) & 0xFF) - rgb[0], dg = (long)((basic.colors[k] >> 8) & 0xFF) - rgb[1],
			db = (long)(basic.colors[k] & 0xFF) - rgb[2];
		long distance = dr * dr + dg * dg + db * db;

		if (best_distance < 0 || distance < best_distance)
		{
			best = k;
			best_distance = distance;
		}
	}
	return best;
}

/* the armour's choices: each part's permutations of the multiplayer bipeds' own models (objects\characters\masterchief\
mp_masterchief\mp_masterchief, objects\characters\elite\mp_elite\mp_elite: the render model's regions at 0xC, 0x10 each - the
name's string id first, the permutations at 4, 0x18 each, a name's string id first), from the first multiplayer map that
opens, "base" first. "realtime" and "ui" are not armour, nor a name a profile can't keep (h3_appearance_valid: lower case
letters, digits and "_") */
enum { BASIC_ARMOR_CHOICES = 128, BASIC_ARMOR_NAME = 16 };
static struct
{
	boolean read;
	short count[H3_APPEARANCE_MODELS][H3_APPEARANCE_PARTS];
	char names[H3_APPEARANCE_MODELS][H3_APPEARANCE_PARTS][BASIC_ARMOR_CHOICES][BASIC_ARMOR_NAME];
} basic_armor;

static void armor_read(void)
{
	static char const *const models[H3_APPEARANCE_MODELS] =
	{
		"objects\\characters\\masterchief\\mp_masterchief\\mp_masterchief", "objects\\characters\\elite\\mp_elite\\mp_elite",
	};
	short k, m, p;

	if (basic_armor.read)
		return;
	basic_armor.read = TRUE;
	for (m = 0; m < H3_APPEARANCE_MODELS; m++)
		for (p = 0; p < H3_APPEARANCE_PARTS; p++)
		{
			snprintf(basic_armor.names[m][p][0], BASIC_ARMOR_NAME, "base");
			basic_armor.count[m][p] = 1;
		}
	for (k = 0; k < basic.map_count; k++)
	{
		char why[160];
		struct h3_cache *cache = h3_cache_open(h3_maps_directory_of(basic.maps[k].file), basic.maps[k].file, why, sizeof(why));
		boolean found = FALSE;

		if (!cache)
			continue;
		for (m = 0; m < H3_APPEARANCE_MODELS; m++)
		{
			long tag = h3_cache_find_tag(cache, 'mode', models[m]), region_count = 0, r;
			struct h3_cache_tag t;
			unsigned long regions = 0;

			if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address || !h3_cache_block(cache, t.address + 0xC, 0x10, &region_count, &regions))
				continue;
			found = TRUE;
			for (r = 0; r < region_count && r < 64; r++)
			{
				char const *region = h3_cache_string(cache, h3_cache_read32(cache, regions + 0x10 * (unsigned long)r));
				long permutation_count = 0, j;
				unsigned long permutations = 0;

				p = !region ? NONE : !strcmp(region, "helmet") || !strcmp(region, "head") ? 0 : !strcmp(region, "leftshoulder") ? 1 :
					!strcmp(region, "rightshoulder") ? 2 : !strcmp(region, "chest") ? 3 : NONE;
				if (p == NONE || !h3_cache_block(cache, regions + 0x10 * (unsigned long)r + 4, 0x18, &permutation_count, &permutations))
					continue;
				for (j = 0; j < permutation_count && basic_armor.count[m][p] < BASIC_ARMOR_CHOICES; j++)
				{
					char const *name = h3_cache_string(cache, h3_cache_read32(cache, permutations + 0x18 * (unsigned long)j));

					if (!name || !name[0] || strlen(name) >= BASIC_ARMOR_NAME || strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789_") != strlen(name) ||
						!strcmp(name, "base") || !strcmp(name, "realtime") || !strcmp(name, "ui"))
						continue;
					snprintf(basic_armor.names[m][p][basic_armor.count[m][p]++], BASIC_ARMOR_NAME, "%s", name);
				}
			}
		}
		h3_cache_close(cache);
		if (found)
		{
			platform_log("h3 menu: armour choices from %s: Spartan %d %d %d %d, Elite %d %d %d %d", basic.maps[k].file,
				(int)basic_armor.count[0][0], (int)basic_armor.count[0][1], (int)basic_armor.count[0][2], (int)basic_armor.count[0][3],
				(int)basic_armor.count[1][0], (int)basic_armor.count[1][1], (int)basic_armor.count[1][2], (int)basic_armor.count[1][3]);
			break;
		}
	}
}

/* an armour piece's name as a row shows it ("mark_v" Mark V, "base" Standard), "(Locked)" after one the player may not wear */
static void armor_value(struct h3_appearance const *a, short part, char *out, size_t size)
{
	char const *name = a->armor[part][0] ? a->armor[part] : "base";
	size_t k = 0, n = 0;
	boolean start = TRUE;

	if (!strcmp(name, "base"))
	{
		snprintf(out, size, "Standard");
		return;
	}
	for (k = 0; name[k] && n + 1 < size; k++)
	{
		char c = name[k] == '_' ? ' ' : name[k];

		out[n++] = start && c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
		start = c == ' ';
	}
	out[n] = 0;
	if (!h3_armor_open(a->model, part, name, h3_armor_proofs_local(0)) && n + 10 < size)
		snprintf(out + n, size - n, " (Locked)");
}

/* a part's armour one choice on (delta 1) or back (-1), past those the player may not wear */
static void armor_change(struct h3_appearance *a, short part, short delta)
{
	short m = a->model ? 1 : 0, count, now, k, step;
	unsigned proofs = h3_armor_proofs_local(0);

	armor_read();
	count = basic_armor.count[m][part];
	for (now = 0; now < count && strcmp(basic_armor.names[m][part][now], a->armor[part][0] ? a->armor[part] : "base"); now++)
		;
	if (now >= count)
		now = 0;
	for (step = 1; step <= count; step++)
	{
		struct h3_appearance tried = *a;

		k = (short)((now + delta * step + count * step) % count);
		snprintf(tried.armor[part], sizeof(tried.armor[part]), "%s", basic_armor.names[m][part][k]);
		/* (one the player may wear, and the profile can keep) */
		if (h3_armor_open(a->model, part, basic_armor.names[m][part][k], proofs) && h3_appearance_valid(&tried))
		{
			*a = tried;
			return;
		}
	}
}

/* a look row's value one choice on (delta 1) or back (-1), kept with the profile (one made if there is none) */
static void look_change(short row, short delta)
{
	long index;
	struct h3_appearance a;
	short k;

	/* (SCREEN BRIGHTNESS: Halo 3's own setting, kept with its other settings - h3_menu.c) */
	if (row == _basic_profile_brightness)
	{
		platform_log("h3 menu: basic: screen brightness %d", h3_menu_brightness_step(delta));
		return;
	}
	index = profile_now(TRUE);
	if (index == NONE)
	{
		note("No profile could be made.");
		return;
	}
	colors_read();
	h3_appearance_profile_get(index, &a);
	switch (row)
	{
	case _basic_profile_model:
		a.model = (uint8_t)!a.model;
		/* (the other species' armour has other pieces: its standard ones) */
		for (k = 0; k < H3_APPEARANCE_PARTS; k++)
			snprintf(a.armor[k], sizeof(a.armor[k]), "base");
		break;
	case _basic_profile_helmet:
	case _basic_profile_left:
	case _basic_profile_right:
	case _basic_profile_chest:
		armor_change(&a, (short)(row - _basic_profile_helmet), delta);
		break;
	case _basic_profile_primary:
	case _basic_profile_secondary:
	case _basic_profile_detail:
		k = (short)(row - _basic_profile_primary);
		{
			short chosen = (short)((color_nearest(a.colors[k]) + delta + basic.color_count) % basic.color_count);
			unsigned long rgb = basic.colors[chosen];

			a.colors[k][0] = (uint8_t)(rgb >> 16);
			a.colors[k][1] = (uint8_t)(rgb >> 8);
			a.colors[k][2] = (uint8_t)rgb;
		}
		break;
	case _basic_profile_emblem:
		a.emblem[0] = (uint8_t)((a.emblem[0] % BASIC_EMBLEM_ICONS + delta + BASIC_EMBLEM_ICONS) % BASIC_EMBLEM_ICONS);
		break;
	case _basic_profile_emblem_background:
		a.emblem[1] = (uint8_t)((a.emblem[1] % BASIC_EMBLEM_BACKGROUNDS + delta + BASIC_EMBLEM_BACKGROUNDS) % BASIC_EMBLEM_BACKGROUNDS);
		break;
	default:
		return;
	}
	platform_log("h3 menu: basic: profile %ld's look: %s %s %s %s %s %02X%02X%02X %02X%02X%02X %02X%02X%02X, emblem %d on %d (%s)", index,
		a.model ? "elite" : "spartan", a.armor[0], a.armor[1], a.armor[2], a.armor[3], a.colors[0][0], a.colors[0][1], a.colors[0][2],
		a.colors[1][0], a.colors[1][1], a.colors[1][2], a.colors[2][0], a.colors[2][1], a.colors[2][2], (int)a.emblem[0], (int)a.emblem[1],
		h3_appearance_profile_set(index, &a) ? "kept" : "not kept");
}

/* NAME: the profile's own name (the one Halo 3 plays under, as the full front end's roster shows it), typed - the
keyboard's letters, or up and down on the letter, left and right along the name -, kept with A */
static char const basic_name_letters[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

static void name_begin(void)
{
	long index = profile_now(TRUE);

	if (index == NONE)
	{
		note("No profile could be made.");
		return;
	}
	profile_name_of(index, basic.name, sizeof(basic.name));
	basic.name_at = (short)strlen(basic.name);
	if (basic.name_at >= MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1)
		basic.name_at = MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 2;
	basic.naming = TRUE;
	memset(basic.keys_held, TRUE, sizeof(basic.keys_held));
}

static void name_letter(short delta)
{
	long length = (long)strlen(basic.name), count = (long)sizeof(basic_name_letters) - 1, k;
	char const *found;

	while (length <= basic.name_at)
		basic.name[length++] = ' ', basic.name[length] = 0;
	found = strchr(basic_name_letters, basic.name[basic.name_at]);
	k = found ? (long)(found - basic_name_letters) : 0;
	basic.name[basic.name_at] = basic_name_letters[(k + delta + count) % count];
}

static void name_move(short delta)
{
	short at = (short)(basic.name_at + delta);

	if (at < 0 || at >= MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1)
		return;
	if (at > (short)strlen(basic.name))
		return;
	basic.name_at = at;
}

static void name_type(char c)
{
	long length = (long)strlen(basic.name);

	if (c == '\b')
	{
		if (basic.name_at > 0)
		{
			memmove(basic.name + basic.name_at - 1, basic.name + basic.name_at, (size_t)(length - basic.name_at + 1));
			basic.name_at--;
		}
		return;
	}
	if (length >= MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1)
		return;
	memmove(basic.name + basic.name_at + 1, basic.name + basic.name_at, (size_t)(length - basic.name_at + 1));
	basic.name[basic.name_at] = c;
	if (basic.name_at < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 2)
		basic.name_at++;
}

static void name_end(boolean keep)
{
	long index = profile_now(FALSE), length = (long)strlen(basic.name), k;
	struct player_profile profile;

	basic.naming = FALSE;
	while (length > 0 && basic.name[length - 1] == ' ')
		basic.name[--length] = 0;
	if (!keep)
		return;
	if (!length || index == NONE || !player_profile_get(index, &profile))
	{
		note("The name was not changed.");
		return;
	}
	for (k = 0; k < length && k < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1; k++)
		profile.player_name[k] = (wchar_t)(unsigned char)basic.name[k];
	profile.player_name[k] = 0;
	/* (Halo 3's own name in the store of each game's profile, which Halo 3's Delta card shows - kept first: the profile's
	save that follows moves its folder to the new name, carrying the store with it, mcc_progress.c) */
	title_profile_set(index, TITLE_PROFILE_HALO3, "name", basic.name);
	player_profile_save(index, &profile);
	player_ui_set_active_player_profile(0, index, &profile);
	platform_log("h3 menu: basic: profile %ld named \"%s\"", index, basic.name);
}

/* (while NAME is typed) the keyboard's letters, digits, space and backspace, each once as it goes down */
static void name_keys(void)
{
	static struct { short key; char lower, upper; } const keys[] =
	{
		{ _key_a, 'a', 'A' }, { _key_b, 'b', 'B' }, { _key_c, 'c', 'C' }, { _key_d, 'd', 'D' }, { _key_e, 'e', 'E' }, { _key_f, 'f', 'F' },
		{ _key_g, 'g', 'G' }, { _key_h, 'h', 'H' }, { _key_i, 'i', 'I' }, { _key_j, 'j', 'J' }, { _key_k, 'k', 'K' }, { _key_l, 'l', 'L' },
		{ _key_m, 'm', 'M' }, { _key_n, 'n', 'N' }, { _key_o, 'o', 'O' }, { _key_p, 'p', 'P' }, { _key_q, 'q', 'Q' }, { _key_r, 'r', 'R' },
		{ _key_s, 's', 'S' }, { _key_t, 't', 'T' }, { _key_u, 'u', 'U' }, { _key_v, 'v', 'V' }, { _key_w, 'w', 'W' }, { _key_x, 'x', 'X' },
		{ _key_y, 'y', 'Y' }, { _key_z, 'z', 'Z' }, { _key_0, '0', '0' }, { _key_1, '1', '1' }, { _key_2, '2', '2' }, { _key_3, '3', '3' },
		{ _key_4, '4', '4' }, { _key_5, '5', '5' }, { _key_6, '6', '6' }, { _key_7, '7', '7' }, { _key_8, '8', '8' }, { _key_9, '9', '9' },
		{ _key_space, ' ', ' ' }, { _key_backspace, '\b', '\b' }, { _key_dash, '-', '_' },
	};
	boolean shift = input_key_is_down(_key_left_shift) || input_key_is_down(_key_right_shift);
	short k;

	for (k = 0; k < (short)NUMBEROF(keys) && k < (short)NUMBEROF(basic.keys_held); k++)
	{
		boolean down = input_key_is_down(keys[k].key);

		if (down && !basic.keys_held[k])
			name_type(shift ? keys[k].upper : keys[k].lower);
		basic.keys_held[k] = down;
	}
}

/* FORGE's map picked: Halo 3's Forge of it (forge.c: the map's own palette, budget and screens), as the Xbox 360
front end's START FORGE starts it. Forge (game.forge) is turned on for this run; config.toml is not changed */
short forge_map_count(void);
char const *forge_map_path(short map_index);
boolean forge_game_start(short map_index, char const *variant_file, char *why, int why_size);
int config_boolean(char const *name);
int config_set(char const *name, char const *value);

static boolean forge_start(char const *file)
{
	char level[96], why[160];
	short map_index;

	snprintf(level, sizeof(level), "levels\\multi\\%s\\%s", file, file);
	for (map_index = 0; map_index < forge_map_count(); map_index++)
	{
		char const *path = forge_map_path(map_index);

		if (!path || _stricmp(path, level))
			continue;
		if (!config_boolean("game.forge") && config_set("game.forge", "true"))
			platform_log("h3 menu: basic: FORGE: Forge turned on for this run (game.forge)");
		why[0] = 0;
		if (forge_game_start(map_index, NULL, why, sizeof(why)))
		{
			platform_log("h3 menu: basic: FORGE: %s started as Halo 3's Forge", level);
			return TRUE;
		}
		platform_log("h3 menu: basic: FORGE: %s did not start (%s)", level, why[0] ? why : "no reason given");
		return FALSE;
	}
	platform_log("h3 menu: basic: FORGE: %s is not a map Forge knows", level);
	return FALSE;
}

/* ---------- private code: the Theater's films (h3_film.h) */

/* the films listed again, the lobby's film found in the new list */
static void films_list(void)
{
	short k;

	basic.film_count = (short)h3_film_list(basic.films, BASIC_FILMS);
	basic.film_chosen = NONE;
	for (k = 0; k < basic.film_count && basic.film_chosen_file[0]; k++)
		if (basic.films[k].folder == basic.film_chosen_folder && !strcmp(basic.films[k].file, basic.film_chosen_file))
			basic.film_chosen = k;
	if (basic.film_chosen == NONE)
		basic.film_chosen_file[0] = 0;
	platform_log("h3 menu: basic: theater: %d films listed", (int)basic.film_count);
}

static struct h3_film_entry const *film_chosen(void)
{
	return basic.film_chosen >= 0 && basic.film_chosen < basic.film_count ? &basic.films[basic.film_chosen] : NULL;
}

/* whether a recent film is kept with the saved films too (a saved film of its file's name) */
static boolean film_saved(struct h3_film_entry const *film)
{
	short k;

	if (film->folder != H3_FILM_RECENT)
		return TRUE;
	for (k = 0; k < basic.film_count; k++)
		if (basic.films[k].folder == H3_FILM_SAVED && !strcmp(basic.films[k].file, film->file))
			return TRUE;
	return FALSE;
}

/* a film's name (its chdr's, else its file's), map (the files' own name for it), game type (Halo 3's engine's), the
folder it is in, its date and length */
static void film_name(struct h3_film_entry const *film, char *out, long size)
{
	utf8_of_wide(film->name, (long)(sizeof(film->name) / sizeof(film->name[0])), out, size);
	if (!out[0])
		snprintf(out, (size_t)size, "%s", film->file);
}

static char const *film_map(struct h3_film_entry const *film)
{
	short map = map_of_file(film->map);

	return map != NONE ? basic.maps[map].title : film->map;
}

static char const *film_game(struct h3_film_entry const *film)
{
	static char const *const engines[] = { "", "CAPTURE THE FLAG", "SLAYER", "ODDBALL", "KING OF THE HILL", "FORGE", "VIP",
		"JUGGERNAUT", "TERRITORIES", "ASSAULT", "INFECTION" };

	return film->engine > 0 && film->engine < (long)(sizeof(engines) / sizeof(engines[0])) ? engines[film->engine] : "CUSTOM GAME";
}

static char const *film_kind(struct h3_film_entry const *film)
{
	return film->folder == H3_FILM_RECENT ? "RECENT" : film->clip ? "CLIP" : "SAVED";
}

static void film_when(struct h3_film_entry const *film, char *out, long size)
{
	time_t when = (time_t)film->date;
	struct tm *local = film->date > 0 ? localtime(&when) : NULL;
	long seconds = film->seconds > 0 ? film->seconds : 0;
	char length[24];

	snprintf(length, sizeof(length), "%ld:%02ld", seconds / 60, seconds % 60);
	if (local)
		snprintf(out, (size_t)size, "%d/%d/%d %d:%02d %s  -  %s", local->tm_mon + 1, local->tm_mday, local->tm_year + 1900,
			local->tm_hour % 12 ? local->tm_hour % 12 : 12, local->tm_min, local->tm_hour < 12 ? "AM" : "PM", length);
	else
		snprintf(out, (size_t)size, "%s", length);
}

/* (why a film can't be played here: none where it can) */
static char const *film_unplayable(struct h3_film_entry const *film)
{
	return film->playable ? NULL : h3_film_unplayable_reason(film);
}

static void screen_open(short screen)
{
	basic.screen = screen;
	if (screen == _basic_screen_maps)
		basic.focus[screen] = (short)(basic.map != NONE ? basic.map : 0);
	else if (screen == _basic_screen_lobby)
		basic.focus[screen] = h3_net_mode() == H3_NET_JOINED ? 0 : _basic_lobby_start;
	else if (screen == _basic_screen_browser)
		basic.focus[screen] = 0;
	/* (MATCHMAKING: on START MATCHMAKING, as the 360's lobby opens) */
	else if (screen == _basic_screen_matchmaking)
		basic.focus[screen] = _basic_match_start;
	/* (THEATER: its films listed, on START FILM with a film that plays chosen, else on FILM; SELECT FILM on the lobby's
	film, else the newest) */
	else if (screen == _basic_screen_theater)
	{
		films_list();
		basic.focus[screen] = film_chosen() && film_chosen()->playable ? _basic_theater_start : _basic_theater_film;
	}
	else if (screen == _basic_screen_films)
	{
		films_list();
		basic.focus[screen] = basic.film_chosen != NONE ? basic.film_chosen : 0;
	}
	else if (screen == _basic_screen_profile)
	{
		basic.naming = FALSE;
		colors_read();
		/* (no profile yet: one made, which this screen edits) */
		if (profile_now(TRUE) == NONE)
			note("No profile could be made.");
	}
}

/* this engine's controls page (menu_controls.c), where the build has it: Halo 3's keys and layout */
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_CONTROLS)
#define BASIC_CONTROLS_PAGE 1
boolean menu_controls_open(int game, int device, boolean mouse_settings);
boolean menu_controls_up(void);
#else
#define BASIC_CONTROLS_PAGE 0
#endif

/* FRIENDS: the list and the card's actions, read each frame either is up (h3_social.c) */
static struct
{
	struct h3_social_row rows[H3_SOCIAL_ROWS];
	int count;
	struct h3_social_row clan_rows[H3_SOCIAL_ROWS];
	int clan_count;
	short actions[H3_SOCIAL_ACTIONS];
	int action_count;
	/* (the card's screen came from: FRIENDS or the clan's) */
	short card_from;
} basic_social;

static void basic_social_read(void)
{
	basic_social.count = h3_social_rows(basic_social.rows, H3_SOCIAL_ROWS);
	basic_social.clan_count = h3_social_clan_rows(basic_social.clan_rows, H3_SOCIAL_ROWS);
	basic_social.action_count = h3_social_actions(basic_social.actions, H3_SOCIAL_ACTIONS);
}

/* the main screen's rows: ONLINE GAMES only where it is offered, CONTROLS where the build has it, PROFILE last */
static short main_rows(short *rows)
{
	short count = 0;

	/* (ODST plays offline: its campaign and Firefight, no custom games) */
	if (halo3odst_mode_active())
	{
		rows[count++] = _basic_main_campaign;
		rows[count++] = _basic_main_firefight;
	}
	else
	{
#if !defined(HALO_VITA)
		/* (Halo 3's campaign, first as on the 360's main menu, where its missions' files are here; not on the Vita, whose
		Halo 3 plays its multiplayer levels alone) */
		odst_read();
		if (basic.odst_level_count)
			rows[count++] = _basic_main_campaign;
#endif
#if defined(HALO_GUIDE)
		/* (then MATCHMAKING, as the 360's main menu lists it before CUSTOM GAMES) */
		rows[count++] = _basic_main_matchmaking;
#endif
		rows[count++] = _basic_main_host;
		rows[count++] = _basic_main_find;
		if (online_offered())
		{
			rows[count++] = _basic_main_online;
			rows[count++] = _basic_main_host_online;
			rows[count++] = _basic_main_direct;
		}
		/* (Forge: a map picked, then Halo 3's Forge of it - forge.c, its palette and screens the map's own) */
#if !defined(HALO_VITA)
		/* (not on the Vita: its Halo 3 plays custom games alone) */
		if (basic.map_count > 0 && !(getenv("HALO_H3_MENU_FORGE") && !atoi(getenv("HALO_H3_MENU_FORGE"))))
			rows[count++] = _basic_main_forge;
#endif
		/* (after the custom games, as the 360's main menu lists THEATER after them) */
		rows[count++] = _basic_main_theater;
	}
#if defined(HALO_GAME_BROWSER)
	/* (Delta's friends, the 360's Y) */
	rows[count++] = _basic_main_friends;
#endif
#if BASIC_CONTROLS_PAGE
	rows[count++] = _basic_main_controls;
#endif
#if BASIC_GAME_PICKER
	if (!halo3odst_mode_active())
		rows[count++] = _basic_main_console_campaign;
#endif
	rows[count++] = _basic_main_profile;
	return count;
}

/* (a console's picker) why the main screen's CAMPAIGN is not opened: the port's words */
static char const *campaign_refused(void)
{
#if BASIC_GAME_PICKER
	return console_campaign_missing_words();
#else
	return "";
#endif
}

/* the main screen's row at a place */
static short main_row(short place)
{
	short rows[NUMBER_OF_BASIC_MAIN_ROWS], count = main_rows(rows);

	return place >= 0 && place < count ? rows[place] : NONE;
}

static short row_count(void)
{
	if (h3_front_ours() && front_row_count() != NONE)
		return front_row_count();
	switch (basic.screen)
	{
	case _basic_screen_main:
	{
		short rows[NUMBER_OF_BASIC_MAIN_ROWS];

		return main_rows(rows);
	}
	case _basic_screen_profile: return NUMBER_OF_BASIC_PROFILE_ROWS;
	case _basic_screen_lobby: return h3_net_mode() == H3_NET_JOINED ? 0 : NUMBER_OF_BASIC_LOBBY_ROWS;
	case _basic_screen_maps: return basic.map_count;
	case _basic_screen_browser: return (short)basic.listed_count;
	case _basic_screen_online: return (short)basic.online_count;
	case _basic_screen_campaign: return basic.odst_level_count;
	case _basic_screen_firefight: return basic.odst_arena_count;
	case _basic_screen_matchmaking: return NUMBER_OF_BASIC_MATCH_ROWS;
	case _basic_screen_playlists: return h3_match_playlist_count();
	case _basic_screen_direct: return (short)(1 + h3_net_saved_count());
	case _basic_screen_friends: return (short)basic_social.count;
	case _basic_screen_player: return (short)basic_social.action_count;
	case _basic_screen_clan: return (short)basic_social.clan_count;
	case _basic_screen_theater: return NUMBER_OF_BASIC_THEATER_ROWS;
	case _basic_screen_films: return basic.film_count;
	}
	return 0;
}

static void basic_accept(void)
{
	short focus = basic.focus[basic.screen];
	struct h3_net_game game;
	boolean network;

	if (h3_front_ours() && front_accept())
		return;
	switch (basic.screen)
	{
	case _basic_screen_main:
		focus = main_row(focus);
		if (focus == _basic_main_campaign || focus == _basic_main_firefight)
		{
			platform_log("h3 menu: basic: %s", focus == _basic_main_campaign ? "CAMPAIGN" : "FIREFIGHT");
			screen_open(focus == _basic_main_campaign ? _basic_screen_campaign : _basic_screen_firefight);
			break;
		}
		if (focus == _basic_main_matchmaking)
		{
			platform_log("h3 menu: basic: MATCHMAKING");
			h3_match_open();
			screen_open(_basic_screen_matchmaking);
			break;
		}
		if (focus == _basic_main_profile)
		{
			platform_log("h3 menu: basic: PROFILE");
			screen_open(_basic_screen_profile);
			break;
		}
		if (focus == _basic_main_friends)
		{
			h3_social_screen(1);
			basic_social_read();
			platform_log("h3 menu: basic: FRIENDS (%d rows)", basic_social.count);
			screen_open(_basic_screen_friends);
			break;
		}
		if (focus == _basic_main_theater)
		{
			platform_log("h3 menu: basic: THEATER");
			screen_open(_basic_screen_theater);
			break;
		}
#if BASIC_CONTROLS_PAGE
		if (focus == _basic_main_controls)
		{
			platform_log("h3 menu: basic: CONTROLS: the controls page, Halo 3's (%s)",
				menu_controls_open(3, -1, FALSE) ? "opened" : "not available");
			break;
		}
#endif
		if (focus == _basic_main_console_campaign)
		{
			note(campaign_refused());
			break;
		}
		if (focus == _basic_main_host || focus == _basic_main_host_online)
		{
			if (basic.map == NONE)
			{
				/* (none that can be started: the first one's reason, where the port gave one) */
				note(basic.map_count && basic.maps[0].refused[0] ? basic.maps[0].refused : "No Halo 3 multiplayer maps were found.");
				break;
			}
			/* (no network but loopback: HOST ONLINE GAME needs one, said in the dialog; HOST GAME is a local lobby, as
			Halo 3's custom games lobby is played offline, for this machine's players and bots. As a System Link lobby
			its own client found the network down and the lobby ended at once, with nothing said) */
			network = h3_net_network_available();
			if (focus == _basic_main_host_online && !network)
			{
				dialog_show(BASIC_NO_NETWORK_TITLE, BASIC_NO_NETWORK_ONLINE);
				platform_log("h3 menu: basic: HOST ONLINE GAME: no network");
				break;
			}
			lobby_game(&game);
			/* (HOST ONLINE GAME: hosted for the internet and announced on the game list) */
			if (!h3_net_host(focus == _basic_main_host_online ? H3_NET_LISTED : network ? H3_NET_SYSTEM_LINK : H3_NET_LOCAL, &game))
			{
				note("The game could not be hosted.");
				break;
			}
			platform_log("h3 menu: basic: %s: %s on %s%s", focus == _basic_main_host_online ? "HOST ONLINE GAME" : "HOST GAME",
				game.variant, game.map, network ? "" : " (no network: a local game)");
			screen_open(_basic_screen_lobby);
			if (!network)
				note_stay(BASIC_NO_NETWORK_LOCAL);
		}
		else if (focus == _basic_main_direct)
		{
			platform_log("h3 menu: basic: DIRECT IP");
			screen_open(_basic_screen_direct);
		}
		else if (focus == _basic_main_find)
		{
			h3_net_search(TRUE);
			platform_log("h3 menu: basic: FIND GAME");
			screen_open(_basic_screen_browser);
		}
		else if (focus == _basic_main_online)
		{
			basic.online_at = 0;
			platform_log("h3 menu: basic: ONLINE GAMES");
			screen_open(_basic_screen_online);
		}
		else if (focus == _basic_main_forge)
		{
			basic.forge_pick = TRUE;
			platform_log("h3 menu: basic: FORGE: the maps");
			screen_open(_basic_screen_maps);
		}
		break;
	case _basic_screen_profile:
		if (basic.naming)
			name_end(TRUE);
		else if (focus == _basic_profile_which)
			profile_step(1);
		else if (focus == _basic_profile_new)
			profile_new();
		else if (focus == _basic_profile_name)
			name_begin();
		else
			look_change(focus, 1);
		break;
	case _basic_screen_lobby:
		if (h3_net_mode() == H3_NET_JOINED || option_change(focus, 1))
			break;
		if (focus == _basic_lobby_map)
			screen_open(_basic_screen_maps);
		else if (focus == _basic_lobby_start)
		{
			lobby_game(&game);
			h3_net_set_game(&game);
			if (h3_net_start())
				platform_log("h3 menu: basic: START GAME: %s on %s", game.variant, game.map);
		}
		break;
	case _basic_screen_maps:
		if (focus >= 0 && focus < basic.map_count && basic.maps[focus].refused[0])
		{
			note(basic.maps[focus].refused);
			break;
		}
		if (basic.forge_pick)
		{
			if (focus >= 0 && focus < basic.map_count)
			{
				basic.map = focus;
				if (forge_start(basic.maps[focus].file))
					basic.forge_pick = FALSE, basic.screen = _basic_screen_main;
				else
					note("Forge could not start on this map.");
			}
			break;
		}
		if (focus >= 0 && focus < basic.map_count)
		{
			basic.map = focus;
			lobby_game(&game);
			h3_net_set_game(&game);
			platform_log("h3 menu: basic: map %s", basic.maps[basic.map].file);
		}
		basic.screen = _basic_screen_lobby;
		break;
	case _basic_screen_browser:
		if (focus < 0 || focus >= basic.listed_count)
			break;
		if (!basic.listed[focus].compatible || !basic.listed[focus].open)
		{
			note(basic.listed[focus].open ? "That game is another version's." : "That game is closed.");
			break;
		}
		if (map_of_file(basic.listed[focus].map) == NONE && !(basic.listed[focus].coop && basic_campaign_map_here(basic.listed[focus].map)))
		{
			note("That game's map isn't in your Halo 3 files.");
			break;
		}
		if (h3_net_join(focus))
		{
			platform_log("h3 menu: basic: joining \"%s\"", basic.listed[focus].leader);
			screen_open(_basic_screen_lobby);
		}
		break;
	case _basic_screen_matchmaking:
	{
		struct h3_match_view view;

		h3_match_view(&view);
		/* (NETWORK: where it can't search, the Guide where that is fixed; a guest's signs in to Delta) */
		if (focus == _basic_match_network)
		{
			if (!h3_match_help())
				note(view.state == _h3_match_ready ? "Signed in to Delta." : view.status);
			break;
		}
		/* (a search on: START MATCHMAKING's row stops it - the leader's) */
		if (view.state == _h3_match_searching || view.state == _h3_match_found)
		{
			if (focus == _basic_match_start && !h3_match_cancel())
				note("Your party leader stops the search.");
			break;
		}
		/* (it can't search: no playlist for these files, ONLINE GAMES - the server list -; else the Guide where that
		is fixed - internet play's setting, PARTY) */
		if (view.state != _h3_match_ready)
		{
			if (h3_match_server_list())
			{
				basic.online_at = 0;
				screen_open(_basic_screen_online);
			}
			else if (!h3_match_help())
				note(view.status);
			break;
		}
		if (focus == _basic_match_playlist)
		{
			screen_open(_basic_screen_playlists);
			basic.focus[_basic_screen_playlists] = view.chosen != NONE ? view.chosen : 0;
		}
		else if (!h3_match_start())
		{
			h3_match_view(&view);
			note(view.status);
		}
		break;
	}
	case _basic_screen_playlists:
		if (h3_match_choose(focus))
		{
			/* (back on PLAYLIST, as the 360's lobby after its picker) */
			screen_open(_basic_screen_matchmaking);
			basic.focus[_basic_screen_matchmaking] = _basic_match_playlist;
		}
		else
		{
			char name[H3_MATCH_NAME], line[H3_MATCH_LINE];

			h3_match_playlist(focus, name, sizeof(name), line, sizeof(line));
			note(line);
		}
		break;
	case _basic_screen_direct:
		/* (its host being looked for: nothing more to pick till it is found or given up) */
		if (h3_net_address_looking())
			break;
		/* (the address typed: joined - looked for, its lobby opened once found -, the typed text wiped) */
		if (basic.address.on)
		{
			boolean begun = h3_net_join_address(basic.address.text);

			h3_net_password_close(&basic.address);
			platform_log("h3 menu: basic: DIRECT IP: the typed address %s", begun ? "is looked for" : "is not joined");
			break;
		}
		if (focus == 0)
			h3_net_address_open(&basic.address);
		else if (focus - 1 < h3_net_saved_count())
			platform_log("h3 menu: basic: DIRECT IP: saved address %d %s", (int)focus, h3_net_join_saved((short)(focus - 1)) ?
				"is looked for" : "is not joined");
		break;
	case _basic_screen_friends:
	case _basic_screen_clan:
	{
		struct h3_social_row const *rows = basic.screen == _basic_screen_clan ? basic_social.clan_rows : basic_social.rows;
		int count = basic.screen == _basic_screen_clan ? basic_social.clan_count : basic_social.count;

		if (focus < 0 || focus >= count)
			break;
		if (rows[focus].flags & H3_SOCIAL_CLAN_ROW)
		{
			basic_social_read();
			platform_log("h3 menu: basic: CLAN (%d rows)", basic_social.clan_count);
			screen_open(_basic_screen_clan);
			basic.focus[_basic_screen_clan] = 0;
			break;
		}
		if (h3_social_card_open(&rows[focus]))
		{
			basic_social.card_from = basic.screen;
			basic_social.action_count = h3_social_actions(basic_social.actions, H3_SOCIAL_ACTIONS);
			screen_open(_basic_screen_player);
			basic.focus[_basic_screen_player] = 0;
		}
		break;
	}
	case _basic_screen_player:
		if (focus >= 0 && focus < basic_social.action_count)
			h3_social_act(basic_social.actions[focus]);
		break;
	case _basic_screen_theater:
	{
		struct h3_film_entry const *film = film_chosen();

		if (focus == _basic_theater_film)
			screen_open(_basic_screen_films);
		else if (focus == _basic_theater_start)
		{
			if (!film)
				note("Choose a film first.");
			else if (!film->playable)
				note(film_unplayable(film));
			else if (h3_film_theater_play(film))
				platform_log("h3 menu: basic: theater: START FILM: %s", film->file);
			else
				note("The film could not be started.");
		}
		/* (SAVE FILM: a recent film kept with the saved films - the 360's "film can be saved") */
		else if (!film || film_saved(film))
			note(film ? "The film is saved." : "Choose a film first.");
		else
		{
			struct h3_film_entry kept = *film;

			if (h3_film_save(&kept))
			{
				platform_log("h3 menu: basic: theater: film %s saved to the saved films", kept.file);
				films_list();
				note("The film was saved.");
			}
			else
				note("The film could not be saved.");
		}
		break;
	}
	case _basic_screen_films:
		if (focus >= 0 && focus < basic.film_count)
		{
			struct h3_film_entry const *film = &basic.films[focus];

			basic.film_chosen = focus;
			basic.film_chosen_folder = film->folder;
			snprintf(basic.film_chosen_file, sizeof(basic.film_chosen_file), "%s", film->file);
			platform_log("h3 menu: basic: theater: film %s/%s chosen (%s, %ld s%s%s)", film->folder == H3_FILM_RECENT ? "recent" : "saved",
				film->file, film->map, film->seconds, film->clip ? ", a clip" : "", film->playable ? "" : ", not playable here");
			basic.screen = _basic_screen_theater;
			basic.focus[_basic_screen_theater] = film->playable ? _basic_theater_start : _basic_theater_film;
		}
		break;
	case _basic_screen_campaign:
		if (focus >= 0 && focus < basic.odst_level_count)
			odst_start(campaign_file(basic.odst_levels[focus]), FALSE, NONE, campaign_title(basic.odst_levels[focus]));
		break;
	case _basic_screen_firefight:
		if (focus >= 0 && focus < basic.odst_arena_count)
		{
			short arena = basic.odst_arenas[focus];

			odst_start(basic_odst_arenas[arena].file, TRUE, basic_odst_arenas[arena].insertion, basic_odst_arenas[arena].title);
		}
		break;
	case _basic_screen_online:
		/* (the password typed: tried; it opens the game's invite, which joins it) */
		if (basic.password.on)
		{
			char code[80];
			short row;
			int opened;

			for (row = 0; row < basic.online_count && strcmp(basic.online[row].invite, basic.password.invite); row++)
				;
			opened = row < basic.online_count ? h3_net_password_try(&basic.password, code, sizeof(code)) : -1;
			if (opened > 0)
			{
				online_join(row, code);
				memset(code, 0, sizeof(code));
			}
			else if (opened < 0)
			{
				h3_net_password_close(&basic.password);
				note_stay("That game is no longer listed.");
			}
			break;
		}
		if (focus < 0 || focus >= basic.online_count)
			break;
		if (basic.online[focus].closed)
		{
			note("That game takes no new players now.");
			break;
		}
		/* (a game with a password: its line asks for it) */
		if (basic.online[focus].locked)
		{
			basic.note[0] = 0;
			h3_net_password_open(&basic.password, basic.online[focus].invite);
			platform_log("h3 menu: basic: the listed game \"%s\" has a password: asked for", basic.online[focus].name);
			break;
		}
		online_join(focus, basic.online[focus].invite);
		break;
	}
}

static void back(void)
{
	if (h3_front_ours() && front_back())
		return;
	switch (basic.screen)
	{
	case _basic_screen_main:
#if BASIC_GAME_PICKER
		/* (this engine's menus are another game's on a console that picks the game on its port's screen: that
		screen, the game started again on it) */
		platform_log("h3 menu: basic: B: the console's game picker");
		if (!launcher_restart_to_setup())
			note("The list of games could not be opened.");
		break;
#endif
		/* (Halo 3 mode's main menu, with no other behind it: B keeps it up, as Halo 2 mode's main menu does) */
		platform_log("h3 menu: basic: B on the main screen: it stays (it is the main menu)");
		break;
	case _basic_screen_lobby:
		h3_net_leave("B in the lobby");
		screen_open(_basic_screen_main);
		break;
	case _basic_screen_maps:
		basic.screen = basic.forge_pick ? _basic_screen_main : _basic_screen_lobby;
		basic.forge_pick = FALSE;
		break;
	case _basic_screen_browser:
		h3_net_search(FALSE);
		screen_open(_basic_screen_main);
		break;
	case _basic_screen_online:
		/* (the password line: left, the list stays) */
		if (basic.password.on)
		{
			h3_net_password_close(&basic.password);
			break;
		}
		basic.online_join_asked = 0;
		screen_open(_basic_screen_main);
		break;
	case _basic_screen_direct:
		/* (the address line: left; its host being looked for: given up; else the main screen) */
		if (basic.address.on)
			h3_net_password_close(&basic.address);
		else if (h3_net_address_looking())
			h3_net_address_cancel();
		else
			screen_open(_basic_screen_main);
		break;
	case _basic_screen_campaign:
	case _basic_screen_firefight:
	case _basic_screen_theater:
		screen_open(_basic_screen_main);
		break;
	case _basic_screen_friends:
		h3_social_screen(0);
		screen_open(_basic_screen_main);
		break;
	case _basic_screen_player:
		screen_open(basic_social.card_from == _basic_screen_clan ? _basic_screen_clan : _basic_screen_friends);
		break;
	case _basic_screen_clan:
		screen_open(_basic_screen_friends);
		break;
	case _basic_screen_films:
		basic.screen = _basic_screen_theater;
		break;
	/* (MATCHMAKING's B: the leader's search stopped, as the 360's searching screen's B; else the main screen - a party
	member's search, the leader's, goes on. SELECT PLAYLIST's: MATCHMAKING) */
	case _basic_screen_matchmaking:
		if (h3_match_cancel())
			break;
		screen_open(_basic_screen_main);
		break;
	case _basic_screen_playlists:
		screen_open(_basic_screen_matchmaking);
		basic.focus[_basic_screen_matchmaking] = _basic_match_playlist;
		break;
	case _basic_screen_profile:
		if (basic.naming)
			name_end(FALSE);
		else
		{
			/* (remembered again as the screen is left: a profile renamed here is in a new folder now) */
			halo2_mode_profile_remember();
			screen_open(_basic_screen_main);
		}
		break;
	}
}

/* ---------- private code: the buttons */

static boolean stick_toward(short input, short value, int sign)
{
	long along = sign * (long)value;

	basic.pushed[input] = along > BASIC_STICK_PUSH || (basic.pushed[input] && along > BASIC_STICK_LET_GO);
	return basic.pushed[input];
}

static boolean input_down(short input)
{
	struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
	static int scripted_player = -1;

	/* (tests: HALO_TEST_INPUT=bot:<seed>'s scripted pad plays the games, never the menus - as h3_menu.c) */
	if (scripted_player < 0)
		scripted_player = getenv("HALO_TEST_INPUT") && !strncmp(getenv("HALO_TEST_INPUT"), "bot", 3);
	if (scripted_player)
		pad = NULL;
	switch (input)
	{
	case _basic_up:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].y, 1) | (pad->buttons[_gamepad_binary_button_dpad_up] != 0))) ||
			input_key_is_down(_key_up_arrow);
	case _basic_down:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].y, -1) | (pad->buttons[_gamepad_binary_button_dpad_down] != 0))) ||
			input_key_is_down(_key_down_arrow);
	case _basic_left:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].x, -1) | (pad->buttons[_gamepad_binary_button_dpad_left] != 0))) ||
			input_key_is_down(_key_left_arrow);
	case _basic_right:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].x, 1) | (pad->buttons[_gamepad_binary_button_dpad_right] != 0))) ||
			input_key_is_down(_key_right_arrow);
	case _basic_accept:
		/* (a NAME, a password or an address being typed: Enter is the pad's Start there, given only once Enter has been
		let go of since the field opened - xinput_sdl.c typing_gamepad -, so the Enter that opened the field, still
		held, doesn't finish it when the key repeats) */
		if ((basic.screen == _basic_screen_profile && basic.naming) || basic.password.on || basic.address.on)
			return pad && (pad->buttons[_gamepad_analog_button_a] || pad->buttons[_gamepad_binary_button_start]);
		return (pad && pad->buttons[_gamepad_analog_button_a]) || input_key_is_down(_key_return);
	case _basic_back:
		return (pad && (pad->buttons[_gamepad_analog_button_b] || pad->buttons[_gamepad_binary_button_back])) || input_key_is_down(_key_escape);
	case _basic_tab_left:
		return (pad && pad->buttons[_gamepad_analog_button_white]) || input_key_is_down(_key_q);
	case _basic_tab_right:
		return (pad && pad->buttons[_gamepad_analog_button_black]) || input_key_is_down(_key_e);
	}
	return FALSE;
}

static boolean pressed(short input, unsigned long now)
{
	boolean down = input_down(input), result = FALSE;

	if (down && !basic.held[input])
	{
		result = TRUE;
		basic.next_repeat[input] = now + BASIC_REPEAT_FIRST_MS;
	}
	else if (down && input <= _basic_right && (long)(now - basic.next_repeat[input]) >= 0)
	{
		result = TRUE;
		basic.next_repeat[input] = now + BASIC_REPEAT_MS;
	}
	basic.held[input] = down;
	return result;
}

/* HALO_TEST_H3_MENU's presses, as h3_menu.c plays them: one each 1.5 s (HALO_TEST_H3_MENU_STEP_MS) from the fourth
second the front end is shown; ";" parts, the next each time it is shown again after a game; "h" holds until another
machine's player is in the lobby - on the games' list, until a game is listed */
static short test_press(void)
{
	char const *script = getenv("HALO_TEST_H3_MENU"), *step_setting = getenv("HALO_TEST_H3_MENU_STEP_MS");
	static long done, segment = -1, held_ms;
	static unsigned long shown;
	long due, k, step;
	char const *p;

	if (!script || !script[0] || !basic.shown_at)
		return NONE;
	if (basic.shown_at != shown)
	{
		shown = basic.shown_at;
		segment++;
		done = 0;
		held_ms = 0;
	}
	for (p = script, k = 0; *p && k < segment; p++)
	{
		if (*p == ';')
			k++;
	}
	script = p;
	step = step_setting && atol(step_setting) > 100 ? atol(step_setting) : 1500;
	due = ((long)(system_milliseconds() - basic.shown_at) - 4000 - held_ms) / step;
	if (due < done)
		return NONE;
	for (p = script, k = 0; *p && *p != ';' && k < done; p++)
	{
		if (*p == ',')
			k++;
	}
	if (!*p || *p == ';')
		return NONE;
	if (*p == 'h')
	{
		struct h3_net_player players[H3_NET_LOBBY_MOST];
		long count = h3_net_players(players, NUMBEROF(players)), j, others = 0;

		for (j = 0; j < count; j++)
			others += !players[j].local && !players[j].bot;
		if (basic.screen == _basic_screen_browser)
			others = basic.listed_count;
		if (basic.screen == _basic_screen_online)
			others = basic.online_count;
		if (!others)
		{
			held_ms = (long)(system_milliseconds() - basic.shown_at) - 4000 - done * step;
			return NONE;
		}
	}
	done++;
	platform_log("h3 menu: basic: test press %c", *p);
	switch (*p)
	{
	case 'u': return _basic_up;
	case 'd': return _basic_down;
	case 'l': return _basic_left;
	case 'r': return _basic_right;
	case 'a': return _basic_accept;
	case 'b': return _basic_back;
	case 'q': return _basic_tab_left;
	case 'e': return _basic_tab_right;
	}
	return NONE;
}

/* ---------- private code: drawn */

#define BASIC_WHITE 0xFFFFFFFFu
#define BASIC_TEXT 0xC9DCF5FFu
#define BASIC_DIM 0x7F95B4FFu
#define BASIC_PANEL 0x0B1A30D8u
#define BASIC_BAR 0x3F6FB4FFu
#define BASIC_LINE 0x5F8FD060u

static boolean basic_overlay;
/* (drawn with Halo 3's look, h3_menu_basic_look.c: HALO_H3_BASIC_PLAIN=1 the plain panel) */
static boolean basic_look;

static void rect_draw(float x, float y, float width, float height, unsigned int rgba)
{
#if defined(HALO_GAME_BROWSER)
	if (basic_overlay)
	{
		ui_overlay_rect(x, y, width, height, 0.0f, rgba);
		return;
	}
#endif
	{
		rectangle2d r;

		r.x0 = (short)x;
		r.y0 = (short)y;
		r.x1 = (short)(x + width);
		r.y1 = (short)(y + height);
		draw_quad(&r, (pixel32)((rgba >> 8) | (rgba << 24)));
	}
}

/* text on one line, `size` high from y down (this engine's font, the overlay's absent: its own size) */
static void text_draw(boolean title, float size, float x, float y, int align, unsigned int rgba, char const *text)
{
	if (!text || !text[0])
		return;
#if defined(HALO_GAME_BROWSER)
	if (basic_overlay)
	{
		ui_overlay_text(title ? UI_FONT_TITLE : UI_FONT_MENU, size, x, y, align, rgba, text);
		return;
	}
#endif
	{
		long font = interface_get_tag_index(title ? _interface_font_terminal : _interface_font_system);
		real_argb_color color;
		rectangle2d r;
		wchar_t wide[200];
		long k;

		if (font == NONE && (font = interface_get_tag_index(_interface_font_terminal)) == NONE)
			return;
		for (k = 0; k < (long)NUMBEROF(wide) - 1 && text[k]; k++)
			wide[k] = (wchar_t)(unsigned char)text[k] < 0x80 ? (wchar_t)text[k] : '?';
		wide[k] = 0;
		color.alpha = (real)(rgba & 0xFF) / 255.0f;
		color.red = (real)((rgba >> 24) & 0xFF) / 255.0f;
		color.green = (real)((rgba >> 16) & 0xFF) / 255.0f;
		color.blue = (real)((rgba >> 8) & 0xFF) / 255.0f;
		r.x0 = (short)(align == UI_ALIGN_LEFT ? x : align == UI_ALIGN_CENTER ? x - 320.0f : x - 640.0f);
		r.x1 = (short)(align == UI_ALIGN_LEFT ? x + 640.0f : align == UI_ALIGN_CENTER ? x + 320.0f : x);
		r.y0 = (short)y;
		r.y1 = (short)(y + size + 12.0f);
		/* (this engine's justification: 0 left, 1 right, 2 centre) */
		draw_string_set_draw_mode(font, NONE, (short)(align == UI_ALIGN_LEFT ? 0 : align == UI_ALIGN_CENTER ? 2 : 1), 0, &color);
		rasterizer_draw_unicode_string(&r, NULL, NULL, 0, wide);
	}
}

/* a text's width as text_draw draws it (this engine's font: about 0.6 of its size a character) */
static float text_width(float size, char const *text)
{
#if defined(HALO_GAME_BROWSER)
	if (basic_overlay)
		return ui_overlay_text_width(UI_FONT_MENU, size, text);
#endif
	return 0.6f * size * (float)strlen(text);
}

/* a text cut to a width, "..." in place of what is cut (never inside a UTF-8 character) */
static void text_fit(float size, float width, char const *text, char *out, long out_size)
{
	long length;

	snprintf(out, (size_t)out_size, "%s", text);
	if (text_width(size, out) <= width)
		return;
	for (length = (long)strlen(out); length > 0; length--)
	{
		if (((unsigned char)out[length] & 0xC0) == 0x80 || length + 4 > out_size)
			continue;
		snprintf(out + length, (size_t)(out_size - length), "...");
		if (text_width(size, out) <= width)
			return;
	}
	out[0] = 0;
}

/* a list's row: its bar when focused; its text ends before its value */
static void row_draw(float x, float y, float width, boolean focused, boolean enabled, char const *text, char const *value)
{
	char fitted[160];

	if (focused && !(basic_look && h3_menu_basic_look_band(x, y, width, 20.0f)))
		rect_draw(x, y, width, 20.0f, BASIC_BAR);
	text_fit(12.0f, width - 16.0f - (value ? text_width(12.0f, value) + 12.0f : 0.0f), text, fitted, sizeof(fitted));
	text = fitted;
	text_draw(FALSE, 12.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, focused ? BASIC_WHITE : enabled ? BASIC_TEXT : BASIC_DIM, text);
	if (value)
		text_draw(FALSE, 12.0f, x + width - 8.0f, y + 4.0f, UI_ALIGN_RIGHT, focused ? BASIC_WHITE : enabled ? BASIC_TEXT : BASIC_DIM, value);
}

/* a row the mouse can point at, row k of the screen's list (its focus as the d-pad moves it), drawn as row_draw draws
it. A row whose value left and right step (steps) shows its value between arrows while focused, as the Xbox 360's
OPTIONS shows its focused row's (h3_menu.c arrows_draw); a click on them steps it, as left and right do */
static void row_pointed_draw(short k, float x, float y, float width, boolean focused, boolean enabled, char const *text,
	char const *value, boolean steps)
{
	char between[96];
	float right = x + width - 8.0f;

	if (steps && focused && value && value[0])
	{
		snprintf(between, sizeof(between), "%s  %s  %s", basic_overlay ? "\xE2\x80\xB9" : "<", value, basic_overlay ? "\xE2\x80\xBA" : ">");
		value = between;
	}
	row_draw(x, y, width, focused, enabled, text, value);
	h3_pointer_add(&basic_pointer, _basic_target_row, k, x, y, x + width, y + 22.0f);
	if (steps)
	{
		/* (a row with no value - an armour colour's, its swatch at the row's end -: the swatch's place) */
		float shown = value && value[0] ? text_width(12.0f, value) : 40.0f;

		h3_pointer_arrows(&basic_pointer, right - shown - 6.0f, right - 0.5f * shown);
	}
}

static float prompt_drawn(float x, float y, int button, char const *key, char const *text)
{
#if defined(HALO_GAME_BROWSER)
	if (basic_overlay)
	{
		if (ui_overlay_keyboard())
			x += ui_overlay_key(key, 14.0f, x, y, BASIC_WHITE) + 5.0f;
		else
			x += ui_overlay_button(button, 14.0f, x, y, BASIC_WHITE) + 5.0f;
		return x + ui_overlay_text(UI_FONT_MENU, 10.0f, x, y + 2.0f, UI_ALIGN_LEFT, BASIC_TEXT, text) + 16.0f;
	}
#endif
	{
		char line[64];
		float width = 110.0f;

#if defined(HALO_VITA)
		/* (no keyboard there: the button by its name, which is longer) */
		key = button == UI_BUTTON_A ? "CROSS" : "CIRCLE";
		width = 170.0f;
#else
		(void)button;
#endif
		snprintf(line, sizeof(line), "%s: %s", key, text);
		text_draw(FALSE, 10.0f, x, y, UI_ALIGN_LEFT, BASIC_TEXT, line);
		x += width;
	}
	return x;
}

/* a prompt, "[ENTER] Select": a click on it is its button's press */
static float prompt_draw(float x, float y, int button, char const *key, char const *text)
{
	float end = prompt_drawn(x, y, button, key, text);

	h3_pointer_add(&basic_pointer, button == UI_BUTTON_B ? _basic_target_back : _basic_target_accept, 0, x - 2.0f, y - 3.0f, end - 12.0f,
		y + 17.0f);
	return end;
}

/* text wrapped at spaces, `columns` characters a line at most, in a size and colour */
static void wrapped_draw_in(float x, float y, long columns, long lines, float size, unsigned int rgba, char const *text)
{
	char line[160];
	long at = 0, length = (long)strlen(text), n;

	for (n = 0; n < lines && at < length; n++)
	{
		long take = length - at, k;

		if (take > columns)
		{
			take = columns;
			for (k = columns; k > columns / 2; k--)
			{
				if (text[at + k] == ' ')
				{
					take = k;
					break;
				}
			}
			/* (never inside a UTF-8 character) */
			while (take > 1 && ((unsigned char)text[at + take] & 0xC0) == 0x80)
				take--;
		}
		snprintf(line, sizeof(line), "%.*s", (int)take, text + at);
		/* (the interface font is one size, taller than the overlay's small text) */
		text_draw(FALSE, size, x, y + (basic_overlay ? size + 4.0f : 18.0f) * (float)n, UI_ALIGN_LEFT, rgba, line);
		at += take;
		while (text[at] == ' ')
			at++;
	}
}

/* a description: small and dim */
static void wrapped_draw(float x, float y, long columns, long lines, char const *text)
{
	wrapped_draw_in(x, y, columns, lines, 10.0f, BASIC_DIM, text);
}

static boolean note_shown(void)
{
	return basic.note[0] && (basic.note_stays || system_milliseconds() - basic.note_at < 5000);
}

/* a line wrapped at spaces to a width, `lines` lines at most (the last cut with "..."), 14 apart; the lines drawn */
static long wrapped_width_draw(float x, float y, float width, long lines, float size, unsigned int rgba, char const *text)
{
	char line[BASIC_NOTE + 4];
	long at = 0, length = (long)strlen(text), n;

	for (n = 0; n < lines && at < length; n++)
	{
		long take = length - at, k, fits = 0;

		snprintf(line, sizeof(line), "%s", text + at);
		if (text_width(size, line) > width && n < lines - 1)
		{
			/* (the most words that fit) */
			for (k = 1; k <= take; k++)
			{
				if (text[at + k] != ' ' && text[at + k])
					continue;
				snprintf(line, sizeof(line), "%.*s", (int)k, text + at);
				if (text_width(size, line) > width)
					break;
				fits = k;
			}
			if (fits)
				take = fits;
			snprintf(line, sizeof(line), "%.*s", (int)take, text + at);
		}
		/* (the last line, or a word longer than a line: cut) */
		if (text_width(size, line) > width)
			text_fit(size, width, text + at, line, sizeof(line));
		text_draw(FALSE, size, x, y + 14.0f * (float)n, UI_ALIGN_LEFT, rgba, line);
		at += take;
		while (text[at] == ' ')
			at++;
	}
	return n;
}

static char const *host_game_label(struct h3_net_game const *game)
{
	if (!strcmp(game->variant, "slayer")) return game->teams ? "TEAM SLAYER" : "SLAYER";
	if (!strcmp(game->variant, "ctf")) return "CAPTURE THE FLAG";
	if (!strcmp(game->variant, "oddball")) return game->teams ? "TEAM ODDBALL" : "ODDBALL";
	if (!strcmp(game->variant, "king")) return game->teams ? "TEAM KING" : "KING OF THE HILL";
	if (!strcmp(game->variant, "bomb")) return "ASSAULT";
	if (!strcmp(game->variant, "territories")) return "TERRITORIES";
	if (!strcmp(game->variant, "juggernaut")) return "JUGGERNAUT";
	if (!strcmp(game->variant, "infection")) return "INFECTION";
	if (!strcmp(game->variant, "vip")) return "VIP";
	if (!strcmp(game->variant, "rockets")) return "ROCKETS";
	if (!strcmp(game->variant, "elimination")) return "ELIMINATION";
	if (!strcmp(game->variant, "one_flag")) return "ONE FLAG";
	if (!strcmp(game->variant, "race")) return "RACE";
	return "CUSTOM GAME";
}

static void roster_draw(float x, float y)
{
	struct h3_net_player players[H3_NET_LOBBY_MOST];
	long count = h3_net_players(players, NUMBEROF(players)), k;
	char line[64];

	snprintf(line, sizeof(line), "%ld %s (%d max)", count, count == 1 ? "Player" : "Players", (int)h3_net_lobby_most(FALSE));
	text_draw(FALSE, 10.0f, x + 200.0f, y, UI_ALIGN_RIGHT, BASIC_TEXT, line);
	for (k = 0; k < count; k++)
	{
		char name[64];
		float top = y + 16.0f + 20.0f * (float)k;

		float emblem = 0.0f;

		utf8_of_wide(players[k].name, 12, name, sizeof(name));
		rect_draw(x, top, 200.0f, 18.0f, players[k].team == 0 ? 0x8E2A2AD0u : players[k].team == 1 ? 0x2A4E9AD0u : 0x30405CD0u);
		if (basic_look && players[k].local && !players[k].bot)
			emblem = h3_menu_basic_look_roster_own(x, top, 200.0f, 18.0f);
		text_draw(FALSE, 11.0f, x + 8.0f + emblem, top + 3.0f, UI_ALIGN_LEFT, players[k].local ? BASIC_WHITE : BASIC_TEXT, name[0] ? name : "Player");
		if (players[k].host)
			text_draw(FALSE, 9.0f, x + 192.0f, top + 4.0f, UI_ALIGN_RIGHT, BASIC_DIM, "HOST");
	}
}

/* (a list's row callback clears it for a row that is listed but cannot be chosen: drawn dimmed) */
static boolean list_row_enabled;

static void list_draw(float x, float y, float width, short count, short focus, void (*row)(short k, char *text, long size, char *value, long value_size))
{
	/* port: each screen's list keeps its scroll, moved only when the focus leaves the window (as c_gui_list_widget's
	scroll follows its focus): a scroll taken from the focus alone put another row under a resting pointer, whose
	hover then moved the focus and the scroll again */
	static short basic_first[NUMBER_OF_BASIC_SCREENS];
	short first = basic_first[basic.screen], k;

	if (focus < first)
		first = focus;
	if (focus >= first + BASIC_ROWS_SHOWN)
		first = (short)(focus - BASIC_ROWS_SHOWN + 1);
	if (first > count - BASIC_ROWS_SHOWN)
		first = (short)(count > BASIC_ROWS_SHOWN ? count - BASIC_ROWS_SHOWN : 0);
	if (first < 0)
		first = 0;
	basic_first[basic.screen] = first;
	for (k = first; k < count && k < first + BASIC_ROWS_SHOWN; k++)
	{
		char text[128], value[64];

		text[0] = value[0] = 0;
		list_row_enabled = TRUE;
		row(k, text, sizeof(text), value, sizeof(value));
		row_pointed_draw(k, x, y + 22.0f * (float)(k - first), width, k == focus, list_row_enabled, text, value[0] ? value : NULL, FALSE);
	}
	if (first > 0)
		text_draw(FALSE, 9.0f, x + width + 6.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "^");
	if (count > first + BASIC_ROWS_SHOWN)
		text_draw(FALSE, 9.0f, x + width + 6.0f, y + 22.0f * (float)(BASIC_ROWS_SHOWN - 1) + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "v");
}

static void friend_row(short k, char *text, long size, char *value, long value_size)
{
	snprintf(text, (size_t)size, "%s", basic_social.rows[k].name);
	snprintf(value, (size_t)value_size, "%s", basic_social.rows[k].column);
}

static void clan_row(short k, char *text, long size, char *value, long value_size)
{
	snprintf(text, (size_t)size, "%s", basic_social.clan_rows[k].name);
	snprintf(value, (size_t)value_size, "%s", basic_social.clan_rows[k].column);
}

static void action_row(short k, char *text, long size, char *value, long value_size)
{
	(void)value;
	(void)value_size;
	snprintf(text, (size_t)size, "%s", h3_social_action_name(basic_social.actions[k]));
}

static void map_row(short k, char *text, long size, char *value, long value_size)
{
	snprintf(text, (size_t)size, "%s", basic.maps[k].title);
	list_row_enabled = !basic.maps[k].refused[0];
	/* (port: a Workshop map's mark) */
	if (basic.maps[k].workshop)
		snprintf(value, (size_t)value_size, "WORKSHOP");
}

static void online_row(short k, char *text, long size, char *value, long value_size)
{
	struct basic_online const *game = &basic.online[k];

	snprintf(text, (size_t)size, "%s  -  %s%s%s", game->name[0] ? game->name : "Halo 3", game->map,
		game->files[0] ? "  " : "", game->files);
	snprintf(value, (size_t)value_size, "%d/%d", (int)game->players, (int)(game->maximum > 16 ? 16 : game->maximum));
	if (game->bots > 0)
		snprintf(value + strlen(value), (size_t)value_size - strlen(value), " +%d bot%s", (int)game->bots, game->bots == 1 ? "" : "s");
	snprintf(value + strlen(value), (size_t)value_size - strlen(value), "%s",
		game->closed ? "  CLOSED" : game->locked ? "  PASSWORD" : "");
}

/* ONLINE GAMES' line under its list for the focused game: why it can't be joined, or how it is */
static char const *online_line(short focus, char *line, long size)
{
	struct basic_online const *game = focus >= 0 && focus < basic.online_count ? &basic.online[focus] : NULL;

	line[0] = 0;
	if (!game)
		return line;
	if (game->closed)
		snprintf(line, (size_t)size, "That game takes no new players now.");
	else if (game->locked)
		snprintf(line, (size_t)size, "This game has a password.");
	return line;
}

/* SELECT FILM's row: the film's name; its folder (RECENT, SAVED, CLIP), map and length - "OTHER FILES" for one recorded
with the other set of Halo 3's files, "CAN'T PLAY" for another one this build can't play */
static void film_row(short k, char *text, long size, char *value, long value_size)
{
	struct h3_film_entry const *film = &basic.films[k];
	long seconds = film->seconds > 0 ? film->seconds : 0;

	film_name(film, text, size);
	snprintf(value, (size_t)value_size, "%s  %s  %ld:%02ld%s", film_kind(film), film_map(film), seconds / 60, seconds % 60,
		film->playable ? "" : film->other_files ? "  OTHER FILES" : film->campaign ? "  CAMPAIGN" : "  CAN'T PLAY");
}

static void odst_level_row(short k, char *text, long size, char *value, long value_size)
{
	(void)value;
	(void)value_size;
	snprintf(text, (size_t)size, "%s", campaign_title(basic.odst_levels[k]));
}

static void odst_arena_row(short k, char *text, long size, char *value, long value_size)
{
	(void)value;
	(void)value_size;
	snprintf(text, (size_t)size, "%s", basic_odst_arenas[basic.odst_arenas[k]].title);
}

/* SELECT PLAYLIST's row: the playlist, how many search it or why it can't be searched */
static void playlist_row(short k, char *text, long size, char *value, long value_size)
{
	char line[H3_MATCH_LINE], *dot;

	h3_match_playlist(k, text, (int)size, line, sizeof(line));
	/* (the line's last sentence: "3 searching", "Missing maps") */
	line[strlen(line) > 0 ? strlen(line) - 1 : 0] = 0;
	dot = strrchr(line, '.');
	snprintf(value, (size_t)value_size, "%s", dot ? dot + 2 : line);
}

static boolean match_can_cancel(void)
{
	struct h3_match_view view;

	h3_match_view(&view);
	return view.can_cancel != 0;
}

static void game_row(short k, char *text, long size, char *value, long value_size)
{
	struct h3_net_listed const *game = &basic.listed[k];
	short map = map_of_file(game->map);

	snprintf(text, (size_t)size, "%s  -  %s%s", game->leader[0] ? game->leader : "Player", map != NONE ? basic.maps[map].title : game->map,
		game->coop ? " (CO-OP)" : "");
	/* (Halo 3's games hold 16 players: this engine advertises its own most) */
	snprintf(value, (size_t)value_size, "%d/%d%s", (int)game->players, (int)(game->maximum > 16 ? 16 : game->maximum),
		game->playing ? "  IN GAME" : "");
}

/* DIRECT IP's rows: the address to type - as it is typed; entered, never shown again -, then the addresses kept, each
by its name ("Saved server 2", a host name as it is: direct_join.h) */
static void direct_row(short k, char *text, long size, char *value, long value_size)
{
	if (k == 0)
	{
		snprintf(text, (size_t)size, "ADDRESS");
		if (basic.address.on)
			h3_net_password_shown(&basic.address, value, value_size);
		else
			snprintf(value, (size_t)value_size, "%s", h3_net_address_looking() ? "..." : "ENTER");
		return;
	}
	if (!h3_net_saved_name((short)(k - 1), text, (int)size))
		text[0] = 0;
}

/* ---------- Chupathingy's own front end (port/linux/game/halo3) */

#include "../halo3/h3_front_scene.inc"
#include "../halo3/h3_front_screens.inc"
/* (a NAME, a password or an address being typed) the keyboard types: its keys reach the game as keystrokes - the
letters, digits, space and Backspace typed, not this front end's stick, A and B (xinput_sdl.c keyboard_gamepad);
Enter still keeps it, Escape still cancels, the arrows still move along it -, as this engine's own text fields have
it (menu_direct_ip.c). Else the keyboard is the menus' pad. `up`: the front end is up this frame */
static void basic_text_field(boolean up)
{
	void platform_text_field(int typing);
	static boolean typing;
	boolean now = up && !basic.dialog_on && !basic_choice.open &&
		((basic.screen == _basic_screen_profile && basic.naming) || basic.password.on || basic.address.on);

	if (now != typing)
	{
		typing = now;
		platform_text_field(typing);
	}
}

/* ---------- public code */

/* the one place Halo 3's menu screens are picked: TRUE for ours (this file's), FALSE for the Xbox 360's own
(h3_menu.c). [halo3] menus says which are wanted: "mcc", ours - MCC has no menus of its own -, with the same flow;
"xbox360" (and no value) the 360's where the files in use have them, ours where they don't. (the layered files plan's
"best", the 360's screens over MCC's files, plugs in here) */
static boolean screens_ours(void)
{
	char const *wanted = config_string("halo3.menus");
	char const *front_end = config_string("halo3.front_end");

	if (wanted && !strcmp(wanted, "mcc"))
		return TRUE;
	/* ([halo3] front_end "chupathingy": Chupathingy's own front end, h3_front_screens.inc, with any files) */
	if (front_end && !strcmp(front_end, "chupathingy"))
		return TRUE;
	if (wanted && wanted[0] && strcmp(wanted, "xbox360"))
		platform_log("h3 menu: [halo3] menus \"%s\" is not known: the Xbox 360's where the files have them", wanted);
	/* (halo2_mode.c: the 360's mainmenu.map, in the folder and of the set of files in use) */
	return !halo2_mode_map_installed("levels\\ui\\mainmenu\\mainmenu");
}

/* whether the basic front end is this copy's Halo 3 front end: Halo 3 mode, a front end wanted, and the set of files
in use has no mainmenu.map (screens_ours). The set in use decides (MCC's has none, the Xbox 360's has), not the file alone: a folder
of MCC's files that also holds the disc's mainmenu.map plays MCC's maps, which Halo 3's own front end - made from
the disc's map, listing the disc's levels - is not the menu of */
boolean h3_menu_basic_active(void)
{
	char const *mission = HALO_ENV_TICK("HALO_H3_START_MISSION");

	if (!halo3_mode_active() || !h3_menu_wanted() || (mission && mission[0]))
		return FALSE;
#if defined(HALO_VITA)
	/* (the Xbox 360's front end, h3_menu.c, is not in this build: this one whatever the files hold) */
	if (!basic.looked)
	{
		basic.looked = basic.without_menu_map = TRUE;
		platform_log("h3 menu: the basic front end (custom games from maps\\info)");
	}
#endif
	if (!basic.looked)
	{
		FILE *file = fopen(H3_MAPS_FOLDER "mainmenu.map", "rb");
		char const *front_end = config_string("halo3.front_end");
		boolean front_end_chosen = front_end && !strcmp(front_end, "chupathingy");

		basic.looked = TRUE;
		basic.without_menu_map = screens_ours();
		if (file)
			fclose(file);
		/* (ODST: its own rows, CAMPAIGN and FIREFIGHT, whatever mainmenu.map is beside its maps. Halo 3's own front
		end, made from a 360 mainmenu.map, lists that map's levels and has no Firefight: with the disc's ODST files
		and the Mythic disc's mainmenu.map it would offer Halo 3's campaign) */
		if (halo3odst_mode_active() && !basic.without_menu_map)
		{
			basic.without_menu_map = TRUE;
			platform_log("h3 menu: ODST: its own front end (CAMPAIGN, FIREFIGHT), not the mainmenu.map's");
		}
		else if (basic.without_menu_map && front_end_chosen)
			platform_log("h3 menu: [halo3] front_end \"chupathingy\": Chupathingy's own front end, whatever the files hold");
		else if (!file)
			platform_log("h3 menu: no mainmenu.map in the Halo 3 files: the basic front end (custom games from maps\\info)");
		else if (basic.without_menu_map)
			platform_log("h3 menu: the folder's mainmenu.map is not one of the Halo 3 files in use (%s): the basic front end "
				"(custom games from maps\\info)", halo3_files_set() ? halo3_files_set() : "set not known");
		else
			platform_log("h3 menu: Halo 3's own front end: mainmenu.map is one of the Halo 3 files in use (%s)",
				halo3_files_set() ? halo3_files_set() : "set not known");
	}
	return basic.without_menu_map;
}

/* (halo2_mode.c's lobby hooks) drawn over this engine's main menu, which is neither drawn nor pressed under it */
boolean h3_menu_basic_shown(void)
{
	return basic.on && main_menu_is_active();
}

/* (h3_online.c, presence) where the front end is: its main screen, the custom games lobby, MATCHMAKING and its search,
the campaign's list; _h3_online_where_none when not up */
short h3_menu_basic_online_where(void)
{
	struct h3_match_view view;

	if (!h3_menu_basic_shown())
		return _h3_online_where_none;
	switch (basic.screen)
	{
	case _basic_screen_lobby: return basic.matched ? _h3_online_where_matchmaking_lobby : _h3_online_where_custom_lobby;
	case _basic_screen_campaign: return _h3_online_where_campaign_lobby;
	case _basic_screen_matchmaking:
	case _basic_screen_playlists:
		h3_match_view(&view);
		return view.state == _h3_match_searching || view.state == _h3_match_found ? _h3_online_where_searching :
			_h3_online_where_matchmaking_lobby;
	}
	return _h3_online_where_main;
}

/* (halo2_mode.c, each frame, after h3_menu_update - which runs the lobby's network game, h3_net_update) */
void h3_menu_basic_update(void)
{
	unsigned long now = system_milliseconds();
	boolean was_on = basic.on;
	short rows, input, scripted;
	struct front_press before;

	h3fs_remember_played();
	/* (Chupathingy's own front end: the menus' sounds kept from the Halo 3 level up, the background's or a game's) */
	if (h3_front_ours() && h3_sound1_active())
		h3fs_sounds_keep();
	basic.on = h3_menu_basic_active() && main_menu_is_active() && game_in_progress();
#ifdef HALO_WINDOW_TRANSLATED
	if (basic.on && !was_on)
	{
		void h2_heap_ledger(char const *what);

		/* (debug, HALO_HEAP_LEDGER: the memory at the front end - before the first level, and after each) */
		h2_heap_ledger("Halo 3's front end shown");
	}
#endif
	if (!basic.on)
	{
		basic_text_field(FALSE);
		online_follow(FALSE);
		return;
	}
	maps_read();
	odst_read();
	/* (a game joined by its invite - another title's game list, a link opened, ONLINE GAMES' row -: the lobby, that
	game's) */
	if (h3_net_outside_join_take())
	{
		basic.note[0] = 0;
		h3_net_password_close(&basic.password);
		basic.online_join_asked = 0;
		/* (a game joined by its address: DIRECT IP again if it is not reached; an invite's: ONLINE GAMES) */
		basic.direct_lobby = h3_net_joined_by_address();
		basic.online_lobby = !basic.direct_lobby;
		basic.online_reached = FALSE;
		h3_net_password_close(&basic.address);
		{
			struct h3_match_view view;

			h3_match_view(&view);
			basic.matched = view.state == _h3_match_found;
		}
		screen_open(_basic_screen_lobby);
		platform_log("h3 menu: basic: the custom games lobby for a game joined by its %s%s", basic.direct_lobby ? "address" : "invite",
			basic.matched ? " (a match's)" : "");
	}
	/* (FRIENDS: the list and the card read, an action's answer and its line) */
	{
		char title[32], text[H3_SOCIAL_LINE];

		if (basic.screen == _basic_screen_friends || basic.screen == _basic_screen_player || basic.screen == _basic_screen_clan)
			basic_social_read();
		h3_social_update();
		if (h3_social_done() && basic.screen == _basic_screen_player)
			screen_open(basic_social.card_from == _basic_screen_clan ? _basic_screen_clan : _basic_screen_friends);
		if (h3_social_said(title, (int)sizeof(title), text, (int)sizeof(text)))
			note(text);
	}
	/* (a refused join's reason: this front end's dialog) */
	if (h3_net_refused_take(basic.dialog, sizeof(basic.dialog)))
	{
		basic.dialog_on = TRUE;
		basic.dialog_title = NULL;
		platform_log("h3 menu: basic: dialog: %s", basic.dialog);
	}
	/* (CAMPAIGN's screen, ODST's or Halo 3's, Chupathingy's own front end's campaign lobby and the custom games lobby
	hosted here: controllers 2 to 4 join and leave - split screen, h3_coop.c; a joined game's lobby takes none) */
	h3_coop_lobby_update(basic.screen == _basic_screen_campaign || (h3_front_ours() && front_campaign_here()) ||
		(basic.screen == _basic_screen_lobby && h3_net_mode() != H3_NET_JOINED));
	if (!was_on)
	{
		/* (the profile last played made player 1's again, as Halo's menus make it: the game's name, controls and look are
		its) */
		if (player_ui_get_active_player_profile_index(0) == NONE)
		{
			boolean player_ui_assign_player1_profile(void);

			player_ui_assign_player1_profile();
		}
		/* (Chupathingy's own front end: a profile made for a first start, named "Player 1" or the like, changed in
		SETTINGS' APPEARANCE - its card at the top right says so) */
		if (h3_front_ours() && profile_now(FALSE) == NONE && profile_now(TRUE) != NONE)
			platform_log("h3 front: a first profile made");
		basic.shown_at = now | 1;
		memset(basic.held, TRUE, sizeof(basic.held));
		/* (back from a Theater film: the Theater lobby; from a game: its lobby, kept - Chupathingy's own front end's
		campaign lobby for a network co-op game's -; none: the main screen) */
		if (h3_film_theater_returned())
			screen_open(_basic_screen_theater);
		else if (h3_net_lobby_kept(NULL) && h3_front_ours() && front_lobby_kept_campaign())
			screen_open(_basic_screen_campaign3);
		else if (h3_net_lobby_kept(NULL))
			screen_open(_basic_screen_lobby);
		/* (back from a match's game: MATCHMAKING, as the 360's matchmaking lobby, to search again) */
		else if (basic.matched)
		{
			basic.matched = FALSE;
			basic.online_lobby = FALSE;
			h3_match_open();
			screen_open(_basic_screen_matchmaking);
		}
		else if (basic.screen != _basic_screen_browser || h3_net_mode() != H3_NET_SEARCHING)
			screen_open(_basic_screen_main);
#if defined(HALO_VITA)
		/* (the Vita while internet play is off: the cursor starts on HOST GAME - MATCHMAKING, main's first row, stays in
		the list, but it needs internet play) */
		if (basic.screen == _basic_screen_main)
		{
			int config_boolean(char const *name);
			short rows[NUMBER_OF_BASIC_MAIN_ROWS], k;
			/* (Chupathingy's own front end: its CUSTOM GAMES, after the dimmed CAMPAIGN) */
			boolean ours = h3_front_ours();
			short count = ours ? front_main_rows(rows) : main_rows(rows);

			for (k = 0; k < count && !config_boolean("network.online"); k++)
			{
				if (rows[k] == (ours ? _basic_main_custom : _basic_main_host))
				{
					basic.focus[_basic_screen_main] = k;
					break;
				}
			}
		}
#endif
		platform_log("h3 menu: basic: shown (%s)", basic.screen == _basic_screen_lobby ? "the lobby" :
			basic.screen == _basic_screen_matchmaking ? "MATCHMAKING" : basic.screen == _basic_screen_theater ? "the Theater lobby" :
			"the main screen");
		if (h3_front_ours())
			h3fs_returned();
	}
	/* (a Theater film whose game was let go a moment after this was shown again: its lobby) */
	else if (h3_film_theater_returned())
	{
		screen_open(_basic_screen_theater);
		platform_log("h3 menu: basic: back to the Theater lobby (the film was left)");
	}
	/* (an invite's lobby: whether its host's game was reached - its map known) */
	if ((basic.online_lobby || basic.direct_lobby) && !basic.online_reached && h3_net_mode() == H3_NET_JOINED)
	{
		struct h3_net_game joined;

		if (h3_net_game_get(&joined) && joined.map[0])
			basic.online_reached = TRUE;
	}
	if (basic.screen != _basic_screen_lobby && basic.screen != _basic_screen_maps)
		basic.online_lobby = basic.direct_lobby = basic.matched = FALSE;
	/* (DIRECT IP: its host no longer looked for and no game joined - not found, refused before the join -: why, in
	the dialog; what was wrong with the typed text stays the screen's line) */
	{
		boolean looking = h3_net_address_looking();

		if (basic.direct_looking && !looking && h3_net_mode() != H3_NET_JOINED && h3_net_address_status()[0])
			h3_net_refused_say(h3_net_address_status());
		basic.direct_looking = looking;
	}
	/* (the lobby's game gone - its host left, the join not reached: the main screen; an invite's game, ONLINE GAMES'
	or a link's: ONLINE GAMES, with why under its list - the host's refusal when the game was never reached (full,
	another version, its files), as Halo 3's own XBOX LIVE GAMES says it) */
	if ((basic.screen == _basic_screen_lobby || (basic.screen == _basic_screen_maps && !basic.forge_pick &&
		!(h3_front_ours() && front_maps_for_forge()))) && !h3_net_lobby_kept(NULL))
	{
		/* (a match's: MATCHMAKING again, where the Guide's search goes on - a failed join back in the queue) */
		if (basic.matched)
		{
			basic.matched = FALSE;
			basic.online_lobby = FALSE;
			screen_open(_basic_screen_matchmaking);
			platform_log("h3 menu: basic: the match's game is gone: MATCHMAKING");
		}
		else if ((basic.online_lobby || basic.direct_lobby) && online_offered())
		{
			char const *refusal = h3_net_join_refusal();
			char line[BASIC_NOTE];
			boolean direct = basic.direct_lobby;

			snprintf(line, sizeof(line), "%s", refusal[0] ? refusal : basic.online_reached ? "The game is no longer available." :
				"That game could not be joined.");
			basic.online_lobby = basic.direct_lobby = FALSE;
			basic.online_at = 0;
			screen_open(direct ? _basic_screen_direct : _basic_screen_online);
			/* (a join left for its Workshop map: the offer's own dialog says what happens instead) */
			if (h2_workshop_join_busy())
				line[0] = 0;
			else
				note_stay(line);
			/* (a game never reached: why, in the dialog too - the host's refusal, this machine's own check's) */
			if (!basic.online_reached && line[0])
				h3_net_refused_say(line);
			platform_log("h3 menu: basic: the joined game is gone (%s): %s", line, direct ? "DIRECT IP" : "ONLINE GAMES");
		}
		else
		{
			/* (a hosted lobby ended as the network went down - Wi-Fi off: said as that) */
			char const *line = h3_net_network_available() ? "The game is no longer available." : BASIC_NETWORK_LOST;

			note_stay(line);
			if (line == BASIC_NETWORK_LOST)
				dialog_show(BASIC_NO_NETWORK_TITLE, line);
			screen_open(_basic_screen_main);
		}
	}
	/* (ONLINE GAMES' join asked for and not begun - internet play off, the invite cut short -: said) */
	if (basic.online_join_asked && now - basic.online_join_asked > 4000)
	{
		basic.online_join_asked = 0;
		if (basic.screen == _basic_screen_online && h3_net_mode() != H3_NET_JOINED)
			note_stay("That game could not be joined.");
	}
	if (basic.screen == _basic_screen_browser)
	{
		if (h3_net_mode() != H3_NET_SEARCHING)
			h3_net_search(TRUE);
		basic.listed_count = h3_net_games(basic.listed, BASIC_LISTED_GAMES);
	}
	if (basic.screen == _basic_screen_online)
		online_fill();
	else if (basic.password.on)
		h3_net_password_close(&basic.password);
	if (basic.screen != _basic_screen_direct && basic.address.on)
		h3_net_password_close(&basic.address);
	online_follow(basic.screen == _basic_screen_online);
	/* (a joined machine's lobby shows its host's map) */
	if (h3_net_mode() == H3_NET_JOINED)
	{
		struct h3_net_game joined;
		short map;

		if (h3_net_game_get(&joined) && (map = map_of_file(joined.map)) != NONE)
			basic.map = map;
	}
	rows = row_count();
	if (basic.focus[basic.screen] >= rows)
		basic.focus[basic.screen] = (short)(rows > 0 ? rows - 1 : 0);
#if BASIC_CONTROLS_PAGE
	/* (the controls page over this screen takes the presses; those held as it closes are not this screen's) */
	if (menu_controls_up())
	{
		memset(basic.held, TRUE, sizeof(basic.held));
		return;
	}
#endif
	/* (Chupathingy's own front end over its level: the camera on its path) */
	if (h3_front_ours() && h3_front_scene_up())
		h3fs_camera_update(now);
	scripted = test_press();
	basic_text_field(TRUE);
	if (basic.screen == _basic_screen_profile && basic.naming)
		name_keys();
	/* (Chupathingy's own front end: what a press did, for its sound - h3_front_scene.inc) */
	before.screen = basic.screen;
	before.focus = basic.focus[basic.screen];
	before.dialog = basic.dialog_on;
	before.quit = front_quit_asked();
	before.note_at = basic.note_at;
	before.input = NONE;
	before.side = FALSE;
	if (basic.password.on && !basic.dialog_on)
		h3_net_password_keys(&basic.password);
	if (basic.address.on && !basic.dialog_on)
		h3_net_password_keys(&basic.address);
	for (input = 0; input < NUMBER_OF_BASIC_INPUTS; input++)
	{
		struct h3_net_password *typed = basic.password.on ? &basic.password : basic.address.on ? &basic.address : NULL;

		if (!pressed(input, now) && scripted != input && !h3_pointer_take_press(&basic_pointer, input))
			continue;
		/* (a question: up and down its answers, A the focused one, B the last; nothing else is pressed under it) */
		if (basic_choice.open)
		{
			if (input == _basic_up || input == _basic_down)
				basic_choice.focus = (short)((basic_choice.focus + (input == _basic_up ? basic_choice.count - 1 : 1)) %
					basic_choice.count);
			else if (input == _basic_accept || input == _basic_back)
			{
				basic_choice.answer = input == _basic_accept ? basic_choice.focus : basic_choice.count;
				basic_choice.open = FALSE;
				platform_log("h3 menu: basic: dialog answered: %s",
					basic_choice.words[basic_choice.answer < basic_choice.count ? basic_choice.answer : basic_choice.count - 1]);
			}
			break;
		}
		before.input = input;
		/* (the dialog: A or B reads it; nothing else is pressed under it) */
		if (basic.dialog_on)
		{
			if (input == _basic_accept || input == _basic_back)
			{
				basic.dialog_on = FALSE;
				platform_log("h3 menu: basic: dialog read");
			}
			break;
		}
		/* (QUIT's question: A quits, B doesn't) */
		if (front_quit_asked())
		{
			if (input == _basic_accept || input == _basic_back)
				front_quit_answer(input == _basic_accept);
			break;
		}
		/* (SETTINGS' tabs, Chupathingy's own front end's) */
		if (input == _basic_tab_left || input == _basic_tab_right)
		{
			if (h3_front_ours() && !basic.naming && (basic.screen == _basic_screen_controls || basic.screen == _basic_screen_profile ||
				basic.screen == _basic_screen_display))
			{
				front_tab_step((short)(input == _basic_tab_left ? -1 : 1));
			}
			break;
		}
		/* (a note that stayed: read) */
		if (basic.note_stays)
			basic.note[0] = 0, basic.note_stays = FALSE;
		/* (a password or an address being typed: up and down its caret's character, left and right along it) */
		if (typed && input <= _basic_right)
		{
			if (input == _basic_up || input == _basic_down)
				h3_net_password_letter(typed, (short)(input == _basic_up ? 1 : -1));
			else
				h3_net_password_move(typed, (short)(input == _basic_left ? -1 : 1));
			break;
		}
		/* (NAME being typed: up and down the letter, left and right along the name) */
		if (basic.screen == _basic_screen_profile && basic.naming && input <= _basic_right)
		{
			if (input == _basic_up || input == _basic_down)
				name_letter((short)(input == _basic_up ? 1 : -1));
			else
				name_move((short)(input == _basic_left ? -1 : 1));
			break;
		}
		if (h3_front_ours() && input <= _basic_right && front_move(input, rows))
		{
			before.side = input == _basic_left || input == _basic_right;
			break;
		}
		switch (input)
		{
		case _basic_up:
			if (rows > 0)
				basic.focus[basic.screen] = (short)((basic.focus[basic.screen] + rows - 1) % rows);
			break;
		case _basic_down:
			if (rows > 0)
				basic.focus[basic.screen] = (short)((basic.focus[basic.screen] + 1) % rows);
			break;
		case _basic_left:
		case _basic_right:
			before.side = TRUE;
			if (basic.screen == _basic_screen_lobby && h3_net_is_host())
				option_change(basic.focus[basic.screen], (short)(input == _basic_left ? -1 : 1));
			else if (basic.screen == _basic_screen_profile && basic.focus[basic.screen] == _basic_profile_which)
				profile_step((short)(input == _basic_left ? -1 : 1));
			else if (basic.screen == _basic_screen_profile && basic.focus[basic.screen] >= _basic_profile_model)
				look_change(basic.focus[basic.screen], (short)(input == _basic_left ? -1 : 1));
			else
				before.side = FALSE;
			break;
		case _basic_accept:
			basic_accept();
			break;
		case _basic_back:
			back();
			break;
		}
		/* (one press a frame: the screen may have changed under the rest) */
		break;
	}
	if (h3_front_ours())
		front_press_sound(&before);
}

int h3_menu_basic_draw(void const *bounds)
{
	static char const *const titles[NUMBER_OF_BASIC_SCREENS] = { "CUSTOM GAMES", "CUSTOM GAMES LOBBY", "SELECT MAP", "FIND GAME", "ONLINE GAMES",
		"PROFILE", "CAMPAIGN", "FIREFIGHT", "DIRECT IP", "MATCHMAKING", "SELECT PLAYLIST", "FRIENDS", "PLAYER DETAILS", "CLAN",
		"THEATER LOBBY", "SELECT FILM" };
	boolean odst = halo3odst_mode_active();
	char const *game_title = odst ? "HALO 3: ODST" : "HALO 3";
	short focus = basic.focus[basic.screen];
	float x = 56.0f, y = 112.0f;
	char line[160];

	(void)bounds;
	if (!h3_menu_basic_shown())
		return FALSE;
	/* (the frame's targets for the mouse, in the menus' 640 x 480) */
	h3_pointer_begin(&basic_pointer, 640.0f, 480.0f);
#if defined(HALO_GAME_BROWSER) && !defined(HALO_VITA)
	basic_overlay = ui_overlay_available() != 0;
#else
	/* (the Vita: in this engine's interface font, drawn with the menus' own pass at the display's size - but Chupathingy's
	own front end, which draws with the overlay as the Guide does, and the basic screens it leaves to this file) */
	basic_overlay = h3_front_ours() && ui_overlay_available();
#endif
	/* (Chupathingy's own front end: its screens, over its level when that is up) */
	if (basic_overlay && h3_front_ours() && front_draw(h3_front_scene_up()))
		return TRUE;
	basic_look = basic_overlay && h3_menu_basic_look_on();
	if (basic_look)
	{
		h3_menu_basic_look_backdrop();
		h3_menu_basic_look_panel(40.0f, 36.0f, 560.0f, 408.0f, 60.0f);
		if (!h3_menu_basic_look_line(40.0f, 96.0f, 560.0f))
			rect_draw(40.0f, 96.0f, 560.0f, 1.0f, BASIC_LINE);
		if (!h3_menu_basic_look_line(40.0f, 410.0f, 560.0f))
			rect_draw(40.0f, 410.0f, 560.0f, 1.0f, BASIC_LINE);
		h3_menu_basic_look_title(x, 48.0f, 20.0f, game_title);
	}
	else
	{
		rect_draw(40.0f, 36.0f, 560.0f, 408.0f, BASIC_PANEL);
		rect_draw(40.0f, 96.0f, 560.0f, 1.0f, BASIC_LINE);
		rect_draw(40.0f, 410.0f, 560.0f, 1.0f, BASIC_LINE);
		text_draw(TRUE, 20.0f, x, 48.0f, UI_ALIGN_LEFT, BASIC_WHITE, game_title);
	}
	text_draw(FALSE, 12.0f, 584.0f, 72.0f, UI_ALIGN_RIGHT, BASIC_TEXT, odst && basic.screen == _basic_screen_main ? "ALPHA" :
		basic.matched && basic.screen == _basic_screen_lobby ? "MATCHMAKING LOBBY" : titles[basic.screen]);
	switch (basic.screen)
	{
	case _basic_screen_main:
	{
		static char const *const labels[NUMBER_OF_BASIC_MAIN_ROWS] = { "HOST GAME", "FIND GAME", "ONLINE GAMES", "CONTROLS", "PROFILE",
			"CAMPAIGN", "FIREFIGHT", "HOST ONLINE GAME", "DIRECT IP", "MATCHMAKING", "CAMPAIGN", "FORGE", "THEATER", "FRIENDS", "CLAN" };
		short rows[NUMBER_OF_BASIC_MAIN_ROWS], count = main_rows(rows), k;
		char name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH];

		for (k = 0; k < count; k++)
		{
			if (rows[k] == _basic_main_profile)
				profile_name_of(profile_now(FALSE), name, sizeof(name));
			row_pointed_draw(k, x, y + 22.0f * (float)k, 260.0f, focus == k, rows[k] != _basic_main_console_campaign, labels[rows[k]],
				rows[k] == _basic_main_profile && name[0] ? name : NULL, FALSE);
			if (rows[k] == _basic_main_console_campaign && focus == k)
				wrapped_draw(x + 8.0f, y + 22.0f * (float)count + 40.0f, 58, 3, campaign_refused());
		}
		if (basic_look)
			h3_menu_basic_look_card(496.0f, y, 72.0f);
		if (odst)
			snprintf(line, sizeof(line), "Early. Expect rough edges.");
		else
			snprintf(line, sizeof(line), "%d multiplayer maps in your Halo 3 files.", (int)basic.map_count);
		text_draw(FALSE, 10.0f, x + 8.0f, y + 22.0f * (float)count + 16.0f, UI_ALIGN_LEFT, BASIC_DIM, line);
		/* (the message of the day, Halo 3's headquarters' - the Halo 3 set of Delta's game files: h3_online.c) */
		{
			char heading[96], motd[DELTA_CONFIG_LINE_SIZE];

			if (!odst && h3_online_motd(heading, (int)sizeof(heading), motd, (int)sizeof(motd)))
			{
				text_draw(FALSE, 11.0f, 340.0f, y + 120.0f, UI_ALIGN_LEFT, BASIC_TEXT, heading[0] ? heading : "MESSAGE OF THE DAY");
				wrapped_width_draw(340.0f, y + 140.0f, 280.0f, 6, 10.0f, BASIC_WHITE, motd);
			}
		}
		break;
	}
	case _basic_screen_profile:
	{
		static char const *const labels[NUMBER_OF_BASIC_PROFILE_ROWS] = { "PROFILE", "NEW PROFILE", "NAME", "MODEL", "HELMET",
			"LEFT SHOULDER", "RIGHT SHOULDER", "BODY", "PRIMARY COLOR", "SECONDARY COLOR", "DETAIL COLOR", "EMBLEM", "EMBLEM BACKGROUND",
			"SCREEN BRIGHTNESS" };
		/* (the brightness steps, darkest to brightest) */
		static char const *const brightness_steps[5] = { "-2", "-1", "NORMAL", "+1", "+2" };
		int brightness = h3_menu_brightness_step(0);
		long index = profile_now(FALSE);
		struct h3_appearance a;
		char name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH], value[48];
		short k;

		profile_name_of(index, name, sizeof(name));
		h3_appearance_profile_get(index, &a);
		for (k = 0; k < NUMBER_OF_BASIC_PROFILE_ROWS; k++)
		{
			float top = y + 20.0f * (float)k;

			value[0] = 0;
			switch (k)
			{
			case _basic_profile_which: snprintf(value, sizeof(value), "%s", name[0] ? name : "NONE"); break;
			case _basic_profile_name:
				if (basic.naming)
					snprintf(value, sizeof(value), "%.*s[%c]%s", (int)basic.name_at, basic.name,
						basic.name[basic.name_at] ? basic.name[basic.name_at] : ' ', basic.name[basic.name_at] ? basic.name + basic.name_at + 1 : "");
				else
					snprintf(value, sizeof(value), "%s", name);
				break;
			case _basic_profile_model: snprintf(value, sizeof(value), "%s", a.model ? "ELITE" : "SPARTAN"); break;
			case _basic_profile_helmet: case _basic_profile_left: case _basic_profile_right: case _basic_profile_chest:
				armor_value(&a, (short)(k - _basic_profile_helmet), value, sizeof(value));
				break;
			case _basic_profile_emblem: snprintf(value, sizeof(value), "ICON %d", (int)a.emblem[0] + 1); break;
			case _basic_profile_emblem_background: snprintf(value, sizeof(value), "BACKGROUND %d", (int)a.emblem[1] + 1); break;
			case _basic_profile_brightness:
				snprintf(value, sizeof(value), "%s", brightness >= 0 && brightness <= 4 ? brightness_steps[brightness] : "NORMAL");
				break;
			}
			/* (PROFILE and the look's rows step with left and right: their arrows; NAME being typed none) */
			row_pointed_draw(k, x, top, 300.0f, focus == k, index != NONE || k <= _basic_profile_new || k == _basic_profile_brightness, labels[k],
				value[0] ? value : NULL, k == _basic_profile_which || k >= _basic_profile_model);
			/* (an armour colour: its swatch at the row's end) */
			if (k >= _basic_profile_primary && k <= _basic_profile_detail)
			{
				uint8_t const *c = a.colors[k - _basic_profile_primary];

				rect_draw(x + 300.0f - 48.0f, top + 3.0f, 40.0f, 14.0f, ((unsigned int)c[0] << 24) | ((unsigned int)c[1] << 16) | ((unsigned int)c[2] << 8) | 0xFFu);
			}
		}
		/* (the look as a card beside the rows: the armour's three colours, the emblem's numbers) */
		rect_draw(384.0f, y, 200.0f, 120.0f, ((unsigned int)a.colors[0][0] << 24) | ((unsigned int)a.colors[0][1] << 16) | ((unsigned int)a.colors[0][2] << 8) | 0xFFu);
		rect_draw(384.0f, y + 120.0f, 100.0f, 30.0f, ((unsigned int)a.colors[1][0] << 24) | ((unsigned int)a.colors[1][1] << 16) | ((unsigned int)a.colors[1][2] << 8) | 0xFFu);
		rect_draw(484.0f, y + 120.0f, 100.0f, 30.0f, ((unsigned int)a.colors[2][0] << 24) | ((unsigned int)a.colors[2][1] << 16) | ((unsigned int)a.colors[2][2] << 8) | 0xFFu);
		text_draw(TRUE, 16.0f, 392.0f, y + 8.0f, UI_ALIGN_LEFT, BASIC_WHITE, name[0] ? name : "No profile");
		text_draw(FALSE, 11.0f, 392.0f, y + 32.0f, UI_ALIGN_LEFT, BASIC_WHITE, a.model ? "Elite" : "Spartan");
		text_draw(FALSE, 10.0f, x + 8.0f, y + 20.0f * NUMBER_OF_BASIC_PROFILE_ROWS + 4.0f, UI_ALIGN_LEFT, BASIC_DIM,
			basic.naming ? "Type the name, or change each letter with up and down." : "Kept with the profile, as the Xbox 360's menus keep it.");
		break;
	}
	case _basic_screen_lobby:
	{
		boolean joined = h3_net_mode() == H3_NET_JOINED;
		struct h3_net_game game;
		short seconds = h3_net_seconds_to_start();
		struct basic_map const *map = basic.map >= 0 && basic.map < basic.map_count ? &basic.maps[basic.map] : NULL;
		char const *game_label = basic_games[basic.game].label;

		memset(&game, 0, sizeof(game));
		if (joined)
		{
			game_label = h3_net_game_get(&game) && game.map[0] ? host_game_label(&game) : "";
		}
		else
			lobby_game(&game);
		/* (the host's rows: a joined machine's are its host's, not pointed at) */
		if (joined)
		{
			row_draw(x, y, 300.0f, FALSE, FALSE, "GAME", game_label);
			row_draw(x, y + 22.0f, 300.0f, FALSE, FALSE, "MAP", !game.map[0] ? "" : map ? map->title : "");
		}
		else
		{
			row_pointed_draw(_basic_lobby_game, x, y, 300.0f, focus == _basic_lobby_game, TRUE, "GAME", game_label, TRUE);
			row_pointed_draw(_basic_lobby_map, x, y + 22.0f, 300.0f, focus == _basic_lobby_map, TRUE, "MAP", map ? map->title : "", FALSE);
		}
		{
			/* (the options: a joined machine's, its host's as sent; the bots are the host's own settings) */
			char value[32];
			char const *score_label = "SCORE TO WIN";
			short g, row = 2;

			for (g = 0; g < BASIC_GAMES; g++)
				if (!strcmp(basic_games[g].variant, game.variant))
					score_label = basic_games[g].score_label;
			snprintf(value, sizeof(value), "%ld", game.score_to_win);
			if (joined)
				row_draw(x, y + 22.0f * row++, 300.0f, FALSE, FALSE, score_label, !game.map[0] ? "" : value);
			else
				row_pointed_draw(_basic_lobby_score, x, y + 22.0f * row++, 300.0f, focus == _basic_lobby_score, TRUE, score_label, value, TRUE);
			if (game.time_limit)
				snprintf(value, sizeof(value), "%d MINUTE%s", (int)game.time_limit, game.time_limit == 1 ? "" : "S");
			else
				snprintf(value, sizeof(value), "NO LIMIT");
			if (joined)
			{
				row_draw(x, y + 22.0f * row++, 300.0f, FALSE, FALSE, "TIME LIMIT", !game.map[0] ? "" : value);
				row_draw(x, y + 22.0f * row++, 300.0f, FALSE, FALSE, "FRIENDLY FIRE", !game.map[0] ? "" : game.no_friendly_fire ? "DISABLED" :
					"ENABLED");
			}
			else
			{
				row_pointed_draw(_basic_lobby_time_limit, x, y + 22.0f * row++, 300.0f, focus == _basic_lobby_time_limit, TRUE, "TIME LIMIT", value,
					TRUE);
				row_pointed_draw(_basic_lobby_friendly_fire, x, y + 22.0f * row++, 300.0f, focus == _basic_lobby_friendly_fire, TRUE, "FRIENDLY FIRE",
					game.no_friendly_fire ? "DISABLED" : "ENABLED", TRUE);
			}
			if (!joined)
			{
				char const *skill = basic_skills[skill_index()];
				long c;

				if (mpbots_wanted_count() > 0)
					snprintf(value, sizeof(value), "%ld", mpbots_wanted_count());
				else
					snprintf(value, sizeof(value), "OFF");
				row_pointed_draw(_basic_lobby_bots, x, y + 22.0f * row++, 300.0f, focus == _basic_lobby_bots, TRUE, "BOTS", value, TRUE);
				for (c = 0; skill[c] && c < (long)sizeof(value) - 1; c++)
					value[c] = (char)(skill[c] >= 'a' && skill[c] <= 'z' ? skill[c] - 32 : skill[c]);
				value[c] = 0;
				row_pointed_draw(_basic_lobby_bot_skill, x, y + 22.0f * row++, 300.0f, focus == _basic_lobby_bot_skill, TRUE, "BOT SKILL", value, TRUE);
			}
			if (joined)
				row_draw(x, y + 22.0f * row, 300.0f, FALSE, FALSE, "START GAME", NULL);
			else
				row_pointed_draw(_basic_lobby_start, x, y + 22.0f * row, 300.0f, focus == _basic_lobby_start, TRUE, "START GAME", NULL, FALSE);
		}
		if (seconds > 0)
		{
			snprintf(line, sizeof(line), "Game starting in %d", (int)seconds);
			text_draw(FALSE, 11.0f, x + 8.0f, y + 186.0f, UI_ALIGN_LEFT, BASIC_WHITE, line);
		}
		else if (joined)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 186.0f, UI_ALIGN_LEFT, BASIC_TEXT, game.map[0] ? "The party leader starts the game." : "Joining the game...");
		/* (a game hosted for the game list: how its listing stands) */
		else if (h3_net_hosting_listed())
			text_draw(FALSE, 10.0f, x + 8.0f, y + 188.0f, UI_ALIGN_LEFT, BASIC_TEXT, h3_net_listing_line());
		if (map && !(joined && !game.map[0]))
		{
			snprintf(line, sizeof(line), "%s on %s", game_label, map->title);
			text_draw(FALSE, 11.0f, x + 8.0f, y + 210.0f, UI_ALIGN_LEFT, BASIC_TEXT, line);
			wrapped_draw(x + 8.0f, y + 228.0f, 52, 3, map->description);
		}
		roster_draw(384.0f, y);
		break;
	}
	case _basic_screen_theater:
	{
		struct h3_film_entry const *film = film_chosen();
		char name[64], when[64];

		name[0] = 0;
		if (film)
			film_name(film, name, sizeof(name));
		row_draw(x, y, 300.0f, focus == _basic_theater_film, TRUE, "FILM", film ? name : "NONE");
		row_draw(x, y + 22.0f, 300.0f, focus == _basic_theater_start, film && film->playable, "START FILM", NULL);
		row_draw(x, y + 44.0f, 300.0f, focus == _basic_theater_save, film && !film_saved(film), "SAVE FILM",
			film && film->folder == H3_FILM_RECENT && film_saved(film) ? "SAVED" : NULL);
		if (!film)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 78.0f, UI_ALIGN_LEFT, BASIC_DIM, basic.film_count ?
				"No film was selected. Select a film in the film list." : "No films yet: games played are recorded as films.");
		else
		{
			film_when(film, when, sizeof(when));
			snprintf(line, sizeof(line), "%s on %s", film_game(film), film_map(film));
			text_draw(FALSE, 11.0f, x + 8.0f, y + 78.0f, UI_ALIGN_LEFT, BASIC_WHITE, line);
			snprintf(line, sizeof(line), "%s  -  %d player%s  -  %s", when, (int)film->players, film->players == 1 ? "" : "s", film_kind(film));
			text_draw(FALSE, 10.0f, x + 8.0f, y + 96.0f, UI_ALIGN_LEFT, BASIC_TEXT, line);
			if (film->description[0])
				wrapped_width_draw(x + 8.0f, y + 114.0f, 484.0f, 2, 10.0f, BASIC_TEXT, film->description);
			if (film_unplayable(film))
				wrapped_width_draw(x + 8.0f, y + 146.0f, 484.0f, 2, 10.0f, 0xFFD27FFFu, film_unplayable(film));
		}
		break;
	}
	case _basic_screen_films:
		if (!basic.film_count)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "No films yet: games played are recorded as films.");
		list_draw(x, y, 500.0f, basic.film_count, focus, film_row);
		if (focus >= 0 && focus < basic.film_count && !note_shown())
		{
			struct h3_film_entry const *film = &basic.films[focus];
			char when[64];

			film_when(film, when, sizeof(when));
			snprintf(line, sizeof(line), "%s on %s  -  %s  -  %d player%s%s", film_game(film), film_map(film), when, (int)film->players,
				film->players == 1 ? "" : "s", film->clip ? "  -  a clip" : "");
			wrapped_width_draw(x + 8.0f, 380.0f, 484.0f, 2, 10.0f, film_unplayable(film) ? 0xFFD27FFFu : BASIC_DIM,
				film_unplayable(film) ? film_unplayable(film) : line);
		}
		break;
	case _basic_screen_maps:
		list_draw(x, y, 260.0f, basic.map_count, focus, map_row);
		if (focus >= 0 && focus < basic.map_count)
		{
			text_draw(FALSE, 12.0f, 340.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_WHITE, basic.maps[focus].title);
			/* (the interface font is wider than the overlay's small text: shorter lines) */
			if (basic.maps[focus].refused[0])
				wrapped_draw_in(340.0f, y + 26.0f, basic_overlay ? 40 : 30, 8, 10.0f, 0xFFD27FFFu, basic.maps[focus].refused);
			else
				wrapped_draw(340.0f, y + 26.0f, basic_overlay ? 40 : 30, 8, basic.maps[focus].description);
		}
		break;
	case _basic_screen_campaign:
		if (!basic.odst_level_count)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, halo3odst_mode_active() ?
				"No campaign levels in your ODST files." : "No campaign missions in your Halo 3 files.");
		list_draw(x, y, 260.0f, basic.odst_level_count, focus, odst_level_row);
		text_draw(FALSE, 10.0f, 340.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "Each level starts from its beginning, on Normal.");
		/* (split screen co-op: who plays, h3_coop.c) */
		{
			char line[96];
			short players = h3_coop_lobby_count();

			snprintf(line, sizeof(line), players > 1 ? "%d players, split screen." : "1 player.", (int)players);
			text_draw(FALSE, 10.0f, 340.0f, y + 22.0f, UI_ALIGN_LEFT, BASIC_WHITE, line);
			text_draw(FALSE, 10.0f, 340.0f, y + 38.0f, UI_ALIGN_LEFT, BASIC_DIM, "Controllers 2 to 4: A to join, B to leave.");
		}
		break;
	case _basic_screen_firefight:
		if (!basic.odst_arena_count)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "No Firefight maps in your ODST files.");
		list_draw(x, y, 260.0f, basic.odst_arena_count, focus, odst_arena_row);
		text_draw(FALSE, 10.0f, 340.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "Solo, on Normal. Dropships don't fly yet.");
		break;
	case _basic_screen_matchmaking:
	{
		struct h3_match_view view;
		char names[8][32], value[64];
		int leader = -1, members, k;
		boolean on;

		h3_match_view(&view);
		on = view.state == _h3_match_searching || view.state == _h3_match_found;
		snprintf(value, sizeof(value), "%s", view.state <= _h3_match_offline ? "LOCAL" : view.guest ? "XBOX LIVE (GUEST)" : "XBOX LIVE");
		row_pointed_draw(_basic_match_network, x, y, 300.0f, focus == _basic_match_network, TRUE, "NETWORK", value, FALSE);
		snprintf(value, sizeof(value), "%s", view.chosen != NONE && view.state >= _h3_match_member ? view.playlist : "NOT AVAILABLE");
		row_pointed_draw(_basic_match_playlist, x, y + 22.0f, 300.0f, focus == _basic_match_playlist, view.state == _h3_match_ready, "PLAYLIST", value,
			FALSE);
		/* (no playlist for these files: START MATCHMAKING opens ONLINE GAMES, so it's offered) */
		row_pointed_draw(_basic_match_start, x, y + 44.0f, 300.0f, focus == _basic_match_start,
			view.state == _h3_match_ready || view.state == _h3_match_no_playlists || (on && view.can_cancel),
			on ? "STOP SEARCHING" : "START MATCHMAKING", on && view.time[0] ? view.time : NULL, FALSE);
		wrapped_width_draw(x + 8.0f, y + 78.0f, 300.0f, 2, 10.0f, BASIC_DIM, view.playlist_line);
		wrapped_width_draw(x + 8.0f, y + 112.0f, 300.0f, 3, 11.0f, view.state >= _h3_match_ready ? BASIC_WHITE : BASIC_DIM, view.status);
		/* (while it searches, a tip - the search screen's on the 360: h3_online.c) */
		{
			char tip[DELTA_CONFIG_LINE_SIZE];

			if (on && h3_online_tip(0, tip, (int)sizeof(tip)))
			{
				text_draw(FALSE, 10.0f, x + 8.0f, y + 166.0f, UI_ALIGN_LEFT, BASIC_TEXT, "TIP");
				wrapped_width_draw(x + 8.0f, y + 182.0f, 300.0f, 3, 10.0f, BASIC_DIM, tip);
			}
		}
		/* (the party, as the 360's roster beside the lobby: its leader marked; none, this player) */
		text_draw(FALSE, 11.0f, 372.0f, y + 2.0f, UI_ALIGN_LEFT, BASIC_TEXT, "PARTY");
		members = h3_match_party(names, 8, &leader);
		if (members <= 0)
		{
			profile_name_of(profile_now(FALSE), names[0], sizeof(names[0]));
			if (!names[0][0])
				snprintf(names[0], sizeof(names[0]), "Player 1");
			members = 1;
			leader = 0;
		}
		for (k = 0; k < members; k++)
		{
			snprintf(line, sizeof(line), "%s%s", names[k], k == leader && members > 1 ? "  (Leader)" : "");
			text_draw(FALSE, 11.0f, 380.0f, y + 24.0f + 18.0f * (float)k, UI_ALIGN_LEFT, BASIC_WHITE, line);
		}
		break;
	}
	case _basic_screen_playlists:
		if (!h3_match_playlist_count())
			text_draw(FALSE, 11.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "No Halo 3 playlists are on now.");
		list_draw(x, y, 500.0f, h3_match_playlist_count(), focus, playlist_row);
		if (!note_shown())
		{
			char name[H3_MATCH_NAME], detail[H3_MATCH_LINE];

			h3_match_playlist(focus, name, sizeof(name), detail, sizeof(detail));
			wrapped_width_draw(x + 8.0f, 380.0f, 484.0f, 2, 10.0f, BASIC_DIM, detail);
		}
		break;
	case _basic_screen_friends:
		list_draw(x, y, 300.0f, (short)basic_social.count, focus, friend_row);
		if (focus >= 0 && focus < basic_social.count)
		{
			char detail[H3_SOCIAL_LINE + 96];

			h3_social_row_line(&basic_social.rows[focus], detail, (int)sizeof(detail));
			text_draw(FALSE, 12.0f, 380.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_WHITE, basic_social.rows[focus].name);
			wrapped_width_draw(380.0f, y + 26.0f, 200.0f, 8, 10.0f, BASIC_DIM, detail);
		}
		break;
	case _basic_screen_clan:
	{
		char title[64], detail[H3_SOCIAL_LINE + 96];

		h3_social_clan_title(title, (int)sizeof(title));
		text_draw(TRUE, 14.0f, x + 8.0f, y + 2.0f, UI_ALIGN_LEFT, BASIC_WHITE, title);
		list_draw(x, y + 30.0f, 300.0f, (short)basic_social.clan_count, focus, clan_row);
		h3_social_clan_line(focus >= 0 && focus < basic_social.clan_count ? &basic_social.clan_rows[focus] : NULL, detail,
			(int)sizeof(detail));
		wrapped_width_draw(380.0f, y + 34.0f, 200.0f, 8, 10.0f, BASIC_DIM, detail);
		break;
	}
	case _basic_screen_player:
	{
		char name[H3_SOCIAL_NAME], status[96];

		h3_social_card(name, (int)sizeof(name), status, (int)sizeof(status));
		text_draw(TRUE, 14.0f, x + 8.0f, y + 2.0f, UI_ALIGN_LEFT, BASIC_WHITE, name);
		wrapped_width_draw(x + 8.0f, y + 24.0f, 484.0f, 1, 10.0f, BASIC_DIM, status);
		list_draw(x, y + 50.0f, 300.0f, (short)basic_social.action_count, focus, action_row);
		if (focus >= 0 && focus < basic_social.action_count && !note_shown())
			wrapped_width_draw(x + 8.0f, 380.0f, 484.0f, 2, 10.0f, BASIC_DIM, h3_social_action_line(basic_social.actions[focus]));
		break;
	}
	case _basic_screen_browser:
		if (!basic.listed_count)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "Looking for games on the local network...");
		list_draw(x, y, 500.0f, (short)basic.listed_count, focus, game_row);
		break;
	case _basic_screen_direct:
	{
		char const *status = h3_net_address_status();

		list_draw(x, y, 500.0f, row_count(), focus, direct_row);
		/* (under the list: the line being typed and how; else what the join by address last said) */
		if (basic.address.on)
			text_draw(FALSE, 10.0f, x + 8.0f, 395.0f, UI_ALIGN_LEFT, BASIC_DIM, "Type the host's address or name, with :port if it has one. Up and down change a character.");
		else if (!note_shown())
			wrapped_width_draw(x + 8.0f, 380.0f, 484.0f, 2, 10.0f, BASIC_DIM, status[0] ? status :
				"Join a game by its host's address. An address is hidden once it is entered.");
		break;
	}
	case _basic_screen_online:
		if (!basic.online_count)
			text_draw(FALSE, 11.0f, x + 8.0f, y + 4.0f, UI_ALIGN_LEFT, BASIC_DIM, "No Halo 3 games on the game list.");
		list_draw(x, y, 500.0f, (short)basic.online_count, focus, online_row);
		/* (under the list: the password being typed, else - no note up - the focused game's line; each wrapped) */
		if (basic.password.on)
		{
			char shown[3 * H3_NET_PASSWORD_LENGTH + 8];

			h3_net_password_shown(&basic.password, shown, sizeof(shown));
			snprintf(line, sizeof(line), "PASSWORD  %s", shown);
			text_draw(FALSE, 11.0f, x + 8.0f, 380.0f, UI_ALIGN_LEFT, BASIC_WHITE, line);
			text_draw(FALSE, 10.0f, x + 8.0f, 395.0f, UI_ALIGN_LEFT, basic.password.wrong ? 0xFFD27FFFu : BASIC_DIM,
				basic.password.wrong ? "Wrong password. Try again." : "Type the password, or change each character with up and down.");
		}
		else if (!note_shown())
		{
			char detail[BASIC_NOTE];

			wrapped_width_draw(x + 8.0f, 380.0f, 484.0f, 2, 10.0f, BASIC_DIM, online_line(focus, detail, sizeof(detail)));
		}
		break;
	}
	/* (a note: one line where it fits, as before; a longer one - a refusal's reason, a game's files line - on two) */
	if (note_shown() && !basic.password.on)
	{
		if (text_width(11.0f, basic.note) <= 484.0f)
			text_draw(FALSE, 11.0f, x + 8.0f, 388.0f, UI_ALIGN_LEFT, 0xFFD27FFFu, basic.note);
		else
			wrapped_width_draw(x + 8.0f, 380.0f, 484.0f, 2, 10.0f, 0xFFD27FFFu, basic.note);
	}
	{
		float px = x;

		if (!(basic.screen == _basic_screen_lobby && h3_net_mode() == H3_NET_JOINED))
			px = prompt_draw(px, 420.0f, UI_BUTTON_A, "ENTER", basic.screen == _basic_screen_browser || basic.screen == _basic_screen_online ||
				(basic.screen == _basic_screen_direct && (basic.address.on || focus > 0)) ? "Join Game" : basic.naming ? "Done" : "Select");
		/* (the main screen is the main menu: no B there - but a console's picker, its Other Games) */
		if (basic.screen == _basic_screen_main && BASIC_GAME_PICKER)
			prompt_draw(px, 420.0f, UI_BUTTON_B, "ESC", "Other Games");
		else if (basic.screen != _basic_screen_main)
			prompt_draw(px, 420.0f, UI_BUTTON_B, "ESC", basic.screen == _basic_screen_lobby ? "Leave" :
				basic.naming || basic.password.on || basic.address.on || (basic.screen == _basic_screen_direct && h3_net_address_looking()) ?
				"Cancel" : basic.screen == _basic_screen_matchmaking && match_can_cancel() ? "Stop Searching" : "Back");
	}
	/* (a refused join's reason: a dialog over the screen, its lines wrapped, until A or B reads it) */
	if (basic.dialog_on)
	{
		char const *at = basic.dialog;
		/* (below the title, which is drawn taller than its 14 units: the first line was drawn under it) */
		float top = 194.0f;
		long lines = 0;

		rect_draw(0.0f, 0.0f, 640.0f, 480.0f, 0x00000090u);
		rect_draw(110.0f, 150.0f, 420.0f, 170.0f, 0x0B1A30F8u);
		rect_draw(110.0f, 150.0f, 420.0f, 1.0f, BASIC_LINE);
		rect_draw(110.0f, 319.0f, 420.0f, 1.0f, BASIC_LINE);
		/* (over the screen: its targets alone, a click on it its OK) */
		basic_pointer.count = 0;
		h3_pointer_add(&basic_pointer, _basic_target_dialog, 0, 110.0f, 150.0f, 530.0f, 320.0f);
		text_draw(TRUE, 14.0f, 126.0f, 160.0f, UI_ALIGN_LEFT, BASIC_WHITE, basic.dialog_title ? basic.dialog_title : JOIN_FAILED_TITLE);
		/* (each of the reason's lines, wrapped; an empty line between its parts) */
		while (*at && lines < 7)
		{
			char part[BASIC_NOTE];
			long length = (long)strcspn(at, "\n");

			snprintf(part, sizeof(part), "%.*s", (int)length, at);
			if (part[0])
				lines += wrapped_width_draw(126.0f, top + 14.0f * (float)lines, 388.0f, 7 - lines, 10.0f, BASIC_TEXT, part);
			at += length;
			if (*at == '\n')
			{
				at++;
				if (*at == '\n')
					lines++;
			}
		}
		prompt_draw(126.0f, 298.0f, UI_BUTTON_A, "ENTER", "OK");
	}
	/* (a question: the same dialog, its message wrapped and its answers as rows) */
	else if (basic_choice.open)
	{
		float px;
		long lines;
		short k;

		rect_draw(0.0f, 0.0f, 640.0f, 480.0f, 0x00000090u);
		rect_draw(110.0f, 150.0f, 420.0f, 170.0f, 0x0B1A30F8u);
		rect_draw(110.0f, 150.0f, 420.0f, 1.0f, BASIC_LINE);
		rect_draw(110.0f, 319.0f, 420.0f, 1.0f, BASIC_LINE);
		text_draw(TRUE, 14.0f, 126.0f, 160.0f, UI_ALIGN_LEFT, BASIC_WHITE, basic_choice.title);
		lines = wrapped_width_draw(126.0f, 194.0f, 388.0f, 3, 10.0f, BASIC_TEXT, basic_choice.message);
		(void)lines;
		/* (over the screen: its answers' targets alone) */
		basic_pointer.count = 0;
		for (k = 0; k < basic_choice.count; k++)
		{
			row_draw(126.0f, 236.0f + 20.0f * (float)k, 200.0f, k == basic_choice.focus, TRUE, basic_choice.words[k], NULL);
			h3_pointer_add(&basic_pointer, _basic_target_answer, k, 126.0f, 236.0f + 20.0f * (float)k, 326.0f, 256.0f + 20.0f * (float)k);
		}
		px = prompt_draw(126.0f, 298.0f, UI_BUTTON_A, "ENTER", "Select");
		prompt_draw(px, 298.0f, UI_BUTTON_B, "ESC", basic_choice.words[basic_choice.count - 1]);
	}
	return TRUE;
}

/* (halo2_mode.c, for ui_widget.c, each frame) the mouse, while this front end is on the screen: TRUE when it took it.
A hover focuses the row under it, as the d-pad moves the focus (Halo 3's own lists, c_gui_list_widget::
set_focused_item_index: the focus is the list's one selection, its scroll following it); a left click presses A on
it - on a setting's arrows, left or right - as the focused item's A is handled (c_gui_screen_widget::
handle_controller_input_message, handle_focused_widget_selected); a right click is B, the wheel up and down (the
list's tab up and down, c_gui_list_widget::handle_tab_direction). Nothing points while a NAME, a password or an
address is typed but the prompts */
boolean h3_menu_basic_pointer_take(struct halo_ui_pointer *pointer)
{
	struct h3_pointer_target const *t;
	boolean typing = (basic.screen == _basic_screen_profile && basic.naming) || basic.password.on || basic.address.on;
	short k;
	float ux;

	if (!h3_menu_basic_shown() || !h3_pointer_shown(&basic_pointer))
		return FALSE;
#if BASIC_CONTROLS_PAGE
	/* (the controls page over this screen takes the pointer itself) */
	if (menu_controls_up())
		return FALSE;
#endif
	if (pointer->moved && !typing && (t = h3_pointer_at(&basic_pointer, pointer->x, pointer->y, NULL)) != NULL)
	{
		if (t->kind == _basic_target_row && basic.focus[basic.screen] != (short)t->value)
			basic.focus[basic.screen] = (short)t->value;
		else if (t->kind == _basic_target_answer && basic_choice.open)
			basic_choice.focus = (short)t->value;
	}
	if (pointer->left_clicks)
		h3_pointer_dump(&basic_pointer, "basic", pointer->click_x, pointer->click_y);
	if (pointer->left_clicks && (t = h3_pointer_at(&basic_pointer, pointer->click_x, pointer->click_y, &ux)) != NULL)
	{
		switch (t->kind)
		{
		case _basic_target_row:
		{
			int step = h3_pointer_arrow_step(t, ux);

			if (typing)
				break;
			basic.focus[basic.screen] = (short)t->value;
			h3_pointer_press(&basic_pointer, step < 0 ? _basic_left : step > 0 ? _basic_right : _basic_accept);
			break;
		}
		case _basic_target_answer:
			basic_choice.focus = (short)t->value;
			h3_pointer_press(&basic_pointer, _basic_accept);
			break;
		case _basic_target_dialog:
		case _basic_target_accept:
			h3_pointer_press(&basic_pointer, _basic_accept);
			break;
		case _basic_target_back:
			h3_pointer_press(&basic_pointer, _basic_back);
			break;
		}
	}
	if (pointer->right_clicks)
		h3_pointer_press(&basic_pointer, _basic_back);
	for (k = 0; !typing && k < ABS(pointer->wheel_steps) && k < 4; k++)
		h3_pointer_press(&basic_pointer, pointer->wheel_steps > 0 ? _basic_up : _basic_down);
	h3_pointer_used(pointer);
	return TRUE;
}

int h3_menu_basic_choice_open(char const *title, char const *message, char const *const *words, int count)
{
	int k;

	if (!h3_menu_basic_active() || count < 1 || count > 3)
		return 0;
	snprintf(basic_choice.title, sizeof(basic_choice.title), "%s", title);
	snprintf(basic_choice.message, sizeof(basic_choice.message), "%s", message);
	for (k = 0; k < count; k++)
		snprintf(basic_choice.words[k], sizeof(basic_choice.words[k]), "%s", words[k]);
	if (!basic_choice.open)
		platform_log("h3 menu: basic: asked: %s", title);
	if (!basic_choice.open || basic_choice.count != count)
		basic_choice.focus = 0;
	basic_choice.count = (short)count;
	basic_choice.answer = NONE;
	basic_choice.open = TRUE;
	return 1;
}

int h3_menu_basic_choice_answer(void)
{
	return basic_choice.open ? NONE : basic_choice.answer;
}

void h3_menu_basic_choice_text(char const *message)
{
	if (basic_choice.open)
		snprintf(basic_choice.message, sizeof(basic_choice.message), "%s", message);
}

void h3_menu_basic_choice_close(void)
{
	basic_choice.open = FALSE;
	basic_choice.answer = NONE;
}

#endif
