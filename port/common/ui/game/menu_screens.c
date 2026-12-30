/*
MENU_SCREENS.C

The Chupathingy menus' settings pages on the overlay (issue #1935): Video
Setup, Audio Setup, Network Setup and Delta Privacy, drawn by code at the
window's resolution as the Delta Guide is, in place of their pages of
widgets (tools/port_settings.py's, chupathingy/settings_pages.xml) while
display.menus_engine is "overlay". The settings hub's rows and Delta
Profile's PRIVACY open them (ui_widget.c, menu_functions.c), in the main
menu and over a game.

The same look as the pages of widgets: the title, the band, a row for each
setting with its label in the menus' blue and its value between arrows, the
row chosen lit, the help of the row chosen under the rows and the prompts
at the bottom. The rows are the settings rows the Guide and the setup
screen show (settings_rows.c: label, values and help in one place), and
Delta Privacy's are Delta Profile's (profile_screen.c). A row that opens a
nested page (VIEW, ADVANCED, UPDATES, FRIENDS) opens it in the same screen.

The other screens drawn this way have files of their own (menu_quit.c:
QUIT; menu_settings.c: SETTINGS and its saving question; menu_controls.c:
CONTROLS SETUP; menu_profiles.c: PROFILES; menu_delta_profile.c: DELTA
PROFILE; menu_main.c: the main menu; menu_game_setup.c: GAME SETUP and
the game type editor) and are listed in menu_screen_classes (the main
menu's and GAME SETUP's open over their screens of widgets instead):
this file opens them
in place of their widgets, and hands them the input and the drawing while
they are up. Their pictures are the menus' own, drawn by menu_pictures.c;
a page laid out as the settings pages draws their parts with
menu_screens_page_frame and the rest below.

As the pages of widgets: left and right choose a value, which is written
with the others when the page is accepted (A, or Enter), and applied (the
window's mode and size too); B (Escape) cancels, or goes back out of a
nested page; Y (Tab) shows the defaults. The pointer picks a row, a click
on a value steps it, a click on a row that opens a page opens it, the wheel
moves the choice and a right click is B.
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#ifdef HALO_GUIDE

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "cseries/errors.h"
#include "input/input.h"
#include "interface/event_manager.h"
#include "interface/ui_widget.h"
#include "../../../linux/src/guide_layout.h"
#include "../../../linux/src/settings_rows.h"
#include "../../../linux/src/ui_overlay.h"
#include "../../../linux/src/update.h"
#ifdef HALO_PORT_MODERN_LIGHTING
#include "../../../linux/src/modern_lighting.h"
#endif
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"
#include "../../../linux/game/guide.h"
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
#include "halo_profile_screen.h"
#endif

#include <stdio.h>
#include <string.h>

char const *config_string(char const *name);
int config_text(char const *name, char *text, size_t size);
void platform_log(char const *format, ...);
void platform_display_apply(void);
boolean pc_menus_chupathingy(void);

/* (the builds with the self-updater: as menu_functions.c's MENU_INSTALL_UPDATE) */
#if !defined(HALO_CONSOLE_NO_UPDATER) && !defined(HALO_SERVER)
#define SCREENS_INSTALL_UPDATE 1
#endif

/* ---------- constants */

/* (the plasma's corners: a chosen row's inside its frame's line, whose
inner corners have a radius of about 7, and a panel's) */
#define FOCUS_PLASMA_RADIUS 6.0f
#define PANEL_PLASMA_RADIUS 8.0f

enum
{
	/* (event_manager.c's event types, which it keeps to itself) */
	SCREENS_EVENT_LEFT_STICK = 1,
	SCREENS_EVENT_BUTTON = 3,

	SOUND_CURSOR = 1,
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,
	SOUND_ERROR = 4,

	/* the screen takes no A this soon after it opens */
	OPEN_SETTLE = 300,
	STEP_FIRST_REPEAT_DELAY = 350,
	STEP_REPEAT_INTERVAL = 110,
	STEP_RELEASE_GAP = 150,

	MAXIMUM_PAGES = 6,
	MAXIMUM_LINES = 24,
	MAXIMUM_STAGED = 96,
	MAXIMUM_TARGETS = 40,
	RETURN_DEPTH = 6,
};

/* the look: the pages of widgets' (640 by 480; the band and the bar run on
past the sides of a wide window) */
enum
{
	COLOR_TITLE = 0x2E8BFFFF,
	COLOR_TITLE_GLOW = 0x2E8BFF90,
	COLOR_LABEL = 0x2E8BFFFF,
	COLOR_LABEL_GLOW = 0x2E8BFF50,
	COLOR_LABEL_OFF = 0x4A6A9AFF,
	COLOR_VALUE_OFF = 0x8FA6C8FF,
	/* (the plasma's most, added over the row: ui_widget.c's plasma fade, a
	twentieth, over the menus' dark blue) */
	MENU_PLASMA = 0xFFFFFF0E,
	COLOR_NOTE = 0xF0A070FF,
	/* (the widgets' pages' gradient over the band: the background darker) */
	COLOR_BAND_SHADE = 0x00061870,
};

/* the prompts' widgets (chupathingy/prompts.xml) */
#define PROMPTS "pc\\chupathingy\\prompts\\"

#define TITLE_X 68.0f
#define TITLE_Y 44.0f
#define TITLE_SIZE 17.5f
#define BAND_TOP 70.0f
#define BAR_TOP 408.0f
#define BAR_BOTTOM 444.0f
#define ROWS_X 54.0f
#define VALUE_X 450.0f
#define VALUE_HALF 78.0f
/* (the most a spinner's arrows move out for a wide value, each side) */
#define SPINNER_SPREAD_MOST 40.0f
/* (and the room it keeps from each arrow) */
#define SPINNER_ARROW_GAP 10.0f
#define PROMPT_Y 418.0f
/* (where a help line's last line ends: above the bar) */
#define HELP_BOTTOM (BAR_TOP - 1.0f)
#define PROMPT_TEXT 19.0f

/* ---------- the screens: their pages, each a list of lines */

/* a page's line: a setting's config.toml key (a row of settings_rows.c),
">name" a row that opens the screen's page of that name, "!update"
INSTALL UPDATE, "~privacy" Delta Privacy's rows but the friends',
"~friends" the friends' */
struct screen_page
{
	char const *name;
	/* the row that opens it: its label and help */
	char const *label;
	char const *help;
	char const *const *lines;
};

struct screen
{
	char const *title;
	/* the widgets' page it stands for */
	char const *tag_name;
	/* the debug.menu_open name ("settings/video") */
	char const *debug_name;
	float rows_top;
	float spacing;
	/* a row's height (where the rows shown end) */
	float row_height;
	float help_top;
	short page_count;
	struct screen_page const *pages;
	/* its widgets' (as tools/port_settings.py made them): a setting's row
	(its picture, its label and its spinner, their children), and the help */
	char const *row_widget;
	char const *help_widget;
};

/* (a key with no row in this build shows nothing: display.lighting until
its LIGHTING row is in) */
static char const *const video_main[] =
{
	"display.mode", "display.resolution", "display.window_size", "display.resolution_limit", "display.vsync",
	"display.vrr", "display.max_fps", "display.anti_aliasing", "display.preset", "display.lighting",
	"display.gamma",
	">view", ">advanced", ">interface", ">hdr", ">lighting", NULL
};
static char const *const video_view[] =
{
	"display.field_of_view", "display.vehicle_field_of_view", "display.viewmodel_field_of_view",
	"display.reticle_scales_with_fov", "display.reticle_scale", "display.first_person_weapon", "display.follow_camera",
	"display.death_camera", NULL
};
/* (per-pixel lighting, the light effects and doors that block light are
LIGHTING's, as on the pages of widgets: no rows of their own) */
static char const *const video_advanced[] =
{
	"display.resolution_scaling", "display.shadow_resolution", "display.shadow_filtering",
	"display.camo_weapon_fix", "display.plasma_sparks", "display.full_model_detail", "display.anisotropic_filtering",
	"display.far_clip_distance", "display.ragdolls", NULL
};
static char const *const video_interface[] =
{
	"display.menus", "display.title_font", "display.high_res_text", "display.high_res_hud", "display.hud_safe_zone",
	"display.mcc_hud_safe_zone", "display.console_style", "input.button_style", "input.button_look",
	"input.hud_buttons", "display.player_names", "display.player_name_scale", "display.scoreboard_team_layout",
	"display.scoreboard_background", "display.coop_scoreboard_stats", "display.scoreboard_icons", "display.auto_scoreboard", "display.simple_colors",
	"display.powerup_timers", "display.match_timer", "display.kill_feed", NULL
};
static char const *const video_hdr[] =
{
	"display.hdr", "display.hdr_tone_mapping", "display.hdr_exposure",
	"display.hdr_paper_white", "display.hdr_peak", "display.hdr_ui_nits", NULL
};
static char const *const video_lighting[] =
{
	"display.glow", "display.glow_intensity", "display.ray_tracing", "display.ray_tracing_quality", NULL
};
static struct screen_page const video_pages[] =
{
	{ "main", NULL, NULL, video_main },
	{ "view", "VIEW", "The field of view, the weapon, the reticle and the follow camera.", video_view },
	{ "advanced", "ADVANCED", "Shadows, lighting and detail.", video_advanced },
	{ "interface", "INTERFACE", "The menus, text, buttons, HUD and scoreboard.", video_interface },
	{ "hdr", "HDR SETUP", "HDR, the HDR display, tone mapping and brightness.", video_hdr },
	/* (ray tracing named where it runs: line_shown) */
	{ "lighting", "MODERN LIGHTING", "Glow. Off looks like the Xbox.", video_lighting },
};

static char const *const audio_main[] =
{
	"audio.volume", "audio.music_volume", "audio.effects_volume", "audio.device", "audio.channels", "audio.spatial",
	"audio.doppler", "audio.hit_sounds", "game.mods", NULL
};
static struct screen_page const audio_pages[] =
{
	{ "main", NULL, NULL, audio_main },
};

static char const *const network_main[] =
{
	"network.online", "network.service", "network.allow_upnp", "network.map_downloads",
	"network.map_downloads_from_host", "network.join_from_clipboard", "network.copy_to_clipboard", "display.join_screen",
	">updates", ">chat", ">privacy", NULL
};
static char const *const network_updates[] =
{
	"update.auto", "update.channel", "!update", NULL
};
static char const *const network_chat[] =
{
	"chat.enabled", "chat.show", "chat.filter", "chat.streamer_mode", NULL
};
static char const *const network_privacy[] =
{
	"network.report_hosted_games", "network.report_events", "network.report_joined_games", "crash_reports.upload",
	"discord.presence", "discord.show_server_name", "discord.show_join", NULL
};
/* (the multiplayer bots are GAME SETUP's BOTS, menu_functions.c, and the
Delta Guide's GAME page's: no page here) */
static struct screen_page const network_pages[] =
{
	{ "main", NULL, NULL, network_main },
	{ "updates", "UPDATES", "Update checks, and which builds you get.", network_updates },
	{ "chat", "CHAT", "Text chat and the word filter.", network_chat },
	{ "privacy", "PRIVACY", "What stats and reports are sent.", network_privacy },
};

#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
static char const *const privacy_main[] = { "~privacy", ">friends", NULL };
static char const *const privacy_friends[] = { "~friends", NULL };
static struct screen_page const privacy_pages[] =
{
	{ "main", NULL, NULL, privacy_main },
	{ "friends", "FRIENDS", "Who can reach you and see you on Delta.", privacy_friends },
};
#endif

enum
{
	_screen_video,
	_screen_audio,
	_screen_network,
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	_screen_privacy,
#endif
	NUMBER_OF_SCREENS
};

#define SETTINGS_WIDGETS "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\"

/* (the spacing and the help line's place: the pages of widgets',
tools/port_settings.py. A screen's row widget, whose looks every row takes,
is one built on every platform the overlay runs on: VIDEO SETUP's DISPLAY
MODE is the desktop's alone, and Android drew no rows, #4246;
tools/test_menu_screens_widgets.py) */
static struct screen const screens[NUMBER_OF_SCREENS] =
{
	{ "VIDEO SETUP", "pc\\chupathingy\\settings\\video_settings_screen", "settings/video",
		73.0f, 24.0f, 23.0f, 368.0f,
		(short)NUMBEROF(video_pages), video_pages,
		SETTINGS_WIDGETS "video_settings\\op_preset", SETTINGS_WIDGETS "video_settings\\help" },
	{ "AUDIO SETUP", "pc\\chupathingy\\settings\\audio_settings_screen", "settings/audio",
		73.0f, 30.0f, 25.0f, 376.0f,
		(short)NUMBEROF(audio_pages), audio_pages,
		SETTINGS_WIDGETS "audio_settings\\op_volume", SETTINGS_WIDGETS "audio_settings\\help" },
	{ "NETWORK SETUP", "pc\\chupathingy\\settings\\network_setup_screen", "settings/network",
		73.0f, 30.0f, 25.0f, 376.0f,
		(short)NUMBEROF(network_pages), network_pages,
		SETTINGS_WIDGETS "network_setup\\op_online", SETTINGS_WIDGETS "network_setup\\help" },
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	{ "PRIVACY", "pc\\chupathingy\\settings\\delta_privacy_setup_screen", "settings/privacy",
		73.0f, 30.0f, 25.0f, 376.0f,
		(short)NUMBEROF(privacy_pages), privacy_pages,
		SETTINGS_WIDGETS "network_setup\\op_online", SETTINGS_WIDGETS "delta_privacy_setup\\help" },
#endif
};

/* ---------- a page's rows as shown now */

enum
{
	_line_setting,
	_line_link,
	_line_update,
	_line_privacy,
};

struct line
{
	short kind;
	struct settings_row const *row;
	/* a link's page, a Delta Privacy row */
	short index;
};

/* a value chosen and not written yet: a setting's row, or Delta
Privacy's */
struct staged
{
	struct settings_row const *row;
	short privacy;
	/* its index among the row's values: config.toml's (or the site's) when
	the page opened, and the one shown (-1: none of them; NONE for a site's
	not known yet) */
	int loaded;
	int chosen;
	/* chosen by DEFAULTS (Y), not by a step: a default then goes back to
	following it (settings_row_accept) */
	boolean defaulted;
};

struct target
{
	float x0, y0, x1, y1;
	short row;
	short button;
};

static struct
{
	boolean active;
	short screen;
	short page;
	short row[MAXIMUM_PAGES];
	short first[MAXIMUM_PAGES];
	unsigned long opened_time;
	short staged_count;
	struct staged staged[MAXIMUM_STAGED];
	short target_count;
	struct target targets[MAXIMUM_TARGETS];
	boolean debug_opened;
	/* the pointer's last place, while it picks rows */
	short pointer_x, pointer_y;
	/* the screen up when it is one of the table's (NULL: a settings page) */
	struct menu_screen_class const *class;
	/* the screens of the table under the one up (or the settings page up)
	that opened it, the last the nearest: each comes back when the one it
	opened closes (PROFILES under DELTA PROFILE under Delta Privacy) */
	struct menu_screen_class const *returns[RETURN_DEPTH];
	short return_count;
	/* a screen of the table waiting under a screen of widgets it opened
	(menu_screens_open_widget): it comes back when the screen of widgets
	under them both (under_tag) is up again */
	struct menu_screen_class const *suspended;
	long under_tag;
	/* the controller of the last button */
	short controller;
	/* a nested page's frame: the screen's header picture left out (its
	title is the page's: menu_screens_render), and whether one was */
	boolean header_hidden;
	boolean header_left_out;
} menu_screens;

/* ---------- the screens of the other files */

extern struct menu_screen_class const menu_quit_screen;
extern struct menu_screen_class const menu_settings_screen;
extern struct menu_screen_class const menu_saving_screen;
extern struct menu_screen_class const menu_name_screen;
extern struct menu_screen_class const menu_color_screen;
extern struct menu_screen_class const menu_profiles_screen;
#ifdef HALO_GAME_BROWSER
extern struct menu_screen_class const menu_direct_ip_screen;
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
extern struct menu_screen_class const menu_delta_profile_screen;
#endif
extern struct menu_screen_class const menu_main_screen;
boolean menu_main_should_open(void);
extern struct menu_screen_class const menu_game_setup_screen;
boolean menu_game_setup_should_open(void);
extern struct menu_screen_class const menu_map_select_screen;
boolean menu_map_select_should_open(void);
boolean virtual_keyboard_active(void);
#ifndef HALO_CONSOLE_NO_CONTROLS
extern struct menu_screen_class const menu_controls_screen;
#endif

static struct menu_screen_class const *const menu_screen_classes[] =
{
	&menu_quit_screen,
	&menu_settings_screen,
	&menu_saving_screen,
	&menu_name_screen,
	&menu_color_screen,
	&menu_profiles_screen,
#ifdef HALO_GAME_BROWSER
	&menu_direct_ip_screen,
#endif
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	&menu_delta_profile_screen,
#endif
	&menu_main_screen,
#ifndef HALO_CONSOLE_NO_CONTROLS
	&menu_controls_screen,
#endif
};

long ui_widget_port_active_screen_tag(void);
boolean ui_widget_port_screen_shown_or_behind(long tag);
boolean ui_widget_port_open_screen(char const *name);

static struct screen const *screen_now(
	void)
{
	return &screens[menu_screens.screen];
}

static short page_named(
	char const *name)
{
	short page;

	for (page = 0; page < screen_now()->page_count; page++)
	{
		if (!strcmp(screen_now()->pages[page].name, name))
			return page;
	}
	return NONE;
}

static struct staged *staged_of_row(
	struct settings_row const *row)
{
	short index;

	for (index = 0; index < menu_screens.staged_count; index++)
	{
		if (menu_screens.staged[index].row == row && row)
			return &menu_screens.staged[index];
	}
	return NULL;
}

static struct staged *staged_of_privacy(
	short privacy)
{
	short index;

	for (index = 0; index < menu_screens.staged_count; index++)
	{
		if (!menu_screens.staged[index].row && menu_screens.staged[index].privacy == privacy)
			return &menu_screens.staged[index];
	}
	return NULL;
}

/* the value DISPLAY MODE shows now (staged), for RESOLUTION or WINDOW SIZE */
static boolean windowed_shown(
	void)
{
	struct settings_row const *mode = settings_row_for_key("display.mode");
	struct staged const *staged = mode ? staged_of_row(mode) : NULL;
	char value[32];

	if (!staged || staged->chosen < 0)
		return FALSE;
	settings_row_choice(mode, staged->chosen, value, sizeof(value), NULL, 0);
	return !strcmp(value, "windowed");
}

/* the level HDR shows now (staged): its choice, 0 OFF, 1 TONE MAPPED, 2 HDR
DISPLAY, for HDR's other rows (settings_key_hdr_level) */
static int hdr_shown(
	void)
{
	struct settings_row const *hdr = settings_row_for_key("display.hdr");
	struct staged const *staged = hdr ? staged_of_row(hdr) : NULL;

	return staged && staged->chosen > 0 ? staged->chosen : 0;
}

#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
/* the friends' rows (the site's friends.py), on FRIENDS */
static boolean privacy_friends_row(
	short privacy)
{
	return profile_screen_privacy_site(privacy, "appear_offline") ||
		profile_screen_privacy_site(privacy, "friend_requests") ||
		profile_screen_privacy_site(privacy, "who_can_join") || profile_screen_privacy_site(privacy, "clan_presence") ||
		profile_screen_privacy_site(privacy, "page_presence");
}
#endif

static short page_lines(
	short page,
	struct line *lines);

/* a line of a page as a row: FALSE when it shows none in this build now */
static short line_rows(
	char const *text,
	struct line *lines,
	short count)
{
	if (count >= MAXIMUM_LINES)
		return count;
	if (text[0] == '>')
	{
		struct line inner[MAXIMUM_LINES];
		short page = page_named(text + 1);

		/* (a page with nothing on it here, MODERN LIGHTING on a Mac: no row) */
		if (page == NONE || !page_lines(page, inner))
			return count;
		lines[count].kind = _line_link;
		lines[count].row = NULL;
		lines[count].index = page;
		return (short)(count + 1);
	}
	if (text[0] == '!')
	{
#ifdef SCREENS_INSTALL_UPDATE
		char latest[48];

		/* (started by RecompLauncher, which keeps the game up to date: its
		line in INSTALL UPDATE's place, updater_launcher_managed) */
		if (updater_launcher_managed())
		{
			lines[count].kind = _line_update;
			lines[count].row = NULL;
			lines[count].index = 0;
			return (short)(count + 1);
		}
		if (updater_install_status(NULL, 0) == UPDATER_INSTALL_IDLE && !updater_ready(latest, sizeof(latest)))
			return count;
		lines[count].kind = _line_update;
		lines[count].row = NULL;
		lines[count].index = 0;
		return (short)(count + 1);
#else
		return count;
#endif
	}
	if (text[0] == '~')
	{
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
		short privacy;
		boolean friends = !strcmp(text, "~friends");

		for (privacy = 0; privacy < profile_screen_privacy_count() && count < MAXIMUM_LINES; privacy++)
		{
			if (privacy_friends_row(privacy) != friends)
				continue;
			lines[count].kind = _line_privacy;
			lines[count].row = NULL;
			lines[count].index = privacy;
			count++;
		}
#endif
		return count;
	}
	{
		struct settings_row const *row;

		/* (RESOLUTION and WINDOW SIZE in one place: the one the DISPLAY MODE
		shown uses, as the pages of widgets had them) */
		if (!strcmp(text, "display.resolution") || !strcmp(text, "display.window_size"))
		{
			row = settings_row_for_key_any_mode(text);
			if (row && windowed_shown() != !strcmp(text, "display.window_size"))
				row = NULL;
		}
		/* (HDR's rows as HDR shown has them) */
		else if (settings_key_hdr_level(text))
		{
			row = settings_row_for_key_any_mode(text);
			if (row && hdr_shown() < settings_key_hdr_level(text))
				row = NULL;
		}
#ifdef SCREENS_INSTALL_UPDATE
		/* (nor the update checks' settings when RecompLauncher keeps the game
		up to date: its line is UPDATES' only row then) */
		else if (updater_launcher_managed() && !strncmp(text, "update.", 7))
			row = NULL;
#endif
		else
			row = settings_row_for_key(text);
		if (!row)
			return count;
		lines[count].kind = _line_setting;
		lines[count].row = row;
		lines[count].index = 0;
		return (short)(count + 1);
	}
}

static short page_lines(
	short page,
	struct line *lines)
{
	char const *const *text;
	short count = 0;

	for (text = screen_now()->pages[page].lines; *text; text++)
		count = line_rows(*text, lines, count);
	return count;
}

/* ---------- the values chosen */

static void stage_row(
	struct settings_row const *row,
	short privacy)
{
	struct staged *staged;

	if (menu_screens.staged_count >= MAXIMUM_STAGED ||
		(row ? staged_of_row(row) != NULL : staged_of_privacy(privacy) != NULL))
	{
		return;
	}
	/* (a row that acts at once, the preset: nothing to keep) */
	if (row && !settings_row_choice_count(row))
		return;
	staged = &menu_screens.staged[menu_screens.staged_count++];
	staged->row = row;
	staged->privacy = privacy;
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	staged->loaded = row ? settings_row_choice_now(row) : profile_screen_privacy_value_now(privacy);
#else
	staged->loaded = settings_row_choice_now(row);
#endif
	staged->chosen = staged->loaded;
	staged->defaulted = FALSE;
}

/* every row of every page of the screen, their values as config.toml has
them now */
static void stage_all(
	void)
{
	short page;

	menu_screens.staged_count = 0;
	for (page = 0; page < screen_now()->page_count; page++)
	{
		char const *const *text;

		for (text = screen_now()->pages[page].lines; *text; text++)
		{
			if (!strcmp(*text, "display.resolution") || !strcmp(*text, "display.window_size") ||
				settings_key_hdr_level(*text))
			{
				struct settings_row const *row = settings_row_for_key_any_mode(*text);

				if (row)
					stage_row(row, NONE);
			}
			else if ((*text)[0] == '~')
			{
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
				short privacy;

				for (privacy = 0; privacy < profile_screen_privacy_count(); privacy++)
					stage_row(NULL, privacy);
#endif
			}
			else if ((*text)[0] != '>' && (*text)[0] != '!')
			{
				struct settings_row const *row = settings_row_for_key(*text);

				if (row)
					stage_row(row, NONE);
			}
		}
	}
}

/* the site's values, known once Delta Profile has the profile: taken
then, as the page opened with them */
static void stage_site_values(
	void)
{
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	short index;

	for (index = 0; index < menu_screens.staged_count; index++)
	{
		struct staged *staged = &menu_screens.staged[index];

		if (!staged->row && staged->loaded == NONE)
		{
			staged->loaded = profile_screen_privacy_value_now(staged->privacy);
			staged->chosen = staged->loaded;
		}
	}
#endif
}

static int staged_count_of(
	struct staged const *staged)
{
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	if (!staged->row)
		return profile_screen_privacy_value_count(staged->privacy);
#endif
	return settings_row_choice_count(staged->row);
}

/* the values chosen written (and the window's mode and size applied, as
the pages of widgets' OK did) */
static void write_all(
	void)
{
	short index;
	int order;
	boolean written = FALSE;

	/* (PRESET, then LIGHTING, then the rest: settings_row_write_order) */
	for (order = 0; order <= 2; order++)
	for (index = 0; index < menu_screens.staged_count; index++)
	{
		struct staged *staged = &menu_screens.staged[index];

		if (staged->chosen == staged->loaded || staged->chosen < 0 ||
			(staged->row ? settings_row_write_order(staged->row) : 2) != order)
		{
			continue;
		}
		if (staged->row)
		{
			char value[96];
			int result = settings_row_accept(staged->row, staged->chosen, staged->defaulted);

			settings_row_choice(staged->row, staged->chosen, value, sizeof(value), NULL, 0);
			if (result == 2)
				platform_log("menus: %s back to its default", settings_row_key(staged->row));
			else if (result)
				platform_log("menus: %s = %s", settings_row_key(staged->row), value);
			else
				platform_log("menus: could not set %s", settings_row_key(staged->row));
		}
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
		else if (profile_screen_privacy_choose(staged->privacy, (short)staged->chosen))
			platform_log("menus: Privacy's %s = %s", profile_screen_privacy_label(staged->privacy),
				profile_screen_privacy_value_name(staged->privacy, (short)staged->chosen));
#endif
		staged->loaded = staged->chosen;
		written = TRUE;
	}
	if (written)
		platform_display_apply();
}

/* Y: the page's rows (the screen's own: every page's) at their defaults;
the site's belong to the profile, and stay */
static void defaults(
	void)
{
	struct line lines[MAXIMUM_LINES];
	short count, index, page;

	for (page = 0; page < screen_now()->page_count; page++)
	{
		if (menu_screens.page != 0 && page != menu_screens.page)
			continue;
		count = page_lines(page, lines);
		for (index = 0; index < count; index++)
		{
			struct staged *staged = NULL;

			if (lines[index].kind == _line_setting)
			{
				staged = staged_of_row(lines[index].row);
				if (staged && !settings_row_unavailable(staged->row))
				{
					int value = settings_row_choice_default(staged->row);

					if (value >= 0)
					{
						staged->chosen = value;
						staged->defaulted = TRUE;
					}
				}
			}
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
			else if (lines[index].kind == _line_privacy && !profile_screen_privacy_site(lines[index].index, NULL))
			{
				staged = staged_of_privacy(lines[index].index);
				if (staged)
					staged->chosen = 0;
			}
#endif
		}
	}
}

/* ---------- opening and closing */

/* a screen (a page: NULL, or a screen of the table) opened: the screen of
the table up comes back after it; none up, nothing to come back to */
static void return_push(
	struct menu_screen_class const *opened)
{
	if (!menu_screens.active)
	{
		menu_screens.return_count = 0;
		return;
	}
	if (!menu_screens.class || menu_screens.class == opened)
		return;
	if (menu_screens.return_count == RETURN_DEPTH)
	{
		memmove(menu_screens.returns, menu_screens.returns + 1, (RETURN_DEPTH - 1) * sizeof(menu_screens.returns[0]));
		menu_screens.return_count--;
	}
	menu_screens.returns[menu_screens.return_count++] = menu_screens.class;
}

static void open_screen(
	short screen)
{
	memset(menu_screens.row, 0, sizeof(menu_screens.row));
	memset(menu_screens.first, 0, sizeof(menu_screens.first));
	/* (opened from a screen of the table, SETTINGS: back to it after) */
	return_push(NULL);
	menu_screens.active = TRUE;
	menu_screens.class = NULL;
	menu_screens.screen = screen;
	menu_screens.page = 0;
	menu_screens.opened_time = system_milliseconds();
	menu_screens.target_count = 0;
	stage_all();
	platform_log("menus: %s on the overlay", screens[screen].title);
	/* (the A that opened it is not this screen's) */
	event_manager_flush();
}

static void close_screen(
	void)
{
	while (menu_screens.return_count > 0)
	{
		struct menu_screen_class const *class = menu_screens.returns[--menu_screens.return_count];

		if (class == menu_screens.class)
			continue;
		menu_screens.class = class;
		menu_screens.opened_time = system_milliseconds();
		event_manager_flush();
		if (menu_screens.class->resume)
			menu_screens.class->resume();
		return;
	}
	menu_screens.active = FALSE;
	menu_screens.class = NULL;
	menu_screens.return_count = 0;
}

static void open_class(
	struct menu_screen_class const *class)
{
	/* (opened from another screen of the table, CONTROLS SETUP from
	SETTINGS: back to it after) */
	return_push(class);
	menu_screens.active = TRUE;
	menu_screens.class = class;
	menu_screens.opened_time = system_milliseconds();
	menu_screens.target_count = 0;
	platform_log("menus: %s on the overlay", class->debug_name);
	/* (the A that opened it is not this screen's) */
	event_manager_flush();
	class->open();
}

/* ---------- input */

static short page_row_count(
	void)
{
	struct line lines[MAXIMUM_LINES];

	return page_lines(menu_screens.page, lines);
}

static boolean line_now(
	struct line *line)
{
	struct line lines[MAXIMUM_LINES];
	short count = page_lines(menu_screens.page, lines);
	short row = menu_screens.row[menu_screens.page];

	if (row < 0 || row >= count)
		return FALSE;
	*line = lines[row];
	return TRUE;
}

static void step(
	short direction)
{
	struct line line;
	struct staged *staged;
	int count;

	if (!line_now(&line))
		return;
	if (line.kind == _line_setting)
	{
		if (settings_row_unavailable(line.row))
		{
			ui_play_audio_feedback_sound(SOUND_ERROR);
			return;
		}
		/* (a row that opens something: none on these pages yet) */
		if (!settings_row_choice_count(line.row))
		{
			settings_row_change(line.row, direction);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
			return;
		}
		staged = staged_of_row(line.row);
	}
	else if (line.kind == _line_privacy)
		staged = staged_of_privacy(line.index);
	else
		return;
	/* (a site's value not known yet: nothing to step from) */
	if (!staged || (count = staged_count_of(staged)) <= 0 || (!staged->row && staged->loaded == NONE))
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return;
	}
	if (staged->chosen < 0)
		staged->chosen = direction > 0 ? -1 : 0;
	staged->chosen = ((staged->chosen + direction) % count + count) % count;
	staged->defaulted = FALSE;
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

static void open_page(
	short page)
{
	menu_screens.page = page;
	menu_screens.row[page] = 0;
	menu_screens.first[page] = 0;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
}

static void back(
	void)
{
	if (menu_screens.page != 0)
	{
		struct line lines[MAXIMUM_LINES];
		short count = page_lines(0, lines), index;
		short page = menu_screens.page;

		menu_screens.page = 0;
		for (index = 0; index < count; index++)
		{
			if (lines[index].kind == _line_link && lines[index].index == page)
				menu_screens.row[0] = index;
		}
		ui_play_audio_feedback_sound(SOUND_BACK);
		return;
	}
	ui_play_audio_feedback_sound(SOUND_BACK);
	close_screen();
}

static void page_accept(
	void)
{
	struct line line;

	if (system_milliseconds() - menu_screens.opened_time < OPEN_SETTLE)
		return;
	if (line_now(&line) && line.kind == _line_link)
	{
		open_page(line.index);
		return;
	}
#ifdef SCREENS_INSTALL_UPDATE
	/* (INSTALL UPDATE: the page's values written first, the game restarts
	into the new version; the screen stays, and shows how it goes) */
	if (line_now(&line) && line.kind == _line_update)
	{
		int state = updater_install_status(NULL, 0);

		write_all();
		if (state == UPDATER_INSTALL_DOWNLOADING || state == UPDATER_INSTALL_INSTALLING ||
			state == UPDATER_INSTALL_WAITING || !updater_install_begin())
		{
			ui_play_audio_feedback_sound(SOUND_ERROR);
			return;
		}
		platform_log("menus: installing the update (Settings > Network Setup > Updates)");
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return;
	}
#endif
	write_all();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	close_screen();
}

static void press(
	short button)
{
	short rows = page_row_count();
	short *row = &menu_screens.row[menu_screens.page];

	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		page_accept();
		break;
	/* (X, and a click on the ACCEPT prompt: the values written and the
	screen closed, whichever row is chosen) */
	case _gamepad_analog_button_x:
		if (system_milliseconds() - menu_screens.opened_time >= OPEN_SETTLE)
		{
			write_all();
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			close_screen();
		}
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		back();
		break;
	case _gamepad_analog_button_y:
		defaults();
		ui_play_audio_feedback_sound(SOUND_CURSOR);
		break;
	case _gamepad_binary_button_dpad_up:
		if (rows > 0)
		{
			*row = (short)((*row + rows - 1) % rows);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
		break;
	case _gamepad_binary_button_dpad_down:
		if (rows > 0)
		{
			*row = (short)((*row + 1) % rows);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
		break;
	case _gamepad_binary_button_dpad_left:
		step(-1);
		break;
	case _gamepad_binary_button_dpad_right:
		step(1);
		break;
	default:
		break;
	}
}

static void held_press(
	short button)
{
	void (*pressed)(short button) = menu_screens.class ? menu_screens.class->press : press;

	static unsigned long last_event_time, last_press_time;
	static short last_button;
	static boolean repeating;
	unsigned long now = system_milliseconds();

	if (button != last_button || now - last_event_time > STEP_RELEASE_GAP)
	{
		pressed(button);
		last_press_time = now;
		repeating = FALSE;
	}
	else if (now - last_press_time >= (repeating ? STEP_REPEAT_INTERVAL : STEP_FIRST_REPEAT_DELAY))
	{
		pressed(button);
		last_press_time = now;
		repeating = TRUE;
	}
	last_button = button;
	last_event_time = now;
}

/* ---------- drawing */

static void add_target(
	float x0,
	float y0,
	float x1,
	float y1,
	short row,
	short button)
{
	struct target *target;

	if (menu_screens.target_count >= MAXIMUM_TARGETS)
		return;
	target = &menu_screens.targets[menu_screens.target_count++];
	target->x0 = x0;
	target->y0 = y0;
	target->x1 = x1;
	target->y1 = y1;
	target->row = row;
	target->button = button;
}

/* a display's or a window's size as the pages of widgets show it
(menu_tags.c's spinner_split): "1920 x 1080", and NATIVE as the display's
own size alone, as the spinner has no room for both */
static void size_shown(
	struct settings_row const *row,
	char *value,
	int value_size)
{
	char const *key = settings_row_key(row);
	long width, height;
	char const *size = value;

	if (!key || (strcmp(key, "display.resolution") && strcmp(key, "display.window_size")))
		return;
	if (!strncmp(size, "NATIVE ", 7))
		size += 7;
	if (sscanf(size, "%ldx%ld", &width, &height) == 2)
		snprintf(value, (size_t)value_size, "%ld x %ld", width, height);
}

/* a row's label as the pages of widgets have it, where the setup screen's
and the Guide's say it otherwise: AUDIO SETUP's OUTPUT DEVICE and MODS */
static char const *widget_page_label(
	struct settings_row const *row)
{
	char const *key = settings_row_key(row);

	if (!strcmp(key, "audio.device"))
		return "OUTPUT DEVICE";
	if (!strcmp(key, "game.mods"))
		return "MODS";
	return settings_row_label(row);
}

/* a line's label, value (NULL: none, a row that opens a page), whether it
steps (arrows), whether it can be used, and its help */
static void line_shown(
	struct line const *line,
	char *label,
	int label_size,
	char *value,
	int value_size,
	boolean *arrows,
	boolean *usable,
	char const **help)
{
	*arrows = FALSE;
	*usable = TRUE;
	*help = NULL;
	value[0] = '\0';
	switch (line->kind)
	{
	case _line_link:
	{
		struct screen_page const *page = &screen_now()->pages[line->index];

		snprintf(label, (size_t)label_size, "%s", page->label);
		*help = page->help;
#ifdef HALO_PORT_MODERN_LIGHTING
		/* (MODERN LIGHTING shows what its page has on, as the values chosen
		show it) */
		if (!strcmp(page->name, "lighting"))
		{
			struct settings_row const *ray_tracing = settings_row_for_key("display.ray_tracing");
			struct settings_row const *glow = settings_row_for_key("display.glow");
			struct staged const *ray_tracing_staged = ray_tracing ? staged_of_row(ray_tracing) : NULL;
			struct staged const *glow_staged = glow ? staged_of_row(glow) : NULL;
			char ray_tracing_value[32], glow_value[32];

			if (ray_tracing_staged && ray_tracing_staged->chosen >= 0)
				settings_row_choice(ray_tracing, ray_tracing_staged->chosen, ray_tracing_value,
					sizeof(ray_tracing_value), NULL, 0);
			else
				snprintf(ray_tracing_value, sizeof(ray_tracing_value), "%s", config_string("display.ray_tracing"));
			if (glow_staged && glow_staged->chosen >= 0)
				settings_row_choice(glow, glow_staged->chosen, glow_value, sizeof(glow_value), NULL, 0);
			else
				snprintf(glow_value, sizeof(glow_value), "%s", config_string("display.glow"));
			halo_ml_settings_summary_of(ray_tracing_value, glow_value, value, value_size);
			/* (ray tracing only where it runs: OpenGL on 64-bit Linux, a GPU
			with it) */
			if (halo_ml_ray_tracing_support(TRUE) > 0)
				*help = "Ray tracing and glow. Off looks like the Xbox.";
		}
#endif
		break;
	}
	case _line_update:
#ifdef SCREENS_INSTALL_UPDATE
	{
		static char line_text[256];
		char latest[48] = "";
		int state = updater_install_status(line_text, sizeof(line_text));
		int index;

		if (updater_launcher_managed())
		{
			snprintf(label, (size_t)label_size, "%s", UPDATER_LAUNCHER_LABEL);
			*usable = FALSE;
			*help = UPDATER_LAUNCHER_LINE ".";
			break;
		}
		snprintf(label, (size_t)label_size, "INSTALL UPDATE");
		updater_ready(latest, sizeof(latest));
		if (state == UPDATER_INSTALL_DOWNLOADING)
			updater_install_amount(value, value_size);
		else if (state == UPDATER_INSTALL_INSTALLING)
			snprintf(value, (size_t)value_size, "RESTARTING");
		else if (state == UPDATER_INSTALL_WAITING)
			snprintf(value, (size_t)value_size, "AFTER THIS GAME");
		else if (state == UPDATER_INSTALL_FAILED)
			snprintf(value, (size_t)value_size, "TRY AGAIN");
		else
			snprintf(value, (size_t)value_size, "%s", latest);
		for (index = 0; value[index]; index++)
		{
			if (value[index] >= 'a' && value[index] <= 'z')
				value[index] = (char)(value[index] - 'a' + 'A');
		}
		*help = state != UPDATER_INSTALL_IDLE && line_text[0] ? line_text :
			"Download the new version. Chupathingy restarts.";
	}
#endif
		break;
	case _line_privacy:
#ifndef HALO_CONSOLE_NO_DELTA_PROFILE
	{
		struct staged const *staged = staged_of_privacy(line->index);

		snprintf(label, (size_t)label_size, "%s", profile_screen_privacy_label(line->index));
		*help = profile_screen_privacy_help(line->index);
		if (!staged || staged->chosen < 0)
		{
			snprintf(value, (size_t)value_size, "-");
			*usable = FALSE;
		}
		else
		{
			snprintf(value, (size_t)value_size, "%s",
				profile_screen_privacy_value_name(line->index, (short)staged->chosen));
			*arrows = TRUE;
		}
	}
#endif
		break;
	default:
	{
		struct staged const *staged = staged_of_row(line->row);

		snprintf(label, (size_t)label_size, "%s", widget_page_label(line->row));
		*help = settings_row_help(line->row);
		if (settings_row_unavailable(line->row))
		{
			settings_row_value(line->row, value, value_size);
			*usable = FALSE;
		}
		else if (staged && staged->chosen >= 0)
		{
			settings_row_choice(line->row, staged->chosen, NULL, 0, value, value_size);
			*arrows = TRUE;
		}
		else
		{
			settings_row_value(line->row, value, value_size);
			*arrows = settings_row_arrows(line->row);
		}
		size_shown(line->row, value, value_size);
		/* (the system's output, as the pages of widgets say it) */
		if (!strcmp(settings_row_key(line->row), "audio.device") && !strcmp(value, "SYSTEM DEFAULT"))
			snprintf(value, (size_t)value_size, "DEFAULT");
		/* (why it can't be on here: RAY TRACING: NO RAY TRACING ON THIS GPU) */
		if (settings_row_note(line->row))
			*help = settings_row_note(line->row);
		break;
	}
	}
}

/* text that fits width at size: made smaller, never cut */
static float fitted_size(
	int font,
	float size,
	float width,
	char const *text)
{
	float drawn = ui_overlay_text_width(font, size, text);

	return drawn > width && drawn > 0.0f ? size * width / drawn : size;
}

/* a settings row's widgets (the screen's row_widget): the row (its picture),
its label and its spinner, and their offsets in it */
struct row_looks
{
	struct menu_widget_look row, label, spinner;
	short label_x, label_y, spinner_x, spinner_y;
};

static boolean row_looks_get(
	char const *row_widget,
	struct row_looks *looks)
{
	char const *label, *spinner;

	return row_widget && pc_menu_widget_look(row_widget, &looks->row) &&
		pc_menu_widget_child(row_widget, 0, &label, &looks->label_x, &looks->label_y) &&
		pc_menu_widget_look(label, &looks->label) &&
		pc_menu_widget_child(row_widget, 1, &spinner, &looks->spinner_x, &looks->spinner_y) &&
		pc_menu_widget_look(spinner, &looks->spinner);
}

void menu_screens_focus_plasma(
	float x0,
	float y0,
	float x1,
	float y1)
{
	float height = y1 - y0 - 4.0f;

	/* (ui_widget.c's nifty plasma: its maps added at a twentieth, inside the
	frame's line, out to its corners) */
	ui_overlay_menu_plasma(x0 + 2.0f, y0 + 2.0f, x1 - x0 - 4.0f, height, FOCUS_PLASMA_RADIUS, MENU_PLASMA,
		(unsigned int)system_milliseconds());
}

void menu_screens_tab_plasma(
	float x0,
	float y0,
	float x1,
	float y1)
{
	float const radii[4] = { FOCUS_PLASMA_RADIUS, 0.0f, FOCUS_PLASMA_RADIUS, 0.0f };

	/* (the row's plasma to x1, where the panel's starts, square there: the
	two one) */
	ui_overlay_menu_plasma_corners(x0 + 2.0f, y0 + 2.0f, x1 - x0 - 2.0f, y1 - y0 - 4.0f, radii, MENU_PLASMA,
		(unsigned int)system_milliseconds());
}

void menu_screens_panel_plasma(
	float x,
	float y,
	float width,
	float height)
{
	/* (as a list draws its description's picture, the panel: the same
	plasma as its chosen row's) */
	ui_overlay_menu_plasma(x, y, width, height, PANEL_PLASMA_RADIUS, MENU_PLASMA, (unsigned int)system_milliseconds());
}

void menu_screens_joined_panel_plasma(
	float x,
	float y,
	float width,
	float height,
	boolean top_left,
	boolean bottom_left)
{
	float const radii[4] =
	{
		top_left ? 0.0f : PANEL_PLASMA_RADIUS,
		PANEL_PLASMA_RADIUS,
		bottom_left ? 0.0f : PANEL_PLASMA_RADIUS,
		PANEL_PLASMA_RADIUS
	};

	/* (a corner a chosen row joins square, as the row's frame is there) */
	ui_overlay_menu_plasma_corners(x, y, width, height, radii, MENU_PLASMA, (unsigned int)system_milliseconds());
}

/* (guide_layout.h's measure: a menu font's text, the font its context) */
static float value_width(
	void *context,
	float size,
	char const *text)
{
	(void)size;
	return menu_text_width((char const *)context, text);
}

/* a row's value that doesn't fit width in font: in out the part that does,
from its start, and while the row is lit moving along it (a marquee,
from the start again each time the row is chosen or the value changes).
FALSE when it fits, as it is */
static boolean value_fitted(
	char const *font,
	float width,
	boolean lit,
	char const *value,
	char *out,
	int out_size)
{
	static char marquee_value[GUIDE_LAYOUT_LINE_SIZE];
	static unsigned long marquee_since, marquee_seen;
	unsigned long now = system_milliseconds();
	float drawn = menu_text_width(font, value);

	if (drawn <= width || drawn <= 0.0f || width <= 0.0f)
		return FALSE;
	if (!lit)
	{
		guide_layout_marquee(value, width, 0.0f, value_width, (void *)font, 0, out, out_size);
		return TRUE;
	}
	if (strcmp(marquee_value, value) || now - marquee_seen > 200)
	{
		snprintf(marquee_value, sizeof(marquee_value), "%s", value);
		marquee_since = now;
	}
	marquee_seen = now;
	guide_layout_marquee(value, width, 0.0f, value_width, (void *)font, now - marquee_since, out, out_size);
	return TRUE;
}

void menu_screens_row(
	char const *row_widget,
	float x,
	float y,
	boolean lit,
	char const *label,
	unsigned int label_color,
	char const *value,
	unsigned int value_color,
	boolean arrows)
{
	struct row_looks looks;

	if (!row_looks_get(row_widget, &looks))
		return;
	/* (the row chosen: the picture's lit frame, and the list's plasma over
	it) */
	menu_widget_picture(&looks.row, lit ? 1 : 0, x, y, 0xFFFFFFFF);
	if (lit)
		menu_screens_focus_plasma(x + looks.row.x0, y + looks.row.y0, x + looks.row.x1, y + looks.row.y1);
	menu_widget_text(&looks.label, x + looks.label_x, y + looks.label_y, label_color, label);
	if (value && value[0])
	{
		float spinner_x = x + looks.spinner_x, spinner_y = y + looks.spinner_y;
		char shown[GUIDE_LAYOUT_LINE_SIZE];
		short justification = looks.spinner.justification;
		struct menu_widget_look spinner = looks.spinner;
		float spread = 0.0f;

		/* (a value wider than the room between the arrows, as SINGLE SCREEN:
		the arrows moved out to clear it, as far as the row has room) */
		if (arrows && spinner.header[2] > spinner.header[0] && spinner.footer[2] > spinner.footer[0])
		{
			float room = (float)(spinner.footer[0] - spinner.header[2]) - SPINNER_ARROW_GAP * 2.0f;
			float drawn = menu_text_width(spinner.font, value);

			if (drawn > room)
			{
				spread = MIN((drawn - room) * 0.5f, SPINNER_SPREAD_MOST);
				spinner.x0 -= (short)spread;
				spinner.x1 += (short)spread;
				spinner.header[0] -= (short)spread;
				spinner.header[2] -= (short)spread;
				spinner.footer[0] += (short)spread;
				spinner.footer[2] += (short)spread;
			}
		}
		/* (a value wider than the spinner, as an output device's name: the
		part that fits, from its start, read left to right while its row is
		chosen, as the pages of widgets scroll it - ui_widget.c) */
		if (value_fitted(spinner.font, (float)(spinner.x1 - spinner.x0), lit, value, shown, sizeof(shown)))
		{
			value = shown;
			justification = 0;
		}
		/* (a spinner's text in its bounds, without the text box's offsets;
		white, as the spinner is its row's focus: ui_widget.c) */
		menu_text(spinner.font, spinner.x0 + spinner_x, spinner.y0 + spinner_y, spinner.x1 + spinner_x,
			spinner.y1 + spinner_y, justification, FALSE, value_color ? value_color : spinner.focus_color, value);
		if (arrows)
			menu_widget_arrows(&spinner, spinner_x, spinner_y, 0, 0, 0xFFFFFFFF);
	}
}

static void render_row(
	struct line const *line,
	float y,
	boolean lit)
{
	char label[96], value[96], text[104];
	boolean arrows, usable;
	char const *help;

	line_shown(line, label, sizeof(label), value, sizeof(value), &arrows, &usable, &help);
	/* (a setting's label ends in a colon, as the pages of widgets had it) */
	snprintf(text, sizeof(text), "%s%s", label, line->kind == _line_link ? "" : ":");
	menu_screens_row(screen_now()->row_widget, ROWS_X, y, lit, text, usable ? 0 : COLOR_LABEL_OFF, value,
		usable ? 0 : COLOR_VALUE_OFF, arrows && usable);
}

static void row_target(
	short index,
	float y)
{
	struct screen const *screen = screen_now();
	struct row_looks looks;
	float middle;

	if (!row_looks_get(screen->row_widget, &looks))
		return;
	/* (each row's own band, as high as the rows are apart and centered on
	its picture: the pictures are taller than that on VIDEO SETUP, 28 high
	24 apart, and where two overlapped the pointer flipped between them;
	rows further apart than they are high leave no gap between them) */
	middle = y + (looks.row.y0 + looks.row.y1) * 0.5f;
	add_target(ROWS_X + looks.row.x0, middle - screen->spacing * 0.5f, ROWS_X + looks.row.x1,
		middle + screen->spacing * 0.5f, index, NONE);
}

/* the rows' bottom on the page drawn now, the highest a help line that
wraps may start (0: the help widget's own top) */
static float help_rows_bottom;

/* the help line of the row chosen, in the page's help widget (wrapped at
its right where it is longer), a note in color (0: the widget's) */
static void render_help(
	char const *help,
	unsigned int color)
{
	menu_screens_help_widget(screen_now()->help_widget, help, color);
	help_rows_bottom = 0.0f;
}

/* a prompt as the pages of widgets had it: the button, then "=WORD"; its
width */
static float prompt(
	int glyph,
	short button,
	char const *word,
	float x)
{
	float width;
	char text[48];

	width = ui_overlay_button(glyph, UI_PROMPT_BUTTON_SIZE * 0.9f, x, PROMPT_Y + 2.0f, 0xFFFFFFFF) + 2.0f;
	snprintf(text, sizeof(text), "=%s", word);
	width += ui_overlay_text_glow(UI_FONT_MENU, PROMPT_TEXT, x + width, PROMPT_Y - 1.0f, UI_ALIGN_LEFT, COLOR_LABEL,
		COLOR_LABEL_GLOW, text);
	add_target(x - 2.0f, PROMPT_Y - 4.0f, x + width + 2.0f, PROMPT_Y + 20.0f, NONE, button);
	return width;
}

/* the button a prompt's picture stands for (its widget's name) */
static int prompt_button(
	char const *name)
{
	static struct { char const *name; int button; } const buttons[] =
	{
		{ "a", UI_BUTTON_A }, { "b", UI_BUTTON_B }, { "x", UI_BUTTON_X }, { "y", UI_BUTTON_Y },
		{ "white", UI_BUTTON_LEFT_SHOULDER }, { "black", UI_BUTTON_RIGHT_SHOULDER },
	};
	short index;

	for (index = 0; index < (short)NUMBEROF(buttons); index++)
	{
		if (!_stricmp(name + sizeof(PROMPTS) - 1, buttons[index].name))
			return buttons[index].button;
	}
	return UI_BUTTON_A;
}

/* ---------- public code */

/* the tag's name of the screen of widgets the screen up stands for */
static char const *screen_tag(
	void)
{
	return menu_screens.class ? menu_screens.class->tag_name : screen_now()->tag_name;
}

/* whether a widget is one of the prompts' (their pictures are key caps,
their words drawn by menu_screens_prompts) */
static boolean prompt_widget(
	char const *name)
{
	return name && !_strnicmp(name, PROMPTS, sizeof(PROMPTS) - 1);
}

boolean menu_screens_widget_frame(
	char const *tag_name)
{
	struct menu_widget_look look;
	short child;

	if (!tag_name || !pc_menu_widget_look(tag_name, &look) || !look.bitmap)
		return FALSE;
	/* the screen's own picture (the gradient, the band and the bar in it),
	and its pictures alone (the title's): not its lists, nor its prompts */
	menu_widget_picture(&look, 0, 0.0f, 0.0f, 0xFFFFFFFF);
	for (child = 0; child < look.child_count; child++)
	{
		struct menu_widget_look child_look;
		char const *name;
		short x, y;

		if (pc_menu_widget_child(tag_name, child, &name, &x, &y) && menu_screens.header_hidden &&
			strstr(name, "header_"))
		{
			menu_screens.header_left_out = TRUE;
			continue;
		}
		if (pc_menu_widget_child(tag_name, child, &name, &x, &y) && !prompt_widget(name) &&
			pc_menu_widget_look(name, &child_look) && child_look.bitmap && !child_look.font && !child_look.child_count)
		{
			menu_widget_picture(&child_look, 0, x, y, 0xFFFFFFFF);
		}
	}
	return TRUE;
}

boolean menu_screens_prompts(
	char const *tag_name,
	char const *const *words,
	short count,
	float places[][4])
{
	enum { MAXIMUM_PIECES = 24 };
	struct
	{
		struct menu_widget_look look;
		char const *name;
		float x, y;
		/* a button's: how far its key cap reaches left of it; a word's:
		which of words it is (NONE: not shown) */
		float overflow;
		short word;
		boolean button;
	} pieces[MAXIMUM_PIECES];
	struct menu_widget_look screen;
	short piece_count = 0, child, piece, other;

	if (!tag_name || !pc_menu_widget_look(tag_name, &screen))
		return FALSE;
	for (child = 0; child < screen.child_count && piece_count < MAXIMUM_PIECES; child++)
	{
		char const *name;
		short x, y, word;

		if (!pc_menu_widget_child(tag_name, child, &name, &x, &y) || !prompt_widget(name) ||
			!pc_menu_widget_look(name, &pieces[piece_count].look))
		{
			continue;
		}
		pieces[piece_count].name = name;
		pieces[piece_count].x = x;
		pieces[piece_count].y = y;
		pieces[piece_count].overflow = 0.0f;
		pieces[piece_count].word = NONE;
		pieces[piece_count].button = pieces[piece_count].look.font == NULL;
		/* (a word names a piece of its own: a button alone, "white", too) */
		for (word = 0; word < count; word++)
		{
			if (words[word] && !_stricmp(name + sizeof(PROMPTS) - 1, words[word]))
				pieces[piece_count].word = word;
		}
		piece_count++;
	}
	if (!piece_count)
		return FALSE;
	/* a button is shown with the piece shown at its right (a word, or a
	button shown: white before black's =PAGE), on its line */
	for (child = 0; child < piece_count; child++)
	{
		for (piece = piece_count - 1; piece >= 0; piece--)
		{
			if (!pieces[piece].button || pieces[piece].word != NONE)
				continue;
			for (other = 0; other < piece_count; other++)
			{
				if (pieces[other].word != NONE && pieces[other].y == pieces[piece].y &&
					pieces[other].x >= pieces[piece].x + pieces[piece].look.x1 - 2.0f &&
					pieces[other].x <= pieces[piece].x + pieces[piece].look.x1 + 6.0f)
				{
					pieces[piece].word = pieces[other].word;
				}
			}
		}
	}
	for (piece = 0; piece < piece_count; piece++)
	{
		if (pieces[piece].button && pieces[piece].word != NONE)
		{
			/* (pc_menu_button_key_cap_left: a cap wider than its picture's
			place reaches left of it) */
			float left = floorf(pieces[piece].x + pieces[piece].look.x1 -
				ui_overlay_button_width(prompt_button(pieces[piece].name), UI_PROMPT_BUTTON_SIZE));

			pieces[piece].overflow = MAX(0.0f, pieces[piece].x + pieces[piece].look.x0 - left);
		}
	}
	for (child = 0; child < count; child++)
	{
		if (places)
		{
			places[child][0] = places[child][1] = 32767.0f;
			places[child][2] = places[child][3] = -32767.0f;
		}
	}
	for (piece = 0; piece < piece_count; piece++)
	{
		float shift = 0.0f, x0 = pieces[piece].x + pieces[piece].look.x0;

		if (pieces[piece].word == NONE)
			continue;
		/* (ui_widget_port_key_cap_shift: the pieces of a line left of a key
		cap that reaches left of its place move left as far) */
		for (other = 0; other < piece_count; other++)
		{
			if (other != piece && pieces[other].button && pieces[other].word != NONE &&
				pieces[other].x + pieces[other].look.x0 > x0 + 1.0f && pieces[other].y == pieces[piece].y)
			{
				shift += pieces[other].overflow;
			}
		}
		if (pieces[piece].button)
			menu_widget_picture(&pieces[piece].look, 0, pieces[piece].x - shift, pieces[piece].y, 0xFFFFFFFF);
		else
			menu_widget_text(&pieces[piece].look, pieces[piece].x - shift, pieces[piece].y, 0, NULL);
		if (places)
		{
			float *place = places[pieces[piece].word];
			float left = pieces[piece].x - shift + pieces[piece].look.x0 - (pieces[piece].button ? pieces[piece].overflow : 0.0f);
			float right = pieces[piece].button ? pieces[piece].x - shift + pieces[piece].look.x1 :
				pieces[piece].x - shift + pieces[piece].look.x0 + pieces[piece].look.text_x +
				menu_text_width(pieces[piece].look.font, pieces[piece].look.text);

			place[0] = MIN(place[0], left);
			place[1] = MIN(place[1], pieces[piece].y + pieces[piece].look.y0);
			place[2] = MAX(place[2], right);
			place[3] = MAX(place[3], pieces[piece].y + pieces[piece].look.y1);
		}
	}
	return TRUE;
}

void menu_screens_page_frame(
	char const *title)
{
	if (menu_screens_widget_frame(screen_tag()))
		return;
	if (title)
		ui_overlay_text_glow(UI_FONT_TITLE, TITLE_SIZE, TITLE_X, TITLE_Y, UI_ALIGN_LEFT, COLOR_TITLE, COLOR_TITLE_GLOW, title);
	ui_overlay_rect(-400.0f, BAND_TOP, 1440.0f, BAR_TOP - BAND_TOP, 0.0f, COLOR_BAND_SHADE);
	ui_overlay_band(-400.0f, 1040.0f, BAND_TOP, BAR_TOP - 1.0f);
	ui_overlay_prompt_bar(-400.0f, 1040.0f, BAR_TOP, BAR_BOTTOM);
}

void menu_screens_page_title(
	char const *title)
{
	if (title)
		ui_overlay_text_glow(UI_FONT_TITLE, TITLE_SIZE, TITLE_X, TITLE_Y, UI_ALIGN_LEFT, COLOR_TITLE, COLOR_TITLE_GLOW, title);
}

float menu_screens_fitted_size(
	int font,
	float size,
	float width,
	char const *text)
{
	return fitted_size(font, size, width, text);
}

/* (a help that wraps past the bar, the footer of prompts: its last line
moved up to end above the bar, no higher than the rows' bottom; still too
tall there, in the small font) */
void menu_screens_help_widget(
	char const *widget,
	char const *help,
	unsigned int color)
{
	struct menu_widget_look look;
	char const *font;
	float x0, top, highest, width;
	int pass;

	if (!help || !*help || !pc_menu_widget_look(widget, &look))
		return;
	font = look.font;
	x0 = look.x0 + look.text_x;
	top = look.y0 + look.text_y;
	width = look.x1 - x0;
	highest = help_rows_bottom > 0.0f && help_rows_bottom < top ? help_rows_bottom + 2.0f : top;
	for (pass = 0; pass < 2; pass++)
	{
		float height = menu_text_line_count(font, width, help) * menu_text_line_height(font);

		if (top + height <= HELP_BOTTOM)
			break;
		if (HELP_BOTTOM - height >= highest)
		{
			top = HELP_BOTTOM - height;
			break;
		}
		if (pass || !font || !strcmp(font, "ui\\small_ui"))
		{
			top = highest;
			break;
		}
		font = "ui\\small_ui";
	}
	menu_text(font, x0, top, look.x1, MAX(top, HELP_BOTTOM), look.justification, TRUE,
		color ? color : look.text_color, help);
}

boolean menu_screens_open_in_place_of(
	char const *tag_name)
{
	short screen;

	if (!tag_name || strcmp(config_string("display.menus_engine"), "overlay") || !pc_menus_chupathingy() ||
		!ui_overlay_available())
	{
		return FALSE;
	}
	for (screen = 0; screen < NUMBER_OF_SCREENS; screen++)
	{
		if (!_stricmp(tag_name, screens[screen].tag_name))
		{
			open_screen(screen);
			return TRUE;
		}
	}
	for (screen = 0; screen < (short)NUMBEROF(menu_screen_classes); screen++)
	{
		if (!_stricmp(tag_name, menu_screen_classes[screen]->tag_name))
		{
			open_class(menu_screen_classes[screen]);
			return TRUE;
		}
	}
	return FALSE;
}

void menu_screens_close(
	void)
{
	close_screen();
}

boolean menu_screens_open_class(
	struct menu_screen_class const *class)
{
	if (!class || !ui_overlay_available())
		return FALSE;
	open_class(class);
	return TRUE;
}

boolean menu_screens_open_widget(
	char const *name)
{
	struct menu_screen_class const *class = menu_screens.class;
	long under = ui_widget_port_active_screen_tag();

	if (!menu_screens.active || !class)
		return FALSE;
	/* (the screen of widgets takes the input and is drawn while it is up) */
	menu_screens.active = FALSE;
	menu_screens.class = NULL;
	if (!ui_widget_port_open_screen(name))
	{
		menu_screens.active = TRUE;
		menu_screens.class = class;
		return FALSE;
	}
	menu_screens.suspended = class;
	menu_screens.under_tag = under;
	return TRUE;
}

unsigned long menu_screens_open_time(
	void)
{
	return system_milliseconds() - menu_screens.opened_time;
}

short menu_screens_controller(
	void)
{
	return menu_screens.controller;
}

boolean menu_screens_waiting(
	void)
{
	return menu_screens.suspended != NULL;
}

boolean menu_screens_over_menus(
	void)
{
	return menu_screens.active && menu_screens.class && menu_screens.class->over_menus;
}

boolean menu_screens_widgets_shown(
	void)
{
	return menu_screens.active &&
		(menu_screens.class == &menu_game_setup_screen || menu_screens.class == &menu_map_select_screen);
}

boolean menu_screens_active(
	void)
{
	return menu_screens.active;
}

boolean menu_screens_class_up(
	struct menu_screen_class const *class)
{
	return menu_screens.active && class && menu_screens.class == class;
}

boolean menu_screens_main_menu_up(
	void)
{
	return menu_screens.active && menu_screens.class == &menu_main_screen;
}

/* each frame (ui_widget.c's process_ui_widgets), before the menus: the
screen debug.menu_open names ("settings/video", with "#view=<page>" a
nested page open), to look at it */
void menu_screens_update(
	boolean menu_open)
{
	char const *open = config_string("debug.menu_open");
	short screen;

	/* (a screen of the table back once the screen of widgets it opened is
	gone and the one under both is up; gone with it, if that one is too) */
	if (menu_screens.suspended && !menu_screens.active)
	{
		long up = ui_widget_port_active_screen_tag();

		if (up == menu_screens.under_tag)
		{
			menu_screens.active = TRUE;
			menu_screens.class = menu_screens.suspended;
			menu_screens.suspended = NULL;
			menu_screens.opened_time = system_milliseconds();
			event_manager_flush();
			if (menu_screens.class->resume)
				menu_screens.class->resume();
		}
		else if (!ui_widget_port_screen_shown_or_behind(menu_screens.under_tag))
			menu_screens.suspended = NULL;
	}
	/* (FIND GAME's link, once the menus are up: menu_find_game.c) */
	menu_find_game_link_update(menu_open);
#ifdef HALO_HALO2
	/* (Halo 2's and Halo 3's own front ends over this engine's main menu -
	Halo 3's basic one back from a game - take its place: the overlay's main
	menu, opened a frame before they were up, closed) */
	{
		extern int halo2_mode_shell_hidden(void);

		if (menu_screens.active && menu_screens.class == &menu_main_screen && halo2_mode_shell_hidden())
		{
			platform_log("menus: the main menu on the overlay closed: the game's own front end is up");
			close_screen();
		}
	}
#endif
	/* (the main menu, and GAME SETUP and the game type editor, on the
	overlay whenever their screen of widgets is the screen up and nothing
	else of the overlay's is: menu_main.c, menu_game_setup.c) */
	/* (GAME SETUP's in the Xbox's menus too, which have it: menu_tags.c) */
	if (!menu_screens.active && !menu_screens.suspended && menu_open &&
		!strcmp(config_string("display.menus_engine"), "overlay") && ui_overlay_available() &&
		!virtual_keyboard_active())
	{
		if (pc_menus_chupathingy() && menu_main_should_open())
			open_class(&menu_main_screen);
		else if (menu_game_setup_should_open())
			open_class(&menu_game_setup_screen);
		else if (menu_map_select_should_open())
			open_class(&menu_map_select_screen);
	}
	if (menu_screens.debug_opened || !menu_open)
		return;
	/* (a screen of the table by its name, "#" and what it shows after it:
	"settings/controls#view=buttons") */
	for (screen = 0; screen < (short)NUMBEROF(menu_screen_classes); screen++)
	{
		size_t length = strlen(menu_screen_classes[screen]->debug_name);

		if (!strncmp(open, menu_screen_classes[screen]->debug_name, length) && (!open[length] || open[length] == '#'))
		{
			menu_screens.debug_opened = TRUE;
			open_class(menu_screen_classes[screen]);
			return;
		}
	}
	if (strncmp(open, "settings/", 9))
		return;
	menu_screens.debug_opened = TRUE;
	for (screen = 0; screen < NUMBER_OF_SCREENS; screen++)
	{
		size_t length = strlen(screens[screen].debug_name);

		if (!strncmp(open, screens[screen].debug_name, length) && (!open[length] || open[length] == '#'))
		{
			char const *view = strstr(open, "#view=");

			open_screen(screen);
			if (view && page_named(view + 6) != NONE)
				menu_screens.page = page_named(view + 6);
			return;
		}
	}
}

void menu_screens_process(
	void)
{
	struct event_record event;

	if (!menu_screens.class)
		stage_site_values();
	/* (a screen of the table taking the input itself this frame: a key or
	button asked for) */
	if (menu_screens.class && menu_screens.class->process && menu_screens.class->process())
	{
		event_manager_flush();
		return;
	}
	while (menu_screens.active && get_next_event(&event, NONE))
	{
		if (event.type == SCREENS_EVENT_BUTTON)
		{
			short button = event.data.button.index;

			if (event.controller_index >= 0 && event.controller_index < 4)
				menu_screens.controller = event.controller_index;

			if (button >= _gamepad_binary_button_dpad_up && button <= _gamepad_binary_button_dpad_right)
				held_press(button);
			else if (event.data.button.value == 1 && menu_screens.class)
				menu_screens.class->press(button);
			else if (event.data.button.value == 1)
				press(button);
		}
		else if (event.type == SCREENS_EVENT_LEFT_STICK)
		{
			if (event.data.stick.y == SHORT_MAX)
				held_press(_gamepad_binary_button_dpad_up);
			else if (event.data.stick.y == SHORT_MIN)
				held_press(_gamepad_binary_button_dpad_down);
			else if (event.data.stick.x == SHORT_MIN)
				held_press(_gamepad_binary_button_dpad_left);
			else if (event.data.stick.x == SHORT_MAX)
				held_press(_gamepad_binary_button_dpad_right);
		}
	}
	/* (the menu behind takes nothing while the screen is up) */
	event_manager_flush();
}

void menu_screens_pointer(
	struct halo_ui_pointer const *pointer)
{
	short index;

	if (!menu_screens.active)
		return;
	if (menu_screens.class)
	{
		menu_screens.class->pointer(pointer);
		return;
	}
	if (pointer->right_clicks)
	{
		press(_gamepad_analog_button_b);
		return;
	}
	if (pointer->wheel_steps)
		press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	/* (the pointer moved over a row: that row chosen, as the widgets' hover) */
	if (pointer->moved && !pointer->touch &&
		(pointer->x != menu_screens.pointer_x || pointer->y != menu_screens.pointer_y))
	{
		menu_screens.pointer_x = pointer->x;
		menu_screens.pointer_y = pointer->y;
		for (index = 0; index < menu_screens.target_count; index++)
		{
			struct target const *target = &menu_screens.targets[index];

			if (target->row == NONE || pointer->x < target->x0 || pointer->x >= target->x1 || pointer->y < target->y0 ||
				pointer->y >= target->y1)
			{
				continue;
			}
			/* (the row under the pointer, the one chosen already or not) */
			if (menu_screens.row[menu_screens.page] != target->row)
			{
				menu_screens.row[menu_screens.page] = target->row;
				ui_play_audio_feedback_sound(SOUND_CURSOR);
			}
			break;
		}
	}
	if (!pointer->left_clicks)
		return;
	for (index = 0; index < menu_screens.target_count; index++)
	{
		struct target const *target = &menu_screens.targets[index];
		struct line line;

		if (pointer->click_x < target->x0 || pointer->click_x >= target->x1 || pointer->click_y < target->y0 ||
			pointer->click_y >= target->y1)
		{
			continue;
		}
		if (target->button != NONE)
		{
			press(target->button);
			return;
		}
		/* (a tap or a click on a row: it is chosen; then a row that opens a
		page opens it, and a value steps, left of its middle back) */
		menu_screens.row[menu_screens.page] = target->row;
		if (!line_now(&line))
			return;
		if (line.kind == _line_link || line.kind == _line_update)
			page_accept();
		else if (pointer->click_x >= VALUE_X - VALUE_HALF - 12.0f)
			step(pointer->click_x < VALUE_X ? -1 : 1);
		return;
	}
}

/* each frame (ui_widget.c's render_ui_widgets, the first player's) */
void menu_screens_render(
	void)
{
	struct screen const *screen;
	struct line lines[MAXIMUM_LINES];
	short count, index, shown, chosen, *first;
	float x, bottom;
	char label[96], value[96];
	boolean arrows, usable;
	char const *help = NULL;

	if (!menu_screens.active || !ui_overlay_available())
		return;
	/* (another screen or page than the last drawn: the overlay's art
	atlas emptied for it first, so that its pictures all fit in its first
	frame rather than one being left out for a frame, #2931) */
	{
		static struct menu_screen_class const *last_class;
		static short last_screen = NONE, last_page = NONE;

		if (menu_screens.class != last_class ||
			(!menu_screens.class && (menu_screens.screen != last_screen || menu_screens.page != last_page)))
		{
			ui_overlay_art_fresh_screen();
		}
		last_class = menu_screens.class;
		last_screen = menu_screens.screen;
		last_page = menu_screens.page;
	}
	/* (the plasma drawn from ui.map's own map, as the pages of widgets draw
	theirs, not only once the Guide has opened) */
	guide_plasma_look();
	if (menu_screens.class)
	{
		ui_style_clock((unsigned int)system_milliseconds());
		menu_screens.class->render();
		return;
	}
	screen = screen_now();
	menu_screens.target_count = 0;
	ui_style_clock((unsigned int)system_milliseconds());
	/* (a nested page, UPDATES or VIEW: its own title, its row's label, in
	place of the screen's) */
	if (menu_screens.page > 0 && screen->pages[menu_screens.page].label)
	{
		char const *title = screen->pages[menu_screens.page].label;

		menu_screens.header_hidden = TRUE;
		menu_screens.header_left_out = FALSE;
		menu_screens_page_frame(title);
		menu_screens.header_hidden = FALSE;
		if (menu_screens.header_left_out)
		{
			ui_overlay_text_glow(UI_FONT_TITLE, TITLE_SIZE, TITLE_X, TITLE_Y, UI_ALIGN_LEFT, COLOR_TITLE, COLOR_TITLE_GLOW,
				title);
		}
	}
	else
		menu_screens_page_frame(screen->title);

	count = page_lines(menu_screens.page, lines);
	chosen = menu_screens.row[menu_screens.page];
	if (chosen >= count)
		chosen = menu_screens.row[menu_screens.page] = (short)(count ? count - 1 : 0);
	/* (more rows than fit above the help: the window moves with the choice) */
	bottom = screen->help_top - 4.0f;
	shown = (short)((bottom - screen->rows_top + (screen->spacing - screen->row_height)) / screen->spacing);
	first = &menu_screens.first[menu_screens.page];
	if (chosen < *first)
		*first = chosen;
	else if (chosen >= *first + shown)
		*first = (short)(chosen - shown + 1);
	*first = (short)MAX(0, MIN(*first, MAX(0, count - shown)));
	/* (the row chosen drawn after the others, its frame on top: the rows
	are placed closer than their pictures are high, 24 apart and 28 high on
	VIDEO SETUP, and the next row covered its bottom edge; the pointer's
	targets stay in the rows' order) */
	for (index = *first; index < count && index < *first + shown; index++)
	{
		float y = screen->rows_top + (index - *first) * screen->spacing;

		row_target(index, y);
		if (index != chosen)
			render_row(&lines[index], y, FALSE);
	}
	if (chosen >= *first && chosen < count && chosen < *first + shown)
		render_row(&lines[chosen], screen->rows_top + (chosen - *first) * screen->spacing, TRUE);
	/* (a list of more rows than fit scrolls, with no bar: as the pages of
	widgets show it, menu_functions.c's scrolling_views) */
	if (chosen < count)
	{
		/* (the last row drawn's bottom, its picture a little taller than
		row_height) */
		help_rows_bottom = screen->rows_top + (MIN(count, *first + shown) - *first - 1) * screen->spacing +
			screen->row_height + 3.0f;
		line_shown(&lines[chosen], label, sizeof(label), value, sizeof(value), &arrows, &usable, &help);
		render_help(help, lines[chosen].kind == _line_setting && settings_row_note(lines[chosen].row) ? COLOR_NOTE : 0);
	}

	/* the prompts, where the pages of widgets had theirs */
	{
		char const *words[3] = { "defaults", menu_screens.page ? "back" : "cancel", "accept" };
		short const buttons[3] = { _gamepad_analog_button_y, _gamepad_analog_button_b, _gamepad_analog_button_x };
		float places[3][4];
		short word;

		if (menu_screens_prompts(screen->tag_name, words, 3, places))
		{
			for (word = 0; word < 3; word++)
			{
				if (places[word][2] > places[word][0])
					add_target(places[word][0] - 2.0f, places[word][1], places[word][2] + 2.0f, places[word][3], NONE,
						buttons[word]);
			}
		}
		else
		{
			prompt(UI_BUTTON_Y, _gamepad_analog_button_y, "DEFAULTS", 20.0f);
			x = 330.0f;
			x += prompt(UI_BUTTON_B, _gamepad_analog_button_b, menu_screens.page ? "BACK" : "CANCEL", x) + 22.0f;
			prompt(UI_BUTTON_A, _gamepad_analog_button_x, "ACCEPT", MAX(x, 473.0f));
		}
	}
}

#endif
