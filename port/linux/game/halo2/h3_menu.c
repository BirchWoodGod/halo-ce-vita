/*
H3_MENU.C

Halo 3's front end from the player's Xbox 360 mainmenu.map: with Halo 3 mode
on and no mission asked for (HALO_H3_START_MISSION), this engine's main menu
asks for the main menu's level (levels\ui\mainmenu\mainmenu, made by
h3_level.c), whose camera follows the menu's own script: on the main menu
its three camera tracks (camera_path_main1..3, relative to a cutscene flag),
in a lobby that lobby's camera points (campaign, matchmaking, custom_games,
editor, theater) and its actors alone - and over it, in the HUD's place,
Halo 3's own screens are drawn from the map's gui tags:

- main menu (ui\halox\main_menu\main_menu): CAMPAIGN, MATCHMAKING, CUSTOM
  GAMES, FORGE, THEATER;
- Forge: its lobby (pregame_lobby_mapeditor: MAP, START FORGE - the map
  started as a local game: this engine's Forge editor is Halo: CE's alone);
  Theater: its lobby (pregame_lobby_theater: no films);
- the settings pane inside the start menu's frame (ui\halox\start_menu\
  start_menu), each screen placed by its own widescreen bounds (from the
  frame's middle; a pane's its template's);
- campaign: its lobby (pregame_lobby_campaign: MISSION, DIFFICULTY, START
  GAME - each picked on its own screen, the missions' names and descriptions
  from the disc's maps\info\*.mapinfo), then the level is started at that
  difficulty; matchmaking: its lobby shown (nothing starts);
- custom games: the multiplayer lobby (GAME, MAP, START GAME), the game
  and the map picked on a selection screen; START GAME sets the variant
  (this engine's of that name) and starts the map.

What is read, with h3_cache.c's translation (MCC's layout; the gui groups'
layouts are the same on both, Assembly's public plugins: scn3, grup, lst3,
skn3, dsrc, bmp3, wigl): a screen's groups (and their parent grup's and the
screen template's), each group's bitmaps, texts and lists (their widescreen
bounds: top, left, bottom, right of a 1152 x 640 frame), a list's skin (its
own or its lst3's) and datasource (dsrc: string id values), the wigl's text
colour presets. Strings are read from the map file itself (the locale
section h3_cache does not read): matg's English locale (+0x1BC: its string
count, data size, index and data addresses) and each unic's English range
(+0x20) - read on the retail disc, offsets as Assembly's plugins give them.

Not Halo 3's (stated): the text is this engine's interface font (Halo 3's
fonts are in maps\fonts\font_package.bin, not read yet); the widgets'
animations (fades, slides) are not played - the focused list item shows its
skin's bar, its text the "hilite" colour; no sounds; the lobby's roster,
the map and level pictures (maps\images\*.blf) are not drawn; the custom game
is started on this machine as a level with the variant (no lobby on the
network).

B on the main menu keeps it up: it is Halo 3 mode's main menu, as Halo 2
mode's is (another game is picked from the Guide's SWITCH).
HALO_H3_MENU=0: no front end (Halo 3 mode starts 005_intro as before).
HALO_TEST_H3_MENU="u,d,a,b,w,...": scripted presses (w: none), one each 1.5 s
(HALO_TEST_H3_MENU_STEP_MS) from the menu's fourth second (tests: these go to
this front end alone, never to this engine's menus or its Guide).
*/

#include "halo_console_features.h"
#include "halo_port_features.h"
#include "cseries.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "h3_sound.h"
#include "h2_animation.h"
#include "h3_animation.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "input/input.h"
#include "interface/interface.h"
#include "main/main.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "bitmaps/bitmap_group.h"
#include "text/draw_string.h"
#include "text/font_group.h"
#include "game/players.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "saved games/player_profile.h"
#include "h3_font.h"
#include "h3_frame.h"
#include "h3_net.h"
#include "h3_match.h"
#include "h3_coop.h"
#include "h3_online.h"
#include "../../src/delta_services/delta_config_files.h"
#include "halo_join_reasons.h"
#include "h2_nameplate.h"

/* (the roster bar's nameplates: roster_unfocused_ui's images on the 360's files) */
#define H3M_NAMEPLATE_BARS 4
#include "h3_appearance.h"
#include "../title_profile.h"
#include "../appearance_sync.h"
#include "player_models.h"
#include "../../src/controller_layout.h"
#include "halo2_mode.h"
#include "mpbots.h"
#include "../../src/port_folders.h"
#include "../../src/forge_store.h"
#include "../halo3/h3_level_names.h"
#include "workshop_map_list.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"
#include "camera/director.h"
#include "math/real_math.h"
#include "objects/objects.h"
#include "bink/bink_playback.h"
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
char *realpath(char const *path, char *resolved);
extern real bink_playback_crop_aspect;
#include "render/render_cameras_internal.h"
#if defined(HALO_GAME_BROWSER)
#include "../../src/browser.h"
#include "../../src/delta_services/adapters/delta_adapters.h"
#include "titles.h"
long player_models_first_profile(void);
#endif
char const *network_game_client_refusal(void);

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

boolean h3_menu_scene(void);
short h3_menu_camera_track(float *frame);
int h3_menu_draw(void);
void h3_menu_update(void);
boolean h3_menu_wanted(void);
#include "h3_loading.h"
#include "h3_armor.h"
#include "h3_menu_pointer.h"
boolean h3_menu_pointer_take(struct halo_ui_pointer *pointer);
short h3_outside_objects_find(long *result, short maximum, boolean (*unmarked)(long object_index), boolean (*mark)(long object_index));
boolean halo3_mode_active(void);
/* (h3_menu_scene.c: the scene's life - its explosions, banshees and cruisers) */
void h3_menu_scene_update(void);
void h3_menu_scene_draw(void);
void h3_menu_scene_read(struct h3_cache *cache);
short h3_menu_camera_track(float *frame);
const char *platform_folder(enum port_folder folder);

#if defined(HALO_VITA) || defined(HALO_GXM_NULL)

void h3_menu_campaign_saved(char const *mission, short difficulty) { (void)mission; (void)difficulty; }
void h3_menu_return_to_forge_lobby(boolean wanted) { (void)wanted; }

short h3_outside_objects_find(long *result, short maximum, boolean (*unmarked)(long object_index), boolean (*mark)(long object_index))
{
	(void)result; (void)maximum; (void)unmarked; (void)mark;
	return 0;
}

boolean h3_menu_scene(void) { return FALSE; }
boolean h3_menu_main_up(void) { return FALSE; }
short h3_menu_online_where(void) { return 0; }
boolean h3_menu_object_light(real_point3d const *position, real_vector3d *direction, float *light, float *ambient) { (void)position; (void)direction; (void)light; (void)ambient; return FALSE; }
boolean h3_menu_flag_at(real_point3d const *position) { (void)position; return FALSE; }
void h3_menu_actor_held(char const *name, float const *position) { (void)name; (void)position; }
short h3_menu_camera_track(float *frame) { (void)frame; return NONE; }
int h3_menu_draw(void) { return FALSE; }
boolean h3_menu_pointer_take(struct halo_ui_pointer *pointer) { (void)pointer; return FALSE; }
/* (the basic front end's SCREEN BRIGHTNESS: the picture as drawn, no settings pane to keep it) */
int h3_menu_brightness_step(int delta) { (void)delta; return 2; }
/* (no front end drawn from mainmenu.map in these builds: the basic one, h3_menu_basic.c, is Halo 3's, and the lobby's
network game under it is run here as the full front end runs it) */
void h3_menu_update(void)
{
#if !defined(HALO_GXM_NULL)
	h3_net_update();
#endif
}

boolean h3_menu_wanted(void)
{
#if defined(HALO_GXM_NULL)
	return FALSE;
#else
	char const *setting = getenv("HALO_H3_MENU");

	return !(setting && !atoi(setting));
#endif
}
int h3_menu_choice_open(char const *title, char const *message, char const *const *words, int count) { (void)title; (void)message; (void)words; (void)count; return 0; }
int h3_menu_choice_answer(void) { return NONE; }
void h3_menu_choice_text(char const *message) { (void)message; }
void h3_menu_choice_close(void) {}
boolean h3_loading_level_begin(char const *name) { (void)name; return FALSE; }
boolean h3_loading_active(void) { return FALSE; }
void h3_loading_draw(float progress) { (void)progress; }
void h3_loading_end(void) {}
void h3_loading_level_gone(char const *name) { (void)name; }

#else

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

void platform_log(char const *format, ...);
void platform_contiguous_side_begin(void);
void platform_contiguous_side_end(void);
unsigned long system_milliseconds(void);
char const *h3_maps_directory_of(char const *name);
void h3_bitmaps_read_rgba(struct h3_cache *cache, long const *tags, long count, unsigned char **pixels, unsigned long *widths,
	unsigned long *heights);
void h3_bitmap_free(unsigned char *pixels);
void h3_bitmap_image_read_rgba(struct h3_cache *cache, long tag, long image, unsigned char **pixels, unsigned long *width,
	unsigned long *height);
void director_script_camera(boolean scripted);
void scripted_camera_set_camera_point_absolute(real_point3d const *position, real_vector3d const *forward, real_vector3d const *up,
	real field_of_view, word transition_time);
long halo_screen_width(void);

/* ---------- constants */

/* (the menu scene's far clip distance: its sky shell's radius is about 8800) */
#define H3M_FAR_CLIP 12000.0f

enum
{
	H3M_FRAME_WIDTH = 1152,
	H3M_FRAME_HEIGHT = 640,
	H3M_MAXIMUM_BITMAPS = 40,
	H3M_MAXIMUM_TEXTS = 64,
	H3M_MAXIMUM_LISTS = 3,
	H3M_MAXIMUM_ROWS = 32,
	H3M_MAXIMUM_TEXTURES = 96,
	H3M_MAXIMUM_SEQUENCES = 12,
	H3M_MAXIMUM_FRAMES = 32,
	H3M_MAXIMUM_STRINGS = 4400,
	H3M_MAXIMUM_CAMERAS = 32,
	H3M_MAXIMUM_ANIMATIONS = 320,
	H3M_MAXIMUM_COLLECTIONS = 64,
	H3M_MAXIMUM_KEYS = 8,
	H3M_MAXIMUM_PICTURES = 24,
	H3M_TEXT = 256,
	H3M_REPEAT_FIRST_MS = 400,
	H3M_REPEAT_MS = 150,
	H3M_STICK_PUSH = 20000,
	/* (the stick let go only back under this, so a stick resting near the
	push is not pressed again and again) */
	H3M_STICK_LET_GO = 12000,
	/* (the lobbies' camera scripts, read from the scenario's script: "camera_set X_in 0, camera_set
	X 11" - the fly in takes 11 ticks -, a second later "camera_set X_path_02 700", and every
	"sleep_ui 250" the next point, 700 ticks each: the camera eases towards a point it never
	reaches, a slow drift. Before: 1.5 s in, 14 s a leg, each leg flown to its end) */
	H3M_CAMERA_IN_MS = 367,
	H3M_CAMERA_FIRST_LEG_MS = 1000,
	H3M_CAMERA_LEG_FLIGHT_MS = 23333,
	/* (a screen left is drawn this long, its transition out: the black curtain's - black_fade's -
	"transition from" ends at 360 ms; the scene is changed under it, at its darkest) */
	H3M_LEAVE_MS = 360,
	H3M_SCENE_SWAP_MS = 240,
	H3M_CROSSFADE_MS = 400,
	H3M_CAMERA_LEG_MS = 8333,
};

enum
{
	_h3m_screen_main,
	_h3m_screen_difficulty,
	_h3m_screen_level,
	_h3m_screen_lobby,
	_h3m_screen_selection,
	_h3m_screen_selection_map,
	_h3m_screen_settings,
	/* (the settings pane's sub-panes, in its sidebar's order) */
	_h3m_screen_settings_controls,
	_h3m_screen_settings_appearance,
	_h3m_screen_settings_voice,
	_h3m_screen_settings_display,
	/* (the start menu's frame around the settings panes: drawn under them, never focused) */
	_h3m_screen_start_menu,
	/* (the Forge and Theater lobbies: the main menu's FORGE and THEATER) */
	_h3m_screen_lobby_forge,
	_h3m_screen_lobby_theater,
	/* (the campaign lobby: the main menu's CAMPAIGN - its mission and difficulty picked from it) */
	_h3m_screen_lobby_campaign,
	/* (the matchmaking lobby: shown - its Earth, its rows -, matchmaking itself not offered) */
	_h3m_screen_lobby_matchmaking,
	/* (the game controls' BUTTON LAYOUT and STICK LAYOUT: the controller's picture and its labels) */
	_h3m_screen_settings_button,
	_h3m_screen_settings_stick,
	/* (the appearance pane's ARMOR, COLORS and EMBLEM: the player's look, kept with the profile) */
	_h3m_screen_settings_model,
	_h3m_screen_settings_colors,
	_h3m_screen_settings_emblem,
	/* (a lobby's SWITCH LOBBY - its list of the five lobbies - and NETWORK - SELECT NETWORK MODE: Xbox LIVE, System
	Link, Local; Local alone offered here) */
	_h3m_screen_switch_lobby,
	_h3m_screen_network,
	/* (Halo 3's dialog - the matchmaking lobby's SWITCH NETWORK? on Local: YES / NO) */
	_h3m_screen_dialog,
	/* (System Link: SELECT NETWORK MODE > SYSTEM LINK > FIND GAME... - SYSTEM LINK GAMES, the LAN's games; the custom games
	lobby's X - OPTIONS, the game's options and the bots: h3_net.c) */
	_h3m_screen_browser,
	_h3m_screen_options,
	/* (matchmaking on Delta - h3_match.c -: the lobby's PLAYLIST, SELECT MATCHMAKING PLAYLIST (the selection screen);
	START MATCHMAKING's search, the 360's own searching screen over the lobby) */
	_h3m_screen_playlists,
	_h3m_screen_searching,
	/* (Y: the friends list - the selection screen -, A on a row the player's card - Halo 3's player select screen:
	h3_menu_social.inc) */
	_h3m_screen_friends,
	_h3m_screen_player,
	/* (the friends list's clan row: the clan's roster, or the clans that recruited the player - the selection screen) */
	_h3m_screen_clan,
	/* (the Theater lobby's FILM: SELECT FILM, the selection screen with the films' categories and films -
	h3_menu_theater.inc) */
	_h3m_screen_selection_film,
	/* (the start menu's HEADQUARTERS: the tab beside SETTINGS - LB / RB -, its rows the 360's, its first
	the message of the day: h3_online.c) */
	_h3m_screen_hq,
	NUMBER_OF_H3M_SCREENS
};

static char const *const h3m_screen_tags[NUMBER_OF_H3M_SCREENS] =
{
	"ui\\halox\\main_menu\\main_menu",
	"ui\\halox\\campaign\\campaign_select_difficulty",
	"ui\\halox\\campaign\\campaign_select_level",
	"ui\\halox\\pregame_lobby\\pregame_lobby_multiplayer",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\start_menu\\panes\\settings\\start_menu_settings",
	"ui\\halox\\start_menu\\panes\\settings_controls\\start_menu_settings_controls",
	"ui\\halox\\start_menu\\panes\\settings_appearance\\start_menu_settings_appearance",
	"ui\\halox\\start_menu\\panes\\settings_voice\\start_menu_settings_voice",
	"ui\\halox\\start_menu\\panes\\settings_display\\start_menu_settings_display",
	"ui\\halox\\start_menu\\start_menu",
	"ui\\halox\\pregame_lobby\\pregame_lobby_mapeditor",
	"ui\\halox\\pregame_lobby\\pregame_lobby_theater",
	"ui\\halox\\pregame_lobby\\pregame_lobby_campaign",
	"ui\\halox\\pregame_lobby\\pregame_lobby_matchmaking",
	"ui\\halox\\start_menu\\panes\\settings_controls_button\\start_menu_settings_controls_button",
	"ui\\halox\\start_menu\\panes\\settings_controls_thumbstick\\start_menu_settings_controls_thumbstick",
	"ui\\halox\\start_menu\\panes\\settings_appearance_model\\start_menu_settings_appearance_model",
	"ui\\halox\\start_menu\\panes\\settings_appearance_colors\\start_menu_settings_appearance_colors",
	"ui\\halox\\start_menu\\panes\\settings_appearance_emblem\\start_menu_settings_appearance_emblem",
	"ui\\halox\\pregame_lobby\\switch_lobby\\pregame_switch_lobby",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\dialog\\dialog",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\matchmaking\\matchmaking_searching",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\common\\player_select\\player_select",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\pregame_lobby\\selection\\pregame_selection",
	"ui\\halox\\start_menu\\panes\\hq\\start_menu_headquarters",
};

/* this engine's controls page (menu_controls.c), where the build has it */
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_CONTROLS)
#define H3M_CONTROLS_PAGE 1
#define H3M_CONTROLS_PAGE_ROW 7
boolean menu_controls_open(int game, int device, boolean mouse_settings);
boolean menu_controls_up(void);
#else
#define H3M_CONTROLS_PAGE 0
#endif

/* the settings pane's sidebar (its datasource sidebar_items: each row's name, its description's) */
static char const *const h3m_settings[][2] =
{
	{ "controls_settings", "controls_description" }, { "appearance", "appearance_description" },
	{ "voice_settings", "voice_description" }, { "display_settings", "display_description" },
};

/* HEADQUARTERS' sidebar (its datasource sidebar_items: each row's name, its display group's text) and
each row's display group: the first, Bungie's, shows the news title and the message of the day */
static char const *const h3m_hq[][2] =
{
	{ "file_share_bungie", "" }, { "shared_files", "file_share_description" }, { "screenshot", "screenshots_description" },
	{ "transfers", "downloads_description" }, { "marketplace", "marketplace_description" }, { "bnet_pro", "bnet_pro_description" },
};
static char const *const h3m_hq_groups[NUMBEROF(h3m_hq)] =
{
	"bungie_recommends", "shared_files", "screenshots", "transfers", "marketplace", "bnet_pro",
};

/* the sub-panes' sidebars (each one's datasource sidebar_items, mainmenu.map: a row's name,
its display group's text - read-only here: their spinners' values are not shown or set) */
static char const *const h3m_settings_controls[][2] =
{
	{ "look_inversion", "look_inversion_description" }, { "look_sensitivity", "look_sensitivity_description" },
	{ "button_layout", "button_layout_description" }, { "joystick_layout", "joystick_layout_description" },
	{ "look_centering", "look_centering_description" }, { "crouch_lock", "crouch_lock_description" },
	{ "camera_settings", "camera_description" },
#if H3M_CONTROLS_PAGE
	/* (this engine's own row, after the disc's: its controls page on Halo 3's keys and the mouse - menu_controls.c;
	no string of the disc's has these names, and a row with none shows its name) */
	{ "KEYBOARD / MOUSE", "Change Halo 3's keys and the mouse's settings." },
#endif
};
static char const *const h3m_settings_appearance[][2] =
{
	{ "service_tag", "service_tag_keyboard_description" }, { "model", "model_description" }, { "emblem", "emblem_description" },
	{ "colors", "colors_description" }, { "gender", "gender_description" },
};
static char const *const h3m_settings_voice[][2] =
{
	{ "voice_mute", "voice_setting_description" }, { "voice_matchmaking", "voice_setting_description" },
	{ "voice_proximity", "voice_setting_description" }, { "voice_guide", "voice_guide_description" },
};
static char const *const h3m_settings_display[][2] =
{
	{ "display_subtitles", "display_setting_description" }, { "display_brightness", "display_setting_description" },
};

enum
{
	H3M_PANES = 5,
	H3M_PANE_ROWS = 8,
	/* (the panes with rows of their own: the five, the appearance's ARMOR, COLORS, EMBLEM and HEADQUARTERS) */
	H3M_PANE_SLOTS = 9,
	_h3m_slot_settings = 0, _h3m_slot_controls, _h3m_slot_appearance, _h3m_slot_voice, _h3m_slot_display,
	_h3m_slot_model, _h3m_slot_colors, _h3m_slot_emblem, _h3m_slot_hq,
	H3M_MAXIMUM_OPTIONS = 96,
};

static boolean h3m_emblem_changed;

/* the service tag being changed (A on the appearance pane's SERVICE TAG row): which of its four
characters - a letter, then three digits, as Halo 3's tags are -, and the tag before */
static struct
{
	boolean on;
	short caret;
	char before[8];
} h3m_tag_edit;

/* (the EMBLEM pane as its two lists of icons; HALO_H3_MENU_EMBLEM_LISTS=0: the older three spinner rows) */
static boolean emblem_lists_on(void)
{
	return !(getenv("HALO_H3_MENU_EMBLEM_LISTS") && !atoi(getenv("HALO_H3_MENU_EMBLEM_LISTS")));
}

/* a pane's slot (its rows' texts, values and spinners), NONE if not one with rows */
static short pane_slot(short screen)
{
	if (screen >= _h3m_screen_settings && screen < _h3m_screen_settings + H3M_PANES)
		return (short)(screen - _h3m_screen_settings);
	if (screen >= _h3m_screen_settings_model && screen <= _h3m_screen_settings_emblem)
		return (short)(_h3m_slot_model + screen - _h3m_screen_settings_model);
	if (screen == _h3m_screen_hq)
		return _h3m_slot_hq;
	return NONE;
}

/* each sub-pane's rows' values as a new profile has them (the strings' names in the pane's own
strings; NULL: a row without one). This port keeps none of Halo 3's settings: the defaults are
shown, as the 360's pane shows them in its second column - a STAND-IN for the profile's */
static char const *const h3m_settings_values[H3M_PANES][H3M_PANE_ROWS] =
{
	{ NULL },
	{ "look_inversion_normal", "2", "button_layout_standard", "joystick_layout_standard", "look_centering_off", "crouch_lock_on", NULL },
	{ NULL },
	{ "voice_mute_off", "voice_matchmaking_all", "voice_proximity_speaker", NULL },
	{ "display_subtitles_auto", NULL },
};

/* a settings pane's rows (the pane: its screen less _h3m_screen_settings), NULL if not one */
static char const *const (*pane_rows(short screen, short *count))[2]
{
	switch (screen)
	{
	case _h3m_screen_settings: *count = (short)NUMBEROF(h3m_settings); return h3m_settings;
	case _h3m_screen_settings_controls: *count = (short)NUMBEROF(h3m_settings_controls); return h3m_settings_controls;
	case _h3m_screen_settings_appearance: *count = (short)NUMBEROF(h3m_settings_appearance); return h3m_settings_appearance;
	case _h3m_screen_settings_voice: *count = (short)NUMBEROF(h3m_settings_voice); return h3m_settings_voice;
	case _h3m_screen_settings_display: *count = (short)NUMBEROF(h3m_settings_display); return h3m_settings_display;
	case _h3m_screen_hq: *count = (short)NUMBEROF(h3m_hq); return h3m_hq;
	}
	*count = 0;
	return NULL;
}

/* each screen's group shown of those initially hidden (group flag 3), and its legend (bkey) */
static char const *const h3m_screen_groups[NUMBER_OF_H3M_SCREENS] = { NULL, NULL, NULL, NULL, "gametype_image", "map_image", "*", "*", "*",
	"*", "*", NULL, NULL, NULL, NULL, NULL, "*", "*", "*", "*", "*", NULL,
	/* (SELECT NETWORK MODE - the selection screen's network_mode group, its picture) */
	"network_mode", NULL, "network_mode", NULL, "hopper_image", NULL, "network_mode", NULL, "network_mode",
	/* (SELECT FILM: its two hidden groups read, film_category_image shown with the categories focused, film_image with
	a film - h3mf_group_shown) */
	"*",
	/* (HEADQUARTERS) */
	"*" };
static char const *const h3m_screen_legends[NUMBER_OF_H3M_SCREENS] =
{
	"main_menu_offline", "a_select_b_back", "a_select_b_back", "pregame_lobby_offline", "a_select_b_cancel", "a_select_b_cancel",
	"a_select_b_back", "a_select_b_done", "a_select_b_done", "a_select_b_done", "a_select_b_done", NULL,
	"pregame_lobby_offline", "pregame_lobby_offline", "pregame_lobby_offline", "pregame_lobby_offline",
	"a_confirm_b_cancel", "a_confirm_b_cancel", "a_select_b_done", "a_select_b_done", "a_select_b_done",
	"a_select_b_cancel", "a_select_b_back", "a_select_b_cancel", "a_select_b_cancel", "a_select_b_back",
	"a_select_b_cancel", "matchmaking_search_online", "a_select_b_back", "a_select_b_cancel", "a_select_b_back",
	"a_select_b_cancel", "a_select_b_back",
};

/* (a lobby: its header, status, roster and the scene's screen effect) */
/* (a screen drawn over the one under it, which stays: the lobbies' selections) */
#define H3M_IS_PANE(s) (((s) >= _h3m_screen_settings && (s) < _h3m_screen_settings + H3M_PANES) || (s) == _h3m_screen_settings_button || \
	(s) == _h3m_screen_settings_stick || ((s) >= _h3m_screen_settings_model && (s) <= _h3m_screen_settings_emblem) || (s) == _h3m_screen_hq)
#define H3M_IS_OVERLAY(s) ((s) == _h3m_screen_selection || (s) == _h3m_screen_selection_map || (s) == _h3m_screen_difficulty || \
	(s) == _h3m_screen_level || (s) == _h3m_screen_switch_lobby || (s) == _h3m_screen_network || (s) == _h3m_screen_dialog || \
	(s) == _h3m_screen_browser || (s) == _h3m_screen_options || (s) == _h3m_screen_playlists || (s) == _h3m_screen_friends || \
	(s) == _h3m_screen_player || (s) == _h3m_screen_clan || \
	(s) == _h3m_screen_selection_film)
#define H3M_IS_LOBBY(s) ((s) == _h3m_screen_lobby || (s) == _h3m_screen_lobby_forge || (s) == _h3m_screen_lobby_theater || \
	(s) == _h3m_screen_lobby_campaign || (s) == _h3m_screen_lobby_matchmaking)

enum
{
	_h3m_up,
	_h3m_down,
	_h3m_accept,
	_h3m_back,
	_h3m_start,
	_h3m_left,
	_h3m_right,
	/* (X: the lobby's Edit Game Options; LB / RB: Change Teams) */
	_h3m_x,
	_h3m_change_teams,
	/* (Y: Friends, as the legends of the main menu and the lobbies say) */
	_h3m_y,
	NUMBER_OF_H3M_INPUTS
};

/* the campaign's missions, the multiplayer maps (the disc's maps\info names
them), the game types offered (this engine's variants of these names) */
static char const *const h3m_missions[] =
{
	"005_intro", "010_jungle", "020_base", "030_outskirts", "040_voi", "050_floodvoi", "070_waste", "100_citadel", "110_hc",
	"120_halo", "130_epilogue",
};
/* the Forge lobby's START FORGE: Halo 3's Forge (forge.c, whose table of maps lists Halo 3's levels; its palette and
budget are the map's own, forge_halo3.inc). forge.c's functions, declared here as forge.h has them */
short forge_map_count(void);
char const *forge_map_path(short map_index);
boolean forge_game_start(short map_index, char const *variant_file, char *why, int why_size);
boolean forge_map_available(short map_index);
boolean forge_map_is_halo3(short map_index);
int config_boolean(char const *name);
int config_set(const char *name, const char *value);
const char *config_string(char const *name);
int config_write_string(char const *name, char const *value);

boolean forge_game_request_hosted(short map_index, char *why, int why_size);
char const *forge_map_short(short map_index);

static boolean h3o_forge_hosted(char const *level);

/* (HALO_H3_MENU_FORGE=0: no Forge from Halo 3's menus - the row not listed, START FORGE a local game) */
static boolean forge_wanted(void)
{
	return !(getenv("HALO_H3_MENU_FORGE") && !atoi(getenv("HALO_H3_MENU_FORGE")));
}

/* whether Halo 3's Forge can start from here: one of Halo 3's maps in forge.c's table is installed (the table's are
this mode's alone: forge_map_available) */
static boolean forge_offered(void)
{
	short map_index;

	if (!forge_wanted())
		return FALSE;
	for (map_index = 0; map_index < forge_map_count(); map_index++)
	{
		if (forge_map_is_halo3(map_index) && forge_map_available(map_index))
			return TRUE;
	}
	return FALSE;
}

/* the Forge lobby's layout (OPTIONS' LAYOUT, h3_menu_net.inc): the saved layout START FORGE starts from, its file and
title and the map it is a layout of; no file: the map as it is */
static struct
{
	char map[64];
	char file[FORGE_FILE_NAME_SIZE];
	char title[FORGE_FILE_TITLE_SIZE];
} h3m_forge_layout;

static short h3m_forge_map_index(char const *level)
{
	short map_index;

	for (map_index = 0; map_index < forge_map_count(); map_index++)
	{
		char const *path = forge_map_path(map_index);

		if (path && !_stricmp(path, level))
			return map_index;
	}
	return NONE;
}

/* the layout chosen for a level's Forge game: its file, NULL with none (or one of another map) */
static char const *h3m_forge_layout_of(char const *level)
{
	short map_index = h3m_forge_map_index(level);
	char const *name = map_index == NONE ? NULL : forge_map_short(map_index);

	return name && h3m_forge_layout.file[0] && !strcmp(h3m_forge_layout.map, name) ? h3m_forge_layout.file : NULL;
}

static boolean h3m_forge_start(char const *level)
{
	char why[160];
	short map_index = h3m_forge_map_index(level);

	if (map_index == NONE || (getenv("HALO_H3_MENU_FORGE") && !atoi(getenv("HALO_H3_MENU_FORGE"))))
		return FALSE;
	why[0] = 0;
	/* (integration build: Halo 3 Forge - its palette, budget, menus - runs only with Forge on (game.forge); START
	FORGE turns it on for this run, as HALO_FORGE=1 would - config.toml is not changed) */
	if (!config_boolean("game.forge") && config_set("game.forge", "true"))
		platform_log("h3 menu: forge: Forge turned on for this run (game.forge)");
	if (forge_game_start(map_index, h3m_forge_layout_of(level), why, sizeof(why)))
	{
		platform_log("h3 menu: forge: %s started as Halo 3's Forge%s%s", level, h3m_forge_layout_of(level) ? ", from the layout " : "",
			h3m_forge_layout_of(level) ? h3m_forge_layout_of(level) : "");
		return TRUE;
	}
	platform_log("h3 menu: forge: %s did not start as Forge (%s)", level, why[0] ? why : "no reason given");
	return FALSE;
}

/* (the disc's eleven, then the map packs' sixteen: a map pack level is listed where its map is in the
folder - map_installed) */
static char const *const h3m_maps[] =
{
	"construct", "riverworld", "deadlock", "guardian", "isolation", "salvation", "shrine", "snowbound", "zanzibar", "chill", "cyberdyne",
	"armory", "bunkerworld", "chillout", "descent", "docks", "fortress", "ghosttown", "lockout", "midship", "sandbox", "sidewinder",
	"spacecamp", "warehouse", "s3d_edge", "s3d_turf", "s3d_waterfall",
};
enum { H3M_DISC_MAPS = 11 };
/* (port) the installed MCC Workshop maps, after the stock ones - SELECT MAP's own group under its own header row,
"Workshop", as the disc's "File Share" heads its own -: map index H3M_STOCK_MAPS + k is h3m_workshop[k]
(workshop_map_list.h; maps the game can't play left out, as a map not in the folder is) */
enum
{
	H3M_STOCK_MAPS = NUMBEROF(h3m_maps),
	H3M_WORKSHOP_MAPS = WORKSHOP_MAP_LIST_MOST,
	H3M_MAXIMUM_MAPS = H3M_STOCK_MAPS + H3M_WORKSHOP_MAPS,
};
static struct workshop_map_entry h3m_workshop[H3M_WORKSHOP_MAPS];
static short h3m_workshop_count;

/* a map's file - a stock map's name, a Workshop map's level, <file>@<item id> -; "" for none */
static char const *map_file(short map)
{
	if (map >= 0 && map < H3M_STOCK_MAPS)
		return h3m_maps[map];
	if (map >= H3M_STOCK_MAPS && map - H3M_STOCK_MAPS < h3m_workshop_count)
		return h3m_workshop[map - H3M_STOCK_MAPS].level;
	return "";
}

static void h3m_workshop_read(void);

/* the maps there are: the stock ones, then the Workshop's */
static short map_count(void)
{
	return (short)(H3M_STOCK_MAPS + h3m_workshop_count);
}
/* (name, this engine's variant, description - none here: Halo 3's are in its variants' files, not
the map's strings -, the game's sprite in gametypes_large_ui: Halo 3's game engine index) */
static char const *const h3m_games[][4] =
{
	{ "Slayer", "slayer", "", "2" }, { "Capture the Flag", "ctf", "", "1" }, { "Oddball", "oddball", "", "3" }, { "King of the Hill", "king", "", "4" },
	/* (Assault: this engine's Bomb - its goals at the CTF stands, one bomb a team: Multi Bomb) */
	{ "Assault", "bomb", "", "9" },
	/* (Territories and Juggernaut: this engine's own, with Halo 3's times; Infection and VIP: played on Team Slayer by
	the host - h3_gametypes.c) */
	{ "Territories", "territories", "", "8" }, { "Juggernaut", "juggernaut", "", "7" }, { "Infection", "infection", "", "10" },
	{ "VIP", "vip", "", "6" },
};
/* SELECT GAME TYPE as Xenia's: RECENT GAMES and FILE SHARE (Xbox LIVE's file share, not offered here), then
Halo 3's nine game types in the disc's order, each with its built-in variants listed beside it (dim: a variant is not picked
here) - their names and descriptions the disc's (the descriptions found by their start in the menu's strings). Each type's
index in h3m_games where this engine plays it (-1: shown, not offered) and its sprite in gametypes_large_ui (Halo 3's game
engine index: ctf 1, slayer 2, oddball 3, king 4, sandbox 5, vip 6, juggernaut 7, territories 8, assault 9, infection 10) */
enum { H3M_LIST_HEADERS = 2 };
static struct { char const *name; short game, sprite; char const *description; char const *variants[5]; } const h3m_types[] =
{
	{ "Slayer", 0, 2, "Kill your enemies.", { "SLAYER", "TEAM SLAYER", "ROCKETS", "ELIMINATION", "DUEL" } },
	{ "Oddball", 2, 3, "Hold the skull to earn points.", { "ODDBALL", "TEAM ODDBALL", "LOWBALL", "NINJABALL", "ROCKETBALL" } },
	{ "King of the Hill", 3, 4, "Control the hill to earn points.", { "CRAZY KING", "TEAM KING", "MOSH PIT" } },
	{ "Capture the Flag", 1, 1, "Invade your opponent's stronghold", { "MULTI FLAG", "ONE FLAG", "TANK FLAG", "ATTRITION CTF" } },
	{ "Assault", 4, 9, "Carry your bomb to the enemy base", { "ASSAULT", "NEUTRAL BOMB", "ONE BOMB", "ATTRITION BOMB" } },
	{ "Territories", 5, 8, "Defend your territory and control the land.", { "TERRITORIES", "LAND GRAB", "FLAG RALLY" } },
	{ "Juggernaut", 6, 7, "If you meet the Juggernaut", { "JUGGERNAUT", "MAD DASH", "NINJANAUT" } },
	{ "Infection", 7, 10, "The timeless struggle of human versus zombie.", { "INFECTION", "SAVE ONE BULLET", "ALPHA ZOMBIE", "HIDE AND SEEK" } },
	{ "VIP", 8, 6, "One Player on each team is Very Important.", { "VIP", "ONE SIDED VIP", "ESCORT", "INFLUENTIAL VIP" } },
};
static char const *const h3m_list_headers[2][2] = { { "Recent Games", "File Share" }, { "Recent Maps", "File Share" } };

/* the main menu's items (datasource main_menu, Halo 3's order: matchmaking shown, as Halo 3
shows it without Xbox LIVE, not offered), whether each is offered here, and each one's scene
camera points (scnr 0x43C: the item's own, "<name>_in" it flies in from, "<path>_02".."_04" it
drifts through) */
static char const *const h3m_main_items[] = { "start_new_campaign", "campaign", "matchmaking", "multiplayer", "mapeditor", "theater" };
static short const h3m_main_rows[] = { 0, 1, 2, 3, 4, 5 };
static boolean const h3m_main_offered[] = { TRUE, TRUE, TRUE, TRUE, TRUE, TRUE };
/* (the list's first row, START SOLO GAME - RESUME SOLO GAME once a campaign is saved, which this
port's Halo 3 mode does not keep yet -: the campaign's chosen mission at once, alone. The rows
after it are the scenes', H3M_MAIN_FIRST on: the focus starts on CAMPAIGN, as the 360 captures) */
enum { H3M_MAIN_FIRST = 1 };
/* (the lobbies, the main menu's rows after its first: their scenes' numbers) */
enum { _h3m_main_campaign, _h3m_main_matchmaking, _h3m_main_custom_games, _h3m_main_forge, _h3m_main_theater };
/* (the rows listed, each an index of h3m_main_items - the scenes' numbers stay Halo 3's - and SWITCH LOBBY's, the
lobbies' numbers: made by rows_shown_make as the front end is read. MATCHMAKING is listed with the Guide (Delta's
playlists, h3_match.c): without it the row only led to a screen that said there is no Xbox LIVE. FORGE is listed where
Halo 3's Forge can start (forge_offered). THEATER is listed: its lobby chooses and plays the films this engine records
(h3_menu_theater.inc); H3M_THEATER_OFFERED is the one switch for it, on the main menu and in SWITCH LOBBY) */
#define H3M_THEATER_OFFERED 1
static short h3m_main_shown[NUMBEROF(h3m_main_items)], h3m_main_shown_count;
static short h3m_lobbies_shown[NUMBEROF(h3m_main_items) - 1], h3m_lobbies_shown_count;

static void rows_shown_make(void)
{
	boolean forge = forge_offered();
	short lobby;

	h3m_main_shown_count = h3m_lobbies_shown_count = 0;
	/* (START SOLO GAME, the main menu's alone; then a row a lobby) */
	h3m_main_shown[h3m_main_shown_count++] = 0;
	for (lobby = 0; lobby < (short)NUMBEROF(h3m_lobbies_shown); lobby++)
	{
#if !defined(HALO_GUIDE)
		if (lobby == _h3m_main_matchmaking)
			continue;
#endif
		if ((lobby == _h3m_main_forge && !forge) || (lobby == _h3m_main_theater && !H3M_THEATER_OFFERED))
			continue;
		h3m_main_shown[h3m_main_shown_count++] = (short)(lobby + H3M_MAIN_FIRST);
		h3m_lobbies_shown[h3m_lobbies_shown_count++] = lobby;
	}
}

static char const *const h3m_main_cameras[][3] =
{
	{ "campaign", "campaign_in", "campaign_path" }, { "matchmaking", "matchmaking_in", "mm_path" },
	{ "custom_games", "custom_in", "custom_path" }, { "editor", "editor_in", "editor_path" }, { "theater", "theater_in", "theater_path" },
};
/* the custom games lobby's rows (lobby_list_multiplayer, as a 360 shows it offline: SWITCH LOBBY and
NETWORK: LOCAL shown, not offered here; GAME, MAP, START GAME) */
enum { _h3m_lobby_switch, _h3m_lobby_network, _h3m_lobby_game, _h3m_lobby_map, _h3m_lobby_start, H3M_LOBBY_ROWS };
/* (the Forge and Theater lobbies as Xenia shows them - SWITCH LOBBY, NETWORK: LOCAL, MAP / FILM, START FORGE / START
FILM; before, the last two alone) */
enum { _h3m_side_switch, _h3m_side_network, _h3m_side_choice, _h3m_side_start, H3M_SIDE_LOBBY_ROWS };

/* draw_string's justifications (as ui_widget.c has them) */
enum { _h3m_justification_left };

static char const *const h3m_difficulties[] = { "Easy", "Normal", "Heroic", "Legendary" };
/* (SWITCH LOBBY's rows and their descriptions, the disc's texts; the main menu's items' order) */
static char const *const h3m_switch_lobbies[][2] =
{
	{ "CAMPAIGN", "Take your party directly to Campaign to defeat the Covenant, save the galaxy, and finish the fight!" },
	{ "MATCHMAKING", "Take your party to Xbox LIVE and into the frenetic action of live combat, objective-based missions, and dangerous military exercises." },
	{ "CUSTOM GAMES", "Take your party to combat and objective-based missions that you select and design. Your rules, your maps, your game." },
	{ "FORGE", "Take your party to collaborate in real time to edit and play variations of your favorite maps, from the subtle to the insane." },
	{ "THEATER", "Take your party to view and replay films and footage of your Halo 3 exploits, from Campaign, to Multiplayer, to Forge Mode." },
};
/* (SELECT NETWORK MODE's rows: Local alone offered, the others need Xbox LIVE or a network this front end does not run) */
static char const *const h3m_networks[] = { "XBOX LIVE", "SYSTEM LINK", "LOCAL" };
enum { H3M_NETWORK_LOCAL = 2 };
static char const *const h3m_difficulty_descriptions[] =
{
	"Your foes cower at your approach.",
	"Strong foes, the way the campaign was meant to be played.",
	"A battle-hardened foe that will test you.",
	"Only the most skilled will survive.",
};

/* ---------- definitions */

struct h3m_texture
{
	long tag;
	struct bitmap_data *bitmap;
	/* (a lit glass's - the lists' selection bar -: its light, drawn added over its darkening: textures_read) */
	struct bitmap_data *glow;
	long width, height;          /* the image's */
	long texture_width, texture_height;
	short sequence_count;
	float sequences[H3M_MAXIMUM_SEQUENCES][4]; /* (left, right, top, bottom: 0..1 of the image) */
	/* (the first sequence's sprites: the difficulty sheet's four, the game types' twelve, the spinners' thirty) */
	short frame_count;
	float frames[H3M_MAXIMUM_FRAMES][4];
	/* (which of the tag's images this is - 0 its first -, and each sprite's image: the stick
	layout's sheet is five pictures, a sprite each) */
	long image;
	short frame_images[H3M_MAXIMUM_FRAMES];
};

struct h3m_bitmap
{
	short bounds[4];             /* (top, left, bottom, right: the frame's) */
	short depth;
	short sequence;
	long tag;
	boolean shader;              /* (a custom pixel shader: a blur, not drawn) */
	unsigned long flags;         /* (0x10: rendered as a screen blur) */
	short blend;                 /* (Halo 3's blend method, 0x5C) */
	short animation;             /* (its animation collection: an index of h3m.collections, NONE) */
	char name[48];
	char group[32];              /* (of a group shown for one focused row alone - a settings pane's -: its name; "" always shown) */
	short frame;                 /* (its initial sprite frame, 0x60) */
};

struct h3m_text
{
	short bounds[4];
	short depth;
	unsigned long value;         /* (its string id) */
	char value_name[48];
	char name[48];
	float color[3];
	unsigned long flags;         /* (3 left, 4 right justified, 6 uppercase, 15 single drop shadow, 16 none, 18 not wrapped) */
	short font;                  /* (Halo 3's font id, 0x48) */
	short animation;
	char group[32];
};

struct h3m_list
{
	short point[2];              /* (top, left) */
	short rows;
	short animation;
	short row_top[H3M_MAXIMUM_ROWS];
	/* (each item's left, and how many items the tag has: the EMBLEM pane's grids of icons) */
	short row_left[H3M_MAXIMUM_ROWS];
	short item_count;
	char datasource[48];
	long datasource_tag;
	/* the skin's: its first text and its first bitmap (the focus bar) */
	boolean skin_text_present, skin_bar_present;
	struct h3m_text skin_text;
	struct h3m_bitmap skin_bar;
};

struct h3m_screen
{
	boolean read;
	/* (where its widgets' coordinates start on the frame: its own widescreen bounds' top
	and left (scn3 0xC) from the frame's middle - the main menu's -320 -576, the start
	menu's -262 -399, the panes' template -221 -380 -, its template's when its own are 0) */
	short origin[2];
	short bitmap_count, text_count, list_count;
	struct h3m_bitmap bitmaps[H3M_MAXIMUM_BITMAPS];
	struct h3m_text texts[H3M_MAXIMUM_TEXTS];
	struct h3m_list lists[H3M_MAXIMUM_LISTS];
	/* (its strings: the unic's English range) */
	long string_first, string_count;
	/* its legend: the button key's text (A Select, B Back...) at its place */
	boolean legend_present;
	struct h3m_text legend;
	wchar_t legend_text[H3M_TEXT];
};

/* a gui animation (wgan: its colour - alpha, red, green, blue - and position keyframes) */
struct h3m_keys
{
	short count;
	boolean loop;
	long time[H3M_MAXIMUM_KEYS];
	float value[H3M_MAXIMUM_KEYS][6];
};

/* (its scale keys: the origin's kind - 0 the point given, 1 the middle, 2..5 an edge's middle, 6..9
a corner -, the point, the factors; its rotation keys: the origin likewise, degrees; its sprite
keys: sequence and frame, held till the next key) */
struct h3m_animation
{
	long tag;
	struct h3m_keys color, position, scale, rotation, sprite;
};

/* a widget's animation collection (wacd): ambient focused, unfocused, transition in */
struct h3m_collection
{
	long tag;
	short focused, unfocused, transition;
	/* (its screen left: transition from 0x60; back: from 0x80, to 0x90; a display group shown
	0xE0; a list's item taking the focus 0x100, losing it 0x110) */
	short from, back_from, back_to, group_in, focus_gained, focus_lost;
};

/* a picture of the disc's maps\images (a level's, a map's) */
struct h3m_picture
{
	char name[64];
	struct bitmap_data *bitmap;
	long width, height, texture_width, texture_height;
	boolean tried;
	/* (port: a Workshop map's - its maker's, any shape -: drawn cut to the box's shape from its middle) */
	boolean cut;
	/* (when it was last asked for: the least recent let go when the pictures are full) */
	unsigned long used;
};

struct h3m_string
{
	unsigned long id;
	unsigned long offset;        /* (in the data) */
};

struct h3m_camera
{
	char name[32];
	real_point3d position;
	real_euler_angles3d orientation;
};

static struct
{
	boolean tried, loaded, asked;
	long scenario_index;
	unsigned long generation;
	struct h3m_screen screens[NUMBER_OF_H3M_SCREENS];
	struct h3m_texture textures[H3M_MAXIMUM_TEXTURES];
	long texture_count;
	/* the English strings */
	struct h3m_string *strings;
	long string_count;
	char *string_data;
	unsigned long string_data_size;
	/* the text colours (wigl) */
	long color_count;
	unsigned long color_ids[32];
	float colors[32][3];
	float default_color[3];
	/* the scene's camera points */
	struct h3m_camera cameras[H3M_MAXIMUM_CAMERAS];
	long camera_count;
	short camera_shown;
	/* the scenario's global screen effect (scnr 0x6C0: the main menu's levels\ui\mainmenu\sky\ui):
	desaturation, gamma reduce, gamma enhance, filter, floor (h3_frame_screen_effect_set's) */
	boolean screen_effect_read;
	float screen_effect[9];
	/* the screens open and each one's focus */
	short stack[6];
	short focus[6];
	short depth;
	/* what is chosen */
	short difficulty;
	short mission;
	short game;
	short map;
	short selecting;             /* (the selection screen: 0 the game, 1 the map) */
	/* the missions' and maps' names and descriptions (maps\info) */
	wchar_t mission_names[NUMBEROF(h3m_missions)][48];
	wchar_t mission_descriptions[NUMBEROF(h3m_missions)][128];
	wchar_t map_names[H3M_MAXIMUM_MAPS][48];
	/* (a Workshop map's description is its maker's: room for all of a long one) */
	wchar_t map_descriptions[H3M_MAXIMUM_MAPS][H3M_TEXT];
	wchar_t main_texts[NUMBEROF(h3m_main_items)][32];
	/* (the searching screen's tip_cycle_time: its constants' datasource, searching_constants) */
	long tip_cycle;
	wchar_t settings_texts[H3M_PANE_SLOTS][H3M_PANE_ROWS][48];
	wchar_t settings_descriptions[H3M_PANE_SLOTS][H3M_PANE_ROWS][H3M_TEXT];
	wchar_t settings_values[H3M_PANE_SLOTS][H3M_PANE_ROWS][48];
	/* a row's value being changed (A on it: its options between the spinner's arrows; A again
	keeps it, B takes back the one before), when it last changed and which way (the arrow's blink) */
	boolean editing;
	short edit_before, edit_direction;
	unsigned long edit_at;
	/* (the spinner's arrows: ui\halox\start_menu\panes\common\spinner\left_arrow, right_arrow) */
	long arrow_tags[2];
	long matte_tag;              /* (the appearance scene's matte's bitmap - the armour card's backdrop) */
	/* (the profile's colours: matg's 30, 0xRRGGBB) */
	unsigned long profile_colors[32];
	long profile_color_count;
	wchar_t settings_layouts[2][48];
	boolean held[NUMBER_OF_H3M_INPUTS];
	unsigned long next_repeat[NUMBER_OF_H3M_INPUTS];
	unsigned long shown_at;
	struct bitmap_data *white;
	/* the animations */
	struct h3m_animation animations[H3M_MAXIMUM_ANIMATIONS];
	long animation_count;
	struct h3m_collection collections[H3M_MAXIMUM_COLLECTIONS];
	long collection_count;
	unsigned long screen_at;     /* (when the screen on top was shown: its transition's start) */
	/* when each open screen was shown (its transition in's start) and whether by a screen over
	it closing (its "back to" animations then); the screen leaving - closed, or covered by
	one that is no overlay -, drawn with its transition out for H3M_LEAVE_MS: its focus, when
	it was shown, when it left, whether backwards, whether it was an overlay (the screen under
	it stood all along), the scene it showed (held till the curtain is drawn) */
	unsigned long at[6];
	boolean revealed[6];
	short leaving, leaving_focus, leaving_scene;
	unsigned long leaving_at, leaving_shown;
	boolean leaving_back, leaving_over;
	/* (the top list's focus: when it moved and from which row) */
	unsigned long focus_at;
	short focus_before;
	/* the levels' and maps' pictures */
	struct h3m_picture pictures[H3M_MAXIMUM_PICTURES];
	long picture_count;
} h3m;

/* the roster's row (ui\\halox\\common\\roster\\roster.skn3: every bitmap and text of the skin) */
static struct
{
	short bitmap_count, text_count;
	struct h3m_bitmap bitmaps[24];
	struct h3m_text texts[8];
} h3m_roster;

extern unsigned long halo_map_generation;

/* a settings row's options - its spinner's datasource (dsrc): each one's name and description,
the map's own strings (kept in h3m.string_data); an armour part's also its permutation's name */
struct h3m_option
{
	char const *name, *description;
	char key[24];
	/* (an armour part's: its own name and description, which LOCKED takes the place of while its player can't
	prove it - armour_locks_refresh) */
	char const *own_name, *own_description;
	boolean locked;
};

struct h3m_spinner
{
	short count;
	struct h3m_option options[H3M_MAXIMUM_OPTIONS];
};

static struct h3m_spinner h3m_spinners[H3M_PANE_SLOTS][H3M_PANE_ROWS];
/* (the armour parts of each species: head, left shoulder, right shoulder, body) */
static struct h3m_spinner h3m_armor[2][4];
/* (the map's LOCKED and its description: a piece its player can't wear, as Halo 3's list named it) */
static char const *h3m_locked_name, *h3m_locked_description;

/* Halo 3's own settings and the player's look, kept beside the engine's profile (its folder's
halo3_profile.txt; with no profile, the save root's private folder's): each pane's rows' chosen
options, the armour of each species, and the campaign's last mission started (RESUME SOLO GAME) */
static struct
{
	/* (appearance_chosen: a look was chosen here or kept with the profile - what look_to_store keeps; look_read: the
	options hold the look the game puts on the player, a chosen one or a new profile's own) */
	boolean read, appearance_chosen, look_read, solo_saved;
	short options[H3M_PANE_SLOTS][H3M_PANE_ROWS];
	short armor[2][4];
	char service_tag[8];
	char solo_mission[32];
	short solo_difficulty;
} h3p;

/* (a widget's scale, rotation and sprite of the moment: widget_state's, taken by the next bitmap drawn) */
static struct
{
	boolean scale, rotate;
	short scale_origin, rotate_origin;
	float scale_point[2], factor[2], rotate_point[2], angle;
	short sprite_sequence, sprite_frame;
} h3m_extra;

static void extra_reset(void)
{
	memset(&h3m_extra, 0, sizeof(h3m_extra));
	h3m_extra.sprite_sequence = h3m_extra.sprite_frame = NONE;
}

/* ---------- private code: the map file itself (its strings, its camera points) */

static unsigned long be32(unsigned char const *p)
{
	return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3];
}

static unsigned short be16(unsigned char const *p)
{
	return (unsigned short)((p[0] << 8) | p[1]);
}

static float bef(unsigned char const *p)
{
	unsigned long v = be32(p);
	float f;

	memcpy(&f, &v, 4);
	return f;
}

struct h3m_raw
{
	FILE *file;
	unsigned long masks[4], section_address[4], section_size[4];
	unsigned long virtual_base, tag_file;
	long tag_count, group_count;
	unsigned char *tags, *groups, *debug;
	unsigned long debug_file, debug_size;
	long name_count;
	unsigned long names_data, names_index; /* (in debug) */
};

static boolean raw_at(struct h3m_raw *raw, unsigned long offset, unsigned long size, void *out)
{
	return fseek(raw->file, (long)offset, SEEK_SET) == 0 && fread(out, 1, size, raw->file) == size;
}

static unsigned long raw_v2f(struct h3m_raw const *raw, unsigned long address)
{
	return address - raw->virtual_base + raw->tag_file;
}

static void raw_close(struct h3m_raw *raw)
{
	if (raw->file)
		fclose(raw->file);
	free(raw->tags);
	free(raw->groups);
	free(raw->debug);
	memset(raw, 0, sizeof(*raw));
}

static boolean raw_open(struct h3m_raw *raw, char const *name)
{
	unsigned char header[0x500], index[16];
	char path[512];
	int k;

	memset(raw, 0, sizeof(*raw));
	snprintf(path, sizeof(path), "%s%s.map", h3_maps_directory_of(name), name);
	if (!(raw->file = fopen(path, "rb")) || !raw_at(raw, 0, sizeof(header), header) || memcmp(header, "head", 4) || be32(header + 4) != 11)
	{
		raw_close(raw);
		return FALSE;
	}
	for (k = 0; k < 4; k++)
	{
		raw->masks[k] = be32(header + 0x46C + 4 * k);
		raw->section_address[k] = be32(header + 0x47C + 8 * k);
		raw->section_size[k] = be32(header + 0x480 + 8 * k);
	}
	raw->virtual_base = be32(header + 0x2E8);
	raw->tag_file = raw->section_address[2] + raw->masks[2];
	raw->debug_file = raw->section_address[0] + raw->masks[0];
	raw->debug_size = raw->section_size[0];
	raw->name_count = (long)be32(header + 0x2B4);
	raw->names_data = be32(header + 0x2B8) + raw->masks[0] - raw->debug_file;
	raw->names_index = be32(header + 0x2C0) + raw->masks[0] - raw->debug_file;
	if (!raw_at(raw, raw_v2f(raw, be32(header + 0x10)), 16, index))
	{
		raw_close(raw);
		return FALSE;
	}
	raw->group_count = (long)be32(index);
	raw->tag_count = (long)be32(index + 8);
	if (raw->group_count < 1 || raw->group_count > 1024 || raw->tag_count < 1 || raw->tag_count > 65536 || raw->debug_size > (64UL << 20) ||
		!(raw->groups = malloc((size_t)raw->group_count * 16)) || !(raw->tags = malloc((size_t)raw->tag_count * 8)) ||
		!(raw->debug = malloc(raw->debug_size)) ||
		!raw_at(raw, raw_v2f(raw, be32(index + 4)), (unsigned long)raw->group_count * 16, raw->groups) ||
		!raw_at(raw, raw_v2f(raw, be32(index + 12)), (unsigned long)raw->tag_count * 8, raw->tags) ||
		!raw_at(raw, raw->debug_file, raw->debug_size, raw->debug))
	{
		raw_close(raw);
		return FALSE;
	}
	return TRUE;
}

/* a tag of group (NULL name: the first) its file offset; 0 none */
static unsigned long raw_find(struct h3m_raw const *raw, unsigned long group, char const *name)
{
	long i;

	for (i = 0; i < raw->tag_count; i++)
	{
		unsigned short g = be16(raw->tags + 8 * i);
		unsigned long at;

		if (g == 0xFFFF || g >= raw->group_count || be32(raw->groups + 16 * g) != group)
			continue;
		if (name)
		{
			if (i >= raw->name_count || raw->names_index > raw->debug_size || raw->debug_size - raw->names_index < 4 * (unsigned long)i + 4)
				continue;
			at = raw->names_data + be32(raw->debug + raw->names_index + 4 * i);
			/* (the name and its end: within the debug section) */
			if (at >= raw->debug_size || strlen(name) + 1 > raw->debug_size - at || memcmp(raw->debug + at, name, strlen(name) + 1) != 0)
				continue;
		}
		return raw_v2f(raw, be32(raw->tags + 8 * i + 4));
	}
	return 0;
}

/* the English strings: matg's locale (its index and data in the locale section) */
static boolean ui_linear(void);
static void ui_linear_texel(unsigned char *t);
static void local_profile_name(wchar_t *out, long size);

static void strings_read(struct h3m_raw *raw)
{
	unsigned long matg = raw_find(raw, 'matg', NULL);
	unsigned char locale[16], *index = NULL;
	unsigned long count, size;
	long i;

	if (!matg || !raw_at(raw, matg + 0x1C4, 16, locale))
		return;
	count = be32(locale);
	size = be32(locale + 4);
	if (count < 1 || count > H3M_MAXIMUM_STRINGS || size < 1 || size > (4UL << 20) || !(index = malloc(count * 8)) ||
		!(h3m.string_data = malloc(size + 1)) || !(h3m.strings = calloc(count, sizeof(*h3m.strings))) ||
		!raw_at(raw, be32(locale + 8) + raw->masks[3], count * 8, index) ||
		!raw_at(raw, be32(locale + 12) + raw->masks[3], size, h3m.string_data))
	{
		free(index);
		free(h3m.string_data);
		free(h3m.strings);
		h3m.string_data = NULL;
		h3m.strings = NULL;
		return;
	}
	h3m.string_data[size] = 0;
	h3m.string_data_size = size;
	for (i = 0; i < (long)count; i++)
	{
		h3m.strings[i].id = be32(index + 8 * i);
		h3m.strings[i].offset = be32(index + 8 * i + 4) < size ? be32(index + 8 * i + 4) : size;
	}
	h3m.string_count = (long)count;
	free(index);
	platform_log("h3 menu: %ld English strings (%lu bytes)", h3m.string_count, size);
}

/* a unic's English range */
static void unic_range(struct h3m_raw *raw, char const *name, long *first, long *count)
{
	unsigned long at = name ? raw_find(raw, 'unic', name) : 0;
	unsigned char range[4];

	*first = *count = 0;
	if (at && raw_at(raw, at + 0x20, 4, range))
	{
		*first = be16(range);
		*count = be16(range + 2);
	}
}

/* the scene's camera points (scnr 0x43C, 0x40 each: name 4, position 0x28, orientation 0x34) */
static void cameras_read(struct h3m_raw *raw)
{
	unsigned long scenario = raw_find(raw, 'scnr', NULL);
	unsigned char block[8], point[0x40];
	long count, i;

	if (!scenario || !raw_at(raw, scenario + 0x43C, 8, block))
		return;
	count = (long)be32(block);
	for (i = 0; i < count && h3m.camera_count < H3M_MAXIMUM_CAMERAS; i++)
	{
		struct h3m_camera *camera = &h3m.cameras[h3m.camera_count];

		if (!raw_at(raw, raw_v2f(raw, be32(block + 4)) + 0x40 * (unsigned long)i, 0x40, point))
			break;
		snprintf(camera->name, sizeof(camera->name), "%.31s", (char const *)point + 4);
		camera->position.x = bef(point + 0x28);
		camera->position.y = bef(point + 0x2C);
		camera->position.z = bef(point + 0x30);
		camera->orientation.yaw = bef(point + 0x34);
		camera->orientation.pitch = bef(point + 0x38);
		camera->orientation.roll = bef(point + 0x3C);
		h3m.camera_count++;
	}
}

/* the scenario's global screen effect (scnr 0x6C0, a sefc reference: its first effect, 0x84 each -
desaturation at 0x5C, gamma enhance 0x64, gamma reduce 0x68, color filter 0x6C, floor 0x78: Assembly's
sefc plugin's fields). The main menu's ("ui") desaturates the scene wholly and filters it dark blue
(0.067 0.106 0.271): the front end's look on a 360 (the reference lobby capture's blue is that
filter's ratio, 0.21 : 0.35 : 1 decoded) */
static void screen_effect_read(struct h3m_raw *raw)
{
	unsigned long scenario = raw_find(raw, 'scnr', NULL), effect;
	unsigned char reference[16], block[8], e[0x84];
	unsigned short index;

	h3m.screen_effect_read = FALSE;
	if (!scenario || !raw_at(raw, scenario + 0x6C0, 16, reference) || be32(reference) != 'sefc' || be32(reference + 12) == 0xFFFFFFFFUL)
		return;
	index = (unsigned short)(be32(reference + 12) & 0xFFFF);
	if ((long)index >= raw->tag_count || !(effect = raw_v2f(raw, be32(raw->tags + 8 * index + 4))) || !raw_at(raw, effect, 8, block) ||
		be32(block) < 1 || !raw_at(raw, raw_v2f(raw, be32(block + 4)), 0x84, e))
	{
		return;
	}
	h3m.screen_effect[0] = bef(e + 0x5C);
	h3m.screen_effect[1] = bef(e + 0x68);
	h3m.screen_effect[2] = bef(e + 0x64);
	for (index = 0; index < 3; index++)
	{
		h3m.screen_effect[3 + index] = bef(e + 0x6C + 4 * index);
		h3m.screen_effect[6 + index] = bef(e + 0x78 + 4 * index);
	}
	h3m.screen_effect_read = TRUE;
	platform_log("h3 menu: screen effect: light %.2f stops, desaturation %.2f, gamma reduce %.2f enhance %.2f, filter %.3f %.3f %.3f, floor %.3f %.3f %.3f",
		bef(e + 0x4C), h3m.screen_effect[0], h3m.screen_effect[1], h3m.screen_effect[2], h3m.screen_effect[3], h3m.screen_effect[4], h3m.screen_effect[5],
		h3m.screen_effect[6], h3m.screen_effect[7], h3m.screen_effect[8]);
}

/* the main menu's own camera: its script (mainmenu.map's "mainmenu camera": begin_random of three
tracks) plays objects\characters\cinematic_camera\ui\main_menu\main_menu's animations
camera_path_main1..3 relative to the cutscene flag "xxxanchorxxx" (scnr 0x430, 0x1C each: name string
id 4, position 8, facing 0x14) - the flights over the plain that show the Ark's portal, the cruisers
and the storm. The camera points (campaign, matchmaking, custom_games, editor, theater) are the
LOBBIES' cameras (the script's "campaign camera"... run from each lobby's ui location), not the main
menu's items'. Each track decoded whole here (h2_animation_blocks_decode: Halo 3's codec blocks are
Halo 2's): its last node's place a frame, at 30 frames a second */
enum { H3M_TRACKS = 3, H3M_TRACK_MAXIMUM_NODES = 8 };
static struct
{
	boolean anchored;
	real_point3d anchor;
	float anchor_yaw, anchor_pitch;
	struct h3m_track
	{
		short frames;
		float (*places)[7];      /* (a frame: translation 3, rotation 4 (i j k w), in the anchor's space) */
	} tracks[H3M_TRACKS];
} h3m_path;

static void quaternion_product(float const *a, float const *b, float *out)
{
	float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
	float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
	float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
	float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];

	out[0] = x, out[1] = y, out[2] = z, out[3] = w;
}

static void quaternion_turn(float const *q, float const *v, float *out)
{
	float t[3], x, y, z;

	t[0] = 2.0f * (q[1] * v[2] - q[2] * v[1]);
	t[1] = 2.0f * (q[2] * v[0] - q[0] * v[2]);
	t[2] = 2.0f * (q[0] * v[1] - q[1] * v[0]);
	x = v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1];
	y = v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2];
	z = v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0];
	out[0] = x, out[1] = y, out[2] = z;
}

static void tracks_free(void)
{
	short k;

	for (k = 0; k < H3M_TRACKS; k++)
		free(h3m_path.tracks[k].places);
	memset(&h3m_path, 0, sizeof(h3m_path));
}

static void tracks_read(struct h3_cache *cache, struct h3m_raw *raw)
{
	static char const *const names[H3M_TRACKS] = { "camera_path_main1", "camera_path_main2", "camera_path_main3" };
	unsigned long scenario = raw_find(raw, 'scnr', NULL);
	unsigned char block[8], flag[0x1C];
	long jmad = h3_cache_find_tag(cache, 'jmad', "objects\\characters\\cinematic_camera\\ui\\main_menu\\main_menu");
	struct h2_graph_source source;
	struct h3_animation_source *opened;
	char why[160];
	unsigned long group_tag, address, nodes = 0, animations = 0;
	long node_count = 0, animation_count = 0, i, count;
	short parents[H3M_TRACK_MAXIMUM_NODES];

	tracks_free();
	if (scenario && raw_at(raw, scenario + 0x430, 8, block))
	{
		count = (long)be32(block);
		for (i = 0; i < count && i < 64; i++)
		{
			char const *name;

			if (!raw_at(raw, raw_v2f(raw, be32(block + 4)) + 0x1C * (unsigned long)i, 0x1C, flag))
				break;
			name = h3_cache_string(cache, be32(flag + 4));
			platform_log("h3 menu: cutscene flag %ld %s at %.2f %.2f %.2f facing %.3f %.3f", i, name ? name : "?", bef(flag + 8), bef(flag + 12),
				bef(flag + 16), bef(flag + 0x14), bef(flag + 0x18));
			if ((name && strstr(name, "anchor")) || (!h3m_path.anchored && i == count - 1 && count == 1))
			{
				h3m_path.anchored = TRUE;
				h3m_path.anchor.x = bef(flag + 8);
				h3m_path.anchor.y = bef(flag + 12);
				h3m_path.anchor.z = bef(flag + 16);
				h3m_path.anchor_yaw = bef(flag + 0x14);
				h3m_path.anchor_pitch = bef(flag + 0x18);
			}
		}
	}
	why[0] = 0;
	if (jmad == NONE || !h3m_path.anchored || !(opened = h3_animation_source_open(cache, jmad, &source, why, sizeof(why))))
	{
		platform_log("h3 menu: the main menu's camera tracks not read (graph %ld, anchor %d): %s", jmad, (int)h3m_path.anchored, why);
		return;
	}
	if (source.tag_get(source.context, jmad, &group_tag, &address) &&
		source.block(source.context, address + source.layout->nodes, source.layout->node_size, &node_count, &nodes) &&
		source.block(source.context, address + source.layout->animations, source.layout->animation_size, &animation_count, &animations) &&
		node_count >= 1 && node_count <= H3M_TRACK_MAXIMUM_NODES)
	{
		for (i = 0; i < node_count; i++)
		{
			unsigned char const *c = source.at(source.context, nodes + source.layout->node_size * (unsigned long)i, source.layout->node_size);
			char text[64] = "";
			unsigned long id = 0;
			short parent = NONE;

			if (c)
			{
				memcpy(&id, c, 4);
				memcpy(&parent, c + 8, 2);
			}
			source.string(source.context, id, text, sizeof(text));
			parents[i] = parent;
			platform_log("h3 menu: camera graph node %ld %s parent %d", i, text, (int)parent);
		}
		for (i = 0; i < animation_count; i++)
		{
			unsigned char const *e = source.at(source.context, animations + source.layout->animation_size * (unsigned long)i, source.layout->animation_size);
			unsigned char entry[0x100];
			char text[64] = "";
			unsigned long id = 0;
			short frames = 0, k, f, n;
			struct h2_animation_data d;
			struct h2_animation_pose *poses;
			unsigned char sets[H3M_TRACK_MAXIMUM_NODES + 1];

			if (!e)
				continue;
			memcpy(entry, e, source.layout->animation_size < sizeof(entry) ? source.layout->animation_size : sizeof(entry));
			memcpy(&id, entry, 4);
			memcpy(&frames, entry + source.layout->a_frames, 2);
			source.string(source.context, id, text, sizeof(text));
			platform_log("h3 menu: camera graph animation %ld %s: %d frames", i, text, (int)frames);
			for (k = 0; k < H3M_TRACKS; k++)
			{
				if (!strcmp(text, names[k]))
					break;
			}
			if (k == H3M_TRACKS || h3m_path.tracks[k].places || frames < 1 || frames > 20000 ||
				!source.animation_data(source.context, animations + source.layout->animation_size * (unsigned long)i, &d) || !d.bytes ||
				!(poses = calloc((size_t)frames * (size_t)node_count, sizeof(*poses))))
			{
				continue;
			}
			for (f = 0; f < frames * node_count; f++)
			{
				poses[f].rotation[3] = 1.0f;
				poses[f].scale = 1.0f;
			}
			memset(sets, 0, sizeof(sets));
			if (h2_animation_blocks_decode(poses, sets, (short)node_count, frames, d.bytes, d.static_size, d.animated_size, d.static_flags,
				d.animated_flags) && (h3m_path.tracks[k].places = calloc((size_t)frames, sizeof(*h3m_path.tracks[k].places))) != NULL)
			{
				h3m_path.tracks[k].frames = frames;
				for (f = 0; f < frames; f++)
				{
					struct h2_animation_pose world[H3M_TRACK_MAXIMUM_NODES];

					for (n = 0; n < node_count; n++)
					{
						struct h2_animation_pose const *local = &poses[(long)f * node_count + n];
						short c;

						world[n] = *local;
						/* (the decoded rotation turns the node's own axes as it is: with the inverse the
						tracks looked up at the sky and away from the plain; tests: HALO_H3_MENU_TRACK_CONJ=1) */
						for (c = 0; c < 3 && getenv("HALO_H3_MENU_TRACK_CONJ") && atoi(getenv("HALO_H3_MENU_TRACK_CONJ")); c++)
							world[n].rotation[c] = -world[n].rotation[c];
						if (parents[n] >= 0 && parents[n] < n)
						{
							float turned[3], own[4];

							memcpy(own, world[n].rotation, sizeof(own));
							quaternion_product(world[parents[n]].rotation, own, world[n].rotation);
							quaternion_turn(world[parents[n]].rotation, local->translation, turned);
							for (c = 0; c < 3; c++)
								world[n].translation[c] = world[parents[n]].translation[c] + turned[c];
						}
					}
					memcpy(h3m_path.tracks[k].places[f], world[node_count - 1].translation, 12);
					memcpy(h3m_path.tracks[k].places[f] + 3, world[node_count - 1].rotation, 16);
					/* (tests: HALO_H3_MENU_TRACK_DUMP=1 - every frame's place and turn logged) */
					if (getenv("HALO_H3_MENU_TRACK_DUMP"))
						platform_log("h3 menu: trackdump %d %d %.4f %.4f %.4f %.5f %.5f %.5f %.5f %.4f", (int)k, (int)f, world[node_count - 1].translation[0],
							world[node_count - 1].translation[1], world[node_count - 1].translation[2], world[node_count - 1].rotation[0],
							world[node_count - 1].rotation[1], world[node_count - 1].rotation[2], world[node_count - 1].rotation[3], world[node_count - 1].scale);
					if (getenv("HALO_H3_MENU_LOG") && (f == 0 || f == frames - 1 || f == frames / 2))
						platform_log("h3 menu: track %s frame %d: at %.2f %.2f %.2f turn %.3f %.3f %.3f %.3f (sets %d %d)", text, (int)f,
							world[node_count - 1].translation[0], world[node_count - 1].translation[1], world[node_count - 1].translation[2],
							world[node_count - 1].rotation[0], world[node_count - 1].rotation[1], world[node_count - 1].rotation[2],
							world[node_count - 1].rotation[3], (int)sets[0], (int)sets[node_count - 1]);
				}
			}
			free(poses);
		}
	}
	h3_animation_source_close(opened);
}

/* the lobbies' actors: the menu's script makes the campaign lobby's Chief and Arbiter
(object_create_containing "campaign_"), the custom games lobby's Spartan, Elite and flag
("custom_") and Forge's warthog and monitor ("editor_") when their lobby opens and destroys them
when it is left. h3_level.c places them all with the level; here each is shown in its lobby alone
(the objects within reach of a named placement of the lobby's prefix, hidden elsewhere).
The scenario's object names (0xB0, 0x24 each) and its bipeds', weapons' and scenery's placements
(0xD4 / 0x74, 0x11C / 0xA8, 0xBC / 0xB4: name index at 2, position at 8) on the 360's file */
enum { H3M_MAXIMUM_ACTORS = 24 };
static struct
{
	long count;
	struct { short scene; real_point3d position; char name[32]; } actors[H3M_MAXIMUM_ACTORS];
} h3m_actors;

/* (an actor h3_level.c holds at a marker of the sky - cruiser3 at ship_1, 791.2 183.0 172.5 - stands
there, not at its placement (464.8 136.7 -280): matched by its placement, the theater cruiser was never
found, so never hidden, and stood beside the storm's eye on the main menu. Where it is held is kept by name here,
whichever of the level's make and the menu's load comes first) */
enum { H3M_MAXIMUM_HELD = 8 };
static struct
{
	long count;
	struct { char name[32]; real_point3d position; } held[H3M_MAXIMUM_HELD];
} h3m_held;

void h3_menu_actor_held(char const *name, float const *position)
{
	long i;

	if (!name)
		return;
	for (i = 0; i < h3m_held.count && strcmp(h3m_held.held[i].name, name); i++)
		;
	if (i == h3m_held.count)
	{
		if (h3m_held.count >= H3M_MAXIMUM_HELD)
			return;
		h3m_held.count++;
		snprintf(h3m_held.held[i].name, sizeof(h3m_held.held[i].name), "%s", name);
	}
	h3m_held.held[i].position.x = position[0], h3m_held.held[i].position.y = position[1], h3m_held.held[i].position.z = position[2];
	for (i = 0; i < h3m_actors.count; i++)
	{
		if (!strcmp(h3m_actors.actors[i].name, name))
		{
			h3m_actors.actors[i].position.x = position[0], h3m_actors.actors[i].position.y = position[1];
			h3m_actors.actors[i].position.z = position[2];
		}
	}
}

/* The lobbies' lights: the scenario's light placements (scnr 0x1D0, 0x8C each: palette index 0,
position 8, yaw pitch roll 0x14; palette 0x1DC, 0x10 each (read as 0x30 before - the wrong tags past the first), a ligh) - levels\ui\mainmenu\
lights\custom_games, campaign, editor, theater, appearance: spot lights (ligh type 1 at 4,
range 8, cone 0x14, intensity function 0x4C: its constant, or the middle of its two values)
aimed at each lobby's characters, 10..30 strong, white (the colour function's colours are
zero, as the flashlights': none set). Halo 3 lights the characters with them - the reference
lobby's Spartans stand lit against the storm; this port made no lights, and the characters
were as dark or as bright as the ground's light under each lobby. A light shines along the
back of its placement's forward (the custom games' at -6.9 0.1 -1.1, yaw 1.10 pitch 0.31,
its Spartans at -7.4 -1.1 -1.5: behind it and below) */
enum { H3M_MAXIMUM_LIGHTS = 12 };
static struct
{
	long count;
	struct { real_point3d position; real_vector3d direction; float range, cone, intensity; boolean spot; } lights[H3M_MAXIMUM_LIGHTS];
} h3m_lights;

static void lights_read(struct h3m_raw *raw)
{
	unsigned long scenario = raw_find(raw, 'scnr', NULL);
	unsigned char block[8], palette[8], placement[0x30], entry[0x30], light[0x60], function[16];
	long count, palette_count, i;

	h3m_lights.count = 0;
	if (!scenario || !raw_at(raw, scenario + 0x1D0, 8, block) || !raw_at(raw, scenario + 0x1DC, 8, palette))
		return;
	count = (long)be32(block);
	palette_count = (long)be32(palette);
	for (i = 0; i < count && h3m_lights.count < H3M_MAXIMUM_LIGHTS; i++)
	{
		short index;
		unsigned long datum, address, size;
		real_euler_angles3d angles;
		real_vector3d forward, up;
		float low, high;

		if (!raw_at(raw, raw_v2f(raw, be32(block + 4)) + 0x8C * (unsigned long)i, sizeof(placement), placement))
			break;
		index = (short)be16(placement);
		if (index < 0 || index >= palette_count || !raw_at(raw, raw_v2f(raw, be32(palette + 4)) + 0x10 * (unsigned long)index, sizeof(entry), entry))
			continue;
		datum = be32(entry + 0xC);
		if (datum == 0xFFFFFFFFUL || (long)(datum & 0xFFFF) >= raw->tag_count)
			continue;
		address = raw_v2f(raw, be32(raw->tags + 8 * (datum & 0xFFFF) + 4));
		if (!raw_at(raw, address, sizeof(light), light))
			continue;
		size = be32(light + 0x4C);
		if (size < 12 || !raw_at(raw, raw_v2f(raw, be32(light + 0x4C + 0xC)), 12, function))
			continue;
		low = bef(function + 4);
		high = function[0] == 1 ? low : bef(function + 8);
		angles.yaw = bef(placement + 0x14);
		angles.pitch = bef(placement + 0x18);
		angles.roll = bef(placement + 0x1C);
		/* (its forward from its yaw and pitch alone: the light's roll - a quarter turn on the
		custom games' - turns its gel about that axis, not the axis) */
		forward.i = cosf(angles.yaw) * cosf(angles.pitch);
		forward.j = sinf(angles.yaw) * cosf(angles.pitch);
		forward.k = sinf(angles.pitch);
		(void)up;
		h3m_lights.lights[h3m_lights.count].position.x = bef(placement + 0x8);
		h3m_lights.lights[h3m_lights.count].position.y = bef(placement + 0xC);
		h3m_lights.lights[h3m_lights.count].position.z = bef(placement + 0x10);
		h3m_lights.lights[h3m_lights.count].direction.i = -forward.i;
		h3m_lights.lights[h3m_lights.count].direction.j = -forward.j;
		h3m_lights.lights[h3m_lights.count].direction.k = -forward.k;
		h3m_lights.lights[h3m_lights.count].spot = be16(light + 4) == 1;
		h3m_lights.lights[h3m_lights.count].range = bef(light + 8);
		h3m_lights.lights[h3m_lights.count].cone = bef(light + 0x14);
		h3m_lights.lights[h3m_lights.count].intensity = 0.5f * (low + high);
		platform_log("h3 menu: light %ld at %.2f %.2f %.2f towards %.2f %.2f %.2f: %s, range %.1f, cone %.2f, intensity %.1f", i,
			h3m_lights.lights[h3m_lights.count].position.x, h3m_lights.lights[h3m_lights.count].position.y,
			h3m_lights.lights[h3m_lights.count].position.z, -forward.i, -forward.j, -forward.k,
			h3m_lights.lights[h3m_lights.count].spot ? "a spot" : "a point", h3m_lights.lights[h3m_lights.count].range,
			h3m_lights.lights[h3m_lights.count].cone, h3m_lights.lights[h3m_lights.count].intensity);
		h3m_lights.count++;
	}
}

/* (h3_object_light.c's) an object of the menu's scene in a lobby's light: the way the light
travels there and how strong it is as this engine draws it - the square root of its light at
the frame's exposure -, with the scene's own dim light around it. The light: intensity x
(1 - distance / range) squared x the cone's edge (soft over its outer fifth), times
HALO_H3_MENU_LIGHT (0.1: a STAND-IN for Halo 3's units - 15 would be white at any distance);
the fill HALO_H3_MENU_LIGHT_AMBIENT (0.65: h3_object_light.c says how each is used).
HALO_H3_MENU_LIGHTS=0: none, as before; =2: the light itself too */
boolean h3_menu_object_light(real_point3d const *position, real_vector3d *direction, float *light, float *ambient)
{
	static float gain = -1.0f, around;
	long i, best = NONE;
	float best_light = 0.0f;

	if (!h3m.loaded || !h3m_lights.count || !h3_menu_scene())
		return FALSE;
	if (gain < 0.0f)
	{
		gain = getenv("HALO_H3_MENU_LIGHTS") && !atoi(getenv("HALO_H3_MENU_LIGHTS")) ? 0.0f :
			getenv("HALO_H3_MENU_LIGHT") ? (float)atof(getenv("HALO_H3_MENU_LIGHT")) : 0.1f;
		around = getenv("HALO_H3_MENU_LIGHT_AMBIENT") ? (float)atof(getenv("HALO_H3_MENU_LIGHT_AMBIENT")) : 0.65f;
	}
	if (gain <= 0.0f)
		return FALSE;
	for (i = 0; i < h3m_lights.count; i++)
	{
		float dx = position->x - h3m_lights.lights[i].position.x, dy = position->y - h3m_lights.lights[i].position.y,
			dz = position->z - h3m_lights.lights[i].position.z, distance = sqrtf(dx * dx + dy * dy + dz * dz), fall, cone = 1.0f, made;

		if (distance >= h3m_lights.lights[i].range || distance < 0.01f)
			continue;
		fall = 1.0f - distance / h3m_lights.lights[i].range;
		if (h3m_lights.lights[i].spot)
		{
			float along = (dx * h3m_lights.lights[i].direction.i + dy * h3m_lights.lights[i].direction.j + dz * h3m_lights.lights[i].direction.k) / distance;
			float edge = cosf(0.5f * h3m_lights.lights[i].cone), inner = cosf(0.4f * h3m_lights.lights[i].cone);

			cone = along <= edge ? 0.0f : along >= inner ? 1.0f : (along - edge) / (inner - edge);
		}
		made = h3m_lights.lights[i].intensity * fall * fall * cone * gain;
		if (made > best_light)
		{
			best_light = made;
			best = i;
		}
	}
	if (best == NONE)
		return FALSE;
	*direction = h3m_lights.lights[best].direction;
	*light = sqrtf(best_light);
	*ambient = around;
	return TRUE;
}

/* (the custom games lobby's flag - its placement, for h3_object_light.c's backlit banner) */
static struct { boolean found; real_point3d position; } h3m_flag;

boolean h3_menu_flag_at(real_point3d const *position)
{
	float dx, dy, dz;

	if (!h3m_flag.found)
		return FALSE;
	dx = position->x - h3m_flag.position.x, dy = position->y - h3m_flag.position.y, dz = position->z - h3m_flag.position.z;
	return dx * dx + dy * dy + dz * dz < 0.5f * 0.5f;
}

static void actors_read(struct h3m_raw *raw)
{
	static struct { unsigned long block, size; } const blocks[] = { { 0xD4, 0x74 }, { 0x11C, 0xA8 }, { 0xBC, 0xB4 } };
	static struct { char const *prefix; short scene; } const prefixes[] =
	{
		{ "campaign_", _h3m_main_campaign }, { "custom_", _h3m_main_custom_games }, { "editor_", _h3m_main_forge },
		/* (cruiser3 - cov_cruiser_cheap at the Ark's marker, 464.8 136.7 -280 - the script destroys on the main
		menu and in every lobby but the theater's (theater_cam: object_create cruiser3). Its placement is not placed by
		h3_level.c (flag 1), so this holds it to the theater should it be; the theater's cruiser in Xenia is not made yet) */
		{ "cruiser3", _h3m_main_theater },
	};
	unsigned long scenario = raw_find(raw, 'scnr', NULL);
	unsigned char names[8], block[8], e[0x24], name[0x24];
	unsigned b, k;
	long i;

	h3m_actors.count = 0;
	if (!scenario || !raw_at(raw, scenario + 0xB0, 8, names))
		return;
	for (b = 0; b < NUMBEROF(blocks); b++)
	{
		if (!raw_at(raw, scenario + blocks[b].block, 8, block))
			continue;
		for (i = 0; i < (long)be32(block) && i < 256 && h3m_actors.count < H3M_MAXIMUM_ACTORS; i++)
		{
			short index;

			if (!raw_at(raw, raw_v2f(raw, be32(block + 4)) + blocks[b].size * (unsigned long)i, sizeof(e), e))
				break;
			index = (short)be16(e + 2);
			if (index < 0 || (unsigned long)index >= be32(names) ||
				!raw_at(raw, raw_v2f(raw, be32(names + 4)) + 0x24 * (unsigned long)index, sizeof(name), name))
			{
				continue;
			}
			name[0x1F] = 0;
			for (k = 0; k < NUMBEROF(prefixes); k++)
			{
				/* (a held weapon is placed elsewhere and moved to its holder's hand: the holder's place covers it) */
				if (!strncmp((char const *)name, prefixes[k].prefix, strlen(prefixes[k].prefix)) && !(b == 1 && !strstr((char const *)name, "flag")))
				{
					h3m_actors.actors[h3m_actors.count].scene = prefixes[k].scene;
					h3m_actors.actors[h3m_actors.count].position.x = bef(e + 8);
					h3m_actors.actors[h3m_actors.count].position.y = bef(e + 12);
					h3m_actors.actors[h3m_actors.count].position.z = bef(e + 16);
					snprintf(h3m_actors.actors[h3m_actors.count].name, sizeof(h3m_actors.actors[h3m_actors.count].name), "%s",
						(char const *)name);
					{
						long h;

						for (h = 0; h < h3m_held.count; h++)
						{
							if (!strcmp(h3m_held.held[h].name, (char const *)name))
								h3m_actors.actors[h3m_actors.count].position = h3m_held.held[h].position;
						}
					}
					if (b == 1 && strstr((char const *)name, "flag"))
						h3m_flag.found = TRUE, h3m_flag.position = h3m_actors.actors[h3m_actors.count].position;
					if (getenv("HALO_H3_MENU_LOG"))
						platform_log("h3 menu: lobby actor %s at %.1f %.1f %.1f", (char const *)name, bef(e + 8), bef(e + 12), bef(e + 16));
					h3m_actors.count++;
				}
			}
		}
	}
	platform_log("h3 menu: %ld lobby actors' places", h3m_actors.count);
}

/* (each update: the lobby's actors shown, the others' hidden. HALO_H3_MENU_ACTORS=0: all shown) */
static void actors_update(short scene)
{
	struct object_iterator iterator;
	struct object_datum *object;

	if (!h3m_actors.count || (HALO_ENV_TICK("HALO_H3_MENU_ACTORS") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_ACTORS"))))
		return;
	object_iterator_new(&iterator, _object_mask_all, 0);
	while ((object = object_iterator_next(&iterator)) != NULL)
	{
		long k;
		short of = NONE;

		for (k = 0; k < h3m_actors.count && of == NONE; k++)
		{
			real_point3d const *at = &h3m_actors.actors[k].position;
			float dx = object->object.position.x - at->x, dy = object->object.position.y - at->y, dz = object->object.position.z - at->z;

			if (dx * dx + dy * dy + dz * dz < 1.6f * 1.6f)
				of = h3m_actors.actors[k].scene;
		}
		if (of != NONE)
			SET_FLAG(object->object.flags, _object_invisible_bit, of != scene);
	}
}

/* (UTF-8 to the engine's wide text, Halo 3's markup - <color ...>, <build_number/> - left out) */
static void wide_from_utf8(wchar_t *out, long size, char const *in)
{
	long n = 0;
	unsigned char const *p = (unsigned char const *)in;

	while (*p && n < size - 1)
	{
		unsigned long c = *p++;

		if (c == '<')
		{
			while (*p && *p != '>')
				p++;
			if (*p)
				p++;
			continue;
		}
		if (c >= 0xC0 && c < 0xE0 && (p[0] & 0xC0) == 0x80)
			c = ((c & 0x1F) << 6) | (p[0] & 0x3F), p += 1;
		else if (c >= 0xE0 && c < 0xF0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80)
			c = ((c & 0x0F) << 12) | ((unsigned long)(p[0] & 0x3F) << 6) | (p[1] & 0x3F), p += 2;
		else if (c >= 0x80)
			continue;
		if (c == '\r' || c == '\n')
			c = ' ';
		out[n++] = (wchar_t)c;
	}
	out[n] = 0;
	/* (no leading spaces) */
	while (out[0] == ' ')
		memmove(out, out + 1, sizeof(wchar_t) * (size_t)n--);
}

static void wide_from_ascii(wchar_t *out, long size, char const *in)
{
	long n = 0;

	while (in[n] && n < size - 1)
	{
		out[n] = (wchar_t)(unsigned char)in[n];
		n++;
	}
	out[n] = 0;
}

/* (a string with a token this does not fill - <lobby-network/>, <solo-date/> -: not shown) */
static boolean string_has_token(char const *text)
{
	char const *p = text;

	while ((p = strchr(p, '<')) != NULL)
	{
		char const *end = strchr(p, '>');

		if (!end)
			return FALSE;
		if (end > p && end[-1] == '/')
			return TRUE;
		p = end;
	}
	return FALSE;
}

/* a string id's English text: in the screen's range first, else anywhere */
static boolean string_text(struct h3m_screen const *screen, unsigned long id, wchar_t *out, long size)
{
	long i;

	out[0] = 0;
	if (!id || !h3m.strings)
		return FALSE;
	if (screen)
	{
		for (i = screen->string_first; i < screen->string_first + screen->string_count && i < h3m.string_count; i++)
		{
			if (h3m.strings[i].id == id)
			{
				if (string_has_token(h3m.string_data + h3m.strings[i].offset))
					return FALSE;
				wide_from_utf8(out, size, h3m.string_data + h3m.strings[i].offset);
				return TRUE;
			}
		}
	}
	for (i = 0; i < h3m.string_count; i++)
	{
		if (h3m.strings[i].id == id)
		{
			if (string_has_token(h3m.string_data + h3m.strings[i].offset))
				return FALSE;
			wide_from_utf8(out, size, h3m.string_data + h3m.strings[i].offset);
			return TRUE;
		}
	}
	return FALSE;
}

/* a string of the map's English strings by its text (the first that begins
with prefix), its tokens (<lobby-privacy/> ...) left out; FALSE when none */
static boolean string_by_text(char const *prefix, wchar_t *out, long size)
{
	long i;
	size_t n = strlen(prefix);

	out[0] = 0;
	for (i = 0; h3m.strings && i < h3m.string_count; i++)
	{
		char const *text = h3m.string_data + h3m.strings[i].offset;

		if (!strncmp(text, prefix, n))
		{
			char kept[256];
			size_t k = 0;

			for (; *text && k < sizeof(kept) - 1; text++)
			{
				if (*text == '<')
				{
					char const *end = strchr(text, '>');

					if (end)
					{
						text = end;
						continue;
					}
				}
				if (*text != '\r')
					kept[k++] = *text;
			}
			kept[k] = 0;
			wide_from_utf8(out, size, kept);
			return TRUE;
		}
	}
	return FALSE;
}

static void local_profile_name(wchar_t *out, long size);
#include "h3_menu_net.inc"
#include "h3_menu_social.inc"

/* the disc's maps\info\<name>.mapinfo: its English name (0x44) and description (0x344), UTF-16 big-endian */
static void mapinfo_read(char const *name, wchar_t *title, long title_size, wchar_t *description, long description_size)
{
	char path[512];
	unsigned char data[0x444];
	FILE *file;
	long k;

	wide_from_ascii(title, title_size, name);
	description[0] = 0;
	snprintf(path, sizeof(path), "%sinfo\\%s.mapinfo", H3_MAPS_FOLDER, name);
	if (!(file = fopen(path, "rb")))
		return;
	if (fread(data, 1, sizeof(data), file) == sizeof(data) && !memcmp(data + 0x30, "levl", 4))
	{
		for (k = 0; k < title_size - 1 && k < 0x20 && be16(data + 0x44 + 2 * k); k++)
			title[k] = (wchar_t)be16(data + 0x44 + 2 * k);
		title[k] = 0;
		for (k = 0; k < description_size - 1 && k < 0x80 && be16(data + 0x344 + 2 * k); k++)
			description[k] = (wchar_t)be16(data + 0x344 + 2 * k);
		description[k] = 0;
	}
	fclose(file);
	/* (MCC's three newer levels' files hold "$..." placeholders, not names: the names MCC shows, no description) */
	if (title[0] == '$')
	{
		static char const *const named[][2] = { { "s3d_edge", "Edge" }, { "s3d_turf", "Icebox" }, { "s3d_waterfall", "Waterfall" } };

		wide_from_ascii(title, title_size, name);
		for (k = 0; k < (long)NUMBEROF(named); k++)
			if (!_stricmp(named[k][0], name))
				wide_from_ascii(title, title_size, named[k][1]);
		description[0] = 0;
	}
}

/* ---------- private code: the gui animations (wacd, wgan, wclr, wpos: Assembly's plugins'
layouts, as translated) */

/* keyframes (block at, element size; time 0, values 4..) */
static void keys_read(struct h3_cache *cache, long tag, unsigned long size, short values, struct h3m_keys *keys)
{
	struct h3_cache_tag t;
	long count, k, v;
	unsigned long elements;

	memset(keys, 0, sizeof(*keys));
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 4, size, &count, &elements))
		return;
	keys->loop = (h3_cache_read32(cache, t.address) & 1) != 0;
	for (k = 0; k < count && k < H3M_MAXIMUM_KEYS; k++)
	{
		keys->time[k] = (long)h3_cache_read32(cache, elements + size * (unsigned long)k);
		for (v = 0; v < values; v++)
			keys->value[k][v] = h3_cache_readf(cache, elements + size * (unsigned long)k + 4 + 4 * (unsigned long)v);
		keys->count = (short)(k + 1);
	}
}

/* a scale (kind 0), rotation (1) or sprite (2) animation's keys */
static void keys_read_special(struct h3_cache *cache, long tag, unsigned long size, short kind, struct h3m_keys *keys)
{
	struct h3_cache_tag t;
	long count, k;
	unsigned long elements;

	memset(keys, 0, sizeof(*keys));
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 4, size, &count, &elements))
		return;
	keys->loop = (h3_cache_read32(cache, t.address) & 1) != 0;
	for (k = 0; k < count && k < H3M_MAXIMUM_KEYS; k++)
	{
		unsigned long at = elements + size * (unsigned long)k;

		keys->time[k] = (long)h3_cache_read32(cache, at);
		if (kind == 2)
		{
			keys->value[k][0] = (float)h3_cache_read16(cache, at + 4);
			keys->value[k][1] = (float)h3_cache_read16(cache, at + 6);
		}
		else
		{
			keys->value[k][0] = (float)h3_cache_read16(cache, at + 4);
			keys->value[k][1] = h3_cache_readf(cache, at + 8);
			keys->value[k][2] = h3_cache_readf(cache, at + 0xC);
			keys->value[k][3] = h3_cache_readf(cache, at + 0x10);
			if (kind == 0)
				keys->value[k][4] = h3_cache_readf(cache, at + 0x14);
		}
		keys->count = (short)(k + 1);
	}
}

/* a wgan's index in h3m.animations (colour 0x8, position 0x18), NONE */
static short animation_of(struct h3_cache *cache, long tag)
{
	struct h3_cache_tag t;
	struct h3m_animation *a;
	long k;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'wgan')
		return NONE;
	for (k = 0; k < h3m.animation_count; k++)
	{
		if (h3m.animations[k].tag == tag)
			return (short)k;
	}
	if (h3m.animation_count >= H3M_MAXIMUM_ANIMATIONS)
		return NONE;
	a = &h3m.animations[h3m.animation_count];
	a->tag = tag;
	keys_read(cache, h3_cache_reference(cache, t.address + 0x8), 0x20, 4, &a->color);
	keys_read(cache, h3_cache_reference(cache, t.address + 0x18), 0x1C, 2, &a->position);
	/* (rotation 0x28 - wrot, keys of 0x20: origin kind 4, point 8, degrees 0x10 -, scale 0x38 - wscl,
	0x24: origin kind 4, point 8, factors 0x10 -, sprite 0x58 - wspr, 0x14: sequence 4, frame 6) */
	keys_read_special(cache, h3_cache_reference(cache, t.address + 0x28), 0x20, 1, &a->rotation);
	keys_read_special(cache, h3_cache_reference(cache, t.address + 0x38), 0x24, 0, &a->scale);
	keys_read_special(cache, h3_cache_reference(cache, t.address + 0x58), 0x14, 2, &a->sprite);
	return (short)h3m.animation_count++;
}

/* a wacd's index in h3m.collections (ambient focused 0x0, unfocused 0x10, transition in 0x70), NONE */
static short collection_of(struct h3_cache *cache, long tag)
{
	struct h3_cache_tag t;
	struct h3m_collection *c;
	long k;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'wacd')
		return NONE;
	for (k = 0; k < h3m.collection_count; k++)
	{
		if (h3m.collections[k].tag == tag)
			return (short)k;
	}
	if (h3m.collection_count >= H3M_MAXIMUM_COLLECTIONS)
		return NONE;
	c = &h3m.collections[h3m.collection_count];
	c->tag = tag;
	c->focused = animation_of(cache, h3_cache_reference(cache, t.address + 0x0));
	c->unfocused = animation_of(cache, h3_cache_reference(cache, t.address + 0x10));
	c->transition = animation_of(cache, h3_cache_reference(cache, t.address + 0x70));
	c->from = animation_of(cache, h3_cache_reference(cache, t.address + 0x60));
	c->back_from = animation_of(cache, h3_cache_reference(cache, t.address + 0x80));
	c->back_to = animation_of(cache, h3_cache_reference(cache, t.address + 0x90));
	c->group_in = animation_of(cache, h3_cache_reference(cache, t.address + 0xE0));
	c->focus_gained = animation_of(cache, h3_cache_reference(cache, t.address + 0x100));
	c->focus_lost = animation_of(cache, h3_cache_reference(cache, t.address + 0x110));
	return (short)h3m.collection_count++;
}

static long keys_length(struct h3m_keys const *keys)
{
	return keys->count ? keys->time[keys->count - 1] : 0;
}

static long animation_length(short animation)
{
	struct h3m_animation const *a = animation != NONE ? &h3m.animations[animation] : NULL;
	long c, p;

	if (!a)
		return 0;
	c = keys_length(&a->color);
	p = keys_length(&a->position);
	c = c > p ? c : p;
	p = keys_length(&a->scale);
	c = c > p ? c : p;
	p = keys_length(&a->rotation);
	c = c > p ? c : p;
	p = keys_length(&a->sprite);
	return c > p ? c : p;
}

/* keyframes at time (ms): values interpolated (cyclic ones from the start again) */
static boolean keys_at(struct h3m_keys const *keys, long time, short values, float *out)
{
	long length = keys_length(keys), k;
	short v;

	if (!keys->count)
		return FALSE;
	if (keys->loop && length > 0)
		time %= length;
	if (time <= keys->time[0] || keys->count == 1)
	{
		memcpy(out, keys->value[0], sizeof(float) * (size_t)values);
		return TRUE;
	}
	for (k = 1; k < keys->count; k++)
	{
		if (time <= keys->time[k])
		{
			float f = keys->time[k] > keys->time[k - 1] ? (float)(time - keys->time[k - 1]) / (float)(keys->time[k] - keys->time[k - 1]) : 1.0f;

			for (v = 0; v < values; v++)
				out[v] = keys->value[k - 1][v] + f * (keys->value[k][v] - keys->value[k - 1][v]);
			return TRUE;
		}
	}
	memcpy(out, keys->value[keys->count - 1], sizeof(float) * (size_t)values);
	return TRUE;
}

/* a widget's state now: its colour (alpha, red, green, blue: a multiplier) and its offset
(x, y, in the frame's units) - its collection's transition in while it plays, then its
ambient (focused or not) */
/* (the screen being drawn: when it was shown and the time now; out: it is leaving - at: when it
left -; back: the transition is backwards; wait: another screen is leaving over it; top: it
holds the focus) */
static struct
{
	unsigned long at, shown, now;
	boolean out, back, wait, top;
} h3m_phase;

/* the interface's clock: milliseconds (tests: HALO_H3_MENU_TIME_SCALE - the transitions slowed,
0.1 a tenth of their speed, to capture them frame by frame) */
static unsigned long ui_now(void)
{
	static float scale = -1.0f;
	static unsigned long base;
	unsigned long now = system_milliseconds();

	if (scale < 0.0f)
	{
		scale = getenv("HALO_H3_MENU_TIME_SCALE") ? (float)atof(getenv("HALO_H3_MENU_TIME_SCALE")) : 1.0f;
		base = now;
	}
	return scale == 1.0f || scale <= 0.0f ? now : base + (unsigned long)((float)(now - base) * scale);
}

static boolean animations_on(void)
{
	static int on = -1;

	if (on < 0)
		on = !(getenv("HALO_H3_MENU_ANIMATIONS") && !atoi(getenv("HALO_H3_MENU_ANIMATIONS")));
	return on != 0;
}

/* an animation's scale, rotation and sprite at time, for the next bitmap drawn (before: the
colour and the position alone were played - the black curtain's sprite, the spinners' arrows) */
static void extra_from(short animation, long time)
{
	struct h3m_animation const *a = &h3m.animations[animation];
	float v[6];

	if (keys_at(&a->scale, time, 5, v))
	{
		h3m_extra.scale = TRUE;
		h3m_extra.scale_origin = (short)v[0];
		h3m_extra.scale_point[0] = v[1], h3m_extra.scale_point[1] = v[2];
		h3m_extra.factor[0] = v[3], h3m_extra.factor[1] = v[4];
	}
	if (keys_at(&a->rotation, time, 4, v))
	{
		h3m_extra.rotate = TRUE;
		h3m_extra.rotate_origin = (short)v[0];
		h3m_extra.rotate_point[0] = v[1], h3m_extra.rotate_point[1] = v[2];
		h3m_extra.angle = v[3];
	}
	if (a->sprite.count)
	{
		long length = keys_length(&a->sprite), k, at = 0;

		if (a->sprite.loop && length > 0)
			time %= length;
		for (k = 0; k < a->sprite.count; k++)
			if (time >= a->sprite.time[k])
				at = k;
		h3m_extra.sprite_sequence = (short)a->sprite.value[at][0];
		h3m_extra.sprite_frame = (short)a->sprite.value[at][1];
	}
}

/* Halo 3's transitions between screens, from the widgets' animation collections: a screen
left plays each widget's "transition from" (backwards: its "transition back from", else the
same) while the one shown plays its "transition to" ("back to") - the main menu's list
slides down 280 in a third of a second and the lobby's parts come in after that third from
the sides, under the black curtain's (black_fade) blink. A widget with none stays as it
is till its screen is gone (H3M_LEAVE_MS), one of the screen coming in appears then.
Before: the screen on top was replaced at once, its transition in alone played.
HALO_H3_MENU_ANIMATIONS=0: no animations at all */
static void widget_state(short collection, boolean focused, float *color, float *offset)
{
	struct h3m_collection const *c = collection != NONE ? &h3m.collections[collection] : NULL;
	long time = (long)(h3m_phase.now - h3m_phase.at), length;
	short animation, in;

	color[0] = color[1] = color[2] = color[3] = 1.0f;
	offset[0] = offset[1] = 0.0f;
	extra_reset();
	if (!animations_on())
		return;
	/* (its ambient first - a transition that moves a widget keeps its ambient colour: the
	list's bars, hidden on the rows without the focus, slide with their rows; before, a
	transition's missing colour was white, and every row showed its bar while it slid) */
	if (c)
	{
		short ambient = focused ? c->focused : c->unfocused;

		if (ambient != NONE)
		{
			long ambient_time = (long)(h3m_phase.now - h3m_phase.shown);

			keys_at(&h3m.animations[ambient].color, ambient_time, 4, color);
			keys_at(&h3m.animations[ambient].position, ambient_time, 2, offset);
			extra_from(ambient, ambient_time);
		}
	}
	if (h3m_phase.out)
	{
		animation = c ? (h3m_phase.back && c->back_from != NONE ? c->back_from : c->from) : NONE;
		if (animation != NONE)
		{
			keys_at(&h3m.animations[animation].color, time, 4, color);
			keys_at(&h3m.animations[animation].position, time, 2, offset);
			extra_from(animation, time);
		}
		return;
	}
	in = c ? (h3m_phase.back && c->back_to != NONE ? c->back_to : c->transition) : NONE;
	if (h3m_phase.wait && in == NONE)
	{
		color[0] = 0.0f;
		return;
	}
	if (!c)
		return;
	length = animation_length(in);
	if (in != NONE && time < length)
	{
		keys_at(&h3m.animations[in].color, time, 4, color);
		keys_at(&h3m.animations[in].position, time, 2, offset);
		extra_from(in, time);
		return;
	}
	/* (no ambient: the transition's end stays) */
	animation = focused ? c->focused : c->unfocused;
	if (animation == NONE && in != NONE)
	{
		keys_at(&h3m.animations[in].color, length, 4, color);
		keys_at(&h3m.animations[in].position, length, 2, offset);
		extra_from(in, length);
	}
}

/* a list item's bar or text as the focus moves: the row that lost it plays its "control lost
focus" (the bar fades in 120 ms), the one that took it its "control received focus" - over
the widget's state, the top screen's alone */
static void focus_event(short collection, boolean focused, short row, float *color, float *offset)
{
	struct h3m_collection const *c = collection != NONE ? &h3m.collections[collection] : NULL;
	long since = (long)(h3m_phase.now - h3m.focus_at);
	short animation;

	if (!c || !h3m.focus_at || !h3m_phase.top || h3m_phase.out || !animations_on())
		return;
	animation = focused ? c->focus_gained : row == h3m.focus_before ? c->focus_lost : NONE;
	if (animation == NONE || since < 0 || since >= animation_length(animation))
		return;
	keys_at(&h3m.animations[animation].color, since, 4, color);
	keys_at(&h3m.animations[animation].position, since, 2, offset);
	extra_from(animation, since);
}

/* a display group's widget (a settings row's picture, its description) as its row takes the
focus: its "display group transition in" (a fade of an eighth of a second) */
static void group_event(short collection, float *color)
{
	struct h3m_collection const *c = collection != NONE ? &h3m.collections[collection] : NULL;
	long since = (long)(h3m_phase.now - h3m.focus_at);
	float in[4];

	if (!c || !h3m.focus_at || !h3m_phase.top || h3m_phase.out || !animations_on() || c->group_in == NONE || since < 0 ||
		since >= animation_length(c->group_in))
		return;
	if (keys_at(&h3m.animations[c->group_in].color, since, 4, in))
		color[0] *= in[0];
}

/* ---------- private code: the gui tags (h3_cache.c's, MCC's layout) */

static void rect_read(struct h3_cache *cache, unsigned long at, short *bounds)
{
	int k;

	for (k = 0; k < 4; k++)
		bounds[k] = h3_cache_read16(cache, at + 2 * k);
}

static void name_of(struct h3_cache *cache, unsigned long id, char *out, unsigned long size)
{
	char const *text = id ? h3_cache_string(cache, id) : NULL;

	snprintf(out, size, "%s", text ? text : "");
}

static void color_of(struct h3_cache *cache, unsigned long id, float *rgb)
{
	long k;

	memcpy(rgb, h3m.default_color, sizeof(h3m.default_color));
	for (k = 0; k < h3m.color_count; k++)
	{
		if (h3m.color_ids[k] == id)
		{
			memcpy(rgb, h3m.colors[k], sizeof(h3m.colors[k]));
			return;
		}
	}
	(void)cache;
}

/* a text widget (0x4C: name 0x14, depth 0x1A, bounds 0x1C, value 0x40, colour 0x44) */
static void text_widget_read(struct h3_cache *cache, unsigned long at, short const *offset, struct h3m_text *text)
{
	memset(text, 0, sizeof(*text));
	name_of(cache, h3_cache_read32(cache, at + 0x14), text->name, sizeof(text->name));
	text->depth = h3_cache_read16(cache, at + 0x1A);
	rect_read(cache, at + 0x1C, text->bounds);
	text->flags = h3_cache_read32(cache, at + 0x10);
	text->font = h3_cache_read16(cache, at + 0x48);
	text->animation = collection_of(cache, h3_cache_reference(cache, at + 0x2C));
	text->value = h3_cache_read32(cache, at + 0x40);
	name_of(cache, text->value, text->value_name, sizeof(text->value_name));
	color_of(cache, h3_cache_read32(cache, at + 0x44), text->color);
	text->bounds[0] += offset[0], text->bounds[2] += offset[0];
	text->bounds[1] += offset[1], text->bounds[3] += offset[1];
}

/* a bitmap widget (0x6C: name 0x14, depth 0x1A, bounds 0x1C, bitmap 0x3C, sequence 0x5E) */
static void bitmap_widget_read(struct h3_cache *cache, unsigned long at, short const *offset, struct h3m_bitmap *bitmap)
{
	memset(bitmap, 0, sizeof(*bitmap));
	name_of(cache, h3_cache_read32(cache, at + 0x14), bitmap->name, sizeof(bitmap->name));
	bitmap->depth = h3_cache_read16(cache, at + 0x1A);
	rect_read(cache, at + 0x1C, bitmap->bounds);
	bitmap->tag = h3_cache_reference(cache, at + 0x3C);
	bitmap->shader = h3_cache_reference(cache, at + 0x4C) != NONE;
	bitmap->sequence = h3_cache_read16(cache, at + 0x5E);
	bitmap->frame = h3_cache_read16(cache, at + 0x60);
	bitmap->flags = h3_cache_read32(cache, at + 0x10);
	bitmap->blend = h3_cache_read16(cache, at + 0x5C);
	bitmap->animation = collection_of(cache, h3_cache_reference(cache, at + 0x2C));
	bitmap->bounds[0] += offset[0], bitmap->bounds[2] += offset[0];
	bitmap->bounds[1] += offset[1], bitmap->bounds[3] += offset[1];
	if (getenv("HALO_H3_MENU_LOG"))
		platform_log("h3 menu:   bitmap %s flags %lx shader %d blend %d depth %d bounds %d %d %d %d sequence %d frame %d tag %s", bitmap->name, bitmap->flags,
			(int)bitmap->shader, (int)bitmap->blend, (int)bitmap->depth, bitmap->bounds[0], bitmap->bounds[1], bitmap->bounds[2], bitmap->bounds[3],
			(int)bitmap->sequence, (int)bitmap->frame, bitmap->tag != NONE ? h3_cache_tag_name(cache, bitmap->tag) : "-");
}

/* a skin (skn3: texts 0x4, bitmaps 0x10) */
static void skin_read(struct h3_cache *cache, long tag, struct h3m_list *list)
{
	struct h3_cache_tag t;
	long count;
	unsigned long elements;
	static short const zero[2] = { 0, 0 };

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'skn3')
		return;
	if (h3_cache_block(cache, t.address + 0x4, 0x4C, &count, &elements) && count > 0)
	{
		text_widget_read(cache, elements, zero, &list->skin_text);
		list->skin_text_present = TRUE;
	}
	if (h3_cache_block(cache, t.address + 0x10, 0x6C, &count, &elements) && count > 0)
	{
		bitmap_widget_read(cache, elements, zero, &list->skin_bar);
		list->skin_bar_present = list->skin_bar.tag != NONE;
	}
}

/* a list widget (0x80: parent lst3 0, bounds 0x1C, datasource 0x3C, skin 0x40, items 0x54 of 0x30 - bounds 0xC) */
static void list_widget_read(struct h3_cache *cache, unsigned long at, short const *offset, struct h3m_screen *screen)
{
	struct h3m_list *list;
	short bounds[4];
	long count, k, skin;
	unsigned long items;
	struct h3_cache_tag t;

	if (screen->list_count >= H3M_MAXIMUM_LISTS)
		return;
	list = &screen->lists[screen->list_count++];
	memset(list, 0, sizeof(*list));
	rect_read(cache, at + 0x1C, bounds);
	list->animation = collection_of(cache, h3_cache_reference(cache, at + 0x2C));
	list->point[0] = (short)(bounds[0] + offset[0]);
	list->point[1] = (short)(bounds[1] + offset[1]);
	name_of(cache, h3_cache_read32(cache, at + 0x3C), list->datasource, sizeof(list->datasource));
	skin = h3_cache_reference(cache, at + 0x40);
	/* (no skin of its own: its parent list's, lst3 0x30) */
	if (skin == NONE)
	{
		long parent = h3_cache_reference(cache, at);

		if (parent != NONE && h3_cache_tag_get(cache, parent, &t) && t.group_tag == 'lst3')
			skin = h3_cache_reference(cache, t.address + 0x30);
	}
	skin_read(cache, skin, list);
	if (h3_cache_block(cache, at + 0x54, 0x30, &count, &items))
	{
		list->item_count = (short)count;
		for (k = 0; k < count && list->rows < H3M_MAXIMUM_ROWS; k++)
		{
			list->row_left[list->rows] = h3_cache_read16(cache, items + 0x30 * (unsigned long)k + 0xE);
			list->row_top[list->rows++] = h3_cache_read16(cache, items + 0x30 * (unsigned long)k + 0xC);
		}
	}
	if (getenv("HALO_H3_MENU_LIST_LOG"))
	{
		platform_log("h3 menu: list %s at %d %d, %ld items, skin text %d bar %d (%d %d %d %d)", list->datasource, (int)list->point[0], (int)list->point[1],
			count, (int)list->skin_text_present, (int)list->skin_bar_present, (int)list->skin_bar.bounds[0], (int)list->skin_bar.bounds[1],
			(int)list->skin_bar.bounds[2], (int)list->skin_bar.bounds[3]);
		for (k = 0; k < list->rows; k++)
			platform_log("h3 menu:   item %ld at %d %d", k, (int)list->row_top[k], (int)list->row_left[k]);
	}
}

/* a group's lists, texts and bitmaps (at its blocks: lists, texts, bitmaps) */
static void group_contents_read(struct h3_cache *cache, unsigned long lists, unsigned long texts, unsigned long bitmaps, short const *offset,
	struct h3m_screen *screen)
{
	long count, k;
	unsigned long elements;

	if (h3_cache_block(cache, lists, 0x80, &count, &elements))
	{
		for (k = 0; k < count; k++)
			list_widget_read(cache, elements + 0x80 * (unsigned long)k, offset, screen);
	}
	if (h3_cache_block(cache, texts, 0x4C, &count, &elements))
	{
		for (k = 0; k < count && screen->text_count < H3M_MAXIMUM_TEXTS; k++)
			text_widget_read(cache, elements + 0x4C * (unsigned long)k, offset, &screen->texts[screen->text_count++]);
	}
	if (h3_cache_block(cache, bitmaps, 0x6C, &count, &elements))
	{
		for (k = 0; k < count && screen->bitmap_count < H3M_MAXIMUM_BITMAPS; k++)
			bitmap_widget_read(cache, elements + 0x6C * (unsigned long)k, offset, &screen->bitmaps[screen->bitmap_count++]);
	}
}

/* a screen (scn3: strings 0x2C, template 0x3C, groups 0x5C of 0x6C - parent grup 0, bounds 0x1C,
lists 0x3C, texts 0x48, bitmaps 0x54; a grup: bounds 0xC, lists 0x2C, texts 0x38, bitmaps 0x44) */
/* a screen's legend: its button key (scn3 0x68, 0x10 each) named legend, else the first
(bkey: bounds 0xC, strings 0x2C, text widgets 0x3C) */
static void legend_read(struct h3_cache *cache, struct h3m_raw *raw, unsigned long keys, char const *legend, struct h3m_screen *screen)
{
	long count, k, chosen = NONE, first, strings;
	unsigned long elements, texts;
	struct h3_cache_tag t;
	short bounds[4];

	if (screen->legend_present || !h3_cache_block(cache, keys, 0x10, &count, &elements))
		return;
	for (k = 0; k < count; k++)
	{
		long tag = h3_cache_reference(cache, elements + 0x10 * (unsigned long)k);
		char const *name = tag != NONE ? h3_cache_tag_name(cache, tag) : NULL;
		size_t n = name ? strlen(name) : 0, l = legend ? strlen(legend) : 0;

		if (tag == NONE)
			continue;
		if (chosen == NONE || (legend && n >= l && !strcmp(name + n - l, legend)))
			chosen = tag;
	}
	if (chosen == NONE || !h3_cache_tag_get(cache, chosen, &t) || !h3_cache_block(cache, t.address + 0x3C, 0x4C, &count, &texts) || count < 1)
		return;
	rect_read(cache, t.address + 0xC, bounds);
	bounds[0] = (short)(bounds[0] + screen->origin[0]);
	bounds[1] = (short)(bounds[1] + screen->origin[1]);
	text_widget_read(cache, texts, bounds, &screen->legend);
	strings = h3_cache_reference(cache, t.address + 0x2C);
	unic_range(raw, strings != NONE ? h3_cache_tag_name(cache, strings) : NULL, &first, &count);
	for (k = first; k < first + count && k < h3m.string_count; k++)
	{
		if (h3m.strings[k].id == screen->legend.value)
		{
			wide_from_utf8(screen->legend_text, H3M_TEXT, h3m.string_data + h3m.strings[k].offset);
			screen->legend_present = TRUE;
			if (getenv("HALO_H3_MENU_LOG"))
			{
				/* (its words, each button picture as its character's number) */
				char words[H3M_TEXT * 2];
				long n = 0, c;

				for (c = 0; screen->legend_text[c] && n < (long)sizeof(words) - 8; c++)
				{
					if (screen->legend_text[c] >= 0x20 && screen->legend_text[c] < 0x7F)
						words[n++] = (char)screen->legend_text[c];
					else
						n += snprintf(words + n, 8, "<%04X>", (unsigned)screen->legend_text[c]);
				}
				words[n] = 0;
				platform_log("h3 menu: legend \"%s\"", words);
			}
			break;
		}
	}
}

static void screen_read(struct h3_cache *cache, struct h3m_raw *raw, long tag, struct h3m_screen *screen, int depth, char const *shown_group,
	char const *legend)
{
	struct h3_cache_tag t;
	long count, k, strings, template_tag;
	unsigned long groups;

	short own[4], origin[2] = { 0, 0 };

	if (tag == NONE || depth > 2 || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'scn3')
		return;
	/* (its template's first: the lobby's) */
	template_tag = h3_cache_reference(cache, t.address + 0x3C);
	if (template_tag != NONE)
		screen_read(cache, raw, template_tag, screen, depth + 1, shown_group, legend);
	rect_read(cache, t.address + 0xC, own);
	if (own[0] || own[1] || own[2] || own[3])
	{
		origin[0] = (short)(H3M_FRAME_HEIGHT / 2 + own[0]);
		origin[1] = (short)(H3M_FRAME_WIDTH / 2 + own[1]);
	}
	else if (template_tag != NONE)
	{
		origin[0] = screen->origin[0];
		origin[1] = screen->origin[1];
	}
	if (getenv("HALO_H3_MENU_ORIGIN") && !atoi(getenv("HALO_H3_MENU_ORIGIN")))
		origin[0] = origin[1] = 0;
	screen->origin[0] = origin[0];
	screen->origin[1] = origin[1];
	strings = h3_cache_reference(cache, t.address + 0x2C);
	if (strings != NONE && !screen->string_count)
		unic_range(raw, h3_cache_tag_name(cache, strings), &screen->string_first, &screen->string_count);
	if (h3_cache_block(cache, t.address + 0x5C, 0x6C, &count, &groups))
	{
		for (k = 0; k < count; k++)
		{
			unsigned long at = groups + 0x6C * (unsigned long)k;
			short bounds[4];
			long parent = h3_cache_reference(cache, at);
			struct h3_cache_tag pt;
			char group_name[48];

			/* (a group initially hidden - flag 3 -: only the one this screen shows) */
			name_of(cache, h3_cache_read32(cache, at + 0x14), group_name, sizeof(group_name));
			boolean hidden = (h3_cache_read32(cache, at + 0x10) & 8) != 0;
			short texts_before = screen->text_count, bitmaps_before = screen->bitmap_count, j;

			/* ("*": every hidden group read, its widgets marked with its name - a settings pane's
			groups, one for each row of its sidebar, shown while that row is focused: its picture
			and description) */
			if (hidden && (!shown_group || (strcmp(shown_group, "*") && strcmp(group_name, shown_group))))
			{
				if (getenv("HALO_H3_MENU_LOG"))
					platform_log("h3 menu: %s: hidden group %s left out", h3_cache_tag_name(cache, tag), group_name);
				continue;
			}
			rect_read(cache, at + 0x1C, bounds);
			bounds[0] = (short)(bounds[0] + origin[0]);
			bounds[1] = (short)(bounds[1] + origin[1]);
			group_contents_read(cache, at + 0x3C, at + 0x48, at + 0x54, bounds, screen);
			if (hidden && shown_group && !strcmp(shown_group, "*"))
			{
				for (j = texts_before; j < screen->text_count; j++)
					snprintf(screen->texts[j].group, sizeof(screen->texts[j].group), "%s", group_name);
				for (j = bitmaps_before; j < screen->bitmap_count; j++)
					snprintf(screen->bitmaps[j].group, sizeof(screen->bitmaps[j].group), "%s", group_name);
				if (getenv("HALO_H3_MENU_LOG"))
				{
					short pb[4] = { 0, 0, 0, 0 }, gb[4];
					struct h3_cache_tag pt2;

					rect_read(cache, at + 0x1C, gb);
					if (parent != NONE && h3_cache_tag_get(cache, parent, &pt2))
						rect_read(cache, pt2.address + 0xC, pb);
					platform_log("h3 menu: %s: group %s: %d texts, %d bitmaps; bounds %d %d %d %d, parent %s %d %d %d %d", h3_cache_tag_name(cache, tag),
						group_name, (int)(screen->text_count - texts_before), (int)(screen->bitmap_count - bitmaps_before), gb[0], gb[1], gb[2], gb[3],
						parent != NONE ? h3_cache_tag_name(cache, parent) : "-", pb[0], pb[1], pb[2], pb[3]);
					for (j = texts_before; j < screen->text_count; j++)
						platform_log("h3 menu:   text %s value %s bounds %d %d %d %d", screen->texts[j].name, screen->texts[j].value_name,
							screen->texts[j].bounds[0], screen->texts[j].bounds[1], screen->texts[j].bounds[2], screen->texts[j].bounds[3]);
					for (j = bitmaps_before; j < screen->bitmap_count; j++)
						platform_log("h3 menu:   bitmap %s bounds %d %d %d %d sequence %d", screen->bitmaps[j].name, screen->bitmaps[j].bounds[0],
							screen->bitmaps[j].bounds[1], screen->bitmaps[j].bounds[2], screen->bitmaps[j].bounds[3], (int)screen->bitmaps[j].sequence);
				}
			}
			if (parent != NONE && h3_cache_tag_get(cache, parent, &pt) && pt.group_tag == 'grup')
			{
				short parent_bounds[4], offset[2];

				rect_read(cache, pt.address + 0xC, parent_bounds);
				offset[0] = (short)(bounds[0] + parent_bounds[0]);
				offset[1] = (short)(bounds[1] + parent_bounds[1]);
				group_contents_read(cache, pt.address + 0x2C, pt.address + 0x38, pt.address + 0x44, offset, screen);
			}
		}
	}
	legend_read(cache, raw, t.address + 0x68, legend, screen);
	screen->read = TRUE;
}

/* ---------- private code: textures */

/* ---------- private code: Halo 3's settings and the player's look, kept with the profile */

static void armour_locks_refresh(void);

static struct h3m_spinner *spinner_of(short slot, short row)
{
	struct h3m_spinner *spinner;

	if (slot == _h3m_slot_model)
		armour_locks_refresh();

	if (slot < 0 || slot >= H3M_PANE_SLOTS || row < 0 || row >= H3M_PANE_ROWS)
		return NULL;
	spinner = slot == _h3m_slot_model && row >= 1 && row <= 4 ? &h3m_armor[h3p.options[_h3m_slot_model][0] ? 1 : 0][row - 1] : &h3m_spinners[slot][row];
	return spinner->count > 0 ? spinner : NULL;
}

static short *option_of(short slot, short row)
{
	if (slot == _h3m_slot_model && row >= 1 && row <= 4)
		return &h3p.armor[h3p.options[_h3m_slot_model][0] ? 1 : 0][row - 1];
	return &h3p.options[slot][row];
}

/* each armour part's pieces its player can't prove named LOCKED, with LOCKED's description (h3_armor.c: player 1's
proofs, checked again every so often); the others their own */
/* (when the locks were last looked at; 0: at the next ask - the parts just read) */
static unsigned long h3m_armour_locks_at;

static void armour_locks_refresh(void)
{
	unsigned long at = h3m_armour_locks_at;
	unsigned long now = system_milliseconds();
	unsigned proofs;
	short species, region, i;

	if (at && now - at < 500)
		return;
	h3m_armour_locks_at = now ? now : 1;
	proofs = h3_armor_proofs_local(0);
	for (species = 0; species < 2; species++)
		for (region = 0; region < 4; region++)
			for (i = 0; i < h3m_armor[species][region].count; i++)
			{
				struct h3m_option *option = &h3m_armor[species][region].options[i];
				boolean locked = strcmp(option->key, "default") && !h3_armor_open(species, region, option->key, proofs);

				if (!option->own_name)
					continue;
				if (locked != option->locked && getenv("HALO_H3_ARMOR_LOG"))
					platform_log("h3 armor: menu: %s %d: %s %s", species ? "elite" : "spartan", (int)region, option->key, locked ? "locked" : "open");
				option->locked = locked;
				option->name = locked ? h3m_locked_name : option->own_name;
				option->description = locked ? (h3m_locked_description ? h3m_locked_description : option->own_description) : option->own_description;
			}
}

/* a row's chosen option, within its spinner's */
static short option_value(short slot, short row)
{
	struct h3m_spinner const *spinner = spinner_of(slot, row);
	short value = *option_of(slot, row);

	if (!spinner)
		return value < 0 ? 0 : value;
	return value < 0 ? 0 : value >= spinner->count ? (short)(spinner->count - 1) : value;
}

/* (a file by its path on this machine - the private folder's -, not through the Xbox drives' translation) */
static FILE *host_fopen(char const *path, char const *mode)
{
#pragma push_macro("fopen")
#undef fopen
	return fopen(path, mode);
#pragma pop_macro("fopen")
}

/* (place 0: the active profile's folder; 1: the save root's private folder - no profile, or a
default one, which has no folder) */
static boolean profile_path(char *path, size_t size, int place)
{
	/* (the profile folder last found: with none in use, the engine forgets the one last used each time a level loads -
	player_ui_remember_player1_profile -, and the front end's own level, read just after, then fell back to the defaults) */
	static char known_directory[300];
	long profile_index = player_ui_get_active_player_profile_index(0);
	char directory[300];
	char const *folder;
	size_t n;

	if (profile_index == NONE)
		profile_index = player_ui_get_player1_last_used_profile_index();
	directory[0] = 0;
	if (place)
		profile_index = NONE;
	if (profile_index != NONE && player_profile_get_enclosing_directory_path(profile_index, directory) && directory[0])
		snprintf(known_directory, sizeof(known_directory), "%s", directory);
	else
		snprintf(directory, sizeof(directory), "%s", place ? "" : known_directory);
	if (!place && (n = strlen(directory)) > 0)
	{
		snprintf(path, size, "%s%shalo3_profile.txt", directory, directory[n - 1] == '\\' || directory[n - 1] == '/' ? "" : "\\");
		return TRUE;
	}
	if (!place)
		return FALSE;
	folder = platform_folder(_port_folder_private);
	if (!folder || !folder[0])
		return FALSE;
	snprintf(path, size, "%s/halo3_profile.txt", folder);
	return TRUE;
}

static void game_settings_apply(void);

static void profile_read(void)
{
	char path[400], line[200];
	FILE *file;

	memset(&h3p, 0, sizeof(h3p));
	/* (a new profile's: look sensitivity 3, brightness normal; the emblem white on blues) */
	h3p.options[_h3m_slot_controls][1] = 2;
	h3p.options[_h3m_slot_display][1] = 2;
	h3p.options[_h3m_slot_colors][3] = 2;
	h3p.options[_h3m_slot_colors][4] = 19;
	h3p.options[_h3m_slot_colors][5] = 18;
	h3p.solo_difficulty = 1;
	h3p.read = TRUE;
	file = profile_path(path, sizeof(path), 0) ? fopen(path, "r") : NULL;
	if (!file)
		file = profile_path(path, sizeof(path), 1) ? host_fopen(path, "r") : NULL;
	if (!file)
	{
		game_settings_apply();
		return;
	}
	while (fgets(line, sizeof(line), file))
	{
		int v[8] = { 0, 0, 0, 0, 0, 0, 0, 0 }, n, k;
		char word[32];

		if (sscanf(line, "%31s", word) != 1)
			continue;
		n = sscanf(line, "%*s %d %d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
		for (k = 0; k < 8; k++)
			v[k] = v[k] < 0 ? 0 : v[k] > H3M_MAXIMUM_OPTIONS - 1 ? H3M_MAXIMUM_OPTIONS - 1 : v[k];
		if (!strcmp(word, "controls"))
			for (k = 0; k < n && k < 6; k++)
				h3p.options[_h3m_slot_controls][k] = (short)v[k];
		else if (!strcmp(word, "voice"))
			for (k = 0; k < n && k < 3; k++)
				h3p.options[_h3m_slot_voice][k] = (short)v[k];
		else if (!strcmp(word, "display"))
			for (k = 0; k < n && k < 2; k++)
				h3p.options[_h3m_slot_display][k] = (short)v[k];
		else if (!strcmp(word, "gender") && n > 0)
			h3p.options[_h3m_slot_appearance][4] = (short)(v[0] != 0);
		else if (!strcmp(word, "species") && n > 0)
			h3p.options[_h3m_slot_model][0] = (short)(v[0] != 0);
		else if (!strcmp(word, "armor"))
			for (k = 0; k < n && k < 8; k++)
				h3p.armor[k / 4][k % 4] = (short)v[k];
		else if (!strcmp(word, "colors"))
			for (k = 0; k < n && k < 6; k++)
				h3p.options[_h3m_slot_colors][k] = (short)v[k];
		else if (!strcmp(word, "emblem"))
			for (k = 0; k < n && k < 3; k++)
				h3p.options[_h3m_slot_emblem][k] = (short)v[k];
		else if (!strcmp(word, "appearance") && n > 0)
			h3p.appearance_chosen = v[0] != 0;
		else if (!strcmp(word, "service_tag"))
			sscanf(line, "%*s %7s", h3p.service_tag);
		else if (!strcmp(word, "solo"))
		{
			int difficulty = 1;

			if (sscanf(line, "%*s %31s %d", h3p.solo_mission, &difficulty) == 2)
			{
				h3p.solo_saved = TRUE;
				h3p.solo_difficulty = (short)(difficulty < 0 ? 0 : difficulty > 3 ? 3 : difficulty);
			}
		}
	}
	fclose(file);
	platform_log("h3 menu: Halo 3's settings read from %s%s", path, h3p.solo_saved ? " (a solo game to resume)" : "");
	game_settings_apply();
}

static void look_to_store(void);

static void profile_save(void)
{
	char path[400];
	FILE *file;
	short const *o;

	/* (no profile yet, a new install: one made - the one in use, else the one last used, else a new untitled one -, as
	Halo 2's EDIT PROFILE makes it, so what is chosen here is kept with a profile and plays online) */
	if (player_ui_get_active_player_profile_index(0) == NONE)
	{
		boolean menus_campaign_profile_ensure(void);

		platform_log("h3 menu: no profile in use: %s", menus_campaign_profile_ensure() ? "the last one or a new one taken" : "none could be made");
	}
	file = profile_path(path, sizeof(path), 0) ? fopen(path, "w") : NULL;
	if (!file)
		file = profile_path(path, sizeof(path), 1) ? host_fopen(path, "w") : NULL;
	if (!file)
	{
		platform_log("h3 menu: Halo 3's settings could not be saved (%s)", path);
		return;
	}
	o = h3p.options[_h3m_slot_controls];
	fprintf(file, "controls %d %d %d %d %d %d\n", o[0], o[1], o[2], o[3], o[4], o[5]);
	o = h3p.options[_h3m_slot_voice];
	fprintf(file, "voice %d %d %d\n", o[0], o[1], o[2]);
	o = h3p.options[_h3m_slot_display];
	fprintf(file, "display %d %d\n", o[0], o[1]);
	fprintf(file, "gender %d\nspecies %d\n", h3p.options[_h3m_slot_appearance][4], h3p.options[_h3m_slot_model][0]);
	fprintf(file, "armor %d %d %d %d %d %d %d %d\n", h3p.armor[0][0], h3p.armor[0][1], h3p.armor[0][2], h3p.armor[0][3], h3p.armor[1][0],
		h3p.armor[1][1], h3p.armor[1][2], h3p.armor[1][3]);
	o = h3p.options[_h3m_slot_colors];
	fprintf(file, "colors %d %d %d %d %d %d\n", o[0], o[1], o[2], o[3], o[4], o[5]);
	o = h3p.options[_h3m_slot_emblem];
	fprintf(file, "emblem %d %d %d\nappearance %d\n", o[0], o[1], o[2], h3p.appearance_chosen ? 1 : 0);
	if (h3p.service_tag[0])
		fprintf(file, "service_tag %s\n", h3p.service_tag);
	if (h3p.solo_saved && h3p.solo_mission[0])
		fprintf(file, "solo %s %d\n", h3p.solo_mission, (int)h3p.solo_difficulty);
	fclose(file);
	platform_log("h3 menu: Halo 3's settings saved to %s", path);
	look_to_store();
}

static unsigned long profile_color(short row);

/* an armour option's key ("cobra", "default") as the permutation's name the game puts on the model (h3_appearance.c:
"base" the model's own), or "base" when it is not one */
static void look_part_name(char const *key, char *name, size_t size)
{
	size_t k;

	snprintf(name, size, "%s", key && strcmp(key, "default") ? key : "base");
	for (k = 0; name[k]; k++)
	{
		if (name[k] >= 'A' && name[k] <= 'Z')
			name[k] = (char)(name[k] - 'A' + 'a');
		if (!((name[k] >= 'a' && name[k] <= 'z') || (name[k] >= '0' && name[k] <= '9') || name[k] == '_'))
		{
			snprintf(name, size, "base");
			return;
		}
	}
	if (!name[0])
		snprintf(name, size, "base");
}

/* the look chosen here kept in the player's one store of each game's profile (title_profile.h, Halo 3's fields:
h3_appearance.h) - what the game puts on the player's Spartan or Elite and tells the other machines, and what Halo 3's
basic front end (h3_menu_basic.c, MCC's files) edits -: the model, each part's armour, the three armour colours, the
emblem's icon, background and toggle and its three colours' places among the profile colours */
static void look_to_store(void)
{
	struct h3_appearance a;
	long profile_index = player_models_first_profile();
	short species = h3p.options[_h3m_slot_model][0] ? 1 : 0, region, k;

	if (!h3p.appearance_chosen || profile_index == NONE || h3m.profile_color_count <= 0)
		return;
	h3_appearance_profile_get(profile_index, &a);
	a.model = (uint8_t)species;
	for (region = 0; region < H3_APPEARANCE_PARTS; region++)
	{
		struct h3m_spinner const *spinner = &h3m_armor[species][region];
		short chosen = h3p.armor[species][region];

		memset(a.armor[region], 0, H3_APPEARANCE_NAME_SIZE);
		look_part_name(chosen >= 0 && chosen < spinner->count ? spinner->options[chosen].key : NULL, a.armor[region], H3_APPEARANCE_NAME_SIZE);
	}
	for (k = 0; k < H3_APPEARANCE_COLORS; k++)
	{
		unsigned long rgb = profile_color(k);

		a.colors[k][0] = (uint8_t)(rgb >> 16);
		a.colors[k][1] = (uint8_t)(rgb >> 8);
		a.colors[k][2] = (uint8_t)rgb;
	}
	for (k = 0; k < 3; k++)
	{
		a.emblem[k] = (uint8_t)option_value(_h3m_slot_emblem, k);
		a.emblem[3 + k] = (uint8_t)option_value(_h3m_slot_colors, (short)(3 + k));
	}
	platform_log("h3 menu: the look kept with profile %ld for the game (%s %s %s %s %s, %02X%02X%02X): %s", profile_index,
		a.model ? "elite" : "spartan", a.armor[0], a.armor[1], a.armor[2], a.armor[3], a.colors[0][0], a.colors[0][1], a.colors[0][2],
		h3_appearance_profile_set(profile_index, &a) ? "kept" : "not kept");
}

/* the look kept in that store - chosen here, or on MCC's files in the basic front end - taken by the appearance panes
once their choices are read: the model, the armour by name, each colour the profile colour nearest it, the emblem.
With nothing kept (a new profile, or none) the look is the one the game puts on such a player, h3_appearance_profile_get's
- shown from the start, and not a chosen one: nothing is written to the store for it */
static void look_from_store(void)
{
	char text[TITLE_PROFILE_VALUE_LENGTH];
	struct h3_appearance a;
	long profile_index = player_models_first_profile();
	boolean kept = profile_index != NONE && title_profile_get(profile_index, TITLE_PROFILE_HALO3, "model", text, sizeof(text));
	short species, region, k, i;

	if (h3m.profile_color_count <= 0)
		return;
	h3p.look_read = TRUE;
	/* (nothing kept, a look chosen here: the options stand as the settings' file has them) */
	if (!kept && h3p.appearance_chosen)
		return;
	h3_appearance_profile_get(profile_index, &a);
	species = a.model ? 1 : 0;
	h3p.options[_h3m_slot_model][0] = species;
	for (region = 0; region < H3_APPEARANCE_PARTS; region++)
	{
		struct h3m_spinner const *spinner = &h3m_armor[species][region];

		for (i = 0; i < spinner->count; i++)
		{
			char name[H3_APPEARANCE_NAME_SIZE];

			look_part_name(spinner->options[i].key, name, sizeof(name));
			if (!strcmp(name, a.armor[region]))
			{
				h3p.armor[species][region] = i;
				break;
			}
		}
	}
	for (k = 0; k < H3_APPEARANCE_COLORS; k++)
	{
		long best = -1, best_distance = 0;

		for (i = 0; i < h3m.profile_color_count; i++)
		{
			unsigned long rgb = h3m.profile_colors[i];
			long dr = (long)((rgb >> 16) & 0xFF) - a.colors[k][0], dg = (long)((rgb >> 8) & 0xFF) - a.colors[k][1], db = (long)(rgb & 0xFF) - a.colors[k][2];
			long distance = dr * dr + dg * dg + db * db;

			if (best < 0 || distance < best_distance)
			{
				best = i;
				best_distance = distance;
			}
		}
		if (best >= 0)
			h3p.options[_h3m_slot_colors][k] = (short)best;
	}
	/* (the emblem: a kept one's; with none kept the options keep a new profile's, and the emblem is drawn unchosen,
	as the game draws it - h3_emblem_colours) */
	for (k = 0; k < 3 && kept; k++)
	{
		h3p.options[_h3m_slot_emblem][k] = (short)(a.emblem[k] < H3M_MAXIMUM_OPTIONS ? a.emblem[k] : 0);
		if (a.emblem[3 + k] < h3m.profile_color_count)
			h3p.options[_h3m_slot_colors][3 + k] = (short)a.emblem[3 + k];
	}
	if (kept)
		h3p.appearance_chosen = TRUE;
	platform_log("h3 menu: the look %s profile %ld taken (%s, colours %06lX %06lX %06lX for %02X%02X%02X %02X%02X%02X %02X%02X%02X)",
		kept ? "kept with" : "of a new", profile_index, a.model ? "elite" : "spartan", profile_color(0), profile_color(1), profile_color(2),
		a.colors[0][0], a.colors[0][1], a.colors[0][2], a.colors[1][0], a.colors[1][1], a.colors[1][2], a.colors[2][0], a.colors[2][1], a.colors[2][2]);
}

/* BUTTON LAYOUT's option as Halo 3's layout (controller_layout.c's, by the option's name; by
its index before spinners_read has the names - the profile is read first -, the same while the
disc's order is the table's, which HALO_H3_MENU_LOG shows) */
static int button_layout_preset(short option)
{
	struct h3m_spinner const *spinner = &h3m_spinners[_h3m_slot_controls][2];
	int preset = option >= 0 && option < spinner->count ?
		controller_layout_game_preset_named(CONTROLLER_GAME_HALO3, spinner->options[option].name) : -1;

	return preset >= 0 ? preset : option < 0 || option >= controller_layout_game_preset_count(CONTROLLER_GAME_HALO3) ? 0 : option;
}

/* Halo 3's button layout in force (each game's own, as MCC keeps them: controller_layout.c),
the local players' controls made again */
static void button_layout_apply(void)
{
	int preset = button_layout_preset(h3p.options[_h3m_slot_controls][2]);

	controller_layout_set_game_preset(CONTROLLER_GAME_HALO3, preset);
	halo2_mode_controls_changed();
	platform_log("h3 menu: Halo 3's button layout %s", controller_layout_game_preset_title(CONTROLLER_GAME_HALO3, preset));
}

/* the game controls this engine's profile has too, set in it: look inversion, look sensitivity,
auto look centering and the stick layout (the same four). The button layout is Halo 3's own
(button_layout_apply), no longer this engine's nearest preset written in Halo's profile, which
keeps Halo's own */
static void profile_controls_apply(void)
{
	long profile_index = player_ui_get_active_player_profile_index(0);
	struct player_profile profile;
	short const *o = h3p.options[_h3m_slot_controls];

	if (profile_index == NONE)
		profile_index = player_ui_get_player1_last_used_profile_index();
	if (profile_index == NONE || !player_profile_get(profile_index, &profile))
		return;
	profile.controller_settings.invert_look = o[0] != 0;
	profile.controller_settings.look_sensitivity = (byte)((o[1] < 0 ? 0 : o[1] > 9 ? 9 : o[1]) + 1);
	profile.controller_settings.joystick_preset = (byte)(o[3] < 0 || o[3] >= NUMBER_OF_JOYSTICK_PRESETS ? 0 : o[3]);
	profile.controller_settings.autocenter = o[4] != 0;
	player_profile_save(profile_index, &profile);
	platform_log("h3 menu: the profile's controls set (inverted %d, sensitivity %d, sticks %d, centering %d)", (int)(o[0] != 0),
		(int)profile.controller_settings.look_sensitivity, (int)profile.controller_settings.joystick_preset, (int)(o[4] != 0));
	button_layout_apply();
}

/* Halo 3's settings this mode acts on outside the front end: SCREEN BRIGHTNESS (the frame pass's:
h3_frame.c), SUBTITLES (the cinematics': h3_campaign.c asks h3_menu_subtitles_shown) and CROUCH
BEHAVIOR (the engine's player control asks crouch_filter). Before, the three were kept and did
nothing. The options' places are their spinners' datasources' orders: subtitles automatic, enabled,
disabled; brightness lowest to highest; crouch hold, toggle */
enum { H3M_SUBTITLES_DISABLED = 2, H3M_CROUCH_TOGGLE = 1 };

extern boolean (*player_control_crouch_filter)(short local_player_index, boolean held);

static boolean crouch_filter(short local_player_index, boolean held)
{
	static boolean was[4], crouched[4];
	static unsigned long generation[4];
	short n = (short)(local_player_index & 3);

	if (!halo3_mode_active() || h3p.options[_h3m_slot_controls][5] != H3M_CROUCH_TOGGLE)
	{
		crouched[n] = FALSE;
		was[n] = held;
		return held;
	}
	/* (a new level: standing) */
	if (generation[n] != halo_map_generation)
	{
		generation[n] = halo_map_generation;
		crouched[n] = FALSE;
	}
	if (held && !was[n])
		crouched[n] = !crouched[n];
	was[n] = held;
	return crouched[n];
}

static void game_settings_apply(void)
{
	button_layout_apply();
	h3_frame_brightness_set(h3p.options[_h3m_slot_display][1]);
	player_control_crouch_filter = crouch_filter;
	platform_log("h3 menu: settings in the game: brightness %d, subtitles %s, crouch %s", (int)h3p.options[_h3m_slot_display][1],
		h3p.options[_h3m_slot_display][0] == H3M_SUBTITLES_DISABLED ? "off" : "shown",
		h3p.options[_h3m_slot_controls][5] == H3M_CROUCH_TOGGLE ? "toggles" : "held");
}

static void profile_read(void);
static void profile_save(void);

/* Halo 3's BUTTON LAYOUT for the controls page of this engine's menus (menu_controls.c): the
layout chosen (controller_layout.c's number), and with set 0 or more that one chosen, kept with
Halo 3's settings and in force. FALSE while Halo 3 is not the game being played: its settings
are its own menus' then */
boolean h3_menu_button_layout(int set, int *preset)
{
	struct h3m_spinner const *spinner = &h3m_spinners[_h3m_slot_controls][2];
	short option;

	if (halo2_mode_game() != 3)
		return FALSE;
	if (!h3p.read)
		profile_read();
	if (set >= 0 && set != button_layout_preset(h3p.options[_h3m_slot_controls][2]))
	{
		short chosen = (short)set;

		/* (the option of that name on the disc's list; before the list is read, its place) */
		for (option = 0; option < spinner->count; option++)
		{
			if (button_layout_preset(option) == set)
				chosen = option;
		}
		h3p.options[_h3m_slot_controls][2] = chosen;
		profile_save();
		button_layout_apply();
	}
	if (preset)
		*preset = button_layout_preset(h3p.options[_h3m_slot_controls][2]);
	return TRUE;
}

boolean h3_menu_subtitles_shown(void)
{
	if (!h3p.read)
		profile_read();
	return h3p.options[_h3m_slot_display][0] != H3M_SUBTITLES_DISABLED;
}

boolean h3_menu_crouch_toggles(void)
{
	if (!h3p.read)
		profile_read();
	return h3p.options[_h3m_slot_controls][5] == H3M_CROUCH_TOGGLE;
}

/* SCREEN BRIGHTNESS for the basic front end (h3_menu_basic.c: files without mainmenu.map have no settings pane):
the step in force, 0 darkest to 4 brightest, 2 the picture as drawn; delta moves it one step (round, as the pane's
spinner goes) and keeps it with Halo 3's settings, as the settings pane does. NONE while Halo 3 is not the game
being played. Read again once another profile plays (the basic front end's PROFILE row), so one profile's settings
are never saved over another's */
int h3_menu_brightness_step(int delta)
{
	static boolean read_once;
	static long read_for;
	short *brightness = &h3p.options[_h3m_slot_display][1];
	long profile_index;
	short wanted;

	if (!halo3_mode_active())
		return NONE;
	profile_index = player_ui_get_active_player_profile_index(0);
	if (!h3p.read || !read_once || profile_index != read_for)
	{
		profile_read();
		read_once = TRUE;
		read_for = profile_index;
	}
	wanted = (short)((*brightness + (delta < 0 ? 4 : delta > 0 ? 1 : 0)) % 5);
	if (wanted != *brightness)
	{
		*brightness = wanted;
		game_settings_apply();
		profile_save();
		/* (a profile made for the save is the one these settings are now read for) */
		read_for = player_ui_get_active_player_profile_index(0);
	}
	return *brightness;
}

/* whether the options hold the player's look: one chosen, or the one read for the profile (look_from_store) */
static boolean look_known(void)
{
	return h3p.appearance_chosen || h3p.look_read;
}

static unsigned long profile_color(short row)
{
	short value = option_value(_h3m_slot_colors, row);

	return h3m.profile_color_count > 0 ? h3m.profile_colors[value < h3m.profile_color_count ? value : 0] : 0x5E6A73UL;
}

/* the player's look given to the lobby's characters (h3_level.h), once it is known - chosen, or a new
profile's own (till then they keep the scenario's) */
static void appearance_apply(void)
{
	struct h3_menu_appearance a;
	short species, region;

	if (!look_known())
		return;
	/* (the locks as they are now: the preview can come before the ARMOR pane is ever asked for) */
	armour_locks_refresh();
	memset(&a, 0, sizeof(a));
	a.species = h3p.options[_h3m_slot_model][0] ? 1 : 0;
	a.primary = profile_color(0);
	a.secondary = profile_color(1);
	a.detail = profile_color(2);
	if (h3p.appearance_chosen)
	{
		a.emblem_primary = profile_color(3);
		a.emblem_secondary = profile_color(4);
		a.emblem_background_colour = profile_color(5);
		a.emblem_foreground = option_value(_h3m_slot_emblem, 0);
		a.emblem_background = option_value(_h3m_slot_emblem, 1);
		a.emblem_toggle = option_value(_h3m_slot_emblem, 2);
	}
	else
	{
		/* (no emblem chosen: the first icon on the blank background in the colours the game draws such an emblem
		in, h3_emblem_colours) */
		a.emblem_primary = 0xE8E8E8UL;
		a.emblem_secondary = 0x5A7590UL;
		a.emblem_background_colour = 0x2C3A4CUL;
	}
	for (species = 0; species < 2; species++)
	{
		for (region = 0; region < 4; region++)
		{
			struct h3m_spinner const *spinner = &h3m_armor[species][region];
			short chosen = h3p.armor[species][region];
			char const *key;
			long count = h3_menu_appearance_permutation_count(species, region), i;

			chosen = chosen < 0 || chosen >= spinner->count ? 0 : chosen;
			key = spinner->count > 0 ? spinner->options[chosen].key : "default";
			/* (a locked piece: the first, base, shown in its place, as Halo 3's preview did) */
			if (spinner->count > 0 && spinner->options[chosen].locked)
				key = "default";
			/* (the part's permutation: the model's whose name holds the option's - "cobra" in "mp_cobra") */
			for (i = 1; strcmp(key, "default") && i < count; i++)
			{
				char const *name = h3_menu_appearance_permutation_name(species, region, i);

				if (name && strstr(name, key))
				{
					a.permutations[species][region] = i;
					break;
				}
			}
		}
	}
	h3_menu_appearance_set(&a);
}

/* (the Forge's END GAME: forge_menu_halo3.inc) the front end opens on the Forge lobby when its
level is loaded next - Halo 3's END GAME goes back to the lobby, LEAVE GAME (FALSE) to the main menu */
static boolean h3m_forge_lobby_next;
/* (the map of the Forge game ended: the lobby's map, so its LAYOUT row lists the layouts just saved) */
static char h3m_forge_lobby_map[64];

void h3_menu_return_to_forge_lobby(boolean wanted)
{
	char const *h3_forge_map(void);
	char const *map = h3_forge_map();

	h3m_forge_lobby_next = wanted;
	snprintf(h3m_forge_lobby_map, sizeof(h3m_forge_lobby_map), "%s", wanted && map ? map : "");
}

/* the campaign's last mission started, for the main menu's RESUME SOLO GAME (the campaign's
code calls this as the player gets on: h3_level.h) */
void h3_menu_campaign_saved(char const *mission, short difficulty)
{
	if (!mission || !mission[0])
		return;
	if (!h3p.read)
		profile_read();
	if (h3p.solo_saved && !strcmp(h3p.solo_mission, mission) && h3p.solo_difficulty == difficulty)
		return;
	snprintf(h3p.solo_mission, sizeof(h3p.solo_mission), "%s", mission);
	h3p.solo_difficulty = (short)(difficulty < 0 ? 0 : difficulty > 3 ? 3 : difficulty);
	h3p.solo_saved = TRUE;
	profile_save();
}

/* the emblem's three colours: the profile's once a look is chosen */
static void emblem_colors(unsigned long *colours)
{
	if (h3p.appearance_chosen && h3m.profile_color_count > 0)
	{
		colours[0] = profile_color(3);
		colours[1] = option_value(_h3m_slot_emblem, 2) ? profile_color(3) : profile_color(4);
		colours[2] = profile_color(5);
	}
}

static struct bitmap_data *texture_new(long width, long height, unsigned char const *bgra)
{
	struct bitmap_data *bitmap = malloc(sizeof(*bitmap));
	boolean made;
	void *staged = NULL;

	if (!bitmap)
		return NULL;
	memset(bitmap, 0, sizeof(*bitmap));
	bitmap->signature = BITMAP_GROUP_TAG;
	bitmap->width = (short)width;
	bitmap->height = (short)height;
	bitmap->depth = 1;
	bitmap->format = 11;   /* (A8R8G8B8) */
	bitmap->flags = FLAG(0);
	bitmap->tag_index = NONE;
	bitmap->cache_block_index = NONE;
	/* (the pixels by an address a 32-bit field holds while they upload: a
	copy in the mode's heap where they lie outside it, h2_heap.h) */
	bitmap->base_address = (unsigned long)(__UINTPTR_TYPE__)h2_heap_address_for(bgra, (size_t)width * height * 4, &staged);
	platform_contiguous_side_begin();
	made = rasterizer_bitmap_new(bitmap) && bitmap->hardware_format;
	if (made)
		rasterizer_bitmap_changed(bitmap);
	platform_contiguous_side_end();
	bitmap->base_address = XBOX_NULL;
	if (staged)
		h2_heap_free(staged);
	if (!made)
	{
		free(bitmap);
		return NULL;
	}
	return bitmap;
}

static long power_of_two(long n)
{
	long p = 1;

	while (p < n && p < 4096)
		p <<= 1;
	return p;
}

static struct h3m_texture *texture_of(long tag)
{
	long k;

	for (k = 0; k < h3m.texture_count; k++)
	{
		if (h3m.textures[k].tag == tag && !h3m.textures[k].image)
			return h3m.textures[k].bitmap ? &h3m.textures[k] : NULL;
	}
	return NULL;
}

static struct h3m_texture *texture_of_image(long tag, long image)
{
	long k;

	for (k = 0; k < h3m.texture_count; k++)
	{
		if (h3m.textures[k].tag == tag && h3m.textures[k].image == image)
			return h3m.textures[k].bitmap ? &h3m.textures[k] : NULL;
	}
	return NULL;
}

static void texture_want(long tag)
{
	long k;

	if (tag == NONE)
		return;
	for (k = 0; k < h3m.texture_count; k++)
	{
		if (h3m.textures[k].tag == tag)
			return;
	}
	if (h3m.texture_count < H3M_MAXIMUM_TEXTURES)
	{
		memset(&h3m.textures[h3m.texture_count], 0, sizeof(h3m.textures[0]));
		h3m.textures[h3m.texture_count++].tag = tag;
	}
}

/* every bitmap wanted read (h3_spartan.c's reader: the first image), made a texture its
sides' powers of two, its sequences' first sprites' rectangles (bitm 0x54 of 0x40: sprites
0x34 of 0x20 - left 8, right 0xC, top 0x10, bottom 0x14) */
static void textures_read(struct h3_cache *cache)
{
	long tags[H3M_MAXIMUM_TEXTURES], k;
	unsigned char *pixels[H3M_MAXIMUM_TEXTURES];
	unsigned long widths[H3M_MAXIMUM_TEXTURES], heights[H3M_MAXIMUM_TEXTURES];

	memset(pixels, 0, sizeof(pixels));
	memset(widths, 0, sizeof(widths));
	memset(heights, 0, sizeof(heights));
	for (k = 0; k < h3m.texture_count; k++)
		tags[k] = h3m.textures[k].tag;
	h3_bitmaps_read_rgba(cache, tags, h3m.texture_count, pixels, widths, heights);
	for (k = 0; k < h3m.texture_count; k++)
	{
		struct h3m_texture *texture = &h3m.textures[k];
		struct h3_cache_tag t;
		long count, s, x, y, tw, th;
		unsigned long sequences;
		unsigned char *bgra;

		/* (another image of a tag: a sprite's, asked for below as the sprites are read) */
		if (texture->image > 0)
		{
			if (pixels[k])
				h3_bitmap_free(pixels[k]);
			pixels[k] = NULL;
			h3_bitmap_image_read_rgba(cache, texture->tag, texture->image, &pixels[k], &widths[k], &heights[k]);
		}
		if (!pixels[k])
			continue;
		texture->width = (long)widths[k];
		texture->height = (long)heights[k];
		if (getenv("HALO_H3_MENU_LOG"))
		{
			unsigned char const *p0 = pixels[k], *p1 = pixels[k] + 4 * (texture->width / 2), *p2 = pixels[k] + 4 * (texture->width - 1);

			platform_log("h3 menu: texture %s %ldx%ld: %d %d %d %d | %d %d %d %d | %d %d %d %d", h3_cache_tag_name(cache, texture->tag), texture->width,
				texture->height, p0[0], p0[1], p0[2], p0[3], p1[0], p1[1], p1[2], p1[3], p2[0], p2[1], p2[2], p2[3]);
		}
		if (getenv("HALO_H3_MENU_LOG") && texture->height == 1 && texture->width >= 32)
		{
			char line[512];
			int at = 0, x;

			for (x = 0; x < 32 && at < (int)sizeof(line) - 24; x++)
			{
				unsigned char const *p = pixels[k] + 4 * (x * texture->width / 32);

				at += snprintf(line + at, sizeof(line) - (size_t)at, " %d/%d", (p[0] + p[1] + p[2]) / 3, p[3]);
			}
			platform_log("h3 menu: texture %s row:%s", h3_cache_tag_name(cache, texture->tag), line);
		}
		/* (an emblem sheet - common_bitmaps\emblems, the start menu's emblems: a4r4g4b4, each
		image an emblem's masks, red its primary colour's, green its secondary's, blue its
		third's -, Halo 3 colours it with the player's emblem colours in its emblem shader:
		the first image (the Seventh Column) coloured here with HALO_H3_EMBLEM_COLORS
		"RRGGBB,RRGGBB,RRGGBB" - a STAND-IN for the profile's, which this engine has not) */
		{
			char const *path = h3_cache_tag_name(cache, texture->tag);

			if (path && strstr(path, "emblems") && strstr(path, "ui\\halox\\"))
			{
				static unsigned long colours[3] = { 0xE8E8E8, 0x5A7590, 0x2C3A4C };
				char const *setting = getenv("HALO_H3_EMBLEM_COLORS");
				unsigned long n = (unsigned long)(texture->width * texture->height), i;
				int c;
				unsigned char *shape;
				unsigned long shape_w, shape_h;
				short shape_sprite;

				if (setting)
					sscanf(setting, "%lx,%lx,%lx", &colours[0], &colours[1], &colours[2]);
				/* (the profile's emblem and its colours, once chosen: the appearance pane's EMBLEM and COLORS) */
				emblem_colors(colours);
				if (h3p.appearance_chosen && h3p.options[_h3m_slot_emblem][0] > 0)
				{
					unsigned char *other = NULL;
					unsigned long w = 0, h = 0;

					h3_bitmap_image_read_rgba(cache, texture->tag, h3p.options[_h3m_slot_emblem][0], &other, &w, &h);
					if (other && (long)w == texture->width && (long)h == texture->height)
						memcpy(pixels[k], other, 4 * (size_t)n);
					if (other)
						h3_bitmap_free(other);
				}
				/* (the emblem's background shape: the EMBLEM pane's own sheet of them, emblem_backgrounds_ui -
				66 x 66 sprites, seven across, in the datasource's order but for the first and the
				twenty-fifth, which stand the other way round as the icons' first and forty-first do: "Blank"
				is the empty sprite. Before: every background was the whole field.
				HALO_H3_MENU_EMBLEM_SHAPE=0: the whole field) */
				{
					long sheet_tag = h3_cache_find_tag(cache, 'bitm', "ui\\halox\\start_menu\\panes\\settings_appearance_emblem\\emblem_backgrounds_ui");
					short background = h3p.appearance_chosen ? option_value(_h3m_slot_emblem, 1) : 0;

					shape = NULL, shape_w = shape_h = 0;
					shape_sprite = background == 0 ? 24 : background == 24 ? 0 : background;
					if (sheet_tag != NONE && !(getenv("HALO_H3_MENU_EMBLEM_SHAPE") && !atoi(getenv("HALO_H3_MENU_EMBLEM_SHAPE"))))
						h3_bitmap_image_read_rgba(cache, sheet_tag, 0, &shape, &shape_w, &shape_h);
				}
				for (i = 0; i < n; i++)
				{
					unsigned char *q = pixels[k] + 4 * i;
					float m[3] = { q[0] / 255.0f, q[1] / 255.0f, q[2] / 255.0f }, o[3] = { 0.0f, 0.0f, 0.0f };
					int j;

					float cover = m[0] > m[1] ? (m[0] > m[2] ? m[0] : m[2]) : (m[1] > m[2] ? m[1] : m[2]);
					float field = 1.0f;

					if (shape)
					{
						/* (the sprite's inside, a texel in from its edges, stretched over the emblem) */
						float fx = ((float)(i % (unsigned long)texture->width) + 0.5f) / (float)texture->width;
						float fy = ((float)(i / (unsigned long)texture->width) + 0.5f) / (float)texture->height;
						unsigned long sx = (unsigned long)(66.0f * (float)(shape_sprite % 7) + 1.0f + 64.0f * fx);
						unsigned long sy = (unsigned long)(66.0f * (float)(shape_sprite / 7) + 1.0f + 64.0f * fy);

						field = sx < shape_w && sy < shape_h ? shape[4 * (sy * shape_w + sx) + 3] / 255.0f : 0.0f;
					}

					for (j = 0; j < 3; j++)
						for (c = 0; c < 3; c++)
							o[c] += m[j] * (float)((colours[j] >> (16 - 8 * c)) & 0xFF);
					/* (the emblem's field, where the icon is not: its background colour - the 360's emblem
					is its icon on a background shape; the shape is taken as the whole field, "Blank", for
					every background - a STAND-IN: the backgrounds' sheet is not composed. Before: black) */
					for (c = 0; c < 3; c++)
						o[c] += (1.0f - cover) * (float)((colours[2] >> (16 - 8 * c)) & 0xFF);
					for (c = 0; c < 3; c++)
						q[c] = (unsigned char)(o[c] > 255.0f ? 255 : o[c]);
					if (shape)
						q[3] = (unsigned char)(255.0f * (cover > field ? cover : field));
					else if (!(getenv("HALO_H3_MENU_EMBLEM_FIELD") && !atoi(getenv("HALO_H3_MENU_EMBLEM_FIELD"))))
						q[3] = 255;
				}
				if (shape)
					h3_bitmap_free(shape);
			}
		}
		tw = power_of_two(texture->width);
		th = power_of_two(texture->height);
		/* A lit glass - a bitmap bright and see-through all over: the lists' selection bar,
		black_bar, orange 255 174 0 at alpha 0.1..0.3 - cannot be one alpha-blended layer in the
		encoded picture: blending light, it hides sqrt(1 - a) of what is behind (0.93) and adds
		its own light; ui_linear_texel's one layer must take alpha = its brightness (0.4) to be
		as bright, hiding the panel behind it - the bar came out yellow and opaque (lobby: 101 86
		70 against a 360's 95 76 91 over the same 30 46 80; the blue behind was lost). Such a
		bitmap is drawn twice: its darkening (black at alpha 1 - sqrt(1 - a)), then its light
		added, sqrt(b + colour x a) - sqrt(b) with b the light of a panel behind it
		(HALO_H3_MENU_GLASS_BACKGROUND, 0.02 - a STAND-IN for blending in light, which the
		encoded target cannot do). HALO_H3_MENU_GLASS=0: one layer, as before */
		if (ui_linear() && !(getenv("HALO_H3_MENU_GLASS") && !atoi(getenv("HALO_H3_MENU_GLASS"))))
		{
			unsigned long n = (unsigned long)(texture->width * texture->height), i, seen = 0, glass = 0;
			float behind = getenv("HALO_H3_MENU_GLASS_BACKGROUND") ? (float)atof(getenv("HALO_H3_MENU_GLASS_BACKGROUND")) : 0.02f;
			unsigned char *glow;

			for (i = 0; i < n; i++)
			{
				unsigned char const *q = pixels[k] + 4 * i;
				float a = q[3] / 255.0f, c = (q[0] > q[1] ? (q[0] > q[2] ? q[0] : q[2]) : (q[1] > q[2] ? q[1] : q[2])) / 255.0f;

				if (q[3] < 4)
					continue;
				seen++;
				if (q[3] < 160 && c * sqrtf(a) > 2.0f * (1.0f - sqrtf(1.0f - a)))
					glass++;
			}
			if (seen > 16 && glass * 10 >= seen * 9 && (glow = calloc((size_t)(tw * th), 4)) != NULL)
			{
				for (y = 0; y < texture->height; y++)
				{
					for (x = 0; x < texture->width; x++)
					{
						unsigned char *q = pixels[k] + 4 * (y * texture->width + x), *o = glow + 4 * (y * tw + x);
						float a = q[3] / 255.0f;
						int c;

						for (c = 0; c < 3; c++)
						{
							float light = (q[c] / 255.0f) * (q[c] / 255.0f) * a;

							o[2 - c] = (unsigned char)(255.0f * (sqrtf(behind + light) - sqrtf(behind)) + 0.5f);
							q[c] = 0;
						}
						o[3] = 255;
						q[3] = (unsigned char)(255.0f * (1.0f - sqrtf(1.0f - a)) + 0.5f);
					}
				}
				texture->glow = texture_new(tw, th, glow);
				free(glow);
				platform_log("h3 menu: %s: a lit glass (%lu of %lu texels), drawn as its darkening and its light", h3_cache_tag_name(cache, texture->tag),
					glass, seen);
			}
		}
		if (ui_linear() && !texture->glow)
		{
			unsigned long n = (unsigned long)(texture->width * texture->height), i;

			for (i = 0; i < n; i++)
				ui_linear_texel(pixels[k] + 4 * i);
		}
		if ((bgra = calloc((size_t)(tw * th), 4)) != NULL)
		{
			for (y = 0; y < texture->height; y++)
			{
				for (x = 0; x < texture->width; x++)
				{
					unsigned char const *in = pixels[k] + 4 * (y * texture->width + x);
					unsigned char *out = bgra + 4 * (y * tw + x);

					out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = in[3];
				}
			}
			texture->bitmap = texture_new(tw, th, bgra);
			texture->texture_width = tw;
			texture->texture_height = th;
			free(bgra);
		}
		h3_bitmap_free(pixels[k]);
		/* (the roster's bar: its nameplates, the tag's other images - the 360's four, plain, Seventh
		Column, Pro, Bungie -, each read as a texture of its own; a tag with fewer has none of them) */
		if (!texture->image && h3_cache_tag_name(cache, texture->tag) && strstr(h3_cache_tag_name(cache, texture->tag), "roster_unfocused_ui"))
		{
			long image, other;

			for (image = 1; image < H3M_NAMEPLATE_BARS && h3m.texture_count < H3M_MAXIMUM_TEXTURES; image++)
			{
				for (other = 0; other < h3m.texture_count && !(h3m.textures[other].tag == texture->tag && h3m.textures[other].image == image); other++)
					;
				if (other < h3m.texture_count)
					continue;
				memset(&h3m.textures[other], 0, sizeof(h3m.textures[0]));
				h3m.textures[other].tag = texture->tag;
				h3m.textures[other].image = image;
				h3m.texture_count++;
			}
		}
		if (h3_cache_tag_get(cache, texture->tag, &t) && h3_cache_block(cache, t.address + 0x54, 0x40, &count, &sequences))
		{
			for (s = 0; s < count && s < H3M_MAXIMUM_SEQUENCES; s++)
			{
				long sprite_count;
				unsigned long sprites;

				texture->sequences[s][0] = 0.0f, texture->sequences[s][1] = 1.0f;
				texture->sequences[s][2] = 0.0f, texture->sequences[s][3] = 1.0f;
				if (h3_cache_block(cache, sequences + 0x40 * (unsigned long)s + 0x34, 0x20, &sprite_count, &sprites) && sprite_count > 0)
				{
					long f;

					for (f = 0; s == 0 && f < sprite_count && f < H3M_MAXIMUM_FRAMES; f++)
					{
						texture->frames[f][0] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 8);
						texture->frames[f][1] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0xC);
						texture->frames[f][2] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0x10);
						texture->frames[f][3] = h3_cache_readf(cache, sprites + 0x20 * (unsigned long)f + 0x14);
						texture->frame_count = (short)(f + 1);
						/* (the sprite's image, 0x0: another than the first is read as a texture of its own) */
						texture->frame_images[f] = h3_cache_read16(cache, sprites + 0x20 * (unsigned long)f);
						if (!texture->image && texture->frame_images[f] > 0 && texture->frame_images[f] < 16 &&
							h3m.texture_count < H3M_MAXIMUM_TEXTURES)
						{
							long other;

							for (other = 0; other < h3m.texture_count && !(h3m.textures[other].tag == texture->tag &&
								h3m.textures[other].image == texture->frame_images[f]); other++)
								;
							if (other == h3m.texture_count)
							{
								memset(&h3m.textures[other], 0, sizeof(h3m.textures[0]));
								h3m.textures[other].tag = texture->tag;
								h3m.textures[other].image = texture->frame_images[f];
								h3m.texture_count++;
							}
						}
					}
					texture->sequences[s][0] = h3_cache_readf(cache, sprites + 8);
					texture->sequences[s][1] = h3_cache_readf(cache, sprites + 0xC);
					texture->sequences[s][2] = h3_cache_readf(cache, sprites + 0x10);
					texture->sequences[s][3] = h3_cache_readf(cache, sprites + 0x14);
				}
			}
			texture->sequence_count = (short)(count < H3M_MAXIMUM_SEQUENCES ? count : H3M_MAXIMUM_SEQUENCES);
		}
	}
}

/* every texture made again (the emblem's image or colours changed) */
static void textures_reload(void)
{
	struct h3_cache *cache;
	char why[H3_CACHE_WHY_SIZE];
	long k;

	why[0] = 0;
	if (!(cache = h3_cache_open(h3_maps_directory_of("mainmenu"), "mainmenu", why, sizeof(why))))
		return;
	for (k = 0; k < h3m.texture_count; k++)
	{
		if (h3m.textures[k].bitmap)
		{
			if (h3m.textures[k].bitmap->hardware_format)
				rasterizer_bitmap_delete(h3m.textures[k].bitmap);
			free(h3m.textures[k].bitmap);
		}
		if (h3m.textures[k].glow)
		{
			if (h3m.textures[k].glow->hardware_format)
				rasterizer_bitmap_delete(h3m.textures[k].glow);
			free(h3m.textures[k].glow);
		}
		h3m.textures[k].bitmap = h3m.textures[k].glow = NULL;
	}
	textures_read(cache);
	h3_cache_close(cache);
}

/* a string of a screen's own by its id (else of any), as stored (UTF-8, kept while the menu is), NULL */
static char const *screen_string_raw(struct h3m_screen const *screen, unsigned long id)
{
	long i;

	if (!id || !h3m.strings)
		return NULL;
	for (i = screen->string_first; i < screen->string_first + screen->string_count && i < h3m.string_count; i++)
		if (h3m.strings[i].id == id)
			return h3m.string_data + h3m.strings[i].offset;
	for (i = 0; i < h3m.string_count; i++)
		if (h3m.strings[i].id == id)
			return h3m.string_data + h3m.strings[i].offset;
	return NULL;
}

/* a string of a screen's own that begins with prefix (else the prefix itself) */
static void screen_string_by_text(struct h3m_screen const *screen, char const *prefix, wchar_t *out, long size)
{
	long i;
	size_t length = strlen(prefix);

	wide_from_ascii(out, size, prefix);
	for (i = screen->string_first; h3m.strings && i < screen->string_first + screen->string_count && i < h3m.string_count; i++)
	{
		char const *text = h3m.string_data + h3m.strings[i].offset;

		if (!strncmp(text, prefix, length))
		{
			wide_from_utf8(out, size, text);
			return;
		}
	}
}

/* a spinner's options from its datasource (dsrc: elements 0x10 of 0x28, each one's string id
values 0x18 of 8 - a name and its value: the first the option's name, another, when its text
differs, its description) */
static void spinner_read(struct h3_cache *cache, struct h3m_screen const *screen, char const *path, struct h3m_spinner *spinner)
{
	char full[160];
	long tag, count, k;
	unsigned long elements;
	struct h3_cache_tag t;

	snprintf(full, sizeof(full), "ui\\halox\\start_menu\\panes\\%s", path);
	tag = h3_cache_find_tag(cache, 'dsrc', full);
	spinner->count = 0;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x10, 0x28, &count, &elements))
	{
		platform_log("h3 menu: spinner %s: not read", path);
		return;
	}
	for (k = 0; k < count && spinner->count < H3M_MAXIMUM_OPTIONS; k++)
	{
		struct h3m_option *option = &spinner->options[spinner->count];
		long values, j;
		unsigned long pairs;

		memset(option, 0, sizeof(*option));
		if (!h3_cache_block(cache, elements + 0x28 * (unsigned long)k + 0x18, 8, &values, &pairs))
			continue;
		for (j = 0; j < values; j++)
		{
			char const *text = screen_string_raw(screen, h3_cache_read32(cache, pairs + 8 * (unsigned long)j + 4));

			if (!text)
				continue;
			if (!option->name)
				option->name = text;
			else if (strcmp(text, option->name) && !strchr(text, '<'))
				option->description = text;
		}
		if (option->name)
			spinner->count++;
	}
	if (getenv("HALO_H3_MENU_LOG"))
		platform_log("h3 menu: spinner %s: %d options (%s ...)", path, (int)spinner->count, spinner->count ? spinner->options[0].name : "-");
}

/* a constants datasource's first value (dsrc: its first element's integer values 0x0 of 8 - a name and the value); 0
when not read */
static long datasource_integer(struct h3_cache *cache, char const *path)
{
	long tag = h3_cache_find_tag(cache, 'dsrc', path), count, values;
	unsigned long elements, pairs;
	struct h3_cache_tag t;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_block(cache, t.address + 0x10, 0x28, &count, &elements) ||
		count < 1 || !h3_cache_block(cache, elements, 8, &values, &pairs) || values < 1)
	{
		return 0;
	}
	return (long)h3_cache_read32(cache, pairs + 4);
}

static void spinners_read(struct h3_cache *cache)
{
	static char const *const sources[H3M_PANE_SLOTS][H3M_PANE_ROWS] =
	{
		[_h3m_slot_controls] = { "settings_controls\\spinner_look_inversion", "settings_controls\\spinner_look_sensitivity",
			"settings_controls\\spinner_button_layout", "settings_controls\\spinner_joystick_layout", "settings_controls\\spinner_auto_look_center",
			"settings_controls\\spinner_crouch_lock" },
		[_h3m_slot_voice] = { "settings_voice\\spinner_voice_mute", "settings_voice\\spinner_voice_matchmaking", "settings_voice\\spinner_voice_proximity" },
		[_h3m_slot_display] = { "settings_display\\spinner_display_subtitles", "settings_display\\spinner_display_brightness" },
		[_h3m_slot_model] = { "settings_appearance_model\\spinner_model" },
		[_h3m_slot_colors] = { "settings_appearance_colors\\colors", "settings_appearance_colors\\colors", "settings_appearance_colors\\colors",
			"settings_appearance_colors\\colors", "settings_appearance_colors\\colors", "settings_appearance_colors\\colors" },
		[_h3m_slot_emblem] = { "settings_appearance_emblem\\foreground_emblems", "settings_appearance_emblem\\background_emblems" },
	};
	static short const screens[H3M_PANE_SLOTS] = { _h3m_screen_settings, _h3m_screen_settings_controls, _h3m_screen_settings_appearance,
		_h3m_screen_settings_voice, _h3m_screen_settings_display, _h3m_screen_settings_model, _h3m_screen_settings_colors,
		_h3m_screen_settings_emblem, _h3m_screen_hq };
	static char const *const model_rows[] = { "ARMOR CLASSIFICATION", "HEAD", "LEFT SHOULDER", "RIGHT SHOULDER", "BODY" };
	static char const *const color_rows[] = { "Armor Primary", "Armor Secondary", "Armor Detail", "Emblem Primary", "Emblem Secondary",
		"Emblem Background" };
	static char const *const emblem_rows[] = { "Icons:", "Backgrounds:", "Toggle Icon" };
	static char const *const regions[2][4] = { { "spartan_helmet_", "spartan_leftshoulder_", "spartan_rightshoulder_", "spartan_body_" },
		{ "elite_head_", "elite_leftshoulder_", "elite_rightshoulder_", "elite_body_" } };
	struct h3m_screen const *model = &h3m.screens[_h3m_screen_settings_model];
	short slot, row, species, region;
	long i;

	memset(h3m_spinners, 0, sizeof(h3m_spinners));
	memset(h3m_armor, 0, sizeof(h3m_armor));
	for (slot = 0; slot < H3M_PANE_SLOTS; slot++)
		for (row = 0; row < H3M_PANE_ROWS; row++)
			if (sources[slot][row])
				spinner_read(cache, &h3m.screens[screens[slot]], sources[slot][row], &h3m_spinners[slot][row]);
	/* (the emblem's second colour's layer: on or off) */
	h3m_spinners[_h3m_slot_emblem][2].count = 2;
	h3m_spinners[_h3m_slot_emblem][2].options[0].name = "On";
	h3m_spinners[_h3m_slot_emblem][2].options[1].name = "Off";
	/* (BUTTON LAYOUT: the disc's six, as they are - each Halo 3's own layout by its name,
	controller_layout.c; the order logged for tests) */
	{
		struct h3m_spinner *buttons = &h3m_spinners[_h3m_slot_controls][2];

		if (getenv("HALO_H3_MENU_LOG"))
		{
			short k;

			for (k = 0; k < buttons->count; k++)
				platform_log("h3 menu: button layout %d %s: preset %d", (int)k, buttons->options[k].name ? buttons->options[k].name : "-",
					controller_layout_game_preset_named(CONTROLLER_GAME_HALO3, buttons->options[k].name));
		}
	}
	for (row = 0; row < (short)NUMBEROF(model_rows); row++)
		screen_string_by_text(model, model_rows[row], h3m.settings_texts[_h3m_slot_model][row], 48);
	for (row = 0; row < (short)NUMBEROF(color_rows); row++)
		screen_string_by_text(&h3m.screens[_h3m_screen_settings_colors], color_rows[row], h3m.settings_texts[_h3m_slot_colors][row], 48);
	{
		static char const *const described[] = { "The primary armor color", "The secondary armor color", "The armor detail color",
			"This color is applied to the primary", "This color is applied to the secondary", "The emblem background color" };

		for (row = 0; row < (short)NUMBEROF(described); row++)
			screen_string_by_text(&h3m.screens[_h3m_screen_settings_colors], described[row], h3m.settings_descriptions[_h3m_slot_colors][row], H3M_TEXT);
		screen_string_by_text(&h3m.screens[_h3m_screen_settings_emblem], "Select an icon", h3m.settings_descriptions[_h3m_slot_emblem][0], H3M_TEXT);
	}
	for (row = 0; row < (short)NUMBEROF(emblem_rows); row++)
		screen_string_by_text(&h3m.screens[_h3m_screen_settings_emblem], emblem_rows[row], h3m.settings_texts[_h3m_slot_emblem][row], 48);
	/* (the armour's parts: the ARMOR screen's strings named "spartan_helmet_mp_cobra" - its name -
	and "..._description", in the strings' own order; the part's key the model's permutation's) */
	for (i = model->string_first; h3m.strings && i < model->string_first + model->string_count && i < h3m.string_count; i++)
	{
		char const *id = h3_cache_string(cache, h3m.strings[i].id);
		size_t length = id ? strlen(id) : 0;

		if (!id || (length > 12 && !strcmp(id + length - 12, "_description")))
			continue;
		for (species = 0; species < 2; species++)
		{
			for (region = 0; region < 4; region++)
			{
				struct h3m_spinner *spinner = &h3m_armor[species][region];
				size_t prefix = strlen(regions[species][region]);
				struct h3m_option *option;
				char const *key = id + prefix;
				char described[96];
				long j;

				if (strncmp(id, regions[species][region], prefix) || spinner->count >= H3M_MAXIMUM_OPTIONS)
					continue;
				option = &spinner->options[spinner->count++];
				memset(option, 0, sizeof(*option));
				option->name = h3m.string_data + h3m.strings[i].offset;
				snprintf(option->key, sizeof(option->key), "%s", !strncmp(key, "mp_", 3) ? key + 3 : key);
				snprintf(described, sizeof(described), "%s_description", id);
				for (j = model->string_first; j < model->string_first + model->string_count && j < h3m.string_count; j++)
				{
					char const *other = h3_cache_string(cache, h3m.strings[j].id);

					if (other && !strcmp(other, described))
					{
						option->description = h3m.string_data + h3m.strings[j].offset;
						break;
					}
				}
			}
		}
	}
	if (getenv("HALO_H3_MENU_LOG"))
	{
		static short const rows[3][2] = { { _h3m_slot_display, 0 }, { _h3m_slot_display, 1 }, { _h3m_slot_controls, 5 } };
		short k, n;

		for (k = 0; k < 3; k++)
			for (n = 0; n < h3m_spinners[rows[k][0]][rows[k][1]].count; n++)
				platform_log("h3 menu: spinner %d.%d option %d: %s", (int)rows[k][0], (int)rows[k][1], (int)n,
					h3m_spinners[rows[k][0]][rows[k][1]].options[n].name ? h3m_spinners[rows[k][0]][rows[k][1]].options[n].name : "?");
	}
	/* (each part's own name kept, and the map's LOCKED found: Halo 3's list's name and description for a piece not
	unlocked, start_menu_settings_appearance_model.cpp's c_model_customization_selections_datasource) */
	for (species = 0; species < 2; species++)
		for (region = 0; region < 4; region++)
			for (i = 0; i < h3m_armor[species][region].count; i++)
			{
				struct h3m_option *option = &h3m_armor[species][region].options[i];

				option->own_name = option->name;
				option->own_description = option->description;
				option->locked = FALSE;
			}
	h3m_armour_locks_at = 0;
	h3m_locked_name = screen_string_raw(model, h3_cache_string_id(cache, "locked"));
	h3m_locked_description = screen_string_raw(model, h3_cache_string_id(cache, "locked_description"));
	if (!h3m_locked_name)
		h3m_locked_name = "LOCKED";
	if (getenv("HALO_H3_ARMOR_LOG"))
		platform_log("h3 armor: the menu's locked piece: \"%s\"", h3m_locked_name);
	platform_log("h3 menu: armour: Spartan %d %d %d %d, Elite %d %d %d %d parts; %d colours, %d emblems, %d backgrounds", (int)h3m_armor[0][0].count,
		(int)h3m_armor[0][1].count, (int)h3m_armor[0][2].count, (int)h3m_armor[0][3].count, (int)h3m_armor[1][0].count, (int)h3m_armor[1][1].count,
		(int)h3m_armor[1][2].count, (int)h3m_armor[1][3].count, (int)h3m_spinners[_h3m_slot_colors][0].count,
		(int)h3m_spinners[_h3m_slot_emblem][0].count, (int)h3m_spinners[_h3m_slot_emblem][1].count);
}

/* ---------- private code: the load */

static void h3m_discard(void)
{
	long k;

	for (k = 0; k < h3m.texture_count; k++)
	{
		if (h3m.textures[k].bitmap)
		{
			if (h3m.textures[k].bitmap->hardware_format)
				rasterizer_bitmap_delete(h3m.textures[k].bitmap);
			free(h3m.textures[k].bitmap);
		}
		if (h3m.textures[k].glow)
		{
			if (h3m.textures[k].glow->hardware_format)
				rasterizer_bitmap_delete(h3m.textures[k].glow);
			free(h3m.textures[k].glow);
		}
		h3m.textures[k].bitmap = h3m.textures[k].glow = NULL;
	}
	if (h3m.white)
	{
		if (h3m.white->hardware_format)
			rasterizer_bitmap_delete(h3m.white);
		free(h3m.white);
	}
	free(h3m.strings);
	free(h3m.string_data);
	h3m.white = NULL;
	h3m.strings = NULL;
	h3m.string_data = NULL;
	h3m.string_count = 0;
	h3m.texture_count = 0;
	h3m.camera_count = 0;
	h3m.color_count = 0;
	for (k = 0; k < h3m.picture_count; k++)
	{
		if (h3m.pictures[k].bitmap)
		{
			if (h3m.pictures[k].bitmap->hardware_format)
				rasterizer_bitmap_delete(h3m.pictures[k].bitmap);
			free(h3m.pictures[k].bitmap);
		}
	}
	h3m.picture_count = 0;
	h3m.animation_count = 0;
	h3m.collection_count = 0;
	h3m.loaded = FALSE;
	memset(h3m.screens, 0, sizeof(h3m.screens));
}

/* the wigl's text colours (MCC's layout: 0x54 the default, presets 0x74 of 0x14: name 0, colour 4 - alpha, red,
green, blue; the 360's 0x44 and 0x64) */
static void colors_read(struct h3_cache *cache)
{
	long tag = h3_cache_find_tag(cache, 'wigl', NULL), count, k;
	struct h3_cache_tag t;
	unsigned long presets;

	h3m.default_color[0] = h3m.default_color[1] = h3m.default_color[2] = 1.0f;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t))
		return;
	for (k = 0; k < 3; k++)
		h3m.default_color[k] = h3_cache_readf(cache, t.address + 0x54 + 4 + 4 * k);
	if (h3_cache_block(cache, t.address + 0x74, 0x14, &count, &presets))
	{
		for (k = 0; k < count && h3m.color_count < 32; k++)
		{
			unsigned long at = presets + 0x14 * (unsigned long)k;
			int c;

			h3m.color_ids[h3m.color_count] = h3_cache_read32(cache, at);
			for (c = 0; c < 3; c++)
				h3m.colors[h3m.color_count][c] = h3_cache_readf(cache, at + 8 + 4 * c);
			h3m.color_count++;
		}
	}
}

/* a screen's string by its string id's name (its unic's English range) */
/* (a screen's string by its name as stored - UTF-8, its tokens in it -, NULL) */
static char const *named_string_raw(struct h3_cache *cache, struct h3m_screen const *screen, char const *name)
{
	long i;

	for (i = screen->string_first; i < screen->string_first + screen->string_count && i < h3m.string_count; i++)
	{
		char const *id = h3_cache_string(cache, h3m.strings[i].id);

		if (id && !strcmp(id, name))
			return h3m.string_data + h3m.strings[i].offset;
	}
	return NULL;
}

static void named_string(struct h3_cache *cache, struct h3m_screen const *screen, char const *name, wchar_t *out, long size)
{
	long i;

	wide_from_ascii(out, size, name);
	for (i = screen->string_first; i < screen->string_first + screen->string_count && i < h3m.string_count; i++)
	{
		char const *id = h3_cache_string(cache, h3m.strings[i].id);

		if (id && !strcmp(id, name))
		{
			wide_from_utf8(out, size, h3m.string_data + h3m.strings[i].offset);
			return;
		}
	}
}

#include "h3_menu_theater.inc"

static void screen_open(short screen, short focus);
/* (h3_menu_choice_open) a question of the game's own in this front end's dialog (h2_workshop_join.c's): its title,
message and up to three answers; its answer kept for the asker - NONE until there is one, the answer's row, or count
for B */
static struct
{
	boolean open;
	short count;
	short answer;
	char title[64];
	char message[256];
	char words[3][24];
} h3m_choice = { FALSE, 0, NONE, "", "", { "", "", "" } };
/* (its words, for the dialog's rows and texts: below) */
static boolean h3m_choice_up(void);
static short h3m_choice_count(void);
static char const *h3m_choice_word(short row);
static char const *h3m_choice_line(boolean title);
static boolean h3o_network_accept(short focus);
static void h3o_live_gone(void);
static void h3o_live_list_open(void);
static void h3o_direct_open(void);

static void h3m_load(void)
{
	struct h3_cache *cache;
	struct h3m_raw raw;
	char why[H3_CACHE_WHY_SIZE];
	long s, k;

	if (h3m.tried && h3m.scenario_index == global_scenario_index && h3m.generation == halo_map_generation)
		return;
	h3m_discard();
	rows_shown_make();
	h3m.tried = TRUE;
	h3m.scenario_index = global_scenario_index;
	h3m.generation = halo_map_generation;
	why[0] = 0;
	if (!(cache = h3_cache_open(h3_maps_directory_of("mainmenu"), "mainmenu", why, sizeof(why))))
	{
		platform_log("h3 menu: mainmenu: %s", why);
		return;
	}
	if (!raw_open(&raw, "mainmenu"))
	{
		platform_log("h3 menu: mainmenu: not the Xbox 360's (its strings are read from the 360's file)");
		h3_cache_close(cache);
		return;
	}
	strings_read(&raw);
	cameras_read(&raw);
	screen_effect_read(&raw);
	tracks_read(cache, &raw);
	actors_read(&raw);
	lights_read(&raw);
	profile_read();
	/* (the profile's colours: matg's block at 0x188 of the 360's tag, 30 of 0xC - red, green, blue) */
	{
		unsigned long matg = raw_find(&raw, 'matg', NULL);
		unsigned char block[12], c[12];
		long i;

		h3m.profile_color_count = 0;
		if (matg && raw_at(&raw, matg + 0x188, 12, block) && be32(block) <= 64)
		{
			for (i = 0; i < (long)be32(block) && i < 32 && raw_at(&raw, raw_v2f(&raw, be32(block + 4)) + 12 * (unsigned long)i, 12, c); i++)
			{
				int k;
				unsigned long rgb = 0;

				for (k = 0; k < 3; k++)
				{
					float v = bef(c + 4 * k);

					rgb = (rgb << 8) | (unsigned long)(255.0f * (v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v) + 0.5f);
				}
				h3m.profile_colors[i] = rgb;
				h3m.profile_color_count = i + 1;
			}
		}
		platform_log("h3 menu: %ld profile colours", h3m.profile_color_count);
	}
	/* (tests: HALO_H3_EMBLEM_SHEET=bitmap - its images side by side, 16 across, emblem-sheet.ppm) */
	if (getenv("HALO_H3_EMBLEM_SHEET"))
	{
		long tag = h3_cache_find_tag(cache, 'bitm', getenv("HALO_H3_EMBLEM_SHEET")), image;
		unsigned char *sheet = NULL;
		unsigned long side = 0;

		for (image = 0; tag != NONE && image < 128; image++)
		{
			unsigned char *pixels = NULL;
			unsigned long w = 0, h = 0, x, y;

			h3_bitmap_image_read_rgba(cache, tag, image, &pixels, &w, &h);
			if (!pixels)
				break;
			if (!sheet)
			{
				side = w;
				sheet = calloc(16 * side * 8 * side, 3);
			}
			for (y = 0; sheet && y < h && y < side; y++)
				for (x = 0; x < w && x < side; x++)
				{
					unsigned char *o = sheet + 3 * (((image / 16) * side + y) * 16 * side + (image % 16) * side + x);
					unsigned char const *p = pixels + 4 * (y * w + x);
					int c;

					for (c = 0; c < 3; c++)
						o[c] = (unsigned char)(p[c] * p[3] / 255);
				}
			h3_bitmap_free(pixels);
		}
		if (sheet)
		{
			FILE *f = fopen("emblem-sheet.ppm", "wb");

			if (f)
			{
				fprintf(f, "P6 %lu %lu 255\n", 16 * side, 8 * side);
				fwrite(sheet, 3, 16 * side * 8 * side, f);
				fclose(f);
			}
			platform_log("h3 menu: emblem sheet: %ld images of %lu", image, side);
			free(sheet);
		}
	}
	colors_read(cache);
	{
		long skin = h3_cache_find_tag(cache, 'skn3', "ui\\halox\\common\\roster\\roster");
		struct h3_cache_tag t;
		long count;
		unsigned long elements;
		static short const zero[2] = { 0, 0 };

		memset(&h3m_roster, 0, sizeof(h3m_roster));
		if (skin != NONE && h3_cache_tag_get(cache, skin, &t))
		{
			if (h3_cache_block(cache, t.address + 0x4, 0x4C, &count, &elements))
				for (k = 0; k < count && h3m_roster.text_count < (short)NUMBEROF(h3m_roster.texts); k++)
					text_widget_read(cache, elements + 0x4C * (unsigned long)k, zero, &h3m_roster.texts[h3m_roster.text_count++]);
			if (h3_cache_block(cache, t.address + 0x10, 0x6C, &count, &elements))
				for (k = 0; k < count && h3m_roster.bitmap_count < (short)NUMBEROF(h3m_roster.bitmaps); k++)
				{
					bitmap_widget_read(cache, elements + 0x6C * (unsigned long)k, zero, &h3m_roster.bitmaps[h3m_roster.bitmap_count]);
					texture_want(h3m_roster.bitmaps[h3m_roster.bitmap_count++].tag);
				}
		}
	}
	for (s = 0; s < NUMBER_OF_H3M_SCREENS; s++)
	{
		struct h3m_screen *screen = &h3m.screens[s];

		screen_read(cache, &raw, h3_cache_find_tag(cache, 'scn3', h3m_screen_tags[s]), screen, 0, h3m_screen_groups[s], h3m_screen_legends[s]);
		for (k = 0; k < screen->bitmap_count; k++)
			texture_want(screen->bitmaps[k].tag);
		for (k = 0; k < screen->list_count; k++)
		{
			if (screen->lists[k].skin_bar_present)
				texture_want(screen->lists[k].skin_bar.tag);
		}
		platform_log("h3 menu: %s: %d bitmaps, %d texts, %d lists, strings %ld+%ld", h3m_screen_tags[s], (int)screen->bitmap_count,
			(int)screen->text_count, (int)screen->list_count, screen->string_first, screen->string_count);
		/* (the Theater's strings, the selection screen's and the Theater lobby's: h3_menu_theater.inc) */
		if (s == _h3m_screen_selection_film)
			h3mf_strings_read(cache, screen, &h3m.screens[_h3m_screen_lobby_theater]);
		/* (HALO_H3_MENU_LOG: each text's and picture's name, the place each is drawn) */
		if (getenv("HALO_H3_MENU_LOG"))
		{
			for (k = 0; k < screen->text_count; k++)
				platform_log("h3 menu:   text %s (%s) at %d %d %d %d", screen->texts[k].name, screen->texts[k].value_name,
					(int)screen->texts[k].bounds[0], (int)screen->texts[k].bounds[1], (int)screen->texts[k].bounds[2], (int)screen->texts[k].bounds[3]);
			for (k = 0; k < screen->bitmap_count; k++)
				platform_log("h3 menu:   picture %s at %d %d %d %d", screen->bitmaps[k].name, (int)screen->bitmaps[k].bounds[0],
					(int)screen->bitmaps[k].bounds[1], (int)screen->bitmaps[k].bounds[2], (int)screen->bitmaps[k].bounds[3]);
		}
	}
	h3m.arrow_tags[0] = h3_cache_find_tag(cache, 'bitm', "ui\\halox\\start_menu\\panes\\common\\spinner\\left_arrow");
	h3m.arrow_tags[1] = h3_cache_find_tag(cache, 'bitm', "ui\\halox\\start_menu\\panes\\common\\spinner\\right_arrow");
	for (k = 0; k < 2; k++)
		if (h3m.arrow_tags[k] != NONE)
			texture_want(h3m.arrow_tags[k]);
	/* (the scenario's appearance scene's backdrop - two "matte_appearance" scenery behind its bipeds, a
	self-illuminated picture of light shafts: drawn as the armour card's field. HALO_H3_MENU_CARD_MATTE=0: the older gradient) */
	h3m.matte_tag = getenv("HALO_H3_MENU_CARD_MATTE") && !atoi(getenv("HALO_H3_MENU_CARD_MATTE")) ? NONE :
		h3_cache_find_tag(cache, 'bitm', "levels\\ui\\mainmenu\\objects\\matte_appearance\\bitmaps\\matte_appearance");
	texture_want(h3m.matte_tag);
	textures_read(cache);
	/* (the settings pane, its sub-panes, then HEADQUARTERS) */
	for (s = _h3m_screen_settings; s <= _h3m_screen_settings + H3M_PANES; s++)
	{
		short screen_index = (short)(s < _h3m_screen_settings + H3M_PANES ? s : _h3m_screen_hq), slot = pane_slot(screen_index), count;
		char const *const (*rows)[2] = pane_rows(screen_index, &count);

		for (k = 0; rows && k < count && k < H3M_PANE_ROWS; k++)
		{
			wchar_t *row_text_ = h3m.settings_texts[slot][k], *description = h3m.settings_descriptions[slot][k];
			wchar_t *value = h3m.settings_values[slot][k], made[64];
			char const *value_name = slot < H3M_PANES ? h3m_settings_values[slot][k] : NULL;
			char name[96];
			long n, j;

			named_string(cache, &h3m.screens[screen_index], rows[k][0], row_text_, 48);
			named_string(cache, &h3m.screens[screen_index], rows[k][1], description, H3M_TEXT);
			value[0] = 0;
			if (value_name)
				named_string(cache, &h3m.screens[screen_index], value_name, value, 48);
			/* (a row's own tokens: "Service Tag: <service-tag/>" - the roster's stand-in tag -,
			"GENDER: <gender/>" - a new profile's. The token is cut from the string as stored:
			the conversion to wide characters drops tokens) */
			{
				char const *raw = named_string_raw(cache, &h3m.screens[screen_index], rows[k][0]), *token = raw ? strchr(raw, '<') : NULL;
				char cut[96];

				if (token)
				{
					snprintf(cut, sizeof(cut), "%.*s", (int)MIN((long)(token - raw), 90L), raw);
					wide_from_utf8(row_text_, 48, cut);
					for (n = 0; row_text_[n]; n++)
						;
					if (!strcmp(rows[k][0], "service_tag"))
					{
						wchar_t player[16];
						char tag[8];

						local_profile_name(player, NUMBEROF(player));
						if (getenv("HALO_H3_SERVICE_TAG"))
							snprintf(tag, sizeof(tag), "%.4s", getenv("HALO_H3_SERVICE_TAG"));
						else
							snprintf(tag, sizeof(tag), "%c117", player[0] >= L'a' && player[0] <= L'z' ? (char)(player[0] - 32) :
								player[0] > 32 && player[0] < 127 ? (char)player[0] : 'X');
						wide_from_ascii(made, NUMBEROF(made), tag);
					}
					else
						wide_from_ascii(made, NUMBEROF(made), !strcmp(rows[k][0], "gender") ? "MALE" : "");
					for (j = 0; made[j] && n < 47; j++)
						row_text_[n++] = made[j];
					row_text_[n] = 0;
				}
			}
			/* (a description with a token - "Current Setting: <button-layout-description />", or
			all of it "<display_setting_description/>" -: the value's own description, its help) */
			{
				char const *raw = named_string_raw(cache, &h3m.screens[screen_index], rows[k][1]), *token = raw ? strchr(raw, '<') : NULL;
				static char const *const forms[] = { "%s_description", "%s_help" };
				char cut[160];
				int f;

				if (token)
				{
					snprintf(cut, sizeof(cut), "%.*s", (int)MIN((long)(token - raw), 150L), raw);
					wide_from_utf8(description, H3M_TEXT, cut);
					for (n = 0; description[n]; n++)
						;
					for (f = 0; f < 4; f++)
					{
						char const *of = f < 2 ? value_name : rows[k][0], *found;
						wchar_t wide[H3M_TEXT];

						if (!of)
							continue;
						snprintf(name, sizeof(name), forms[f & 1], of);
						if (!(found = named_string_raw(cache, &h3m.screens[screen_index], name)) || strchr(found, '<'))
							continue;
						wide_from_utf8(wide, H3M_TEXT, found);
						for (j = 0; wide[j] && n < H3M_TEXT - 1; j++)
							description[n++] = wide[j];
						description[n] = 0;
						break;
					}
				}
			}
		}
	}
	{
		struct h3m_screen const *main_screen = &h3m.screens[_h3m_screen_main];
		long r, i;

		for (r = 0; r < (long)NUMBEROF(h3m_main_items); r++)
		{
			wide_from_ascii(h3m.main_texts[r], 32, h3m_main_items[r]);
			for (i = main_screen->string_first; i < main_screen->string_first + main_screen->string_count && i < h3m.string_count; i++)
			{
				char const *name = h3_cache_string(cache, h3m.strings[i].id);

				if (name && !strcmp(name, h3m_main_items[r]))
				{
					wide_from_utf8(h3m.main_texts[r], 32, h3m.string_data + h3m.strings[i].offset);
					break;
				}
			}
		}
	}
	named_string(cache, &h3m.screens[_h3m_screen_settings_button], "button_layout_standard", h3m.settings_layouts[0], 48);
	named_string(cache, &h3m.screens[_h3m_screen_settings_stick], "joystick_layout_standard", h3m.settings_layouts[1], 48);
	spinners_read(cache);
	h3m.tip_cycle = datasource_integer(cache, "ui\\halox\\matchmaking\\searching_constants");
	/* (the profile last played made player 1's again, as Halo's menus make it: the game's name, controls and look are its) */
	if (player_ui_get_active_player_profile_index(0) == NONE)
	{
		boolean player_ui_assign_player1_profile(void);

		player_ui_assign_player1_profile();
	}
	look_from_store();
	h3_menu_scene_read(cache);
	raw_close(&raw);
	h3_cache_close(cache);
	for (k = 0; k < (long)NUMBEROF(h3m_missions); k++)
		mapinfo_read(h3m_missions[k], h3m.mission_names[k], 48, h3m.mission_descriptions[k], 128);
	for (k = 0; k < (long)NUMBEROF(h3m_maps); k++)
		mapinfo_read(h3m_maps[k], h3m.map_names[k], 48, h3m.map_descriptions[k], 128);
	h3m_workshop_read();
	{
		static unsigned char const white[4 * 4 * 4] =
		{
			255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
			255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		};
		/* (its pixels from a copy in the heap: the bitmap's pixel field is an
		Xbox address, which the program's own data has none of on 64-bit) */
		unsigned char *pixels = malloc(sizeof(white));

		h3m.white = NULL;
		if (pixels)
		{
			memcpy(pixels, white, sizeof(white));
			h3m.white = texture_new(4, 4, pixels);
			free(pixels);
		}
	}
	h3m.loaded = h3m.screens[_h3m_screen_main].read && h3m.string_count > 0;
	/* (the custom games lobby's first map The Pit, as a new profile's on the 360 - Xenia's lobby with a
	temporary profile; Construct before. Once: a map chosen stays) */
	{
		static boolean map_set;
		long k;

		for (k = 0; !map_set && k < (long)NUMBEROF(h3m_maps); k++)
			if (!strcmp(h3m_maps[k], "cyberdyne"))
				h3m.map = (short)k, map_set = TRUE;
	}
	h3m.depth = 1;
	h3m.difficulty = 1;
	h3m.mission = 0;
	h3m.stack[0] = _h3m_screen_main;
	h3m.focus[0] = H3M_MAIN_FIRST;
	h3m.camera_shown = NONE;
	h3m.shown_at = h3m.screen_at = system_milliseconds();
	h3m.at[0] = ui_now();
	h3m.revealed[0] = FALSE;
	h3m.leaving = NONE;
	h3m.focus_at = 0;
	h3m.editing = FALSE;
	/* (back from a Forge game's END GAME - its lobby, over the main menu, as Halo 3's) */
	if (h3m_forge_lobby_next && h3m.loaded)
	{
		long k;

		screen_open(_h3m_screen_lobby_forge, 1);
		/* (the lobby opened with the map it had last: the map of the game ended is its map now) */
		for (k = 0; k < (long)NUMBEROF(h3m_maps); k++)
		{
			if (h3m_forge_lobby_map[0] && !strcmp(h3m_maps[k], h3m_forge_lobby_map))
				h3m.map = (short)k;
		}
		h3m.leaving = NONE;
		platform_log("h3 menu: back to the Forge lobby (END GAME), its map %s", h3m_maps[h3m.map]);
	}
	h3m_forge_lobby_next = FALSE;
	/* (back from a custom game: its lobby, the party kept - as the 360 is back in its lobby after a game: h3_net.c) */
	{
		boolean forge = FALSE;

		/* (not after a Theater film: its lobby, below) */
		if (h3m.loaded && h3m.depth == 1 && !h3mf.back_next && h3_net_lobby_kept(&forge))
		{
			h3o_defaults();
			h3o.network = h3_net_mode() == H3_NET_LOCAL ? H3_NET_LOCAL : H3_NET_SYSTEM_LINK;
			screen_open(forge ? _h3m_screen_lobby_forge : _h3m_screen_lobby, forge ? _h3m_side_start : _h3m_lobby_start);
			h3m.leaving = NONE;
			platform_log("h3 menu: back to the custom games lobby (%s)", h3o.network == H3_NET_LOCAL ? "local" : "system link");
		}
	}
	/* (loaded again under XBOX LIVE GAMES: a join its host refused once connected - its files, full - sends this
	machine through this engine's main menu, and the front end's level is loaded anew at its main menu. The list
	again, with why, as it was left - or as the lobby's game going would have left it) */
	if (h3m.loaded && h3m.depth == 1 && (h3o.live_gone_said || (h3o.live && !h3_net_lobby_kept(NULL))))
	{
		char said[sizeof(h3o.live_note)];
		boolean was_said = h3o.live_gone_said;

		snprintf(said, sizeof(said), "%s", h3o.live_note);
		screen_open(_h3m_screen_lobby, _h3m_lobby_start);
		if (was_said)
		{
			screen_open(_h3m_screen_network, 0);
			h3o_live_list_open();
			snprintf(h3o.live_note, sizeof(h3o.live_note), "%s", said);
			h3o.live_note_row = NONE;
			h3o.live_gone_said = TRUE;
		}
		else
			h3o_live_gone();
		h3m.leaving = NONE;
		platform_log("h3 menu: back to XBOX LIVE GAMES (%s)", h3o.live_note);
	}
	appearance_apply();
	platform_log("h3 menu: %ld animations, %ld collections", h3m.animation_count, h3m.collection_count);
	platform_log("h3 menu: %s: %ld textures, %ld camera points, %ld text colours", h3m.loaded ? "Halo 3's front end" : "not read: this engine's menus",
		h3m.texture_count, h3m.camera_count, h3m.color_count);
}

/* ---------- private code: what each screen lists */

/* SELECT GAME TYPE's and SELECT MAP's rows: the two header rows, then the types (h3m_types) / the maps
in their names' alphabetical order, as Xenia lists them (the disc's map names: Construct, Epitaph, Guardian, ...) */
static short type_of_row(short row)
{
	return row >= H3M_LIST_HEADERS && row < H3M_LIST_HEADERS + (short)NUMBEROF(h3m_types) ? (short)(row - H3M_LIST_HEADERS) : (short)-1;
}

static short row_of_game(short game)
{
	short k;

	for (k = 0; k < (short)NUMBEROF(h3m_types); k++)
		if (h3m_types[k].game == game)
			return (short)(H3M_LIST_HEADERS + k);
	return H3M_LIST_HEADERS;
}

/* (wide strings compared here: this build's wchar_t is 16 bits, the C library's wcscmp reads 32) */
static int wide_compare(wchar_t const *a, wchar_t const *b)
{
	for (; *a && *a == *b; a++, b++)
		;
	return (int)*a - (int)*b;
}

/* (the lobby not shown - custom games' or Forge's - keeps its own map: lobby_map_for) */
static short h3m_map_other = -1;
static short map_order[H3M_MAXIMUM_MAPS];
static short map_order_count, map_order_stock;
static boolean map_order_made;

/* (port) the Workshop maps read again (the front end loaded): their names and descriptions after the stock ones', the
lobbies' maps kept by their files where they are still listed */
static void h3m_workshop_read(void)
{
	char chosen[WORKSHOP_MAP_LIST_LEVEL_SIZE], other[WORKSHOP_MAP_LIST_LEVEL_SIZE];
	short k;

	snprintf(chosen, sizeof(chosen), "%s", h3m.map >= H3M_STOCK_MAPS ? map_file(h3m.map) : "");
	snprintf(other, sizeof(other), "%s", h3m_map_other >= H3M_STOCK_MAPS ? map_file(h3m_map_other) : "");
	h3m_workshop_count = (short)halo2_mode_workshop_maps(3, h3m_workshop, H3M_WORKSHOP_MAPS);
	for (k = 0; k < h3m_workshop_count; k++)
	{
		struct workshop_map_entry const *entry = &h3m_workshop[k];

		wide_from_utf8(h3m.map_names[H3M_STOCK_MAPS + k], 48, entry->name[0] ? entry->name : entry->stem);
		wide_from_utf8(h3m.map_descriptions[H3M_STOCK_MAPS + k], H3M_TEXT, entry->description);
	}
	map_order_made = FALSE;
	/* (a Workshop map chosen before: its index now, else the list's first) */
	if (h3m.map >= H3M_STOCK_MAPS)
		h3m.map = 0;
	if (h3m_map_other >= H3M_STOCK_MAPS)
		h3m_map_other = 0;
	for (k = 0; k < h3m_workshop_count; k++)
	{
		if (chosen[0] && !strcmp(h3m_workshop[k].level, chosen))
			h3m.map = (short)(H3M_STOCK_MAPS + k);
		if (other[0] && !strcmp(h3m_workshop[k].level, other))
			h3m_map_other = (short)(H3M_STOCK_MAPS + k);
	}
}

/* whether a map is listed: its map is in the folder and is one of the files in use (halo2_mode.c) - the disc's levels
too, which were listed unseen: a folder may lack one, or hold the other set's (MCC's map in a folder of the disc's) */
static boolean map_installed(short map)
{
	/* (a Workshop map: listed, the game can play it - halo2_mode_workshop_maps) */
	if (map >= H3M_STOCK_MAPS)
		return map - H3M_STOCK_MAPS < h3m_workshop_count;
	/* (a custom map whose file has a stock map's name is not that map: it isn't listed as it) */
	return halo2_mode_multiplayer_map(h3m_maps[map]) && !halo2_mode_map_custom(h3m_maps[map]);
}

/* the maps listed, in their names' order */
static short map_rows(void)
{
	short k, j;

	if (!map_order_made)
	{
		map_order_count = 0;
		for (k = 0; k < (short)NUMBEROF(h3m_maps); k++)
			if (map_installed(k))
				map_order[map_order_count++] = k;
		map_order_stock = map_order_count;
		/* (the Workshop's after them, in the list's order - their names') */
		for (k = H3M_STOCK_MAPS; k < map_count(); k++)
			if (map_installed(k))
				map_order[map_order_count++] = k;
		for (k = 1; k < map_order_stock; k++)
			for (j = k; j > 0 && wide_compare(h3m.map_names[map_order[j - 1]], h3m.map_names[map_order[j]]) > 0; j--)
			{
				short t = map_order[j];

				map_order[j] = map_order[j - 1];
				map_order[j - 1] = t;
			}
		map_order_made = h3m.map_names[0][0] != 0;
		if (map_order_made)
		{
			short disc = 0;
			boolean listed = FALSE, other_listed = FALSE;

			for (k = 0; k < map_order_count; k++)
			{
				disc += map_order[k] < H3M_DISC_MAPS;
				listed |= map_order[k] == h3m.map;
				other_listed |= map_order[k] == h3m_map_other;
			}
			platform_log("h3 menu: %d maps listed (%d of the disc's %d, %d of the map packs', %d of the Workshop's)", (int)map_order_count,
				(int)disc, (int)H3M_DISC_MAPS, (int)(map_order_stock - disc), (int)(map_order_count - map_order_stock));
			/* (the lobbies' maps, the custom games' and Forge's: listed ones) */
			if (map_order_count > 0 && !listed)
				h3m.map = map_order[0];
			if (map_order_count > 0 && h3m_map_other >= 0 && !other_listed)
				h3m_map_other = map_order[0];
		}
	}
	return map_order_count;
}

/* SELECT MAP's rows: its two header rows, the stock maps, then - where there are any - the Workshop's header row and
its maps */
static short map_list_rows(void)
{
	short count = map_rows();

	return (short)(H3M_LIST_HEADERS + count + (count > map_order_stock ? 1 : 0));
}

static short map_of_row(short row)
{
	short count = map_rows(), at = (short)(row - H3M_LIST_HEADERS);

	if (at < 0)
		return (short)-1;
	if (at < map_order_stock)
		return map_order[at];
	/* (the Workshop's header row, then its maps) */
	if (count > map_order_stock && at > map_order_stock && at - 1 < count)
		return map_order[at - 1];
	return (short)-1;
}

/* a header row's words: the disc's two, or the Workshop's */
static char const *map_header_text(short row)
{
	if (row >= H3M_LIST_HEADERS && row - H3M_LIST_HEADERS == map_order_stock)
		return "Workshop";
	return h3m_list_headers[1][row < H3M_LIST_HEADERS ? row : 1];
}

static short row_of_map(short map)
{
	short row, count = map_list_rows();

	for (row = H3M_LIST_HEADERS; row < count; row++)
		if (map_of_row(row) == map)
			return row;
	return H3M_LIST_HEADERS;
}


static short screen_row_count(short screen)
{
	switch (screen)
	{
	case _h3m_screen_main: return h3m_main_shown_count;
	case _h3m_screen_difficulty: return (short)NUMBEROF(h3m_difficulties);
	case _h3m_screen_level: return (short)NUMBEROF(h3m_missions);
	case _h3m_screen_lobby: return H3M_LOBBY_ROWS;
	case _h3m_screen_lobby_forge: return H3M_SIDE_LOBBY_ROWS;
	case _h3m_screen_lobby_theater: return H3M_SIDE_LOBBY_ROWS;
	case _h3m_screen_switch_lobby: return h3m_lobbies_shown_count;
	case _h3m_screen_network: return (short)NUMBEROF(h3m_networks);
	case _h3m_screen_dialog: return (short)(h3m_choice_up() ? h3m_choice_count() : h3o.refusal_on || h3s_said_shown() ? 1 : 2);
	case _h3m_screen_friends: case _h3m_screen_player: case _h3m_screen_clan: return h3s_row_count(screen);
	case _h3m_screen_browser: return (short)h3o.listed_count;
	case _h3m_screen_options: return h3o.row_count;
	case _h3m_screen_lobby_campaign: return H3M_LOBBY_ROWS;
	case _h3m_screen_lobby_matchmaking: return 4;
	case _h3m_screen_playlists: return h3_match_playlist_count();
	case _h3m_screen_searching: return 0;
	case _h3m_screen_selection: return (short)(H3M_LIST_HEADERS + NUMBEROF(h3m_types));
	case _h3m_screen_settings_button: return h3m_spinners[_h3m_slot_controls][2].count > 0 ? h3m_spinners[_h3m_slot_controls][2].count : 1;
	case _h3m_screen_settings_stick: return h3m_spinners[_h3m_slot_controls][3].count > 0 ? h3m_spinners[_h3m_slot_controls][3].count : 1;
	case _h3m_screen_settings_model: return 5;
	case _h3m_screen_settings_colors: return 6;
	case _h3m_screen_settings_emblem: return (short)(emblem_lists_on() ? 2 : 3);
	case _h3m_screen_selection_map: return map_list_rows();
	case _h3m_screen_selection_film: return h3mf_rows();
	}
	{
		short count;

		if (pane_rows(screen, &count))
			return count > H3M_PANE_ROWS ? H3M_PANE_ROWS : count;
	}
	return 0;
}

/* a settings row's value: its spinner's chosen option, else the one read with the pane */
static boolean value_text(short slot, short row, wchar_t *out, long size)
{
	struct h3m_spinner const *spinner = spinner_of(slot, row);

	out[0] = 0;
	if (slot < 0 || slot >= H3M_PANE_SLOTS || row < 0 || row >= H3M_PANE_ROWS || size < 48)
		return FALSE;
	/* (the game controls' layouts: A opens their screens; the armour's parts, colours, emblem: on their own panes) */
	if (spinner && spinner->options[option_value(slot, row)].name)
		wide_from_utf8(out, size, spinner->options[option_value(slot, row)].name);
	else
	{
		memcpy(out, h3m.settings_values[slot][row], sizeof(wchar_t) * 48);
		out[47] = 0;
	}
	return out[0] != 0;
}

/* a settings row's description: its chosen option's where the datasource gives one (the game
controls' layouts: "Current Setting: " before it, as the pane's own string), else the row's */
static void description_text(short slot, short row, wchar_t *out, long size)
{
	struct h3m_spinner const *spinner = spinner_of(slot, row);
	char const *description = spinner ? spinner->options[option_value(slot, row)].description : NULL;

	out[0] = 0;
	if (slot < 0 || slot >= H3M_PANE_SLOTS || row < 0 || row >= H3M_PANE_ROWS || size < H3M_TEXT)
		return;
	if (description)
	{
		char made[512];

		snprintf(made, sizeof(made), "%s%s", slot == _h3m_slot_controls ? "Current Setting: " : "", description);
		wide_from_utf8(out, size, made);
		return;
	}
	memcpy(out, h3m.settings_descriptions[slot][row], sizeof(wchar_t) * H3M_TEXT);
	out[H3M_TEXT - 1] = 0;
}

/* (the appearance pane's GENDER: its row's text ends with the profile's) */
/* the player's service tag: the profile's once set (the appearance pane's SERVICE TAG), else
HALO_H3_SERVICE_TAG, else the name's first letter and 117 */
static void service_tag_now(char *tag, size_t size)
{
	wchar_t name[16];

	if (h3p.service_tag[0])
		snprintf(tag, size, "%.4s", h3p.service_tag);
	else if (getenv("HALO_H3_SERVICE_TAG"))
		snprintf(tag, size, "%.4s", getenv("HALO_H3_SERVICE_TAG"));
	else
	{
		local_profile_name(name, NUMBEROF(name));
		snprintf(tag, size, "%c117", name[0] >= L'a' && name[0] <= L'z' ? (char)(name[0] - 32) : name[0] >= L'A' && name[0] <= L'Z' ? (char)name[0] : 'X');
	}
}

static void row_text_fill(short screen, short row, wchar_t *out, long size)
{
	long n;

	/* (SERVICE TAG: the tag as it is now; while it is changed, the character under the caret blinks) */
	if (screen == _h3m_screen_settings_appearance && row == 0)
	{
		char tag[8], shown[12];

		for (n = 0; out[n] && out[n] != L':'; n++)
			;
		if (out[n] != L':' || n >= size - 10)
			return;
		service_tag_now(tag, sizeof(tag));
		snprintf(shown, sizeof(shown), " %s", tag);
		if (h3m_tag_edit.on && h3m_tag_edit.caret >= 0 && h3m_tag_edit.caret < (short)strlen(tag) && (ui_now() / 300) % 2)
			shown[1 + h3m_tag_edit.caret] = '_';
		wide_from_ascii(out + n + 1, size - n - 1, shown);
		return;
	}
	if (screen != _h3m_screen_settings_appearance || row != 4)
		return;
	for (n = 0; out[n] && out[n] != L':'; n++)
		;
	if (out[n] == L':' && n < size - 10)
		wide_from_ascii(out + n + 1, size - n - 1, h3p.options[_h3m_slot_appearance][4] ? " FEMALE" : " MALE");
}

/* a row's text */
static void row_text(short screen, short row, wchar_t *out, long size)
{
	out[0] = 0;
	switch (screen)
	{
	case _h3m_screen_main:
		/* (the main menu's strings, ui\halox\main_menu\strings, by the datasource's names) */
		memcpy(out, h3m.main_texts[h3m_main_shown[row]], sizeof(wchar_t) * (size_t)MIN(size, 32));
		out[size - 1] = 0;
		/* (RESUME SOLO GAME once the campaign has a mission started: the 360's own string) */
		if (row == 0 && h3p.solo_saved && !string_by_text("RESUME SOLO GAME", out, size) && !string_by_text("Resume Solo Game", out, size))
			wide_from_ascii(out, size, "RESUME SOLO GAME");
		break;
	case _h3m_screen_difficulty:
		wide_from_ascii(out, size, h3m_difficulties[row]);
		break;
	case _h3m_screen_level:
		memcpy(out, h3m.mission_names[row], sizeof(wchar_t) * (size_t)MIN(size, 48));
		out[size - 1] = 0;
		break;
	case _h3m_screen_lobby:
	{
		wchar_t value[64];
		char line[128];
		long k, n;

		if (row == _h3m_lobby_switch)
			snprintf(line, sizeof(line), "Switch Lobby");
		else if (row == _h3m_lobby_network)
			snprintf(line, sizeof(line), "Network: %s", h3o.live || h3_net_hosting_listed() ? "Xbox LIVE" : h3o_system_link() ? "System Link" : "Local");
		else if (row == _h3m_lobby_game)
			snprintf(line, sizeof(line), "Game: %s", h3o_game_label());
		else if (row == _h3m_lobby_map)
			snprintf(line, sizeof(line), "Map: ");
		else
			snprintf(line, sizeof(line), "Start Game");
		wide_from_ascii(out, size, line);
		if (row == _h3m_lobby_map)
		{
			h3o_lobby_map_name(value, NUMBEROF(value));
			for (n = 0; out[n]; n++)
				;
			for (k = 0; value[k] && n < size - 1; k++)
				out[n++] = value[k];
			out[n] = 0;
		}
		break;
	}
	case _h3m_screen_lobby_matchmaking:
		/* (the matchmaking lobby's rows as a 360's - SWITCH LOBBY, NETWORK, PLAYLIST, START
		MATCHMAKING -, on Delta's playlists: h3_menu_net.inc) */
		h3o_match_row(row, out, size);
		break;
	case _h3m_screen_playlists:
		h3o_playlist_text(row, FALSE, out, size);
		break;
	case _h3m_screen_lobby_campaign:
	{
		/* (the campaign lobby's rows, as the custom games lobby's: SWITCH LOBBY and NETWORK: LOCAL
		shown, not offered; MISSION, DIFFICULTY, START GAME) */
		long k, n;

		wide_from_ascii(out, size, row == _h3m_lobby_switch ? "Switch Lobby" : row == _h3m_lobby_network ? "Network: Local" :
			row == _h3m_lobby_game ? "Mission: " : row == _h3m_lobby_map ? "Difficulty: " : "Start Game");
		for (n = 0; out[n]; n++)
			;
		if (row == _h3m_lobby_game)
		{
			for (k = 0; k < 48 && h3m.mission_names[h3m.mission][k] && n < size - 1; k++)
				out[n++] = h3m.mission_names[h3m.mission][k];
		}
		else if (row == _h3m_lobby_map)
		{
			char const *d = h3m_difficulties[h3m.difficulty];

			for (k = 0; d[k] && n < size - 1; k++)
				out[n++] = (wchar_t)d[k];
		}
		out[n] = 0;
		break;
	}
	case _h3m_screen_lobby_forge:
	case _h3m_screen_lobby_theater:
	{
		long k, n;

		/* (the Forge lobby: MAP, START FORGE - lobby_list_mapeditor's switch_mapeditor_map and
		start_game; the Theater's: FILM, START - lobby_list_theater's switch_film, start_game) */
		if (row == _h3m_side_switch || row == _h3m_side_network)
			wide_from_ascii(out, size, row == _h3m_side_switch ? "Switch Lobby" : "Network: Local");
		else if (screen == _h3m_screen_lobby_forge)
			wide_from_ascii(out, size, row == _h3m_side_choice ? "Map: " : "Start Forge");
		else
			wide_from_ascii(out, size, row == _h3m_side_choice ? "Film: " : "Start Film");
		/* (the Theater's: the lobby's film by its name) */
		if (screen == _h3m_screen_lobby_theater && row == _h3m_side_choice && h3mf_chosen())
		{
			wchar_t name[48];

			h3mf_name(h3mf_chosen(), name, NUMBEROF(name));
			for (n = 0; out[n]; n++)
				;
			for (k = 0; name[k] && n < size - 1; k++)
				out[n++] = name[k];
			out[n] = 0;
		}
		if (screen == _h3m_screen_lobby_forge && row == _h3m_side_choice)
		{
			for (n = 0; out[n]; n++)
				;
			for (k = 0; k < 48 && h3m.map_names[h3m.map][k] && n < size - 1; k++)
				out[n++] = h3m.map_names[h3m.map][k];
			out[n] = 0;
		}
		break;
	}
	case _h3m_screen_selection_map:
		if (map_of_row(row) < 0)
		{
			wide_from_ascii(out, size, map_header_text(row));
			break;
		}
		memcpy(out, h3m.map_names[map_of_row(row)], sizeof(wchar_t) * (size_t)MIN(size, 48));
		out[size - 1] = 0;
		break;
	case _h3m_screen_selection_film:
		/* (SELECT FILM: its categories; the films' column - the subitem list - the focused category's films) */
		if (h3mf_column)
		{
			short film = h3mf_category_film(h3mf_column_category, row);

			if (film != NONE)
				h3mf_name(&h3mf.entries[film], out, size);
		}
		else if (row >= 0 && row < H3MF_CATEGORIES)
		{
			memcpy(out, h3mf.category_names[row], sizeof(wchar_t) * (size_t)MIN(size, 48));
			out[size - 1] = 0;
		}
		break;
	case _h3m_screen_switch_lobby:
		wide_from_ascii(out, size, h3m_switch_lobbies[h3m_lobbies_shown[row]][0]);
		break;
	case _h3m_screen_network:
		wide_from_ascii(out, size, h3m_networks[row]);
		break;
	case _h3m_screen_dialog:
		wide_from_ascii(out, size, h3m_choice_up() ? h3m_choice_word(row) : h3o.refusal_on || h3s_said_shown() ? "OK" : row ? "NO" : "YES");
		break;
	case _h3m_screen_friends:
	case _h3m_screen_player:
	case _h3m_screen_clan:
		h3s_row_text(screen, row, out, size);
		break;
	case _h3m_screen_browser:
		if (row >= 0 && row < h3o.listed_count)
			wide_from_ascii(out, size, h3o.listed[row].leader);
		break;
	case _h3m_screen_options:
		h3o_row_name(row, out, size);
		break;
	case _h3m_screen_selection:
		wide_from_ascii(out, size, type_of_row(row) >= 0 ? h3m_types[type_of_row(row)].name : h3m_list_headers[0][row < H3M_LIST_HEADERS ? row : 1]);
		break;
	case _h3m_screen_settings_button:
	case _h3m_screen_settings_stick:
	{
		/* (the layout's spinner: the one layout, between its arrows - U+25C4, U+25BA as the
		fonts have them, else none) */
		long n;

		struct h3m_spinner const *spinner = spinner_of(_h3m_slot_controls, screen == _h3m_screen_settings_button ? 2 : 3);

		memcpy(out, h3m.settings_layouts[screen - _h3m_screen_settings_button], sizeof(wchar_t) * (size_t)MIN(size, 48));
		out[size - 1] = 0;
		/* (the layout shown: the spinner's, the focus its option) */
		if (spinner && row >= 0 && row < spinner->count && spinner->options[row].name)
			wide_from_utf8(out, size, spinner->options[row].name);
		for (n = 0; out[n]; n++)
			if (out[n] >= L'a' && out[n] <= L'z')
				out[n] = (wchar_t)(out[n] - L'a' + L'A');
		break;
	}
	case _h3m_screen_settings:
	case _h3m_screen_settings_controls:
	case _h3m_screen_settings_appearance:
	case _h3m_screen_settings_voice:
	case _h3m_screen_settings_display:
	case _h3m_screen_settings_model:
	case _h3m_screen_settings_colors:
	case _h3m_screen_settings_emblem:
	case _h3m_screen_hq:
		memcpy(out, h3m.settings_texts[pane_slot(screen)][row], sizeof(wchar_t) * (size_t)MIN(size, 48));
		out[size - 1] = 0;
		row_text_fill(screen, row, out, size);
		break;
	}
}

/* ---------- private code: drawing */

static float h3m_scale, h3m_left, h3m_top;   /* (the frame on the view: pixels a unit, its corner) */
/* (pixels a unit down - the 360 scales its 1152 x 640 interface to fill the 16:9 screen, 1.111 across and
1.125 down at 720p: Xenia's menu was 1.8% taller than ours, drawn at one scale with a 4.5-pixel band above and below.
A view within 2% of 16:9 is filled so; others as before, one scale. HALO_H3_MENU_FILL=0: one scale) */
static float h3m_scale_y;
static float h3m_view_width, h3m_view_height;

/* (d3d8_gl.c's: the frame's rectangle blurred in place - fractions of the
frame from its top left, the blur's passes; NULL where there is none) */
void (*halo_screen_blur_pass)(float x0, float y0, float x1, float y1, int passes);
/* (the frame kept, or the kept one drawn over this one: d3d8_gl.c's screen_hold_pass) */
void (*halo_screen_hold_pass)(int capture, float alpha);

/* a widget "rendered as a screen blur" (flag 0x10: the lobby's and the
panes' dark glass): what is drawn behind its bounds blurred, before its own
bitmap darkens it - Halo 3's blurred glass, cheaply: a downsample of the
frame, the bloom's blur, stretched back. HALO_H3_MENU_BLUR: the passes
(4; 0: none, as before) */
static void screen_blur_draw(struct h3m_bitmap const *b, float top, float left)
{
	static int passes = -1;
	float x0, y0, x1, y1;

	if (passes < 0)
	{
		passes = getenv("HALO_H3_MENU_BLUR") ? atoi(getenv("HALO_H3_MENU_BLUR")) : 4;
		if (getenv("HALO_H3_MENU_LOG"))
			platform_log("h3 menu: screen blur %s, %d passes, view %.0f x %.0f", halo_screen_blur_pass ? "there" : "NOT there", passes,
				h3m_view_width, h3m_view_height);
	}
	if (!halo_screen_blur_pass || passes <= 0 || h3m_view_width < 16.0f || h3m_view_height < 16.0f ||
		b->bounds[3] <= b->bounds[1] || b->bounds[2] <= b->bounds[0])
	{
		return;
	}
	x0 = (h3m_left + h3m_scale * left) / h3m_view_width;
	y0 = (h3m_top + h3m_scale_y * top) / h3m_view_height;
	x1 = x0 + h3m_scale * (float)(b->bounds[3] - b->bounds[1]) / h3m_view_width;
	y1 = y0 + h3m_scale_y * (float)(b->bounds[2] - b->bounds[0]) / h3m_view_height;
	if (HALO_ENV_TICK("HALO_H3_MENU_LOG"))
	{
		static int logged;

		if (logged++ < 4)
			platform_log("h3 menu: %s blurred: %.3f %.3f .. %.3f %.3f, %d passes", b->name, x0, y0, x1, y1, passes);
	}
	x0 = x0 < 0.0f ? 0.0f : x0;
	y0 = y0 < 0.0f ? 0.0f : y0;
	x1 = x1 > 1.0f ? 1.0f : x1;
	y1 = y1 > 1.0f ? 1.0f : y1;
	/* (the frame's rows are stored top down: the pass, which takes them bottom up, blurred the
	rectangle mirrored about the frame's middle - the main menu's channel, in the lower left,
	was blurred in the upper left (a soft band over the horizon) and not behind the panel; the
	lobby's column, nearly the frame's height, hid it. Given mirrored, so it lands where the
	widget is. HALO_H3_MENU_BLUR_FLIP=0: as before) */
	if (!(HALO_ENV_TICK("HALO_H3_MENU_BLUR_FLIP") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_BLUR_FLIP"))))
	{
		float top_given = 1.0f - y1, bottom_given = 1.0f - y0;

		y0 = top_given;
		y1 = bottom_given;
	}
	halo_screen_blur_pass(x0, y0, x1, y1, passes);
}

/* Halo 3's bitmap blend method (Assembly's scn3 plugin: 0 opaque, 1 additive, 2 multiply, 3 alpha
blend, 4 double multiply, 5 premultiplied alpha, 6 maximum, 7 multiply add) as this engine's framebuffer
blend function (0 alpha blend, 1 multiply, 2 double multiply, 3 add, 6 max, 7 alpha multiply add)
(the table from an earlier blend-method patch) */
static short blend_function_of(short method)
{
	static short const functions[8] = { 0, 3, 1, 0, 2, 0, 6, 7 };

	if (getenv("HALO_H3_MENU_BLEND") && !atoi(getenv("HALO_H3_MENU_BLEND")))
		return 0;
	return method >= 0 && method < 8 ? functions[method] : 0;
}

/* Halo 3 draws its interface in linear light into a target the display
encodes (about a square root, the 360's gamma): a colour of the tags is
light, a bitmap's texel is sampled to light, and blending is in light.
This engine draws the interface into the encoded picture. So (unless
HALO_H3_MENU_LINEAR=0, as before): a colour (text's, a tint) is drawn as
its square root - the lobby's list text 108 147 199 was 158 187 227 on a
360 -, and each texel of a blended bitmap is made so that alpha blending
the encoded picture gives what blending light gives over black and under
black (ui_linear_texel): dark panels (0.6 black) darkened what is behind
them by 0.4 here, by sqrt 0.4 = 0.63 there - the main menu's and lobbies'
near-black boxes. The fonts' coverage likewise (h3_font.c) */
static boolean ui_linear(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_H3_MENU_LINEAR") ? atoi(getenv("HALO_H3_MENU_LINEAR")) != 0 : 1;
	return on != 0;
}

/* a texel (R G B A) for alpha blending in the encoded picture: over black,
light blending gives colour x sqrt(alpha); under black (colour 0), what
is behind x sqrt(1 - alpha). Alpha a' = max(1 - sqrt(1 - a), brightest
channel x sqrt a), the colour x sqrt(a) / a' */
static void ui_linear_texel(unsigned char *t)
{
	float a = t[3] / 255.0f, c = (t[0] > t[1] ? (t[0] > t[2] ? t[0] : t[2]) : (t[1] > t[2] ? t[1] : t[2])) / 255.0f;
	float under = 1.0f - sqrtf(1.0f - a), over = c * sqrtf(a), made = under > over ? under : over;
	int k;

	if (a <= 0.0f || a >= 1.0f || made <= 0.0f)
		return;
	for (k = 0; k < 3; k++)
	{
		float v = t[k] * sqrtf(a) / made;

		t[k] = (unsigned char)(v > 255.0f ? 255.0f : v + 0.5f);
	}
	t[3] = (unsigned char)(made * 255.0f + 0.5f);
}

static pixel32 argb_of(float const *argb)
{
	pixel32 out = 0;
	int k;

	for (k = 0; k < 4; k++)
	{
		float v = argb[k] < 0.0f ? 0.0f : argb[k] > 1.0f ? 1.0f : argb[k];

		if (k > 0 && ui_linear())
			v = sqrtf(v);
		out = (out << 8) | (pixel32)(v * 255.0f + 0.5f);
	}
	return out;
}

static void quad_draw4(struct bitmap_data *bitmap, float const *xs, float const *ys, float u0, float v0, float u1, float v1, pixel32 color,
	short blend)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	short k;

	for (k = 0; k < 4; k++)
	{
		vertices[k].position.x = xs[k];
		vertices[k].position.y = ys[k];
		vertices[k].texture_coordinates.x = k == 1 || k == 2 ? u1 : u0;
		vertices[k].texture_coordinates.y = k >= 2 ? v1 : v0;
		vertices[k].color = color;
	}
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = blend;
	parameters.map[0] = bitmap;
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

static void quad_draw(struct bitmap_data *bitmap, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, pixel32 color,
	short blend)
{
	float const xs[4] = { x0, x1, x1, x0 }, ys[4] = { y0, y0, y1, y1 };

	quad_draw4(bitmap, xs, ys, u0, v0, u1, v1, color, blend);
}

/* an animation's origin on a widget wide by high: the point given, the middle, an edge's middle, a corner */
static void origin_of(short kind, float const *point, float wide, float high, float *ox, float *oy)
{
	switch (kind)
	{
	case 1: *ox = 0.5f * wide, *oy = 0.5f * high; break;
	case 2: *ox = 0.5f * wide, *oy = 0.0f; break;
	case 3: *ox = 0.5f * wide, *oy = high; break;
	case 4: *ox = 0.0f, *oy = 0.5f * high; break;
	case 5: *ox = wide, *oy = 0.5f * high; break;
	case 6: *ox = 0.0f, *oy = 0.0f; break;
	case 7: *ox = wide, *oy = 0.0f; break;
	case 8: *ox = wide, *oy = high; break;
	case 9: *ox = 0.0f, *oy = high; break;
	default: *ox = point[0], *oy = point[1]; break;
	}
}

/* a bitmap widget at the frame's (top, left), its size its bounds' or its sprite's (frame: a
sprite of the first sequence, NONE the sequence's first), tinted by argb */
/* (the part of a bitmap its widget draws, top to bottom: all of it but for a piece of the main menu's panel) */
static float h3m_bitmap_rows[2] = { 0.0f, 1.0f };
/* (a roster row's bar being drawn: its nameplate's image of the bar's tag, 0 its first) */
static short h3m_plate_bar;

static void bitmap_draw(struct h3m_bitmap const *b, float top, float left, short sequence, short frame, float const *argb)
{
	struct h3m_texture const *texture = h3m_plate_bar > 0 && texture_of_image(b->tag, h3m_plate_bar) ?
		texture_of_image(b->tag, h3m_plate_bar) : texture_of(b->tag);
	float rect[4] = { 0.0f, 1.0f, 0.0f, 1.0f }, wide, high, x0, y0;

	float xs[4], ys[4];
	short corner;

	if (!texture || argb[0] <= 0.0f)
	{
		extra_reset();
		return;
	}
	/* (its animation's sprite, where the caller names none) */
	if (frame < 0 && h3m_extra.sprite_frame >= 0 && texture->frame_count > 1)
		frame = h3m_extra.sprite_frame;
	if (sequence < 0)
		sequence = b->sequence;
	if (texture->sequence_count > 0 && sequence >= 0 && sequence < texture->sequence_count)
		memcpy(rect, texture->sequences[sequence], sizeof(rect));
	if (frame >= 0 && frame < texture->frame_count)
	{
		memcpy(rect, texture->frames[frame], sizeof(rect));
		/* (a sprite in another image of the tag: that image's texture) */
		if (texture->frame_images[frame] > 0 && texture_of_image(b->tag, texture->frame_images[frame]))
			texture = texture_of_image(b->tag, texture->frame_images[frame]);
	}
	{
		float rows = rect[3] - rect[2];

		rect[3] = rect[2] + rows * h3m_bitmap_rows[1];
		rect[2] += rows * h3m_bitmap_rows[0];
	}
	wide = (rect[1] - rect[0]) * (float)texture->width;
	high = (rect[3] - rect[2]) * (float)texture->height;
	if (b->bounds[3] > b->bounds[1] && b->bounds[2] > b->bounds[0])
	{
		wide = (float)(b->bounds[3] - b->bounds[1]);
		high = (float)(b->bounds[2] - b->bounds[0]);
	}
	x0 = h3m_left + h3m_scale * left;
	y0 = h3m_top + h3m_scale_y * top;
	/* (its corners, in the widget's own units: scaled about its animation's origin, then turned
	- clockwise, degrees - about its rotation's) */
	for (corner = 0; corner < 4; corner++)
	{
		float cx = corner == 1 || corner == 2 ? wide : 0.0f, cy = corner >= 2 ? high : 0.0f, ox, oy;

		if (h3m_extra.scale)
		{
			origin_of(h3m_extra.scale_origin, h3m_extra.scale_point, wide, high, &ox, &oy);
			cx = ox + (cx - ox) * h3m_extra.factor[0];
			cy = oy + (cy - oy) * h3m_extra.factor[1];
		}
		if (h3m_extra.rotate)
		{
			float radians = h3m_extra.angle * 0.01745329f, c = cosf(radians), sn = sinf(radians), dx, dy;

			origin_of(h3m_extra.rotate_origin, h3m_extra.rotate_point, wide, high, &ox, &oy);
			dx = cx - ox, dy = cy - oy;
			cx = ox + dx * c - dy * sn;
			cy = oy + dx * sn + dy * c;
		}
		xs[corner] = x0 + h3m_scale * cx;
		ys[corner] = y0 + h3m_scale_y * cy;
	}
	extra_reset();
	quad_draw4(texture->bitmap, xs, ys,
		rect[0] * (float)texture->width / (float)texture->texture_width, rect[2] * (float)texture->height / (float)texture->texture_height,
		rect[1] * (float)texture->width / (float)texture->texture_width, rect[3] * (float)texture->height / (float)texture->texture_height,
		argb_of(argb), blend_function_of(b->blend));
	if (texture->glow)
	{
		/* (a lit glass's light, added: its fade in the colour - adding takes no alpha) */
		float lit[4] = { 1.0f, argb[1] * argb[0] * argb[0], argb[2] * argb[0] * argb[0], argb[3] * argb[0] * argb[0] };

		quad_draw(texture->glow, x0, y0, x0 + h3m_scale * wide, y0 + h3m_scale_y * high,
			rect[0] * (float)texture->width / (float)texture->texture_width, rect[2] * (float)texture->height / (float)texture->texture_height,
			rect[1] * (float)texture->width / (float)texture->texture_width, rect[3] * (float)texture->height / (float)texture->texture_height,
			argb_of(lit), 3);
	}
}

/* ---------- private code: the levels' and maps' pictures (maps\images\NAME.blf: a JPEG in
its "mapi" chunk - size at 0x40, data at 0x44) */

#ifdef HALO_GAME_BROWSER
unsigned char const *h3_menu_basic_map_picture(char const *file, int *width, int *height, int *serial);
unsigned char *posix_ui_image_decode(const unsigned char *data, int size, int *width, int *height);
unsigned char *posix_ui_image_decode_up_to(const unsigned char *data, int size, int largest, int *width, int *height);
void posix_ui_image_free(unsigned char *pixels);
#endif

#ifdef HALO_GAME_BROWSER
/* a picture's texture made of its pixels (rgba, kept; none or too large: no bitmap) */
static void picture_made_of(struct h3m_picture *picture, unsigned char const *rgba, int w, int h)
{
	unsigned char *bgra;
	long x, y;

	if (rgba && w > 0 && h > 0 && w <= 2048 && h <= 2048)
	{
		picture->width = w;
		picture->height = h;
		picture->texture_width = power_of_two(w);
		picture->texture_height = power_of_two(h);
		if ((bgra = calloc((size_t)(picture->texture_width * picture->texture_height), 4)) != NULL)
		{
			for (y = 0; y < h; y++)
			{
				for (x = 0; x < w; x++)
				{
					unsigned char const *in = rgba + 4 * (y * w + x);
					unsigned char *out = bgra + 4 * (y * picture->texture_width + x);

					out[0] = in[2], out[1] = in[1], out[2] = in[0], out[3] = 255;
				}
			}
			picture->bitmap = texture_new(picture->texture_width, picture->texture_height, bgra);
			free(bgra);
		}
	}
}

/* a picture's texture made of its decoded pixels (rgba, freed here) */
static void picture_made(struct h3m_picture *picture, unsigned char *rgba, int w, int h)
{
	picture_made_of(picture, rgba, w, h);
	if (rgba)
		posix_ui_image_free(rgba);
}
#endif

/* a level's or map's picture (maps\images\NAME.blf) made a texture in picture (its name, size
and bitmap; no bitmap where it is not read) */
static void picture_load(struct h3m_picture *picture, char const *name)
{
	memset(picture, 0, sizeof(*picture));
	snprintf(picture->name, sizeof(picture->name), "%s", name);
	picture->tried = TRUE;
#ifdef HALO_GAME_BROWSER
	{
		char path[512];
		FILE *file;
		unsigned char header[0x44], *data = NULL, *rgba = NULL, *copied = NULL;
		unsigned long size = 0;
		int w = 0, h = 0;

		snprintf(path, sizeof(path), "%simages\\%s.blf", H3_MAPS_FOLDER, name);
		/* (port: a Workshop map's, w_<level>: its item's first of Large, Thumbnail and LoadingScreen that decodes,
		halved while a side is over 1024) */
		if (!strncmp(name, "w_", 2))
		{
			short m;

			for (m = 0; m < h3m_workshop_count && strcmp(h3m_workshop[m].level, name + 2); m++)
				;
			if (m < h3m_workshop_count)
				rgba = workshop_map_list_picture(&h3m_workshop[m], 1024, posix_ui_image_decode_up_to, &w, &h);
			/* (not this front end's - the loading screen after the basic front end -: the basic front end's picture of it,
			a copy) */
			else
			{
				int serial = 0;
				unsigned char const *shown = h3_menu_basic_map_picture(name + 2, &w, &h, &serial);

				if (shown && w > 0 && h > 0 && (copied = malloc((size_t)w * (size_t)h * 4)) != NULL)
					memcpy(copied, shown, (size_t)w * (size_t)h * 4), rgba = copied;
			}
			picture->cut = TRUE;
		}
		else if ((file = fopen(path, "rb")) != NULL)
		{
			if (fread(header, 1, sizeof(header), file) == sizeof(header) && !memcmp(header + 0x30, "mapi", 4) &&
				(size = be32(header + 0x40)) > 0 && size < (4UL << 20) && (data = malloc(size)) != NULL && fread(data, 1, size, file) == size)
			{
				rgba = posix_ui_image_decode(data, (int)size, &w, &h);
			}
			fclose(file);
		}
		free(data);
		if (copied)
		{
			picture_made_of(picture, copied, w, h);
			free(copied);
		}
		else
			picture_made(picture, rgba, w, h);
		platform_log("h3 menu: picture %s: %dx%d%s", name, w, h, picture->bitmap ? "" : " (not read)");
	}
#endif
}


static struct h3m_picture const *picture_of(char const *name)
{
	struct h3m_picture *picture;
	long k;

	static unsigned long clock;

	clock++;
	for (k = 0; k < h3m.picture_count; k++)
	{
		if (!strcmp(h3m.pictures[k].name, name))
		{
			h3m.pictures[k].used = clock;
			return h3m.pictures[k].bitmap ? &h3m.pictures[k] : NULL;
		}
	}
	/* (full - the stock maps, the missions and the Workshop's are more than it keeps -: the one asked for least
	recently let go) */
	if (h3m.picture_count >= H3M_MAXIMUM_PICTURES)
	{
		long oldest = 0;

		for (k = 1; k < h3m.picture_count; k++)
			if (h3m.pictures[k].used < h3m.pictures[oldest].used)
				oldest = k;
		picture = &h3m.pictures[oldest];
		if (picture->bitmap)
		{
			if (picture->bitmap->hardware_format)
				rasterizer_bitmap_delete(picture->bitmap);
			free(picture->bitmap);
		}
	}
	else
		picture = &h3m.pictures[h3m.picture_count++];
	picture_load(picture, name);
	picture->used = clock;
	return picture->bitmap ? picture : NULL;
}

static void picture_draw_of(struct h3m_picture const *picture, struct h3m_bitmap const *b, float top, float left, float const *argb)
{
	float x0 = h3m_left + h3m_scale * left, y0 = h3m_top + h3m_scale_y * top;

	if (!picture || argb[0] <= 0.0f || b->bounds[3] <= b->bounds[1] || b->bounds[2] <= b->bounds[0])
		return;
	{
		float u0 = 0.0f, v0 = 0.0f, u1 = (float)picture->width / (float)picture->texture_width,
			v1 = (float)picture->height / (float)picture->texture_height;

		/* (a Workshop map's: the middle of it in the box's shape) */
		if (picture->cut && picture->width > 0 && picture->height > 0)
		{
			float box = (float)(b->bounds[3] - b->bounds[1]) / (float)(b->bounds[2] - b->bounds[0]);
			float own = (float)picture->width / (float)picture->height;

			if (own > box)
			{
				float keep = box / own, middle = 0.5f * (u0 + u1), half = 0.5f * (u1 - u0) * keep;

				u0 = middle - half, u1 = middle + half;
			}
			else if (own < box)
			{
				float keep = own / box, middle = 0.5f * (v0 + v1), half = 0.5f * (v1 - v0) * keep;

				v0 = middle - half, v1 = middle + half;
			}
		}
		quad_draw(picture->bitmap, x0, y0, x0 + h3m_scale * (float)(b->bounds[3] - b->bounds[1]),
			y0 + h3m_scale_y * (float)(b->bounds[2] - b->bounds[0]), u0, v0, u1, v1, argb_of(argb), 0);
	}
}

static void picture_draw(char const *name, struct h3m_bitmap const *b, float top, float left, float const *argb)
{
	picture_draw_of(picture_of(name), b, top, left, argb);
}

/* the Forge lobby's layout's picture (the lobby camera's view, taken in Forge and kept beside the layout:
forge_store.h): read once, and again when the file is another or has changed; NULL where the layout has none */
static struct h3m_picture const *layout_picture(void)
{
	static struct h3m_picture picture;
	static char file_read[FORGE_FILE_NAME_SIZE + 64];
	static long long stamp_read;
	static unsigned long looked_at;
	static boolean looked;
	char level[128], name[FORGE_FILE_NAME_SIZE + 64];
	long long stamp = 0;

	snprintf(level, sizeof(level), "levels\\multi\\%s\\%s", h3m_maps[h3m.map], h3m_maps[h3m.map]);
	if (!h3m_forge_layout_of(level))
		return NULL;
	snprintf(name, sizeof(name), "%s/%s", h3m_forge_layout.map, h3m_forge_layout.file);
	/* (the file looked at twice a second, not each frame) */
	if (looked && !strcmp(name, file_read) && system_milliseconds() - looked_at < 500)
		return picture.bitmap ? &picture : NULL;
	looked = TRUE;
	looked_at = system_milliseconds();
	if (!forge_store_picture_stamp(h3m_forge_layout.map, h3m_forge_layout.file, &stamp))
	{
		file_read[0] = 0;
		return NULL;
	}
	if (strcmp(name, file_read) || stamp_read != stamp)
	{
		snprintf(file_read, sizeof(file_read), "%s", name);
		stamp_read = stamp;
		/* (the texture before it stays the renderer's: a layout's picture changes when its camera is set again) */
		memset(&picture, 0, sizeof(picture));
#ifdef HALO_GAME_BROWSER
		{
			unsigned long size = 0;
			unsigned char *data = forge_store_picture_read(h3m_forge_layout.map, h3m_forge_layout.file, &size), *rgba = NULL;
			int w = 0, h = 0;

			if (data)
				rgba = posix_ui_image_decode_up_to(data, (int)size, 8192, &w, &h);
			forge_store_picture_free(data);
			/* (a large window's view: every second, third... pixel kept, in place - the lobby's picture is small) */
			if (rgba && w > 1024)
			{
				int step = (w + 1023) / 1024, x, y, w2 = w / step, h2 = h / step;

				for (y = 0; y < h2; y++)
				{
					for (x = 0; x < w2; x++)
					{
						/* (byte by byte: the first pixel's place is its own, and this unit's memcpy halts on a copy
						over itself) */
						unsigned char const *from = rgba + 4 * ((size_t)(y * step) * (size_t)w + (size_t)(x * step));
						unsigned char *to = rgba + 4 * (y * w2 + x);

						to[0] = from[0], to[1] = from[1], to[2] = from[2], to[3] = from[3];
					}
				}
				w = w2, h = h2;
			}
			picture_made(&picture, rgba, w, h);
			platform_log("h3 menu: forge: the layout's picture of %s: %dx%d%s", name, w, h, picture.bitmap ? "" : " (not read)");
		}
#endif
	}
	return picture.bitmap ? &picture : NULL;
}

/* ---------- private code: text */

/* (a list's row being drawn: its bar's top and height in the view's pixels; no height outside a row with a bar) */
static float h3m_row_bar[2];

/* a line in this engine's interface font (the fallback: a character Halo 3's fonts lack) */
static void engine_text_draw(wchar_t const *text, float x0, float y0, float x1, float y1, float const *argb, short justification)
{
	extern struct game_globals *global_game_globals;
	long font, system_font;
	real_argb_color color;
	rectangle2d r;
	float unit = 480.0f / (float)render.camera.viewport_bounds.y1;
	short fitted = NONE;

	/* (the loading screen draws while a level loads, when no map's globals,
	and so none of this engine's fonts, are there: MCC's files have no Halo 3
	font package, so its text comes here) */
	if (!global_game_globals)
		return;
	font = interface_get_tag_index(_interface_font_terminal);
	system_font = interface_get_tag_index(_interface_font_system);
	/* (a list's row - the files have no font package, so every text comes here -: the system font's line is taller
	than the row's bar, and the rows' texts ran into each other and over the bar's edges. Of this engine's interface
	fonts - the system one, the terminal one, the small one -, the tallest whose line fits the bar is used there, the
	shortest if none does, its line in the middle of the bar) */
	if (h3m_row_bar[1] > 0.0f)
	{
		long fonts[3], chosen = NONE;
		short k, line, chosen_line = 0;

		fonts[0] = system_font;
		fonts[1] = font;
		fonts[2] = tag_loaded(FONT_GROUP_TAG, "ui\\small_ui");
		for (k = 0; k < 3; k++)
		{
			if (fonts[k] == NONE)
				continue;
			line = (short)(font_definition_get(fonts[k])->ascending_height + font_definition_get(fonts[k])->descending_height);
			if (chosen == NONE || ((float)line <= h3m_row_bar[1] * unit ? (float)chosen_line > h3m_row_bar[1] * unit || line > chosen_line :
				line < chosen_line))
			{
				chosen = fonts[k];
				chosen_line = line;
			}
		}
		if (chosen != NONE)
		{
			font = chosen;
			fitted = chosen_line;
		}
	}
	else if (system_font != NONE)
		font = system_font;
	if (font == NONE || !text[0])
		return;
	color.alpha = argb[0];
	color.red = argb[1];
	color.green = argb[2];
	color.blue = argb[3];
	/* (the interface's units: 480 the view's height) */
	r.x0 = (short)(x0 * unit);
	r.x1 = (short)(x1 * unit);
	r.y0 = (short)(y0 * unit);
	r.y1 = (short)(y1 * unit);
	if (fitted != NONE)
	{
		r.y0 = (short)((h3m_row_bar[0] + 0.5f * h3m_row_bar[1]) * unit - 0.5f * (float)fitted);
		r.y1 = (short)(r.y0 + 2 * fitted);
	}
	/* (justification is Halo 3's - 0 left, 1 centred, 2 right -; the engine's are 0 left, 1 right, 2 centred, so a
	centred text was drawn against its right edge and a right-justified one centred) */
	draw_string_set_draw_mode(font, NONE, (short)(justification == 1 ? 2 : justification == 2 ? 1 : 0), 0, &color);
	rasterizer_draw_unicode_string(&r, NULL, NULL, 0, text);
}

/* the font that has every character of text: the widget's, else body text (1), else NONE */
static short text_font(short font, wchar_t const *text)
{
	short tries[2], t;
	long k;

	tries[0] = font;
	tries[1] = 1;
	if (!h3_font_ready())
		return NONE;
	for (t = 0; t < 2; t++)
	{
		for (k = 0; text[k]; k++)
		{
			if (text[k] != ' ' && text[k] != '\n' && !h3_font_has(tries[t], text[k]))
				break;
		}
		if (!text[k])
			return tries[t];
	}
	return NONE;
}

/* a legend as the device in use shows it: the controller's button pictures
as they are, and while the prompts show the keyboard's keys, each picture the
key that presses it in the menus - "[Enter] Select   [Backspace] Back" -, the
HUD's own answer for a button's key (input_abstraction_port_icon_key: the
font's U+E100 to U+E103 are A, B, X and Y, the HUD's first four icons); Start
(U+E10C) is F2, its key in the menus (xinput_sdl.c's keyboard_gamepad). The
keys in square brackets, or in round ones or bare where the legend's font has
no such character (the legend stays in Halo 3's font). The text itself with
nothing to change, else out */
static wchar_t const *legend_keys(wchar_t const *text, wchar_t *out, long size, short font)
{
	boolean input_abstraction_port_icon_key(short local_player_index, short icon_type, boolean menus, wchar_t *text, long count);
	int halo_keyboard_prompts(void);
	static wchar_t const brackets[3][2] = { { L'[', L']' }, { L'(', L')' }, { 0, 0 } };
	wchar_t const *in;
	long n, k, style;

	if (!halo_keyboard_prompts())
		return text;
	for (style = 0; style < 3; style++)
	{
		n = 0;
		for (in = text; *in && n < size - 3; in++)
		{
			wchar_t key[40];

			key[0] = 0;
			if (*in >= 0xE100 && *in <= 0xE103)
				input_abstraction_port_icon_key(0, (short)(*in - 0xE100), TRUE, key, NUMBEROF(key));
			else if (*in == 0xE10C)
				key[0] = L'[', key[1] = L'F', key[2] = L'2', key[3] = L']', key[4] = 0;
			if (!key[0])
			{
				out[n++] = *in;
				continue;
			}
			/* (the key's name between its brackets) */
			if (brackets[style][0])
				out[n++] = brackets[style][0];
			for (k = 1; key[k] && key[k + 1] && n < size - 2; k++)
				out[n++] = key[k];
			if (brackets[style][1])
				out[n++] = brackets[style][1];
		}
		out[n] = 0;
		/* (every character in the legend's own font: this style) */
		for (k = 0; out[k] && (out[k] == ' ' || out[k] == '\n' || h3_font_has(font, out[k])); k++)
			;
		if (!out[k])
			break;
		if (getenv("HALO_H3_MENU_LOG"))
			platform_log("h3 menu: legend keys: font %d has no U+%04X", (int)font, (unsigned)out[k]);
	}
	return out;
}

/* text in the frame's bounds (top, left, bottom, right) moved by offset: Halo 3's font of
the widget's (flags: justification, uppercase, drop shadow, wrapping), argb its colour */
static void text_draw(wchar_t const *source, short const *bounds, float const *offset, float const *argb, unsigned long flags, short font_id)
{
	wchar_t text[256], keyed[256];
	short font;
	float right = bounds[3] > bounds[1] ? (float)bounds[3] : (float)bounds[1] + 600.0f;
	float bottom = bounds[2] > bounds[0] ? (float)bounds[2] : (float)bounds[0] + 40.0f;
	float left = (float)bounds[1] + offset[0], top = (float)bounds[0] + offset[1], width;
	long n, start, line = 0;
	short justification = (flags & FLAG(3)) ? 0 : (flags & FLAG(4)) ? 2 : 1;
	boolean transformed;
	float matrix[6];

	right += offset[0];
	bottom += offset[1];
	width = right - left;
	/* (a text's scale and rotation animations: one transform of its pixels about the animation's
	origins on its bounds, as a bitmap's corners take - scaled, then turned clockwise. Before,
	texts were neither scaled nor turned) */
	transformed = (h3m_extra.scale || h3m_extra.rotate) && !(HALO_ENV_TICK("HALO_H3_MENU_TEXT_TRANSFORM") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_TEXT_TRANSFORM")));
	if (transformed)
	{
		float wide = width, high = bottom - top, ox, oy, sx = 1.0f, sy = 1.0f, c = 1.0f, sn = 0.0f, px, py, qx, qy;
		float bx = h3m_left + h3m_scale * left, by = h3m_top + h3m_scale_y * top;

		/* p' = R (S (p - o1) + o1 - o2) + o2, in the widget's units from its corner */
		origin_of(h3m_extra.scale ? h3m_extra.scale_origin : 6, h3m_extra.scale_point, wide, high, &ox, &oy);
		if (h3m_extra.scale)
			sx = h3m_extra.factor[0], sy = h3m_extra.factor[1];
		px = bx + h3m_scale * ox, py = by + h3m_scale_y * oy;
		origin_of(h3m_extra.rotate ? h3m_extra.rotate_origin : 6, h3m_extra.rotate_point, wide, high, &ox, &oy);
		if (h3m_extra.rotate)
			c = cosf(h3m_extra.angle * 0.01745329f), sn = sinf(h3m_extra.angle * 0.01745329f);
		qx = bx + h3m_scale * ox, qy = by + h3m_scale_y * oy;
		matrix[0] = c * sx, matrix[1] = -sn * sy, matrix[2] = c * (px - sx * px - qx) - sn * (py - sy * py - qy) + qx;
		matrix[3] = sn * sx, matrix[4] = c * sy, matrix[5] = sn * (px - sx * px - qx) + c * (py - sy * py - qy) + qy;
	}
	extra_reset();
	if (argb[0] <= 0.0f || !source[0])
		return;
	/* (a text with a button's picture in it, the lobby's "X Edit Game Options": the key that presses the
	button while the prompts show the keyboard's, as the legend's - in the font the pictures' text is drawn in) */
	for (n = 0; source[n] && !((source[n] >= 0xE100 && source[n] <= 0xE103) || source[n] == 0xE10C); n++)
		;
	if (source[n])
	{
		short shown_font = text_font(font_id, source);

		if (shown_font == NONE)
			shown_font = font_id;
		source = legend_keys(source, keyed, NUMBEROF(keyed), shown_font);
		if (source == keyed)
			font_id = shown_font;
	}
	if (transformed)
		h3_font_transform(matrix);
	for (n = 0; source[n] && n < (long)NUMBEROF(text) - 1; n++)
		text[n] = (flags & FLAG(6)) && source[n] >= 'a' && source[n] <= 'z' ? (wchar_t)(source[n] - 'a' + 'A') : source[n];
	text[n] = 0;
	font = text_font(font_id, text);
	if (font == NONE)
	{
		engine_text_draw(text, h3m_left + h3m_scale * left, h3m_top + h3m_scale_y * top, h3m_left + h3m_scale * right, h3m_top + h3m_scale_y * bottom,
			argb, justification);
		if (transformed)
			h3_font_transform(NULL);
		return;
	}
	/* (lines: words to the bounds' width unless not wrapped) */
	for (start = 0; start < n; line++)
	{
		long end = n, k, last_space = NONE;
		float x, baseline, line_width, height = (float)(h3_font_ascent(font) + h3_font_descent(font));
		pixel32 color = argb_of(argb);
		float shadow[4];

		for (k = start; k < n && text[k] != '\n'; k++)
			;
		end = k;
		if (!(flags & FLAG(18)))
		{
			for (k = start; k < end; k++)
			{
				if (text[k] == ' ')
					last_space = k;
				if (k > start && h3_font_measure(font, text + start, k - start + 1) > width)
				{
					end = last_space != NONE && last_space > start ? last_space : k;
					break;
				}
			}
		}
		baseline = top + (float)line * height + (float)h3_font_ascent(font);
		if (baseline - (float)h3_font_ascent(font) > bottom + 2.0f && line > 0)
			break;
		line_width = h3_font_measure(font, text + start, end - start);
		x = justification == 0 ? left : justification == 2 ? right - line_width : left + 0.5f * (width - line_width);
		/* (the drop shadow: one pixel down and right, unless none) */
		if (!(flags & FLAG(16)))
		{
			shadow[0] = argb[0] * 0.75f;
			shadow[1] = shadow[2] = shadow[3] = 0.0f;
			h3_font_draw(font, text + start, end - start, h3m_left + h3m_scale * (x + 1.0f), h3m_top + h3m_scale_y * (baseline + 1.0f), h3m_scale,
				argb_of(shadow), 0);
		}
		h3_font_draw(font, text + start, end - start, h3m_left + h3m_scale * x, h3m_top + h3m_scale_y * baseline, h3m_scale, color, 0);
		start = end;
		if (start < n && text[start] == '\n')
			start++;
		else
			while (start < n && text[start] == ' ')
				start++;
	}
	if (transformed)
		h3_font_transform(NULL);
}

/* whether a widget of a row's group is shown: its group the focused row's (a settings pane's
sidebar row "controls_settings" shows the group of that name, "appearance" appearance_settings) */
static boolean group_shown(short which, short focus, char const *group)
{
	short count;
	char const *const (*rows)[2] = pane_rows(which, &count);
	char const *name;

	if (!group[0])
		return TRUE;
	/* (SELECT FILM: the category's picture while its categories are focused, the film's once a film is) */
	if (which == _h3m_screen_selection_film)
		return !strcmp(group, h3mf.sub == NONE ? "film_category_image" : "film_image");
	/* (the layouts' screens: the default layout's labels and description - one group a layout) */
	/* (a layout's group: the screen's groups in their own order are the spinner's layouts) */
	if (which == _h3m_screen_settings_button || which == _h3m_screen_settings_stick)
	{
		struct h3m_screen const *screen = &h3m.screens[which];
		char const *seen[16];
		long seen_count = 0, k, j;

		for (k = 0; k < screen->text_count && seen_count < (long)NUMBEROF(seen); k++)
		{
			if (!screen->texts[k].group[0])
				continue;
			for (j = 0; j < seen_count && strcmp(seen[j], screen->texts[k].group); j++)
				;
			if (j == seen_count)
				seen[seen_count++] = screen->texts[k].group;
		}
		if (focus >= 0 && focus < seen_count)
			return !strcmp(group, seen[focus]);
		return !strcmp(group, which == _h3m_screen_settings_button ? "button_layout_standard" : "joystick_layout_standard");
	}
	if (!rows || focus < 0 || focus >= count)
		return FALSE;
	if (which == _h3m_screen_hq)
		return !strcmp(group, h3m_hq_groups[focus]);
	name = rows[focus][0];
	return !strcmp(group, name) || (!strncmp(group, name, strlen(name)) && !strcmp(group + strlen(name), "_settings"));
}

static boolean bitmap_skipped(struct h3m_bitmap const *b)
{
	/* (a custom shader, the campaign's slots for
	the players' difficulties, a lock: not drawn) */
	return b->shader || !strcmp(b->name, "level_locked") || !strncmp(b->name, "solo_", 5) ||
		!strncmp(b->name, "coop_", 5);
}

static int depth_compare(void const *a, void const *b)
{
	short da = (*(struct h3m_bitmap const *const *)a)->depth, db = (*(struct h3m_bitmap const *const *)b)->depth;

	return (int)da - (int)db;
}

/* a text widget's colour: its preset's, times its animation's */
static void text_color(struct h3m_text const *t, float const *animation, float *argb)
{
	argb[0] = animation[0];
	argb[1] = t->color[0] * animation[1];
	argb[2] = t->color[1] * animation[2];
	argb[3] = t->color[2] * animation[3];
}

/* the local player's name: its active profile's (this engine's profiles), else player 1's last
one's, else the player's in the level */
static void local_profile_name(wchar_t *out, long size)
{
	long player = local_player_get_player_index(0);
	long profile_index = player_ui_get_active_player_profile_index(0), k;
	struct player_profile profile;

	wide_from_ascii(out, size, "Player 1");
	/* (the player row's name - the Delta profile's handle when this Halo profile is linked to one
	(profile_names.c, Delta Link), else the local profile's name, as before. Halo 3's own profile colour has no Delta
	field yet: the row's colour stays the local profile's (the COLORS pane) - a documented stub) */
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	{
		extern boolean profile_names_local_game_name(long local_player, wchar_t *name, long size);

		if (profile_names_local_game_name(0, out, size))
			return;
	}
#endif
	if (profile_index == NONE)
		profile_index = player_ui_get_player1_last_used_profile_index();
	if (profile_index != NONE && player_profile_get(profile_index, &profile) && profile.player_name[0])
	{
		for (k = 0; k < size - 1 && k < MAXIMUM_PLAYER_PROFILE_NAME_LENGTH && profile.player_name[k]; k++)
			out[k] = profile.player_name[k];
		out[k] = 0;
		return;
	}
	if (player != NONE)
	{
		struct player_datum const *p = player_get(player);

		for (k = 0; k < 11 && k < size - 1 && p->name[k]; k++)
			out[k] = p->name[k];
		if (k)
			out[k] = 0;
	}
}

static void screen_texts_draw(short which, struct h3m_screen const *screen, short focus)
{
	static unsigned long logged_screens;
	long k;

	if (HALO_ENV_TICK("HALO_H3_MENU_LOG") && which < 32 && !(logged_screens & (1UL << which)))
	{
		logged_screens |= 1UL << which;
		for (k = 0; k < screen->text_count; k++)
		{
			struct h3m_text const *t = &screen->texts[k];

			platform_log("h3 menu: screen %d text %s value %s flags %lx font %d bounds %d %d %d %d colour %.2f %.2f %.2f", (int)which, t->name,
				t->value_name, t->flags, (int)t->font, t->bounds[0], t->bounds[1], t->bounds[2], t->bounds[3], t->color[0], t->color[1], t->color[2]);
		}
	}
	for (k = 0; k < screen->text_count; k++)
	{
		struct h3m_text const *t = &screen->texts[k];
		wchar_t text[H3M_TEXT];
		float animation[4], offset[2], argb[4];

		text[0] = 0;
		if (!group_shown(which, focus, t->group))
			continue;
		/* (the friends list's and the card's own: h3_menu_social.inc) */
		if (which == _h3m_screen_friends || which == _h3m_screen_player || which == _h3m_screen_clan)
		{
			if (h3s_text_skipped(which, t) ||
				(!h3s_text(which, t, focus, text, H3M_TEXT) && (which != _h3m_screen_player || !string_text(screen, t->value, text, H3M_TEXT))))
				continue;
			widget_state(t->animation, FALSE, animation, offset);
			text_color(t, animation, argb);
			text_draw(text, t->bounds, offset, argb, t->flags, t->font);
			continue;
		}
		/* (a friends action's line, titled for it) */
		if (which == _h3m_screen_dialog && h3s_said_shown() && (!strcmp(t->name, "title") || !strcmp(t->name, "message")))
		{
			wide_from_utf8(text, H3M_TEXT, !strcmp(t->name, "title") ? h3s.said_title : h3s.said);
			widget_state(t->animation, FALSE, animation, offset);
			text_color(t, animation, argb);
			text_draw(text, t->bounds, offset, argb, t->flags, t->font);
			continue;
		}
		/* (the dialog's title and message - SWITCH NETWORK?, the disc's texts) */
		if (which == _h3m_screen_dialog && h3m_choice_up() && (!strcmp(t->name, "title") || !strcmp(t->name, "message")))
			wide_from_ascii(text, H3M_TEXT, h3m_choice_line(!strcmp(t->name, "title")));
		else if (which == _h3m_screen_dialog && h3o.refusal_on && (!strcmp(t->name, "title") || !strcmp(t->name, "message")))
		{
			/* (a refused join: why, in this dialog - the reason's lines one under the other) */
			char made[sizeof(h3o.refusal)];
			long a, b2;

			for (a = b2 = 0; h3o.refusal[a] && b2 < (long)sizeof(made) - 1; a++)
				if (h3o.refusal[a] != '\n' || (b2 && made[b2 - 1] != '\n'))
					made[b2++] = h3o.refusal[a];
			made[b2] = 0;
			wide_from_ascii(text, H3M_TEXT, !strcmp(t->name, "title") ? JOIN_FAILED_TITLE : made);
		}
		else if (which == _h3m_screen_dialog && (!strcmp(t->name, "title") || !strcmp(t->name, "message")))
		{
			if (!string_by_text(!strcmp(t->name, "title") ? "Switch network?" : "You can only play Matchmaking on Xbox LIVE", text, H3M_TEXT))
				wide_from_ascii(text, H3M_TEXT, !strcmp(t->name, "title") ? "Switch network?" : "");
		}
		/* (SELECT FILM's and the Theater lobby's own texts: h3_menu_theater.inc) */
		else if ((which == _h3m_screen_selection_film || which == _h3m_screen_lobby_theater) && h3mf_text(which, focus, t, text, H3M_TEXT))
		{
			if (!text[0])
				continue;
		}
		else if (!strcmp(t->value_name, "description"))
		{
			if (which == _h3m_screen_level)
				memcpy(text, h3m.mission_descriptions[focus], sizeof(h3m.mission_descriptions[0]));
			else if (which == _h3m_screen_difficulty)
				wide_from_ascii(text, H3M_TEXT, h3m_difficulty_descriptions[focus]);
			else if (which == _h3m_screen_selection_map)
			{
				if (map_of_row(focus) >= 0)
					memcpy(text, h3m.map_descriptions[map_of_row(focus)], sizeof(h3m.map_descriptions[0]));
			}
			else if (which == _h3m_screen_selection)
			{
				/* (the type's description, the disc's - its line breaks "|n") */
				if (type_of_row(focus) >= 0 && string_by_text(h3m_types[type_of_row(focus)].description, text, H3M_TEXT))
				{
					long a, b2;

					for (a = b2 = 0; text[a]; a++)
					{
						if (text[a] == L'|' && text[a + 1] == L'n')
						{
							text[b2++] = L'\n';
							a++;
							continue;
						}
						text[b2++] = text[a];
					}
					text[b2] = 0;
				}
			}
			else if (which == _h3m_screen_switch_lobby)
				wide_from_ascii(text, H3M_TEXT, h3m_switch_lobbies[h3m_lobbies_shown[focus]][1]);
			else if (which == _h3m_screen_network && focus == H3M_NETWORK_LOCAL)
				wide_from_ascii(text, H3M_TEXT, "Play on this computer only.");
			/* (System Link's descriptions, the disc's: the row's, HOST GAME's, FIND GAME...'s) */
			else if (which == _h3m_screen_network && focus == 1)
			{
				char const *line = h3o.sub == 0 ? "Host a game on System Link. Only players on your local area network may join." :
					h3o.sub == 1 ? "Find games that are being hosted on System Link." :
					"Connect multiple Xbox 360 consoles to play over your local area network.";

				if (!string_by_text(line, text, H3M_TEXT))
					wide_from_ascii(text, H3M_TEXT, line);
			}
			/* (Xbox LIVE's: Delta's line for the profile - who plays, friends, the playlist -, as Halo 2's XBOX LIVE says it) */
			else if (which == _h3m_screen_network && focus == 0 && h3o.sub != NONE)
				wide_from_ascii(text, H3M_TEXT, h3o.sub == 0 ? "Host a game on the game list. Anyone can find and join it." :
					h3o.sub == 1 ? "Find games on the game list." : "Join a game by its host's address.");
			else if (which == _h3m_screen_network && focus == 0)
				h3o_live_description(text, H3M_TEXT);
			else if (which == _h3m_screen_options)
				h3o_row_description(focus, text, H3M_TEXT);
			else if (which == _h3m_screen_playlists)
				h3o_playlist_text(focus, TRUE, text, H3M_TEXT);
			else if (which == _h3m_screen_browser && h3o.direct_list)
				h3o_direct_description(text, H3M_TEXT);
			else if (which == _h3m_screen_browser && h3o.live_list)
				h3o_online_description(focus, text, H3M_TEXT);
			else if (which == _h3m_screen_browser)
			{
				char made[256];

				if (focus >= 0 && focus < h3o.listed_count)
				{
					struct h3_net_listed const *g = &h3o.listed[focus];

					snprintf(made, sizeof(made), "Party Leader: %s\nMode: Custom Game\nGame: %s\nPlayers: %d/%d%s", g->leader,
						h3o_engine_name(g->engine), (int)g->players, (int)g->maximum, !g->compatible ? "\nAnother version of the game: it can't be joined." :
						!g->open ? "\nThe game is closed." : g->playing ? "\nThe game is in progress." : "");
				}
				else
					snprintf(made, sizeof(made), "Looking for games on System Link...");
				wide_from_ascii(text, H3M_TEXT, made);
			}
		}
		else if (which == _h3m_screen_playlists && !strcmp(t->name, "title"))
		{
			if (!string_by_text("SELECT MATCHMAKING PLAYLIST", text, H3M_TEXT))
				wide_from_ascii(text, H3M_TEXT, "SELECT MATCHMAKING PLAYLIST");
		}
		/* (HEADQUARTERS' first row, Bungie's: the message of the day - its heading in the news title's place -, the
		Halo 3 set of Delta's game files: h3_online.c; with none, the map's own words) */
		else if (which == _h3m_screen_hq && (!strcmp(t->name, "message") || !strcmp(t->name, "news_title")))
		{
			char heading[96], motd[DELTA_CONFIG_LINE_SIZE];
			boolean message = !strcmp(t->name, "message");

			if (h3_online_motd(heading, (int)sizeof(heading), motd, (int)sizeof(motd)) && (message ? motd[0] : heading[0]))
				wide_from_utf8(text, H3M_TEXT, message ? motd : heading);
			else if (!string_text(screen, t->value, text, H3M_TEXT))
				continue;
		}
		/* (the 360's searching screen: the playlist, the search's stage and time - h3_menu_net.inc) */
		else if (which == _h3m_screen_searching)
		{
			if (!h3o_searching_text(t->name, text, H3M_TEXT))
				continue;
		}
		else if ((which == _h3m_screen_selection || which == _h3m_screen_selection_map || which == _h3m_screen_network ||
			which == _h3m_screen_browser || which == _h3m_screen_options) && !strcmp(t->name, "title"))
			wide_from_ascii(text, H3M_TEXT, which == _h3m_screen_selection_map ? "SELECT MAP" : which == _h3m_screen_network ? "SELECT NETWORK MODE" :
				which == _h3m_screen_browser ? (h3o.direct_list ? "DIRECT IP" : h3o.live_list ? "XBOX LIVE GAMES" : "SYSTEM LINK GAMES") : which == _h3m_screen_options ? "OPTIONS" : "SELECT GAME TYPE");
		else if (!strcmp(t->value_name, "multiplayer_game_name"))
		{
			/* ("Slayer on Construct", as a 360's lobby names the game under the map's picture) */
			long n, j;

			wchar_t map[48];

			wide_from_ascii(text, H3M_TEXT, h3o_game_label());
			for (n = 0; text[n]; n++)
				;
			for (j = 0; " on "[j] && n < H3M_TEXT - 1; j++)
				text[n++] = (wchar_t)" on "[j];
			h3o_lobby_map_name(map, NUMBEROF(map));
			for (j = 0; j < 48 && map[j] && n < H3M_TEXT - 1; j++)
				text[n++] = map[j];
			text[n] = 0;
		}
		else if (!strcmp(t->value_name, "mapeditor_map_name"))
		{
			/* ("Edit Objects on Last Resort", as Xenia's Forge lobby names its map under the picture - was the map's
			name alone) */
			wchar_t on[48];
			long n, j;

			if (!string_by_text("Edit Objects on ", on, NUMBEROF(on)))
				wide_from_ascii(on, NUMBEROF(on), "Edit Objects on ");
			for (n = 0; on[n] && n < H3M_TEXT - 1; n++)
				text[n] = on[n];
			if (n && text[n - 1] != ' ' && n < H3M_TEXT - 1)
				text[n++] = ' ';
			for (j = 0; j < 48 && h3m.map_names[h3m.map][j] && n < H3M_TEXT - 1; j++)
				text[n++] = h3m.map_names[h3m.map][j];
			text[n] = 0;
		}
		/* (the campaign lobby's lines under the mission's picture - "Arrival on Easy", "at Mission Start", as Xenia
		shows them; they were left empty) */
		else if (!strcmp(t->value_name, "campaign_difficulty") && which == _h3m_screen_lobby_campaign)
		{
			long n, j;
			char const *d = h3m_difficulties[h3m.difficulty];

			for (n = 0; n < 48 && h3m.mission_names[h3m.mission][n] && n < H3M_TEXT - 1; n++)
				text[n] = h3m.mission_names[h3m.mission][n];
			for (j = 0; " on "[j] && n < H3M_TEXT - 1; j++)
				text[n++] = (wchar_t)" on "[j];
			for (j = 0; d[j] && n < H3M_TEXT - 1; j++)
				text[n++] = (wchar_t)d[j];
			text[n] = 0;
		}
		else if (!strcmp(t->value_name, "campaign_insertion_point") && which == _h3m_screen_lobby_campaign)
		{
			if (!string_by_text("at Mission Start", text, H3M_TEXT))
				wide_from_ascii(text, H3M_TEXT, "at Mission Start");
		}
		else if (!strcmp(t->name, "game_name") || !strcmp(t->name, "theater_invalid_film"))
			continue;
		else if (!strcmp(t->value_name, "header") && !H3M_IS_LOBBY(which))
		{
			/* (a settings sub-pane's title: GAME CONTROLS, APPEARANCE... - its own string) */
			if (!string_text(screen, t->value, text, H3M_TEXT))
				continue;
		}
		else if (!strcmp(t->value_name, "header"))
			/* (in capitals, as a 360 shows its lobbies' headers: the reference capture's "CUSTOM GAMES LOBBY") */
			wide_from_ascii(text, H3M_TEXT, which == _h3m_screen_lobby ? "CUSTOM GAMES LOBBY" : which == _h3m_screen_lobby_forge ? "FORGE LOBBY" :
				which == _h3m_screen_lobby_theater ? "THEATER LOBBY" : which == _h3m_screen_lobby_campaign ? "CAMPAIGN LOBBY" :
				which == _h3m_screen_lobby_matchmaking || (which == _h3m_screen_lobby && h3o.matched) ? "MATCHMAKING LOBBY" : "");
		else if (!strcmp(t->name, "player_name"))
			local_profile_name(text, H3M_TEXT);
		else if (!strcmp(t->name, "players_in_game"))
		{
			/* (Halo 3's own: "<lobby-current-players/> Player (<lobby-max-players/>
			max)" - the lobby's players and its most: the campaign's co-op 4, else its network game's own, at most 16
			(h3_net_lobby_most)) */
			char made[96];
			long j, at = 0;
			char const *source = NULL;

			struct h3_net_player players[16];
			/* (the campaign lobby's: this machine's players - the first controller and each one joined, h3_coop.c) */
			long present = which == _h3m_screen_lobby || which == _h3m_screen_lobby_forge ? h3o_roster(players, 16) :
				which == _h3m_screen_lobby_campaign ? h3_coop_lobby_count() :
				which == _h3m_screen_lobby_matchmaking ? h3o_match_roster(players, 16) : 1;

			/* (the lobby's players: this engine's network game's, else this machine's and the bots to come -
			"2 Players (16 max)", the disc's plural) */
			for (j = 0; h3m.strings && j < h3m.string_count && !source; j++)
				if (!strncmp(h3m.string_data + h3m.strings[j].offset, present == 1 ? "<lobby-current-players/> Player (" :
					"<lobby-current-players/> Players (", present == 1 ? 33 : 34))
					source = h3m.string_data + h3m.strings[j].offset;
			for (; source && *source && at < (long)sizeof(made) - 4; source++)
			{
				if (!strncmp(source, "<lobby-current-players/>", 24))
					at += snprintf(made + at, sizeof(made) - (size_t)at, "%ld", present), source += 23;
				else if (!strncmp(source, "<lobby-max-players/>", 20))
					at += snprintf(made + at, sizeof(made) - (size_t)at, "%d", (int)h3_net_lobby_most(which == _h3m_screen_lobby_campaign)), source += 19;
				else
					made[at++] = *source;
			}
			made[at] = 0;
			wide_from_utf8(text, H3M_TEXT, at ? made : "1 Player");
		}
		/* (the custom games lobby: Halo 3's "X Edit Game Options" under the list
		and the party's status under it - "Ready", this party local: the
		360's own strings; the space above the map's picture was empty) */
		else if (!strcmp(t->name, "advanced_options"))
		{
			/* (each lobby's own: "X Edit Game Options", "X Edit Campaign Options", "X Edit
			Matchmaking Options" - the 360's strings) */
			if (!string_by_text(which == _h3m_screen_lobby ? "\xEE\x84\x82 Edit Game Options" : which == _h3m_screen_lobby_campaign ?
				"\xEE\x84\x82 Edit Campaign Options" : which == _h3m_screen_lobby_matchmaking ? "\xEE\x84\x82 Edit Matchmaking Options" :
				which == _h3m_screen_lobby_forge ? "\xEE\x84\x82 Edit Forge Options" : "\xEE\x84\x82 Edit no options", text, H3M_TEXT))
				continue;
		}
		/* (the matchmaking and theater lobbies' status as Xenia's, dim while there is nothing to start) */
		else if (!strcmp(t->name, "lobby_status") && (which == _h3m_screen_lobby_matchmaking || which == _h3m_screen_lobby_theater))
		{
			boolean bright = FALSE;

			/* (matchmaking's: the search's line, or why it can't search - h3_match.c; the Theater's: no film chosen, one
			that can't be played, ready - h3_menu_theater.inc) */
			if (which == _h3m_screen_lobby_matchmaking)
				bright = h3o_match_status(text, H3M_TEXT);
			else
				bright = h3mf_status(text, H3M_TEXT);
			widget_state(t->animation, FALSE, animation, offset);
			text_color(t, animation, argb);
			if (!bright)
				argb[0] *= 0.45f;
			text_draw(text, t->bounds, offset, argb, t->flags, t->font);
			continue;
		}
		else if (!strcmp(t->name, "lobby_status"))
		{
			wchar_t local[128];
			long n;

			if (!string_by_text("Ready<lobby-privacy", text, H3M_TEXT))
				continue;
			/* (System Link's: "This party is open to system link.", as Xenia's; a joined machine's: the host leads -
			"Waiting for the party leader", its countdown as it starts) */
			if (which == _h3m_screen_lobby && h3_net_mode() == H3_NET_JOINED)
			{
				short seconds = h3_net_seconds_to_start();
				char made[96];

				if (seconds > 0)
					snprintf(made, sizeof(made), "Game starting in %d\nThe party leader started the game.", (int)seconds);
				else
					snprintf(made, sizeof(made), "Waiting for the party leader to start the game.%s", h3o.live ? "" :
						"\nThis party is open to system link.");
				wide_from_ascii(text, H3M_TEXT, made);
			}
			else if (which == _h3m_screen_lobby && h3o_system_link())
			{
				long n2, j2;
				wchar_t open[96];

				/* (a game hosted for the game list: how its listing stands) */
				if (h3_net_hosting_listed())
					wide_from_ascii(open, NUMBEROF(open), h3_net_listing_line());
				else if (!string_by_text("This party is open to system link.", open, NUMBEROF(open)))
					wide_from_ascii(open, NUMBEROF(open), "This party is open to system link.");
				for (n2 = 0; text[n2]; n2++)
					;
				text[n2++] = '\n';
				for (j2 = 0; open[j2] && n2 < H3M_TEXT - 1; j2++)
					text[n2++] = open[j2];
				text[n2] = 0;
			}
			else if (string_by_text("\r\nThis party is local to this", local, NUMBEROF(local)))
			{
				long j;

				for (n = 0; text[n]; n++)
					;
				text[n++] = '\n';
				for (j = 0; local[j] == '\n' || local[j] == '\r'; j++)
					;
				for (; local[j] && n < H3M_TEXT - 1; j++)
					text[n++] = local[j];
				text[n] = 0;
			}
		}
		else if (!strcmp(t->name, "postgame_stats"))
			continue;
		/* (the voice pane's warnings of a Guide setting at odds with the game's - three texts at
		one place, shown one at a time on a 360, none here: there is no Guide) */
		else if (!strncmp(t->value_name, "voice_guide_mismatch", 20))
			continue;
		/* (the custom games lobby's "LB Change Teams RB" under the roster, as the 360's) */
		/* (as Xenia's - in the Forge lobby, and in the custom games lobby for a team game alone (Capture the Flag
		here; Slayer is free for all: none)) */
		else if (!strcmp(t->name, "change_teams") && ((which != _h3m_screen_lobby && which != _h3m_screen_lobby_forge) ||
			(which == _h3m_screen_lobby && !h3o_lobby_teams()) || !string_text(screen, t->value, text, H3M_TEXT)))
			continue;
		else if (!strcmp(t->value_name, "version_number"))
		{
			/* (the main menu's small number over its legend, "<version_number/>": a 360 shows its
			title update's there - 1.2 on the captures. This is the disc's own game, no update:
			1.0; HALO_H3_MENU_VERSION another, empty none. Dim, as the captures. None by default - Xenia, the
			disc with no title update, shows nothing there) */
			char const *version = HALO_ENV_TICK("HALO_H3_MENU_VERSION") ? HALO_ENV_TICK("HALO_H3_MENU_VERSION") : "";

			if (!version[0])
				continue;
			wide_from_ascii(text, H3M_TEXT, version);
			widget_state(t->animation, FALSE, animation, offset);
			text_color(t, animation, argb);
			argb[0] *= 0.35f;
			text_draw(text, t->bounds, offset, argb, t->flags, t->font);
			continue;
		}
		else if (!strcmp(t->value_name, "build_number"))
			continue;
		/* (the EMBLEM pane's grids' headings and names: its rows are spinners here) */
		else if (which == _h3m_screen_settings_emblem && !emblem_lists_on() && strcmp(t->value_name, "header") && strcmp(t->name, "title"))
			continue;
		/* (the COLORS pane's own texts but its title: the rows' description is drawn under them) */
		else if (which == _h3m_screen_settings_colors && strcmp(t->value_name, "header") && strcmp(t->name, "title"))
			continue;
		else if (!string_text(screen, t->value, text, H3M_TEXT))
			continue;
		/* (a settings pane's tab labels - settings, headquarters, the in-game ones - have no
		bounds of their own: Halo 3 places them by the start menu's top_menu list. Drawn in
		the pane's tabs, settings_tab's and hq_tab's places; the game's tabs (campaign, film,
		editor, multiplayer: in a game alone) left out - before, all were drawn at the
		pane's corner, one over another) */
		if (pane_slot(which) != NONE && t->bounds[2] <= t->bounds[0] &&
			t->bounds[3] <= t->bounds[1])
		{
			short tab[4];
			/* (HEADQUARTERS' own tab is its first item, SETTINGS its second) */
			boolean hq = which == _h3m_screen_hq, settings = !strcmp(t->name, hq ? "top_menu_display_item0" : "settings");

			if (!settings && strcmp(t->name, hq ? "top_menu_display_item1" : "top_menu_display_item0"))
				continue;
			/* (the start menu's tabs are a list across its top whose focused item sits in the
			middle, in the title font: the 360 reference's SETTINGS at 638..786 x 105..135 of
			the frame with the tab before it, dim, 334 to its left. Before: in the tags' font
			0 (fixedsys), small, at the frame's left and right. The main menu's first tab is
			SETTINGS, the next - MEDIA - a tab's width to its right, dim) */
			tab[0] = (short)(screen->origin[0] + 2);
			tab[1] = (short)(screen->origin[1] + (settings ? 366 : 751));
			tab[2] = (short)(screen->origin[0] + 46);
			tab[3] = (short)(screen->origin[1] + (settings ? 666 : 951));
			widget_state(t->animation, FALSE, animation, offset);
			text_color(t, animation, argb);
			if (!settings)
				argb[0] *= 0.45f;
			text_draw(text, tab, offset, argb, t->flags | FLAG(18) | FLAG(16), 2);
			continue;
		}
		/* (a screen's own widgets are never focused: their ambient the unfocused one) */
		widget_state(t->animation, FALSE, animation, offset);
		text_color(t, animation, argb);
		/* (SELECT FILM's button key for a film: under the films listed, its place the first film's row) */
		if (which == _h3m_screen_selection_film && !strcmp(t->name, "item_options") && screen->list_count > 1 && focus >= 0 &&
			focus < H3MF_CATEGORIES)
		{
			struct h3m_list const *films = &screen->lists[1];
			short shown = MIN(h3mf_category_count(focus), films->rows);

			if (films->rows > 1 && shown > 0)
				offset[1] += (float)(films->row_top[1] - films->row_top[0]) * (float)shown;
		}
		/* (the stick layout's labels name font 0, the terminal's; drawn in the button layout's
		labels' font - an assumption: no capture of the 360's stick layout screen was found) */
		text_draw(text, t->bounds, offset, argb, t->flags, which == _h3m_screen_settings_stick && t->font == 0 ? 1 : t->font);
	}
	/* the legend (A Select  B Back): its text at the button key's place */
	if (screen->legend_present)
	{
		wchar_t legend_shown[H3M_TEXT + 64], searching_legend[64];
		wchar_t const *legend_text = screen->legend_text;
		short legend_font;
		float animation[4], offset[2], argb[4];
		short bounds[4];

		/* (the searching screen's: B stops the leader's search, a member's B goes back to the lobby) */
		if (which == _h3m_screen_searching)
		{
			struct h3_match_view view;

			h3_match_view(&view);
			wide_from_utf8(searching_legend, NUMBEROF(searching_legend), view.can_cancel ? "\xEE\x84\x81 Stop Searching" : "\xEE\x84\x81 Back");
			legend_text = searching_legend;
		}

		memcpy(bounds, screen->legend.bounds, sizeof(bounds));
		if (bounds[3] <= bounds[1])
			bounds[3] = H3M_FRAME_WIDTH;
		widget_state(screen->legend.animation, FALSE, animation, offset);
		text_color(&screen->legend, animation, argb);
		/* (the keys in the font the legend with its pictures is drawn in: the body text's where
		the legend's own has no button pictures - its own would draw the keys' words in another face) */
		legend_font = text_font(screen->legend.font, legend_text);
		if (legend_font == NONE)
			legend_font = screen->legend.font;
		text_draw(legend_keys(legend_text, legend_shown, NUMBEROF(legend_shown), legend_font), bounds, offset, argb,
			screen->legend.flags | FLAG(3) | FLAG(18), legend_font);
	}
}

/* the spinner's arrows either side of a text at bounds (left_arrow before it, right_arrow after
its last letter, as the 360's BUTTON LAYOUT spinner); the one last pressed swells a quarter for
an eighth of a second (the spinner's left_arrow_activated / right_arrow_activated: 1.25 to 1 in 128 ms) */
/* a value's width between its arrows, as arrows_draw measures it (in capitals) */
static float value_measure(wchar_t const *source, short font_id)
{
	wchar_t text[96];
	long n;
	short font;

	for (n = 0; source[n] && n < (long)NUMBEROF(text) - 1; n++)
		text[n] = source[n] >= 'a' && source[n] <= 'z' ? (wchar_t)(source[n] - 'a' + 'A') : source[n];
	text[n] = 0;
	font = text_font(font_id, text);
	return font != NONE ? h3_font_measure(font, text, n) : 9.0f * (float)n;
}

static void arrows_draw(wchar_t const *source, short const *bounds, float const *offset, short font_id, float alpha)
{
	wchar_t text[96];
	struct h3m_bitmap arrow;
	float color[4] = { alpha, 1.0f, 1.0f, 1.0f }, width;
	long n, since = (long)(ui_now() - h3m.edit_at);
	short font, side;

	for (n = 0; source[n] && n < (long)NUMBEROF(text) - 1; n++)
		text[n] = source[n] >= 'a' && source[n] <= 'z' ? (wchar_t)(source[n] - 'a' + 'A') : source[n];
	text[n] = 0;
	font = text_font(font_id, text);
	width = font != NONE ? h3_font_measure(font, text, n) : 9.0f * (float)n;
	memset(&arrow, 0, sizeof(arrow));
	arrow.animation = NONE;
	for (side = 0; side < 2; side++)
	{
		struct h3m_texture const *texture = h3m.arrow_tags[side] != NONE ? texture_of(h3m.arrow_tags[side]) : NULL;
		float wide, high, left;

		if (!texture)
			continue;
		arrow.tag = h3m.arrow_tags[side];
		wide = (texture->sequence_count > 0 ? texture->sequences[0][1] - texture->sequences[0][0] : 1.0f) * (float)texture->width;
		high = (texture->sequence_count > 0 ? texture->sequences[0][3] - texture->sequences[0][2] : 1.0f) * (float)texture->height;
		left = (float)bounds[1] + offset[0] + (side ? width + 7.0f : -wide);
		extra_reset();
		if (h3m.edit_at && since >= 0 && since < 128 && (h3m.edit_direction > 0) == (side == 1) && animations_on())
		{
			h3m_extra.scale = TRUE;
			h3m_extra.scale_origin = 1;
			h3m_extra.factor[0] = h3m_extra.factor[1] = 1.25f - 0.25f * (float)since / 128.0f;
		}
		bitmap_draw(&arrow, (float)bounds[0] + offset[1] + 0.5f * ((float)(bounds[2] - bounds[0]) - high), left, -1, NONE, color);
	}
}

/* the player's colour on the interface (the roster's bar, the appearance panes' card): the
profile's primary armour colour once its look is known, else HALO_H3_PLAYER_COLOR or Halo 3's steel */
static unsigned long player_color(void)
{
	if (look_known() && h3m.profile_color_count > 0)
		return profile_color(0);
	return getenv("HALO_H3_PLAYER_COLOR") ? strtoul(getenv("HALO_H3_PLAYER_COLOR"), NULL, 16) : 0x5E6A73;
}

/* a list's rows: each one's skin (its bar and its text, each with its animation, focused or not) */
/* the EMBLEM pane's two lists of icons, as its tag lays them out: "foreground_emblems" and
"background_emblems" side by side, four items each 74 apart, an item its icon - a 66 x 66 sprite of
the pane's own sheets, emblem_foregrounds_ui (12 across) and emblem_backgrounds_ui (7 across), in
the datasource's order - and its name. The list scrolls so the chosen icon stays second from the
top; the focused list's chosen item is lit. Before: three spinner rows. STAND-INs: the lit frame
(a pale box: the skin's own focus art is not read), where a list scrolls */
static void emblem_lists_draw(struct h3m_screen const *screen, short focus)
{
	static char const *const sources[2] = { "foreground_emblems", "background_emblems" };
	static short const across[2] = { 12, 7 };
	short column;

	for (column = 0; column < 2; column++)
	{
		struct h3m_list const *list = NULL;
		struct h3m_spinner const *spinner = &h3m_spinners[_h3m_slot_emblem][column];
		struct h3m_texture const *sheet;
		short k, chosen = option_value(_h3m_slot_emblem, column), first;
		float list_color[4], list_offset[2];

		for (k = 0; k < screen->list_count; k++)
			if (!strcmp(screen->lists[k].datasource, sources[column]))
				list = &screen->lists[k];
		if (!list || list->rows < 1 || spinner->count < 1)
			continue;
		sheet = list->skin_bar_present ? texture_of(list->skin_bar.tag) : NULL;
		widget_state(list->animation, TRUE, list_color, list_offset);
		first = (short)(chosen - 1);
		if (first > spinner->count - list->rows)
			first = (short)(spinner->count - list->rows);
		if (first < 0)
			first = 0;
		for (k = 0; k < list->rows && first + k < spinner->count; k++)
		{
			short option = (short)(first + k);
			float top = (float)(list->point[0] + list->row_top[k]) + list_offset[1], left = (float)(list->point[1] + list->row_left[k]) + list_offset[0];
			float x0 = h3m_left + h3m_scale * left, y0 = h3m_top + h3m_scale_y * top;
			boolean lit = option == chosen;
			float argb[4] = { list_color[0], 1.0f, 1.0f, 1.0f }, box[4] = { list_color[0] * (lit ? (column == focus ? 0.45f : 0.18f) : 0.0f), 0.55f, 0.7f, 1.0f };
			wchar_t name[64];
			short bounds[4];
			float none[2] = { 0.0f, 0.0f };

			if (box[0] > 0.0f && h3m.white)
				quad_draw(h3m.white, x0, y0, x0 + h3m_scale * 246.0f, y0 + h3m_scale_y * 72.0f, 0.0f, 0.0f, 1.0f, 1.0f, argb_of(box), 0);
			if (sheet && sheet->bitmap)
			{
				/* (the icons' sheet has its first and its forty-first sprites the other way round from the
				emblems themselves - Seventh Column, the first emblem, is its forty-first, Lips its first:
				seen beside the emblem the card makes of the same choice) */
				short sprite = column == 0 && option == 0 ? 40 : column == 0 && option == 40 ? 0 : option;
				float cell = 66.0f, u0 = cell * (float)(sprite % across[column]), v0 = cell * (float)(sprite / across[column]);

				if (!lit)
					argb[0] *= 0.6f;
				quad_draw(sheet->bitmap, x0 + h3m_scale * 4.0f, y0 + h3m_scale_y * 4.0f, x0 + h3m_scale * 68.0f, y0 + h3m_scale_y * 68.0f,
					(u0 + 1.0f) / (float)sheet->texture_width, (v0 + 1.0f) / (float)sheet->texture_height,
					(u0 + cell - 1.0f) / (float)sheet->texture_width, (v0 + cell - 1.0f) / (float)sheet->texture_height, argb_of(argb), 0);
			}
			if (spinner->options[option].name)
			{
				float text_argb[4] = { list_color[0] * (lit ? 1.0f : 0.6f), 0.0f, 0.0f, 0.0f };

				wide_from_utf8(name, NUMBEROF(name), spinner->options[option].name);
				memcpy(text_argb + 1, list->skin_text_present ? list->skin_text.color : h3m.default_color, 3 * sizeof(float));
				if (ui_linear())
				{
					short c;

					for (c = 1; c < 4; c++)
						text_argb[c] = sqrtf(text_argb[c] < 0.0f ? 0.0f : text_argb[c]);
				}
				bounds[0] = (short)(top + 24.0f), bounds[1] = (short)(left + 78.0f);
				bounds[2] = (short)(top + 52.0f), bounds[3] = (short)(left + 250.0f);
				text_draw(name, bounds, none, text_argb, FLAG(3) | FLAG(6) | FLAG(18), 1);
			}
		}
	}
}

/* the mouse's targets: the rows of the screen on top, each its row (h3_menu_pointer_take) */
static struct h3_pointer h3m_pointer;
static void h3m_text_field(boolean on);

static void list_draw(short which, struct h3m_list const *list, short rows, short focus)
{
	/* port: each screen's list keeps its scroll, moved only when the focus leaves the window (c_gui_list_widget's
	scroll follows its focus): a scroll taken from the focus alone put another row under a resting pointer, whose
	hover then moved the focus and the scroll again */
	static short remembered_first[NUMBER_OF_H3M_SCREENS];
	short first = which >= 0 && which < NUMBER_OF_H3M_SCREENS ? remembered_first[which] : 0, visible = list->rows, k;
	float list_color[4], list_offset[2];

	widget_state(list->animation, TRUE, list_color, list_offset);
	if (visible > rows)
		visible = rows;
	if (focus < first)
		first = focus;
	if (focus >= first + visible)
		first = (short)(focus - visible + 1);
	if (first > rows - visible)
		first = (short)(rows - visible);
	if (first < 0)
		first = 0;
	if (which >= 0 && which < NUMBER_OF_H3M_SCREENS)
		remembered_first[which] = first;
	for (k = 0; k < visible; k++)
	{
		short row = (short)(first + k), slot = which == _h3m_screen_main ? h3m_main_rows[row] : (short)k;
		float top, left, color[4], offset[2], argb[4];
		short bounds[4];
		wchar_t text[H3M_TEXT];
		/* (as Xenia's lobbies - SWITCH LOBBY and NETWORK offered in every lobby; matchmaking's START
		MATCHMAKING and the theater's START FILM dim while there is nothing to start; SELECT NETWORK MODE's XBOX LIVE from a
		lobby only; SELECT FILM's categories without films and its films that can't be played here dim) */
		boolean offered = (which != _h3m_screen_main || h3m_main_offered[h3m_main_shown[row]]) &&
			(which != _h3m_screen_lobby_matchmaking || h3o_match_offered(row)) && (which != _h3m_screen_playlists || h3o_playlist_offered(row)) && (which != _h3m_screen_lobby_theater || row != _h3m_side_start || h3mf_start_offered()) &&
			(which != _h3m_screen_selection_film || h3mf_row_offered(h3mf_column_category, row)) &&
			(which != _h3m_screen_network || row != 0 || h3o_live_offered()) && (which != _h3m_screen_lobby || row != _h3m_lobby_start ||
			h3_net_mode() != H3_NET_JOINED) && (which != _h3m_screen_browser || (h3o.listed[row].open && h3o.listed[row].compatible)) &&
			(which != _h3m_screen_selection || (type_of_row(row) >= 0 && h3m_types[type_of_row(row)].game >= 0)) &&
			(which != _h3m_screen_selection_map || map_of_row(row) >= 0), focused = row == focus;

		h3m_row_bar[1] = 0.0f;
		if (slot >= list->rows || row >= rows)
			continue;
		top = (float)(list->point[0] + list->row_top[slot]) + list_offset[1];
		left = (float)list->point[1] + list_offset[0];
		if (list->skin_bar_present)
		{
			/* (the row's bar, for a text drawn in this engine's font: engine_text_draw) */
			if (list->skin_bar.bounds[2] > list->skin_bar.bounds[0])
			{
				h3m_row_bar[0] = h3m_top + h3m_scale_y * (top + (float)list->skin_bar.bounds[0]);
				h3m_row_bar[1] = h3m_scale_y * (float)(list->skin_bar.bounds[2] - list->skin_bar.bounds[0]);
			}
			widget_state(list->skin_bar.animation, focused, color, offset);
			focus_event(list->skin_bar.animation, focused, row, color, offset);
			/* (without an animation, the bar is the focused row's) */
			if (list->skin_bar.animation == NONE && !focused)
				color[0] = 0.0f;
			color[0] *= list_color[0];
			bitmap_draw(&list->skin_bar, top + (float)list->skin_bar.bounds[0] + offset[1], left + (float)list->skin_bar.bounds[1] + offset[0], -1, NONE,
				color);
		}
		row_text(which, row, text, H3M_TEXT);
		if (list->skin_text_present)
		{
			bounds[0] = (short)(top + list->skin_text.bounds[0]);
			bounds[1] = (short)(left + list->skin_text.bounds[1]);
			bounds[2] = (short)(top + list->skin_text.bounds[2]);
			bounds[3] = (short)(left + list->skin_text.bounds[3]);
			widget_state(list->skin_text.animation, focused, color, offset);
			text_color(&list->skin_text, color, argb);
			if (list->skin_text.animation == NONE && !focused)
				argb[1] *= 0.55f, argb[2] *= 0.65f, argb[3] *= 0.75f;
		}
		else
		{
			bounds[0] = (short)top, bounds[1] = (short)(left + 8.0f), bounds[2] = (short)(top + 30.0f), bounds[3] = (short)(left + 400.0f);
			offset[0] = offset[1] = 0.0f;
			argb[0] = argb[1] = argb[2] = argb[3] = 1.0f;
		}
		argb[0] *= list_color[0] * (offered ? 1.0f : 0.45f);
		text_draw(text, bounds, offset, argb, list->skin_text_present ? list->skin_text.flags | FLAG(18) : FLAG(3), list->skin_text_present ?
			list->skin_text.font : 1);
		/* (the screen on top's row, for the mouse: its bar's place, else its text's) */
		if (h3m_phase.top && !h3m_phase.out)
		{
			float y0 = top, y1 = top + 30.0f, x0 = left + 8.0f, x1 = left + 400.0f;

			if (list->skin_bar_present && list->skin_bar.bounds[2] > list->skin_bar.bounds[0] && list->skin_bar.bounds[3] > list->skin_bar.bounds[1])
			{
				y0 = top + (float)list->skin_bar.bounds[0], y1 = top + (float)list->skin_bar.bounds[2];
				x0 = left + (float)list->skin_bar.bounds[1], x1 = left + (float)list->skin_bar.bounds[3];
			}
			else if (list->skin_text_present)
				y0 = (float)bounds[0], y1 = (float)bounds[2], x0 = (float)bounds[1], x1 = (float)bounds[3];
			h3_pointer_add(&h3m_pointer, 0, row, h3m_left + h3m_scale * x0, h3m_top + h3m_scale_y * y0, h3m_left + h3m_scale * x1,
				h3m_top + h3m_scale_y * y1);
		}
		/* (SELECT GAME TYPE's submenu as Xenia's - the focused type's built-in variants in a dim column right
		of the list, from its first row; SELECT MAP's the focused map's one variant (its own name) on its row. Shown, not
		picked: this engine plays a type's own variant) */
		if ((which == _h3m_screen_selection && type_of_row(focus) >= 0 && k < 5 && h3m_types[type_of_row(focus)].variants[k]) ||
			(which == _h3m_screen_selection_map && focused && map_of_row(focus) >= 0) ||
			(which == _h3m_screen_network && focus == 1 && (row == 1 || row == 2)) ||
			(which == _h3m_screen_network && focus == 0 && h3o_live_offered()) || which == _h3m_screen_browser ||
			which == _h3m_screen_friends || which == _h3m_screen_clan)
		{
			wchar_t variant[64];
			short shifted[4];
			float dim[4];
			/* (System Link's: the second column - SELECT GAME TYPE's variants, SELECT NETWORK MODE's HOST GAME and FIND
			GAME... - focused once A has moved into it, the first column's row dim then) */
			short sub = (short)(which == _h3m_screen_network ? (focus == 0 ? row : row - 1) : k);
			boolean in_sub = (which == _h3m_screen_network || which == _h3m_screen_selection) && h3o.sub != NONE;

			if (which == _h3m_screen_selection)
				wide_from_ascii(variant, NUMBEROF(variant), h3m_types[type_of_row(focus)].variants[k]);
			else if (which == _h3m_screen_network)
				wide_from_ascii(variant, NUMBEROF(variant), sub == 0 ? "HOST GAME" : sub == 1 ? "FIND GAME..." : "DIRECT IP...");
			/* (DIRECT IP's: the address row's as it is typed - entered, never shown again -; a kept one's nothing) */
			else if (which == _h3m_screen_browser && h3o.direct_list)
			{
				char shown[H3_NET_ADDRESS_LENGTH + 8];

				shown[0] = 0;
				if (row == 0 && h3o.address.on)
					h3_net_password_shown(&h3o.address, shown, sizeof(shown));
				else if (row == 0 && h3_net_address_looking())
					snprintf(shown, sizeof(shown), "...");
				wide_from_ascii(variant, NUMBEROF(variant), shown);
			}
			else if (which == _h3m_screen_friends || which == _h3m_screen_clan)
				h3s_column(which, row, variant, NUMBEROF(variant));
			else if (which == _h3m_screen_browser)
			{
				char line[96];
				wchar_t map[48];
				long n, j;

				h3o_map_name(h3o.listed[row].map, map, NUMBEROF(map));
				snprintf(line, sizeof(line), "%s  ", h3o_engine_name(h3o.listed[row].engine));
				wide_from_ascii(variant, NUMBEROF(variant), line);
				for (n = 0; variant[n]; n++)
					;
				for (j = 0; map[j] && n < (long)NUMBEROF(variant) - 12; j++)
					variant[n++] = map[j];
				snprintf(line, sizeof(line), "  %d/%d%s", (int)h3o.listed[row].players, (int)h3o.listed[row].maximum,
					h3o.listed[row].playing ? "  (in game)" : "");
				/* (Xbox LIVE's: the bots counted apart) */
				if (h3o.live_list && h3o.online[row].bots > 0)
					snprintf(line + strlen(line), sizeof(line) - strlen(line), "  +%d bot%s", (int)h3o.online[row].bots,
						h3o.online[row].bots == 1 ? "" : "s");
				if (h3o.live_list && h3o.online[row].locked)
					snprintf(line + strlen(line), sizeof(line) - strlen(line), "  (password)");
				for (j = 0; line[j] && n < (long)NUMBEROF(variant) - 1; j++)
					variant[n++] = (wchar_t)line[j];
				variant[n] = 0;
			}
			else
				memcpy(variant, text, sizeof(variant));
			memcpy(shifted, bounds, sizeof(shifted));
			shifted[1] = (short)(shifted[1] + 260);
			shifted[3] = (short)(shifted[1] + (which == _h3m_screen_browser ? 420 : 200));
			memcpy(dim, argb, sizeof(dim));
			dim[0] = list_color[0] * 0.3f;
			if (focused && which == _h3m_screen_selection_map)
				dim[1] = dim[2] = dim[3] = 0.8f;
			if (which == _h3m_screen_browser)
				dim[0] = argb[0];
			if (in_sub)
			{
				boolean playable = which == _h3m_screen_network || h3o_variant_offered(type_of_row(focus), k);

				dim[0] = list_color[0] * (sub == h3o.sub ? 1.0f : playable ? 0.6f : 0.25f);
				dim[1] = dim[2] = dim[3] = sub == h3o.sub ? 1.0f : 0.8f;
			}
			text_draw(variant, shifted, offset, dim, list->skin_text_present ? list->skin_text.flags | FLAG(18) : FLAG(3), list->skin_text_present ?
				list->skin_text.font : 1);
			/* (the second column in use: each of its rows, for the mouse - kind 1, h3_menu_pointer_take) */
			if (in_sub && h3m_phase.top && !h3m_phase.out)
				h3_pointer_add(&h3m_pointer, 1, sub, h3m_left + h3m_scale * (float)shifted[1], h3m_top + h3m_scale_y * (float)bounds[0],
					h3m_left + h3m_scale * (float)shifted[3], h3m_top + h3m_scale_y * (float)bounds[2]);
		}
		/* (a settings sub-pane's row: its value in the second column, in capitals - the
		reference's 609 across, 363 right of the row's text) */
		{
			wchar_t value[64];
			short slot = pane_slot(which);

			/* (a layout's screen: its one row the spinner, between its arrows) */
			if ((which == _h3m_screen_settings_button || which == _h3m_screen_settings_stick) && focused && h3m_phase.top && !h3m_phase.out)
				arrows_draw(text, bounds, offset, list->skin_text_present ? list->skin_text.font : 1, argb[0]);
			/* (OPTIONS: each row's value in the second column, as Xenia's - 404 right of the row's text) */
			if (which == _h3m_screen_options)
			{
				short shown[4];

				h3o_row_value(row, value, NUMBEROF(value));
				memcpy(shown, bounds, sizeof(shown));
				shown[1] = (short)(shown[1] + 404);
				shown[3] = (short)(shown[1] + 300);
				text_draw(value, shown, offset, argb, (list->skin_text_present ? list->skin_text.flags : FLAG(3)) | FLAG(18) | FLAG(6),
					list->skin_text_present ? list->skin_text.font : 1);
				if (focused && h3m_phase.top && !h3m_phase.out && h3o_row_changes(row))
					arrows_draw(value, shown, offset, list->skin_text_present ? list->skin_text.font : 1, argb[0]);
				/* (the mouse: the row's target reaches over its value and both arrows, and a click from the left arrow on
				steps the value - back left of the value's middle, forward right of it; the value is as wide as its text,
				so the arrows' places are measured, as arrows_draw measures them) */
				if (h3m_phase.top && !h3m_phase.out && h3o_row_changes(row) && h3m_pointer.count > 0 &&
					h3m_pointer.targets[h3m_pointer.count - 1].kind == 0 && h3m_pointer.targets[h3m_pointer.count - 1].value == row)
				{
					struct h3_pointer_target *target = &h3m_pointer.targets[h3m_pointer.count - 1];
					float value_left = (float)shown[1] + offset[0], value_width = value_measure(value, list->skin_text_present ? list->skin_text.font : 1);
					float end = h3m_left + h3m_scale * (value_left + value_width + 7.0f + 24.0f);

					if (target->x1 < end)
						target->x1 = end;
					h3_pointer_arrows(&h3m_pointer, h3m_left + h3m_scale * (value_left - 24.0f), h3m_left + h3m_scale * (value_left + 0.5f * value_width));
				}
			}
			if (slot > 0 && slot != _h3m_slot_colors && row < H3M_PANE_ROWS && value_text(slot, row, value, NUMBEROF(value)))
			{
				/* (the reference's columns: the game controls' 363 right of the row's text, the armour's 300) */
				bounds[1] = (short)(bounds[1] + (slot >= _h3m_slot_model ? 300 : 363));
				bounds[3] = (short)(bounds[1] + 380);
				text_draw(value, bounds, offset, argb, (list->skin_text_present ? list->skin_text.flags : FLAG(3)) | FLAG(18) | FLAG(6),
					list->skin_text_present ? list->skin_text.font : 1);
				/* (the row being changed: its value between the spinner's arrows) */
				if (h3m.editing && focused && h3m_phase.top && !h3m_phase.out)
					arrows_draw(value, bounds, offset, list->skin_text_present ? list->skin_text.font : 1, argb[0]);
			}
		}
	}
	h3m_row_bar[1] = 0.0f;
}

/* (a screen blur's widget: how much of its bitmap's alpha is drawn over the blur - HALO_H3_BLUR_TINT, 0.5) */
static float blur_tint(void)
{
	static float tint = -1.0f;

	if (tint < 0.0f)
		tint = getenv("HALO_H3_BLUR_TINT") ? (float)atof(getenv("HALO_H3_BLUR_TINT")) : 0.5f;
	return tint;
}

/* the main menu's list where it lists fewer rows than its items (h3m_main_shown): the height of the item places left
empty under its last row, and the frame's row they begin at; 0 where every place is filled */
static short main_spare(short *from)
{
	struct h3m_screen const *screen = &h3m.screens[_h3m_screen_main];
	short shown = h3m_main_shown_count;

	if (screen->list_count < 1 || shown < 1 || shown >= screen->lists[0].rows)
		return 0;
	*from = (short)(screen->lists[0].point[0] + screen->lists[0].row_top[shown]);
	return (short)(screen->lists[0].row_top[screen->lists[0].rows - 1] - screen->lists[0].row_top[shown - 1]);
}

static void screen_draw(short which, short focus)
{
	struct h3m_screen const *screen = &h3m.screens[which];
	struct h3m_bitmap const *order[H3M_MAXIMUM_BITMAPS];
	long count = 0, k;
	short rows = screen_row_count(which);

	for (k = 0; k < screen->bitmap_count; k++)
	{
		long j;

		/* (a custom shader's widget flagged "render as screen blur": the blur
		alone, at its place in the order) */
		if (screen->bitmaps[k].shader && (screen->bitmaps[k].flags & FLAG(4)))
		{
			order[count++] = &screen->bitmaps[k];
			continue;
		}
		if (bitmap_skipped(&screen->bitmaps[k]) || !group_shown(which, focus, screen->bitmaps[k].group) ||
			h3s_bitmap_skipped(which, &screen->bitmaps[k]))
			continue;
		/* (a widget listed twice, the same bitmap at the same bounds: drawn once - but a screen
		blur's, flag 4, its darkening over the blur, this engine drawing it without the blur) */
		for (j = 0; j < count && !(screen->bitmaps[k].flags & FLAG(4)); j++)
		{
			if (order[j]->tag == screen->bitmaps[k].tag && !memcmp(order[j]->bounds, screen->bitmaps[k].bounds, sizeof(order[j]->bounds)))
				break;
		}
		/* (a screen blur's always: the loop above stops at once for it, j 0 -
		it was left out whenever another widget came before it) */
		if (j == count || (screen->bitmaps[k].flags & FLAG(4)))
			order[count++] = &screen->bitmaps[k];
	}
	qsort(order, (size_t)count, sizeof(order[0]), depth_compare);
	for (k = 0; k < count; k++)
	{
		struct h3m_bitmap const *b = order[k];
		short frame = NONE;
		float color[4], offset[2];

		widget_state(b->animation, FALSE, color, offset);
		if (b->group[0])
			group_event(b->animation, color);
		/* (the appearance panes' card: its field in the player's colour, as the roster's bar) */
		if (H3M_IS_PANE(which) && !strncmp(b->name, "base_color", 10))
		{
			unsigned long rgb = player_color();
			int c;

			for (c = 0; c < 3; c++)
				color[1 + c] *= (float)((rgb >> (16 - 8 * c)) & 0xFF) / 255.0f;
		}
		/* (the Forge lobby: no game type's picture; the Theater's: the unknown film's alone till a film is chosen, then the
		film's map and game type - h3_menu_theater.inc) */
		/* (Forge's own - the sandbox engine's icon over the map's picture, as Xenia's - drawn below) */
		if (which == _h3m_screen_lobby_theater && h3mf_lobby_bitmap(b, color, offset))
			continue;
		if ((which == _h3m_screen_lobby_forge || which == _h3m_screen_lobby_theater || which == _h3m_screen_lobby_matchmaking) &&
			((!strcmp(b->name, "gametype_image") && (which != _h3m_screen_lobby_forge || (HALO_ENV_TICK("HALO_H3_MENU_FORGE_ICON") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_FORGE_ICON"))))) ||
			!strcmp(b->name, "difficulty_image") ||
			((which == _h3m_screen_lobby_theater || which == _h3m_screen_lobby_matchmaking) && !strcmp(b->name, "map_image"))))
			continue;
		/* (SELECT FILM's pictures: the category's sprite of films_ui, a film's map) */
		if (which == _h3m_screen_selection_film && h3mf_selection_bitmap(b, focus, color, offset))
			continue;
		/* the pictures: the map's (the lobby's, the map selection's), the mission's */
		if (!strcmp(b->name, "map_image") || !strcmp(b->name, "level_image"))
		{
			char name[64];

			if (!strcmp(b->name, "level_image"))
				snprintf(name, sizeof(name), "c_%.3s", h3m_missions[focus]);
			else if (which == _h3m_screen_lobby_campaign)
				snprintf(name, sizeof(name), "c_%.3s", h3m_missions[h3m.mission]);
			else
			{
				short map = which == _h3m_screen_selection_map ? (map_of_row(focus) >= 0 ? map_of_row(focus) : h3m.map) : h3m.map;

				/* (a Workshop map's: its item's own picture, w_<level> - picture_load) */
				snprintf(name, sizeof(name), "%s_%s", map >= H3M_STOCK_MAPS ? "w" : "m", map_file(map));
			}
			/* (a map without a picture of its own - High Ground's -: the disc's generic one) */
			if (!picture_of(name))
				snprintf(name, sizeof(name), "m");
			/* (the Forge lobby with a layout chosen that has its lobby camera's picture: that view of the map) */
			if (which == _h3m_screen_lobby_forge && layout_picture())
			{
				picture_draw_of(layout_picture(), b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], color);
				continue;
			}
			picture_draw(name, b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], color);
			continue;
		}
		/* (the COLORS pane's swatches - 30 in rows of three, the profile's colours in their order -:
		the full sheet, and the focus's frame on the focused row's colour, bright while it is
		being changed; the dimmed sheet under it and the lists' own frames left out) */
		if (which == _h3m_screen_settings_colors)
		{
			char const *path = b->tag != NONE && texture_of(b->tag) ? b->name : "";

			if (!strcmp(path, "full_colors"))
			{
				struct h3m_texture const *swatches = texture_of(b->tag);
				struct h3m_bitmap focus_box;
				long f;
				short chosen = option_value(_h3m_slot_colors, focus);
				float cell_x = (float)swatches->width / 3.0f, cell_y = (float)swatches->height / 10.0f;
				float lit[4] = { h3m.editing ? 1.0f : 0.55f, 1.0f, 1.0f, 1.0f };

				bitmap_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], -1, NONE, color);
				/* (the focus's frame: the swatch lists' skin's bitmap, color_focus, 64 by 40) */
				for (f = 0; f < screen->list_count && !(screen->lists[f].skin_bar_present && screen->lists[f].skin_bar.bounds[2] == 64); f++)
					;
				if (f < screen->list_count)
				{
					focus_box = screen->lists[f].skin_bar;
					focus_box.animation = NONE;
					focus_box.bounds[0] = focus_box.bounds[1] = focus_box.bounds[2] = focus_box.bounds[3] = 0;
					lit[0] *= color[0];
					bitmap_draw(&focus_box, (float)b->bounds[0] + offset[1] + cell_y * (float)(chosen / 3) - 1.0f,
						(float)b->bounds[1] + offset[0] + cell_x * (float)(chosen % 3) - 1.0f, -1, NONE, lit);
				}
				continue;
			}
			if (b->bounds[2] <= b->bounds[0] && !b->name[0])
				continue;
		}
		/* (the appearance panes' card: the player's character in it, under the card's emblem - h3_menu_characters.c) */
		if (H3M_IS_PANE(which) && !strcmp(b->name, "emblem") && b->bounds[2] - b->bounds[0] > 68 && color[0] > 0.6f)
		{
			short edge = 32767, inner[4] = { 32767, 32767, -32768, -32768 }, band = 32767, q;

			for (q = 0; q < screen->bitmap_count; q++)
			{
				struct h3m_bitmap const *field = &screen->bitmaps[q];

				if (strncmp(field->name, "base_color", 10) || field->bounds[2] <= field->bounds[0] || field->bounds[3] <= field->bounds[1])
					continue;
				inner[0] = MIN(inner[0], field->bounds[0]), inner[1] = MIN(inner[1], field->bounds[1]);
				inner[2] = MAX(inner[2], field->bounds[2]), inner[3] = MAX(inner[3], field->bounds[3]);
				edge = MIN(edge, MIN(field->bounds[2] - field->bounds[0], field->bounds[3] - field->bounds[1]));
			}
			for (q = 0; q < screen->bitmap_count; q++)
				if (!strncmp(screen->bitmaps[q].name, "base_color", 10) && screen->bitmaps[q].bounds[0] > inner[0] + edge)
					band = MIN(band, screen->bitmaps[q].bounds[0]);
			{
				struct h3m_texture *matte = h3m.matte_tag != NONE ? texture_of(h3m.matte_tag) : NULL;

				h3_menu_appearance_card_matte(matte ? matte->bitmap : NULL, matte && matte->texture_width ? (float)matte->width / (float)matte->texture_width : 1.0f,
					matte && matte->texture_height ? (float)matte->height / (float)matte->texture_height : 1.0f,
					matte && matte->height ? (float)matte->width / (float)matte->height : 1.0f);
			}
			if (band < 32767 && edge < 32767)
				h3_menu_appearance_card_draw(h3m_left + h3m_scale * ((float)(inner[1] + edge) + offset[0]), h3m_top + h3m_scale_y * ((float)(inner[0] + edge) + offset[1]),
					h3m_left + h3m_scale * ((float)(inner[3] - edge) + offset[0]), h3m_top + h3m_scale_y * ((float)band + offset[1]),
					h3p.options[_h3m_slot_model][0] ? 1 : 0);
		}
		/* (the EMBLEM pane's grids of icons are not laid out - its rows are spinners -: their items' frames left out) */
		if (which == _h3m_screen_settings_emblem && !strcmp(b->name, "emblem") && b->bounds[2] == 68)
			continue;
		/* (the difficulty's picture: its sprite the difficulty's) */
		if (!strcmp(b->name, "difficulty_image"))
			frame = which == _h3m_screen_lobby_campaign ? h3m.difficulty : focus;
		/* (the stick layout's arrows: each one's sprite its widget's) */
		if (which == _h3m_screen_settings_stick && b->frame > 0)
			frame = b->frame;
		if (which == _h3m_screen_lobby_campaign && !strcmp(b->name, "gametype_image"))
			continue;
		/* (the films' category picture: theater's, not the map's) */
		if (!strcmp(b->name, "category_image"))
			continue;
		/* (the game type's: its sequence the game's) */
		/* (SELECT NETWORK MODE's picture - the network sheet's sprite of the focused mode: Xbox LIVE,
		System Link, Local) */
		if (which == _h3m_screen_network && !strcmp(b->name, "flavor_image"))
		{
			bitmap_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], focus, -1, color);
			continue;
		}
		if (!strcmp(b->name, "gametype_image") || (which == _h3m_screen_selection && !strcmp(b->name, "flavor_image")))
		{
			/* (SELECT GAME TYPE's - the focused type's sprite; none on its header rows) */
			if (which == _h3m_screen_selection)
			{
				if (type_of_row(focus) >= 0)
					bitmap_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], -1, h3m_types[type_of_row(focus)].sprite, color);
				continue;
			}
			/* (the Forge lobby's: the sheet's sprite 5, Halo 3's sandbox engine's - its engines' order: none, ctf, slayer,
			oddball, king, sandbox... as the game types' sprites here) */
			bitmap_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], -1,
				which == _h3m_screen_lobby_forge ? (short)5 : (short)atoi(h3m_games[which == _h3m_screen_selection ? focus : h3m.game][3]), color);
			continue;
		}
		/* (a settings row's picture: its group's bitmap has no bounds of its own - the pane's
		template places it; on the 360 reference at 169..358 x 519..995 of the frame, which is
		70 down and 323 across from the pane's corner. Its sprite the widget's own) */
		/* (one with a place of its own - SCREEN BRIGHTNESS's calibration picture, 143 down and 473
		across - is drawn there: it was moved by the template's 70 and 323 too, half off the pane) */
		if (b->group[0] && b->bounds[2] == b->bounds[0] && b->bounds[3] == b->bounds[1] && which >= _h3m_screen_settings &&
			which < _h3m_screen_settings + H3M_PANES)
		{
			bitmap_draw(b, (float)b->bounds[0] + 70.0f + offset[1], (float)b->bounds[1] + 323.0f + offset[0], -1, b->frame > 0 ? b->frame : NONE, color);
			continue;
		}
		/* (the main menu's panel is drawn for all of the list's items. Where fewer rows are listed, the panel behind
		the list - a sized bitmap that begins in the frame above the empty places and ends under them - is drawn without
		the empty places' height: its part above them moved down by it, with the rows, and its part under them where
		it is. Before, the empty places stood between the last row and the legend) */
		{
			short from = 0, spare = (short)(which == _h3m_screen_main ? main_spare(&from) : 0);

			if (spare > 0 && b->bounds[0] >= 0 && b->bounds[0] < from && b->bounds[2] >= from + spare && b->bounds[3] > b->bounds[1] &&
				b->bounds[1] <= screen->lists[0].point[1] && b->bounds[3] > screen->lists[0].point[1])
			{
				float high = (float)(b->bounds[2] - b->bounds[0]), part_color[4];
				short part;

				memcpy(part_color, color, sizeof(part_color));
				if (b->flags & FLAG(4))
					part_color[0] *= blur_tint();
				for (part = 0; part < 2; part++)
				{
					struct h3m_bitmap piece = *b;

					piece.bounds[0] = (short)(part ? from + spare : b->bounds[0]);
					piece.bounds[2] = (short)(part ? b->bounds[2] : from);
					if (piece.bounds[2] <= piece.bounds[0])
						continue;
					if (b->flags & FLAG(4))
						screen_blur_draw(&piece, (float)(piece.bounds[0] + (part ? 0 : spare)) + offset[1], (float)b->bounds[1] + offset[0]);
					if (b->shader)
						continue;
					h3m_bitmap_rows[0] = (float)(piece.bounds[0] - b->bounds[0]) / high;
					h3m_bitmap_rows[1] = (float)(piece.bounds[2] - b->bounds[0]) / high;
					bitmap_draw(&piece, (float)(piece.bounds[0] + (part ? 0 : spare)) + offset[1], (float)b->bounds[1] + offset[0], -1, frame, part_color);
					h3m_bitmap_rows[0] = 0.0f, h3m_bitmap_rows[1] = 1.0f;
				}
				continue;
			}
		}
		if (b->flags & FLAG(4))
			screen_blur_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0]);
		if (b->shader)
			continue;
		/* (a screen blur's widget: its bitmap over the blur at HALO_H3_BLUR_TINT of its alpha
		(0.5; 1 as before, 0 the blur alone). Its bitmap is black_25 (decoded 75% black)
		over a darkening of the same: the main menu's channel and the start menu's frame
		came out near black boxes; whether Halo 3 draws such a widget's bitmap at all is not
		known - a STAND-IN) */
		if (b->flags & FLAG(4))
		{
			if (blur_tint() <= 0.0f)
				continue;
			color[0] *= blur_tint();
		}
		bitmap_draw(b, (float)b->bounds[0] + offset[1], (float)b->bounds[1] + offset[0], -1, frame, color);
	}
	if (screen->list_count > 0)
	{
		struct h3m_list list = screen->lists[0];

		/* (the settings pane's sidebar: placed by the start menu around it, which is not
		read - in the pane's left column, under its tabs) */
		if (pane_slot(which) != NONE)
		{
			short r;

			/* (fitted to the 360 references, the frame's own 1152 x 640: the game controls' rows'
			text at 246 across, 181 206 231... down - 25 apart -, their bar from 230; the settings
			pane's sidebar the same. Before: 30 apart from 173, 45 further left) */
			list.point[0] = (short)(screen->origin[0] + 70);
			list.point[1] = (short)(screen->origin[1] + 44);
			if (list.rows < rows)
				list.rows = rows;
			for (r = 0; r < list.rows; r++)
				list.row_top[r] = (short)(25 * r);
		}
		if (which == _h3m_screen_settings_emblem && emblem_lists_on())
		{
			emblem_lists_draw(screen, focus);
			list.rows = 0;
		}
		else if (which == _h3m_screen_settings_emblem && h3m.screens[_h3m_screen_settings_controls].list_count > 0)
		{
			struct h3m_list const *plain = &h3m.screens[_h3m_screen_settings_controls].lists[0];

			list.skin_text_present = plain->skin_text_present, list.skin_bar_present = plain->skin_bar_present;
			list.skin_text = plain->skin_text, list.skin_bar = plain->skin_bar;
		}
		/* (a layout's spinner: one item, the layout's name) */
		if ((which == _h3m_screen_settings_button || which == _h3m_screen_settings_stick) && list.rows < 1)
		{
			list.rows = 1;
			list.row_top[0] = 0;
		}
		/* (the main menu's rows: down with the panel's top, by the empty places' height) */
		if (which == _h3m_screen_main)
		{
			short from = 0;

			list.point[0] = (short)(list.point[0] + main_spare(&from));
		}
		if (list.rows > 0)
			list_draw(which, &list, rows, focus);
		/* (SELECT FILM's films: the focused category's in the screen's second list - the 360's subitem list -, the one
		focused once the column is) */
		if (which == _h3m_screen_selection_film && screen->list_count > 1 && focus >= 0 && focus < H3MF_CATEGORIES)
		{
			h3mf_column = TRUE;
			h3mf_column_category = focus;
			list_draw(which, &screen->lists[1], h3mf_category_count(focus), h3mf.sub);
			h3mf_column = FALSE;
		}
	}
	/* the settings pane's description of its focused row (its display group's text, in the column) */
	/* (not where the focused row's own group holds a text: its description, at its own place) */
	/* (under the row's picture where its group has one: the reference's 380 x 526 of the frame) */
	/* (a picture with a place of its own - SCREEN BRIGHTNESS's - leaves the description under the rows) */
	for (k = 0; k < screen->bitmap_count; k++)
		if (screen->bitmaps[k].group[0] && group_shown(which, focus, screen->bitmaps[k].group) && texture_of(screen->bitmaps[k].tag) &&
			screen->bitmaps[k].bounds[2] == screen->bitmaps[k].bounds[0] && screen->bitmaps[k].bounds[3] == screen->bitmaps[k].bounds[1])
			break;
	if (pane_slot(which) != NONE && focus >= 0 && focus < H3M_PANE_ROWS && !(which == _h3m_screen_settings_emblem && emblem_lists_on()))
	{
		boolean pictured = k < screen->bitmap_count;
		/* (a sub-pane's - no picture -: under its rows, clear of their bars and of the pane's own art) */
		boolean under = !pictured && which != _h3m_screen_settings;
		/* (a sub-pane's: 18 under its last row, as the reference's - 362 down for seven rows, 240 across) */
		short const bounds[4] = { (short)(screen->origin[0] + (pictured ? 279 : under ? 70 + 25 * rows + 18 : 84)),
			(short)(screen->origin[1] + (pictured ? 330 : under ? 44 : 343)), (short)(screen->origin[0] + (pictured ? 480 : under ? 70 + 25 * rows + 220 : 300)),
			(short)(screen->origin[1] + (pane_slot(which) == _h3m_slot_colors ? 300 : which == _h3m_screen_settings_display ? 460 : under ? 540 : 785)) };
		static float const zero[2] = { 0.0f, 0.0f };
		float argb[4] = { 1.0f, 0.0f, 0.0f, 0.0f };

		/* (the 360's: pale blue, no shadow - the reference's settings pane) */
		argb[1] = 0.69f, argb[2] = 0.74f, argb[3] = 0.92f;
		{
			wchar_t description[H3M_TEXT * 3];
			float state[4], moved[2];

			/* (with its pane's rows: their list's transition - it stood at its place, bright, while the
			pane slid in under it, over the main menu's logo) */
			widget_state(screen->list_count > 0 ? screen->lists[0].animation : NONE, FALSE, state, moved);
			argb[0] *= state[0];
			description_text(pane_slot(which), focus, description, NUMBEROF(description));
			text_draw(description, bounds, screen->list_count > 0 ? moved : zero, argb, FLAG(3) | FLAG(16), 1);
		}
	}
	/* the lobby's roster: the local player's row as the roster's skin draws it - its bar, emblem,
	name, rank tray, skill and experience -, Halo 3's unfocused row (HALO_H3_ROSTER_HILITE=1:
	its focused row, the name raised and the service tag under it) */
	/* (the searching screen's roster: its one list, the party searching) */
	if (((H3M_IS_LOBBY(which) && screen->list_count > 1) || (which == _h3m_screen_searching && screen->list_count > 0)) &&
		h3m_roster.bitmap_count)
	{
		struct h3m_list const *roster = &screen->lists[which == _h3m_screen_searching ? 0 : 1];
		/* (the unfocused row by default: the 360's lobby shows the local player's
		row so, name alone in the bar - the focused one's raised name and
		service tag under it crowded the bar. HALO_H3_ROSTER_HILITE=1: focused) */
		boolean hilite = HALO_ENV_TICK("HALO_H3_ROSTER_HILITE") && atoi(HALO_ENV_TICK("HALO_H3_ROSTER_HILITE"));
		/* (ring_of_light: the voice ring left of the bar - the reference lobby shows it, empty, by the player's row) */
		static char const *const plain[] = { "base_color", "player_emblem", "rank_tray", "skill_level", "experience", "name", "ring_of_light" };
		static char const *const lit[] = { "base_color", "base_color_hilite", "player_emblem_hilite", "rank_tray_hilite", "skill_level_hilite",
			"experience_hilite", "name_hilite", "service_tag", "ring_of_light" };
		char const *const *names = hilite ? lit : plain;
		long n = hilite ? (long)NUMBEROF(lit) : (long)NUMBEROF(plain), q, b2;
		short top = (short)(roster->point[0] + (roster->rows > 0 ? roster->row_top[0] : 0)), left = roster->point[1];
		struct h3m_bitmap const *drawn[24];
		long drawn_count = 0;
		/* (the custom games lobby's players, a row each - its network game's: other machines', the bots -, as the
		360's roster lists its party; the other lobbies this machine's player alone) */
		struct h3_net_player players[16];
		long player_count = which == _h3m_screen_lobby || which == _h3m_screen_lobby_forge ? h3o_roster(players, 16) :
			which == _h3m_screen_lobby_matchmaking || which == _h3m_screen_searching ? h3o_match_roster(players, 16) : 0, r;

		if (player_count > roster->rows && roster->rows > 0)
			player_count = roster->rows;
		if (player_count < 1)
		{
			memset(&players[0], 0, sizeof(players[0]));
			players[0].local = TRUE;
			players[0].machine = players[0].controller = NONE;
			players[0].team = which == _h3m_screen_lobby_forge ? 0 : (char)NONE;
			player_count = 1;
		}
		for (r = 0; r < player_count; r++)
		{
		drawn_count = 0;
		top = (short)(roster->point[0] + (roster->rows > r ? roster->row_top[r] : 34 * r));
		for (b2 = 0; b2 < h3m_roster.bitmap_count; b2++)
			for (q = 0; q < n; q++)
				if (!strcmp(h3m_roster.bitmaps[b2].name, names[q]) && drawn_count < (long)NUMBEROF(drawn))
					drawn[drawn_count++] = &h3m_roster.bitmaps[b2];
		qsort(drawn, (size_t)drawn_count, sizeof(drawn[0]), depth_compare);
		for (q = 0; q < drawn_count; q++)
		{
			float color[4], offset[2];
			boolean focused = strstr(drawn[q]->name, "hilite") != NULL;

			/* (the emblem's picture is this machine's player's own: a bot's row, or another machine's player's, has
			none - theirs are not made here) */
			if (!strncmp(drawn[q]->name, "player_emblem", 13) && !players[r].local)
				continue;
			widget_state(drawn[q]->animation, focused, color, offset);
			if (color[0] <= 0.0f && !h3m_phase.wait && !h3m_phase.out)
				color[0] = 1.0f;
			/* (the row's bar in the player's colour - Halo 3 tints it with the player's primary
			armour colour; this engine's profile has none: HALO_H3_PLAYER_COLOR RRGGBB, else
			Halo 3's default steel - a STAND-IN) */
			if (!strncmp(drawn[q]->name, "base_color", 10))
			{
				/* (in the Forge lobby the bar is the player's team's - red, as Xenia's (its bar 114 40 51 on the
				screen; the steel's 0x5E6A73 is drawn 129 137 147 here, so 0x531D25) -, HALO_H3_FORGE_TEAM_COLOR RRGGBB) */
				unsigned long rgb = which == _h3m_screen_lobby_forge ?
					(HALO_ENV_TICK("HALO_H3_FORGE_TEAM_COLOR") ? strtoul(HALO_ENV_TICK("HALO_H3_FORGE_TEAM_COLOR"), NULL, 16) : 0x531D25UL) : player_color();

				/* (a team game's rows in their team's colour - red as the Forge lobby's, blue Halo 3's -, another
				player's in the default steel) */
				if (which == _h3m_screen_lobby && players[r].team == 0)
					rgb = 0x531D25UL;
				else if (which == _h3m_screen_lobby && players[r].team == 1)
					rgb = 0x1F3C78UL;
				else if (which == _h3m_screen_lobby && !players[r].local)
					rgb = 0x5E6A73UL;
				int c;

				for (c = 0; c < 3; c++)
					color[1 + c] *= (float)((rgb >> (16 - 8 * c)) & 0xFF) / 255.0f;
			}
			/* (the bar: the player's nameplate, Delta's - h2_nameplate.c -, of the roster's four
			(roster_unfocused_ui's images, roster_focused_ui's sprites: plain, Seventh Column, Pro, Bungie).
			The 360's files have them; MCC's have one plain bar) */
			if (!strncmp(drawn[q]->name, "base_color", 10))
			{
				int bar = players[r].machine != NONE ? h3_nameplate_bar(h2_nameplate_level(players[r].machine, players[r].controller)) : 0;

				h3m_plate_bar = (short)bar;
				bitmap_draw(drawn[q], (float)(top + drawn[q]->bounds[0]) + offset[1], (float)(left + drawn[q]->bounds[1]) + offset[0], -1,
					focused && bar > 0 ? (short)bar : NONE, color);
				h3m_plate_bar = 0;
				continue;
			}
			/* (the rank: the sheets' first sprite - a new profile's, this engine keeps no rank) */
			bitmap_draw(drawn[q], (float)(top + drawn[q]->bounds[0]) + offset[1], (float)(left + drawn[q]->bounds[1]) + offset[0], -1,
				strstr(drawn[q]->name, "skill") || strstr(drawn[q]->name, "experience") ? 0 : NONE, color);
		}
		for (q = 0; q < h3m_roster.text_count; q++)
		{
			struct h3m_text const *t = &h3m_roster.texts[q];
			wchar_t text[32];
			short bounds[4];
			float color[4], offset[2], argb[4];
			long w;

			for (w = 0; w < n && strcmp(t->name, names[w]); w++)
				;
			if (w == n)
				continue;
			if (!strcmp(t->name, "service_tag"))
			{
				/* (Halo 3's service tag: the player's own - the appearance pane's -, service_tag_now) */
				char tag[8];

				service_tag_now(tag, sizeof(tag));
				wide_from_ascii(text, NUMBEROF(text), tag);
			}
			else if ((which == _h3m_screen_lobby || which == _h3m_screen_lobby_forge) && players[r].name[0])
			{
				memcpy(text, players[r].name, sizeof(players[r].name));
				text[15] = 0;
			}
			else
				local_profile_name(text, NUMBEROF(text));
			bounds[0] = (short)(top + t->bounds[0]);
			bounds[1] = (short)(left + t->bounds[1]);
			bounds[2] = (short)(top + t->bounds[2]);
			bounds[3] = (short)(left + t->bounds[3]);
			widget_state(t->animation, strstr(t->name, "hilite") != NULL || !strcmp(t->name, "service_tag"), color, offset);
			if (color[0] <= 0.0f && !h3m_phase.wait && !h3m_phase.out)
				color[0] = 1.0f;
			text_color(t, color, argb);
			text_draw(text, bounds, offset, argb, t->flags | FLAG(18), t->font);
		}
		}
	}
	screen_texts_draw(which, screen, focus);
}

/* ---------- private code: the camera */

static long camera_find(char const *name)
{
	long k;

	for (k = 0; k < h3m.camera_count; k++)
	{
		if (!strcmp(h3m.cameras[k].name, name))
			return k;
	}
	return NONE;
}

/* the camera at a point, moved there over ms (this engine's scripted camera's transition) */
/* the scene's field of view. Halo 3's view is 70 degrees ACROSS a 16:9 picture (43 degrees up and
down); this engine's scripted camera, given none, takes 70 degrees across a 4:3 picture and keeps
its height on a wide one - 86 degrees across: the lobbies' characters were 0.75 of the 360
capture's size. Neither the menu's script nor its camera points (0x40 each, no such field) set one.
Given here as this engine counts it (across 4:3): 2 atan(tan(35) 9/16 4/3) = 55.4 degrees.
HALO_H3_MENU_FOV=degrees (0: the engine's own, the earlier default) the lobbies' camera points'; HALO_H3_MENU_TRACK_FOV the main
menu's tracks' (0, the engine's own: see below) */
static real scene_field_of_view(boolean track)
{
	static real values[2] = { -1.0f, -1.0f };

	if (values[0] < 0.0f)
	{
		char const *lobby = getenv("HALO_H3_MENU_FOV"), *tracks = getenv("HALO_H3_MENU_TRACK_FOV");

		values[0] = (lobby && *lobby ? (real)atof(lobby) : 55.4f) * 0.01745329f;
		/* (the main menu's tracks keep the engine's view: their stills match the 360 captures' framing with it - the 360's
		frames - and are too tight at 55.4; the camera's animation may carry a view of its own, not read) */
		values[1] = (tracks && *tracks ? (real)atof(tracks) : 55.4f) * 0.01745329f;
	}
	return values[track ? 1 : 0];
}

static void camera_to(long k, unsigned long ms)
{
	real_vector3d forward, up;
	unsigned long ticks = ms * 30 / 1000;

	vectors3d_from_euler_angles3d(&forward, &up, &h3m.cameras[k].orientation);
	director_script_camera(TRUE);
	scripted_camera_set_camera_point_absolute(&h3m.cameras[k].position, &forward, &up, scene_field_of_view(FALSE), (word)(ticks > 30000 ? 30000 : ticks));
	h3m.camera_shown = (short)k;
}

/* the main menu's own camera: one of its three tracks (the script's begin_random: each in turn, in a
random order), a frame each 1/30 s, placed from the anchor flag. HALO_H3_MENU_TRACK=n: that track
alone; HALO_H3_MENU_TRACK_FRAME=f: held at that frame (stills); HALO_H3_MENU_CAMERA_DRIFT=0: held at
a third of the track */
/* (the track playing and its frame, for the scene's own animations that the script starts
with each track - the banshees': h3_menu_camera_track) */
static short h3m_track_shown = NONE;
static float h3m_track_frame;

static void track_update(unsigned long now, boolean restart)
{
	static short track = NONE, order[H3M_TRACKS], order_at = H3M_TRACKS;
	static unsigned long started;
	boolean drift = !(HALO_ENV_TICK("HALO_H3_MENU_CAMERA_DRIFT") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_CAMERA_DRIFT")));
	/* (the script's own speed: "camera_set_animation_relative_with_speed ... camera_path_mainN none
	xxxanchorxxx 0.5", then "sleep 1599" - a track's 799 frames last 53 s, and the next one
	starts with a cut: no fade in the script. Speed 1 was assumed before) */
	float speed = HALO_ENV_TICK("HALO_H3_MENU_TRACK_SPEED") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_TRACK_SPEED")) : 0.5f;
	struct h3m_track const *t;
	float frame_real, blend, place[7], anchor[4], turned[3], q[4], axis[3];
	long frame, next;
	short c;
	real_point3d position;
	real_vector3d forward, up;

	/* (a test: HALO_H3_MENU_TRACK_DUMP=1 - every track's camera, every fifth frame, logged once as the
	tracks place it: for matching the tracks against Xenia's camera) */
	{
		static boolean dumped;

		if (!dumped && HALO_ENV_TICK("HALO_H3_MENU_TRACK_DUMP"))
		{
			short k;

			dumped = TRUE;
			for (k = 0; k < H3M_TRACKS; k++)
			{
				struct h3m_track const *d = &h3m_path.tracks[k];
				long f;

				for (f = 0; d->places && f < d->frames; f += 5)
				{
					float a[4] = { 0.0f, 0.0f, sinf(0.5f * h3m_path.anchor_yaw), cosf(0.5f * h3m_path.anchor_yaw) }, at[3], qq[4], fw[3];
					static float const x_axis[3] = { 1.0f, 0.0f, 0.0f };

					quaternion_turn(a, d->places[f], at);
					quaternion_product(a, d->places[f] + 3, qq);
					quaternion_turn(qq, x_axis, fw);
					platform_log("h3 menu: track dump %d %ld %.2f %.2f %.2f %.2f %.2f", (int)k + 1, f, h3m_path.anchor.x + at[0],
						h3m_path.anchor.y + at[1], h3m_path.anchor.z + at[2], atan2f(fw[1], fw[0]) * 57.29578f, asinf(fw[2] > 1.0f ? 1.0f : fw[2] < -1.0f ? -1.0f : fw[2]) * 57.29578f);
				}
			}
		}
	}
	if (restart)
		track = NONE;
	if (track != NONE)
	{
		t = &h3m_path.tracks[track];
		if ((float)(now - started) * 0.03f * speed >= (float)(t->frames - 1) && drift && !HALO_ENV_TICK("HALO_H3_MENU_TRACK_FRAME"))
			track = NONE;
	}
	if (track == NONE)
	{
		short tries;

		for (tries = 0; tries < 2 * H3M_TRACKS && track == NONE; tries++)
		{
			if (order_at >= H3M_TRACKS)
			{
				short k;
				/* (the 360 plays its first round in order - track 1 from frame 0 as the menu's scene is first
				drawn, then 2, then 3, on two boots in Xenia (its camera read out of memory every 0.25 s; the second
				time 2 1 3) -, 15 frames a second; shuffled after. The matchmaking capture's tether wreck is track
				1's frame ~460, 31 s in) */
				static boolean first_round_done;

				for (k = 0; k < H3M_TRACKS; k++)
					order[k] = k;
				for (k = first_round_done ? H3M_TRACKS - 1 : 0; k > 0; k--)
				{
					short j = (short)(rand() % (k + 1)), swap = order[k];

					order[k] = order[j];
					order[j] = swap;
				}
				first_round_done = TRUE;
				order_at = 0;
			}
			track = order[order_at++];
			if (HALO_ENV_TICK("HALO_H3_MENU_TRACK"))
				track = (short)(atoi(HALO_ENV_TICK("HALO_H3_MENU_TRACK")) % H3M_TRACKS);
			else if (!drift)
				track = 0;
			if (!h3m_path.tracks[track].places)
				track = NONE;
		}
		if (track == NONE)
			return;
		started = now;
		platform_log("h3 menu: camera track %d (%d frames), %ld ms after the menu was shown", (int)track + 1, (int)h3m_path.tracks[track].frames,
			h3m.shown_at ? (long)(now - h3m.shown_at) : -1L);
	}
	t = &h3m_path.tracks[track];
	frame_real = (float)(now - started) * 0.03f * speed;
	if (HALO_ENV_TICK("HALO_H3_MENU_TRACK_FRAME"))
		frame_real = (float)atof(HALO_ENV_TICK("HALO_H3_MENU_TRACK_FRAME"));
	else if (!drift)
		frame_real = (float)(t->frames / 3);
	h3m_track_shown = track;
	h3m_track_frame = frame_real;
	frame = (long)frame_real;
	frame = frame < 0 ? 0 : frame > t->frames - 1 ? t->frames - 1 : frame;
	next = frame + 1 < t->frames ? frame + 1 : frame;
	blend = frame_real - (float)frame;
	blend = blend < 0.0f ? 0.0f : blend > 1.0f ? 1.0f : blend;
	{
		float dot = 0.0f, length = 0.0f;

		for (c = 0; c < 4; c++)
			dot += t->places[frame][3 + c] * t->places[next][3 + c];
		for (c = 0; c < 3; c++)
			place[c] = t->places[frame][c] + blend * (t->places[next][c] - t->places[frame][c]);
		for (c = 3; c < 7; c++)
		{
			place[c] = t->places[frame][c] + blend * ((dot < 0.0f ? -1.0f : 1.0f) * t->places[next][c] - t->places[frame][c]);
			length += place[c] * place[c];
		}
		length = length > 0.0f ? 1.0f / sqrtf(length) : 1.0f;
		for (c = 3; c < 7; c++)
			place[c] *= length;
	}
	/* (the anchor's facing: its yaw about z) */
	anchor[0] = anchor[1] = 0.0f;
	{
		float yaw = h3m_path.anchor_yaw + (HALO_ENV_TICK("HALO_H3_MENU_TRACK_YAW") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_TRACK_YAW")) * 0.0174533f : 0.0f);

		anchor[2] = sinf(0.5f * yaw);
		anchor[3] = cosf(0.5f * yaw);
	}
	quaternion_turn(anchor, place, turned);
	position.x = h3m_path.anchor.x + turned[0];
	position.y = h3m_path.anchor.y + turned[1];
	position.z = h3m_path.anchor.z + turned[2];
	quaternion_product(anchor, place + 3, q);
	{
		/* (the camera node looks along its own x, z up - as this engine's nodes; tests:
		HALO_H3_MENU_TRACK_AXIS=1 -x, 2 +y, 3 -y, 4 -z (up x), 5 +z (up x)) */
		int which = HALO_ENV_TICK("HALO_H3_MENU_TRACK_AXIS") ? atoi(HALO_ENV_TICK("HALO_H3_MENU_TRACK_AXIS")) : 0;
		static float const forwards[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } };
		static float const ups[6][3] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 1, 0, 0 }, { 1, 0, 0 } };

		which = which < 0 || which > 5 ? 0 : which;
		memcpy(axis, forwards[which], sizeof(axis));
		quaternion_turn(q, axis, turned);
		forward.i = turned[0], forward.j = turned[1], forward.k = turned[2];
		memcpy(axis, ups[which], sizeof(axis));
		quaternion_turn(q, axis, turned);
		up.i = turned[0], up.j = turned[1], up.k = turned[2];
	}
	/* (tests: HALO_H3_MENU_TRACK_AT="x y z yaw pitch" - the tracks' camera held there, degrees: the scene seen from outside) */
	if (HALO_ENV_TICK("HALO_H3_MENU_TRACK_AT"))
	{
		float at[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };

		sscanf(HALO_ENV_TICK("HALO_H3_MENU_TRACK_AT"), "%f %f %f %f %f", &at[0], &at[1], &at[2], &at[3], &at[4]);
		position.x = at[0], position.y = at[1], position.z = at[2];
		at[3] *= 0.0174533f, at[4] *= 0.0174533f;
		forward.i = cosf(at[4]) * cosf(at[3]), forward.j = cosf(at[4]) * sinf(at[3]), forward.k = sinf(at[4]);
		up.i = -sinf(at[4]) * cosf(at[3]), up.j = -sinf(at[4]) * sinf(at[3]), up.k = cosf(at[4]);
	}
	director_script_camera(TRUE);
	scripted_camera_set_camera_point_absolute(&position, &forward, &up, scene_field_of_view(TRUE), 0);
	h3m.camera_shown = NONE;
	{
		static unsigned long logged;

		if (HALO_ENV_TICK("HALO_H3_MENU_LOG") && (long)(now - logged) > 5000)
		{
			logged = now;
			platform_log("h3 menu: track %d frame %ld: camera %.1f %.1f %.1f forward %.2f %.2f %.2f up %.2f %.2f %.2f", (int)track + 1, frame,
				position.x, position.y, position.z, forward.i, forward.j, forward.k, up.i, up.j, up.k);
		}
	}
}

/* the scene's camera. The main menu (and what opens over it without a place of its own): its
tracks (track_update). A lobby (set: h3m_main_cameras' row - the script's "campaign camera",
"custom camera", "editor camera", "theater camera"): cut to its "_in" point and fly to its own in
H3M_CAMERA_IN_MS, then drift through its path points (_02, _03, _04, back to its own) one each
H3M_CAMERA_LEG_MS - the names are the scene's, the timing is not read from the script (a
STAND-IN). HALO_H3_MENU_CAMERA_DRIFT=0: the point alone, held */
static void camera_update(short set, unsigned long now)
{
	static short shown_item = NONE;
	static short leg;
	static unsigned long leg_end;
	boolean drift = !(HALO_ENV_TICK("HALO_H3_MENU_CAMERA_DRIFT") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_CAMERA_DRIFT")));
	short current = set;
	char name[40];
	long k;

	/* (tests: HALO_H3_MENU_CAMERA=name - that camera point, held, whatever is focused) */
	if (HALO_ENV_TICK("HALO_H3_MENU_CAMERA") && (k = camera_find(HALO_ENV_TICK("HALO_H3_MENU_CAMERA"))) != NONE)
	{
		if (h3m.camera_shown != k)
			camera_to(k, 0);
		return;
	}
	if (current == NONE && h3m_path.anchored && !(HALO_ENV_TICK("HALO_H3_MENU_TRACKS") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_TRACKS"))))
	{
		track_update(now, shown_item != NONE - 1);
		shown_item = NONE - 1;
		return;
	}
	h3m_track_shown = NONE;
	if (current == NONE)
		current = 0;
	if (current < 0 || current >= (short)NUMBEROF(h3m_main_cameras))
		return;
	if (h3m.camera_shown == NONE)
		shown_item = NONE;
	if (current != shown_item)
	{
		long in = drift ? camera_find(h3m_main_cameras[current][1]) : NONE, own = camera_find(h3m_main_cameras[current][0]);

		if (own == NONE)
			return;
		shown_item = current;
		if (in != NONE)
		{
			camera_to(in, 0);
			camera_to(own, H3M_CAMERA_IN_MS);
		}
		else
			camera_to(own, 0);
		leg = 0;
		leg_end = now + (in != NONE ? H3M_CAMERA_FIRST_LEG_MS : H3M_CAMERA_LEG_MS);
		platform_log("h3 menu: camera %s at %.2f %.2f %.2f", h3m_main_cameras[current][0], h3m.cameras[own].position.x,
			h3m.cameras[own].position.y, h3m.cameras[own].position.z);
		return;
	}
	if (!drift || (long)(now - leg_end) < 0)
		return;
	/* (the next leg: path 02, 03, 04, then the item's own point again) */
	leg = (short)(leg % 4 + 1);
	if (leg < 4)
	{
		snprintf(name, sizeof(name), "%s_%02d", h3m_main_cameras[current][2], leg + 1);
		k = camera_find(name);
	}
	else
		k = camera_find(h3m_main_cameras[current][0]);
	if (k != NONE)
		camera_to(k, H3M_CAMERA_LEG_FLIGHT_MS);
	leg_end = now + H3M_CAMERA_LEG_MS;
}

/* the scene the screens open show: NONE the main menu's, else the lobby's camera set (the main
menu's rows' order: campaign, matchmaking, custom games, forge, theater) */
static short scene_of_stack(void)
{
	short k, scene = NONE;

	/* (a screen is leaving: its scene till the curtain is drawn) */
	if (h3m.leaving != NONE && !h3m.leaving_over && animations_on() && (long)(ui_now() - h3m.leaving_at) < H3M_SCENE_SWAP_MS)
		return h3m.leaving_scene;
	for (k = 0; k < h3m.depth; k++)
	{
		switch (h3m.stack[k])
		{
		case _h3m_screen_difficulty: case _h3m_screen_level: case _h3m_screen_lobby_campaign: scene = _h3m_main_campaign; break;
		case _h3m_screen_lobby: scene = _h3m_main_custom_games; break;
		case _h3m_screen_lobby_forge: scene = _h3m_main_forge; break;
		case _h3m_screen_lobby_matchmaking: case _h3m_screen_searching: scene = _h3m_main_matchmaking; break;
		case _h3m_screen_lobby_theater: scene = _h3m_main_theater; break;
		}
	}
	return scene;
}

/* ---------- private code: the sounds (the main menu level's kit sounds h3_sound.c gives Halo 3's
cursor_vertical, a_button and b_button: its h3_menu_sound_rows) */

static void sound_play(char const *name)
{
	long tag = tag_loaded(SOUND_DEFINITION_TAG, name);
	static int logged;

	if (tag != NONE)
		scripted_sound_new(tag, NONE, 1.0f);
	else if (logged++ < 8)
		platform_log("h3 menu: %s not in the level (no sound)", name);
}

/* (a sound played again and again: its in once - "" none -, then its loop each time it ends) */
struct h3m_loop
{
	char const *name, *in, *loop;
	float gain;
	unsigned long next;
	int state;               /* -1 not started, 0 in playing, 1 loop playing, 2 none */
};

static void loop_update(struct h3m_loop *l, unsigned long now)
{
	float seconds;
	long tag;

	if (l->state == -1)
	{
		l->state = 0;
		seconds = l->in ? h3_sound_stand_in_seconds(l->in) : 0.0f;
		tag = l->in ? tag_loaded(SOUND_DEFINITION_TAG, l->in) : NONE;
		if (seconds <= 0.0f || tag == NONE)
		{
			/* (no in: the loop at once) */
			l->next = now;
			if (l->in)
				platform_log("h3 menu: %s: no in (%.1f s)", l->name, seconds);
		}
		else
		{
			scripted_sound_new(tag, NONE, l->gain);
			l->next = now + (unsigned long)(seconds * 1000.0f);
			platform_log("h3 menu: %s: in, %.1f s", l->name, seconds);
			return;
		}
	}
	if (l->state == 2 || (long)(now - l->next) < 0)
		return;
	seconds = h3_sound_stand_in_seconds(l->loop);
	tag = tag_loaded(SOUND_DEFINITION_TAG, l->loop);
	if (seconds < 1.0f || tag == NONE)
	{
		platform_log("h3 menu: %s: no loop (%.1f s)", l->name, seconds);
		l->state = 2;
		return;
	}
	scripted_sound_new(tag, NONE, l->gain);
	if (l->state == 0)
		platform_log("h3 menu: %s: loop, %.1f s", l->name, seconds);
	l->state = 1;
	l->next += (unsigned long)(seconds * 1000.0f);
	/* (fell behind - a long stall: from now) */
	if ((long)(now - l->next) > 0)
		l->next = now + (unsigned long)(seconds * 1000.0f);
}

/* The front end's music and the scene's air. The music runs on through every screen - the
main menu, the lobbies, the settings: one track, never restarted by a screen - and starts
anew (its in again) only when the menu's level is loaded again, after a game: its sounds
stopped with the level, and before the loop was waited for, silent, till its old end.
The air: the menu level's own ambience (sound\levels\main_menu\voi_exterior: wind and the
far battle), looped under the music at HALO_H3_MENU_AMBIENCE (0.5; 0 none) - a STAND-IN for
the level's background sound, whose palette this port does not play.
HALO_H3_MENU_MUSIC=0: no music */
static void music_update(unsigned long now)
{
	static struct h3m_loop music = { "music", H3_MENU_MUSIC_IN, H3_MENU_MUSIC_LOOP, 1.0f, 0, -1 };
	static struct h3m_loop air = { "ambience", NULL, H3_MENU_SOUND_AMBIENCE, 0.5f, 0, -1 };
	static unsigned long generation;
	static boolean started;

	if (!started || generation != h3m.generation)
	{
		started = TRUE;
		generation = h3m.generation;
		music.state = HALO_ENV_TICK("HALO_H3_MENU_MUSIC") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_MUSIC")) ? 2 : -1;
		air.gain = HALO_ENV_TICK("HALO_H3_MENU_AMBIENCE") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_AMBIENCE")) : 0.5f;
		air.state = air.gain > 0.0f ? -1 : 2;
	}
	loop_update(&music, now);
	loop_update(&air, now);
}

/* the attract video: after five minutes on the main menu with nothing pressed, the 360 plays one of the
disc's attract films (bink\\attract_N_60.bik, the three in turn; a press stops it) and the menu comes back - measured on
Xenia: the film began between 302 and 315 s. Played by this engine's Bink path (FFmpeg); while it plays the front end
waits. HALO_H3_MENU_ATTRACT_SECONDS: the wait (0: none) */
static unsigned long h3m_idle_since;

static short test_press(void);
static boolean pressed(short input, unsigned long now);

static boolean attract_update(unsigned long now, short screen)
{
	static short next;
	static unsigned long shown;
	float seconds = HALO_ENV_TICK("HALO_H3_MENU_ATTRACT_SECONDS") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_ATTRACT_SECONDS")) : 300.0f;

	if (bink_playback_active())
	{
		short input;
		boolean stop = test_press() != NONE;

		/* (any of the menu's buttons or keys stops the film, and is spent on that: the film's own check takes the
		controller's face buttons alone, so a d-pad's press, Start or a key went nowhere while it played) */
		for (input = 0; input < NUMBER_OF_H3M_INPUTS; input++)
			stop |= pressed(input, now);
		if (stop)
			bink_playback_stop();
		h3m_idle_since = now;
		return bink_playback_active();
	}
	bink_playback_crop_aspect = 0.0f;
	/* (the front end shown anew - after a game -: the wait begins again; the time before the game is not the menu's) */
	if (shown != h3m.shown_at)
	{
		shown = h3m.shown_at;
		h3m_idle_since = now;
	}
	if (screen != _h3m_screen_main || h3m.depth != 1 || seconds <= 0.0f || !h3m_idle_since)
	{
		h3m_idle_since = now;
		return FALSE;
	}
	if ((long)(now - h3m_idle_since) > (long)(seconds * 1000.0f))
	{
		char path[512], host[512], *real;

		/* (the disc's bink folder beside its maps: the maps folder's own place - a link to the disc's maps resolved -, up one) */
		platform_translate_path(h3_maps_directory_of("mainmenu"), host, sizeof(host));
		real = realpath(host, NULL);
		snprintf(path, sizeof(path), "%s/../bink/attract_%d_60.bik", real ? real : host, next + 1);
		free(real);
		platform_log("h3 menu: attract video %s", path);
		next = (short)((next + 1) % 3);
		h3m_idle_since = now;
		bink_playback_crop_aspect = 16.0f / 9.0f;
		bink_playback_start(path, FLAG(_bink_playback_button_click_stops_movie_bit) | FLAG(_bink_playback_prevent_events_to_ui_bit) |
			FLAG(_bink_playback_dont_render_ui_bit) | FLAG(_bink_playback_full_screen_bit) |
			/* (the disc's films are 1280 x 960: the 16 MB pool - the 4 MB one halted on the frame buffer) */
			FLAG(_bink_playback_eat_up_memory_like_a_goddamn_beaver_bit));
		return bink_playback_active();
	}
	return FALSE;
}

/* ---------- private code: the controller */

static short test_press(void)
{
	char const *script = getenv("HALO_TEST_H3_MENU"), *step_setting = getenv("HALO_TEST_H3_MENU_STEP_MS");
	static long done;
	static unsigned long shown;
	static long segment = -1;
	static unsigned long held_shown;
	static long held_ms;
	long due, k, step;
	char const *p;

	if (!script || !script[0] || !h3m.shown_at)
		return NONE;
	/* (";" parts: the first played as the front end is first shown, the next each time it is shown again - after a
	game of its lobby's -, each from that show's fourth second) */
	if (h3m.shown_at != shown)
	{
		shown = h3m.shown_at;
		segment++;
		done = 0;
	}
	for (p = script, k = 0; *p && k < segment; p++)
	{
		if (*p == ';')
			k++;
	}
	script = p;
	step = step_setting && atol(step_setting) > 100 ? atol(step_setting) : 1500;
	if (h3m.shown_at != held_shown)
		held_shown = h3m.shown_at, held_ms = 0;
	due = ((long)(system_milliseconds() - h3m.shown_at) - 4000 - held_ms) / step;
	if (due < done)
		return NONE;
	for (p = script, k = 0; *p && *p != ';' && k < done; p++)
	{
		if (*p == ',')
			k++;
	}
	if (!*p || *p == ';')
		return NONE;
	/* ("h": held there until another machine's player is in the lobby - on SYSTEM LINK GAMES, until a game is listed -,
	the presses after it as far apart as before) */
	if (*p == 'h')
	{
		struct h3_net_player players[16];
		long count = h3_net_players(players, 16), j, others = 0;

		for (j = 0; j < count; j++)
			others += !players[j].local && !players[j].bot;
		if (h3m.depth > 0 && h3m.stack[h3m.depth - 1] == _h3m_screen_browser)
			others = h3o.listed_count;
		if (!others)
		{
			held_ms = (long)(system_milliseconds() - h3m.shown_at) - 4000 - done * step;
			return NONE;
		}
	}
	done++;
	platform_log("h3 menu: test press %c", *p);
	switch (*p)
	{
	case 'u': return _h3m_up;
	case 'd': return _h3m_down;
	case 'a': return _h3m_accept;
	case 'b': return _h3m_back;
	case 's': return _h3m_start;
	case 'l': return _h3m_left;
	case 'r': return _h3m_right;
	case 'x': return _h3m_x;
	case 'c': return _h3m_change_teams;
	case 'y': return _h3m_y;
	}
	return NONE;
}

/* the stick pushed one way (sign: -1 left or down, 1 right or up; the
axis's value): past H3M_STICK_PUSH, and held until it is back under
H3M_STICK_LET_GO */
static boolean stick_toward(short input, short value, int sign)
{
	static boolean pushed[NUMBER_OF_H3M_INPUTS];
	long along = sign * (long)value;

	pushed[input] = along > H3M_STICK_PUSH || (pushed[input] && along > H3M_STICK_LET_GO);
	return pushed[input];
}

static boolean input_down(short input)
{
	/* (the letters held while the keyboard is the menus' pad: xinput_sdl.c - its X is none of the pad's buttons, E is
	the pad's X, Q its left bumper) */
	unsigned long halo_keyboard_menu_letters(void);
	struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
	static int scripted_player = -1;

	/* (tests: HALO_TEST_INPUT=bot:<seed>'s scripted pad plays the games the menus start - it walks, turns and fires -,
	never the menus themselves, which HALO_TEST_H3_MENU's presses and the keyboard drive) */
	if (scripted_player < 0)
		scripted_player = getenv("HALO_TEST_INPUT") && !strncmp(getenv("HALO_TEST_INPUT"), "bot", 3);
	if (scripted_player)
		pad = NULL;

	switch (input)
	{
	case _h3m_up:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].y, 1) | (pad->buttons[_gamepad_binary_button_dpad_up] != 0))) ||
			input_key_is_down(_key_up_arrow);
	case _h3m_down:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].y, -1) | (pad->buttons[_gamepad_binary_button_dpad_down] != 0))) ||
			input_key_is_down(_key_down_arrow);
	case _h3m_left:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].x, -1) | (pad->buttons[_gamepad_binary_button_dpad_left] != 0))) ||
			input_key_is_down(_key_left_arrow);
	case _h3m_right:
		return (pad && (stick_toward(input, pad->sticks[_gamepad_stick_left].x, 1) | (pad->buttons[_gamepad_binary_button_dpad_right] != 0))) ||
			input_key_is_down(_key_right_arrow);
	case _h3m_accept:
		/* (a password or an address being typed: Enter is the pad's Start there, given only once Enter has been let go
		of since the line opened - xinput_sdl.c typing_gamepad -, so the Enter that opened the line, still held,
		doesn't try it when the key repeats) */
		if (h3o.password.on || h3o.address.on)
			return pad && (pad->buttons[_gamepad_analog_button_a] || pad->buttons[_gamepad_binary_button_start]);
		return (pad && pad->buttons[_gamepad_analog_button_a]) || input_key_is_down(_key_return);
	case _h3m_start:
		return (pad && pad->buttons[_gamepad_binary_button_start]) || input_key_is_down(_key_tab);
	case _h3m_back:
		return (pad && (pad->buttons[_gamepad_analog_button_b] || pad->buttons[_gamepad_binary_button_back])) || input_key_is_down(_key_escape);
	/* (X: the 360's X - Edit Game Options; LB and RB: Change Teams - the pad's, or X and Q on the keyboard; E too,
	the menus' key for X everywhere else and the one "[E] Edit Game Options" names) */
	case _h3m_x:
		return (pad && pad->buttons[_gamepad_analog_button_x]) || input_key_is_down(_key_x) || input_key_is_down(_key_e) ||
			(halo_keyboard_menu_letters() & (1UL << ('x' - 'a')));
	case _h3m_change_teams:
		return (pad && (pad->buttons[_gamepad_analog_button_black] || pad->buttons[_gamepad_analog_button_white])) || input_key_is_down(_key_q);
	case _h3m_y:
		return (pad && pad->buttons[_gamepad_analog_button_y]) || input_key_is_down(_key_y);
	}
	return FALSE;
}

static boolean pressed(short input, unsigned long now)
{
	boolean down = input_down(input), result = FALSE;

#if H3M_CONTROLS_PAGE
	/* (this engine's controls page over the menu takes the presses, and those held as it closes) */
	if (menu_controls_up())
	{
		h3m.held[input] = TRUE;
		return FALSE;
	}
#endif
	if (down && !h3m.held[input])
	{
		result = TRUE;
		h3m.next_repeat[input] = now + H3M_REPEAT_FIRST_MS;
	}
	else if (down && (input == _h3m_up || input == _h3m_down || input == _h3m_left || input == _h3m_right) &&
		(long)(now - h3m.next_repeat[input]) >= 0)
	{
		result = TRUE;
		h3m.next_repeat[input] = now + H3M_REPEAT_MS;
	}
	h3m.held[input] = down;
	return result;
}

static short scene_of_stack(void);

/* (the custom games lobby and the Forge lobby keep a map each - a new profile's The Pit and Construct, as
Xenia shows them: h3m.map is the shown lobby's, the other's kept here, swapped as Forge's lobby is opened or left for the
custom games') */
static boolean h3m_map_forge;

static void lobby_map_for(short screen)
{
	boolean forge = screen == _h3m_screen_lobby_forge;
	short k, t;

	/* (a lobby's map is a listed one: the list, made here if not yet, moves it when it is not) */
	if (screen == _h3m_screen_lobby || forge)
		map_rows();
	if ((screen != _h3m_screen_lobby && !forge) || forge == h3m_map_forge)
		return;
	if (h3m_map_other < 0)
	{
		h3m_map_other = 0;
		for (k = 0; k < (short)NUMBEROF(h3m_maps); k++)
			if (!strcmp(h3m_maps[k], "construct"))
				h3m_map_other = k;
		/* (a listed one, where Construct is not) */
		if (!map_installed(h3m_map_other) && map_rows() > 0)
			h3m_map_other = map_order[0];
	}
	t = h3m.map;
	h3m.map = h3m_map_other;
	h3m_map_other = t;
	h3m_map_forge = forge;
}

static void screen_open(short screen, short focus)
{
	unsigned long now = ui_now();

	lobby_map_for(screen);
	/* (SELECT FILM: the films listed again, its categories focused) */
	if (screen == _h3m_screen_selection_film)
	{
		h3mf_list();
		h3mf.sub = NONE;
	}

	if (h3m.depth < (short)NUMBEROF(h3m.stack))
	{
		/* (the screen it covers leaves, unless this one is drawn over it) */
		if (!H3M_IS_OVERLAY(screen))
		{
			h3m.leaving_scene = h3m.leaving != NONE && !h3m.leaving_over ? h3m.leaving_scene : scene_of_stack();
			h3m.leaving = h3m.stack[h3m.depth - 1];
			h3m.leaving_focus = h3m.focus[h3m.depth - 1];
			h3m.leaving_shown = h3m.at[h3m.depth - 1];
			h3m.leaving_at = now;
			h3m.leaving_back = FALSE;
			h3m.leaving_over = FALSE;
		}
		h3m.stack[h3m.depth] = screen;
		h3m.focus[h3m.depth] = focus;
		h3m.at[h3m.depth] = now;
		h3m.revealed[h3m.depth] = FALSE;
		h3m.depth++;
		h3m.screen_at = now;
		h3m.focus_at = 0;
	}
}

/* the screen on top closed: it leaves backwards; the one under it is shown again (it stood all
along under an overlay) */
static void screen_close(void)
{
	unsigned long now = ui_now();
	short screen;

	if (h3m.depth < 2)
		return;
	screen = h3m.stack[h3m.depth - 1];
	h3m.leaving_scene = h3m.leaving != NONE && !h3m.leaving_over ? h3m.leaving_scene : scene_of_stack();
	h3m.leaving = screen;
	h3m.leaving_focus = h3m.focus[h3m.depth - 1];
	h3m.leaving_shown = h3m.at[h3m.depth - 1];
	h3m.leaving_at = now;
	h3m.leaving_back = TRUE;
	h3m.leaving_over = H3M_IS_OVERLAY(screen);
	h3m.depth--;
	if (!h3m.leaving_over)
	{
		h3m.at[h3m.depth - 1] = now;
		h3m.revealed[h3m.depth - 1] = TRUE;
	}
	h3m.screen_at = now;
	h3m.focus_at = 0;
}

/* a setting changed and kept: saved with the profile; the controls set in this engine's profile,
the look given to the lobby's characters, the emblem's picture made again */
static void profile_changed(short slot, boolean changed)
{
	if (!changed)
		return;
	game_settings_apply();
	if (slot == _h3m_slot_appearance || slot >= _h3m_slot_model)
		h3p.appearance_chosen = TRUE;
	profile_save();
	if (slot == _h3m_slot_controls)
		profile_controls_apply();
	if (slot >= _h3m_slot_model)
	{
		appearance_apply();
		if (slot != _h3m_slot_model)
			textures_reload();
	}
}

/* (FALSE: nothing to accept there - the error's sound) */

/* (a lobby's SWITCH LOBBY - the list of lobbies over it, its own lobby focused - and NETWORK - SELECT NETWORK
MODE, Local focused) */
static void lobby_row_open(boolean switching, short lobby)
{
	if (switching)
	{
		short row;

		/* (its own lobby's row focused) */
		for (row = 0; row < h3m_lobbies_shown_count - 1 && h3m_lobbies_shown[row] != lobby; row++)
			;
		screen_open(_h3m_screen_switch_lobby, row);
	}
	else
		screen_open(_h3m_screen_network, lobby == _h3m_main_matchmaking ? 0 : H3M_NETWORK_LOCAL);
}

/* (the lobby chosen in SWITCH LOBBY in the place of the one under the list - the party taken there, as the 360 does;
the same lobby: the list closed) */
static void lobby_switch(short lobby)
{
	static short const screens[] = { _h3m_screen_lobby_campaign, _h3m_screen_lobby_matchmaking, _h3m_screen_lobby, _h3m_screen_lobby_forge,
		_h3m_screen_lobby_theater };
	static short const focuses[] = { _h3m_lobby_start, 3, _h3m_lobby_start, _h3m_side_start, _h3m_side_start };
	short k;

	if (lobby < 0 || lobby >= (short)NUMBEROF(screens) || h3m.depth < 3)
	{
		screen_close();
		return;
	}
	/* (the list goes; the lobby under it leaves as a screen does when another is opened over it) */
	h3m.depth--;
	/* (the custom games lobby left for another: its game let go) */
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_lobby && screens[lobby] != _h3m_screen_lobby)
	{
		h3_net_leave("another lobby chosen");
		h3o.network = H3_NET_LOCAL;
		h3o.live = FALSE;
	}
	if (h3m.stack[h3m.depth - 1] == screens[lobby])
	{
		h3m.screen_at = ui_now();
		return;
	}
	/* (the Theater's: its films listed, on FILM till one that plays is chosen) */
	if (screens[lobby] == _h3m_screen_lobby_theater)
		h3mf_list();
	screen_open(screens[lobby], screens[lobby] == _h3m_screen_lobby_theater ? h3mf_lobby_focus() : focuses[lobby]);
	/* (the old lobby out of the stack: the new one in its place over the main menu) */
	if (h3m.depth >= 3)
	{
		k = (short)(h3m.depth - 2);
		h3m.stack[k] = h3m.stack[k + 1];
		h3m.focus[k] = h3m.focus[k + 1];
		h3m.at[k] = h3m.at[k + 1];
		h3m.revealed[k] = h3m.revealed[k + 1];
		h3m.depth--;
	}
	platform_log("h3 menu: switch lobby: %s", h3m_switch_lobbies[lobby][0]);
}

/* ---- the custom games lobby's network (h3_menu_net.inc, h3_net.c) */

/* START FORGE with bots: the Forge game of the map asked for, the map loaded by the split screen game hosted for it,
started once this machine's player and the bots are in (h3o_update) */
static boolean h3o_forge_hosted(char const *level)
{
	char why[160];
	short map_index = h3m_forge_map_index(level);
	struct h3_net_game game;

	if (map_index == NONE)
		return FALSE;
	if (!config_boolean("game.forge") && config_set("game.forge", "true"))
		platform_log("h3 menu: forge: Forge turned on for this run (game.forge)");
	/* (the lobby's layout: the hosted game's, for this run) */
	if (h3m_forge_layout_of(level) || h3m_forge_layout.map[0])
		config_set("game.forge_hosted_layout", h3m_forge_layout_of(level) ? h3m_forge_layout_of(level) : "");
	memset(&game, 0, sizeof(game));
	snprintf(game.map, sizeof(game.map), "%s", level);
	snprintf(game.variant, sizeof(game.variant), "forge");
	if (h3_net_mode() != H3_NET_NONE)
		h3_net_leave("START FORGE with bots");
	why[0] = 0;
	/* (the game hosted first: a Forge game asked for and no game hosted for it would load the next LOCAL custom
	game of that map as Forge) */
	if (!h3_net_host(H3_NET_LOCAL, &game))
		return FALSE;
	if (!forge_game_request_hosted(map_index, why, sizeof(why)))
	{
		platform_log("h3 menu: forge: %s with bots: %s", level, why[0] ? why : "not Forge's");
		h3_net_leave("not a Forge map");
		return FALSE;
	}
	h3_net_lobby_forge(TRUE);
	h3o.start_pending = TRUE;
	h3o.start_asked = system_milliseconds();
	platform_log("h3 menu: forge: %s with %ld bots: a split screen game hosted", level, mpbots_wanted_count());
	return TRUE;
}


/* START GAME: the hosted lobby's start; LOCAL not hosted yet - the split screen game hosted now, its start asked for once
this machine's player and the bots are in (h3o_update) */
static boolean h3o_lobby_start(void)
{
	struct h3_net_game game;

	h3o_defaults();
	if (h3_net_mode() == H3_NET_JOINED)
	{
		platform_log("h3 menu: start game: the party leader starts the game");
		return FALSE;
	}
	h3o_game(&game);
	/* (OPTIONS' LAYOUT: the saved Forge layout a game hosted for others is played on, for this run; the row never
	touched leaves the setting as it is) */
	if (h3m_forge_layout_of(game.map) || h3m_forge_layout.map[0])
		config_set("game.forge_game_layout", h3m_forge_layout_of(game.map) ? h3m_forge_layout_of(game.map) : "");
	if (h3_net_is_host())
	{
		h3_net_set_game(&game);
		return h3_net_start();
	}
	if (!h3_net_host(h3o.network == H3_NET_SYSTEM_LINK ? H3_NET_SYSTEM_LINK : H3_NET_LOCAL, &game))
		return FALSE;
	h3o.start_pending = TRUE;
	h3o.start_asked = system_milliseconds();
	platform_log("h3 menu: custom game: %s on %s (%s): hosted, starting once the players are in", game.variant, game.map,
		h3o.network == H3_NET_SYSTEM_LINK ? "system link" : "local");
	return TRUE;
}

/* XBOX LIVE's FIND GAME...: XBOX LIVE GAMES, the game list's games (SELECT NETWORK MODE under it) */
static void h3o_live_list_open(void)
{
	h3o.sub = NONE;
	h3o.live_list = TRUE;
	h3o.direct_list = FALSE;
	h3o.live_gone_said = FALSE;
	h3o.online_at = 0;
	h3o.live_note[0] = 0;
	h3o.live_note_row = NONE;
	h3o.live_join_asked = 0;
	h3o_browser_fill();
	platform_log("h3 menu: network: Xbox LIVE: the game list's games (%ld)", h3o.listed_count);
	screen_open(_h3m_screen_browser, 0);
}

/* XBOX LIVE's DIRECT IP...: the address row and the addresses kept, on the games' screen */
static void h3o_direct_open(void)
{
	h3o.sub = NONE;
	h3o.live_list = FALSE;
	h3o.direct_list = TRUE;
	h3o.live_gone_said = FALSE;
	h3_net_password_close(&h3o.address);
	h3o_browser_fill();
	platform_log("h3 menu: network: Xbox LIVE: DIRECT IP (%ld addresses kept)", h3o.listed_count - 1);
	screen_open(_h3m_screen_browser, 0);
}

/* SELECT NETWORK MODE's A: XBOX LIVE and SYSTEM LINK into their columns (HOST GAME, FIND GAME...; XBOX LIVE's DIRECT
IP... too), LOCAL; Xbox LIVE and System Link from the custom games lobby alone */
static boolean h3o_network_accept(short focus)
{
	short under = h3m.depth >= 2 ? h3m.stack[h3m.depth - 2] : NONE;
	struct h3_net_game game;

	h3o_defaults();
	/* (the matchmaking lobby's: Xbox LIVE is matchmaking's network - Delta's -, chosen; Local and System Link have
	no matchmaking) */
	if (under == _h3m_screen_lobby_matchmaking)
	{
		if (focus != 0)
		{
			platform_log("h3 menu: network: matchmaking is played on Xbox LIVE");
			return FALSE;
		}
		screen_close();
		return TRUE;
	}
	if (focus == 0)
	{
		if (!h3o_live_offered())
		{
			platform_log("h3 menu: network: Xbox LIVE is offered in the custom games lobby");
			return FALSE;
		}
		/* (into its column: HOST GAME, FIND GAME..., DIRECT IP...) */
		if (h3o.sub == NONE)
		{
			h3o.sub = 0;
			return TRUE;
		}
		if (h3o.sub == 0)
		{
			/* (HOST GAME: the lobby hosted for the internet and announced on the game list) */
			h3o.sub = NONE;
			h3o_game(&game);
			if (!h3_net_hosting_listed() && !h3_net_host(H3_NET_LISTED, &game))
				return FALSE;
			h3o.network = H3_NET_SYSTEM_LINK;
			h3o.live = FALSE;
			platform_log("h3 menu: network: Xbox LIVE, HOST GAME");
			screen_close();
			return TRUE;
		}
		if (h3o.sub == 2)
		{
			h3o.sub = NONE;
			h3o_direct_open();
			return TRUE;
		}
		h3o_live_list_open();
		return TRUE;
	}
	if (focus == H3M_NETWORK_LOCAL)
	{
		if (h3_net_mode() != H3_NET_NONE)
			h3_net_leave("LOCAL chosen");
		h3o.network = H3_NET_LOCAL;
		h3o.live = FALSE;
		h3o.sub = NONE;
		platform_log("h3 menu: network: Local");
		screen_close();
		return TRUE;
	}
	/* (and in the campaign lobby: its mission hosted as network co-op, h3_coop.c) */
	if (under != _h3m_screen_lobby && under != _h3m_screen_lobby_campaign)
	{
		platform_log("h3 menu: network: System Link is offered in the custom games and campaign lobbies");
		return FALSE;
	}
	if (h3o.sub == NONE)
	{
		h3o.sub = 0;
		return TRUE;
	}
	if (h3o.sub == 0)
	{
		h3o.sub = NONE;
		if (under == _h3m_screen_lobby_campaign)
			h3o_campaign_game(&game);
		else
			h3o_game(&game);
		if (h3_net_mode() == H3_NET_SYSTEM_LINK && !h3_net_hosting_listed())
		{
			screen_close();
			return TRUE;
		}
		if (!h3_net_host(H3_NET_SYSTEM_LINK, &game))
			return FALSE;
		h3o.network = H3_NET_SYSTEM_LINK;
		h3o.live = FALSE;
		platform_log("h3 menu: network: System Link, HOST GAME");
		screen_close();
		return TRUE;
	}
	h3o.sub = NONE;
	h3o.live_list = h3o.direct_list = FALSE;
	h3_net_search(TRUE);
	h3o_browser_fill();
	platform_log("h3 menu: network: System Link, FIND GAME...");
	screen_open(_h3m_screen_browser, 0);
	return TRUE;
}

/* SYSTEM LINK GAMES' A, Join Game: the game joined, the lobby its (SELECT NETWORK MODE closed under it) */
static boolean h3o_browser_accept(short focus)
{
	/* (DIRECT IP's: the address typed - or a kept one - looked for; the lobby opened once its host is found and the join
	has begun, as an invite's) */
	if (h3o.direct_list)
	{
		boolean begun;

		if (h3_net_address_looking())
			return FALSE;
		if (h3o.address.on)
		{
			begun = h3_net_join_address(h3o.address.text);
			h3_net_password_close(&h3o.address);
			platform_log("h3 menu: direct ip: the typed address %s", begun ? "is looked for" : "is not joined");
			return begun;
		}
		if (focus == 0)
		{
			h3_net_address_open(&h3o.address);
			return TRUE;
		}
		begun = h3_net_join_saved((short)(focus - 1));
		platform_log("h3 menu: direct ip: saved address %d %s", (int)focus, begun ? "is looked for" : "is not joined");
		return begun;
	}
	/* (XBOX LIVE GAMES': joined by its invite, the lobby opened once the join has begun) */
	if (h3o.live_list)
		return h3o_online_join(focus);
	if (focus < 0 || focus >= h3o.listed_count || !h3_net_join(focus))
		return FALSE;
	h3o.network = H3_NET_SYSTEM_LINK;
	h3o.live = FALSE;
	screen_close();
	if (h3m.depth >= 2 && h3m.stack[h3m.depth - 1] == _h3m_screen_network)
		screen_close();
	return TRUE;
}

/* an Xbox LIVE lobby's game is gone - its host left, the join refused or not reached -: XBOX LIVE GAMES again, its line
saying why (the host's refusal or this machine's own check's - full, another version, its files -, as Halo 2's join
says it). Its screen is the custom games lobby */
static void h3o_live_gone(void)
{
	char const *refusal = h3_net_join_refusal();
	char line[sizeof(h3o.live_note)];

	snprintf(line, sizeof(line), "%s", refusal[0] ? refusal : h3o.live_reached ? "The game is no longer available." :
		"That game could not be joined.");
	h3o.live = FALSE;
	h3o.network = H3_NET_LOCAL;
	h3o.start_pending = FALSE;
	platform_log("h3 menu: xbox live: the lobby's game is gone (%s)", line);
	/* (a game never reached: why, in the dialog - the host's refusal, this machine's own check's) */
	if (!h3o.live_reached)
		h3_net_refused_say(line);
	/* (a match's: the matchmaking lobby again, where the Guide's search goes on - a failed join back in the queue) */
	if (h3o.matched)
	{
		h3o.matched = FALSE;
		h3m.depth = 1;
		screen_open(_h3m_screen_lobby_matchmaking, 3);
		return;
	}
	screen_open(_h3m_screen_network, 0);
	/* (a game joined by its address: DIRECT IP again) */
	if (h3o.direct)
	{
		h3o.direct = FALSE;
		h3o_direct_open();
		return;
	}
	h3o_live_list_open();
	snprintf(h3o.live_note, sizeof(h3o.live_note), "%s", line);
	h3o.live_note_row = NONE;
	/* (the list says why: said again if the front end's level is loaded again under it, h3m_load) */
	h3o.live_gone_said = TRUE;
}

/* (each frame) LOCAL's START GAME waiting for its players; SYSTEM LINK GAMES' rows */
static void h3o_update(short screen)
{
	/* (tests: HALO_TEST_H3_COOP_HOST="<seconds>[:<mission>]": that many seconds after the menu is up, the campaign
	lobby's mission - or the one of that index - hosted on System Link as network co-op, as its NETWORK row's HOST GAME
	does, and started 30 s later, as its START GAME does) */
	{
		static unsigned long hosted_at, up_at;
		static boolean done;
		char const *test = getenv("HALO_TEST_H3_COOP_HOST");
		unsigned long now = system_milliseconds();

		if (test && test[0] && !done)
		{
			struct h3_net_game game;

			if (!up_at)
				up_at = now | 1;
			if (!hosted_at && now - up_at >= (unsigned long)(atof(test) * 1000.0))
			{
				if (strchr(test, ':'))
					h3m.mission = (short)PIN(atoi(strchr(test, ':') + 1), 0, (short)NUMBEROF(h3m_missions) - 1);
				h3o_campaign_game(&game);
				hosted_at = h3_net_host(H3_NET_SYSTEM_LINK, &game) ? now | 1 : 0;
				h3o.network = H3_NET_SYSTEM_LINK;
				platform_log("h3 menu: test: the campaign lobby's %s hosted as System Link co-op (%s)", game.map, hosted_at ? "hosted" : "not hosted");
				done = !hosted_at;
			}
			else if (hosted_at && now - hosted_at >= 30000)
			{
				h3o_campaign_game(&game);
				h3_net_set_game(&game);
				platform_log("h3 menu: test: START GAME (%s)", h3_net_start() ? "started" : "not started");
				done = TRUE;
			}
		}
	}
	h3o_online_follow(screen == _h3m_screen_browser && h3o.live_list);
	h3o_match_update(screen);
	/* (DIRECT IP: its host no longer looked for and no game joined - not found, refused before the join -: why, in the
	dialog) */
	{
		boolean looking = h3_net_address_looking();

		if (h3o.direct_looking && !looking && h3_net_mode() != H3_NET_JOINED && h3_net_address_status()[0])
			h3_net_refused_say(h3_net_address_status());
		h3o.direct_looking = looking;
	}
	/* (the list left: its reason is no longer said again) */
	if (h3o.live_gone_said && !(screen == _h3m_screen_browser && h3o.live_list))
		h3o.live_gone_said = FALSE;
	if (h3o.start_pending)
	{
		struct h3_net_player players[16];
		long count = h3_net_players(players, 16), bots = 0, k;

		for (k = 0; k < count; k++)
			bots += players[k].bot;
		if (!h3_net_is_host())
			h3o.start_pending = FALSE;
		else if ((count >= 1 && bots >= mpbots_wanted_count() && system_milliseconds() - h3o.start_asked >= 1500) ||
			system_milliseconds() - h3o.start_asked >= 6000)
		{
			h3o.start_pending = FALSE;
			platform_log("h3 menu: custom game: %ld players (%ld bots) in: started", count, bots);
			h3_net_start();
		}
	}
	/* (a joined machine's lobby shows the host's game: its map's name and picture, its game's icon - h3m.map and h3m.game
	follow the host's as it changes them) */
	if (h3_net_mode() == H3_NET_JOINED)
	{
		struct h3_net_game joined;

		if (h3_net_game_get(&joined) && joined.map[0])
		{
			char const *file = strrchr(joined.map, '\\');
			short k, game = NONE;

			for (k = 0; k < map_count(); k++)
			{
				if (!_stricmp(map_file(k), file ? file + 1 : joined.map) && h3m.map != k)
				{
					h3m.map = k;
					platform_log("h3 menu: the host's map: %s", map_file(k));
				}
			}
			game = !strcmp(joined.variant, "slayer") || !strcmp(joined.variant, "rockets") || !strcmp(joined.variant, "elimination") ? 0 :
				!strcmp(joined.variant, "ctf") || !strcmp(joined.variant, "one_flag") ? 1 : !strcmp(joined.variant, "oddball") ? 2 :
				!strcmp(joined.variant, "king") ? 3 : !strcmp(joined.variant, "bomb") ? 4 : !strcmp(joined.variant, "territories") ? 5 :
				!strcmp(joined.variant, "juggernaut") ? 6 : !strcmp(joined.variant, "infection") ? 7 : !strcmp(joined.variant, "vip") ? 8 : NONE;
			if (game != NONE && (h3m.game != game || h3o.teams[game] != joined.teams))
			{
				h3m.game = game;
				h3o.teams[game] = joined.teams;
				platform_log("h3 menu: the host's game: %s", h3o_game_label());
			}
		}
	}
	/* (an Xbox LIVE lobby's game gone - its host left, the join refused or not reached -: XBOX LIVE GAMES again, its
	line saying so, as the basic front end's ONLINE GAMES) */
	if (h3o.live && h3_net_mode() == H3_NET_JOINED)
	{
		struct h3_net_game joined;

		if (!h3o.live_reached && h3_net_game_get(&joined) && joined.map[0])
			h3o.live_reached = TRUE;
	}
	if (h3o.live && screen == _h3m_screen_lobby && !h3_net_lobby_kept(NULL))
	{
		h3o_live_gone();
		return;
	}
	/* (XBOX LIVE GAMES' join asked for and not begun - internet play off, the invite cut short -: said) */
	if (screen == _h3m_screen_browser && h3o.live_list && h3o.live_join_asked && system_milliseconds() - h3o.live_join_asked > 4000)
	{
		h3o.live_join_asked = 0;
		if (h3_net_mode() != H3_NET_JOINED)
		{
			snprintf(h3o.live_note, sizeof(h3o.live_note), "That game could not be joined.");
			platform_log("h3 menu: xbox live: the join did not begin");
		}
	}
	if (screen == _h3m_screen_browser)
	{
		h3o_browser_fill();
		if (h3m.focus[h3m.depth - 1] >= h3o.listed_count)
			h3m.focus[h3m.depth - 1] = (short)(h3o.listed_count > 0 ? h3o.listed_count - 1 : 0);
	}
}

/* the emblem icon's second colour on or off ("Toggle Icon") */
static void emblem_icon_toggle(void)
{
	h3p.options[_h3m_slot_emblem][2] = (short)!h3p.options[_h3m_slot_emblem][2];
	h3p.appearance_chosen = TRUE;
	h3m_emblem_changed = TRUE;
	appearance_apply();
	textures_reload();
}

static boolean accept(void)
{
	short screen = h3m.stack[h3m.depth - 1], focus = h3m.focus[h3m.depth - 1];
	boolean accepted = TRUE;

	switch (screen)
	{
	case _h3m_screen_main:
		if (focus < H3M_MAIN_FIRST)
		{
			/* (START SOLO GAME: the campaign from its chosen mission - the first - at the chosen
			difficulty, without the lobby) */
			char level[128];
			char const *mission = h3m_missions[h3m.mission];
			short difficulty = h3m.difficulty;

			/* (RESUME SOLO GAME: the mission last started, at its difficulty - from its start: the
			campaign's checkpoints are kept in memory alone, none is on disk to go back to) */
			if (h3p.solo_saved)
			{
				mission = h3p.solo_mission;
				difficulty = h3p.solo_difficulty;
			}
			snprintf(level, sizeof(level), "levels\\solo\\%s\\%s", mission, mission);
			platform_log("h3 menu: %s solo game: %s on %s", h3p.solo_saved ? "resume" : "start", level, h3m_difficulties[difficulty]);
			h3_menu_campaign_saved(mission, difficulty);
			main_set_difficulty(difficulty);
			h3_coop_solo_start();
			main_set_map_name(level);
			break;
		}
		focus = (short)(h3m_main_shown[focus] - H3M_MAIN_FIRST);
		if (focus == _h3m_main_campaign)
			screen_open(_h3m_screen_lobby_campaign, _h3m_lobby_start);
		else if (focus == _h3m_main_custom_games)
			screen_open(_h3m_screen_lobby, _h3m_lobby_start);
		else if (focus == _h3m_main_matchmaking)
			screen_open(_h3m_screen_lobby_matchmaking, 3);
		else if (focus == _h3m_main_forge)
			screen_open(_h3m_screen_lobby_forge, _h3m_side_start);
		else if (focus == _h3m_main_theater)
		{
			h3mf_list();
			screen_open(_h3m_screen_lobby_theater, h3mf_lobby_focus());
		}
		else
			platform_log("h3 menu: %s is not offered yet", h3m_main_items[focus + H3M_MAIN_FIRST]), accepted = FALSE;
		break;
	case _h3m_screen_difficulty:
		h3m.difficulty = focus;
		screen_close();
		break;
	case _h3m_screen_level:
		h3m.mission = focus;
		screen_close();
		break;
	case _h3m_screen_lobby_campaign:
		/* (the campaign lobby, as a 360's: the mission and the difficulty picked from its rows,
		START GAME starts the mission) */
		if (focus == _h3m_lobby_switch || focus == _h3m_lobby_network)
			lobby_row_open(focus == _h3m_lobby_switch, _h3m_main_campaign);
		else if (focus == _h3m_lobby_game)
			screen_open(_h3m_screen_level, h3m.mission);
		else if (focus == _h3m_lobby_map)
			screen_open(_h3m_screen_difficulty, h3m.difficulty);
		else
		{
			char level[128];

			snprintf(level, sizeof(level), "levels\\solo\\%s\\%s", h3m_missions[h3m.mission], h3m_missions[h3m.mission]);
			platform_log("h3 menu: campaign: %s on %s", level, h3m_difficulties[h3m.difficulty]);
			h3_menu_campaign_saved(h3m_missions[h3m.mission], h3m.difficulty);
			/* (System Link hosted from this lobby: the mission started as the hosted game's, network co-op - every
			machine in it loads the level -, h3_coop.c) */
			if (h3_net_is_host())
			{
				struct h3_net_game game;

				h3o_campaign_game(&game);
				h3_net_set_game(&game);
				accepted = h3_net_start();
				break;
			}
			if (h3_net_mode() == H3_NET_JOINED)
			{
				platform_log("h3 menu: campaign: the party leader starts the mission");
				accepted = FALSE;
				break;
			}
			main_set_difficulty(h3m.difficulty);
			/* (the first controller's player and one for each controller joined: split screen co-op, h3_coop.c) */
			h3_coop_lobby_start();
			main_set_map_name(level);
		}
		break;
	case _h3m_screen_lobby:
		if (focus == _h3m_lobby_switch || focus == _h3m_lobby_network)
			lobby_row_open(focus == _h3m_lobby_switch, _h3m_main_custom_games);
		else if (focus == _h3m_lobby_game || focus == _h3m_lobby_map)
		{
			h3m.selecting = focus == _h3m_lobby_map;
			screen_open(h3m.selecting ? _h3m_screen_selection_map : _h3m_screen_selection, h3m.selecting ? row_of_map(h3m.map) : row_of_game(h3m.game));
		}
		else
			accepted = h3o_lobby_start();
		break;
	case _h3m_screen_lobby_forge:
		if (focus == _h3m_side_switch || focus == _h3m_side_network)
			lobby_row_open(focus == _h3m_side_switch, _h3m_main_forge);
		else if (focus == _h3m_side_choice)
			screen_open(_h3m_screen_selection_map, row_of_map(h3m.map));
		else
		{
			char level[128];

			snprintf(level, sizeof(level), "levels\\multi\\%s\\%s", map_file(h3m.map), map_file(h3m.map));
			/* (START FORGE starts the chosen map as Halo 3's Forge game, forge_game_start - forge.c's table of maps has
			the level, its palette and budget the map's own. If the game does not start, or with HALO_H3_MENU_FORGE=0:
			the map as a local game - free for all slayer, the map's own objects, no editor) */
			/* (with bots - OPTIONS' BOTS, as the custom games lobby's -: Forge's game a split screen game hosted here, the
			bots joining it: h3_net.c) */
			if (mpbots_wanted_count() > 0 && h3o_forge_hosted(level))
				break;
			if (h3m_forge_start(level))
				break;
			platform_log("h3 menu: forge: %s - Forge did not start: the map started as a local game", level);
			game_set_game_variant_from_name("slayer");
			main_set_map_name(level);
		}
		break;
	case _h3m_screen_lobby_matchmaking:
	{
		struct h3_match_view view;

		h3_match_view(&view);
		if (focus == 0)
		{
			lobby_row_open(TRUE, _h3m_main_matchmaking);
			break;
		}
		/* (NETWORK: SELECT NETWORK MODE; a guest's signs in to Delta, the Guide's FRIENDS) */
		if (focus == 1)
		{
			if (view.state > _h3_match_offline && view.guest)
				accepted = h3_match_help() != 0;
			else
				lobby_row_open(FALSE, _h3m_main_matchmaking);
			break;
		}
		/* (a search on: its screen again) */
		if (h3o_match_searching(view.state))
		{
			screen_open(_h3m_screen_searching, 0);
			break;
		}
		/* (it can't search: no playlist for these files, XBOX LIVE GAMES - the server list -; else the Guide where
		that is fixed - internet play's setting, PARTY) */
		if (view.state != _h3_match_ready)
		{
			platform_log("h3 menu: matchmaking: can't search: %s", view.status);
			if (h3_match_server_list())
				h3o_live_list_open();
			else
				accepted = h3_match_help() != 0;
			break;
		}
		if (focus == 2)
			screen_open(_h3m_screen_playlists, view.chosen != NONE ? view.chosen : 0);
		else if (h3_match_start())
		{
			h3o_match_state = _h3_match_searching;
			screen_open(_h3m_screen_searching, 0);
		}
		else
			accepted = FALSE;
		break;
	}
	case _h3m_screen_playlists:
		/* (SELECT MATCHMAKING PLAYLIST: the playlist picked; one that can't be searched, its line says why) */
		if (h3_match_choose(focus))
			screen_close();
		else
			accepted = FALSE;
		break;
	case _h3m_screen_searching:
		accepted = FALSE;
		break;
	case _h3m_screen_dialog:
		/* (a question of h3_menu_choice_open's: its answer kept) */
		if (h3m_choice_up())
		{
			h3m_choice.answer = focus >= 0 && focus < h3m_choice.count ? focus : h3m_choice.count;
			h3m_choice.open = FALSE;
			platform_log("h3 menu: dialog answered: %s", h3m_choice.words[h3m_choice.answer < h3m_choice.count ?
				h3m_choice.answer : h3m_choice.count - 1]);
			screen_close();
			break;
		}
		/* (a friends action's line: read) */
		if (h3s.said_on)
		{
			h3s.said_on = FALSE;
			h3s.said_leaving = TRUE;
			screen_close();
			break;
		}
		/* (a refused join's reason: read) */
		if (h3o.refusal_on)
		{
			h3o.refusal_on = FALSE;
			platform_log("h3 menu: dialog read");
			screen_close();
			break;
		}
		/* (YES would switch the party to Xbox LIVE: not offered here - the dialog closes; NO closes it) */
		if (focus == 0)
			platform_log("h3 menu: switch network: Xbox LIVE is not offered here");
		screen_close();
		break;
	case _h3m_screen_lobby_theater:
		if (focus == _h3m_side_switch || focus == _h3m_side_network)
		{
			lobby_row_open(focus == _h3m_side_switch, _h3m_main_theater);
			break;
		}
		/* (FILM: SELECT FILM, on the lobby's film's category; START FILM: the film played - h3_menu_theater.inc) */
		if (focus == _h3m_side_choice)
			screen_open(_h3m_screen_selection_film, h3mf_category_of_chosen());
		else
			accepted = h3mf_start();
		break;
	case _h3m_screen_selection_film:
		/* (a category: its films focused, the lobby's film where it is one of them; a film: the lobby's) */
		if (h3mf.sub == NONE)
		{
			if (!h3mf_category_count(focus))
			{
				accepted = FALSE;
				break;
			}
			h3mf.sub = h3mf_sub_of_chosen(focus);
			break;
		}
		if (h3mf_film_focused(focus) == NONE)
		{
			accepted = FALSE;
			break;
		}
		h3mf_choose(h3mf_film_focused(focus));
		h3mf.sub = NONE;
		screen_close();
		/* (back in the lobby: on START FILM where the film plays, else on FILM) */
		if (h3m.depth > 0 && h3m.stack[h3m.depth - 1] == _h3m_screen_lobby_theater)
			h3m.focus[h3m.depth - 1] = h3mf_start_offered() ? _h3m_side_start : _h3m_side_choice;
		break;
	case _h3m_screen_switch_lobby:
		lobby_switch(h3m_lobbies_shown[focus]);
		break;
	case _h3m_screen_network:
		accepted = h3o_network_accept(focus);
		break;
	case _h3m_screen_browser:
		accepted = h3o_browser_accept(focus);
		break;
	case _h3m_screen_friends:
	case _h3m_screen_player:
	case _h3m_screen_clan:
		accepted = h3s_accept(screen, focus);
		break;
	case _h3m_screen_options:
		/* (a category's row opens its page; any other's value one on) */
		if (h3o_open_page(focus))
			h3m.focus[h3m.depth - 1] = 0;
		else
			h3o_change(focus, 1);
		break;
	case _h3m_screen_selection_map:
		if (map_of_row(focus) < 0)
		{
			platform_log("h3 menu: select map: %s is not offered (a header)", map_header_text(focus));
			accepted = FALSE;
			break;
		}
		h3m.map = map_of_row(focus);
		screen_close();
		h3o_sync();
		break;
	case _h3m_screen_settings:
		/* (its rows open the sub-panes, read-only) */
		if (focus >= 0 && focus < H3M_PANES - 1)
			screen_open((short)(_h3m_screen_settings_controls + focus), 0);
		break;
	case _h3m_screen_settings_controls:
	case _h3m_screen_settings_appearance:
	case _h3m_screen_settings_voice:
	case _h3m_screen_settings_display:
	case _h3m_screen_settings_model:
	case _h3m_screen_settings_colors:
	case _h3m_screen_settings_emblem:
	{
		short slot = pane_slot(screen);

		/* (the EMBLEM pane's lists: A turns the icon's second colour on or off - the 360's X, "Toggle
		Icon") */
		if (screen == _h3m_screen_settings_emblem && emblem_lists_on())
		{
			emblem_icon_toggle();
			break;
		}
		/* (a row being changed: A keeps its new value - saved with the profile; on a LOCKED piece it does nothing, as
		on Halo 3's list) */
		if (h3m.editing)
		{
			struct h3m_spinner const *spinner = spinner_of(slot, focus);

			if (slot == _h3m_slot_model && focus >= 1 && focus <= 4 && spinner && spinner->options[option_value(slot, focus)].locked)
			{
				accepted = FALSE;
				break;
			}
			h3m.editing = FALSE;
			profile_changed(slot, *option_of(slot, focus) != h3m.edit_before);
			break;
		}
#if H3M_CONTROLS_PAGE
		/* (KEYBOARD / MOUSE: this engine's controls page, on Halo 3's keys) */
		if (slot == _h3m_slot_controls && focus == H3M_CONTROLS_PAGE_ROW)
		{
			platform_log("h3 menu: KEYBOARD / MOUSE: the controls page, Halo 3's (%s)",
				menu_controls_open(3, 0, FALSE) ? "opened" : "not available");
			break;
		}
#endif
		/* (the game controls' BUTTON LAYOUT and STICK LAYOUT: their screens - the controller's
		picture, the layout picked between the spinner's arrows) */
		if (slot == _h3m_slot_controls && focus == 2 && h3m.screens[_h3m_screen_settings_button].read)
		{
			screen_open(_h3m_screen_settings_button, option_value(slot, 2));
			break;
		}
		if (slot == _h3m_slot_controls && focus == 3 && h3m.screens[_h3m_screen_settings_stick].read)
		{
			screen_open(_h3m_screen_settings_stick, option_value(slot, 3));
			break;
		}
		/* (the appearance pane: ARMOR, EMBLEM and COLORS open their panes; GENDER changes at once;
		the service tag's keyboard is not offered) */
		if (slot == _h3m_slot_appearance)
		{
			/* (SERVICE TAG: A changes it in place - see the cursor keys -, A again keeps it, saved with
			the profile; before, the row did nothing) */
			if (h3m_tag_edit.on)
			{
				h3m_tag_edit.on = FALSE;
				profile_save();
			}
			else if (focus == 0)
			{
				short k;

				snprintf(h3m_tag_edit.before, sizeof(h3m_tag_edit.before), "%s", h3p.service_tag);
				service_tag_now(h3p.service_tag, 5);
				/* (made a letter and three digits) */
				if (h3p.service_tag[0] < 'A' || h3p.service_tag[0] > 'Z')
					h3p.service_tag[0] = 'A';
				for (k = 1; k < 4; k++)
					if (h3p.service_tag[k] < '0' || h3p.service_tag[k] > '9')
						h3p.service_tag[k] = '0';
				h3p.service_tag[4] = 0;
				h3m_tag_edit.on = TRUE;
				h3m_tag_edit.caret = 0;
			}
			else if (focus == 1 && h3m.screens[_h3m_screen_settings_model].read)
				screen_open(_h3m_screen_settings_model, 0);
			else if (focus == 2 && h3m.screens[_h3m_screen_settings_emblem].read)
				screen_open(_h3m_screen_settings_emblem, 0);
			else if (focus == 3 && h3m.screens[_h3m_screen_settings_colors].read)
				screen_open(_h3m_screen_settings_colors, 0);
			else if (focus == 4)
			{
				h3p.options[slot][4] = (short)!h3p.options[slot][4];
				profile_save();
			}
			else
				accepted = FALSE;
			break;
		}
		if (spinner_of(slot, focus))
		{
			h3m.editing = TRUE;
			h3m.edit_before = *option_of(slot, focus);
			h3m.edit_at = 0;
			break;
		}
		platform_log("h3 menu: pane %d row %d: not offered", (int)slot, (int)focus);
		accepted = FALSE;
		break;
	}
	case _h3m_screen_settings_button:
	case _h3m_screen_settings_stick:
	{
		/* (A: the layout shown confirmed - kept with the profile, set in this engine's controls) */
		short row = screen == _h3m_screen_settings_button ? 2 : 3;
		boolean changed = h3p.options[_h3m_slot_controls][row] != focus;

		h3p.options[_h3m_slot_controls][row] = focus;
		profile_changed(_h3m_slot_controls, changed);
		screen_close();
		break;
	}
	case _h3m_screen_selection:
		if (type_of_row(focus) < 0 || h3m_types[type_of_row(focus)].game < 0)
		{
			platform_log("h3 menu: select game type: %s is not offered", type_of_row(focus) >= 0 ? h3m_types[type_of_row(focus)].name :
				h3m_list_headers[0][focus < H3M_LIST_HEADERS ? focus : 1]);
			accepted = FALSE;
			break;
		}
		/* (as Xenia's: A moves into the type's variants, A there picks one - this engine plays the free for all and team
		variants of Slayer, Oddball and King, Multi Flag and Assault) */
		if (h3o.sub == NONE)
		{
			short game = h3m_types[type_of_row(focus)].game;

			h3o_defaults();
			h3o.sub = (short)(game == h3m.game && game >= 0 && game < H3O_GAMES && h3o.built_in[game] ? h3o.built_in[game] :
				game == h3m.game && h3o.teams[game] ? 1 : 0);
			break;
		}
		if (!h3o_variant_offered(type_of_row(focus), h3o.sub))
		{
			platform_log("h3 menu: select game type: %s's %s is not offered", h3m_types[type_of_row(focus)].name,
				h3m_types[type_of_row(focus)].variants[h3o.sub] ? h3m_types[type_of_row(focus)].variants[h3o.sub] : "?");
			accepted = FALSE;
			break;
		}
		h3m.game = h3m_types[type_of_row(focus)].game;
		if (h3m.game >= 0 && h3m.game < H3O_GAMES)
			h3o.built_in[h3m.game] = 0;
		if ((h3m.game == 0 && h3o.sub >= 2) || (h3m.game == 1 && h3o.sub == 1))
		{
			/* (ROCKETS, ELIMINATION, ONE FLAG: the level's own settings for the variant; the score shown is the
			variant's - 25 kills, 5 kills a round, 1 capture a round) */
			h3o.built_in[h3m.game] = h3o.sub;
			h3o.teams[h3m.game] = h3m.game == 0 && h3o.sub == 3;
			h3o.score[h3m.game] = h3m.game == 1 ? 1 : h3o.sub == 3 ? 5 : 25;
		}
		else if (h3m.game == 0 || h3m.game == 2 || h3m.game == 3)
		{
			boolean teams = h3o.sub == 1;

			/* (the variant picked: its own default score, as Halo 3's built-in variants have theirs - Slayer 25, Team
			Slayer 50, Team Oddball 100, Team King 150 -, even picked again) */
			h3o.teams[h3m.game] = teams;
			h3o.score[h3m.game] = h3o_default_scores[h3m.game][teams ? 1 : 0];
		}
		else if (h3m.game >= 0 && h3m.game < H3O_GAMES)
			h3o.score[h3m.game] = h3o_default_scores[h3m.game][0];
		platform_log("h3 menu: select game type: %s (%s)", h3o_game_label(), h3o_variant(h3m.game));
		h3o.sub = NONE;
		screen_close();
		h3o_sync();
		break;
	}
	return accepted;
}

int h3_menu_choice_open(char const *title, char const *message, char const *const *words, int count)
{
	int k;

	if (!h3m.loaded || count < 1 || count > 3)
		return 0;
	snprintf(h3m_choice.title, sizeof(h3m_choice.title), "%s", title);
	snprintf(h3m_choice.message, sizeof(h3m_choice.message), "%s", message);
	for (k = 0; k < count; k++)
		snprintf(h3m_choice.words[k], sizeof(h3m_choice.words[k]), "%s", words[k]);
	if (!h3m_choice.open)
		platform_log("h3 menu: asked: %s", title);
	/* (the focus on the first answer when the answers change) */
	if (!h3m_choice.open || h3m_choice.count != count)
		h3m.focus[h3m.depth - 1] = h3m.stack[h3m.depth - 1] == _h3m_screen_dialog ? 0 : h3m.focus[h3m.depth - 1];
	h3m_choice.count = (short)count;
	h3m_choice.answer = NONE;
	h3m_choice.open = TRUE;
	return 1;
}

int h3_menu_choice_answer(void)
{
	return h3m_choice.open ? NONE : h3m_choice.answer;
}

void h3_menu_choice_text(char const *message)
{
	if (h3m_choice.open)
		snprintf(h3m_choice.message, sizeof(h3m_choice.message), "%s", message);
}

void h3_menu_choice_close(void)
{
	boolean was = h3m_choice.open;

	h3m_choice.open = FALSE;
	h3m_choice.answer = NONE;
	if (was && h3m.loaded && h3m.depth > 1 && h3m.stack[h3m.depth - 1] == _h3m_screen_dialog)
		screen_close();
}

static boolean h3m_choice_up(void)
{
	return h3m_choice.open;
}

static short h3m_choice_count(void)
{
	return h3m_choice.count;
}

static char const *h3m_choice_word(short row)
{
	return row >= 0 && row < h3m_choice.count ? h3m_choice.words[row] : "";
}

static char const *h3m_choice_line(boolean title)
{
	return title ? h3m_choice.title : h3m_choice.message;
}

static void back(void)
{
	/* (B on a question of h3_menu_choice_open's: its last answer, the one that changes nothing) */
	if (h3m_choice.open && h3m.stack[h3m.depth - 1] == _h3m_screen_dialog)
	{
		h3m_choice.answer = h3m_choice.count;
		h3m_choice.open = FALSE;
		platform_log("h3 menu: dialog answered: %s", h3m_choice.words[h3m_choice.count - 1]);
	}
	/* (the service tag being changed: B takes back the one before) */
	if (h3m_tag_edit.on)
	{
		h3m_tag_edit.on = FALSE;
		snprintf(h3p.service_tag, sizeof(h3p.service_tag), "%s", h3m_tag_edit.before);
		return;
	}
	/* (a row being changed: B takes back the value it had) */
	if (h3m.editing)
	{
		short slot = pane_slot(h3m.stack[h3m.depth - 1]);

		*option_of(slot, h3m.focus[h3m.depth - 1]) = h3m.edit_before;
		h3m.editing = FALSE;
		if (slot >= _h3m_slot_model)
			appearance_apply();
		return;
	}
	/* (SELECT NETWORK MODE's and SELECT GAME TYPE's second column: B back to the first; SELECT FILM's films: its categories) */
	if ((h3m.stack[h3m.depth - 1] == _h3m_screen_network || h3m.stack[h3m.depth - 1] == _h3m_screen_selection) && h3o.sub != NONE)
	{
		h3o.sub = NONE;
		return;
	}
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_selection_film && h3mf.sub != NONE)
	{
		h3mf.sub = NONE;
		return;
	}
	/* (OPTIONS' B on a category's page: the first page again) */
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_options)
	{
		short row = h3o_close_page();

		if (row != NONE)
		{
			h3m.focus[h3m.depth - 1] = row;
			return;
		}
	}
	/* (a refused join's dialog: read) */
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_dialog && h3o.refusal_on)
	{
		h3o.refusal_on = FALSE;
		platform_log("h3 menu: dialog read");
	}
	/* (a friends action's line: read) */
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_dialog && h3s.said_on)
	{
		h3s.said_on = FALSE;
		h3s.said_leaving = TRUE;
	}
	/* (DIRECT IP's B while its host is looked for: given up, the screen stays) */
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_browser && h3o.direct_list && h3_net_address_looking())
	{
		h3_net_address_cancel();
		return;
	}
	/* (SYSTEM LINK GAMES' B, Cancel: no longer listening) */
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_browser)
		h3_net_search(FALSE);
	/* (the searching screen's B: the leader's search stopped - a member's goes on, the leader's) */
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_searching)
		h3_match_cancel();
	/* (the custom games lobby left: its game let go - the party's, as the 360's Leave) */
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_lobby && h3m.depth > 1)
	{
		h3_net_leave("the lobby left");
		h3o.network = H3_NET_LOCAL;
		h3o.live = FALSE;
		h3o.matched = FALSE;
		h3o.start_pending = FALSE;
	}
	if (h3m.depth > 1)
	{
		/* (the EMBLEM pane left: its lists' choices kept) */
		if (h3m_emblem_changed)
		{
			h3m_emblem_changed = FALSE;
			profile_save();
		}
		screen_close();
		return;
	}
	/* (the main menu: Halo 3 mode's main menu, with no other behind it - B keeps it up, as Halo 2 mode's main
	menu does; another game is picked from the Guide's SWITCH) */
	platform_log("h3 menu: B on the main menu: it stays (it is the main menu)");
}

/* ---------- public code */

/* (render_objects.c, find_rendered_objects: the port's one call here) the
objects outside the level's leaves that the frustum sees - this engine
draws only the objects of the clusters it sees, and an object outside the
map is in none. Halo 3 draws its scenery wherever it is placed: the main
menu's matchmaking Earth hologram (z 250, the BSP ends at about z 10), the
Covenant cruiser digging, the Ark, the Forerunner ship and the banshees are
all outside its one small BSP. The main menu's level only by default;
HALO_H3_OUTSIDE_OBJECTS=1 every Halo 3 level, =0 none */
short h3_outside_objects_find(long *result, short maximum, boolean (*unmarked)(long object_index), boolean (*mark)(long object_index))
{
	static int setting = -2;
	struct object_iterator iterator;
	struct object_datum *object;
	short found = 0;

	if (setting == -2)
		setting = getenv("HALO_H3_OUTSIDE_OBJECTS") ? atoi(getenv("HALO_H3_OUTSIDE_OBJECTS")) : -1;
	if (!setting || !halo3_mode_active() || (setting < 0 && !h3_menu_scene()))
		return 0;
	{
		static long calls;

		if (getenv("HALO_H3_OUTSIDE_LOG") && ++calls == 60)
		{
			object_iterator_new(&iterator, _object_mask_all, 0);
			while ((object = object_iterator_next(&iterator)) != NULL)
				platform_log("h3 menu: object %s at %.1f %.1f %.1f radius %.1f outside %d", tag_get_name(object->definition_index),
					object->object.position.x, object->object.position.y, object->object.position.z, object->object.bounding_sphere_radius,
					TEST_FLAG(object->object.flags, _object_outside_of_map_bit) != 0);
		}
	}
	object_iterator_new(&iterator, _object_mask_all, 0);
	while (found < maximum && (object = object_iterator_next(&iterator)) != NULL)
	{
		long object_index = iterator.index;

		if (getenv("HALO_H3_OUTSIDE_LOG") && render.frame_index % 300 == 0)
			platform_log("h3 menu: object %s at %.1f %.1f %.1f radius %.1f outside %d parent %lx", tag_get_name(object->definition_index),
				object->object.position.x, object->object.position.y, object->object.position.z, object->object.bounding_sphere_radius,
				TEST_FLAG(object->object.flags, _object_outside_of_map_bit) != 0, (unsigned long)object->object.parent_object_index);
		if (getenv("HALO_H3_OUTSIDE_LOG") && render.frame_index % 300 == 0)
			platform_log("h3 menu:  frustum %d unmarked %d camera %.1f %.1f %.1f far %.0f", (int)render_frustum_sphere_visible(&render.frustum,
				&object->object.bounding_sphere_center, object->object.bounding_sphere_radius), (int)unmarked(object_index),
				render.camera.position.x, render.camera.position.y, render.camera.position.z, render.camera.z_far);

		if (!TEST_FLAG(object->object.flags, _object_outside_of_map_bit) || object->object.parent_object_index != NONE ||
			!unmarked(object_index))
		{
			continue;
		}
		if (render_frustum_sphere_visible(&render.frustum, &object->object.bounding_sphere_center, object->object.bounding_sphere_radius))
		{
			static unsigned long logged;

			if (getenv("HALO_H3_MENU_LOG") && logged < 64 && !(render.frame_index & 255))
			{
				logged++;
				platform_log("h3 menu: outside object %s at %.1f %.1f %.1f radius %.1f drawn (z far %.0f)",
					tag_get_name(object->definition_index), object->object.position.x, object->object.position.y, object->object.position.z,
					object->object.bounding_sphere_radius, render.camera.z_far);
			}
			result[found++] = object_index;
			mark(object_index);
		}
	}
	return found;
}

/* the main menu's camera track playing (0..2; NONE: a lobby's camera, or no front end) and its
frame (the track's own, 30 a second at speed 1) */
short h3_menu_camera_track(float *frame)
{
	if (frame)
		*frame = h3m_track_frame;
	return h3m.loaded && h3_menu_scene() ? h3m_track_shown : NONE;
}

boolean h3_menu_scene(void)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	static char logged[128];

	if (name && strncmp(logged, name, sizeof(logged) - 1) && HALO_ENV_TICK("HALO_H3_MENU_LOG"))
	{
		snprintf(logged, sizeof(logged), "%s", name);
		platform_log("h3 menu: the scenario is %s", name);
	}
	/* (the main menu's level: h3_level.c names its scenario "h3\\" and the map's) */
	return name && !strncmp(name, "h3\\", 3) && strstr(name, "mainmenu") != NULL;
}

/* (halo2_mode.c, the build's version in the corner) whether the front end's main menu is up - its BUNGIE logo in the
bottom right corner, where the version would be drawn over it */
boolean h3_menu_main_up(void)
{
	return h3_menu_scene() && h3m.loaded && h3m.depth == 1 && h3m.stack[0] == _h3m_screen_main;
}

/* (h3_online.c, presence) where the front end is: its main menu, a lobby, the search; _h3_online_where_none when not up */
short h3_menu_online_where(void)
{
	short k;

	if (!h3m.loaded || !h3_menu_scene() || h3m.depth < 1)
		return _h3_online_where_none;
	/* (the screen under the panes and the selections: the lobby or main menu they were opened over) */
	for (k = (short)(h3m.depth - 1); k > 0 && (H3M_IS_PANE(h3m.stack[k]) || H3M_IS_OVERLAY(h3m.stack[k])); k--)
		;
	if (h3m.stack[h3m.depth - 1] == _h3m_screen_searching)
		return _h3_online_where_searching;
	switch (h3m.stack[k])
	{
	case _h3m_screen_lobby_campaign: return _h3_online_where_campaign_lobby;
	case _h3m_screen_lobby_matchmaking: return _h3_online_where_matchmaking_lobby;
	case _h3m_screen_lobby: return h3o.matched ? _h3_online_where_matchmaking_lobby : _h3_online_where_custom_lobby;
	case _h3m_screen_lobby_forge: return _h3_online_where_forge_lobby;
	case _h3m_screen_lobby_theater: return _h3_online_where_theater_lobby;
	}
	return _h3_online_where_main;
}

boolean h3_menu_wanted(void)
{
	char const *setting = HALO_ENV_TICK("HALO_H3_MENU");

	return !(setting && !atoi(setting));
}

void h3_menu_update(void)
{
	unsigned long now = system_milliseconds();
	short screen, rows, scripted;
	int input;

	/* (the profile's looks kept on Delta: appearance_sync.c; one that
	came while the menu is up taken by the appearance panes at once) */
	appearance_sync_update();
	{
		static unsigned long seen;

		if (appearance_sync_taken() != seen)
		{
			seen = appearance_sync_taken();
			look_from_store();
		}
	}

	/* (the menu scene's far clip: its sky, the Ark, the cruisers and the Forerunner ship are
	placed at their own distances - thousands of units -, past this engine's 1024; while the
	front end's level is up the far clip is the scene's (HALO_H3_MENU_FAR_CLIP, 0: as it was),
	the game's own again after) */
	{
		static real saved_far_clip;
		static boolean far_clip_set;
		real wanted = HALO_ENV_TICK("HALO_H3_MENU_FAR_CLIP") ? (real)atof(HALO_ENV_TICK("HALO_H3_MENU_FAR_CLIP")) : H3M_FAR_CLIP;

		if (h3_menu_scene() && wanted > 0.0f && !far_clip_set)
		{
			saved_far_clip = rasterizer_globals.far_clip_distance;
			rasterizer_globals.far_clip_distance = wanted;
			far_clip_set = TRUE;
		}
		else if (!h3_menu_scene() && far_clip_set)
		{
			rasterizer_globals.far_clip_distance = saved_far_clip;
			far_clip_set = FALSE;
		}
	}
	/* (the plain under the cliff - the sky model's terrain, 300 units down - is drawn as sky, without
	depth, so the frame pass drew no atmosphere over it: a dark sea under a bright horizon. The menu's
	atmosphere is a haze 14 units thick over its sea level, -250 (mie 0.06..0.1 a unit): from the cliff the
	plain is under it everywhere, a pale sea of haze with what stands above it dark - as the 360's captures
	are. The pass now draws the atmosphere over the sky's pixels under the horizon as far as a level plane
	at the Ark's height (the sky's "ark" marker, -308.5). HALO_H3_MENU_FOG=0: none; HALO_H3_MENU_FOG_PLANE:
	the height; HALO_H3_MENU_FOG_GAIN: the inscatter's scale) */
	{
		static int ground_set = -1;
		/* (OFF. The Ark's dome has depth and takes the level's atmosphere where it stands - its rim at the
		haze's sea level, its middle 71 units over it and clear; the plane, 58 units under that sea level, covered
		only the sky model's terrain beyond the dome, one flat tone to a straight horizon, and the skyline stood on
		that edge. The terrain and the skyline are hazed vertex by vertex in the make now (h3_level.c, haze_texel).
		HALO_H3_MENU_FOG=1: the plane, the earlier look) */
		int wanted = h3_menu_scene() && HALO_ENV_TICK("HALO_H3_MENU_FOG") && atoi(HALO_ENV_TICK("HALO_H3_MENU_FOG"));

		if (wanted != ground_set)
		{
			ground_set = wanted;
			h3_frame_sky_ground_set(wanted, HALO_ENV_TICK("HALO_H3_MENU_FOG_PLANE") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_FOG_PLANE")) : -308.5f,
				HALO_ENV_TICK("HALO_H3_MENU_FOG_GAIN") ? (float)atof(HALO_ENV_TICK("HALO_H3_MENU_FOG_GAIN")) : 1.0f);
		}
	}
	/* (the custom games lobby's network game: h3_net.c - whatever level is up) */
	h3_net_update();
	/* (what the player is doing, told to Delta's presence: h3_online.c) */
	h3_online_update();
	/* (co-op: one local player again once the front end is back, h3_coop.c) */
	h3_coop_menu_update(main_menu_is_active() || h3_menu_scene());
	if (!h3_menu_scene())
	{
		h3m_text_field(FALSE);
		h3o_online_follow(FALSE);
		h3_frame_screen_effect_set(NULL);
		/* (a level started without the menu - HALO_H3_START_MISSION, a map asked for -: the saved
		settings read and set in the game all the same - brightness, subtitles, crouch; before, the defaults) */
		if (!h3p.read && global_scenario_index != NONE)
			profile_read();
		return;
	}
	/* (a Theater film left: the front end back on the Theater lobby - h3_menu_theater.inc; taken only once this front
	end is the one shown: files without its map show the basic front end, which takes it) */
	if (h3_film_theater_returning())
		h3mf.back_next = TRUE;
	h3m_load();
	if (!h3m.loaded)
	{
		h3mf.back_next = FALSE;
		return;
	}
	if (h3mf.back_next)
	{
		h3_film_theater_returned();
		h3mf_back();
	}
	/* (a game joined by its invite from outside the menu - another title's game list, a link opened: h3_net.c -: the
	custom games lobby, the joined game's, over the main menu, as SYSTEM LINK GAMES' Join Game leaves it) */
	if (h3_net_outside_join_take())
	{
		h3m.depth = 1;
		h3o_defaults();
		h3o.network = H3_NET_SYSTEM_LINK;
		/* (an invite's game is the internet's: the lobby's NETWORK Xbox LIVE - Delta's, as Halo 2's XBOX LIVE) */
		h3o.live = TRUE;
		h3o.direct = h3_net_joined_by_address();
		h3o.live_reached = FALSE;
		h3o.live_join_asked = 0;
		h3o.live_list = h3o.direct_list = FALSE;
		h3o.live_note[0] = 0;
		/* (a match's game, joined by the Guide for a search: its lobby headed MATCHMAKING LOBBY) */
		{
			struct h3_match_view view;

			h3_match_view(&view);
			h3o.matched = view.state == _h3_match_found;
		}
		screen_open(_h3m_screen_lobby, _h3m_lobby_start);
		h3m.leaving = NONE;
		platform_log("h3 menu: the custom games lobby for a game joined by its invite%s", h3o.matched ? " (a match's)" : "");
	}
	/* (friends and the player card: their answers, h3_menu_social.inc) */
	h3s_update(h3m.stack[h3m.depth - 1]);
	music_update(now);
	screen = h3m.stack[h3m.depth - 1];
	/* (the campaign lobby, and the custom games lobby hosted here: controllers 2 to 4 join and leave - split screen,
	h3_coop.c; a joined game's lobby takes none) */
	h3_coop_lobby_update(screen == _h3m_screen_lobby_campaign || (screen == _h3m_screen_lobby && h3_net_mode() != H3_NET_JOINED));
	h3o_update(screen);
	/* (a refused join's reason: this front end's dialog, over whatever screen is up - opened again if the front end's
	level was loaded anew under it - until it is read) */
	if (h3_net_refused_take(h3o.refusal, sizeof(h3o.refusal)))
	{
		h3o.refusal_on = TRUE;
		platform_log("h3 menu: dialog: %s", h3o.refusal);
	}
	if ((h3o.refusal_on || h3m_choice.open) && h3m.stack[h3m.depth - 1] != _h3m_screen_dialog &&
		h3m.depth < (short)NUMBEROF(h3m.stack))
	{
		screen_open(_h3m_screen_dialog, 0);
	}
	screen = h3m.stack[h3m.depth - 1];
	camera_update(scene_of_stack(), now);
	actors_update(scene_of_stack());
	/* (the lobby's characters' idles played: h3_menu_characters.c) */
	h3_menu_characters_update(now, scene_of_stack());
	/* (the scene's life: h3_menu_scene.c) */
	h3_menu_scene_update();
	/* (the scenario's global screen effect, on the whole front end: the scnr's own "global screen
	effect" ignores falloff and time, so Halo 3 draws its menu scene through it always - its main
	menu and lobbies desaturated and filtered blue (the reference lobby capture; the Mythic main
	menu's capture is the same look). Before, the scene was drawn in its own colours.
	HALO_H3_MENU_SCREEN_EFFECT=0: none; =2 the lobbies alone) */
	{
		boolean on = TRUE;
		short k;
		char const *setting = HALO_ENV_TICK("HALO_H3_MENU_SCREEN_EFFECT");

		if (setting && atoi(setting) == 2)
		{
			on = FALSE;
			for (k = 0; k < h3m.depth; k++)
			{
				short at = h3m.stack[k];

				on |= H3M_IS_LOBBY(at);
			}
		}
		else if (setting && !atoi(setting))
			on = FALSE;
		h3_frame_screen_effect_set(on && h3m.screen_effect_read ? h3m.screen_effect : NULL);
	}
	/* (the attract video - while it plays, nothing else) */
	if (attract_update(now, screen))
		return;
	rows = screen_row_count(screen);
	scripted = test_press();
	/* (XBOX LIVE GAMES' password line: the keyboard types it; left with the list) */
	if (h3o.password.on && (screen != _h3m_screen_browser || !h3o.live_list))
		h3_net_password_close(&h3o.password);
	/* (a line typed: the keyboard's keys reach the game as keystrokes - typed, not this front end's stick, A and B, Enter
	still trying it and Escape leaving it -, as this engine's own text fields have it, menu_direct_ip.c) */
	h3m_text_field(h3o.password.on || (h3o.address.on && screen == _h3m_screen_browser && h3o.direct_list));
	if (h3o.password.on)
		h3_net_password_keys(&h3o.password);
	/* (DIRECT IP's address line, typed as a password's) */
	if (h3o.address.on && (screen != _h3m_screen_browser || !h3o.direct_list))
		h3_net_password_close(&h3o.address);
	if (h3o.address.on)
		h3_net_password_keys(&h3o.address);
	for (input = 0; input < NUMBER_OF_H3M_INPUTS; input++)
	{
		if (!pressed((short)input, now) && scripted != input && !h3_pointer_take_press(&h3m_pointer, (short)input))
			continue;
		h3m_idle_since = now;
		/* (a password being typed: up and down change its caret's character, left and right move the caret, A tries it,
		B leaves the line; no other button is a menu's - the keyboard's X, E and Q are letters of it) */
		if (h3o.password.on || h3o.address.on)
		{
			struct h3_net_password *typed = h3o.password.on ? &h3o.password : &h3o.address;

			if (input == _h3m_up || input == _h3m_down)
				h3_net_password_letter(typed, (short)(input == _h3m_up ? 1 : -1));
			else if (input == _h3m_left || input == _h3m_right)
				h3_net_password_move(typed, (short)(input == _h3m_left ? -1 : 1));
			else if (input == _h3m_back)
				h3_net_password_close(typed);
			else if (input == _h3m_accept)
			{
				sound_play(accept() ? H3_MENU_SOUND_ACCEPT : H3_MENU_SOUND_ERROR);
				return;
			}
			else
				continue;
			sound_play(input == _h3m_back ? H3_MENU_SOUND_BACK : input == _h3m_left || input == _h3m_right ? H3_MENU_SOUND_CURSOR_HORIZONTAL :
				H3_MENU_SOUND_CURSOR);
			break;
		}
		switch (input)
		{
		/* (Halo 3's interface sounds, one for every action: the cursor's, A, B, Start, and the
		error's for what is not offered - h3_sound.c's stand-ins) */
		case _h3m_up:
		case _h3m_down:
		case _h3m_left:
		case _h3m_right:
			/* (the service tag being changed: left and right move the caret, up and down change its
			character - A to Z the first, 0 to 9 the others. A STAND-IN for the 360's keyboard) */
			if (h3m_tag_edit.on)
			{
				char *c = &h3p.service_tag[h3m_tag_edit.caret];

				if (input == _h3m_left || input == _h3m_right)
					h3m_tag_edit.caret = (short)((h3m_tag_edit.caret + (input == _h3m_left ? 3 : 1)) % 4);
				else if (h3m_tag_edit.caret == 0)
					*c = (char)('A' + (*c - 'A' + (input == _h3m_up ? 1 : 25)) % 26);
				else
					*c = (char)('0' + (*c - '0' + (input == _h3m_up ? 1 : 9)) % 10);
				sound_play(input == _h3m_left || input == _h3m_right ? H3_MENU_SOUND_CURSOR_HORIZONTAL : H3_MENU_SOUND_CURSOR);
				break;
			}
			/* (the EMBLEM pane's lists: left and right pick the list, up and down its icon - live on the
			card, the roster and the lobby's characters, saved when the pane is left) */
			if (screen == _h3m_screen_settings_emblem && emblem_lists_on() && !h3m.editing)
			{
				short column = h3m.focus[h3m.depth - 1] ? 1 : 0;
				struct h3m_spinner const *spinner = &h3m_spinners[_h3m_slot_emblem][column];

				if (input == _h3m_left || input == _h3m_right)
				{
					if ((input == _h3m_right) != (column == 1))
					{
						h3m.focus[h3m.depth - 1] = (short)!column;
						sound_play(H3_MENU_SOUND_CURSOR_HORIZONTAL);
					}
				}
				else if (spinner->count > 0)
				{
					short value = (short)(option_value(_h3m_slot_emblem, column) + (input == _h3m_up ? -1 : 1));

					if (value >= 0 && value < spinner->count)
					{
						*option_of(_h3m_slot_emblem, column) = value;
						h3p.appearance_chosen = TRUE;
						h3m_emblem_changed = TRUE;
						appearance_apply();
						textures_reload();
						sound_play(H3_MENU_SOUND_CURSOR);
					}
				}
				break;
			}
			/* (a row being changed: its spinner's option before or after, live on the lobby's characters) */
			if (h3m.editing)
			{
				short slot = pane_slot(screen), row = h3m.focus[h3m.depth - 1];
				struct h3m_spinner const *spinner = spinner_of(slot, row);

				if (spinner)
				{
					short delta = input == _h3m_up || input == _h3m_left ? -1 : 1;

					/* (the swatches: three across) */
					if (slot == _h3m_slot_colors && (input == _h3m_up || input == _h3m_down))
						delta = (short)(3 * delta);

					*option_of(slot, row) = (short)((option_value(slot, row) + delta + spinner->count) % spinner->count);
					h3m.edit_at = ui_now();
					h3m.edit_direction = delta;
					sound_play(H3_MENU_SOUND_CURSOR_HORIZONTAL);
					if (slot >= _h3m_slot_model)
					{
						h3p.appearance_chosen = TRUE;
						appearance_apply();
						/* (the emblem's picture - the card's, the roster's - made again as it changes) */
						if (slot == _h3m_slot_emblem || (slot == _h3m_slot_colors && row >= 3))
							textures_reload();
					}
				}
				break;
			}
			/* (a second column - System Link's HOST GAME / FIND GAME..., a type's variants -: up and down move in it, left
			back to the first) */
			if ((screen == _h3m_screen_network || screen == _h3m_screen_selection) && h3o.sub != NONE)
			{
				short count = (short)(screen == _h3m_screen_network ? (h3m.focus[h3m.depth - 1] == 0 ? 3 : 2) : 0);

				if (screen == _h3m_screen_selection && type_of_row(h3m.focus[h3m.depth - 1]) >= 0)
					while (count < 5 && h3m_types[type_of_row(h3m.focus[h3m.depth - 1])].variants[count])
						count++;
				if (input == _h3m_left)
					h3o.sub = NONE;
				else if ((input == _h3m_up || input == _h3m_down) && count > 0)
					h3o.sub = (short)((h3o.sub + (input == _h3m_up ? count - 1 : 1)) % count);
				sound_play(input == _h3m_left || input == _h3m_right ? H3_MENU_SOUND_CURSOR_HORIZONTAL : H3_MENU_SOUND_CURSOR);
				break;
			}
			/* (SELECT FILM: right moves into the category's films, left back; up and down move among the films) */
			if (screen == _h3m_screen_selection_film && (h3mf.sub != NONE || input == _h3m_right))
			{
				short category = h3m.focus[h3m.depth - 1], count = h3mf_category_count(category);

				if (input == _h3m_left)
					h3mf.sub = NONE;
				else if (input == _h3m_right && h3mf.sub == NONE && count > 0)
					h3mf.sub = h3mf_sub_of_chosen(category);
				else if ((input == _h3m_up || input == _h3m_down) && count > 0)
					h3mf.sub = (short)((h3mf.sub + (input == _h3m_up ? count - 1 : 1)) % count);
				sound_play(input == _h3m_left || input == _h3m_right ? H3_MENU_SOUND_CURSOR_HORIZONTAL : H3_MENU_SOUND_CURSOR);
				break;
			}
			/* (OPTIONS: left and right change the focused row's value) */
			if (screen == _h3m_screen_options && (input == _h3m_left || input == _h3m_right))
			{
				h3o_change(h3m.focus[h3m.depth - 1], (short)(input == _h3m_left ? -1 : 1));
				h3m.edit_at = ui_now();
				h3m.edit_direction = (short)(input == _h3m_left ? -1 : 1);
				sound_play(H3_MENU_SOUND_CURSOR_HORIZONTAL);
				break;
			}
			/* (left and right: a layout's spinner alone - its options are its screen's rows) */
			if (input == _h3m_left || input == _h3m_right)
			{
				if (screen != _h3m_screen_settings_button && screen != _h3m_screen_settings_stick)
					break;
				h3m.edit_at = ui_now();
				h3m.edit_direction = (short)(input == _h3m_left ? -1 : 1);
			}
			if (rows < 2)
				break;
			h3m.focus_before = h3m.focus[h3m.depth - 1];
			h3m.focus_at = ui_now();
			h3m.focus[h3m.depth - 1] = (short)((h3m.focus[h3m.depth - 1] + (input == _h3m_up || input == _h3m_left ? rows - 1 : 1)) % rows);
			sound_play(input == _h3m_left || input == _h3m_right ? H3_MENU_SOUND_CURSOR_HORIZONTAL : H3_MENU_SOUND_CURSOR);
			break;
		case _h3m_accept:
			sound_play(accept() ? H3_MENU_SOUND_ACCEPT : H3_MENU_SOUND_ERROR);
			return;
		case _h3m_start:
			/* (Start on the main menu or in a lobby: Halo 3's settings, as their legends say; on a pane: closed) */
			if (screen == _h3m_screen_main || H3M_IS_LOBBY(screen))
			{
				sound_play(H3_MENU_SOUND_START);
				screen_open(_h3m_screen_settings, 0);
				return;
			}
			if (H3M_IS_PANE(screen))
			{
				if (h3m.editing)
					back();
				sound_play(H3_MENU_SOUND_START);
				while (h3m.depth > 1 && H3M_IS_PANE(h3m.stack[h3m.depth - 1]))
					screen_close();
				return;
			}
			break;
		case _h3m_back:
			sound_play(H3_MENU_SOUND_BACK);
			back();
			return;
		/* (the custom games lobby's X: Edit Game Options - the host's; the joined machine's party leader sets them) */
		case _h3m_x:
			if ((screen == _h3m_screen_lobby && h3_net_mode() != H3_NET_JOINED) || screen == _h3m_screen_lobby_forge)
			{
				h3o_defaults();
				h3o.page = 0;
				h3o_rows_make(screen == _h3m_screen_lobby_forge);
				sound_play(H3_MENU_SOUND_ACCEPT);
				platform_log("h3 menu: edit game options");
				screen_open(_h3m_screen_options, 0);
				return;
			}
			if (screen == _h3m_screen_lobby)
				sound_play(H3_MENU_SOUND_ERROR);
			/* (SELECT FILM's X on a recent film: kept with the saved films - the button key's "film can be saved") */
			if (screen == _h3m_screen_selection_film)
			{
				sound_play(h3mf_save(h3mf_film_focused(h3m.focus[h3m.depth - 1])) ? H3_MENU_SOUND_ACCEPT : H3_MENU_SOUND_ERROR);
				return;
			}
			/* (COLORS: "Toggle Icon", its legend's - the emblem icon's second colour on or off) */
			if (screen == _h3m_screen_settings_colors && !h3m.editing)
			{
				emblem_icon_toggle();
				sound_play(H3_MENU_SOUND_ACCEPT);
			}
			break;
		/* (Y: the friends list) */
		case _h3m_y:
			if (h3s_open_friends(screen))
			{
				sound_play(H3_MENU_SOUND_ACCEPT);
				return;
			}
			break;
		/* (LB / RB: Change Teams, a team game's) */
		case _h3m_change_teams:
			/* (on the start menu: its other tab - HEADQUARTERS and SETTINGS, the 360's two at the main menu) */
			if ((screen == _h3m_screen_settings || screen == _h3m_screen_hq) && !h3m.editing)
			{
				short other = screen == _h3m_screen_hq ? _h3m_screen_settings : _h3m_screen_hq;

				screen_close();
				screen_open(other, 0);
				sound_play(H3_MENU_SOUND_CURSOR_HORIZONTAL);
				if (getenv("HALO_H3_MENU_LOG"))
					platform_log("h3 menu: the start menu's %s tab", other == _h3m_screen_hq ? "HEADQUARTERS" : "SETTINGS");
				break;
			}
			if (screen == _h3m_screen_lobby && h3o_lobby_teams())
			{
				boolean changed = h3_net_change_team();

				platform_log("h3 menu: change teams (%s)", changed ? "asked" : "no lobby game yet");
				sound_play(changed ? H3_MENU_SOUND_CURSOR_HORIZONTAL : H3_MENU_SOUND_ERROR);
			}
			break;
		}
	}
}

/* (h3_menu_update) a line typed - a password, an address -, or none (on: FALSE as the front end goes) */
static void h3m_text_field(boolean on)
{
	void platform_text_field(int typing);
	static boolean typing;

	if (on != typing)
	{
		typing = on;
		platform_text_field(typing);
	}
}

/* (halo2_mode.c, for ui_widget.c, each frame) the mouse while this front end is on the screen: TRUE when it took it.
On top of Halo 3's own focus and A (c_gui_list_widget::set_focused_item_index - the list's one focused item, its
scroll following -, c_gui_screen_widget::handle_controller_input_message and handle_focused_widget_selected - A on
the focused item, B backing out): a hover focuses the row under it as the d-pad would, a left click presses A on it
(on OPTIONS' value, left or right, as its arrows), a right click B, the wheel up and down (c_gui_list_widget::
handle_tab_direction). Nothing is pointed at while a row is being changed, a second column is in use or a line is
typed: the click is then that screen's A, as the pad's */
boolean h3_menu_pointer_take(struct halo_ui_pointer *pointer)
{
	struct h3_pointer_target const *t;
	boolean held, column;
	short screen, k;
	float ux;

	if (!h3_menu_scene() || !h3m.loaded || h3m.depth < 1 || !h3_pointer_shown(&h3m_pointer))
		return FALSE;
	screen = h3m.stack[h3m.depth - 1];
	held = h3m.editing || h3m_tag_edit.on || h3o.password.on || h3o.address.on ||
		((screen == _h3m_screen_network || screen == _h3m_screen_selection) && h3o.sub != NONE) ||
		(screen == _h3m_screen_settings_emblem && emblem_lists_on());
	/* (a second column in use: its rows are pointed at - a hover moves in it, a click is A on the row under it and
	nothing anywhere else, where it was A on the column's focused row whatever it was on) */
	column = (screen == _h3m_screen_network || screen == _h3m_screen_selection) && h3o.sub != NONE;
	if (column && pointer->moved && (t = h3_pointer_at(&h3m_pointer, pointer->x, pointer->y, NULL)) != NULL && t->kind == 1 &&
		h3o.sub != (short)t->value)
	{
		h3o.sub = (short)t->value;
		sound_play(H3_MENU_SOUND_CURSOR);
	}
	if (pointer->moved && !held && (t = h3_pointer_at(&h3m_pointer, pointer->x, pointer->y, NULL)) != NULL &&
		h3m.focus[h3m.depth - 1] != (short)t->value)
	{
		h3m.focus_before = h3m.focus[h3m.depth - 1];
		h3m.focus_at = ui_now();
		h3m.focus[h3m.depth - 1] = (short)t->value;
		sound_play(H3_MENU_SOUND_CURSOR);
	}
	if (pointer->left_clicks)
		h3_pointer_dump(&h3m_pointer, "360", pointer->click_x, pointer->click_y);
	if (pointer->left_clicks)
	{
		t = h3_pointer_at(&h3m_pointer, pointer->click_x, pointer->click_y, &ux);
		if (column)
		{
			if (t && t->kind == 1)
			{
				h3o.sub = (short)t->value;
				h3_pointer_press(&h3m_pointer, _h3m_accept);
			}
		}
		/* (a line being typed: a click does not enter it - it tried a half-typed password or address wherever it
		landed -, as the stand-in's rows take none; Enter does, a right click backs out) */
		else if (h3o.password.on || h3o.address.on)
			;
		else if (held)
			h3_pointer_press(&h3m_pointer, _h3m_accept);
		else if (t)
		{
			int step = h3_pointer_arrow_step(t, ux);

			if (h3m.focus[h3m.depth - 1] != (short)t->value)
			{
				h3m.focus_before = h3m.focus[h3m.depth - 1];
				h3m.focus_at = ui_now();
				h3m.focus[h3m.depth - 1] = (short)t->value;
			}
			h3_pointer_press(&h3m_pointer, step < 0 ? _h3m_left : step > 0 ? _h3m_right : _h3m_accept);
		}
	}
	if (pointer->right_clicks)
		h3_pointer_press(&h3m_pointer, _h3m_back);
	for (k = 0; k < ABS(pointer->wheel_steps) && k < 4; k++)
		h3_pointer_press(&h3m_pointer, pointer->wheel_steps > 0 ? _h3m_up : _h3m_down);
	h3_pointer_used(pointer);
	return TRUE;
}

int h3_menu_draw(void)
{
	float width, height;
	short screen;

	if (!h3_menu_scene())
		return FALSE;
	h3m_load();
	if (!h3m.loaded)
		return FALSE;
	width = (float)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	height = (float)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	if (width < 16.0f || height < 16.0f)
		return FALSE;
	/* (the interface waits for the scene. The level's first frames are drawn before its scene
	is - the frame pass's meter reads no light -, and the interface stood over black for them: now
	nothing is drawn till the scene is in the frame (h3_frame_scene_lit), a second and a half at the
	most; without the frame pass, at once. HALO_H3_MENU_WAIT=0: as before) */
	{
		extern unsigned long halo_map_generation;
		static unsigned long generation = 0xFFFFFFFFUL, since;

		if (generation != halo_map_generation)
		{
			generation = halo_map_generation;
			since = system_milliseconds();
		}
		if (h3_frame_enabled() && !h3_frame_scene_lit() && system_milliseconds() - since < 1500 &&
			!(HALO_ENV_TICK("HALO_H3_MENU_WAIT") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_WAIT"))))
		{
			return TRUE;
		}
	}
	h3m_scale = width / (float)H3M_FRAME_WIDTH < height / (float)H3M_FRAME_HEIGHT ? width / (float)H3M_FRAME_WIDTH : height / (float)H3M_FRAME_HEIGHT;
	h3m_left = 0.5f * (width - h3m_scale * (float)H3M_FRAME_WIDTH);
	h3m_top = 0.5f * (height - h3m_scale * (float)H3M_FRAME_HEIGHT);
	h3m_scale_y = h3m_scale;
	{
		float sx = width / (float)H3M_FRAME_WIDTH, sy = height / (float)H3M_FRAME_HEIGHT;

		if (sy > sx && sy < sx * 1.02f && !(HALO_ENV_TICK("HALO_H3_MENU_FILL") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_FILL"))))
		{
			h3m_scale_y = sy;
			h3m_top = 0.0f;
		}
	}
	h3m_view_width = width;
	h3m_view_height = height;
	h3_pointer_begin(&h3m_pointer, width, height);
	screen = h3m.stack[h3m.depth - 1];
	extra_reset();
	/* (the scene's lightning and digging beams, under the interface: h3_menu_scene.c) */
	h3_menu_scene_draw();
	/* (the scenes cross-faded: when the scene under the interface changes - the main menu's to a
	lobby's, back -, the last frame of the one before is drawn over the new one, fading out in
	H3M_CROSSFADE_MS under the screens' own transition; before, the camera cut under the black
	curtain's blink. The frame is kept each frame no fade runs. A STAND-IN's length: no 360 capture
	of a transition was found. HALO_H3_MENU_CROSSFADE=0: the cut; HALO_H3_MENU_CROSSFADE_MS) */
	if (halo_screen_hold_pass && !(HALO_ENV_TICK("HALO_H3_MENU_CROSSFADE") && !atoi(HALO_ENV_TICK("HALO_H3_MENU_CROSSFADE"))) && animations_on())
	{
		static short scene_before = NONE - 2;
		static unsigned long fade_at;
		static boolean fading;
		short scene = scene_of_stack();
		unsigned long now = ui_now();
		long length = HALO_ENV_TICK("HALO_H3_MENU_CROSSFADE_MS") ? atol(HALO_ENV_TICK("HALO_H3_MENU_CROSSFADE_MS")) : H3M_CROSSFADE_MS;

		if (scene != scene_before)
		{
			fading = scene_before != NONE - 2 && length > 0;
			fade_at = now;
			scene_before = scene;
		}
		if (fading && (long)(now - fade_at) >= length)
			fading = FALSE;
		if (fading)
		{
			float t = (float)(long)(now - fade_at) / (float)length;

			/* (eased: slow at both ends) */
			halo_screen_hold_pass(0, 1.0f - t * t * (3.0f - 2.0f * t));
		}
		else
			halo_screen_hold_pass(1, 0.0f);
	}
	{
		unsigned long now = ui_now();
		short top = (short)(h3m.depth - 1), k;
		boolean frame = h3m.screens[_h3m_screen_start_menu].read &&
			!(HALO_ENV_TICK("HALO_H3_START_MENU_FRAME") && !atoi(HALO_ENV_TICK("HALO_H3_START_MENU_FRAME")));
		boolean leaving;

		if (h3m.leaving != NONE && (!animations_on() || (long)(now - h3m.leaving_at) >= H3M_LEAVE_MS))
			h3m.leaving = NONE;
		leaving = h3m.leaving != NONE;
		memset(&h3m_phase, 0, sizeof(h3m_phase));
		h3m_phase.now = now;
		/* (a screen over a lobby: the lobby under it, as it stands) */
		if (H3M_IS_OVERLAY(screen) && top > 0)
		{
			/* (the friends screens over FRIENDS: the one under it, h3_menu_social.inc) */
			short under = h3s_under(top);

			h3m_phase.at = h3m_phase.shown = h3m.at[under];
			h3m_phase.back = h3m.revealed[under];
			screen_draw(h3m.stack[under], h3m.focus[under]);
		}
		h3m_phase.at = h3m_phase.shown = h3m.at[top];
		h3m_phase.back = h3m.revealed[top];
		h3m_phase.wait = leaving && !h3m.leaving_over;
		/* (a settings pane: the start menu's frame under it - its backgrounds, blur, the player's
		name and emblem -, shown with the first pane open and standing while the panes change;
		HALO_H3_START_MENU_FRAME=0: not) */
		if (H3M_IS_PANE(screen) && frame)
		{
			unsigned long pane_at = h3m_phase.at;
			boolean pane_back = h3m_phase.back, pane_wait = h3m_phase.wait;

			for (k = top; k >= 0 && H3M_IS_PANE(h3m.stack[k]); k--)
				h3m_phase.at = h3m_phase.shown = h3m.at[k], h3m_phase.back = FALSE;
			if (leaving && H3M_IS_PANE(h3m.leaving) && h3m.leaving_shown < h3m_phase.at)
				h3m_phase.at = h3m_phase.shown = h3m.leaving_shown;
			h3m_phase.wait = pane_wait && !H3M_IS_PANE(h3m.leaving);
			screen_draw(_h3m_screen_start_menu, 0);
			h3m_phase.at = h3m_phase.shown = pane_at;
			h3m_phase.back = pane_back;
			h3m_phase.wait = pane_wait;
		}
		h3m_phase.top = TRUE;
		screen_draw(screen, h3m.focus[top]);
		/* (the screen leaving, over it: its transition out, the curtain) */
		if (leaving)
		{
			h3m_phase.top = FALSE;
			h3m_phase.wait = FALSE;
			h3m_phase.out = TRUE;
			h3m_phase.back = h3m.leaving_back;
			h3m_phase.at = h3m.leaving_at;
			h3m_phase.shown = h3m.leaving_shown;
			if (H3M_IS_PANE(h3m.leaving) && !H3M_IS_PANE(screen) && frame)
				screen_draw(_h3m_screen_start_menu, 0);
			screen_draw(h3m.leaving, h3m.leaving_focus);
		}
		memset(&h3m_phase, 0, sizeof(h3m_phase));
		h3m_phase.now = now;
	}
	return TRUE;
}

/* (Halo 3's loading screen: its pictures, words and fonts are the menus') */
#include "h3_loading_ui.inc"

#endif
