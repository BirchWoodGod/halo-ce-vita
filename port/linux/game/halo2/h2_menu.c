/* The medal page's rule here is checked against Kirk's Halo 2
decompilation (Halo 2: kirklandsig/halo2-decompiled, src/ paths; credit KirkLazarus
and contributors) and matches it: menus_and_screens/postgame_statistics.cpp:1364
(up to k_shown_medal_limit 8 names, from the highest medal kind down) and
:735-743 postgame_statistics_build_rows (the chains' and the sprees' highest alone). Retail's report has
six tabs (k_postgame_tab_count, postgame_statistics.cpp:162), an accuracy
tab among them. The other rules listed here are not yet checked against it;
each is kept as it is until it is, or until it is observed - the real game
(MCC, or the H2EK's tag test run as a program) against this port on the
retail maps.
  - the postgame report's screen: a tab bar over the pages (team stats
        first in a team game; player, kill, pvp - against the focused row's
        player -, medal stats), each page's columns as listed below, a
        player who left in grey. Observe: MCC's (or the Xbox's) postgame
        carnage report after a custom game, page by page; the string ids are
        the map's own postgame string list.
  - the medal page: up to eight medals from the highest kind down, the
        chains' and the sprees' highest alone. Observe: an MCC carnage
        report of a player with several chains and sprees.
  - Oddball's two columns: kills_on_ball (the carrier killed) and
        kills_from_ball (a kill with the ball). Observe: an MCC Oddball
        game's report against its kill feed. */

/*
H2_MENU.C

Halo 2's main menu (h2_menu.h): with the dev switch on (HALO_H2_MENU=1)
this engine's main menu asks once for the main menu's level (the player's
mainmenu.map, made by h2_level.c), whose scripts fly the camera through
its scene (h2_scripts.c gives them camera_control and camera_set there);
over it, in place of the HUD, the screens the level's menu file keeps
(h2_menu_make.c) are drawn: their bitmaps (the scrolling tracks, the
title, the ornaments), their lists of items in the list skins' bitmaps and
fonts, the focused one lit as the skin's item animations light it, its
description where the screen shows one. The controller (or the arrow
keys, Enter and Escape) moves the focus, chooses and goes back: CAMPAIGN
opens the difficulty, then the level select, whose level is started
(main_set_difficulty, main_set_map_name: the campaign levels' load);
SETTINGS opens the settings screen, whose items are logged; B on the main
menu goes back to this engine's main menu.

Halo 2's units: the screen's centre the origin, y up, 960 units the
screen's height (MCC's two to an Xbox pixel) - the width as wide as the
screen's shape makes it; a bitmap's or a font's texel one unit. A screen's
bitmap hangs down from its top-left (the settings screen's upper-left
ornament ul_06 at y 350, its bottom-right br_03 at -50); a list skin's
stands up from its point (the default skin's item background at -4, its
words' bounds -8 to 38 over it); a text's bounds are top, left, bottom,
right; a list's items go down from its point, the first's there, each the
skin's words' height below the one before.
*/

/* ---------- headers */

#include "halo_console_features.h"
#include "halo_port_features.h"
#include "cseries.h"
#include "h2_map_source.h"
#include "h2_menu.h"
#include "h2_emblem.h"
#include "h2_nameplate.h"
#include "player_models.h"
#include "../title_profile.h"
#include "../appearance_sync.h"
#include "game/game.h"
#include "input/input.h"
#include "interface/ui_widget.h"
#include "main/main.h"
#include "rasterizer/rasterizer.h"
#include "render/render.h"
#include "scenario/scenario.h"
#include "tag_files/tag_groups.h"
#include "bitmaps/bitmap_group.h"
#include "tag_files/tag_files.h"
#include "cseries_windows.h"
#include "camera/observer.h"
#include "h2_sound.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"
#include "sound/sound_manager.h"
#include "cache/cache_files.h"
#include "h2_cache.h"
#include "h2_level.h"
#include "h2_hud.h"
#include "h2_build_heap.h"
#include "h2_font.h"
#include "scenario/scenario_definitions.h"
#include "interface/player_ui.h"
#include "saved games/player_profile.h"
#include "../../src/controller_layout.h"
#include "h2_map_picture.h"
#include "h2_campaign.h"
#include "h2_progress.h"
#include "rasterizer/rasterizer_cinematics.h"
#include "networking/network_game_globals.h"
#include "saved games/game_state.h"
#ifdef HALO_HANDHELD_PROMPT_BUTTONS
#include "../hud_buttons.h"
#endif
#include "h2_scripts.h"
#include "custom_edition_maps.h"
#include "interface/ui_widget.h"
#include "game/players.h"
#include "game/game_engine.h"
#include "game/game_modes.h"
#include "network_rules.h"
#include "../../src/p2p.h"
#include "../../src/delta_services/delta_services.h"
#include "../../src/delta_services/delta_social.h"
#include "../../src/delta_services/delta_presence.h"
#include "../../src/delta_services/delta_config_files.h"
#include "../../src/delta_services/adapters/delta_adapters.h"
#include "titles.h"
#include "lang.h"
#include "h2_party.h"
#include "h2_match.h"
#include "h2_voice.h"

void browser_presence_activity(int title, int activity, int lobby);
void browser_presence_detail(int title, char const *members);
void browser_presence_voice(int on);
#include "units/units.h"
#include "networking/network_game_manager.h"
#include "networking/network_client_manager.h"
#include "networking/network_server_manager.h"
#include "rasterizer/xbox/rasterizer_xbox_hardware_bitmaps.h"
#include "bitmaps/bitmaps.h"
/* (System Link's AVAILABLE GAMES - the engine's own system
link search and join) */
#include "bungie_net/network/transport.h"
#include "bungie_net/network/transport_endpoint_winsock.h"
#include "networking/network_game_protocol.h"

#include <math.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
/* (after the game's own headers: source/networking/network_connection.h
shares its guard) */
#include "network_connection.h"
/* (port, Halo 2 mode: offline, and what Ark's build named otherwise) */
#include "halo2_menu_port.h"
#include "halo2_mode.h"
#include "halo_ui_pointer.h"
#ifdef HALO_LINUX
#include "render_epoch.h" /* HALO_ENV_ONCE */
#endif

char const *h2_maps_directory(void);
void h2_level_folder_file(char const *file, char *path, long path_size);

void platform_log(char const *format, ...);

/* ---------- constants */

enum
{
	/* (the stick: past this a push, repeated while held; let go only back
	under the second, so a stick resting near the first is not pressed
	again and again) */
	H2_MENU_STICK_PUSH = 20000,
	H2_MENU_STICK_LET_GO = 12000,
	H2_MENU_REPEAT_FIRST_MS = 400,
	H2_MENU_REPEAT_MS = 150,
	/* (the blend functions: this engine's alpha blend and multiply) */
	H2_MENU_FRAMEBUFFER_ALPHA_BLEND = 0,
	H2_MENU_FRAMEBUFFER_MULTIPLY = 1,
	H2_MENU_STACK = 8,
};

enum
{
	_h2_menu_up = 0,
	_h2_menu_down,
	_h2_menu_accept,
	_h2_menu_back,
	/* (the virtual keyboard's left and right; Xbox Live's Y: join by code) */
	_h2_menu_left,
	_h2_menu_right,
	_h2_menu_y,
	_h2_menu_x,
	NUMBER_OF_H2_MENU_INPUTS
};

/* ---------- globals */

static struct
{
	long scenario_index;        /* the level the file was read for (NONE none) */
	boolean loaded;
	struct h2_menu_file *file;
	long bitmap_tags[H2_MENU_MAXIMUM_BITMAPS];
	long bitmap_other_tags[H2_MENU_MAXIMUM_BITMAPS];
	long font_tags[H2_MENU_MAXIMUM_FONTS];
	/* the screens open (the top the one drawn) and each one's focus */
	short stack[H2_MENU_STACK];
	short depth;
	long focus[H2_MENU_SCREENS];
	short difficulty;           /* (the difficulty chosen: the level select's) */
	char level[96];             /* (the level chosen: its difficulty next) */
	short game_kind;            /* (multiplayer: 0 split screen, 1 system link, 2 Create Party) */
	char variant[32];           /* (the game type chosen: this engine's variant) */
	unsigned long focus_time;   /* (when the focus came to it: its animation) */
	unsigned long open_time;    /* (when the screen on top opened: its elements' animations in) */
	boolean attract_shown;      /* (the attract screen shown this run) */
	short closing;              /* (the screen just left - closed or covered -: its animations out; NONE) */
	unsigned long close_time;
	unsigned long start_time;
	boolean held[NUMBER_OF_H2_MENU_INPUTS];
	unsigned long next_repeat[NUMBER_OF_H2_MENU_INPUTS];
	boolean asked;              /* (the main menu asked for the level once) */
	boolean leaving;
	boolean pause;              /* (a Halo 2 level's: its pause open) */
	boolean lobby_loading;      /* (the main menu's file read for the lobby, its art file's images) */
	boolean lobby;              /* (the pregame lobby drawn over this engine's) */
	boolean lobby_seen;         /* (... since the game was started from this menu) */
	short lobby_tab;            /* (0 START GAME, 1 GAME SETUP) */
	short reopen;               /* (the screen this menu opens at when asked again: NONE the main one) */
	boolean pause_paused;       /* (... and it paused the game's time: the campaign's) */
	boolean pause_release;      /* (... and it just closed: the player's controls wait for its press to be let go) */
	char const *pause_fallback; /* (this engine's pause screen to open, between frames: Settings) */
	boolean returning;          /* (a game started here: this menu again after it) */
	boolean outside_join;       /* (a join begun outside this menu, its player not yet in: h2_menu_outside_join_update) */
	boolean outside_joined;     /* (this menu's game was joined from outside it: its main menu after, not a screen of its own) */
	unsigned long outside_since; /* (when that join began: given up if no client comes) */
	boolean outside_client;     /* (its network client was seen) */
	boolean outside_landed;     /* (its client reached the game's lobby or the game) */
	boolean away;               /* (... and that game since begun) */
	/* (Project Ark's game hub, menu_functions.c: HALO 2 picked there asks
	for this menu as the dev switch does; its B then goes back to the hub) */
	boolean hub;                /* (asked for by the hub, this run) */
	boolean hub_now;            /* (... just now: the main menu's wait skipped) */
	boolean hub_return;         /* (B on the main menu: the hub wanted again; taken by the hub) */
	char map[96];               /* (the multiplayer map chosen last: a split screen game's lobby again after it) */
	boolean lobby_again;        /* (... asked for once after the game) */
	/* (a split screen game's other players - controllers 2 to 4 -, as they
	were in the game: this engine's main menu, come up after the game,
	takes every player out of multiplayer and off their profile, and the
	lobby asked for again had the first player alone; the lobby shown
	again asks its host for them) */
	boolean split_playing[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	long split_profile_index[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	struct player_profile split_profile[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	boolean split_rejoin;       /* (... to be put back in the next lobby shown) */
	unsigned long split_rejoin_time; /* (... when they were last asked for) */
} h2_menu = { NONE };

/* (each frame of a split screen game) who plays it beside the first player,
and on which profile; as the first player found them: END GAME takes the
first player out first */
static void h2_menu_split_players_note(void)
{
	short controller;

	if (local_player_get_player_index(0) == NONE)
		return;
	for (controller = 1; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		h2_menu.split_playing[controller] = local_player_get_player_index(controller) != NONE;
		if (h2_menu.split_playing[controller])
		{
			h2_menu.split_profile_index[controller] = player_ui_get_active_player_profile_index(controller);
			player_ui_get_active_player_profile(controller, &h2_menu.split_profile[controller]);
		}
	}
}

static void h2_menu_split_players_forget(void)
{
	short controller;

	h2_menu.split_rejoin = FALSE;
	h2_menu.split_rejoin_time = 0;
	for (controller = 0; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
		h2_menu.split_playing[controller] = FALSE;
}

/* whether the controller's player of this machine is in the game */
static boolean h2_menu_split_player_in(struct network_game const *game, short controller)
{
	short machine_index = network_game_client_get_local_machine_index();
	short k;

	for (k = 0; machine_index != NONE && k < (short)NUMBEROF(game->players); k++)
	{
		if (network_player_is_valid(&game->players[k]) && (short)game->players[k].machine_index == machine_index &&
			(short)game->players[k].controller_index == controller)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* (each frame of the split screen lobby shown again after a game) the game's
other players asked for again, on their profiles, once the first player is
in: as their START pressed in the lobby asks for them. Done when all are in */
static void h2_menu_split_players_rejoin(unsigned long now)
{
	void *client = global_network_game_client_get();
	struct network_game *game = network_game_get_game();
	short state_data;
	short controller;
	boolean waiting = FALSE;

	if (!client || !game || network_game_client_get_state(client, &state_data) != 2 || !h2_menu_split_player_in(game, 0))
		return;
	for (controller = 1; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		if (!h2_menu.split_playing[controller] || h2_menu_split_player_in(game, controller))
			continue;
		waiting = TRUE;
		/* (asked once a second until the host has them) */
		if (h2_menu.split_rejoin_time && (long)(now - h2_menu.split_rejoin_time) < 1000)
			continue;
		player_ui_set_active_player_profile(controller, h2_menu.split_profile_index[controller],
			&h2_menu.split_profile[controller]);
		platform_log("h2 lobby: split screen player %d asked for again (%s)", controller + 1,
			network_game_client_add_player(client, controller) ? "sent" : "not sent");
	}
	if (!waiting)
	{
		platform_log("h2 lobby: the split screen game's players are in the lobby again");
		h2_menu_split_players_forget();
	}
	else if (!h2_menu.split_rejoin_time || (long)(now - h2_menu.split_rejoin_time) >= 1000)
		h2_menu.split_rejoin_time = now ? now : 1;
}

/* (join by code: the virtual keyboard's - h2_menu_keyboard_update -) */
static struct
{
	char code[40];              /* the letters and digits typed (no dash), at most 8 (a clan's name: 32) */
	boolean naming;             /* (Rename Player: a profile name typed instead, at most 11) */
	char hint[96];              /* (our words under it: what to type, why DONE did not join) */
	char error[256];            /* the error dialog's words */
	boolean looking_up;         /* (a code joined from here: its lookup watched at this engine's menus) */
	unsigned long looked_up_at;
	boolean held_keys[64];
	boolean capitals, shifted;  /* (a name: CAPS LOCK held, SHIFT for one letter) */
	boolean then_browse;        /* (the beta's XBOX LIVE: the games' list once named) */
	long cursor;                /* (where the next letter goes: a place in code) */
	boolean selected;           /* (the name as it was, selected: the first letter typed replaces it, as the Xbox's) */
	boolean typing;             /* (the PC's keys this screen's text, platform_text_field's) */
} h2_menu_keyboard;

/* (Delta in Halo 2's own screens - h2_menu_social_fill -: the player its
options act on, the action out, the invites offered, SIGN IN's answer) */
static struct
{
	/* the player the options act on */
	char handle[DELTA_SOCIAL_HANDLE_SIZE];
	char name[DELTA_SOCIAL_NAME_SIZE];
	char status[DELTA_SOCIAL_STATUS_SIZE];
	char invite[DELTA_SOCIAL_INVITE_ID_SIZE];
	int invite_title;
	int title;
	unsigned flags;
	/* an action out: which, and since when */
	boolean busy;
	int act;
	unsigned long since;
	/* a join of a friend in another title, once the player said yes */
	int other_title;
	/* the invites offered this run (by their IDs), the one asked about */
	char offered[8][DELTA_SOCIAL_INVITE_ID_SIZE];
	int offered_next;
	struct delta_social_invite asked;
	/* SIGN IN: answered this run, and Don't sign in chosen */
	boolean signin_decided;
	boolean signed_out;
	/* the keyboard types a friend's handle (ADD FRIEND) */
	boolean adding;
	/* the friends list opened over the pregame lobby (the menu's depth
	under it) */
	boolean over_lobby;
	short lobby_depth;
	/* who the lobby this copy hosts takes (DELTA_LOBBY_*, OPEN by default) */
	int lobby_privacy;
} h2_menu_social = { .lobby_privacy = DELTA_LOBBY_OPEN };

/* (PROFILE NAME typed with no profile to keep it in: this run's) */
static char h2_menu_name_this_run[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH];

/* the name Halo 2's profile plays under: the one typed at PROFILE NAME,
kept with the profile for Halo 2 (title_profile.c), else the profile's own -
Halo's -, else "Player" */
static void h2_menu_profile_name(char *name, size_t size)
{
	if (h2_menu_name_this_run[0])
		snprintf(name, size, "%s", h2_menu_name_this_run);
	else if (!title_profile_name_get(player_models_first_profile(), TITLE_PROFILE_HALO2, name, size))
		snprintf(name, size, "%s", "Player");
}

/* (the tint's scale: Halo 2's desaturate template brightens what it
tints; this engine's filter multiplies the scene's grey by the tint) */
#define H2_MENU_GRADE_SCALE 2.0f
/* (and each channel's: the chosen value, the darker blue - the scene's
mean about 9, 16, 35 over the loop, as the Xbox's -, over Halo 2
Vista's paler grey-blue (its median 29, 40, 64: 1.34, 1.37, 1.21 here).
Matched to the retail game over its six scene
frames once the scene's patchy fog was drawn (h2_level.c,
sky_atmospheric_fog) - red was 0.36 stop under, blue 0.28 over with 0.48,
0.7, 0.82) */
#define H2_MENU_GRADE_RED 0.61f
#define H2_MENU_GRADE_GREEN 0.7f
#define H2_MENU_GRADE_BLUE 0.67f

/* the game shell's background (game_shell_background: its frame 1303
texels high, at 654, its bars' middles 97 and 1092 texels down, at a
scale of 1.078) drawn at this of the menu's scale - its bars then at the
screen's top and bottom, where Halo 2 has them (the Xbox's, 4:3) -, and
those bars' middles in units: the header in the top one, the button key
in the bottom one, H2_MENU_BAR_INSET from the screen's sides */
#define H2_MENU_BACKGROUND_SCALE 0.775f
/* (the game shell's screens: over its background, their header and
button key in its bars - not the main menu, not a level's pause) */
#define H2_MENU_SHELL_SCREEN(index) (((index) != H2_MENU_SCREEN_MAIN && (index) < H2_MENU_SCREEN_MP_PAUSE) || \
	(index) == H2_MENU_SCREEN_SUBTITLES || ((index) >= H2_MENU_SCREEN_VIBRATION && (index) < H2_MENU_SCREENS))
#define H2_MENU_TOP_BAR_Y 426.0f
#define H2_MENU_BOTTOM_BAR_Y (-405.0f)
#define H2_MENU_BAR_INSET 150.0f
/* (the highest a screen's own bitmaps and list reach under the top bar) */
#define H2_MENU_CONTENT_TOP 375.0f
/* (the lobby's scale: 1200 units its height, not 960) */
#define H2_MENU_LOBBY_SCALE 0.8f
/* (the full-screen dialogs - the game and map select -: Halo 2's lobby
versions of them, as the Xbox's show them: no frame bars, their header and
button key inside their own frame) */
/* (the main menu behind a dialog: faint, as the Xbox's - the files say
nothing of it) */
#define H2_MENU_BEHIND_DIALOG_FADE 0.18f
#define H2_MENU_VISTA_MAIN_SCALE 0.79f
/* (the longest of the files' transitions out: a closed screen drawn so long) */
#define H2_MENU_CLOSING_MS 600
#define H2_MENU_DIALOG_SCREEN(index) ((index) == H2_MENU_SCREEN_GAME_SELECT || (index) == H2_MENU_SCREEN_MAP_SELECT)
/* (the Xbox's own files - 640x480 screens, 2 units a pixel -
laid out as the Xbox shows them, from public captures of the retail game
(captures of its menus): every screen at the files' own size, the game
shell's frame filling the screen - on a wider one stretched across it, as
the Xbox's widescreen mode does, its contents not -, a screen's header in
the frame's top bar (its left 50 pixels in, its middle 43 down) and its
button key in the bottom one (its right end 48 pixels in, 437 down); a
setting's popup - its small dialog - over the screen it was opened from,
faint, its header and button key inside the dialog. MCC's (Halo 2 Vista's)
files keep Vista's layout. HALO_H2_MENU_XBOX_LAYOUT=0: Vista's for both.) */
#define H2_MENU_XBOX_BAR_Y 394.0f
#define H2_MENU_XBOX_BAR_LEFT (-540.0f)
#define H2_MENU_XBOX_BAR_RIGHT 544.0f
#define H2_MENU_XBOX_BEHIND_POPUP_FADE 0.3f
/* (APPEARANCE: the emblem's square and a colour row's swatch, in units -
the square's left and top, the swatch from its row's point) */
#define H2_MENU_APPEARANCE_EMBLEM_LEFT (-540.0f)
/* (square, 128 by 128 pixels from 33 down, as the console's
captures (DSpjdJPnRxw) and an emulator's of a full background show it - the earlier
128 by 83 was a "Top and Bottom" background's middle, its bands unseen) */
#define H2_MENU_APPEARANCE_EMBLEM_TOP 335.0f
#define H2_MENU_APPEARANCE_EMBLEM_SIZE 256.0f
#define H2_MENU_APPEARANCE_EMBLEM_TALL 256.0f
#define H2_MENU_APPEARANCE_SWATCH_LEFT 538.0f
#define H2_MENU_APPEARANCE_SWATCH_TOP 60.0f
#define H2_MENU_APPEARANCE_SWATCH_WIDE 88.0f
#define H2_MENU_APPEARANCE_SWATCH_TALL 36.0f
/* (a colour row's value: left of its swatch) */
#define H2_MENU_APPEARANCE_VALUE_SHIFT (-104.0f)
/* (APPEARANCE's choosers - CHOOSE COLOR, CHOOSE PLAYER EMBLEM,
CHOOSE EMBLEM BACKGROUND, PLAYER MODEL: each a dialog of its own over
APPEARANCE's lower half, in its list's place, the emblem, the name bar and
the help text above it left as they are - the retail game's, public
captures) */
#define H2_MENU_CHOOSER_SCREEN(index) ((index) >= H2_MENU_SCREEN_CHOOSE_COLOR && (index) <= H2_MENU_SCREEN_CHOOSE_MODEL)
/* (a colour's swatch in CHOOSE COLOR's rows, from the row's point, in units) */
#define H2_MENU_CHOOSER_SWATCH_LEFT 30.0f
#define H2_MENU_CHOOSER_SWATCH_TOP 66.0f
#define H2_MENU_CHOOSER_SWATCH_WIDE 100.0f
#define H2_MENU_CHOOSER_SWATCH_TALL 44.0f
/* (a paused game under its pause: half black - window_manager_render's
fill, 0x7F000000 - Kirk's Halo 2 decompilation, window_manager.cpp) */
#define H2_MENU_PAUSE_FILL_ALPHA (127.0f / 255.0f)
/* (the choice dialog - error_dialog_ok_cancel -: its title's line, in
units, at the top of the screen's one words' box, its message under it) */
#define H2_MENU_CONFIRM_TITLE_HEIGHT 60
/* (a player row's bar: its player's colour at this strength) */
#define H2_MENU_ROW_TINT 0.8f
#define H2_MENU_POPUP_SCREEN(index) ((index) == H2_MENU_SCREEN_LOOK_SENSITIVITY || (index) == H2_MENU_SCREEN_INVERT_LOOK || \
	(index) == H2_MENU_SCREEN_VIBRATION || (index) == H2_MENU_SCREEN_SUBTITLES || \
	(index) == H2_MENU_SCREEN_AUTO_CENTER)

/* ---------- private code */

boolean h2_menu_wanted(void)
{
	static int wanted = -1;

	if (wanted < 0)
	{
		char const *value = getenv("HALO_H2_MENU");

		wanted = value && *value && strcmp(value, "0") != 0;
	}
	/* (port: Halo 2 mode's front end is Halo 2's own - halo2_mode.c -, where
	its map source's is read: else this engine's menus) */
	return (wanted != 0 || h2_menu.hub || halo2_mode_active()) && h2_menu_available();
}

boolean h2_menu_dev_switch(void)
{
	char const *value = getenv("HALO_H2_MENU");

	return value && *value && strcmp(value, "0") != 0;
}

/* (the hub) whether the player's files hold Halo 2's main menu: the maps
folder's mainmenu.map and shared.map, Halo 2's (the Xbox's or MCC's cache
header); looked at once, as the maps folder is set for the run */
boolean h2_menu_available(void)
{
	static int available = -1;

	if (available < 0)
	{
		char path[1024];
		char const *directory = h2_maps_directory();
		boolean menu, shared;

		snprintf(path, sizeof(path), "%smainmenu.map", directory);
		menu = h2_cache_file_is_halo2(path);
		snprintf(path, sizeof(path), "%sshared.map", directory);
		shared = h2_cache_file_is_halo2(path);
		available = menu && shared;
		/* (a map source whose front end is not read yet - the Xbox's -:
		this engine's menus, Halo 2's maps in their list) */
		snprintf(path, sizeof(path), "%smainmenu.map", directory);
		if (available && !h2_map_source_file_supports(path, _h2_map_subsystem_front_end))
		{
			platform_log("h2 menu: Halo 2's main menu in %s is not read for its map source yet: this engine's menus", directory);
			available = 0;
		}
		platform_log("h2 menu: Halo 2's main menu %s in %s (mainmenu.map %s, shared.map %s)",
			available ? "found" : "not found", directory, menu ? "Halo 2's" : "none", shared ? "Halo 2's" : "none");
	}
	return available > 0;
}

void h2_menu_hub_request(void)
{
	if (!h2_menu_available())
	{
		platform_log("h2 menu: the hub asked for Halo 2's main menu, whose files are not there");
		return;
	}
	/* (MCC's maps without textures.dat: nothing of Halo 2 can be made - the
	hub's card says so -, so not asked for: h2_level_textures_missing) */
	if (h2_level_textures_missing())
	{
		platform_log("h2 menu: the hub asked for Halo 2's main menu: no textures.dat, not asked for");
		return;
	}
	/* (a join from outside this menu under way: its main menu after that
	game, h2_menu_join_from_outside) */
	if (h2_menu.outside_join)
	{
		platform_log("h2 menu: the hub asked for Halo 2's main menu: a join under way, asked for after its game");
		return;
	}
	h2_menu.hub = TRUE;
	h2_menu.hub_now = TRUE;
	h2_menu.hub_return = FALSE;
	h2_menu.asked = FALSE;
	h2_menu.returning = FALSE;
	h2_menu.away = FALSE;
	h2_menu.scenario_index = NONE;
	platform_log("h2 menu: Halo 2's main menu asked for (the hub)");
}

/* (how long a join begun outside this menu may take to make its network
client: an invite's host reached over the internet first) */
#define H2_MENU_OUTSIDE_JOIN_WAIT 45000UL

/* (direct_join.c, p2p.c) a join begun from outside this menu - the
command line's address, another title's game picked in Halo's list -:
taken as this menu's own joins are (System Link's, Xbox Live's), its
main menu not asked for meanwhile, and its lobby again after the game */
void h2_menu_join_from_outside(int system_link)
{
	if (!h2_menu_wanted())
		return;
	h2_menu.game_kind = system_link ? 1 : 2;
	/* (its player joined as a player picking their profile does: the lobby,
	or a game already on, adds them - this menu's lobby is drawn over the
	engine's pregame screen, which asks for them) */
	player_ui_local_player_joined_multiplayer_game(0);
	h2_menu.outside_join = TRUE;
	h2_menu.outside_joined = TRUE;
	h2_menu.outside_since = system_milliseconds() | 1;
	h2_menu.outside_client = FALSE;
	h2_menu.outside_landed = FALSE;
	h2_menu.asked = TRUE;
	h2_menu.hub_now = FALSE;
	h2_menu.returning = TRUE;
	h2_menu.away = FALSE;
	platform_log("h2 menu: a join begun outside this menu (%s): this menu's lobby after its game",
		system_link ? "an address" : "an invite");
}

/* (each pass of the main loop) a join begun outside this menu: its player
added to the game, as this engine's pregame screen adds the players who
joined - a game in progress is loaded at once, that screen never up, and a
machine with no player is dropped */
void h2_menu_outside_join_update(void)
{
	static unsigned long asked_at;
	struct network_game_client *client = global_network_game_client_get();
	struct network_game *game;
	short state_data = 0;
	short state;
	short index;

	if (!h2_menu.outside_join)
		return;
	state = client ? network_game_client_get_state(client, &state_data) : NONE;
	/* (an address's join given up before its game's lobby - direct_join.c:
	no answer, or refused -: the client it left searching let go, and the
	join has failed) */
	{
		boolean direct_join_active(void);

		if (h2_menu.game_kind == 1 && !h2_menu.outside_landed && state == 0 && !direct_join_active())
		{
			platform_log("h2 menu: the address's join was given up (client state %d)", (int)state);
			dispose_global_network_game_client();
			game_connection_set(_game_connection_local);
			client = NULL;
			state = NONE;
			h2_menu.outside_client = TRUE;
		}
	}
	game = network_game_get_game();
	if (state != NONE)
		h2_menu.outside_client = TRUE;
	if (state >= 2)
		h2_menu.outside_landed = TRUE;
	/* (no client yet: the join is still being set up - an invite's host
	reached over the internet first -, and the menu waits for it; a client
	that went away before the game's lobby or the game, or none after
	OUTSIDE_JOIN_WAIT, is a join that failed: Halo 2's main menu, and a
	line that says so) */
	if (state == NONE && (h2_menu.outside_client || system_milliseconds() - h2_menu.outside_since > H2_MENU_OUTSIDE_JOIN_WAIT))
	{
		h2_menu.outside_join = FALSE;
		if (!h2_menu.outside_landed)
		{
			h2_menu.outside_joined = FALSE;
			h2_menu.returning = h2_menu.away = FALSE;
			h2_menu.asked = FALSE;
			h2_menu.hub_now = TRUE;
			h2_menu.scenario_index = NONE;
			platform_log("h2 menu: the join begun outside this menu failed: Halo 2's main menu");
#ifdef HALO_GUIDE
			{
				void guide_toast(char const *title, char const *line);

				guide_toast("HALO 2", "Couldn't join that game.");
			}
#endif
		}
		return;
	}
	if (state == NONE || state >= 3 || !game || !player_ui_local_player_wants_to_play_multiplayer(0))
	{
		if (state >= 3)
			h2_menu.outside_join = FALSE;
		return;
	}
	if (state != 2)
		return;
	for (index = 0; index < (short)NUMBEROF(game->players); index++)
	{
		if (network_player_is_valid(&game->players[index]) && network_game_player_is_local(&game->players[index]) &&
			game->players[index].controller_index == 0)
		{
			return;
		}
	}
	if (asked_at && system_milliseconds() - asked_at < 1000)
		return;
	asked_at = system_milliseconds();
	if (network_game_client_add_player(client, 0))
		platform_log("h2 menu: the outside join's player asked into the game");
}

/* (halo2_mode.c) a join begun outside this menu is still under way */
boolean h2_menu_outside_join_pending(void)
{
	return h2_menu.outside_join;
}

/* (halo2_mode.c) that join reached its game's lobby or its game */
boolean h2_menu_outside_join_landed(void)
{
	return h2_menu.outside_landed;
}

void h2_menu_hub_release(void)
{
	if (h2_menu.hub)
		platform_log("h2 menu: let go (the hub picked Halo CE)");
	h2_menu.hub = FALSE;
	h2_menu.hub_now = FALSE;
	h2_menu.hub_return = FALSE;
	h2_menu.returning = FALSE;
	h2_menu.away = FALSE;
}

boolean h2_menu_hub_return_take(void)
{
	boolean result = h2_menu.hub_return;

	h2_menu.hub_return = FALSE;
	return result;
}

boolean h2_menu_scene(void)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;

	return name && !strcmp(name, "h2\\mainmenu");
}

static short h2_menu_screen(void)
{
	return h2_menu.stack[h2_menu.depth - 1];
}

static boolean h2_menu_campaign_master_valid;
boolean game_state_port_profile_directory(char *path);
unsigned long long vita_host_time_us(void);
void platform_heap_usage(unsigned long *in_use, unsigned long *capacity);
void platform_memory_log(const char *when, const char *map_name);
void platform_contiguous_side_begin(void);
void platform_contiguous_side_end(void);
boolean h2_rules_level(void);
static void h2_menu_leave_for_hub(char const *why);
/* (the settings panel's Open the game hub: system_link_shortcut.h) */
extern volatile int halo_hub_request;

/* ---- the lobby's art (over this engine's lobby, on ui.map: the main
menu level's bitmaps are not there - its art file's images made textures
of their own, h2_menu_make.c's t:\h2\mainmenu.h2art) */

/* (the bitmap fields' values, as menu_tags.c names them) */
enum
{
	H2_MENU_BITMAP_TYPE_2D = 0,
	H2_MENU_BITMAP_FORMAT_A8R8G8B8 = 11,
	H2_MENU_BITMAP_POWER_OF_TWO_BIT = 0,
	H2_MENU_BITMAP_SWIZZLED_BIT = 3,   /* (bitmaps.c's _bitmap_swizzled_bit: the texels in Morton order, as the level's tags hold them) */
};

/* (h2_menu.scenario_index while the main menu's file is read for the lobby) */
#define H2_MENU_LOBBY_LOADED (-2L)

/* textures of this menu's own, by the bitmap tag names the menu file gives
(h2_menu_make.c's "h2\menu\..."): the lobby's art - the art file's images,
or made from mainmenu.map (HALO_H2_MENU_AT_LOAD) - kept the run; a level's
(its pause menu's panes and fonts, the main menu scene's screens) made from
its map, let go with the level. Made at load, or (lazy: the main menu
scene's and the lobby's images, tens of MB) when first drawn, from their
MCC map, and let go again when not drawn for a while past a budget */
struct h2_menu_texture
{
	char path[64];
	char map[40];                 /* (lazy: the MCC map it is made from) */
	struct bitmap_data *bitmap;   /* (NULL: not made yet, or let go) */
	long bitmap_tag;
	short image;
	boolean lazy, halve, failed;
	unsigned long bytes;
	unsigned long drawn;          /* (h2_menu_frame when last drawn) */
};
struct h2_menu_textures
{
	boolean read;               /* (tried once: the lobby's) */
	long count, capacity;
	struct h2_menu_texture *entries;
};

static struct h2_menu_textures h2_menu_art, h2_menu_level;
/* (the level h2_menu_level was made for; NONE none) */
static long h2_menu_level_scenario = NONE;
/* (the lobby's menu made at load, kept for the lobby's next read: the main
menu's make takes seconds on a Vita, a copy of its menu 600 KB) */
static struct h2_menu_file *h2_menu_lobby_made;
/* (the level's menu made at load, for h2_menu_level_scenario: read again
from here, not made again, when the postgame report - the lobby's menu -
and the level take turns at h2_menu_load each frame) */
static struct h2_menu_file *h2_menu_level_made;
/* (lazy textures: the frame, the bytes made now, the map open this frame) */
static unsigned long h2_menu_frame;
static unsigned long h2_menu_lazy_bytes;
static struct { struct h2_cache *cache; char map[40]; } h2_menu_lazy_open;

static void h2_menu_texture_release(struct h2_menu_texture *entry)
{
	if (entry->bitmap)
	{
		rasterizer_bitmap_delete(entry->bitmap);
		free(entry->bitmap);
		entry->bitmap = NULL;
		if (entry->lazy)
			h2_menu_lazy_bytes -= entry->bytes;
	}
}

static void h2_menu_textures_discard(struct h2_menu_textures *textures)
{
	long k;

	for (k = 0; k < textures->count; k++)
		h2_menu_texture_release(&textures->entries[k]);
	/* (this harness's free asserts on NULL) */
	if (textures->entries)
		free(textures->entries);
	memset(textures, 0, sizeof(*textures));
}

/* a new entry, its name: NULL if no room */
static struct h2_menu_texture *h2_menu_texture_entry(struct h2_menu_textures *textures, char const *name)
{
	struct h2_menu_texture *entry;

	if (textures->count >= textures->capacity)
	{
		long capacity = textures->capacity ? textures->capacity * 2 : 32;
		struct h2_menu_texture *entries = realloc(textures->entries, (size_t)capacity * sizeof(*entries));

		if (!entries)
			return NULL;
		textures->entries = entries;
		textures->capacity = capacity;
	}
	entry = &textures->entries[textures->count++];
	memset(entry, 0, sizeof(*entry));
	entry->bitmap_tag = NONE;
	snprintf(entry->path, sizeof(entry->path), "%s", name);
	return entry;
}

/* a texture of A8R8G8B8 pixels (linear, or swizzled as the level's tags
hold them): NULL if it could not be made */
static struct bitmap_data *h2_menu_texture_new(char const *name, unsigned short width, unsigned short height,
	unsigned char const *pixels, boolean swizzled)
{
	struct bitmap_data *bitmap;
	boolean made;
	void *staged = NULL;

	if (!width || !height || width > 2048 || height > 2048 || (width & (width - 1)) || (height & (height - 1)))
		return NULL;
	/* (malloc'd: cseries.h's free takes what its malloc gives, not calloc's) */
	if (!(bitmap = malloc(sizeof(*bitmap))))
		return NULL;
	memset(bitmap, 0, sizeof(*bitmap));
	bitmap->signature = BITMAP_GROUP_TAG;
	bitmap->width = (short)width;
	bitmap->height = (short)height;
	bitmap->depth = 1;
	bitmap->type = H2_MENU_BITMAP_TYPE_2D;
	bitmap->format = H2_MENU_BITMAP_FORMAT_A8R8G8B8;
	bitmap->flags = FLAG(H2_MENU_BITMAP_POWER_OF_TWO_BIT) | (swizzled ? FLAG(H2_MENU_BITMAP_SWIZZLED_BIT) : 0);
	bitmap->tag_index = NONE;
	bitmap->cache_block_index = NONE;
	/* (the pixels by an address a 32-bit field holds while they upload: a
	copy in the mode's heap where they lie outside it, h2_heap.h) */
	{
		void *copy;

		bitmap->base_address = (unsigned long)(__UINTPTR_TYPE__)h2_heap_address_for(pixels, (size_t)width * height * 4, &copy);
		staged = copy;
	}
	/* (its memory the side blocks': on the Vita user RAM, outside the
	memory window and the C heap - xbox_memory.c; the window on the PC
	tiers) */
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
	/* (a test: HALO_H2_MENU_TEXTURE_LOG=1 logs each texture's pixels' hash -
	the art file's and the menu made at load compared) */
	if (getenv("HALO_H2_MENU_TEXTURE_LOG"))
	{
		unsigned long hash = 2166136261UL, k;

		for (k = 0; k < (unsigned long)width * height * 4; k++)
			hash = (hash ^ pixels[k]) * 16777619UL;
		platform_log("h2 menu texture: %s %ux%u %08lx", name, (unsigned)width, (unsigned)height, hash & 0xFFFFFFFFUL);
	}
	return bitmap;
}

/* a texture added under name: FALSE if it could not be made */
static boolean h2_menu_texture_add(struct h2_menu_textures *textures, char const *name, unsigned short width, unsigned short height,
	unsigned char const *pixels, boolean swizzled)
{
	struct bitmap_data *bitmap = h2_menu_texture_new(name, width, height, pixels, swizzled);
	struct h2_menu_texture *entry;

	if (!bitmap)
		return FALSE;
	if (!(entry = h2_menu_texture_entry(textures, name)))
	{
		rasterizer_bitmap_delete(bitmap);
		free(bitmap);
		return FALSE;
	}
	entry->bitmap = bitmap;
	entry->bytes = (unsigned long)width * height * 4;
	return TRUE;
}


/* (h2_menu_make_loaded) one bitmap made a texture of `context`'s (struct
h2_menu_textures), as it is made */
static boolean h2_menu_loaded_texture(void *context, char const *path, unsigned short width, unsigned short height,
	unsigned char const *pixels)
{
	return h2_menu_texture_add((struct h2_menu_textures *)context, path, width, height, pixels, FALSE);
}

/* (h2_menu_make_loaded) an image to be made when first drawn, recorded */
static void h2_menu_loaded_lazy(void *context, char const *path, char const *map_name, long bitmap_tag, short image, boolean halve)
{
	struct h2_menu_texture *entry = h2_menu_texture_entry((struct h2_menu_textures *)context, path);

	if (!entry)
		return;
	snprintf(entry->map, sizeof(entry->map), "%s", map_name);
	entry->bitmap_tag = bitmap_tag;
	entry->image = image;
	entry->halve = halve;
	entry->lazy = TRUE;
}

/* (h2_menu_image_make) a lazy image's texture made into its entry */
static boolean h2_menu_lazy_texture(void *context, char const *path, unsigned short width, unsigned short height,
	unsigned char const *pixels)
{
	struct h2_menu_texture *entry = (struct h2_menu_texture *)context;

	if (!(entry->bitmap = h2_menu_texture_new(path, width, height, pixels, FALSE)))
		return FALSE;
	entry->bytes = (unsigned long)width * height * 4;
	h2_menu_lazy_bytes += entry->bytes;
	return TRUE;
}

/* (HALO_H2_MENU_LAZY_KB) the lazy textures' budget: past it, those not
drawn this frame or the last are let go, the least recently drawn first */
static unsigned long h2_menu_lazy_budget(void)
{
	static unsigned long budget;

	if (!budget)
		budget = (getenv("HALO_H2_MENU_LAZY_KB") ? (unsigned long)atol(getenv("HALO_H2_MENU_LAZY_KB")) : 32768UL) * 1024UL;
	return budget;
}

static void h2_menu_lazy_trim(void)
{
	while (h2_menu_lazy_bytes > h2_menu_lazy_budget())
	{
		struct h2_menu_textures *sets[2] = { &h2_menu_art, &h2_menu_level };
		struct h2_menu_texture *oldest = NULL;
		long s, k;

		for (s = 0; s < 2; s++)
		{
			for (k = 0; k < sets[s]->count; k++)
			{
				struct h2_menu_texture *entry = &sets[s]->entries[k];

				if (entry->lazy && entry->bitmap && entry->drawn + 1 < h2_menu_frame && (!oldest || entry->drawn < oldest->drawn))
					oldest = entry;
			}
		}
		if (!oldest)
			break;
		h2_menu_texture_release(oldest);
	}
}

/* a lazy image made now, its map opened (kept open the frame, for the
frame's other images: h2_menu_lazy_close) */
static void h2_menu_lazy_make(struct h2_menu_texture *entry)
{
	unsigned long long started = vita_host_time_us();
	boolean heap = !h2_build_heap_active();

	if (heap)
		h2_build_heap_begin();
	if (h2_menu_lazy_open.cache && strcmp(h2_menu_lazy_open.map, entry->map))
	{
		h2_menu_image_cache_close(h2_menu_lazy_open.cache);
		h2_menu_lazy_open.cache = NULL;
	}
	if (!h2_menu_lazy_open.cache && (h2_menu_lazy_open.cache = h2_menu_image_cache_open(entry->map)) != NULL)
		snprintf(h2_menu_lazy_open.map, sizeof(h2_menu_lazy_open.map), "%s", entry->map);
	if (!h2_menu_lazy_open.cache || !h2_menu_image_make(h2_menu_lazy_open.cache, entry->bitmap_tag, entry->image, entry->halve,
		entry->path, h2_menu_lazy_texture, entry))
	{
		entry->failed = TRUE;
		platform_log("h2 menu: %s not made from %s", entry->path, entry->map);
	}
	if (heap)
		h2_build_heap_end();
	if (getenv("HALO_H2_MENU_LAZY_LOG"))
		platform_log("h2 menu: %s made from %s in %.1f ms (%lu KB of lazy textures)", entry->path, entry->map,
			(vita_host_time_us() - started) / 1000.0, h2_menu_lazy_bytes / 1024);
}

/* (each frame) the lazy images' map closed; the budget kept */
static void h2_menu_lazy_close(void)
{
	h2_menu_frame++;
	if (h2_menu_lazy_open.cache)
	{
		h2_menu_image_cache_close(h2_menu_lazy_open.cache);
		h2_menu_lazy_open.cache = NULL;
	}
	h2_menu_lazy_trim();
}

/* a menu made at load from its map (h2_menu_make_loaded), its bitmaps made
textures of `textures` as they are made - no copy of them kept -, the
make's own memory the builder's heap (user RAM, not the C heap:
h2_build_heap.h): FALSE when anything fails (the textures let go) */
static boolean h2_menu_make_at_load(char const *map_name, short what, struct h2_menu_file *menu, struct h2_menu_textures *textures)
{
	long count;
	unsigned long long started = vita_host_time_us();
	unsigned long heap_before, heap_after, capacity;
	boolean ok, heap = !h2_build_heap_active();

	h2_menu_textures_discard(textures);
	platform_heap_usage(&heap_before, &capacity);
	if (heap)
		h2_build_heap_begin();
	ok = h2_menu_make_loaded(map_name, what, menu, h2_menu_loaded_texture, h2_menu_loaded_lazy, textures, &count);
	if (heap)
		h2_build_heap_end();
	platform_heap_usage(&heap_after, &capacity);
	if (!ok)
	{
		h2_menu_textures_discard(textures);
		return FALSE;
	}
	platform_log("h2 menu: %s%s: %ld bitmaps made textures at load in %.0f ms (no file; C heap %+ld KB)", map_name,
		what == H2_MENU_MADE_ART ? " (the lobby's)" : what == H2_MENU_MADE_LAZY ? " (its images made when drawn)" : "", count,
		(vita_host_time_us() - started) / 1000.0, ((long)heap_after - (long)heap_before) / 1024);
	return TRUE;
}

/* (a texture's stand-in tag: a salt no tag has, its place - the lobby's
art, a level's made at load) */
#define H2_MENU_ART_TAG 0x7FFF0000L
#define H2_MENU_LEVEL_TAG 0x7FFD0000L
#define H2_MENU_TEXTURE_TAGS 0x1000L

static long h2_menu_textures_find(struct h2_menu_textures const *textures, char const *name)
{
	long k;

	for (k = 0; k < textures->count && k < H2_MENU_TEXTURE_TAGS; k++)
	{
		if (!strcmp(textures->entries[k].path, name))
			return k;
	}
	return NONE;
}

/* a menu bitmap's tag: the level's, or one of this menu's own textures -
(the lobby) its art's, H2_MENU_ART_TAG and its place; (a level, made at
load) H2_MENU_LEVEL_TAG and its place (h2_menu_bitmap) */
static long h2_menu_tag(char const *name)
{
	long k;

	if (h2_menu.lobby_loading)
	{
		return (k = h2_menu_textures_find(&h2_menu_art, name)) != NONE ? H2_MENU_ART_TAG + k : NONE;
	}
	if ((k = h2_menu_textures_find(&h2_menu_level, name)) != NONE)
		return H2_MENU_LEVEL_TAG + k;
	return tag_loaded('bitm', name);
}

/* the level's menu file read (once a level) */
/* ---- (1.2.0) the main menu's two rows of this
project's, in Halo 2's own look - the main menu's list, its font and skin -
above QUIT: MEDIA (File Share, Friends, the Game Manager, as ElDewrito's
START > MEDIA) and EXTRAS (Forge, Command, Firefight) last. Each opens
a dialog in CAMPAIGN OPTIONS' own look (its frame, header, items and their
descriptions, its button key: h2_menu_campaign_refresh fills it), whose item
leaves Halo 2's menu for this engine's main menu with that screen opened
over it (h2_menu_target_take, menu_functions.c's hub). */
enum
{
	_h2_menu_dialog_campaign = 0,
	_h2_menu_dialog_media,
	_h2_menu_dialog_modes,
	/* (Xbox Live's Quick Match and OptiMatch: Delta matchmaking - h2_match.c;
	before FRIENDS: the dialogs from FRIENDS on are the social ones) */
	_h2_menu_dialog_match,
	/* (Edit Profile's Voice Output: VOICE, Delta voice chat - h2_voice.c;
	before FRIENDS, so not one of Delta's social dialogs) */
	_h2_menu_dialog_voice,
	/* (Xbox Live's FRIENDS: the Delta profile's friends, ark_halo2.c) */
	_h2_menu_dialog_friends,
	/* (FRIENDS' PARTY: the squad, a Delta party - h2_party.c) */
	_h2_menu_dialog_party,
	/* (a player's options, RECENT PLAYERS, SIGN IN: Delta's, in the same
	look - h2_menu_social_fill) */
	_h2_menu_dialog_player,
	_h2_menu_dialog_recent,
	_h2_menu_dialog_sign_in,
	/* (a recent player's options: join their game, a friend request) */
	_h2_menu_dialog_recent_player,
	/* (Edit Profile's Xbox Live row: Appear Offline, Delta's privacy -
	h2_menu_social_fill) */
	_h2_menu_dialog_appear_offline,
	/* (XBOX LIVE's MESSAGES and one message's options: h2_menu_messages.inc) */
	_h2_menu_dialog_messages,
	_h2_menu_dialog_message,
	/* (XBOX LIVE's CLAN and a member's options: h2_menu_clans.inc) */
	_h2_menu_dialog_clan,
	_h2_menu_dialog_clan_member,
};
/* (h2_menu_clans.inc's, used before it: the lobby's names, the keyboard's words) */
static boolean h2_menu_clans_lobby_name(long player_index, char *name, size_t size);
static char const *h2_menu_clans_keyboard_hint(void);
static short h2_menu_dialog;
/* (PARTY opened from FRIENDS - B goes back to it - or from XBOX LIVE's X) */
static boolean h2_menu_party_from_friends;
static char h2_menu_target[32];
/* (the friends count last logged) */
static int h2_menu_friends_said = -100;
/* (the words of Halo 2's own menu are its map's language - MCC's English -:
these rows and dialogs in that language too, never a mix; T's otherwise) */
static boolean h2_menu_words_english;

static char const *h2_menu_words(char const *english)
{
	return h2_menu_words_english ? english : T(english);
}

static struct
{
	short dialog;
	char const *id;
	char const *words;
	char const *description;
	char const *target;
} const h2_menu_dialog_items[] =
{
	{ _h2_menu_dialog_media, "ark_fileshare", N_("File Share"),
		N_("Your game types and Forge maps, and the files your friends share with you."), "fileshare" },
	{ _h2_menu_dialog_media, "ark_friends", N_("Friends"),
		N_("Your friends and your party: see who is on, invite them and play together."), "friends" },
	{ _h2_menu_dialog_media, "ark_mods", N_("Game Manager"),
		N_("Your custom maps and MCC mods: turn them on or off, see what they need."), "mods" },
	{ _h2_menu_dialog_modes, "ark_forge", N_("Forge"),
		N_("Edit the objects of a Halo CE multiplayer map, alone or with friends."), "forge" },
	{ _h2_menu_dialog_modes, "ark_command", N_("Command"),
		N_("Command squads of Marines or the Covenant from above the map, and drop into the fight."), "command" },
	{ _h2_menu_dialog_modes, "ark_firefight", N_("Firefight"),
		N_("Hold out against waves of the Covenant with your friends."), "firefight" },
};

static boolean h2_menu_item_unavailable(short screen, char const *id);

/* (a menu file's load) the rows with nothing behind them here are taken off
their lists: a row that only plays the error sound is no row. Appearance
stays - whether it opens can change while the menu is up. */
static void h2_menu_hide_unavailable(struct h2_menu_file *f)
{
	static short const screens[] = { H2_MENU_SCREEN_MAIN, H2_MENU_SCREEN_SETTINGS, H2_MENU_SCREEN_PLAYER, H2_MENU_SCREEN_VIDEO,
		H2_MENU_SCREEN_AUDIO, H2_MENU_SCREEN_LIVE, H2_MENU_SCREEN_GAME_SELECT };
	long s, k, kept, hidden = 0;

	for (s = 0; s < (long)NUMBEROF(screens); s++)
	{
		struct h2_menu_file_screen *screen = &f->screens[screens[s]];

		for (k = 0, kept = 0; k < screen->item_count; k++)
		{
			boolean stays = !strcmp(screen->item_ids[k], "appearance_settings");

#ifdef HALO_CONSOLE_GAME_PICKER
			/* (a console that picks the game on its port's screen keeps CAMPAIGN, greyed while no campaign level
			sent to it can be started: A says the port's words) */
			if (screens[s] == H2_MENU_SCREEN_MAIN && !strcmp(screen->item_ids[k], "campaign"))
				stays = TRUE;
#endif
			if (!stays && h2_menu_item_unavailable(screens[s], screen->item_ids[k]))
			{
				hidden++;
				continue;
			}
			if (kept != k)
			{
				memcpy(screen->items[kept], screen->items[k], sizeof(screen->items[0]));
				memcpy(screen->item_ids[kept], screen->item_ids[k], sizeof(screen->item_ids[0]));
				memcpy(screen->descriptions[kept], screen->descriptions[k], sizeof(screen->descriptions[0]));
			}
			kept++;
		}
		screen->item_count = kept;
	}
	if (hidden)
		platform_log("h2 menu: %ld rows with nothing behind them left off the lists", hidden);
}

static void h2_menu_messages_live_addition(struct h2_menu_file_screen *screen);

/* (after MESSAGES' addition) XBOX LIVE's ONLINE GAMES row, right after
CUSTOM GAME (CREATE PARTY on MCC's files): the server browser - public games
and our servers -, which QUICK MATCH and OPTIMATCH open only where Delta
matchmaking is down. Retail Halo 2 has the online search's screen (Kirk's
Halo 2 decompilation, network_session_screens.cpp: the squad browser's
online load) but no row that opens it: its XBOX LIVE list is Quick Match,
OptiMatch, Custom Game and Downloads (menu_screens.cpp's
c_xbox_live_menu_list). The name is Halo 1's and Halo 3's list's */
static void h2_menu_online_games_live_addition(struct h2_menu_file_screen *screen)
{
	long at, k;

	if (screen->item_count <= 0 || screen->item_count >= H2_MENU_MAXIMUM_ITEMS)
		return;
	for (k = 0; k < screen->item_count; k++)
	{
		if (!strcmp(screen->item_ids[k], "ark_online_games"))
			return;
	}
	for (at = 0; at < screen->item_count && strcmp(screen->item_ids[at], "custom_game"); at++)
		;
	at = at < screen->item_count ? at + 1 : screen->item_count;
	for (k = screen->item_count; k > at; k--)
	{
		memcpy(screen->items[k], screen->items[k - 1], sizeof(screen->items[0]));
		memcpy(screen->item_ids[k], screen->item_ids[k - 1], sizeof(screen->item_ids[0]));
		memcpy(screen->descriptions[k], screen->descriptions[k - 1], sizeof(screen->descriptions[0]));
	}
	/* (in the case of the row above it, as MESSAGES') */
	{
		char const *beside = screen->items[at > 0 ? at - 1 : 0];
		boolean capitals = beside[0] != 0;

		for (k = 0; beside[k]; k++)
		{
			if (beside[k] >= 'a' && beside[k] <= 'z')
				capitals = FALSE;
		}
		snprintf(screen->items[at], H2_MENU_WORDS, "%s", h2_menu_words(capitals ? N_("ONLINE GAMES") : N_("Online Games")));
	}
	snprintf(screen->item_ids[at], sizeof(screen->item_ids[0]), "%s", "ark_online_games");
	snprintf(screen->descriptions[at], sizeof(screen->descriptions[0]), "%s",
		h2_menu_words(N_("Public games and our servers. Pick one to join.")));
	screen->item_count++;
	if (screen->list_visible > 0 && screen->list_visible < screen->item_count)
		screen->list_visible = (short)screen->item_count;
}

static void h2_menu_main_additions(struct h2_menu_file_screen *screen)
{
	static char const *const rows[][2] = { { "ark_media", N_("MEDIA") }, { "ark_modes", N_("EXTRAS") } };
	long quit, k, r;

	h2_menu_words_english = FALSE;
	for (k = 0; k < screen->item_count; k++)
	{
		if (!strcmp(screen->item_ids[k], "campaign"))
			h2_menu_words_english = !strcmp(screen->items[k], "CAMPAIGN");
	}
	/* (MCC's files call System Link's row NETWORK, read as the internet's
	games: its own name, as the Xbox's files have it) */
	for (k = 0; k < screen->item_count; k++)
	{
		if (!strcmp(screen->item_ids[k], "systemlink") && (!strcmp(screen->items[k], "NETWORK") || !strcmp(screen->items[k], "Network")))
			snprintf(screen->items[k], H2_MENU_WORDS, "%s", screen->items[k][1] == 'E' ? h2_menu_words(N_("SYSTEM LINK")) : h2_menu_words(N_("System Link")));
	}
	for (quit = 0; quit < screen->item_count && strcmp(screen->item_ids[quit], "quit"); quit++)
		;
	for (r = 0; r < (long)NUMBEROF(rows) && screen->item_count < H2_MENU_MAXIMUM_ITEMS; r++)
	{
		for (k = screen->item_count; k > quit; k--)
		{
			memcpy(screen->items[k], screen->items[k - 1], sizeof(screen->items[0]));
			memcpy(screen->item_ids[k], screen->item_ids[k - 1], sizeof(screen->item_ids[0]));
			memcpy(screen->descriptions[k], screen->descriptions[k - 1], sizeof(screen->descriptions[0]));
		}
		snprintf(screen->items[quit], H2_MENU_WORDS, "%s", h2_menu_words(rows[r][1]));
		snprintf(screen->item_ids[quit], sizeof(screen->item_ids[0]), "%s", rows[r][0]);
		screen->descriptions[quit][0] = 0;
		screen->item_count++;
		quit++;
	}
#ifdef HALO_CONSOLE_GAME_PICKER
	/* (the Xbox's files have no QUIT: on a console that picks the game on its port's screen, the row that goes
	back to it - h2_menu_choose's "quit") */
	if (quit >= screen->item_count && screen->item_count < H2_MENU_MAXIMUM_ITEMS)
	{
		snprintf(screen->items[screen->item_count], H2_MENU_WORDS, "%s", h2_menu_words(N_("OTHER GAMES")));
		snprintf(screen->item_ids[screen->item_count], sizeof(screen->item_ids[0]), "%s", "quit");
		screen->descriptions[screen->item_count][0] = 0;
		screen->item_count++;
	}
#endif
	/* (every row shown: the list's room grows down by the two) */
	if (screen->list_visible > 0 && screen->list_visible < screen->item_count)
		screen->list_visible = (short)screen->item_count;
}

/* CONTROLLER's two rows of this project's, where a mouse can be had: Mouse
Sensitivity and Mouse Inversion, after Look Inversion (the last row when the
files have none). They open Halo 2's own Look Sensitivity and Look Inversion
choices for the mouse (h2_menu_mouse_choice), whose settings are
input.mouse_sensitivity and input.invert_mouse; the controller's rows keep
the profile's */
static void h2_menu_controller_additions(struct h2_menu_file_screen *screen)
{
	static char const *const rows[][3] =
	{
		{ "ark_mouse_sensitivity", N_("Mouse Sensitivity"), N_("Change how fast the mouse turns your view.") },
		{ "ark_mouse_inversion", N_("Mouse Inversion"), N_("Choose whether moving the mouse forward looks up or down.") },
	};
	int config_setting_kind(char const *name);
	long at, k, r;

	if (screen->item_count <= 0 || config_setting_kind("input.mouse_sensitivity") < 0 || config_setting_kind("input.invert_mouse") < 0)
		return;
	for (at = 0; at < screen->item_count && strcmp(screen->item_ids[at], "invert_look"); at++)
		;
	at = at < screen->item_count ? at + 1 : screen->item_count;
	for (r = 0; r < (long)NUMBEROF(rows) && screen->item_count < H2_MENU_MAXIMUM_ITEMS; r++, at++)
	{
		for (k = screen->item_count; k > at; k--)
		{
			memcpy(screen->items[k], screen->items[k - 1], sizeof(screen->items[0]));
			memcpy(screen->item_ids[k], screen->item_ids[k - 1], sizeof(screen->item_ids[0]));
			memcpy(screen->descriptions[k], screen->descriptions[k - 1], sizeof(screen->descriptions[0]));
		}
		snprintf(screen->items[at], H2_MENU_WORDS, "%s", h2_menu_words(rows[r][1]));
		snprintf(screen->item_ids[at], sizeof(screen->item_ids[0]), "%s", rows[r][0]);
		snprintf(screen->descriptions[at], sizeof(screen->descriptions[0]), "%s", h2_menu_words(rows[r][2]));
		screen->item_count++;
	}
	if (screen->list_visible > 0 && screen->list_visible < screen->item_count)
		screen->list_visible = (short)screen->item_count;
}

/* VIDEO's row of this project's: Lighting, before Restore Defaults (the
last row when the files have none) - the LIGHTING row of every title's
settings (display.lighting: Xbox, Enhanced or Max), A for the next */
static void h2_menu_video_additions(struct h2_menu_file_screen *screen)
{
	int config_setting_kind(char const *name);
	long at, k;

	if (screen->item_count <= 0 || screen->item_count >= H2_MENU_MAXIMUM_ITEMS ||
		config_setting_kind("display.lighting") < 0)
	{
		return;
	}
	for (at = 0; at < screen->item_count && strcmp(screen->item_ids[at], "restore_video_defaults"); at++)
		;
	for (k = screen->item_count; k > at; k--)
	{
		memcpy(screen->items[k], screen->items[k - 1], sizeof(screen->items[0]));
		memcpy(screen->item_ids[k], screen->item_ids[k - 1], sizeof(screen->item_ids[0]));
		memcpy(screen->descriptions[k], screen->descriptions[k - 1], sizeof(screen->descriptions[0]));
	}
	snprintf(screen->items[at], H2_MENU_WORDS, "%s", h2_menu_words(N_("Lighting")));
	snprintf(screen->item_ids[at], sizeof(screen->item_ids[0]), "%s", "ark_lighting");
	snprintf(screen->descriptions[at], sizeof(screen->descriptions[0]), "%s",
		h2_menu_words(N_("Choose how the game is lit.")));
	screen->item_count++;
	if (screen->list_visible > 0 && screen->list_visible < screen->item_count)
		screen->list_visible = (short)screen->item_count;
}

/* the pause's row of this project's, in the campaign's GAME PAUSED and a
multiplayer game's GAME MENU: the first-person view's width
(display.field_of_view), after the row that opens the settings - left and
right step it, A too, and the view behind the menu follows at once.
Halo 2 has none: its list is the rows of campaign_pause_screen_create in
Kirk's Halo 2 decompilation (Continue, Revert, Restart, Controller Settings,
Save and Quit), whose panel has the room for a sixth */
#define H2_MENU_FIELD_OF_VIEW_ROW "ark_field_of_view"
#define H2_MENU_FIELD_OF_VIEW_SETTING "display.field_of_view"
/* (the widths the settings screens' FIELD OF VIEW offers, settings_rows.c) */
static short const h2_menu_field_of_view_choices[] = { 60, 65, 70, 75, 80, 85, 90, 95, 100, 105, 110, 120 };

static void h2_menu_field_of_view_addition(struct h2_menu_file_screen *screen)
{
	int config_setting_kind(char const *name);
	long at, k;

	if (screen->item_count <= 0 || screen->item_count >= H2_MENU_MAXIMUM_ITEMS ||
		config_setting_kind(H2_MENU_FIELD_OF_VIEW_SETTING) < 0)
	{
		return;
	}
	for (at = 0; at < screen->item_count && strcmp(screen->item_ids[at], "settings") &&
		strcmp(screen->item_ids[at], "controller_settings"); at++)
		;
	at = at < screen->item_count ? at + 1 : screen->item_count;
	for (k = screen->item_count; k > at; k--)
	{
		memcpy(screen->items[k], screen->items[k - 1], sizeof(screen->items[0]));
		memcpy(screen->item_ids[k], screen->item_ids[k - 1], sizeof(screen->item_ids[0]));
		memcpy(screen->descriptions[k], screen->descriptions[k - 1], sizeof(screen->descriptions[0]));
	}
	/* (its words with the setting's value: h2_menu_field_of_view_words) */
	screen->items[at][0] = 0;
	snprintf(screen->item_ids[at], sizeof(screen->item_ids[0]), "%s", H2_MENU_FIELD_OF_VIEW_ROW);
	screen->descriptions[at][0] = 0;
	screen->item_count++;
	if (screen->list_visible > 0 && screen->list_visible < screen->item_count)
		screen->list_visible = (short)screen->item_count;
}

/* the setting's degrees, as the row shows and steps them */
static long h2_menu_field_of_view(void)
{
	double config_real(const char *name);
	double degrees = config_real(H2_MENU_FIELD_OF_VIEW_SETTING);

	/* (0: a build without the setting; past its range, what is drawn) */
	return degrees > 0.0 ? (long)(PIN(degrees, 50.0, 120.0) + 0.5) : 70;
}

/* the row's words, "Field of View: 70", as the pause opens and at each step */
static void h2_menu_field_of_view_words(struct h2_menu_file_screen *screen)
{
	long k;

	for (k = 0; k < screen->item_count; k++)
	{
		if (!strcmp(screen->item_ids[k], H2_MENU_FIELD_OF_VIEW_ROW))
		{
			snprintf(screen->items[k], H2_MENU_WORDS, "%s: %ld", h2_menu_words(N_("Field of View")),
				h2_menu_field_of_view());
		}
	}
}

/* a step of the row: to the next width up or down, at once and kept. A goes
round from the widest to the narrowest, left and right stop there */
static boolean h2_menu_field_of_view_step(struct h2_menu_file_screen *screen, int step, boolean round)
{
	int config_write(char const *name, char const *value);
	long const count = (long)NUMBEROF(h2_menu_field_of_view_choices);
	long degrees = h2_menu_field_of_view(), next, k;
	boolean written;
	char value[16];

	/* (from a width typed into config.toml too: the next one past it) */
	if (step > 0)
	{
		for (k = 0; k < count && h2_menu_field_of_view_choices[k] <= degrees; k++)
			;
		k = k < count ? k : round ? 0 : count - 1;
	}
	else
	{
		for (k = count - 1; k > 0 && h2_menu_field_of_view_choices[k] >= degrees; k--)
			;
	}
	next = h2_menu_field_of_view_choices[k];
	/* (left stops at the narrowest, below it too) */
	if (next == degrees || (step < 0 && next > degrees))
		return FALSE;
	snprintf(value, sizeof(value), "%ld", next);
	written = config_write(H2_MENU_FIELD_OF_VIEW_SETTING, value) != 0;
	platform_log("h2 pause: field of view %s: %s", value, written ? "written" : "not written");
	h2_menu_field_of_view_words(screen);
	return written;
}

/* the Lighting row's value: display.lighting's word, or Custom */
static char const *h2_menu_lighting_value(void)
{
	char const *config_lighting_shown(void);
	char const *shown = config_lighting_shown();

	if (!shown)
		return NULL;
	return !strcmp(shown, "xbox") ? h2_menu_words(N_("Xbox")) : !strcmp(shown, "enhanced") ? h2_menu_words(N_("Enhanced")) :
		!strcmp(shown, "max") ? h2_menu_words(N_("Max")) : h2_menu_words(N_("Custom"));
}

/* A on it: the next level, Xbox, Enhanced, Max and round again */
static void h2_menu_lighting_next(void)
{
	char const *config_lighting_shown(void);
	int config_lighting_choose(char const *level);
	extern volatile unsigned long halo_settings_generation;
	char const *shown = config_lighting_shown();
	char const *next = shown && !strcmp(shown, "xbox") ? "enhanced" : shown && !strcmp(shown, "enhanced") ? "max" : "xbox";

	platform_log("h2 menu: display.lighting = %s (%s)", next, config_lighting_choose(next) ? "written" : "not written");
	__atomic_add_fetch(&halo_settings_generation, 1, __ATOMIC_RELEASE);
}

/* (menu_functions.c, at this engine's main menu) the screen a dialog's item
left Halo 2's menu for, once: "forge", "command", "firefight", "fileshare",
"friends", "mods"; NULL none */
char const *h2_menu_target_take(void)
{
	static char taken[32];

	if (!h2_menu_target[0])
		return NULL;
	snprintf(taken, sizeof(taken), "%s", h2_menu_target);
	h2_menu_target[0] = 0;
	return taken;
}

/* the two menus a game's end has up at once - the lobby's (the report)
and the level's (its HUD's words) -, each kept as it was loaded: going
from one to the other is a switch, not a load (they took turns every
frame, each load remaking the menu) */
static struct h2_menu_slot
{
	boolean valid;
	long scenario_index;
	struct h2_menu_file *file;
	long bitmap_tags[H2_MENU_MAXIMUM_BITMAPS];
	long bitmap_other_tags[H2_MENU_MAXIMUM_BITMAPS];
	long font_tags[H2_MENU_MAXIMUM_FONTS];
} h2_menu_slots[2];
/* (the menu loads write to this one; a switch points h2_menu.file at a slot's) */
static struct h2_menu_file *h2_menu_load_file;

enum { H2_MENU_SLOT_LOBBY, H2_MENU_SLOT_LEVEL };

static void h2_menu_slot_forget(int which)
{
	h2_menu_slots[which].valid = FALSE;
}

/* the menu just loaded kept in its slot */
static void h2_menu_slot_keep(int which)
{
	struct h2_menu_slot *slot = &h2_menu_slots[which];

	if (!slot->file && !(slot->file = h2_heap_kept_malloc(sizeof(*slot->file))))
		return;
	memcpy(slot->file, h2_menu.file, sizeof(*slot->file));
	memcpy(slot->bitmap_tags, h2_menu.bitmap_tags, sizeof(slot->bitmap_tags));
	memcpy(slot->bitmap_other_tags, h2_menu.bitmap_other_tags, sizeof(slot->bitmap_other_tags));
	memcpy(slot->font_tags, h2_menu.font_tags, sizeof(slot->font_tags));
	slot->scenario_index = h2_menu.scenario_index;
	slot->valid = TRUE;
}

/* from the other slot's menu to this one's, both kept: TRUE, switched */
static boolean h2_menu_slot_switch(int which, long scenario_index)
{
	struct h2_menu_slot *slot = &h2_menu_slots[which], *other = &h2_menu_slots[!which];

	if (!slot->valid || slot->scenario_index != scenario_index || !other->valid || other->scenario_index != h2_menu.scenario_index ||
		!h2_menu.loaded)
	{
		return FALSE;
	}
	h2_menu.scenario_index = scenario_index;
	h2_menu.file = slot->file;
	memcpy(h2_menu.bitmap_tags, slot->bitmap_tags, sizeof(h2_menu.bitmap_tags));
	memcpy(h2_menu.bitmap_other_tags, slot->bitmap_other_tags, sizeof(h2_menu.bitmap_other_tags));
	memcpy(h2_menu.font_tags, slot->font_tags, sizeof(h2_menu.font_tags));
	h2_menu_campaign_master_valid = FALSE;
	return TRUE;
}

/* (the main menu's row chosen last, by its id: Halo 2 shows its main menu
again with that row focused - after a game, not on the first row) */
static char h2_menu_main_chosen[96];

static void h2_menu_load(void)
{
	long k;
	struct h2_menu_file *f;
	boolean made = FALSE;
	long wanted = h2_menu.lobby_loading ? H2_MENU_LOBBY_LOADED : global_scenario_index;

	if (h2_menu.scenario_index == wanted)
		return;
	if (h2_menu_slot_switch(h2_menu.lobby_loading ? H2_MENU_SLOT_LOBBY : H2_MENU_SLOT_LEVEL, wanted))
		return;
	if (h2_menu_load_file)
		h2_menu.file = h2_menu_load_file;
	h2_menu.scenario_index = h2_menu.lobby_loading ? H2_MENU_LOBBY_LOADED : global_scenario_index;
	h2_menu.loaded = FALSE;
	h2_menu.depth = 1;
	h2_menu.closing = NONE;
	h2_menu.stack[0] = H2_MENU_SCREEN_MAIN;
	h2_menu.pause = FALSE;
	memset(h2_menu.focus, 0, sizeof(h2_menu.focus));
	h2_menu.difficulty = h2_progress_difficulty();
	h2_menu.start_time = h2_menu.focus_time = system_milliseconds();
	h2_menu.leaving = FALSE;
	/* (the pad's held buttons kept as they are: in a game the report's and
	the lobby's menu and the level's take turns being loaded, every frame,
	and a button let go here was a new press each frame - the pages turned
	as fast as the frames came) */
	if (!h2_menu.file && !(h2_menu.file = h2_heap_kept_malloc(sizeof(*h2_menu.file))))
		return;
	h2_menu_load_file = h2_menu.file;
	f = h2_menu.file;
	/* (made from the MCC map now, in memory - the lobby's once a run, a
	level's as it loads: no menu file, the level builder's, any more) */
	{
		if (h2_menu.lobby_loading)
		{
			if (!h2_menu_lobby_made && (h2_menu_lobby_made = h2_heap_kept_malloc(sizeof(*h2_menu_lobby_made))) != NULL &&
				!h2_menu_make_at_load("mainmenu", H2_MENU_MADE_ART, h2_menu_lobby_made, &h2_menu_art))
			{
				h2_heap_kept_free(h2_menu_lobby_made);
				h2_menu_lobby_made = NULL;
			}
			if (h2_menu_lobby_made)
			{
				memcpy(f, h2_menu_lobby_made, sizeof(*f));
				made = TRUE;
			}
		}
		else if (h2_menu_level_made && h2_menu_level_scenario != NONE && h2_menu_level_scenario == global_scenario_index)
		{
			/* (made for this level already, its textures kept: the
			lobby's kept too, the report over the level wanting it again) */
			memcpy(f, h2_menu_level_made, sizeof(*f));
			made = TRUE;
		}
		else
		{
			made = h2_menu_make_at_load(tag_get_name(global_scenario_index) + 3, h2_menu_scene() ? H2_MENU_MADE_LAZY :
				H2_MENU_MADE_TEXTURES, f, &h2_menu_level);
			h2_menu_level_scenario = made ? global_scenario_index : NONE;
			if (made && (h2_menu_level_made || (h2_menu_level_made = h2_heap_kept_malloc(sizeof(*h2_menu_level_made))) != NULL))
				memcpy(h2_menu_level_made, f, sizeof(*f));
			/* (the lobby's menu and its art's textures let go while a game
			level plays - 600 KB of the C heap, ~18 MB of user RAM: made again
			from mainmenu.map when the lobby is next up; kept over the main
			menu scene, which the lobby comes back to) */
			if (h2_menu_lobby_made && !h2_menu_scene())
			{
				h2_heap_kept_free(h2_menu_lobby_made);
				h2_menu_lobby_made = NULL;
				h2_menu_textures_discard(&h2_menu_art);
				h2_menu_slot_forget(H2_MENU_SLOT_LOBBY);
			}
		}
	}
	/* (a test: HALO_H2_MENU_DUMP=path writes the menu made at load, to compare with the level's .h2menu) */
	if (made && getenv("HALO_H2_MENU_DUMP") && !h2_menu.lobby_loading)
	{
		FILE *dump = fopen(getenv("HALO_H2_MENU_DUMP"), "wb");

		if (dump)
		{
			fwrite(f, sizeof(*f), 1, dump);
			fclose(dump);
		}
	}
	if (!made)
	{
		platform_log("h2 menu: %s's menu could not be made from the map", h2_menu.lobby_loading ? "mainmenu" :
			tag_get_name(global_scenario_index) + 3);
		return;
	}
	if (f->signature == H2_MENU_FILE_SIGNATURE && f->version == H2_MENU_FILE_VERSION &&
		f->bitmap_count >= 0 && f->bitmap_count <= H2_MENU_MAXIMUM_BITMAPS && f->text_count >= 0 &&
		f->text_count <= H2_MENU_MAXIMUM_TEXTS && f->font_count >= 0 && f->font_count <= H2_MENU_MAXIMUM_FONTS &&
		f->skin_count >= 0 && f->skin_count <= H2_MENU_MAXIMUM_SKINS)
	{
		for (k = 0; k < f->bitmap_count; k++)
		{
			f->bitmaps[k].tag[sizeof(f->bitmaps[k].tag) - 1] = 0;
			f->bitmaps[k].tag_other[sizeof(f->bitmaps[k].tag_other) - 1] = 0;
			h2_menu.bitmap_tags[k] = f->bitmaps[k].tag[0] ? h2_menu_tag(f->bitmaps[k].tag) : NONE;
			h2_menu.bitmap_other_tags[k] = f->bitmaps[k].tag_other[0] ? h2_menu_tag(f->bitmaps[k].tag_other) : NONE;
		}
		for (k = 0; k < f->font_count; k++)
		{
			f->fonts[k].tag[sizeof(f->fonts[k].tag) - 1] = 0;
			h2_menu.font_tags[k] = h2_menu_tag(f->fonts[k].tag);
		}
		for (k = 0; k < f->text_count; k++)
			f->texts[k].words[H2_MENU_DESCRIPTION - 1] = 0;
		for (k = 0; k < f->skin_count; k++)
		{
			if (f->skins[k].animation_count < 0 || f->skins[k].animation_count > H2_MENU_MAXIMUM_ANIMATIONS)
				f->skins[k].animation_count = 0;
		}
		for (k = 0; k < H2_MENU_SCREENS; k++)
		{
			struct h2_menu_file_screen *screen = &f->screens[k];
			long i;

			screen->header[H2_MENU_WORDS - 1] = 0;
			if (screen->item_count < 0 || screen->item_count > H2_MENU_MAXIMUM_ITEMS)
				screen->item_count = 0;
			if (screen->list_skin >= f->skin_count)
				screen->list_skin = NONE;
			for (i = 0; i < screen->item_count; i++)
			{
				screen->items[i][H2_MENU_WORDS - 1] = 0;
				screen->item_ids[i][95] = 0;
				screen->descriptions[i][H2_MENU_DESCRIPTION - 1] = 0;
			}
		}
		h2_menu.loaded = TRUE;
		h2_menu_campaign_master_valid = FALSE;
		h2_menu_main_additions(&f->screens[H2_MENU_SCREEN_MAIN]);
		h2_menu_controller_additions(&f->screens[H2_MENU_SCREEN_CONTROLLER]);
		h2_menu_video_additions(&f->screens[H2_MENU_SCREEN_VIDEO]);
		h2_menu_field_of_view_addition(&f->screens[H2_MENU_SCREEN_MP_PAUSE]);
		h2_menu_field_of_view_addition(&f->screens[H2_MENU_SCREEN_SP_PAUSE]);
		h2_menu_hide_unavailable(f);
		h2_menu_messages_live_addition(&f->screens[H2_MENU_SCREEN_LIVE]);
		h2_menu_online_games_live_addition(&f->screens[H2_MENU_SCREEN_LIVE]);
		/* (the lobby's loads too: the lobby is shown over the main menu, and
		its load clears the focus the main menu comes back with) */
		if (h2_menu_main_chosen[0])
		{
			struct h2_menu_file_screen const *main_screen = &f->screens[H2_MENU_SCREEN_MAIN];

			for (k = 0; k < main_screen->item_count; k++)
			{
				if (!strcmp(main_screen->item_ids[k], h2_menu_main_chosen))
				{
					h2_menu.focus[H2_MENU_SCREEN_MAIN] = k;
					if (!h2_menu.lobby_loading)
						platform_log("h2 menu: the main menu's focus on %s, chosen last", h2_menu_main_chosen);
				}
			}
		}
		/* (asked again from the lobby: its game select open over the main menu) */
		if (!h2_menu.lobby_loading && h2_menu.reopen != NONE && h2_menu.reopen > 0 && h2_menu.reopen < H2_MENU_SCREENS)
		{
			h2_menu.stack[1] = h2_menu.reopen;
			h2_menu.depth = 2;
			/* (the error dialog: over Xbox Live, a code's) */
			if (h2_menu.reopen == H2_MENU_SCREEN_ERROR)
			{
				h2_menu.stack[1] = H2_MENU_SCREEN_LIVE;
				h2_menu.stack[2] = H2_MENU_SCREEN_ERROR;
				h2_menu.depth = 3;
				platform_log("h2 menu: %s opened over Xbox Live", h2_menu.file->screens[H2_MENU_SCREEN_ERROR].name);
				platform_log("h2 menu: error: %s", h2_menu_keyboard.error);
			}
			h2_menu.reopen = NONE;
		}
		/* (the run's first main menu: Halo 2 Vista's attract screen first,
		"PRESS ANY KEY TO CONTINUE" - its start_screen; HALO_H2_START_SCREEN=0
		none) */
		else if (!h2_menu.lobby_loading && !h2_menu.attract_shown && f->screens[H2_MENU_SCREEN_START].name[0] &&
			!(getenv("HALO_H2_START_SCREEN") && !strcmp(getenv("HALO_H2_START_SCREEN"), "0")))
		{
			h2_menu.attract_shown = TRUE;
			h2_menu.stack[0] = H2_MENU_SCREEN_START;
		}
		platform_log("h2 menu: %ld bitmaps, %ld texts, %ld fonts, %ld skins (%s)", f->bitmap_count, f->text_count, f->font_count,
			f->skin_count, "made at load, no file");
		h2_menu_slot_keep(h2_menu.lobby_loading ? H2_MENU_SLOT_LOBBY : H2_MENU_SLOT_LEVEL);
		/* (the C heap and the window with the menu up: file and made at load compared) */
		platform_memory_log(h2_menu.lobby_loading ? "h2 lobby menu loaded" : "h2 menu loaded",
			h2_menu.lobby_loading ? "mainmenu" : tag_get_name(global_scenario_index) + 3);
	}
}

/* (each frame, h2_menu_main_menu_update) a level's textures made at load
let go once another level is up (a Halo 2 level's own are made again as
it loads; this engine's levels have none) */
static void h2_menu_level_textures_update(void)
{
	h2_menu_lazy_close();
	if (h2_menu_level.count && global_scenario_index != h2_menu_level_scenario)
	{
		h2_menu_textures_discard(&h2_menu_level);
		h2_menu_level_scenario = NONE;
		h2_menu_slot_forget(H2_MENU_SLOT_LEVEL);
	}
	/* (made at load: a Halo 2 level's pause menu made as the level starts,
	not when the pause is first opened - the make takes a Vita a moment) */
	if (!h2_menu.lobby_loading && global_scenario_index != NONE &&
		h2_menu.scenario_index != global_scenario_index && h2_rules_level() && !h2_menu_scene() && game_in_progress())
	{
		h2_menu_load();
	}
}

/* (cache_files.c, as a map's tags go) a Halo 2 level's own menu textures
(its pause menu's; the main menu scene's images) let go with it, not held
until another level is up: the next level's make has their user RAM (the
side blocks). The lobby's art stays, as h2_menu_load keeps it */
void h2_menu_map_unloaded(void)
{
	/* (the next map's scenario may have this one's tag index) */
	h2_menu_slot_forget(H2_MENU_SLOT_LEVEL);
	if (h2_menu_level.count)
	{
		platform_log("h2 menu: %ld level textures let go with the map", h2_menu_level.count);
		h2_menu_lazy_close();
		h2_menu_textures_discard(&h2_menu_level);
		h2_menu_level_scenario = NONE;
		h2_menu_slot_forget(H2_MENU_SLOT_LEVEL);
		h2_menu.scenario_index = NONE;
	}
}

/* (h2_world_load.inc, a structure BSP switch refused for memory, before it
is tried again) the level's pause menu textures let go - 4.8 MB of user RAM
on Cairo (the side blocks) - unless the pause is up: made again from the
map as the level plays on (h2_menu_level_textures_update, the next
frames), the same textures. TRUE if they were let go */
boolean h2_menu_level_textures_release(void)
{
	if (h2_menu.pause || !h2_menu_level.count || h2_menu_scene())
		return FALSE;
	h2_menu_map_unloaded();
	return TRUE;
}

/* ---- drawing */

/* (the screen being drawn: its elements' own animations - Halo 2's
transitions in, the file's motions - from when it opened; off for a
screen drawn behind another) */
static boolean h2_menu_motion_on;
static boolean h2_menu_motion_out;  /* (the screen closing: its transitions out) */
static unsigned long h2_menu_motion_start, h2_menu_motion_now;


/* the screen's frame: its origin (the centre) and pixels a unit */
struct h2_menu_frame
{
	real x, y, scale;
};

static void h2_menu_frame_get(struct h2_menu_frame *frame)
{
	real width = (real)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	real height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);

	frame->scale = height / 960.0f;
	frame->x = (real)render.camera.viewport_bounds.x0 + 0.5f * width;
	frame->y = (real)render.camera.viewport_bounds.y0 + 0.5f * height;
}

/* (tests: HALO_H2_MENU_MOTION_SLOW=n - the animations n times slower, to be seen) */
static real h2_menu_motion_slow(void)
{
	char const *slow = getenv("HALO_H2_MENU_MOTION_SLOW");

	return slow && atof(slow) > 1.0 ? (real)atof(slow) : 1.0f;
}

static real h2_menu_motion(short animation, unsigned long delay, struct h2_menu_frame const *frame, struct h2_menu_frame *out)
{
	struct h2_menu_file const *f = h2_menu.file;
	struct h2_menu_file_motion_keys const *m;
	real t, u, fraction, a, x, y, z, last, projection, s;
	long i, j;

	*out = *frame;
	if (!h2_menu_motion_on || !f || animation < 0 || animation >= f->motion_count)
		return h2_menu_motion_on && h2_menu_motion_out ? 0.0f : 1.0f;
	m = h2_menu_motion_out ? &f->motions[animation].out : &f->motions[animation].in;
	if (m->period <= 0 || m->count < 1)
		return h2_menu_motion_out ? 0.0f : 1.0f;
	t = (real)((long)(h2_menu_motion_now - h2_menu_motion_start) - (long)delay) / ((real)m->period * h2_menu_motion_slow());
	t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
	u = t * (real)(m->count - 1);
	i = (long)u;
	i = i >= m->count - 1 ? m->count - 1 : i;
	j = i + 1 < m->count ? i + 1 : i;
	fraction = u - (real)i;
	a = m->alpha[i] + (m->alpha[j] - m->alpha[i]) * fraction;
	x = m->x[i] + (m->x[j] - m->x[i]) * fraction;
	y = m->y[i] + (m->y[j] - m->y[i]) * fraction;
	z = m->z[i] + (m->z[j] - m->z[i]) * fraction;
	/* (in: over its last keyframe's - in place -; out: over its first's) */
	last = h2_menu_motion_out ? m->alpha[0] : m->alpha[m->count - 1];
	projection = f->projection > 0.0f ? f->projection : 100.0f;
	s = z > -0.9f * projection ? projection / (projection + z) : 10.0f;
	out->scale = frame->scale * s;
	out->x = frame->x + x * s * frame->scale;
	out->y = frame->y - y * s * frame->scale;
	a = last > 0.0f ? a / last : 1.0f;
	return a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a;
}

/* half the screen's width in units */
static real h2_menu_half_width(struct h2_menu_frame const *frame)
{
	real width = (real)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);

	return frame->scale > 0.0f ? 0.5f * width / frame->scale : 640.0f;
}

/* whether the menu's files are the Xbox's, laid out as the
Xbox lays them */
static boolean h2_menu_xbox(void)
{
	static int wanted = -1;

	if (wanted < 0)
	{
		char const *setting = getenv("HALO_H2_MENU_XBOX_LAYOUT");

		wanted = !(setting && !strcmp(setting, "0"));
	}
	return wanted && h2_menu.file && h2_menu.file->units >= 2;
}

/* (the Xbox's layout) how much wider than 4:3 the screen is: the game
shell's frame and the bands across the screen stretched by it */
static real h2_menu_xbox_wide(void)
{
	real width = (real)(render.camera.viewport_bounds.x1 - render.camera.viewport_bounds.x0);
	real height = (real)(render.camera.viewport_bounds.y1 - render.camera.viewport_bounds.y0);
	real wide = height > 0.0f ? width / height * 0.75f : 1.0f;

	return wide > 1.0f ? wide : 1.0f;
}

/* (a bitmap's x stretched by this about the frame's middle: the Xbox's
frame on a wide screen) */
static real h2_menu_wide = 1.0f;

/* whether a screen is drawn over the game shell's background, its header
and button key in its bars: not the Xbox's popups */
static boolean h2_menu_shell_screen(short index)
{
	if (h2_menu_xbox() && (H2_MENU_POPUP_SCREEN(index) || H2_MENU_CHOOSER_SCREEN(index)))
		return FALSE;
	/* (a level's pause and the screens over it: dialogs over the game, no
	shell behind them) */
	if (h2_menu.pause)
		return FALSE;
	return H2_MENU_SHELL_SCREEN(index);
}

/* the bars' header and button key: their middle's height, the header's
left and the key's right end */
static real h2_menu_bar_y(boolean top)
{
	if (h2_menu_xbox())
		return top ? H2_MENU_XBOX_BAR_Y : -H2_MENU_XBOX_BAR_Y;
	return top ? H2_MENU_TOP_BAR_Y : H2_MENU_BOTTOM_BAR_Y;
}

static real h2_menu_bar_x(struct h2_menu_frame const *bars, boolean left)
{
	if (h2_menu_xbox())
		return (left ? H2_MENU_XBOX_BAR_LEFT : H2_MENU_XBOX_BAR_RIGHT) * h2_menu_xbox_wide();
	return left ? -h2_menu_half_width(bars) + H2_MENU_BAR_INSET : h2_menu_half_width(bars) - H2_MENU_BAR_INSET;
}

/* (everything drawn faded by this: the main menu's items fading in, the
main menu faint behind a dialog, a dialog fading in as it opens) */
static real h2_menu_fade = 1.0f;
/* (a bitmap's tint - a player row's bar in its player's colour) */
static real h2_menu_tint[3] = { 1.0f, 1.0f, 1.0f };
/* (a lobby row drawn flat, h2_menu_row_flat: its skin's bar left out) */
static boolean h2_menu_row_bar_hidden;
/* (a lobby row's nameplate - h2_nameplate.c -: the image of the pregame
lobby's item_background its player's level draws, 0 the plain bar, and
its tint and alpha when the row is drawn flat; every image is a bitmap of
the skin's, h2_menu_make.c's) */
static short h2_menu_row_plate;
static real h2_menu_plate_tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

/* an element's frame and alpha now, its animation `animation` played from
the screen's opening (and `delay` milliseconds): its keyframes evenly over
its period, the offset moved in units and away by z (drawn at the
projection plane's distance over its own, about the screen's centre), the
alpha its keyframes' over their last's - an element's own colour is its
look once in place */
static real h2_menu_motion(short animation, unsigned long delay, struct h2_menu_frame const *frame, struct h2_menu_frame *out);
/* (the pregame lobby: h2_menu_lobby_contents) */
static boolean h2_menu_lobby_rows_fit(void);
static char const *h2_menu_lobby_playlist_title(void);

static pixel32 h2_menu_color(real alpha, real red, real green, real blue)
{
	real const channels[4] = { alpha * h2_menu_fade, red, green, blue };
	unsigned long value = 0;
	int k;

	for (k = 0; k < 4; k++)
	{
		real c = channels[k] < 0.0f ? 0.0f : channels[k] > 1.0f ? 1.0f : channels[k];

		value = (value << 8) | (unsigned long)(c * 255.0f + 0.5f);
	}
	return (pixel32)value;
}

/* a rectangle of a bitmap (u0..u1, v0..v1) over the screen's x0..x1,
y0..y1 (h2_hud.c's quad) */
static void h2_menu_quad(struct bitmap_data *bitmap, real x0, real y0, real x1, real y1, real u0, real v0, real u1, real v1,
	pixel32 color, short blend)
{
	struct dynamic_screen_vertex vertices[4];
	struct rasterizer_dynamic_screen_geometry_parameters parameters;
	short k;

	for (k = 0; k < 4; k++)
	{
		boolean right = ((k + 1) & 2) != 0, bottom = k > 1;

		vertices[k].position.x = right ? x1 : x0;
		vertices[k].position.y = bottom ? y1 : y0;
		vertices[k].texture_coordinates.x = right ? u1 : u0;
		vertices[k].texture_coordinates.y = bottom ? v1 : v0;
		vertices[k].color = color;
	}
	csmemset(&parameters, 0, sizeof(parameters));
	parameters.map_texture_scale[0].i = parameters.map_texture_scale[0].j = 1.0f;
	parameters.map_scale[0].i = parameters.map_scale[0].j = 1.0f;
	parameters.framebuffer_blend_function = blend;
	parameters.map[0] = bitmap;
	rasterizer_psuedo_dynamic_screen_quad_draw(&parameters, vertices);
}

static struct bitmap_data *h2_menu_bitmap(long tag)
{
	struct h2_menu_texture *entry = NULL;

	if (tag >= H2_MENU_ART_TAG && tag < H2_MENU_ART_TAG + H2_MENU_TEXTURE_TAGS)
		entry = tag - H2_MENU_ART_TAG < h2_menu_art.count ? &h2_menu_art.entries[tag - H2_MENU_ART_TAG] : NULL;
	else if (tag >= H2_MENU_LEVEL_TAG && tag < H2_MENU_LEVEL_TAG + H2_MENU_TEXTURE_TAGS)
		entry = tag - H2_MENU_LEVEL_TAG < h2_menu_level.count ? &h2_menu_level.entries[tag - H2_MENU_LEVEL_TAG] : NULL;
	else
		return tag != NONE ? bitmap_group_get_bitmap_from_sequence(tag, 0, 0) : NULL;
	if (!entry)
		return NULL;
	/* (a lazy image: made when first drawn, again when let go) */
	if (!entry->bitmap && entry->lazy && !entry->failed)
		h2_menu_lazy_make(entry);
	entry->drawn = h2_menu_frame;
	return entry->bitmap;
}

/* ---------- the mouse (halo_ui_pointer.h; ui_widget.c hands it here while
this menu is what is on the screen)

What can be pointed at is noted as it is drawn, in the units the quads are
drawn in; the next frame's pointer is looked up in those. A hover moves the
focus, a left click presses A on what is under it, a right click B, the wheel
up and down: presses of the inputs every screen reads, h2_menu_pressed. A
touch screen's tap is the same click: h2_menu_pointer_wanted is all that keeps
this off the Vita. */

enum
{
	H2_MENU_TARGETS = 96,
	/* (a press not read by then is dropped: a screen that has no use for it) */
	H2_MENU_POINTER_PRESS_MS = 300,
	/* (drawn this recently: this menu is up) */
	H2_MENU_POINTER_DRAWN_MS = 250,

	/* what a target is */
	H2_MENU_TARGET_ITEM = 0,     /* an item of the list, a key of the keyboard */
	H2_MENU_TARGET_LOBBY_TAB,
	H2_MENU_TARGET_PCR_TAB,
	H2_MENU_TARGET_PCR_CHOICE,   /* a row of the report's leave question */
	H2_MENU_TARGET_ACCEPT,       /* the button key's A */
	H2_MENU_TARGET_BACK,         /* the button key's B */
};

static struct
{
	struct h2_menu_target
	{
		short kind;
		long value;
		real x0, y0, x1, y1;
	} targets[H2_MENU_TARGETS];
	long count;
	/* (the targets' units less the pointer's: h2_menu_pointer_begin) */
	real margin;
	unsigned long drawn;
	short presses[NUMBER_OF_H2_MENU_INPUTS];
	unsigned long pressed_at;
} h2_menu_pointer;

/* (the game's screen is wider than the menus' 640 by this each side; the
pointer's x counts from the 640's left) */
static real h2_menu_pointer_margin(void)
{
	extern long halo_screen_width(void);

	return (real)(halo_screen_width() - 640) / 2.0f;
}

/* the targets of the frame being drawn begin */
static void h2_menu_pointer_begin(real margin)
{
	h2_menu_pointer.count = 0;
	h2_menu_pointer.margin = margin;
	h2_menu_pointer.drawn = system_milliseconds();
}

static void h2_menu_target_add(short kind, long value, real x0, real y0, real x1, real y1)
{
	struct h2_menu_target *t;

	if (h2_menu_pointer.count >= H2_MENU_TARGETS)
		return;
	t = &h2_menu_pointer.targets[h2_menu_pointer.count++];
	t->kind = kind;
	t->value = value;
	t->x0 = MIN(x0, x1), t->x1 = MAX(x0, x1);
	t->y0 = MIN(y0, y1), t->y1 = MAX(y0, y1);
}

/* a target from units: left, right, and top, bottom as Halo 2's (up positive) */
static void h2_menu_target_units(struct h2_menu_frame const *frame, short kind, long value, real left, real top, real right, real bottom)
{
	h2_menu_target_add(kind, value, frame->x + left * frame->scale, frame->y - top * frame->scale,
		frame->x + right * frame->scale, frame->y - bottom * frame->scale);
}

/* a bitmap widget, its top-left at (x, y) units, alpha its; one that
scrolls (texture wraps a second) drawn in two pieces where it wraps */
static void h2_menu_draw_bitmap(struct h2_menu_frame const *frame, struct h2_menu_file_bitmap const *b, long tag, real x, real y,
	real alpha, real seconds)
{
	struct bitmap_data *bitmap = h2_menu_bitmap(tag);
	real sx = b->scale[0] > 0.0f ? b->scale[0] : 1.0f, sy = b->scale[1] > 0.0f ? b->scale[1] : 1.0f;
	real u1 = b->canvas_width ? (real)b->width / (real)b->canvas_width : 1.0f;
	real v1 = b->canvas_height ? (real)b->height / (real)b->canvas_height : 1.0f;
	real x0 = frame->x + x * frame->scale * h2_menu_wide, y0 = frame->y - y * frame->scale;
	real x1 = x0 + (real)b->width * sx * frame->scale * h2_menu_wide, y1 = y0 + (real)b->height * sy * frame->scale;
	short blend = b->blend == H2_MENU_BLEND_MULTIPLY ? H2_MENU_FRAMEBUFFER_MULTIPLY : H2_MENU_FRAMEBUFFER_ALPHA_BLEND;
	pixel32 color = h2_menu_color(alpha, h2_menu_tint[0], h2_menu_tint[1], h2_menu_tint[2]);
	real shift;

	if (!bitmap || alpha <= 0.0f)
		return;
	shift = b->wraps[0] * seconds;
	shift -= (real)floor(shift);
	if (shift <= 0.0f || u1 < 1.0f)
	{
		h2_menu_quad(bitmap, x0, y0, x1, y1, 0.0f, 0.0f, u1, v1, color, blend);
		return;
	}
	/* (scrolling left: the texture's part from shift to its end, then its
	start to shift) */
	{
		real split = x0 + (x1 - x0) * (1.0f - shift);

		h2_menu_quad(bitmap, x0, y0, split, y1, shift, 0.0f, 1.0f, v1, color, blend);
		h2_menu_quad(bitmap, split, y0, x1, y1, 0.0f, 0.0f, shift, v1, color, blend);
	}
}

/* a run of a text's width in units */
static real h2_menu_text_width(struct h2_menu_file_font const *font, char const *text, long length)
{
	real width = 0.0f;
	long k;

	for (k = 0; k < length && text[k]; k++)
	{
		int c = (unsigned char)text[k] - H2_MENU_FIRST_GLYPH;

		if (c >= 0 && c < H2_MENU_GLYPHS)
			width += (real)font->glyphs[c].advance;
	}
	return width;
}

/* a text with its button icons (A, B, X, Y) as the device in use shows them:
the controller's icons as they are, and while the prompts show the
keyboard's keys, each icon the key that presses it in the menus, "[ENTER]
SELECT [BACKSPACE] DONE" - the HUD's own answer for a button's key
(input_abstraction_port_icon_key), in capitals as the button keys' words.
The text itself with nothing to change, else out. back: where B's part
begins in the text returned (NULL: no B); accept: whether it has A's */
static char const *h2_menu_keys_text(char const *text, char *out, long size, char const **back, boolean *accept)
{
	boolean input_abstraction_port_icon_key(short local_player_index, short icon_type, boolean menus, wchar_t *text, long count);
	int halo_keyboard_prompts(void);
	long n = 0, k, back_at = NONE;

	if (back)
		*back = text ? strchr(text, (char)(H2_MENU_FIRST_ICON + 1)) : NULL;
	if (accept)
		*accept = text && strchr(text, (char)H2_MENU_FIRST_ICON);
	/* (a text with no icon, most of them: itself, whatever its length) */
	for (k = 0; text && text[k] && ((unsigned char)text[k] < H2_MENU_FIRST_ICON || (unsigned char)text[k] >= H2_MENU_FIRST_ICON + 4); k++)
		;
	if (!text || !text[k] || !halo_keyboard_prompts())
		return text;
	for (; *text && n < size - 1; text++)
	{
		int icon = (unsigned char)*text - H2_MENU_FIRST_ICON;
		wchar_t key[40];

		if (icon == 1)
			back_at = n;
		/* (the icons are the HUD's first four button icons, in its order) */
		if (icon >= 0 && icon < 4 && input_abstraction_port_icon_key(0, (short)icon, TRUE, key, NUMBEROF(key)))
		{
			for (k = 0; key[k] && n < size - 1; k++)
				out[n++] = key[k] >= 'a' && key[k] <= 'z' ? (char)(key[k] - 'a' + 'A') : key[k] < 0x80 ? (char)key[k] : '?';
		}
		else
			out[n++] = *text;
	}
	out[n] = 0;
	if (back)
		*back = back_at != NONE ? out + back_at : NULL;
	return out;
}

/* the title screen's line for the device in use. Each file set has one
line: the Xbox disc's "PRESS START TO CONTINUE", and Halo 2 Vista's "PRESS
ANY KEY TO CONTINUE" in MCC's files. A pad on MCC's files was told to press
a key, and a keyboard on the Xbox's to press START. Both are Halo 2's own
words, so each device gets its own on either set (the English lines; another
language's line stays as its file has it) */
static char const *h2_menu_start_words(short index, char const *words)
{
	int halo_keyboard_prompts(void);

	if (index != H2_MENU_SCREEN_START)
		return words;
	if (!strcmp(words, "PRESS ANY KEY TO CONTINUE") && !halo_keyboard_prompts())
		return "PRESS START TO CONTINUE";
	if (!strcmp(words, "PRESS START TO CONTINUE") && halo_keyboard_prompts())
		return "PRESS ANY KEY TO CONTINUE";
	return words;
}

/* for the mouse: a right-aligned button key's words - "(A) SELECT (B) BACK" -
each its button's, from its icon (or its key) on */
static void h2_menu_button_key_targets(struct h2_menu_frame const *frame, struct h2_menu_file_text const *t, char const *text)
{
	struct h2_menu_file_font const *font;
	real right = (real)MAX(t->bounds[1], t->bounds[3]), top = (real)MAX(t->bounds[0], t->bounds[2]), bottom = (real)MIN(t->bounds[0], t->bounds[2]);
	real total, back;
	char const *b;
	char keys[H2_MENU_DESCRIPTION + 96];
	boolean accept;

	if (!text || !text[0] || t->font >= h2_menu.file->font_count)
		return;
	font = &h2_menu.file->fonts[t->font];
	text = h2_menu_keys_text(text, keys, sizeof(keys), &b, &accept);
	total = h2_menu_text_width(font, text, (long)strlen(text));
	back = b ? h2_menu_text_width(font, b, (long)strlen(b)) : 0.0f;
	if (b)
		h2_menu_target_units(frame, H2_MENU_TARGET_BACK, 0, right - back, top, right + 20.0f, bottom);
	if (accept)
		h2_menu_target_units(frame, H2_MENU_TARGET_ACCEPT, 0, right - total - 20.0f, top, right - back, bottom);
}

/* a line of a text (length characters) drawn from pen (units) on its baseline */
/* (a line's shadow being drawn: its words alone, no button icon's) */
static boolean h2_menu_line_shadow;

#if !defined(HALO_VITA) && !defined(HALO_GXM_NULL)
float halo_screen_pixel_scale(void);
#else
#define halo_screen_pixel_scale() 1.0f
#endif

/* (the menus' words at the display's pixels: the menu's canvas is drawn
scaled to the window - 1.125 times MCC's fonts at 1080 lines, 0.75 at 720;
the Xbox disc's, made for 640x480, twice that - and its font pages with it.
A line's letters are drawn instead from the font made at the display's
size (h2_font_atlas_get: the family's size nearest it, a texel a pixel),
each on whole pixels, stepped on by that one font's own advances - the
menu font's rule for the Xbox's Conduit, its origin added, kept - and the
little the line then differs from the menu's measure of it shared out
between its letters, so the line begins and ends where the menu laid it
out: wrapping, justification and the mouse's targets are as they were. The
button icons come from the menu's page as before. HALO_H2_SHARP_FONTS=0, or
no font files: the menu's page for everything) */
/* (a screen's elements fly in and out by their animations' depth,
h2_menu_motion: a size for a frame each. A font is made for a size only
once that size has been drawn at for a fifth of a second - a screen at
rest; a moving line draws from the menu's page meanwhile) */
static boolean h2_menu_sharp_size_settled(real size)
{
	static struct
	{
		long key;
		unsigned long first, last;
	} sizes[8];
	long key = (long)floor(size * 64.0f + 0.5f), k, oldest = 0;
	unsigned long now = system_milliseconds();

	for (k = 0; k < (long)NUMBEROF(sizes); k++)
	{
		if (sizes[k].key == key && sizes[k].last)
		{
			if (now - sizes[k].last > 250)
				sizes[k].first = now;
			sizes[k].last = now ? now : 1;
			return now - sizes[k].first >= 200;
		}
		if (sizes[k].last < sizes[oldest].last)
			oldest = k;
	}
	sizes[oldest].key = key;
	sizes[oldest].first = now;
	sizes[oldest].last = now ? now : 1;
	return FALSE;
}

static void h2_menu_draw_line(struct h2_menu_frame const *frame, struct h2_menu_file_font const *font, struct bitmap_data *page,
	char const *text, long length, real pen, real baseline, pixel32 color)
{
	real pixels = (real)halo_screen_pixel_scale();
	struct bitmap_data *sharp_page = NULL;
	struct h2_font_atlas const *sharp;
	boolean origin_steps = h2_menu_xbox() && !strncmp(font->name, "conduit", 7);
	real line = 0.0f, tracking = 0.0f, sharp_pen = 0.0f;
	long k;

	if (!(pixels > 0.0f && pixels < 16.0f))
		pixels = 1.0f;
	sharp = font->custom_font >= 0 && h2_menu_sharp_size_settled(frame->scale * pixels) ?
		h2_font_atlas_get(font->custom_font, frame->scale * pixels, &sharp_page) : NULL;
	if (sharp)
	{
		real menu_width = 0.0f, sharp_width = 0.0f;
		long letters = 0;

		for (k = 0; k < length && text[k]; k++)
		{
			int c = (unsigned char)text[k] - H2_MENU_FIRST_GLYPH;

			if (c < 0 || c >= H2_FONT_ATLAS_GLYPHS)
				continue;
			menu_width += (real)font->glyphs[c].advance;
			sharp_width += sharp->glyphs[c].advance + (origin_steps ? sharp->glyphs[c].origin_step : 0.0f);
			letters++;
		}
		if (letters)
			tracking = (menu_width * frame->scale * pixels - sharp_width) / (real)letters;
		sharp_pen = (real)floor((frame->x + pen * frame->scale) * pixels + 0.5f);
		line = (real)floor((frame->y - baseline * frame->scale) * pixels + 0.5f);
	}
	for (k = 0; k < length && text[k]; k++)
	{
		int c = (unsigned char)text[k] - H2_MENU_FIRST_GLYPH;
		struct h2_menu_file_glyph const *g;

		if (c < 0 || c >= H2_MENU_GLYPHS)
			continue;
		g = &font->glyphs[c];
		if (sharp && c < H2_FONT_ATLAS_GLYPHS)
		{
			struct h2_font_atlas_glyph const *a = &sharp->glyphs[c];

			if (a->width)
			{
				real gx = (real)floor(sharp_pen + a->origin_x + 0.5f);
				real gy = line - (real)floor(a->origin_y + 0.5f);

				h2_menu_quad(sharp_page, gx / pixels, gy / pixels, (gx + (real)a->width) / pixels, (gy + (real)a->height) / pixels,
					(real)a->x / (real)sharp->width, (real)a->y / (real)sharp->height, (real)(a->x + a->width) / (real)sharp->width,
					(real)(a->y + a->height) / (real)sharp->height, color, H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
			sharp_pen += a->advance + (origin_steps ? a->origin_step : 0.0f) + tracking;
			continue;
		}
		/* (a button icon, or every character without the sharp font: from
		the menu's page, at the sharp letters' pen) */
		if (sharp)
			pen = (sharp_pen / pixels - frame->x) / frame->scale;
		if (g->width && g->height && !(h2_menu_line_shadow && c >= H2_MENU_FIRST_ICON - H2_MENU_FIRST_GLYPH))
		{
			/* (a button icon: its own colours, the text's alpha) */
			pixel32 glyph_color = c >= H2_MENU_FIRST_ICON - H2_MENU_FIRST_GLYPH ? ((color & 0xFF000000) | 0x00FFFFFF) : color;

			real gx = frame->x + (pen + (real)g->origin_x) * frame->scale;
			real gy = frame->y - (baseline + (real)g->origin_y) * frame->scale;
			real gs = g->scale > 0 ? (real)g->scale : 1.0f;

#ifdef HALO_HANDHELD_PROMPT_BUTTONS
			/* (a handheld: the A, B, X and Y pictures as its own buttons, drawn by the overlay in the picture's box) */
			if (c >= H2_MENU_FIRST_ICON - H2_MENU_FIRST_GLYPH && c < H2_MENU_FIRST_ICON - H2_MENU_FIRST_GLYPH + 4 &&
				hud_buttons_draw((short)(c - (H2_MENU_FIRST_ICON - H2_MENU_FIRST_GLYPH)), gx, gy, (real)g->width * gs * frame->scale,
					(real)g->height * gs * frame->scale, (real)(color >> 24) / 255.0f))
			{
				pen += (real)g->advance;
				sharp_pen += (real)g->advance * frame->scale * pixels;
				continue;
			}
#endif
			/* (a button icon bigger than the letters: drawn at the line's
			size, h2_menu_icon_fit, its top kept at the ascent) */
			if (c >= H2_MENU_FIRST_ICON - H2_MENU_FIRST_GLYPH)
				gs *= h2_menu_icon_fit(font->ascent, (real)g->height * gs);
			h2_menu_quad(page, gx, gy, gx + (real)g->width * gs * frame->scale, gy + (real)g->height * gs * frame->scale,
				(real)g->x / (real)font->page_width, (real)g->y / (real)font->page_height,
				(real)(g->x + g->width) / (real)font->page_width, (real)(g->y + g->height) / (real)font->page_height, glyph_color,
				H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		}
		pen += (real)g->advance;
		sharp_pen += (real)g->advance * frame->scale * pixels;
	}
}

static boolean h2_menu_workshop_level(char const *id);

/* (port) a Workshop map's picture, made for its map select row (h2_menu_make.c's "h2\\menu\\workshop <level>"):
NULL for none */
static struct bitmap_data *h2_menu_workshop_picture(char const *level)
{
	static char const prefix[] = "h2\\menu\\workshop ";
	long k;

	for (k = 0; level && k < h2_menu.file->bitmap_count; k++)
	{
		struct h2_menu_file_bitmap const *bitmap = &h2_menu.file->bitmaps[k];

		if (bitmap->owner == H2_MENU_SCREEN_MAP_SELECT && !strncmp(bitmap->tag, prefix, sizeof(prefix) - 1) &&
			!strcmp(bitmap->tag + sizeof(prefix) - 1, level) && h2_menu.bitmap_tags[k] != NONE)
		{
			return h2_menu_bitmap(h2_menu.bitmap_tags[k]);
		}
	}
	return NULL;
}

/* a text drawn in its bounds (units, the origin added), justified as its
flags say (bit 0 left, bit 1 right, else centred), its top the bounds',
its words wrapped at the bounds' width ("\r\n" and "|n" breaks kept) */
/* (where the last text drawn ended - the top of the line
after its last, in its bounds' units: texts laid out one under another) */
static real h2_menu_text_end;

/* a text drawn in its bounds (units, the origin added), justified as its
flags say (bit 0 left, bit 1 right, else centred), its top the bounds',
its words wrapped at the bounds' width ("\r\n" and "|n" breaks kept) */
static void h2_menu_draw_text(struct h2_menu_frame const *frame, struct h2_menu_file_text const *t, char const *text, real x, real y,
	real alpha)
{
	struct h2_menu_file_font const *font;
	struct bitmap_data *page;
	real left, right, top, bottom, baseline, line_height;
	pixel32 color;
	boolean shadow = FALSE;
	char keys[H2_MENU_DESCRIPTION + 96];

	if (!text || !text[0] || t->font >= h2_menu.file->font_count)
		return;
	font = &h2_menu.file->fonts[t->font];
	if (!(page = h2_menu_bitmap(h2_menu.font_tags[t->font])) || !font->page_width || !font->page_height)
		return;
	/* (its button icons the keyboard's keys while the prompts show keys) */
	text = h2_menu_keys_text(text, keys, sizeof(keys), NULL, NULL);
	left = x + (real)(t->bounds[1] < t->bounds[3] ? t->bounds[1] : t->bounds[3]);
	right = x + (real)(t->bounds[1] < t->bounds[3] ? t->bounds[3] : t->bounds[1]);
	top = y + (real)(t->bounds[0] > t->bounds[2] ? t->bounds[0] : t->bounds[2]);
	bottom = y + (real)(t->bounds[0] > t->bounds[2] ? t->bounds[2] : t->bounds[0]);
	/* (the lines closer than the menus' - their ascent and descent, no leading -
	as the Xbox's location cards) */
	line_height = (real)(font->ascent + font->descent) * 0.85f;
	/* (the Xbox's layout: its Conduit words' lines their ascent and descent
	apart, a dark shadow a pixel down and right of them - the retail game's
	captures) */
	if (h2_menu_xbox() && !strncmp(font->name, "conduit", 7))
	{
		line_height = (real)(font->ascent + font->descent);
		shadow = TRUE;
	}
	baseline = top - (real)font->ascent;
	color = h2_menu_color(alpha * t->color[0], t->color[1], t->color[2], t->color[3]);
	while (*text && baseline - (real)font->descent >= bottom - 0.5f * line_height)
	{
		long length = 0, fits = 0, next;
		real width;

		/* (as many words as fit, or up to a break) */
		while (text[length] && text[length] != '\r' && text[length] != '\n' && !(text[length] == '|' && text[length + 1] == 'n'))
		{
			length++;
			if ((text[length] == ' ' || !text[length] || text[length] == '\r' || text[length] == '\n' || text[length] == '|') &&
				h2_menu_text_width(font, text, length) <= right - left)
			{
				fits = length;
			}
			if (h2_menu_text_width(font, text, length) > right - left && fits)
				break;
		}
		if (!fits || (!text[length] || text[length] == '\r' || text[length] == '\n' || text[length] == '|'))
			fits = length;
		width = h2_menu_text_width(font, text, fits);
		if (shadow)
		{
			h2_menu_line_shadow = TRUE;
			h2_menu_draw_line(frame, font, page, text, fits,
				((t->flags & 1) ? left : (t->flags & 2) ? right - width : 0.5f * (left + right - width)) + 2.0f, baseline - 2.0f,
				h2_menu_color(0.85f * alpha * t->color[0], 0.0f, 0.0f, 0.0f));
			h2_menu_line_shadow = FALSE;
		}
		h2_menu_draw_line(frame, font, page, text, fits,
			(t->flags & 1) ? left : (t->flags & 2) ? right - width : 0.5f * (left + right - width), baseline, color);
		next = fits;
		while (text[next] == ' ' || text[next] == '\r' || text[next] == '\n')
			next++;
		if (text[next] == '|' && text[next + 1] == 'n')
			next += 2;
		baseline -= line_height;
		h2_menu_text_end = baseline + (real)font->ascent - y;
		if (next == 0)
			break;
		text += next;
	}
}

/* (port) a line of text as h2_menu_draw_text wraps it at width: how much of
it the line holds, and where the next line starts (*next; 0 none) */
static long h2_menu_text_line(struct h2_menu_file_font const *font, char const *text, real width, long *next)
{
	long length = 0, fits = 0, after;

	while (text[length] && text[length] != '\r' && text[length] != '\n' && !(text[length] == '|' && text[length + 1] == 'n'))
	{
		length++;
		if ((text[length] == ' ' || !text[length] || text[length] == '\r' || text[length] == '\n' || text[length] == '|') &&
			h2_menu_text_width(font, text, length) <= width)
		{
			fits = length;
		}
		if (h2_menu_text_width(font, text, length) > width && fits)
			break;
	}
	if (!fits || (!text[length] || text[length] == '\r' || text[length] == '\n' || text[length] == '|'))
		fits = length;
	after = fits;
	while (text[after] == ' ' || text[after] == '\r' || text[after] == '\n')
		after++;
	if (text[after] == '|' && text[after + 1] == 'n')
		after += 2;
	*next = after;
	return fits;
}

/* (port) a Workshop map's description - its maker's words, which may be
longer than the box Halo 2 made for its own maps' -: never cut, shown a page
at a time, five seconds each, the box's last line kept clear of the button
prompt under it. What to draw from, the box's bottom moved up a line when it
pages; the text as it is when it fits */
static char const *h2_menu_description_page(struct h2_menu_file_text *shown, char const *text)
{
	struct h2_menu_file_font const *font;
	real top, bottom, line_height, width;
	long fit, lines = 0, page, k, next;
	char const *at = text, *starts[64];

	if (!text || !text[0] || shown->font >= h2_menu.file->font_count)
		return text;
	font = &h2_menu.file->fonts[shown->font];
	width = (real)abs(shown->bounds[3] - shown->bounds[1]);
	top = (real)MAX(shown->bounds[0], shown->bounds[2]);
	bottom = (real)MIN(shown->bounds[0], shown->bounds[2]);
	line_height = (real)(font->ascent + font->descent) * 0.85f;
	if (h2_menu_xbox() && !strncmp(font->name, "conduit", 7))
		line_height = (real)(font->ascent + font->descent);
	/* (the lines h2_menu_draw_text draws in the box) */
	for (fit = 0; top - (real)font->ascent - line_height * (real)fit - (real)font->descent >= bottom - 0.5f * line_height; fit++)
		;
	while (*at && lines < (long)NUMBEROF(starts))
	{
		starts[lines++] = at;
		h2_menu_text_line(font, at, width, &next);
		if (!next)
			break;
		at += next;
	}
	if (lines <= fit || fit < 3)
		return text;
	fit--;
	shown->bounds[shown->bounds[0] < shown->bounds[2] ? 0 : 2] = (short)(bottom + line_height);
	page = (long)((system_milliseconds() / 5000) % (unsigned long)((lines + fit - 1) / fit));
	k = page * fit;
	return starts[k < lines ? k : 0];
}

/* (port) a Workshop map's row's mark: "Workshop", dim, at the right of the
row's text - left out where the map's name leaves no room for it */
static void h2_menu_workshop_mark(struct h2_menu_frame const *frame, struct h2_menu_file_text const *t, char const *name, real x,
	real y, real alpha)
{
	struct h2_menu_file_text shown = *t;
	struct h2_menu_file_font const *font;
	char const *mark = h2_menu_words(N_("Workshop"));
	real width = (real)abs(t->bounds[3] - t->bounds[1]);

	if (t->font >= h2_menu.file->font_count)
		return;
	font = &h2_menu.file->fonts[t->font];
	if (h2_menu_text_width(font, name, (long)strlen(name)) + h2_menu_text_width(font, mark, (long)strlen(mark)) + 12.0f > width)
		return;
	shown.flags = (shown.flags & ~3UL) | 2UL;
	h2_menu_draw_text(frame, &shown, mark, x, y, alpha * 0.5f);
}

/* an item's alpha: its skin's item animations - the focused item's fade
in (the first), the others' the third's */
static real h2_menu_item_alpha(struct h2_menu_file_skin const *skin, boolean focused, unsigned long now)
{
	if (!skin || skin->animation_count < 3)
		return focused ? 1.0f : 0.5f;
	if (focused)
	{
		struct h2_menu_file_animation const *in = &skin->animations[0];
		real t = in->period > 0 ? (real)(now - h2_menu.focus_time) / (real)in->period : 1.0f;

		return t >= 1.0f ? in->alpha[1] : in->alpha[0] + (in->alpha[1] - in->alpha[0]) * t;
	}
	/* (no brighter than 0.6: a skin without a third animation's keyframes
	reads as 1 - every item lit as the focused one) */
	{
		real alpha = skin->animations[2].alpha[1];

		return alpha >= 0.2f && alpha <= 0.6f ? alpha : 0.5f;
	}
}

/* the bitmaps an owner has, in their depth bias' order (the lowest first);
a skin's stand up from their point, (x, y) the item's */
/* whether the screen's focused item has a picture of its own */
static boolean h2_menu_item_picture(unsigned char owner)
{
	long k;

	for (k = 0; k < h2_menu.file->bitmap_count; k++)
	{
		if (h2_menu.file->bitmaps[k].owner == owner && h2_menu.file->bitmaps[k].unused - 1 == h2_menu.focus[owner] &&
			h2_menu.bitmap_tags[k] != NONE)
		{
			return TRUE;
		}
	}
	return FALSE;
}

/* (the layout screens' items: four) */
static long h2_menu_layout_items(short screen)
{
	return h2_menu.file->screens[screen].item_count;
}

/* whether a screen's pane has bitmaps in the menu file (the layouts keep
all eight panes' though the screen counts four: h2_menu_make.c) */
static boolean h2_menu_pane_made(short screen, long pane)
{
	long k;

	for (k = 0; k < h2_menu.file->bitmap_count; k++)
	{
		if (h2_menu.file->bitmaps[k].owner == screen && h2_menu.file->bitmaps[k].unused - 1 == pane)
			return TRUE;
	}
	return FALSE;
}

/* the pane of a screen shown: its focused item's - of a screen of many
panes, the first for an item past them */
static long h2_menu_pane(short screen)
{
	long focus = h2_menu.focus[screen];

	/* (THUMBSTICK LAYOUT and BUTTON LAYOUT have two panes an
	item - eight for four, all kept, the screen counting four -, the first four the Controller S's picture and
	callouts, the second four the original controller's, which every retail
	capture shows (the console's and an emulator's): those. HALO_H2_MENU_CONTROLLER_S=1:
	the Controller S's, as before) */
	if ((screen == H2_MENU_SCREEN_THUMBSTICKS || screen == H2_MENU_SCREEN_BUTTONS) && h2_menu_xbox() && focus >= 0 &&
		focus < h2_menu_layout_items(screen) && h2_menu_pane_made(screen, focus + h2_menu_layout_items(screen)) &&
		!getenv("HALO_H2_MENU_CONTROLLER_S"))
	{
		return focus + h2_menu_layout_items(screen);
	}
	if (h2_menu.file->screens[screen].panes > 1 && (focus < 0 || focus >= h2_menu.file->screens[screen].panes))
		return 0;
	return focus;
}

/* ---- System Link's AVAILABLE GAMES: the Xbox's
network_squad_browser screen as the retail game shows it (public captures,
of its menus) - "Create New Game" first, then the games this
engine's system link search hears on the LAN (its client's advertised
games, as its own system link list shows them), each its host's name over
its state; the focused game's map picture, map and game type in the card
at the right (Create New Game's: the unknown map, "Unknown" twice). A game
chosen is joined as this engine's list joins one: this menu left for this
engine's main menu, the search's client kept, the join started there and
Halo 2's lobby drawn over this engine's (h2_menu_squad_join_update). */

/* (the client's advertised game: the same TU-local record as
network_client_manager.c's and ui_widget_game_data_input_functions.c's - no
shared header owns it) */
struct h2_menu_advertised_game
{
	byte key_id[8];
	byte key[16];
	byte xnaddr[12];
	byte nonce[8];
	unsigned long update_time;
	wchar_t game_name[16];
	long map_version;
	char map_name[0x80];
	short engine_type;
	word machine_count;
	word player_count;
	short maximum_player_count;
	short unknown;
	short platform;
	boolean open;
	boolean valid;
	boolean has_teams;
	boolean oddball_variant;
};

typedef char h2_menu_advertised_game_size_assert[sizeof(struct h2_menu_advertised_game) == 0xE4 ? 1 : -1];
typedef char h2_menu_advertised_game_name_assert[offsetof(struct h2_menu_advertised_game, game_name) == 0x30 ? 1 : -1];
typedef char h2_menu_advertised_game_type_assert[offsetof(struct h2_menu_advertised_game, engine_type) == 0xD4 ? 1 : -1];

enum
{
	H2_MENU_SQUAD_GAMES = 9,   /* (the client's list: MAXIMUM_NETWORK_ADVERTISED_GAMES) */
	H2_MENU_SQUAD_JOIN_MS = 20000,
};

static struct
{
	boolean searching;          /* (this menu's own search client is up) */
	boolean kept;               /* (the screen's words taken from its made items) */
	char create[H2_MENU_WORDS], unknown[H2_MENU_WORDS], open[H2_MENU_WORDS], playing[H2_MENU_WORDS], closed[H2_MENU_WORDS];
	char types[8][H2_MENU_WORDS];   /* (by this engine's game engine: ctf, slayer, oddball, king, race, bomb) */
	long rows;
	short games[H2_MENU_MAXIMUM_ITEMS];   /* (a row's game in the client's list; NONE Create New Game) */
	char maps[H2_MENU_MAXIMUM_ITEMS][48];
	char type_words[H2_MENU_MAXIMUM_ITEMS][H2_MENU_WORDS];
	char states[H2_MENU_MAXIMUM_ITEMS][H2_MENU_WORDS];
	/* (Halo 2 Vista's columns - MCC's files: the list's rows a game's
	variant, players and host besides; and its card's game type icon
	(H2_MENU_GAME_ICON_*) and its settings, a line each) */
	char variants[H2_MENU_MAXIMUM_ITEMS][H2_MENU_WORDS];
	char players[H2_MENU_MAXIMUM_ITEMS][16];
	char details[H2_MENU_MAXIMUM_ITEMS][H2_MENU_DESCRIPTION];
	short icons[H2_MENU_MAXIMUM_ITEMS];
	boolean dedicated[H2_MENU_MAXIMUM_ITEMS];
	long said;
	/* (a game chosen: joined at this engine's main menu) */
	boolean joining, join_set_up;
	wchar_t join_name[16];
	unsigned long join_time;
} h2_menu_squad;

/* a multiplayer map's name as Halo 2 says it, by its file's name (the map
select's items: h2_menu_make.c's, the map's own name and description); or,
with description, its description; the file's name ("" for a description)
when the map select has no such map */
static char const *h2_menu_map_title(char const *file, boolean description)
{
	struct h2_menu_file_screen const *maps = &h2_menu.file->screens[H2_MENU_SCREEN_MAP_SELECT];
	long k;

	for (k = 0; file && file[0] && k < maps->item_count; k++)
	{
		if (!strcmp(maps->item_ids[k], file))
			return description ? maps->descriptions[k] : maps->items[k][0] ? maps->items[k] : file;
	}
	return description || !file ? "" : file;
}

/* a listed game's game type icon (H2_MENU_GAME_ICON_*), by its engine and
its variant's name - the list says no more: Assault, Juggernaut,
Territories and Headhunter are variants of CTF, Oddball and King of the
Hill (h2_menu_game_icon) */
static short h2_menu_listed_game_icon(long engine, char const *variant)
{
	char lower[H2_MENU_WORDS];
	long c;

	for (c = 0; variant && variant[c] && c < (long)sizeof(lower) - 1; c++)
		lower[c] = variant[c] >= 'A' && variant[c] <= 'Z' ? (char)(variant[c] + 32) : variant[c];
	lower[c] = 0;
	switch (engine)
	{
	case game_engine_slayer:
		return H2_MENU_GAME_ICON_SLAYER;
	case game_engine_ctf:
		return strstr(lower, "assault") ? H2_MENU_GAME_ICON_ASSAULT : H2_MENU_GAME_ICON_CTF;
	case game_engine_oddball:
		return strstr(lower, "juggernaut") ? H2_MENU_GAME_ICON_JUGGERNAUT : H2_MENU_GAME_ICON_ODDBALL;
	case game_engine_king:
		return strstr(lower, "territor") ? H2_MENU_GAME_ICON_TERRITORIES : strstr(lower, "headhunter") ?
			H2_MENU_GAME_ICON_HEADHUNTER : H2_MENU_GAME_ICON_KING;
	case game_engine_race:
		return H2_MENU_GAME_ICON_RACE;
	case game_engine_bomb:
		return H2_MENU_GAME_ICON_ASSAULT;
	default:
		return H2_MENU_GAME_ICON_UNKNOWN;
	}
}

/* a game type icon's name (the browser's Gametype column, when the file's
own words have none: MCC's) */
static char const *h2_menu_game_icon_name(short icon)
{
	switch (icon)
	{
	case H2_MENU_GAME_ICON_SLAYER: return "Slayer";
	case H2_MENU_GAME_ICON_KING: return "King of the Hill";
	case H2_MENU_GAME_ICON_RACE: return "Race";
	case H2_MENU_GAME_ICON_ODDBALL: return "Oddball";
	case H2_MENU_GAME_ICON_JUGGERNAUT: return "Juggernaut";
	case H2_MENU_GAME_ICON_HEADHUNTER: return "Headhunter";
	case H2_MENU_GAME_ICON_CTF: return "Capture the Flag";
	case H2_MENU_GAME_ICON_ASSAULT: return "Assault";
	case H2_MENU_GAME_ICON_TERRITORIES: return "Territories";
	default: return "Custom Game";
	}
}

/* the focused row's map (its file's name; NULL Create New Game's, or not
this screen), its map's and game type's words */
static char const *h2_menu_squad_focused(short what)
{
	long row = h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER];

	/* (row 0 Create New Game's on System Link; the game list's first game
	on XBOX LIVE: games says which) */
	if (row < 0 || row >= h2_menu_squad.rows || h2_menu_squad.games[row] == NONE)
		return what == 0 ? NULL : h2_menu_squad.unknown;
	return what == 0 ? h2_menu_squad.maps[row] : what == 1 ? h2_menu_map_title(h2_menu_squad.maps[row], FALSE) :
		h2_menu_squad.type_words[row];
}

/* the focused row's game type icon (H2_MENU_GAME_ICON_*; UNKNOWN for a row
without a game) */
static short h2_menu_squad_focused_icon(void)
{
	long row = h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER];

	if (row < 0 || row >= h2_menu_squad.rows || h2_menu_squad.games[row] == NONE)
		return H2_MENU_GAME_ICON_UNKNOWN;
	return h2_menu_squad.icons[row];
}

/* whether the browser's rows are Halo 2 Vista's columns (MCC's files: Host
| Game Name, Map, Gametype, Variant, Players, Status - its list skin's
texts, six or more), not the Xbox's name over the game's state */
static boolean h2_menu_squad_columns(void)
{
	struct h2_menu_file const *f = h2_menu.file;
	short skin = f->screens[H2_MENU_SCREEN_SQUAD_BROWSER].list_skin;
	long k, texts = 0;

	if (skin < 0)
		return FALSE;
	for (k = 0; k < f->text_count; k++)
	{
		if (f->texts[k].owner == (H2_MENU_OWNER_SKIN | skin))
			texts++;
	}
	return texts >= 6;
}

/* the font of the browser's help box (its screen's second text: the card's
smaller words), else font */
static unsigned char h2_menu_squad_small_font(unsigned char font)
{
	struct h2_menu_file const *f = h2_menu.file;
	long k, nth = 0;

	for (k = 0; k < f->text_count; k++)
	{
		if (f->texts[k].owner == H2_MENU_SCREEN_SQUAD_BROWSER && nth++ == 1)
			return f->texts[k].font;
	}
	return font;
}

/* a row's games: how many of the browser's rows are games */
static long h2_menu_squad_game_rows(void)
{
	long k, games = 0;

	for (k = 0; k < h2_menu_squad.rows; k++)
	{
		if (h2_menu_squad.games[k] != NONE)
			games++;
	}
	return games;
}

/* the lobby's game type icon: its game's type (H2_MENU_GAME_ICON_*). Assault
is a CTF variant (h2_assault.c), as is Bomb's icon, Territories a King of the
Hill variant (h2_territories.c), Headhunter a mode over King of the Hill, and Juggernaut
and Stalker Oddball's with the ball a player */
static short h2_menu_game_icon(void)
{
	boolean territories_variant(struct game_variant const *variant);
	boolean assault_variant(struct game_variant const *variant);
	struct network_game *game = network_game_get_game();
	struct game_variant const *variant = game ? &game->variant : NULL;

	switch (variant ? variant->game_engine_index : game_engine_slayer)
	{
	case game_engine_slayer:
		return H2_MENU_GAME_ICON_SLAYER;
	case game_engine_ctf:
		return assault_variant(variant) ? H2_MENU_GAME_ICON_ASSAULT : H2_MENU_GAME_ICON_CTF;
	case game_engine_oddball:
		return variant->game_engine_variant.oddball.oddball_ball_type != 0 ? H2_MENU_GAME_ICON_JUGGERNAUT : H2_MENU_GAME_ICON_ODDBALL;
	case game_engine_king:
		if (territories_variant(variant))
			return H2_MENU_GAME_ICON_TERRITORIES;
		return (game_mode_kind(variant, game_mode_options_get()) & 0x7F) == NETWORK_RULES_MODE_HEADHUNTER ? H2_MENU_GAME_ICON_HEADHUNTER :
			H2_MENU_GAME_ICON_KING;
	case game_engine_race:
		return H2_MENU_GAME_ICON_RACE;
	case game_engine_bomb:
		return H2_MENU_GAME_ICON_ASSAULT;
	default:
		return H2_MENU_GAME_ICON_UNKNOWN;
	}
}

/* the lobby's game type by its icon's: the name of a variant with none of its
own (this engine's Capture the Flag has none, and read "Slayer") */
static char const *h2_menu_game_name(void)
{
	return h2_menu_game_icon_name(h2_menu_game_icon());
}

/* (the browser's row being drawn, NONE none: its host's icon only on a
dedicated server's row) */
static long h2_menu_squad_row_drawn = NONE;

static void h2_menu_draw_bitmaps(struct h2_menu_frame const *frame, unsigned char owner, boolean focused, real x, real y,
	real alpha, real seconds)
{
	struct h2_menu_file const *f = h2_menu.file;
	short bias, lowest = 32767, highest = -32768;
	long k;

	for (k = 0; k < f->bitmap_count; k++)
	{
		if (f->bitmaps[k].owner == owner)
		{
			lowest = f->bitmaps[k].bias < lowest ? f->bitmaps[k].bias : lowest;
			highest = f->bitmaps[k].bias > highest ? f->bitmaps[k].bias : highest;
		}
	}
	for (bias = lowest; bias <= highest && highest - lowest < 64; bias++)
	{
		for (k = 0; k < f->bitmap_count; k++)
		{
			struct h2_menu_file_bitmap const *b = &f->bitmaps[k];
			long tag = focused || !(b->flags & 2) ? h2_menu.bitmap_tags[k] : h2_menu.bitmap_other_tags[k];

			if (b->owner != owner || b->bias != bias || tag == NONE)
				continue;
			/* (an item's own picture - a multiplayer map's -: its item's while
			focused, in place of the unknown map's) */
			if (owner < H2_MENU_SCREENS && b->unused > 0 && b->unused - 1 != h2_menu_pane(owner))
				continue;
			if (owner < H2_MENU_SCREENS && (strstr(b->tag, "unknown_map") || strstr(b->tag, "temp_map_mp_") || strstr(b->tag, "load_level_load_level")) &&
				!b->unused && h2_menu_item_picture(owner))
				continue;
			/* (the campaign pause's icon: an objective's each, drawn with them -
			on MCC's files too, where it was drawn once as the tag stands, on
			the first objective's words) */
			if ((owner == H2_MENU_SCREEN_SP_PAUSE || (owner == H2_MENU_SCREEN_MP_PAUSE && h2_menu_xbox())) && strstr(b->tag, "live_icons"))
				continue;
			/* (MCC's GAME MENU: its online status and rank icons, which
			MCC's own code fills in - drawn here as the tag stands, over
			and beside the items -: left out, as on the Xbox's files) */
			if (owner == H2_MENU_SCREEN_MP_PAUSE && (strstr(b->tag, "live_icons") || strstr(b->tag, "rank_icons")))
				continue;
			/* (the lobby's slots a player's each - their speakers, their
			downloads -: drawn by its rows, h2_menu_lobby_contents) */
			if (owner == H2_MENU_SCREEN_LOBBY && (strstr(b->tag, "speaker") || strstr(b->tag, "download") || strstr(b->tag, "favorites")))
				continue;
			/* (a lobby row's rank - global_bitmaps_rank_icons_sm,
			the player list skin's -: Xbox Live's alone; the split screen and
			system link captures show none. HALO_H2_LOBBY_RANK=1: drawn) */
			if ((owner & H2_MENU_OWNER_SKIN) && owner != H2_MENU_OWNER_BACKGROUND && strstr(b->tag, "rank_icons") && h2_menu_xbox() &&
				h2_menu.game_kind != 2 && !getenv("HALO_H2_LOBBY_RANK"))
			{
				continue;
			}
			/* (MCC's files: the lobby's rows - their skin
			holds a rank and a second, shorter bar, profile_picker2's, that
			MCC's own code fills for a Live player and a focused row -: the
			rank left out, as no game of this engine's has ranks, and the row
			the lobby's own bar alone, whole. HALO_H2_LOBBY_RANK=1: drawn) */
			if ((owner & H2_MENU_OWNER_SKIN) && owner != H2_MENU_OWNER_BACKGROUND && !h2_menu_xbox() &&
				owner == (unsigned char)(H2_MENU_OWNER_SKIN | h2_menu.file->screens[H2_MENU_SCREEN_LOBBY].player_skin) &&
				(strstr(b->tag, "rank_icons") || strstr(b->tag, "profile_picker2_item_background")) && !getenv("HALO_H2_LOBBY_RANK"))
			{
				continue;
			}
			/* (the lobby's scroll arrows - its player list's
			- only when its rows do not all fit; every row is drawn here
			below that many) */
			if (owner == H2_MENU_SCREEN_LOBBY && strstr(b->tag, "network_squad_br_arrows") && h2_menu_lobby_rows_fit())
				continue;
			/* (a row's nameplate: its image alone of the lobby bar's
			seven; a flat row's bar left out but for a plate's image) */
			if ((owner & H2_MENU_OWNER_SKIN) && strstr(b->tag, "pregame_lobby_item_background") && b->frame != h2_menu_row_plate)
				continue;
			if (h2_menu_row_bar_hidden && strstr(b->tag, "item_background") &&
				!(h2_menu_row_plate > 0 && strstr(b->tag, "pregame_lobby_item_background")))
			{
				continue;
			}
			/* (the co-op sign-in's controller pictures: a quarter's each,
			drawn by h2_menu_signin_draw_icons) */
			if (owner == H2_MENU_SCREEN_SIGNIN && strstr(b->tag, "controller_signin"))
				continue;
			/* (the lobby's game type icon: its game's alone) */
			if (owner == H2_MENU_SCREEN_LOBBY && strstr(b->tag, "mp_games2") && b->frame != h2_menu_game_icon())
				continue;
			/* (the browser's card: the focused game's type's icon alone, as
			Halo 2's; a row's dedicated server icon on a server's row alone) */
			if (owner == H2_MENU_SCREEN_SQUAD_BROWSER && strstr(b->tag, "mp_games2") && b->frame != h2_menu_squad_focused_icon())
				continue;
			if (h2_menu_squad_row_drawn != NONE && strstr(b->tag, "network_squad_br_ds_icon") &&
				!(h2_menu_squad_row_drawn < h2_menu_squad.rows && h2_menu_squad.dedicated[h2_menu_squad_row_drawn]))
			{
				continue;
			}
			/* (the lobby's card: the game's map's own picture in the unknown
			map's place, read from the player's map - h2_map_picture.c) */
			if ((owner == H2_MENU_SCREEN_LOBBY || (owner == H2_MENU_SCREEN_SQUAD_BROWSER && h2_menu_squad_focused(0))) &&
				strstr(b->tag, "unknown_map"))
			{
				struct network_game *game = network_game_get_game();
				char const *name = game ? strrchr(game->map.name, '\\') : NULL;
				real u1 = 1.0f, v1 = 1.0f;
				struct bitmap_data *picture = owner == H2_MENU_SCREEN_SQUAD_BROWSER ?
					h2_map_picture_get(h2_menu_squad_focused(0), FALSE, &u1, &v1) :
					game ? h2_map_picture_get(name ? name + 1 : game->map.name, FALSE, &u1, &v1) : NULL;

				/* (port: a Workshop map's, the item's own picture its map select row shows) */
				if (!picture && owner == H2_MENU_SCREEN_LOBBY && game && h2_menu_workshop_level(name ? name + 1 : game->map.name))
					picture = h2_menu_workshop_picture(name ? name + 1 : game->map.name), u1 = v1 = 1.0f;

				if (picture)
				{
					real x0 = frame->x + (real)b->x * frame->scale, y0 = frame->y - (real)b->y * frame->scale;
					real sx = b->scale[0] > 0.0f ? b->scale[0] : 1.0f, sy = b->scale[1] > 0.0f ? b->scale[1] : 1.0f;

					h2_menu_quad(picture, x0, y0, x0 + (real)b->width * sx * frame->scale, y0 + (real)b->height * sy * frame->scale,
						0.0f, 0.0f, u1, v1, h2_menu_color(alpha, 1.0f, 1.0f, 1.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
					continue;
				}
			}
			if (owner & H2_MENU_OWNER_SKIN)
			{
				real tall = (real)b->height * (b->scale[1] > 0.0f ? b->scale[1] : 1.0f);

				/* (a flat row's nameplate: in its player's colour, in the row's place) */
				if (h2_menu_row_plate > 0 && h2_menu_row_bar_hidden && strstr(b->tag, "pregame_lobby_item_background"))
				{
					real kept[3];

					memcpy(kept, h2_menu_tint, sizeof(kept));
					memcpy(h2_menu_tint, h2_menu_plate_tint + 1, sizeof(kept));
					h2_menu_draw_bitmap(frame, b, tag, x + (real)b->x, y + (real)b->y + tall, alpha * h2_menu_plate_tint[0], seconds);
					memcpy(h2_menu_tint, kept, sizeof(kept));
					continue;
				}
				h2_menu_draw_bitmap(frame, b, tag, x + (real)b->x, y + (real)b->y + tall, alpha, seconds);
			}
			else if (owner < H2_MENU_SCREENS)
			{
				/* (a screen's own: its animation) */
				struct h2_menu_frame moved;
				real kept = h2_menu_fade;

				h2_menu_fade *= h2_menu_motion(b->animation, 0, frame, &moved);
				/* (APPEARANCE's choosers: the dialog's pieces
				all where its panel's animation ends - the files' places are a
				centred dialog's, the retail game shows it at the lower left
				(public captures), that offset exactly; APPEARANCE's own
				panel is under it already) */
				if (H2_MENU_CHOOSER_SCREEN(owner))
				{
					long d;

					if (strstr(b->tag, "appearance_detail"))
					{
						h2_menu_fade = kept;
						continue;
					}
					moved = *frame;
					for (d = 0; d < f->bitmap_count; d++)
					{
						struct h2_menu_file_bitmap const *detail = &f->bitmaps[d];

						if (detail->owner == owner && strstr(detail->tag, "appearance_detail") && detail->animation >= 0 &&
							detail->animation < f->motion_count && f->motions[detail->animation].in.count > 0)
						{
							struct h2_menu_file_motion_keys const *keys = &f->motions[detail->animation].in;

							moved.x += keys->x[keys->count - 1] * frame->scale;
							moved.y -= keys->y[keys->count - 1] * frame->scale;
							break;
						}
					}
				}
				/* (the Xbox's layout: a band from the screen's left edge
				across all of it - the main menu's - stretched with the
				screen, as its frame is) */
				if (h2_menu_xbox() && b->x <= -640 && (real)b->width * (b->scale[0] > 0.0f ? b->scale[0] : 1.0f) >= 1280.0f)
					h2_menu_wide = h2_menu_xbox_wide();
				h2_menu_draw_bitmap(&moved, b, tag, (real)b->x, (real)b->y, alpha, seconds);
				h2_menu_wide = 1.0f;
				h2_menu_fade = kept;
			}
			else
				h2_menu_draw_bitmap(frame, b, tag, (real)b->x, (real)b->y, alpha, seconds);
		}
	}
}

static long h2_menu_current_choice(short screen);
/* (Look Sensitivity and Look Inversion opened for the mouse: CONTROLLER's
Mouse Sensitivity and Mouse Inversion rows) */
static boolean h2_menu_mouse_choice;
static long h2_menu_mouse_current(short screen);
static void h2_menu_squad_open(void);
static void h2_menu_squad_open_online(void);
static void h2_menu_squad_choose(long item);
static void h2_menu_squad_join_update(void);

/* APPEARANCE's rows: what each edits of the profile's
appearance (h2_emblem.h's rows; NONE not one) */
static int h2_menu_appearance_row(char const *id)
{
	static struct
	{
		char const *id;
		int row;
	} const rows[] =
	{
		{ "player_model", H2_EMBLEM_ROW_MODEL }, { "change_color0_name", H2_EMBLEM_ROW_PRIMARY },
		{ "change_color1_name", H2_EMBLEM_ROW_SECONDARY }, { "change_color2_name", H2_EMBLEM_ROW_EMBLEM_PRIMARY },
		{ "change_color3_name", H2_EMBLEM_ROW_EMBLEM_SECONDARY }, { "emblem_foreground", H2_EMBLEM_ROW_FOREGROUND },
		{ "emblem_background", H2_EMBLEM_ROW_BACKGROUND },
	};
	long k;

	for (k = 0; k < (long)NUMBEROF(rows); k++)
	{
		if (!strcmp(rows[k].id, id))
			return rows[k].row;
	}
	return NONE;
}

/* a row's choice stepped (by `step`, around): the profile's appearance saved */
static void h2_menu_appearance_step(char const *id, int step)
{
	int row = h2_menu_appearance_row(id);
	struct h2_emblem emblem;
	long profile = player_models_first_profile();
	int count, chosen;

	if (row < 0 || !h2_emblem_available())
		return;
	h2_emblem_profile_get(profile, &emblem);
	count = h2_emblem_panel_count(row);
	chosen = h2_emblem_panel_chosen(row);
	chosen = count > 0 ? (chosen + step + count) % count : 0;
	if (row >= H2_EMBLEM_ROW_PRIMARY && row <= H2_EMBLEM_ROW_EMBLEM_SECONDARY)
		emblem.colors[row - H2_EMBLEM_ROW_PRIMARY] = (uint8_t)chosen;
	else if (row == H2_EMBLEM_ROW_MODEL)
		emblem.model = (uint8_t)chosen;
	else if (row == H2_EMBLEM_ROW_FOREGROUND)
		emblem.foreground = (uint8_t)chosen;
	else
		emblem.background = (uint8_t)chosen;
	platform_log("h2 menu: appearance: %s = %d %s (%s)", id, chosen, h2_emblem_panel_name(row, chosen),
		h2_emblem_profile_save(profile, &emblem) ? "saved" : "not saved");
}

/* a row's choice set: the profile's appearance saved */
static void h2_menu_appearance_set(int row, int chosen)
{
	struct h2_emblem emblem;
	long profile = player_models_first_profile();

	if (row < 0 || !h2_emblem_available())
		return;
	h2_emblem_profile_get(profile, &emblem);
	if (row >= H2_EMBLEM_ROW_PRIMARY && row <= H2_EMBLEM_ROW_EMBLEM_SECONDARY)
		emblem.colors[row - H2_EMBLEM_ROW_PRIMARY] = (uint8_t)chosen;
	else if (row == H2_EMBLEM_ROW_MODEL)
		emblem.model = (uint8_t)chosen;
	else if (row == H2_EMBLEM_ROW_FOREGROUND)
		emblem.foreground = (uint8_t)chosen;
	else if (row == H2_EMBLEM_ROW_BACKGROUND)
		emblem.background = (uint8_t)chosen;
	platform_log("h2 menu: appearance: row %d = %d %s (%s)", row, chosen, h2_emblem_panel_name(row, chosen),
		h2_emblem_profile_save(profile, &emblem) ? "saved" : "not saved");
}

/* APPEARANCE's choosers: the row a chooser edits, and the chooser's rows
made - the row's choices by name (h2_emblem.h's, the player's own files') */
static struct
{
	int row;
} h2_menu_chooser = { NONE };

/* a choice's name as APPEARANCE shows it: the Xbox's
mainmenu.map names the Elite "Covenant Elite" (its PLAYER MODEL string
list: "Spartan", "Covenant Elite"; the retail captures) */
static char const *h2_menu_appearance_choice_name(int row, int index)
{
	if (row == H2_EMBLEM_ROW_MODEL && index == 1 && h2_menu_xbox())
		return "Covenant Elite";
	return h2_emblem_panel_name(row, index);
}

static short h2_menu_chooser_screen(int row)
{
	return row == H2_EMBLEM_ROW_MODEL ? H2_MENU_SCREEN_CHOOSE_MODEL : row == H2_EMBLEM_ROW_FOREGROUND ? H2_MENU_SCREEN_CHOOSE_EMBLEM :
		row == H2_EMBLEM_ROW_BACKGROUND ? H2_MENU_SCREEN_CHOOSE_EMBLEM_BACKGROUND :
		row >= H2_EMBLEM_ROW_PRIMARY && row <= H2_EMBLEM_ROW_EMBLEM_SECONDARY ? H2_MENU_SCREEN_CHOOSE_COLOR : NONE;
}

static boolean h2_menu_chooser_fill(int row)
{
	short index = h2_menu_chooser_screen(row);
	struct h2_menu_file_screen *screen;
	int count, k;

	if (index == NONE || !h2_emblem_available())
		return FALSE;
	screen = &h2_menu.file->screens[index];
	if (screen->list_skin < 0)
		return FALSE;
	count = h2_emblem_panel_count(row);
	count = count > H2_MENU_MAXIMUM_ITEMS ? H2_MENU_MAXIMUM_ITEMS : count;
	for (k = 0; k < count; k++)
	{
		snprintf(screen->items[k], H2_MENU_WORDS, "%s", h2_menu_appearance_choice_name(row, k));
		snprintf(screen->item_ids[k], sizeof(screen->item_ids[k]), "%d", k);
		screen->descriptions[k][0] = 0;
	}
	screen->item_count = count;
	h2_menu_chooser.row = row;
	return count > 0;
}

/* the appearance shown: the profile's, with the open chooser's focused
choice in its row's place (seen before it is chosen) */
static void h2_menu_appearance_shown(struct h2_emblem *emblem)
{
	short top = h2_menu.depth > 0 ? h2_menu.stack[h2_menu.depth - 1] : NONE;
	int row = h2_menu_chooser.row;

	h2_emblem_profile_get(player_models_first_profile(), emblem);
	if (top != NONE && H2_MENU_CHOOSER_SCREEN(top) && row >= 0 && h2_menu_chooser_screen(row) == top)
	{
		long focus = h2_menu.focus[top];

		if (row >= H2_EMBLEM_ROW_PRIMARY && row <= H2_EMBLEM_ROW_EMBLEM_SECONDARY)
			emblem->colors[row - H2_EMBLEM_ROW_PRIMARY] = (uint8_t)focus;
		else if (row == H2_EMBLEM_ROW_MODEL)
			emblem->model = (uint8_t)focus;
		else if (row == H2_EMBLEM_ROW_FOREGROUND)
			emblem->foreground = (uint8_t)focus;
		else if (row == H2_EMBLEM_ROW_BACKGROUND)
			emblem->background = (uint8_t)focus;
	}
}

/* a plain white texture of this menu's own, made when first
asked for (the level's set: let go with it) */
static struct bitmap_data *h2_menu_white(void)
{
	static unsigned char const pixels[4 * 4 * 4] =
	{
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
		255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
	};
	long k = h2_menu_textures_find(&h2_menu_level, "h2\\menu\\white");

	if (k == NONE && h2_menu_texture_add(&h2_menu_level, "h2\\menu\\white", 4, 4, pixels, FALSE))
		k = h2_menu_textures_find(&h2_menu_level, "h2\\menu\\white");
	return k != NONE ? h2_menu_level.entries[k].bitmap : NULL;
}

/* a rectangle of one of the eighteen colours (this menu's white texture;
without it the middle texels of an emblem made all in that colour) */
static void h2_menu_swatch(struct h2_menu_frame const *frame, real left, real top, real wide, real tall, short color, real alpha)
{
	struct bitmap_data *solid = h2_menu_white();
	unsigned long rgb = h2_emblem_color_rgb(color);
	real u0 = 0.0f, u1 = 1.0f;
	pixel32 tint = h2_menu_color(alpha, (real)((rgb >> 16) & 0xFF) / 255.0f, (real)((rgb >> 8) & 0xFF) / 255.0f, (real)(rgb & 0xFF) / 255.0f);

	if (!solid)
	{
		struct h2_emblem plain;

		h2_emblem_profile_get(player_models_first_profile(), &plain);
		plain.colors[0] = plain.colors[1] = plain.colors[2] = plain.colors[3] = (uint8_t)color;
		solid = h2_emblem_bitmap(&plain, H2_EMBLEM_WHOLE);
		u0 = 0.49f, u1 = 0.51f;
		tint = h2_menu_color(alpha, 1.0f, 1.0f, 1.0f);
	}
	if (solid)
	{
		h2_menu_quad(solid, frame->x + left * frame->scale, frame->y - top * frame->scale, frame->x + (left + wide) * frame->scale,
			frame->y - (top - tall) * frame->scale, u0, u0, u1, u1, tint, H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
	}
}

/* a player row's bar's tint: the colour's (0xRRGGBB), a little darker */
static void h2_menu_tint_set(unsigned long rgb)
{
	h2_menu_tint[0] = H2_MENU_ROW_TINT * (real)((rgb >> 16) & 0xFF) / 255.0f;
	h2_menu_tint[1] = H2_MENU_ROW_TINT * (real)((rgb >> 8) & 0xFF) / 255.0f;
	h2_menu_tint[2] = H2_MENU_ROW_TINT * (real)(rgb & 0xFF) / 255.0f;
}

static boolean h2_menu_owner_rect(unsigned char owner, real x, real y, real *left, real *top, real *right, real *bottom);

/* a player row's bar filled with its colour (0xRRGGBB) under its skin's
bitmaps - the skin's own bar is a faint grey */
static void h2_menu_row_fill(struct h2_menu_frame const *frame, unsigned char owner, real x, real y, unsigned long rgb)
{
	struct bitmap_data *white = h2_menu_white();
	real left = x, top = y, right = x, bottom = y;

	if (white && h2_menu_owner_rect(owner, x, y, &left, &top, &right, &bottom))
	{
		h2_menu_quad(white, frame->x + left * frame->scale, frame->y - top * frame->scale, frame->x + right * frame->scale,
			frame->y - bottom * frame->scale, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(0.8f * h2_menu_fade,
			H2_MENU_ROW_TINT * (real)((rgb >> 16) & 0xFF) / 255.0f, H2_MENU_ROW_TINT * (real)((rgb >> 8) & 0xFF) / 255.0f,
			H2_MENU_ROW_TINT * (real)(rgb & 0xFF) / 255.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
	}
}

/* a lobby row on the Xbox's files: its player's colour over what is behind it
at 100/255, flat - the retail lobby's red row 80 37 49 and blue row 26 35 103
over 8 22 41, of its team colours 193 62 62 and 54 57 201 -, in its bar's
place */
static void h2_menu_row_flat(struct h2_menu_frame const *frame, unsigned char owner, real x, real y, unsigned long rgb)
{
	struct bitmap_data *white = h2_menu_white();
	struct h2_menu_file const *f = h2_menu.file;
	long k;

	for (k = 0; white && k < f->bitmap_count; k++)
	{
		struct h2_menu_file_bitmap const *b = &f->bitmaps[k];
		real left = x + (real)b->x, top = y + (real)b->y + (real)b->height * (b->scale[1] > 0.0f ? b->scale[1] : 1.0f);

		if (b->owner != owner || !strstr(b->tag, "item_background"))
			continue;
		h2_menu_quad(white, frame->x + left * frame->scale, frame->y - top * frame->scale,
			frame->x + (left + (real)b->width * (b->scale[0] > 0.0f ? b->scale[0] : 1.0f)) * frame->scale,
			frame->y - (y + (real)b->y) * frame->scale, 0.0f, 0.0f, 1.0f, 1.0f,
			h2_menu_color(100.0f / 255.0f * h2_menu_fade, (real)((rgb >> 16) & 0xFF) / 255.0f, (real)((rgb >> 8) & 0xFF) / 255.0f,
				(real)(rgb & 0xFF) / 255.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		h2_menu_row_bar_hidden = TRUE;
		return;
	}
}

static void h2_menu_tint_clear(void)
{
	h2_menu_row_bar_hidden = FALSE;
	h2_menu_row_plate = 0;
	h2_menu_tint[0] = h2_menu_tint[1] = h2_menu_tint[2] = 1.0f;
}

/* an item's value for a setting list's value column - the words of its
choice screen's item the setting is (NULL: none) */
static char const *h2_menu_item_value(short screen, char const *id)
{
	static struct
	{
		short screen;
		char const *id;
		short choices;
	} const values[] =
	{
		{ H2_MENU_SCREEN_CONTROLLER, "look_sensitivity", H2_MENU_SCREEN_LOOK_SENSITIVITY },
		{ H2_MENU_SCREEN_CONTROLLER, "invert_look", H2_MENU_SCREEN_INVERT_LOOK },
		{ H2_MENU_SCREEN_VIDEO, "display_mode", H2_MENU_SCREEN_DISPLAY_MODE },
		{ H2_MENU_SCREEN_AUDIO, "volume", H2_MENU_SCREEN_VOLUME },
		{ H2_MENU_SCREEN_PLAYER, "subtitles_settings", H2_MENU_SCREEN_SUBTITLES },
		{ H2_MENU_SCREEN_AUDIO, "subtitles_settings", H2_MENU_SCREEN_SUBTITLES },
		{ H2_MENU_SCREEN_CONTROLLER, "vibration", H2_MENU_SCREEN_VIBRATION },
		{ H2_MENU_SCREEN_CONTROLLER, "thumbstick_settings", H2_MENU_SCREEN_THUMBSTICKS },
		{ H2_MENU_SCREEN_CONTROLLER, "button_settings", H2_MENU_SCREEN_BUTTONS },
		{ H2_MENU_SCREEN_VIDEO, "brightness_level", H2_MENU_SCREEN_BRIGHTNESS },
		{ H2_MENU_SCREEN_VIDEO, "resize_hud", H2_MENU_SCREEN_HUD_SIZE },
		{ H2_MENU_SCREEN_CONTROLLER, "auto_center", H2_MENU_SCREEN_AUTO_CENTER },
	};
	long k;

	/* (APPEARANCE's rows: the profile's model, colours and emblem by name) */
	if (screen == H2_MENU_SCREEN_APPEARANCE)
	{
		int row = h2_menu_appearance_row(id);

		return row >= 0 ? h2_menu_appearance_choice_name(row, h2_emblem_panel_chosen(row)) : NULL;
	}

	if (screen == H2_MENU_SCREEN_VIDEO && !strcmp(id, "ark_lighting"))
		return h2_menu_lighting_value();

	/* (the mouse's rows: the level and the choice its settings are nearest) */
	if (screen == H2_MENU_SCREEN_CONTROLLER && (!strcmp(id, "ark_mouse_sensitivity") || !strcmp(id, "ark_mouse_inversion")))
	{
		short choices_screen = !strcmp(id, "ark_mouse_sensitivity") ? H2_MENU_SCREEN_LOOK_SENSITIVITY : H2_MENU_SCREEN_INVERT_LOOK;
		struct h2_menu_file_screen const *choices = &h2_menu.file->screens[choices_screen];
		long choice = h2_menu_mouse_current(choices_screen);
		static char plain[H2_MENU_WORDS];

		if (choice < 0 || choice >= choices->item_count)
			return NULL;
		/* (its "(Default)" is the stick's: left off) */
		snprintf(plain, sizeof(plain), "%s", choices->items[choice]);
		if (strstr(plain, " (Default)"))
			*strstr(plain, " (Default)") = 0;
		return plain;
	}

	for (k = 0; k < (long)NUMBEROF(values); k++)
	{
		if (values[k].screen == screen && !strcmp(values[k].id, id))
		{
			struct h2_menu_file_screen const *choices = &h2_menu.file->screens[values[k].choices];
			long choice = h2_menu_current_choice(values[k].choices);

			/* (the Xbox's: a value without its "(Default)" -
			Look Sensitivity's "3", as the retail game's list shows it) */
			if (choice >= 0 && choice < choices->item_count && h2_menu_xbox() && strstr(choices->items[choice], " (Default)"))
			{
				static char plain[H2_MENU_WORDS];

				snprintf(plain, sizeof(plain), "%.*s", (int)(strstr(choices->items[choice], " (Default)") - choices->items[choice]),
					choices->items[choice]);
				return plain;
			}
			return choice >= 0 && choice < choices->item_count ? choices->items[choice] : NULL;
		}
	}
	return NULL;
}

/* the rows this engine has nothing behind - Halo 2 Vista's variant and
playlist editors, its network adapter, keyboard and appearance screens, the
video options this engine sets elsewhere or not at all, Xbox Live's profile
- (CLAN is Delta's: h2_menu_clans.inc) -: drawn greyed, as Halo 2 greys an item it
cannot offer, and A says so */
static char const *h2_menu_variant(char const *game);

/* the beta's main menu (HALO_H2_BETA_MENU=1; off by default, the main
menu then the full one): SETTINGS, XBOX LIVE - the game list's Halo 2
games - and QUIT; the rest left off */
static boolean h2_menu_beta(void)
{
	static int beta = -1;

	if (beta < 0)
	{
		char const *setting = getenv("HALO_H2_BETA_MENU");

		beta = setting && !strcmp(setting, "1");
	}
	return beta != 0;
}

/* (the level whose main menu the beta's focus was set in) */
static long h2_menu_beta_focus_scenario = NONE;

/* CAMPAIGN on the beta's main menu: left off like the other rows, unless
the campaign's own switch asks for it (HALO_H2_CAMPAIGN=1). The full main
menu always has it */
static boolean h2_menu_campaign_asked(void)
{
	static int asked = -1;

	if (asked < 0)
	{
		char const *setting = getenv("HALO_H2_CAMPAIGN");

		asked = setting && !strcmp(setting, "1");
	}
	return asked != 0;
}

/* a console whose port's own screens pick the game (HALO_CONSOLE_GAME_PICKER, halo_console_features.h): the port's
word on each level sent to it. A level it says cannot be started - sent by another version, or without the map it was
made from - is greyed in MAP SELECT and the level select, and A says the port's reason; CAMPAIGN on the main menu is
open when a campaign level there can be started, and says the port's words when none can */
#ifdef HALO_CONSOLE_GAME_PICKER
int console_level_refused(int title, char const *level, char *why, unsigned long why_size);
char const *console_campaign_missing_words(void);
/* (the level select's items as the menu file made them: h2_menu_campaign_refresh) */
static struct h2_menu_file_screen h2_menu_master[2];

static boolean h2_menu_console_campaign_ready(void)
{
	struct h2_menu_file_screen const *levels = h2_menu_campaign_master_valid ? &h2_menu_master[1] :
		&h2_menu.file->screens[H2_MENU_SCREEN_LEVELS];
	long k;

	for (k = 0; k < levels->item_count; k++)
	{
		if (!console_level_refused(2, levels->item_ids[k], NULL, 0))
			return TRUE;
	}
	return FALSE;
}

/* why the port refuses the item, in its words; FALSE: it does not */
static boolean h2_menu_console_refusal(short screen, char const *id, char *why, unsigned long why_size)
{
	why[0] = 0;
	if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "campaign") && !h2_menu_console_campaign_ready())
	{
		snprintf(why, why_size, "%s", console_campaign_missing_words());
		return TRUE;
	}
	return (screen == H2_MENU_SCREEN_MAP_SELECT || screen == H2_MENU_SCREEN_LEVELS) &&
		console_level_refused(2, id, why, why_size);
}

/* ... said to the player when the item is chosen (the screens show it for the focused row too: h2_menu_draw_screen) */
static boolean h2_menu_console_refusal_said(short screen, char const *id)
{
	char why[160];

	if (!h2_menu_console_refusal(screen, id, why, sizeof(why)))
		return FALSE;
	platform_log("h2 menu: %s: %s", id, why);
#ifdef HALO_GUIDE
	{
		void guide_toast(char const *title, char const *line);

		guide_toast("HALO 2", why);
	}
#endif
	return TRUE;
}
#endif

static boolean h2_menu_item_unavailable(short screen, char const *id)
{
	static struct
	{
		short screen;
		char const *id;
	} const unavailable[] =
	{
		{ H2_MENU_SCREEN_SETTINGS, "settings_variant" },
		{ H2_MENU_SCREEN_SETTINGS, "settings_playlist" },
		{ H2_MENU_SCREEN_SETTINGS, "settings_network" },
#if !defined(HALO_GUIDE) || defined(HALO_CONSOLE_NO_CONTROLS)
		/* (no controls page in this build) */
		{ H2_MENU_SCREEN_PLAYER, "keyboard_menu_settings" },
#endif
		/* (the Xbox's Voice Masking row: no masks here; Voice Output opens
		VOICE, h2_voice.c; Xbox Live opens Appear Offline) */
		{ H2_MENU_SCREEN_PLAYER, "voice_masking" },
		{ H2_MENU_SCREEN_VIDEO, "resolution" },
		{ H2_MENU_SCREEN_VIDEO, "aspect_ratio" },
		{ H2_MENU_SCREEN_VIDEO, "gamma_setting" },
		{ H2_MENU_SCREEN_VIDEO, "anti_aliasing" },
		{ H2_MENU_SCREEN_VIDEO, "level_of_detail" },
		{ H2_MENU_SCREEN_AUDIO, "speaker_config" },
		{ H2_MENU_SCREEN_LIVE, "view_live_profile" },
	};
	long k;

	for (k = 0; k < (long)NUMBEROF(unavailable); k++)
	{
		if (unavailable[k].screen == screen && !strcmp(unavailable[k].id, id))
			return TRUE;
	}
#ifdef HALO_CONSOLE_GAME_PICKER
	if ((screen == H2_MENU_SCREEN_MAP_SELECT || screen == H2_MENU_SCREEN_LEVELS) && console_level_refused(2, id, NULL, 0))
		return TRUE;
	if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "campaign"))
		return !h2_menu_console_campaign_ready();
#endif
	if (screen == H2_MENU_SCREEN_MAIN && h2_menu_beta() && ((!strcmp(id, "campaign") && !h2_menu_campaign_asked()) || !strcmp(id, "splitscreen") ||
#ifndef HALO_VITA
		/* (the Vita keeps SYSTEM LINK: its Create New Game is the one way
		to host a game there, which has no overlay menus to host from) */
		!strcmp(id, "systemlink") ||
#endif
		!strcmp(id, "ark_media") || !strcmp(id, "ark_modes")))
	{
		return TRUE;
	}
	/* (MEDIA and EXTRAS open the game hub's pages, which Halo 2 mode's own
	shell has none of: their items would do nothing there) */
	if (screen == H2_MENU_SCREEN_MAIN && (!strcmp(id, "ark_media") || !strcmp(id, "ark_modes")))
	{
		boolean halo2_mode_shell_active(void);

		if (halo2_mode_shell_active())
			return TRUE;
	}
	/* (SELECT GAME: the game types this engine plays, h2_menu_variant's
	table - one more row there is one more type offered) */
	if (screen == H2_MENU_SCREEN_GAME_SELECT && !h2_menu_variant(id))
		return TRUE;
	/* (Appearance: the Xbox's own screen, where the emblems can be had) */
	if (screen == H2_MENU_SCREEN_PLAYER && !strcmp(id, "appearance_settings"))
		return !(h2_menu.file->screens[H2_MENU_SCREEN_APPEARANCE].item_count > 0 && h2_emblem_available());
	return FALSE;
}

/* a screen: its bitmaps, its texts (a description slot the focused item's
description), its header, then its list: each item its skin's bitmaps
(the focused one's image, the others' their own) and texts, the first
item's at the list's point, the others below */
/* ---- the pregame lobby */

/* a lobby word by its id ("" none) */
static char const *h2_menu_lobby_words(char const *id)
{
	struct h2_menu_file_screen const *screen = &h2_menu.file->screens[H2_MENU_SCREEN_LOBBY];
	long k;

	for (k = 0; k < screen->item_count; k++)
	{
		if (!strcmp(screen->item_ids[k], id))
			return screen->items[k];
	}
	return "";
}

/* the menu file's font whose file's name begins so (0 none found) */
static unsigned char h2_menu_font_named(char const *prefix)
{
	short font;

	for (font = 0; font < h2_menu.file->font_count; font++)
	{
		if (!strncmp(h2_menu.file->fonts[font].name, prefix, strlen(prefix)))
			return (unsigned char)font;
	}
	return 0;
}

/* a line of the lobby: its rectangle (top, left, bottom, right, Halo 2's
units), justified (bit 0 left, bit 1 right), its colour */
static void h2_menu_lobby_text(struct h2_menu_frame const *frame, unsigned char font, unsigned long flags, short top, short left,
	short bottom, short right, real red, real green, real blue, char const *words)
{
	struct h2_menu_file_text t;

	memset(&t, 0, sizeof(t));
	t.font = font;
	t.flags = flags;
	t.bounds[0] = top, t.bounds[1] = left, t.bounds[2] = bottom, t.bounds[3] = right;
	t.color[0] = 1.0f, t.color[1] = red, t.color[2] = green, t.color[3] = blue;
	h2_menu_draw_text(frame, &t, words, 0.0f, 0.0f, 1.0f);
}

/* a line of the lobby in one of its places (h2_menu.h H2_MENU_LOBBY_...):
its screen's own text block's, or MCC's (Halo 2 Vista's) place - top, left,
bottom, right - where the file gave none */
static void h2_menu_lobby_line(struct h2_menu_frame const *frame, unsigned char font, unsigned long flags, short slot, short top, short left,
	short bottom, short right, real red, real green, real blue, char const *words)
{
	struct h2_menu_file_screen const *lobby = &h2_menu.file->screens[H2_MENU_SCREEN_LOBBY];

	if (slot >= 0 && slot < H2_MENU_LOBBY_TEXTS && (lobby->lobby_set & (1 << slot)))
	{
		short const *b = lobby->lobby_text[slot];

		/* (its own height may be one line's or a paragraph's: a line's
		top and left, as wide as it is) */
		top = MAX(b[0], b[2]), left = MIN(b[1], b[3]), right = MAX(b[1], b[3]);
		bottom = MIN(b[0], b[2]);
		if (top - bottom < 40)
			bottom = (short)(top - 40);
	}
	h2_menu_lobby_text(frame, font, flags, top, left, bottom, right, red, green, blue, words);
}

/* whether the leader's line has a place of its own: not one a tab covers */
static boolean h2_menu_lobby_leader_shown(void)
{
	struct h2_menu_file_screen const *lobby = &h2_menu.file->screens[H2_MENU_SCREEN_LOBBY];
	short const *b = lobby->lobby_text[H2_MENU_LOBBY_LEADER];
	long k;

	if (!(lobby->lobby_set & (1 << H2_MENU_LOBBY_LEADER)))
		return TRUE;
	for (k = 0; k < lobby->tab_count && k < H2_MENU_MAXIMUM_TABS; k++)
	{
		short const *t = lobby->tabs[k].bounds;

		if (MIN(b[1], b[3]) < MAX(t[1], t[3]) && MIN(t[1], t[3]) < MAX(b[1], b[3]) &&
			MIN(b[0], b[2]) < MAX(t[0], t[2]) && MIN(t[0], t[2]) < MAX(b[0], b[2]))
		{
			return FALSE;
		}
	}
	return TRUE;
}

/* a lobby bitmap (the screen's first of that image) drawn at (x, y), so wide */
static void h2_menu_lobby_bitmap(struct h2_menu_frame const *frame, char const *image, real x, real y, real width, real alpha)
{
	struct h2_menu_file const *f = h2_menu.file;
	long k;

	for (k = 0; k < f->bitmap_count; k++)
	{
		if (f->bitmaps[k].owner == H2_MENU_SCREEN_LOBBY && strstr(f->bitmaps[k].tag, image) && h2_menu.bitmap_tags[k] != NONE)
		{
			struct h2_menu_file_bitmap b = f->bitmaps[k];

			if (width > 0.0f && b.width)
				b.scale[0] = width / (real)b.width;
			h2_menu_draw_bitmap(frame, &b, h2_menu.bitmap_tags[k], x, y, alpha, 0.0f);
			return;
		}
	}
}

/* a lobby row's speaker - the screen's own slots, a row
each, at the rows' left (pregame_lobby_speaker): the retail split screen
and system link captures show it beside every player. HALO_H2_LOBBY_SPEAKER=0:
none, as before */
static void h2_menu_lobby_speaker(struct h2_menu_frame const *frame, long row, struct network_player const *player)
{
	struct h2_menu_file const *f = h2_menu.file;
	char const *setting = getenv("HALO_H2_LOBBY_SPEAKER");
	long k, seen = 0;
	float alpha, tint[3];

	/* (MCC's files too: its tag has a speaker a row, beside each row as
	the Xbox's has them - the list's left edge, as the retail captures show
	it) */
	if (setting && !atoi(setting))
		return;
	/* (Delta voice: bright while the player talks, dim while not, red
	while muted here - h2_voice.c) */
	if (!h2_voice_lobby_speaker(player, &alpha, tint))
		return;
	for (k = 0; k < f->bitmap_count; k++)
	{
		if (f->bitmaps[k].owner != H2_MENU_SCREEN_LOBBY || !strstr(f->bitmaps[k].tag, "speaker") || h2_menu.bitmap_tags[k] == NONE)
			continue;
		if (seen++ == row)
		{
			h2_menu_tint[0] = tint[0], h2_menu_tint[1] = tint[1], h2_menu_tint[2] = tint[2];
			h2_menu_draw_bitmap(frame, &f->bitmaps[k], h2_menu.bitmap_tags[k], (real)f->bitmaps[k].x, (real)f->bitmaps[k].y, alpha, 0.0f);
			h2_menu_tint_clear();
			return;
		}
	}
}

/* what an owner's bitmaps and texts cover drawn from (x, y), in units (top the
highest); FALSE: it has neither */
static boolean h2_menu_owner_rect(unsigned char owner, real x, real y, real *left, real *top, real *right, real *bottom)
{
	struct h2_menu_file const *f = h2_menu.file;
	boolean any = FALSE, words;
	long k;

	for (k = 0; k < f->bitmap_count; k++)
	{
		struct h2_menu_file_bitmap const *b = &f->bitmaps[k];
		real l, t, r, d;

		if (b->owner != owner || h2_menu.bitmap_tags[k] == NONE || !b->width)
			continue;
		/* (a list's bitmap: (x, y) its bottom left, as h2_menu_draw_bitmaps draws it) */
		l = x + (real)b->x, d = y + (real)b->y;
		r = l + (real)b->width * (b->scale[0] > 0.0f ? b->scale[0] : 1.0f);
		t = d + (real)b->height * (b->scale[1] > 0.0f ? b->scale[1] : 1.0f);
		*left = any ? MIN(*left, l) : l, *right = any ? MAX(*right, r) : r;
		*top = any ? MAX(*top, t) : t, *bottom = any ? MIN(*bottom, d) : d;
		any = TRUE;
	}
	/* (its bitmaps are the row; a skin of words alone: its words) */
	for (k = 0, words = !any; words && k < f->text_count; k++)
	{
		struct h2_menu_file_text const *t = &f->texts[k];
		real l, c, r, d;

		if (t->owner != owner)
			continue;
		l = x + (real)MIN(t->bounds[1], t->bounds[3]), r = x + (real)MAX(t->bounds[1], t->bounds[3]);
		c = y + (real)MAX(t->bounds[0], t->bounds[2]), d = y + (real)MIN(t->bounds[0], t->bounds[2]);
		*left = any ? MIN(*left, l) : l, *right = any ? MAX(*right, r) : r;
		*top = any ? MAX(*top, c) : c, *bottom = any ? MIN(*bottom, d) : d;
		any = TRUE;
	}
	return any;
}

/* a lobby row's emblem (Halo 2's player_skin_lobby: ui_small_emblem) at the
row's left end, the height of its bar, beside its name: its widget's own
bounds (top -1, left -13, bottom -62, right 48 about the row's point) are
below the bars as this file lays them. This machine's player's, or what its
machine told the host (h2_emblem.h) */
static void h2_menu_lobby_emblem(struct h2_menu_frame const *frame, unsigned char owner, struct network_player const *player, real x, real y,
	real row_height)
{
	struct h2_emblem emblem;
	struct bitmap_data *bitmap;
	real left = x - 13.0f, top = y - 1.0f, x0, y0, size = (row_height < 0.0f ? -row_height : row_height) * frame->scale;
	struct network_game_client *client = global_network_game_client_get();
	short own = client ? network_game_client_get_machine_index(client) : NONE;

	{
		/* (its bars, the row's item backgrounds: their left end, their top) */
		struct h2_menu_file const *f = h2_menu.file;
		boolean any = FALSE;
		long k;

		for (k = 0; k < f->bitmap_count; k++)
		{
			struct h2_menu_file_bitmap const *b = &f->bitmaps[k];
			real l, t;

			if (b->owner != owner || !strstr(b->tag, "item_background"))
				continue;
			l = x + (real)b->x;
			t = y + (real)b->y + (real)b->height * (b->scale[1] > 0.0f ? b->scale[1] : 1.0f);
			left = any ? MIN(left, l) : l;
			top = any ? MAX(top, t) : t;
			any = TRUE;
		}
	}
	x0 = frame->x + left * frame->scale;
	y0 = frame->y - top * frame->scale;
	if (player->machine_index == own)
		h2_emblem_local(0, &emblem);
	else if (!h2_emblem_network_player(player, &emblem))
		return;
	if (h2_emblem_ready() && (bitmap = h2_emblem_bitmap(&emblem, H2_EMBLEM_WHOLE)) != NULL)
		h2_menu_quad(bitmap, x0, y0, x0 + size, y0 + size, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(1.0f, 1.0f, 1.0f, 1.0f),
			H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
}

/* this machine a party's joiner, not its leader: a system
link or Xbox Live lobby's, not split screen's */
static boolean h2_menu_lobby_joiner(boolean host)
{
	return !host && h2_menu.game_kind != 0 && global_network_game_client_get() != NULL;
}

/* the rows the lobby draws, at most (h2_menu_lobby_contents) */
#define H2_MENU_LOBBY_ROWS 15

static boolean h2_menu_lobby_rows_fit(void)
{
	struct network_game *game = network_game_get_game();

	return !game || game->player_count <= H2_MENU_LOBBY_ROWS;
}

/* the dedicated server's playlist, as it told this machine
(h2_lobby_info.c), or NULL */
static char const *h2_menu_lobby_playlist_title(void)
{
	char const *h2_lobby_info_playlist_title(void);

	return h2_lobby_info_playlist_title();
}

/* this machine a joiner of a dedicated server's game: the
host's machine has no player of its own (#0, the server's, none), so the
game has no party leader; the lobby shows the server's own name, game and
countdown instead (h2_menu_lobby_contents) */
static boolean h2_menu_lobby_server_game(struct network_game const *game, boolean host)
{
	long k;

	if (host || !game || !global_network_game_client_get())
		return FALSE;
	for (k = 0; k < game->player_count; k++)
	{
		if (game->players[k].machine_index == 0)
			return FALSE;
	}
	return TRUE;
}

/* a game's name - the server's, as its list shows it - as
text */
static void h2_menu_lobby_game_name(struct network_game const *game, char *out, size_t size)
{
	size_t n;

	for (n = 0; game && n < NUMBEROF(game->name) && n + 1 < size && game->name[n]; n++)
		out[n] = game->name[n] >= 0x20 && game->name[n] < 0x80 ? (char)game->name[n] : '?';
	out[size ? n : 0] = 0;
}

/* what the lobby shows, of this engine's lobby (menu_functions.c's "port h3
pregame" reads the same): the tabs, what it waits for, the party's leader,
the game - its kind, its game type on its map, its quick options -, the
party; the header and the buttons in the frame's bars (bars) */
static void h2_menu_lobby_contents(struct h2_menu_frame const *bars, struct h2_menu_frame const *frame)
{
	struct network_game *game = network_game_get_game();
	struct network_game_client *client = global_network_game_client_get();
	boolean host = global_network_game_server_get() != NULL;
	short seconds = client ? network_game_client_get_seconds_to_game_start(client) : -1;
	unsigned char title = h2_menu_font_named(h2_menu_xbox() ? "handel_gothic-11" : "handel_gothic"), body = h2_menu_font_named("conduit");
	real const light[3] = { 0.388f, 0.58f, 0.757f };
	char text[256], name[48], server_name[48];
	long k, row;
	/* (a dedicated server's game - no leader, no countdown
	of this machine's to hold: HALO_H2_LOBBY_SERVER=0 as a party's) */
	boolean server_game = h2_menu_lobby_server_game(game, host) && !(getenv("HALO_H2_LOBBY_SERVER") && !atoi(getenv("HALO_H2_LOBBY_SERVER")));
	char const *button_key = server_game ? "button_key_peon_teams_disabled" : seconds > 0 ?
		(host ? "button_key_countdown_in_progress_cancel" : "button_key_countdown_in_progress") :
		host ? "button_key_squad_leader_teams_disabled" : "button_key_peon_teams_disabled";
	char const *button_words = h2_menu_lobby_words(button_key);
	char hurry_words[160];

	/* (a dedicated server's game counting down: A starts it sooner,
	h2_menu_lobby_update) */
	if (server_game && seconds > 1)
	{
		snprintf(hurry_words, sizeof(hurry_words), "%c START SOONER  %s", (char)H2_MENU_FIRST_ICON, button_words);
		button_words = hurry_words;
	}
	name[0] = 0;
	h2_menu_lobby_game_name(game, server_name, sizeof(server_name));
	/* (its header, its buttons) */
	h2_menu_lobby_text(bars, title, 1, (short)(h2_menu_bar_y(TRUE) + 24), (short)h2_menu_bar_x(bars, TRUE),
		(short)(h2_menu_bar_y(TRUE) - 24), (short)(h2_menu_bar_x(bars, TRUE) + 900), 1.0f, 1.0f, 1.0f,
		h2_menu.file->screens[H2_MENU_SCREEN_LOBBY].header);
	h2_menu_lobby_text(bars, body, 2, (short)(h2_menu_bar_y(FALSE) + 24), (short)(h2_menu_bar_x(bars, FALSE) - 900),
		(short)(h2_menu_bar_y(FALSE) - 24), (short)h2_menu_bar_x(bars, FALSE), 1.0f, 1.0f, 1.0f,
		button_words);
	{
		struct h2_menu_file_text key;

		memset(&key, 0, sizeof(key));
		key.font = body;
		key.bounds[0] = (short)(h2_menu_bar_y(FALSE) + 24), key.bounds[2] = (short)(h2_menu_bar_y(FALSE) - 24);
		key.bounds[1] = (short)(h2_menu_bar_x(bars, FALSE) - 900), key.bounds[3] = (short)h2_menu_bar_x(bars, FALSE);
		h2_menu_button_key_targets(bars, &key, button_words);
	}
	/* (its buttons - START GAME, GAME SETUP, FIND GAMES, PLAYERS and the
	chat's panel -: the files' button widgets, their own bitmap - its first
	image, the focused one its second - at its offset from their words'
	bounds; START GAME and GAME SETUP the tabs this lobby has) */
	{
		struct h2_menu_file_screen const *lobby = &h2_menu.file->screens[H2_MENU_SCREEN_LOBBY];

		/* (a party's joiner has none - the leader's line in
		their place, as the retail system link captures show it) */
		/* (the two this lobby has, START GAME and GAME SETUP: the files' other buttons - FIND GAMES, GAME DETAILS
		- have nothing behind them here and could not be focused, so they are not drawn) */
		for (k = 0; k < lobby->tab_count && k < 2 && !h2_menu_lobby_joiner(host); k++)
		{
			struct h2_menu_file_tab const *tab = &lobby->tabs[k];
			boolean focused = h2_menu.lobby_tab == k;
			short b = tab->bitmap[focused ? 1 : 0];
			short top = MAX(tab->bounds[0], tab->bounds[2]), left = MIN(tab->bounds[1], tab->bounds[3]);

			/* (for the mouse) */
			h2_menu_target_units(frame, H2_MENU_TARGET_LOBBY_TAB, k, (real)left, (real)top, (real)MAX(tab->bounds[1], tab->bounds[3]),
					(real)MIN(tab->bounds[0], tab->bounds[2]));
			if (b >= 0 && b < h2_menu.file->bitmap_count && h2_menu.bitmap_tags[b] != NONE)
				h2_menu_draw_bitmap(frame, &h2_menu.file->bitmaps[b], h2_menu.bitmap_tags[b], (real)(left + tab->offset[0]),
					(real)(top - tab->offset[1]), 1.0f, (real)(system_milliseconds() - h2_menu.start_time) / 1000.0f);
			if (tab->words[0])
			{
				struct h2_menu_file_text words;

				memset(&words, 0, sizeof(words));
				words.font = tab->font != 0xFF ? tab->font : body;
				memcpy(words.bounds, tab->bounds, sizeof(words.bounds));
				words.color[0] = 1.0f;
				words.color[1] = focused ? 1.0f : light[0];
				words.color[2] = focused ? 1.0f : light[1];
				words.color[3] = focused ? 1.0f : light[2];
				h2_menu_draw_text(frame, &words, tab->words, 0.0f, 0.0f, 1.0f);
			}
		}
	}
	if (!game)
		return;
	/* (what it waits for, its leader, the party open) */
	/* (the leader: the host's player, the game's first - on the host's own
	machine, #0: a dedicated server's game has no leader) */
	k = 0;
	if (game->player_count > 0 && game->players[0].machine_index != 0)
		k = game->player_count;
	{
		long n;

		for (n = 0; k < game->player_count && n < 12 && n < (long)sizeof(name) - 1 && game->players[k].name[n]; n++)
			name[n] = game->players[k].name[n] < 0x80 ? (char)game->players[k].name[n] : '?';
		name[k < game->player_count ? n : 0] = 0;
		/* (a dedicated server's game, no player of its own: its game's name -
		the one the game list shows - waited for instead; no leader line) */
		if (!name[0] && !host && game->name[0])
		{
			for (n = 0; n < (long)NUMBEROF(game->name) && n < (long)sizeof(name) - 1 && game->name[n]; n++)
				name[n] = game->name[n] >= 0x20 && game->name[n] < 0x80 ? (char)game->name[n] : '?';
			name[n] = 0;
		}
		/* (the Xbox's leader line shares its place with the START GAME
		tab - its code shows one or the other -: under the tabs, it is left
		out) */
		if (name[0] && k < game->player_count && (h2_menu_lobby_leader_shown() || h2_menu_lobby_joiner(host)))
		{
			snprintf(text, sizeof(text), "%s%s", name, h2_menu_lobby_words("party_leader"));
			h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_LEADER, 320, -650, 280, -30, 1.0f, 1.0f, 1.0f, text);
		}
		/* (a dedicated server's game - the server's name in
		the leader's place) */
		else if (server_game && server_name[0])
			h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_LEADER, 320, -650, 280, -30, 1.0f, 1.0f, 1.0f, server_name);
	}
	if (seconds > 0)
	{
		char const *words = h2_menu_lobby_words(host ? "game_start_countdown_in_progress" : "game_start_countdown_in_progress_not_leader");
		char const *line_break = strstr(words, "\r\n");

		snprintf(text, sizeof(text), "%.*s%d", line_break ? (int)(line_break - words) : (int)strlen(words), words, (int)seconds);
	}
	/* (a dedicated server waits for its fewest players -
	the game's minimum, which the server sets -, then counts down itself) */
	else if (server_game && game->player_count < game->minimum_players)
	{
		int more = (int)game->minimum_players - (int)game->player_count;

		snprintf(text, sizeof(text), "Waiting for %d more player%s", more, more == 1 ? "" : "s");
	}
	else if (server_game)
		snprintf(text, sizeof(text), "The game starts soon");
	/* (a host that waits for a second player - game.start_with_one_player
	off, as on the Xbox: a second machine, or split screen's second player,
	the engine's own rule, server_has_enough_machines - says so in Halo 2's
	words, its "%d more player(s) needed", where it said "Waiting for you to
	start the game" over a START GAME that did nothing) */
	else if (host && !network_game_solo_game() &&
		(network_game_is_splitscreen_local() ? game->player_count < 2 : game->machine_count < 2))
	{
		char const *words = h2_menu_lobby_words("players_needed");
		char const *number = strstr(words, "%d");

		if (number)
			snprintf(text, sizeof(text), "%.*s1%s", (int)(number - words), words, number + 2);
		/* (the menu's file left the count's token out) */
		else if (words[0])
			snprintf(text, sizeof(text), "1%s%s", words[0] == ' ' ? "" : " ", words);
		else
			snprintf(text, sizeof(text), "1 more player(s) needed");
	}
	else
		snprintf(text, sizeof(text), "%s", h2_menu_lobby_words(host ? "game_start_when_you_get_off_your_ass" : "not_squad_leader"));
	/* (the joiner's "Waiting for  to start the game" - the
	string's gap the leader's name, as Halo 2 fills it; the countdown's
	line has none) */
	if (!host && !server_game && name[0] && seconds <= 0)
	{
		char *gap = strstr(text, "  ");

		if (gap)
		{
			char rest[256];

			snprintf(rest, sizeof(rest), "%s", gap + 1);
			snprintf(gap, sizeof(text) - (size_t)(gap - text), " %s%s", name, rest);
		}
	}
	h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_WAITING, 275, -650, 235, -30, light[0], light[1], light[2], text);
	/* (a party's: not split screen's) */
	/* (a dedicated server's game is no party: its seats
	instead) */
	if (server_game)
	{
		snprintf(text, sizeof(text), "%d of %d players", (int)game->player_count, (int)game->maximum_players);
		h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_OPEN, 90, -650, 50, -30, light[0], light[1], light[2], text);
	}
	else if (h2_menu.game_kind == 2 && global_network_game_server_get() && h2_menu_social.lobby_privacy != DELTA_LOBBY_OPEN)
	{
		/* (who Delta lets join the party this copy leads: its X) */
		h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_OPEN, 90, -650, 50, -30, light[0], light[1], light[2],
			h2_menu_words(h2_menu_social.lobby_privacy == DELTA_LOBBY_FRIENDS ? "Friends Only" : "Invite Only"));
	}
	else if (h2_menu.game_kind != 0)
		h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_OPEN, 90, -650, 50, -30, light[0], light[1], light[2], h2_menu_lobby_words("open"));
	/* (the game: its kind, its game type on its map, its quick options; a
	dedicated server's: the server's playlist, else its name, as Halo 2's
	matchmaking lobby names its playlist there) */
	if (server_game)
	{
		char const *playlist = h2_menu_lobby_playlist_title();

		h2_menu_lobby_line(frame, body, 0, H2_MENU_LOBBY_PROTOCOL, -35, -635, -75, -46, 1.0f, 1.0f, 1.0f,
			playlist && playlist[0] ? playlist : server_name[0] ? server_name : "Custom Game");
	}
	else
		h2_menu_lobby_line(frame, body, 0, H2_MENU_LOBBY_PROTOCOL, -35, -635, -75, -46, 1.0f, 1.0f, 1.0f,
			h2_menu.game_kind == 0 ? "Split Screen: Custom Game" : h2_menu.game_kind == 1 ? "System Link: Custom Game" :
			"Online: Custom Game");
	/* (hosted online: the code others join it with - the settings panel's
	Join by code - once the host chose SHOW CODE, or the server browser if
	it is public) */
	{
		char code[P2P_CODE_SIZE];

		if (host && h2_menu.game_kind != 0 && p2p_hosting_code(code, sizeof(code)))
		{
			static char said[P2P_CODE_SIZE];

			if (strcmp(said, code))
			{
				snprintf(said, sizeof(said), "%s", code);
				platform_log("h2 lobby: join code %s", code);
			}
			snprintf(text, sizeof(text), "Join code: %s", code);
			h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_JOIN, 50, -650, 10, -30, 1.0f, 1.0f, 1.0f, text);
		}
		/* (no code given out until the host asks: the settings panel's
		Join code row, SHOW CODE - kept private for security) */
		else if (host && h2_menu.game_kind != 0 && p2p_hosting_code_state() == P2P_CODE_HIDDEN)
			h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_JOIN, 50, -650, 10, -30, 1.0f, 1.0f, 1.0f,
				"Join code: hidden (settings panel: SHOW CODE)");
	}
	{
		char game_type[64];

		for (k = 0; k < (long)NUMBEROF(game->variant.human_readable_game_description) && k < (long)sizeof(game_type) - 1 &&
			game->variant.human_readable_game_description[k]; k++)
		{
			game_type[k] = game->variant.human_readable_game_description[k] < 0x80 ? (char)game->variant.human_readable_game_description[k] : '?';
		}
		game_type[k] = 0;
		{
			void h2_assault_display_name(struct game_variant const *variant, char *text, long size);

			h2_assault_display_name(&game->variant, game_type, sizeof(game_type));
		}
		h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_GAMETYPE, -95, -580, -135, -150, 1.0f, 1.0f, 1.0f, game_type[0] ? game_type : h2_menu_game_name());
		snprintf(text, sizeof(text), "on %s", custom_edition_maps_level_title(game->map.name));
		h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_MAPNAME, -130, -580, -170, -150, 1.0f, 1.0f, 1.0f, text);
	}
	h2_menu_lobby_line(frame, body, 1, H2_MENU_LOBBY_OPTIONS, -195, -675, -235, -300, 1.0f, 1.0f, 1.0f, h2_menu_lobby_words("gametype_options_format"));
	/* (Halo 2's Quick Options, the five lines of its pregame lobby's card -
	Score to Win Round, Round Time Limit, Starting Weapon, Weapons on Map,
	Motion Sensor (Halo 2 Vista's lobby, a LIVE custom game) -, from this
	engine's variant: its score, its options' time limit, its weapon set -
	the game's own weapons "Map Default", as Halo 2 says it -, and whether
	the motion sensor draws; the starting weapon is the map's here) */
	{
		/* (a stock game type as it will play on the Halo 2
		level - MCC's default variant of it, h2_rules.c -, not this engine's
		stock values) */
		static struct game_variant shown;
		struct universal_variant const *rules = &shown.universal_variant;
		/* (the game's own options, as its host sent them - this copy's
		would say a joined game's time limit is none) */
		struct game_variant_options const *options = &game->variant_options;
		/* (game_engine.c enum game_engine_weapons, in its order) */
		static char const *const weapon_sets[] =
		{
			"Map Default", "Pistols", "Assault Rifles", "Plasma Weapons", "Snipers", "No Sniping", "Rockets", "Shotguns",
			"Short Range", "Human", "No Grenades",
		};
		char lines[6][64];
		long count = 0;
		boolean h2_rules_variant_shown(struct game_variant *variant);

		shown = game->variant;
		h2_rules_variant_shown(&shown);
		if (rules->score_to_win > 0)
			snprintf(lines[count++], 64, "Score to Win Round: %ld", (long)rules->score_to_win);
		else
			snprintf(lines[count++], 64, "Score to Win Round: None");
		if (options && options->time_limit > 0)
			snprintf(lines[count++], 64, "Round Time Limit: %d Minute%s", (int)options->time_limit, options->time_limit == 1 ? "" : "s");
		else
			snprintf(lines[count++], 64, "Round Time Limit: None");
		snprintf(lines[count++], 64, "Starting Weapon: Map Default");
		snprintf(lines[count++], 64, "Weapons on Map: %s", rules->weapon_set >= 0 && rules->weapon_set < (long)NUMBEROF(weapon_sets) ?
			weapon_sets[rules->weapon_set] : "Map Default");
		snprintf(lines[count++], 64, "Motion Sensor: %s", TEST_FLAG(rules->flags, _game_variant_draw_object_in_motion_sensor_bit) ?
			"On" : "Off");
		for (k = 0; k < count; k++)
			h2_menu_lobby_line(frame, body, 1, (short)(H2_MENU_LOBBY_OPTION + MIN(k, 5)), (short)(-235 - 40 * k), -675, (short)(-275 - 40 * k), -50, light[0], light[1], light[2],
				lines[k]);
	}
	/* (the party: its count, a row each - its team's colour in a team game) */
	snprintf(text, sizeof(text), server_game ? "%d player%s in game" : "%d player%s in party", (int)game->player_count,
		game->player_count == 1 ? "" : "s");
	h2_menu_lobby_line(frame, body, 2, H2_MENU_LOBBY_PLAYER_COUNT, 540, 220, 500, 570, light[0], light[1], light[2], text);
	for (row = 0; row < game->player_count && row < H2_MENU_LOBBY_ROWS && row < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; row++)
	{
		struct network_player const *player = &game->players[row];
		real top = 493.0f - 39.0f * (real)row;
		char name[32];
		real red = 1.0f, green = 1.0f, blue = 1.0f;

		for (k = 0; k < 12 && player->name[k]; k++)
			name[k] = player->name[k] < 0x80 ? (char)player->name[k] : '?';
		name[k] = 0;
		/* (a player showing their clan tag: "[BGB] Tucker" - h2_menu_clans.inc) */
		h2_menu_clans_lobby_name(row, name, sizeof(name));
		if (game->variant.universal_variant.teams)
		{
			if (player->team_index == 0)
				red = 1.0f, green = 0.35f, blue = 0.35f;
			else
				red = 0.45f, green = 0.65f, blue = 1.0f;
		}
		/* (the files' player list: its skin's bitmaps and words a row each,
		from its point, a step apart - the row's team's colour its words') */
		{
			struct h2_menu_file_screen const *lobby = &h2_menu.file->screens[H2_MENU_SCREEN_LOBBY];
			short skin = lobby->player_skin;

			if (skin >= 0 && skin < h2_menu.file->skin_count)
			{
				unsigned char owner = (unsigned char)(H2_MENU_OWNER_SKIN | skin);
				real x = (real)lobby->player_x, y = (real)lobby->player_y + (real)lobby->player_step * (real)row;
				long t;

				/* (its nameplate, its player's level's image: Halo 2's
				widget_groups.cpp, level > 1 ? level - 1 : 0) */
				h2_menu_row_plate = (short)h2_nameplate_image(h2_nameplate_level(player->machine_index, player->controller_index));
				/* (the Xbox's: the row its player's primary colour - its team's
				in a team game -, its name white, as the retail game's rows) */
				if (h2_menu_xbox() && h2_emblem_ready())
				{
					struct h2_emblem worn;
					struct network_game_client *client = global_network_game_client_get();
					boolean have = TRUE;

					if (client && player->machine_index == network_game_client_get_machine_index(client))
						h2_emblem_local(0, &worn);
					else
						have = h2_emblem_network_player(player, &worn);
					if (game->variant.universal_variant.teams || have)
					{
						unsigned long rgb = game->variant.universal_variant.teams ? h2_emblem_team_rgb((short)player->team_index) :
							h2_emblem_color_rgb((short)worn.colors[0]);

						/* (a plate: its image in the colour instead, as Halo 2 draws every
						row - the images are white at 99/255, the flat row's own, their
						pattern fainter -; the plain plate the flat row as before) */
						if (h2_menu_row_plate > 0)
						{
							h2_menu_row_bar_hidden = TRUE;
							h2_menu_plate_tint[0] = 1.0f;
							h2_menu_plate_tint[1] = (real)((rgb >> 16) & 0xFF) / 255.0f;
							h2_menu_plate_tint[2] = (real)((rgb >> 8) & 0xFF) / 255.0f;
							h2_menu_plate_tint[3] = (real)(rgb & 0xFF) / 255.0f;
						}
						else
							h2_menu_row_flat(frame, owner, x, y, rgb);
					}
					red = green = blue = 1.0f;
				}
				h2_menu_draw_bitmaps(frame, owner, row == 0, x, y, 1.0f, (real)(system_milliseconds() - h2_menu.start_time) / 1000.0f);
				h2_menu_tint_clear();
				h2_menu_lobby_speaker(frame, row, player);
				h2_menu_lobby_emblem(frame, owner, player, x, y, (real)lobby->player_step);
				for (t = 0; t < h2_menu.file->text_count; t++)
				{
					struct h2_menu_file_text shown = h2_menu.file->texts[t];

					if (shown.owner != owner)
						continue;
					shown.color[0] = 1.0f, shown.color[1] = red, shown.color[2] = green, shown.color[3] = blue;
					h2_menu_draw_text(frame, &shown, name, x, y, 1.0f);
					break;
				}
				continue;
			}
		}
		h2_menu_lobby_bitmap(frame, "item_background", 130.0f, top, 0.0f, 0.8f);
		h2_menu_lobby_bitmap(frame, "speaker", 100.0f, top, 0.0f, 1.0f);
		h2_menu_lobby_text(frame, body, 1, (short)(top - 4.0f), 150, (short)(top - 36.0f), 450, red, green, blue, name);
	}
}

static char const *h2_menu_browser_column(long item, long column);

/* (the postgame report's button key - its words the game's
state's: the host's DONE, a joiner's LEAVE PARTY) */
static char const *h2_menu_buttons_shown;

/* (SELECT GAME / SELECT MAP drawn over the blurred lobby
this frame - their own background left out) */
static boolean h2_menu_dialog_over_blur;

/* Delta's game files at the main menu (delta_config_files.h), when the site
has a set for Halo 2: its message of the day once a run, at the first visit
it is there for, a tip at each visit after it (or each, with no message) -
as Halo 2 shows its own message of the day, in its fonts and colours (a
heading over a line, the lobby's light blue), at the lower left, a while
after the menu settles. With no set, nothing: the menu is as it was */
#define H2_MENU_NOTE_SETTLE 1500
#define H2_MENU_NOTE_SHOWN 10000
#define H2_MENU_NOTE_FADE 400

static void h2_menu_game_files_note(struct h2_menu_frame const *frame, unsigned long now)
{
	static unsigned long last_drawn, visit_start;
	static boolean motd_said, tip_started, picked;
	static unsigned int tip_next;
	static char heading[128], line[256];
	unsigned long since;
	real alpha;
	struct h2_menu_file_text t;

	/* (a new visit: the main menu not drawn a moment ago) */
	if (!last_drawn || now - last_drawn > 250)
	{
		visit_start = now;
		picked = FALSE;
	}
	last_drawn = now;
	since = now - visit_start;
	if (since < H2_MENU_NOTE_SETTLE)
		return;
	if (!picked)
	{
		unsigned int serial;

		picked = TRUE;
		heading[0] = line[0] = 0;
		if (!motd_said && delta_config_motd(TITLE_HALO2, heading, sizeof(heading), line, sizeof(line), &serial) == DELTA_SERVICE_OK)
		{
			motd_said = TRUE;
			platform_log("Delta: the message of the day (game files %u) at the main menu", serial);
		}
		else
		{
			/* (the tips in turn, from a different one each run) */
			if (!tip_started)
			{
				tip_started = TRUE;
				tip_next = (unsigned int)time(NULL);
			}
			heading[0] = line[0] = 0;
			if (delta_config_tip(TITLE_HALO2, tip_next, line, sizeof(line)) == DELTA_SERVICE_OK)
			{
				tip_next++;
				snprintf(heading, sizeof(heading), "%s", "TIP");
			}
		}
	}
	if (!line[0] && !heading[0])
		return;
	since -= H2_MENU_NOTE_SETTLE;
	if (since >= H2_MENU_NOTE_SHOWN)
		return;
	alpha = since < H2_MENU_NOTE_FADE ? (real)since / H2_MENU_NOTE_FADE :
		since > H2_MENU_NOTE_SHOWN - H2_MENU_NOTE_FADE ? (real)(H2_MENU_NOTE_SHOWN - since) / H2_MENU_NOTE_FADE : 1.0f;
	memset(&t, 0, sizeof(t));
	t.font = h2_menu_font_named(h2_menu_xbox() ? "handel_gothic-11" : "handel_gothic");
	t.flags = 1;
	t.bounds[0] = -300, t.bounds[1] = -600, t.bounds[2] = -340, t.bounds[3] = -100;
	t.color[0] = 1.0f, t.color[1] = 1.0f, t.color[2] = 1.0f, t.color[3] = 1.0f;
	h2_menu_text_end = (real)t.bounds[2];
	if (heading[0])
		h2_menu_draw_text(frame, &t, heading, 0.0f, 0.0f, alpha);
	t.font = h2_menu_font_named("conduit");
	t.bounds[0] = (short)h2_menu_text_end, t.bounds[2] = (short)(h2_menu_text_end - 140.0f);
	t.color[1] = 0.388f, t.color[2] = 0.58f, t.color[3] = 0.757f;
	if (line[0])
		h2_menu_draw_text(frame, &t, line, 0.0f, 0.0f, alpha);
}

/* the choice dialog: a question of the shared UI globals' (by its message's
name), its first answer's deed; opened over the screen on top. FALSE: the
file has no such question (the deed is then done unasked) */
static struct
{
	void (*chosen)(void);
	/* (the second answer's deed: none, back alone) */
	void (*other)(void);
	char message[H2_MENU_DESCRIPTION];
} h2_menu_confirm;

/* (h2_menu_choice_open) a question of the game's own in the choice dialog,
its answer kept for the asker: NONE until there is one, the answer's index,
or count for B (or the dialog gone another way) */
static struct
{
	boolean open;
	int count;
	int answer;
} h2_menu_choice;


/* (the virtual keyboard's, below) */
static char h2_menu_key_character(char const *id);
static boolean h2_menu_keyboard_key_hidden(long key);
static long h2_menu_keyboard_cursor(void);

/* ---- the co-op sign-in (Halo 2's 4way_signin_main, CHOOSE PROFILE): the
four controllers' quarters before a Cooperative campaign. The first player is
in; each other controller joins with A and leaves with B; the first player's
A goes on to the level select with those who joined, B goes back.

A quarter shows, in its screen's own text places (kept under their string
ids' names, h2_menu_make.c): CONNECT CONTROLLER with no controller there,
PRESS A TO JOIN with one, and for a player who is in, the profile's name
under "Profile:" and the gamertag under "Gamertag:". */
enum
{
	_h2_menu_signin_profile,     /* ("player<n>_profile_name") */
	_h2_menu_signin_gamertag,    /* ("player<n>_gamertag") */
	_h2_menu_signin_connect,     /* ("insert_controller") */
	_h2_menu_signin_join,        /* ("press_a_to_join") */
	_h2_menu_signin_profile_heading,
	_h2_menu_signin_gamertag_heading,
	NUMBER_OF_H2_MENU_SIGNIN_TEXTS,
};

static struct
{
	boolean joined[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	boolean held[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
} h2_menu_signin;

/* whether a controller's quarter has someone to play it: a gamepad there;
the first player always (the keyboard's) */
static boolean h2_menu_signin_connected(short controller)
{
	return controller == 0 || input_has_gamepad(controller);
}

/* the sign-in's text block: what it shows (_h2_menu_signin_...; NONE: not
the sign-in's) and whose quarter it is of - a player's by its name, the
others the first, second ... of their kind */
static short h2_menu_signin_text_kind(long text_index, short *controller)
{
	static char const *const names[NUMBER_OF_H2_MENU_SIGNIN_TEXTS] = { NULL, NULL, "insert_controller", "press_a_to_join",
		"profile_name_heading", "gamertag_heading" };
	struct h2_menu_file const *f = h2_menu.file;
	char const *id = f->texts[text_index].words;
	short kind;
	long k;

	if (!strncmp(id, "player", 6) && id[6] >= '0' && id[6] < '0' + MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
	{
		*controller = (short)(id[6] - '0');
		if (!strcmp(id + 7, "_profile_name"))
			return _h2_menu_signin_profile;
		if (!strcmp(id + 7, "_gamertag"))
			return _h2_menu_signin_gamertag;
		return NONE;
	}
	for (kind = _h2_menu_signin_connect; kind < NUMBER_OF_H2_MENU_SIGNIN_TEXTS; kind++)
	{
		if (!strcmp(id, names[kind]))
		{
			*controller = 0;
			for (k = 0; k < text_index; k++)
			{
				if (f->texts[k].owner == H2_MENU_SCREEN_SIGNIN && !strcmp(f->texts[k].words, id))
					(*controller)++;
			}
			return *controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ? kind : NONE;
		}
	}
	return NONE;
}

/* the sign-in's text block of a kind for a controller (NULL: none) */
static struct h2_menu_file_text const *h2_menu_signin_text_find(short kind, short controller)
{
	struct h2_menu_file const *f = h2_menu.file;
	long k;

	for (k = 0; k < f->text_count; k++)
	{
		short of = NONE;

		if (f->texts[k].owner == H2_MENU_SCREEN_SIGNIN && h2_menu_signin_text_kind(k, &of) == kind && of == controller)
			return &f->texts[k];
	}
	return NULL;
}

/* MCC's file: Halo 2 Vista played one player a machine, and its sign-in's
blocks were left where nothing showed them - the first player's off the
screen and clear, the pictures' places and images no longer a quarter each,
the words' boxes the Xbox's smaller letters' size. There the four quarters
are laid out here, two rows of two about the screen's middle, in the
screen's own art, fonts and words: a controller's picture in its quarter's
middle, its words under it. The Xbox's file keeps its own places.
(Halo 2's units: x right, y up) */
#define H2_MENU_SIGNIN_COLUMN 235.0f      /* (a quarter's middle, left and right of the screen's) */
#define H2_MENU_SIGNIN_HALF_WIDTH 225.0f  /* (its words' box) */
#define H2_MENU_SIGNIN_ROW_TOP 340.0f     /* (the upper quarters' picture's top) */
#define H2_MENU_SIGNIN_ROW_STEP 380.0f    /* (the lower quarters' below it) */
#define H2_MENU_SIGNIN_XBOX_LOWER 6     /* (the Xbox file's player words moved down: h2_menu_signin_draw_text) */

static boolean h2_menu_signin_own_layout(void)
{
	return !h2_menu_xbox();
}

/* a quarter's middle across and its picture's top, in the layout made here */
static void h2_menu_signin_quarter(short controller, real *middle, real *top)
{
	*middle = (controller & 1) ? H2_MENU_SIGNIN_COLUMN : -H2_MENU_SIGNIN_COLUMN;
	*top = H2_MENU_SIGNIN_ROW_TOP - ((controller & 2) ? H2_MENU_SIGNIN_ROW_STEP : 0.0f);
}

/* (h2_menu_draw_screen) the quarters' controller pictures: none connected
the picture with no controller, else the controller's - faint until its
player is in */
static void h2_menu_signin_draw_icons(struct h2_menu_frame const *frame, real seconds)
{
	struct h2_menu_file const *f = h2_menu.file;
	short controller;

	for (controller = 0; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		boolean connected = h2_menu_signin_connected(controller);
		short want = connected ? 1 : 0, place = 0;
		struct h2_menu_file_bitmap const *at = NULL, *image = NULL;
		long k, image_index = NONE;
		real x, y;

		for (k = 0; k < f->bitmap_count; k++)
		{
			struct h2_menu_file_bitmap const *b = &f->bitmaps[k];

			if (b->owner != H2_MENU_SCREEN_SIGNIN || !strstr(b->tag, "controller_signin") || h2_menu.bitmap_tags[k] == NONE)
				continue;
			/* (the file's own blocks, a quarter's each, in order; and the image wanted, any block's) */
			if (!b->unused && place++ == controller)
				at = b;
			if (image_index == NONE || (b->frame == want && image->frame != want))
				image = b, image_index = k;
		}
		if (!at || !image)
			continue;
		x = (real)at->x, y = (real)at->y;
		if (h2_menu_signin_own_layout())
		{
			real middle, top;

			h2_menu_signin_quarter(controller, &middle, &top);
			x = middle - 0.5f * (real)image->width;
			y = top;
		}
		h2_menu_draw_bitmap(frame, image, h2_menu.bitmap_tags[image_index], x, y,
			connected && !h2_menu_signin.joined[controller] ? 0.5f : 1.0f, seconds);
	}
}

/* (h2_menu_draw_screen) one of the sign-in's text blocks drawn: its words
for its controller now, or nothing */
static void h2_menu_signin_draw_text(struct h2_menu_frame const *frame, long text_index)
{
	struct h2_menu_file_screen const *screen = &h2_menu.file->screens[H2_MENU_SCREEN_SIGNIN];
	struct h2_menu_file_text shown = h2_menu.file->texts[text_index];
	short controller = NONE, kind = h2_menu_signin_text_kind(text_index, &controller);
	char const *id = NULL;
	char words[H2_MENU_WORDS];
	boolean connected, joined;
	long k;

	if (kind == NONE)
		return;
	connected = h2_menu_signin_connected(controller);
	joined = connected && h2_menu_signin.joined[controller];
	words[0] = 0;
	/* (the layout made here: the words under the quarter's picture - what
	it waits for on one line; a player's profile and gamertag, each under
	its heading - in the second quarter's fonts and colours) */
	if (h2_menu_signin_own_layout())
	{
		static const real tops[NUMBER_OF_H2_MENU_SIGNIN_TEXTS] = { -205.0f, -295.0f, -170.0f, -170.0f, -170.0f, -260.0f };
		static const real talls[NUMBER_OF_H2_MENU_SIGNIN_TEXTS] = { 50.0f, 50.0f, 60.0f, 60.0f, 35.0f, 35.0f };
		struct h2_menu_file_text const *like = h2_menu_signin_text_find(kind, 1);
		real middle, top;

		h2_menu_signin_quarter(controller, &middle, &top);
		if (like)
		{
			shown.font = like->font;
			shown.flags = like->flags;
			for (k = 0; k < 4; k++)
				shown.color[k] = like->color[k];
		}
		shown.bounds[0] = (short)(top + tops[kind]);
		shown.bounds[2] = (short)(top + tops[kind] - talls[kind]);
		shown.bounds[1] = (short)(middle - H2_MENU_SIGNIN_HALF_WIDTH);
		shown.bounds[3] = (short)(middle + H2_MENU_SIGNIN_HALF_WIDTH);
	}
	/* (the Xbox's file: its player's words a little lower, "Profile:" in
	its places drawn over the controller picture's foot) */
	else if (kind == _h2_menu_signin_profile || kind == _h2_menu_signin_gamertag ||
		kind == _h2_menu_signin_profile_heading || kind == _h2_menu_signin_gamertag_heading)
	{
		short lower = (short)H2_MENU_SIGNIN_XBOX_LOWER;

		shown.bounds[0] = (short)(shown.bounds[0] - lower);
		shown.bounds[2] = (short)(shown.bounds[2] - lower);
	}
	shown.color[0] = 1.0f;
	switch (kind)
	{
		case _h2_menu_signin_connect:
			id = !connected ? "insert_controller" : NULL;
			break;
		case _h2_menu_signin_join:
			id = connected && !joined ? "press_a_to_join" : NULL;
			break;
		case _h2_menu_signin_profile_heading:
			id = joined ? "profile_name_heading" : NULL;
			break;
		case _h2_menu_signin_gamertag_heading:
			id = joined ? "gamertag_heading" : NULL;
			break;
		case _h2_menu_signin_profile:
			if (joined && controller == 0)
				h2_menu_profile_name(words, sizeof(words));
			else if (joined)
				snprintf(words, sizeof(words), "Player %d", controller + 1);
			break;
		case _h2_menu_signin_gamertag:
		{
			char tag[64], handle[64];

			if (joined && controller == 0 && delta_social_own_tag(tag, (int)sizeof(tag), handle, (int)sizeof(handle)) && tag[0])
				snprintf(words, sizeof(words), "%s", tag);
			else if (joined)
				id = controller == 0 ? "not_signed_in" : "guest";
			break;
		}
	}
	for (k = 0; id && k < screen->item_count; k++)
	{
		if (!strcmp(screen->item_ids[k], id))
			snprintf(words, sizeof(words), "%s", screen->items[k]);
	}
	h2_menu_draw_text(frame, &shown, words, 0.0f, 0.0f, 1.0f);
}

/* the choice dialog's words' box (top, left, bottom, right; NULL none):
its screen's one text without words of its own. Halo 2's dialog puts its
title in the screen's first text widget - its header - and its message in
the third, the pane's own text block, the box (Kirk's Halo 2
decompilation, dialog_screens.cpp: find_child(6, 0) the title,
find_child(6, 2) the message). error_dialog_ok_cancel has that one block,
at the dialog's top (MCC's 140 -250 -80 240, the Xbox's 72 -122 -19 122),
so the title takes the box's first line and the message the rest, above
the choices */
static short const *h2_menu_confirm_message_box(void)
{
	struct h2_menu_file const *f = h2_menu.file;
	long k;

	for (k = 0; k < f->text_count; k++)
	{
		if (f->texts[k].owner == H2_MENU_SCREEN_CONFIRM && !f->texts[k].words[0] && !f->texts[k].description)
			return f->texts[k].bounds;
	}
	return NULL;
}

static void h2_menu_draw_screen(struct h2_menu_frame const *bars, short index, unsigned long now, real seconds)
{
	/* (a game shell screen whose top would reach into the frame's top bar
	- Select Level's sixteen items -: its bitmaps, texts and list moved down
	clear of it; the header and button key stay in the bars) */
	struct h2_menu_frame shifted = *bars;
	struct h2_menu_frame const *frame = &shifted;
	struct h2_menu_file const *f = h2_menu.file;
	struct h2_menu_file_screen const *screen = &f->screens[index];
	struct h2_menu_file_skin const *skin = screen->list_skin >= 0 ? &f->skins[screen->list_skin] : NULL;
	unsigned char skin_owner = (unsigned char)(H2_MENU_OWNER_SKIN | (screen->list_skin >= 0 ? screen->list_skin : 0));
	long count = screen->item_count, visible = screen->list_visible > 0 ? screen->list_visible : count, first = 0, i, k;
	long focus = h2_menu.focus[index];
	real height = skin && skin->item_height > 0 ? (real)skin->item_height : 50.0f;

	/* (the co-op sign-in: no list - its items are its quarters' words,
	h2_menu_signin_draw_text -; its header and button key in the default
	list skin's font, as the other screens') */
	if (index == H2_MENU_SCREEN_SIGNIN)
	{
		short fallback = f->screens[H2_MENU_SCREEN_CAMPAIGN_OPTIONS].list_skin;

		count = visible = 0;
		if (!skin && fallback >= 0 && fallback < f->skin_count)
		{
			skin = &f->skins[fallback];
			skin_owner = (unsigned char)(H2_MENU_OWNER_SKIN | fallback);
		}
	}
	/* (the menu's screens - not the main menu's and the attract screen's,
	drawn so by h2_menu_draw, nor a level's pause - as Halo 2 Vista lays
	the files' 640x480 screens on a widescreen one: four fifths of their
	size about the screen's centre, the game shell's bars across it at
	their own size (Vista captures: the map select's dialog
	half the width at 16:9, the lobby's as wide as its bars' header)) */
	if (index != H2_MENU_SCREEN_MAIN && index != H2_MENU_SCREEN_START && !h2_menu.pause && !h2_menu_xbox())
		shifted.scale *= H2_MENU_VISTA_MAIN_SCALE;
	/* (every screen but the main menu over the game shell's background:
	its frame's bars at the screen's top and bottom, as Halo 2 shows them -
	its frame and bands drawn at H2_MENU_BACKGROUND_SCALE) */
	if (h2_menu_shell_screen(index) && !h2_menu_motion_out && !(H2_MENU_DIALOG_SCREEN(index) && h2_menu_dialog_over_blur))
	{
		struct h2_menu_frame background = *bars;

		/* (the Xbox's: the files' size, as wide as the screen) */
		if (h2_menu_xbox())
			h2_menu_wide = h2_menu_xbox_wide();
		else
			background.scale *= H2_MENU_BACKGROUND_SCALE;
		/* (a full-screen dialog - the game and map select, as the Xbox's
		show them -: the frame's fill and the bands, its bars off the screen) */
		if (H2_MENU_DIALOG_SCREEN(index))
			background.scale *= 1.45f;
		h2_menu_draw_bitmaps(&background, H2_MENU_OWNER_BACKGROUND, TRUE, 0.0f, 0.0f, 1.0f, seconds);
		h2_menu_wide = 1.0f;
	}
	h2_menu_draw_bitmaps(frame, (unsigned char)index, TRUE, 0.0f, 0.0f, 1.0f, seconds);
	if (index == H2_MENU_SCREEN_SIGNIN && !h2_menu_motion_out)
		h2_menu_signin_draw_icons(frame, seconds);
	if (index == H2_MENU_SCREEN_LOBBY)
	{
		h2_menu_lobby_contents(bars, frame);
		return;
	}
	/* (the virtual keyboard's keys: each its image, the focused one's its
	other - or brighter -, and its words in its middle) */
	if (index == H2_MENU_SCREEN_KEYBOARD && !h2_menu_motion_out)
	{
		for (k = 0; k < f->key_count; k++)
		{
			struct h2_menu_file_key const *key = &f->keys[k];
			boolean focused = k == focus;
			struct h2_menu_file_text words;
			char label[sizeof(key->words)];
			/* (SHIFT and CAPS LOCK lit while on, as the Xbox's - their other image -) */
			boolean lit = h2_menu_keyboard.naming && ((h2_menu_keyboard.shifted && !strcmp(key->id, "shift")) ||
				(h2_menu_keyboard.capitals && !strcmp(key->id, "caps_lock")));

			if (h2_menu_keyboard_key_hidden(k))
				continue;
			h2_menu_target_units(frame, H2_MENU_TARGET_ITEM, k, (real)MIN(key->bounds[1], key->bounds[3]), (real)MAX(key->bounds[0], key->bounds[2]),
				(real)MAX(key->bounds[1], key->bounds[3]), (real)MIN(key->bounds[0], key->bounds[2]));

			if (key->bitmap >= 0 && key->bitmap < f->bitmap_count)
			{
				long tag = (focused || lit) && h2_menu.bitmap_other_tags[key->bitmap] != NONE ? h2_menu.bitmap_other_tags[key->bitmap] :
					h2_menu.bitmap_tags[key->bitmap];

				if (tag != NONE)
				{
					h2_menu_draw_bitmap(frame, &f->bitmaps[key->bitmap], tag, (real)f->bitmaps[key->bitmap].x,
						(real)f->bitmaps[key->bitmap].y, focused || lit ? 1.0f : 0.7f, seconds);
				}
			}
			memset(&words, 0, sizeof(words));
			words.font = (unsigned char)key->font;
			words.flags = 0;
			words.color[0] = 1.0f;
			words.color[1] = focused || lit ? 1.0f : 0.39f;
			words.color[2] = focused || lit ? 1.0f : 0.58f;
			words.color[3] = focused || lit ? 1.0f : 0.76f;
			words.bounds[0] = (short)(key->bounds[0] - 12);
			words.bounds[1] = key->bounds[1];
			words.bounds[2] = key->bounds[2];
			words.bounds[3] = key->bounds[3];
			/* (the letters' keys their capitals while SHIFT or CAPS LOCK says so,
			as the Xbox's keys change their texts) */
			snprintf(label, sizeof(label), "%s", key->words[0] ? key->words : key->id);
			if (h2_menu_keyboard.naming && h2_menu_keyboard.capitals != h2_menu_keyboard.shifted && h2_menu_key_character(key->id) &&
				label[0] >= 'a' && label[0] <= 'z' && !label[1])
			{
				label[0] = (char)(label[0] - 'a' + 'A');
			}
			h2_menu_draw_text(frame, &words, label, 0.0f, 0.0f, 1.0f);
		}
	}
	for (k = 0; k < f->text_count; k++)
	{
		struct h2_menu_file_text const *t = &f->texts[k];
		struct h2_menu_frame moved;
		struct h2_menu_frame const *frame = &moved;
		real kept = h2_menu_fade;

		if (t->owner != index)
			continue;
		/* (the postgame report's: its page's title and columns drawn by the
		report, h2_pcr_draw_xbox) */
		if (index == H2_MENU_SCREEN_PCR)
			continue;
		if (t->pane > 0 && t->pane - 1 != h2_menu_pane(index))
			continue;
		/* (a pane's callouts - Edit Profile's small print in its picture,
		flags bit 3 -: drawn tiny by the Xbox, not drawn here) */
		if (t->pane > 0 && (t->flags & 8))
			continue;
		/* (its animation) */
		h2_menu_fade *= h2_menu_motion(t->animation, 0, &shifted, &moved);
		if (index == H2_MENU_SCREEN_SIGNIN)
		{
			h2_menu_signin_draw_text(frame, k);
			h2_menu_fade = kept;
			continue;
		}
		/* (a chooser's texts: in their own places - see its bitmaps) */
		if (H2_MENU_CHOOSER_SCREEN(index))
			moved = shifted;
		if (t->description)
		{
			/* (a description's colour: its own, seen - Halo 2 fades it in) */
			struct h2_menu_file_text shown = *t;

			shown.color[0] = 1.0f;
			/* (the Xbox's Select Game: the game's name in capitals over its
			description, as the retail game shows it) */
			if (focus >= 0 && focus < count && h2_menu_xbox() && index == H2_MENU_SCREEN_GAME_SELECT)
			{
				char named[H2_MENU_WORDS + H2_MENU_DESCRIPTION + 2];
				long c;

				snprintf(named, sizeof(named), "%s\n%s", screen->items[focus], screen->descriptions[focus]);
				for (c = 0; named[c] && named[c] != '\n'; c++)
					named[c] = named[c] >= 'a' && named[c] <= 'z' ? (char)(named[c] - 32) : named[c];
				{
					struct h2_menu_file_font const *face = &f->fonts[shown.font < f->font_count ? shown.font : 0];

					shown.bounds[0] = (short)(shown.bounds[0] + face->ascent + face->descent);
				}
				h2_menu_draw_text(frame, &shown, named, 0.0f, 0.0f, 1.0f);
			}
			else if (focus >= 0 && focus < count && (index == H2_MENU_SCREEN_MAP_SELECT || index == H2_MENU_SCREEN_LEVELS) &&
				h2_menu_workshop_level(screen->item_ids[focus]))
			{
				/* (port: a Workshop row's description, its maker's words, a page at a time: h2_menu_description_page) */
				char const *page = h2_menu_description_page(&shown, screen->descriptions[focus]);

				h2_menu_draw_text(frame, &shown, page, 0.0f, 0.0f, 1.0f);
			}
			else if (focus >= 0 && focus < count)
			{
#ifdef HALO_CONSOLE_GAME_PICKER
				/* (a level the console's port refuses: its reason where the level's description is) */
				char why[160];

				if (h2_menu_console_refusal(index, screen->item_ids[focus], why, sizeof(why)))
					h2_menu_draw_text(frame, &shown, why, 0.0f, 0.0f, 1.0f);
				else
#endif
				h2_menu_draw_text(frame, &shown, screen->descriptions[focus], 0.0f, 0.0f, 1.0f);
			}
		}
		else if (!t->words[0] && (index == H2_MENU_SCREEN_KEYBOARD || index == H2_MENU_SCREEN_ERROR || index == H2_MENU_SCREEN_CONFIRM))
		{
			/* (the keyboard's: its first text the code typed - "ABCD-EFGH",
			its places to come "_" -, its second what to do; the error
			dialog's the error) */
			struct h2_menu_file_text shown = *t;
			char text[256];
			boolean first = TRUE;
			long j;

			for (j = 0; j < k; j++)
			{
				if (f->texts[j].owner == index && !f->texts[j].words[0])
					first = FALSE;
			}
			shown.color[0] = 1.0f;
			if (index == H2_MENU_SCREEN_ERROR)
				snprintf(text, sizeof(text), "%s", h2_menu_keyboard.error);
			else if (index == H2_MENU_SCREEN_CONFIRM)
			{
				snprintf(text, sizeof(text), "%s", h2_menu_confirm.message);
				/* (under the title, which takes the box's first line) */
				if (screen->header[0] && !h2_menu_shell_screen(index))
					shown.bounds[0] = (short)(shown.bounds[0] - H2_MENU_CONFIRM_TITLE_HEIGHT);
			}
			else if (first && h2_menu_keyboard.naming)
			{
				/* (the name, and its cursor at its place fading in and out, as the
				Xbox's - its fade (cos(t * 0.003) + 1) / 2 -; a selected name
				brighter, to be typed over) */
				struct h2_menu_file_font const *face = &f->fonts[shown.font < f->font_count ? shown.font : 0];
				real fade = (real)((cos((double)system_milliseconds() * 0.003) + 1.0) * 0.5);

				/* (its place: after the text's run to the cursor - the text drawn
				at the left, flags bit 0 -, else at its end, as before) */
				if (shown.flags & 1)
				{
					real at = h2_menu_text_width(face, h2_menu_keyboard.code, h2_menu_keyboard_cursor());

					h2_menu_draw_text(frame, &shown, "_", at, 0.0f, fade);
					snprintf(text, sizeof(text), "%s", h2_menu_keyboard.code);
				}
				else
					snprintf(text, sizeof(text), "%s_", h2_menu_keyboard.code);
				if (h2_menu_keyboard.selected)
					shown.color[1] = 1.0f, shown.color[2] = 0.86f, shown.color[3] = 0.35f;
			}
			else if (first)
			{
				long n = 0, c;

				for (c = 0; c < 8; c++)
				{
					if (c == 4)
						text[n++] = '-';
					text[n++] = h2_menu_keyboard.code[c] ? h2_menu_keyboard.code[c] : '_';
					text[n++] = ' ';
				}
				text[n] = 0;
			}
			else
				snprintf(text, sizeof(text), "%s", h2_menu_keyboard.hint[0] ? h2_menu_keyboard.hint :
					h2_menu_social.adding ? "Type their Delta handle, then DONE" :
					h2_menu_clans_keyboard_hint() ? h2_menu_clans_keyboard_hint() :
					h2_menu_keyboard.naming ? "Type your name, then DONE" : "Type the host's code, then DONE");
			h2_menu_draw_text(frame, &shown, text, 0.0f, 0.0f, 1.0f);
		}
		else if (!t->words[0] && index == H2_MENU_SCREEN_SP_PAUSE)
		{
			/* (the campaign's pause: its empty text the objectives shown so
			far, under MISSION OBJECTIVES - h2_script_text.c) */
			char objectives[1024];

			if (h2_script_text_objectives_list(objectives, sizeof(objectives)) > 0)
			{
				/* (an objective a paragraph, the
				screen's icon at its left - the files hold one, at the
				header's right -, its words indented past it, as the retail
				game shows them; one completed fainter) */
				struct h2_menu_file_text shown = *t;
				char *line = objectives;
				real top = (real)MAX(t->bounds[0], t->bounds[2]);
				long icon = NONE, b;

				for (b = 0; b < f->bitmap_count && icon == NONE; b++)
				{
					if (f->bitmaps[b].owner == index && strstr(f->bitmaps[b].tag, "live_icons") && h2_menu.bitmap_tags[b] != NONE)
						icon = b;
				}
				while (line && *line && top > (real)MIN(t->bounds[0], t->bounds[2]))
				{
					char *end = strchr(line, '\n');
					boolean done = !strncmp(line, "(Completed) ", 12);

					if (end)
						*end = 0;
					shown.bounds[t->bounds[0] > t->bounds[2] ? 0 : 2] = (short)top;
					shown.bounds[t->bounds[1] < t->bounds[3] ? 1 : 3] = (short)(MIN(t->bounds[1], t->bounds[3]) + (icon != NONE ? 60 : 0));
					h2_menu_text_end = top;
					h2_menu_draw_text(frame, &shown, done ? line + 12 : line, 0.0f, 0.0f, done ? 0.6f : 1.0f);
					if (icon != NONE)
					{
						h2_menu_draw_bitmap(frame, &f->bitmaps[icon], h2_menu.bitmap_tags[icon], (real)MIN(t->bounds[1], t->bounds[3]), top - 2.0f,
							h2_menu_fade * (done ? 0.6f : 1.0f), seconds);
					}
					top = h2_menu_text_end;
					line = end ? end + 1 : NULL;
				}
			}
		}
		else if (index == H2_MENU_SCREEN_SQUAD_BROWSER)
		{
			/* (AVAILABLE GAMES' card: its first text the focused game's map,
			its second its game type - "Unknown" for Create New Game) */
			struct h2_menu_file_text shown = *t;
			long j, nth = 0;

			for (j = 0; j < k; j++)
			{
				if (f->texts[j].owner == index)
					nth++;
			}
			shown.color[0] = 1.0f;
			if (h2_menu_squad_columns())
			{
				/* (Vista's: its first the map card's title, the focused game's
				lines under it; its second the help box; the screen's line
				saying no games are listed only while none are, under the rows
				there are; the column heads as they are) */
				long row = focus, game = row >= 0 && row < h2_menu_squad.rows && h2_menu_squad.games[row] != NONE;

				if (nth == 0 && game)
				{
					/* (Vista's map card: "<game type> on <map>", its lines under it) */
					struct h2_menu_file_text below = shown;
					char title[H2_MENU_WORDS * 2 + 8];

					snprintf(title, sizeof(title), "%s on %s", h2_menu_squad.type_words[row], h2_menu_squad_focused(1));
					h2_menu_draw_text(frame, &shown, title, 0.0f, 0.0f, 1.0f);
					below.bounds[0] = (short)(MAX(t->bounds[0], t->bounds[2]) - 50);
					below.bounds[2] = (short)(below.bounds[0] - 170);
					below.bounds[3] = (short)(MIN(t->bounds[1], t->bounds[3]) + 440);
					below.font = h2_menu_squad_small_font(t->font);
					h2_menu_draw_text(frame, &below, h2_menu_squad.details[row], 0.0f, 0.0f, 0.9f);
				}
				else if (nth == 1)
				{
					/* (the help box: Create New Game's own words, a row's own
					- FRIENDS' Delta line, why a game can't be joined -; Vista's
					column tips are not in MCC's files) */
					char const *id = row >= 0 && row < screen->item_count ? screen->item_ids[row] : "";

					h2_menu_draw_text(frame, &shown, !strcmp(id, "create_new_game") ? t->words :
						row >= 0 && row < screen->item_count ? screen->descriptions[row] : "", 0.0f, 0.0f, 1.0f);
				}
				else if (nth >= 2 && MAX(t->bounds[0], t->bounds[2]) <= screen->list_y)
				{
					if (!h2_menu_squad_game_rows())
						h2_menu_draw_text(frame, &shown, t->words, 0.0f, -(real)screen->item_count * height, 1.0f);
				}
				else if (nth >= 2)
					h2_menu_draw_text(frame, &shown, t->words, 0.0f, 0.0f, 1.0f);
			}
			else
				h2_menu_draw_text(frame, &shown, nth < 2 ? h2_menu_squad_focused((short)(nth + 1)) : t->words, 0.0f, 0.0f, 1.0f);
		}
		else if (index == H2_MENU_SCREEN_MAP_SELECT && t->words[0])
		{
			/* (the variant tab's word, DEFAULT - Halo 2's code fills and
			shows it: its alpha 1 here) */
			struct h2_menu_file_text shown = *t;

			shown.color[0] = 1.0f;
			h2_menu_draw_text(frame, &shown, t->words, 0.0f, 0.0f, 1.0f);
		}
		else if (index == H2_MENU_SCREEN_ABOUT && strstr(t->words, "%s"))
		{
			/* (ABOUT's "Product ID: %s": this build's version in its place) */
			char text[256];
			char const *at = strstr(t->words, "%s");

			snprintf(text, sizeof(text), "%.*s%s%s", (int)(at - t->words), t->words, HALO_VITA_VERSION_SHOWN, at + 2);
			h2_menu_draw_text(frame, t, text, 0.0f, 0.0f, 1.0f);
		}
		else if (index == H2_MENU_SCREEN_ABOUT)
		{
			/* (ABOUT's lines: their alpha Halo 2's code sets, 1 here) */
			struct h2_menu_file_text shown = *t;

			shown.color[0] = 1.0f;
			h2_menu_draw_text(frame, &shown, t->words, 0.0f, 0.0f, 1.0f);
		}
		else if ((h2_menu_xbox() && (H2_MENU_POPUP_SCREEN(index) || H2_MENU_CHOOSER_SCREEN(index) || t->pane > 0)) ||
			index == H2_MENU_SCREEN_APPEARANCE)
		{
			/* (the Xbox's popup: its subheader, whose alpha Halo 2's code sets;
			APPEARANCE's help text on either set - MCC's tag leaves it as
			unseen as the Xbox's does, so it never showed there) */
			struct h2_menu_file_text shown = *t;

			shown.color[0] = 1.0f;
			h2_menu_draw_text(frame, &shown, t->words, 0.0f, 0.0f, 1.0f);
		}
		else
			h2_menu_draw_text(frame, t, h2_menu_start_words(index, t->words), 0.0f, 0.0f, 1.0f);
		h2_menu_fade = kept;
	}
	/* (its header: the list's skin's font, above the list) */
	if (screen->header[0] && skin && !h2_menu_motion_out)
	{
		unsigned char header_owner = skin_owner;

		/* (a skin with no text - ABOUT's, a list Halo 2's code fills -:
		the first skin that has one, its font the header's) */
		for (k = 0; k < f->text_count && f->texts[k].owner != header_owner; k++)
			;
		if (k >= f->text_count)
		{
			for (k = 0; k < f->text_count && !(f->texts[k].owner & H2_MENU_OWNER_SKIN); k++)
				;
			if (k < f->text_count)
				header_owner = f->texts[k].owner;
		}
		for (k = 0; k < f->text_count; k++)
		{
			if (f->texts[k].owner == header_owner)
			{
				struct h2_menu_file_text header = f->texts[k];
				struct h2_menu_frame const *header_frame = h2_menu_shell_screen(index) ? bars : frame;

				header.flags = 1;
				header.color[0] = 1.0f;
				header.bounds[0] = (short)(screen->list_y + 120);
				header.bounds[2] = (short)(screen->list_y + 60);
				header.bounds[1] = (short)screen->list_x;
				header.bounds[3] = (short)(screen->list_x + 800);
				/* (over the background: in its frame's top bar, at the left) */
				if (h2_menu_shell_screen(index))
				{
					real left = h2_menu_bar_x(bars, TRUE);

					header.bounds[0] = (short)(h2_menu_bar_y(TRUE) + 24);
					header.bounds[2] = (short)(h2_menu_bar_y(TRUE) - 24);
					header.bounds[1] = (short)left;
					header.bounds[3] = (short)(left + 900);
					/* (a full-screen dialog's: inside its frame, at its top left) */
					if (H2_MENU_DIALOG_SCREEN(index))
					{
						header.bounds[0] = 392, header.bounds[2] = 352, header.bounds[1] = -500, header.bounds[3] = 300;
						header_frame = frame;
					}
				}
				/* (Halo 2's headers in its title face, Handel Gothic - the
				main menu's -, larger and bolder than the lists' Conduit: the
				shell's and the campaign options dialog's) */
				/* (the Xbox's popup: inside its dialog, at its top left) */
				if (h2_menu_xbox() && H2_MENU_POPUP_SCREEN(index))
					header.bounds[0] = 194, header.bounds[2] = 146, header.bounds[1] = -244, header.bounds[3] = 400;
				/* (the choice dialog over a game: its title at the top of its
				words' box, the message under it - h2_menu_confirm_message_box;
				over the main menu its title is in the shell's top bar, as
				every shell screen's) */
				if (index == H2_MENU_SCREEN_CONFIRM && !h2_menu_shell_screen(index))
				{
					short const *box = h2_menu_confirm_message_box();

					if (box)
					{
						header.bounds[0] = box[0];
						header.bounds[2] = (short)(box[0] - H2_MENU_CONFIRM_TITLE_HEIGHT);
						header.bounds[1] = box[1];
						header.bounds[3] = box[3];
					}
				}
				if (h2_menu_shell_screen(index) || index == H2_MENU_SCREEN_CAMPAIGN_OPTIONS ||
					(h2_menu_xbox() && (index == H2_MENU_SCREEN_SP_PAUSE || index == H2_MENU_SCREEN_MP_PAUSE || h2_menu.pause)))
				{
					short font;

					for (font = 0; font < f->font_count; font++)
					{
						if (!strncmp(f->fonts[font].name, "handel_gothic", 13))
						{
							header.font = (unsigned char)font;
							break;
						}
					}
					/* (the Xbox's headers: its smaller title face, 11) */
					for (font = 0; font < f->font_count && h2_menu_xbox(); font++)
					{
						if (!strcmp(f->fonts[font].name, "handel_gothic-11"))
						{
							header.font = (unsigned char)font;
							break;
						}
					}
				}
				/* (EDIT PLAYER: the profile's name after it, as Halo 2 shows it) */
				if (index == H2_MENU_SCREEN_PLAYER)
				{
					char named[H2_MENU_WORDS + 64], name[64];
					long c;

					h2_menu_profile_name(name, sizeof(name));
					snprintf(named, sizeof(named), "%s%s", screen->header, name);
					/* (the Xbox's: the whole header in capitals,
					"EDIT PROFILE: ALPACA" as the retail captures) */
					if (h2_menu_xbox())
					{
						for (c = 0; named[c]; c++)
							named[c] = named[c] >= 'a' && named[c] <= 'z' ? (char)(named[c] - 32) : named[c];
					}
					h2_menu_draw_text(header_frame, &header, named, 0.0f, 0.0f, 1.0f);
				}
				else if (h2_menu_xbox())
				{
					/* (the Xbox's headers: in capitals - APPEARANCE's string is not) */
					char capitals[H2_MENU_WORDS];
					long c;

					for (c = 0; c < H2_MENU_WORDS - 1 && screen->header[c]; c++)
						capitals[c] = screen->header[c] >= 'a' && screen->header[c] <= 'z' ? (char)(screen->header[c] - 32) : screen->header[c];
					capitals[c] = 0;
					h2_menu_draw_text(header_frame, &header, capitals, 0.0f, 0.0f, 1.0f);
				}
				else
					h2_menu_draw_text(header_frame, &header, screen->header, 0.0f, 0.0f, 1.0f);
				break;
			}
		}
	}
	/* (its button key - "A SELECT B BACK" - in the frame's bottom bar, at
	the right: the list's skin's font; the postgame report's its own words,
	h2_menu_buttons_shown) */
	char const *button_words = index == H2_MENU_SCREEN_PCR && h2_menu_buttons_shown ? h2_menu_buttons_shown : screen->buttons;

	if (button_words[0] && skin && !h2_menu_motion_out && (h2_menu_shell_screen(index) || index == H2_MENU_SCREEN_CAMPAIGN_OPTIONS ||
		index == H2_MENU_SCREEN_SP_PAUSE || index == H2_MENU_SCREEN_MP_PAUSE || h2_menu.pause))
	{
		for (k = 0; k < f->text_count; k++)
		{
			if (f->texts[k].owner == skin_owner)
			{
				struct h2_menu_file_text buttons = f->texts[k];
				real right = h2_menu_bar_x(bars, FALSE);

				buttons.flags = 2;
				buttons.color[0] = 1.0f;
				buttons.color[1] = buttons.color[2] = buttons.color[3] = 1.0f;
				buttons.bounds[0] = (short)(h2_menu_bar_y(FALSE) + 24);
				buttons.bounds[2] = (short)(h2_menu_bar_y(FALSE) - 24);
				buttons.bounds[1] = (short)(right - 900);
				buttons.bounds[3] = (short)right;
				/* (the campaign options dialog's: inside it, at its bottom
				right, as the Xbox shows it) */
				if (index == H2_MENU_SCREEN_CAMPAIGN_OPTIONS)
				{
					buttons.bounds[0] = -150, buttons.bounds[2] = -190, buttons.bounds[1] = -300, buttons.bounds[3] = 440;
					h2_menu_draw_text(frame, &buttons, button_words, 0.0f, 0.0f, 1.0f);
				}
				/* (the Xbox's pause: inside its dialog, at its
				bottom right - the retail game's capture: its right end 555
				pixels in, 331 down) */
				else if (index == H2_MENU_SCREEN_SP_PAUSE || index == H2_MENU_SCREEN_MP_PAUSE || h2_menu.pause)
				{
					buttons.bounds[0] = -158, buttons.bounds[2] = -206, buttons.bounds[1] = -400, buttons.bounds[3] = 470;
					/* (the multiplayer GAME MENU's dialog is the narrower, and
					the settings over either pause are its size) */
					if (index != H2_MENU_SCREEN_SP_PAUSE)
						buttons.bounds[3] = 250;
					h2_menu_draw_text(frame, &buttons, button_words, 0.0f, 0.0f, 1.0f);
				}
				/* (a full-screen dialog's: inside its frame, at its bottom right) */
				else if (H2_MENU_DIALOG_SCREEN(index))
				{
					buttons.bounds[0] = -345, buttons.bounds[2] = -385, buttons.bounds[1] = -400, buttons.bounds[3] = 500;
					h2_menu_draw_text(frame, &buttons, button_words, 0.0f, 0.0f, 1.0f);
				}
				/* (the Xbox's popup: inside its dialog, at its bottom right) */
				else if (h2_menu_xbox() && H2_MENU_POPUP_SCREEN(index))
				{
					buttons.bounds[0] = -160, buttons.bounds[2] = -208, buttons.bounds[1] = -600, buttons.bounds[3] = 220;
					h2_menu_draw_text(frame, &buttons, button_words, 0.0f, 0.0f, 1.0f);
				}
				else
					h2_menu_draw_text(bars, &buttons, button_words, 0.0f, 0.0f, 1.0f);
				h2_menu_button_key_targets(index == H2_MENU_SCREEN_CAMPAIGN_OPTIONS || H2_MENU_DIALOG_SCREEN(index) || !h2_menu_shell_screen(index) ? frame : bars, &buttons, button_words);
				break;
			}
		}
	}
	if (count > visible)
	{
		first = focus - visible + 1;
		first = first < 0 ? 0 : first > count - visible ? count - visible : first;
		count = visible;
	}
	/* (the list's animation, after its intro's delay: its items with it) */
	struct h2_menu_frame list_frame;
	real list_fade = h2_menu_fade, kept_fade = h2_menu_fade;

	list_fade *= h2_menu_motion(screen->list_animation, (unsigned long)MAX(0, screen->list_delay), frame, &list_frame);
	/* (APPEARANCE under one of its choosers: its list not drawn - the
	chooser's dialog is in its place) */
	if (index == H2_MENU_SCREEN_APPEARANCE && H2_MENU_CHOOSER_SCREEN(h2_menu_screen()))
		count = 0;
	for (i = 0; i < count && skin; i++)
	{
		long item = first + i;
		boolean focused = item == focus;
		real alpha = h2_menu_item_alpha(skin, focused, now);
		struct h2_menu_frame const *frame = &list_frame;

		/* (a row with nothing behind it: greyed) */
		if (h2_menu_item_unavailable(index, screen->item_ids[item]))
			alpha *= 0.4f;

		h2_menu_fade = list_fade;
		real x = (real)screen->list_x, y = (real)screen->list_y - (real)i * height;

		/* (the Xbox's: the focused item's step aside, its skin's focus
		animation's offset, over its period) */
		if (focused && h2_menu_xbox() && skin->animation_count > 0)
		{
			struct h2_menu_file_animation const *in = &skin->animations[0];
			real t = in->period > 0 ? (real)(now - h2_menu.focus_time) / (real)in->period : 1.0f;

			t = t > 1.0f ? 1.0f : t < 0.0f ? 0.0f : t;
			x += in->x[0] + (in->x[1] - in->x[0]) * t;
			y -= in->y[0] + (in->y[1] - in->y[0]) * t;
		}

		/* (for the mouse: as wide as its skin, a row's height from its top) */
		{
			real left = x, top = y, right = x + 600.0f, bottom = y - height;

			(void)h2_menu_owner_rect(skin_owner, x, y, &left, &top, &right, &bottom);
			/* (the screen on top alone: one under a dialog takes no pointer) */
			if (!h2_menu_motion_out && index == h2_menu_screen())
				h2_menu_target_units(frame, H2_MENU_TARGET_ITEM, item, left, top, right, top - height);
		}
		h2_menu_squad_row_drawn = index == H2_MENU_SCREEN_SQUAD_BROWSER && h2_menu_squad_columns() ? item : NONE;
		h2_menu_draw_bitmaps(frame, skin_owner, focused, x, y, alpha, seconds);
		h2_menu_squad_row_drawn = NONE;
		/* (CHOOSE COLOR: the row's colour, a swatch at its left) */
		if (index == H2_MENU_SCREEN_CHOOSE_COLOR)
		{
			h2_menu_swatch(frame, x + H2_MENU_CHOOSER_SWATCH_LEFT, y + H2_MENU_CHOOSER_SWATCH_TOP, H2_MENU_CHOOSER_SWATCH_WIDE,
				H2_MENU_CHOOSER_SWATCH_TALL, (short)item, h2_menu_fade * (focused ? 1.0f : 0.6f));
		}
		/* (its texts: the second - dark - under the first, its shadow; or,
		well to the right of the first - setting_lists' -, its value column:
		the setting's value, nothing when it has none) */
		{
			long first_text = NONE;

			for (k = 0; k < f->text_count && first_text == NONE; k++)
			{
				if (f->texts[k].owner == skin_owner)
					first_text = k;
			}
			for (k = f->text_count - 1; k >= 0; k--)
			{
				struct h2_menu_file_text const *t = &f->texts[k];

				if (t->owner != skin_owner)
					continue;
				/* (the game browser's: its columns - name, map, game type,
				players -, the skin's texts left to right) */
				if (index == H2_MENU_SCREEN_BROWSER)
				{
					long column = 0, j;
					char const *words;

					for (j = 0; j < k; j++)
					{
						if (f->texts[j].owner == skin_owner)
							column++;
					}
					if ((words = h2_menu_browser_column(item, column)) != NULL)
					{
						struct h2_menu_file_text shown = *t;

						shown.color[0] = 1.0f;
						h2_menu_draw_text(frame, &shown, words, x, y, alpha);
					}
					continue;
				}
				/* (AVAILABLE GAMES: a row's first text its name, its second -
				under it - its game's state; Vista's NETWORK GAME BROWSER - MCC's
				files -: its columns, the skin's texts in their order, Host | Game
				Name, Map, Gametype, Variant, Players, Status, and a row-wide
				one left empty) */
				if (index == H2_MENU_SCREEN_SQUAD_BROWSER && h2_menu_squad_columns())
				{
					struct h2_menu_file_text shown = *t;
					char const *words = NULL;
					long column = 0, j;

					for (j = 0; j < k; j++)
					{
						if (f->texts[j].owner == skin_owner)
							column++;
					}
					shown.color[0] = 1.0f;
					if (column == 0)
						words = screen->items[item];
					else if (item < h2_menu_squad.rows && h2_menu_squad.games[item] != NONE)
					{
						switch (column)
						{
						case 1: words = h2_menu_map_title(h2_menu_squad.maps[item], FALSE); break;
						case 2: words = h2_menu_squad.type_words[item]; break;
						case 3: words = h2_menu_squad.variants[item]; break;
						case 4: words = h2_menu_squad.players[item]; break;
						case 5: words = h2_menu_squad.states[item]; break;
						}
					}
					if (words)
						h2_menu_draw_text(frame, &shown, words, x, y, alpha);
					continue;
				}
				if (index == H2_MENU_SCREEN_SQUAD_BROWSER)
				{
					struct h2_menu_file_text shown = *t;

					shown.color[0] = 1.0f;
					if (k == first_text)
						h2_menu_draw_text(frame, &shown, screen->items[item], x, y, alpha);
					else if (item < h2_menu_squad.rows && h2_menu_squad.states[item][0])
						h2_menu_draw_text(frame, &shown, h2_menu_squad.states[item], x, y, alpha * 0.8f);
					continue;
				}
				if (k != first_text && first_text != NONE && (index == H2_MENU_SCREEN_APPEARANCE || MIN(t->bounds[1], t->bounds[3]) >
					MIN(f->texts[first_text].bounds[1], f->texts[first_text].bounds[3]) + 200))
				{
					char const *value = h2_menu_item_value(index, screen->item_ids[item]);

					if (value && index == H2_MENU_SCREEN_APPEARANCE)
					{
						int row = h2_menu_appearance_row(screen->item_ids[item]);

						h2_menu_draw_text(frame, t, value, x + (row >= H2_EMBLEM_ROW_PRIMARY && row <= H2_EMBLEM_ROW_EMBLEM_SECONDARY ?
							H2_MENU_APPEARANCE_VALUE_SHIFT : 0.0f), y, alpha);
					}
					else if (value)
						h2_menu_draw_text(frame, t, value, x, y, alpha);
				}
				else
					h2_menu_draw_text(frame, t, screen->items[item], x + (index == H2_MENU_SCREEN_CHOOSE_COLOR ?
						H2_MENU_CHOOSER_SWATCH_LEFT + H2_MENU_CHOOSER_SWATCH_WIDE - 8.0f : 0.0f), y, alpha);
				/* (port: a Workshop map's row, its small mark at the row's right) */
				if (k == first_text && (index == H2_MENU_SCREEN_MAP_SELECT || index == H2_MENU_SCREEN_LEVELS) &&
					h2_menu_workshop_level(screen->item_ids[item]))
				{
					h2_menu_workshop_mark(frame, t, screen->items[item], x, y, alpha);
				}
			}
		}
	}
	/* (the Xbox's title screen: the build's version at the
	lower right, where the retail game shows its own) */
	if (index == H2_MENU_SCREEN_START && h2_menu_xbox() && !h2_menu_motion_out)
	{
#ifdef HALO_VITA
		/* (the Vita's own product version, not the engine's) */
		const char *build_identity_shown(void);

		h2_menu_lobby_text(bars, h2_menu_font_named("conduit"), 2, -396, 200, -436, 560, 0.75f, 0.82f, 0.95f, build_identity_shown());
#else
		const char *build_identity_version(void);

		h2_menu_lobby_text(bars, h2_menu_font_named("conduit"), 2, -396, 200, -436, 560, 0.75f, 0.82f, 0.95f, build_identity_version());
#endif
	}
	if (index == H2_MENU_SCREEN_MAIN && h2_menu_motion_on && !h2_menu_motion_out)
		h2_menu_game_files_note(bars, now);
#ifdef HALO_CONSOLE_GAME_PICKER
	/* (the main menu has no description: CAMPAIGN's reason between the logo and the list - clear of the list's last
	row, OTHER GAMES, and of the version - while the bar is on it) */
	if (index == H2_MENU_SCREEN_MAIN && !h2_menu_motion_out && h2_menu.focus[index] >= 0 && h2_menu.focus[index] < screen->item_count)
	{
		char why[160];

		if (h2_menu_console_refusal(index, screen->item_ids[h2_menu.focus[index]], why, sizeof(why)))
			h2_menu_lobby_text(bars, h2_menu_font_named("conduit"), 0, -26, -310, -68, 310, 0.95f, 0.85f, 0.55f, why);
	}
#endif
	/* (APPEARANCE: the profile's emblem, whole, in the
	square at the upper left, its name beside it, and each colour row's
	colour at the row's right - where the Xbox shows them (public captures);
	its turning player model is drawn after the frame, h2_menu_model_render) */
	if (index == H2_MENU_SCREEN_APPEARANCE && !h2_menu_motion_out && h2_emblem_available())
	{
		struct h2_emblem emblem;
		struct bitmap_data *whole, *white = h2_hud_white_bitmap();
		char name[64];
		real emblem_top = H2_MENU_APPEARANCE_EMBLEM_TOP;

		h2_menu_fade = list_fade;
		h2_menu_appearance_shown(&emblem);
		/* (MCC's files: the square's top level with the name bar's, as the
		Xbox's are (its bar's top 332, the square's 335). MCC's tag moved
		the bar and the help text up 50 units or so, the square stayed, so
		the bar floated above it) */
		if (!h2_menu_xbox() && screen->player_skin >= 0 && screen->player_skin < f->skin_count)
		{
			real left, top, right, bottom;

			if (h2_menu_owner_rect((unsigned char)(H2_MENU_OWNER_SKIN | screen->player_skin), (real)screen->player_x,
				(real)screen->player_y, &left, &top, &right, &bottom))
			{
				emblem_top = top;
			}
		}
		if ((whole = h2_emblem_bitmap(&emblem, H2_EMBLEM_WHOLE)) != NULL)
		{
			/* (the whole emblem's texture keeps a border of nothing, a sixth of
			its middle's size: its middle shown, 128 by 128 pixels as the Xbox
			shows it) */
			real cut = 0.5f * (1.0f - H2_MENU_APPEARANCE_EMBLEM_TALL / H2_MENU_APPEARANCE_EMBLEM_SIZE) / 1.2f;

			h2_menu_quad(whole, frame->x + H2_MENU_APPEARANCE_EMBLEM_LEFT * frame->scale, frame->y - emblem_top * frame->scale,
				frame->x + (H2_MENU_APPEARANCE_EMBLEM_LEFT + H2_MENU_APPEARANCE_EMBLEM_SIZE) * frame->scale,
				frame->y - (emblem_top - H2_MENU_APPEARANCE_EMBLEM_TALL) * frame->scale, 1.0f / 12.0f, 1.0f / 12.0f + cut,
				11.0f / 12.0f, 11.0f / 12.0f - cut, h2_menu_color(h2_menu_fade, 1.0f, 1.0f, 1.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		}
		h2_menu_profile_name(name, sizeof(name));
		/* (the name bar - the screen's player skin's bar in the
		primary colour, the small emblem at its left, the profile's name in
		it, as the retail game shows it) */
		if (screen->player_skin >= 0 && screen->player_skin < f->skin_count)
		{
			unsigned char owner = (unsigned char)(H2_MENU_OWNER_SKIN | screen->player_skin);
			real x = (real)screen->player_x, y = (real)screen->player_y, left = x, top = y, right = x, bottom = y;
			long t;

			h2_menu_row_fill(frame, owner, x, y, h2_emblem_color_rgb((short)emblem.colors[0]));
			h2_menu_tint_set(h2_emblem_color_rgb((short)emblem.colors[0]));
			h2_menu_draw_bitmaps(frame, owner, TRUE, x, y, 1.0f, seconds);
			h2_menu_tint_clear();
			if (h2_menu_owner_rect(owner, x, y, &left, &top, &right, &bottom) && whole)
			{
				real size = top - bottom;

				h2_menu_quad(whole, frame->x + (left - size - 8.0f) * frame->scale, frame->y - top * frame->scale,
					frame->x + (left - 8.0f) * frame->scale, frame->y - bottom * frame->scale, 1.0f / 12.0f, 1.0f / 12.0f, 11.0f / 12.0f,
					11.0f / 12.0f, h2_menu_color(h2_menu_fade, 1.0f, 1.0f, 1.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
			for (t = 0; t < f->text_count; t++)
			{
				struct h2_menu_file_text shown = f->texts[t];

				if (shown.owner != owner)
					continue;
				shown.color[0] = shown.color[1] = shown.color[2] = shown.color[3] = 1.0f;
				h2_menu_draw_text(frame, &shown, name, x, y, 1.0f);
				break;
			}
		}
		else
		h2_menu_lobby_text(frame, h2_menu_font_named("conduit"), 1, (short)H2_MENU_APPEARANCE_EMBLEM_TOP,
			(short)(H2_MENU_APPEARANCE_EMBLEM_LEFT + H2_MENU_APPEARANCE_EMBLEM_SIZE + 50), (short)(H2_MENU_APPEARANCE_EMBLEM_TOP - 40),
			(short)(H2_MENU_APPEARANCE_EMBLEM_LEFT + H2_MENU_APPEARANCE_EMBLEM_SIZE + 500), 1.0f, 1.0f, 1.0f, name);
		for (i = 0; i < count; i++)
		{
			int row = h2_menu_appearance_row(screen->item_ids[first + i]);

			if (row >= H2_EMBLEM_ROW_PRIMARY && row <= H2_EMBLEM_ROW_EMBLEM_SECONDARY)
			{
				unsigned long rgb = h2_emblem_color_rgb((short)h2_emblem_panel_chosen(row));
				real left = (real)screen->list_x + H2_MENU_APPEARANCE_SWATCH_LEFT, top = (real)screen->list_y - (real)i * height + H2_MENU_APPEARANCE_SWATCH_TOP;

				/* (no plain white texture at the menus - the HUD's is a
				level's -: the middle texels of an emblem made all in the
				row's colour) */
				struct h2_emblem plain = emblem;
				struct bitmap_data *solid = white;
				real u0 = 0.0f, u1 = 1.0f;
				pixel32 tint = h2_menu_color(h2_menu_fade, (real)((rgb >> 16) & 0xFF) / 255.0f, (real)((rgb >> 8) & 0xFF) / 255.0f,
					(real)(rgb & 0xFF) / 255.0f);

				if (!solid)
				{
					plain.colors[0] = plain.colors[1] = plain.colors[2] = plain.colors[3] = (uint8_t)h2_emblem_panel_chosen(row);
					solid = h2_emblem_bitmap(&plain, H2_EMBLEM_WHOLE);
					u0 = 0.49f, u1 = 0.51f;
					tint = h2_menu_color(h2_menu_fade, 1.0f, 1.0f, 1.0f);
				}
				if (solid)
				h2_menu_quad(solid, frame->x + left * frame->scale, frame->y - top * frame->scale,
					frame->x + (left + H2_MENU_APPEARANCE_SWATCH_WIDE) * frame->scale, frame->y - (top - H2_MENU_APPEARANCE_SWATCH_TALL) * frame->scale,
					u0, u0, u1, u1, tint, H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
		}
		h2_menu_fade = kept_fade;
	}
	/* (its scroll arrows, the skin's: up while items are above the shown
	ones, down while items are below) */
	if (skin && screen->item_count > count)
	{
		int a;

		h2_menu_fade = list_fade;
		for (a = 0; a < 2; a++)
		{
			short b = skin->arrows[a];
			struct h2_menu_file_bitmap const *arrow = b >= 0 && b < f->bitmap_count ? &f->bitmaps[b] : NULL;
			boolean more = a == 0 ? first > 0 : first + count < screen->item_count;

			if (arrow && more && h2_menu.bitmap_tags[b] != NONE)
			{
				real tall = (real)arrow->height;

				h2_menu_draw_bitmap(&list_frame, arrow, h2_menu.bitmap_tags[b], (real)(screen->list_x + skin->arrow_offsets[a][0]),
					(real)(screen->list_y + skin->arrow_offsets[a][1]) + tall, 1.0f, seconds);
			}
		}
	}
	h2_menu_fade = kept_fade;
}

/* ---- sounds: the list's and the music, Halo 2's, from the main menu's
map's own sound tags (h2_sound.c gives them pool sounds on this level:
h2_menu_sound_names) */

static char const *const h2_menu_sounds[] =
{
	/* (the list's, kept stereo: Halo 2's own 44.1 kHz stereo, copied as it
	lies - made 22 kHz mono they lose their tops, forward1 nearly all of it,
	and play 6 dB under) */
	"S:ui\\cursor1",
	"S:ui\\forward1",
	"S:ui\\back1",
	/* (the UI globals' error sound (wigl 0xA0): a choice with nothing behind it) */
	"ui\\flag_fail",
	/* (stereo: the loop's permutations, 36 s to 2.5 min, are 0.9 to 3.7 MB of
	22 kHz stereo Xbox ADPCM, made chains of 256 KB links by h2_sound.c) */
	"S:ui\\main_menu_music\\menu_music\\loop",
	"S:ui\\main_menu_music\\menu_music\\in",
};

enum
{
	_h2_menu_sound_cursor = 0,
	_h2_menu_sound_forward,
	_h2_menu_sound_back,
	_h2_menu_sound_error,
	_h2_menu_sound_music,
	_h2_menu_sound_music_in,
};

static void h2_menu_sound(short which)
{
	long tag = h2_sound_vessel(h2_menu_sounds[which]);

	if (tag != NONE)
		scripted_sound_new(tag, NONE, 1.0f);
}

/* (ui_widget.c's ui_play_audio_feedback_sound) a screen of this engine's -
the server list, a profile prompt, the Guide's - played over a Halo 2
level: its cursor, forward, back and error are Halo 2's own list sounds,
as Halo 2 plays its user interface globals' sounds for every screen of its
own (ui_play_sound: move focus, choose, go back, error), never Halo 1's;
none where the level does not carry them (TRUE: nothing else to play) */
boolean h2_menu_feedback_sound(short audio_feedback)
{
	static short const which[] = { NONE, _h2_menu_sound_cursor, _h2_menu_sound_forward, _h2_menu_sound_back, _h2_menu_sound_error };
	boolean halo2_mode_active(void);
	boolean halo3_mode_active(void);

	if (!halo2_mode_active() || halo3_mode_active())
		return FALSE;
	if (audio_feedback > 0 && audio_feedback < (short)NUMBEROF(which))
		h2_menu_sound(which[audio_feedback]);
	return TRUE;
}

boolean sound_try_and_get(long sound_index);

/* whether a sound scripted_sound_new played is playing still (its impulse
sound there: a chain's links all of it) */
static boolean h2_menu_sound_playing(long tag)
{
	struct sound_definition const *definition;

	if (tag == NONE)
		return FALSE;
	definition = (struct sound_definition const *)tag_get(SOUND_DEFINITION_TAG, tag);
	return definition && definition->scripting_sound_index != NONE && sound_try_and_get(definition->scripting_sound_index);
}

/* the music: started again whenever it has ended (its WMA decoded by
h2_sound_codec.c's FFmpeg decoder) */
static void h2_menu_music_update(void)
{
	static unsigned long started;
	static boolean in_played;
	long in = h2_sound_vessel(h2_menu_sounds[_h2_menu_sound_music_in]);
	long loop = h2_sound_vessel(h2_menu_sounds[_h2_menu_sound_music]);

	/* (its intro first, once a level; then its loop, again as it ends) */
	if (started != h2_menu.start_time)
	{
		started = h2_menu.start_time;
		in_played = FALSE;
	}
	if (h2_menu.leaving)
		return;
	/* (the level's looping sound when it has one: the loop follows the in
	with no gap) */
	if (h2_sound_menu_music() != NONE)
	{
		/* (and again if something stopped it) */
		if (!in_played || looping_sound_definition_get(h2_sound_menu_music())->runtime_scripting_sound_index == NONE)
			scripted_looping_sound_start(h2_sound_menu_music(), NONE, 1.0f);
		in_played = TRUE;
		return;
	}
	if (!in_played)
	{
		in_played = TRUE;
		if (in != NONE)
		{
			scripted_sound_new(in, NONE, 1.0f);
			return;
		}
	}
	if (h2_menu_sound_playing(in))
		return;
	if (loop != NONE && !h2_menu_sound_playing(loop))
		scripted_sound_new(loop, NONE, 1.0f);
}

/* ---- the controller */

/* the stick pushed one way (sign: -1 left or down, 1 right or up; the
axis's value): past H2_MENU_STICK_PUSH, and held until it is back under
H2_MENU_STICK_LET_GO */
static boolean h2_menu_stick_toward(short input, short value, int sign)
{
	static boolean pushed[NUMBER_OF_H2_MENU_INPUTS];
	long along = sign * (long)value;

	pushed[input] = along > H2_MENU_STICK_PUSH || (pushed[input] && along > H2_MENU_STICK_LET_GO);
	return pushed[input];
}

static boolean h2_menu_input_down(short input)
{
	struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
	boolean down = FALSE;

	switch (input)
	{
		case _h2_menu_up:
			down = (pad && (h2_menu_stick_toward(input, pad->sticks[_gamepad_stick_left].y, 1) | (pad->buttons[_gamepad_binary_button_dpad_up] != 0))) ||
				input_key_is_down(_key_up_arrow);
			break;
		case _h2_menu_down:
			down = (pad && (h2_menu_stick_toward(input, pad->sticks[_gamepad_stick_left].y, -1) | (pad->buttons[_gamepad_binary_button_dpad_down] != 0))) ||
				input_key_is_down(_key_down_arrow);
			break;
		case _h2_menu_accept:
			down = (pad && (pad->buttons[_gamepad_analog_button_a] || (!h2_menu.pause && pad->buttons[_gamepad_binary_button_start]))) ||
				input_key_is_down(_key_return);
			break;
		case _h2_menu_back:
			/* (the pause: Start resumes as B does) */
			down = (pad && (pad->buttons[_gamepad_analog_button_b] || pad->buttons[_gamepad_binary_button_back] ||
				(h2_menu.pause && pad->buttons[_gamepad_binary_button_start]))) || input_key_is_down(_key_escape);
			break;
		case _h2_menu_left:
			down = (pad && (h2_menu_stick_toward(input, pad->sticks[_gamepad_stick_left].x, -1) | (pad->buttons[_gamepad_binary_button_dpad_left] != 0))) ||
				input_key_is_down(_key_left_arrow);
			break;
		case _h2_menu_right:
			down = (pad && (h2_menu_stick_toward(input, pad->sticks[_gamepad_stick_left].x, 1) | (pad->buttons[_gamepad_binary_button_dpad_right] != 0))) ||
				input_key_is_down(_key_right_arrow);
			break;
		case _h2_menu_x:
			down = pad && pad->buttons[_gamepad_analog_button_x];
			break;
		case _h2_menu_y:
			down = (pad && pad->buttons[_gamepad_analog_button_y]) || input_key_is_down(_key_y);
			break;
	}
	return down;
}

/* a join under way that isn't this menu's own search or lobby: the menu's
presses wait for it to land or fail */
int h2_menu_lobby_shown(void);

static boolean h2_menu_join_under_way(void)
{
	struct network_game_client *client = global_network_game_client_get();
	short state_data = 0;
	short state;

	/* (a game's lobby takes its own presses) */
	if (h2_menu_lobby_shown() || h2_menu.lobby)
		return FALSE;
	if (h2_menu.outside_join)
		return TRUE;
	if (!client || h2_menu_squad.searching)
		return FALSE;
	state = network_game_client_get_state(client, &state_data);
	return state >= 0 && state <= 2;
}

/* a press (its first frame down, then repeated while held: up and down) */
/* this engine's controls page (menu_controls.c, where the build has it) over
Halo 2's menus, on Halo 2's own controls: the keyboard and mouse's keys
([controls_halo2]) or the controller's (device 0 or 1, -1 the one used
last), the mouse's settings if asked. The rows of Halo 2's menus with no
screen of Halo 2's behind them open it; the menu under it takes no presses
while it is up. FALSE where there is no such page */
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_CONTROLS)
boolean menu_controls_open(int game, int device, boolean mouse_settings);
boolean menu_controls_up(void);

static boolean h2_menu_controls_page(int device, boolean mouse_settings)
{
	boolean opened = menu_controls_open(2, device, mouse_settings);

	platform_log("h2 menu: the controls page, Halo 2's %s (%s)", device == 0 ? "keyboard and mouse" : device == 1 ? "controller" :
		"controls", opened ? "opened" : "not available");
	return opened;
}

static boolean h2_menu_controls_page_up(void)
{
	return menu_controls_up();
}
#else
static boolean h2_menu_controls_page(int device, boolean mouse_settings)
{
	(void)device;
	(void)mouse_settings;
	return FALSE;
}

static boolean h2_menu_controls_page_up(void)
{
	return FALSE;
}
#endif

static boolean h2_menu_pressed(short input, unsigned long now)
{
	boolean down = h2_menu_input_down(input), pressed = FALSE;
	boolean invite_prompt_active(void);

	/* (a question over the menu - invite_prompt.c - takes the presses; a
	join under way holds them until it lands or fails; this engine's
	controls page over the menu - h2_menu_controls_page - takes them too) */
	if (invite_prompt_active() || h2_menu_join_under_way() || h2_menu_controls_page_up())
	{
		h2_menu.held[input] = down;
		return FALSE;
	}

	/* (the mouse's, as the pad's presses) */
	if (h2_menu_pointer.presses[input] > 0)
	{
		boolean fresh = (long)(now - h2_menu_pointer.pressed_at) < H2_MENU_POINTER_PRESS_MS;

		h2_menu_pointer.presses[input] = fresh ? (short)(h2_menu_pointer.presses[input] - 1) : 0;
		if (fresh)
		{
			h2_menu.held[input] = down;
			return TRUE;
		}
	}
	if (down && !h2_menu.held[input])
	{
		pressed = TRUE;
		h2_menu.next_repeat[input] = now + H2_MENU_REPEAT_FIRST_MS;
	}
	else if (down && (input == _h2_menu_up || input == _h2_menu_down || input == _h2_menu_left || input == _h2_menu_right) &&
		(long)(now - h2_menu.next_repeat[input]) >= 0)
	{
		pressed = TRUE;
		h2_menu.next_repeat[input] = now + H2_MENU_REPEAT_MS;
	}
	h2_menu.held[input] = down;
	return pressed;
}

/* a screen opened over the one open (TRUE), or the one open closed */
/* ---- the settings layer (port_config.h): what the settings screens set */

int config_boolean(const char *name);
double config_real(const char *name);
int config_write_boolean(const char *name, int value);
int config_write_string(const char *name, const char *value);
int config_write(const char *name, const char *value);
const char *config_string(const char *name);
int config_set_override(const char *name, const char *text);
extern volatile unsigned long halo_settings_generation;
/* (network_test.c: a local or system link game hosted from this engine's
main menu, as debug.network_test's "local:" and "host:" do) */
void network_test_request(char const *map, char const *variant, int local);

/* the first player's profile, whose controller settings the CONTROLLER
screens show and change: the active one, or the first there is, or with none
saved the one in play; its index (NONE: none saved) */
static long h2_menu_profile_get(struct player_profile *profile)
{
	long index = player_ui_get_active_player_profile_index(0);

	if (index == NONE)
	{
		long indices[16];
		short count = 0;

		player_profiles_enumerate_available_to_local_player_index(0, &count, indices, FALSE);
		index = count > 0 ? indices[0] : NONE;
	}
	if (index == NONE || !player_profile_get(index, profile))
	{
		index = NONE;
		player_ui_get_active_player_profile(0, profile);
	}
	return index;
}

/* the item of a choice screen the current setting is (its focus as it opens) */
/* the mouse's settings as Look Sensitivity's and Look Inversion's choices:
the level (1 to 10, Halo 2's 3 this engine's 1.0, a level a third) its
sensitivity is nearest, and Inverted or Normal */
static long h2_menu_mouse_current(short screen)
{
	if (screen == H2_MENU_SCREEN_LOOK_SENSITIVITY)
	{
		long level = (long)floor(config_real("input.mouse_sensitivity") * 3.0 + 0.5);

		return level < 1 ? 0 : level > 10 ? 9 : level - 1;
	}
	return config_boolean("input.invert_mouse") ? 0 : 1;
}

/* Look Sensitivity and Look Inversion for the mouse or for the controller:
their headers say which (the files' own back for the controller) */
static void h2_menu_mouse_choice_set(boolean mouse)
{
	static char const *const mouse_headers[2] = { N_("MOUSE SENSITIVITY"), N_("MOUSE INVERSION") };
	static short const screens[2] = { H2_MENU_SCREEN_LOOK_SENSITIVITY, H2_MENU_SCREEN_INVERT_LOOK };
	static char own[2][H2_MENU_WORDS];
	long k;

	h2_menu_mouse_choice = mouse;
	for (k = 0; k < 2; k++)
	{
		struct h2_menu_file_screen *screen = &h2_menu.file->screens[screens[k]];
		char const *words = h2_menu_words(mouse_headers[k]);

		/* (the files' header kept while the mouse's is shown) */
		if (strcmp(screen->header, words))
			snprintf(own[k], sizeof(own[k]), "%s", screen->header);
		if (own[k][0])
			snprintf(screen->header, sizeof(screen->header), "%s", mouse ? words : own[k]);
	}
}

/* the mouse's choice made: written to config.toml only when it is another
than the one shown (a sensitivity between two levels is kept until then) */
static void h2_menu_mouse_choose(short screen, long item)
{
	int config_write(char const *name, char const *value);
	char value[32];

	if (item == h2_menu_mouse_current(screen))
		return;
	if (screen == H2_MENU_SCREEN_LOOK_SENSITIVITY)
	{
		/* (a level a third of this engine's, on its own settings' steps of 0.05) */
		snprintf(value, sizeof(value), "%.2f", floor((double)(item + 1) / 3.0 * 20.0 + 0.5) / 20.0);
		platform_log("h2 menu: input.mouse_sensitivity = %s (%s)", value,
			config_write("input.mouse_sensitivity", value) ? "written" : "not written");
	}
	else
	{
		platform_log("h2 menu: input.invert_mouse = %s (%s)", item == 0 ? "true" : "false",
			config_write_boolean("input.invert_mouse", item == 0) ? "written" : "not written");
	}
	__atomic_add_fetch(&halo_settings_generation, 1, __ATOMIC_RELEASE);
}

static long h2_menu_current_choice(short screen)
{
	if (H2_MENU_CHOOSER_SCREEN(screen) && h2_menu_chooser.row >= 0)
		return h2_emblem_panel_chosen(h2_menu_chooser.row);
	if (h2_menu_mouse_choice && (screen == H2_MENU_SCREEN_LOOK_SENSITIVITY || screen == H2_MENU_SCREEN_INVERT_LOOK))
		return h2_menu_mouse_current(screen);
	switch (screen)
	{
		case H2_MENU_SCREEN_LOOK_SENSITIVITY:
		{
			/* (the controller's own, the profile's 1 to 10: the mouse's
			sensitivity is input.mouse_sensitivity, not this screen's) */
			struct player_profile profile;
			long step;

			h2_menu_profile_get(&profile);
			step = profile.controller_settings.look_sensitivity;
			return step < 1 ? 0 : step > 10 ? 9 : step - 1;
		}
		case H2_MENU_SCREEN_INVERT_LOOK:
		{
			struct player_profile profile;

			h2_menu_profile_get(&profile);
			return profile.controller_settings.invert_look ? 0 : 1;
		}
		case H2_MENU_SCREEN_SUBTITLES:
		{
			char const *setting = config_string("game.h2_subtitles");

			return setting && (!strcmp(setting, "on") || !strcmp(setting, "true")) ? 1 :
				setting && (!strcmp(setting, "off") || !strcmp(setting, "false")) ? 2 : 0;
		}
		case H2_MENU_SCREEN_DISPLAY_MODE:
			return config_boolean("display.fullscreen") ? 0 : 1;
		case H2_MENU_SCREEN_VOLUME:
		{
			long step = (long)floor(config_real("audio.volume") * 10.0 + 0.5);

			return step < 0 ? 0 : step > 10 ? 10 : step;
		}
		case H2_MENU_SCREEN_DIFFICULTY:
			return h2_menu.difficulty;
		case H2_MENU_SCREEN_LEVELS:
			/* (the level select opens on the next level to play: with every level listed (see
			h2_menu_levels_open) the next unwon one's row, not the list's last) */
			{
				long next = h2_progress_unlocked() - 1, row;
				struct h2_menu_file_screen const *levels = &h2_menu.file->screens[H2_MENU_SCREEN_LEVELS];

				long best = NONE, at = NONE;

				/* (the next level's row, else the last row of a level before it - a map not in
				the folder has no row) */
				for (row = 0; row < levels->item_count; row++)
				{
					long index = h2_menu_workshop_level(levels->item_ids[row]) ? NONE : h2_campaign_level_index(levels->item_ids[row]);

					if (index != NONE && index <= next && index > best)
						best = index, at = row;
				}
				row = at != NONE ? at : levels->item_count - 1;
				platform_log("h2 menu: the level select's focus row %ld (%s; the next to play %ld)", row,
					row >= 0 ? levels->item_ids[row] : "-", next);
				return row;
			}
		case H2_MENU_SCREEN_VIBRATION:
		case H2_MENU_SCREEN_THUMBSTICKS:
		case H2_MENU_SCREEN_BUTTONS:
		{
			struct player_profile profile;

			player_ui_get_active_player_profile(0, &profile);
			if (screen == H2_MENU_SCREEN_VIBRATION)
				return profile.controller_settings.vibration_disabled ? 1 : 0;
			if (screen == H2_MENU_SCREEN_THUMBSTICKS)
				return MIN(3, profile.controller_settings.joystick_preset);
			/* (Halo 2's own layout, not Halo's profile's: controller_layout.c;
			its row by the preset's name among the screen's ids) */
			{
				struct h2_menu_file_screen const *buttons = &h2_menu.file->screens[H2_MENU_SCREEN_BUTTONS];
				int preset = controller_layout_game_preset_chosen(2);
				long row;

				for (row = 0; row < buttons->item_count; row++)
				{
					if (controller_layout_game_preset_named(2, buttons->item_ids[row]) == preset)
						return row;
				}
				return MIN(4, preset);
			}
		}
		case H2_MENU_SCREEN_AUTO_CENTER:
		{
			struct player_profile profile;

			player_ui_get_active_player_profile(0, &profile);
			return profile.controller_settings.autocenter ? 0 : 1;
		}
		case H2_MENU_SCREEN_BRIGHTNESS:
		{
			/* (Halo 2's 1 to 10; this engine's 0 to 10, 5 the picture as drawn) */
			long value = config_integer("display.brightness");

			return value < 1 ? 0 : value > 10 ? 9 : value - 1;
		}
		case H2_MENU_SCREEN_HUD_SIZE:
		{
			/* (Large, Medium, Small: 1.2, 1 - Halo 2's own -, 0.8) */
			real scale = (real)config_real("display.hud_scale");

			return scale > 1.1f ? 0 : scale < 0.9f ? 2 : 1;
		}
		/* (the restore dialogs: Use current settings first, the safe one) */
		case H2_MENU_SCREEN_RESTORE_CONTROLLER:
		case H2_MENU_SCREEN_RESTORE_VIDEO:
		case H2_MENU_SCREEN_RESTORE_AUDIO:
			return 1;
	}
	return 0;
}

/* a setting changed for this run (config_set_override: no writer of reals
in the settings layer) and its readers told */
static void h2_menu_set(char const *name, char const *value)
{
	if (config_set_override(name, value))
	{
		__atomic_add_fetch(&halo_settings_generation, 1, __ATOMIC_RELEASE);
		platform_log("h2 menu: %s = %s (this run)", name, value);
	}
}

/* the first player's profile's controller settings changed and saved, as
this engine's controller settings screen saves them: the active profile
(or the first there is, made active) */
static void h2_menu_profile_set(short look_sensitivity, short invert_look);

/* (the same, for the rest of the controller settings: -1 unchanged) */
static struct
{
	short vibration_disabled, joystick_preset, button_preset;
	short autocenter;
} h2_menu_profile_more = { -1, -1, -1, -1 };

/* Halo 2's button layout chosen on BUTTONS: in force for every player, and
kept (controls_halo2.button_layout, by its name) */
static void h2_menu_button_layout(int preset)
{
	char const *title;

	controller_layout_set_game_preset(2, preset);
	title = controller_layout_game_preset_title(2, controller_layout_game_preset_chosen(2));
	halo2_mode_controls_changed();
	platform_log("h2 menu: Halo 2's button layout %s (%s)", title,
		config_write("controls_halo2.button_layout", title) ? "saved" : "not saved");
}

static void h2_menu_profile_set(short look_sensitivity, short invert_look)
{
	struct player_profile profile;
	/* (no profile saved yet: the one in play changed, this run) */
	long index = h2_menu_profile_get(&profile);

	if (look_sensitivity > 0)
		profile.controller_settings.look_sensitivity = (byte)look_sensitivity;
	if (invert_look >= 0)
		profile.controller_settings.invert_look = invert_look != 0;
	if (h2_menu_profile_more.vibration_disabled >= 0)
		profile.controller_settings.vibration_disabled = h2_menu_profile_more.vibration_disabled != 0;
	if (h2_menu_profile_more.joystick_preset >= 0)
		profile.controller_settings.joystick_preset = (byte)h2_menu_profile_more.joystick_preset;
	if (h2_menu_profile_more.button_preset >= 0)
		profile.controller_settings.button_preset = (byte)h2_menu_profile_more.button_preset;
	if (h2_menu_profile_more.autocenter >= 0)
		profile.controller_settings.autocenter = h2_menu_profile_more.autocenter != 0;
	h2_menu_profile_more.autocenter = -1;
	h2_menu_profile_more.vibration_disabled = h2_menu_profile_more.joystick_preset = h2_menu_profile_more.button_preset = -1;
	if (index != NONE)
		player_profile_save(index, &profile);
	player_ui_set_active_player_profile(0, index, &profile);
	platform_log("h2 menu: profile %ld: look sensitivity %d, invert look %d, vibration %s, thumbsticks %d, buttons %d (%s)", index,
		profile.controller_settings.look_sensitivity, profile.controller_settings.invert_look,
		profile.controller_settings.vibration_disabled ? "off" : "on", profile.controller_settings.joystick_preset,
		profile.controller_settings.button_preset, index != NONE ? "saved" : "no profile saved: this run");
}

/* ---- the campaign's screens, as Halo 2's lists make them
(c_campaign_options_list, c_campaign_level_handles_list)

CAMPAIGN OPTIONS: Resume - only when the profile has a saved game - then, for
a profile, Select Level (restart_solo_campaign) and Cooperative; with no
profile, New Campaign (solo) and Cooperative. The level select lists the
levels up to the first one not yet won (its last item the next to play). The
file keeps all of them: this keeps each screen's items as they were made
(h2_menu_master) and shows those that apply. */
static struct h2_menu_file_screen h2_menu_master[2];

/* how many of the campaign's levels the level select lists: every one. The Xbox
lists those won and the next (h2_progress_unlocked) - a new profile saw The Heretic alone, the list could not move,
and The Heretic (a cutscene) seemed to be all there was. As MCC's PC Halo 2 does, every level can be chosen
(inferred: from a playtest report). HALO_H2_ALL_LEVELS=0: the Xbox's rule */
/* how many play a Cooperative campaign on this machine: one for each
controller connected, up to four. The Xbox's co-op was two players; two
stay the least (one controller: the second player's view waits for one),
so two controllers play as they always did. HALO_H2_COOP_PLAYERS (2 to 4):
that many, whatever is connected (tests) */
static short h2_menu_coop_players(void)
{
	char const *setting = getenv("HALO_H2_COOP_PLAYERS");
	short count = 0;
	short controller;

	if (setting && setting[0] >= '2' && setting[0] <= '4' && !setting[1])
		return (short)(setting[0] - '0');
	for (controller = 0; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		if (input_has_gamepad(controller))
			count++;
	}
	return count < 2 ? 2 : count;
}

static long h2_menu_levels_open(void)
{
	static int all = -1;
	int h2_bugfix1_switch(char const *name);

	if (all < 0)
		all = h2_bugfix1_switch("ALL_LEVELS");
	return all ? h2_campaign_level_count() : h2_progress_unlocked();
}

static boolean h2_menu_social_fill(struct h2_menu_file_screen *shown);
static void h2_menu_social_friend_rows(struct h2_menu_file_screen *shown, long *count);
/* (h2_menu_messages.inc's, included after the friends list's dialogs) */
static boolean h2_menu_messages_fill(struct h2_menu_file_screen *shown);
static boolean h2_menu_messages_choose(char const *id);
static boolean h2_menu_messages_act_done(int act, int answer, char const *link, char const *line);
static boolean h2_menu_messages_back(short screen, unsigned long now);
static void h2_menu_messages_open(void);
static void h2_menu_messages_live_update(struct h2_menu_file_screen *screen);
/* (h2_menu_clans.inc's, included after the messages) */
static boolean h2_menu_clans_fill(struct h2_menu_file_screen *shown);
static boolean h2_menu_clans_choose(char const *id);
static boolean h2_menu_clans_back(short screen, unsigned long now);
static void h2_menu_clans_open(void);
static void h2_menu_clans_live_update(struct h2_menu_file_screen *screen);
static void h2_menu_clans_update(void);
static long h2_menu_clans_keyboard_most(void);
static boolean h2_menu_clans_keyboard_done(void);
static void h2_menu_keyboard_typing(boolean typing);

/* (port) whether a row's id is an MCC Workshop level's, <file>@<item id>
(h2_menu_make.c's rows after the stock ones): a map select's level, a level
select's scenario path ending in one */
static boolean h2_menu_workshop_level(char const *id)
{
	char const *last = id ? strrchr(id, '\\') : NULL, *at;

	last = last ? last + 1 : id;
	if (!last || !(at = strrchr(last, '@')) || at == last || !at[1])
		return FALSE;
	for (at++; *at; at++)
	{
		if (*at < '0' || *at > '9')
			return FALSE;
	}
	return TRUE;
}

/* (port) the Workshop rows' pictures (h2_menu_make.c's "h2\\menu\\workshop
<level>") bound to their rows as the screen now lists them: the level
select drops the locked stock levels before them. A picture whose row isn't
shown is never drawn */
static void h2_menu_workshop_pictures_bound(short screen, struct h2_menu_file_screen const *shown)
{
	static char const prefix[] = "h2\\menu\\workshop ";
	long k, row;

	for (k = 0; k < h2_menu.file->bitmap_count; k++)
	{
		struct h2_menu_file_bitmap *bitmap = &h2_menu.file->bitmaps[k];
		char const *level = bitmap->tag + sizeof(prefix) - 1;

		if (bitmap->owner != screen || strncmp(bitmap->tag, prefix, sizeof(prefix) - 1))
			continue;
		for (row = 0; row < shown->item_count; row++)
		{
			char const *last = strrchr(shown->item_ids[row], '\\');

			if (!strcmp(last ? last + 1 : shown->item_ids[row], level))
				break;
		}
		bitmap->unused = (short)(row < shown->item_count ? row + 1 : H2_MENU_MAXIMUM_ITEMS + 1);
	}
}

static void h2_menu_campaign_refresh(short screen)
{
	struct h2_menu_file_screen *shown = &h2_menu.file->screens[screen], *master;
	char path[256], directory[256];
	short difficulty;
	long k, count = 0;
	boolean profile;

	if (screen != H2_MENU_SCREEN_CAMPAIGN_OPTIONS && screen != H2_MENU_SCREEN_LEVELS)
		return;
	if (!h2_menu_campaign_master_valid)
	{
		h2_menu_master[0] = h2_menu.file->screens[H2_MENU_SCREEN_CAMPAIGN_OPTIONS];
		h2_menu_master[1] = h2_menu.file->screens[H2_MENU_SCREEN_LEVELS];
		h2_menu_campaign_master_valid = TRUE;
	}
	master = &h2_menu_master[screen == H2_MENU_SCREEN_LEVELS];
	/* (no profile chosen - the game hub's way in -: the current or a new
	one taken, menu_functions.c, so the campaign's progress and save stick) */
	if (!game_state_port_profile_directory(directory) && !getenv("HALO_H2_NO_DEFAULT_PROFILE"))
	{
		boolean menus_campaign_profile_ensure(void);

		platform_log("h2 menu: no profile chosen: %s", menus_campaign_profile_ensure() ? "the current or a new one taken" :
			"none could be taken (progress kept for this run)");
	}
	profile = game_state_port_profile_directory(directory);
	if (screen == H2_MENU_SCREEN_LEVELS)
	{
		long unlocked = h2_menu_levels_open();

		*shown = *master;
		/* (the items are in the campaign's order: a prefix; a level whose map is
		not in the folder has no item. Then the Workshop's campaigns, after the
		stock levels (h2_menu_make.c): each unlocked, its levels its item's) */
		for (k = 0; k < shown->item_count && !h2_menu_workshop_level(shown->item_ids[k]) &&
			h2_campaign_level_index(shown->item_ids[k]) < unlocked; k++)
			;
		{
			long locked = k, workshop = k;

			for (; k < master->item_count; k++)
			{
				if (!h2_menu_workshop_level(master->item_ids[k]))
					continue;
				if (workshop != k)
				{
					memcpy(shown->items[workshop], master->items[k], sizeof(shown->items[0]));
					memcpy(shown->item_ids[workshop], master->item_ids[k], sizeof(shown->item_ids[0]));
					memcpy(shown->descriptions[workshop], master->descriptions[k], sizeof(shown->descriptions[0]));
				}
				workshop++;
			}
			shown->item_count = workshop;
			h2_menu_workshop_pictures_bound(H2_MENU_SCREEN_LEVELS, shown);
			platform_log("h2 menu: the level select lists %ld of %ld levels and %ld Workshop campaigns", locked,
				(long)master->item_count - (workshop - locked), workshop - locked);
		}
		return;
	}
	*shown = *master;
	shown->item_count = 0;
	/* (MEDIA's and EXTRAS' dialogs: CAMPAIGN OPTIONS' look, their own
	header and items) */
	/* (Xbox Live's FRIENDS: a row a friend - their Delta Tag, what they're
	doing below it -, or one row saying why there are none) */
	if (h2_menu_dialog == _h2_menu_dialog_party)
	{
		h2_party_fill(shown);
		return;
	}
	if (h2_menu_dialog == _h2_menu_dialog_match)
	{
		h2_match_fill(shown);
		return;
	}
	if (h2_menu_dialog == _h2_menu_dialog_voice)
	{
		h2_voice_fill(shown);
		return;
	}
	if (h2_menu_social_fill(shown))
		return;
	if (h2_menu_dialog == _h2_menu_dialog_friends)
	{
		struct delta_social_friend friends[ARK_MENU_FRIENDS_MOST];
		struct ark_menu_live live;
		int found = ark_halo2_menu_friends(friends, ARK_MENU_FRIENDS_MOST);

		snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_words("FRIENDS"));
		/* (the player first: their name, and Delta's line for them -
		signed in or not, friends on, the playlist - beside it) */
		ark_halo2_menu_live(player_models_first_profile(), &live);
		snprintf(shown->items[count], sizeof(shown->items[0]), "%s", live.player.name);
		snprintf(shown->item_ids[count], sizeof(shown->item_ids[0]), "%s", "you");
		ark_halo2_menu_live_line(&live, shown->descriptions[count], sizeof(shown->descriptions[0]));
		count++;
		/* (the squad: the Delta party - h2_party.c) */
		h2_party_friends_row(shown->items[count], (int)sizeof(shown->items[0]), shown->descriptions[count],
			(int)sizeof(shown->descriptions[0]));
		snprintf(shown->item_ids[count], sizeof(shown->item_ids[0]), "%s", "party");
		count++;
		/* (Add Friend, Recent Players, then everyone - invites, requests,
		friends - with the game's own flags) */
		h2_menu_social_friend_rows(shown, &count);
		shown->item_count = count;
		if (found != h2_menu_friends_said)
		{
			h2_menu_friends_said = found;
			platform_log("h2 menu: friends: %d (%s)", found, found >= 0 ? "Delta" : delta_service_result_text(found));
		}
		return;
	}
	if (h2_menu_dialog != _h2_menu_dialog_campaign)
	{
		snprintf(shown->header, sizeof(shown->header), "%s",
			h2_menu_words(h2_menu_dialog == _h2_menu_dialog_media ? "MEDIA" : "EXTRAS"));
		for (k = 0; k < (long)NUMBEROF(h2_menu_dialog_items) && count < H2_MENU_MAXIMUM_ITEMS; k++)
		{
			if (h2_menu_dialog_items[k].dialog != h2_menu_dialog)
				continue;
			snprintf(shown->items[count], sizeof(shown->items[0]), "%s", h2_menu_words(h2_menu_dialog_items[k].words));
			snprintf(shown->item_ids[count], sizeof(shown->item_ids[0]), "%s", h2_menu_dialog_items[k].id);
			snprintf(shown->descriptions[count], sizeof(shown->descriptions[0]), "%s", h2_menu_words(h2_menu_dialog_items[k].description));
			count++;
		}
		shown->item_count = count;
		platform_log("h2 menu: %s dialog: %ld items", shown->header, count);
		return;
	}
	for (k = 0; k < master->item_count; k++)
	{
		char const *id = master->item_ids[k];
		boolean show = TRUE;

		if (!strcmp(id, "resume_solo_campaign"))
			show = profile && h2_progress_saved_game(path, sizeof(path), &difficulty, NULL, 0);
		/* (Halo 2's list, c_campaign_options_list's constructor in
		kirklandsig/halo2-decompiled src/settings_and_options_screens.cpp: a
		profile with no level recorded gets New Campaign and Cooperative, its
		first run's menu; one with a level recorded gets Select Level in New
		Campaign's place. That holds for both file sets: the MCC files' menu
		left New Campaign out for a new profile) */
		else if (!strcmp(id, "solo"))
			show = !profile || h2_progress_unlocked() <= 1;
		else if (!strcmp(id, "restart_solo_campaign"))
			show = profile && h2_progress_unlocked() > 1;   /* (a fresh profile shows New Campaign and Cooperative only, as the original) */
		if (!show)
			continue;
		memcpy(shown->items[count], master->items[k], sizeof(shown->items[0]));
		memcpy(shown->item_ids[count], master->item_ids[k], sizeof(shown->item_ids[0]));
		memcpy(shown->descriptions[count], master->descriptions[k], sizeof(shown->descriptions[0]));
		count++;
	}
	shown->item_count = count;
	platform_log("h2 menu: campaign options: %ld items (profile %s)", count, profile ? "there" : "none");
}

/* a screen opened over the one open */
static void h2_menu_open(short screen)
{
	h2_menu_campaign_refresh(screen);
	/* (Player Profiles with no profile yet, a new install: one made, so the
	Halo 2 profile its Appearance sets is kept - with a name of its own,
	"Player 1", h2_port_stubs.c: Halo's untitled names come from strings
	Halo 2's level does not load, and the profile was made nameless) */
	if (screen == H2_MENU_SCREEN_PLAYER && player_models_first_profile() == NONE)
	{
		boolean menus_campaign_profile_ensure(void);

		menus_campaign_profile_ensure();
	}
	if (h2_menu.depth < H2_MENU_STACK && (h2_menu.file->screens[screen].item_count > 0 ||
		(screen == H2_MENU_SCREEN_KEYBOARD && h2_menu.file->key_count > 0) || screen == H2_MENU_SCREEN_ERROR ||
		screen == H2_MENU_SCREEN_BROWSER || screen == H2_MENU_SCREEN_SQUAD_BROWSER || (screen == H2_MENU_SCREEN_ABOUT && h2_menu.file->screens[screen].name[0])))
	{
		long current = h2_menu_current_choice(screen);

		h2_menu.closing = h2_menu.stack[h2_menu.depth - 1];
		h2_menu.close_time = system_milliseconds();
		h2_menu.stack[h2_menu.depth++] = screen;
		h2_menu.focus[screen] = current < h2_menu.file->screens[screen].item_count ? current : 0;
		h2_menu.focus_time = h2_menu.open_time = system_milliseconds();
		platform_log("h2 menu: %s opened", h2_menu.file->screens[screen].name);
	}
	else
		platform_log("h2 menu: screen %d has nothing to show", screen);
}

static void h2_menu_back(void)
{
	/* (B on a question of h2_menu_choice_open's: its last answer, the one
	that changes nothing) */
	if (h2_menu.depth > 0 && h2_menu.stack[h2_menu.depth - 1] == H2_MENU_SCREEN_CONFIRM && h2_menu_choice.open)
	{
		h2_menu_choice.answer = h2_menu_choice.count;
		h2_menu_choice.open = FALSE;
	}
	/* (Quick Match's and OptiMatch's B: the leader's search cancelled -
	Halo 2's B left matchmaking -, and the dialog closed) */
	if (h2_menu.depth > 0 && h2_menu.stack[h2_menu.depth - 1] == H2_MENU_SCREEN_CAMPAIGN_OPTIONS &&
		h2_menu_dialog == _h2_menu_dialog_match)
	{
		h2_match_back();
	}
	/* (PARTY's B: FRIENDS again, in the same dialog) */
	if (h2_menu.depth > 0 && h2_menu.stack[h2_menu.depth - 1] == H2_MENU_SCREEN_CAMPAIGN_OPTIONS &&
		h2_menu_dialog == _h2_menu_dialog_party && h2_menu_party_from_friends)
	{
		h2_menu_dialog = _h2_menu_dialog_friends;
		h2_menu.focus[H2_MENU_SCREEN_CAMPAIGN_OPTIONS] = 1;
		h2_menu.focus_time = system_milliseconds();
		return;
	}
	if (h2_menu.depth > 1)
	{
		h2_menu.closing = h2_menu.stack[h2_menu.depth - 1];
		h2_menu.close_time = system_milliseconds();
		h2_menu.depth--;
		h2_menu.focus_time = h2_menu.open_time = system_milliseconds();
	}
}

/* what the main menu's items and the screens' items open (screen, the
item's id, the screen it opens) */
static struct
{
	short screen;
	char const *id;
	short opens;
} const h2_menu_opens[] =
{
	{ H2_MENU_SCREEN_MAIN, "campaign", H2_MENU_SCREEN_CAMPAIGN_OPTIONS },
	{ H2_MENU_SCREEN_CAMPAIGN_OPTIONS, "restart_solo_campaign", H2_MENU_SCREEN_LEVELS },
	{ H2_MENU_SCREEN_MAIN, "settings", H2_MENU_SCREEN_SETTINGS },
	{ H2_MENU_SCREEN_MAIN, "xbox_live", H2_MENU_SCREEN_LIVE },
	{ H2_MENU_SCREEN_MAIN, "splitscreen", H2_MENU_SCREEN_GAME_SELECT },
	{ H2_MENU_SCREEN_MAIN, "systemlink", H2_MENU_SCREEN_GAME_SELECT },
	{ H2_MENU_SCREEN_SETTINGS, "settings_player_profile", H2_MENU_SCREEN_PLAYER },
	{ H2_MENU_SCREEN_SETTINGS, "settings_video", H2_MENU_SCREEN_VIDEO },
	{ H2_MENU_SCREEN_SETTINGS, "settings_audio", H2_MENU_SCREEN_AUDIO },
	{ H2_MENU_SCREEN_PLAYER, "controller_settings", H2_MENU_SCREEN_CONTROLLER },
	{ H2_MENU_SCREEN_CONTROLLER, "look_sensitivity", H2_MENU_SCREEN_LOOK_SENSITIVITY },
	{ H2_MENU_SCREEN_CONTROLLER, "invert_look", H2_MENU_SCREEN_INVERT_LOOK },
	{ H2_MENU_SCREEN_VIDEO, "display_mode", H2_MENU_SCREEN_DISPLAY_MODE },
	{ H2_MENU_SCREEN_AUDIO, "volume", H2_MENU_SCREEN_VOLUME },
	{ H2_MENU_SCREEN_PLAYER, "subtitles_settings", H2_MENU_SCREEN_SUBTITLES },
	{ H2_MENU_SCREEN_AUDIO, "subtitles_settings", H2_MENU_SCREEN_SUBTITLES },
	{ H2_MENU_SCREEN_LIVE, "custom_game", H2_MENU_SCREEN_GAME_SELECT },
	{ H2_MENU_SCREEN_CONTROLLER, "vibration", H2_MENU_SCREEN_VIBRATION },
	{ H2_MENU_SCREEN_CONTROLLER, "thumbstick_settings", H2_MENU_SCREEN_THUMBSTICKS },
	{ H2_MENU_SCREEN_CONTROLLER, "button_settings", H2_MENU_SCREEN_BUTTONS },
	{ H2_MENU_SCREEN_CONTROLLER, "restore_controller_defaults", H2_MENU_SCREEN_RESTORE_CONTROLLER },
	{ H2_MENU_SCREEN_CONTROLLER, "auto_center", H2_MENU_SCREEN_AUTO_CENTER },
	{ H2_MENU_SCREEN_PLAYER, "appearance_settings", H2_MENU_SCREEN_APPEARANCE },
	{ H2_MENU_SCREEN_VIDEO, "brightness_level", H2_MENU_SCREEN_BRIGHTNESS },
	{ H2_MENU_SCREEN_VIDEO, "resize_hud", H2_MENU_SCREEN_HUD_SIZE },
	{ H2_MENU_SCREEN_VIDEO, "restore_video_defaults", H2_MENU_SCREEN_RESTORE_VIDEO },
	{ H2_MENU_SCREEN_AUDIO, "restore_audio_defaults", H2_MENU_SCREEN_RESTORE_AUDIO },
	{ H2_MENU_SCREEN_SETTINGS, "settings_about", H2_MENU_SCREEN_ABOUT },
};

/* Halo 2's game types as this engine's variants (game_engine_get_variant_by_name,
network_test.c's others); NULL: none here */
static char const *h2_menu_variant(char const *game)
{
	static struct
	{
		char const *halo2;
		char const *ours;
	} const variants[] =
	{
		{ "slayer", "slayer" },
		{ "koth", "king" },
		{ "oddball", "oddball" },
		{ "juggernaut", "juggernaut" },
		{ "ctf", "ctf" },
		/* (h2_territories.c: MCC's "3 Plots", a team game) */
		{ "territories", "territories" },
		/* (h2_assault.c: MCC's Multi Bomb, Halo 2's default Assault) */
		{ "assault", "assault" },
	};
	long k;

	for (k = 0; k < (long)NUMBEROF(variants); k++)
	{
		if (!strcmp(game, variants[k].halo2))
			return variants[k].ours;
	}
	return NULL;
}

/* an item chosen: the next screen, a setting set, a level or a game started,
or logged */
/* Halo 2's pause closed (the game's time going again, when it stopped it) */
static void h2_menu_pause_close(char const *why)
{
	if (!h2_menu.pause)
		return;
	h2_menu.pause = FALSE;
	if (h2_menu.pause_paused)
		game_time_set_paused(FALSE);
	h2_menu.pause_paused = FALSE;
	h2_menu.pause_release = TRUE;
	platform_log("h2 pause: closed (%s)", why);
}

int bots_machine_is_bot(long machine_index);
void ui_widget_port_go_back(short screen_index);

/* Change Teams (a team game played on this machine alone - split screen,
a hosted game no other machine has joined; this engine has no team change
in a network game): the first player to the other team, its unit killed -
it respawns there, as Halo 2's does */
static void h2_menu_change_teams(void)
{
	long player_index = local_player_get_player_index(0), other;
	struct player_datum *player;
	struct network_game *game = network_game_get_game();
	struct game_variant *variant = game_engine_running() ? game_engine_get_variant() : NULL;
	long team;
	short k;

	if (player_index == NONE || !variant || !variant->universal_variant.teams)
	{
		platform_log("h2 pause: change teams: not a team game");
		return;
	}
	player = player_get(player_index);
	for (other = 0; game && other < game->player_count && other < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; other++)
	{
		/* (this machine's bots are its own) */
		if (game->players[other].machine_index != player->network_player_data.machine_index &&
			!bots_machine_is_bot(game->players[other].machine_index))
		{
			platform_log("h2 pause: change teams: another machine is in the game - not done");
			return;
		}
	}
	team = player->team_index == 0 ? 1 : 0;
	player->team_index = team;
	player->network_player_data.team_index = (char)team;
	for (k = 0; game && k < game->player_count && k < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; k++)
	{
		if (game->players[k].player_list_index == player->network_player_data.player_list_index &&
			game->players[k].controller_index == player->network_player_data.controller_index)
		{
			game->players[k].team_index = (char)team;
		}
	}
	if (player->unit_index != NONE)
		unit_kill_no_statistics(player->unit_index);
	platform_log("h2 pause: change teams: the player to team %ld", team);
}

static void h2_menu_open(short screen);

static boolean h2_menu_confirm_open(char const *name, void (*chosen)(void))
{
	struct h2_menu_file *f = h2_menu.file;
	struct h2_menu_file_screen *screen = &f->screens[H2_MENU_SCREEN_CONFIRM];
	long k;

	for (k = 0; k < f->dialog_count && k < H2_MENU_MAXIMUM_DIALOGS && strcmp(f->dialogs[k].name, name); k++)
		;
	if (k >= f->dialog_count || k >= H2_MENU_MAXIMUM_DIALOGS)
	{
		chosen();
		return FALSE;
	}
	snprintf(screen->header, sizeof(screen->header), "%s", f->dialogs[k].title);
	snprintf(screen->items[0], H2_MENU_WORDS, "%s", f->dialogs[k].choices[0]);
	snprintf(screen->items[1], H2_MENU_WORDS, "%s", f->dialogs[k].choices[1]);
	snprintf(screen->item_ids[0], 96, "%s", "confirm_first");
	snprintf(screen->item_ids[1], 96, "%s", "confirm_second");
	screen->descriptions[0][0] = screen->descriptions[1][0] = 0;
	screen->item_count = 2;
	snprintf(h2_menu_confirm.message, sizeof(h2_menu_confirm.message), "%s", f->dialogs[k].message);
	h2_menu_confirm.chosen = chosen;
	h2_menu_confirm.other = NULL;
	platform_log("h2 menu: asked: %s", name);
	h2_menu_open(H2_MENU_SCREEN_CONFIRM);
	/* (the second answer focused: the one that changes nothing) */
	h2_menu.focus[H2_MENU_SCREEN_CONFIRM] = 1;
	return TRUE;
}

static void h2_menu_pause_restart_level(void)
{
	h2_menu_pause_close("restart the level");
	main_reset_map();
}

static void h2_menu_pause_save_and_quit(void)
{
	h2_menu_pause_close("save and quit");
	game_state_save_to_persistent_storage();
	main_goto_main_menu();
}

static void h2_menu_pause_leave_game(void)
{
	h2_menu_pause_close("leave game");
	network_game_client_local_player_quit(0);
}

/* an item of Halo 2's pause chosen: what this engine's pause does for it
(Settings: Halo 2's controller settings; this engine's own pause screen
where the level's map has none) */
static void h2_menu_pause_choose(short screen, char const *id)
{
	if (!strcmp(id, "continue"))
		h2_menu_pause_close("continue");
	else if (!strcmp(id, H2_MENU_FIELD_OF_VIEW_ROW))
		h2_menu_field_of_view_step(&h2_menu.file->screens[screen], 1, TRUE);
	else if ((!strcmp(id, "settings") || !strcmp(id, "controller_settings")) &&
		h2_menu.file->screens[H2_MENU_SCREEN_CONTROLLER].item_count > 0)
	{
		/* (Halo 2's own in-game controller settings, over the pause, where
		the level's map has them) */
		h2_menu_open(H2_MENU_SCREEN_CONTROLLER);
	}
	else if (!strcmp(id, "controller_settings") && h2_menu_controls_page(1, FALSE))
	{
		/* (Controller: where the level's map has no controller screen - the
		controls page, on Halo 2's controller) */
		h2_menu_pause_close("controller: the controls page");
	}
	else if (!strcmp(id, "settings") || !strcmp(id, "controller_settings"))
	{
		h2_menu_pause_close("settings: this engine's pause");
		/* (opened by the main loop, not here in the HUD's drawing) */
		h2_menu.pause_fallback = screen == H2_MENU_SCREEN_MP_PAUSE ? "ui\\shell\\multiplayer_game\\pause_game\\1p_pause_game" :
			"ui\\shell\\solo_game\\pause_game\\pause_game";
	}
	else if (!strcmp(id, "change_teams"))
	{
		h2_menu_pause_close("change teams");
		h2_menu_change_teams();
	}
	/* (Leave Game: asked first, as Halo 2 asks) */
	else if (!strcmp(id, "leave_game"))
		h2_menu_confirm_open("confirm_exit_game_session", h2_menu_pause_leave_game);
	else if (!strcmp(id, "revert_to_last_save"))
	{
		h2_menu_pause_close("revert to the last checkpoint");
		main_revert_map();
	}
	/* (Restart Level, Save and Quit: asked first, as Halo 2 asks - the
	quit's question another with more than one player in the game) */
	else if (!strcmp(id, "restart_level"))
		h2_menu_confirm_open("error_confirm_restart_level", h2_menu_pause_restart_level);
	else if (!strcmp(id, "save_and_quit"))
	{
		h2_menu_confirm_open(game_is_cooperative() ? "confirm_lose_progress" : "error_confirm_quit_single_player",
			h2_menu_pause_save_and_quit);
	}
}

static void h2_menu_browser_open(void);
static void h2_menu_online_games_open(void);
static void h2_menu_browser_choose(long item);
static void h2_menu_keyboard_open(void);

/* PROFILE NAME opened, the name it has filled in */
static void h2_menu_choose_rename(void)
{
	struct key_stroke key;

	h2_menu_keyboard_open();
	h2_menu_keyboard.naming = TRUE;
	h2_menu_profile_name(h2_menu_keyboard.code, MAXIMUM_PLAYER_PROFILE_NAME_LENGTH);
	/* (the name as it is, selected: the first letter typed a new one, as the Xbox's) */
	h2_menu_keyboard.cursor = (long)strlen(h2_menu_keyboard.code);
	h2_menu_keyboard.selected = h2_menu_keyboard.code[0] != 0;
	snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", "Type your name, then DONE");
	/* (the PC's keys typed before it opened: not its letters) */
	while (input_get_key(&key))
		;
}

/* (Xbox Live's FRIENDS) A on a friend's row: their game joined the way an
invite is - the site hands out its invite, Halo 2 mode's invite join takes
it, the host's map files checked as for any invite (halo2_mode.c) -, or a
plain line why not: the title they play ("Playing Halo 3"),
"They're offline.", the site's reason (delta_social.h) */
static struct
{
	boolean on;
	unsigned long since;
	char handle[DELTA_SOCIAL_HANDLE_SIZE];
} h2_menu_friend_join;

static void h2_menu_error_open(char const *text);

/* (the site's answer, not heard in this long: a plain line) */
#define H2_MENU_FRIEND_JOIN_WAIT 15000

static void h2_menu_friend_choose(char const *id)
{
	char line[H2_MENU_DESCRIPTION];
	char const *handle = !strncmp(id, "friend:", 7) ? id + 7 : "";
	int answer;

	/* (the placeholder row - none yet, loading, not signed in -, or a
	join already asked) */
	if (!handle[0] || h2_menu_friend_join.on)
	{
		h2_menu_sound(_h2_menu_sound_error);
		return;
	}
	/* (a friend in no game, in a party that takes this player: it joined) */
	{
		struct delta_social_friend friends[ARK_MENU_FRIENDS_MOST];
		int found = ark_halo2_menu_friends(friends, ARK_MENU_FRIENDS_MOST), k, playing = 0;

		for (k = 0; k < found; k++)
			playing |= !strcmp(friends[k].handle, handle) && friends[k].playing;
		if (h2_party_friend_chosen(handle, playing))
		{
			h2_menu_sound(_h2_menu_sound_forward);
			return;
		}
	}
	answer = ark_halo2_menu_join(handle, line, sizeof(line));
	platform_log("h2 menu: friends: %s chosen: %s%s%s", handle, delta_service_result_text(answer), line[0] ? ": " : "",
		line);
	if (answer != DELTA_SERVICE_WAITING)
	{
		h2_menu_error_open(line[0] ? line : "Can't join right now.");
		return;
	}
	h2_menu_friend_join.on = TRUE;
	h2_menu_friend_join.since = system_milliseconds();
	snprintf(h2_menu_friend_join.handle, sizeof(h2_menu_friend_join.handle), "%s", handle);
	h2_menu_sound(_h2_menu_sound_forward);
}

static boolean h2_menu_social_joined(char const *link);

/* (each frame) that join's answer: the invite joined, or the line why */
static void h2_menu_friend_join_update(void)
{
	boolean halo2_mode_join_invite(char const *link, int open);
	char link[192], line[H2_MENU_DESCRIPTION];
	int answer;

	if (!h2_menu_friend_join.on)
		return;
	answer = ark_halo2_menu_join_answer(link, sizeof(link), line, sizeof(line));
	if (answer == DELTA_SERVICE_WAITING && system_milliseconds() - h2_menu_friend_join.since < H2_MENU_FRIEND_JOIN_WAIT)
		return;
	h2_menu_friend_join.on = FALSE;
	if (answer != DELTA_SERVICE_OK)
	{
		platform_log("h2 menu: friends: %s's game not joined: %s", h2_menu_friend_join.handle,
			line[0] ? line : "no answer");
		h2_menu_error_open(answer == DELTA_SERVICE_WAITING || !line[0] ? "Can't join right now." : line);
		return;
	}
	/* (a friend in another title: that title started to join them) */
	if (h2_menu_social_joined(link))
		return;
	/* (Halo 2 mode's invite join, as an invite opened from outside) */
	if (!halo2_mode_join_invite(link, 0))
	{
		platform_log("h2 menu: friends: %s's game: the invite join didn't start", h2_menu_friend_join.handle);
		h2_menu_error_open("Can't join right now.");
		return;
	}
	platform_log("h2 menu: friends: joining %s's game", h2_menu_friend_join.handle);
}

static void h2_menu_choose(short screen, long item);
/* ---- Delta in Halo 2's own screens (delta_social.h, ark_halo2.c): the
friends list with the game's own flags (DELTA_FRIEND_*: Halo 2's friend
record's bits), a player's options as Halo 2's selected player screen
offers them (join, invite, the request's and the invite's answers, remove,
block), RECENT PLAYERS, ADD FRIEND by handle on the virtual keyboard, the
invites kept on Delta offered at START and at launch, and SIGN IN: the
Delta profile's row and Don't sign in, its errors in the game's own error
dialog */

static void h2_menu_keyboard_open(void);


#define H2_MENU_SOCIAL_WAIT 15000

/* whether this copy is in a game it can invite friends to (its own, or
one it joined, with an invite to give) */
static boolean h2_menu_social_can_invite(void)
{
	char invite[192];

	return p2p_hosting_invite(invite, sizeof(invite)) || p2p_joined_invite(invite, sizeof(invite));
}

/* a title's plain name ("Halo 3"), "another game" for none */
static char const *h2_menu_social_title_name(int title)
{
	char const *plain = title > 0 ? titles_plain_name(title) : "";

	return plain[0] ? plain : "another game";
}

static void h2_menu_social_row(struct h2_menu_file_screen *shown, long *count, char const *id, char const *words,
	char const *description)
{
	if (*count >= H2_MENU_MAXIMUM_ITEMS)
		return;
	snprintf(shown->items[*count], sizeof(shown->items[0]), "%s", words);
	snprintf(shown->item_ids[*count], sizeof(shown->item_ids[0]), "%s", id);
	snprintf(shown->descriptions[*count], sizeof(shown->descriptions[0]), "%s", description);
	(*count)++;
}

/* a recent player's look as their row's line begins ("Elite \xC2\xB7 Red"),
"" for none known (h2_emblem.h's color names, the player's own files') */
static void h2_menu_recent_look(char const *look, char *line, size_t size)
{
	char const *color = NULL;
	int model, index;

	line[0] = 0;
	if (!delta_social_halo2_look(look, &model, &index))
		return;
	if (h2_emblem_available())
		color = h2_emblem_color_name((short)index);
	snprintf(line, size, "%s%s%s", h2_menu_words(model ? "Elite" : "Spartan"), color && color[0] ? " \xC2\xB7 " : "",
		color && color[0] ? color : "");
}

/* Join Game on a recent player: their game asked of the site, its answer
taken as a friend's is (h2_menu_friend_join_update) */
static void h2_menu_recent_join(char const *handle)
{
	char line[H2_MENU_DESCRIPTION];
	int answer;

	if (h2_menu_friend_join.on)
	{
		h2_menu_sound(_h2_menu_sound_error);
		return;
	}
	answer = delta_social_join_recent(handle, line, (int)sizeof(line));
	platform_log("h2 menu: recent players: %s's game asked: %s", handle, delta_service_result_text(answer));
	if (answer != DELTA_SERVICE_WAITING)
	{
		h2_menu_error_open(line[0] ? line : "Can't join right now.");
		return;
	}
	h2_menu_friend_join.on = TRUE;
	h2_menu_friend_join.since = system_milliseconds();
	snprintf(h2_menu_friend_join.handle, sizeof(h2_menu_friend_join.handle), "%s", handle);
	h2_menu_sound(_h2_menu_sound_forward);
}

/* (h2_menu_campaign_refresh) a Delta dialog's rows: FALSE for another dialog */
static boolean h2_menu_social_fill(struct h2_menu_file_screen *shown)
{
	long count = 0;

	if (h2_menu_messages_fill(shown) || h2_menu_clans_fill(shown))
		return TRUE;
	if (h2_menu_dialog == _h2_menu_dialog_player)
	{
		unsigned flags, read = delta_social_flags(TITLE_HALO2, h2_menu_social.handle);

		/* (as the state comes: their flags now - an invite sent, a game
		joined -; kept when they've left the list meanwhile) */
		if (read)
			h2_menu_social.flags = read;
		flags = h2_menu_social.flags;

		snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_social.name);
		if (flags & (DELTA_FRIEND_INVITE_HERE | DELTA_FRIEND_INVITE_OTHER))
		{
			char line[H2_MENU_DESCRIPTION];

			if (flags & DELTA_FRIEND_INVITE_OTHER)
				snprintf(line, sizeof(line), "Start %s and join their game.", h2_menu_social_title_name(h2_menu_social.invite_title ?
					titles_known(h2_menu_social.invite_title) : TITLE_HALO1));
			else
				snprintf(line, sizeof(line), "%s", "Join the game they invited you to.");
			h2_menu_social_row(shown, &count, "act:invite_accept", h2_menu_words("Accept Game Invite"), line);
			h2_menu_social_row(shown, &count, "act:invite_decline", h2_menu_words("Decline Game Invite"),
				h2_menu_words("Say no to this invite."));
		}
		if (flags & DELTA_FRIEND_REQUEST_IN)
		{
			h2_menu_social_row(shown, &count, "act:accept", h2_menu_words("Accept Friend Request"),
				h2_menu_words("Add them to your friends list."));
			h2_menu_social_row(shown, &count, "act:decline", h2_menu_words("Decline Friend Request"),
				h2_menu_words("Say no. They aren't told."));
			h2_menu_social_row(shown, &count, "act:block", h2_menu_words("Block"),
				h2_menu_words("No more requests or invites from them."));
		}
		else if (flags & DELTA_FRIEND_REQUEST_OUT)
		{
			h2_menu_social_row(shown, &count, "act:cancel", h2_menu_words("Cancel Friend Request"),
				h2_menu_words("Take back your friend request."));
		}
		else
		{
			if ((flags & DELTA_FRIEND_ONLINE) && (flags & (DELTA_FRIEND_PLAYING | DELTA_FRIEND_JOINABLE)))
				h2_menu_social_row(shown, &count, "act:join", h2_menu_words("Join Game"), h2_menu_social.status);
			if (h2_menu_social_can_invite())
			{
				h2_menu_social_row(shown, &count, "act:invite", h2_menu_words((flags & DELTA_FRIEND_INVITE_SENT) ?
					"Send Game Invite Again" : "Send Game Invite"), h2_menu_words("Invite them to the game you're in."));
			}
			h2_menu_social_row(shown, &count, "act:remove", h2_menu_words("Remove Friend"),
				h2_menu_words("Take them off your friends list."));
			h2_menu_social_row(shown, &count, "act:block", h2_menu_words("Block"),
				h2_menu_words("No more requests or invites from them."));
		}
	}
	else if (h2_menu_dialog == _h2_menu_dialog_recent)
	{
		struct delta_social_recent recent[24];
		int found = delta_social_recent(recent, (int)NUMBEROF(recent)), k;
		char id[64];

		snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_words("RECENT PLAYERS"));
		for (k = 0; k < found; k++)
		{
			char line[H2_MENU_DESCRIPTION];

			snprintf(id, sizeof(id), "recent:%s", recent[k].handle);
			/* (their Spartan or Elite and armor color first, as Halo 2's
			recent players cache kept them: recent_players_cache.cpp) */
			h2_menu_recent_look(recent[k].halo2_look, line, sizeof(line));
			snprintf(line + strlen(line), sizeof(line) - strlen(line), "%s%s", line[0] ? " \xC2\xB7 " : "",
				recent[k].status);
			h2_menu_social_row(shown, &count, id, recent[k].name, line);
		}
		if (found <= 0)
		{
			h2_menu_social_row(shown, &count, "recent:", h2_menu_words(found == DELTA_SERVICE_WAITING ? "LOADING" : "NONE YET"),
				h2_menu_words(found == DELTA_SERVICE_WAITING ? "Your recent players are on their way." :
				"Players you meet in Delta games show up here."));
		}
	}
	else if (h2_menu_dialog == _h2_menu_dialog_recent_player)
	{
		struct delta_social_recent recent[24];
		int found = delta_social_recent(recent, (int)NUMBEROF(recent)), k;
		boolean is_friend = FALSE, requested = FALSE;

		for (k = 0; k < found; k++)
		{
			if (!strcmp(recent[k].handle, h2_menu_social.handle))
			{
				is_friend = recent[k].is_friend != 0;
				requested = recent[k].requested != 0;
			}
		}
		snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_social.name);
		h2_menu_social_row(shown, &count, "recent_act:join", h2_menu_words("Join Game"),
			h2_menu_words("Join their game, if it takes you."));
		if (!is_friend && !requested)
		{
			h2_menu_social_row(shown, &count, "recent_act:add", h2_menu_words("Send Friend Request"),
				h2_menu_words("Send them a friend request."));
		}
		else
		{
			h2_menu_social_row(shown, &count, "recent_act:", h2_menu_words(is_friend ? "Friends" : "Friend Request Sent"),
				h2_menu_words(is_friend ? "You're friends already." : "Your friend request is on its way."));
		}
	}
	else if (h2_menu_dialog == _h2_menu_dialog_appear_offline)
	{
		/* (Halo 2's own two rows, Appear Offline first - settings_and_options_screens.cpp's
		Xbox Live row, profile_and_variant_screens.cpp:c_xbox_live_appear_offline_list -,
		the one in effect said below it) */
		struct h2_menu_file_screen const *player = &h2_menu.file->screens[H2_MENU_SCREEN_PLAYER];
		int offline = delta_social_appear_offline();
		long k;

		/* (the header the row's own words, Halo 2's) */
		shown->header[0] = 0;
		for (k = 0; k < player->item_count; k++)
		{
			if (!strcmp(player->item_ids[k], "xbox_live_settings"))
				snprintf(shown->header, sizeof(shown->header), "%s", player->items[k]);
		}
		if (offline < 0)
		{
			h2_menu_social_row(shown, &count, offline == DELTA_SERVICE_WAITING ? "appear:" : "signin",
				h2_menu_words(offline == DELTA_SERVICE_WAITING ? "LOADING" : "Sign In"),
				h2_menu_words(offline == DELTA_SERVICE_WAITING ? "Your Delta profile is on its way." :
				"Sign in with your Delta profile first."));
		}
		else
		{
			h2_menu_social_row(shown, &count, "appear:offline", h2_menu_words("Appear Offline"),
				h2_menu_words(offline ? "You appear offline to your friends." : "Friends won't see you online."));
			h2_menu_social_row(shown, &count, "appear:online", h2_menu_words("Appear Online"),
				h2_menu_words(offline ? "Friends see you online again." : "Your friends see you online."));
		}
	}
	else if (h2_menu_dialog == _h2_menu_dialog_sign_in)
	{
		char handle[DELTA_SOCIAL_HANDLE_SIZE], tag[DELTA_SOCIAL_NAME_SIZE * 4];

		snprintf(shown->header, sizeof(shown->header), "%s", h2_menu_words("SIGN IN"));
		if (delta_social_own_tag(tag, (int)sizeof(tag), handle, (int)sizeof(handle)))
			h2_menu_social_row(shown, &count, "signin_profile", tag, h2_menu_words("Sign in with your Delta profile."));
		else
		{
			h2_menu_social_row(shown, &count, "signin_create", h2_menu_words("Create"),
				h2_menu_words("Link this copy to a Delta profile with a code."));
		}
		h2_menu_social_row(shown, &count, "signin_none", h2_menu_words("Don't Sign In"),
			h2_menu_words("Play without Delta: no friends or invites."));
	}
	else
		return FALSE;
	shown->item_count = count;
	return TRUE;
}

/* (the friends list) the rows past the player's: everyone
(delta_social_people's order: invites, requests, online, offline), or one
row why none, then ADD FRIEND and RECENT PLAYERS */
static void h2_menu_social_friend_rows(struct h2_menu_file_screen *shown, long *count)
{
	struct delta_social_friend friends[ARK_MENU_FRIENDS_MOST * 2];
	int found, rows, k;
	char id[96];

	if (h2_menu_social.signed_out)
	{
		h2_menu_social_row(shown, count, "signin", h2_menu_words("Sign In"),
			h2_menu_words("Sign in with your Delta profile to see your friends."));
		return;
	}
	found = ark_halo2_menu_friends(friends, (int)NUMBEROF(friends));
	rows = found > 0 ? found : 1;
	for (k = 0; k < rows && *count < H2_MENU_MAXIMUM_ITEMS; k++)
	{
		snprintf(id, sizeof(id), "friend:%s", found > 0 ? friends[k].handle : "");
		h2_menu_social_row(shown, count, id, friends[k].name, friends[k].status);
		/* (Halo 2's voice flag: a friend online with voice chat on) */
		if (found > 0 && (friends[k].flags & DELTA_FRIEND_VOICE))
		{
			char *line = shown->descriptions[*count - 1];
			size_t length = strlen(line);

			snprintf(line + length, sizeof(shown->descriptions[0]) - length, "%s%s", line[0] ? " \xC2\xB7 " : "",
				h2_menu_words("Voice"));
		}
		/* (their party, if it takes this player - h2_party.c) */
		if (found > 0)
			h2_party_friend_line(friends[k].handle, shown->descriptions[*count - 1], (int)sizeof(shown->descriptions[0]));
	}
	if (found >= 0)
	{
		h2_menu_social_row(shown, count, "friend_add", h2_menu_words("Add Friend"),
			h2_menu_words("Send a friend request to a Delta handle."));
		h2_menu_social_row(shown, count, "friend_recent", h2_menu_words("Recent Players"),
			h2_menu_words("The players you played with lately."));
	}
}

/* the options of the player of a row ("friend:<handle>"): FALSE for one not
on the list now */
static boolean h2_menu_social_player_open(char const *handle)
{
	struct delta_social_friend people[64];
	int found = delta_social_people(TITLE_HALO2, people, (int)NUMBEROF(people)), k;

	for (k = 0; k < found; k++)
	{
		if (strcmp(people[k].handle, handle))
			continue;
		snprintf(h2_menu_social.handle, sizeof(h2_menu_social.handle), "%s", people[k].handle);
		snprintf(h2_menu_social.name, sizeof(h2_menu_social.name), "%s", people[k].name);
		snprintf(h2_menu_social.status, sizeof(h2_menu_social.status), "%s", people[k].status);
		snprintf(h2_menu_social.invite, sizeof(h2_menu_social.invite), "%s", people[k].invite);
		h2_menu_social.invite_title = people[k].invite_title;
		h2_menu_social.title = people[k].title;
		h2_menu_social.flags = people[k].flags;
		h2_menu_dialog = _h2_menu_dialog_player;
		h2_menu_campaign_refresh(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
		h2_menu.focus[H2_MENU_SCREEN_CAMPAIGN_OPTIONS] = 0;
		h2_menu.focus_time = h2_menu.open_time = system_milliseconds();
		platform_log("h2 menu: friends: %s's options (flags 0x%x)", h2_menu_social.handle, h2_menu_social.flags);
		return TRUE;
	}
	return FALSE;
}

/* a dialog of Delta's switched to in place (the friends list, RECENT
PLAYERS, SIGN IN): its rows made, the focus on its first */
static void h2_menu_social_switch(short dialog)
{
	h2_menu_dialog = dialog;
	h2_menu_campaign_refresh(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
	h2_menu.focus[H2_MENU_SCREEN_CAMPAIGN_OPTIONS] = 0;
	h2_menu.focus_time = h2_menu.open_time = system_milliseconds();
}

/* the friends list opened over the screen on top (Y, MEDIA's Friends,
the lobby's Y) */
static void h2_menu_social_friends_open(boolean over_lobby)
{
	h2_menu_social.over_lobby = over_lobby;
	h2_menu_dialog = _h2_menu_dialog_friends;
	h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
	platform_log("h2 menu: friends opened%s", over_lobby ? " over the lobby" : "");
}

/* an action on a player asked for (who: a handle, an invite's ID) */
static void h2_menu_social_act(int act, char const *who)
{
	char line[H2_MENU_DESCRIPTION];
	int answer;

	if (h2_menu_social.busy)
	{
		h2_menu_sound(_h2_menu_sound_error);
		return;
	}
	answer = delta_social_act(act, who, line, (int)sizeof(line));
	platform_log("h2 menu: friends: act %d on %s: %s%s%s", act, who, delta_service_result_text(answer), line[0] ? ": " : "", line);
	if (answer != DELTA_SERVICE_WAITING)
	{
		h2_menu_error_open(line[0] ? line : "Can't do that right now.");
		return;
	}
	h2_menu_social.busy = TRUE;
	h2_menu_social.act = act;
	h2_menu_social.since = system_milliseconds();
}

/* a game of another title joined by its link: this copy started again in
that title's mode, which joins it (launcher.c) - FALSE where it can't */
static boolean h2_menu_social_join_other_title(int title, char const *link)
{
	boolean halo2_mode_switch_to_title(int title, char const *link, unsigned long address);

	platform_log("h2 menu: a game of %s: starting it to join", h2_menu_social_title_name(title));
	if (title == TITLE_HALO1)
	{
#if defined(HALO_LAUNCHER)
		int launcher_switch_title(const char *mode, const char *link, const char *address);

		launcher_switch_title("vanilla", link, NULL);
		return TRUE;
#else
		return FALSE;
#endif
	}
	return halo2_mode_switch_to_title(title, link, 0);
}

/* a link a Delta answer gave (a friend's game, an accepted invite) joined:
Halo 2's own invite join, or another title's start */
static void h2_menu_social_join_link(char const *link, int title)
{
	boolean halo2_mode_join_invite(char const *link, int open);

	title = title > 0 ? titles_known(title) : TITLE_HALO2;
	if (title != TITLE_HALO2)
	{
		if (!h2_menu_social_join_other_title(title, link))
		{
			char line[H2_MENU_DESCRIPTION];

			snprintf(line, sizeof(line), "%s can't be started here.", h2_menu_social_title_name(title));
			h2_menu_error_open(line);
		}
		return;
	}
	if (!halo2_mode_join_invite(link, 0))
	{
		platform_log("h2 menu: friends: the invite join didn't start");
		h2_menu_error_open("Can't join right now.");
		return;
	}
	platform_log("h2 menu: friends: joining the game");
}

/* (each frame) the action's answer: done (the list made again), the join
an accepted invite gives, or the line why not */
static void h2_menu_social_act_update(void)
{
	char link[192], line[H2_MENU_DESCRIPTION];
	int answer;

	if (!h2_menu_social.busy)
		return;
	answer = delta_social_act_answer(link, (int)sizeof(link), line, (int)sizeof(line));
	if (answer == DELTA_SERVICE_WAITING && system_milliseconds() - h2_menu_social.since < H2_MENU_SOCIAL_WAIT)
		return;
	h2_menu_social.busy = FALSE;
	platform_log("h2 menu: friends: act %d: %s%s%s", h2_menu_social.act, delta_service_result_text(answer),
		line[0] ? ": " : "", line);
	if (h2_menu_messages_act_done(h2_menu_social.act, answer, link, line))
		return;
	if (answer != DELTA_SERVICE_OK)
	{
		h2_menu_error_open(answer == DELTA_SERVICE_WAITING || !line[0] ? "Can't do that right now." : line);
		return;
	}
	h2_menu_sound(_h2_menu_sound_forward);
	if (h2_menu_social.act == DELTA_SOCIAL_ACT_INVITE_ACCEPT && link[0])
	{
		h2_menu_social_join_link(link, h2_menu_social.invite_title ? h2_menu_social.invite_title : TITLE_HALO1);
		return;
	}
	/* (the options done with: back to the list, made again) */
	if (h2_menu_screen() == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog == _h2_menu_dialog_player)
		h2_menu_social_switch(_h2_menu_dialog_friends);
}

/* (the choice dialog's first answer) a friend in another title joined:
their game asked for, its link that title's start */
static void h2_menu_social_join_other_yes(void)
{
	char line[H2_MENU_DESCRIPTION];
	int other = 0, answer = delta_social_join_any(TITLE_HALO2, h2_menu_social.handle, &other, line, (int)sizeof(line));

	platform_log("h2 menu: friends: %s in %s: %s", h2_menu_social.handle, h2_menu_social_title_name(other),
		delta_service_result_text(answer));
	if (answer != DELTA_SERVICE_WAITING)
	{
		h2_menu_error_open(line[0] ? line : "Can't join right now.");
		return;
	}
	h2_menu_social.other_title = other ? other : TITLE_HALO1;
	h2_menu_friend_join.on = TRUE;
	h2_menu_friend_join.since = system_milliseconds();
	snprintf(h2_menu_friend_join.handle, sizeof(h2_menu_friend_join.handle), "%s", h2_menu_social.handle);
}

/* (the choice dialog's first answer) the invite asked about accepted */
static void h2_menu_social_invite_yes(void)
{
	h2_menu_social.invite_title = h2_menu_social.asked.title;
	h2_menu_social_act(DELTA_SOCIAL_ACT_INVITE_ACCEPT, h2_menu_social.asked.id);
}

static boolean h2_menu_confirm_open_text(char const *header, char const *message, char const *yes, char const *no,
	void (*chosen)(void));

/* (each frame, at the main menu, Xbox Live, and the attract screen's START)
an invite kept on Delta not offered yet this run: asked about, in the
choice dialog ("Church invited you to play Halo 2"), as Halo 2's START
asks about an invite accepted from the dashboard */
static void h2_menu_social_offer_invites(short screen)
{
	struct delta_social_invite invites[8];
	static unsigned long looked;
	unsigned long now = system_milliseconds();
	int found, k, j;
	char message[H2_MENU_DESCRIPTION];

	if (h2_menu_social.signed_out || h2_menu_social.busy || h2_menu_friend_join.on || h2_menu.leaving ||
		(screen != H2_MENU_SCREEN_MAIN && screen != H2_MENU_SCREEN_LIVE) || (looked && now - looked < 1000))
		return;
	looked = now | 1;
	found = delta_social_pending(TITLE_HALO2, invites, (int)NUMBEROF(invites));
	{
		static int said = -100;

		if (found != said)
		{
			said = found;
			platform_log("h2 menu: invites kept on Delta: %d%s%s", found, found < 0 ? " - " : "",
				found < 0 ? delta_service_result_text(found) : "");
		}
	}
	for (k = 0; k < found; k++)
	{
		for (j = 0; j < (int)NUMBEROF(h2_menu_social.offered) && strcmp(h2_menu_social.offered[j], invites[k].id); j++)
			;
		if (j < (int)NUMBEROF(h2_menu_social.offered))
			continue;
		snprintf(h2_menu_social.offered[h2_menu_social.offered_next], sizeof(h2_menu_social.offered[0]), "%s", invites[k].id);
		h2_menu_social.offered_next = (h2_menu_social.offered_next + 1) % (int)NUMBEROF(h2_menu_social.offered);
		h2_menu_social.asked = invites[k];
		snprintf(message, sizeof(message), "%s invited you to play %s%s%s.", invites[k].name,
			h2_menu_social_title_name(invites[k].title ? titles_known(invites[k].title) : TITLE_HALO1),
			invites[k].game[0] ? ": " : "", invites[k].game);
		platform_log("h2 menu: an invite from %s offered", invites[k].handle);
		h2_menu_confirm_open_text(h2_menu_words("GAME INVITE"), message, h2_menu_words("Join Game"),
			h2_menu_words("Not Now"), h2_menu_social_invite_yes);
		return;
	}
}

/* the game's logon status, as Halo 2's sign-in reads it, by Delta's word
on this copy (ark_halo2_logon_status): its error dialog's line, NULL for
none (signed in, or still asking) */
static char const *h2_menu_social_logon_error(void)
{
	switch (ark_halo2_logon_status())
	{
	case ARK_LOGON_CANNOT_ACCESS_SERVICE:
		return "Delta isn't answering right now. Try again in a little while.";
	case ARK_LOGON_UPDATE_REQUIRED:
		return "This version of the game is too old for Delta. Update it to sign in.";
	case ARK_LOGON_INVALID_USER:
		return "This device was signed out of your Delta profile. Sign in again with a code.";
	}
	return NULL;
}

/* XBOX LIVE chosen: SIGN IN first, once a run, unless this copy's Delta
profile signs in by itself (TRUE: asked) */
static boolean h2_menu_social_sign_in_asked(void)
{
	char handle[DELTA_SOCIAL_HANDLE_SIZE], tag[DELTA_SOCIAL_NAME_SIZE * 4];

	if (h2_menu_social.signin_decided)
		return FALSE;
#ifndef HALO_RELEASE
	/* (tests driving the menus by HALO_H2_MENU_PATH go straight on, unless
	the path answers SIGN IN itself or HALO_TEST_H2_SIGN_IN=1) */
	{
		char const *path = getenv("HALO_H2_MENU_PATH");

		if (path && path[0] && !strstr(path, "signin_") && !getenv("HALO_TEST_H2_SIGN_IN"))
		{
			h2_menu_social.signin_decided = TRUE;
			return FALSE;
		}
	}
#endif
	/* (a profile that signs in: in, as a signed-in Xbox's profile is) */
	if (delta_social_own_tag(tag, (int)sizeof(tag), handle, (int)sizeof(handle)) && !h2_menu_social_logon_error())
	{
		h2_menu_social.signin_decided = TRUE;
		platform_log("h2 menu: signed in to Delta as %s", handle);
		return FALSE;
	}
	h2_menu_dialog = _h2_menu_dialog_sign_in;
	h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
	platform_log("h2 menu: sign in asked");
	return TRUE;
}

/* (h2_menu_choose) a Delta dialog's row chosen: TRUE when it was one */
static boolean h2_menu_social_choose(char const *id)
{
	void h2_menu_main_choose_again(char const *id);

	if (h2_menu_messages_choose(id) || h2_menu_clans_choose(id))
		return TRUE;
	if (h2_menu_dialog == _h2_menu_dialog_friends)
	{
		if (!strcmp(id, "friend_add"))
		{
			struct key_stroke key;

			h2_menu_keyboard_open();
			h2_menu_keyboard.naming = TRUE;
			h2_menu_social.adding = TRUE;
			snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", "Type their Delta handle, then DONE");
			while (input_get_key(&key))
				;
			return TRUE;
		}
		if (!strcmp(id, "friend_recent"))
		{
			h2_menu_social_switch(_h2_menu_dialog_recent);
			return TRUE;
		}
		if (!strcmp(id, "signin"))
		{
			h2_menu_social.signin_decided = h2_menu_social.signed_out = FALSE;
			h2_menu_social_switch(_h2_menu_dialog_sign_in);
			return TRUE;
		}
		if (!strncmp(id, "friend:", 7) && id[7] && h2_menu_social_player_open(id + 7))
			return TRUE;
		/* (the player's own row, a placeholder: nothing) */
		h2_menu_sound(_h2_menu_sound_error);
		return TRUE;
	}
	if (h2_menu_dialog == _h2_menu_dialog_player)
	{
		static struct { char const *id; int act; } const acts[] =
		{
			{ "act:accept", DELTA_SOCIAL_ACT_ACCEPT }, { "act:decline", DELTA_SOCIAL_ACT_DECLINE },
			{ "act:remove", DELTA_SOCIAL_ACT_REMOVE }, { "act:block", DELTA_SOCIAL_ACT_BLOCK },
			{ "act:cancel", DELTA_SOCIAL_ACT_CANCEL }, { "act:invite", DELTA_SOCIAL_ACT_INVITE },
		};
		long k;

		if (!strcmp(id, "act:join"))
		{
			int other = h2_menu_social.title > 0 ? titles_known(h2_menu_social.title) : 0;

			/* (a friend in another title: asked first, as that title starts
			again to join them) */
			if (other && other != TITLE_HALO2)
			{
				char message[H2_MENU_DESCRIPTION];

				snprintf(message, sizeof(message), "%s is playing %s. Start %s to join them?", h2_menu_social.name,
					h2_menu_social_title_name(other), h2_menu_social_title_name(other));
				h2_menu_confirm_open_text(h2_menu_words("JOIN GAME"), message, h2_menu_words("Yes"), h2_menu_words("No"),
					h2_menu_social_join_other_yes);
				return TRUE;
			}
			{
				char row[96];

				h2_menu_social.other_title = 0;
				snprintf(row, sizeof(row), "friend:%s", h2_menu_social.handle);
				h2_menu_friend_choose(row);
			}
			return TRUE;
		}
		if (!strcmp(id, "act:invite_accept") || !strcmp(id, "act:invite_decline"))
		{
			if (id[11] == 'a')
				h2_menu_social_act(DELTA_SOCIAL_ACT_INVITE_ACCEPT, h2_menu_social.invite);
			else
				h2_menu_social_act(DELTA_SOCIAL_ACT_INVITE_DECLINE, h2_menu_social.invite);
			return TRUE;
		}
		for (k = 0; k < (long)NUMBEROF(acts); k++)
		{
			if (!strcmp(acts[k].id, id))
			{
				h2_menu_social_act(acts[k].act, h2_menu_social.handle);
				return TRUE;
			}
		}
		return TRUE;
	}
	if (h2_menu_dialog == _h2_menu_dialog_recent)
	{
		struct delta_social_recent recent[24];
		int found = delta_social_recent(recent, (int)NUMBEROF(recent)), k;

		for (k = 0; k < found && strncmp(id, "recent:", 7); k++)
			;
		for (k = 0; k < found; k++)
		{
			if (strcmp(recent[k].handle, id + 7))
				continue;
			/* (their options: join, a friend request) */
			snprintf(h2_menu_social.handle, sizeof(h2_menu_social.handle), "%s", recent[k].handle);
			snprintf(h2_menu_social.name, sizeof(h2_menu_social.name), "%s", recent[k].name);
			h2_menu_social_switch(_h2_menu_dialog_recent_player);
			h2_menu_sound(_h2_menu_sound_forward);
			return TRUE;
		}
		h2_menu_sound(_h2_menu_sound_error);
		return TRUE;
	}
	if (h2_menu_dialog == _h2_menu_dialog_recent_player)
	{
		if (!strcmp(id, "recent_act:join"))
		{
			h2_menu_recent_join(h2_menu_social.handle);
			return TRUE;
		}
		if (!strcmp(id, "recent_act:add"))
		{
			h2_menu_social_act(DELTA_SOCIAL_ACT_ADD, h2_menu_social.handle);
			return TRUE;
		}
		h2_menu_sound(_h2_menu_sound_error);
		return TRUE;
	}
	if (h2_menu_dialog == _h2_menu_dialog_appear_offline)
	{
		/* (chosen: the profile's privacy asked of the site, and the dialog
		closed, as Halo 2's closed; Sign In opens SIGN IN) */
		if (!strcmp(id, "signin"))
		{
			h2_menu_social.signin_decided = h2_menu_social.signed_out = FALSE;
			h2_menu_social_switch(_h2_menu_dialog_sign_in);
			return TRUE;
		}
		if (strcmp(id, "appear:offline") && strcmp(id, "appear:online"))
		{
			h2_menu_sound(_h2_menu_sound_error);
			return TRUE;
		}
		if (delta_social_set_appear_offline(!strcmp(id, "appear:offline")) != DELTA_SERVICE_WAITING)
		{
			h2_menu_error_open("Can't change that right now.");
			return TRUE;
		}
		platform_log("h2 menu: appear %s chosen", id + 7);
		h2_menu_sound(_h2_menu_sound_forward);
		h2_menu_back();
		return TRUE;
	}
	if (h2_menu_dialog == _h2_menu_dialog_sign_in)
	{
		char const *error = h2_menu_social_logon_error();

		if (!strcmp(id, "signin_profile") && error)
		{
			h2_menu_error_open(error);
			return TRUE;
		}
		if (!strcmp(id, "signin_create"))
		{
#ifdef HALO_GUIDE
			void guide_open(void);

			platform_log("h2 menu: sign in: Delta opened for a code");
			guide_open();
#else
			h2_menu_error_open("Link this copy to your Delta profile from the game's settings.");
#endif
			return TRUE;
		}
		h2_menu_social.signin_decided = TRUE;
		h2_menu_social.signed_out = !strcmp(id, "signin_none");
		platform_log("h2 menu: sign in: %s", h2_menu_social.signed_out ? "don't sign in" : "the Delta profile");
		h2_menu_back();
		/* (XBOX LIVE, as it was chosen) */
		h2_menu_main_choose_again("xbox_live");
		return TRUE;
	}
	return FALSE;
}

/* (h2_menu_update, before B's own) B in a Delta dialog that is shown in
place of another: back to the friends list. TRUE when taken */
static boolean h2_menu_social_back(short screen, unsigned long now)
{
	if (screen != H2_MENU_SCREEN_CAMPAIGN_OPTIONS ||
		(h2_menu_dialog != _h2_menu_dialog_player && h2_menu_dialog != _h2_menu_dialog_recent &&
		h2_menu_dialog != _h2_menu_dialog_recent_player) ||
		!h2_menu_pressed(_h2_menu_back, now))
		return FALSE;
	h2_menu_sound(_h2_menu_sound_back);
	/* (a recent player's options: back to RECENT PLAYERS) */
	h2_menu_social_switch(h2_menu_dialog == _h2_menu_dialog_recent_player ? _h2_menu_dialog_recent :
		_h2_menu_dialog_friends);
	return TRUE;
}

/* (XBOX LIVE's MESSAGES: Halo 2's message list, its own file) */
#include "h2_menu_messages.inc"

/* (XBOX LIVE's CLAN: Halo 2's clan screens, their own file) */
#include "h2_menu_clans.inc"

/* (h2_menu_main_menu_update, once a second) what the player is doing told
to Delta's presence: the menus, a campaign, split screen, a custom game or
a playlist's, and who the lobby this copy hosts takes */
static void h2_menu_presence_update(void)
{
	static unsigned long said;
	unsigned long now = system_milliseconds();
	struct network_game *game = network_game_get_game();
	char const *playlist;
	int activity, lobby = DELTA_LOBBY_NONE;

	if ((said && now - said < 1000) || title_current() != TITLE_HALO2 || h2_menu_social.signed_out)
		return;
	said = now | 1;
	playlist = h2_menu_lobby_playlist_title();
	if (game_in_progress() && !h2_menu_scene() && !game_engine_running())
		activity = DELTA_ACTIVITY_CAMPAIGN;
	else if ((game_in_progress() && !h2_menu_scene()) || h2_menu.lobby)
	{
		if (h2_menu.game_kind == 0 && !game)
			activity = DELTA_ACTIVITY_SPLITSCREEN;
		else
			activity = playlist && playlist[0] ? DELTA_ACTIVITY_MATCHMAKING : DELTA_ACTIVITY_CUSTOM;
	}
	else
		activity = DELTA_ACTIVITY_MENUS;
	if (activity == DELTA_ACTIVITY_CUSTOM && global_network_game_server_get())
		lobby = h2_menu_social.lobby_privacy;
	/* (and what more, as keys, Halo 3's way - online_rich_presence.cpp's
	stage and difficulty: the campaign's difficulty, a playlist's lobby or
	game. Halo 2's own presence said only the state and lobby,
	online_logon.cpp:online_presence_build. Only with debug.presence_detail
	until it is checked) */
	{
		struct delta_presence_detail detail;
		char members[DELTA_PRESENCE_DETAIL_SIZE] = "";

		csmemset(&detail, 0, sizeof(detail));
		if (config_boolean("debug.presence_detail"))
		{
			if (activity == DELTA_ACTIVITY_CAMPAIGN)
				detail.difficulty = delta_presence_difficulty_key(h2_menu.difficulty);
			else if (activity == DELTA_ACTIVITY_MATCHMAKING)
				detail.stage = game_in_progress() && !h2_menu_scene() ? "playing" : "lobby";
			if (delta_presence_detail_fields(members, (int)sizeof(members), TITLE_HALO2, &detail) < 0)
				members[0] = 0;
		}
		browser_presence_detail(TITLE_HALO2, members);
	}
	/* (and the voice flag friends see: Halo 2 set it while its player could
	talk - player_slot_state.cpp, voice_port_can_talk) */
	browser_presence_voice(h2_voice_on());
	browser_presence_activity(TITLE_HALO2, activity, lobby);
}

/* (h2_menu_friend_join_update) a join of a friend in another title: TRUE
when it was one (that title started, or the line why not) */
static boolean h2_menu_social_joined(char const *link)
{
	int other = h2_menu_social.other_title;

	h2_menu_social.other_title = 0;
	if (!other || other == TITLE_HALO2)
		return FALSE;
	h2_menu_social_join_link(link, other);
	return TRUE;
}

/* the choice dialog with its own words (no question of the menu file's) */
static boolean h2_menu_confirm_open_text(char const *header, char const *message, char const *yes, char const *no,
	void (*chosen)(void))
{
	struct h2_menu_file_screen *screen = &h2_menu.file->screens[H2_MENU_SCREEN_CONFIRM];

	snprintf(screen->header, sizeof(screen->header), "%s", header);
	snprintf(screen->items[0], H2_MENU_WORDS, "%s", yes);
	snprintf(screen->items[1], H2_MENU_WORDS, "%s", no);
	snprintf(screen->item_ids[0], 96, "%s", "confirm_first");
	snprintf(screen->item_ids[1], 96, "%s", "confirm_second");
	screen->descriptions[0][0] = screen->descriptions[1][0] = 0;
	screen->item_count = 2;
	snprintf(h2_menu_confirm.message, sizeof(h2_menu_confirm.message), "%s", message);
	h2_menu_confirm.chosen = chosen;
	platform_log("h2 menu: asked: %s", message);
	h2_menu_open(H2_MENU_SCREEN_CONFIRM);
	h2_menu.focus[H2_MENU_SCREEN_CONFIRM] = 1;
	return TRUE;
}

/* (SIGN IN answered) the main menu's row chosen again, as it was */
void h2_menu_main_choose_again(char const *id)
{
	struct h2_menu_file_screen const *main = &h2_menu.file->screens[H2_MENU_SCREEN_MAIN];
	long k;

	for (k = 0; k < main->item_count && strcmp(main->item_ids[k], id); k++)
		;
	if (k < main->item_count && h2_menu_screen() == H2_MENU_SCREEN_MAIN)
		h2_menu_choose(H2_MENU_SCREEN_MAIN, k);
}


/* the co-op sign-in opened (FALSE: the map has no such screen): the first
player in, the others to join */
static boolean h2_menu_signin_open(void)
{
	struct h2_menu_file_screen const *screen = &h2_menu.file->screens[H2_MENU_SCREEN_SIGNIN];
	short controller;

	if (!screen->name[0] || screen->item_count <= 0 || !h2_menu_signin_text_find(_h2_menu_signin_join, 1))
		return FALSE;
	for (controller = 0; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		struct gamepad_state const *pad = input_has_gamepad(controller) ? input_get_gamepad_state(controller) : NULL;

		h2_menu_signin.joined[controller] = controller == 0;
		/* (a button held as the screen opens is not a press on it) */
		h2_menu_signin.held[controller] = pad && (pad->buttons[_gamepad_analog_button_a] || pad->buttons[_gamepad_analog_button_b] ||
			pad->buttons[_gamepad_binary_button_start]);
	}
	h2_menu_open(H2_MENU_SCREEN_SIGNIN);
	return TRUE;
}

/* the sign-in done: the campaign's players those who joined, each on their
own controller, in the controllers' order - two the least, as the Xbox's
co-op (the second's view waits for a controller) -, and the level select */
static void h2_menu_signin_continue(void)
{
	short controller, count = 0;

	player_ui_reset_single_player_local_player_controllers();
	for (controller = 0; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		if (h2_menu_signin.joined[controller] && h2_menu_signin_connected(controller))
			player_ui_set_single_player_local_player_controller(count++, controller);
	}
	if (count < 2)
	{
		player_ui_set_single_player_local_player_controller(1, 1);
		count = 2;
	}
	player_spawn_count = count;
	platform_log("h2 menu: cooperative: %d players signed in, split screen (controllers%s%s%s%s)", (int)count,
		h2_menu_signin.joined[0] ? " 1" : "", h2_menu_signin.joined[1] ? " 2" : "", h2_menu_signin.joined[2] ? " 3" : "",
		h2_menu_signin.joined[3] ? " 4" : "");
	h2_menu_open(H2_MENU_SCREEN_LEVELS);
}

/* (each frame of the sign-in) the other controllers' A or Start joins, B
leaves; one unplugged is out; the first player's A goes on, B back */
static void h2_menu_signin_update(unsigned long now)
{
	short controller;

	for (controller = 1; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		struct gamepad_state const *pad = input_has_gamepad(controller) ? input_get_gamepad_state(controller) : NULL;
		boolean join = pad && (pad->buttons[_gamepad_analog_button_a] || pad->buttons[_gamepad_binary_button_start]);
		boolean leave = pad && pad->buttons[_gamepad_analog_button_b];
		boolean pressed = (join || leave) && !h2_menu_signin.held[controller];
		boolean in = h2_menu_signin.joined[controller];

		h2_menu_signin.held[controller] = join || leave;
		if (!pad && in)
		{
			h2_menu_signin.joined[controller] = FALSE;
			platform_log("h2 menu: sign-in: controller %d unplugged, out", controller + 1);
			continue;
		}
		if (!pressed || in != leave)
			continue;
		h2_menu_signin.joined[controller] = !in;
		h2_menu_sound(in ? _h2_menu_sound_back : _h2_menu_sound_forward);
		platform_log("h2 menu: sign-in: controller %d %s", controller + 1, in ? "left" : "joined");
	}
	if (h2_menu_pressed(_h2_menu_accept, now))
	{
		h2_menu_sound(_h2_menu_sound_forward);
		h2_menu_signin_continue();
	}
	else if (h2_menu_pressed(_h2_menu_back, now))
	{
		h2_menu_sound(_h2_menu_sound_back);
		h2_menu_back();
	}
}

static void h2_menu_choose(short screen, long item)
{
	struct h2_menu_file_screen const *s = &h2_menu.file->screens[screen];
	char const *id = s->item_ids[item];
	char value[32];
	long k;

	platform_log("h2 menu: %s chosen (\"%s\")", id, s->items[item]);
	if (h2_menu_item_unavailable(screen, id))
	{
#ifdef HALO_CONSOLE_GAME_PICKER
		h2_menu_console_refusal_said(screen, id);
#endif
		platform_log("h2 menu: %s is not available here (greyed)", id);
		h2_menu_sound(_h2_menu_sound_error);
		return;
	}
	if (screen == H2_MENU_SCREEN_SIGNIN)
	{
		h2_menu_signin_continue();
		return;
	}
	/* (the main menu's row chosen last: focused when the menu is shown again) */
	if (screen == H2_MENU_SCREEN_MAIN)
		snprintf(h2_menu_main_chosen, sizeof(h2_menu_main_chosen), "%s", id);
	/* (a question of h2_menu_choice_open's: its answer kept) */
	if (screen == H2_MENU_SCREEN_CONFIRM && h2_menu_choice.open && !strncmp(id, "choice_", 7))
	{
		h2_menu_choice.answer = atoi(id + 7);
		h2_menu_choice.open = FALSE;
		h2_menu_back();
		return;
	}
	/* (the choice dialog's answer: its first the deed, its second back) */
	if (screen == H2_MENU_SCREEN_CONFIRM)
	{
		void (*chosen)(void) = h2_menu_confirm.chosen, (*other)(void) = h2_menu_confirm.other;

		h2_menu_confirm.chosen = h2_menu_confirm.other = NULL;
		h2_menu_back();
		if (!strcmp(id, "confirm_first") && chosen)
			chosen();
		else if (!strcmp(id, "confirm_second") && other)
			other();
		return;
	}
	/* (the player's Keyboard/Mouse: the controls page, Halo 2's keyboard
	and mouse keys, over the menu) */
	if (screen == H2_MENU_SCREEN_PLAYER && !strcmp(id, "keyboard_menu_settings") && h2_menu_controls_page(0, FALSE))
		return;
	/* (Xbox Live: Appear Offline, in CAMPAIGN OPTIONS' look, the focus on
	the one in effect, as Halo 2's - c_xbox_live_appear_offline_list::initialize) */
	if (screen == H2_MENU_SCREEN_PLAYER && !strcmp(id, "xbox_live_settings"))
	{
		h2_menu_dialog = _h2_menu_dialog_appear_offline;
		h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
		h2_menu.focus[H2_MENU_SCREEN_CAMPAIGN_OPTIONS] = delta_social_appear_offline() == 0 ? 1 : 0;
		return;
	}
	/* (Voice Output: VOICE, in CAMPAIGN OPTIONS' look - h2_voice.c) */
	if (screen == H2_MENU_SCREEN_PLAYER && !strcmp(id, "voice_output"))
	{
		h2_menu_dialog = _h2_menu_dialog_voice;
		h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
		return;
	}
	if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog == _h2_menu_dialog_voice)
	{
		if (!strcmp(id, "vback"))
		{
			h2_menu_back();
			return;
		}
		if (h2_voice_choose(id))
		{
			h2_menu_sound(_h2_menu_sound_forward);
			h2_menu_campaign_refresh(screen);
		}
		return;
	}
	/* (MEDIA, EXTRAS: their dialogs, in CAMPAIGN OPTIONS' look; CAMPAIGN
	its own) */
	if (screen == H2_MENU_SCREEN_MAIN)
	{
		h2_menu_dialog = !strcmp(id, "ark_media") ? _h2_menu_dialog_media : !strcmp(id, "ark_modes") ? _h2_menu_dialog_modes :
			_h2_menu_dialog_campaign;
		if (h2_menu_dialog != _h2_menu_dialog_campaign)
		{
			h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
			return;
		}
	}
	/* (a dialog's item: Halo 2's menu left for this engine's main menu, that
	screen opened over it) */
	if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog == _h2_menu_dialog_friends && !strcmp(id, "party"))
	{
		/* (PARTY: the squad, in the same dialog) */
		h2_menu_dialog = _h2_menu_dialog_party;
		h2_menu_party_from_friends = TRUE;
		h2_menu.focus[screen] = 0;
		h2_menu_campaign_refresh(screen);
		h2_menu_sound(_h2_menu_sound_forward);
		return;
	}
	if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog >= _h2_menu_dialog_friends &&
		h2_menu_dialog != _h2_menu_dialog_party && h2_menu_social_choose(id))
		return;
	/* (MEDIA's Friends: Halo 2's FRIENDS in its place) */
	if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog == _h2_menu_dialog_media && !strcmp(id, "ark_friends"))
	{
		h2_menu_social_switch(_h2_menu_dialog_friends);
		return;
	}
	if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog == _h2_menu_dialog_match)
	{
		h2_menu_sound(h2_match_choose(id) ? _h2_menu_sound_forward : _h2_menu_sound_error);
		h2_menu.focus[screen] = 0;
		h2_menu_campaign_refresh(screen);
		return;
	}
	if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog == _h2_menu_dialog_party)
	{
		if (h2_party_choose(id))
		{
			h2_menu_sound(_h2_menu_sound_forward);
			h2_menu.focus[screen] = 0;
			h2_menu_campaign_refresh(screen);
		}
		return;
	}
	if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog != _h2_menu_dialog_campaign)
	{
		for (k = 0; k < (long)NUMBEROF(h2_menu_dialog_items); k++)
		{
			if (!strcmp(h2_menu_dialog_items[k].id, id))
			{
				snprintf(h2_menu_target, sizeof(h2_menu_target), "%s", h2_menu_dialog_items[k].target);
				h2_menu_leave_for_hub(h2_menu_dialog_items[k].target);
				return;
			}
		}
		return;
	}
	/* (QUIT: Halo 2 left - for the game hub, Project Ark's, as its main
	menu's B does) */
	if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "quit"))
	{
		boolean halo2_mode_shell_active(void);
		void platform_request_quit(void);

		/* (Halo 2 mode's shell: this is the main menu, with no hub behind
		it - QUIT goes back to the game picker, the setup screen's PLAY,
		as the Guide's SWITCH does, where the game is quit; a run with no
		setup screen - nobody watching, a build without it - quits) */
		if (halo2_mode_shell_active() && h2_menu_scene() && main_menu_is_active())
		{
			boolean pc_menu_setup_open(void);

			platform_log("h2 menu: quit: back to the game picker");
			if (pc_menu_setup_open())
				return;
			platform_log("h2 menu: quit");
			platform_request_quit();
			return;
		}
		h2_menu_leave_for_hub("quit");
		return;
	}
	/* (Rename Player: the profile's name typed on the virtual keyboard) */
	if (screen == H2_MENU_SCREEN_PLAYER && !strcmp(id, "rename_profile"))
	{
		h2_menu_choose_rename();
		return;
	}
	/* (the beta's XBOX LIVE: a profile - one made if there is none - with
	its Halo 2 name - PROFILE NAME first if it has none yet -, then the
	game list's Halo 2 games) */
	/* (XBOX LIVE: SIGN IN first, once a run - this copy's Delta profile, or
	Don't Sign In -, as Halo 2 asks for an account) */
	if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "xbox_live") && h2_menu_social_sign_in_asked())
		return;
	if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "xbox_live") && h2_menu_beta())
	{
		char name[64];
		long profile;

		if (player_models_first_profile() == NONE)
		{
			boolean menus_campaign_profile_ensure(void);

			menus_campaign_profile_ensure();
		}
		profile = player_models_first_profile();
		h2_menu.game_kind = 2;
		if (profile != NONE && !title_profile_get(profile, TITLE_PROFILE_HALO2, "name", name, sizeof(name)))
		{
			platform_log("h2 menu: xbox live: the profile has no Halo 2 name yet");
			h2_menu_choose_rename();
			h2_menu_keyboard.then_browse = TRUE;
			return;
		}
		h2_menu_squad_open_online();
		return;
	}
	/* (VIDEO's Lighting: the next level, at once) */
	if (screen == H2_MENU_SCREEN_VIDEO && !strcmp(id, "ark_lighting"))
	{
		h2_menu_lighting_next();
		return;
	}
	/* (CONTROLLER's Mouse Sensitivity and Mouse Inversion: Halo 2's own two
	choices, for the mouse) */
	if (screen == H2_MENU_SCREEN_CONTROLLER && (!strcmp(id, "ark_mouse_sensitivity") || !strcmp(id, "ark_mouse_inversion")))
	{
		h2_menu_mouse_choice_set(TRUE);
		h2_menu_open(!strcmp(id, "ark_mouse_sensitivity") ? H2_MENU_SCREEN_LOOK_SENSITIVITY : H2_MENU_SCREEN_INVERT_LOOK);
		return;
	}
	for (k = 0; k < (long)NUMBEROF(h2_menu_opens); k++)
	{
		if (h2_menu_opens[k].screen == screen && !strcmp(h2_menu_opens[k].id, id))
		{
			if (h2_menu_opens[k].opens == H2_MENU_SCREEN_LOOK_SENSITIVITY || h2_menu_opens[k].opens == H2_MENU_SCREEN_INVERT_LOOK)
				h2_menu_mouse_choice_set(FALSE);
			/* (System Link: AVAILABLE GAMES first, as the retail
			game - Create New Game there the game select; MCC's files have
			their own, the NETWORK GAME BROWSER) */
			if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "systemlink") &&
				h2_menu.file->screens[H2_MENU_SCREEN_SQUAD_BROWSER].list_skin >= 0)
			{
				h2_menu.game_kind = 1;
				network_connection_choose(NETWORK_CONNECTION_WIFI);
				h2_menu_squad_open();
				return;
			}
			/* (the multiplayer games: which kind, for the map's start) */
			if (h2_menu_opens[k].opens == H2_MENU_SCREEN_GAME_SELECT)
				h2_menu.game_kind = !strcmp(id, "splitscreen") ? 0 : !strcmp(id, "systemlink") ? 1 : 2;
			/* (Xbox Live: this engine's internet play - the Online connection,
			its games by code, invite and server browser; System Link: Same
			Wi-Fi, the LAN's. As the settings panel's Connection chooses,
			switched at the menus: network_connection.c) */
			if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "xbox_live"))
				network_connection_choose(NETWORK_CONNECTION_ONLINE);
			else if (screen == H2_MENU_SCREEN_MAIN && !strcmp(id, "systemlink"))
				network_connection_choose(NETWORK_CONNECTION_WIFI);
			/* (Select Level: one player, as New Campaign) */
			if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS)
				player_spawn_count = 1;
			h2_menu_open(h2_menu_opens[k].opens);
			return;
		}
	}
	switch (screen)
	{
		case H2_MENU_SCREEN_SQUAD_BROWSER:
			h2_menu_squad_choose(item);
			return;
		case H2_MENU_SCREEN_MP_PAUSE:
		case H2_MENU_SCREEN_SP_PAUSE:
			h2_menu_pause_choose(screen, id);
			return;
		case H2_MENU_SCREEN_CAMPAIGN_OPTIONS:
			/* (Halo 2's: New Campaign the first level, its difficulty chosen;
			Select Level the level, then its difficulty; Cooperative split
			screen - this engine's Xbox co-op, a player spawned for each
			controller, two to four (h2_menu_coop_players) - the level, then
			its difficulty) */
			player_spawn_count = 1;
			player_ui_reset_single_player_local_player_controllers();
			if (!strcmp(id, "solo"))
			{
				struct h2_menu_file_screen const *levels = &h2_menu.file->screens[H2_MENU_SCREEN_LEVELS];

				snprintf(h2_menu.level, sizeof(h2_menu.level), "%s", levels->item_count > 0 ? levels->item_ids[0] : "");
				h2_menu_open(H2_MENU_SCREEN_DIFFICULTY);
			}
			else if (!strcmp(id, "coop"))
			{
				/* (the sign-in first, where the map has its screen: the
				controllers that join there play. HALO_H2_COOP_PLAYERS, or a
				map without the screen: one for each controller connected) */
				if (!getenv("HALO_H2_COOP_PLAYERS") && h2_menu_signin_open())
					return;
				player_spawn_count = h2_menu_coop_players();
				platform_log("h2 menu: cooperative: %d players, split screen", (int)player_spawn_count);
				h2_menu_open(H2_MENU_SCREEN_LEVELS);
			}
			else if (!strcmp(id, "resume_solo_campaign"))
			{
				/* (Resume: the latest checkpoint's level on its difficulty;
				the level's start loads the profile's save, game_state.c) */
				char scenario[160];
				short difficulty = 1;

				if (!h2_progress_saved_game(scenario, sizeof(scenario), &difficulty, NULL, 0))
				{
					platform_log("h2 menu: resume: no saved game to load");
					h2_menu_sound(_h2_menu_sound_error);
					return;
				}
				platform_log("h2 menu: resume: %s on difficulty %d", scenario, (int)difficulty);
				h2_menu.leaving = TRUE;
				h2_menu.returning = TRUE;
				h2_menu.away = FALSE;
				main_set_difficulty(difficulty);
				main_set_map_name(scenario);
			}
			else
			{
				platform_log("h2 menu: %s is not this menu's yet", id);
				h2_menu_sound(_h2_menu_sound_error);
			}
			return;
		case H2_MENU_SCREEN_LEVELS:
			snprintf(h2_menu.level, sizeof(h2_menu.level), "%s", id);
			h2_menu_open(H2_MENU_SCREEN_DIFFICULTY);
			return;
		case H2_MENU_SCREEN_DIFFICULTY:
			/* (the campaign level's load, as map_name does it, at the
			difficulty chosen) */
			h2_menu.difficulty = (short)item;
			if (!h2_menu.level[0])
				return;
			platform_log("h2 menu: starting %s at difficulty %d", h2_menu.level, h2_menu.difficulty);
			/* (one player: a level begun over - New Campaign, Select Level - lets the
			saved game go, and keeps the difficulty chosen) */
			if (player_spawn_count == 1)
				h2_progress_level_begun(h2_menu.level, h2_menu.difficulty);
			h2_menu.leaving = TRUE;
			h2_menu.returning = TRUE;
			h2_menu.away = FALSE;
			main_set_difficulty(h2_menu.difficulty);
			main_set_map_name(h2_menu.level);
			return;
		case H2_MENU_SCREEN_LOOK_SENSITIVITY:
			/* (the profile's, 1 to 10: the sticks' alone. The mouse keeps its
			own, input.mouse_sensitivity and input.invert_mouse: a controller
			screen's rows do not change them) */
			if (h2_menu_mouse_choice)
				h2_menu_mouse_choose(screen, item);
			else
				h2_menu_profile_set((short)MAX(1, MIN(10, item + 1)), -1);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_INVERT_LOOK:
			if (h2_menu_mouse_choice)
				h2_menu_mouse_choose(screen, item);
			else
				h2_menu_profile_set(0, item == 0);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_SUBTITLES:
			/* (the profile's Subtitles screen, the files': Automatic, On, Off) */
			{
				char const *value = item == 1 ? "on" : item == 2 ? "off" : "auto";

				platform_log("h2 menu: game.h2_subtitles = %s (%s)", value,
					config_write_string("game.h2_subtitles", value) ? "written" : "not written");
			}
			__atomic_add_fetch(&halo_settings_generation, 1, __ATOMIC_RELEASE);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_DISPLAY_MODE:
			platform_log("h2 menu: display.fullscreen = %s (%s; the next start, or F11 now)", item == 0 ? "true" : "false",
				config_write_boolean("display.fullscreen", item == 0) ? "written" : "not written");
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_VOLUME:
			snprintf(value, sizeof(value), "%.1f", item / 10.0);
			h2_menu_set("audio.volume", value);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_VIBRATION:
			h2_menu_profile_more.vibration_disabled = (short)(item == 1);
			h2_menu_profile_set(0, -1);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_THUMBSTICKS:
			/* (Halo 2's Default, Southpaw, Legacy, Legacy Southpaw: this
			engine's joystick presets, in that order) */
			h2_menu_profile_more.joystick_preset = (short)MIN(3, item);
			h2_menu_profile_set(0, -1);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_BUTTONS:
			/* (Default, Southpaw, Jumpy, Boxer, Green Thumb: this engine's
			button presets - standard, swap triggers, swap A and left
			trigger, swap B and left trigger, swap B and right thumb) */
			/* (Halo 2's own layout, kept apart from Halo's profile as MCC keeps
			each game's: controller_layout.c, halo2_mode.c - Halo's profile
			keeps its own preset; the row's id names it, else its place) */
			{
				int preset = controller_layout_game_preset_named(2, id);

				h2_menu_button_layout(preset >= 0 ? preset : (int)MIN(4, item));
			}
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_AUTO_CENTER:
			h2_menu_profile_more.autocenter = (short)(item == 0);
			h2_menu_profile_set(0, -1);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_APPEARANCE:
			/* (A: the row's chooser, as the Xbox's; a file without one: the
			row's next choice) */
			if (h2_menu_chooser_fill(h2_menu_appearance_row(id)))
				h2_menu_open(h2_menu_chooser_screen(h2_menu_appearance_row(id)));
			else
				h2_menu_appearance_step(id, 1);
			return;
		case H2_MENU_SCREEN_CHOOSE_COLOR:
		case H2_MENU_SCREEN_CHOOSE_EMBLEM:
		case H2_MENU_SCREEN_CHOOSE_EMBLEM_BACKGROUND:
		case H2_MENU_SCREEN_CHOOSE_MODEL:
			h2_menu_appearance_set(h2_menu_chooser.row, (int)item);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_RESTORE_CONTROLLER:
			if (item == 0)
			{
				h2_menu_profile_more.vibration_disabled = 0;
				h2_menu_profile_more.joystick_preset = 0;
				h2_menu_button_layout(0);
				/* (the controller's defaults: the mouse's settings are not its) */
				h2_menu_profile_set(3, 0);
			}
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_BRIGHTNESS:
			platform_log("h2 menu: display.brightness = %ld (%s)", item + 1,
				config_write_integer("display.brightness", item + 1) ? "written" : "not written");
			__atomic_add_fetch(&halo_settings_generation, 1, __ATOMIC_RELEASE);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_HUD_SIZE:
			platform_log("h2 menu: display.hud_scale = %s (%s)", item == 0 ? "1.2" : item == 2 ? "0.8" : "1.0",
				config_write_real("display.hud_scale", item == 0 ? 1.2 : item == 2 ? 0.8 : 1.0) ? "written" : "not written");
			__atomic_add_fetch(&halo_settings_generation, 1, __ATOMIC_RELEASE);
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_RESTORE_VIDEO:
			if (item == 0)
			{
				platform_log("h2 menu: video defaults: brightness 5, HUD size 1 (%s, %s)",
					config_write_integer("display.brightness", 5) ? "written" : "not written",
					config_write_real("display.hud_scale", 1.0) ? "written" : "not written");
				__atomic_add_fetch(&halo_settings_generation, 1, __ATOMIC_RELEASE);
			}
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_RESTORE_AUDIO:
			if (item == 0)
			{
				h2_menu_set("audio.volume", "1.0");
				platform_log("h2 menu: game.h2_subtitles = auto (%s)",
					config_write_string("game.h2_subtitles", "auto") ? "written" : "not written");
				__atomic_add_fetch(&halo_settings_generation, 1, __ATOMIC_RELEASE);
			}
			h2_menu_back();
			return;
		case H2_MENU_SCREEN_LIVE:
			/* (MESSAGES: Halo 2's message list, Delta's - h2_menu_messages.inc) */
			if (!strcmp(id, "ark_messages"))
			{
				h2_menu_sound(_h2_menu_sound_forward);
				h2_menu_messages_open();
				return;
			}
			/* (ONLINE GAMES: the server browser, at all times -
			h2_menu_online_games_live_addition) */
			if (!strcmp(id, "ark_online_games"))
			{
				h2_menu_sound(_h2_menu_sound_forward);
				h2_menu_online_games_open();
				return;
			}
			/* (CLAN: Halo 2's own row, Delta's clans - h2_menu_clans.inc) */
			if (!strcmp(id, "clan"))
			{
				h2_menu_sound(_h2_menu_sound_forward);
				h2_menu_clans_open();
				return;
			}
			/* (Quick Match and OptiMatch: Delta matchmaking's Halo 2
			playlists - h2_match.c -; where none can be searched - a site
			without matchmaking, or no playlist for this copy's set of Halo 2's
			files -: ONLINE GAMES, the server list, for both) */
			if ((!strcmp(id, "quickmatch") || !strcmp(id, "optimatch")) && h2_match_open(!strcmp(id, "quickmatch")))
			{
				h2_menu_dialog = _h2_menu_dialog_match;
				h2_menu.focus[H2_MENU_SCREEN_CAMPAIGN_OPTIONS] = 0;
				h2_menu_sound(_h2_menu_sound_forward);
				h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
				return;
			}
			if (!strcmp(id, "quickmatch") || !strcmp(id, "optimatch"))
			{
				platform_log("h2 menu: %s: no playlist to search here: the server list", id);
				h2_menu_sound(_h2_menu_sound_forward);
				h2_menu_online_games_open();
				return;
			}
			break;
		case H2_MENU_SCREEN_BROWSER:
			h2_menu_browser_choose(item);
			return;
		case H2_MENU_SCREEN_GAME_SELECT:
			if (!h2_menu_variant(id))
			{
				platform_log("h2 menu: %s is not a game of this engine's yet", id);
				h2_menu_sound(_h2_menu_sound_error);
				return;
			}
			snprintf(h2_menu.variant, sizeof(h2_menu.variant), "%s", h2_menu_variant(id));
			h2_menu_open(H2_MENU_SCREEN_MAP_SELECT);
			return;
		case H2_MENU_SCREEN_MAP_SELECT:
			/* (Split Screen: a local game; Network and Create Party: a system
			link game hosted - this engine's start, from its main menu) */
			platform_log("h2 menu: starting %s on %s (%s)", h2_menu.variant, id,
				h2_menu.game_kind == 0 ? "split screen" : "hosted");
			snprintf(h2_menu.map, sizeof(h2_menu.map), "%s", id);
			h2_menu.lobby_again = FALSE;
			h2_menu_split_players_forget();
			network_test_request(id, h2_menu.variant, h2_menu.game_kind == 0);
			h2_menu.leaving = TRUE;
			h2_menu.returning = TRUE;
			h2_menu.away = FALSE;
			main_goto_main_menu();
			return;
	}
	platform_log("h2 menu: nothing behind %s yet", id);
	h2_menu_sound(_h2_menu_sound_error);
}

/* (debug, test builds) HALO_TEST_H2_MENU="start:N": the lobby's START
GAME by its host once N players are in (run_netns_online_test.sh
h2menuhost, h2quickmatch; the menu's items reached by HALO_H2_MENU_PATH) */
static struct
{
	boolean parsed;
	char steps[16][32];
	long count, index;
	unsigned long next;
} h2_menu_test;

static char const *h2_menu_test_step(unsigned long now)
{
#ifndef HALO_RELEASE
	if (!h2_menu_test.parsed)
	{
		char text[512];
		char *token, *end;

		h2_menu_test.parsed = TRUE;
		snprintf(text, sizeof(text), "%s", getenv("HALO_TEST_H2_MENU") ? getenv("HALO_TEST_H2_MENU") : "");
		for (token = strtok_r(text, " ", &end); token && h2_menu_test.count < 16; token = strtok_r(NULL, " ", &end))
			snprintf(h2_menu_test.steps[h2_menu_test.count++], 32, "%s", token);
		h2_menu_test.next = now + 2500;
	}
	if (h2_menu_test.index < h2_menu_test.count && (long)(now - h2_menu_test.next) >= 0)
		return h2_menu_test.steps[h2_menu_test.index];
#else
	(void)now;
#endif
	return NULL;
}

static void h2_menu_test_step_done(unsigned long now)
{
	platform_log("h2 menu: test step %s", h2_menu_test.steps[h2_menu_test.index]);
	h2_menu_test.index++;
	h2_menu_test.next = now + 2500;
}

/* ---- join by code: the Xbox's virtual keyboard (Y on Xbox Live, as the
Xbox has it) - a host's code typed on its keys (or the PC's), DONE joining
its game as the settings panel's Join by code does - and a wrong code said
in Halo 2's error dialog */

void network_test_request_join_code(char const *code);
void network_test_request_cancel(void);


/* (a code's letters and digits: p2p.h's, no 0, 1, I or O, which read alike) */
static char h2_menu_code_character(char c)
{
	c = c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
	if ((c >= 'A' && c <= 'Z' && c != 'I' && c != 'O') || (c >= '2' && c <= '9'))
		return c;
	return 0;
}

/* a key's character ("lowercase_a" 'a', "numeral_one" '1'), 0 for none */
static char h2_menu_key_character(char const *id)
{
	static char const *const numerals[] = { "zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine" };
	int k;

	if (!strncmp(id, "lowercase_", 10) && id[10] && !id[11])
		return id[10];
	if (!strncmp(id, "uppercase_", 10) && id[10] && !id[11])
		return id[10];
	if (!strncmp(id, "numeral_", 8))
	{
		for (k = 0; k < 10; k++)
		{
			if (!strcmp(id + 8, numerals[k]))
				return (char)('0' + k);
		}
	}
	return 0;
}

/* (the virtual keyboard's keys as the Xbox's tag lists them - 47, numerals,
letters, then BACKSPACE 0x24, SPACE, the arrows, DONE 0x28, SHIFT, CAPS LOCK,
the symbols' two 0x2B and 0x2C and their two others 0x2D and 0x2E - by their
rows and columns, the Xbox's virtual keyboard's grid: the focus moves along
it, round at the ends) */
#define H2_MENU_KEYBOARD_KEYS 0x2F
static char const h2_menu_keyboard_grid[5][11] =
{
	{ 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x2C },
	{ 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x29 },
	{ 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x2A },
	{ 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x24, 0x24, 0x24, 0x2B },
	{ 0x25, 0x25, 0x25, 0x25, 0x25, 0x25, 0x26, 0x26, 0x27, 0x27, 0x28 }
};

/* the keys are the Xbox's 47, in its order (the grid's) */
static boolean h2_menu_keyboard_xbox_keys(void)
{
	struct h2_menu_file const *f = h2_menu.file;

	return f->key_count == H2_MENU_KEYBOARD_KEYS && !strcmp(f->keys[0x24].id, "backspace") && !strcmp(f->keys[0x28].id, "done") &&
		!strcmp(f->keys[0x29].id, "shift");
}

/* a key the screen does not show: the symbols' keys of 0x2B and 0x2C - the
Xbox hides them for a name, as its letters and digits are all a name may
hold, and shows their others, 0x2D and 0x2E, in their place - */
static boolean h2_menu_keyboard_key_hidden(long key)
{
	return h2_menu_keyboard_xbox_keys() && (key == 0x2B || key == 0x2C);
}

/* the selected name let go of: empty, the cursor at its start */
static void h2_menu_keyboard_unselect(void)
{
	if (!h2_menu_keyboard.selected)
		return;
	h2_menu_keyboard.code[0] = 0;
	h2_menu_keyboard.cursor = 0;
	h2_menu_keyboard.selected = FALSE;
}

/* the cursor kept in the text */
static long h2_menu_keyboard_cursor(void)
{
	long length = (long)strlen(h2_menu_keyboard.code);

	if (h2_menu_keyboard.cursor < 0 || h2_menu_keyboard.cursor > length)
		h2_menu_keyboard.cursor = length;
	return h2_menu_keyboard.cursor;
}

/* BACKSPACE (X): the character before the cursor gone - a selected name all of it - */
static void h2_menu_keyboard_backspace(void)
{
	long cursor;

	h2_menu_sound(_h2_menu_sound_back);
	if (h2_menu_keyboard.selected)
	{
		h2_menu_keyboard_unselect();
		return;
	}
	cursor = h2_menu_keyboard_cursor();
	if (cursor > 0)
	{
		memmove(h2_menu_keyboard.code + cursor - 1, h2_menu_keyboard.code + cursor, strlen(h2_menu_keyboard.code + cursor) + 1);
		h2_menu_keyboard.cursor = cursor - 1;
	}
	h2_menu_keyboard.hint[0] = 0;
}

/* the arrows (and the triggers): the cursor a character left or right */
static void h2_menu_keyboard_move_cursor(long direction)
{
	long cursor = h2_menu_keyboard_cursor();

	h2_menu_keyboard.selected = FALSE;
	if (direction > 0 && h2_menu_keyboard.code[cursor])
		h2_menu_keyboard.cursor = cursor + 1;
	else if (direction < 0 && cursor > 0)
		h2_menu_keyboard.cursor = cursor - 1;
	h2_menu_sound(_h2_menu_sound_cursor);
}

/* c typed at the cursor */
static void h2_menu_keyboard_insert(char c)
{
	long cursor;

	h2_menu_keyboard_unselect();
	cursor = h2_menu_keyboard_cursor();
	memmove(h2_menu_keyboard.code + cursor + 1, h2_menu_keyboard.code + cursor, strlen(h2_menu_keyboard.code + cursor) + 1);
	h2_menu_keyboard.code[cursor] = c;
	h2_menu_keyboard.cursor = cursor + 1;
	h2_menu_keyboard.hint[0] = 0;
}

/* (the PC's keys this screen's text while a name is typed: the letters type
and only the arrows, Enter and Escape move or leave - xinput_sdl.c's
typing_gamepad -; let go of once it is not up) */
void platform_text_field(int typing);

static void h2_menu_keyboard_typing(boolean typing)
{
	if (typing == h2_menu_keyboard.typing)
		return;
	h2_menu_keyboard.typing = typing;
	platform_text_field(typing);
}

static void h2_menu_keyboard_type(char c)
{
	size_t length = strlen(h2_menu_keyboard.code);

	if (h2_menu_keyboard.naming)
	{
		/* (a name's letters, digits and spaces only, as the Xbox's profile
		names hold - its keyboard's check of them -) */
		if (!isalnum((unsigned char)c) && c != ' ')
		{
			h2_menu_sound(_h2_menu_sound_error);
			return;
		}
		if (h2_menu_keyboard.selected)
			length = 0;
		/* (CLAN's: a clan's name, its tag, a handle - h2_menu_clans.inc -;
		else a profile name's length) */
		if ((long)length >= (h2_menu_clans_keyboard_most() ? h2_menu_clans_keyboard_most() :
			MAXIMUM_PLAYER_PROFILE_NAME_LENGTH - 1))
		{
			h2_menu_sound(_h2_menu_sound_error);
			return;
		}
		h2_menu_keyboard_insert(c);
		return;
	}
	c = h2_menu_code_character(c);
	if (!c)
	{
		snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", "Codes don't use 0, 1, I or O");
		h2_menu_sound(_h2_menu_sound_error);
		return;
	}
	if (length >= 8)
	{
		h2_menu_sound(_h2_menu_sound_error);
		return;
	}
	h2_menu_keyboard_insert(c);
}

static void h2_menu_keyboard_open(void)
{
	long k;

	memset(h2_menu_keyboard.code, 0, sizeof(h2_menu_keyboard.code));
	h2_menu_keyboard.naming = FALSE;
	h2_menu_keyboard.capitals = h2_menu_keyboard.shifted = FALSE;
	h2_menu_keyboard.then_browse = FALSE;
	h2_menu_social.adding = FALSE;
	h2_menu_clans.typing = 0;
	h2_menu_keyboard.cursor = 0;
	h2_menu_keyboard.selected = FALSE;
	snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", "Type the host's code, then DONE");
	h2_menu_open(H2_MENU_SCREEN_KEYBOARD);
	/* (the focus on DONE, as the Xbox's keyboard opens; else its first letter) */
	h2_menu.focus[H2_MENU_SCREEN_KEYBOARD] = 0;
	if (h2_menu_keyboard_xbox_keys())
	{
		h2_menu.focus[H2_MENU_SCREEN_KEYBOARD] = 0x28;
		return;
	}
	for (k = 0; k < h2_menu.file->key_count; k++)
	{
		if (h2_menu_key_character(h2_menu.file->keys[k].id) && !isdigit((unsigned char)h2_menu_key_character(h2_menu.file->keys[k].id)))
		{
			h2_menu.focus[H2_MENU_SCREEN_KEYBOARD] = k;
			break;
		}
	}
}

/* the error dialog over Xbox Live, saying text */
static void h2_menu_error_open(char const *text)
{
	snprintf(h2_menu_keyboard.error, sizeof(h2_menu_keyboard.error), "%s", text);
	platform_log("h2 menu: error: %s", text);
	h2_menu_sound(_h2_menu_sound_error);
	h2_menu_open(H2_MENU_SCREEN_ERROR);
}

void h2_menu_join_refused(char const *text);

/* (h2_party.c) the error dialog with a party's line, over the screen up */
void h2_menu_party_error(char const *text)
{
	if (h2_menu.loaded && h2_menu_scene() && !h2_menu.leaving)
		h2_menu_error_open(text);
	else
		h2_menu_join_refused(text);
}

/* (h2_party.c) a question of the party's own words in the choice dialog's
look, over the screen up: 1 if asked */
int h2_menu_party_ask(char const *title, char const *message, char const *yes, char const *no,
	void (*chosen)(void), void (*other)(void))
{
	struct h2_menu_file_screen *screen = &h2_menu.file->screens[H2_MENU_SCREEN_CONFIRM];

	if (!h2_menu.loaded || !h2_menu_scene() || h2_menu.leaving || h2_menu_screen() == H2_MENU_SCREEN_CONFIRM)
		return 0;
	snprintf(screen->header, sizeof(screen->header), "%s", title);
	snprintf(screen->items[0], H2_MENU_WORDS, "%s", yes);
	snprintf(screen->items[1], H2_MENU_WORDS, "%s", no);
	snprintf(screen->item_ids[0], 96, "%s", "confirm_first");
	snprintf(screen->item_ids[1], 96, "%s", "confirm_second");
	screen->descriptions[0][0] = screen->descriptions[1][0] = 0;
	screen->item_count = 2;
	snprintf(h2_menu_confirm.message, sizeof(h2_menu_confirm.message), "%s", message);
	h2_menu_confirm.chosen = chosen;
	h2_menu_confirm.other = other;
	platform_log("h2 menu: asked: %s", title);
	h2_menu_open(H2_MENU_SCREEN_CONFIRM);
	/* (the first answer focused: an invite's Join Party) */
	h2_menu.focus[H2_MENU_SCREEN_CONFIRM] = 0;
	return 1;
}

/* (h2_workshop_join.c) a question of the game's own in the choice dialog's
look, with up to three answers (words), over the screen up: 1 if asked,
0 when the menu can't show it now (asked again later) */
int h2_menu_choice_open(char const *title, char const *message, char const *const *words, int count)
{
	struct h2_menu_file_screen *screen;
	int k;

	if (!h2_menu.loaded || !h2_menu.file || !h2_menu_scene() || h2_menu.leaving || h2_menu.lobby_loading ||
		count < 1 || count > 3)
	{
		return 0;
	}
	/* (one already up: its words changed in place) */
	if (h2_menu_screen() == H2_MENU_SCREEN_CONFIRM && !h2_menu_choice.open)
		return 0;
	screen = &h2_menu.file->screens[H2_MENU_SCREEN_CONFIRM];
	snprintf(screen->header, sizeof(screen->header), "%s", title);
	for (k = 0; k < count; k++)
	{
		snprintf(screen->items[k], H2_MENU_WORDS, "%s", words[k]);
		snprintf(screen->item_ids[k], 96, "choice_%d", k);
		screen->descriptions[k][0] = 0;
	}
	screen->item_count = (short)count;
	/* (every answer shown: the dialog's list holds two rows, and has room for a third) */
	if (screen->list_visible > 0 && screen->list_visible < screen->item_count)
		screen->list_visible = (short)screen->item_count;
	snprintf(h2_menu_confirm.message, sizeof(h2_menu_confirm.message), "%s", message);
	h2_menu_confirm.chosen = h2_menu_confirm.other = NULL;
	h2_menu_choice.count = count;
	h2_menu_choice.answer = NONE;
	if (!h2_menu_choice.open || h2_menu_screen() != H2_MENU_SCREEN_CONFIRM)
	{
		h2_menu_choice.open = TRUE;
		platform_log("h2 menu: asked: %s", title);
		h2_menu_open(H2_MENU_SCREEN_CONFIRM);
	}
	h2_menu.focus[H2_MENU_SCREEN_CONFIRM] = 0;
	return 1;
}

int h2_menu_choice_answer(void)
{
	/* (the dialog gone without an answer - the main menu loaded again under
	it -: the last answer's) */
	if (h2_menu_choice.open && (!h2_menu.loaded || h2_menu.depth < 1 || h2_menu_screen() != H2_MENU_SCREEN_CONFIRM))
	{
		h2_menu_choice.open = FALSE;
		h2_menu_choice.answer = h2_menu_choice.count;
	}
	return h2_menu_choice.open ? NONE : h2_menu_choice.answer;
}

void h2_menu_choice_text(char const *message)
{
	if (h2_menu_choice.open)
		snprintf(h2_menu_confirm.message, sizeof(h2_menu_confirm.message), "%s", message);
}

void h2_menu_choice_close(void)
{
	if (h2_menu_choice.open && h2_menu.depth > 0 && h2_menu_screen() == H2_MENU_SCREEN_CONFIRM)
	{
		h2_menu_choice.open = FALSE;
		h2_menu_back();
	}
	h2_menu_choice.open = FALSE;
	h2_menu_choice.answer = NONE;
}

/* (XBOX LIVE's X) the PARTY dialog, in CAMPAIGN OPTIONS' look */
static void h2_menu_party_open(void)
{
	h2_menu_dialog = _h2_menu_dialog_party;
	h2_menu_party_from_friends = FALSE;
	h2_menu.focus[H2_MENU_SCREEN_CAMPAIGN_OPTIONS] = 0;
	h2_menu_sound(_h2_menu_sound_forward);
	h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
}

/* (halo2_mode.c) a join refused before its game started - the host's files
not the player's -: the error dialog over Xbox Live says why, now if the
main menu is up, else as it next comes up */
void h2_menu_join_refused(char const *text)
{
	snprintf(h2_menu_keyboard.error, sizeof(h2_menu_keyboard.error), "%s", text);
	/* (refused in a game - the host's build another, h2_net_stamp.c -: the
	dialog when the main menu is back, as the main menu's load would close
	one opened now; and when the main menu is to be loaded again - the
	game's end just seen, scenario_index NONE -, whose load would close it) */
	if (h2_menu.loaded && !h2_menu.lobby_loading && main_menu_is_active() && h2_menu.scenario_index != NONE)
	{
		h2_menu.stack[0] = H2_MENU_SCREEN_MAIN;
		h2_menu.stack[1] = H2_MENU_SCREEN_LIVE;
		h2_menu.stack[2] = H2_MENU_SCREEN_ERROR;
		h2_menu.depth = 3;
		h2_menu.closing = NONE;
		h2_menu.focus_time = h2_menu.open_time = system_milliseconds();
		h2_menu_sound(_h2_menu_sound_error);
		platform_log("h2 menu: error: %s", text);
	}
	else
		h2_menu.reopen = H2_MENU_SCREEN_ERROR;
}

/* DONE: the code joined (this engine's join, as Quick Match's), or why not */
static void h2_menu_keyboard_done(void)
{
	char code[16];

	if (h2_menu_clans_keyboard_done())
		return;
	if (h2_menu_keyboard.naming && h2_menu_social.adding)
	{
		char handle[sizeof(h2_menu_keyboard.code)];
		size_t length = strlen(h2_menu_keyboard.code);

		while (length > 0 && h2_menu_keyboard.code[length - 1] == ' ')
			h2_menu_keyboard.code[--length] = 0;
		snprintf(handle, sizeof(handle), "%s", h2_menu_keyboard.code[0] == '@' ? h2_menu_keyboard.code + 1 : h2_menu_keyboard.code);
		/* (handles are lowercase; the keyboard capitalizes a name's first
		letter) */
		for (length = 0; handle[length]; length++)
			handle[length] = (char)tolower((unsigned char)handle[length]);
		if (!handle[0])
		{
			snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", "Enter a handle");
			h2_menu_sound(_h2_menu_sound_error);
			return;
		}
		h2_menu_social.adding = FALSE;
		h2_menu_back();
		platform_log("h2 menu: friends: a friend request to %s", handle);
		h2_menu_social_act(DELTA_SOCIAL_ACT_ADD, handle);
		return;
	}
	if (h2_menu_keyboard.naming)
	{
		size_t length = strlen(h2_menu_keyboard.code);
		long index = player_models_first_profile();

		while (length > 0 && h2_menu_keyboard.code[length - 1] == ' ')
			h2_menu_keyboard.code[--length] = 0;
		if (!h2_menu_keyboard.code[0])
		{
			snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", "Enter a name");
			h2_menu_sound(_h2_menu_sound_error);
			return;
		}
		if (index != NONE && title_profile_set(index, TITLE_PROFILE_HALO2, "name", h2_menu_keyboard.code))
			h2_menu_name_this_run[0] = 0;
		else
			snprintf(h2_menu_name_this_run, sizeof(h2_menu_name_this_run), "%s", h2_menu_keyboard.code);
		platform_log("h2 menu: Halo 2's profile named %s (%s)", h2_menu_keyboard.code,
			h2_menu_name_this_run[0] ? "no profile: this run" : "kept");
		h2_menu_sound(_h2_menu_sound_forward);
		h2_menu_keyboard_typing(FALSE);
		h2_menu_back();
		if (h2_menu_keyboard.then_browse)
		{
			h2_menu_keyboard.then_browse = FALSE;
			h2_menu_squad_open_online();
		}
		return;
	}
	if (strlen(h2_menu_keyboard.code) != 8)
	{
		snprintf(h2_menu_keyboard.hint, sizeof(h2_menu_keyboard.hint), "%s", "Codes are 8 characters");
		h2_menu_sound(_h2_menu_sound_error);
		return;
	}
	h2_menu_keyboard_typing(FALSE);
	snprintf(code, sizeof(code), "%.4s-%.4s", h2_menu_keyboard.code, h2_menu_keyboard.code + 4);
	platform_log("h2 menu: joining the code %s", code);
	h2_menu_sound(_h2_menu_sound_forward);
	h2_menu.game_kind = 2;
	h2_menu_keyboard.looking_up = TRUE;
	h2_menu_keyboard.looked_up_at = system_milliseconds();
	network_test_request_join_code(code);
	h2_menu.leaving = TRUE;
	h2_menu.returning = TRUE;
	h2_menu.away = FALSE;
	main_goto_main_menu();
}

static void h2_menu_keyboard_press(long key)
{
	char const *id = h2_menu.file->keys[key].id;
	char c = h2_menu_key_character(id);

	if (c)
	{
		h2_menu_sound(_h2_menu_sound_cursor);
		if (h2_menu_keyboard.naming && c >= 'a' && c <= 'z' && h2_menu_keyboard.capitals != h2_menu_keyboard.shifted)
			c = (char)(c - 'a' + 'A');
		h2_menu_keyboard.shifted = FALSE;
		h2_menu_keyboard_type(c);
	}
	else if (h2_menu_keyboard.naming && !strcmp(id, "space") && (h2_menu_keyboard.code[0] || h2_menu_keyboard.selected))
	{
		h2_menu_sound(_h2_menu_sound_cursor);
		/* (a selected name: SPACE lets it go, no leading space) */
		if (h2_menu_keyboard.selected)
			h2_menu_keyboard_unselect();
		else
			h2_menu_keyboard_type(' ');
	}
	else if (h2_menu_keyboard.naming && (!strcmp(id, "caps_lock") || !strcmp(id, "shift")))
	{
		/* (the Xbox's: SHIFT for one letter lets CAPS LOCK go, CAPS LOCK lets
		SHIFT go - one of them lit at a time -; the keys' letters follow) */
		h2_menu_sound(_h2_menu_sound_cursor);
		if (!strcmp(id, "caps_lock"))
			h2_menu_keyboard.capitals = !h2_menu_keyboard.capitals, h2_menu_keyboard.shifted = FALSE;
		else
			h2_menu_keyboard.shifted = !h2_menu_keyboard.shifted, h2_menu_keyboard.capitals = FALSE;
	}
	else if (!strcmp(id, "cancel"))
	{
		h2_menu_sound(_h2_menu_sound_back);
		h2_menu_keyboard_typing(FALSE);
		h2_menu_back();
	}
	else if (!strcmp(id, "backspace"))
		h2_menu_keyboard_backspace();
	else if (!strcmp(id, "left_arrow"))
		h2_menu_keyboard_move_cursor(-1);
	else if (!strcmp(id, "right_arrow"))
		h2_menu_keyboard_move_cursor(1);
	else if (!strcmp(id, "done"))
		h2_menu_keyboard_done();
}

/* the key nearest the focused one in a direction (dx, dy: Halo 2's units,
y up), the focused one if none */
static long h2_menu_key_toward(long from, int dx, int dy)
{
	struct h2_menu_file const *f = h2_menu.file;
	real cx = 0.5f * (f->keys[from].bounds[1] + f->keys[from].bounds[3]), cy = 0.5f * (f->keys[from].bounds[0] + f->keys[from].bounds[2]);
	real best_score = 1.0e9f;
	long best = from, k;

	for (k = 0; k < f->key_count; k++)
	{
		real x = 0.5f * (f->keys[k].bounds[1] + f->keys[k].bounds[3]) - cx;
		real y = 0.5f * (f->keys[k].bounds[0] + f->keys[k].bounds[2]) - cy;
		real along = x * dx + y * dy, across = dx ? (real)fabs(y) : (real)fabs(x), score;

		if (k == from || along <= 1.0f)
			continue;
		score = along + 3.0f * across;
		if (score < best_score)
			best_score = score, best = k;
	}
	return best;
}

static void h2_menu_keyboard_update(unsigned long now)
{
	/* (the PC's keys typed as they are: the letters and digits, Backspace,
	Enter DONE) */
	static struct { short key; char c; } const typed[] =
	{
		{ _key_q, 'q' }, { _key_w, 'w' }, { _key_e, 'e' }, { _key_r, 'r' }, { _key_t, 't' }, { _key_y, 'y' }, { _key_u, 'u' },
		{ _key_p, 'p' }, { _key_a, 'a' }, { _key_s, 's' }, { _key_d, 'd' }, { _key_f, 'f' }, { _key_g, 'g' }, { _key_h, 'h' },
		{ _key_j, 'j' }, { _key_k, 'k' }, { _key_l, 'l' }, { _key_z, 'z' }, { _key_x, 'x' }, { _key_c, 'c' }, { _key_v, 'v' },
		{ _key_b, 'b' }, { _key_n, 'n' }, { _key_m, 'm' }, { _key_2, '2' }, { _key_3, '3' }, { _key_4, '4' }, { _key_5, '5' },
		{ _key_6, '6' }, { _key_7, '7' }, { _key_8, '8' }, { _key_9, '9' }, { _key_i, 'i' }, { _key_o, 'o' }, { _key_1, '1' },
		{ _key_0, '0' }, { _key_backspace, 8 },
	};
	long *focus = &h2_menu.focus[H2_MENU_SCREEN_KEYBOARD];
	long k, next = *focus;

	/* (a name: the PC's keys as they type - capitals, spaces, marks -; Enter
and Escape the screen's own) */
	if (h2_menu_keyboard.naming)
	{
		struct key_stroke key;

		while (input_get_key(&key))
		{
			if (key.key_code == _key_backspace)
				h2_menu_keyboard_backspace();
			else if ((unsigned char)key.ascii_code >= ' ' && (unsigned char)key.ascii_code <= '~' &&
				(key.ascii_code != ' ' || (h2_menu_keyboard.code[0] && !h2_menu_keyboard.selected)))
			{
				h2_menu_keyboard_type(key.ascii_code);
			}
		}
	}
	for (k = 0; k < (long)NUMBEROF(typed) && !h2_menu_keyboard.naming; k++)
	{
		boolean down = input_key_is_down(typed[k].key);

		if (down && !h2_menu_keyboard.held_keys[k])
		{
			if (typed[k].c == 8)
				h2_menu_keyboard_backspace();
			else
				h2_menu_keyboard_type(typed[k].c);
		}
		h2_menu_keyboard.held_keys[k] = down;
	}
	/* (X: backspace, as the Xbox's - its key shows it) */
	if (h2_menu_pressed(_h2_menu_x, now))
		h2_menu_keyboard_backspace();
	/* (the triggers: the cursor left and right, as the Xbox's) */
	{
		struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
		static boolean triggers_were[2];
		boolean triggers[2];

		triggers[0] = pad && pad->buttons[_gamepad_analog_button_left_trigger];
		triggers[1] = pad && pad->buttons[_gamepad_analog_button_right_trigger];
		if (triggers[0] && !triggers_were[0])
			h2_menu_keyboard_move_cursor(-1);
		if (triggers[1] && !triggers_were[1])
			h2_menu_keyboard_move_cursor(1);
		triggers_were[0] = triggers[0], triggers_were[1] = triggers[1];
	}
	if (h2_menu_keyboard_xbox_keys() && *focus >= 0 && *focus < H2_MENU_KEYBOARD_KEYS)
	{
		/* (the Xbox's grid: a step to the next other key that way, round at
		the ends, past the hidden ones) */
		static int const steps[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
		static short const directions[4] = { _h2_menu_up, _h2_menu_down, _h2_menu_left, _h2_menu_right };
		long d;

		for (d = 0; d < 4; d++)
		{
			long row = -1, column = -1, r, c, tries;
			char from;

			if (!h2_menu_pressed(directions[d], now))
				continue;
			/* (the focused key's place: its first in the grid) */
			for (r = 0; r < 5 && row < 0; r++)
			{
				for (c = 0; c < 11; c++)
				{
					if (h2_menu_keyboard_grid[r][c] == *focus)
					{
						row = r, column = c;
						break;
					}
				}
			}
			if (row < 0)
				row = 4, column = 10;
			from = h2_menu_keyboard_grid[row][column];
			for (tries = 0; tries < 22; tries++)
			{
				row = (row + steps[d][0] + 5) % 5;
				column = (column + steps[d][1] + 11) % 11;
				if (h2_menu_keyboard_grid[row][column] != from && !h2_menu_keyboard_key_hidden(h2_menu_keyboard_grid[row][column]))
					break;
			}
			next = h2_menu_keyboard_grid[row][column];
		}
	}
	else
	{
		if (h2_menu_pressed(_h2_menu_up, now))
			next = h2_menu_key_toward(*focus, 0, 1);
		if (h2_menu_pressed(_h2_menu_down, now))
			next = h2_menu_key_toward(*focus, 0, -1);
		if (h2_menu_pressed(_h2_menu_left, now))
			next = h2_menu_key_toward(*focus, -1, 0);
		if (h2_menu_pressed(_h2_menu_right, now))
			next = h2_menu_key_toward(*focus, 1, 0);
	}
	if (next != *focus)
	{
		*focus = next;
		h2_menu.focus_time = now;
		h2_menu_sound(_h2_menu_sound_cursor);
	}
	if (h2_menu_pressed(_h2_menu_accept, now))
	{
		/* (Enter on the PC's keyboard - and Start, as the Xbox's -: DONE,
		whatever the focus) */
		struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;

		if (input_key_is_down(_key_return) || (pad && pad->buttons[_gamepad_binary_button_start]))
			h2_menu_keyboard_done();
		else if (*focus >= 0 && *focus < h2_menu.file->key_count)
			h2_menu_keyboard_press(*focus);
	}
	if (!h2_menu.leaving && h2_menu_pressed(_h2_menu_back, now))
	{
		/* (B: nothing kept - the name as it was -, as the Xbox's) */
		h2_menu_sound(_h2_menu_sound_back);
		h2_menu_keyboard_typing(FALSE);
		h2_menu_back();
	}
}

/* (at this engine's menus, a code joined from Halo 2's: its lookup failed -
"no game has code ..." - its join let go and Halo 2's menu again, the
error dialog over Xbox Live saying why) */
static short h2_menu_client_state(void);

static void h2_menu_code_watch(void)
{
	char status[256];

	if (!h2_menu_keyboard.looking_up)
		return;
	char dashed[16];
	boolean ours, lost;

	status[0] = 0;
	p2p_status(status, sizeof(status));
	snprintf(dashed, sizeof(dashed), "%.4s-%.4s", h2_menu_keyboard.code, h2_menu_keyboard.code + 4);
	/* (this code's - not an earlier status left -: found, or not) */
	ours = strstr(status, dashed) != NULL;
	lost = ours && (strstr(status, "no game has code") || strstr(status, "cannot reach the signalling"));
	/* (a game of the browser's - no code -: gone from the listings) */
	if (!h2_menu_keyboard.code[0])
		lost = p2p_lobby_join_state() == P2P_LOBBY_JOIN_GONE;
	/* (reached: Halo 2's lobby; or a minute and a half with no answer and
	no host reached - Online never connected -) */
	/* (and a game in progress joined at once: its client in the game) */
	if (h2_menu.lobby || h2_menu_client_state() >= 2)
	{
		h2_menu_keyboard.looking_up = FALSE;
		return;
	}
	if (lost || (system_milliseconds() - h2_menu_keyboard.looked_up_at > 90000 && !strstr(status, "connected to")))
	{
		h2_menu_keyboard.looking_up = FALSE;
		network_test_request_cancel();
		snprintf(h2_menu_keyboard.error, sizeof(h2_menu_keyboard.error), "%s",
			lost && !h2_menu_keyboard.code[0] ? "That game has ended." :
			lost && strstr(status, "no game has code") ? "No game has that code." :
				"Can't reach the online servers.");
		platform_log("h2 menu: the code joined from Halo 2's menu: %s", status[0] ? status : "no answer");
		/* (Halo 2's menu again, at its error dialog over Xbox Live) */
		h2_menu.returning = h2_menu.away = FALSE;
		h2_menu.asked = FALSE;
		h2_menu.scenario_index = NONE;
		h2_menu.reopen = H2_MENU_SCREEN_ERROR;
	}
}

/* ---- OptiMatch: the live game browser - internet play's public games of
Halo 2 (p2p_lobby.c's listings, NETWORK_WIRE_STAMP_HALO2), its rows made
from them each second; one chosen joined, as the server browser joins it */

static struct
{
	unsigned long refreshed;
	boolean said_empty;
	long listed;
	struct p2p_lobby_entry entries[H2_MENU_MAXIMUM_ITEMS];
} h2_menu_browser;

static void h2_menu_browser_fill(unsigned long now)
{
	struct h2_menu_file_screen *screen = &h2_menu.file->screens[H2_MENU_SCREEN_BROWSER];
	struct p2p_lobby_entry entry;
	char focused[96];
	long count = 0, index;

	if (now - h2_menu_browser.refreshed < 1000 && h2_menu_browser.refreshed)
		return;
	h2_menu_browser.refreshed = now | 1;
	snprintf(focused, sizeof(focused), "%s", h2_menu.focus[H2_MENU_SCREEN_BROWSER] < screen->item_count ?
		screen->item_ids[h2_menu.focus[H2_MENU_SCREEN_BROWSER]] : "");
	p2p_lobby_browse(TRUE);
	for (index = 0; count < H2_MENU_MAXIMUM_ITEMS && p2p_lobby_entry((int)index, &entry); index++)
	{
		/* (Halo 2's games only: a Halo CE game is the classic browser's) */
		if (!entry.halo2 || entry.own)
			continue;
		h2_menu_browser.entries[count] = entry;
		snprintf(screen->items[count], H2_MENU_WORDS, "%.22s  %.18s  %d/%d%s%s%s", entry.name, entry.map, entry.players,
			entry.maximum, entry.files[0] ? "  " : "", entry.files, !entry.compatible ? "  Can't join" : entry.locked ?
			"  Password" : "");
		snprintf(screen->item_ids[count], sizeof(screen->item_ids[count]), "%s", entry.id);
		snprintf(screen->descriptions[count], H2_MENU_DESCRIPTION, "%s. %s", entry.rules, entry.players_line);
		count++;
	}
	if (count != h2_menu_browser.listed)
	{
		long k;

		platform_log("h2 menu: the game browser: %ld Halo 2 games", count);
		for (k = 0; k < count; k++)
			platform_log("h2 menu: the game browser's row \"%s\"", screen->items[k]);
	}
	h2_menu_browser.listed = count;
	if (!count)
	{
		snprintf(screen->items[0], H2_MENU_WORDS, "%s", "NO GAMES FOUND");
		snprintf(screen->item_ids[0], sizeof(screen->item_ids[0]), "%s", "none");
		screen->descriptions[0][0] = 0;
		count = 1;
	}
	screen->item_count = count;
	h2_menu.focus[H2_MENU_SCREEN_BROWSER] = 0;
	for (index = 0; index < count; index++)
	{
		if (!strcmp(screen->item_ids[index], focused))
			h2_menu.focus[H2_MENU_SCREEN_BROWSER] = index;
	}
}

static char const *h2_menu_browser_column(long item, long column)
{
	static char players[16];
	struct p2p_lobby_entry const *entry;

	if (item < 0 || item >= h2_menu_browser.listed)
		return column == 0 && item == 0 ? h2_menu.file->screens[H2_MENU_SCREEN_BROWSER].items[0] : NULL;
	entry = &h2_menu_browser.entries[item];
	switch (column)
	{
		case 0:
			return entry->name;
		case 1:
			/* (the map's name, as the map select says it: the list gives
			its file's) */
			return h2_menu_map_title(entry->map, FALSE);
		case 2:
			return !entry->compatible ? "can't join" : entry->locked ? "password" : entry->gametype;
		case 4:
			snprintf(players, sizeof(players), "%d/%d", entry->players, entry->maximum);
			return players;
	}
	return NULL;
}

static void h2_menu_browser_open(void)
{
	struct h2_menu_file_screen *screen = &h2_menu.file->screens[H2_MENU_SCREEN_BROWSER];

	h2_menu_browser.refreshed = 0;
	h2_menu_browser.listed = -1;
	screen->item_count = 0;
	h2_menu_browser_fill(system_milliseconds());
	h2_menu_open(H2_MENU_SCREEN_BROWSER);
}

/* a row chosen: its game joined - or why not, Halo 2's error dialog */
static void h2_menu_browser_choose(long item)
{
	struct p2p_lobby_entry const *entry;

	if (item < 0 || item >= h2_menu_browser.listed)
		return;
	entry = &h2_menu_browser.entries[item];
	if (!entry->compatible)
	{
		h2_menu_error_open(entry->rules);
		return;
	}
	if (entry->locked)
	{
		h2_menu_error_open("This game has a password.");
		return;
	}
	platform_log("h2 menu: joining the listed game \"%s\"", entry->name);
	h2_menu.game_kind = 2;
	h2_menu_keyboard.code[0] = 0;
	h2_menu_keyboard.looking_up = TRUE;
	h2_menu_keyboard.looked_up_at = system_milliseconds();
	/* (joined by its invite, as AVAILABLE GAMES joins one: Halo 2 mode's
	shell joins it from this main menu, halo2_mode.c) */
	{
		boolean halo2_mode_join_invite(char const *link, int open);

		if (!halo2_mode_join_invite(entry->id, 0))
			p2p_lobby_join(entry->id, NULL);
	}
	h2_menu.leaving = TRUE;
	h2_menu.returning = TRUE;
	h2_menu.away = FALSE;
	main_goto_main_menu();
}

/* XBOX LIVE's ONLINE GAMES (and OptiMatch without Delta matchmaking): the
game list's Halo 2 games on System Link's screen in its online mode, on
both sets of files, as retail opens the squad browser online too (Kirk's
Halo 2 decompilation, network_session_screens.cpp: the squad browser's
online load). MCC's files have a LIVE GAME BROWSER screen of their own, but
it is Halo 2 Vista's frame alone - no header bar, no button key, its
columns' words, description and map card code Vista drew and the tags
don't hold -, while their NETWORK GAME BROWSER (network_squad_browser) has
Vista's whole frame: the header and button key bars, the column headers
Host | Game Name, Map, Gametype, Variant, Players, Status, the help box and
the map card, which h2_menu_squad_online_fill fills. Its header is the Live
screen's own words there, LIVE GAME BROWSER. The files' Live screen is
opened only when there is no squad browser */
static char h2_menu_squad_header[H2_MENU_WORDS];

static void h2_menu_squad_header_set(boolean online)
{
	struct h2_menu_file_screen *squad = &h2_menu.file->screens[H2_MENU_SCREEN_SQUAD_BROWSER];
	char const *live = h2_menu.file->screens[H2_MENU_SCREEN_BROWSER].header;

	if (!h2_menu_squad_header[0])
		snprintf(h2_menu_squad_header, sizeof(h2_menu_squad_header), "%s", squad->header);
	snprintf(squad->header, sizeof(squad->header), "%s", online && live[0] ? live : h2_menu_squad_header);
}

static void h2_menu_online_games_open(void)
{
	h2_menu.game_kind = 2;
	if (h2_menu.file->screens[H2_MENU_SCREEN_SQUAD_BROWSER].header[0])
	{
		h2_menu_squad_open_online();
		return;
	}
	h2_menu_browser_open();
}

/* ---- System Link's AVAILABLE GAMES: its search, its rows, its join */

/* this menu's search for the LAN's games: this engine's system link
client made, searching (its advertisements heard each frame by the
engine's own idle), and let go */
static void h2_menu_squad_search(boolean on)
{
	if (on && !h2_menu_squad.searching)
	{
		if (global_network_game_server_get())
			dispose_global_network_game_server();
		if (global_network_game_client_get())
			dispose_global_network_game_client();
		h2_menu_squad.searching = create_global_network_game_client();
		/* (the engine's frame hears advertisements for a network client's
		connection alone, main.c: the menu's scene plays on under it - its
		client is searching, no game's -, and is a local game's again once
		the search ends) */
		if (h2_menu_squad.searching)
			game_connection_set(_game_connection_network_client);
		h2_menu_squad.said = NONE;
		platform_log("h2 menu: available games: the system link search %s", h2_menu_squad.searching ? "begun" : "could not begin");
	}
	else if (!on && h2_menu_squad.searching)
	{
		h2_menu_squad.searching = FALSE;
		if (!h2_menu_squad.joining && global_network_game_client_get())
		{
			dispose_global_network_game_client();
			game_connection_set(_game_connection_local);
			platform_log("h2 menu: available games: the system link search ended");
		}
	}
}

/* a row without a game (Create New Game, NO GAMES FOUND, FRIENDS): its
game's words none */
static void h2_menu_squad_row_clear(long row)
{
	h2_menu_squad.games[row] = NONE;
	h2_menu_squad.maps[row][0] = 0;
	h2_menu_squad.type_words[row][0] = 0;
	h2_menu_squad.states[row][0] = 0;
	h2_menu_squad.variants[row][0] = 0;
	h2_menu_squad.players[row][0] = 0;
	h2_menu_squad.details[row][0] = 0;
	h2_menu_squad.icons[row] = H2_MENU_GAME_ICON_UNKNOWN;
	h2_menu_squad.dedicated[row] = FALSE;
}

/* a game row's Gametype words: the file's own for its engine (the Xbox's
kept items), else its icon's name */
static char const *h2_menu_squad_type_words(long engine, short icon)
{
	if (engine >= 0 && engine < 8 && h2_menu_squad.types[engine][0] && icon != H2_MENU_GAME_ICON_JUGGERNAUT &&
		icon != H2_MENU_GAME_ICON_TERRITORIES && icon != H2_MENU_GAME_ICON_HEADHUNTER)
	{
		return h2_menu_squad.types[engine];
	}
	return h2_menu_game_icon_name(icon);
}

/* (the beta's XBOX LIVE, h2_menu_beta: AVAILABLE GAMES made of the game
list's Halo 2 games - halo2_menu_port.h's p2p_lobby_entry -, no Create New
Game; a row chosen joins its game by its invite) */
static struct
{
	boolean on;
	unsigned long refreshed;
	long count;
	struct p2p_lobby_entry entries[H2_MENU_MAXIMUM_ITEMS];
} h2_menu_squad_online;

static long h2_menu_squad_online_fill(struct h2_menu_file_screen *screen)
{
	unsigned long now = system_milliseconds();
	long rows = 0, k;

	if (!h2_menu_squad_online.refreshed || now - h2_menu_squad_online.refreshed >= 1000)
	{
		struct p2p_lobby_entry entry;

		h2_menu_squad_online.refreshed = now | 1;
		h2_menu_squad_online.count = 0;
		p2p_lobby_browse(TRUE);
		for (k = 0; h2_menu_squad_online.count < H2_MENU_MAXIMUM_ITEMS && p2p_lobby_entry((int)k, &entry); k++)
		{
			if (entry.halo2 && !entry.own)
				h2_menu_squad_online.entries[h2_menu_squad_online.count++] = entry;
		}
	}
	for (k = 0; k < h2_menu_squad_online.count; k++)
	{
		struct p2p_lobby_entry const *entry = &h2_menu_squad_online.entries[k];

		short icon = h2_menu_listed_game_icon(entry->engine, entry->gametype);
		char const *type = h2_menu_squad_type_words(entry->engine, icon);

		/* (its files' tag beside its name: MCC, Xbox) */
		snprintf(screen->items[rows], H2_MENU_WORDS, "%s%s%s", entry->name, entry->files[0] ? "  " : "", entry->files);
		snprintf(screen->item_ids[rows], sizeof(screen->item_ids[rows]), "game:%s", entry->id);
		screen->descriptions[rows][0] = 0;
		h2_menu_squad.games[rows] = (short)k;
		h2_menu_squad.icons[rows] = icon;
		h2_menu_squad.dedicated[rows] = entry->dedicated != 0;
		snprintf(h2_menu_squad.maps[rows], sizeof(h2_menu_squad.maps[rows]), "%s", entry->map);
		snprintf(h2_menu_squad.variants[rows], H2_MENU_WORDS, "%s", entry->gametype[0] ? entry->gametype : type);
		snprintf(h2_menu_squad.players[rows], sizeof(h2_menu_squad.players[rows]), "%d/%d", entry->players, entry->maximum);
		if (h2_menu_squad_columns())
		{
			/* (Vista's columns: the game type in its own, the state in Status;
			the map card's lines under its title - Halo 2 Vista's live game
			browser's: the time left and its pings, then the game's state -,
			as far as the list says them: the score to win, the ping measured
			or estimated, teams or not, the host's kind, the state) */
			char score[48], ping[32];

			snprintf(h2_menu_squad.type_words[rows], H2_MENU_WORDS, "%s", type);
			snprintf(h2_menu_squad.states[rows], H2_MENU_WORDS, "%s", !entry->compatible ? "Can't join" : entry->locked ?
				"Password" : entry->players >= entry->maximum && entry->maximum > 0 ? "Full" : "Open");
			score[0] = ping[0] = 0;
			if (entry->score_limit > 0)
				snprintf(score, sizeof(score), "Score to win: %d\n", entry->score_limit);
			if (entry->ping >= 0)
				snprintf(ping, sizeof(ping), "Ping: %s%d\n", entry->ping_estimated ? "~" : "", entry->ping);
			snprintf(h2_menu_squad.details[rows], H2_MENU_DESCRIPTION, "%s%s%s%s\nGame %s", score, ping,
				entry->teams ? "Teams" : "Free for all", entry->dedicated ? ", dedicated server" : "",
				!entry->compatible ? "closed" : entry->locked ? "with a password" : entry->players >= entry->maximum &&
				entry->maximum > 0 ? "full" : "open");
			/* (the help box: why it can't be joined, when it can't; else
			the game in a line - its game type and map, its players, its
			host -, as System Link's says what its row does) */
			if (!entry->compatible && entry->rules[0])
				snprintf(screen->descriptions[rows], H2_MENU_DESCRIPTION, "%s", entry->rules);
			else
				snprintf(screen->descriptions[rows], H2_MENU_DESCRIPTION, "%s on %s. %s, %s.", type,
					h2_menu_map_title(entry->map, FALSE), entry->players_line,
					entry->dedicated ? "on a dedicated server" : "hosted by a player");
		}
		else
		{
			snprintf(h2_menu_squad.type_words[rows], H2_MENU_WORDS, "%s", entry->gametype[0] ? entry->gametype : h2_menu_squad.unknown);
			snprintf(h2_menu_squad.states[rows], H2_MENU_WORDS, "%d/%d%s", entry->players, entry->maximum,
				!entry->compatible ? "  Can't join" : entry->locked ? "  Password" : "");
		}
		rows++;
	}
	/* (none: Vista's screen says so with its own line, h2_menu_draw_screen;
	the Xbox's a row) */
	if (!rows && !h2_menu_squad_columns())
	{
		snprintf(screen->items[0], H2_MENU_WORDS, "%s", "NO GAMES FOUND");
		snprintf(screen->item_ids[0], sizeof(screen->item_ids[0]), "%s", "none");
		screen->descriptions[0][0] = 0;
		h2_menu_squad_row_clear(0);
		rows = 1;
	}
	/* (Delta matchmaking: QUICK MATCH, on a site with Halo 2 playlists -
	h2_match.c -, as XBOX LIVE's own first row) */
	if (rows < H2_MENU_MAXIMUM_ITEMS && h2_match_available())
	{
		snprintf(screen->items[rows], H2_MENU_WORDS, "%s", "QUICK MATCH");
		snprintf(screen->item_ids[rows], sizeof(screen->item_ids[rows]), "%s", "delta_quickmatch");
		snprintf(screen->descriptions[rows], H2_MENU_DESCRIPTION, "%s", h2_match_line());
		h2_menu_squad_row_clear(rows);
		rows++;
	}
	/* (Delta: the profile's FRIENDS last, how many are on in its name;
	ark_halo2.c) */
	if (rows < H2_MENU_MAXIMUM_ITEMS)
	{
		struct delta_social_summary summary;

		delta_social_summarize(&summary);
		if (summary.state == DELTA_SERVICE_OK && summary.friends)
			snprintf(screen->items[rows], H2_MENU_WORDS, "%s (%d ONLINE)", h2_menu_words("FRIENDS"), summary.online);
		else
			snprintf(screen->items[rows], H2_MENU_WORDS, "%s", h2_menu_words("FRIENDS"));
		snprintf(screen->item_ids[rows], sizeof(screen->item_ids[rows]), "%s", "delta_friends");
		delta_social_summary_line(&summary, screen->descriptions[rows], H2_MENU_DESCRIPTION);
		h2_menu_squad_row_clear(rows);
		rows++;
	}
	return rows;
}

static void h2_menu_squad_ascii(wchar_t const *from, char *to, long size)
{
	long c;

	for (c = 0; c < size - 1 && c < 16 && from[c]; c++)
		to[c] = from[c] >= 32 && from[c] < 127 ? (char)from[c] : '?';
	to[c] = 0;
}

/* the screen's rows made again: Create New Game, then the search's games */
static void h2_menu_squad_fill(void)
{
	struct h2_menu_file_screen *screen = &h2_menu.file->screens[H2_MENU_SCREEN_SQUAD_BROWSER];
	struct network_game_client *client = global_network_game_client_get();
	char focused[96];
	long rows = 0, k;

	/* (the words the make kept as items, h2_menu_make.c's table: taken once) */
	if (!h2_menu_squad.kept)
	{
		static char const *const types[] = { "unknown", "capture_the_flag", "slayer", "oddball", "koth", "race", "assault", "unknown" };

		h2_menu_squad.kept = TRUE;
		for (k = 0; k < screen->item_count; k++)
		{
			char const *id = screen->item_ids[k];
			long j;

			if (!strcmp(id, "create_new_game"))
				snprintf(h2_menu_squad.create, H2_MENU_WORDS, "%s", screen->items[k]);
			else if (!strcmp(id, "idle_open"))
				snprintf(h2_menu_squad.open, H2_MENU_WORDS, "%s", screen->items[k]);
			else if (!strcmp(id, "ingame_open"))
				snprintf(h2_menu_squad.playing, H2_MENU_WORDS, "%s", screen->items[k]);
			else if (!strcmp(id, "none_closed"))
				snprintf(h2_menu_squad.closed, H2_MENU_WORDS, "%s", screen->items[k]);
			if (!strcmp(id, "unknown"))
				snprintf(h2_menu_squad.unknown, H2_MENU_WORDS, "%s", screen->items[k]);
			for (j = 0; j < (long)NUMBEROF(types); j++)
			{
				if (!strcmp(id, types[j]))
					snprintf(h2_menu_squad.types[j], H2_MENU_WORDS, "%s", screen->items[k]);
			}
		}
	}
	snprintf(focused, sizeof(focused), "%s", h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER] < screen->item_count ?
		screen->item_ids[h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER]] : "");
	if (h2_menu_squad_online.on)
	{
		/* (the list's first games come: the focus on the first, not left on
		FRIENDS, the one row there was) */
		long had_games = h2_menu_squad_game_rows();

		rows = h2_menu_squad_online_fill(screen);
		h2_menu_squad.rows = rows;
		if (!had_games && h2_menu_squad_game_rows())
			focused[0] = 0, h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER] = 0;
		if (rows != h2_menu_squad.said)
		{
			h2_menu_squad.said = rows;
			platform_log("h2 menu: available games: %ld on the game list", h2_menu_squad_online.count);
		}
		goto filled;
	}
	/* (MCC's browser has no words on its create row: the Xbox's) */
	snprintf(screen->items[0], H2_MENU_WORDS, "%s", h2_menu_squad.create[0] ? h2_menu_squad.create : "Create New Game");
	snprintf(screen->item_ids[0], sizeof(screen->item_ids[0]), "%s", "create_new_game");
	screen->descriptions[0][0] = 0;
	h2_menu_squad_row_clear(0);
	rows = 1;
	if (client && h2_menu_squad.searching)
	{
		struct h2_menu_advertised_game *games = (struct h2_menu_advertised_game *)network_game_client_get_available_games(client);

		for (k = 0; k < H2_MENU_SQUAD_GAMES && rows < H2_MENU_MAXIMUM_ITEMS; k++)
		{
			struct h2_menu_advertised_game *game = &games[k];
			char const *name;
			boolean playing;

			/* (Halo 2's games alone: each title its own list, titles.h) */
			if (!network_game_client_advertised_game_is_valid((struct network_advertised_game *)game) ||
				!network_game_client_advertised_game_own_title(client, (struct network_advertised_game const *)game))
				continue;
			playing = network_game_client_advertised_game_in_progress(client, (struct network_advertised_game const *)game);
			h2_menu_squad_ascii(game->game_name, screen->items[rows], H2_MENU_WORDS);
			snprintf(screen->item_ids[rows], sizeof(screen->item_ids[rows]), "game:%s", screen->items[rows]);
			screen->descriptions[rows][0] = 0;
			h2_menu_squad.games[rows] = (short)k;
			name = strrchr(game->map_name, '\\');
			snprintf(h2_menu_squad.maps[rows], sizeof(h2_menu_squad.maps[rows]), "%s", name ? name + 1 : game->map_name);
			snprintf(h2_menu_squad.type_words[rows], H2_MENU_WORDS, "%s", game->engine_type >= 0 && game->engine_type < 8 &&
				h2_menu_squad.types[game->engine_type][0] ? h2_menu_squad.types[game->engine_type] : h2_menu_squad.unknown);
			snprintf(h2_menu_squad.states[rows], H2_MENU_WORDS, "%s", !game->open ? h2_menu_squad.closed : playing ?
				h2_menu_squad.playing : h2_menu_squad.open);
			/* (Vista's columns: the players, the game type's icon; the LAN's
			advertisement names no variant) */
			h2_menu_squad.icons[rows] = h2_menu_listed_game_icon(game->engine_type, game->oddball_variant ? "juggernaut" : "");
			h2_menu_squad.dedicated[rows] = FALSE;
			h2_menu_squad.variants[rows][0] = 0;
			h2_menu_squad.details[rows][0] = 0;
			snprintf(h2_menu_squad.players[rows], sizeof(h2_menu_squad.players[rows]), "%u/%d", (unsigned)game->player_count,
				game->maximum_player_count);
			if (h2_menu_squad_columns())
			{
				if (!h2_menu_squad.states[rows][0])
					snprintf(h2_menu_squad.states[rows], H2_MENU_WORDS, "%s", !game->open ? "Closed" : playing ? "In game" : "Open");
				if (!h2_menu_squad.type_words[rows][0] || !strcmp(h2_menu_squad.type_words[rows], h2_menu_squad.unknown))
					snprintf(h2_menu_squad.type_words[rows], H2_MENU_WORDS, "%s", h2_menu_game_icon_name(h2_menu_squad.icons[rows]));
				snprintf(h2_menu_squad.details[rows], H2_MENU_DESCRIPTION, "%s\nGame %s", game->has_teams ? "Teams" : "Free for all",
					!game->open ? "closed" : playing ? "in progress (open)" : "open");
			}
			rows++;
		}
	}
	if (rows != h2_menu_squad.said)
	{
		h2_menu_squad.said = rows;
		platform_log("h2 menu: available games: %ld on the LAN", rows - 1);
		for (k = 1; k < rows; k++)
			platform_log("h2 menu: available games: \"%s\" on %s, %s, %s", screen->items[k], h2_menu_squad.maps[k],
				h2_menu_squad.type_words[k], h2_menu_squad.states[k]);
	}
filled:
	h2_menu_squad.rows = rows;
	screen->item_count = rows;
	if (h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER] >= rows)
		h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER] = rows - 1;
	for (k = 0; k < rows; k++)
	{
		if (focused[0] && !strcmp(screen->item_ids[k], focused))
			h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER] = k;
	}
}

static void h2_menu_squad_open(void)
{
	h2_menu_squad_header_set(FALSE);
	h2_menu_squad_online.on = FALSE;
	h2_menu_squad_search(TRUE);
	h2_menu_squad_fill();
	h2_menu_open(H2_MENU_SCREEN_SQUAD_BROWSER);
}

static void h2_menu_squad_open_online(void)
{
	h2_menu_squad_search(FALSE);
	h2_menu_squad_header_set(TRUE);
	h2_menu_squad_online.on = TRUE;
	h2_menu_squad_online.refreshed = 0;
	h2_menu_squad.said = NONE;
	h2_menu_squad.rows = 0;
	h2_menu.focus[H2_MENU_SCREEN_SQUAD_BROWSER] = 0;
	h2_menu_squad_fill();
	h2_menu_open(H2_MENU_SCREEN_SQUAD_BROWSER);
}

/* a row chosen: Create New Game - the game select, a system link game
hosted as before -, or its game joined: this menu left for this engine's
main menu, where the join is made (h2_menu_squad_join_update) */
static void h2_menu_squad_choose(long item)
{
	struct network_game_client *client = global_network_game_client_get();

	if (h2_menu_squad_online.on)
	{
		struct p2p_lobby_entry const *entry;

		/* (FRIENDS: the Delta friends, in CAMPAIGN OPTIONS' look) */
		if (item >= 0 && item < h2_menu_squad.rows &&
			!strcmp(h2_menu.file->screens[H2_MENU_SCREEN_SQUAD_BROWSER].item_ids[item], "delta_friends"))
		{
			h2_menu_dialog = _h2_menu_dialog_friends;
			h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
			return;
		}
		/* (QUICK MATCH: Delta matchmaking's playlists, in the same look) */
		if (item >= 0 && item < h2_menu_squad.rows &&
			!strcmp(h2_menu.file->screens[H2_MENU_SCREEN_SQUAD_BROWSER].item_ids[item], "delta_quickmatch"))
		{
			if (!h2_match_open(1))
			{
				h2_menu_sound(_h2_menu_sound_error);
				return;
			}
			h2_menu_dialog = _h2_menu_dialog_match;
			h2_menu.focus[H2_MENU_SCREEN_CAMPAIGN_OPTIONS] = 0;
			h2_menu_sound(_h2_menu_sound_forward);
			h2_menu_open(H2_MENU_SCREEN_CAMPAIGN_OPTIONS);
			return;
		}
		if (item < 0 || item >= h2_menu_squad.rows || h2_menu_squad.games[item] == NONE)
		{
			h2_menu_sound(_h2_menu_sound_error);
			return;
		}
		entry = &h2_menu_squad_online.entries[h2_menu_squad.games[item]];
		if (!entry->compatible || entry->locked)
		{
			h2_menu_error_open(!entry->compatible ? entry->rules :
				"This game has a password.");
			return;
		}
		platform_log("h2 menu: available games: joining the listed game \"%s\"", entry->name);
		h2_menu.game_kind = 2;
		h2_menu_keyboard.code[0] = 0;
		h2_menu_keyboard.looking_up = TRUE;
		h2_menu_keyboard.looked_up_at = system_milliseconds();
		{
			boolean halo2_mode_join_invite(char const *link, int open);

			/* (Halo 2 mode's shell: joined from this main menu itself,
			halo2_mode.c) */
			if (!halo2_mode_join_invite(entry->id, 0))
				p2p_lobby_join(entry->id, NULL);
		}
		h2_menu.leaving = TRUE;
		h2_menu.returning = TRUE;
		h2_menu.away = FALSE;
		main_goto_main_menu();
		return;
	}

	if (item <= 0 || item >= h2_menu_squad.rows || h2_menu_squad.games[item] == NONE)
	{
		h2_menu.game_kind = 1;
		h2_menu_open(H2_MENU_SCREEN_GAME_SELECT);
		return;
	}
	if (!client)
		return;
	{
		struct h2_menu_advertised_game *game = (struct h2_menu_advertised_game *)network_game_client_get_available_games(client) +
			h2_menu_squad.games[item];

		if (!game->open || !network_game_client_advertised_game_compatible(client, (struct network_advertised_game const *)game, TRUE))
		{
			platform_log("h2 menu: available games: \"%s\" can't be joined (%s)", h2_menu.file->screens[H2_MENU_SCREEN_SQUAD_BROWSER].items[item],
				game->open ? "another version" : "closed");
			h2_menu_sound(_h2_menu_sound_error);
			return;
		}
		memcpy(h2_menu_squad.join_name, game->game_name, sizeof(h2_menu_squad.join_name));
	}
	platform_log("h2 menu: available games: joining \"%s\"", h2_menu.file->screens[H2_MENU_SCREEN_SQUAD_BROWSER].items[item]);
	h2_menu.game_kind = 1;
	h2_menu_squad.joining = TRUE;
	h2_menu_squad.join_set_up = FALSE;
	h2_menu_squad.join_time = system_milliseconds();
	h2_menu.leaving = TRUE;
	h2_menu.returning = TRUE;
	h2_menu.away = FALSE;
	main_goto_main_menu();
}

/* (each frame, h2_menu_main_menu_update) a chosen game's join: once this
engine's main menu is up, its system link client searching (the one kept,
or made again), the first local player joined to multiplayer, and the
game of that name joined when its advertisement is heard - this engine's
pregame screen opened, Halo 2's lobby drawn over it; not heard in time:
Halo 2's menu again, at AVAILABLE GAMES */
static void h2_menu_squad_join_update(void)
{
	struct network_game_client *client;
	long k;

	/* (this engine's main menu: in Halo 2 mode, Halo 2's main menu itself -
	halo2_mode.c's shell) */
	if (!h2_menu_squad.joining || !main_menu_is_active())
		return;
	client = global_network_game_client_get();
	if (!h2_menu_squad.join_set_up)
	{
		h2_menu_squad.join_set_up = TRUE;
		h2_menu_squad.searching = FALSE;
		if (global_network_game_server_get())
			dispose_global_network_game_server();
		if (!client && !create_global_network_game_client())
		{
			platform_log("h2 menu: available games: no system link client");
			h2_menu_squad.join_time = system_milliseconds() - H2_MENU_SQUAD_JOIN_MS;
		}
		else
		{
			game_connection_set(_game_connection_network_client);
			player_ui_local_player_joined_multiplayer_game(0);
			platform_log("h2 menu: available games: searching for the game to join");
		}
		return;
	}
	if (client)
	{
		struct h2_menu_advertised_game *games = (struct h2_menu_advertised_game *)network_game_client_get_available_games(client);

		for (k = 0; k < H2_MENU_SQUAD_GAMES; k++)
		{
			struct h2_menu_advertised_game *game = &games[k];
			struct transport_address address;
			struct
			{
				word unknown0, unknown2;
				byte unknown4[0xE];
				byte join_token[0x10];
			} parameters;

			if (!network_game_client_advertised_game_is_valid((struct network_advertised_game *)game) || !game->open ||
				memcmp(game->game_name, h2_menu_squad.join_name, sizeof(h2_menu_squad.join_name)) ||
				!network_game_client_advertised_game_compatible(client, (struct network_advertised_game const *)game, FALSE))
			{
				continue;
			}
			memset(&address, 0, sizeof(address));
			memset(&parameters, 0, sizeof(parameters));
			transport_client_start((XNADDR const *)game->xnaddr, (XNKEY const *)game->key, (XNKID const *)game->key_id,
				NETWORK_GAME_SERVER_PORT, &address);
			if (!address.address.long_words[0] || !address.port)
				continue;
			network_game_generate_join_game_token(parameters.join_token);
			if (network_game_client_initiate_join_game(client, (struct network_advertised_game *)game,
				(struct network_join_parameters *)&parameters, &address))
			{
				h2_menu_squad.joining = FALSE;
				ui_widgets_close_all();
				ui_widget_load_by_name_or_tag(
					"ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen",
					NONE, NULL, NONE, NONE, NONE, NONE);
				platform_log("h2 menu: available games: joining (this engine's pregame screen, Halo 2's lobby over it)");
				return;
			}
		}
	}
	if (system_milliseconds() - h2_menu_squad.join_time > H2_MENU_SQUAD_JOIN_MS)
	{
		h2_menu_squad.joining = FALSE;
		platform_log("h2 menu: available games: the game was not reached: Halo 2's menu again");
		if (global_network_game_client_get())
			dispose_global_network_game_client();
		game_connection_set(_game_connection_local);
		h2_menu.returning = h2_menu.away = FALSE;
		h2_menu.asked = FALSE;
		h2_menu.scenario_index = NONE;
		h2_menu.reopen = H2_MENU_SCREEN_SQUAD_BROWSER;
	}
}

/* (the attract screen's PRESS ANY KEY: any key or mouse button, newly
down - not one held since before the screen) */
static boolean h2_menu_attract_any_key(void)
{
	static boolean held = TRUE;
	boolean down = FALSE;
	short key;

	for (key = 0; key < NUMBER_OF_KEYS && !down; key++)
		down = input_key_is_down(key);
	for (key = 0; key < 3 && !down; key++)
		down = input_mouse_button_is_down(key);
	if (down && !held)
	{
		held = TRUE;
		return TRUE;
	}
	held = down;
	return FALSE;
}

static void h2_menu_update(unsigned long now)
{
	short screen = h2_menu_screen();
	struct h2_menu_file_screen const *s = &h2_menu.file->screens[screen];
	long count = s->item_count;
	boolean wraps = (s->list_flags & 2) != 0;
	long *focus = &h2_menu.focus[screen];

	if (h2_menu.leaving)
		return;
	/* (FRIENDS: a friend's join, its answer) */
	h2_menu_friend_join_update();
	/* (the profile's looks kept on Delta: appearance_sync.c) */
	appearance_sync_update();
	/* (AVAILABLE GAMES: its search on while it is the screen up, its rows
	made again each frame) */
	if (!h2_menu.pause)
	{
		h2_menu_squad_search(screen == H2_MENU_SCREEN_SQUAD_BROWSER && !h2_menu_squad_online.on);
		if (screen == H2_MENU_SCREEN_SQUAD_BROWSER)
		{
			h2_menu_squad_fill();
			count = s->item_count;
		}
	}
	/* (the attract screen: any press - or a test's menu path - the main
	menu, its transitions played) */
	if (screen == H2_MENU_SCREEN_START)
	{
		boolean any = h2_menu_pressed(_h2_menu_accept, now) | h2_menu_pressed(_h2_menu_back, now) |
			h2_menu_pressed(_h2_menu_up, now) | h2_menu_pressed(_h2_menu_down, now) | h2_menu_attract_any_key();

		if (any || (getenv("HALO_H2_MENU_PATH") && getenv("HALO_H2_MENU_PATH")[0] && now - h2_menu.open_time >= 1000))
		{
			h2_menu.stack[0] = H2_MENU_SCREEN_MAIN;
			h2_menu.closing = H2_MENU_SCREEN_START;
			h2_menu.close_time = h2_menu.open_time = h2_menu.focus_time = now;
			h2_menu_sound(_h2_menu_sound_forward);
			platform_log("h2 menu: the attract screen left for the main menu");
		}
		return;
	}
	/* (the beta's main menu, once a level: the focus off a greyed row, on
	the first that plays - XBOX LIVE) */
	if (screen == H2_MENU_SCREEN_MAIN && h2_menu_beta() && h2_menu_beta_focus_scenario != h2_menu.scenario_index)
	{
		long k;

		h2_menu_beta_focus_scenario = h2_menu.scenario_index;
		for (k = 0; k < s->item_count && h2_menu_item_unavailable(screen, s->item_ids[h2_menu.focus[screen]]); k++)
		{
			if (!h2_menu_item_unavailable(screen, s->item_ids[k]))
				h2_menu.focus[screen] = k;
		}
	}
	/* (Delta on the main menu: XBOX LIVE's line says who plays, their
	friends and the playlist, from the Delta services - ark_halo2.c -, a
	few times a second) */
	if (screen == H2_MENU_SCREEN_MAIN && h2_menu_beta())
	{
		static unsigned long said;

		if (!said || now - said >= 500)
		{
			struct ark_menu_live live;
			long k;

			said = now | 1;
			for (k = 0; k < s->item_count; k++)
			{
				if (!strcmp(s->item_ids[k], "xbox_live"))
				{
					static char logged[H2_MENU_DESCRIPTION];

					ark_halo2_menu_live(player_models_first_profile(), &live);
					ark_halo2_menu_live_line(&live, s->descriptions[k], H2_MENU_DESCRIPTION);
					if (strcmp(logged, s->descriptions[k]))
					{
						snprintf(logged, sizeof(logged), "%s", s->descriptions[k]);
						platform_log("h2 menu: xbox live: %s", logged);
					}
				}
			}
		}
	}
	/* (Xbox Live's FRIENDS: open or not, told once as it changes; its rows
made again as the Delta state comes) */
	delta_social_screen(screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && h2_menu_dialog >= _h2_menu_dialog_friends);
	if (h2_menu_social_back(screen, now) || h2_menu_messages_back(screen, now) || h2_menu_clans_back(screen, now))
		return;
	if (screen == H2_MENU_SCREEN_LIVE)
	{
		h2_menu_messages_live_update(s);
		h2_menu_clans_live_update(s);
	}
	if (screen == H2_MENU_SCREEN_CAMPAIGN_OPTIONS && (h2_menu_dialog == _h2_menu_dialog_friends ||
		h2_menu_dialog == _h2_menu_dialog_recent || h2_menu_dialog == _h2_menu_dialog_player ||
		h2_menu_dialog == _h2_menu_dialog_recent_player ||
		h2_menu_dialog == _h2_menu_dialog_messages || h2_menu_dialog == _h2_menu_dialog_message ||
		h2_menu_dialog == _h2_menu_dialog_clan || h2_menu_dialog == _h2_menu_dialog_clan_member ||
		h2_menu_dialog == _h2_menu_dialog_party || h2_menu_dialog == _h2_menu_dialog_voice ||
		h2_menu_dialog == _h2_menu_dialog_match || h2_menu_dialog == _h2_menu_dialog_appear_offline))
	{
		static unsigned long made;

		if (!made || now - made >= 500)
		{
			made = now | 1;
			h2_menu_campaign_refresh(screen);
			count = s->item_count;
			if (*focus >= count)
				*focus = count - 1;
		}
	}
	if (screen == H2_MENU_SCREEN_BROWSER)
	{
		h2_menu_browser_fill(now);
		count = s->item_count;
	}
	/* (tests: HALO_H2_MENU_PATH="campaign,coop,..." - each item by its id
	focused, then chosen ("!" the focused one; "<" back), a second and a half apart:
	the menus' screens reached on a loaded machine, where a test pad's
	presses fall between frames; "+n" moves the focus n items down) */
	{
		static unsigned long next_step;
		static long step;
		char const *path = getenv("HALO_H2_MENU_PATH");

		if (path && path[0] && !h2_menu.pause && (long)(now - next_step) >= 0)
		{
			char id[96];
			long k, n = 0;
			char const *p = path;

			for (k = 0; k < step && p; k++)
				p = strchr(p, ','), p = p ? p + 1 : NULL;
			if (p && *p)
			{
				while (p[n] && p[n] != ',' && n < (long)sizeof(id) - 1)
					id[n] = p[n], n++;
				id[n] = 0;
				if (!next_step)
				{
					next_step = now + 2500;
					return;
				}
				/* ("wait": a step with nothing done; "controls:keyboard",
				"controls:mouse", "controls:controller": the controls page) */
				if (!strcmp(id, "wait"))
					step++;
				else if (!strncmp(id, "controls:", 9))
				{
					h2_menu_controls_page(!strcmp(id + 9, "controller") ? 1 : 0, !strcmp(id + 9, "mouse"));
					step++;
				}
				else if (id[0] == '<')
				{
					platform_log("h2 menu path: back");
					h2_menu_back();
					step++;
				}
				/* ("Y": Xbox Live's join by code; on the keyboard a key by its
				id; "ok": the error dialog closed) */
				else if (!strcmp(id, "X") && screen == H2_MENU_SCREEN_LIVE)
				{
					platform_log("h2 menu path: X");
					h2_menu_party_open();
					step++;
				}
				else if (!strcmp(id, "Y") && screen == H2_MENU_SCREEN_LIVE)
				{
					platform_log("h2 menu path: Y");
					h2_menu_keyboard_open();
					step++;
				}
				/* ("Y" on the main menu: FRIENDS) */
				else if (!strcmp(id, "Y") && screen == H2_MENU_SCREEN_MAIN)
				{
					platform_log("h2 menu path: Y (friends)");
					h2_menu_social_friends_open(FALSE);
					step++;
				}
				else if (screen == H2_MENU_SCREEN_KEYBOARD)
				{
					for (k = 0; k < h2_menu.file->key_count && strcmp(h2_menu.file->keys[k].id, id); k++)
						;
					if (k < h2_menu.file->key_count)
					{
						h2_menu.focus[screen] = k;
						platform_log("h2 menu path: key %s", id);
						h2_menu_keyboard_press(k);
						step++;
					}
					else
					{
						/* (a key the path names that is not there: the keys' ids told, once) */
						static boolean told;
						char line[1200];
						size_t used = 0;

						for (k = 0; !told && k < h2_menu.file->key_count && used + 40 < sizeof(line); k++)
							used += (size_t)snprintf(line + used, sizeof(line) - used, "%s ", h2_menu.file->keys[k].id);
						if (!told)
							platform_log("h2 menu path: no key %s; the keys: %s", id, used ? line : "");
						told = TRUE;
					}
				}
				/* (AVAILABLE GAMES' "game": no step until a game is listed, then
				the first one chosen - Xbox Live's list has no Create New Game
				row before it) */
				else if (screen == H2_MENU_SCREEN_SQUAD_BROWSER && !strcmp(id, "game"))
				{
					long first = h2_menu_squad_online.on ? 0 : 1;

					if (h2_menu_squad.rows > first && h2_menu_squad.games[first] != NONE)
					{
						*focus = first;
						platform_log("h2 menu path: the first listed game");
						h2_menu_choose(screen, first);
						step++;
					}
					next_step = now + 1500;
					return;
				}
				/* (the game browser: no step until a game is listed) */
				else if (screen == H2_MENU_SCREEN_BROWSER && h2_menu_browser.listed <= 0)
				{
					next_step = now + 1500;
					return;
				}
				else if (!strcmp(id, "ok") && screen == H2_MENU_SCREEN_ERROR)
				{
					platform_log("h2 menu path: ok");
					h2_menu_back();
					step++;
				}
				else if (id[0] == '+')
				{
					*focus = MIN(count - 1, *focus + atol(id + 1));
					h2_menu.focus_time = now;
					platform_log("h2 menu path: focus %s", count > 0 ? s->item_ids[*focus] : "");
					step++;
				}
				else
				{
					/* ("!": the focused item chosen) */
					for (k = 0; k < count && strcmp(s->item_ids[k], id) && !(id[0] == '!' && k == *focus); k++)
						;
					if (k < count)
					{
						*focus = k;
						h2_menu.focus_time = now;
						platform_log("h2 menu path: %s", id);
						h2_menu_choose(screen, k);
						step++;
					}
				}
				next_step = now + 1500;
				return;
			}
		}
	}
	if (screen == H2_MENU_SCREEN_KEYBOARD)
	{
		h2_menu_keyboard_update(now);
		return;
	}
	if (screen == H2_MENU_SCREEN_SIGNIN)
	{
		h2_menu_signin_update(now);
		return;
	}
	if (screen == H2_MENU_SCREEN_ERROR)
	{
		if (h2_menu_pressed(_h2_menu_accept, now) || h2_menu_pressed(_h2_menu_back, now))
		{
			h2_menu_sound(_h2_menu_sound_back);
			h2_menu_back();
		}
		return;
	}
	if (screen == H2_MENU_SCREEN_BROWSER)
	{
		if (h2_menu_pressed(_h2_menu_y, now))
		{
			platform_log("h2 menu: the game browser refreshed");
			h2_menu_sound(_h2_menu_sound_forward);
			p2p_lobby_refresh();
			h2_menu_browser.refreshed = 0;
		}
		count = s->item_count;
	}
	if (screen == H2_MENU_SCREEN_LIVE && h2_menu_pressed(_h2_menu_y, now))
	{
		h2_menu_sound(_h2_menu_sound_forward);
		h2_menu_keyboard_open();
		return;
	}
	/* (XBOX LIVE's X: the party, the squad - h2_party.c) */
	if (screen == H2_MENU_SCREEN_LIVE && h2_menu_pressed(_h2_menu_x, now))
	{
		h2_menu_party_open();
		return;
	}
	/* (the main menu's Y: FRIENDS, as Halo 2's Y opens its friends list) */
	if (screen == H2_MENU_SCREEN_MAIN && !h2_menu.pause && h2_menu_pressed(_h2_menu_y, now))
	{
		h2_menu_sound(_h2_menu_sound_forward);
		h2_menu_social_friends_open(FALSE);
		return;
	}
	/* (CHOOSE PLAYER EMBLEM's X, TOGGLE ICON: the emblem's foreground's
	second part on or off) */
	if (screen == H2_MENU_SCREEN_CHOOSE_EMBLEM && h2_menu_pressed(_h2_menu_x, now))
	{
		h2_emblem_panel_choose(H2_EMBLEM_ROW_TOGGLE, !h2_emblem_panel_chosen(H2_EMBLEM_ROW_TOGGLE));
		platform_log("h2 menu: appearance: toggle icon = %d", h2_emblem_panel_chosen(H2_EMBLEM_ROW_TOGGLE));
		h2_menu_sound(_h2_menu_sound_cursor);
	}
	/* (APPEARANCE: left and right step the focused row's choice) */
	if (screen == H2_MENU_SCREEN_APPEARANCE && count > 0)
	{
		int step = h2_menu_pressed(_h2_menu_right, now) ? 1 : h2_menu_pressed(_h2_menu_left, now) ? -1 : 0;

		if (step)
		{
			h2_menu_appearance_step(s->item_ids[*focus], step);
			h2_menu_sound(_h2_menu_sound_cursor);
		}
	}
	/* (the pause's Field of View: left and right step it) */
	if ((screen == H2_MENU_SCREEN_SP_PAUSE || screen == H2_MENU_SCREEN_MP_PAUSE) && count > 0 &&
		!strcmp(s->item_ids[*focus], H2_MENU_FIELD_OF_VIEW_ROW))
	{
		int step = h2_menu_pressed(_h2_menu_right, now) ? 1 : h2_menu_pressed(_h2_menu_left, now) ? -1 : 0;

		if (step && h2_menu_field_of_view_step(&h2_menu.file->screens[screen], step, FALSE))
			h2_menu_sound(_h2_menu_sound_cursor);
	}
	if (count > 0 && h2_menu_pressed(_h2_menu_up, now))
	{
		long next = *focus > 0 ? *focus - 1 : wraps ? count - 1 : 0;

		if (next != *focus)
		{
			*focus = next;
			h2_menu.focus_time = now;
			platform_log("h2 menu: focus %s", s->item_ids[next]);
			h2_menu_sound(_h2_menu_sound_cursor);
		}
	}
	if (count > 0 && h2_menu_pressed(_h2_menu_down, now))
	{
		long next = *focus < count - 1 ? *focus + 1 : wraps ? 0 : count - 1;

		if (next != *focus)
		{
			*focus = next;
			h2_menu.focus_time = now;
			platform_log("h2 menu: focus %s", s->item_ids[next]);
			h2_menu_sound(_h2_menu_sound_cursor);
		}
	}
	if (count > 0 && h2_menu_pressed(_h2_menu_accept, now))
	{
		h2_menu_sound(_h2_menu_sound_forward);
		h2_menu_choose(screen, *focus);
	}
	if (h2_menu_pressed(_h2_menu_back, now))
	{
		h2_menu_sound(_h2_menu_sound_back);
		if (h2_menu.depth > 1)
		{
			h2_menu_back();
			platform_log("h2 menu: back to %s", h2_menu.file->screens[h2_menu_screen()].name);
		}
		else if (h2_menu.pause)
			h2_menu_pause_close("resumed");
		else
			h2_menu_leave_for_hub("back");
	}
}

/* this menu left (its main menu's B; the settings panel's Open the game
hub): asked for by the hub, the hub again over this engine's main menu
(menu_functions.c); by the dev switch, that menu */
static void h2_menu_leave_for_hub(char const *why)
{
	/* (AVAILABLE GAMES' search let go with the menu) */
	h2_menu_squad_search(FALSE);
	if (h2_menu.leaving)
		return;
	/* (Halo 2 mode's shell - halo2_mode.c -: this menu is the main menu, and
	there is no other to go to; it stays, as Halo 2's own main menu does) */
	{
		boolean halo2_mode_shell_active(void);

		if (halo2_mode_shell_active() && h2_menu_scene() && main_menu_is_active())
		{
			platform_log("h2 menu: %s: Halo 2's main menu stays (it is the main menu)", why);
			h2_menu_target[0] = 0;
			return;
		}
	}
	/* (Halo 2 mode: this engine's main menu is never its own - its B goes
	to the game hub, as the menu asked for by the hub does) */
	if (!h2_menu.hub && halo2_mode_active())
		h2_menu.hub = TRUE;
	platform_log("h2 menu: %s: %s", why, h2_menu.hub ? "the game hub" : "this engine's main menu");
	h2_menu.leaving = TRUE;
	if (h2_menu.hub)
	{
		/* (a dialog's item: its screen opens, not the hub) */
		h2_menu.hub_return = !h2_menu_target[0];
		h2_menu.hub = FALSE;
	}
	main_goto_main_menu();
}

void h2_menu_hub_leave(void)
{
	if (!h2_menu_scene() || !h2_menu.loaded)
		return;
	/* (asked for from the dev switch's menu too: the hub wanted then) */
	h2_menu.hub = TRUE;
	/* (a game being started from here: left alone) */
	if (h2_menu.leaving)
		return;
	/* (the screens over the main menu closed with it: the pause stays as
	it is - a game's) */
	if (h2_menu.pause)
		return;
	h2_menu_sound(_h2_menu_sound_back);
	h2_menu_leave_for_hub("the settings panel's Open the game hub");
}

/* ---------- public code */

/* the scene behind the menu graded as Halo 2's is - desaturated to the
dark blue of its desaturate screen effect - by this engine's cinematic
screen effect's desaturation filter (rasterizer_cinematics.c), set once
a load (a script's screen effect would take it over; this level's
scripts set none). HALO_H2_MENU_GRADE=0: not graded; =<scale>: the tint
times that */
static void h2_menu_grade_update(void)
{
	static unsigned long graded;
	char const *setting = getenv("HALO_H2_MENU_GRADE");
	real scale = setting && setting[0] ? (real)atof(setting) : H2_MENU_GRADE_SCALE;

	if (graded == h2_menu.start_time || h2_menu.file->grade[3] <= 0.0f || scale <= 0.0f)
		return;
	graded = h2_menu.start_time;
	rasterizer_screen_effect_start(TRUE);
	rasterizer_screen_effect_set_filter(0.0f, 0.0f, 1.0f, 1.0f, FALSE, 0.0f);
	rasterizer_screen_effect_set_filter_desaturation_tint(MIN(1.0f, h2_menu.file->grade[0] * scale * H2_MENU_GRADE_RED),
		MIN(1.0f, h2_menu.file->grade[1] * scale * H2_MENU_GRADE_GREEN), MIN(1.0f, h2_menu.file->grade[2] * scale * H2_MENU_GRADE_BLUE));
	platform_log("h2 menu: the scene graded (desaturated to %.3f %.3f %.3f times %.2f)", h2_menu.file->grade[0],
		h2_menu.file->grade[1], h2_menu.file->grade[2], scale);
}

/* (the renderer's blur of the frame so far - port/linux/src/
d3d8_gl.c, the PC's; NULL where there is none, the Vita's: darkened alone) */
void (*halo_menu_blur_pass)(float passes);

/* the Xbox's blur under a popup or a dialog: the screen it is over, drawn
so far, blurred in place (HALO_H2_MENU_BLUR=0 none, =n n passes; 2 by
default - the retail captures' parent screens about six pixels soft) */
static int h2_menu_blur_passes(void)
{
	static int passes = -1;

	if (passes < 0)
	{
		char const *setting = getenv("HALO_H2_MENU_BLUR");

		passes = setting && *setting ? atoi(setting) : 2;
	}
	return passes;
}

static boolean h2_menu_blur_on(void)
{
	return h2_menu_blur_passes() > 0 && h2_menu_xbox();
}

static void h2_menu_blur_behind(void)
{
	if (halo_menu_blur_pass && h2_menu_blur_on())
		halo_menu_blur_pass((float)h2_menu_blur_passes());
}

/* the deep blue the screens behind a dialog take, with the blur or
without it: Halo 2 tints the screen under a dialog whether or not it
blurs it (its window channel's drawing: the tint a fill of its own, the
blur a pass after it, and the blur skipped in some modes but never the
tint). Without the blur the screen under it stays sharp, so it is the
tint alone that keeps it from reading through the dialog */
static void h2_menu_blue_behind(struct h2_menu_frame const *frame, real alpha)
{
	struct bitmap_data *white;
	real half;

	if (!(white = h2_menu_white()))
		return;
	half = h2_menu_half_width(frame) + 2.0f;
	h2_menu_quad(white, frame->x - half * frame->scale, frame->y - 482.0f * frame->scale, frame->x + half * frame->scale,
		frame->y + 482.0f * frame->scale, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(alpha, 0.0f, 0.07f, 0.17f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
}

static boolean h2_menu_scene_lobby(void);

/* FRIENDS open over the pregame lobby (its Y) */
static boolean h2_menu_social_over_lobby(void)
{
	return h2_menu.lobby && h2_menu_social.over_lobby && h2_menu.depth > h2_menu_social.lobby_depth;
}

int h2_menu_draw(void)
{
	struct h2_menu_frame frame;
	unsigned long now = system_milliseconds();
	real seconds;

	/* (a name typed on the virtual keyboard: the PC's keys its text while it is up) */
	h2_menu_keyboard_typing(h2_menu_scene() && h2_menu.loaded && !h2_menu.leaving && h2_menu.depth > 0 &&
		h2_menu_screen() == H2_MENU_SCREEN_KEYBOARD &&
		h2_menu_keyboard.naming);
	if (!h2_menu_scene())
	{
		/* (a Halo 2 level's pause, drawn in place of the HUD) */
		if (!h2_menu.pause)
			return FALSE;
		if (h2_menu.scenario_index != global_scenario_index || !h2_menu.loaded || !game_in_progress())
		{
			h2_menu.pause = FALSE;
			return FALSE;
		}
		h2_menu_update(now);
		if (!h2_menu.pause)
			return FALSE;
		h2_menu_frame_get(&frame);
		h2_menu_pointer_begin(h2_menu_pointer_margin());
		/* (the game under its pause, as Halo 2 draws it (Kirk's Halo 2
		decompilation): a game whose time is paused and that has a screen up
		filled half black first (window_manager.cpp, window_manager_render:
		window_fill_background(0x7F000000)) - the campaign's pause; then, in
		campaign and multiplayer, the screen's window channel lays the UI
		globals' tint over the view as strong as the screen has faded in
		(window_channels.cpp, c_window_channel::render; the tint wigl 0x6C:
		0.85 of 0, 0.078, 0.173, a dark navy, on both sets of files). This
		was a brighter blue of its own (0.86 of 0, 0.08, 0.42) */
		{
			struct bitmap_data *white = h2_menu_white();
			real half = h2_menu_half_width(&frame) + 2.0f;
			real const *tint = h2_menu.file->tint;

			if (white && game_time_get_paused())
			{
				h2_menu_quad(white, frame.x - half * frame.scale, frame.y - 482.0f * frame.scale, frame.x + half * frame.scale,
					frame.y + 482.0f * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(H2_MENU_PAUSE_FILL_ALPHA, 0.0f, 0.0f, 0.0f),
					H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
			if (white && tint[0] > 0.0f)
			{
				h2_menu_quad(white, frame.x - half * frame.scale, frame.y - 482.0f * frame.scale, frame.x + half * frame.scale,
					frame.y + 482.0f * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(MIN(tint[0], 1.0f), tint[1], tint[2],
					tint[3]), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
		}
		h2_menu_motion_on = TRUE;
		h2_menu_motion_start = h2_menu.open_time;
		h2_menu_motion_now = now;
		h2_menu_draw_screen(&frame, h2_menu_screen(), now, (real)(now - h2_menu.start_time) / 1000.0f);
		h2_menu_motion_on = FALSE;
		return TRUE;
	}
	h2_menu_load();
	if (!h2_menu.loaded)
		return TRUE;
	seconds = (real)(now - h2_menu.start_time) / 1000.0f;
	/* (HALO_H2_DEBUG=3: the element animations' keyframes, once) */
	{
		static boolean said;

		if (!said && getenv("HALO_H2_DEBUG") && atoi(getenv("HALO_H2_DEBUG")) >= 3)
		{
			long m, q;

			said = TRUE;
			for (m = 0; m < h2_menu.file->motion_count; m++)
			{
				struct h2_menu_file_motion_keys const *keys = &h2_menu.file->motions[m].in;

				for (q = 0; q < keys->count; q++)
					platform_log("h2 menu: motion %ld in (%ld ms) key %ld: alpha %.2f at %.0f %.0f %.0f", m, keys->period, q, keys->alpha[q],
						keys->x[q], keys->y[q], keys->z[q]);
			}
		}
	}
	/* (a game joined from here, in its pregame: Halo 2's lobby over the
	scene, its presses the lobby's - h2_menu_lobby_update) */
	/* (FRIENDS opened over it - its Y -: the menu's own drawing below,
	the lobby faint behind the dialog) */
	if (h2_menu.lobby && h2_menu_scene_lobby() && !h2_menu_social_over_lobby())
	{
		h2_menu_pointer_begin(h2_menu_pointer_margin());
		h2_menu_music_update();
		h2_menu_grade_update();
		h2_menu_frame_get(&frame);
		h2_menu_motion_on = FALSE;
		h2_menu_draw_screen(&frame, H2_MENU_SCREEN_LOBBY, now, seconds);
		return TRUE;
	}
	h2_menu_update(now);
	h2_menu_pointer_begin(h2_menu_pointer_margin());
	h2_menu_music_update();
	h2_menu_grade_update();
	/* (tests: the flythrough's camera, twice a second - HALO_H2_MENU_CAMERA_LOG=1) */
	if (getenv("HALO_H2_MENU_CAMERA_LOG"))
	{
		static unsigned long last;
		struct observer_result const *camera = observer_get_camera(0);

		if (camera && now - last >= 500)
		{
			last = now;
			platform_log("h2 menu camera: tick %ld at %.2f %.2f %.2f facing %.3f %.3f %.3f", (long)game_time_get(),
				camera->position.x, camera->position.y, camera->position.z, camera->forward.i, camera->forward.j, camera->forward.k);
		}
	}
	h2_menu_frame_get(&frame);
	{
		short index = h2_menu_screen();
		static unsigned long started;

		/* (the main menu's first frame: its opening, its elements' animations
		from then - not the file's load) */
		if (started != h2_menu.start_time)
			started = h2_menu.start_time, h2_menu.open_time = now;
		/* (the main menu and the attract screen as Halo 2 Vista draws them -
		MCC's files are its -: about four fifths of the files' size about
		the screen's centre, a 1080p capture: its logo 546 of
		1280 against our 692, its items 30 lines apart against 37) */
		struct h2_menu_frame vista = frame;

		if (!h2_menu_xbox())
			vista.scale *= H2_MENU_VISTA_MAIN_SCALE;
		/* (a dialog over the main menu - CAMPAIGN OPTIONS -: the main menu
		faint behind it, still, blurred and tinted, as the Xbox's. Halo 2
		always blurs the shell's screen under a dialog; where there is no
		blur - MCC's files - a sharp main menu reads through the dialog's
		panel, its logo and rows in the dialog's middle, so it is left out
		and the scene alone is tinted) */
		if (index == H2_MENU_SCREEN_CAMPAIGN_OPTIONS)
		{
			boolean lobby = h2_menu_social_over_lobby();

			h2_menu_fade = H2_MENU_BEHIND_DIALOG_FADE;
			h2_menu_motion_on = FALSE;
			if (halo_menu_blur_pass && h2_menu_blur_on())
				h2_menu_draw_screen(lobby ? &frame : &vista, lobby ? H2_MENU_SCREEN_LOBBY : H2_MENU_SCREEN_MAIN, now, seconds);
			h2_menu_fade = 1.0f;
			/* (blurred and tinted deep blue, as the Xbox's - the
			retail captures' main menu behind about 0, 18, 42) */
			h2_menu_blur_behind();
			h2_menu_blue_behind(&frame, 0.55f);
		}
		/* (the Xbox's popup: the screen it was opened from faint behind it) */
		if (h2_menu_xbox() && H2_MENU_POPUP_SCREEN(index) && h2_menu.depth >= 2)
		{
			struct bitmap_data *fill = NULL;
			long b;

			h2_menu_motion_on = FALSE;
			h2_menu_draw_screen(&frame, h2_menu.stack[h2_menu.depth - 2], now, seconds);
			/* (blurred, then darkened with the frame's own navy -
			its fill's middle texels - as the Xbox's) */
			h2_menu_blur_behind();
			/* (with the blur, a deep blue over it - the retail
			captures' parent screens about 0, 18, 47 -; else the frame's fill) */
			if (halo_menu_blur_pass && h2_menu_blur_on() && (fill = h2_menu_white()) != NULL)
			{
				real half = h2_menu_half_width(&frame);

				h2_menu_quad(fill, frame.x - half * frame.scale, frame.y - 480.0f * frame.scale, frame.x + half * frame.scale,
					frame.y + 480.0f * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(0.75f, 0.0f, 0.055f, 0.17f),
					H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
				fill = NULL;
			}
			else for (b = 0; b < h2_menu.file->bitmap_count && !fill; b++)
			{
				if (h2_menu.file->bitmaps[b].owner == H2_MENU_OWNER_BACKGROUND && h2_menu.bitmap_tags[b] != NONE)
					fill = h2_menu_bitmap(h2_menu.bitmap_tags[b]);
			}
			if (fill)
			{
				real half = h2_menu_half_width(&frame);

				h2_menu_quad(fill, frame.x - half * frame.scale, frame.y - 480.0f * frame.scale, frame.x + half * frame.scale,
					frame.y + 480.0f * frame.scale, 0.40f, 0.40f, 0.41f, 0.41f,
					h2_menu_color(1.0f - H2_MENU_XBOX_BEHIND_POPUP_FADE, 0.75f, 0.75f, 0.75f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
		}
		/* (one of APPEARANCE's choosers: APPEARANCE under it as it is - its
		list left out, h2_menu_draw_screen) */
		if (h2_menu_xbox() && H2_MENU_CHOOSER_SCREEN(index) && h2_menu.depth >= 2)
		{
			h2_menu_motion_on = FALSE;
			h2_menu_draw_screen(&frame, h2_menu.stack[h2_menu.depth - 2], now, seconds);
		}
		/* (the error dialog: the screen it is over - Xbox Live - faint behind it) */
		if (index == H2_MENU_SCREEN_ERROR && h2_menu.depth >= 2)
		{
			h2_menu_fade = H2_MENU_BEHIND_DIALOG_FADE;
			h2_menu_motion_on = FALSE;
			h2_menu_draw_screen(&frame, h2_menu.stack[h2_menu.depth - 2], now, seconds);
			h2_menu_fade = 1.0f;
			h2_menu_blur_behind();
		}
		/* (SELECT GAME and SELECT MAP - full-screen dialogs -
		over the pregame lobby blurred and tinted deep blue, as the retail
		captures show them, not the frame's fill: the lobby drawn still, its
		pointer targets dropped, then blurred; the dialogs' own background
		left out, h2_menu_draw_screen. Where there is no blur (the Vita), the
		fill as before) */
		h2_menu_dialog_over_blur = FALSE;
		if (h2_menu_xbox() && H2_MENU_DIALOG_SCREEN(index) && halo_menu_blur_pass && h2_menu_blur_on())
		{
			long targets = h2_menu_pointer.count;

			h2_menu_motion_on = FALSE;
			h2_menu_draw_screen(&frame, H2_MENU_SCREEN_LOBBY, now, seconds);
			h2_menu_pointer.count = targets;
			h2_menu_blur_behind();
			h2_menu_blue_behind(&frame, 0.45f);
			h2_menu_dialog_over_blur = TRUE;
		}
		/* (the screen just left: its elements' animations out, the files',
		under the one opening - not the main menu under its dialog, kept
		faint) */
		if (h2_menu.closing >= 0 && h2_menu.closing < H2_MENU_SCREENS && h2_menu.closing != index &&
			(real)(now - h2_menu.close_time) < (real)H2_MENU_CLOSING_MS * h2_menu_motion_slow() && h2_menu.closing != H2_MENU_SCREEN_LOBBY &&
			!(h2_menu.closing == H2_MENU_SCREEN_MAIN && index == H2_MENU_SCREEN_CAMPAIGN_OPTIONS) &&
			index != H2_MENU_SCREEN_ERROR)
		{
			h2_menu_motion_on = TRUE;
			h2_menu_motion_out = TRUE;
			h2_menu_motion_start = h2_menu.close_time;
			h2_menu_motion_now = now;
			h2_menu_draw_screen(h2_menu.closing == H2_MENU_SCREEN_MAIN || h2_menu.closing == H2_MENU_SCREEN_START ? &vista : &frame,
				h2_menu.closing, now, seconds);
			h2_menu_motion_out = FALSE;
		}
		/* (the screen on top: its elements' own animations, the files', from
		its opening) */
		h2_menu_motion_on = TRUE;
		h2_menu_motion_start = h2_menu.open_time;
		h2_menu_motion_now = now;
		h2_menu_draw_screen(index == H2_MENU_SCREEN_MAIN || index == H2_MENU_SCREEN_START ? &vista : &frame, index, now, seconds);
		h2_menu_motion_on = FALSE;
	}
	return TRUE;
}

/* (ui_widget.c, the screens drawn) the pregame lobby drawn over this
engine's, the game started from this menu: TRUE then */
int h2_menu_lobby_draw(rectangle2d const *bounds)
{
	struct h2_menu_frame frame;
	real width, height;

	if (!h2_menu.lobby || !bounds)
		return FALSE;
	h2_menu.lobby_loading = TRUE;
	h2_menu_load();
	h2_menu.lobby_loading = FALSE;
	if (!h2_menu.loaded)
		return FALSE;
	width = (real)(bounds->x1 - bounds->x0);
	height = (real)(bounds->y1 - bounds->y0);
	frame.scale = height / 960.0f;
	frame.x = (real)bounds->x0 + 0.5f * width;
	frame.y = (real)bounds->y0 + 0.5f * height;
	h2_menu_pointer_begin(0.0f);
	/* (FRIENDS opened over it - its Y -: the lobby faint and still under
	it, its pointer targets dropped, as the main menu under its dialogs) */
	if (h2_menu_social_over_lobby())
	{
		unsigned long now = system_milliseconds();
		struct bitmap_data *white = h2_menu_white();

		h2_menu_fade = H2_MENU_BEHIND_DIALOG_FADE;
		h2_menu_motion_on = FALSE;
		/* (where there is no blur - MCC's files - the lobby left out, as the
		main menu is under CAMPAIGN OPTIONS: its card read through the
		dialog's rows, sharp under the tint) */
		if (halo_menu_blur_pass && h2_menu_blur_on())
			h2_menu_draw_screen(&frame, H2_MENU_SCREEN_LOBBY, now, (real)(now - h2_menu.start_time) / 1000.0f);
		h2_menu_fade = 1.0f;
		h2_menu_pointer.count = 0;
		/* (the whole screen tinted deep blue - the retail captures' screens
		behind a dialog about 0, 18, 42 -, the lobby's card and rows no
		longer read through the dialog; with the blur or without it) */
		h2_menu_blur_behind();
		if (white)
		{
			h2_menu_quad(white, (real)bounds->x0, (real)bounds->y0, (real)bounds->x1, (real)bounds->y1, 0.0f, 0.0f, 1.0f, 1.0f,
				h2_menu_color(0.90f, 0.0f, 0.07f, 0.17f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		}
		/* (the dialog in the lobby's own frame - this engine's 640x480
		screen, the whole of it -, where the main menu's would be) */
		h2_menu_motion_on = TRUE;
		h2_menu_motion_start = h2_menu.open_time;
		h2_menu_motion_now = now;
		h2_menu_draw_screen(&frame, h2_menu_screen(), now, (real)(now - h2_menu.start_time) / 1000.0f);
		h2_menu_motion_on = FALSE;
		return TRUE;
	}
	h2_menu_draw_screen(&frame, H2_MENU_SCREEN_LOBBY, system_milliseconds(), (real)(system_milliseconds() - h2_menu.start_time) / 1000.0f);
	return TRUE;
}

/* (ui_widget.c) whether the lobby is drawn (this engine's then hidden
under a dark quad first) */
int h2_menu_lobby_shown(void)
{
	return h2_menu.lobby;
}

/* (ui_widget.c) whether the lobby keeps the pad's presses from this
engine's lobby: its GAME SETUP tab chosen (START GAME: this engine's lobby
starts the game, as it does) */
static boolean h2_menu_postgame_select_up(void);

static boolean h2_menu_join_holds_input(void);
static short h2_menu_client_state(void);

int h2_menu_lobby_holds_input(void)
{
	return (h2_menu.lobby && (h2_menu.lobby_tab == 1 || h2_menu_postgame_select_up())) || h2_menu_join_holds_input();
}

/* a join on its way in - not yet in Halo 2's lobby, or its map still being
read under it -: this engine's screens under Halo 2's take no presses, so a
stray B can't let it go */
static boolean h2_menu_join_holds_input(void)
{
	boolean cache_files_precache_in_progress(void);
	short state = h2_menu_client_state();

	if (global_network_game_server_get())
		return FALSE;
	if (h2_menu.outside_join && !h2_menu.lobby)
		return TRUE;
	return state == 1 || (state == 2 && (!h2_menu.lobby || cache_files_precache_in_progress()));
}

/* whether the Xbox's map choice after a network game is up for its host
(this engine's next map; Halo 2's host is back in its lobby with the same
map and game, which its START GAME starts: Halo 2's lobby over it, holding
the input) */
static boolean h2_menu_postgame_select_up(void)
{
	return main_menu_is_active() && global_network_game_server_get() &&
		strstr(ui_widget_port_active_screen_name(), "connected_map_select_postgame") != NULL;
}

/* whether this engine's lobby is up: the Xbox's ENLISTED PLAYERS, or the
Halo 3 lobby standing for it (or, for a game hosted here, the Xbox's map
choice after it) */
/* this copy's network game client's state (searching 0, joining 1,
pregame 2, in game 3, postgame 4; NONE: no client) */
static short h2_menu_client_state(void)
{
	struct network_game_client *client = global_network_game_client_get();
	short state_data = 0;

	return client ? network_game_client_get_state(client, &state_data) : NONE;
}

/* whether this copy's network game has begun: its client in the game or
past it (the host's start taken, its level loading) */
static boolean h2_menu_network_game_begun(void)
{
	return h2_menu_client_state() >= 3;
}

static boolean h2_menu_scene_lobby(void);

static boolean h2_menu_pregame_up(void)
{
	char const *screen_name = ui_widget_port_active_screen_name();

	/* (Halo 2's own main menu level, a network game joined from it in its
	pregame: Halo 2's lobby is the only one, drawn over its scene) */
	if (h2_menu_scene_lobby())
		return TRUE;
	return main_menu_is_active() && (strstr(screen_name, "connected_pregame_screen") ||
		strstr(screen_name, "h3\\pregame\\screen") || strstr(screen_name, "online\\pregame\\screen") ||
		strstr(screen_name, "splitscreen_pregame") || h2_menu_postgame_select_up());
}

/* a network game joined or hosted while Halo 2's main menu level is up - no
screen of this engine's under it -, its client in the game's pregame */
static boolean h2_menu_scene_lobby(void)
{
	return h2_menu_scene() && h2_menu_client_state() == 2;
}

/* the host's lobby over Halo 2's main menu level left: its game let go, and
Halo 2's game select over the main menu again */
static void h2_menu_scene_host_leave(unsigned long now)
{
	dispose_global_network_game_server();
	dispose_global_network_game_client();
	network_game_accept_remote_connections(FALSE);
	game_connection_set(_game_connection_local);
	network_test_request_cancel();
	h2_menu_split_players_forget();
	h2_menu.lobby = h2_menu.lobby_seen = FALSE;
	h2_menu.returning = h2_menu.away = h2_menu.leaving = FALSE;
	h2_menu.reopen = NONE;
	h2_menu.stack[0] = H2_MENU_SCREEN_MAIN;
	h2_menu.stack[1] = H2_MENU_SCREEN_GAME_SELECT;
	h2_menu.depth = 2;
	h2_menu.closing = NONE;
	h2_menu.open_time = h2_menu.focus_time = now;
}

/* (each frame of the host's lobby over Halo 2's main menu level) the other
controllers' players: A or Start joins one, B takes them out, as this
engine's own lobby screen does under the ui map */
static void h2_menu_scene_split_players(void)
{
	static boolean held[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	struct network_game_client *client = global_network_game_client_get();
	struct network_game *game = network_game_get_game();
	short controller;

	if (!client || !game || !h2_menu_split_player_in(game, 0))
		return;
	for (controller = 1; controller < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; controller++)
	{
		struct gamepad_state const *pad = input_has_gamepad(controller) ? input_get_gamepad_state(controller) : NULL;
		boolean join = pad && (pad->buttons[_gamepad_analog_button_a] || pad->buttons[_gamepad_binary_button_start]);
		boolean leave = pad && pad->buttons[_gamepad_analog_button_b];
		boolean pressed = (join || leave) && !held[controller];
		boolean in = h2_menu_split_player_in(game, controller);

		held[controller] = join || leave;
		if (!pressed || in != leave)
			continue;
		if (in)
		{
			network_game_client_local_player_quit(controller);
			h2_menu_sound(_h2_menu_sound_back);
		}
		else
		{
			player_ui_local_player_joined_multiplayer_game(controller);
			network_game_client_add_player(client, controller);
			h2_menu_sound(_h2_menu_sound_forward);
		}
		platform_log("h2 lobby: split screen player %d %s", controller + 1, in ? "left" : "asked into the game");
	}
}

/* (h2_menu_lobby_update) Halo 2's lobby over its main menu level, a game
joined from there: the local player asked into it, and B leaves */
static void h2_menu_scene_lobby_update(unsigned long now)
{
	static unsigned long asked_at;
	struct network_game_client *client = global_network_game_client_get();
	struct network_game *game = network_game_get_game();
	short index;
	boolean in = FALSE;

	if (h2_menu_pressed(_h2_menu_back, now))
	{
		h2_menu_sound(_h2_menu_sound_back);
		platform_log("h2 lobby: left from Halo 2's main menu");
		dispose_global_network_game_client();
		game_connection_set(_game_connection_local);
		h2_menu.lobby = h2_menu.lobby_seen = FALSE;
		h2_menu.returning = h2_menu.away = FALSE;
		h2_menu.outside_join = h2_menu.outside_joined = FALSE;
		h2_menu.depth = 1;
		h2_menu.stack[0] = H2_MENU_SCREEN_MAIN;
		h2_menu.open_time = h2_menu.focus_time = now;
		return;
	}
	if (!client || !game)
		return;
	for (index = 0; index < (short)NUMBEROF(game->players); index++)
	{
		if (network_player_is_valid(&game->players[index]) && network_game_player_is_local(&game->players[index]) &&
			game->players[index].controller_index == 0)
		{
			in = TRUE;
		}
	}
	if (in || (asked_at && now - asked_at < 1000))
		return;
	asked_at = now;
	if (!player_ui_local_player_wants_to_play_multiplayer(0))
		player_ui_local_player_joined_multiplayer_game(0);
	if (network_game_client_add_player(client, 0))
		platform_log("h2 lobby: the player asked into the game (Halo 2's main menu)");
}

/* (each frame) the lobby: shown while this engine's lobby is up for a game
started here; its tabs; GAME SETUP leaves for the game select; left
without a game: this menu again, at its game select */
static void h2_menu_lobby_update(void)
{
	unsigned long now = system_milliseconds();
	char const *setting = HALO_ENV_ONCE("HALO_H2_LOBBY");
	boolean pregame = h2_menu_pregame_up();
	boolean was = h2_menu.lobby;

	h2_menu.lobby = h2_menu_wanted() && h2_menu.returning && pregame && !(setting && !strcmp(setting, "0"));
	/* (debug: the screen up instead of a lobby, for a game started here) */
	if (HALO_ENV_ONCE("HALO_H2_DEBUG") && h2_menu_wanted() && h2_menu.returning && main_menu_is_active() && !pregame)
	{
		static char said[128];
		char const *name = ui_widget_port_active_screen_name();

		if (strncmp(said, name, sizeof(said) - 1))
		{
			snprintf(said, sizeof(said), "%s", name);
			platform_log("h2 lobby: not shown: the screen up is %s", name[0] ? name : "(none)");
		}
	}
	if (h2_menu.lobby && !was)
	{
		int k;

		h2_menu.lobby_tab = 0;
		h2_menu.lobby_seen = TRUE;
		for (k = 0; k < NUMBER_OF_H2_MENU_INPUTS; k++)
			h2_menu.held[k] = TRUE, h2_menu.next_repeat[k] = system_milliseconds() + H2_MENU_REPEAT_FIRST_MS;
		platform_log("h2 lobby: shown over %s", h2_menu_scene() ? "Halo 2's main menu" : "this engine's lobby");
		/* (hosted from Halo 2's main menu level: the countdown is held until
		START GAME, as this engine's lobby holds it) */
		if (h2_menu_scene_lobby() && global_network_game_server_get())
			network_game_server_pause_countdown(global_network_game_server_get(), TRUE);
	}
	if (h2_menu.lobby)
	{
		char const *step = h2_menu_test_step(now);
		struct network_game *game = network_game_get_game();

		/* (FRIENDS over the lobby: its presses the dialog's until it is
		closed - h2_menu_update, from the lobby's draw) */
		if (h2_menu_social.over_lobby && h2_menu.depth > h2_menu_social.lobby_depth)
			return;
		h2_menu_social.over_lobby = FALSE;
		/* (Y: FRIENDS, to invite them; tests: the step "friends") */
		if (h2_menu_scene_lobby() && ((step && !strcmp(step, "friends")) || h2_menu_pressed(_h2_menu_y, now)))
		{
			if (step && !strcmp(step, "friends"))
				h2_menu_test_step_done(now);
			h2_menu_sound(_h2_menu_sound_forward);
			h2_menu_social.lobby_depth = h2_menu.depth;
			h2_menu_social_friends_open(TRUE);
			return;
		}
		/* (X, the party's leader online: who Delta lets join - Open,
		Friends Only, Invite Only -, as Halo 2's party privacy; tests: the
		step "privacy") */
		if (h2_menu_scene_lobby() && h2_menu.game_kind == 2 && global_network_game_server_get() &&
			((step && !strcmp(step, "privacy")) || h2_menu_pressed(_h2_menu_x, now)))
		{
			if (step && !strcmp(step, "privacy"))
				h2_menu_test_step_done(now);
			h2_menu_social.lobby_privacy = h2_menu_social.lobby_privacy == DELTA_LOBBY_OPEN ? DELTA_LOBBY_FRIENDS :
				h2_menu_social.lobby_privacy == DELTA_LOBBY_FRIENDS ? DELTA_LOBBY_INVITE : DELTA_LOBBY_OPEN;
			h2_menu_sound(_h2_menu_sound_cursor);
			platform_log("h2 lobby: privacy %s", delta_presence_lobby_key(h2_menu_social.lobby_privacy));
		}

		if (h2_menu.split_rejoin && h2_menu.game_kind == 0)
			h2_menu_split_players_rejoin(now);
		if (step && !strncmp(step, "start:", 6) && global_network_game_server_get() && game &&
			game->player_count >= atol(step + 6))
		{
			h2_menu_test_step_done(now);
			platform_log("h2 lobby: start game (the host)");
			if (h2_menu_scene_lobby())
				network_game_server_pause_countdown(global_network_game_server_get(), FALSE);
#ifdef HALO_GAME_BROWSER
			/* (as START GAME's press: the held countdown let run) */
			{
				extern void lobby_screen_start_from_halo2(void);

				lobby_screen_start_from_halo2();
			}
#endif
			network_game_client_request_immediate_start();
			return;
		}
		/* (a dedicated server's game, its countdown running: A takes time
		off it, as Halo 2's leader's START does in its own lobby - the server
		is the leader here, so each of its players may) */
		if (h2_menu_lobby_server_game(game, global_network_game_server_get() != NULL))
		{
			struct network_game_client *client = global_network_game_client_get();
			boolean test_hurry = step && !strcmp(step, "hurry");

			if (client && network_game_client_get_seconds_to_game_start(client) > 1 &&
				(test_hurry || h2_menu_pressed(_h2_menu_accept, now)))
			{
				if (test_hurry)
					h2_menu_test_step_done(now);
				h2_menu_sound(_h2_menu_sound_forward);
				platform_log("h2 lobby: the countdown hurried (%d seconds left)",
					(int)network_game_client_get_seconds_to_game_start(client));
				if (!network_game_client_request_start_time_change(client, TRUE))
					platform_log("h2 lobby: the countdown's hurry was not sent");
			}
		}
		/* (Halo 2's own lobby over its main menu level: its player asked
		into the game - no screen of this engine's asks for them -, and its
		B leaves the game, as Halo 2's does) */
		if (h2_menu_scene_lobby() && !global_network_game_server_get())
		{
			h2_menu_scene_lobby_update(now);
			return;
		}
		/* (its host's: the tabs below, B back to the game select, and the
		other pads' players) */
		if (h2_menu_scene_lobby())
		{
			if (h2_menu_pressed(_h2_menu_back, now))
			{
				h2_menu_sound(_h2_menu_sound_back);
				platform_log("h2 lobby: the hosted game left from Halo 2's main menu");
				h2_menu_scene_host_leave(now);
				return;
			}
			h2_menu_scene_split_players();
		}
		/* (a party's joiner has no tabs - h2_menu_lobby_contents) */
		if (h2_menu_lobby_joiner(global_network_game_server_get() != NULL))
			return;
		/* (the two tabs sit side by side - START GAME left, GAME SETUP
		right, from the files' tab bounds -: left and right pick the one on
		that side, up and down switch between them) */
		{
			boolean up = h2_menu_pressed(_h2_menu_up, now), down = h2_menu_pressed(_h2_menu_down, now);
			boolean left = h2_menu_pressed(_h2_menu_left, now), right = h2_menu_pressed(_h2_menu_right, now);
			short tab = h2_menu.lobby_tab;

			if (up || down)
				tab = (short)!tab;
			else if (left)
				tab = 0;
			else if (right)
				tab = 1;
			if (tab != h2_menu.lobby_tab)
			{
				h2_menu.lobby_tab = tab;
				h2_menu_sound(_h2_menu_sound_cursor);
				platform_log("h2 lobby: focus %s", h2_menu.lobby_tab ? "game setup" : "start game");
			}
		}
		/* (split screen's lobby - its players join with A on their pads -,
		and a hosted game's for its host, the party's leader: START GAME
		starts the game, this engine's start's as its lobby's) */
		if (h2_menu.lobby_tab == 0 && (h2_menu.game_kind == 0 || global_network_game_server_get()) &&
			h2_menu_pressed(_h2_menu_accept, now))
		{
			h2_menu_sound(_h2_menu_sound_forward);
			platform_log("h2 lobby: start game (%s)", h2_menu.game_kind == 0 ? "split screen" : "the host");
			h2_menu.lobby_again = FALSE;
			if (h2_menu_scene_lobby() && global_network_game_server_get())
				network_game_server_pause_countdown(global_network_game_server_get(), FALSE);
#ifdef HALO_GAME_BROWSER
			/* (the Chupathingy menus' lobby under this one takes no pad
			presses while this lobby is up - its hidden rows were moved by
			the same d-pad and A opened Halo CE's screens -, so its START
			GAME, which lets the held countdown run, is pressed from here) */
			{
				extern void lobby_screen_start_from_halo2(void);

				lobby_screen_start_from_halo2();
			}
#endif
			network_game_client_request_immediate_start();
		}
		else if (h2_menu.lobby_tab == 1 && h2_menu_pressed(_h2_menu_accept, now))
		{
			h2_menu_sound(_h2_menu_sound_forward);
			platform_log("h2 lobby: game setup: the lobby left for the game select");
			if (h2_menu_scene_lobby())
			{
				h2_menu_scene_host_leave(now);
				return;
			}
			h2_menu.reopen = H2_MENU_SCREEN_GAME_SELECT;
			/* (as this engine's lobby's Back does: "net game unjoin
			player", then back) */
			network_game_client_local_player_quit(0);
			ui_widget_port_go_back(0);
		}
		return;
	}
	/* (the lobby left without a game - Back, GAME SETUP -: this menu again;
	not a network game begun, its lobby closed as its level loads) */
	if (h2_menu.lobby_seen && main_menu_is_active() && !pregame && h2_menu.returning &&
		!h2_menu_network_game_begun())
	{
		h2_menu.lobby_seen = FALSE;
		h2_menu.returning = h2_menu.away = FALSE;
		h2_menu.asked = FALSE;
		h2_menu.scenario_index = NONE;
		/* (a system link game joined from AVAILABLE GAMES: that screen again;
		one joined from outside this menu: its main menu) */
		if (h2_menu.reopen <= 0 && !h2_menu.outside_joined)
			h2_menu.reopen = h2_menu.game_kind == 1 && !global_network_game_server_get() && global_network_game_client_get() ?
				H2_MENU_SCREEN_SQUAD_BROWSER : H2_MENU_SCREEN_GAME_SELECT;
		/* (the game hosted for it let go, as leaving this engine's lobby
		for its main menu does: the main menu's level loads as a local game) */
		if (global_network_game_server_get() || global_network_game_client_get())
		{
			dispose_global_network_game_server();
			dispose_global_network_game_client();
			network_game_accept_remote_connections(FALSE);
			game_connection_set(_game_connection_local);
		}
		h2_menu.outside_joined = FALSE;
		platform_log("h2 lobby: left: back to Halo 2's main menu (client state %d)", (int)h2_menu_client_state());
	}
	if (!main_menu_is_active())
		h2_menu.lobby_seen = FALSE;
}

/* the multiplayer pause's list for this game: Change Teams is on it in a
team game alone, as Halo 2 builds its list (the row is kept past the list's
end meanwhile, and put back after Settings for a team game) */
static void h2_menu_pause_team_row(void)
{
	struct h2_menu_file_screen *screen = &h2_menu.file->screens[H2_MENU_SCREEN_MP_PAUSE];
	struct game_variant *variant = game_engine_running() ? game_engine_get_variant() : NULL;
	boolean teams = variant && variant->universal_variant.teams;
	/* (the row left out last time is the one past the list's end) */
	long full = screen->item_count + (screen->item_count < H2_MENU_MAXIMUM_ITEMS &&
		!strcmp(screen->item_ids[screen->item_count], "change_teams"));
	long at, to, k;

	for (at = 0; at < full && strcmp(screen->item_ids[at], "change_teams"); at++)
		;
	if (at >= full)
		return;
	/* (its place: after Settings, or the last, out of the list) */
	to = full - 1;
	if (teams)
	{
		for (to = 0; to < full && strcmp(screen->item_ids[to], "settings"); to++)
			;
		to = to < full ? (to < at ? to + 1 : to) : at;
	}
	while (at != to)
	{
		long next = at < to ? at + 1 : at - 1;
		char words[sizeof(screen->items[0])], id[sizeof(screen->item_ids[0])], description[sizeof(screen->descriptions[0])];

		memcpy(words, screen->items[at], sizeof(words));
		memcpy(id, screen->item_ids[at], sizeof(id));
		memcpy(description, screen->descriptions[at], sizeof(description));
		memcpy(screen->items[at], screen->items[next], sizeof(words));
		memcpy(screen->item_ids[at], screen->item_ids[next], sizeof(id));
		memcpy(screen->descriptions[at], screen->descriptions[next], sizeof(description));
		memcpy(screen->items[next], words, sizeof(words));
		memcpy(screen->item_ids[next], id, sizeof(id));
		memcpy(screen->descriptions[next], description, sizeof(description));
		at = next;
	}
	k = teams ? full : full - 1;
	if (screen->item_count != k)
		platform_log("h2 pause: change teams %s (%s)", teams ? "listed" : "left out", teams ? "a team game" : "not a team game");
	screen->item_count = k;
}

boolean h2_menu_pause_open(void)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char const *setting = getenv("HALO_H2_PAUSE");
	short screen;
	int k;

	if (!name || strncmp(name, "h2\\", 3) || h2_menu_scene() || (setting && !strcmp(setting, "0")))
		return FALSE;
	if (h2_menu.pause)
		return TRUE;
	h2_menu_load();
	if (!h2_menu.loaded)
		return FALSE;
	screen = h2_menu.file->screens[H2_MENU_SCREEN_MP_PAUSE].item_count > 0 ? H2_MENU_SCREEN_MP_PAUSE :
		h2_menu.file->screens[H2_MENU_SCREEN_SP_PAUSE].item_count > 0 ? H2_MENU_SCREEN_SP_PAUSE : NONE;
	if (screen == NONE)
		return FALSE;
	if (screen == H2_MENU_SCREEN_MP_PAUSE)
		h2_menu_pause_team_row();
	h2_menu_field_of_view_words(&h2_menu.file->screens[screen]);
	h2_menu.pause = TRUE;
	h2_menu.leaving = FALSE;
	h2_menu.depth = 1;
	h2_menu.closing = NONE;
	h2_menu.stack[0] = screen;
	h2_menu.focus[screen] = 0;
	h2_menu.start_time = h2_menu.focus_time = h2_menu.open_time = system_milliseconds();
	/* (the press that opened it is not its first: held until let go) */
	for (k = 0; k < NUMBER_OF_H2_MENU_INPUTS; k++)
		h2_menu.held[k] = TRUE, h2_menu.next_repeat[k] = system_milliseconds() + H2_MENU_REPEAT_FIRST_MS;
	/* (tests: HALO_H2_TEST_OBJECTIVES=n - the first n objectives shown, the
	first finished, as the scripts would have by then) */
	if (screen == H2_MENU_SCREEN_SP_PAUSE && getenv("HALO_H2_TEST_OBJECTIVES"))
	{
		long n, shown = atol(getenv("HALO_H2_TEST_OBJECTIVES"));

		for (n = 0; n < shown; n++)
			h2_script_text_objective(n, FALSE);
		if (shown > 1)
			h2_script_text_objective(0, TRUE);
	}
	h2_menu.pause_paused = screen == H2_MENU_SCREEN_SP_PAUSE && !game_time_get_paused();
	if (h2_menu.pause_paused)
		game_time_set_paused(TRUE);
	platform_log("h2 pause: %s opened (%ld items)", h2_menu.file->screens[screen].name, h2_menu.file->screens[screen].item_count);
	return TRUE;
}

/* (tests: HALO_TEST_H2_PAUSE, below) the level's pause menu opened and
that item focused and chosen, as a player's START, then A on it */
boolean h2_menu_pause_test(char const *id)
{
	short screen;
	long k;

	if (!h2_menu_pause_open() || !h2_menu.loaded || h2_menu.depth < 1)
	{
		platform_log("h2 pause test: no pause menu here");
		return FALSE;
	}
	screen = h2_menu.stack[h2_menu.depth - 1];
	for (k = 0; k < h2_menu.file->screens[screen].item_count && strcmp(h2_menu.file->screens[screen].item_ids[k], id); k++)
		;
	if (k >= h2_menu.file->screens[screen].item_count)
	{
		platform_log("h2 pause test: %s has no item %s", h2_menu.file->screens[screen].name, id);
		return FALSE;
	}
	h2_menu.focus[screen] = k;
	platform_log("h2 pause test: %s focused (item %ld of %s)", id, k, h2_menu.file->screens[screen].name);
	h2_menu_choose(screen, k);
	return TRUE;
}

boolean h2_menu_hud_text(short custom_font, char const *text, real x0, real x1, real bottom, short justification, real red,
	real green, real blue, real alpha, real scale)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	struct h2_menu_file_font const *font = NULL;
	struct bitmap_data *page = NULL;
	struct h2_menu_frame frame;
	long k, lines = 1, line;
	real line_height;
	char const *p;

	if (!text || !text[0] || alpha <= 0.0f || scale <= 0.0f || !name || strncmp(name, "h2\\", 3) || h2_menu.lobby_loading)
		return FALSE;
	h2_menu_load();
	if (!h2_menu.loaded)
		return FALSE;
	for (k = 0; k < h2_menu.file->font_count; k++)
	{
		if (h2_menu.file->fonts[k].custom_font == custom_font)
		{
			font = &h2_menu.file->fonts[k];
			page = h2_menu_bitmap(h2_menu.font_tags[k]);
			break;
		}
	}
	if (!font || !page || !font->page_width || !font->page_height)
		return FALSE;
	for (p = text; *p; p++)
		lines += *p == '\n';
	line_height = (real)(font->ascent + font->descent + font->leading);
	frame.x = 0.0f, frame.y = 0.0f, frame.scale = scale;
	for (line = 0, p = text; line < lines; line++)
	{
		long length = 0;
		real width, pen, baseline;
		int shadow;

		while (p[length] && p[length] != '\n')
			length++;
		width = h2_menu_text_width(font, p, length) * scale;
		pen = justification == 0 ? x0 : justification == 1 ? x1 - width : 0.5f * (x0 + x1 - width);
		/* (the last line's baseline on the bottom) */
		baseline = bottom - (real)(lines - 1 - line) * line_height * scale;
		/* (a soft shadow under it, as Halo 2's) */
		for (shadow = 1; shadow >= 0; shadow--)
		{
			pixel32 color = shadow ? h2_menu_color(alpha * 0.6f, 0.0f, 0.0f, 0.0f) : h2_menu_color(alpha, red, green, blue);

			h2_menu_draw_line(&frame, font, page, p, length, (pen + (real)shadow * 1.5f) / scale, -(baseline + (real)shadow * 1.5f) / scale,
				color);
		}
		p += length;
		if (*p == '\n')
			p++;
	}
	return TRUE;
}

/* a custom font's ascent and line height at a scale (h2_menu_hud_text's units), FALSE if it is not there:
h2_script_text.c places a chapter title's first line from its box's top */
boolean h2_menu_hud_text_metrics(short custom_font, real scale, real *ascent, real *line_height)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	long k;

	if (!name || strncmp(name, "h2\\", 3) || h2_menu.lobby_loading)
		return FALSE;
	h2_menu_load();
	if (!h2_menu.loaded)
		return FALSE;
	for (k = 0; k < h2_menu.file->font_count; k++)
	{
		struct h2_menu_file_font const *font = &h2_menu.file->fonts[k];

		if (font->custom_font == custom_font)
		{
			*ascent = (real)font->ascent * scale;
			*line_height = (real)(font->ascent + font->descent + font->leading) * scale;
			return TRUE;
		}
	}
	return FALSE;
}

/* whether the pause has the first controller (player_control.c): while it
is up the player stands still - a network game goes on under it, as the
retail game's, but its presses move the menu, not the player - and as it
closes the press that closed it (B, Start, A on an item) is let go of first,
not a melee or a jump as the game comes back */
boolean h2_menu_pause_has_controller(short gamepad_index)
{
	struct gamepad_state const *pad;

	if (gamepad_index != 0)
		return FALSE;
	if (h2_menu.pause)
		return TRUE;
	if (!h2_menu.pause_release)
		return FALSE;
	pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
	if ((pad && (pad->buttons[_gamepad_analog_button_a] || pad->buttons[_gamepad_analog_button_b] ||
		pad->buttons[_gamepad_binary_button_back] || pad->buttons[_gamepad_binary_button_start])) ||
		input_key_is_down(_key_return) || input_key_is_down(_key_escape))
		return TRUE;
	h2_menu.pause_release = FALSE;
	return FALSE;
}

/* (chat.c, through halo2_mode_menu_takes_pad) whether one of Halo 2's own
menus has the first controller - its main menu level, its pause and the
screens and dialogs under it, its lobby, a join on its way in, its postgame
report -: the d-pad moves through it, so the quick chat lines wait */
boolean h2_menu_takes_pad(void)
{
	return h2_menu_scene() || h2_menu.pause || h2_menu.pause_release || h2_menu.lobby || h2_menu_lobby_shown() ||
		h2_menu_join_holds_input() || h2_menu_postgame_up();
}

boolean h2_menu_pause_test(char const *id);
extern unsigned long halo_map_generation;
/* ---- APPEARANCE's turning player model, as the retail
Xbox game shows it (public captures of APPEARANCE), on the Xbox's files and
MCC's (in the bracket at the screen's lower right there): the
profile's model - mainmenu.map's own appearance bipeds, alpha_masterchief
and alpha_elite (its scenario's palette; the Spartan's masterchief if the
level has no such) - in the profile's armour colours, standing at the
screen's right beside the list, over the screen (and under a chooser
opened from it: the choice seen on it before it is taken). A biped made in
the menu's level, out of the level's own drawing (its invisible flag);
drawn alone after the frame through a camera of its own (render_objects.c
render_object_alone). The place, measured on the captures: its middle 488
pixels across, 228 down, 330 tall. Also the weapon the captures
show in its hands (battle rifle, plasma rifle), stood on the level's
ground and updated as a unit is (its idle, its aim, its hands on the
weapon), held at the captures' angle, and lit by a light of its own.
HALO_H2_MENU_MODEL=0: none; HALO_H2_MENU_MODEL_LOG=1 logs it (=2 its
graph's animations too). */

#include "objects/objects.h"
#include "render/render_cameras.h"

#include "h2_player_models.h"
#include "h2_emblem_net.h"
#include "models/model_animation_definitions.h"
#include "physics/collisions.h"

void render_object_alone(long object_index, struct render_camera const *camera, struct render_lighting const *lighting);

enum
{
	/* (units: the menu's, two a pixel; the place's middle from the screen's) */
	H2_MENU_MODEL_X = 336,
	H2_MENU_MODEL_Y = 24,
	H2_MENU_MODEL_TALL = 660,
	H2_MENU_MODEL_VIEW_WIDE = 600,
	H2_MENU_MODEL_VIEW_TALL = 720,
	/* (a turn in this long) */
	H2_MENU_MODEL_TURN_MS = 12000,
	/* (its facing, from the camera's: as the captures show it) */
	H2_MENU_MODEL_RETAIL_DEGREES = 310,
	/* (the Spartan in its ui idle, the rifle low at the
	chest: its retail captures' angle) */
	H2_MENU_MODEL_UI_DEGREES = 340,
	/* (and the Elite's, its plasma rifle pointing the screen's left) */
	H2_MENU_MODEL_ELITE_DEGREES = 290,
};
#define H2_MENU_MODEL_ELITE_FURTHER 1.15f
#define H2_MENU_MODEL_ELITE_LOWER (-0.1f)

static struct
{
	long object;
	long definition;
	long weapon;
	short model;
	real_point3d position;
	unsigned long started;
	long ticked;
	boolean grounded;
	real height, middle;
	short colors[2];
} h2_menu_model = { NONE, NONE, NONE, -1 };

static boolean h2_menu_model_wanted(void)
{
	char const *setting = getenv("HALO_H2_MENU_MODEL");
	short top;

	if ((setting && !strcmp(setting, "0")) || !h2_menu_scene() || !h2_menu.loaded || !game_in_progress() ||
		h2_menu.depth < 1)
	{
		return FALSE;
	}
	top = h2_menu.stack[h2_menu.depth - 1];
	return top == H2_MENU_SCREEN_APPEARANCE ||
		(H2_MENU_CHOOSER_SCREEN(top) && h2_menu.depth >= 2 && h2_menu.stack[h2_menu.depth - 2] == H2_MENU_SCREEN_APPEARANCE);
}

static void h2_menu_model_delete(void)
{
	if (h2_menu_model.object != NONE && object_try_and_get(h2_menu_model.object))
		object_delete(h2_menu_model.object);
	h2_menu_model.object = NONE;
	h2_menu_model.definition = NONE;
	h2_menu_model.weapon = NONE;
}

/* the model's biped in this level: the appearance's own, else the Spartan */
static long h2_menu_model_definition(short model)
{
	long tag = h2_player_models_biped(model == 1 ? H2_PLAYER_MODEL_ELITE : H2_PLAYER_MODEL_SPARTAN);

	/* (no Elite made: the Spartan) */
	if (tag == NONE && model == 1)
		tag = h2_player_models_biped(H2_PLAYER_MODEL_SPARTAN);
	return tag;
}

static void h2_menu_model_update(void)
{
	struct h2_emblem emblem;
	struct object_datum *object;
	long definition;
	real angle;
	real_vector3d forward, up = { 0.0f, 0.0f, 1.0f };
	boolean log = getenv("HALO_H2_MENU_MODEL_LOG") != NULL;

	if (!h2_menu_model_wanted())
	{
		if (h2_menu_model.object != NONE)
		{
			h2_menu_model_delete();
			if (log)
				platform_log("h2 menu model: let go");
		}
		return;
	}
	h2_menu_appearance_shown(&emblem);
	definition = h2_menu_model_definition(emblem.model);
	if (definition == NONE)
	{
		static boolean said;

		if (!said)
			platform_log("h2 menu model: no appearance biped in %s", tag_get_name(global_scenario_index));
		said = TRUE;
		return;
	}
	/* (a new model, or another chosen: made again, about the frame's camera) */
	if (h2_menu_model.object == NONE || !object_try_and_get(h2_menu_model.object) || h2_menu_model.definition != definition)
	{
		struct object_placement_data data;
		struct observer_result const *camera = observer_get_camera(0);

		h2_menu_model_delete();
		object_placement_data_new(&data, definition, NONE);
		if (camera)
		{
			data.position.x = camera->position.x - camera->forward.i * 2.0f;
			data.position.y = camera->position.y - camera->forward.j * 2.0f;
			data.position.z = camera->position.z - camera->forward.k * 2.0f;
		}
		/* (stood on the level's ground below, if it has
		level ground there - then updated as any unit is, its idle's aim
		and its hands on the weapon (weapon IK) the unit's own; in the air
		it would fall, so there it is posed here, its idle stepped) */
		h2_menu_model.grounded = FALSE;
		if (!getenv("HALO_H2_MENU_MODEL_AIR"))
		{
			struct collision_result collision;
			real_vector3d down = { 0.0f, 0.0f, -2000.0f };

			if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
					&data.position, &down, NONE, &collision) && collision.plane.n.k > 0.8f)
			{
				data.position = collision.point;
				data.position.z += 0.02f;
				h2_menu_model.grounded = TRUE;
			}
		}
		h2_menu_model.position = data.position;
		h2_menu_model.object = object_new(&data);
		h2_menu_model.definition = definition;
		h2_menu_model.model = emblem.model;
		if (!h2_menu_model.started)
			h2_menu_model.started = system_milliseconds();
		platform_log("h2 menu model: %s made (object %08lx) at %.2f %.2f %.2f%s", tag_get_name(definition), (unsigned long)h2_menu_model.object,
			data.position.x, data.position.y, data.position.z, h2_menu_model.grounded ? " (on the ground)" : " (in the air)");
		if (h2_menu_model.object == NONE)
			return;
		/* (in its hands the weapon the retail captures show -
		the battle rifle for the Spartan, the plasma rifle for the Elite -,
		made in mainmenu.map's level for it (h2_weapons.c); none if not made) */
		h2_menu_model.weapon = NONE;
		{
			long weapon_tag = tag_loaded('weap', emblem.model == 1 ? "h2\\weapons\\plasma_rifle" : "h2\\weapons\\battle_rifle");

			if (weapon_tag != NONE)
			{
				struct object_placement_data weapon_data;
				long weapon;

				object_placement_data_new(&weapon_data, weapon_tag, h2_menu_model.object);
				weapon_data.position = data.position;
				weapon = object_new(&weapon_data);
				if (weapon != NONE && !unit_add_weapon_to_inventory(h2_menu_model.object, weapon, _unit_add_weapon_replace))
				{
					object_delete(weapon);
					weapon = NONE;
				}
				h2_menu_model.weapon = weapon;
			}
			if (log)
				platform_log("h2 menu model: weapon %s (%08lx)", weapon_tag != NONE ? tag_get_name(weapon_tag) : "not made",
					(unsigned long)h2_menu_model.weapon);
		}
		/* (standing idle holding it: its graph's idle for the weapon's
		class, chosen as a unit's is - the object is never updated by the
		level, out of every active cluster: its frames stepped here) */
		if (h2_menu_model.weapon != NONE)
			unit_port_ready_desired_weapon(h2_menu_model.object);
		unit_port_animation_set_idle(h2_menu_model.object);
		h2_menu_model.ticked = game_time_get();
		if (log)
		{
			struct object_datum const *made = object_get(h2_menu_model.object);
			long graph = made->object.animation.animation_graph_index;

			if (graph != NONE && !strcmp(getenv("HALO_H2_MENU_MODEL_LOG"), "2"))
			{
				struct animation_graph const *definition = animation_graph_definition_get(graph);
				long a;

				for (a = 0; a < definition->animations.count; a++)
					platform_log("h2 menu model: graph animation %ld %s (%d frames)", a,
						TAG_BLOCK_GET_ELEMENT(&definition->animations, a, struct animation)->name,
						TAG_BLOCK_GET_ELEMENT(&definition->animations, a, struct animation)->frame_count);
			}
			platform_log("h2 menu model: idle animation %d %s", made->object.animation.state.index,
				graph != NONE && made->object.animation.state.index >= 0 ?
				TAG_BLOCK_GET_ELEMENT(&animation_graph_definition_get(graph)->animations, made->object.animation.state.index, struct animation)->name : "-");
		}
	}
	/* (its idle's frames, a tick at a time, looping) */
	{
		struct object_datum *animated = object_get(h2_menu_model.object);
		long graph = animated->object.animation.animation_graph_index;
		long now = game_time_get();

		if (h2_menu_model.grounded)
		{
			SET_FLAG(object_header_get(h2_menu_model.object)->flags, _object_header_automatically_deactivate_bit, FALSE);
			object_activate(h2_menu_model.object);
		}
		else if (graph != NONE && animated->object.animation.state.index >= 0 && now != h2_menu_model.ticked)
		{
			struct animation const *animation = TAG_BLOCK_GET_ELEMENT(&animation_graph_definition_get(graph)->animations,
				animated->object.animation.state.index, struct animation);
			long steps = now - h2_menu_model.ticked;

			if (steps < 0 || steps > 30)
				steps = 1;
			h2_menu_model.ticked = now;
			if (animation->frame_count > 0)
				animated->object.animation.state.frame_index = (short)((animated->object.animation.state.frame_index + steps) % animation->frame_count);
			object_compute_node_matrices_recursive(h2_menu_model.object);
		}
	}
	object = object_get(h2_menu_model.object);
	/* (out of the level's own drawing) */
	SET_FLAG(object->object.flags, _object_invisible_bit, TRUE);
	/* (held in the retail captures' pose - its left side to
	the viewer, facing the screen's left, the weapon at the ready: every
	retail still, across 50 s of one tour, shows it so. HALO_H2_MENU_MODEL_TURN=1
	turns it once in 12 s instead; HALO_H2_MENU_MODEL_ANGLE=<degrees>
	holds it at another angle) */
	angle = (real)(h2_menu_model.model == 1 ? H2_MENU_MODEL_ELITE_DEGREES :
		!getenv("HALO_H2_MENU_MODEL_READY") ? H2_MENU_MODEL_UI_DEGREES : H2_MENU_MODEL_RETAIL_DEGREES) / 57.29578f;
	if (getenv("HALO_H2_MENU_MODEL_TURN") && strcmp(getenv("HALO_H2_MENU_MODEL_TURN"), "0"))
		angle = (real)((system_milliseconds() - h2_menu_model.started) % H2_MENU_MODEL_TURN_MS) / (real)H2_MENU_MODEL_TURN_MS * 2.0f * 3.14159265f;
	if (getenv("HALO_H2_MENU_MODEL_ANGLE"))
		angle = (real)atof(getenv("HALO_H2_MENU_MODEL_ANGLE")) / 57.29578f;
	forward.i = (real)cos(angle), forward.j = (real)sin(angle), forward.k = 0.0f;
	/* (on the ground: turned where it stands, its physics' place kept) */
	object_set_position(h2_menu_model.object, h2_menu_model.grounded ? NULL : &h2_menu_model.position, &forward, &up);
	if (h2_menu_model.grounded)
	{
		/* (controlled as a player's unit is: facing, aiming and looking the
		turn's way, level, the weapon in hand, nothing pressed) */
		struct h2_menu_model_control
		{
			char animation_state;
			char aiming_speed;
			word control_flags;
			short weapon_index;
			short grenade_index;
			short zoom_level;
			short pad;
			real_vector3d throttle;
			real primary_trigger;
			real_vector3d facing_vector;
			real_vector3d aiming_vector;
			real_vector3d looking_vector;
		} control;

		memset(&control, 0, sizeof(control));
		/* (the Spartan in its alert seat - its graph's "ui"
		mode in mainmenu.map, the rifle held low at the chest as the retail
		captures show it (h2_animation.c); the Elite, whose graph has no ui
		mode, at the ready as retail. HALO_H2_MENU_MODEL_READY=1: the
		Spartan at the ready too) */
		control.animation_state = h2_menu_model.model != 1 && !getenv("HALO_H2_MENU_MODEL_READY") ?
			_unit_animation_state_alert : _unit_animation_state_in_combat;
		control.weapon_index = h2_menu_model.weapon != NONE ? 0 : NONE;
		control.grenade_index = NONE;
		control.zoom_level = NONE;
		control.facing_vector = control.aiming_vector = control.looking_vector = forward;
		unit_control(h2_menu_model.object, (struct unit_control_data const *)&control);
	}
	object->object.translational_velocity.i = object->object.translational_velocity.j = object->object.translational_velocity.k = 0.0f;
	/* (the profile's armour colours: the appearance's primary and secondary) */
	{
		unsigned long rgb[2];
		int c;

		rgb[0] = h2_emblem_color_rgb((short)emblem.colors[0]);
		rgb[1] = h2_emblem_color_rgb((short)emblem.colors[1]);
		for (c = 0; c < 2; c++)
		{
			real_rgb_color color;

			color.red = (real)((rgb[c] >> 16) & 0xFF) / 255.0f;
			color.green = (real)((rgb[c] >> 8) & 0xFF) / 255.0f;
			color.blue = (real)(rgb[c] & 0xFF) / 255.0f;
			object->object.base_change_colors[2 + c] = object->object.outgoing_change_colors[2 + c] = color;
		}
	}
	if (log)
	{
		static unsigned long last;

		if (system_milliseconds() - last > 1000)
		{
			last = system_milliseconds();
			platform_log("h2 menu model: at %.2f %.2f %.2f, sphere %.2f %.2f %.2f r %.2f, angle %.0f, animation %d frame %d, header %02x, "
				"weapon %d, unit state %d, airborne %d", object->object.position.x,
				object->object.position.y, object->object.position.z, object->object.bounding_sphere_center.x,
				object->object.bounding_sphere_center.y, object->object.bounding_sphere_center.z, object->object.bounding_sphere_radius,
				angle * 57.29578f, object->object.animation.state.index, object->object.animation.state.frame_index,
				(unsigned)object_header_get(h2_menu_model.object)->flags, ((struct unit_datum *)object)->unit.current_weapon_index,
				((struct unit_datum *)object)->unit.animation.state, TEST_FLAG(object->object.flags, _object_on_ground_bit));
			if (h2_menu_model.weapon != NONE && object_try_and_get(h2_menu_model.weapon))
			{
				struct object_datum const *weapon = object_get(h2_menu_model.weapon);

				platform_log("h2 menu model: weapon at %.2f %.2f %.2f, parent %08lx, header %02x, flags %08lx, sphere r %.2f",
					weapon->object.position.x, weapon->object.position.y, weapon->object.position.z,
					(unsigned long)weapon->object.parent_object_index, (unsigned)object_header_get(h2_menu_model.weapon)->flags,
					(unsigned long)weapon->object.flags, weapon->object.bounding_sphere_radius);
			}
		}
	}
}

/* (render.c, after the frame's window) the model drawn alone through its
own camera, in its place at the screen's right */
void h2_menu_model_render(struct render_camera const *main_camera)
{
	struct render_camera camera;
	struct object_datum *object;
	struct h2_menu_frame frame;
	real distance, radius, fov = 0.42f;
	real_point3d middle;

	if (h2_menu_model.object == NONE || !h2_menu_model_wanted() || !(object = object_try_and_get(h2_menu_model.object)))
		return;
	h2_menu_frame_get(&frame);
	/* (MCC's files: its place at the screen's scale, as APPEARANCE's own
	pieces are drawn (h2_menu_draw_screen), so the model stands where the
	Xbox's does among them - not over the corner piece at its feet) */
	if (!h2_menu_xbox() && !h2_menu.pause)
		frame.scale *= H2_MENU_VISTA_MAIN_SCALE;
	camera = *main_camera;
	camera.viewport_bounds.x0 = (short)(frame.x + (real)(H2_MENU_MODEL_X - H2_MENU_MODEL_VIEW_WIDE / 2) * frame.scale);
	camera.viewport_bounds.x1 = (short)(frame.x + (real)(H2_MENU_MODEL_X + H2_MENU_MODEL_VIEW_WIDE / 2) * frame.scale);
	camera.viewport_bounds.y0 = (short)(frame.y - (real)(H2_MENU_MODEL_Y + H2_MENU_MODEL_VIEW_TALL / 2) * frame.scale);
	camera.viewport_bounds.y1 = (short)(frame.y - (real)(H2_MENU_MODEL_Y - H2_MENU_MODEL_VIEW_TALL / 2) * frame.scale);
	camera.window_bounds = camera.viewport_bounds;
	/* (the model's height: its sphere's diameter, the view's height the
	place's over the model's) */
	radius = object->object.bounding_sphere_radius > 0.05f ? object->object.bounding_sphere_radius : 0.4f;
	middle = object->object.bounding_sphere_center;
	/* (the sphere's diameter is more than the model's height: 0.87 of
	it measured against the captures' 330 pixels) */
	distance = 0.87f * radius * ((real)H2_MENU_MODEL_VIEW_TALL / (real)H2_MENU_MODEL_TALL) / (real)tan(0.5f * fov);
	/* (the Elite's biped has the Spartan's sphere but stands
	taller - its head was cut off at the view's top -: seen from further
	and lower, as its retail captures frame it. HALO_H2_MENU_MODEL_FRAME=
	"further,lower" (the distance's factor, the camera's drop in the
	sphere's radii) for tests) */
	{
		real further = 1.0f, lower = 0.0f;
		char const *setting = getenv("HALO_H2_MENU_MODEL_FRAME");

		if (h2_menu_model.model == 1)
			further = H2_MENU_MODEL_ELITE_FURTHER, lower = H2_MENU_MODEL_ELITE_LOWER;
		if (setting)
		{
			float f, l;

			if (sscanf(setting, "%f,%f", &f, &l) == 2)
				further = f, lower = l;
		}
		distance *= further;
		middle.z -= lower * radius;
	}
	camera.vertical_field_of_view = fov;
	camera.position.x = middle.x + distance;
	camera.position.y = middle.y;
	camera.position.z = middle.z;
	camera.forward.i = -1.0f, camera.forward.j = 0.0f, camera.forward.k = 0.0f;
	camera.up.i = 0.0f, camera.up.j = 0.0f, camera.up.k = 1.0f;
	camera.mirrored = FALSE;
	camera.z_near = 0.02f;
	camera.z_far = distance + 4.0f * radius;
	/* (its own light, not the menu scene's lightmap where it
	stands - that left it darker than the retail captures: an ambient, a key
	light from the front, above and the screen's left, and a cool fill from
	behind at the right, as the captures' highlights fall. Tests:
	HALO_H2_MENU_MODEL_LIGHT="ambient,key,fill") */
	{
		struct render_lighting lighting;
		real ambient = 0.34f, key = 0.95f, fill = 0.30f;
		char const *setting = getenv("HALO_H2_MENU_MODEL_LIGHT");

		if (setting)
		{
			float a, k, f;

			if (sscanf(setting, "%f,%f,%f", &a, &k, &f) == 3)
				ambient = a, key = k, fill = f;
		}
		memset(&lighting, 0, sizeof(lighting));
		lighting.ambient_color.red = lighting.ambient_color.green = ambient;
		lighting.ambient_color.blue = ambient * 1.08f;
		lighting.distant_light_count = 2;
		lighting.distant_lights[0].color.red = lighting.distant_lights[0].color.green = lighting.distant_lights[0].color.blue = key;
		lighting.distant_lights[0].direction.i = -0.76f;
		lighting.distant_lights[0].direction.j = 0.38f;
		lighting.distant_lights[0].direction.k = -0.53f;
		lighting.distant_lights[1].color.red = fill * 0.8f;
		lighting.distant_lights[1].color.green = fill * 0.9f;
		lighting.distant_lights[1].color.blue = fill;
		lighting.distant_lights[1].direction.i = 0.60f;
		lighting.distant_lights[1].direction.j = -0.64f;
		lighting.distant_lights[1].direction.k = -0.48f;
		lighting.reflection_tint_color.alpha = 1.0f;
		lighting.reflection_tint_color.red = lighting.reflection_tint_color.green = lighting.reflection_tint_color.blue = 0.6f;
		lighting.shadow_vector.k = -1.0f;
		lighting.shadow_color.red = lighting.shadow_color.green = lighting.shadow_color.blue = 1.0f;
		SET_FLAG(object->object.flags, _object_invisible_bit, FALSE);
		render_object_alone(h2_menu_model.object, &camera, getenv("HALO_H2_MENU_MODEL_LIGHT") && !strcmp(getenv("HALO_H2_MENU_MODEL_LIGHT"), "scene") ?
			NULL : &lighting);
	}
	SET_FLAG(object->object.flags, _object_invisible_bit, TRUE);
}

void h2_menu_main_menu_update(void)
{
	static unsigned long main_menu_since;

	/* (tests: HALO_TEST_H2_PAUSE="<ticks>:<item id>" - once a Halo 2 level
	has played that many ticks, its pause menu's item chosen, once a level:
	"900:save_and_quit") */
	{
		static char const *setting = (char const *)-1;
		static long done_for = NONE;

		if (setting == (char const *)-1)
			setting = getenv("HALO_TEST_H2_PAUSE");
		if (setting && strchr(setting, ':') && game_in_progress() && !h2_menu_scene() && !h2_menu.pause &&
			global_scenario_index != NONE && done_for != (long)halo_map_generation && game_time_get() >= atol(setting))
		{
			done_for = (long)halo_map_generation;
			platform_log("h2 pause test: at tick %ld", (long)game_time_get());
			h2_menu_pause_test(strchr(setting, ':') + 1);
		}
	}
	h2_menu_level_textures_update();
	/* (Delta's services for Halo 2's screens, before any of them is asked) */
	ark_halo2_services_start();
	h2_menu_social_act_update();
	h2_menu_clans_update();
	if (h2_menu_scene() && h2_menu.loaded && !h2_menu.lobby && main_menu_is_active())
		h2_menu_social_offer_invites(h2_menu_screen());
	h2_menu_presence_update();
	h2_menu_lobby_update();
	/* (the squad: the Delta party - its leader's lobby told, a member
	following it, an invite asked about at the main menu or XBOX LIVE) */
	{
		short top = h2_menu.depth > 0 ? h2_menu_screen() : NONE;

		h2_party_update(system_milliseconds(), h2_menu.loaded && h2_menu_scene() && !h2_menu.leaving && !h2_menu.lobby &&
			(top == H2_MENU_SCREEN_MAIN || top == H2_MENU_SCREEN_LIVE || top == H2_MENU_SCREEN_SQUAD_BROWSER));
	}
	h2_menu_code_watch();
	h2_menu_squad_join_update();
	h2_menu_model_update();
	/* (the settings panel's Open the game hub while this menu is up: this
	engine's menus are not running then, so it is answered here) */
	if (h2_menu_scene() && h2_menu.loaded && __atomic_load_n(&halo_hub_request, __ATOMIC_ACQUIRE))
	{
		__atomic_store_n(&halo_hub_request, 0, __ATOMIC_RELEASE);
		h2_menu_hub_leave();
	}
	if (h2_menu.pause_fallback)
	{
		char const *name = h2_menu.pause_fallback;

		h2_menu.pause_fallback = NULL;
		platform_log("h2 pause: this engine's pause %s", ui_widget_load_by_name_or_tag(name, NONE, NULL, 0, NONE, NONE, NONE) ?
			"opened" : "not opened");
	}

	/* (a game started from this menu: once it has begun - a level not this
	menu's, this engine's main menu gone - and this engine's main menu is up
	again, this menu is asked for again) */
	if (h2_menu.returning && h2_menu_wanted())
	{
		if (!main_menu_is_active() && game_in_progress() && !h2_menu_scene())
		{
			h2_menu.away = TRUE;
			if (h2_menu.game_kind == 0)
				h2_menu_split_players_note();
		}
		else if (main_menu_is_active() && h2_menu.away && (global_network_game_server_get() || global_network_game_client_get()))
		{
			/* (a network game's end: its lobby again, the party kept - as
			Halo 2's after a custom game -, Halo 2's drawn over it once it
			is up; a split screen game's too) */
			h2_menu.away = FALSE;
			h2_menu.split_rejoin = h2_menu.game_kind == 0;
			platform_log("h2 menu: the game over: back to Halo 2's lobby");
		}
		else if (main_menu_is_active() && h2_menu.away && h2_menu.game_kind == 0 && h2_menu.map[0] && !h2_menu.lobby_again)
		{
			/* (a split screen game's end: its pregame lobby again, as Halo
			2's - the local game asked for once more, its map and game type
			the same; once: a lobby left is not asked for again) */
			h2_menu.away = FALSE;
			h2_menu.lobby_again = TRUE;
			h2_menu.split_rejoin = TRUE;
			platform_log("h2 menu: the game over: back to Halo 2's split screen lobby (%s on %s)", h2_menu.variant, h2_menu.map);
			network_test_request(h2_menu.map, h2_menu.variant, TRUE);
		}
		else if (main_menu_is_active() && h2_menu.away)
		{
			/* (a game left with its error dialog already up - the host's
			build another, h2_net_stamp.c, said as the main menu came back -:
			kept, as the main menu's load below would close it) */
			if (h2_menu.depth > 0 && h2_menu.stack[h2_menu.depth - 1] == H2_MENU_SCREEN_ERROR && h2_menu.reopen <= 0)
				h2_menu.reopen = H2_MENU_SCREEN_ERROR;
			h2_menu.returning = h2_menu.away = FALSE;
			h2_menu.asked = FALSE;
			h2_menu.scenario_index = NONE;  /* (its file read again: the tag index may be the same) */
			platform_log("h2 menu: the game over: back to Halo 2's main menu");
		}
	}
	/* (Halo 2 mode: this engine's main menu back while this menu was asked
	for and no game of this menu's is on - a join refused, a load that went
	back -: this menu asked for again, at once; this engine's menu is only
	ever its stand-in, h2_menu_shell_standing_in) */
	{
		static unsigned long stuck_since;

		if (h2_menu.asked && !h2_menu.outside_join && !h2_menu_keyboard.looking_up && halo2_mode_game() == 2 && h2_menu_wanted() && main_menu_is_active() && game_in_progress() &&
			!h2_menu_scene() && !h2_menu_lobby_shown() && !h2_menu.lobby &&
			/* (a game asked for that never came: no level of its, no network
			game - Xbox Live's join refused) */
			(!h2_menu.returning || (!h2_menu.away && !global_network_game_server_get() && !global_network_game_client_get())))
		{
			if (!stuck_since)
				stuck_since = system_milliseconds() | 1;
			else if (system_milliseconds() - stuck_since > (h2_menu.returning ? 3000UL : 1500UL))
			{
				stuck_since = 0;
				h2_menu.returning = FALSE;
				h2_menu.asked = FALSE;
				h2_menu.hub_now = TRUE;
				h2_menu.scenario_index = NONE;
				platform_log("h2 menu: this engine's main menu came back: Halo 2's asked for again");
			}
		}
		else
			stuck_since = 0;
	}
	if (h2_menu.asked || !h2_menu_wanted() || !main_menu_is_active())
	{
		main_menu_since = 0;
		return;
	}
	/* (Halo 2 mode's shell - halo2_mode.c -: this engine's main menu's map is
	Halo 2's main menu itself, up already: nothing to ask for) */
	if (h2_menu_scene())
	{
		h2_menu.asked = TRUE;
		h2_menu.hub_now = FALSE;
		platform_log("h2 menu: Halo 2's main menu is the main menu (%s)", h2_menu.hub ? "the hub" : "HALO_H2_MENU");
		return;
	}
	/* (a join from outside this menu still to begin - the command line's
	address, another title's game's invite -: this engine's main menu, where
	it begins, kept until it has, h2_menu_join_from_outside) */
	{
		boolean direct_join_command_line_pending(void);

		if (direct_join_command_line_pending() ||
			(getenv("HALO_TITLE_JOIN") && getenv("HALO_TITLE_JOIN")[0]))
		{
			return;
		}
	}
	/* (once this engine's main menu has been up a moment: its own start,
	and the scripted tests' presses, which begin from it, done first) */
	if (!main_menu_since)
		main_menu_since = system_milliseconds() | 1;
	/* (and a scripted pad's run, HALO_TEST_PAD: once its start - the main
	menu up a second, xinput_sdl.c - is met) */
	/* (port: in Halo 2 mode too, once this engine's main menu's game runs) */
	if ((system_milliseconds() - main_menu_since < 2500 && !h2_menu.hub_now) || (halo2_mode_active() && !game_in_progress()))
		return;
	if (HALO_ENV_TICK("HALO_TEST_PAD") && HALO_ENV_TICK("HALO_TEST_PAD")[0] && !h2_menu.hub_now)
	{
		int test_input_main_menu_ready(void);

		if (!test_input_main_menu_ready())
			return;
	}
	h2_menu.asked = TRUE;
	h2_menu.hub_now = FALSE;
	platform_log("h2 menu: Halo 2's main menu asked for (%s)", h2_menu.hub ? "the hub" : "HALO_H2_MENU");
	main_set_map_name("scenarios\\ui\\mainmenu\\mainmenu");
}


/* (Halo 2 mode) whether the version is drawn: on Halo 2's main menu itself
alone (its first screen, no screen, lobby, postgame report or pause over
it), as the main menu's version box was */
boolean h2_menu_postgame_up(void);
boolean h2_menu_version_shown(void)
{
	return h2_menu_scene() && h2_menu.depth == 1 && h2_menu.stack[0] == H2_MENU_SCREEN_MAIN &&
		!h2_menu.lobby && !h2_menu.pause && !h2_menu_lobby_shown() && !h2_menu_postgame_up();
}

/* (Halo 2 mode) whether this engine's main menu is up only as Halo 2's
front end's stand-in - its level (ui.map) loaded, Halo 2's main menu not
yet, no lobby of Halo 2's over it -: then nothing of it is drawn, heard or
pressed (halo2_mode.c: its widgets, the overlay's main menu, its music,
its loading screen) */
boolean h2_menu_shell_standing_in(void)
{
	if (halo2_mode_game() != 2 || !h2_menu_wanted() || h2_menu_scene() || h2_menu_lobby_shown() || h2_menu.lobby)
		return FALSE;
	if (HALO_ENV_TICK("HALO_TEST_PAD") && HALO_ENV_TICK("HALO_TEST_PAD")[0])
		return FALSE;
	return main_menu_is_active();
}

/* (h2_sound.c, as the level loads) the Halo 2 sounds the main menu plays,
as the maps name them without "sound\" ("S:" kept stereo): none on
another level */
long h2_menu_sound_names(char const **names, long maximum)
{
	struct tag_iterator iterator;
	long scenario_index, k;

	tag_iterator_new(&iterator, SCENARIO_TAG);
	scenario_index = tag_iterator_next(&iterator);
	if (scenario_index == NONE || strcmp(tag_get_name(scenario_index), "h2\\mainmenu"))
		return 0;
	for (k = 0; k < (long)NUMBEROF(h2_menu_sounds) && k < maximum; k++)
		names[k] = h2_menu_sounds[k];
	return k;
}

/* ---------- Halo 2's postgame carnage report (the "pcr") */

/*
Halo 2's own report over a Halo 2 level's game end, when this menu is the
game's (HALO_H2_MENU, the hub's Halo 2; HALO_H2_PCR=1 asks for it alone,
0 never): Halo 2's postgame statistics screen - a tab bar over
the pages, each a list of the
players, every page with the player's name and emblem, a player who left in
grey, A=SELECT B=BACK -, the pages and columns its tabs' (their string ids
in v18 of each tab, by Halo 2's postgame string list, werds):
  team stats    Team, Place, Score (a team game's; the first tab shown when
                there are teams - v18 of the screen)
  player stats  Player, Place, the game type's two (Slayer: avg_life as
                m:ss - the seconds alive over the deaths and one -, and
                best_spree; CTF: flag_saves - its carrier's kills -,
                flag_assists - its grabs -; Oddball: kills_on_ball,
                kills_from_ball; King: kills_on_hill, kills_from_hill;
                Territories: terrs_taken, terrs_lost), Score
  kill stats    Player, Kills, Assists, Deaths, Suicides
  pvp stats     Player, pvp_killed, pvp_killed_by - against the focused row's
                player
  medal stats   Player, total_medals, best_medal - up to eight medals' names
                from the highest kind down, the chains' and the sprees'
                highest alone
Halo 2's sixth tab (damage stats: shots hit, fired, the percentage, head
shots) is not here: this engine keeps no shots. The words are the player's
own map's (the level's HUD file carries Halo 2's postgame strings,
h2_hud_make.c), the look this menu's fonts (handel_gothic, conduit) and
colours; the team rows' colour Halo 2's team colour at its saturation
0.208 and value 0.792 (fill_row of list 459750). The numbers are the game's
record (carnage_report.c: a joiner's the host's, the medals h2_medals.c's).
The buttons are the game's own report's: A the host's lobby, B leaves; left
and right change the page, up and down the rows (the pvp page's focus).
*/

#include "carnage_report.h"
#include "h2_medals.h"
#include "h2_rules.h"


/* (the bars within a 16:9 view's 960 units: the game's view, not the
shell's wider frame) */
#define H2_PCR_TOP_BAR_Y 400.0f
#define H2_PCR_BOTTOM_BAR_Y (-400.0f)

enum
{
	H2_PCR_TAB_TEAM,
	H2_PCR_TAB_PLAYER,
	H2_PCR_TAB_KILLS,
	H2_PCR_TAB_PVP,
	H2_PCR_TAB_MEDALS,
	/* (the Xbox's sixth page, HIT STATS - the shots hit and
	fired, their percentage, and the head shots, h2_medals.c) */
	H2_PCR_TAB_HITS,
	NUMBER_OF_H2_PCR_TABS,
	H2_PCR_ROWS = 10,
	/* (the Xbox's: its list's sixteen rows) */
	H2_PCR_XBOX_ROWS = 16,
	H2_PCR_READ_MILLISECONDS = 250,
	/* (the time the report is read again for after it opens: the host's last numbers) */
	H2_PCR_SETTLE_MILLISECONDS = 5000,
	/* (a report is drawn every frame while it is up: one not drawn for this
	long belongs to a game that is over) */
	H2_PCR_STALE_MILLISECONDS = 3000,
};

static struct
{
	boolean up;
	short tab;
	long offset;        /* the first row shown */
	long focus;         /* the row focused (the pvp page's player) */
	unsigned long opened, read_time;
	/* when the report was last drawn: a report not drawn for a while was
	another game's (the game went on to its lobby and its next game with no
	frame of this in between to close it) */
	unsigned long drawn;
	char said[128];
	/* B asks first, as Halo 2 does: the question up, its row (0 stay, 1 leave) */
	boolean asking;
	short choice;
	/* what the player chose, for the game engine's update (0 none, 1 go on to
	the lobby, 2 leave) */
	short action;
	struct carnage_report report;
} h2_pcr;

/* the game's report read from the game itself - Ark's
carnage_report.c is not in this engine: its players (those who quit too,
greyed), ranked by their score as the game type gives it (a tie shares the
place), each with the game's statistics and Halo 2's counts (h2_medals.c);
a team game's teams' rows over them, ranked by the teams' scores. A
joiner's numbers are the host's, as the distributed netcode gives them */
extern struct game_variant global_variant;
boolean h3_gametypes_scored_by_player(void); /* (h3_gametypes.c) */

boolean carnage_report_read(struct carnage_report *report)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long k, j, team_score[CARNAGE_REPORT_MAXIMUM_TEAMS];
	short team_players[CARNAGE_REPORT_MAXIMUM_TEAMS];

	memset(report, 0, sizeof(*report));
	report->winning_team = NONE;
	report->winning_row = NONE;
	if (!game_engine || !player_data)
		return FALSE;
	report->type = global_variant.game_engine_index;
	/* (Halo 3's Infection: two teams, scored by the player) */
	report->teams = global_variant.universal_variant.teams && !h3_gametypes_scored_by_player() ? TRUE : FALSE;
	report->h2 = h2_medals_active();
	memset(team_players, 0, sizeof(team_players));
	data_iterator_new(&iterator, player_data);
	while ((player = data_iterator_next(&iterator)) != NULL && report->row_count < HALO_PORT_MAXIMUM_NETWORK_PLAYERS)
	{
		struct carnage_report_row *row = &report->rows[report->row_count];
		long player_index = iterator.datum_index, c;
		wchar_t score[64];

		memset(row, 0, sizeof(*row));
		row->player_index = player_index;
		row->team = report->teams ? (short)player->team_index : NONE;
		row->color = (short)player->network_player_data.primary_color_index;
		row->local = player->local_player_index != NONE;
		row->local_player_index = player->local_player_index;
		row->machine = (short)player->network_player_data.machine_index;
		row->quit = player->quit_out_of_game;
		for (c = 0; c < (long)NUMBEROF(player->name) && player->name[c] && c < (long)sizeof(row->name) - 1; c++)
			row->name[c] = player->name[c] < 0x80 ? (char)player->name[c] : '?';
		row->name[c] = 0;
		row->score_value = game_engine->get_player_score ? game_engine->get_player_score(player_index, _get_score_individual) : 0;
		score[0] = 0;
		if (game_engine->format_player_score)
			game_engine->format_player_score(player_index, score);
		for (c = 0; score[c] && c < (long)sizeof(row->score) - 1; c++)
			row->score[c] = score[c] < 0x80 ? (char)score[c] : '?';
		row->score[c] = 0;
		if (!row->score[0])
			snprintf(row->score, sizeof(row->score), "%ld", row->score_value);
		row->kills = player->statistics.kills[0];
		row->assists = player->statistics.assists[0];
		row->deaths = player->statistics.deaths;
		row->suicides = player->statistics.suicides;
		row->betrayals = player->statistics.friendly_fire_kills;
		row->shots_fired = player->statistics.shots_fired;
		row->shots_hit = player->statistics.shots_hit;
		if (report->type == game_engine_oddball)
			row->objective[1] = player->statistics.multiplayer_statistics.oddball_statistics.ball_carrier_kills;
		if ((row->h2_known = h2_medals_record(player_index, &row->h2)) != FALSE)
		{
			for (c = 0; c < H2_MEDAL_COUNT; c++)
				row->h2_medal_total += row->h2.counts[c];
		}
		if (row->team >= 0 && row->team < CARNAGE_REPORT_MAXIMUM_TEAMS)
			team_players[row->team]++;
		report->row_count++;
	}
	report->player_count = report->row_count;
	/* (the players' places: by score, a tie the same place) */
	for (k = 0; k < report->player_count; k++)
	{
		struct carnage_report_row *row = &report->rows[k];

		row->place = 0;
		for (j = 0; j < report->player_count; j++)
		{
			if (report->rows[j].score_value > row->score_value)
				row->place++;
			else if (j != k && report->rows[j].score_value == row->score_value)
				row->tied = TRUE;
		}
		if (row->place == 0 && !row->tied && !report->teams)
		{
			row->won = TRUE;
			report->winning_row = k;
		}
	}
	/* (the teams' rows, after the players') */
	if (report->teams)
	{
		for (k = 0; k < CARNAGE_REPORT_MAXIMUM_TEAMS; k++)
			team_score[k] = team_players[k] ? game_engine_get_team_score(k) : 0;
		for (k = 0; k < CARNAGE_REPORT_MAXIMUM_TEAMS && report->row_count < CARNAGE_REPORT_MAXIMUM_ROWS; k++)
		{
			struct carnage_report_row *row;
			static char const *const team_ids[CARNAGE_REPORT_MAXIMUM_TEAMS] = { "team0", "team1", "team2", "team3", "team4", "team5",
				"team6", "team7" };
			static char const *const team_words[CARNAGE_REPORT_MAXIMUM_TEAMS] = { "Red Team", "Blue Team", "Yellow Team", "Green Team",
				"Purple Team", "Orange Team", "Brown Team", "Pink Team" };

			if (!team_players[k])
				continue;
			row = &report->rows[report->row_count++];
			memset(row, 0, sizeof(*row));
			row->team_row = TRUE;
			row->team = (short)k;
			row->color = NONE;
			row->player_index = NONE;
			row->machine = NONE;
			row->local_player_index = NONE;
			snprintf(row->name, sizeof(row->name), "%s", h2_medals_word(team_ids[k], team_words[k]));
			row->score_value = team_score[k];
			snprintf(row->score, sizeof(row->score), "%ld", team_score[k]);
			for (j = 0; j < CARNAGE_REPORT_MAXIMUM_TEAMS; j++)
			{
				if (j != k && team_players[j] && team_score[j] > team_score[k])
					row->place++;
				else if (j != k && team_players[j] && team_score[j] == team_score[k])
					row->tied = TRUE;
			}
			for (j = 0; j < report->player_count; j++)
			{
				struct carnage_report_row const *member = &report->rows[j];

				if (member->team != k)
					continue;
				row->local |= member->local;
				row->kills += member->kills;
				row->assists += member->assists;
				row->deaths += member->deaths;
				row->suicides += member->suicides;
				row->betrayals += member->betrayals;
				row->shots_fired += member->shots_fired;
				row->shots_hit += member->shots_hit;
				row->h2_medal_total += member->h2_medal_total;
				/* (the head shots, for HIT STATS) */
				if (member->h2_known && row->h2.head_shots + member->h2.head_shots <= 0xFFFF)
					row->h2.head_shots = (uint16_t)(row->h2.head_shots + member->h2.head_shots);
			}
			if (row->place == 0 && !row->tied)
			{
				row->won = TRUE;
				report->winning_team = (short)k;
			}
			report->team_count++;
		}
	}
	/* (the rows in the report's order: a team game's players by their
	team's place, then their own; the teams' rows by place; ties in the
	order the game has them) */
	for (k = 1; k < report->row_count; k++)
	{
		struct carnage_report_row moved = report->rows[k];
		long moved_team_place = NONE;

		for (j = 0; j < report->row_count && report->teams; j++)
			if (report->rows[j].team_row && report->rows[j].team == moved.team)
				moved_team_place = report->rows[j].place;
		for (j = k - 1; j >= 0; j--)
		{
			struct carnage_report_row const *other = &report->rows[j];
			long other_team_place = NONE, i;
			boolean after;

			for (i = 0; i < report->row_count && report->teams; i++)
				if (report->rows[i].team_row && report->rows[i].team == other->team)
					other_team_place = report->rows[i].place;
			if (other->team_row != moved.team_row)
				after = other->team_row && !moved.team_row;
			else if (report->teams && !moved.team_row && other_team_place != moved_team_place)
				after = other_team_place > moved_team_place;
			else if (report->teams && !moved.team_row && other->team != moved.team)
				after = other->team > moved.team;
			else
				after = other->place > moved.place;
			if (!after)
				break;
			report->rows[j + 1] = report->rows[j];
		}
		report->rows[j + 1] = moved;
	}
	for (k = 0; k < report->row_count; k++)
		if (report->rows[k].won && !report->rows[k].team_row)
			report->winning_row = k;
	return report->row_count > 0;
}

boolean dedicated_server_active(void); /* (port/common/server/host/dedicated.c) */

boolean h2_menu_postgame_wanted(void)
{
	char const *setting = getenv("HALO_H2_PCR");

	/* (from the moment the game's end holds the screen - as the Halo 3 report
	opens then, before the scores' own drawing begins -, so that one stands
	down for the other) */
	if (!game_engine || !game_engine_running() || !game_engine_force_single_screen() || !h2_rules_level() || h2_menu_scene())
		return FALSE;
	/* (a dedicated server: no screen and no player of its own, so the report
	is nobody's - its game's end is still the report's, as this engine's
	scores aren't drawn either, but its art is never made: h2_menu_postgame_draw) */
	if (dedicated_server_active())
		return TRUE;
	if (setting && !strcmp(setting, "0"))
		return FALSE;
	if (!(setting && *setting) && !h2_menu_wanted())
		return FALSE;
	/* (the main menu's art - the report is mainmenu.map's
	pcr screen, as the lobby is its lobby -, made once at the game's end) */
	h2_menu.lobby_loading = TRUE;
	h2_menu_load();
	h2_menu.lobby_loading = FALSE;
	return h2_menu.loaded;
}

boolean h2_menu_postgame_up(void)
{
	return h2_pcr.up && system_milliseconds() - h2_pcr.drawn < H2_PCR_STALE_MILLISECONDS;
}

/* (game_engine.c, for its own A and B on the scores) what the player chose on
the report, once; 0 none yet */
int h2_menu_postgame_take(void)
{
	int action = h2_pcr.action;

	h2_pcr.action = 0;
	return action;
}

static void h2_pcr_place_text(long place, boolean tied, char *text, long size)
{
	long number = place + 1;
	char const *suffix = "th";

	if (number % 100 < 11 || number % 100 > 13)
		suffix = number % 10 == 1 ? "st" : number % 10 == 2 ? "nd" : number % 10 == 3 ? "rd" : "th";
	snprintf(text, (size_t)size, "%s%ld%s", tied ? "T" : "", number, suffix);
}

/* the game type's two columns of the player page (the engine's type: this
engine's game types, Halo 2's Territories on King's) */
static void h2_pcr_type_columns(struct carnage_report const *report, char const **first, char const **second)
{
	switch (report->type)
	{
	case game_engine_ctf:
		/* (Assault's: its medals' names, Bomb Planted and Bomb Carrier Kill) */
		if (assault_active())
		{
			*first = h2_medals_words(H2_MEDAL_BOMB_PLANT);
			*second = h2_medals_words(H2_MEDAL_BOMB_CARRIER_KILL);
			break;
		}
		*first = h2_medals_word("flag_saves", "Flag Saves");
		*second = h2_medals_word("flag_assists", "Flag Grabs");
		break;
	case game_engine_oddball:
		*first = h2_medals_word("kills_on_ball", "Kills on Ball");
		*second = h2_medals_word("kills_from_ball", "Kills from Ball");
		break;
	case game_engine_king:
		if (territories_active())
		{
			*first = h2_medals_word("terrs_taken", "Territories Taken");
			*second = h2_medals_word("terrs_lost", "Territories Lost");
		}
		else
		{
			*first = h2_medals_word("kills_on_hill", "Kills on Hill");
			*second = h2_medals_word("kills_from_hill", "Kills from Hill");
		}
		break;
	default:
		*first = h2_medals_word("avg_life", "Avg Life");
		*second = h2_medals_word("best_spree", "Best Spree");
		break;
	}
}

static void h2_pcr_type_values(struct carnage_report const *report, struct carnage_report_row const *row, char *first,
	char *second, long size)
{
	switch (report->type)
	{
	case game_engine_ctf:
		if (assault_active())
		{
			snprintf(first, (size_t)size, "%d", (int)row->h2.counts[H2_MEDAL_BOMB_PLANT]);
			snprintf(second, (size_t)size, "%d", (int)row->h2.counts[H2_MEDAL_BOMB_CARRIER_KILL]);
			break;
		}
		snprintf(first, (size_t)size, "%d", (int)row->h2.counts[H2_MEDAL_FLAG_CARRIER_KILL]);
		snprintf(second, (size_t)size, "%d", (int)row->h2.counts[H2_MEDAL_FLAG_GRAB]);
		break;
	case game_engine_oddball:
		/* (kills_on_ball, statistic 26, the carrier killed; kills_from_ball,
		25, a kill with the ball) */
		snprintf(first, (size_t)size, "%ld", row->objective[1]);
		snprintf(second, (size_t)size, "%ld", row->objective[0]);
		break;
	case game_engine_king:
		/* (h2_medals.c: King's kills on the hill and from it, Territories'
		taken and lost) */
		snprintf(first, (size_t)size, "%d", (int)row->h2.type_counts[0]);
		snprintf(second, (size_t)size, "%d", (int)row->h2.type_counts[1]);
		break;
	default:
	{
		long seconds = row->team_row ? 0 : (long)(row->h2.life_ticks / TICKS_PER_SECOND) / (row->deaths + 1);

		if (row->team_row)
			snprintf(first, (size_t)size, "-");
		else
			snprintf(first, (size_t)size, "%ld:%02ld", seconds / 60, seconds % 60);
		snprintf(second, (size_t)size, "%d", (int)row->h2.best_spree);
		break;
	}
	}
}

/* the medal page's medals: from the highest kind down, the chains' and the
sprees' highest alone, at most eight. Each of
Halo 2's medal strings is one character of the player's fonts, its picture
(U+E065..U+E091: MCC's h2_fonts; the menu file's report font keeps them);
a player's map or font without them shows the name in words */
static void h2_pcr_medal_row(struct h2_menu_frame const *frame, unsigned char font, struct carnage_report_row const *row, real left,
	real top, real red, real green, real blue)
{
	struct h2_menu_file_font const *file_font = &h2_menu.file->fonts[font];
	struct bitmap_data *page = h2_menu_bitmap(h2_menu.font_tags[font]);
	boolean chain = FALSE, spree = FALSE;
	int medal, shown = 0;
	real pen = left;

	for (medal = H2_MEDAL_COUNT - 1; medal >= 0 && shown < 8; medal--)
	{
		if (!row->h2.counts[medal])
			continue;
		if (medal >= H2_MEDAL_5_KILLS_IN_A_ROW && medal <= H2_MEDAL_25_KILLS_IN_A_ROW)
		{
			if (spree)
				continue;
			spree = TRUE;
		}
		else if (medal <= H2_MEDAL_MULTIPLE_KILL_7)
		{
			if (chain)
				continue;
			chain = TRUE;
		}
		{
			unsigned char const *words = (unsigned char const *)h2_medals_words(medal);
			long character = (words[0] & 0xF0) == 0xE0 && words[1] && words[2] ?
				((long)(words[0] & 0x0F) << 12) | ((long)(words[1] & 0x3F) << 6) | (long)(words[2] & 0x3F) : NONE;
			long slot = character - H2_MENU_FIRST_MEDAL_CHARACTER;
			struct h2_menu_file_glyph const *g = slot >= 0 && slot < H2_MENU_MEDAL_GLYPHS ? &file_font->medals[slot] : NULL;

			if (g && g->width && page)
			{
				real x0 = frame->x + pen * frame->scale, y0 = frame->y - top * frame->scale;
				real gs = g->scale > 0 ? (real)g->scale : 1.0f;

				h2_menu_quad(page, x0, y0, x0 + (real)g->width * gs * frame->scale, y0 + (real)g->height * gs * frame->scale,
					(real)g->x / (real)file_font->page_width, (real)g->y / (real)file_font->page_height,
					(real)(g->x + g->width) / (real)file_font->page_width, (real)(g->y + g->height) / (real)file_font->page_height,
					h2_menu_color(1.0f, 1.0f, 1.0f, 1.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
				pen += (real)g->width * gs + 8.0f;
			}
			else
			{
				char const *fallback = h2_medal_fallback_words(medal);

				h2_menu_lobby_text(frame, font, 1, (short)top, (short)pen, (short)(top - 40.0f), (short)(pen + 170.0f), red, green, blue, fallback);
				pen += 170.0f;
			}
		}
		shown++;
	}
}

/* Halo 2's team colour at the report's saturation and value (fill_row of
list 459750: the HSV's s 0.20833333, v 0.79166669) */
static void h2_pcr_team_text_color(short team, real *red, real *green, real *blue)
{
	unsigned long rgb = h2_emblem_team_rgb(team);
	real r = (real)((rgb >> 16) & 0xFF) / 255.0f, g = (real)((rgb >> 8) & 0xFF) / 255.0f, b = (real)(rgb & 0xFF) / 255.0f;
	real maximum = MAX(r, MAX(g, b)), minimum = MIN(r, MIN(g, b)), delta = maximum - minimum, hue = 0.0f;
	real s = 0.20833333f, v = 0.79166669f, c, x, m;
	int sector;

	if (delta > 0.0001f)
	{
		if (maximum == r)
			hue = fmodf((g - b) / delta, 6.0f);
		else if (maximum == g)
			hue = (b - r) / delta + 2.0f;
		else
			hue = (r - g) / delta + 4.0f;
		if (hue < 0.0f)
			hue += 6.0f;
	}
	c = v * s;
	x = c * (1.0f - fabsf(fmodf(hue, 2.0f) - 1.0f));
	m = v - c;
	sector = (int)hue;
	switch (sector)
	{
	case 0: r = c, g = x, b = 0.0f; break;
	case 1: r = x, g = c, b = 0.0f; break;
	case 2: r = 0.0f, g = c, b = x; break;
	case 3: r = 0.0f, g = x, b = c; break;
	case 4: r = x, g = 0.0f, b = c; break;
	default: r = c, g = 0.0f, b = x; break;
	}
	*red = r + m, *green = g + m, *blue = b + m;
}

static boolean h2_pcr_tab_shown(struct carnage_report const *report, short tab)
{
	if (tab == H2_PCR_TAB_HITS)
		return h2_menu_xbox();
	return tab != H2_PCR_TAB_TEAM || report->teams;
}

static char const *h2_pcr_tab_name(short tab)
{
	switch (tab)
	{
	case H2_PCR_TAB_TEAM: return h2_medals_word("team_stats", "Team Stats");
	case H2_PCR_TAB_PLAYER: return h2_medals_word("player_stats", "Player Stats");
	case H2_PCR_TAB_KILLS: return h2_medals_word("kill_stats", "Kill Stats");
	case H2_PCR_TAB_PVP: return h2_medals_word("pvp_stats", "Player vs Player");
	case H2_PCR_TAB_MEDALS: return h2_medals_word("medal_stats", "Medal Stats");
	case H2_PCR_TAB_HITS: return h2_medals_word("damage_stats", "Hit Stats");
	}
	return "";
}

/* the rows a tab lists: the team page the teams' rows, the others the players' */
static long h2_pcr_rows(struct carnage_report const *report, short tab, short *rows, long maximum)
{
	long index, count = 0;

	for (index = 0; index < report->row_count && count < maximum; index++)
	{
		if (report->rows[index].team_row == (tab == H2_PCR_TAB_TEAM))
			rows[count++] = (short)index;
	}
	return count;
}

static void h2_pcr_step_tab(int step)
{
	short tab = h2_pcr.tab;
	int tries;

	for (tries = 0; tries < NUMBER_OF_H2_PCR_TABS; tries++)
	{
		tab = (short)((tab + step + NUMBER_OF_H2_PCR_TABS) % NUMBER_OF_H2_PCR_TABS);
		if (h2_pcr_tab_shown(&h2_pcr.report, tab))
			break;
	}
	if (tab != h2_pcr.tab)
	{
		h2_pcr.tab = tab;
		h2_pcr.offset = 0;
		h2_menu_sound(_h2_menu_sound_cursor);
		{
			struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;

			platform_log("h2 pcr: page %s (%+d; the stick at %d) at %lu ms", h2_pcr_tab_name(tab), step, pad ? (int)pad->sticks[_gamepad_stick_left].x : 0,
				(unsigned long)system_milliseconds());
		}
	}
}

/* ---- the Xbox's report: the retail game's (public
captures of the report): mainmenu.map's pcr screen over the game
shell's frame - POSTGAME CARNAGE REPORT in its top bar, the page's name
between its spinner's arrows at the top right, its columns' names on the
page's own header bar -, under them a row a player (a team, the TEAM STATS
page): the row's bar in the player's colour (a team game's, the team's),
the speaker at its left, the emblem, the name, the page's numbers centred in
its columns, dark lines between them; a player who left faint; the focused
player in the page's selection box. The pages' panes, columns and skins are
the screen's own (h2_menu_make.c keeps every pane: TEAM STATS, PLAYER
STATS, KILLS, PLAYER VS. PLAYER, MEDALS, HIT STATS); the button key the
screen's strings' (the host's A SELECT PLAYER B DONE, a joiner's B LEAVE
PARTY). Measured on the captures: a row every 21 pixels, its bar 19 tall. */

enum
{
	/* (units: two a pixel) */
	H2_PCR_XBOX_PITCH = 42,
	H2_PCR_XBOX_BAR_TOP = 52,       /* (the bar's top and bottom above the row's point) */
	H2_PCR_XBOX_BAR_BOTTOM = 14,
	H2_PCR_XBOX_BAR_LEFT = 42,      /* (from the list's point: the header bar's left, -247 of -268) */
	H2_PCR_XBOX_BAR_RIGHT = 1078,   /* (its right: -247 + 518) */
	H2_PCR_XBOX_EMBLEM_LEFT = 44,
	H2_PCR_XBOX_EMBLEM_SIZE = 36,
	H2_PCR_XBOX_COLUMNS = 6,
};

/* the page's pane in the pcr screen (its panes in the tabs' order) */
static short h2_pcr_tab_pane(short tab)
{
	return tab;
}

/* the page's title and columns: the pane's texts - its title the one
between the spinner's arrows (the highest), its columns those on the
header bar, left to right -; FALSE if the pane has none */
static long h2_pcr_xbox_columns(short pane, struct h2_menu_file_text *title, struct h2_menu_file_text *columns, long maximum)
{
	struct h2_menu_file const *f = h2_menu.file;
	long k, count = 0, i;
	boolean titled = FALSE;
	short header_top = NONE;

	for (k = 0; k < f->text_count; k++)
	{
		struct h2_menu_file_text const *t = &f->texts[k];
		short top = MAX(t->bounds[0], t->bounds[2]);

		if (t->owner != H2_MENU_SCREEN_PCR || t->pane - 1 != pane)
			continue;
		if (top - MIN(t->bounds[0], t->bounds[2]) > 100)
			continue;   /* (the joiner's paragraph: "The party is viewing ...") */
		if (!titled || top > MAX(title->bounds[0], title->bounds[2]))
		{
			if (titled && count < maximum && MAX(title->bounds[0], title->bounds[2]) == header_top)
				columns[count++] = *title;
			*title = *t;
			titled = TRUE;
			continue;
		}
		if (count < maximum)
		{
			columns[count++] = *t;
			header_top = top;
		}
	}
	/* (left to right) */
	for (k = 1; k < count; k++)
	{
		struct h2_menu_file_text moved = columns[k];

		for (i = k - 1; i >= 0 && MIN(columns[i].bounds[1], columns[i].bounds[3]) > MIN(moved.bounds[1], moved.bounds[3]); i--)
			columns[i + 1] = columns[i];
		columns[i + 1] = moved;
	}
	return titled ? count : 0;
}

/* the page's column's words and a row's numbers in it (column 0 the name) */
static void h2_pcr_xbox_cell(struct carnage_report const *report, short tab, struct carnage_report_row const *row,
	struct carnage_report_row const *focus, long column, char *text, long size)
{
	text[0] = 0;
	switch (tab)
	{
	case H2_PCR_TAB_TEAM:
		if (column == 1)
			h2_pcr_place_text(row->place, row->tied, text, size);
		else if (column == 2)
			snprintf(text, (size_t)size, "%s", row->score[0] ? row->score : "0");
		break;
	case H2_PCR_TAB_PLAYER:
	{
		char first[32], second[32];

		h2_pcr_type_values(report, row, first, second, sizeof(first));
		if (column == 1)
			h2_pcr_place_text(row->place, row->tied, text, size);
		else if (column == 2)
			snprintf(text, (size_t)size, "%s", first);
		else if (column == 3)
			snprintf(text, (size_t)size, "%s", second);
		else if (column == 4)
			snprintf(text, (size_t)size, "%s", row->score[0] ? row->score : "0");
		break;
	}
	case H2_PCR_TAB_KILLS:
		if (column >= 1 && column <= 4)
			snprintf(text, (size_t)size, "%ld", column == 1 ? row->kills : column == 2 ? row->assists : column == 3 ? row->deaths :
				row->suicides);
		break;
	case H2_PCR_TAB_PVP:
	{
		long own = row->player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(row->player_index) : NONE;
		long other = focus && focus->player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(focus->player_index) : NONE;

		/* (Kills on Player: this row's kills of the focused player; Deaths
		from Player: the focused player's kills of this row's) */
		if (column == 1)
			snprintf(text, (size_t)size, "%ld", other >= 0 && other < H2_MEDALS_VERSUS && row->h2_known ? (long)row->h2.kills_of[other] : 0L);
		else if (column == 2)
			snprintf(text, (size_t)size, "%ld", own >= 0 && own < H2_MEDALS_VERSUS && focus && focus->h2_known ? (long)focus->h2.kills_of[own] : 0L);
		break;
	}
	case H2_PCR_TAB_MEDALS:
		if (column == 1)
			snprintf(text, (size_t)size, "%ld", row->h2_known ? row->h2_medal_total : 0L);
		break;
	case H2_PCR_TAB_HITS:
		if (column == 1)
			snprintf(text, (size_t)size, "%ld", row->shots_hit);
		else if (column == 2)
			snprintf(text, (size_t)size, "%ld", row->shots_fired);
		else if (column == 3)
			snprintf(text, (size_t)size, "%ld%%", row->shots_fired > 0 ? (row->shots_hit * 100 + row->shots_fired / 2) / row->shots_fired : 0L);
		else if (column == 4)
			/* (kills by a shot to the head, h2_medals.c; the
			host's on a joiner) */
			snprintf(text, (size_t)size, "%ld", row->h2_known || row->team_row ? (long)row->h2.head_shots : 0L);
		break;
	}
}

/* whether the report shows Y FRIENDS: a player signed in to
Xbox Live alone, which this port never is (HALO_H2_PCR_FRIENDS=1: tests) */
static boolean h2_pcr_friends_shown(void)
{
	char const *setting = getenv("HALO_H2_PCR_FRIENDS");

	return setting && !strcmp(setting, "1");
}

static void h2_pcr_draw_xbox(unsigned long now, long count, short const *rows)
{
	struct h2_menu_frame frame;
	struct h2_menu_file const *f = h2_menu.file;
	struct h2_menu_file_screen const *screen = &f->screens[H2_MENU_SCREEN_PCR];
	struct carnage_report const *report = &h2_pcr.report;
	struct h2_menu_file_text title, columns[H2_PCR_XBOX_COLUMNS];
	short pane = h2_pcr_tab_pane(h2_pcr.tab);
	short skin_index = pane >= 0 && pane < H2_MENU_MAXIMUM_PANE_SKINS && screen->panes > pane ? screen->pane_skin[pane] : screen->list_skin;
	unsigned char skin_owner = (unsigned char)(H2_MENU_OWNER_SKIN | (skin_index >= 0 ? skin_index : 0));
	struct h2_menu_file_text name_text;
	struct bitmap_data *white = h2_menu_white();
	real seconds = (real)(now - h2_menu.start_time) / 1000.0f;
	real list_x = (real)screen->list_x, list_y = (real)screen->list_y;
	real half;
	long column_count, index, k;
	unsigned char body = h2_menu_font_named("conduit");
	struct carnage_report_row const *focus_row = h2_pcr.focus < count ? &report->rows[rows[h2_pcr.focus]] : NULL;
	char text[128];
	boolean host = global_network_game_server_get() != NULL;

	h2_menu_frame_get(&frame);
	h2_menu_pointer_begin(h2_menu_pointer_margin());
	half = h2_menu_half_width(&frame);
	/* (the frame's fill under it all: the game's last view gone, as the
	retail report is the main menu's screen) */
	if (white)
	{
		h2_menu_quad(white, frame.x - (half + 2.0f) * frame.scale, frame.y - 482.0f * frame.scale, frame.x + (half + 2.0f) * frame.scale,
			frame.y + 482.0f * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(1.0f, 0.016f, 0.035f, 0.075f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
	}
	/* (the screen: the frame, its header, the page's header bar and
	spinner - the pane's -, the button key) */
	h2_menu.focus[H2_MENU_SCREEN_PCR] = pane;
	h2_menu_buttons_shown = host ? h2_medals_word("a_select_player_b_done", "\x80 SELECT PLAYER \x81 DONE") :
		h2_medals_word("b_leave_party", "\x81 LEAVE PARTY");
	h2_menu_motion_on = TRUE;
	h2_menu_motion_start = h2_pcr.opened;
	h2_menu_motion_now = now;
	h2_menu_draw_screen(&frame, H2_MENU_SCREEN_PCR, now, seconds);
	h2_menu_motion_on = FALSE;
	h2_menu_buttons_shown = NULL;
	/* (Y FRIENDS at the bottom bar's left, as the retail
	report shows it to a player signed in to Xbox Live - the captures of
	Live and Insignia games -; a system link or split screen game's report,
	offline, has none (the XLink Kai captures), and this port has no Live
	sign-in: shown only for tests, HALO_H2_PCR_FRIENDS=1, where Y opens
	nothing, as there is no friends list offline) */
	if (h2_pcr_friends_shown())
		h2_menu_lobby_text(&frame, body, 1, (short)(h2_menu_bar_y(FALSE) + 24), (short)h2_menu_bar_x(&frame, TRUE),
			(short)(h2_menu_bar_y(FALSE) - 24), (short)(h2_menu_bar_x(&frame, TRUE) + 600), 1.0f, 1.0f, 1.0f,
			h2_medals_word("y_friends", "\x83 FRIENDS"));
	/* (the page's title and columns' names) */
	memset(&title, 0, sizeof(title));
	column_count = h2_pcr_xbox_columns(pane, &title, columns, H2_PCR_XBOX_COLUMNS);
	/* (PLAYER VS. PLAYER's file has two of its three columns: Deaths from
	Player beside Kills on Player, to the bar's right end) */
	if (h2_pcr.tab == H2_PCR_TAB_PVP && column_count == 2)
	{
		columns[2] = columns[1];
		columns[2].bounds[1] = (short)MAX(columns[1].bounds[1], columns[1].bounds[3]);
		columns[2].bounds[3] = (short)(list_x + H2_PCR_XBOX_BAR_RIGHT);
		column_count = 3;
	}
	if (title.words[0])
	{
		struct h2_menu_file_text shown = title;

		shown.color[0] = 1.0f;
		h2_menu_draw_text(&frame, &shown, h2_pcr.tab == H2_PCR_TAB_HITS ? title.words : title.words, 0.0f, 0.0f, 1.0f);
	}
	for (k = 0; k < column_count; k++)
	{
		struct h2_menu_file_text shown = columns[k];
		char const *words = shown.words;
		static char const *const hits[][2] = { { "shots_hit", "Shots Hit" }, { "shots_fired", "Shots Fired" },
			{ "hit_percentage", "Hit %" }, { "head_shots", "Head Shots" } };

		/* (HIT STATS's file has KILLS' columns: Halo 2's code names them) */
		if (h2_pcr.tab == H2_PCR_TAB_HITS && k >= 1 && k <= 4)
			words = h2_medals_word(hits[k - 1][0], hits[k - 1][1]);
		if (h2_pcr.tab == H2_PCR_TAB_PVP && k == 2 && column_count == 3 && !strcmp(columns[2].words, columns[1].words))
			words = h2_medals_word("died_most", "Deaths from Player");
		shown.color[0] = 1.0f;
		h2_menu_draw_text(&frame, &shown, words, 0.0f, 0.0f, 1.0f);
	}
	/* (the row's name: its skin's first text's place - else the team skin's) */
	memset(&name_text, 0, sizeof(name_text));
	name_text.font = body;
	name_text.flags = 1;
	name_text.bounds[0] = 52, name_text.bounds[1] = 90, name_text.bounds[2] = 14, name_text.bounds[3] = 426;
	for (k = 0; k < f->text_count; k++)
	{
		if (f->texts[k].owner == skin_owner)
		{
			name_text = f->texts[k];
			break;
		}
	}
	/* (the team page's names at the bar's left: no emblem there) */
	if (h2_pcr.tab == H2_PCR_TAB_TEAM)
		name_text.bounds[1] = (short)(H2_PCR_XBOX_BAR_LEFT + 8);
	/* the rows */
	for (index = 0; index < H2_PCR_XBOX_ROWS && h2_pcr.offset + index < count; index++)
	{
		struct carnage_report_row const *row = &report->rows[rows[h2_pcr.offset + index]];
		real x = list_x, y = list_y - (real)index * (real)H2_PCR_XBOX_PITCH;
		real top = y + (real)H2_PCR_XBOX_BAR_TOP, bottom = y + (real)H2_PCR_XBOX_BAR_BOTTOM;
		boolean focused = h2_pcr.tab != H2_PCR_TAB_TEAM && h2_pcr.offset + index == h2_pcr.focus;
		unsigned long rgb = report->teams && row->team != NONE ? h2_emblem_team_rgb(row->team) : h2_emblem_color_rgb(row->color);
		real shade = row->quit ? 0.45f : 1.0f, words = row->quit ? 0.45f : 1.0f;

		/* the bar: the colour's, a little darker than the lobby's rows */
		if (white)
		{
			h2_menu_quad(white, frame.x + (x + H2_PCR_XBOX_BAR_LEFT) * frame.scale, frame.y - top * frame.scale,
				frame.x + (x + H2_PCR_XBOX_BAR_RIGHT) * frame.scale, frame.y - bottom * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f,
				h2_menu_color(0.85f, 0.62f * shade * (real)((rgb >> 16) & 0xFF) / 255.0f, 0.62f * shade * (real)((rgb >> 8) & 0xFF) / 255.0f,
				0.62f * shade * (real)(rgb & 0xFF) / 255.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			/* (dark lines between the columns) */
			for (k = 1; k < column_count; k++)
			{
				real at = (real)MIN(columns[k].bounds[1], columns[k].bounds[3]);

				h2_menu_quad(white, frame.x + (at - 1.0f) * frame.scale, frame.y - top * frame.scale, frame.x + (at + 1.0f) * frame.scale,
					frame.y - bottom * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(0.6f, 0.0f, 0.0f, 0.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
		}
		/* the speaker (a player still in the game) and the selection box (the
		focused): the page's skin's bitmaps */
		for (k = 0; k < f->bitmap_count && skin_index >= 0; k++)
		{
			struct h2_menu_file_bitmap const *b = &f->bitmaps[k];
			boolean box = strstr(b->tag, "selecto") != NULL;

			if (b->owner != skin_owner || h2_menu.bitmap_tags[k] == NONE || strstr(b->tag, "pcr_lists_team"))
				continue;
			if (box ? !focused : (row->quit || row->team_row))
				continue;
			/* (a skin's bitmap stands up from its point, as the lists' do) */
			h2_menu_draw_bitmap(&frame, b, h2_menu.bitmap_tags[k], x + (real)b->x,
				y + (real)b->y + (real)b->height * (b->scale[1] > 0.0f ? b->scale[1] : 1.0f), 1.0f, seconds);
		}
		/* the emblem */
		if (!row->team_row && row->player_index != NONE && h2_emblem_ready())
		{
			struct h2_emblem emblem;
			struct bitmap_data *picture;

			/* (a player with no emblem known - a bot, a joiner whose own has not come: Halo 2's
			default, as the armour and the HUD's score rows draw it; every row has one) */
			h2_emblem_player(row->player_index, &emblem);
			if ((picture = h2_emblem_bitmap(&emblem, H2_EMBLEM_WHOLE)) != NULL)
			{
				real ex = x + H2_PCR_XBOX_EMBLEM_LEFT, ey = top - 1.0f;

				h2_menu_quad(picture, frame.x + ex * frame.scale, frame.y - ey * frame.scale, frame.x + (ex + H2_PCR_XBOX_EMBLEM_SIZE) * frame.scale,
					frame.y - (ey - H2_PCR_XBOX_EMBLEM_SIZE) * frame.scale, 1.0f / 12.0f, 1.0f / 12.0f, 11.0f / 12.0f, 11.0f / 12.0f,
					h2_menu_color(shade, 1.0f, 1.0f, 1.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
		}
		/* the name */
		{
			struct h2_menu_file_text shown = name_text;

			shown.color[0] = 1.0f, shown.color[1] = shown.color[2] = shown.color[3] = words;
			h2_menu_draw_text(&frame, &shown, row->name, x, y, 1.0f);
		}
		/* the numbers, centred in their columns */
		for (k = 1; k < column_count; k++)
		{
			short left = (short)MIN(columns[k].bounds[1], columns[k].bounds[3]), right = (short)MAX(columns[k].bounds[1], columns[k].bounds[3]);

			if (h2_pcr.tab == H2_PCR_TAB_MEDALS && k == 2)
			{
				h2_pcr_medal_row(&frame, h2_menu_font_named("conduit-13"), row, (real)left + 20.0f, top, words, words, words);
				continue;
			}
			h2_pcr_xbox_cell(report, h2_pcr.tab, row, focus_row, k, text, sizeof(text));
			if (text[0])
				h2_menu_lobby_text(&frame, name_text.font, 0, (short)top, left, (short)bottom, right, words, words, words, text);
		}
	}
	/* (tests and the log: the page shown) */
	snprintf(text, sizeof(text), "xbox page %d (%s), rows %ld-%ld of %ld, focus %ld", (int)h2_pcr.tab, h2_pcr_tab_name(h2_pcr.tab),
		h2_pcr.offset + 1, MIN(h2_pcr.offset + H2_PCR_XBOX_ROWS, count), count, h2_pcr.focus);
	if (strcmp(text, h2_pcr.said))
	{
		snprintf(h2_pcr.said, sizeof(h2_pcr.said), "%s", text);
		platform_log("h2 pcr: %s", text);
	}
	/* (a joiner's B: the question over it) */
	if (h2_pcr.asking && white)
	{
		real const light[3] = { 0.388f, 0.58f, 0.757f };
		unsigned char face = h2_menu_font_named("handel_gothic");

		h2_menu_quad(white, frame.x - half * frame.scale, frame.y - 480.0f * frame.scale, frame.x + half * frame.scale, frame.y + 480.0f * frame.scale,
			0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(0.6f, 0.0f, 0.0f, 0.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		h2_menu_quad(white, frame.x - 420.0f * frame.scale, frame.y - 170.0f * frame.scale, frame.x + 420.0f * frame.scale, frame.y + 150.0f * frame.scale,
			0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(0.95f, 0.04f, 0.09f, 0.16f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		h2_menu_lobby_text(&frame, face, 0, 150, -400, 100, 400, 1.0f, 1.0f, 1.0f, "Leave the party?");
		h2_menu_lobby_text(&frame, body, 0, 90, -400, 50, 400, light[0], light[1], light[2], "You go back to the menus.");
		for (k = 0; k < 2; k++)
		{
			boolean chosen = k == h2_pcr.choice;
			short row_top = (short)(20 - 60 * k);

			h2_menu_lobby_text(&frame, body, 0, row_top, -300, (short)(row_top - 44), 300, chosen ? 1.0f : light[0], chosen ? 1.0f : light[1],
				chosen ? 1.0f : light[2], k == 0 ? (chosen ? "> Stay <" : "Stay") : (chosen ? "> Leave <" : "Leave"));
			h2_menu_target_units(&frame, H2_MENU_TARGET_PCR_CHOICE, k, -300.0f, (real)row_top, 300.0f, (real)(row_top - 50));
		}
	}
}

static int h2_menu_postgame_draw_inner(void);

/* (game_engine.c, the postgame's interface pass) the report. That pass
draws in the interface's 4:3 space, pillarboxed on a wider screen, while
its camera's viewport is as wide as the screen's shape (852 x 480 at 16:9):
laid out across that, the report ran off the screen's right - the MCC
report's B DONE gone. Its frame is the 4:3 space's */
int h2_menu_postgame_draw(void)
{
	rectangle2d saved;
	short height, wide;
	int drawn;

	/* (a dedicated server draws no report: drawing it read a tag the server
	never loaded - "ffffffff is not a tag index" at a game's end) */
	if (dedicated_server_active())
		return h2_menu_postgame_wanted();
	saved = render.camera.viewport_bounds;
	height = (short)(saved.y1 - saved.y0);
	wide = (short)((long)height * 4 / 3);
	if (saved.x1 - saved.x0 > wide && height > 0 && !getenv("HALO_H2_PCR_WIDE"))
		render.camera.viewport_bounds.x1 = (short)(saved.x0 + wide);
	drawn = h2_menu_postgame_draw_inner();
	render.camera.viewport_bounds = saved;
	return drawn;
}

/* how much a report counts: its players' kills, deaths, suicides, scores,
medals and longest sprees (a game's statistics only grow while it is on) */
static long h2_pcr_report_weight(struct carnage_report const *report)
{
	long k, weight = 0;

	for (k = 0; k < report->row_count; k++)
	{
		struct carnage_report_row const *row = &report->rows[k];

		if (row->team_row)
			continue;
		weight += row->kills + row->deaths + row->suicides + (row->score_value < 0 ? -row->score_value : row->score_value) +
			row->h2_medal_total + (long)row->h2.best_spree;
	}
	return weight;
}

static int h2_menu_postgame_draw_inner(void)
{
	struct h2_menu_frame frame;
	unsigned long now = system_milliseconds();
	struct carnage_report *report = &h2_pcr.report;
	unsigned char title, body;
	real const light[3] = { 0.388f, 0.58f, 0.757f };
	real half, x, tab_x, step;
	short rows[CARNAGE_REPORT_MAXIMUM_ROWS];
	long count, index, k, local_row = NONE;
	char text[256], first[32], second[32];
	char const *column_1 = "", *column_2 = "";
	struct bitmap_data *bitmap;

	if (!h2_menu_postgame_wanted())
	{
		if (h2_pcr.up)
		{
			platform_log("h2 pcr: closed with the game");
			memset(&h2_pcr, 0, sizeof(h2_pcr) - sizeof(h2_pcr.report));
		}
		return FALSE;
	}
	/* (the last game's report, never closed: a joined player's game goes from
	its report to the lobby and the next game without a frame here, and the
	next game's report then showed the last one's rows and page) */
	if (h2_pcr.up && now - h2_pcr.drawn >= H2_PCR_STALE_MILLISECONDS)
	{
		platform_log("h2 pcr: the last game's report closed (last drawn %lu ms ago)", now - h2_pcr.drawn);
		memset(&h2_pcr, 0, sizeof(h2_pcr) - sizeof(h2_pcr.report));
	}
	h2_pcr.drawn = now;
	/* (the game's record as it ended: read again for its first seconds, as
	the host's last numbers come, then kept - a dedicated host goes back to
	its lobby and on to its next game while this is up, and its players'
	statistics, scores and medals start again from nothing; a read that
	counts less than the one kept is that, not the game's) */
	if (!h2_pcr.up || (now - h2_pcr.read_time >= H2_PCR_READ_MILLISECONDS && now - h2_pcr.opened < H2_PCR_SETTLE_MILLISECONDS))
	{
		static struct carnage_report fresh;

		h2_pcr.read_time = now;
		if (!carnage_report_read(&fresh))
			fresh.row_count = 0;
		if (!h2_pcr.up || h2_pcr_report_weight(&fresh) >= h2_pcr_report_weight(report))
			*report = fresh;
		carnage_report_log(report, global_network_game_server_get() ? "Halo 2's report, the host's" : "Halo 2's report (the host's numbers)");
	}
	count = h2_pcr_rows(report, H2_PCR_TAB_PLAYER, rows, (long)NUMBEROF(rows));
	for (index = 0; index < count; index++)
		if (report->rows[rows[index]].local && local_row == NONE)
			local_row = index;
	if (!h2_pcr.up)
	{
		h2_pcr.up = TRUE;
		h2_pcr.opened = now;
		h2_pcr.tab = report->teams ? H2_PCR_TAB_TEAM : H2_PCR_TAB_PLAYER;
		h2_pcr.offset = 0;
		h2_pcr.focus = local_row != NONE ? local_row : 0;
		h2_pcr.said[0] = 0;
		for (k = 0; k < NUMBER_OF_H2_MENU_INPUTS; k++)
			h2_menu.held[k] = TRUE, h2_menu.next_repeat[k] = system_milliseconds() + H2_MENU_REPEAT_FIRST_MS;
		platform_log("h2 pcr: Halo 2's postgame carnage report opened (%s, %ld rows, %s)", report->teams ? "teams" : "free for all",
			report->row_count, global_network_game_server_get() ? "the host" : "joined");
	}
	/* (HALO_H2_PCR_LOG: the pad's left stick, as read and as the pad gave it, twice a second) */
	if (getenv("HALO_H2_PCR_LOG"))
	{
		static unsigned long said_stick;
		void input_left_stick_raw(short gamepad_index, short *x, short *y);
		struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
		short raw_x, raw_y;

		if (now - said_stick >= 500)
		{
			said_stick = now;
			input_left_stick_raw(0, &raw_x, &raw_y);
			platform_log("h2 pcr: at %lu ms the stick %d (as the pad gave it %d), d-pad right %d", now, pad ? (int)pad->sticks[_gamepad_stick_left].x : 0,
				(int)raw_x, pad ? (int)pad->buttons[_gamepad_binary_button_dpad_right] : -1);
		}
	}
	/* the question B asked: up and down its rows, A its row, B stays */
	if (h2_pcr.asking)
	{
		if (h2_menu_pressed(_h2_menu_up, now) | h2_menu_pressed(_h2_menu_down, now))
		{
			h2_pcr.choice = (short)!h2_pcr.choice;
			h2_menu_sound(_h2_menu_sound_cursor);
		}
		if (h2_menu_pressed(_h2_menu_accept, now))
		{
			h2_menu_sound(h2_pcr.choice ? _h2_menu_sound_forward : _h2_menu_sound_back);
			platform_log("h2 pcr: the question: %s", h2_pcr.choice ? "leave" : "stay");
			h2_pcr.asking = FALSE;
			h2_pcr.action = h2_pcr.choice ? 2 : 0;
			/* (leaving is leaving: Halo 2's main menu, not the lobby again) */
			if (h2_pcr.choice)
				h2_menu.lobby_again = TRUE;
		}
		else if (h2_menu_pressed(_h2_menu_back, now))
		{
			h2_menu_sound(_h2_menu_sound_back);
			platform_log("h2 pcr: the question: stay (B)");
			h2_pcr.asking = FALSE;
		}
	}
	/* the controller: left and right the pages, up and down the rows */
	else if (h2_menu_pressed(_h2_menu_left, now))
		h2_pcr_step_tab(-1);
	else if (h2_menu_pressed(_h2_menu_right, now))
		h2_pcr_step_tab(1);
	/* (tests: HALO_H2_PCR_STEP_MS=n - the next page each n milliseconds, to
	be seen page by page) */
	{
		char const *step = getenv("HALO_H2_PCR_STEP_MS");
		static unsigned long stepped;

		if (step && atol(step) > 0 && !h2_pcr.asking)
		{
			if (!stepped || now - h2_pcr.opened < (unsigned long)atol(step) / 2)
				stepped = h2_pcr.opened;
			if (now - stepped >= (unsigned long)atol(step))
			{
				stepped = now;
				h2_pcr_step_tab(1);
			}
		}
	}
	count = h2_pcr_rows(report, h2_pcr.tab, rows, (long)NUMBEROF(rows));
	/* (the Xbox's: up and down the focused player on every page - the
	retail game's selection box -, the list following it; A that player's
	PLAYER VS. PLAYER page; B DONE - the host's lobby - or, a joiner's,
	LEAVE PARTY - the question) */
	if (h2_menu_xbox() && !h2_pcr.asking)
	{
		if (h2_menu_pressed(_h2_menu_up, now))
		{
			h2_pcr.focus--;
			h2_menu_sound(_h2_menu_sound_cursor);
		}
		if (h2_menu_pressed(_h2_menu_down, now))
		{
			h2_pcr.focus++;
			h2_menu_sound(_h2_menu_sound_cursor);
		}
		h2_pcr.focus = PIN(h2_pcr.focus, 0, MAX(0, count - 1));
		if (h2_pcr.focus < h2_pcr.offset)
			h2_pcr.offset = h2_pcr.focus;
		if (h2_pcr.focus >= h2_pcr.offset + H2_PCR_XBOX_ROWS)
			h2_pcr.offset = h2_pcr.focus - H2_PCR_XBOX_ROWS + 1;
		h2_pcr.offset = PIN(h2_pcr.offset, 0, MAX(0, count - H2_PCR_XBOX_ROWS));
		if (!h2_pcr.action && h2_menu_pressed(_h2_menu_accept, now) && h2_pcr.tab != H2_PCR_TAB_TEAM && h2_pcr.tab != H2_PCR_TAB_PVP)
		{
			h2_menu_sound(_h2_menu_sound_forward);
			h2_pcr.tab = H2_PCR_TAB_PVP;
			platform_log("h2 pcr: A: player %ld's PLAYER VS. PLAYER", h2_pcr.focus);
		}
		else if (!h2_pcr.action && h2_menu_pressed(_h2_menu_back, now))
		{
			if (global_network_game_server_get())
			{
				h2_menu_sound(_h2_menu_sound_back);
				platform_log("h2 pcr: B: done, on to the lobby");
				h2_pcr.action = h2_menu.returning && h2_menu.game_kind == 0 ? 2 : 1;
			}
			else
			{
				h2_menu_sound(_h2_menu_sound_back);
				platform_log("h2 pcr: B: the question");
				h2_pcr.asking = TRUE;
				h2_pcr.choice = 0;
			}
		}
	}
	if (!h2_menu_xbox() && !h2_pcr.asking && h2_menu_pressed(_h2_menu_up, now))
	{
		if (h2_pcr.tab == H2_PCR_TAB_PVP)
			h2_pcr.focus--;
		else
			h2_pcr.offset--;
	}
	if (!h2_menu_xbox() && !h2_pcr.asking && h2_menu_pressed(_h2_menu_down, now))
	{
		if (h2_pcr.tab == H2_PCR_TAB_PVP)
			h2_pcr.focus++;
		else
			h2_pcr.offset++;
	}
	h2_pcr.focus = PIN(h2_pcr.focus, 0, MAX(0, count - 1));
	if (h2_pcr.tab == H2_PCR_TAB_PVP && !h2_menu_xbox())
	{
		if (h2_pcr.focus < h2_pcr.offset)
			h2_pcr.offset = h2_pcr.focus;
		if (h2_pcr.focus >= h2_pcr.offset + H2_PCR_ROWS)
			h2_pcr.offset = h2_pcr.focus - H2_PCR_ROWS + 1;
	}
	if (!h2_menu_xbox())
		h2_pcr.offset = PIN(h2_pcr.offset, 0, MAX(0, count - H2_PCR_ROWS));
	/* A goes on to the lobby - the host's; a joiner waits for it -, B asks */
	if (!h2_pcr.asking && !h2_pcr.action && !h2_menu_xbox())
	{
		if (h2_menu_pressed(_h2_menu_accept, now) && global_network_game_server_get())
		{
			h2_menu_sound(_h2_menu_sound_forward);
			platform_log("h2 pcr: A: on to the lobby");
			/* (a split screen game of this menu's: left, and its lobby asked
			for again by h2_menu_main_menu_update - this engine's own way on
			from a local game is its multiplayer lobby) */
			h2_pcr.action = h2_menu.returning && h2_menu.game_kind == 0 ? 2 : 1;
		}
		else if (h2_menu_pressed(_h2_menu_back, now))
		{
			h2_menu_sound(_h2_menu_sound_back);
			platform_log("h2 pcr: B: the question");
			h2_pcr.asking = TRUE;
			h2_pcr.choice = 0;
		}
	}

	/* (the Xbox's files - the retail game's report, its own
	screen drawn) */
	if (h2_menu_xbox())
	{
		h2_pcr_draw_xbox(now, count, rows);
		return TRUE;
	}
	h2_menu_frame_get(&frame);
	h2_menu_pointer_begin(h2_menu_pointer_margin());
	half = h2_menu_half_width(&frame);
	if (getenv("HALO_H2_PCR_LOG"))
	{
		static unsigned long said;

		if (now - said > 3000)
		{
			said = now;
			platform_log("h2 pcr: MCC frame x %.1f y %.1f scale %.3f half %.1f, viewport %d %d %d %d", frame.x, frame.y, frame.scale, half,
				render.camera.viewport_bounds.x0, render.camera.viewport_bounds.y0, render.camera.viewport_bounds.x1,
				render.camera.viewport_bounds.y1);
		}
	}
	title = h2_menu_font_named("handel_gothic");
	body = h2_menu_font_named("conduit");
	/* (the game's last view darkened under it, as Halo 2's fades it) */
	if ((bitmap = h2_hud_white_bitmap()) != NULL)
	{
		real fade = now - h2_pcr.opened >= 1000 ? 1.0f : (real)(now - h2_pcr.opened) / 1000.0f;
		real top = frame.y - 480.0f * frame.scale, bottom = frame.y + 480.0f * frame.scale;

		h2_menu_quad(bitmap, frame.x - half * frame.scale, top, frame.x + half * frame.scale, bottom, 0.0f, 0.0f, 1.0f, 1.0f,
			h2_menu_color(0.72f * fade, 0.0f, 0.0f, 0.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		/* (the bars' bands: the header's and the buttons') */
		h2_menu_quad(bitmap, frame.x - half * frame.scale, frame.y - (H2_PCR_TOP_BAR_Y + 34.0f) * frame.scale,
			frame.x + half * frame.scale, frame.y - (H2_PCR_TOP_BAR_Y - 34.0f) * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f,
			h2_menu_color(0.55f * fade, 0.04f, 0.09f, 0.16f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		h2_menu_quad(bitmap, frame.x - half * frame.scale, frame.y - (H2_PCR_BOTTOM_BAR_Y + 34.0f) * frame.scale,
			frame.x + half * frame.scale, frame.y - (H2_PCR_BOTTOM_BAR_Y - 34.0f) * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f,
			h2_menu_color(0.55f * fade, 0.04f, 0.09f, 0.16f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
	}
	/* the header, the buttons */
	h2_menu_lobby_text(&frame, title, 1, (short)(H2_PCR_TOP_BAR_Y + 26), (short)(-half + H2_MENU_BAR_INSET), (short)(H2_PCR_TOP_BAR_Y - 26),
		(short)(-half + H2_MENU_BAR_INSET + 900), 1.0f, 1.0f, 1.0f, h2_medals_word("postgame_header", "Postgame Carnage Report"));
	{
		struct h2_menu_file_text key;

		/* (A's word beside B's: Halo 2's strings have none for it) */
		if (global_network_game_server_get())
			snprintf(text, sizeof(text), "%c Continue   %s", (char)H2_MENU_FIRST_ICON, h2_medals_word("b_done", "\x81 Done"));
		else
			snprintf(text, sizeof(text), "%s", h2_medals_word("b_leave_party", "\x81 Leave Party"));
		h2_menu_lobby_text(&frame, body, 2, (short)(H2_PCR_BOTTOM_BAR_Y + 22), (short)(half - H2_MENU_BAR_INSET - 900),
			(short)(H2_PCR_BOTTOM_BAR_Y - 22), (short)(half - H2_MENU_BAR_INSET), 1.0f, 1.0f, 1.0f, text);
		memset(&key, 0, sizeof(key));
		key.font = body;
		key.bounds[0] = (short)(H2_PCR_BOTTOM_BAR_Y + 22), key.bounds[2] = (short)(H2_PCR_BOTTOM_BAR_Y - 22);
		key.bounds[1] = (short)(half - H2_MENU_BAR_INSET - 900), key.bounds[3] = (short)(half - H2_MENU_BAR_INSET);
		h2_menu_button_key_targets(&frame, &key, text);
	}
	/* the tabs across, the page shown white */
	x = -600.0f;
	for (k = 0; k < NUMBER_OF_H2_PCR_TABS; k++)
	{
		boolean focused = k == h2_pcr.tab;

		if (!h2_pcr_tab_shown(report, (short)k))
			continue;
		h2_menu_lobby_text(&frame, body, 1, 340, (short)x, 300, (short)(x + 300.0f), focused ? 1.0f : light[0], focused ? 1.0f : light[1],
			focused ? 1.0f : light[2], h2_pcr_tab_name((short)k));
		h2_menu_target_units(&frame, H2_MENU_TARGET_PCR_TAB, k, x, 340.0f, x + 240.0f, 300.0f);
		x += 250.0f;
	}
	/* the columns' names */
	tab_x = -150.0f;
	step = 150.0f;
	h2_menu_lobby_text(&frame, body, 1, 285, -540, 245, -160, light[0], light[1], light[2],
		h2_pcr.tab == H2_PCR_TAB_TEAM ? h2_medals_word("team", "Team") : h2_medals_word("player", "Player"));
	switch (h2_pcr.tab)
	{
	case H2_PCR_TAB_TEAM:
		h2_menu_lobby_text(&frame, body, 2, 285, 150, 245, 375, light[0], light[1], light[2], h2_medals_word("place", "Place"));
		h2_menu_lobby_text(&frame, body, 2, 285, 375, 245, 600, light[0], light[1], light[2], h2_medals_word("score", "Score"));
		break;
	case H2_PCR_TAB_PLAYER:
		h2_pcr_type_columns(report, &column_1, &column_2);
		h2_menu_lobby_text(&frame, body, 2, 285, -150, 245, 0, light[0], light[1], light[2], h2_medals_word("place", "Place"));
		h2_menu_lobby_text(&frame, body, 2, 285, 0, 245, 200, light[0], light[1], light[2], column_1);
		h2_menu_lobby_text(&frame, body, 2, 285, 200, 245, 400, light[0], light[1], light[2], column_2);
		h2_menu_lobby_text(&frame, body, 2, 285, 400, 245, 600, light[0], light[1], light[2], h2_medals_word("score", "Score"));
		break;
	case H2_PCR_TAB_KILLS:
		h2_menu_lobby_text(&frame, body, 2, 285, -150, 245, 0, light[0], light[1], light[2], h2_medals_word("kills", "Kills"));
		h2_menu_lobby_text(&frame, body, 2, 285, 0, 245, 200, light[0], light[1], light[2], h2_medals_word("assists", "Assists"));
		h2_menu_lobby_text(&frame, body, 2, 285, 200, 245, 400, light[0], light[1], light[2], h2_medals_word("deaths", "Deaths"));
		h2_menu_lobby_text(&frame, body, 2, 285, 400, 245, 600, light[0], light[1], light[2], h2_medals_word("suicides", "Suicides"));
		break;
	case H2_PCR_TAB_PVP:
		h2_menu_lobby_text(&frame, body, 2, 285, 150, 245, 375, light[0], light[1], light[2], h2_medals_word("pvp_killed", "Killed"));
		h2_menu_lobby_text(&frame, body, 2, 285, 375, 245, 600, light[0], light[1], light[2], h2_medals_word("pvp_killed_by", "Killed by"));
		break;
	case H2_PCR_TAB_MEDALS:
		h2_menu_lobby_text(&frame, body, 2, 285, -200, 245, -60, light[0], light[1], light[2], h2_medals_word("total_medals", "Medals"));
		h2_menu_lobby_text(&frame, body, 1, 285, -30, 245, 600, light[0], light[1], light[2], h2_medals_word("best_medal", "Best Medal"));
		break;
	}
	(void)tab_x;
	(void)step;
	/* the rows */
	for (index = 0; index < H2_PCR_ROWS && h2_pcr.offset + index < count; index++)
	{
		struct carnage_report_row const *row = &report->rows[rows[h2_pcr.offset + index]];
		real top = 230.0f - 40.0f * (real)index;
		real red = 1.0f, green = 1.0f, blue = 1.0f;
		boolean focused = h2_pcr.tab == H2_PCR_TAB_PVP && h2_pcr.offset + index == h2_pcr.focus;

		if (report->teams && row->team != NONE)
			h2_pcr_team_text_color(row->team, &red, &green, &blue);
		if (row->quit)
			red = green = blue = 0.3f;
		/* (the row's band: this machine's players' and the pvp focus brighter) */
		if (bitmap)
		{
			h2_menu_quad(bitmap, frame.x - 620.0f * frame.scale, frame.y - (top + 2.0f) * frame.scale, frame.x + 610.0f * frame.scale,
				frame.y - (top - 36.0f) * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f,
				h2_menu_color(focused || row->local ? 0.45f : 0.25f, 0.1f, 0.16f, 0.24f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		}
		/* the emblem (a team's row its colour's square) */
		if (row->team_row)
		{
			unsigned long rgb = h2_emblem_team_rgb(row->team);

			if (bitmap)
				h2_menu_quad(bitmap, frame.x - 606.0f * frame.scale, frame.y - (top - 2.0f) * frame.scale, frame.x - 576.0f * frame.scale,
					frame.y - (top - 32.0f) * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f, 0xFF000000UL | rgb, H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		}
		else if (row->player_index != NONE && h2_emblem_ready())
		{
			struct h2_emblem emblem;
			struct bitmap_data *picture;

			/* (a player with no emblem known - a bot, a joiner whose own has not come: Halo 2's
			default, as the armour and the HUD's score rows draw it; every row has one) */
			h2_emblem_player(row->player_index, &emblem);
			if ((picture = h2_emblem_bitmap(&emblem, H2_EMBLEM_WHOLE)) != NULL)
			{
				h2_menu_quad(picture, frame.x - 610.0f * frame.scale, frame.y - (top + 1.0f) * frame.scale, frame.x - 572.0f * frame.scale,
					frame.y - (top - 37.0f) * frame.scale, 0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(1.0f, 1.0f, 1.0f, 1.0f),
					H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			}
		}
		snprintf(text, sizeof(text), "%s", row->name);
		h2_menu_lobby_text(&frame, body, 1, (short)top, -560, (short)(top - 40.0f), h2_pcr.tab == H2_PCR_TAB_MEDALS ? -210 : -160, red, green,
			blue, text);
		switch (h2_pcr.tab)
		{
		case H2_PCR_TAB_TEAM:
			h2_pcr_place_text(row->place, row->tied, text, sizeof(text));
			h2_menu_lobby_text(&frame, body, 2, (short)top, 150, (short)(top - 40.0f), 375, red, green, blue, text);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 375, (short)(top - 40.0f), 600, red, green, blue, row->score[0] ? row->score : "0");
			break;
		case H2_PCR_TAB_PLAYER:
			/* (the player's own standing, a team game's too) */
			h2_pcr_place_text(row->place, row->tied, text, sizeof(text));
			h2_pcr_type_values(report, row, first, second, sizeof(first));
			h2_menu_lobby_text(&frame, body, 2, (short)top, -150, (short)(top - 40.0f), 0, red, green, blue, text);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 0, (short)(top - 40.0f), 200, red, green, blue, first);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 200, (short)(top - 40.0f), 400, red, green, blue, second);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 400, (short)(top - 40.0f), 600, red, green, blue, row->score[0] ? row->score : "0");
			break;
		case H2_PCR_TAB_KILLS:
			snprintf(text, sizeof(text), "%ld", row->kills);
			h2_menu_lobby_text(&frame, body, 2, (short)top, -150, (short)(top - 40.0f), 0, red, green, blue, text);
			snprintf(text, sizeof(text), "%ld", row->assists);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 0, (short)(top - 40.0f), 200, red, green, blue, text);
			snprintf(text, sizeof(text), "%ld", row->deaths);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 200, (short)(top - 40.0f), 400, red, green, blue, text);
			snprintf(text, sizeof(text), "%ld", row->suicides);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 400, (short)(top - 40.0f), 600, red, green, blue, text);
			break;
		case H2_PCR_TAB_PVP:
		{
			struct carnage_report_row const *focus = h2_pcr.focus < count ? &report->rows[rows[h2_pcr.focus]] : row;
			long own = row->player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(row->player_index) : NONE;
			long other = focus->player_index != NONE ? (long)DATUM_INDEX_TO_ABSOLUTE_INDEX(focus->player_index) : NONE;
			long killed = own >= 0 && own < H2_MEDALS_VERSUS ? focus->h2.kills_of[own] : 0;
			long killed_by = other >= 0 && other < H2_MEDALS_VERSUS ? row->h2.kills_of[other] : 0;

			snprintf(text, sizeof(text), "%ld", killed);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 150, (short)(top - 40.0f), 375, red, green, blue, text);
			snprintf(text, sizeof(text), "%ld", killed_by);
			h2_menu_lobby_text(&frame, body, 2, (short)top, 375, (short)(top - 40.0f), 600, red, green, blue, text);
			break;
		}
		case H2_PCR_TAB_MEDALS:
			snprintf(text, sizeof(text), "%ld", row->h2_known ? row->h2_medal_total : 0L);
			h2_menu_lobby_text(&frame, body, 2, (short)top, -200, (short)(top - 40.0f), -60, red, green, blue, text);
			h2_pcr_medal_row(&frame, h2_menu_font_named("conduit-13"), row, -30.0f, top, red, green, blue);
			break;
		}
	}
	if (count > H2_PCR_ROWS)
	{
		snprintf(text, sizeof(text), "%ld-%ld of %ld", h2_pcr.offset + 1, MIN(h2_pcr.offset + H2_PCR_ROWS, count), count);
		h2_menu_lobby_text(&frame, body, 2, -185, 300, -225, 600, light[0], light[1], light[2], text);
	}
	snprintf(text, sizeof(text), "tab %d (%s), rows %ld-%ld of %ld, focus %ld", (int)h2_pcr.tab, h2_pcr_tab_name(h2_pcr.tab), h2_pcr.offset + 1,
		MIN(h2_pcr.offset + H2_PCR_ROWS, count), count, h2_pcr.focus);
	if (strcmp(text, h2_pcr.said))
	{
		snprintf(h2_pcr.said, sizeof(h2_pcr.said), "%s", text);
		platform_log("h2 pcr: %s", text);
	}
	/* B's question over the report */
	if (h2_pcr.asking)
	{
		boolean host = global_network_game_server_get() != NULL;

		if ((bitmap = h2_hud_white_bitmap()) != NULL)
		{
			h2_menu_quad(bitmap, frame.x - half * frame.scale, frame.y - 480.0f * frame.scale, frame.x + half * frame.scale, frame.y + 480.0f * frame.scale,
				0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(0.6f, 0.0f, 0.0f, 0.0f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
			h2_menu_quad(bitmap, frame.x - 420.0f * frame.scale, frame.y - 170.0f * frame.scale, frame.x + 420.0f * frame.scale, frame.y + 150.0f * frame.scale,
				0.0f, 0.0f, 1.0f, 1.0f, h2_menu_color(0.95f, 0.04f, 0.09f, 0.16f), H2_MENU_FRAMEBUFFER_ALPHA_BLEND);
		}
		h2_menu_lobby_text(&frame, title, 0, 150, -400, 100, 400, 1.0f, 1.0f, 1.0f, host ? "Leave the game?" : "Leave the party?");
		h2_menu_lobby_text(&frame, body, 0, 90, -400, 50, 400, light[0], light[1], light[2],
			host ? "Everyone goes back to the menus." : "You go back to the menus.");
		for (k = 0; k < 2; k++)
		{
			boolean focused = k == h2_pcr.choice;
			short top = (short)(20 - 60 * k);

			h2_menu_lobby_text(&frame, body, 0, top, -300, (short)(top - 44), 300, focused ? 1.0f : light[0], focused ? 1.0f : light[1],
				focused ? 1.0f : light[2], k == 0 ? (focused ? "> Stay <" : "Stay") : (focused ? "> Leave <" : "Leave"));
			h2_menu_target_units(&frame, H2_MENU_TARGET_PCR_CHOICE, k, -300.0f, (real)top, 300.0f, (real)(top - 50));
		}
	}
	return TRUE;
}

/* ---------- the mouse: see "the mouse" above */

/* (ui_widget.c) whether this menu has the pointer: it is on the screen. The
Vita's touch screen would come through this same path: off there for now */
/* (the Vita's pad, d3d8_gxm.c halo_ui_pointer_update) whether Halo 2's own
menus - the main menu, the lobby, the pause menu - were drawn just now: the
pad then has the menus' fixed layout, its D-pad the D-pad, as Halo 2's menus
take it with the stick (insider.5 tester: only the stick moved in them, the
D-pad being play's stick clicks there) */
boolean h2_menu_drawn_recently(void)
{
	return h2_menu_pointer.drawn != 0 && (long)(system_milliseconds() - h2_menu_pointer.drawn) < H2_MENU_POINTER_DRAWN_MS;
}

boolean h2_menu_pointer_wanted(void)
{
#ifdef HALO_VITA
	return FALSE;
#else
	return (long)(system_milliseconds() - h2_menu_pointer.drawn) < H2_MENU_POINTER_DRAWN_MS && h2_menu_pointer.drawn != 0;
#endif
}

static struct h2_menu_target const *h2_menu_target_at(short x, short y)
{
	real px = (real)x + h2_menu_pointer.margin, py = (real)y;
	long k;

	for (k = h2_menu_pointer.count - 1; k >= 0; k--)
	{
		struct h2_menu_target const *t = &h2_menu_pointer.targets[k];

		if (px >= t->x0 && px < t->x1 && py >= t->y0 && py < t->y1)
			return t;
	}
	return NULL;
}

static void h2_menu_pointer_press(short input, unsigned long now)
{
	h2_menu_pointer.presses[input]++;
	h2_menu_pointer.pressed_at = now;
}

/* a target taken by the pointer: what the d-pad would have put the focus on */
static void h2_menu_target_focus(struct h2_menu_target const *t, unsigned long now)
{
	switch (t->kind)
	{
	case H2_MENU_TARGET_ITEM:
		if (h2_menu.file && h2_menu.depth > 0)
		{
			short screen = h2_menu_screen();

			if (h2_menu.focus[screen] != t->value)
			{
				h2_menu.focus[screen] = t->value;
				h2_menu.focus_time = now;
				h2_menu_sound(_h2_menu_sound_cursor);
			}
		}
		break;
	case H2_MENU_TARGET_LOBBY_TAB:
		if (h2_menu.lobby_tab != (short)t->value)
		{
			h2_menu.lobby_tab = (short)t->value;
			h2_menu_sound(_h2_menu_sound_cursor);
			platform_log("h2 lobby: focus %s", h2_menu.lobby_tab ? "game setup" : "start game");
		}
		break;
	case H2_MENU_TARGET_PCR_TAB:
		if (h2_pcr.tab != (short)t->value && !h2_pcr.asking)
		{
			h2_pcr.tab = (short)t->value;
			h2_pcr.offset = 0;
			h2_menu_sound(_h2_menu_sound_cursor);
		}
		break;
	case H2_MENU_TARGET_PCR_CHOICE:
		if (h2_pcr.choice != (short)t->value)
		{
			h2_pcr.choice = (short)t->value;
			h2_menu_sound(_h2_menu_sound_cursor);
		}
		break;
	}
}

/* what the pointer did since the last frame. Returns a button to go on to this
engine's lobby under Halo 2's - B, its own to read -, else NONE */
short h2_menu_pointer_update(struct halo_ui_pointer const *pointer)
{
	unsigned long now = system_milliseconds();
	struct h2_menu_target const *t;
	short button = NONE;
	long k;

	/* (tests: HALO_H2_POINTER_DUMP=1 - the targets in the pointer's coordinates) */
	if (getenv("HALO_H2_POINTER_DUMP"))
	{
		static unsigned long said;
		static long said_count = -1, said_screen = -1;

		if (h2_menu_pointer.count != said_count || (long)h2_menu_screen() != said_screen || now - said > 3000)
		{
			said = now, said_count = h2_menu_pointer.count, said_screen = h2_menu_screen();
			for (k = 0; k < h2_menu_pointer.count; k++)
			{
				t = &h2_menu_pointer.targets[k];
				platform_log("h2 pointer: screen %ld target %ld kind %d value %ld: %.0f,%.0f to %.0f,%.0f", said_screen, k, (int)t->kind, t->value,
					t->x0 - h2_menu_pointer.margin, t->y0, t->x1 - h2_menu_pointer.margin, t->y1);
			}
		}
	}
	if (pointer->moved && (t = h2_menu_target_at(pointer->x, pointer->y)) != NULL)
		h2_menu_target_focus(t, now);
	if (pointer->left_clicks)
	{
		t = h2_menu_target_at(pointer->click_x, pointer->click_y);
		if (t)
		{
			h2_menu_target_focus(t, now);
			if (t->kind == H2_MENU_TARGET_BACK)
				h2_menu_pointer_press(_h2_menu_back, now);
			/* (a report's page is chosen by its tab alone) */
			else if (t->kind != H2_MENU_TARGET_PCR_TAB)
				h2_menu_pointer_press(_h2_menu_accept, now);
		}
		/* (the attract screen's PRESS ANY KEY) */
		else if (h2_menu.depth > 0 && h2_menu_screen() == H2_MENU_SCREEN_START)
			h2_menu_pointer_press(_h2_menu_accept, now);
	}
	if (pointer->right_clicks)
	{
		if (h2_menu.lobby && !h2_menu_lobby_holds_input())
			button = _gamepad_analog_button_b;
		else
			h2_menu_pointer_press(_h2_menu_back, now);
	}
	for (k = 0; k < ABS(pointer->wheel_steps) && k < 4; k++)
		h2_menu_pointer_press(pointer->wheel_steps > 0 ? _h2_menu_up : _h2_menu_down, now);
	return button;
}

/* (ui_widget.c, each frame) the pointer handed to this menu while it is what
is on the screen - not under the Guide, the Forge menu or an invite's
question, which are drawn over it and take the pointer themselves. TRUE:
taken; what is left in it is for this engine's lobby under Halo 2's (a right
click, its B) */
boolean h2_menu_pointer_take(struct halo_ui_pointer *pointer)
{
	extern boolean invite_prompt_active(void);
	short button;

	if (!h2_menu_pointer_wanted() || invite_prompt_active() || h2_menu_controls_page_up())
		return FALSE;
#ifdef HALO_GUIDE
	{
		extern boolean guide_active(void);

		if (guide_active())
			return FALSE;
	}
#endif
#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_FORGE)
	{
		extern boolean forge_menu_active(void);

		if (forge_menu_active())
			return FALSE;
	}
#endif
	button = h2_menu_pointer_update(pointer);
	pointer->moved = 0;
	pointer->left_clicks = 0;
	pointer->wheel_steps = 0;
	if (button == NONE)
		pointer->right_clicks = 0;
	return TRUE;
}
