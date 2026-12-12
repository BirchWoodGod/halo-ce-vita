/*
MENU_FUNCTIONS.C

The event handler functions the menus written in XML can run besides the
game's (menu_tags.c names them; ui_widget_event_handler_function_invoke
calls them from PC_MENU_FUNCTION_BASE on):

- "port quit game" (and the PC version's "main menu quit game") quits, as
  closing the window does;
- the PC version's "profile set edit begin" begins editing the first player
  profile, as its settings screens need, making one (New001) if there is
  none;
- "gamespy screen init" hides the server browser's error and filter panels,
  and the title of the mode "mp type set mode" did not choose (Internet or
  LAN);
- Join Game's SERVER BROWSER mode: internet play's public games, sorted by
  the column titles ("gamespy select header"), the chosen game's players
  and rules (or a message) in the lines below the rows;
- the lobby's players, in their teams' colours (a text box's own colour:
  pc_menu_text_color, which ui_widget.c asks);
- its buttons' events: "mouse emit back event" and "mouse emit x event" push
  B and X (as the mouse does), "emit custom activation event" (an OK
  button) runs the screen's custom activation handler, "single prev cl item
  activated" (an item chosen) its list's, and its back handlers go back;
- "port setting load", on a spinner's created event, shows the value its
  setting has (or the nearest of its values): config.toml's, or for
  "profile.<field>" the controller's in the profile being edited;
- "port setting save", on its deleted event, writes the value shown back,
  if the player changed it;
- the settings screens' (tools/port_settings.py): "port settings save"
  (OK) writes those changed and applies the window's (the rest follow
  config.toml themselves), "port settings defaults" shows the defaults,
  "port settings help" the help of the row chosen (and Video Setup's
  Resolution or Window Size, for the display mode shown);
- the settings screens' nested lists: "port settings view" (a row that
  opens one), "port settings back" (B: out of it, else back), "port
  settings accept" (the Chupathingy menus' A: opens one, else OK);
- Controls Setup's: every device's controls in one list ("port controls
  update": the rows of the device and page DEVICE and SHOW choose, and the
  help). The keyboard and mouse's controls, two bindings each, a group at
  a time: "controls begin binding" takes the next key or button pressed
  for the binding left and right choose ("controls binding slot"); the
  controller's buttons, by "controller begin binding"; OK ("port controls
  accept") writes the keys and the settings, "port controls defaults"
  shows the device's defaults.

A spinner's values are its strings' (setting= and values= in its <widget>,
menu_tags.c's pc_menu_setting).

The PC version's campaign menus, on player 1's profile (the active one, else
the one last used, else the first) and the game's saved game in it:
- "campaign menu continue" goes on with the saved game;
- New Game's list of levels ("initialize sp level list solo", "solo map
  list update", "solo level set map") has those the profile has reached, and
  marks those it has finished on Normal, Heroic and Legendary, as the
  Xbox's list does; a level with the saved game in it goes on with it, at
  its difficulty. Its first row's chooser shows MULTIPLAYER's maps
  instead, one chosen played alone at once;
- the difficulty menu: "difficulty item select" (a difficulty chosen) and
  "set difficulty" (its OK button: the difficulty shown) start the game;
- Load Game's list ("load game menu init", "load game list update", "load
  game menu activated") has each profile's saved game, and "load game menu
  delete request" and "delete finish" delete one.
The Xbox's functions of those names take the Xbox's widgets (a spinner of
levels, the difficulty list itself), so ours run instead (menu_tags.c).

Co-op (the Xbox's Cooperative Play, Multiplayer's CO-OP CAMPAIGN): "port coop
begin" makes two players, player 1 on its profile; "port coop player 2"
gives player 2 the profile chosen and the controller that chose it; then the
campaign's New Game and difficulty start the game for both.

The rest are the PC version's, which its menus (port/assets/menus/ce)
name and the Xbox's has not: they do nothing yet, and succeed, so that what
their handlers open opens.
*/

#include "cseries.h"
#include "input/input.h"
#include "interface/event_manager.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "interface/virtual_keyboard.h"
#include "main/main.h"
#include "networking/network_game_manager.h"
#include "saved games/player_profile.h"
#include "saved games/saved_game_files.h"
#include "tag_files/tag_groups.h"
#include "text/draw_string.h"
#include "text/text_group.h"
#include "text/unicode.h"

#include "halo_menus.h"
/* (internet play's server browser: the platform layer's) */
#include "../src/p2p.h"
#include "../src/controller_layout.h"
/* (Network Setup's INSTALL UPDATE: the self-updater's) */
#include "../src/update.h"
#ifdef HALO_GUIDE
#include "halo_menu_screens.h"
#endif
#include "networking/network_connection.h"
/* (the game list's filter and the campaign levels: every build) */
#include "../src/browser.h"
#include "../src/launcher.h"
#include "delta.h"
#include "../src/server_badge.h"
#ifdef HALO_GAME_BROWSER
#include "halo_port_limits.h"
#endif
/* (its games on Halo PC maps: server_browser.c) */
#include "halo_map_families.h"
#include "halo_server_browser.h"
#include "halo_join_reasons.h"
#ifdef HALO_GAME_BROWSER
#include "direct_join.h"
#include "../src/direct_address.h"
#endif
/* (the multiplayer maps past the Xbox's: ui_map_list.c) */
#include "halo_ui_map_list.h"
#include "mcc_maps.h"
#ifdef HALO_GAME_BROWSER
/* (game type files: the dedicated server's, gametype_files.c) */
#include "../host/server_config.h"
#include "../host/server_gametype_variant.h"
#include "../src/gametype_folder.h"
#include "gametype_files.h"
#include "halo_port_features.h"
#ifdef HALO_PORT_MODERN_LIGHTING
#include "../src/modern_lighting.h"
#endif
#endif

#include <stdlib.h>
#include <string.h>
#include <xtl.h>
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
#include "halo_profile_screen.h"
#endif
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
#include "duct_tape_logo.h"
#endif

/* a player's name in the lobby: a Delta profile's (profile_names.c) is
longer than a game name */
#define PROFILE_NAME_LENGTH 33

/* the platform layer's (port/linux/src) */
void platform_log(char const *format, ...);
void platform_request_quit(void);
char const *pc_menu_function_name(long function_index);
#ifdef HALO_GAME_BROWSER
/* (delta_peer_game.c's) */
int delta_peer_host_coop(void);
#endif
char const *pc_menu_game_data_input_name(long function_index);
void event_manager_post_button(short controller_index, short button_index);
int config_text(char const *name, char *text, size_t size);
int config_write(char const *name, char const *value);
int config_boolean(char const *name);
int config_default(char const *name, char *text, size_t size);
char const *config_string(char const *name);
/* (display.preset's: port_config.h) */
char const *config_preset_shown(void);
int config_preset_choose(char const *preset);
/* (display.lighting's: port_config.h) */
char const *config_lighting_shown(void);
int config_lighting_choose(char const *level);
/* (FRAME RATE's and V-SYNC's: port_config.h) */
int config_interpolation(void);
char const *config_vsync_shown(void);
int config_vsync_choose(char const *level);
int config_setting_kind(char const *name);
int config_reset(char const *name);
int config_frame_rate_choose(char const *value);
void config_frame_rate_reset(void);
void config_map_downloads_reset(void);
/* (MAP DOWNLOADS's: port_config.h) */
int config_map_downloads_choose(char const *word);
/* (3D AUDIO's: port_config.h) */
char const *config_audio_spatial_word(void);
int config_audio_spatial_choose(char const *word);
void config_audio_spatial_reset(void);
void platform_display_apply(void);
void platform_binding_capture_begin(void);
int platform_binding_capture_poll(int *input);
void halo_input_name(int input, char *name, size_t size);
void halo_input_shown_name(char const *binding, char *shown, size_t size);
int platform_gamepad_count(void);
int platform_gamepad_describe(int index, char *name, size_t size);
short pc_menu_string_index(long definition_index);
#ifdef HALO_64BIT
/* (declared for the 64-bit build, which takes no implicit declarations; the
32-bit build calls them as it did) */
unsigned long system_milliseconds(void);
int config_boolean(char const *name);
#endif

/* the game's (port) */
boolean ui_widget_port_dispatch_event(struct widget_instance *widget, short event_type, short controller_index,
	boolean *deleted);
void ui_widget_port_go_back(struct widget_instance *widget);
/* (ui_widget.c: a text box in the port's words, settings_help) */
void ui_widget_port_text_override_set(struct widget_instance *box, wchar_t const *text);
short ui_widget_port_list_index(struct widget_instance *list_widget);
boolean ui_widget_port_saved_game(char const **map_name, short *level, short *difficulty);
short main_get_solo_level_from_name(char const *name);
boolean player_name_clean(wchar_t *name, long count);
short players_port_local_player_count(void);

boolean pc_menu_event_function_invoke(struct widget_instance *widget, struct event_record *event,
	long function_index, boolean *widget_deleted);
void pc_menu_game_data_function_invoke(struct widget_instance *widget, long function);

/* ---------- constants */

#define MAXIMUM_STRINGS 64
/* the PC version's custom activation event (this engine never sends it) */
#define EVENT_CUSTOM_ACTIVATION 32
#define BUTTON_A 0
#define BUTTON_B 1
#define BUTTON_X 2
#define BUTTON_START 12

enum
{
	_pc_menu_function_quit_game,
	_pc_menu_function_setting_load,
	_pc_menu_function_setting_save,
	NUMBER_OF_PC_MENU_FUNCTIONS
};

/* ---------- structures */

#ifdef HALO_64BIT
/* a widget: the shared definition, laid out for 64-bit pointers */
#include "interface/ui_widget_instance.h"
#else
/* a widget, as ui_widget.c has it */
struct widget_instance
{
	long definition_tag_index;
	char const *name;
	short local_player_index;
	short horizontal_offset;
	short vertical_offset;
	short type;
	boolean visible;
	boolean render_regardless_of_controller_index;
	boolean disabled;
	boolean pause_game_time;
	boolean delete_recursion_lock;
	boolean widget_is_error_dialog;
	boolean close_if_local_player_controller_present;
	byte pad17;
	long creation_time;
	unsigned long milliseconds_to_auto_close;
	unsigned long auto_close_fade_time;
	real alpha_modifier;
	struct widget_instance *previous;
	struct widget_instance *next;
	struct widget_instance *parent;
	struct widget_instance *child;
	struct widget_instance *focused_child;
	union
	{
		struct
		{
			wchar_t *text;
			short string_list_index;
		} text_box;
		struct
		{
			short selected_index;
			short last_list_tab_direction;
			void *list_items;
			word number_of_items;
			struct widget_instance *extended_description;
			wchar_t *item_text;
		} list;
	} parameters;
	struct
	{
		short current_frame_index;
		short first_frame_index;
		short last_frame_index;
		short number_of_sprite_frames;
	} animation;
};

typedef char verify_widget_instance_size[
	sizeof(struct widget_instance) == 0x58 ? 1 : -1];
typedef char verify_widget_instance_child_offset[
	offsetof(struct widget_instance, child) == 0x34 ? 1 : -1];
typedef char verify_widget_instance_parent_offset[
	offsetof(struct widget_instance, parent) == 0x30 ? 1 : -1];
typedef char verify_widget_instance_selected_index_offset[
	offsetof(struct widget_instance, parameters.list.selected_index) == 0x3C ? 1 : -1];
typedef char verify_widget_instance_number_of_items_offset[
	offsetof(struct widget_instance, parameters.list.number_of_items) == 0x44 ? 1 : -1];
typedef char verify_widget_instance_animation_offset[
	offsetof(struct widget_instance, animation) == 0x50 ? 1 : -1];
#endif

/* menu_tags.c's */
struct pc_menu_setting
{
	long definition_index;
	char const *setting;
	long value_count;
	char const *values[MAXIMUM_STRINGS];
	short loaded_index;
};

struct pc_menu_setting *pc_menu_setting_get(long definition_index);

/* ---------- private code */

static boolean campaign_profile(short controller, struct player_profile *profile);

static boolean text_is_number(char const *text, double *number)
{
	char *end;

	*number = strtod(text, &end);
	return *text && !*end;
}

/* whether the widget is one of a spinner's items, which the game makes of
its strings from its own definition, handlers and all (ui_widget.c,
ui_widget_load_children_recursive) */
static boolean spinner_item(struct widget_instance const *widget)
{
	return widget->parent && widget->parent->definition_tag_index == widget->definition_tag_index;
}

/* the value shown for the setting's: the same one, else the nearest number */
static short setting_value_index(struct pc_menu_setting const *setting, char const *current)
{
	double current_number, value_number, distance = 0.0;
	short index, nearest = 0;

	for (index = 0; index < setting->value_count; index++)
	{
		if (!_stricmp(setting->values[index], current))
			return index;
	}
	if (!text_is_number(current, &current_number))
		return 0;
	for (index = 0; index < setting->value_count; index++)
	{
		if (text_is_number(setting->values[index], &value_number))
		{
			double gap = value_number > current_number ? value_number - current_number : current_number - value_number;

			if (index == 0 || gap < distance)
			{
				distance = gap;
				nearest = index;
			}
		}
	}
	return nearest;
}

/* the profile's settings ("profile.<field>"): those of the controller in
the profile being edited */
static struct
{
	char const *name;
	short field;
	/* its default (player_profile.c's new profile's) */
	byte default_value;
} const profile_settings[] =
{
	{ "profile.look_sensitivity", 0, 3 },
	{ "profile.invert_look", 1, FALSE },
	{ "profile.flight_inversion", 2, FALSE },
	{ "profile.autocenter", 3, FALSE },
	{ "profile.button_preset", 4, 0 },
	{ "profile.joystick_preset", 5, 0 },
	{ "profile.vibration", 6, TRUE },
	{ "profile.ingame_help", 7, TRUE },
};

static byte *profile_setting_field(struct player_profile *profile, short field)
{
	struct player_profile_controller_settings *controls = &profile->controller_settings;

	switch (field)
	{
	case 0: return &controls->look_sensitivity;
	case 1: return (byte *)&controls->invert_look;
	case 2: return (byte *)&controls->flight_stick_aircraft_controls;
	case 3: return (byte *)&controls->autocenter;
	case 4: return &controls->button_preset;
	case 5: return &controls->joystick_preset;
	case 6: return (byte *)&controls->vibration_disabled;
	case 7: return (byte *)&controls->ingame_help_disabled;
	}
	return NULL;
}

static boolean profile_setting_boolean(short field)
{
	return field != 0 && field != 4 && field != 5;
}

/* a setting's value as text, or (default_value) its default: config.toml's,
or the profile's */
static boolean setting_text(char const *name, char *text, unsigned int size, boolean default_value)
{
	short index;

#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	/* (Delta Profile's site settings: the profile's own, on the site, while
	known; no defaults, they belong to the profile) */
	if (!strncmp(name, "site.", 5))
		return !default_value && profile_screen_site_setting(name + 5, text, (int)size);
#endif
	if (strncmp(name, "profile.", 8))
	{
		if (!(default_value ? config_default(name, text, size) : config_text(name, text, size)))
			return FALSE;
		/* (Video Setup's PRESET: CUSTOM once a setting it sets is the
		player's own, port_config.c's config_preset_shown) */
		if (!strcmp(name, "display.preset") && !default_value && config_preset_shown())
			snprintf(text, size, "%s", config_preset_shown());
		/* (LIGHTING's the same way: config_lighting_shown) */
		if (!strcmp(name, "display.lighting") && !default_value && config_lighting_shown())
			snprintf(text, size, "%s", config_lighting_shown());
		/* (display.mode empty: display.fullscreen's, as the window has it:
		sdl_platform.c) */
		if (!strcmp(name, "display.mode") && !text[0])
			snprintf(text, size, "%s", default_value || config_boolean("display.fullscreen") ? "borderless" : "windowed");
		/* (display.window_size empty: 640x480 times display.window_scale, as
		older versions set it) */
		if (!strcmp(name, "display.window_size") && !text[0])
		{
			char scale_text[32] = "";
			long scale;

			if (default_value)
				config_default("display.window_scale", scale_text, sizeof(scale_text));
			else
				config_text("display.window_scale", scale_text, sizeof(scale_text));
			scale = atol(scale_text);
			if (scale < 1)
				scale = 1;
			snprintf(text, size, "%ldx%ld", 640 * scale, 480 * scale);
		}
		/* (Audio Setup's 3D AUDIO: what plays, an older file's audio.hrtf
		and audio.reverb while audio.spatial isn't set, port_config.c's
		config_audio_spatial_word. Its HRTF without the reverb, which the row
		hasn't, shows as HEADPHONES, and an older file's AUTO without it as
		AUTO: never written unless picked) */
		if (!strcmp(name, "audio.spatial") && !default_value && config_audio_spatial_word())
		{
			char const *word = config_audio_spatial_word();

			snprintf(text, size, "%s", !strcmp(word, "hrtf") ? "headphones" : !strcmp(word, "custom") ? "auto" : word);
		}
		/* (Video Setup's V-SYNC: ADAPTIVE with tuning.present_mode
		"adaptive", port_config.c's config_vsync_shown) */
		if (!strcmp(name, "display.vsync") && !default_value && config_vsync_shown() &&
			!strcmp(config_vsync_shown(), "adaptive"))
		{
			snprintf(text, size, "adaptive");
		}
		/* (Video Setup's Frame Rate: 30 while an older file's
		display.interpolation is off and display.max_fps isn't set, the
		game's own frames: port_config.c's config_interpolation) */
		if (!strcmp(name, "display.max_fps"))
		{
			if (!default_value && !config_interpolation())
				snprintf(text, size, "30");
#ifdef HALO_CONSOLE_MENU_PLATFORM
			/* (the Xbox 360 and the Wii U: their screens wait for the TV,
			with no limiter, so every other number is AUTO there, #1675) */
			else
				snprintf(text, size, "0");
#endif
		}
		return TRUE;
	}
	for (index = 0; index < NUMBEROF(profile_settings); index++)
	{
		struct player_profile *profile = player_ui_get_edit_player_profile();
		short field = profile_settings[index].field;
		long value;

		if (strcmp(name, profile_settings[index].name))
			continue;
		if (default_value)
			value = profile_settings[index].default_value;
		else if (profile && profile_setting_field(profile, field))
			value = *profile_setting_field(profile, field);
		else
			return FALSE;
		/* (vibration and help are kept as their opposites) */
		if (!default_value && (field == 6 || field == 7))
			value = !value;
		if (profile_setting_boolean(field))
			snprintf(text, size, "%s", value ? "true" : "false");
		else
			snprintf(text, size, "%ld", value);
		return TRUE;
	}
	return FALSE;
}

static boolean setting_write(char const *name, char const *value)
{
	short index;

#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	if (!strncmp(name, "site.", 5))
		return profile_screen_site_setting_write(name + 5, value);
#endif

	/* (Video Setup's FRAME RATE: display.max_fps, and an older file's
	display.interpolation false commented out, as the settings rows do) */
	if (!strcmp(name, "display.max_fps"))
		return config_frame_rate_choose(value);
	/* (Video Setup's V-SYNC: display.vsync, and tuning.present_mode where
	ON needs it back from adaptive, as the settings rows write them) */
	if (!strcmp(name, "display.vsync"))
		return config_vsync_choose(!strcmp(value, "adaptive") ? "adaptive" : strcmp(value, "false") ? "on" : "off");
	/* (Network Setup's MAP DOWNLOADS: for playlists too, an older file's
	network.playlist_downloads commented out, as the settings rows do) */
	if (!strcmp(name, "network.map_downloads"))
		return config_map_downloads_choose(value);
	/* (Audio Setup's 3D AUDIO: audio.spatial, and an older file's audio.hrtf and
	audio.reverb commented out, as the settings rows do) */
	if (!strcmp(name, "audio.spatial"))
		return config_audio_spatial_choose(value);
	/* (Video Setup's PRESET: a preset sets its settings again; CUSTOM keeps
	them as they are) */
	if (!strcmp(name, "display.preset"))
		return !strcmp(value, "custom") || config_preset_choose(value);
	if (!strcmp(name, "display.lighting"))
		return !strcmp(value, "custom") || config_lighting_choose(value);
	if (strncmp(name, "profile.", 8))
		return config_write(name, value);
	for (index = 0; index < NUMBEROF(profile_settings); index++)
	{
		struct player_profile *profile = player_ui_get_edit_player_profile();
		short field = profile_settings[index].field;
		byte *place;
		long number;

		if (strcmp(name, profile_settings[index].name))
			continue;
		if (!profile || !(place = profile_setting_field(profile, field)))
			return FALSE;
		number = profile_setting_boolean(field) ? !strcmp(value, "true") : atol(value);
		if (field == 6 || field == 7)
			number = !number;
		*place = (byte)number;
		return TRUE;
	}
	return FALSE;
}

/* the settings DEFAULTS (Y) puts back to following their defaults, as the
new Video Setup's and Network Setup's DEFAULTS do (settings_row_accept):
V-SYNC's two, FRAME RATE (an older interpolation = false commented out),
MAP DOWNLOADS (an older playlist_downloads commented out) and 3D AUDIO (an
older hrtf and reverb commented out); and whether each was shown at its
default by Y since its page was loaded */
static char const *const defaulted_settings[] = { "display.vsync", "display.max_fps", "network.map_downloads",
	"audio.spatial" };
static boolean settings_defaulted[NUMBEROF(defaulted_settings)];

static short defaulted_slot(char const *name)
{
	short index;

	for (index = 0; index < (short)NUMBEROF(defaulted_settings); index++)
	{
		if (!strcmp(defaulted_settings[index], name))
			return index;
	}
	return NONE;
}

/* the setting put back to following its default: whether it is one of them */
static boolean setting_defaults_reset(char const *name)
{
	switch (defaulted_slot(name))
	{
	case 0:
		config_reset("display.vsync");
		if (config_setting_kind("tuning.present_mode") >= 0)
			config_reset("tuning.present_mode");
		return TRUE;
	case 1:
		config_frame_rate_reset();
		return TRUE;
	case 2:
		config_map_downloads_reset();
		return TRUE;
	case 3:
		config_audio_spatial_reset();
		return TRUE;
	default:
		return FALSE;
	}
}

static boolean setting_load(struct widget_instance *widget)
{
	struct pc_menu_setting *setting = pc_menu_setting_get(widget->definition_tag_index);
	char current[300];

	if (spinner_item(widget))
		return TRUE;
	if (!setting)
		return FALSE;
	/* (V-SYNC's ADAPTIVE, its last, only where the build has
	tuning.present_mode: not the Mac's. The spinner's left and right wrap at
	its count of items) */
	if (!strcmp(setting->setting, "display.vsync") && config_setting_kind("tuning.present_mode") < 0)
		widget->parameters.list.number_of_items = (word)MIN(widget->parameters.list.number_of_items, 2);
	if (defaulted_slot(setting->setting) != NONE)
		settings_defaulted[defaulted_slot(setting->setting)] = FALSE;
	/* (a value not known now, the site's: not shown, so never written) */
	if (!setting_text(setting->setting, current, sizeof(current), FALSE))
	{
		setting->loaded_index = NONE;
		return FALSE;
	}
	setting->loaded_index = setting_value_index(setting, current);
	if (setting->loaded_index < (short)widget->parameters.list.number_of_items)
		widget->parameters.list.selected_index = setting->loaded_index;
	return TRUE;
}

static boolean setting_save(struct widget_instance *widget)
{
	struct pc_menu_setting *setting = pc_menu_setting_get(widget->definition_tag_index);

	if (spinner_item(widget))
		return TRUE;
	if (!setting || setting->loaded_index == NONE || widget->parameters.list.selected_index < 0 ||
		widget->parameters.list.selected_index >= setting->value_count)
		return FALSE;
	if (widget->parameters.list.selected_index == setting->loaded_index)
		return TRUE;
	if (!(strcmp(setting->setting, "display.preset") && strcmp(setting->setting, "display.lighting") &&
		strcmp(setting->setting, "display.vsync") && strcmp(setting->setting, "display.max_fps") &&
		strcmp(setting->setting, "network.map_downloads") ?
		config_write(setting->setting, setting->values[widget->parameters.list.selected_index]) :
		setting_write(setting->setting, setting->values[widget->parameters.list.selected_index])))
	{
		platform_log("menus: could not write %s to config.toml", setting->setting);
		return FALSE;
	}
	platform_log("menus: %s = %s (from the next start)", setting->setting, setting->values[widget->parameters.list.selected_index]);
	setting->loaded_index = widget->parameters.list.selected_index;
	return TRUE;
}

static short controller_of(struct widget_instance const *widget)
{
	return widget->local_player_index >= 0 && widget->local_player_index < 4 ? widget->local_player_index : 0;
}

/* the controller the event came from, else the widget's */
static short event_controller(struct widget_instance const *widget, struct event_record const *event)
{
	return event && event->controller_index >= 0 && event->controller_index < 4 ?
		event->controller_index : controller_of(widget);
}

/* runs the custom activation handler of the widget's list, or the nearest
of its parents' that has one (widget_deleted: the widget went with its
screen) */
static boolean item_activated(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	struct widget_instance *parent;

	for (parent = widget->parent; parent; parent = parent->parent)
	{
		boolean deleted;

		if (ui_widget_port_dispatch_event(parent, EVENT_CUSTOM_ACTIVATION, controller, &deleted))
		{
			if (deleted)
				*widget_deleted = TRUE;
			return TRUE;
		}
	}
	return FALSE;
}

/* whether the multiplayer menu's choice was LAN, not Internet (mp type set
mode) */
static boolean lan_mode;

/* hides the descendants of the widget with the name */
static void hide_named(struct widget_instance *widget, char const *name)
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		if (!strcmp(child->name, name))
			child->visible = FALSE;
		hide_named(child, name);
	}
}

/* the server browser's panels for errors and filters are hidden until they
are wanted, and its title is Internet's or LAN's (gamespy screen init) */
static void server_browser_initialize(struct widget_instance *screen)
{
	struct widget_instance *child;

	hide_named(screen, lan_mode ? "header_internet" : "header_lan");
	/* (a widget's name is its definition's: the last part of ours) */
	for (child = screen->child; child; child = child->next)
	{
		if (!strcmp(child->name, "gamespy_error_fullscreen") || !strcmp(child->name, "filters_screen"))
		{
			child->visible = FALSE;
			if (screen->focused_child == child)
				screen->focused_child = NULL;
		}
	}
	for (child = screen->child; child && !screen->focused_child; child = child->next)
	{
		if (child->visible && child->type == 3)
			screen->focused_child = child;
	}
}

/* begins editing player 1's profile (as the campaign has it). With none (a
new install), it makes one with the first unused untitled name ("New001"),
as a new campaign's does when its name is left as offered; Settings' Name
renames it. (The PC menus' Settings then opened nothing: its screens that
make a profile take the name a new campaign asks for, which Settings never
asks for.) FALSE if none can be made */
boolean pc_menu_profile_edit_begin(void)
{
	struct player_profile profile;

	if (!campaign_profile(0, &profile))
	{
		wchar_t name[128];
		long profile_index;

		saved_game_file_get_useable_untitled_profile_name(name);
		name[11] = L'\0';
		profile_index = player_profile_new(0, name);
		if (profile_index == NONE || !campaign_profile(0, &profile))
		{
			platform_log("menus: no player profile, and one could not be made");
			return FALSE;
		}
		platform_log("menus: made a player profile for Settings");
	}
	player_ui_begin_editing_profile(player_ui_get_active_player_profile_index(0));
	return TRUE;
}

/* the profile being edited saved (it has changes). Settings edits the
profile in use, pc_menu_profile_edit_begin: the players playing it get the
saved one. They kept the old controls until it was chosen again, and the
campaign's next save of the level played wrote the old copy back over the
changes */
static boolean profile_save_edited(void)
{
	long profile_index = player_ui_get_active_player_profile_index(0);
	struct player_profile profile;
	short local_player_index;

	if (!player_ui_save_profile())
		return FALSE;
	for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		if (profile_index != NONE &&
			player_ui_get_active_player_profile_index(local_player_index) == profile_index &&
			player_profile_get(profile_index, &profile))
		{
			player_ui_set_active_player_profile(local_player_index, profile_index, &profile);
		}
	}
	return TRUE;
}

/* ---------- the campaign */

/* the rows of its lists (main_menu/new_select/list_item_0 to 10) */
#define MAXIMUM_ROWS 11
/* its strings' and sp_levels' entries past the levels': a level not
reached, and (map_data) a saved game on the level */
#define LEVEL_UNAVAILABLE 10
#define LEVEL_IN_PROGRESS 11
#define ROW_TEXT_LENGTH 64
#define MAXIMUM_PROFILES 32
#define SOUND_ERROR 4
#define SOUND_FORWARD 2
#define SOUND_BACK 3

/* (an index whose profile reads: saved_game_files.c's) */
#define PROFILE_VALID_BIT 0x80000000UL

struct campaign_level
{
	boolean available;
	/* finished on Normal, Heroic, Legendary (difficulty_options_small's
	frames 1 to 3) */
	boolean finished[3];
};

struct campaign_saved_game
{
	long profile_index;
	wchar_t profile_name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH + 1];
	short level;
	short difficulty;
};

static struct
{
	struct campaign_level levels[NUMBER_OF_SINGLE_PLAYER_LEVELS];
	/* player 1's saved game's level, else NONE */
	short saved_level;
	/* the level and saved game the lists' descriptions last showed */
	short shown_level;
	short shown_saved_game;
	/* Load Game's */
	struct campaign_saved_game saved_games[MAXIMUM_ROWS];
	short saved_game_count;
	short saved_game_to_delete;
} campaign;

/* the descendant of the widget with the name (a widget's name is its
definition's: the last part of ours), the nth of them */
static struct widget_instance *descendant(struct widget_instance *widget, char const *name, long *nth)
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		struct widget_instance *found;

		if (!strcmp(child->name, name) && (*nth)-- == 0)
			return child;
		found = descendant(child, name, nth);
		if (found)
			return found;
	}
	return NULL;
}

static struct widget_instance *named(struct widget_instance *widget, char const *name, long nth)
{
	return widget ? descendant(widget, name, &nth) : NULL;
}

/* the text box's own text (as the server list sets its items'), in a
buffer of length characters (made the first time: a text box is always
given the same length) */
static void text_set_length(struct widget_instance *text_box, wchar_t const *text, short length)
{
	if (!text_box)
		return;
	if (!text_box->parameters.text_box.text)
	{
		text_box->parameters.text_box.text = ui_widget_realloc(NULL, length * sizeof(wchar_t),
			__FILE__, __LINE__);
	}
	if (text_box->parameters.text_box.text)
	{
		ustrncpy(text_box->parameters.text_box.text, text, length - 1);
		text_box->parameters.text_box.text[length - 1] = 0;
	}
}

static void text_set(struct widget_instance *text_box, wchar_t const *text)
{
	text_set_length(text_box, text, ROW_TEXT_LENGTH);
}

/* one of our string lists' strings, on one line (its line breaks spaces) */
static void string_get(char const *list, short index, wchar_t *text)
{
	long tag_index = tag_loaded('ustr', list);
	wchar_t const *string = tag_index != NONE ? unicode_string_list_get_string(tag_index, index) : NULL;
	long length = 0;

	for (; string && *string && length < ROW_TEXT_LENGTH - 1; string++)
	{
		wchar_t character = *string == '\r' || *string == '\n' ? ' ' : *string;

		if (character != ' ' || (length && text[length - 1] != ' '))
			text[length++] = character;
	}
	while (length && text[length - 1] == ' ')
		length--;
	text[length] = 0;
}

/* the list's row that has the focus, else NONE (its buttons) */
static short focused_row(struct widget_instance *list)
{
	struct widget_instance *child;
	short index = 0;

	for (child = list->child; child && index < MAXIMUM_ROWS; child = child->next, index++)
	{
		if (child == list->focused_child)
			return strncmp(child->name, "list_item_", 10) ? NONE : index;
	}
	return NONE;
}

static void focus_row(struct widget_instance *list, short row)
{
	struct widget_instance *child = list->child;
	short index;

	for (index = 0; child && child->next && index < row; index++)
		child = child->next;
	if (row == NONE)
	{
		/* (its buttons: the last child) */
		while (child && child->next)
			child = child->next;
	}
	if (child)
	{
		list->focused_child = child;
		list->parameters.list.selected_index = row == NONE ? 0 : row;
	}
}

/* shows the first count rows, with their texts, the arrows on the one that
has the focus, and no scroll buttons (the rows are enough) */
static void rows_update(struct widget_instance *list, short count, void (*row_text)(short row, wchar_t *text))
{
	struct widget_instance *row;
	short index = 0;

	for (row = list->child; row && index < MAXIMUM_ROWS; row = row->next, index++)
	{
		wchar_t text[ROW_TEXT_LENGTH];
		struct widget_instance *arrows = named(row, "list_item_arrows", 0);

		if (strncmp(row->name, "list_item_", 10))
			break;
		row->visible = index < count;
		if (index < count)
		{
			row_text(index, text);
			text_set(named(row, "list_item_text", 0), text);
		}
		if (arrows)
			arrows->visible = row == list->focused_child;
		if (named(row, "scroll_up_button", 0))
			named(row, "scroll_up_button", 0)->visible = FALSE;
		if (named(row, "scroll_down_button", 0))
			named(row, "scroll_down_button", 0)->visible = FALSE;
	}
}

/* player 1's profile, read again (the active one, else the one last used,
else the first), on the controller (in co-op, on the one that chose co-op:
coop_begin); FALSE if there is none */
static boolean campaign_profile(short controller, struct player_profile *profile)
{
	long profile_index = player_ui_get_active_player_profile_index(0);

	if (profile_index == NONE || !player_profile_get(profile_index, profile))
	{
		profile_index = player_ui_get_player1_last_used_profile_index();
		if (profile_index == NONE || !player_profile_get(profile_index, profile))
		{
			word count = 1;

			profile_index = NONE;
			player_profiles_enumerate_available_to_local_player_index(NONE, &count, &profile_index, FALSE);
			if ((short)count <= 0 || profile_index == NONE || !player_profile_get(profile_index, profile))
				return FALSE;
		}
	}
	player_ui_set_active_player_profile(0, profile_index, profile);
	if (player_spawn_count < 2)
		player_ui_set_single_player_local_player_controller(0, controller);
	return TRUE;
}

/* the levels the profile has reached (as the Xbox's list has them: those
it has played, the one after the last it finished, the first) and finished,
and its saved game's; in co-op, those either player's has reached and
finished, and no saved game (a game of one player's does not go on with
two: game_state.c's game_state_header_valid) */
static void campaign_levels_read(struct player_profile const *profile)
{
	char const *map_name;
	struct player_profile player2;
	short highest_level, highest_difficulty, difficulty, level, player;

	for (level = 0; level < NUMBER_OF_SINGLE_PLAYER_LEVELS; level++)
		memset(&campaign.levels[level], 0, sizeof(campaign.levels[level]));
	if (player_spawn_count >= 2)
		player_ui_get_active_player_profile(1, &player2);
	for (player = 0; player < (player_spawn_count >= 2 ? 2 : 1); player++)
	{
		struct player_profile const *reader = player == 0 ? profile : &player2;

		player_profile_get_highest_completed_solo_level((struct player_profile *)reader, &highest_level,
			&highest_difficulty);
		for (level = 0; level < NUMBER_OF_SINGLE_PLAYER_LEVELS; level++)
		{
			byte flags = reader->single_player_map_flags[level];
			short marker;

			campaign.levels[level].available |= flags || level == highest_level + 1 || level == 0;
			for (marker = 0; marker < 3; marker++)
				campaign.levels[level].finished[marker] |= (flags >> (marker + 1)) & 1;
		}
	}
	if (player_spawn_count >= 2 || !ui_widget_port_saved_game(&map_name, &campaign.saved_level, &difficulty))
		campaign.saved_level = NONE;
}

/* plays the map, at the difficulty (a saved game in it goes on: main.c's
main_new_map, if its difficulty is this one) */
static void campaign_start(char const *map_name, short difficulty, short controller)
{
	if (player_spawn_count < 2)
		player_ui_set_single_player_local_player_controller(0, controller);
	main_set_map_name(map_name);
	main_set_difficulty(difficulty);
	game_connection_set(0);
	main_menu_switch_to_single_player();
	player_ui_remember_player1_profile(TRUE);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
}

static boolean campaign_fail(void)
{
	ui_play_audio_feedback_sound(SOUND_ERROR);
	return FALSE;
}

/* the description's level: its name, picture and words, and the
difficulties it has been finished on (finished: New Game's, NULL for a level
not reached), or (saved_difficulty, not NONE: Load Game's) the saved game's
difficulty */
static void level_description(struct widget_instance *description, char const *prefix, short level, boolean in_progress,
	boolean const *finished, short saved_difficulty)
{
	char name[64];
	struct widget_instance *widget;
	short marker;

	snprintf(name, sizeof(name), "%s_right_name", prefix);
	if ((widget = named(description, name, 0)) != NULL)
		widget->parameters.text_box.string_list_index = level;
	snprintf(name, sizeof(name), "%s_right_pic", prefix);
	if ((widget = named(description, name, 0)) != NULL)
		widget->animation.current_frame_index = level;
	snprintf(name, sizeof(name), "%s_right_data", prefix);
	if ((widget = named(description, name, 0)) != NULL && saved_difficulty != NONE)
	{
		wchar_t text[ROW_TEXT_LENGTH];

		string_get("pc\\main_menu\\player_profiles_select\\difficulty_names", saved_difficulty, text);
		text_set(widget, text);
	}
	else if (widget)
		widget->parameters.text_box.string_list_index = in_progress ? LEVEL_IN_PROGRESS : level;
	for (marker = 0; marker < 3; marker++)
	{
		if ((widget = named(description, "difficulty_indicator", marker)) != NULL)
		{
			widget->visible = saved_difficulty != NONE ? marker == 0 : finished && finished[marker];
			widget->animation.current_frame_index = saved_difficulty != NONE ? saved_difficulty : marker + 1;
		}
	}
}

/* player 1's profile (the active one, else the one used last: the main
menu clears the active ones), NULL with none; its name is the descriptions'
current_profile_name */
static struct player_profile const *current_profile(void)
{
	/* (the profile read from its file at most once a second) */
	static struct player_profile profile;
	static long read_index = NONE;
	static unsigned long read_time;
	static boolean read_good;
	long index = player_ui_get_active_player_profile_index(0);

	if (index != NONE)
	{
		player_ui_get_active_player_profile(0, &profile);
		read_index = NONE;
	}
	else if ((index = player_ui_get_player1_last_used_profile_index()) == NONE)
		return NULL;
	else
	{
		/* (one that cannot be read too: tried again a second later) */
		if (index != read_index || system_milliseconds() - read_time > 1000)
		{
			read_index = index;
			read_good = player_profile_get(index, &profile);
			read_time = system_milliseconds();
		}
		if (!read_good)
			return NULL;
	}
	return &profile;
}

static void profile_name_show(struct widget_instance *description)
{
	struct player_profile const *profile = current_profile();

	if (description && profile)
		text_set(named(description, "current_profile_name", 0), profile->player_name);
}

/* the same name for a screen drawn on the overlay (menu_screens.c's), in
ASCII ("" with none) */
void pc_menu_current_profile_name(char *text, int size)
{
	struct player_profile const *profile = current_profile();
	int index = 0;

	for (; profile && index < size - 1 && profile->player_name[index]; index++)
		text[index] = profile->player_name[index] < 0x80 ? (char)profile->player_name[index] : '?';
	if (size > 0)
		text[index] = '\0';
}

/* (Campaign's menu) "campaign menu init": player 1's profile and saved
game, for its items */
static boolean campaign_menu_initialize(short controller)
{
	struct player_profile profile;

	if (campaign_profile(controller, &profile))
		campaign_levels_read(&profile);
	return TRUE;
}

/* "campaign menu continue": the saved game goes on */
static boolean campaign_continue(short controller)
{
	struct player_profile profile;
	char const *map_name;
	short level, difficulty;

	if (!campaign_profile(controller, &profile) || !ui_widget_port_saved_game(&map_name, &level, &difficulty))
		return campaign_fail();
	campaign_start(map_name, difficulty, controller);
	return TRUE;
}

/* ---- the map lists (New Game's and the Map screen's): their first row's
chooser of SINGLEPLAYER (the campaign's levels) or MULTIPLAYER maps
(port_settings.MAP_KIND_CHOOSER), then the kind's rows, scrolling as
list_scroll scrolls */

enum
{
	MAP_KIND_SINGLEPLAYER,
	MAP_KIND_MULTIPLAYER,
	NUMBER_OF_MAP_KINDS
};

/* the rows after the chooser */
#define MAP_KIND_ROWS 10

static void visible_set(struct widget_instance *widget, boolean visible);
short ui_widget_port_multiplayer_maps(char const *const **names, short *last_used);

/* the kind the chooser shows (kept at `only`, unless NONE) */
static short map_kind_shown(struct widget_instance *list, short only)
{
	struct widget_instance *spinner = named(list, "list_item_0_map_kind_spinner", 0);

	if (!spinner)
		return only != NONE ? only : MAP_KIND_SINGLEPLAYER;
	if (only != NONE)
		spinner->parameters.list.selected_index = only;
	return (short)PIN(spinner->parameters.list.selected_index, 0, NUMBER_OF_MAP_KINDS - 1);
}

static void map_kind_set(struct widget_instance *list, short kind)
{
	struct widget_instance *spinner = named(list, "list_item_0_map_kind_spinner", 0);

	if (spinner)
		spinner->parameters.list.selected_index = kind;
}

/* the first of count entries shown, for the entry chosen to be in the middle */
static short map_kind_first(short chosen, short count)
{
	return (short)PIN(chosen - MAP_KIND_ROWS / 2, 0, MAX(count - MAP_KIND_ROWS, 0));
}

static void map_kind_focus(struct widget_instance *list, short first, short chosen)
{
	focus_row(list, (short)(1 + chosen - first));
}

/* the rows after the chooser: count entries from *first's, scrolled on at
their ends; the entry focused, NONE when the chooser or the buttons have the
focus */
static short map_kind_rows_update(struct widget_instance *list, short *first, short count,
	void (*entry_text)(short entry, wchar_t *text))
{
	short shown = (short)MIN(count, MAP_KIND_ROWS);
	short row = focused_row(list), index = 0;
	struct widget_instance *child;

	if (row != NONE && row >= 1 && row == shown && *first + shown < count)
	{
		(*first)++;
		focus_row(list, --row);
	}
	else if (row == 1 && *first > 0)
	{
		(*first)--;
		focus_row(list, ++row);
	}
	for (child = list->child; child; child = child->next, index++)
	{
		wchar_t text[ROW_TEXT_LENGTH];

		if (index < 1)
			continue;
		if (strncmp(child->name, "list_item_", 10))
			break;
		child->visible = index - 1 < shown;
		if (index - 1 < shown)
		{
			/* (a name wider than its row, an MCC level's or a Custom Edition
			file's: cut with "..." where it stops fitting, as the map cards'
			are, ui_widget_port_text_box_fit) */
			extern boolean ui_widget_port_text_box_fit(struct widget_instance *widget, wchar_t *text, long size);
			struct widget_instance *row_text = named(child, "list_item_text", 0);

			entry_text((short)(*first + index - 1), text);
			if (row_text)
				ui_widget_port_text_box_fit(row_text, text, ROW_TEXT_LENGTH);
			text_set(row_text, text);
		}
		visible_set(named(child, "list_item_arrows", 0), child == list->focused_child);
		visible_set(named(child, "scroll_up_button", 0), FALSE);
		visible_set(named(child, "scroll_down_button", 0), FALSE);
	}
	return row == NONE || row < 1 || row > shown ? NONE : (short)(*first + row - 1);
}

/* a multiplayer map's string (_ui_map_list_string_*) and picture: the
Xbox's thirteen their own, the Custom Edition maps after them the menus' map
list's (ui_map_list.c), which ui_widget.c draws in their place */
static short multiplayer_map_string(short map, short kind)
{
#ifdef HALO_CUSTOM_EDITION
	return ui_map_list_string_index(map, kind);
#else
	return map;
#endif
}

static short multiplayer_map_picture(short map)
{
#ifdef HALO_CUSTOM_EDITION
	return ui_map_list_picture_index(map);
#else
	return map;
#endif
}

static void multiplayer_map_text(short map, wchar_t *text)
{
#ifdef HALO_CUSTOM_EDITION
	wchar_t const *own = ui_map_list_text(ui_map_list_string_index(map, _ui_map_list_string_lobby_name));

	if (own)
	{
		long length;

		for (length = 0; own[length] && length < ROW_TEXT_LENGTH - 1; length++)
			text[length] = own[length];
		text[length] = 0;
		return;
	}
#endif
	/* (an Xbox map's own string: its place among the Xbox's, which a map
	chooser's view may have moved: ui_map_list.c) */
	string_get("pc\\main_menu\\mp_map_list", multiplayer_map_string(map, _ui_map_list_string_lobby_name), text);
}

/* the description's map (each list's has both kinds' widgets): a campaign
level's picture, name and words (level_description sets them), or a
multiplayer map's, or (both NONE) neither */
static void map_description_show(struct widget_instance *description, short level, short map)
{
	struct widget_instance *widget;
	short marker;

	visible_set(named(description, "replay_level_right_name", 0), level != NONE);
	visible_set(named(description, "replay_level_right_pic", 0), level != NONE);
	visible_set(named(description, "replay_level_right_data", 0), level != NONE);
	visible_set(named(description, "mp_map_right_name", 0), map != NONE);
	visible_set(named(description, "mp_map_right_pic", 0), map != NONE);
	visible_set(named(description, "mp_map_right_data", 0), map != NONE);
	if (level == NONE)
	{
		for (marker = 0; marker < 3; marker++)
			visible_set(named(description, "difficulty_indicator", marker), FALSE);
	}
	if (map == NONE)
		return;
	if ((widget = named(description, "mp_map_right_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = multiplayer_map_string(map, _ui_map_list_string_pane_name);
	if ((widget = named(description, "mp_map_right_pic", 0)) != NULL)
		widget->animation.current_frame_index = multiplayer_map_picture(map);
	if ((widget = named(description, "mp_map_right_data", 0)) != NULL)
		widget->parameters.text_box.string_list_index = multiplayer_map_string(map, _ui_map_list_string_description);
}

/* ---- the map choosers' view (New Game's MULTIPLAYER maps, Create Game's
Map screen): their first rows Search, Show and Sort, then the maps of the
menus' map list's view (ui_map_list_view_set). Search: typed on its row (the
keys type while it is chosen, Backspace deletes), or A on it opens the
on-screen keyboard; Show: A goes to the next source the list has (All, Xbox,
CE, MD, MCC); Sort: A goes to the next order (Default order, A-Z, Recently
added). Show and Sort are kept per chooser in display.map_show_<chooser> and
display.map_sort_<chooser>; the defaults leave the list as it always was */

enum
{
	MAP_VIEW_SEARCH_ROW,
	MAP_VIEW_SHOW_ROW,
	MAP_VIEW_SORT_ROW,
	MAP_VIEW_ROWS
};

#define MAP_VIEW_SEARCH_LENGTH 32

struct map_view
{
	char const *chooser;
	char search[MAP_VIEW_SEARCH_LENGTH];
	short source, sort;
	/* the on-screen keyboard is up for Search */
	boolean keyboard;
	wchar_t keyboard_text[MAP_VIEW_SEARCH_LENGTH];
	/* the keys type into Search (its row chosen) */
	boolean typing;
};

static struct map_view new_game_view = { "new_game" };
static struct map_view create_game_view = { "create_game" };
/* (while a view types: when it was last shown, to let go of the keys once
its screen has gone) */
static struct map_view *map_view_typing;
static unsigned long map_view_typing_time;

boolean input_get_key(struct key_stroke *key);
void platform_text_field(int typing);
int ui_overlay_keyboard(void);
static boolean text_field_editing(struct widget_instance *row);

static void map_view_apply(struct map_view *view)
{
	ui_map_list_view_set(view->source, view->sort, view->search);
}

static void map_view_setting(struct map_view const *view, char const *what, char *name, size_t size)
{
	snprintf(name, size, "display.map_%s_%s", what, view->chooser);
}

/* the chooser opened: its Show and Sort as they were kept, no search */
static void map_view_open(struct map_view *view)
{
	char name[64];

	map_view_setting(view, "show", name, sizeof(name));
	view->source = ui_map_list_source_from_key(config_string(name));
	map_view_setting(view, "sort", name, sizeof(name));
	view->sort = ui_map_list_sort_from_key(config_string(name));
	view->search[0] = 0;
	view->keyboard = FALSE;
	/* (debug.menu_open's "#search=<words>": a search to start with, for
	screenshots) */
	{
		char const *debug = strstr(config_string("debug.menu_open"), "#search=");

		if (debug)
		{
			snprintf(view->search, sizeof(view->search), "%s", debug + 8);
			view->search[strcspn(view->search, "#")] = 0;
		}
	}
	map_view_apply(view);
	/* (a source the list no longer has: all of them) */
	if (!ui_map_list_source_present(view->source))
	{
		view->source = _ui_map_list_source_all;
		map_view_apply(view);
	}
}

static void map_view_row_text(struct map_view const *view, short row, wchar_t *text)
{
	char line[ROW_TEXT_LENGTH];
	short index;

	if (row == MAP_VIEW_SEARCH_ROW)
		snprintf(line, sizeof(line), view->search[0] || view->typing ? "Search: %s%s" : "Search", view->search,
			view->typing && (system_milliseconds() / 500) % 2 ? "_" : "");
	else if (row == MAP_VIEW_SHOW_ROW)
		snprintf(line, sizeof(line), "Show: %s", ui_map_list_source_name(view->source));
	else
		snprintf(line, sizeof(line), "Sort: %s", ui_map_list_sort_name(view->sort));
	for (index = 0; line[index] && index < ROW_TEXT_LENGTH - 1; index++)
		text[index] = (wchar_t)(unsigned char)line[index];
	text[index] = 0;
}

/* A on one of the view's rows */
static void map_view_activate(struct map_view *view, short row)
{
	char name[64];

	if (row == MAP_VIEW_SEARCH_ROW)
	{
		/* (the keys type already; a controller gets the on-screen keyboard.
		ui_overlay.c's: the builds with the game list, HALO_GAME_BROWSER) */
#ifdef HALO_GAME_BROWSER
		if (ui_overlay_keyboard())
			return;
#endif
		for (row = 0; view->search[row] && row < MAP_VIEW_SEARCH_LENGTH - 1; row++)
			view->keyboard_text[row] = (wchar_t)(unsigned char)view->search[row];
		view->keyboard_text[row] = 0;
		view->keyboard = virtual_keyboard_launch_plain(view->keyboard_text, sizeof(view->keyboard_text), L"Search");
		return;
	}
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	if (row == MAP_VIEW_SHOW_ROW)
	{
		do
			view->source = (short)((view->source + 1) % NUMBER_OF_UI_MAP_LIST_SOURCES);
		while (view->source != _ui_map_list_source_all && !ui_map_list_source_present(view->source));
		map_view_setting(view, "show", name, sizeof(name));
		config_write(name, ui_map_list_source_key(view->source));
	}
	else
	{
		view->sort = (short)((view->sort + 1) % NUMBER_OF_UI_MAP_LIST_SORTS);
		map_view_setting(view, "sort", name, sizeof(name));
		config_write(name, ui_map_list_sort_key(view->sort));
	}
	map_view_apply(view);
}

/* each frame the chooser shows, its row chosen (NONE: none): the on-screen
keyboard's words taken, the keys typed into Search while its row is chosen.
TRUE when the view changed (the maps are others) */
static boolean map_view_update(struct map_view *view, short chosen)
{
	boolean changed = FALSE, typing;
	struct key_stroke key;

	if (view->keyboard && !virtual_keyboard_active())
	{
		view->keyboard = FALSE;
		if (virtual_keyboard_last_exit_saved_text())
		{
			short index;

			for (index = 0; view->keyboard_text[index] && index < MAP_VIEW_SEARCH_LENGTH - 1; index++)
				view->search[index] = view->keyboard_text[index] < 0x80 ? (char)view->keyboard_text[index] : '?';
			view->search[index] = 0;
			changed = TRUE;
		}
	}
	typing = chosen == MAP_VIEW_SEARCH_ROW && !virtual_keyboard_active() && !text_field_editing(NULL);
	if (typing != view->typing)
	{
		view->typing = typing;
		platform_text_field(typing);
		map_view_typing = typing ? view : NULL;
		while (input_get_key(&key))
			;
	}
	if (typing)
	{
		map_view_typing_time = system_milliseconds();
		while (input_get_key(&key))
		{
			size_t length = strlen(view->search);

			if (key.key_code == _key_backspace)
			{
				if (length)
				{
					view->search[length - 1] = 0;
					changed = TRUE;
				}
			}
			else if ((unsigned char)key.ascii_code >= ' ' && (unsigned char)key.ascii_code <= '~' &&
				length < MAP_VIEW_SEARCH_LENGTH - 1)
			{
				view->search[length] = key.ascii_code;
				view->search[length + 1] = 0;
				changed = TRUE;
			}
		}
	}
	if (changed)
		map_view_apply(view);
	return changed;
}

/* the keys given back once a typing view's screen has gone (or a game starts) */
static void map_view_let_go(void)
{
	if (map_view_typing)
	{
		map_view_typing->typing = FALSE;
		map_view_typing = NULL;
		platform_text_field(FALSE);
	}
}

/* New Game's list: SINGLEPLAYER's levels, the profile's reached, or
MULTIPLAYER's maps, played alone to walk around (no game engine: a campaign
game on the map) */
static struct
{
	short kind;
	short first, chosen;
	/* the multiplayer maps (ui_widget_port_multiplayer_maps) */
	char const *const *map_names;
	short map_count;
} level_list;

/* SINGLEPLAYER's rows after the campaign's levels: the MCC catalog's
campaign maps (mcc_maps.c), marked [MCC] as the map lists mark them */
static short mcc_level_count(void)
{
	return mcc_maps_type_count(TRUE);
}

static short mcc_level_index(short level)
{
	return mcc_maps_type_index((short)(level - NUMBER_OF_SINGLE_PLAYER_LEVELS), TRUE);
}

/* "initialize sp level list solo" starts on the level last played */
static boolean level_list_initialize(struct widget_instance *list, short controller)
{
	struct player_profile profile;
	short level, last_used;

	if (!campaign_profile(controller, &profile))
		return FALSE;
	campaign_levels_read(&profile);
	level = PIN(profile.last_single_player_map_played, 0, NUMBER_OF_SINGLE_PLAYER_LEVELS - 1);
	if (campaign.saved_level != NONE)
		level = campaign.saved_level;
	if (!campaign.levels[level].available)
		level = 0;
	/* (on the Workshop item the Delta Guide's PLAY handed over: its levels
	lead the MCC rows, mcc_maps.c) */
	if (mcc_maps_take_first_focus() && mcc_level_count())
		level = NUMBER_OF_SINGLE_PLAYER_LEVELS;
	campaign.shown_level = level;
	/* (the list found first, so that the view knows the sources it has) */
	ui_widget_port_multiplayer_maps(&level_list.map_names, NULL);
	map_view_open(&new_game_view);
	level_list.map_count = ui_widget_port_multiplayer_maps(&level_list.map_names, &last_used);
	level_list.kind = MAP_KIND_SINGLEPLAYER;
	level_list.chosen = level;
	level_list.first = map_kind_first(level, level < NUMBER_OF_SINGLE_PLAYER_LEVELS ? NUMBER_OF_SINGLE_PLAYER_LEVELS :
		(short)(NUMBER_OF_SINGLE_PLAYER_LEVELS + mcc_level_count()));
	/* (debug.menu_open's "#multiplayer", "#multiplayer_last" or
	"#singleplayer_last": the list opened on a kind's first or last row, for
	screenshots) */
	if (strstr(config_string("debug.menu_open"), "#multiplayer"))
	{
		level_list.kind = MAP_KIND_MULTIPLAYER;
		level_list.chosen = (short)(MAP_VIEW_ROWS + (strstr(config_string("debug.menu_open"), "#multiplayer_last") ?
			MAX(level_list.map_count - 1, 0) : 0));
		level_list.first = map_kind_first(level_list.chosen, (short)(MAP_VIEW_ROWS + level_list.map_count));
	}
	else if (strstr(config_string("debug.menu_open"), "#singleplayer_last"))
	{
		short count = (short)(NUMBER_OF_SINGLE_PLAYER_LEVELS + mcc_level_count());

		level_list.chosen = (short)(count - 1);
		level_list.first = map_kind_first(level_list.chosen, count);
	}
	map_kind_set(list, level_list.kind);
	map_kind_focus(list, level_list.first, level_list.chosen);
	return TRUE;
}

/* MULTIPLAYER's rows: the view's, then the maps */
static void level_map_row_text(short entry, wchar_t *text)
{
	if (entry < MAP_VIEW_ROWS)
		map_view_row_text(&new_game_view, entry, text);
	else
		multiplayer_map_text((short)(entry - MAP_VIEW_ROWS), text);
}

static void level_row_text(short level, wchar_t *text)
{
	if (level >= NUMBER_OF_SINGLE_PLAYER_LEVELS)
	{
		short index = mcc_level_index(level);
		wchar_t const *name = index != NONE ? mcc_maps_name(index) : L"";
		long length;

		for (length = 0; name[length] && length < ROW_TEXT_LENGTH - 7; length++)
			text[length] = name[length];
		text[length] = 0;
		ustrncat(text, L" [MCC]", ROW_TEXT_LENGTH - 1 - ustrlen(text));
		return;
	}
	string_get("pc\\main_menu\\map_list", campaign.levels[level].available ? level : LEVEL_UNAVAILABLE, text);
}

/* "solo map list update" */
static void level_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	short kind = map_kind_shown(list, NONE), count, entry, level;

	if (kind != level_list.kind)
	{
		level_list.kind = kind;
		level_list.first = level_list.chosen = 0;
		/* (MULTIPLAYER's on its first map, past the view's rows) */
		if (kind == MAP_KIND_MULTIPLAYER)
			level_list.chosen = MAP_VIEW_ROWS;
	}
	if (kind == MAP_KIND_MULTIPLAYER && map_view_update(&new_game_view, level_list.chosen))
	{
		level_list.map_count = (short)ui_map_list_count();
		level_list.chosen = (short)MIN(level_list.chosen, MAP_VIEW_ROWS + MAX(level_list.map_count, 1) - 1);
		level_list.first = (short)MIN(level_list.first, level_list.chosen);
	}
	else if (kind != MAP_KIND_MULTIPLAYER)
		map_view_update(&new_game_view, NONE);
	count = kind == MAP_KIND_SINGLEPLAYER ? (short)(NUMBER_OF_SINGLE_PLAYER_LEVELS + mcc_level_count()) :
		(short)(MAP_VIEW_ROWS + level_list.map_count);
	entry = map_kind_rows_update(list, &level_list.first, count,
		kind == MAP_KIND_SINGLEPLAYER ? level_row_text : level_map_row_text);
	if (entry != NONE)
		level_list.chosen = entry;
	if (kind == MAP_KIND_MULTIPLAYER)
	{
		map_description_show(description, NONE, level_list.chosen >= MAP_VIEW_ROWS && level_list.chosen < count ?
			(short)(level_list.chosen - MAP_VIEW_ROWS) : NONE);
		profile_name_show(description);
		return;
	}
	map_description_show(description, 0, NONE);
	campaign.shown_level = level_list.chosen;
	level = campaign.shown_level;
	if (level >= NUMBER_OF_SINGLE_PLAYER_LEVELS)
	{
		/* (an MCC map: shown as the map lists show it, its row there named by
		its level: ui_map_list.c) */
		short index = mcc_level_index(level);
		long row = index != NONE ? ui_map_list_lookup(mcc_maps_level_name(index)) : NONE;

		map_description_show(description, NONE, row != NONE ? (short)row : NONE);
		profile_name_show(description);
		return;
	}
	if (!campaign.levels[level].available)
		level = LEVEL_UNAVAILABLE;
	level_description(description, "replay_level", level, level == campaign.saved_level,
		level == LEVEL_UNAVAILABLE ? NULL : campaign.levels[level].finished, NONE);
	profile_name_show(description);
}

/* "solo level set map": the level shown, if reached, for the difficulty
menu; or the multiplayer map, played at once (FALSE: no difficulty menu) */
static boolean level_choose(short controller)
{
	short level = campaign.shown_level;

	if (level_list.kind == MAP_KIND_MULTIPLAYER)
	{
		struct player_profile profile;
		short map = (short)(level_list.chosen - MAP_VIEW_ROWS);

		/* (Search, Show or Sort) */
		if (level_list.chosen >= 0 && level_list.chosen < MAP_VIEW_ROWS)
		{
			map_view_activate(&new_game_view, level_list.chosen);
			return FALSE;
		}
		if (map < 0 || map >= level_list.map_count || !campaign_profile(controller, &profile))
			return campaign_fail();
		map_view_let_go();
		campaign_start(level_list.map_names[map], main_get_difficulty(), controller);
		return FALSE;
	}
	if (level >= NUMBER_OF_SINGLE_PLAYER_LEVELS)
	{
		short index = mcc_level_index(level);

		if (index == NONE || !mcc_maps_level_name(index))
			return campaign_fail();
		main_set_map_name(mcc_maps_level_name(index));
		main_defer_map_map_change();
		return TRUE;
	}
	if (level < 0 || level >= NUMBER_OF_SINGLE_PLAYER_LEVELS || !campaign.levels[level].available)
		return campaign_fail();
	/* (not yet: setting it at the main menu changes map, as the Xbox's has it
	not) */
	main_set_map_name(main_get_solo_level_name(level));
	main_defer_map_map_change();
	return TRUE;
}

/* the difficulty menu: "difficulty item select" starts the game at the
item's; "set difficulty" (its OK button) at the one its description shows */
static boolean difficulty_start(short difficulty, short controller)
{
	struct player_profile profile;
	char const *map_name = main_get_map_name();

	if (!campaign_profile(controller, &profile))
		return campaign_fail();
	if (!map_name || (main_get_solo_level_from_name(map_name) == NONE && !mcc_maps_level_campaign(map_name)))
		map_name = main_get_solo_level_name(0);
	campaign_start(map_name, PIN(difficulty, 0, 3), controller);
	return TRUE;
}

static short difficulty_shown(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (!strcmp(widget->name, "difficulty_select_list") && widget->parameters.list.extended_description)
		{
			struct widget_instance *picture = named(widget->parameters.list.extended_description,
				"difficulty_options", 0);

			return picture ? picture->animation.current_frame_index : main_get_difficulty();
		}
	}
	return main_get_difficulty();
}

static short sibling_index(struct widget_instance *widget)
{
	struct widget_instance *child;
	short index = 0;

	for (child = widget->parent ? widget->parent->child : widget; child && child != widget; child = child->next)
		index++;
	return index;
}

/* Load Game's list: each profile's saved game (read with the profile as
player 1's, which then is again) */
static void saved_games_read(short controller)
{
	struct player_profile profile, active;
	long profiles[MAXIMUM_PROFILES];
	long active_index;
	word count = MAXIMUM_PROFILES;
	short index;

	campaign.saved_game_count = 0;
	if (!campaign_profile(controller, &active))
		return;
	active_index = player_ui_get_active_player_profile_index(0);
	player_profiles_enumerate_available_to_local_player_index(NONE, &count, profiles, FALSE);
	for (index = 0; index < (short)count && campaign.saved_game_count < MAXIMUM_ROWS; index++)
	{
		struct campaign_saved_game *saved_game = &campaign.saved_games[campaign.saved_game_count];
		char const *map_name;

		if (!((unsigned long)profiles[index] & PROFILE_VALID_BIT) || !player_profile_get(profiles[index], &profile))
			continue;
		player_ui_set_active_player_profile(0, profiles[index], &profile);
		if (ui_widget_port_saved_game(&map_name, &saved_game->level, &saved_game->difficulty))
		{
			saved_game->profile_index = profiles[index];
			ustrncpy(saved_game->profile_name, profile.player_name, MAXIMUM_PLAYER_PROFILE_NAME_LENGTH);
			saved_game->profile_name[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH] = 0;
			campaign.saved_game_count++;
		}
	}
	player_ui_set_active_player_profile(0, active_index, &active);
	campaign_levels_read(&active);
}

/* "load game menu init" */
static boolean saved_game_list_initialize(struct widget_instance *list, short controller)
{
	short index;

	saved_games_read(controller);
	campaign.shown_saved_game = 0;
	for (index = 0; index < campaign.saved_game_count; index++)
	{
		if (campaign.saved_games[index].profile_index == player_ui_get_active_player_profile_index(0))
			campaign.shown_saved_game = index;
	}
	focus_row(list, campaign.saved_game_count ? campaign.shown_saved_game : NONE);
	return TRUE;
}

static void saved_game_row_text(short row, wchar_t *text)
{
	ustrncpy(text, campaign.saved_games[row].profile_name, ROW_TEXT_LENGTH - 1);
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* "load game list update" */
static void saved_game_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *item = named(description, "load_level_right_item", 0);
	short row = focused_row(list);

	rows_update(list, campaign.saved_game_count, saved_game_row_text);
	if (row != NONE && row < campaign.saved_game_count)
		campaign.shown_saved_game = row;
	if (campaign.shown_saved_game >= campaign.saved_game_count)
		campaign.shown_saved_game = campaign.saved_game_count - 1;
	if (item)
		item->visible = campaign.saved_game_count > 0;
	if (campaign.saved_game_count > 0)
	{
		struct campaign_saved_game const *saved_game = &campaign.saved_games[campaign.shown_saved_game];

		level_description(description, "load_level", saved_game->level, FALSE, NULL, saved_game->difficulty);
	}
	else if (row != NONE)
	{
		focus_row(list, NONE);
	}
	profile_name_show(description);
}

/* "load game menu activated": the saved game goes on, with its profile as
player 1's */
static boolean saved_game_continue(short controller)
{
	struct campaign_saved_game const *saved_game;
	struct player_profile profile;

	if (campaign.shown_saved_game < 0 || campaign.shown_saved_game >= campaign.saved_game_count)
		return campaign_fail();
	saved_game = &campaign.saved_games[campaign.shown_saved_game];
	if (!player_profile_get(saved_game->profile_index, &profile))
		return campaign_fail();
	player_ui_set_active_player_profile(0, saved_game->profile_index, &profile);
	campaign_start(main_get_solo_level_name(saved_game->level), saved_game->difficulty, controller);
	return TRUE;
}

/* "load game menu delete request" (before its question) and "delete
finish" (its OK): the saved game shown goes */
static boolean saved_game_delete_request(void)
{
	if (campaign.shown_saved_game < 0 || campaign.shown_saved_game >= campaign.saved_game_count)
		return campaign_fail();
	campaign.saved_game_to_delete = campaign.shown_saved_game;
	return TRUE;
}

static boolean saved_game_delete(short controller)
{
	char path[256];

	if (campaign.saved_game_to_delete < 0 || campaign.saved_game_to_delete >= campaign.saved_game_count ||
		!player_profile_get_enclosing_directory_path(campaign.saved_games[campaign.saved_game_to_delete].profile_index,
			path) || strlen(path) + strlen("savegame.bin") >= sizeof(path))
	{
		return campaign_fail();
	}
	strcat(path, "savegame.bin");
	if (!DeleteFileA(path))
		platform_log("menus: could not delete %s", path);
	campaign.saved_game_to_delete = NONE;
	saved_games_read(controller);
	return TRUE;
}

/* the settings' screens (tools/port_settings.py): every spinner of a
setting in the screen */
static void settings_each(struct widget_instance *widget, boolean (*visit)(struct widget_instance *spinner,
	struct pc_menu_setting *setting))
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		struct pc_menu_setting *setting = child->type == 2 && !spinner_item(child) ?
			pc_menu_setting_get(child->definition_tag_index) : NULL;

		if (setting)
			visit(child, setting);
		else
			settings_each(child, visit);
	}
}

static struct widget_instance *screen_of(struct widget_instance *widget)
{
	while (widget->parent)
		widget = widget->parent;
	return widget;
}

/* "port settings save" (OK): those changed written, and applied: PRESET
first, which sets the settings it names again, then LIGHTING, which sets
its own, then the others, so that one changed with them is the player's
own (setting_changed_save_others) */
static boolean setting_changed_save(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	short index = spinner->parameters.list.selected_index;

	if (index < 0 || index >= setting->value_count || index == setting->loaded_index || setting->loaded_index == NONE)
		return TRUE;
	/* (DEFAULTS then OK, the default still chosen: back to following it) */
	if (defaulted_slot(setting->setting) != NONE && settings_defaulted[defaulted_slot(setting->setting)])
	{
		char text[300];

		if (setting_text(setting->setting, text, sizeof(text), TRUE) && setting_value_index(setting, text) == index &&
			setting_defaults_reset(setting->setting))
		{
			platform_log("menus: %s back to its default", setting->setting);
			setting->loaded_index = index;
			return TRUE;
		}
	}
	if (!setting_write(setting->setting, setting->values[index]))
	{
		platform_log("menus: could not set %s", setting->setting);
		return FALSE;
	}
	platform_log("menus: %s = %s", setting->setting, setting->values[index]);
	setting->loaded_index = index;
	return TRUE;
}

static boolean setting_changed_save_preset(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	return strcmp(setting->setting, "display.preset") || setting_changed_save(spinner, setting);
}

static boolean setting_changed_save_lighting(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	return strcmp(setting->setting, "display.lighting") || setting_changed_save(spinner, setting);
}

static boolean setting_changed_save_others(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	return !strcmp(setting->setting, "display.preset") || !strcmp(setting->setting, "display.lighting") ||
		setting_changed_save(spinner, setting);
}

/* "port settings defaults" */
static boolean setting_default_show(struct widget_instance *spinner, struct pc_menu_setting *setting)
{
	char text[300];

	if (setting_text(setting->setting, text, sizeof(text), TRUE))
		spinner->parameters.list.selected_index = setting_value_index(setting, text);
	if (defaulted_slot(setting->setting) != NONE)
		settings_defaulted[defaulted_slot(setting->setting)] = TRUE;
	return TRUE;
}

/* ---------- Network Setup's INSTALL UPDATE (tools/port_settings.py's
INSTALL_UPDATE, in its UPDATES list): shown once a newer version is found
(updater_ready) or while it installs, A installing it as the setup screen's
UPDATE does (updater_install_begin): on a thread of its own, with no window
or dialog, so under gamescope (the Steam Deck's Game Mode) too, where a
dialog crashes the game. Its value says how far it has got, the help line
what is happening or why it failed, and the game restarts into the new
version once it is in place. For that the screen's help is its own text
(port_settings.py's help_text): the rows' helps are read from its
help_strings here */

/* (the builds with the self-updater: not a console's, nor the dedicated
server, which has no updater.c) */
#if !defined(HALO_CONSOLE_NO_UPDATER) && !defined(HALO_SERVER)
#define MENU_INSTALL_UPDATE 1
#endif

#define NETWORK_HELP_STRINGS \
	"pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\network_setup\\help_strings"
#define NETWORK_HELP_LENGTH 192
/* (the help line's characters on one line, about: its widest helps') */
#define NETWORK_HELP_LINE 50

/* the screen's list whose help is its own text: Network Setup's (its
UPDATES mark is on every platform) */
static boolean network_help_list(struct widget_instance *list)
{
	return named(list, "view_updates", 0) != NULL;
}

/* ascii in wide, broken into lines of about NETWORK_HELP_LINE at its
spaces, three at most */
static void help_wrapped(wchar_t *wide, char const *ascii, size_t count)
{
	size_t length = 0, line = 0, lines = 1;

	for (; *ascii && length + 3 < count; ascii++)
	{
		if (*ascii == ' ' && line >= NETWORK_HELP_LINE - 12)
		{
			/* (a break at this space when the next word does not fit) */
			size_t word = strcspn(ascii + 1, " ");

			if (line + 1 + word > NETWORK_HELP_LINE)
			{
				if (++lines > 3)
					break;
				wide[length++] = '\r';
				wide[length++] = '\n';
				line = 0;
				continue;
			}
		}
		wide[length++] = (wchar_t)(unsigned char)*ascii;
		line++;
	}
	wide[length] = 0;
}

#ifdef MENU_INSTALL_UPDATE
/* the install's state, and its line (updater_install_status) */
static int install_update_state(char *line, int size)
{
	return updater_install_status(line, size);
}

/* INSTALL UPDATE shown, in the UPDATES list, when there is a version to
install or one installing (and its value), else hidden */
static void install_update_show(struct widget_instance *list, char const *view)
{
	struct widget_instance *row = named(list, "op_install_update", 0);
	char latest[48] = "", line[256], value[32];
	wchar_t text[32];
	int state;
	size_t index;

	if (!row)
		return;
	state = install_update_state(line, sizeof(line));
	row->visible = !strcmp(view, "updates") && (state != UPDATER_INSTALL_IDLE || updater_ready(latest, sizeof(latest)));
	if (!row->visible)
		return;
	if (state == UPDATER_INSTALL_DOWNLOADING)
		updater_install_amount(value, sizeof(value));
	else if (state == UPDATER_INSTALL_INSTALLING)
		snprintf(value, sizeof(value), "RESTARTING");
	else if (state == UPDATER_INSTALL_WAITING)
		snprintf(value, sizeof(value), "AFTER THIS GAME");
	else if (state == UPDATER_INSTALL_FAILED)
		snprintf(value, sizeof(value), "TRY AGAIN");
	else
		snprintf(value, sizeof(value), "%s", latest);
	/* (in the menus' capitals) */
	for (index = 0; value[index]; index++)
	{
		if (value[index] >= 'a' && value[index] <= 'z')
			value[index] = (char)(value[index] - 'a' + 'A');
	}
	help_wrapped(text, value, NUMBEROF(text));
	text_set(named(row, "install_update_value", 0), text);
}

#ifdef HALO_PORT_MODERN_LIGHTING
/* a spinner's value shown now (a choice not saved yet), by its setting's
key; NULL if the list has none */
static char const *spinner_value_now(struct widget_instance *list, char const *spinner_name)
{
	struct widget_instance *spinner = named(list, spinner_name, 0);
	struct pc_menu_setting *setting = spinner ? pc_menu_setting_get(spinner->definition_tag_index) : NULL;
	short selected = spinner ? spinner->parameters.list.selected_index : NONE;

	if (!setting || selected < 0 || selected >= setting->value_count)
		return NULL;
	return setting->values[selected];
}

/* Video Setup's MODERN LIGHTING row: what
its list has on (the ray tracing's mode, else GLOW, else OFF): the ray
tracing as its spinner shows it now, the glow as config.toml has it */
static void lighting_link_show(struct widget_instance *list)
{
	struct widget_instance *row = named(list, "op_link_lighting", 0);
	char const *ray_tracing;
	char value[32];
	wchar_t text[32];

	if (!row)
		return;
	ray_tracing = spinner_value_now(list, "ray_tracing_spinner");
	halo_ml_settings_summary_of(ray_tracing ? ray_tracing : config_string("display.ray_tracing"),
		config_string("display.glow"), value, sizeof(value));
	help_wrapped(text, value, NUMBEROF(text));
	text_set(named(row, "link_lighting_value", 0), text);
}
#endif

/* (network_game_globals.c's, as declared below for the lobby) */
void *global_network_game_server_get(void);
void *global_network_game_client_get(void);

/* whether the game may restart into an update now (updater.c): at the main
menu with no network game, hosted or joined. The pregame lobby and the
post-game carnage report are main menu screens too, with the game's server
or client still up: a host restarting there would drop everyone. (Only
plain flags and pointers, safe before the game is up. A Delta party is the
site's, with no connection of its own to drop) */
int updater_restart_allowed(void)
{
	return main_menu_is_active() && !global_network_game_server_get() && !global_network_game_client_get();
}

/* "port update install" (A on INSTALL UPDATE): the screen's changes
written first (the game restarts), and the install begun */
static boolean install_update_begin(struct widget_instance *widget)
{
	settings_each(screen_of(widget), setting_changed_save);
	if (install_update_state(NULL, 0) == UPDATER_INSTALL_DOWNLOADING ||
		install_update_state(NULL, 0) == UPDATER_INSTALL_INSTALLING ||
		install_update_state(NULL, 0) == UPDATER_INSTALL_WAITING || !updater_install_begin())
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return TRUE;
	}
	platform_log("menus: installing the update (Settings > Network Setup > Updates)");
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}
#endif

/* "port settings help": the line of the row chosen (by its label's string:
the buttons' is the first); Network Setup's as its own text, and INSTALL
UPDATE's how its install goes */
static void settings_help(struct widget_instance *list)
{
	struct widget_instance *help = list->parameters.list.extended_description;
	struct widget_instance *row = list->focused_child;
	short index = 0;

	if (!help)
		return;
	if (row && row->child && row->child->type == 1 && strncmp(row->name, "button", 6))
	{
		short label = pc_menu_string_index(row->child->definition_tag_index);

		if (label != NONE)
			index = label + 1;
	}
	if (network_help_list(list))
	{
		long tag_index = tag_loaded('ustr', NETWORK_HELP_STRINGS);
		wchar_t const *string = tag_index != NONE ? unicode_string_list_get_string(tag_index, index) : NULL;
		wchar_t text[NETWORK_HELP_LENGTH];

		ustrncpy(text, string ? string : L"", NETWORK_HELP_LENGTH - 1);
		text[NETWORK_HELP_LENGTH - 1] = 0;
#ifdef MENU_INSTALL_UPDATE
		if (row && !strcmp(row->name, "op_install_update"))
		{
			char line[256];

			if (install_update_state(line, sizeof(line)) != UPDATER_INSTALL_IDLE && line[0])
				help_wrapped(text, line, NETWORK_HELP_LENGTH);
		}
#endif
		text_set_length(help, text, NETWORK_HELP_LENGTH);
		return;
	}
	help->parameters.text_box.string_list_index = index;
#ifdef HALO_PORT_MODERN_LIGHTING
	/* (MODERN LIGHTING's rows: why one can't be on here, in place of its
	help, RAY TRACING: NO RAY TRACING ON THIS GPU and so on) */
	{
		static wchar_t lighting_help[NETWORK_HELP_LENGTH];
		char const *note = NULL;

		if (row && (!strcmp(row->name, "op_ray_tracing") || !strcmp(row->name, "op_rt_quality")))
			note = halo_ml_setting_note("display.ray_tracing");
		/* (MODERN LIGHTING's own row, where its page has no RAY TRACING) */
		else if (row && !strcmp(row->name, "op_link_lighting") && !halo_ml_ray_tracing_shown())
			note = "Glow. Off looks like the Xbox.";
		if (note)
		{
			help_wrapped(lighting_help, note, NUMBEROF(lighting_help));
			ui_widget_port_text_override_set(help, lighting_help);
		}
		else
			ui_widget_port_text_override_set(help, NULL);
	}
#endif
}

/* Video Setup's Resolution and Window Size, in the one row's place
(tools/port_settings.py): the one the display mode shown uses (Window Size
the window's, Resolution fullscreen's and borderless's) is shown, and the
list passes over the other, which takes no focus while it is hidden */
static void video_rows_show(struct widget_instance *list)
{
	struct widget_instance *mode = named(list, "mode_spinner", 0);
	struct widget_instance *resolution = named(list, "op_resolution", 0);
	struct widget_instance *window_size = named(list, "op_window_size", 0);
	struct pc_menu_setting *setting = mode ? pc_menu_setting_get(mode->definition_tag_index) : NULL;
	struct widget_instance *shown, *child;
	short index;

	if (!setting || !resolution || !window_size)
		return;
	index = mode->parameters.list.selected_index;
	shown = index >= 0 && index < setting->value_count && !strcmp(setting->values[index], "windowed") ?
		window_size : resolution;
	resolution->visible = shown == resolution;
	window_size->visible = shown == window_size;
	/* (the focus on the one hidden goes to the one shown: Defaults can
	change the mode while it has it) */
	if (list->focused_child == (shown == resolution ? window_size : resolution))
	{
		for (index = 0, child = list->child; child && child != shown; child = child->next)
			index++;
		list->focused_child = shown;
		list->parameters.list.selected_index = index;
	}
}

/* ---------- the settings screens' nested lists (tools/port_settings.py's
VIEWS): a row of a list (op_link_<view>) opens another list in the same
screen, and B goes back out of it. Each list's rows follow a mark, an empty
widget named view_<view> (view_main for the screen's own); rows before any
mark are in every list, and a mark of several names ("gamepad_buttons") is
in each of them. The rows of the list open are shown in the places their
list gives them, the rest hidden, which the list passes over. Controls
Setup's lists are its devices' and pages', which its two SHOW rows choose
(controls_page_update) */

#define VIEW_NAME_LENGTH 24

/* the nested list open on the settings screen shown ("main": none) */
static char settings_view[VIEW_NAME_LENGTH] = "main";

/* whether a mark's names (view_<name>[_<name>...]) have the view */
static boolean view_mark_has(char const *mark, char const *view)
{
	size_t length = strlen(view);

	mark += 5;
	while (*mark)
	{
		size_t part = strcspn(mark, "_");

		if (part == length && !strncmp(mark, view, length))
			return TRUE;
		mark += part;
		if (*mark == '_')
			mark++;
	}
	return FALSE;
}

static boolean view_mark(struct widget_instance const *widget)
{
	return !strncmp(widget->name, "view_", 5);
}

/* the list of the screen that has marks, else NULL */
static struct widget_instance *views_list(struct widget_instance *widget)
{
	struct widget_instance *child;

	for (child = widget->child; child; child = child->next)
	{
		struct widget_instance *found;

		if (view_mark(child))
			return widget;
		found = views_list(child);
		if (found)
			return found;
	}
	return NULL;
}

/* whether the row is in the view (the rows before any mark are in all) */
static boolean row_in_view(struct widget_instance *list, struct widget_instance *row, char const *view)
{
	struct widget_instance *child;
	struct widget_instance const *mark = NULL;

	for (child = list->child; child && child != row; child = child->next)
	{
		if (view_mark(child))
			mark = child;
	}
	return !mark || view_mark_has(mark->name, view);
}

/* the list's first row shown that takes the focus (else NULL) */
static struct widget_instance *first_row_shown(struct widget_instance *list, short *index)
{
	struct widget_instance *child;

	for (*index = 0, child = list->child; child; child = child->next, (*index)++)
	{
		if (child->visible && !view_mark(child) && child->child)
			return child;
	}
	return NULL;
}

static void focus_widget(struct widget_instance *list, struct widget_instance *row)
{
	struct widget_instance *child;
	short index = 0;

	for (child = list->child; child && child != row; child = child->next)
		index++;
	if (child)
	{
		list->focused_child = child;
		list->parameters.list.selected_index = index;
	}
}

/* A nested list of more rows than fit above the help line (Video Setup's
INTERFACE, sixteen rows) scrolls: only the views tools/port_settings.py
names in "scrolls", listed here (the two must agree). Its rows keep the places the layout gave them, and the window
shown runs from the list's first row to the last that ends above the help
line, the place port_settings.py gives the view's mark; the rows before and after it are put off the screen, where they are
not drawn but still take the focus, and the window follows the row with the
focus. Every other list, and a scrolling one that fits, keeps the places it
was made with. */
#define VIEW_ROWS 128
#define VIEW_OFF_SCREEN 600
static char const *const scrolling_views[] = { "interface" };
static struct widget_instance *view_offsets_list;
static short view_offsets[VIEW_ROWS];
static char view_scrolled[32];
static short view_first;

static boolean view_scrolls(char const *view)
{
	size_t index;

	for (index = 0; index < NUMBEROF(scrolling_views); index++)
	{
		if (!strcmp(view, scrolling_views[index]))
			return TRUE;
	}
	return FALSE;
}

/* the rows' places as the list was made: put back */
static void views_unscroll(struct widget_instance *list)
{
	struct widget_instance *child;
	short index;

	if (view_offsets_list != list)
		return;
	for (index = 0, child = list->child; child && index < VIEW_ROWS; child = child->next, index++)
		child->vertical_offset = view_offsets[index];
	view_first = 0;
}

static void views_scroll(struct widget_instance *list, char const *view)
{
	struct widget_instance *child;
	short index, top = 32767, last = 0, focused = NONE, spacing = 0, bottom = 0, window;

	if (!view_scrolls(view))
	{
		views_unscroll(list);
		return;
	}
	if (view_offsets_list != list)
	{
		view_offsets_list = list;
		for (index = 0, child = list->child; child && index < VIEW_ROWS; child = child->next, index++)
			view_offsets[index] = child->vertical_offset;
		view_scrolled[0] = 0;
	}
	if (strcmp(view_scrolled, view))
	{
		snprintf(view_scrolled, sizeof(view_scrolled), "%s", view);
		view_first = 0;
	}
	/* (the rows shown: their first place, their last, and the one with the
	focus; the window's bottom, the view's mark's place) */
	for (index = 0, child = list->child; child && index < VIEW_ROWS; child = child->next, index++)
	{
		if (view_mark(child))
		{
			if (view_mark_has(child->name, view))
				bottom = MAX(bottom, view_offsets[index]);
			continue;
		}
		if (strncmp(child->name, "op_", 3))
			continue;
		if (!child->visible)
			continue;
		top = MIN(top, view_offsets[index]);
		last = MAX(last, view_offsets[index]);
		if (child == list->focused_child)
			focused = view_offsets[index];
	}
	/* (the rows' spacing: the least step between two shown) */
	for (index = 0, child = list->child; child && index < VIEW_ROWS; child = child->next, index++)
	{
		short step = (short)(view_offsets[index] - top);

		if (child->visible && !view_mark(child) && !strncmp(child->name, "op_", 3) && step > 0 &&
			(!spacing || step < spacing))
		{
			spacing = step;
		}
	}
	if (!spacing || last <= bottom)
	{
		views_unscroll(list);
		return;
	}
	window = (short)((bottom - top) / spacing * spacing);
	if (focused != NONE)
	{
		if (focused < top + view_first * spacing)
			view_first = (short)((focused - top) / spacing);
		else if (focused > top + view_first * spacing + window)
			view_first = (short)((focused - top - window + spacing - 1) / spacing);
	}
	view_first = (short)PIN(view_first, 0, (last - top - window + spacing - 1) / spacing);
	for (index = 0, child = list->child; child && index < VIEW_ROWS; child = child->next, index++)
	{
		short offset = (short)(view_offsets[index] - view_first * spacing);

		if (!child->visible || view_mark(child) || strncmp(child->name, "op_", 3))
			continue;
		if (offset < top)
			offset -= VIEW_OFF_SCREEN;
		else if (offset > top + window)
			offset += VIEW_OFF_SCREEN;
		child->vertical_offset = offset;
	}
}

/* the view's rows shown, the others hidden; the focus, on a row hidden,
to the first shown. And the Chupathingy menus' B prompt: BACK in a nested
list, CANCEL in the screen's own */
static void views_show(struct widget_instance *list, char const *view)
{
	struct widget_instance *child;
	struct widget_instance const *mark = NULL;
	struct widget_instance *screen = screen_of(list);

	for (child = list->child; child; child = child->next)
	{
		if (view_mark(child))
		{
			mark = child;
			child->visible = FALSE;
			continue;
		}
		/* (the rows: the Gearbox menus' button bar is after them) */
		if (!strncmp(child->name, "op_", 3))
			child->visible = !mark || view_mark_has(mark->name, view);
#ifndef HALO_PORT_RAGDOLLS
		/* (RAGDOLLS, in a build without them: configure.py
		--without-ragdolls. The last row of its view, so no gap) */
		if (!strcmp(child->name, "op_ragdolls"))
			child->visible = FALSE;
#endif
		/* (MODERN LIGHTING, ray tracing's: parked until bgfx draws it, its
		settings in config.toml alone. The last row of the main list, so no
		gap) */
		if (!strncmp(child->name, "op_link_lighting", 16))
			child->visible = FALSE;
	}
	views_scroll(list, view);
	if (list->focused_child && !list->focused_child->visible)
	{
		short index;
		struct widget_instance *first = first_row_shown(list, &index);

		if (first)
			focus_widget(list, first);
	}
	if (named(screen, "cancel", 0) && named(screen, "back", 0))
	{
		visible_set(named(screen, "cancel", 0), !strcmp(view, "main"));
		visible_set(named(screen, "back", 0), strcmp(view, "main") != 0);
	}
#ifdef HALO_PORT_MODERN_LIGHTING
	lighting_link_show(list);
#endif
#ifdef MENU_INSTALL_UPDATE
	/* (INSTALL UPDATE, in UPDATES, only with a version to install) */
	install_update_show(list, view);
	if (list->focused_child && !list->focused_child->visible)
	{
		short index;
		struct widget_instance *first = first_row_shown(list, &index);

		if (first)
			focus_widget(list, first);
	}
#endif
}

/* "port settings views init" (the list's created): the screen's own rows */
static boolean settings_views_init(struct widget_instance *list)
{
	/* (debug.menu_open's "...#view=<name>": that nested list open, to look
	at it) */
	char const *debug = strstr(config_string("debug.menu_open"), "#view=");

	snprintf(settings_view, sizeof(settings_view), "%s", debug ? debug + 6 : "main");
	/* (a new list: none of an earlier screen's places, though it may have
	that list's address) */
	view_offsets_list = NULL;
	views_show(list, settings_view);
	if (debug)
	{
		short index;
		struct widget_instance *first = first_row_shown(list, &index);

		if (first)
			focus_widget(list, first);
	}
	return TRUE;
}

/* the row that opens a nested list (op_link_<view>) the widget is, or is
in; else NULL */
static struct widget_instance *view_link(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (!strncmp(widget->name, "op_link_", 8))
			return widget;
	}
	return NULL;
}

/* "port settings view" (A on op_link_<view>): its list opened, the focus
on its first row */
static boolean settings_view_open(struct widget_instance *widget)
{
	struct widget_instance *link = view_link(widget);
	struct widget_instance *list = link ? link->parent : NULL;
	struct widget_instance *first;
	short index;

	if (!list)
		return FALSE;
	snprintf(settings_view, sizeof(settings_view), "%s", link->name + 8);
	views_show(list, settings_view);
	first = first_row_shown(list, &index);
	if (first)
		focus_widget(list, first);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* "port settings back" (B, Back): out of the nested list open, to the row
that opened it; else back from the screen, as B was */
static boolean settings_view_back(struct widget_instance *widget, boolean *widget_deleted)
{
	struct widget_instance *list = views_list(screen_of(widget));

	if (list && strcmp(settings_view, "main"))
	{
		char link[8 + VIEW_NAME_LENGTH];

		snprintf(link, sizeof(link), "op_link_%s", settings_view);
		snprintf(settings_view, sizeof(settings_view), "%s", "main");
		views_show(list, settings_view);
		if (named(list, link, 0))
			focus_widget(list, named(list, link, 0));
		ui_play_audio_feedback_sound(SOUND_BACK);
		return TRUE;
	}
	ui_play_audio_feedback_sound(SOUND_BACK);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* "port settings accept" (the Chupathingy menus' A): on a row that opens a
nested list, opens it; else the settings written and applied, and back
from the screen ("port settings save" with back="true") */
static boolean settings_accept(struct widget_instance *list, boolean *widget_deleted)
{
	if (view_link(list->focused_child))
		return settings_view_open(list->focused_child);
#ifdef MENU_INSTALL_UPDATE
	/* (INSTALL UPDATE installs, and the screen stays: it shows how) */
	if (list->focused_child && !strcmp(list->focused_child->name, "op_install_update"))
		return install_update_begin(list->focused_child);
#endif
	settings_each(screen_of(list), setting_changed_save);
	platform_display_apply();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	ui_widget_port_go_back(list);
	*widget_deleted = TRUE;
	return TRUE;
}

/* the settings of the rows in the view (Defaults' on a screen of nested
lists: the list open's alone) */
static void settings_each_in_view(struct widget_instance *list, char const *view,
	boolean (*visit)(struct widget_instance *spinner, struct pc_menu_setting *setting))
{
	struct widget_instance *row;

	for (row = list->child; row; row = row->next)
	{
		if (!view_mark(row) && row_in_view(list, row, view))
			settings_each(row, visit);
	}
}

/* ---------- Change Color: the profile's colour, from a list of the
game's colours (more than its rows: it scrolls), by the Xbox's names for
its spinner's functions */

#define COLOR_COUNT 18
#define COLOR_ROWS 11

static struct
{
	/* the colour on the first row, and the colour chosen */
	short first;
	short color;
} color_list;

static void color_row_text(short row, wchar_t *text)
{
	string_get("pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\color_edit\\colors_list",
		(short)(color_list.first + row), text);
}

/* "color picker menu initialize": on the profile's colour */
static boolean color_list_initialize(struct widget_instance *list)
{
	struct player_profile *profile = player_ui_get_edit_player_profile();

	if (!profile)
		return FALSE;
	color_list.color = (short)PIN(profile->primary_color_index, 0, COLOR_COUNT - 1);
	color_list.first = (short)PIN(color_list.color - COLOR_ROWS / 2, 0, COLOR_COUNT - COLOR_ROWS);
	focus_row(list, (short)(color_list.color - color_list.first));
	return TRUE;
}

#ifndef HALO_XBOX_CONSOLE
/* (ui_widget.c) whether the pointer moved the menus' focus last */
boolean ui_widget_port_pointer_focused(void);
#endif

/* Whether a list whose focus is on its first or last row moves on: when the
d-pad put it there. The pointer resting there would make it move every
frame, the row under it taking the focus back each time, until the list
ran through all its items; the wheel scrolls it instead. */
static boolean list_scrolls_at_end(void)
{
#ifdef HALO_XBOX_CONSOLE
	return TRUE;
#else
	return !ui_widget_port_pointer_focused();
#endif
}

/* a list of more items than its rows: the row chosen kept off its ends
while there are more past them, the list moving instead; the item chosen,
or NONE (its buttons) */
static short list_scroll(struct widget_instance *list, short *first, short count, short rows)
{
	short row = focused_row(list);

	if (row == rows - 1 && *first + rows < count && list_scrolls_at_end())
	{
		(*first)++;
		focus_row(list, --row);
	}
	else if (row == 0 && *first > 0 && list_scrolls_at_end())
	{
		(*first)--;
		focus_row(list, ++row);
	}
	return row == NONE || row >= rows ? NONE : (short)(*first + row);
}

/* "color picker update": the list scrolled on at its ends, the colour's
name and picture */
static void color_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *widget;
	short color = list_scroll(list, &color_list.first, COLOR_COUNT, COLOR_ROWS);

	if (color != NONE)
		color_list.color = color;
	rows_update(list, COLOR_ROWS, color_row_text);
	if ((widget = named(description, "color_right_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = color_list.color;
	if ((widget = named(description, "color_right_pic", 0)) != NULL)
		widget->animation.current_frame_index = color_list.color;
	profile_name_show(description);
}

/* "color picker select color" */
static boolean color_choose(void)
{
	struct player_profile *profile = player_ui_get_edit_player_profile();

	if (!profile)
		return FALSE;
	profile->primary_color_index = color_list.color;
	return TRUE;
}

/* ---------- Edit Profile Settings: its picture of Gamepad Setup, the
profile's button settings as the Xbox's Controller Setup shows them */

/* the picture's frames (the bitmap's: tools/port_settings.py's
BITMAP_FRAMES): CONTROLS' row's, as the list numbers its rows
(player_profile_edit_select_menu_update_extended_description), and after
the seven rows' (FRAME_ORDERS) the Xbox's five of the button settings */
#define PROFILE_GAMEPAD_FRAME 2
#define PROFILE_FIRST_LAYOUT_FRAME 7

/* "port gamepad layout preview" (the picture's own): on CONTROLS' row, the
edited profile's button settings */
static void profile_gamepad_layout(struct widget_instance *picture)
{
	struct player_profile *profile = player_ui_get_edit_player_profile();
	short frame = picture->animation.current_frame_index;

	if (frame == PROFILE_GAMEPAD_FRAME ||
		(frame >= PROFILE_FIRST_LAYOUT_FRAME && frame < PROFILE_FIRST_LAYOUT_FRAME + _button_preset_bumper_jumper))
	{
		/* (the Xbox's map has a picture for its five layouts: Bumper Jumper's
		and a custom layout's is the plain gamepad's) */
		if (profile && profile->controller_settings.button_preset >= _button_preset_bumper_jumper)
			picture->animation.current_frame_index = PROFILE_GAMEPAD_FRAME;
		else
			picture->animation.current_frame_index = (short)(PROFILE_FIRST_LAYOUT_FRAME +
				(profile && profile->controller_settings.button_preset < _button_preset_bumper_jumper ?
					profile->controller_settings.button_preset : _button_preset_standard));
	}
}

/* the Chupathingy menus' settings picture (port/assets/menus/chupathingy):
a frame for each of its nine rows, then the Xbox's five button settings,
which CONTROLS' row shows for the edited profile. Without ADVANCED SETUP
the rows after it keep their frames and words
(pc_menu_settings_description_index, below) */
#define CHUPATHINGY_FIRST_LAYOUT_FRAME 9

/* ABOUT's row (the picture's frame for it is blank): this build and the
project, in the picture's place (its about_text) */
#define CHUPATHINGY_ABOUT_FRAME 7
#define CHUPATHINGY_ABOUT_LENGTH 512

/* The Chupathingy menus' SETTINGS (chupathingy/settings.xml, the list with
a save_item) without ADVANCED SETUP, ADVANCED SETUP's place the seventh
row: the rows after it are a place higher, so their description's words
and picture are the next ones, the ones they have with it
(ui_widget_game_data_input_functions.c's
player_profile_edit_select_menu_update_extended_description) */
#define CHUPATHINGY_SETUP_PLACE 6

short pc_menu_settings_description_index(struct widget_instance *list_widget, short index)
{
	extern boolean pc_menu_setup_shown(void);
	struct widget_instance *child;

	if (index == NONE || index < CHUPATHINGY_SETUP_PLACE || !list_widget || pc_menu_setup_shown())
		return index;
	for (child = list_widget->child; child && strcmp(child->name, "save_item"); child = child->next)
	{
	}
	return child ? (short)(index + 1) : index;
}

/* (a line's width in the font the draw mode has) */
static short chupathingy_about_width(char const *text, long length)
{
	wchar_t wide[128];
	rectangle2d measure, ink, cursor;
	long index;

	for (index = 0; index < length && index < (long)NUMBEROF(wide) - 1; index++)
		wide[index] = (wchar_t)(unsigned char)text[index];
	wide[index] = 0;
	set_rectangle2d(&measure, 0, 0, SHORT_MAX, SHORT_MAX);
	draw_unicode_string_compute_bounds(&measure, wide, &ink, &cursor);
	return (short)MAX(cursor.x0, ink.x1);
}

/* the about text's first line into line: "Chupathingy <version>", or the
version alone where that would run past the text's right edge (a test
build's or a nightly's long version, "0.9.1-testing.202611122017 (b43619e)":
the description under it names Chupathingy, and the lines after it keep
their room), broken at its spaces ("\r\n", as the menus' strings) if it is
wider still; never inside a word */
static void chupathingy_about_version(struct widget_instance *about, char const *version, char *line, int size)
{
	extern boolean ui_widget_port_text_box_room(struct widget_instance *widget, long *font_index, short *width);
	real_argb_color color = { 1.0f, 1.0f, 1.0f, 1.0f };
	long font_index;
	short width;
	char words[128];
	char *word, *next;
	int length = 0, start = 0;

	snprintf(line, (size_t)size, "Chupathingy %s", version);
	if (!ui_widget_port_text_box_room(about, &font_index, &width))
		return;
	draw_string_set_draw_mode(font_index, NONE, 0, 0, &color);
	if (chupathingy_about_width(line, (long)strlen(line)) <= width)
		return;
	snprintf(words, sizeof(words), "%s", version);
	line[0] = 0;
	for (word = words; word; word = next)
	{
		next = strchr(word, ' ');
		if (next)
			*next++ = 0;
		if (length > start)
		{
			int joined = snprintf(line + length, (size_t)(size - length), " %s", word);

			if (joined < 0 || length + joined >= size)
				break;
			if (chupathingy_about_width(line + start, length + joined - start) <= width)
			{
				length += joined;
				continue;
			}
			line[length] = 0;
			if (length + 2 >= size)
				break;
			line[length++] = '\r';
			line[length++] = '\n';
			start = length;
		}
		length += snprintf(line + length, (size_t)(size - length), "%s", word);
		if (length >= size)
		{
			length = size - 1;
			break;
		}
	}
	line[length] = 0;
}

static void chupathingy_settings_about(struct widget_instance *picture)
{
	extern char const *build_identity_watermark(void);
#ifdef HALO_GAME_BROWSER
	extern char const *build_identity_user_agent(void);
#endif
	struct widget_instance *about = named(picture, "about_text", 0);
	wchar_t wide[CHUPATHINGY_ABOUT_LENGTH];
	char text[CHUPATHINGY_ABOUT_LENGTH], version[64], platform[64], first[160];
	char const *watermark, *agent, *open, *close, *notice;
	long index;

	if (!about)
		return;
	if (picture->animation.current_frame_index != CHUPATHINGY_ABOUT_FRAME)
	{
		text_set_length(about, L"", CHUPATHINGY_ABOUT_LENGTH);
		return;
	}
	/* (lines end in "\r\n", as the menus' strings do; the version and
	commit, without an update's notice after them; the platform as the
	build's requests name it, "ChupathingyCE/0.9.0 (macOS arm64)", where
	it makes them) */
	watermark = build_identity_watermark();
	notice = strstr(watermark, " - ");
	snprintf(version, sizeof(version), "%.*s", notice ? (int)(notice - watermark) : (int)strlen(watermark), watermark);
#ifdef HALO_GAME_BROWSER
	agent = build_identity_user_agent();
#else
	agent = "";
#endif
	open = strchr(agent, '(');
	close = open ? strchr(open, ')') : NULL;
	if (open && close)
		snprintf(platform, sizeof(platform), "%.*s, %d-bit", (int)(close - open - 1), open + 1, (int)sizeof(void *) * 8);
	else
		snprintf(platform, sizeof(platform), "%d-bit", (int)sizeof(void *) * 8);
	chupathingy_about_version(about, version, first, sizeof(first));
	snprintf(text, sizeof(text),
		"%s\r\n"
		"%s\r\n"
		"\r\n"
		"By Milenko and contributors.\r\n"
		"\r\n"
		"A fan-made port of the Halo: Combat\r\n"
		"Evolved decompilation. Not affiliated\r\n"
		"with Microsoft or Bungie.\r\n"
		"\r\n"
		"Free software under the GPL-3.0.\r\n"
		"stats.chupathingy.org\r\n"
		"github.com/ChupathingyCE/chupathingyce",
		first, platform);
	for (index = 0; text[index] && index < CHUPATHINGY_ABOUT_LENGTH - 1; index++)
		wide[index] = (wchar_t)(unsigned char)text[index];
	wide[index] = 0;
	text_set_length(about, wide, CHUPATHINGY_ABOUT_LENGTH);
}

/* ---------- the Chupathingy menus' SETTINGS on the overlay (menu_settings.c)

What the widgets above give SETTINGS' picture and its rows, for the screen
drawn on the overlay: ABOUT's words (its lines broken with "\n", the
version's line whole: the overlay breaks a line too wide), the picture's
frame for CONTROLS' row (the edited profile's button settings), and SAVE
CHANGES. */
void pc_menu_settings_about_text(char *text, int size)
{
	extern char const *build_identity_watermark(void);
#ifdef HALO_GAME_BROWSER
	extern char const *build_identity_user_agent(void);
#endif
	char version[64], platform[64];
	char const *watermark, *agent, *open, *close, *notice;

	watermark = build_identity_watermark();
	notice = strstr(watermark, " - ");
	snprintf(version, sizeof(version), "%.*s", notice ? (int)(notice - watermark) : (int)strlen(watermark), watermark);
#ifdef HALO_GAME_BROWSER
	agent = build_identity_user_agent();
#else
	agent = "";
#endif
	open = strchr(agent, '(');
	close = open ? strchr(open, ')') : NULL;
	if (open && close)
		snprintf(platform, sizeof(platform), "%.*s, %d-bit", (int)(close - open - 1), open + 1, (int)sizeof(void *) * 8);
	else
		snprintf(platform, sizeof(platform), "%d-bit", (int)sizeof(void *) * 8);
	snprintf(text, (size_t)size,
		"Chupathingy %s\n"
		"%s\n"
		"\n"
		"By Milenko and contributors.\n"
		"\n"
		"A fan-made port of the Halo: Combat\n"
		"Evolved decompilation. Not affiliated\n"
		"with Microsoft or Bungie.\n"
		"\n"
		"Free software under the GPL-3.0.\n"
		"stats.chupathingy.org\n"
		"github.com/ChupathingyCE/chupathingyce",
		version, platform);
}

short pc_menu_settings_gamepad_frame(void)
{
	struct player_profile *profile = player_ui_get_edit_player_profile();

	if (profile && profile->controller_settings.button_preset >= _button_preset_bumper_jumper)
		return PROFILE_GAMEPAD_FRAME;
	return (short)(CHUPATHINGY_FIRST_LAYOUT_FRAME + (profile ? profile->controller_settings.button_preset :
		_button_preset_standard));
}

/* SAVE CHANGES (as "player profile save changes"): 1 saved (the saving
screen follows), 0 nothing changed (editing ended), -1 it couldn't be saved
(the error sound played, editing goes on) */
short pc_menu_settings_save(void)
{
	if (player_ui_edit_profile_is_dirty())
	{
		if (profile_save_edited())
			return 1;
		platform_log("menus: could not save the profile's changes");
		campaign_fail();
		return -1;
	}
	player_ui_end_editing_profile();
	return 0;
}

/* "chupathingy settings picture" (the picture's own) */
static void chupathingy_settings_picture(struct widget_instance *picture)
{
	extern boolean pc_menu_setup_shown(void);
	struct player_profile *profile = player_ui_get_edit_player_profile();

	chupathingy_settings_about(picture);
	if (picture->animation.current_frame_index == PROFILE_GAMEPAD_FRAME)
	{
		if (profile && profile->controller_settings.button_preset >= _button_preset_bumper_jumper)
			picture->animation.current_frame_index = PROFILE_GAMEPAD_FRAME;
		else
			picture->animation.current_frame_index = (short)(CHUPATHINGY_FIRST_LAYOUT_FRAME +
				(profile && profile->controller_settings.button_preset < _button_preset_bumper_jumper ?
					profile->controller_settings.button_preset : _button_preset_standard));
	}
}

#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
/* ---------- the Chupathingy main menu's logo, taped over (duct_tape_logo.h):
the Konami code on the main menu swaps it, display.duct_tape_logo keeps it */

#define DUCT_TAPE_LOGO_SETTING "display.duct_tape_logo"
/* (the menus' cursor sound: ui_widget.c's _ui_audio_feedback_cursor) */
#define SOUND_CURSOR 1

int config_write_boolean(char const *name, int value);
/* (xinput_sdl.c's: halo_keyboard.h) */
unsigned long halo_keyboard_menu_letters(void);

static struct konami_code konami_code;
static struct duct_tape_logo duct_tape_logo;
static boolean duct_tape_logo_read;
/* the keyboard's B and A, down last frame */
static boolean konami_keys_down[2];

static void duct_tape_logo_first_read(void)
{
	if (!duct_tape_logo_read)
	{
		duct_tape_logo_reset(&duct_tape_logo, config_boolean(DUCT_TAPE_LOGO_SETTING));
		duct_tape_logo_read = TRUE;
	}
}

/* a press in, from a controller or the keyboard: whether the menus should
not get it */
static boolean konami_press(int press)
{
	boolean swallowed = (boolean)konami_code_swallows(&konami_code, press);

	if (konami_code_feed(&konami_code, press))
	{
		int shown;

		duct_tape_logo_first_read();
		shown = duct_tape_logo_toggle(&duct_tape_logo, system_milliseconds());
		if (!config_write_boolean(DUCT_TAPE_LOGO_SETTING, shown))
			platform_log("menus: could not write %s to config.toml", DUCT_TAPE_LOGO_SETTING);
	}
	return swallowed;
}

/* (ui_widget.c: each event on the Chupathingy main menu) a controller's
button, first pressed (value 1; held, it counts once): whether the menus
should not get it. The sticks count for nothing either way */
boolean pc_menu_konami_event(boolean button, short index, short value)
{
	int press;

	if (!button || value != 1)
		return FALSE;
	switch (index)
	{
	case _gamepad_binary_button_dpad_up: press = _konami_up; break;
	case _gamepad_binary_button_dpad_down: press = _konami_down; break;
	case _gamepad_binary_button_dpad_left: press = _konami_left; break;
	case _gamepad_binary_button_dpad_right: press = _konami_right; break;
	case _gamepad_analog_button_b: press = _konami_b; break;
	case _gamepad_analog_button_a: press = _konami_a; break;
	default: press = _konami_other; break;
	}
	return konami_press(press);
}

/* (ui_widget.c: each frame of the Chupathingy main menu) the keyboard's B
and A keys, as letters (halo_keyboard_menu_letters; Escape and Enter come
as the controller's B and A, through pc_menu_konami_event) */
void pc_menu_konami_keys(void)
{
	static char const letters[2] = { 'B', 'A' };
	static int const presses[2] = { _konami_b, _konami_a };
	unsigned long held = halo_keyboard_menu_letters();
	int index;

	for (index = 0; index < 2; index++)
	{
		boolean down = (held & (1UL << (letters[index] - 'A'))) != 0;

		if (down && !konami_keys_down[index])
			konami_press(presses[index]);
		konami_keys_down[index] = down;
	}
}

/* "port duct tape logo" (the logo's own: its Halo logo and the tape over
it): the tape shown or not, and the swap's build-up */
static void duct_tape_logo_update(struct widget_instance *logo)
{
	struct widget_instance *halo = named(logo, "main_menu_logo_halo", 0);
	struct widget_instance *tape = named(logo, "main_menu_logo_tape", 0);
	int frame, drop;

	if (!halo || !tape)
		return;
	duct_tape_logo_first_read();
	duct_tape_logo_sync(&duct_tape_logo, config_boolean(DUCT_TAPE_LOGO_SETTING));
	if (duct_tape_logo_step(&duct_tape_logo, system_milliseconds(), &frame, &drop))
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	tape->visible = frame == DUCT_TAPE_LOGO_TAPE_FRAME;
	halo->vertical_offset = (short)drop;
	tape->vertical_offset = (short)drop;
}

/* the same for the main menu drawn on the overlay (menu_main.c): whether
the tape shows, and how far the logo drops */
boolean pc_menu_duct_tape_logo(int *drop)
{
	int frame;

	duct_tape_logo_first_read();
	duct_tape_logo_sync(&duct_tape_logo, config_boolean(DUCT_TAPE_LOGO_SETTING));
	if (duct_tape_logo_step(&duct_tape_logo, system_milliseconds(), &frame, drop))
		ui_play_audio_feedback_sound(SOUND_CURSOR);
	return frame == DUCT_TAPE_LOGO_TAPE_FRAME;
}
#endif

/* ---------- Profiles: the player profiles, and a row to make one (as the
PC version's list has them, but by the Xbox's names for its spinner's
functions); choosing one makes it player 1's, the profile the campaign and
Settings use; deleting one asks first */

#define PROFILE_ROWS 11
#define PROFILE_DEFAULT_BIT 0x40000000UL

static struct
{
	long indices[MAXIMUM_PROFILES];
	struct player_profile profiles[MAXIMUM_PROFILES];
	/* the profiles; the row after them makes a new one */
	short count;
	short first;
	short chosen;
	long to_delete;
	/* the list shown (its rows' A: profile_list_delta_chosen) */
	struct widget_instance const *list;
} profile_list;

/* Delta Profile's row, after Create New Profile: the Chupathingy menus', with
a game list (display.delta_profile) */
static boolean profile_list_delta_row(void)
{
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	extern boolean pc_menus_chupathingy(void);

	return pc_menus_chupathingy() && profile_screen_available();
#else
	return FALSE;
#endif
}

#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
static void profile_delta_card(struct widget_instance *description, boolean delta_row);
#endif

/* the profiles, read again when they are not those read last */
static void profile_list_read(boolean always)
{
	long indices[MAXIMUM_PROFILES];
	word count = MAXIMUM_PROFILES;
	short index, valid = 0;

	player_profiles_enumerate_available_to_local_player_index(NONE, &count, indices, FALSE);
	for (index = 0; index < (short)count; index++)
	{
		if ((unsigned long)indices[index] & PROFILE_VALID_BIT)
			indices[valid++] = indices[index];
	}
	if (!always && valid == profile_list.count &&
		!memcmp(indices, profile_list.indices, valid * sizeof(indices[0])))
	{
		return;
	}
	profile_list.count = 0;
	for (index = 0; index < valid; index++)
	{
		if (player_profile_get(indices[index], &profile_list.profiles[profile_list.count]))
			profile_list.indices[profile_list.count++] = indices[index];
	}
	profile_list.chosen = (short)PIN(profile_list.chosen, 0, profile_list.count);
}

static short profile_list_items(void)
{
	return (short)(profile_list.count + 1 + (profile_list_delta_row() ? 1 : 0));
}

static short profile_list_rows(void)
{
	return (short)MIN(profile_list_items(), PROFILE_ROWS);
}

/* "player profile list initialize": on player 1's profile */
static boolean profile_list_initialize(struct widget_instance *list)
{
	long active = player_ui_get_active_player_profile_index(0);
	short index;

	profile_list_read(TRUE);
	if (active == NONE)
		active = player_ui_get_player1_last_used_profile_index();
	profile_list.chosen = 0;
	for (index = 0; index < profile_list.count; index++)
	{
		if (profile_list.indices[index] == active)
			profile_list.chosen = index;
	}
	profile_list.first = (short)PIN(profile_list.chosen - PROFILE_ROWS / 2, 0,
		MAX(0, profile_list_items() - PROFILE_ROWS));
	focus_row(list, (short)(profile_list.chosen - profile_list.first));
	return TRUE;
}

static void profile_row_text(short row, wchar_t *text)
{
	short item = (short)(profile_list.first + row);

	if (item < profile_list.count)
	{
		ustrncpy(text, profile_list.profiles[item].player_name, MAXIMUM_PLAYER_PROFILE_NAME_LENGTH);
		text[MAXIMUM_PLAYER_PROFILE_NAME_LENGTH] = 0;
	}
	else if (item > profile_list.count)
		ustrncpy(text, L"DELTA", ROW_TEXT_LENGTH);
	else
	{
		extern boolean pc_menus_chupathingy(void);

		/* (the Chupathingy menus' list is narrower: chupathingy/profiles.xml) */
		if (pc_menus_chupathingy())
			string_get("pc\\chupathingy\\profiles\\new_row", 0, text);
		else
			string_get("pc\\main_menu\\player_profiles_select\\profile_description_labels", 4, text);
	}
}

static void visible_set(struct widget_instance *widget, boolean visible)
{
	if (widget)
		widget->visible = visible;
}

/* "3wide player profile list update": the rows, and the profile chosen:
its name, colour, current level, best difficulty and controls */
static void profile_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *widget;
	short item;
	boolean profile;

	profile_list_read(FALSE);
	profile_list.list = list;
	item = list_scroll(list, &profile_list.first, profile_list_items(), profile_list_rows());
	if (item != NONE)
		profile_list.chosen = item;
	rows_update(list, profile_list_rows(), profile_row_text);
	profile = profile_list.chosen < profile_list.count;
	/* (the panel's header: the kind of profile, Halo's or Delta's) */
	text_set(named(description, "kind", 0), profile_list.chosen > profile_list.count ? L"DELTA" : L"HALO PROFILE");
	text_set(named(description, "player_profile_right_name", 0),
		profile ? profile_list.profiles[profile_list.chosen].player_name : L"");
	visible_set(named(description, "empty_profile_slot_text", 0), !profile && profile_list.chosen == profile_list.count);
	visible_set(named(description, "qtr_screen_profile_color_pic", 0), profile);
	visible_set(named(description, "current_level_label", 0), profile);
	visible_set(named(description, "current_level", 0), profile);
	visible_set(named(description, "joystick_controls_label", 0), profile);
	visible_set(named(description, "joystick_controls", 0), profile);
	visible_set(named(description, "skill_level_label", 0), FALSE);
	visible_set(named(description, "skill_level", 0), FALSE);
	if (profile)
	{
		struct player_profile *chosen = &profile_list.profiles[profile_list.chosen];
		short level, difficulty;

		if ((widget = named(description, "qtr_screen_profile_color_pic", 0)) != NULL)
			widget->animation.current_frame_index = (short)PIN(chosen->primary_color_index, 0, COLOR_COUNT - 1);
		if ((widget = named(description, "current_level", 0)) != NULL)
		{
			widget->parameters.text_box.string_list_index =
				(short)PIN(chosen->last_single_player_map_played, 0, NUMBER_OF_SINGLE_PLAYER_LEVELS - 1);
		}
		if ((widget = named(description, "joystick_controls", 0)) != NULL)
			widget->parameters.text_box.string_list_index = chosen->controller_settings.invert_look ? 1 : 0;
		player_profile_get_highest_completed_solo_level(chosen, &level, &difficulty);
		if (level != NONE && (widget = named(description, "skill_level", 0)) != NULL)
		{
			widget->parameters.text_box.string_list_index = difficulty;
			widget->visible = TRUE;
			visible_set(named(description, "skill_level_label", 0), TRUE);
		}
	}
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	profile_delta_card(description, profile_list.chosen > profile_list.count);
	/* (Gearbox's DELTA button, with a game list) */
	visible_set(named(list, "profile_manager_button_delta", 0), profile_screen_available());
#endif
	profile_name_show(description);
}

/* "profile manager select": the profile chosen made player 1's (and the
one used last); FALSE for the row that makes one (its handler then asks) */
static boolean profile_choose(short controller)
{
	struct player_profile profile;

	if (profile_list.chosen >= profile_list.count ||
		!player_profile_get(profile_list.indices[profile_list.chosen], &profile))
	{
		return FALSE;
	}
	player_ui_set_active_player_profile(0, profile_list.indices[profile_list.chosen], &profile);
	player_ui_set_single_player_local_player_controller(0, controller);
	player_ui_remember_player1_profile(TRUE);
	return TRUE;
}

/* "request del player profile" (before its question) */
static boolean profile_delete_request(void)
{
	if (profile_list.chosen >= profile_list.count)
		return campaign_fail();
	profile_list.to_delete = profile_list.indices[profile_list.chosen];
	return TRUE;
}

/* "final del player profile" (its OK): deleted, and if it was player 1's,
the first left is */
static boolean profile_delete(void)
{
	long index = profile_list.to_delete;
	boolean active = index == player_ui_get_active_player_profile_index(0);

	profile_list.to_delete = NONE;
	if (index == NONE || ((unsigned long)index & PROFILE_DEFAULT_BIT))
		return campaign_fail();
	player_profile_delete(index);
	profile_list_read(TRUE);
	if (active)
	{
		struct player_profile profile;

		if (profile_list.count && player_profile_get(profile_list.indices[0], &profile))
		{
			player_ui_set_active_player_profile(0, profile_list.indices[0], &profile);
			player_ui_remember_player1_profile(TRUE);
		}
		else
		{
			memset(&profile, 0, sizeof(profile));
			player_ui_set_active_player_profile(0, NONE, &profile);
		}
	}
	return TRUE;
}

/* ---------- Co-op: the campaign for two players on this machine, in split
screen (the Xbox's Cooperative Play, which the PC version has not):
Multiplayer's CO-OP CAMPAIGN ("port coop begin"), player 2's profile, chosen
with player 2's controller ("port coop player 2"), then New Game's levels
(those either has reached) and difficulty, with either player's controller
(ui_widget.c, widget_takes_events_of_controller). The main menu and
Multiplayer go back to one player (main_menu_initialize,
multiplayer_type_menu_initialize).
With one gamepad, it is player 2's (pc_menu_split_players) */

/* "port coop begin": two players, player 1 on its profile (campaign_profile)
and the controller that chose co-op */
static boolean coop_begin(short controller)
{
	struct player_profile profile;

	player_spawn_count = 1;
	player_ui_reset_single_player_local_player_controllers();
	if (!campaign_profile(controller, &profile))
		return campaign_fail();
	player_spawn_count = 2;
	return TRUE;
}

/* "port coop player 2 list initialize": on player 2's profile, else the first
that is not player 1's */
static boolean coop_player2_list_initialize(struct widget_instance *list)
{
	long player1 = player_ui_get_active_player_profile_index(0);
	long player2 = player_ui_get_active_player_profile_index(1);
	short index;

	profile_list_read(TRUE);
	profile_list.chosen = 0;
	for (index = profile_list.count - 1; index >= 0; index--)
	{
		if (profile_list.indices[index] != player1)
			profile_list.chosen = index;
	}
	for (index = 0; index < profile_list.count && player2 != NONE; index++)
	{
		if (profile_list.indices[index] == player2)
			profile_list.chosen = index;
	}
	profile_list.first = (short)PIN(profile_list.chosen - PROFILE_ROWS / 2, 0,
		MAX(0, profile_list.count + 1 - PROFILE_ROWS));
	focus_row(list, (short)(profile_list.chosen - profile_list.first));
	return TRUE;
}

/* "port coop player 2": the profile chosen made player 2's, on the controller
that chose it, which must not be player 1's */
static boolean coop_player2_choose(short controller)
{
	struct player_profile profile;

	if (player_spawn_count < 2 || profile_list.chosen >= profile_list.count ||
		!player_profile_get(profile_list.indices[profile_list.chosen], &profile))
	{
		return campaign_fail();
	}
	if (controller == player_ui_get_single_player_local_player_controller(0))
	{
		display_error_text_deferred(L"Player 2: choose with\r\nyour own controller.",
			NONE);
		return campaign_fail();
	}
	player_ui_set_single_player_local_player_controller(1, controller);
	player_ui_set_active_player_profile(1, profile_list.indices[profile_list.chosen], &profile);
	return TRUE;
}

/* the Multiplayer menu's ONLINE CO-OP (ui_widget.c): network co-op, through
the host flow Online Games' CREATE GAME opens (Select Map, GAME SETUP, the
lobby), with Select Map on the campaign's levels alone, the first chosen
(ui_widget_port_map_select_over_coop: the Multiplayer menu on ONLINE CO-OP
under it). #1252 */
boolean pc_menus_coop_online(void)
{
	/* (not on the original Xbox, which hosts no network co-op: Delta's
	platform policy, xbox_coop.c) */
#if defined(HALO_GAME_BROWSER) && !defined(HALO_XBOX_CONSOLE)
	boolean browser_screen_create_coop_game(void);

	if (browser_screen_create_coop_game())
		return TRUE;
#endif
	return campaign_fail();
}

/* ---------- Controls Setup: the keyboard and mouse's controls
(port/linux/include/halo_keyboard.h), shown a group at a time, two
bindings each */

#define CONTROL_BINDINGS 2
#define CONTROL_ROWS 9
#define CONTROL_NAME_LENGTH 32

static struct
{
	char const *setting;
	wchar_t const *label;
	short group;
} const controls[] =
{
	{ "controls.move_forward", L"MOVE FORWARD", 0 },
	{ "controls.move_backward", L"MOVE BACKWARD", 0 },
	{ "controls.strafe_left", L"STRAFE LEFT", 0 },
	{ "controls.strafe_right", L"STRAFE RIGHT", 0 },
	{ "controls.jump", L"JUMP", 0 },
	{ "controls.crouch", L"CROUCH", 0 },
	{ "controls.walk", L"WALK", 0 },
	{ "controls.fire", L"FIRE", 1 },
	{ "controls.throw_grenade", L"THROW GRENADE", 1 },
	{ "controls.vehicle_secondary_fire", L"VEHICLE ALT FIRE", 1 },
	{ "controls.melee", L"MELEE", 1 },
	{ "controls.reload", L"RELOAD", 1 },
	{ "controls.zoom", L"ZOOM", 1 },
	{ "controls.switch_weapon", L"SWITCH WEAPON", 1 },
	{ "controls.switch_grenade", L"SWITCH GRENADE", 1 },
	{ "controls.action", L"ACTION", 2 },
	{ "controls.flashlight", L"FLASHLIGHT", 2 },
	{ "controls.scoreboard", L"SHOW SCORES", 2 },
	{ "controls.pause", L"PAUSE MENU", 2 },
	{ "controls.chat_all", L"CHAT", 2 },
	{ "controls.chat_team", L"TEAM CHAT", 2 },
	{ "controls.chat_log", L"CHAT LOG", 2 },
	{ "controls.push_to_talk", L"PUSH TO TALK", 2 },
	{ "controls.voice_channel", L"VOICE CHANNEL", 2 },
};

static struct
{
	/* the bindings shown, until OK writes them */
	char bindings[NUMBEROF(controls)][CONTROL_BINDINGS][CONTROL_NAME_LENGTH];
	/* the binding left and right choose, and the one being set */
	short slot;
	short capturing_control;
	short capturing_slot;
} controls_screen = { { { { 0 } } }, 0, NONE, 0 };

/* a setting's bindings ("Left Ctrl, C") into the control's */
static void control_bindings_read(short control, char const *text)
{
	short slot;

	for (slot = 0; slot < CONTROL_BINDINGS; slot++)
	{
		char *binding = controls_screen.bindings[control][slot];
		unsigned int length;

		while (*text == ' ' || *text == ',')
			text++;
		length = (unsigned int)strcspn(text, ",");
		if (length >= CONTROL_NAME_LENGTH)
			length = CONTROL_NAME_LENGTH - 1;
		memcpy(binding, text, length);
		binding[length] = 0;
		while (length && binding[length - 1] == ' ')
			binding[--length] = 0;
		text += strcspn(text, ",");
	}
}

static void control_bindings_text(short control, char *text, unsigned int size)
{
	char const *first = controls_screen.bindings[control][0];
	char const *second = controls_screen.bindings[control][1];

	snprintf(text, size, "%s%s%s", *first ? first : second, *first && *second ? ", " : "", *first ? second : "");
}

/* "controls screen init" (and "controls screen defaults": the defaults) */
static boolean controls_load(boolean defaults)
{
	short control;

	for (control = 0; control < NUMBEROF(controls); control++)
	{
		char text[128];

		if (defaults)
			config_default(controls[control].setting, text, sizeof(text));
		else
			snprintf(text, sizeof(text), "%s", config_string(controls[control].setting));
		control_bindings_read(control, text);
	}
	controls_screen.capturing_control = NONE;
	return TRUE;
}

/* "controls screen change set" (OK) */
static boolean controls_save(void)
{
	short control;
	boolean result = TRUE;

	for (control = 0; control < NUMBEROF(controls); control++)
	{
		char text[128];

		control_bindings_text(control, text, sizeof(text));
		if (strcmp(text, config_string(controls[control].setting)))
		{
			if (config_write(controls[control].setting, text))
				platform_log("menus: %s = %s", controls[control].setting, text);
			else
				result = FALSE;
		}
	}
	return result;
}

static struct widget_instance *control_row(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (!strncmp(widget->name, "op_command_", 11))
			return widget;
	}
	return NULL;
}

/* the control on the row (op_command_<n>) in the group shown, else NONE */
static short control_of_row(struct widget_instance *row, short group)
{
	short wanted = row ? (short)(atoi(row->name + 11) - 1) : NONE;
	short control;

	for (control = 0; control < NUMBEROF(controls) && wanted >= 0; control++)
	{
		if (controls[control].group == group && wanted-- == 0)
			return control;
	}
	return NONE;
}

static short controls_group(struct widget_instance *screen)
{
	struct widget_instance *spinner = named(screen, "group_spinner", 0);

	return spinner ? spinner->parameters.list.selected_index : 0;
}

/* "controls begin binding" (A on a row): the next key or button pressed */
static boolean control_capture_begin(struct widget_instance *widget)
{
	short control = control_of_row(control_row(widget), controls_group(screen_of(widget)));

	if (control == NONE)
		return FALSE;
#ifndef HALO_XBOX_CONSOLE
	/* (a click on a row's binding sets that one: the second's column starts
	at 410 of the menus' 640, its row's 356 in the list's at 54) */
	{
		extern short ui_widget_port_item_click_x(void);
		short click_x = ui_widget_port_item_click_x();

		if (click_x != NONE && click_x >= 254)
			controls_screen.slot = click_x >= 408;
	}
#endif
	controls_screen.capturing_control = control;
	controls_screen.capturing_slot = controls_screen.slot;
	platform_binding_capture_begin();
	return TRUE;
}

/* the key or button taken (then bound to no other control), or cleared */
static void control_capture_poll(void)
{
	short control = controls_screen.capturing_control;
	short slot = controls_screen.capturing_slot;
	int input = -1;
	int result;

	if (control == NONE || !(result = platform_binding_capture_poll(&input)))
		return;
	controls_screen.capturing_control = NONE;
	if (result == 1)
	{
		char name[CONTROL_NAME_LENGTH], old[CONTROL_NAME_LENGTH];
		short other, other_slot;

		halo_input_name(input, name, sizeof(name));
		if (!*name)
			return;
		/* (a key another control has takes this one's old key: swapped, never
		dropped) */
		snprintf(old, sizeof(old), "%s", controls_screen.bindings[control][slot]);
		for (other = 0; other < NUMBEROF(controls); other++)
		{
			for (other_slot = 0; other_slot < CONTROL_BINDINGS; other_slot++)
			{
				if ((other != control || other_slot != slot) &&
					!_stricmp(controls_screen.bindings[other][other_slot], name))
				{
					snprintf(controls_screen.bindings[other][other_slot], CONTROL_NAME_LENGTH, "%s", old);
				}
			}
		}
		snprintf(controls_screen.bindings[control][slot], CONTROL_NAME_LENGTH, "%s", name);
	}
	else if (result == 2)
	{
		controls_screen.bindings[control][slot][0] = 0;
	}
	else
		return;
	/* (written at once, as the controller's buttons are: B, which leaves the
	screen, keeps the keys set, and the game uses them now) */
	controls_save();
}

/* "controls update menu": the group's rows, their bindings (the one left
and right choose marked on the row chosen), and the help */
static void controls_update(struct widget_instance *list)
{
	short group = controls_group(list);
	struct widget_instance *row;
	struct widget_instance *focused_row = control_row(list->focused_child);

	control_capture_poll();
	for (row = list->child; row; row = row->next)
	{
		short control = control_of_row(row, group);
		short slot;

		if (strncmp(row->name, "op_command_", 11))
			continue;
		row->visible = control != NONE;
		if (control == NONE)
		{
			if (row == focused_row)
				focus_row(list, 0);
			continue;
		}
		text_set(named(row, "command_label", 0), controls[control].label);
		for (slot = 0; slot < CONTROL_BINDINGS; slot++)
		{
			char const *binding = controls_screen.bindings[control][slot];
			wchar_t text[ROW_TEXT_LENGTH];
			char name[CONTROL_NAME_LENGTH];
			char shown[64];
			short index;

			/* (the key as the keyboard's layout labels it: xinput_sdl.c) */
			if (*binding)
				halo_input_shown_name(binding, name, sizeof(name));
			else
				snprintf(name, sizeof(name), "%s", "-");
			if (controls_screen.capturing_control == control && controls_screen.capturing_slot == slot)
				snprintf(shown, sizeof(shown), "%s", "PRESS A KEY");
			else if (row == focused_row && controls_screen.slot == slot)
				snprintf(shown, sizeof(shown), "> %s <", name);
			else
				snprintf(shown, sizeof(shown), "%s", name);
			for (index = 0; shown[index] && index < ROW_TEXT_LENGTH - 1; index++)
				text[index] = (wchar_t)(unsigned char)shown[index];
			text[index] = 0;
			text_set(named(row, "command_binding", slot), text);
		}
	}
	if (list->parameters.list.extended_description)
	{
		list->parameters.list.extended_description->parameters.text_box.string_list_index =
			controls_screen.capturing_control != NONE ? 2 : focused_row ? 1 : 0;
	}
}

/* ---------- Controller Buttons (Controls Setup's BUTTONS, its controller's
page: tools/port_settings.py's CONTROLS_SCREEN): the controller's button
layout, and each action's button. A on an action
takes the next button pressed on a controller (Start or Back cancel), shows
the swap it makes (the action that had that button takes the old one) in
the two rows and the help, and A confirms it (B cancels). That makes the
layout Custom: config.toml keeps it (controls.controller_layout), the
profile names it (button_preset, saved at once: player_ui.c), and the HUD's
and menus' prompts follow it. While a button is asked for, the menus take
no input (pc_menu_controller_capture, from ui_widget.c) */

#ifndef HALO_CONSOLE_NO_CONTROLS

#define BUTTON_ROWS 10
#define HELP_TEXT_LENGTH 192

/* the actions of the rows op_button_1 on */
static short const button_row_actions[BUTTON_ROWS] =
{
	CONTROLLER_ACTION_FIRE, CONTROLLER_ACTION_GRENADE, CONTROLLER_ACTION_MELEE, CONTROLLER_ACTION_JUMP,
	CONTROLLER_ACTION_ACTION, CONTROLLER_ACTION_SWITCH_WEAPON, CONTROLLER_ACTION_SWITCH_GRENADE,
	CONTROLLER_ACTION_FLASHLIGHT, CONTROLLER_ACTION_CROUCH, CONTROLLER_ACTION_ZOOM,
};

/* asking for a button: none; waiting for every button to be let go, then
for one pressed; for it to be let go, then A or B */
enum
{
	_capture_none,
	_capture_release,
	_capture_wait,
	_capture_confirm_release,
	_capture_confirm,
};

static struct
{
	short local_player;
	short button_preset;
	short joystick_preset;
	unsigned char layout[CONTROLLER_ACTION_COUNT];
	int kind;
	char pad_name[64];
	short capture;
	short action;
	short button;
	unsigned long capture_time;
	/* the layout was made Custom by a swap, not by the spinner, which is
	then turned to it (controller_update) */
	boolean spinner_follows;
} controller_screen = { 0, 0, 0, { 0 }, -1, "", _capture_none, 0, NONE, 0, FALSE };

/* the player's layouts and controller, as they are now */
static void controller_read(void)
{
	player_ui_get_local_player_layouts(controller_screen.local_player, &controller_screen.button_preset,
		&controller_screen.joystick_preset);
	controller_layout_preset(controller_screen.button_preset, config_string("controls.controller_layout"),
		controller_screen.layout);
	controller_screen.kind = platform_gamepad_describe(-1, controller_screen.pad_name, sizeof(controller_screen.pad_name));
}

/* "controller screen init" */
static boolean controller_screen_init(struct widget_instance *widget)
{
	struct widget_instance *spinner;

	controller_screen.local_player = widget->local_player_index >= 0 &&
		widget->local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ? widget->local_player_index : 0;
	controller_screen.capture = _capture_none;
	controller_read();
	spinner = named(screen_of(widget), "layout_spinner", 0);
	if (spinner && controller_screen.button_preset < spinner->parameters.list.number_of_items)
		spinner->parameters.list.selected_index = controller_screen.button_preset;
	/* (debug.menu_open's "...#rebind": MELEE asked for, LT pressed, to look at it) */
	{
		static boolean shown;
		char const *open = config_string("debug.menu_open");
		size_t length = strlen(open);

		if (!shown && length > 7 && !strcmp(open + length - 7, "#rebind"))
		{
			shown = TRUE;
			controller_screen.action = CONTROLLER_ACTION_MELEE;
			controller_screen.button = CONTROLLER_BUTTON_LEFT_TRIGGER;
			controller_screen.capture = _capture_confirm;
			controller_screen.capture_time = system_milliseconds();
		}
	}
	return TRUE;
}

/* "controller screen defaults": the default layout (Custom keeps its buttons) */
static boolean controller_screen_defaults(struct widget_instance *widget)
{
	struct widget_instance *spinner = named(screen_of(widget), "layout_spinner", 0);

	player_ui_set_local_player_layouts(controller_screen.local_player, _button_preset_standard,
		controller_screen.joystick_preset);
	controller_read();
	if (spinner)
		spinner->parameters.list.selected_index = _button_preset_standard;
	return TRUE;
}

static short button_row_of(struct widget_instance *widget)
{
	for (; widget; widget = widget->parent)
	{
		if (!strncmp(widget->name, "op_button_", 10))
		{
			short row = (short)(atoi(widget->name + 10) - 1);

			return row >= 0 && row < BUTTON_ROWS ? row : NONE;
		}
	}
	return NONE;
}

/* "controller begin binding" (A on an action's row) */
static boolean controller_capture_begin(struct widget_instance *widget)
{
	short row = button_row_of(widget);

	if (row == NONE || platform_gamepad_count() <= 0)
		return FALSE;
	controller_read();
	controller_screen.action = button_row_actions[row];
	controller_screen.button = NONE;
	controller_screen.capture = _capture_release;
	controller_screen.capture_time = system_milliseconds();
	return TRUE;
}

/* whether any controller's button is down; the first pressed that an
action can have (or Start or Back), else NONE */
static boolean controller_buttons_down(short *pressed)
{
	boolean down = FALSE;
	short gamepad, button;

	*pressed = NONE;
	for (gamepad = 0; gamepad < MAXIMUM_GAMEPADS; gamepad++)
	{
		struct gamepad_state const *state = input_has_gamepad(gamepad) ? input_get_gamepad_state(gamepad) : NULL;

		for (button = 0; state && button < NUMBER_OF_GAMEPAD_BUTTONS; button++)
		{
			if (!state->buttons[button])
				continue;
			down = TRUE;
			if (*pressed == NONE && (controller_layout_movable_button(button) ||
				button == CONTROLLER_BUTTON_START || button == CONTROLLER_BUTTON_BACK))
			{
				*pressed = button;
			}
		}
	}
	return down;
}

/* the swap confirmed: the custom layout written and in force */
static void controller_capture_apply(void)
{
	unsigned char layout[CONTROLLER_ACTION_COUNT];
	char text[256];

	memcpy(layout, controller_screen.layout, sizeof(layout));
	controller_layout_assign(layout, controller_screen.action, controller_screen.button);
	controller_layout_format(layout, text, sizeof(text));
	if (!config_write("controls.controller_layout", text))
	{
		platform_log("menus: could not write controls.controller_layout");
		return;
	}
	platform_log("menus: controls.controller_layout = %s", text);
	player_ui_set_local_player_layouts(controller_screen.local_player, _button_preset_custom,
		controller_screen.joystick_preset);
	player_ui_custom_layout_changed();
	controller_read();
	controller_screen.spinner_follows = TRUE;
}

/* each frame (ui_widget.c's process_ui_widgets): while a button is asked for,
the controllers' buttons are read here and the menus take nothing; TRUE then */
boolean pc_menu_controller_capture(void)
{
	short pressed;
	boolean down;

	if (controller_screen.capture == _capture_none)
		return FALSE;
	down = controller_buttons_down(&pressed);
	switch (controller_screen.capture)
	{
	case _capture_release:
		if (!down)
			controller_screen.capture = _capture_wait;
		break;
	case _capture_wait:
		if (system_milliseconds() - controller_screen.capture_time > 10000 || pressed == CONTROLLER_BUTTON_START ||
			pressed == CONTROLLER_BUTTON_BACK || (pressed != NONE &&
			pressed == controller_screen.layout[controller_screen.action]))
		{
			controller_screen.capture = _capture_none;
		}
		else if (pressed != NONE)
		{
			controller_screen.button = pressed;
			controller_screen.capture = _capture_confirm_release;
		}
		break;
	case _capture_confirm_release:
		if (!down)
			controller_screen.capture = _capture_confirm;
		break;
	case _capture_confirm:
		if (pressed == CONTROLLER_BUTTON_A)
		{
			controller_screen.capture = _capture_none;
			controller_capture_apply();
		}
		else if (pressed == CONTROLLER_BUTTON_B || pressed == CONTROLLER_BUTTON_START ||
			pressed == CONTROLLER_BUTTON_BACK)
		{
			controller_screen.capture = _capture_none;
		}
		break;
	}
	/* (the button that ends it is not the menus': they wait for it to be let go) */
	event_manager_flush();
	return TRUE;
}

static void wide_text(wchar_t *text, char const *ascii, size_t count)
{
	size_t index;

	for (index = 0; ascii[index] && index + 1 < count; index++)
		text[index] = (wchar_t)(unsigned char)ascii[index];
	text[index] = 0;
}

/* "controller update menu": the layout chosen (the spinner's) put in force,
each row's button, and the help */
static void controller_update(struct widget_instance *list)
{
	struct widget_instance *screen = screen_of(list);
	struct widget_instance *spinner = named(screen, "layout_spinner", 0);
	struct widget_instance *focused = list->focused_child;
	struct widget_instance *row;
	short focused_row = button_row_of(focused);
	short other = NONE;
	char help[HELP_TEXT_LENGTH];
	wchar_t text[HELP_TEXT_LENGTH];

	controller_read();
	/* (a swap made the layout Custom: the spinner shows it, else the next
	frame would put the layout the spinner still showed back in force) */
	if (spinner && controller_screen.spinner_follows)
	{
		if (controller_screen.button_preset < spinner->parameters.list.number_of_items)
			spinner->parameters.list.selected_index = controller_screen.button_preset;
		controller_screen.spinner_follows = FALSE;
	}
	if (spinner && controller_screen.capture == _capture_none &&
		spinner->parameters.list.selected_index != controller_screen.button_preset)
	{
		player_ui_set_local_player_layouts(controller_screen.local_player, spinner->parameters.list.selected_index,
			controller_screen.joystick_preset);
		controller_read();
	}
	if (controller_screen.capture >= _capture_confirm_release)
		other = (short)controller_layout_action_on(controller_screen.layout, controller_screen.button);
	for (row = list->child; row; row = row->next)
	{
		short index = button_row_of(row);
		short action, button;
		char shown[64];

		if (index == NONE)
			continue;
		action = button_row_actions[index];
		button = controller_screen.layout[action];
		if (controller_screen.capture != _capture_none && action == controller_screen.action)
		{
			if (controller_screen.capture < _capture_confirm_release)
				snprintf(shown, sizeof(shown), "%s", "PRESS A BUTTON");
			else
				snprintf(shown, sizeof(shown), "> %s <", controller_layout_button_name(controller_screen.kind,
					controller_screen.button));
		}
		else if (other != NONE && action == other)
			snprintf(shown, sizeof(shown), "> %s <", controller_layout_button_name(controller_screen.kind,
				controller_screen.layout[controller_screen.action]));
		else
			snprintf(shown, sizeof(shown), "%s", controller_layout_button_name(controller_screen.kind, button));
		wide_text(text, shown, ROW_TEXT_LENGTH);
		text_set(named(row, "button_value", 0), text);
	}

	/* the help line */
	if (controller_screen.capture == _capture_release || controller_screen.capture == _capture_wait)
		snprintf(help, sizeof(help), "%s", "Press a button. Start or Back cancels.");
	else if (controller_screen.capture != _capture_none)
		snprintf(help, sizeof(help), "%s", "A confirms, B cancels.");
	else if (focused_row != NONE)
		snprintf(help, sizeof(help), "%s",
			controller_screen.kind < 0 ? "Connect a controller to change buttons." : "A changes the button.");
	else if (focused && named(focused, "layout_spinner", 0))
	{
		snprintf(help, sizeof(help), "%s",
			controller_screen.kind >= 0 ? controller_screen.pad_name : "No controller connected.");
	}
	else
		help[0] = 0;
	wide_text(text, help, HELP_TEXT_LENGTH);
	if (list->parameters.list.extended_description)
		text_set_length(list->parameters.list.extended_description, text, HELP_TEXT_LENGTH);
}

#endif

/* ---------- Controls Setup (tools/port_settings.py's CONTROLS_SCREEN):
every device's controls in one list. DEVICE chooses the keyboard and mouse
or the controller, as the device used last does when it opens. The
keyboard's SHOW chooses a group of its keys (controls[] above) or the
mouse's settings; the controller's SHOW its settings (BUTTON LAYOUT, then
the profile's) or its buttons (Controller Buttons' rows above). Those are
the list's views (VIEWS' marks): keyboard, mouse, gamepad and buttons. OK
writes the keys and the settings; the controller's layout and buttons are
saved as they change, as they were. The pause menu's CONTROLS, with no
profile being edited, edits player 1's for the screen (controls_open): OK
saves it, and it is let go of when the screen closes */

#define CONTROLS_HELP_LENGTH 192
#define CONTROL_GROUP_MOUSE 3

enum
{
	_controls_device_keyboard_mouse,
	_controls_device_gamepad,
};

static struct
{
	boolean own_edit;
} controls_page = { FALSE };

#ifndef HALO_CONSOLE_NO_CONTROLS
int platform_input_scheme(void);
#endif

static short spinner_shown(struct widget_instance *list, char const *name)
{
	struct widget_instance *spinner = named(list, name, 0);

	return spinner ? spinner->parameters.list.selected_index : 0;
}

/* the device DEVICE shows: the controller's on a list without it (the
consoles', tools/port_settings.py) */
static short controls_device_shown(struct widget_instance *list)
{
	return named(list, "device_spinner", 0) ? spinner_shown(list, "device_spinner") : _controls_device_gamepad;
}

/* the view the two SHOWs choose */
static char const *controls_page_view(struct widget_instance *list)
{
	if (controls_device_shown(list) == _controls_device_keyboard_mouse)
		return spinner_shown(list, "group_spinner") == CONTROL_GROUP_MOUSE ? "mouse" : "keyboard";
#ifdef HALO_PORT_GYRO_AIM
	/* port: the controller's third page, the gyroscope's settings
	(tools/port_settings.py's GYRO_ROWS; the Switch's own rows:
	tools/switch_menus.py in its port) */
	if (spinner_shown(list, "page_spinner") == 2)
		return "gyro";
#endif
#line 2814
	return spinner_shown(list, "page_spinner") == 1 ? "buttons" : "gamepad";
}

/* a string of the screen's helps (its settings', by their labels), with
its line breaks */
static void controls_page_string(short index, wchar_t *text, size_t count)
{
	long tag_index = tag_loaded('ustr',
		"pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\controls_setup\\help_strings");
	wchar_t const *string = tag_index != NONE ? unicode_string_list_get_string(tag_index, index) : NULL;

	ustrncpy(text, string ? string : L"", count - 1);
	text[count - 1] = 0;
}

#ifdef HALO_CONSOLE_NO_CONTROLS
/* port: the consoles keep the profile's button layouts (the game's own
button_preset, as the Xbox's Controller Settings offered them) and change
no button: BUTTON LAYOUT is the one row of the layout's they have, a
spinner of the presets without Custom, layout_console_spinner
(tools/port_settings.py). What it
shows is read from the local player's profile when the list is made, and
what is chosen on it is put in force, and saved, as the row changes */
static short console_layout_player(struct widget_instance *widget)
{
	return widget->local_player_index >= 0 && widget->local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ?
		widget->local_player_index : 0;
}

static void console_layout_init(struct widget_instance *list)
{
	struct widget_instance *spinner = named(screen_of(list), "layout_console_spinner", 0);
	short button_preset, joystick_preset;

	if (!spinner)
		return;
	player_ui_get_local_player_layouts(console_layout_player(list), &button_preset, &joystick_preset);
	if (button_preset < spinner->parameters.list.number_of_items)
		spinner->parameters.list.selected_index = button_preset;
	else
		spinner->parameters.list.selected_index = _button_preset_standard;
}

static void console_layout_update(struct widget_instance *list)
{
	struct widget_instance *spinner = named(screen_of(list), "layout_console_spinner", 0);
	short button_preset, joystick_preset, chosen;

	if (!spinner)
		return;
	chosen = spinner->parameters.list.selected_index;
	player_ui_get_local_player_layouts(console_layout_player(list), &button_preset, &joystick_preset);
	if (chosen >= 0 && chosen < _button_preset_custom && chosen != button_preset)
		player_ui_set_local_player_layouts(console_layout_player(list), chosen, joystick_preset);
}

static void console_layout_defaults(struct widget_instance *list)
{
	struct widget_instance *spinner = named(screen_of(list), "layout_console_spinner", 0);
	short button_preset, joystick_preset;

	player_ui_get_local_player_layouts(console_layout_player(list), &button_preset, &joystick_preset);
	player_ui_set_local_player_layouts(console_layout_player(list), _button_preset_standard, joystick_preset);
	if (spinner)
		spinner->parameters.list.selected_index = _button_preset_standard;
}
#endif

/* "port controls init" (the list's created) */
static boolean controls_page_init(struct widget_instance *list)
{
	struct widget_instance *device = named(list, "device_spinner", 0);

	controls_load(FALSE);
#ifndef HALO_CONSOLE_NO_CONTROLS
	controller_screen_init(list);
#else
	console_layout_init(list);
#endif
#ifndef HALO_CONSOLE_NO_CONTROLS
	if (device)
	{
		device->parameters.list.selected_index = platform_input_scheme() == 0 ?
			_controls_device_keyboard_mouse : _controls_device_gamepad;
	}
#else
	if (device)
		device->parameters.list.selected_index = _controls_device_gamepad;
#endif
#ifndef HALO_CONSOLE_NO_CONTROLS
	/* (debug.menu_open's "...#rebind": the controller's buttons, one asked
	for: controller_screen_init) */
	if (controller_screen.capture != _capture_none && device && named(list, "page_spinner", 0))
	{
		device->parameters.list.selected_index = _controls_device_gamepad;
		named(list, "page_spinner", 0)->parameters.list.selected_index = 1;
	}
#endif
	views_show(list, controls_page_view(list));
	return TRUE;
}

/* "port controls update": the view's rows (the keys' and buttons' filled
in) and the help */
static void controls_page_update(struct widget_instance *list)
{
	char const *view = controls_page_view(list);
	struct widget_instance *focused;
	struct widget_instance *help = list->parameters.list.extended_description;
	char const *line = NULL;
	wchar_t text[CONTROLS_HELP_LENGTH];

	views_show(list, view);
	if (!strcmp(view, "keyboard"))
		controls_update(list);
#ifndef HALO_CONSOLE_NO_CONTROLS
	/* (the controller's: its layout put in force, its rows, and the help of
	its buttons' rows and its layout's) */
	if (!strcmp(view, "gamepad") || !strcmp(view, "buttons"))
		controller_update(list);
#else
	if (!strcmp(view, "gamepad"))
		console_layout_update(list);
#endif
	focused = list->focused_child;
	if (!help || !focused)
		return;
	if (focused == named(list, "op_device", 0))
		line = "Choose the keyboard and mouse, or a controller.";
	else if (focused == named(list, "op_group", 0))
		line = "Choose a group of keys, or the mouse.";
	else if (focused == named(list, "op_page", 0))
#ifdef HALO_PORT_GYRO_AIM
		line = "Choose the controller's settings, buttons or gyro.";
#else
#line 2888
		line = "Choose the controller's settings or buttons.";
#endif
#line 2889
	/* (a line with a button in it is one line: the button drawn as the
	device used last names it) */
	else if (control_row(focused) || controls_screen.capturing_control != NONE)
	{
		line = controls_screen.capturing_control != NONE ?
			"Press a key or mouse button. Esc cancels, Del clears." :
			"%a-button changes a key. Left and right pick which.";
	}
#ifndef HALO_CONSOLE_NO_CONTROLS
	else if (focused == named(list, "op_layout", 0) &&
		spinner_shown(list, "layout_spinner") == _button_preset_bumper_jumper)
	{
		line = "Jump with the left bumper.";
	}
	else if (focused == named(list, "op_layout", 0) || button_row_of(focused) != NONE)
		return;
#else
	else if (focused == named(list, "op_layout", 0))
	{
		line = spinner_shown(list, "layout_console_spinner") == _button_preset_bumper_jumper ?
			"Jump with the left bumper." : "Choose the controller's button layout.";
	}
#endif
	if (line)
	{
		size_t index;

		for (index = 0; line[index] && index + 1 < CONTROLS_HELP_LENGTH; index++)
			text[index] = (wchar_t)(unsigned char)line[index];
		text[index] = 0;
	}
	else
	{
		/* (a setting's row: its label's help, as the settings screens') */
		short label = focused->child && focused->child->type == 1 ?
			pc_menu_string_index(focused->child->definition_tag_index) : NONE;

		controls_page_string(label == NONE ? 0 : (short)(label + 1), text, CONTROLS_HELP_LENGTH);
	}
	text_set_length(help, text, CONTROLS_HELP_LENGTH);
}

/* "port controls defaults": the device shown's (the keys and the mouse's
settings, or the controller's settings and layout) */
static boolean controls_page_defaults(struct widget_instance *widget)
{
	struct widget_instance *list = views_list(screen_of(widget));

	if (!list)
		return FALSE;
	if (controls_device_shown(list) == _controls_device_keyboard_mouse)
	{
		controls_load(TRUE);
		/* (the keys written at once, as each key set is) */
		controls_save();
		settings_each_in_view(list, "mouse", setting_default_show);
		return TRUE;
	}
	settings_each_in_view(list, "gamepad", setting_default_show);
#ifdef HALO_PORT_GYRO_AIM
	settings_each_in_view(list, "gyro", setting_default_show);
#endif
#line 2940
#ifndef HALO_CONSOLE_NO_CONTROLS
	controller_screen_defaults(list);
#else
	console_layout_defaults(list);
#endif
	return TRUE;
}

/* "port controls accept" (OK): the keys and the settings written; the
profile the screen edits, if it does, saved */
static boolean controls_page_accept(struct widget_instance *widget)
{
	boolean result;

	settings_each(screen_of(widget), setting_changed_save);
	result = controls_save();
	if (controls_page.own_edit)
	{
		if (player_ui_edit_profile_is_dirty() && !profile_save_edited())
			platform_log("menus: could not save the profile's changes");
		player_ui_end_editing_profile();
		controls_page.own_edit = FALSE;
	}
	return result;
}

/* "port controls closed" (the list's deleted): no key or button asked for
any more, and the profile the screen edits, if it does, let go of */
static boolean controls_page_closed(void)
{
	controls_screen.capturing_control = NONE;
#ifndef HALO_CONSOLE_NO_CONTROLS
	controller_screen.capture = _capture_none;
#endif
	if (controls_page.own_edit)
	{
		player_ui_end_editing_profile();
		controls_page.own_edit = FALSE;
	}
	return TRUE;
}

/* ---------- the Chupathingy menus' CONTROLS SETUP on the overlay
(menu_controls.c): the profile's rows read and written as "port setting
load" and "port setting save" do (config.toml's rows are settings_rows.c's),
and a profile edited for it, as the pause menu's CONTROLS begins one
(controls_open), saved when it is accepted ("port controls accept") and let
go of when it closes ("port controls closed") */
boolean pc_menu_setting_text(char const *name, char *text, unsigned int size, boolean default_value)
{
	return setting_text(name, text, size, default_value);
}

boolean pc_menu_setting_write(char const *name, char const *value)
{
	return setting_write(name, value);
}

/* (a profile being edited: SETTINGS', else player 1's edited for it) */
boolean pc_menu_controls_overlay_begin(void)
{
	if (player_ui_get_edit_player_profile())
		return TRUE;
	if (!pc_menu_profile_edit_begin())
		return FALSE;
	controls_page.own_edit = TRUE;
	return TRUE;
}

void pc_menu_controls_overlay_end(boolean accepted)
{
	if (!controls_page.own_edit)
		return;
	if (accepted && player_ui_edit_profile_is_dirty() && !profile_save_edited())
		platform_log("menus: could not save the profile's changes");
	player_ui_end_editing_profile();
	controls_page.own_edit = FALSE;
}

/* ---------- Multiplayer (port/assets/menus' PLAN: Create Game > Internet
or LAN; Join Game > Server Browser (blank, for now), LAN, Direct Link): the
Xbox's networking, run by the engine's port entry points
(ui_widget_event_handler_functions.c) on our lists */

#define MAXIMUM_ADVERTISED_GAMES 9
#define GAMETYPE_ROWS 10
#define MAXIMUM_GAMETYPES 100
#define BROWSER_ROWS 15
#define LOBBY_ROWS 11
#define TEXT_FIELD_LENGTH 128
#define PLAYLIST_READ_ONLY_BIT 0x40000000UL
/* (a key stroke's modifier, as input_xbox.c has them: shift, control) */
#define KEY_MODIFIER_CONTROL_BIT 1
#define LOBBY_NAME "pc\\main_menu\\multiplayer_type_select\\lobby\\lobby_screen"
#define PREVIEW_NAME "pc\\main_menu\\multiplayer_type_select\\lobby\\preview_screen"
/* the server browser's password screen (tools/port_settings.py), and the
longest password */
#define PASSWORD_NAME "pc\\main_menu\\multiplayer_type_select\\join_game\\password\\password_screen"
#define PASSWORD_LENGTH 32
/* the lobby's panel's lines (the gametype, the players, the countdown, the
invite) */
#define LOBBY_TEXT_LENGTH (ROW_TEXT_LENGTH * 4)

enum
{
	_multiplayer_mode_server_browser,
	_multiplayer_mode_lan,
	_multiplayer_mode_direct_link,
	_multiplayer_mode_host_internet,
	_multiplayer_mode_host_lan,
};

enum
{
	_client_state_searching,
	_client_state_joining,
	_client_state_pregame,
	_client_state_ingame,
	_client_state_postgame,
};

/* a game the client found, as network_client_manager.c has it */
struct advertised_game
{
	byte key_id[8];
	byte key[16];
	/* XNADDR: size, flags, abEnet (the port's machine identifier), ina */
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
	short unknown100;
	short platform;
	boolean open;
	boolean valid;
	boolean has_teams;
	boolean oddball_variant;
};

typedef char verify_advertised_game_platform_offset[offsetof(struct advertised_game, platform) == 0xDE ? 1 : -1];
typedef char verify_advertised_game_open_offset[offsetof(struct advertised_game, open) == 0xE0 ? 1 : -1];

/* the engine's (port) */
short ui_widget_port_multiplayer_maps(char const *const **names, short *last_used);
boolean ui_widget_port_multiplayer_map_choose(short level_index);
boolean ui_widget_port_cooperative_level_choose(char const *map_name, short difficulty);
short ui_widget_port_gametypes(long *indices, short maximum, short *last_used);
boolean ui_widget_port_gametype_choose(long profile_index);
boolean ui_widget_port_host(struct widget_instance *widget, struct event_record *event, boolean *widget_deleted);
boolean ui_widget_port_browse(struct widget_instance *widget, struct event_record *event, boolean *widget_deleted);
boolean ui_widget_port_open(struct widget_instance *widget, char const *name, boolean *widget_deleted);
boolean network_game_client_advertised_game_in_progress(void *client, struct advertised_game *game);
#ifdef HALO_GAME_BROWSER
boolean network_game_client_advertised_game_opence_server(void *client, struct advertised_game *game);
char const *network_game_client_advertised_game_project(void *client, struct advertised_game *game);
#endif
boolean ui_widget_port_join(struct widget_instance *widget, void *advertised_game, char const *lobby_name,
	boolean *widget_deleted);
boolean ui_widget_port_multiplayer_player(short controller_index, long profile_index);
boolean ui_widget_port_unjoin_player(struct widget_instance *widget, struct event_record *event,
	boolean *widget_deleted);
void network_game_server_port_set_settings(wchar_t const *name, long maximum_players);
boolean pc_menus_chupathingy(void);
struct network_game_server;
void network_game_server_port_set_cooperative(struct network_game_server *server, short difficulty);
void network_game_server_port_set_cooperative_friendly_fire(short friendly_fire);
void network_game_server_port_set_cooperative_player_collisions(boolean player_collisions);
void network_game_server_port_set_cooperative_ally_damage(boolean ally_damage);
void *global_network_game_client_get(void);
void *global_network_game_server_get(void);
boolean network_game_is_splitscreen_local(void);
boolean network_game_solo_game(void);
struct advertised_game *network_game_client_get_available_games(void *client);
boolean network_game_client_advertised_game_is_valid(struct advertised_game *game);
short network_game_client_get_state(void *client, short *state_data);
struct network_game *network_game_client_get_game(void *client);
struct network_game *network_game_server_get_game(void *server);
short network_game_client_get_local_machine_index(void);
short network_game_client_get_seconds_to_game_start(void *client);
boolean network_player_is_valid(struct network_player *player);
boolean playlist_profile_get(long index, struct game_variant *variant);
boolean playlist_profile_get_display_name(long index, wchar_t *name);
boolean input_get_key(struct key_stroke *key);
boolean game_engine_running(void);
void game_engine_end_game(void);
/* the platform layer's */
int p2p_join_invite(char const *text);
int p2p_join_listed_invite(char const *text);
int p2p_invite_link(char *link, int size);
int p2p_hosting_status(char *text, int size);
void p2p_check_network(void);
void p2p_set_hosting_allowed(int allowed);
int p2p_peer_address(unsigned char const *identifier, unsigned long *address);
int platform_clipboard_get(char *text, int size);
void platform_clipboard_set(char const *text);
void platform_text_field(int typing);
int config_boolean(char const *name);
void ui_widget_port_post_button(short controller_index, short button_index);

/* (and Bomb, game_engine_bomb.c: a game of ChupathingyCE machines alone) */
static wchar_t const *const engine_names[] = { L"", L"CTF", L"SLAYER", L"ODDBALL", L"KING OF THE HILL", L"RACE", L"BOMB" };
#define ENGINE_NAME(engine) engine_names[PIN(engine, 0, (long)NUMBEROF(engine_names) - 1)]
static short const maximum_players[] = { 2, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128 };
#ifdef HALO_SWITCH_CONSOLE
/* port: the most players a game hosted here may have: 48, which the console
was measured to hold (a LAN game of 48 machines, its socket budget and its
frames: port/switch/host/host_main.c, host_net.c); the count of the choices
of the most players is those up to it */
#define HOSTED_PLAYERS_LIMIT 48
static short maximum_players_choices(void)
{
	short count = 0;

	while (count < NUMBEROF(maximum_players) && maximum_players[count] <= HOSTED_PLAYERS_LIMIT)
		count++;
	return count;
}
#else
#define maximum_players_choices() NUMBEROF(maximum_players)
#endif
#line 3097
/* the most players a hosted game starts with (16), up to the list's 128 */
#define HOST_DEFAULT_MAXIMUM_PLAYERS_INDEX 4

static struct
{
	short mode;
	/* Create Game's gametype list */
	long gametypes[MAXIMUM_GAMETYPES];
	short gametype_count;
	/* (those of the bank the list's spinner shows: STANDARD, CUSTOM) */
	short bank[MAXIMUM_GAMETYPES], bank_count, bank_shown;
	short gametype_first, gametype_chosen;
	/* the server settings */
	wchar_t game_name[16];
	short maximum_players_index;
	/* (co-op's own, so it leaves multiplayer's as it was: each game hosted
	starts with COOPERATIVE_DEFAULT_PLAYERS players at most) */
	short cooperative_maximum_players_index;
	boolean cooperative_maximum_players_set;
	/* co-op's FRIENDLY FIRE shown (network.coop_friendly_fire's) */
	short cooperative_friendly_fire;
	/* co-op's PLAYER COLLISIONS shown, OFF (network.coop_player_collisions's) */
	boolean cooperative_no_player_collisions;
	/* the browser's games */
	struct advertised_game *games[MAXIMUM_ADVERTISED_GAMES];
	short game_count, game_chosen;
	/* the lobby's */
	short lobby_first;
	/* the game under way whose lobby is shown before joining it: its key
	(the client's slot it is in may come to hold another game) */
	byte preview_key_id[8];
	byte preview_xnaddr[12];
	/* Server Setup's LISTING: PRIVATE (each new game starts with
	network.host_public's choice: PUBLIC unless set otherwise) */
	boolean game_private;
	/* Server Setup's PASSWORD (a public internet game's; empty: none), kept
	while the game runs, never written down */
	char game_password[PASSWORD_LENGTH + 1];
} multiplayer = { .maximum_players_index = HOST_DEFAULT_MAXIMUM_PLAYERS_INDEX };

/* ---- a text field (Direct Link's link, the game's name): the keyboard
types into it (Ctrl+V pastes), its row's A (enter) is done, B (escape)
cancels */
static struct
{
	struct widget_instance *row;
	char text[TEXT_FIELD_LENGTH];
	char before[TEXT_FIELD_LENGTH];
	short maximum;
	void (*done)(char const *text);
	/* a password's: shown as stars (text_field_begin_masked) */
	boolean masked;
} text_field;

/* when the field was last shown (a field not shown for a while is let go
of: its screen has gone) */
static unsigned long text_field_shown_time;

static boolean text_field_editing(struct widget_instance *row)
{
	return text_field.row && (!row || text_field.row == row);
}

static void text_field_begin(struct widget_instance *row, char const *text, short maximum,
	void (*done)(char const *text))
{
	struct key_stroke key;

	text_field.row = row;
	snprintf(text_field.text, sizeof(text_field.text), "%s", text);
	snprintf(text_field.before, sizeof(text_field.before), "%s", text);
	text_field.maximum = (short)MIN(maximum, TEXT_FIELD_LENGTH - 1);
	text_field.done = done;
	text_field.masked = FALSE;
	text_field_shown_time = system_milliseconds();
	while (input_get_key(&key))
		;
	platform_text_field(TRUE);
}

/* a password's field: as text_field_begin, its text shown as stars */
static void text_field_begin_masked(struct widget_instance *row, char const *text, short maximum,
	void (*done)(char const *text))
{
	text_field_begin(row, text, maximum, done);
	text_field.masked = TRUE;
}

static void text_field_end(boolean keep)
{
	void (*done)(char const *text) = text_field.done;

	platform_text_field(FALSE);
	text_field.row = NULL;
	text_field.done = NULL;
	if (!keep)
		snprintf(text_field.text, sizeof(text_field.text), "%s", text_field.before);
	else if (done)
		done(text_field.text);
}

static void text_field_insert(char const *text)
{
	size_t length = strlen(text_field.text);

	for (; *text && length < (size_t)text_field.maximum; text++)
	{
		if (*text >= ' ' && *text <= '~')
			text_field.text[length++] = *text;
	}
	text_field.text[length] = 0;
}

/* the keys typed since the last frame, into the field */
static void text_field_keys(void)
{
	struct key_stroke key;

	text_field_shown_time = system_milliseconds();
	while (input_get_key(&key))
	{
		size_t length = strlen(text_field.text);

		if (key.key_code == _key_backspace)
		{
			if (length)
				text_field.text[length - 1] = 0;
		}
		else if (TEST_FLAG(key.modifier_flags, KEY_MODIFIER_CONTROL_BIT) && key.key_code == _key_v)
		{
			char clipboard[TEXT_FIELD_LENGTH];

			if (platform_clipboard_get(clipboard, sizeof(clipboard)))
				text_field_insert(clipboard);
		}
		else if ((unsigned char)key.ascii_code >= ' ' && (unsigned char)key.ascii_code <= '~')
		{
			char character[2] = { key.ascii_code, 0 };

			text_field_insert(character);
		}
	}
}

/* a field's text as shown, in shown (size: TEXT_FIELD_LENGTH + 2): the text
typed while it is edited (a password's as stars, a caret blinking after it),
else text */
static void text_field_text(char const *text, boolean editing, wchar_t *shown)
{
	short index;

	if (editing)
		text = text_field.text;
	for (index = 0; text[index] && index < TEXT_FIELD_LENGTH; index++)
		shown[index] = editing && text_field.masked ? L'*' : (wchar_t)(unsigned char)text[index];
	if (editing && (system_milliseconds() / 500) % 2)
		shown[index++] = L'_';
	shown[index] = 0;
}

/* the keys typed since the last frame, and the field shown (a caret
blinking while it is edited) */
static void text_field_show(struct widget_instance *value, char const *text, boolean editing)
{
	wchar_t shown[TEXT_FIELD_LENGTH + 2];

	if (editing)
		text_field_keys();
	text_field_text(text, editing, shown);
	text_set(value, shown);
}

/* ---- the menu */

/* "mp type set mode": the item's (by its name) */
static void multiplayer_mode_set(struct widget_instance *widget)
{
	char const *name = widget->name;

	/* (an instance's name is cut to 31 characters:
	"multiplayer_type_create_interne") */
	multiplayer.mode =
		strstr(name, "create_inter") ? _multiplayer_mode_host_internet :
		strstr(name, "create_lan") ? _multiplayer_mode_host_lan :
		strstr(name, "join_lan") ? _multiplayer_mode_lan :
		strstr(name, "join_direct") ? _multiplayer_mode_direct_link : _multiplayer_mode_server_browser;
}

/* player 1's profile for the controller's player in a network game */
static boolean multiplayer_player(short controller)
{
	struct player_profile profile;

	if (!campaign_profile(controller, &profile))
		return campaign_fail();
	return ui_widget_port_multiplayer_player(controller, player_ui_get_active_player_profile_index(0));
}

/* Create Game's ("join controller to mp game", first): player 1 in, and
the server made: an internet one (an invite, Discord) or a LAN one */
static boolean multiplayer_host(struct widget_instance *widget, struct event_record *event, short controller,
	boolean *widget_deleted)
{
	multiplayer_mode_set(widget);
	if (!multiplayer_player(controller))
		return FALSE;
	p2p_set_hosting_allowed(multiplayer.mode == _multiplayer_mode_host_internet);
	/* (in the server browser, if PUBLIC: Server Setup's LISTING, which a
	new game starts with as network.host_public says) */
	multiplayer.game_private = !config_boolean("network.host_public");
	p2p_set_hosting_public(multiplayer.mode == _multiplayer_mode_host_internet && !multiplayer.game_private);
	multiplayer.cooperative_maximum_players_set = FALSE;
	return ui_widget_port_host(widget, event, widget_deleted);
}

/* ---- the map list (the Map screen's): its chooser's SINGLEPLAYER levels
or MULTIPLAYER maps (the map lists', above). A level chosen lists the
difficulties (B goes back to the level) and is hosted as a network co-op
game, which goes to Server Setup; a map goes on to the gametypes. Split
screen hosts only multiplayer maps, its chooser kept at MULTIPLAYER. */

enum
{
	MAP_STEP_MAPS,
	MAP_STEP_DIFFICULTIES,
};

static struct
{
	short kind, step;
	/* hosting over the network, which co-op needs */
	boolean hosting;
	/* the multiplayer maps (ui_widget_port_multiplayer_maps) */
	short map_count;
	short first, chosen;
	/* the level whose difficulties are listed */
	short level;
} map_list;

#define SERVER_SETUP_NAME "pc\\main_menu\\multiplayer_type_select\\server_settings\\server_settings_screen"

static short map_step_count(void)
{
	if (map_list.step == MAP_STEP_DIFFICULTIES)
		return NUMBER_OF_GAME_DIFFICULTY_LEVELS;
	return map_list.kind == MAP_KIND_SINGLEPLAYER ? NUMBER_OF_SINGLE_PLAYER_LEVELS :
		(short)(MAP_VIEW_ROWS + map_list.map_count);
}

/* opens a step at the entry given */
static void map_step_open(struct widget_instance *list, short step, short entry)
{
	short count;

	map_list.step = step;
	count = map_step_count();
	map_list.chosen = (short)PIN(entry, 0, MAX(count - 1, 0));
	map_list.first = map_kind_first(map_list.chosen, count);
	map_kind_focus(list, map_list.first, map_list.chosen);
}

static void map_level_text(short level, wchar_t *text)
{
	string_get("pc\\main_menu\\map_list", level, text);
}

static void map_map_row_text(short entry, wchar_t *text)
{
	if (entry < MAP_VIEW_ROWS)
		map_view_row_text(&create_game_view, entry, text);
	else
		multiplayer_map_text((short)(entry - MAP_VIEW_ROWS), text);
}

static void map_difficulty_text(short difficulty, wchar_t *text)
{
	string_get("pc\\main_menu\\player_profiles_select\\difficulty_names", difficulty, text);
}

/* "mp level list initialize": on the multiplayer map used last */
static boolean map_list_initialize(struct widget_instance *list)
{
	char const *const *names;
	short last_used = 0;

	map_list.hosting = global_network_game_server_get() != NULL && !network_game_is_splitscreen_local();
	/* (the list found first, so that the view knows the sources it has) */
	ui_widget_port_multiplayer_maps(&names, NULL);
	map_view_open(&create_game_view);
	map_list.map_count = ui_widget_port_multiplayer_maps(&names, &last_used);
	map_list.kind = MAP_KIND_MULTIPLAYER;
	map_kind_set(list, map_list.kind);
	map_step_open(list, MAP_STEP_MAPS, (short)(MAP_VIEW_ROWS + last_used));
	return TRUE;
}

/* "mp map list update": the chooser's kind, the step's rows, and beside
them the level or map chosen: its picture, name and words */
static void map_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	short kind = map_kind_shown(list, map_list.hosting ? NONE : MAP_KIND_MULTIPLAYER), count, entry;

	if (kind != map_list.kind)
	{
		map_list.kind = kind;
		map_list.step = MAP_STEP_MAPS;
		map_list.first = map_list.chosen = 0;
		if (kind == MAP_KIND_MULTIPLAYER)
			map_list.chosen = MAP_VIEW_ROWS;
	}
	if (map_list.step == MAP_STEP_MAPS && kind == MAP_KIND_MULTIPLAYER)
	{
		if (map_view_update(&create_game_view, map_list.chosen))
		{
			map_list.map_count = (short)ui_map_list_count();
			map_list.chosen = (short)MIN(map_list.chosen, MAP_VIEW_ROWS + MAX(map_list.map_count, 1) - 1);
			map_list.first = (short)MIN(map_list.first, map_list.chosen);
		}
	}
	else
		map_view_update(&create_game_view, NONE);
	count = map_step_count();
	entry = map_kind_rows_update(list, &map_list.first, count, map_list.step == MAP_STEP_DIFFICULTIES ?
		map_difficulty_text : kind == MAP_KIND_SINGLEPLAYER ? map_level_text : map_map_row_text);
	if (entry != NONE)
		map_list.chosen = entry;
	visible_set(named(description, "mp_map_right_item", 0), map_list.chosen < count);
	if (map_list.step == MAP_STEP_DIFFICULTIES || kind == MAP_KIND_SINGLEPLAYER)
	{
		short level = map_list.step == MAP_STEP_DIFFICULTIES ? map_list.level : map_list.chosen;

		map_description_show(description, level, NONE);
		level_description(description, "replay_level", level, FALSE, NULL, NONE);
	}
	else
	{
		map_description_show(description, NONE, map_list.chosen >= MAP_VIEW_ROWS && map_list.chosen < count ?
			(short)(map_list.chosen - MAP_VIEW_ROWS) : NONE);
	}
	profile_name_show(description);
}

/* "mp level select" (the list's OK): the map chosen, or a level's
difficulties, or the level at the difficulty chosen. FALSE stays on the Map
screen (the gametypes open on TRUE). */
static boolean map_list_choose(struct widget_instance *list, boolean *widget_deleted)
{
	short chosen = map_list.chosen;

	if (chosen >= map_step_count())
		return campaign_fail();
	if (map_list.step == MAP_STEP_DIFFICULTIES)
	{
#ifdef HALO_GAME_BROWSER
		/* (no co-op while a machine that does not play it, the original
		Xbox, is in the game: Delta's platform policy) */
		if (!delta_peer_host_coop())
		{
			platform_log("Delta Peer: co-op is not offered while a machine that does not play it is in the game");
			return campaign_fail();
		}
#endif
		/* the co-op game set up, then Server Setup in the gametypes' place */
		if (!ui_widget_port_cooperative_level_choose(main_get_solo_level_name(map_list.level), chosen))
			return campaign_fail();
		return ui_widget_port_open(list, SERVER_SETUP_NAME, widget_deleted);
	}
	if (map_list.kind == MAP_KIND_MULTIPLAYER)
	{
		/* (Search, Show or Sort) */
		if (chosen < MAP_VIEW_ROWS)
		{
			map_view_activate(&create_game_view, chosen);
			return FALSE;
		}
		map_view_let_go();
		return ui_widget_port_multiplayer_map_choose((short)(chosen - MAP_VIEW_ROWS));
	}
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	map_list.level = chosen;
	map_step_open(list, MAP_STEP_DIFFICULTIES, (short)PIN(main_get_difficulty(), 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1));
	return FALSE;
}

/* "port map list back" (B on the list): from the difficulties back to the
level, else out of the Map screen */
static boolean map_list_back(struct widget_instance *list, boolean *widget_deleted)
{
	ui_play_audio_feedback_sound(SOUND_BACK);
	if (map_list.step == MAP_STEP_DIFFICULTIES)
	{
		map_step_open(list, MAP_STEP_MAPS, map_list.level);
		return TRUE;
	}
	ui_widget_port_go_back(list);
	*widget_deleted = TRUE;
	return TRUE;
}

/* (the gametype editor's: Server Setup's copy of the game's gametype) */
static void gametype_setup_begin(void);
static void gametype_setup_end(void);
static boolean gametype_setup_apply(void);
static void gametype_setup_type(wchar_t *text);

/* ---- the gametype list: its spinner's bank (STANDARD: the built-in ones,
CUSTOM: those saved) in its first row, then the bank's gametypes */

static void gametype_bank_read(short bank)
{
	short index;

	multiplayer.bank_shown = bank;
	multiplayer.bank_count = 0;
	for (index = 0; index < multiplayer.gametype_count; index++)
	{
		boolean standard = ((unsigned long)multiplayer.gametypes[index] & PLAYLIST_READ_ONLY_BIT) != 0;

		if (standard == (bank == 0))
			multiplayer.bank[multiplayer.bank_count++] = index;
	}
	multiplayer.gametype_first = 0;
	multiplayer.gametype_chosen = 0;
}

/* "mp profiles list initialize": on the gametype used last */
static boolean gametype_list_initialize(struct widget_instance *list)
{
	struct widget_instance *spinner = named(list, "list_item_0_chooser_spinner", 0);
	short last, index;

	multiplayer.gametype_count = ui_widget_port_gametypes(multiplayer.gametypes, MAXIMUM_GAMETYPES, &last);
	gametype_bank_read(multiplayer.gametype_count && !((unsigned long)multiplayer.gametypes[last] &
		PLAYLIST_READ_ONLY_BIT) ? 1 : 0);
	for (index = 0; index < multiplayer.bank_count; index++)
	{
		if (multiplayer.bank[index] == last)
			multiplayer.gametype_chosen = index;
	}
	multiplayer.gametype_first = (short)PIN(multiplayer.gametype_chosen - GAMETYPE_ROWS / 2, 0,
		MAX(0, multiplayer.bank_count - GAMETYPE_ROWS));
	if (spinner)
		spinner->parameters.list.selected_index = multiplayer.bank_shown;
	focus_row(list, (short)(1 + multiplayer.gametype_chosen - multiplayer.gametype_first));
	return TRUE;
}

/* a gametype's name, in a row's text (the name's own buffer is longer:
playlist_profile_get_display_name fills MAX_GAMENAME characters) */
static void gametype_display_name(long profile_index, wchar_t *text)
{
	wchar_t name[MAX_GAMENAME];

	text[0] = 0;
	if (playlist_profile_get_display_name(profile_index, name))
	{
		ustrncpy(text, name, ROW_TEXT_LENGTH - 1);
		text[ROW_TEXT_LENGTH - 1] = 0;
	}
}

static void gametype_name(short item, wchar_t *text)
{
	text[0] = 0;
	if (item >= 0 && item < multiplayer.bank_count)
		gametype_display_name(multiplayer.gametypes[multiplayer.bank[item]], text);
}

/* "gt select list update": the bank shown, its rows (from the second), and
the gametype chosen: its name, picture and rules */
static void gametype_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *spinner = named(list, "list_item_0_chooser_spinner", 0);
	struct widget_instance *row;
	struct widget_instance *widget;
	short row_index = 0, focused = NONE, count;

	if (spinner && spinner->parameters.list.selected_index != multiplayer.bank_shown)
		gametype_bank_read(spinner->parameters.list.selected_index);
	count = (short)MIN(multiplayer.bank_count, GAMETYPE_ROWS);
	/* (the rows after the spinner's: scrolled as list_scroll does) */
	for (row = list->child; row; row = row->next, row_index++)
	{
		if (row == list->focused_child && row_index >= 1 && row_index <= GAMETYPE_ROWS)
			focused = (short)(row_index - 1);
	}
	if (focused == count - 1 && multiplayer.gametype_first + count < multiplayer.bank_count && list_scrolls_at_end())
	{
		multiplayer.gametype_first++;
		focus_row(list, (short)focused);
		focused--;
	}
	else if (focused == 0 && multiplayer.gametype_first > 0 && list_scrolls_at_end())
	{
		multiplayer.gametype_first--;
		focus_row(list, 2);
		focused++;
	}
	if (focused != NONE)
		multiplayer.gametype_chosen = (short)(multiplayer.gametype_first + focused);
	for (row = list->child, row_index = 0; row; row = row->next, row_index++)
	{
		wchar_t text[ROW_TEXT_LENGTH];

		if (row_index < 1 || row_index > GAMETYPE_ROWS)
			continue;
		row->visible = row_index - 1 < count;
		gametype_name((short)(multiplayer.gametype_first + row_index - 1), text);
		text_set(named(row, "list_item_text", 0), text);
		if (named(row, "list_item_arrows", 0))
			named(row, "list_item_arrows", 0)->visible = row == list->focused_child;
		if (named(row, "scroll_up_button", 0))
			named(row, "scroll_up_button", 0)->visible = FALSE;
		if (named(row, "scroll_down_button", 0))
			named(row, "scroll_down_button", 0)->visible = FALSE;
	}
	visible_set(named(description, "locked_gametype_icon", 0), FALSE);
	visible_set(named(description, "gametype_right_item", 0), multiplayer.bank_count > 0);
	if (multiplayer.gametype_chosen < multiplayer.bank_count)
	{
		struct game_variant variant;
		wchar_t text[ROW_TEXT_LENGTH * 2];

		gametype_name(multiplayer.gametype_chosen, text);
		text_set(named(description, "gametype_right_name", 0), text);
		if (playlist_profile_get(multiplayer.gametypes[multiplayer.bank[multiplayer.gametype_chosen]], &variant))
		{
			long engine = PIN(variant.game_engine_index, 0, (long)NUMBEROF(engine_names) - 1);

			/* (the pictures are the Xbox's game types': Bomb's is Oddball's
			skull, the bomb being the map's oddball) */
			if ((widget = named(description, "gametype_right_pic", 0)) != NULL)
				widget->animation.current_frame_index = (short)(engine == game_engine_bomb ? game_engine_oddball :
					engine <= 5 ? engine : 0);
			usnprintf(text, NUMBEROF(text) - 1, L"%s\r\n%s\r\nScore to win: %ld", engine_names[engine],
				variant.universal_variant.teams ? L"Teams" : L"Free for all", variant.universal_variant.score_to_win);
			text[NUMBEROF(text) - 1] = 0;
			text_set(named(description, "gametype_right_data", 0), text);
		}
	}
	profile_name_show(description);
}

/* "mp profile set for game" */
static boolean gametype_choose(void)
{
	gametype_setup_end();
	if (multiplayer.gametype_chosen >= multiplayer.bank_count)
		return campaign_fail();
	return ui_widget_port_gametype_choose(multiplayer.gametypes[multiplayer.bank[multiplayer.gametype_chosen]]);
}

/* ---- the server settings */

static void game_name_done(char const *text)
{
	short index;

	for (index = 0; text[index] && index < NUMBEROF(multiplayer.game_name) - 1; index++)
		multiplayer.game_name[index] = (wchar_t)(unsigned char)text[index];
	multiplayer.game_name[index] = 0;
}

/* Whether a network game is co-op: a campaign level with no game engine
(set up by ui_widget_port_cooperative_level_choose). */
static boolean game_cooperative(struct network_game const *game)
{
	return game && !game->variant.game_engine_index && main_get_solo_level_from_name(game->map.name) != NONE;
}

/* the same, for the game this machine is hosting */
static boolean hosting_cooperative(void)
{
	void *server = global_network_game_server_get();

	return server && game_cooperative(network_game_server_get_game(server));
}

/* Server Setup's gametype rows, which co-op hides */
static char const *const server_settings_gametype_rows[] =
{
	"op_game_type", "op_player_options", "op_item_options", "op_vehicle_options", "op_indicator_options",
	"op_team_options",
};

/* the most players a co-op game hosted starts with (maximum_players') */
#define COOPERATIVE_DEFAULT_PLAYERS 16
/* Server Setup's help for co-op's FRIENDLY FIRE and EXTRA ENEMIES, by
their choices, and EXTRA ENEMIES' PER PLAYER and MULTIPLIER (its
help_strings, tools/port_settings.py) */
#define COOPERATIVE_FRIENDLY_FIRE_HELP 12
#define COOPERATIVE_EXTRA_ENEMIES_HELP 16
#define COOPERATIVE_ENEMIES_PER_PLAYER_HELP 19
#define COOPERATIVE_ENEMIES_MULTIPLIER_HELP 20
#define COOPERATIVE_PLAYER_COLLISIONS_HELP 21
#define SERVER_PASSWORD_HELP 23
#define SERVER_HOST_OPTIONS_HELP 24

/* co-op's EXTRA ENEMIES' choices (port_settings.COOP_ENEMIES_MODES, in this
order): its amount's row is the choice's */
enum
{
	_cooperative_enemies_none,
	_cooperative_enemies_per_player,
	_cooperative_enemies_multiplier,
	NUMBER_OF_COOPERATIVE_ENEMIES_MODES
};

/* co-op's FRIENDLY FIRE's choices (network.coop_friendly_fire's values,
port_settings.COOP_FRIENDLY_FIRE_VALUES, in this order) */
static short const cooperative_friendly_fire_modes[] =
{
	_friendly_fire_off, _friendly_fire_on, _friendly_fire_shields_only, _friendly_fire_explosives_only
};

/* the most players Server Setup shows and sets: the multiplayer game's, or
the co-op game's (COOPERATIVE_DEFAULT_PLAYERS the first time in each game
hosted: multiplayer_host) */
static short *server_settings_maximum_players_index(void)
{
	short index;

	if (!hosting_cooperative())
		return &multiplayer.maximum_players_index;
	if (!multiplayer.cooperative_maximum_players_set)
	{
		multiplayer.cooperative_maximum_players_index = NUMBEROF(maximum_players) - 1;
		for (index = 0; index < NUMBEROF(maximum_players); index++)
		{
			if (maximum_players[index] == COOPERATIVE_DEFAULT_PLAYERS)
				multiplayer.cooperative_maximum_players_index = index;
		}
		multiplayer.cooperative_maximum_players_set = TRUE;
	}
	return &multiplayer.cooperative_maximum_players_index;
}

/* Server Setup's LISTING, PRIVATE: the multiplayer game's (as
network.host_public started it), or co-op's, saved in network.coop_public */
static boolean server_settings_private(void)
{
	return hosting_cooperative() ? !config_boolean("network.coop_public") : multiplayer.game_private;
}

static void server_settings_private_set(boolean private_game)
{
	if (!hosting_cooperative())
		multiplayer.game_private = private_game;
	else if (private_game != server_settings_private() &&
		!config_write("network.coop_public", private_game ? "false" : "true"))
	{
		platform_log("menus: could not write network.coop_public to config.toml");
	}
}

/* "server settings init": the game's name (player 1's, else the one given
last), the most players, the gametype's copy (once: the screen is made
again on coming back from an option's screen) */
static boolean server_settings_initialize(struct widget_instance *list)
{
	struct widget_instance *spinner = named(list, "max_players_spinner", 0);

	/* (co-op has no gametype to edit) */
	if (!hosting_cooperative())
		gametype_setup_begin();
	if (!multiplayer.game_name[0] && player_ui_get_active_player_profile_index(0) != NONE)
	{
		struct player_profile profile;

		player_ui_get_active_player_profile(0, &profile);
		ustrncpy(multiplayer.game_name, profile.player_name, NUMBEROF(multiplayer.game_name) - 1);
	}
	if (spinner)
	{
#ifdef HALO_SWITCH_CONSOLE
		/* port: the choices up to HOSTED_PLAYERS_LIMIT (the spinner's left and
		right wrap at its count of items) */
		spinner->parameters.list.number_of_items = (word)MIN(spinner->parameters.list.number_of_items,
			maximum_players_choices());
		*server_settings_maximum_players_index() = (short)PIN(*server_settings_maximum_players_index(), 0,
			maximum_players_choices() - 1);
#endif
#line 3721
		spinner->parameters.list.selected_index = *server_settings_maximum_players_index();
	}
#line 3722
	/* (PUBLIC or PRIVATE: this game's; the screen is made again on coming
	back from an option's screen) */
	if ((spinner = named(list, "listing_spinner", 0)) != NULL)
		spinner->parameters.list.selected_index = server_settings_private() ? 1 : 0;
	p2p_set_hosting_public(multiplayer.mode == _multiplayer_mode_host_internet && !server_settings_private());
	return TRUE;
}

static void wide_to_text(wchar_t const *wide, char *text, short size)
{
	short index;

	for (index = 0; wide[index] && index < size - 1; index++)
		text[index] = wide[index] < 0x80 ? (char)wide[index] : '?';
	text[index] = 0;
}

/* "server settings update" */
static void server_settings_update(struct widget_instance *list)
{
	struct widget_instance *spinner = named(list, "max_players_spinner", 0);
	struct widget_instance *row = named(list, "op_server_name", 0);
	char text[TEXT_FIELD_LENGTH];

	if (spinner)
		*server_settings_maximum_players_index() = (short)PIN(spinner->parameters.list.selected_index, 0,
			maximum_players_choices() - 1);
	wide_to_text(multiplayer.game_name, text, sizeof(text));
	text_field_show(named(list, "server_name_value", 0), text, text_field_editing(row));
	if (multiplayer.mode != _multiplayer_mode_host_internet)
		snprintf(text, sizeof(text), "NONE: A LAN GAME");
	else if (!config_boolean("network.online"))
		snprintf(text, sizeof(text), "INTERNET PLAY IS OFF (SETTINGS)");
	else if (!p2p_invite_link(text, sizeof(text)))
		snprintf(text, sizeof(text), "MADE WHEN THE GAME STARTS");
	text_field_show(named(list, "invite_value", 0), text, FALSE);
	{
		wchar_t type[ROW_TEXT_LENGTH];

		gametype_setup_type(type);
		text_set(named(list, "game_type_value", 0), type);
	}
	settings_help(list);
	{
		boolean cooperative = hosting_cooperative();
		short row;

		for (row = 0; row < NUMBEROF(server_settings_gametype_rows); row++)
			visible_set(named(list, server_settings_gametype_rows[row], 0), !cooperative);
		/* co-op's FRIENDLY FIRE, in their place: its help is its choice's */
		visible_set(named(list, "op_friendly_fire", 0), cooperative);
		if (cooperative && (spinner = named(list, "friendly_fire_spinner", 0)) != NULL)
		{
			short choice = (short)PIN(spinner->parameters.list.selected_index, 0,
				NUMBEROF(cooperative_friendly_fire_modes) - 1);
			struct widget_instance *help = list->parameters.list.extended_description;

			multiplayer.cooperative_friendly_fire = cooperative_friendly_fire_modes[choice];
			if (help && list->focused_child == named(list, "op_friendly_fire", 0))
				help->parameters.text_box.string_list_index = (short)(COOPERATIVE_FRIENDLY_FIRE_HELP + choice);
		}
		/* ... and its EXTRA ENEMIES, with the row of the amount of the one
		chosen below it (network.coop_enemies_mode and its amounts, which the
		host reads as the game begins: coop_enemies.c) */
		{
			struct widget_instance *help = list->parameters.list.extended_description;
			short mode = _cooperative_enemies_none;

			if ((spinner = named(list, "extra_enemies_spinner", 0)) != NULL)
			{
				mode = (short)PIN(spinner->parameters.list.selected_index, 0,
					NUMBER_OF_COOPERATIVE_ENEMIES_MODES - 1);
			}
			visible_set(named(list, "op_extra_enemies", 0), cooperative);
			visible_set(named(list, "op_enemies_per_player", 0), cooperative && mode == _cooperative_enemies_per_player);
			visible_set(named(list, "op_enemies_multiplier", 0), cooperative && mode == _cooperative_enemies_multiplier);
			if (cooperative && help)
			{
				if (list->focused_child == named(list, "op_extra_enemies", 0))
					help->parameters.text_box.string_list_index = (short)(COOPERATIVE_EXTRA_ENEMIES_HELP + mode);
				else if (list->focused_child == named(list, "op_enemies_per_player", 0))
					help->parameters.text_box.string_list_index = COOPERATIVE_ENEMIES_PER_PLAYER_HELP;
				else if (list->focused_child == named(list, "op_enemies_multiplier", 0))
					help->parameters.text_box.string_list_index = COOPERATIVE_ENEMIES_MULTIPLIER_HELP;
			}
		}
		/* ... and its PLAYER COLLISIONS, below them: ON or OFF, its help its
		choice's */
		visible_set(named(list, "op_player_collisions", 0), cooperative);
		if (cooperative && (spinner = named(list, "player_collisions_spinner", 0)) != NULL)
		{
			short choice = (short)PIN(spinner->parameters.list.selected_index, 0, 1);
			struct widget_instance *help = list->parameters.list.extended_description;

			multiplayer.cooperative_no_player_collisions = choice == 1;
			if (help && list->focused_child == named(list, "op_player_collisions", 0))
				help->parameters.text_box.string_list_index = (short)(COOPERATIVE_PLAYER_COLLISIONS_HELP + choice);
		}
	}
	/* LISTING (an internet game's): PUBLIC, listed in everyone's server
	browser, or PRIVATE, for this game. Its help is its choice's */
	visible_set(named(list, "op_listing", 0), multiplayer.mode == _multiplayer_mode_host_internet &&
		config_boolean("network.online") && config_boolean("network.public_lobby"));
	if ((spinner = named(list, "listing_spinner", 0)) != NULL && named(list, "op_listing", 0)->visible)
	{
		boolean public = spinner->parameters.list.selected_index == 0;
		struct widget_instance *help = list->parameters.list.extended_description;

		server_settings_private_set(!public);
		p2p_set_hosting_public(public);
		if (help && list->focused_child == named(list, "op_listing", 0))
			help->parameters.text_box.string_list_index = (short)(10 + spinner->parameters.list.selected_index);
	}
	/* HOST OPTIONS (its own screen: the host's rules of config.toml) */
	{
		struct widget_instance *help = list->parameters.list.extended_description;

		if (help && list->focused_child && list->focused_child == named(list, "op_host_options", 0))
			help->parameters.text_box.string_list_index = SERVER_HOST_OPTIONS_HELP;
	}
	/* PASSWORD (a PUBLIC internet game's): its stars, NONE if it has none */
	row = named(list, "op_password", 0);
	visible_set(row, named(list, "op_listing", 0) && named(list, "op_listing", 0)->visible &&
		!server_settings_private());
	if (row && !row->visible && text_field_editing(row))
		text_field_end(FALSE);
	if (row && row->visible)
	{
		struct widget_instance *help = list->parameters.list.extended_description;
		short index;

		for (index = 0; multiplayer.game_password[index] && index < (short)sizeof(text) - 1; index++)
			text[index] = '*';
		text[index] = 0;
		text_field_show(named(list, "password_value", 0), index ? text : "NONE", text_field_editing(row));
		if (help && list->focused_child == row)
			help->parameters.text_box.string_list_index = SERVER_PASSWORD_HELP;
	}
}

static void server_password_done(char const *text)
{
	snprintf(multiplayer.game_password, sizeof(multiplayer.game_password), "%s", text);
}

/* "ss edit server password" (its row's A: begins, or ends) */
static boolean server_password_edit(struct widget_instance *row)
{
	if (text_field_editing(row))
	{
		text_field_end(TRUE);
		return TRUE;
	}
	text_field_begin_masked(row, multiplayer.game_password, PASSWORD_LENGTH, server_password_done);
	return TRUE;
}

/* "ss edit server name" (its row's A: begins, or ends) */
static boolean server_name_edit(struct widget_instance *row)
{
	char text[TEXT_FIELD_LENGTH];

	if (text_field_editing(row))
	{
		text_field_end(TRUE);
		return TRUE;
	}
	wide_to_text(multiplayer.game_name, text, sizeof(text));
	text_field_begin(row, text, NUMBEROF(multiplayer.game_name) - 1, game_name_done);
	return TRUE;
}

/* "ss copy invite": the site's join page (p2p_invite_share_link), which chat
programs make a link of */
static boolean invite_copy(void)
{
	char link[TEXT_FIELD_LENGTH], shared[TEXT_FIELD_LENGTH];

	if (!p2p_invite_link(link, sizeof(link)))
		return campaign_fail();
	platform_clipboard_set(p2p_invite_share_link(link, shared, sizeof(shared)) ? shared : link);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* "ss start game": the settings given the server, then the lobby */
static boolean server_start(void)
{
	if (text_field_editing(NULL))
		text_field_end(TRUE);
	network_game_server_port_set_settings(multiplayer.game_name,
		maximum_players[PIN(*server_settings_maximum_players_index(), 0, NUMBEROF(maximum_players) - 1)]);
	/* (its listing's password: a PUBLIC internet game's, else none) */
	p2p_set_hosting_password(multiplayer.mode == _multiplayer_mode_host_internet && !server_settings_private() ?
		multiplayer.game_password : NULL);
	/* the gametype as Server Setup's options left it (co-op keeps its own,
	and its FRIENDLY FIRE) */
	if (hosting_cooperative())
	{
		gametype_setup_end();
		network_game_server_port_set_cooperative_friendly_fire(multiplayer.cooperative_friendly_fire);
		network_game_server_port_set_cooperative_player_collisions(!multiplayer.cooperative_no_player_collisions);
		network_game_server_port_set_cooperative_ally_damage(config_boolean("network.coop_ally_friendly_fire") != 0);
	}
	else if (!gametype_setup_apply())
		return campaign_fail();
	return global_network_game_server_get() != NULL;
}

/* ---- the browser (Join Game > Server Browser, LAN, Direct Link): the
games found on the LAN, or (Direct Link) from internet play's peers
(reached by an invite link, the clipboard, or Discord) */

#define JOIN_GAME_LABELS "pc\\main_menu\\multiplayer_type_select\\join_game\\join_game_ticker_labels"
enum { _join_game_label_servers = 6, _join_game_label_players, _join_game_label_page };

static boolean game_from_peer(struct advertised_game const *game)
{
	unsigned long address;

	return p2p_peer_address(game->xnaddr + 2, &address) != 0;
}

static boolean advertised_in_progress(struct advertised_game *game)
{
	return network_game_client_advertised_game_in_progress(global_network_game_client_get(), game);
}

static void browser_games_read(void)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;
	short pass, index;

	multiplayer.game_count = 0;
	if (!games || multiplayer.mode == _multiplayer_mode_server_browser)
		return;
	/* (the open games, then those under way) */
	for (pass = 0; pass < 2; pass++)
	{
		for (index = 0; index < MAXIMUM_ADVERTISED_GAMES; index++)
		{
			struct advertised_game *game = &games[index];

			if (network_game_client_advertised_game_is_valid(game) && !advertised_in_progress(game) == (pass == 0) &&
				game_from_peer(game) == (multiplayer.mode == _multiplayer_mode_direct_link) &&
				(game_from_peer(game) || browser_list_filter_allows(game->map_name)))
			{
				multiplayer.games[multiplayer.game_count++] = game;
			}
		}
	}
	if (multiplayer.game_chosen >= multiplayer.game_count)
		multiplayer.game_chosen = (short)MAX(0, multiplayer.game_count - 1);
}

static short browser_row_index(struct widget_instance *row)
{
	return row && !strncmp(row->name, "server_item_", 12) ? (short)(atoi(row->name + 12) - 1) : NONE;
}

/* a bar of buttons' focus, off one hidden: on its first one shown */
static void focus_off_hidden(struct widget_instance *bar)
{
	struct widget_instance *button;
	short button_index = 0;

	for (button = bar && bar->focused_child && !bar->focused_child->visible ? bar->child : NULL; button;
		button = button->next, button_index++)
	{
		if (button->visible)
		{
			bar->focused_child = button;
			bar->parameters.list.selected_index = button_index;
			break;
		}
	}
}

/* whether the browser's list's child can take focus (once visible): the
server browser's column titles too, which sort it */
static boolean browser_item_usable(struct widget_instance *child)
{
	return browser_row_index(child) != NONE || !strcmp(child->name, "join_game_button_bar") ||
		(multiplayer.mode == _multiplayer_mode_server_browser && !strcmp(child->name, "join_game_header"));
}

/* the browser's focus, off what cannot have it (at the start, or a row whose
game went): the first game, else the buttons (off those hidden) */
static void browser_focus(struct widget_instance *list)
{
	char const *const choices[] = { "server_item_1", "join_game_button_bar" };
	struct widget_instance *focused = list->focused_child;
	struct widget_instance *row;
	short index;

	/* (the rows' backgrounds: the focused one's outlined frame. The engine
	shows a list item's focus only on a bitmap of two frames, and theirs has
	three: normal, focused, selected) */
	for (row = list->child; row; row = row->next)
	{
		if (browser_row_index(row) != NONE)
			row->animation.current_frame_index = row == focused ? 1 : 0;
	}
	focus_off_hidden(named(list, "join_game_button_bar", 0));
	if (focused && focused->visible && !focused->disabled)
		return;
	for (index = 0; index < NUMBEROF(choices); index++)
	{
		struct widget_instance *child;
		short child_index = 0;

		for (child = list->child; child; child = child->next, child_index++)
		{
			if (!strcmp(child->name, choices[index]) && child->visible)
			{
				list->focused_child = child;
				list->parameters.list.selected_index = child_index;
				return;
			}
		}
	}
}

/* (the server browser's: below) */
static void lobby_browser_begin(struct widget_instance *screen);
static void lobby_browser_update(struct widget_instance *list);
static boolean lobby_browser_select(struct widget_instance *widget, short controller, short row,
	boolean *widget_deleted);

/* "gamespy screen init": the mode's title and parts; the games' client */
static boolean browser_initialize(struct widget_instance *screen, struct event_record *event,
	boolean *widget_deleted)
{
	char const *title = multiplayer.mode == _multiplayer_mode_lan ? "header_lan" :
		multiplayer.mode == _multiplayer_mode_direct_link ? "header_direct_link" : "header_server_browser";
	char const *const titles[] = { "header_internet", "header_lan", "header_direct_link", "header_server_browser" };
	char const *const unused[] = { "op_browser_mode", "join_game_button_update" };
	short index;

	server_browser_initialize(screen);
	for (index = 0; index < NUMBEROF(titles); index++)
		visible_set(named(screen, titles[index], 0), !strcmp(titles[index], title));
	for (index = 0; index < NUMBEROF(unused); index++)
		visible_set(named(screen, unused[index], 0), FALSE);
	visible_set(named(screen, "button_clipboard", 0), multiplayer.mode == _multiplayer_mode_direct_link);
	visible_set(named(screen, "join_game_button_refresh", 0), multiplayer.mode == _multiplayer_mode_server_browser);
	/* (the filter's button, the PC version's FILTERS: all games, multiplayer or co-op, in the Server Browser and LAN) */
	visible_set(named(screen, "join_game_button_filters", 0),
		multiplayer.mode == _multiplayer_mode_server_browser || multiplayer.mode == _multiplayer_mode_lan);
	{
		struct widget_instance *list = named(screen, "join_game_items_list", 0);
		struct widget_instance *child;

		/* (only the games' rows and the buttons take focus, and the server
		browser's column titles: not the other modes' titles, which sort
		nothing, nor the ticker) */
		for (child = list ? list->child : NULL; child; child = child->next)
			child->disabled = !browser_item_usable(child);
		if (list)
			browser_focus(list);
	}
	visible_set(named(screen, "scroll_up_button", 0), FALSE);
	visible_set(named(screen, "scroll_down_button", 0), FALSE);
	/* (the columns' sort arrows, both of each over its title: the list is
	not sorted; the server browser's shows its column's) */
	for (index = 0; named(screen, "header_sort_arrows", index); index++)
		visible_set(named(screen, "header_sort_arrows", index), FALSE);
	multiplayer.game_chosen = 0;
	/* (the server browser's games are internet play's listings; joining
	one reaches its host, whose game the client then finds as Direct Link's) */
	if (multiplayer.mode == _multiplayer_mode_server_browser)
		lobby_browser_begin(screen);
	return ui_widget_port_browse(screen, event, widget_deleted);
}

/* a scenario's name without its path */
static char const *scenario_name(char const *path)
{
	char const *name = strrchr(path, '\\');

	return name ? name + 1 : path;
}

/* the campaign level whose scenario a path or name is (a network co-op
game's map), else NONE */
static short campaign_level_of(char const *map_name)
{
	short level;

	for (level = 0; level < NUMBER_OF_SINGLE_PLAYER_LEVELS; level++)
	{
		if (!_stricmp(scenario_name(main_get_solo_level_name(level)), scenario_name(map_name)))
			return level;
	}
	return NONE;
}

/* a game's type as the browsers and lobby show it: its engine's name, or
CO-OP for one with none (network co-op: ui_widget_port_cooperative_level_choose) */
static wchar_t const *game_type_name(long engine_type)
{
	return engine_type == 0 ? L"CO-OP" : ENGINE_NAME(engine_type);
}

/* a map's name as the menus show it (a campaign level's too, hosted as
network co-op; its scenario's name, if not one of theirs), from its
scenario's path or name */
static void map_display_name(char const *map_name, wchar_t *text)
{
	char const *const *names;
	short index;
	short count;

	/* (every row, a map a map chooser's view leaves out too) */
	ui_widget_port_multiplayer_maps(&names, NULL);
	count = (short)ui_map_list_count_all();
	for (index = 0; index < count; index++)
	{
		if (!_stricmp(scenario_name(names[index]), scenario_name(map_name)))
		{
			multiplayer_map_text(index, text);
			return;
		}
	}
	if ((index = campaign_level_of(map_name)) != NONE)
	{
		string_get("pc\\main_menu\\map_list", index, text);
		return;
	}
	for (index = 0; map_name[index] && index < ROW_TEXT_LENGTH - 1; index++)
		text[index] = (wchar_t)(unsigned char)map_name[index];
	text[index] = 0;
}

static void game_map_name(struct advertised_game const *game, wchar_t *text)
{
	map_display_name(game->map_name, text);
}

/* ---- Join Game > Server Browser: internet play's public games (their
hosts' listings, p2p_lobby.c). Joining one joins its invite (as Direct
Link's PASTE LINK); once its host is reached its game is among the client's,
and an A press (posted) joins it, or shows its lobby if under way. The
column titles sort the games (again: the other way round); the game chosen
stays chosen while the list changes under it */

#define LOBBY_BROWSER_GAMES 256
/* milliseconds: a host not reached in this long is given up (p2p's own
wait is longer) */
#define LOBBY_BROWSER_JOIN_TIMEOUT 30000
/* how long the browser looks before it says it found none, and shows a
join that failed */
#define LOBBY_BROWSER_LOOK_TIME 6000
#define LOBBY_BROWSER_FAILED_TIME 8000
/* how long a message about the game chosen shows (why it cannot be
joined) */
#define LOBBY_BROWSER_MESSAGE_TIME 6000
/* the ticker's labels (join_game_ticker_labels) */
enum { _join_game_label_rules = 1, _join_game_label_message };

/* the orders the column titles choose (each the other way round on its
title's second press) */
enum
{
	/* the most players first (p2p_lobby_games' own order) */
	_lobby_browser_sort_players,
	_lobby_browser_sort_name,
	_lobby_browser_sort_map,
	_lobby_browser_sort_type,
	/* the shortest ping first, those not known last */
	_lobby_browser_sort_ping,
	NUMBER_OF_LOBBY_BROWSER_SORTS
};

/* the column titles that sort, by the order each chooses */
static char const *const lobby_browser_headers[NUMBER_OF_LOBBY_BROWSER_SORTS] =
{
	"op_sort_header_players", "op_sort_header_server_name", "op_sort_header_map", "op_sort_header_type",
	"op_sort_header_ping"
};

static struct
{
	struct p2p_listing games[LOBBY_BROWSER_GAMES];
	/* the games found, the first on the rows, the one last focused (Join's) */
	short count, first, chosen;
	/* whether it has shown a game (the first has the focus) */
	boolean shown;
	unsigned long begin_time;
	/* a game being joined: its host, its name, since when, the controller
	that asked; ready: its game reached (the A press posted) */
	boolean joining, ready;
	unsigned char identifier[6];
	char name[P2P_LISTING_NAME_SIZE + 1];
	unsigned long join_time;
	short controller;
	/* when the press was posted (again if it was lost) */
	unsigned long ready_time;
	/* the last that failed, and when */
	char failed_name[P2P_LISTING_NAME_SIZE + 1];
	unsigned long failed_time;
	/* the order (and whether the other way round) */
	short sort;
	boolean descending;
	/* the game chosen, by its host (the order may change under it), and
	the row focused the frame before (NONE: none) */
	unsigned char chosen_identifier[6];
	short last_row;
	/* a message about the game chosen (why it cannot be joined), and when */
	wchar_t message[ROW_TEXT_LENGTH * 2];
	unsigned long message_time;
	/* a game with a password chosen: the password screen's (its own copy:
	the rows' are read again each frame), and a join it began, which the
	browser takes up again as it comes back */
	struct p2p_listing password_game;
	boolean password_joined;
	/* since when the game list is down (0: it is not), for its note */
	unsigned long offline_time;
} lobby_browser;

/* the column titles that sort take the focus (the icons' do not) */
static void lobby_browser_headers_initialize(struct widget_instance *screen)
{
	struct widget_instance *header = named(screen, "join_game_header", 0);
	struct widget_instance *child;

	for (child = header ? header->child : NULL; child; child = child->next)
	{
		short sort;

		child->disabled = TRUE;
		for (sort = 0; sort < NUMBER_OF_LOBBY_BROWSER_SORTS; sort++)
		{
			if (!strcmp(child->name, lobby_browser_headers[sort]))
				child->disabled = FALSE;
		}
		if (header->focused_child == child && child->disabled)
			header->focused_child = NULL;
	}
}

static void lobby_browser_begin(struct widget_instance *screen)
{
	lobby_browser.count = 0;
	lobby_browser.first = 0;
	lobby_browser.chosen = 0;
	lobby_browser.shown = FALSE;
	/* (going on with the join the password screen began) */
	lobby_browser.joining = lobby_browser.password_joined;
	lobby_browser.ready = FALSE;
	lobby_browser.password_joined = FALSE;
	lobby_browser.begin_time = system_milliseconds();
	lobby_browser.last_row = NONE;
	lobby_browser.message[0] = 0;
	lobby_browser_headers_initialize(screen);
	p2p_lobby_browse(TRUE);
}

/* "gamespy screen dispose" */
static void lobby_browser_end(void)
{
	lobby_browser.joining = lobby_browser.ready = FALSE;
	p2p_lobby_browse(FALSE);
}

static void text_to_wide(char const *text, wchar_t *wide, short size)
{
	short index;

	for (index = 0; text[index] && index < size - 1; index++)
		wide[index] = (wchar_t)(unsigned char)text[index];
	wide[index] = 0;
}

static void lobby_browser_message(wchar_t const *text)
{
	ustrncpy(lobby_browser.message, text, NUMBEROF(lobby_browser.message) - 1);
	lobby_browser.message[NUMBEROF(lobby_browser.message) - 1] = 0;
	lobby_browser.message_time = system_milliseconds();
}

/* "gamespy select header": the games in that column's order, or the other
way round if they are already */
static boolean lobby_browser_sort_select(struct widget_instance *widget)
{
	short sort;

	for (sort = 0; sort < NUMBER_OF_LOBBY_BROWSER_SORTS; sort++)
	{
		if (!strcmp(widget->name, lobby_browser_headers[sort]))
		{
			lobby_browser.descending = sort == lobby_browser.sort && !lobby_browser.descending;
			lobby_browser.sort = sort;
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		}
	}
	return TRUE;
}

static long lobby_browser_compare_text(char const *a, char const *b)
{
	for (;; a++, b++)
	{
		char x = *a >= 'a' && *a <= 'z' ? (char)(*a - 32) : *a;
		char y = *b >= 'a' && *b <= 'z' ? (char)(*b - 32) : *b;

		if (x != y || !x)
			return (long)(unsigned char)x - (long)(unsigned char)y;
	}
}

static int lobby_browser_version_state(struct p2p_listing const *game, short *version);

/* two games' order in the column chosen (0: as p2p_lobby_games has them) */
static long lobby_browser_compare(struct p2p_listing const *a, struct p2p_listing const *b)
{
	long order;
	short version;
	int a_state = lobby_browser_version_state(a, &version), b_state = lobby_browser_version_state(b, &version);

	/* (a game of another network version last, whichever way sorted) */
	if (!a_state != !b_state)
		return a_state ? 1 : -1;
	switch (lobby_browser.sort)
	{
	case _lobby_browser_sort_name: order = lobby_browser_compare_text(a->name, b->name); break;
	case _lobby_browser_sort_map:
		order = lobby_browser_compare_text(scenario_name(a->map), scenario_name(b->map));
		break;
	case _lobby_browser_sort_type:
		order = ((long)a->engine_type * 2 + a->has_teams) - ((long)b->engine_type * 2 + b->has_teams);
		break;
	case _lobby_browser_sort_ping:
		order = a->ping == b->ping ? 0 : a->ping < 0 ? 1 : b->ping < 0 ? -1 : (long)a->ping - (long)b->ping;
		break;
	default: order = (long)b->player_count - (long)a->player_count; break;
	}
	return lobby_browser.descending ? -order : order;
}

/* the games in the order chosen (kept, as found, where it ties) */
static void lobby_browser_sort(void)
{
	static struct p2p_listing game;
	short index, other;

	for (index = 1; index < lobby_browser.count; index++)
	{
		game = lobby_browser.games[index];
		for (other = index; other > 0 && lobby_browser_compare(&lobby_browser.games[other - 1], &game) > 0; other--)
			lobby_browser.games[other] = lobby_browser.games[other - 1];
		lobby_browser.games[other] = game;
	}
}

/* the sorting column's arrow: up for A to Z (or the fewest first), down
for the other way */
static void lobby_browser_arrows_show(struct widget_instance *screen)
{
	short sort;

	for (sort = 0; sort < NUMBER_OF_LOBBY_BROWSER_SORTS; sort++)
	{
		struct widget_instance *arrows = named(named(screen, lobby_browser_headers[sort], 0), "header_sort_arrows", 0);
		/* (players' own order is the most first) */
		boolean up = (sort != _lobby_browser_sort_players) != lobby_browser.descending;
		struct widget_instance *arrow;

		visible_set(arrows, sort == lobby_browser.sort);
		visible_set(named(arrows, "header_sort_up_arrow", 0), up);
		visible_set(named(arrows, "header_sort_down_arrow", 0), !up);
		/* (the arrows' bright frame: their first is faint on the title) */
		for (arrow = arrows ? arrows->child : NULL; arrow; arrow = arrow->next)
			arrow->animation.current_frame_index = 1;
	}
}

/* the games whose names are valid, as a host keeps the names of the
machines and players that join it (network_game_server_clean_name): each
name cleaned (player_name_clean), and a game whose name has nothing left
that names it left out; returns how many are left */
static short lobby_browser_valid_games(struct p2p_listing *games, short count)
{
	short read;
	short written = 0;

	for (read = 0; read < count; read++)
	{
		wchar_t name[P2P_LISTING_NAME_SIZE + 1];
		short index;

		/* (the filter: all games, multiplayer or co-op) */
		if (!browser_list_filter_allows(games[read].map))
			continue;
		text_to_wide(games[read].name, name, NUMBEROF(name));
		if (!player_name_clean(name, NUMBEROF(name)))
			continue;
		/* (ASCII still: the listing's names are) */
		for (index = 0; name[index]; index++)
			games[read].name[index] = (char)name[index];
		games[read].name[index] = 0;
		if (written != read)
			games[written] = games[read];
		written++;
	}
	return written;
}

/* the game being joined, once its host is reached (the client's game from
it), else NULL */
static struct advertised_game *lobby_browser_joined_game(void)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;
	short index;

	for (index = 0; games && index < MAXIMUM_ADVERTISED_GAMES; index++)
	{
		if (network_game_client_advertised_game_is_valid(&games[index]) &&
			!memcmp(games[index].xnaddr + 2, lobby_browser.identifier, sizeof(lobby_browser.identifier)))
		{
			return &games[index];
		}
	}
	return NULL;
}

/* the focus on a game's row (0 to BROWSER_ROWS - 1) */
static void lobby_browser_focus_row(struct widget_instance *list, short row)
{
	struct widget_instance *child;
	short child_index = 0;
	char name[16];

	sprintf(name, "server_item_%d", row + 1);
	for (child = list->child; child; child = child->next, child_index++)
	{
		if (!strcmp(child->name, name))
		{
			list->focused_child = child;
			list->parameters.list.selected_index = child_index;
			return;
		}
	}
}

/* the rows' games: scrolled on at their ends while there are more games
past them, and the game chosen kept on its row while the order changes
under it. Returns the row focused (NONE: none) */
static short lobby_browser_rows_place(struct widget_instance *list)
{
	short focused = browser_row_index(list->focused_child);
	short index, found = NONE;

	for (index = 0; index < lobby_browser.count; index++)
	{
		if (!memcmp(lobby_browser.games[index].identifier, lobby_browser.chosen_identifier, 6))
			found = index;
	}
	if (focused != NONE && focused == lobby_browser.last_row && found != NONE &&
		found != lobby_browser.first + focused)
	{
		/* (the chosen game moved: the rows follow it) */
		lobby_browser.first = (short)PIN(found - focused, 0, MAX(0, lobby_browser.count - BROWSER_ROWS));
		focused = (short)(found - lobby_browser.first);
		lobby_browser_focus_row(list, focused);
	}
	else if (focused == BROWSER_ROWS - 1 && lobby_browser.first + BROWSER_ROWS < lobby_browser.count &&
		list_scrolls_at_end())
	{
		lobby_browser.first++;
		lobby_browser_focus_row(list, --focused);
	}
	else if (focused == 0 && lobby_browser.first > 0 && list_scrolls_at_end())
	{
		lobby_browser.first--;
		lobby_browser_focus_row(list, ++focused);
	}
	lobby_browser.first = (short)PIN(lobby_browser.first, 0, MAX(0, lobby_browser.count - BROWSER_ROWS));
	lobby_browser.last_row = focused;
	return focused;
}

/* ---- the server browser's main source (configure.py --game-browser):
the games of a game list, network.browser_url (port/linux/src/browser.c;
stats.chupathingy.org by default), merged with the listings heard on the
brokers. A game both have is shown once, as its listing (the same invite
token: its password's lock and sealed invite are the listing's), with what
the list says of it (its host, Delta's joining rules, its roster); one only
the brokers have is OpenCE's (legacy) while the list answers. While the list
is down the listings alone are shown, and the Rules line says so
(BROWSER_LIST_OFFLINE_NOTE). One on a Halo PC map, which its host lists as
<map>@ce (Custom Edition) or <map>@md (HaloMD), is marked PC or MD, and joined only where it
can be played (with the map in its family's folders: server_browser.c), as
a listing's on one is */

#ifdef HALO_GAME_BROWSER
static struct
{
	struct browser_game games[BROWSER_MAXIMUM_GAMES];
	/* whether each is in the browser's list (not one a listing has) */
	boolean shown[BROWSER_MAXIMUM_GAMES];
	short count;
} lobby_browser_listed;

/* whether two invites (an invite link's, the list's code) are the same
game's: their token, the last 32 hexadecimal digits */
static boolean lobby_browser_same_token(char const *link, char const *code)
{
	size_t link_length = strlen(link), code_length = strlen(code);

	return link_length >= 32 && code_length >= 32 && !_stricmp(link + link_length - 32, code + code_length - 32);
}

/* the game list's game a game of the browser's is, or NULL (a listing) */
static struct browser_game const *lobby_browser_listed_game(struct p2p_listing const *game)
{
	short index;

	for (index = 0; index < lobby_browser_listed.count; index++)
	{
		if (!lobby_browser_listed.games[index].direct && lobby_browser_same_token(game->invite,
			lobby_browser_listed.games[index].invite))
		{
			return &lobby_browser_listed.games[index];
		}
	}
	return NULL;
}

/* a game list's game's map: its scenario's name, a Halo PC map's @ce or
@md kept (its file's name cut short, if it must be, to keep it) */
static void lobby_browser_listed_map(struct browser_game const *game, char *map, short size)
{
	char const *name = scenario_name(game->map);
	size_t length = strlen(name);
	char const *suffix = map_family_suffix(map_family_parse(name, NULL, 0));
	size_t suffix_length = strlen(suffix);

	if (suffix_length && length > (size_t)size - 1)
		snprintf(map, (size_t)size, "%.*s%s", (int)(size - 1 - suffix_length), name, suffix);
	else
		snprintf(map, (size_t)size, "%s", name);
}

/* the game list's games, after the listings: those the listings have not */
static void lobby_browser_add_listed(void)
{
	/* (its gametypes as a listing names them) */
	static char const *const gametypes[] = { "Game", "CTF", "Slayer", "Oddball", "King", "Race", "Bomb" };
	short index, kept;

	lobby_browser_listed.count = 0;
	if (!config_boolean("network.online") || !config_boolean("network.public_lobby"))
		return;
	lobby_browser_listed.count = (short)browser_get_games(lobby_browser_listed.games, BROWSER_MAXIMUM_GAMES);
	/* (the filter: all games, multiplayer or co-op) */
	for (index = kept = 0; index < lobby_browser_listed.count; index++)
	{
		if (browser_list_filter_allows(lobby_browser_listed.games[index].map))
			lobby_browser_listed.games[kept++] = lobby_browser_listed.games[index];
	}
	lobby_browser_listed.count = kept;
	for (index = 0; index < lobby_browser_listed.count; index++)
	{
		struct browser_game const *listed = &lobby_browser_listed.games[index];
		struct p2p_listing *game;
		short other, engine;

		lobby_browser_listed.shown[index] = FALSE;
		/* (one heard directly is a listing the browser has already) */
		if (listed->direct)
			continue;
		for (other = 0; other < lobby_browser.count; other++)
		{
			if (lobby_browser_same_token(lobby_browser.games[other].invite, listed->invite))
				break;
		}
		if (other < lobby_browser.count || lobby_browser.count >= LOBBY_BROWSER_GAMES)
			continue;
		lobby_browser_listed.shown[index] = TRUE;
		game = &lobby_browser.games[lobby_browser.count++];
		csmemset(game, 0, sizeof(*game));
		snprintf(game->invite, sizeof(game->invite), "halo://join/%s", listed->invite);
		/* (the host's identifier: its invite's first 6 bytes, made a
		locally administered address, as p2p.c makes it) */
		for (other = 0; other < (short)sizeof(game->identifier); other++)
		{
			unsigned int value = 0;

			sscanf(listed->invite + 2 * other, "%2x", &value);
			game->identifier[other] = (unsigned char)value;
		}
		game->identifier[0] = (unsigned char)((game->identifier[0] & 0xFC) | 0x02);
		for (other = 0; other < BROWSER_NAME_LENGTH && listed->name[other] && other < P2P_LISTING_NAME_SIZE; other++)
		{
			unsigned short character = listed->name[other];

			game->name[other] = character >= 0x20 && character < 0x7F ? (char)character : '?';
		}
		lobby_browser_listed_map(listed, game->map, sizeof(game->map));
		engine = (short)PIN(listed->engine, 0, NUMBEROF(gametypes) - 1);
		snprintf(game->gametype, sizeof(game->gametype), "%s%s", listed->teams && engine != 1 ? "Team " : "",
			gametypes[engine]);
		/* (a campaign level is a co-op game, whatever variant its host had chosen last) */
		if (campaign_level_of(game->map) != NONE)
		{
			static char const *const difficulties[] = { "Easy", "Normal", "Heroic", "Legendary" };

			engine = 0;
			if (listed->difficulty >= 1 && listed->difficulty <= NUMBEROF(difficulties))
				snprintf(game->gametype, sizeof(game->gametype), "Co-op (%s)", difficulties[listed->difficulty - 1]);
			else
				snprintf(game->gametype, sizeof(game->gametype), "Co-op");
		}
		game->player_count = (unsigned char)PIN(listed->players, 0, 255);
		game->maximum_player_count = (unsigned char)PIN(listed->maximum_players, 0, 255);
		game->engine_type = (unsigned char)engine;
		game->open = listed->open;
		game->has_teams = listed->teams;
		game->version = listed->version;
		game->ping = -1;
	}
}

/* the Players line's names (the host's roster, when the list has it) */
static void lobby_browser_roster_text(struct p2p_listing const *game, wchar_t *text, short size)
{
	struct browser_game const *listed = lobby_browser_listed_game(game);
	short index, used;

	if (!listed || !listed->roster_count)
		return;
	for (index = 0; index < MIN(listed->roster_count, BROWSER_LISTED_ROSTER); index++)
	{
		wchar_t name[NUMBEROF(listed->roster[index].name) + 1];
		short character;

		for (character = 0; character < NUMBEROF(listed->roster[index].name) && listed->roster[index].name[character];
			character++)
		{
			name[character] = (wchar_t)listed->roster[index].name[character];
		}
		name[character] = 0;
		used = (short)ustrlen(text);
		/* (room kept for what is left unsaid) */
		if (used + (short)ustrlen(name) + 16 >= size)
			break;
		usnprintf(text + used, size - 1 - used, L"%s%s", index ? L", " : L": ", name);
		text[size - 1] = 0;
	}
	if (index < listed->roster_count)
	{
		used = (short)ustrlen(text);
		usnprintf(text + used, size - 1 - used, L" +%d more", listed->roster_count - index);
		text[size - 1] = 0;
	}
}

/* the score to win, when the list has it (0: not known) */
static short lobby_browser_score_limit(struct p2p_listing const *game)
{
	struct browser_game const *listed = lobby_browser_listed_game(game);

	return listed ? listed->score_limit : 0;
}

/* a game list's game of another network version than this build joins: -1
older, 1 newer, else 0 (a listing's, and any game of this version) */
static int lobby_browser_version_state(struct p2p_listing const *game, short *version)
{
	struct browser_game const *listed = lobby_browser_listed_game(game);

	if (!listed)
	{
		/* (a listing the game list lacks, over the brokers: by its own number) */
		*version = (short)game->version;
		return browser_version_state(game->version);
	}
	*version = (short)listed->version;
	return browser_game_version_state(listed);
}

/* the Rules line's host, when the list has it (docs/delta/list.md, Delta
List): " (MAC HOST, DELTA)", " (DEDICATED, LINUX, DELTA)", " (LEGACY, NETWORK
32)"; a listing the list lacks while it answers is OpenCE's; "" if not known */
static void lobby_browser_host_text(struct p2p_listing const *game, wchar_t *text, short size)
{
#define PLATFORM_CAPS_NAME(platform, key, tag, name, caps_name) JOIN_WIDE(caps_name),
	static wchar_t const *const platforms[] = { DELTA_PLATFORM_NAMES(PLATFORM_CAPS_NAME) };
#undef PLATFORM_CAPS_NAME
	struct browser_game const *listed = lobby_browser_listed_game(game);
	boolean dedicated;
	wchar_t const *platform;

	text[0] = 0;
	if (!listed)
	{
		/* (a listing the list lacks while it answers: OpenCE's, as the site says) */
		if (config_boolean("network.online") && config_boolean("network.public_lobby") &&
			browser_list_status() == BROWSER_LIST_ANSWERED)
		{
			usnprintf(text, size - 1, L" (%s, NETWORK %d)",
				game->opence_server ? JOIN_WIDE(HOST_LABEL_OPENCE_SERVER) : game->dedicated ? L"DEDICATED, LEGACY" : L"LEGACY",
				game->version);
			text[size - 1] = 0;
		}
		/* (and with the list down, by its listing alone) */
		else if (game->opence_server)
		{
			usnprintf(text, size - 1, L" (%s)", JOIN_WIDE(HOST_LABEL_OPENCE_SERVER));
			text[size - 1] = 0;
		}
		return;
	}
	dedicated = listed->hosting == BROWSER_HOSTING_DEDICATED || listed->hosting == BROWSER_HOSTING_OFFICIAL;
	platform = listed->has_platform && listed->host_platform < NUMBEROF(platforms) ? platforms[listed->host_platform] : L"";
	usnprintf(text, size - 1, L"%s%s%s%s%s%s%s",
		listed->badge == _server_badge_tier_official ? L"OFFICIAL SERVER" :
		listed->badge == _server_badge_tier_developer ? L"DEVELOPER SERVER" :
		listed->badge == _server_badge_tier_community ? L"COMMUNITY SERVER" :
		dedicated ? (listed->hosting == BROWSER_HOSTING_OFFICIAL ? L"OFFICIAL SERVER" : L"DEDICATED") : L"",
		dedicated && platform[0] ? L", " : L"", platform, !dedicated && platform[0] ? L" HOST" : L"",
		(dedicated || platform[0]) && listed->protocol &&
			!(listed->protocol == BROWSER_PROTOCOL_OPENCE && listed->opence_server) ? L", " : L"",
		listed->protocol == BROWSER_PROTOCOL_DELTA ? L"DELTA" : L"",
		listed->protocol == BROWSER_PROTOCOL_OPENCE && !listed->opence_server ? L"LEGACY" : L"");
	/* (its network version: an OpenCE host's always, a Delta host's when not this build's) */
	if (listed->version && (listed->protocol == BROWSER_PROTOCOL_OPENCE ||
		(listed->protocol == BROWSER_PROTOCOL_DELTA && listed->version != delta_legacy_announce())))
	{
		short length = (short)ustrlen(text);

		usnprintf(text + length, size - 1 - length, L", NETWORK %d", listed->version);
	}
	/* (an OpenCE dedicated server's neutral label, after its marking) */
	if (listed->opence_server)
	{
		short length = (short)ustrlen(text);

		usnprintf(text + length, size - 1 - length, L"%s%s", length ? L", " : L"",
			JOIN_WIDE(HOST_LABEL_OPENCE_SERVER));
	}
	text[size - 1] = 0;
	if (text[0])
	{
		wchar_t inner[96];

		ustrncpy(inner, text, NUMBEROF(inner) - 1);
		inner[NUMBEROF(inner) - 1] = 0;
		usnprintf(text, size - 1, L" (%s)", inner);
		text[size - 1] = 0;
	}
}

/* whether the game list is down (its games then those heard directly):
its note shows a while after it goes down or the browser opens, and while
no game is found */
static boolean lobby_browser_list_offline(unsigned long now)
{
	if (!config_boolean("network.online") || !config_boolean("network.public_lobby") ||
		browser_list_status() != BROWSER_LIST_FAILED)
	{
		lobby_browser.offline_time = 0;
		return FALSE;
	}
	if (!lobby_browser.offline_time || lobby_browser.offline_time < lobby_browser.begin_time)
		lobby_browser.offline_time = now ? now : 1;
	return !lobby_browser.count || now - lobby_browser.offline_time < LOBBY_BROWSER_MESSAGE_TIME;
}
#else
static void lobby_browser_add_listed(void)
{
}

static boolean lobby_browser_list_offline(unsigned long now)
{
	(void)now;
	return FALSE;
}

/* (never shown: no game list here) */
#define BROWSER_LIST_OFFLINE_NOTE ""

static void lobby_browser_roster_text(struct p2p_listing const *game, wchar_t *text, short size)
{
	(void)game;
	(void)text;
	(void)size;
}

static short lobby_browser_score_limit(struct p2p_listing const *game)
{
	(void)game;
	return 0;
}

static void lobby_browser_host_text(struct p2p_listing const *game, wchar_t *text, short size)
{
	(void)game;
	(void)size;
	text[0] = 0;
}

static int lobby_browser_version_state(struct p2p_listing const *game, short *version)
{
	*version = (short)game->version;
	return browser_version_state(game->version);
}
#endif

/* only the games this build can join (game_list_rules.h): a game the list
has by the list's word (browser_game_shown), a listing it lacks by its own
number (browser_version_shown), old builds' too; every game with
debug.show_all_games. Never a game of a blocked name (browser_name_blocked_text) */
static void lobby_browser_joinable_games(void)
{
	short index, kept;

	for (index = kept = 0; index < lobby_browser.count; index++)
	{
#ifdef HALO_GAME_BROWSER
		struct browser_game const *listed = lobby_browser_listed_game(&lobby_browser.games[index]);
		int shown = listed ? browser_game_shown(listed) : browser_version_shown(lobby_browser.games[index].version);
#else
		int shown = browser_version_shown(lobby_browser.games[index].version);
#endif

		if (shown && (browser_name_blocked_text(lobby_browser.games[index].name) ||
			browser_name_blocked_text(lobby_browser.games[index].name_utf8)))
			shown = 0;
		if (shown)
			lobby_browser.games[kept++] = lobby_browser.games[index];
	}
	lobby_browser.count = kept;
}

/* why a game of another network version is not joined (state from
lobby_browser_version_state), as every list says it (halo_join_reasons.h) */
static void lobby_browser_version_text(int state, short version, wchar_t *text, short size)
{
	(void)version;
	usnprintf(text, size - 1, L"%s", state < 0 ? JOIN_WIDE(JOIN_REASON_HOST_OLDER) : JOIN_WIDE(JOIN_REASON_NEEDS_UPDATE));
	text[size - 1] = 0;
}

/* a game's map as the menus show it, and its family (a Halo PC map's named
as the menus' map list names it: server_browser.c) */
static short lobby_browser_map_name(struct p2p_listing const *game, wchar_t *text)
{
	short family = server_browser_map_family(game->map, text, ROW_TEXT_LENGTH);

	if (family == _map_family_xbox)
		map_display_name(game->map, text);
	return family;
}

/* a game's map's mark after its name: before, after (" (", ")"), and its
family's (HALOMD, HALO PC) or its pack's tag (CE+) between, in capitals
(long: the Rules line's), else its short tag (MD, PC, CE+) after a space */
static void lobby_browser_map_mark(struct p2p_listing const *game, short family, boolean long_mark, wchar_t *mark,
	short size)
{
	char tag[16], title[64], text[24];
	short index;

	mark[0] = 0;
	/* (an MCC map: MCC, as Online Games and the site mark it) */
	if (!strncmp(game->map, "mcc_maps\\", 9))
		snprintf(tag, sizeof(tag), "%s", MAP_FAMILY_TAG_MCC);
	else if (family == _map_family_xbox)
		return;
	else if (family == _map_family_pack)
		ui_map_list_map_tag(game->map, tag, sizeof(tag), title, sizeof(title));
	else
		snprintf(tag, sizeof(tag), "%s", family == _map_family_halomd ? (long_mark ? "HALOMD" : "MD") :
			long_mark ? "HALO PC" : "PC");
	snprintf(text, sizeof(text), long_mark ? " (%s)" : " %s", tag);
	for (index = 0; text[index] && index < size - 1; index++)
		mark[index] = (wchar_t)(unsigned char)text[index];
	mark[index] = 0;
}

/* the Players line: how many of how many (and who, when it is known) */
static void lobby_browser_players_text(struct p2p_listing const *game, wchar_t *text, short size)
{
	usnprintf(text, size - 1, L"%d of %d", game->player_count, game->maximum_player_count);
	text[size - 1] = 0;
	lobby_browser_roster_text(game, text, size);
}

/* the Rules line: the gametype, its score (when known), the map, and
whether it is under way */
static void lobby_browser_rules_text(struct p2p_listing const *game, wchar_t *text, short size)
{
	wchar_t gametype[P2P_LISTING_GAMETYPE_SIZE + 1];
	wchar_t map[ROW_TEXT_LENGTH];
	wchar_t score[16];
	wchar_t host[96];
	wchar_t mark[24];
	short score_limit = lobby_browser_score_limit(game);
	short family;

	text_to_wide(game->gametype, gametype, NUMBEROF(gametype));
	family = lobby_browser_map_name(game, map);
	score[0] = 0;
	if (score_limit > 0)
		usnprintf(score, NUMBEROF(score) - 1, L" to %d", score_limit);
	/* (a dedicated server's game says so: its listing's flag, p2p_lobby.c;
	a game list's game, its host as the list says) */
	lobby_browser_host_text(game, host, NUMBEROF(host));
	lobby_browser_map_mark(game, family, TRUE, mark, NUMBEROF(mark));
	usnprintf(text, size - 1, L"%s%s on %s%s%s%s%s%s", gametype[0] ? gametype : ENGINE_NAME(game->engine_type),
		score, map, mark,
		game->dedicated && !host[0] ? L" (DEDICATED)" : L"", host,
		!game->open ? L": full or starting" : game->in_progress ? L": under way" : L"",
		game->locked ? L", password" : L"");
	text[size - 1] = 0;
}

/* "gamespy screen update" for the server browser: the rows (in the order
chosen), the Players and Rules lines (or a message in the Rules line's
place), the counts over the titles */
static void lobby_browser_update(struct widget_instance *list)
{
	struct widget_instance *stats = list->parameters.list.extended_description;
	struct widget_instance *row;
	short focused;
	wchar_t text[ROW_TEXT_LENGTH * 2];
	wchar_t players[ROW_TEXT_LENGTH * 2];
	unsigned long now = system_milliseconds();
	short chosen, version_of = 0;
	boolean message;

	lobby_browser.count = lobby_browser_valid_games(lobby_browser.games,
		(short)p2p_lobby_games(lobby_browser.games, LOBBY_BROWSER_GAMES));
	lobby_browser_add_listed();
	lobby_browser_joinable_games();
	lobby_browser_sort();
	focused = lobby_browser_rows_place(list);
	/* (the first game found takes the focus from the buttons, which had it
	while there were none) */
	if (lobby_browser.count && !lobby_browser.shown)
	{
		struct widget_instance *first_row = named(list, "server_item_1", 0);

		lobby_browser.shown = TRUE;
		if (first_row)
		{
			first_row->visible = TRUE;
			lobby_browser_focus_row(list, 0);
			focused = 0;
			lobby_browser.last_row = 0;
		}
	}
	if (focused != NONE)
		lobby_browser.chosen = (short)(lobby_browser.first + focused);
	lobby_browser.chosen = (short)PIN(lobby_browser.chosen, 0, MAX(0, lobby_browser.count - 1));
	chosen = lobby_browser.chosen;
	if (chosen < lobby_browser.count)
	{
		/* (a message is about the game chosen when it came) */
		if (memcmp(lobby_browser.games[chosen].identifier, lobby_browser.chosen_identifier, 6))
			lobby_browser.message[0] = 0;
		csmemcpy(lobby_browser.chosen_identifier, lobby_browser.games[chosen].identifier, 6);
	}
	for (row = list->child; row; row = row->next)
	{
		short index = browser_row_index(row);
		struct p2p_listing const *game;
		short family;

		if (index == NONE)
			continue;
		index = (short)(index + lobby_browser.first);
		row->visible = index < lobby_browser.count;
		if (index >= lobby_browser.count)
			continue;
		game = &lobby_browser.games[index];
		text_to_wide(game->name, text, ROW_TEXT_LENGTH);
		text_set(named(row, "server_item_server_name", 0), text);
		/* (a Halo PC map's game: marked) */
		family = lobby_browser_map_name(game, text);
		if (family != _map_family_xbox)
		{
			wchar_t mark[24];
			short length = (short)ustrlen(text);

			lobby_browser_map_mark(game, family, FALSE, mark, NUMBEROF(mark));
			usnprintf(text + length, ROW_TEXT_LENGTH - 1 - length, L"%s", mark);
			text[ROW_TEXT_LENGTH - 1] = 0;
		}
		text_set(named(row, "server_item_map", 0), text);
		text_set(named(row, "server_item_type", 0),
			campaign_level_of(game->map) != NONE ? game_type_name(0) : game_type_name(game->engine_type));
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%d/%d", game->player_count, game->maximum_player_count);
		text_set(named(row, "server_item_players", 0), text);
		/* (no ping yet: its host is reached only on joining) */
		{
			short version;
			int state = lobby_browser_version_state(game, &version);

			text_set(named(row, "server_item_ping", 0), game->failed ? L"FAILED" : state ? (state < 0 ? L"OLD" : L"NEW") :
				!game->open ? L"CLOSED" : game->in_progress ? L"LIVE" : L"");
		}
		/* (the lock: a game with a password. Its bitmap's first frame is
		empty, the PC version's for no lock; the next is the lock, in the
		menus' blue) */
		{
			struct widget_instance *lock = named(row, "server_item_locked", 0);

			visible_set(lock, game->locked);
			if (lock)
				lock->animation.current_frame_index = 1;
		}
		visible_set(named(row, "server_item_dedicated", 0), FALSE);
		visible_set(named(row, "server_item_classic", 0), FALSE);
	}
	lobby_browser_arrows_show(screen_of(list));
	/* joining: once the host is reached, its game joined (by an A press, on
	its row); given up after a while */
	if (lobby_browser.ready && now - lobby_browser.ready_time > 3000 &&
		now - lobby_browser.join_time <= LOBBY_BROWSER_JOIN_TIMEOUT)
	{
		lobby_browser.ready_time = now;
		ui_widget_port_post_button(lobby_browser.controller, BUTTON_A);
	}
	if (lobby_browser.joining)
	{
		if (lobby_browser.ready)
		{
			/* (its press posted: waiting for it, or for the timeout) */
			if (now - lobby_browser.join_time > LOBBY_BROWSER_JOIN_TIMEOUT)
				lobby_browser.joining = lobby_browser.ready = FALSE;
		}
		else if (lobby_browser_joined_game())
		{
			short index;

			lobby_browser.ready = TRUE;
			for (index = 0; index < lobby_browser.count; index++)
			{
				if (!memcmp(lobby_browser.games[index].identifier, lobby_browser.identifier, 6) &&
					index >= lobby_browser.first && index < lobby_browser.first + BROWSER_ROWS)
				{
					lobby_browser_focus_row(list, (short)(index - lobby_browser.first));
					lobby_browser.last_row = (short)(index - lobby_browser.first);
				}
			}
			lobby_browser.ready_time = now;
			ui_widget_port_post_button(lobby_browser.controller, BUTTON_A);
		}
		else if (now - lobby_browser.join_time > LOBBY_BROWSER_JOIN_TIMEOUT)
		{
			p2p_lobby_mark_failed(lobby_browser.identifier);
			csmemcpy(lobby_browser.failed_name, lobby_browser.name, sizeof(lobby_browser.failed_name));
			lobby_browser.failed_time = now ? now : 1;
			lobby_browser.joining = FALSE;
			platform_log("menus: could not reach the server browser's game %s", lobby_browser.name);
			ui_play_audio_feedback_sound(SOUND_ERROR);
		}
	}
	/* the Players line (the chosen game's), and the Rules line, or a
	message in its place */
	{
		wchar_t name[P2P_LISTING_NAME_SIZE + 1];

		message = TRUE;
		if (!config_boolean("network.online"))
			usnprintf(text, NUMBEROF(text) - 1, L"Turn on Internet Play in Settings.");
		else if (!config_boolean("network.public_lobby"))
			usnprintf(text, NUMBEROF(text) - 1, L"The server browser is off.");
		else if (lobby_browser.joining)
		{
			text_to_wide(lobby_browser.name, name, NUMBEROF(name));
			usnprintf(text, NUMBEROF(text) - 1, L"Connecting to %s...", name);
		}
		else if (lobby_browser.failed_time && now - lobby_browser.failed_time < LOBBY_BROWSER_FAILED_TIME)
		{
			/* (the host answered, but strict NATs kept the connection out:
			what helps, after it) */
			usnprintf(text, NUMBEROF(text) - 1, L"%s", p2p_join_failure() == P2P_JOIN_NO_CONNECTION ?
				JOIN_WIDE(JOIN_REASON_NO_CONNECTION_LINE) : JOIN_WIDE(JOIN_REASON_NO_ANSWER));
		}
		else if (lobby_browser_list_offline(now))
			usnprintf(text, NUMBEROF(text) - 1, L"%s", JOIN_WIDE(BROWSER_LIST_OFFLINE_NOTE));
		else if (!lobby_browser.count)
		{
			usnprintf(text, NUMBEROF(text) - 1, L"%s", now - lobby_browser.begin_time < LOBBY_BROWSER_LOOK_TIME ?
				L"Looking for public games..." : L"No public games found");
		}
		else if (lobby_browser.message[0] && now - lobby_browser.message_time < LOBBY_BROWSER_MESSAGE_TIME)
			usnprintf(text, NUMBEROF(text) - 1, L"%s", lobby_browser.message);
		/* (a game of another network version) */
		else if (chosen < lobby_browser.count &&
			lobby_browser_version_state(&lobby_browser.games[chosen], &version_of))
		{
			lobby_browser_version_text(lobby_browser_version_state(&lobby_browser.games[chosen], &version_of), version_of,
				text, NUMBEROF(text));
		}
		/* (what stops the chosen game being joined here: its Halo PC map) */
		else if (chosen < lobby_browser.count &&
			server_browser_map_blocked(lobby_browser.games[chosen].map, text, NUMBEROF(text)))
		{
		}
		else if (chosen < lobby_browser.count)
		{
			lobby_browser_rules_text(&lobby_browser.games[chosen], text, NUMBEROF(text));
			message = FALSE;
		}
		else
			text[0] = 0;
		text[NUMBEROF(text) - 1] = 0;
		if (chosen < lobby_browser.count)
			lobby_browser_players_text(&lobby_browser.games[chosen], players, NUMBEROF(players));
		else
			players[0] = 0;
		text_set_length(named(list, "ticker_player_info", 0), players, NUMBEROF(players));
		text_set_length(named(list, "ticker_rules_info", 0), text, NUMBEROF(text));
		if (named(list, "ticker_rules_info_label", 0))
		{
			named(list, "ticker_rules_info_label", 0)->parameters.text_box.string_list_index =
				message ? _join_game_label_message : _join_game_label_rules;
		}
	}
	if (stats)
	{
		wchar_t label[ROW_TEXT_LENGTH];
		long player_count = 0;
		short index;

		for (index = 0; index < lobby_browser.count; index++)
			player_count += lobby_browser.games[index].player_count;
		string_get(JOIN_GAME_LABELS, _join_game_label_players, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %ld", label, player_count);
		text_set(named(stats, "player_count_label", 0), text);
		string_get(JOIN_GAME_LABELS, _join_game_label_page, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %d/%d", label, chosen / BROWSER_ROWS + 1,
			MAX(1, (lobby_browser.count + BROWSER_ROWS - 1) / BROWSER_ROWS));
		text_set(named(stats, "page_count_label", 0), text);
		string_get(JOIN_GAME_LABELS, _join_game_label_servers, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %d", label, lobby_browser.count);
		text_set(named(stats, "server_count_label", 0), text);
	}
	browser_focus(list);
}

/* the game's host reached by its invite (joined, once it is reached:
lobby_browser_update) */
static boolean lobby_browser_join(struct p2p_listing const *game, short controller)
{
	/* (an open listing's invite is a public game's, which a player in it
	shares on Discord too; a password game's never) */
	if (!(game->locked ? p2p_join_invite(game->invite) : p2p_join_listed_invite(game->invite)))
		return FALSE;
	csmemcpy(lobby_browser.identifier, game->identifier, sizeof(lobby_browser.identifier));
	csmemcpy(lobby_browser.name, game->name, sizeof(lobby_browser.name));
	lobby_browser.joining = TRUE;
	lobby_browser.ready = FALSE;
	lobby_browser.join_time = system_milliseconds();
	lobby_browser.controller = controller;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* the server browser's rows and buttons: Refresh asks the hosts again; a
row (or Join) joins its game's invite, a game with a password once its
screen has it; the A press posted once its host is reached joins its game
(or shows its lobby, if under way) */
static boolean lobby_browser_select(struct widget_instance *widget, short controller, short row,
	boolean *widget_deleted)
{
	struct p2p_listing const *game;
	short index;

	/* (the press posted: whatever has the focus) */
	if (lobby_browser.ready)
	{
		struct advertised_game *found = lobby_browser_joined_game();

		lobby_browser.joining = lobby_browser.ready = FALSE;
		if (!found)
			return campaign_fail();
		if (advertised_in_progress(found))
		{
			/* (player 1 joining it: others join them there) */
			if (!multiplayer_player(controller))
				return FALSE;
			csmemcpy(multiplayer.preview_key_id, found->key_id, sizeof(multiplayer.preview_key_id));
			csmemcpy(multiplayer.preview_xnaddr, found->xnaddr, sizeof(multiplayer.preview_xnaddr));
			return ui_widget_port_open(widget, PREVIEW_NAME, widget_deleted);
		}
		if (!found->open)
			return campaign_fail();
		if (!multiplayer_player(controller))
			return FALSE;
		return ui_widget_port_join(widget, found, LOBBY_NAME, widget_deleted);
	}
	if (strstr(widget->name, "button_refresh"))
	{
		p2p_lobby_refresh();
		lobby_browser.begin_time = system_milliseconds();
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}
	if (row == NONE && !strstr(widget->name, "button_join"))
		return TRUE;
	if (lobby_browser.joining)
		return TRUE;
	index = row != NONE ? (short)(lobby_browser.first + row) : lobby_browser.chosen;
	if (index >= lobby_browser.count)
		return campaign_fail();
	game = &lobby_browser.games[index];
	/* (a game of another network version is listed, not joined) */
	{
		wchar_t blocked[ROW_TEXT_LENGTH * 2];
		short version = 0;
		int state = lobby_browser_version_state(game, &version);

		if (state)
		{
			lobby_browser_version_text(state, version, blocked, NUMBEROF(blocked));
			lobby_browser_message(blocked);
			return campaign_fail();
		}
	}
	/* (a Halo PC map's game, only with the map: a join without it would
	fail at its loading) */
	{
		wchar_t blocked[ROW_TEXT_LENGTH * 2];

		if (server_browser_map_blocked(game->map, blocked, NUMBEROF(blocked)) &&
			!server_browser_map_downloadable(game->map))
		{
			lobby_browser_message(blocked);
			return campaign_fail();
		}
	}
	if (!game->open)
	{
		lobby_browser_message(JOIN_WIDE(JOIN_REASON_NOT_OPEN));
		return campaign_fail();
	}
	if (!config_boolean("network.online"))
		return campaign_fail();
	/* (a game with a password: its screen asks for it, then joins) */
	if (game->locked)
	{
		lobby_browser.password_game = *game;
		lobby_browser.controller = controller;
		return ui_widget_port_open(widget, PASSWORD_NAME, widget_deleted);
	}
#ifdef HALO_GAME_BROWSER
	/* (a verified playlist's game: Online Games offers its map set first,
	then joins it: browser_screen.c) */
	{
		boolean browser_screen_playlist_offer(char const *link);

		if (browser_screen_playlist_offer(game->invite))
			return TRUE;
	}
#endif
	return lobby_browser_join(game, controller) || campaign_fail();
}

/* ---- the server browser's password screen (a game with a password
chosen: lobby_browser_select, tools/port_settings.py): its password typed at
once, shown as stars; JOIN GAME, or Enter, joins the game with it if it is
the game's (the browser, back again, goes on with the join), else its help
says it is not and the typing begins again */

/* its help's lines (tools/port_settings.py's) */
enum
{
	_password_help_ask = 1,
	_password_help_wrong,
	_password_help_failed,
};

static struct
{
	char text[PASSWORD_LENGTH + 1];
	short help;
} password_screen;

static void password_screen_done(char const *text)
{
	snprintf(password_screen.text, sizeof(password_screen.text), "%s", text);
}

/* "port password init" */
static boolean password_screen_initialize(struct widget_instance *list)
{
	struct widget_instance *row = named(list, "op_password", 0);

	password_screen.text[0] = 0;
	password_screen.help = _password_help_ask;
	if (row)
		text_field_begin_masked(row, "", PASSWORD_LENGTH, password_screen_done);
	return TRUE;
}

/* "port password update" */
static void password_screen_update(struct widget_instance *list)
{
	struct widget_instance *help = list->parameters.list.extended_description;
	char stars[PASSWORD_LENGTH + 1];
	short index;

	for (index = 0; password_screen.text[index] && index < PASSWORD_LENGTH; index++)
		stars[index] = '*';
	stars[index] = 0;
	text_field_show(named(list, "password_value", 0), stars, text_field_editing(named(list, "op_password", 0)));
	if (help)
		help->parameters.text_box.string_list_index = password_screen.help;
}

/* "port password join" (JOIN GAME, and Enter: password_screen_edit) */
static boolean password_screen_join(struct widget_instance *widget, boolean *widget_deleted)
{
	struct p2p_listing game = lobby_browser.password_game;
	struct widget_instance *row = named(screen_of(widget), "op_password", 0);

	if (text_field_editing(NULL))
		text_field_end(TRUE);
	if (!p2p_listing_unlock(&game, password_screen.text))
	{
		password_screen.help = _password_help_wrong;
		password_screen.text[0] = 0;
		if (row)
			text_field_begin_masked(row, "", PASSWORD_LENGTH, password_screen_done);
		return campaign_fail();
	}
	if (!lobby_browser_join(&game, lobby_browser.controller))
	{
		password_screen.help = _password_help_failed;
		return campaign_fail();
	}
	password_screen.text[0] = 0;
	lobby_browser.password_joined = TRUE;
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* "port password back" (B, Escape): back to the browser at once, though the
password is being typed */
static boolean password_screen_back(struct widget_instance *widget, boolean *widget_deleted)
{
	if (text_field_editing(NULL))
		text_field_end(FALSE);
	password_screen.text[0] = 0;
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* "port password edit" (the field's row's A: the typing begins; Enter, its
end, joins) */
static boolean password_screen_edit(struct widget_instance *row, boolean *widget_deleted)
{
	if (text_field_editing(row))
		return password_screen_join(row, widget_deleted);
	text_field_begin_masked(row, password_screen.text, PASSWORD_LENGTH, password_screen_done);
	return TRUE;
}

/* ---- the Custom Edition menus' DIRECT IP (and the Chupathingy menus', which
System Link's X opens: menu_tags.c): a game joined by its address, as
direct_join.c joins it. SERVER ADDRESS takes the address (the keyboard
types into it; a controller gets the on-screen keyboard), shown as stars
once entered (a host name as it is). The PC version's PASSWORD row is
RECENT here (a system link join has no password): A goes through the
addresses joined before, by their names (Saved server 1, ...), never the
addresses; one chosen is what JOIN joins. The help line says how the join
goes (direct_join_status) */

#ifdef HALO_GAME_BROWSER
#define DIRECT_IP_KEYBOARD_LENGTH 32
/* the help line's characters before it wraps (its box: the screen's own
help's widest line) */
#define DIRECT_IP_HELP_LINE 50
#define DIRECT_IP_HELP "pc\\main_menu\\multiplayer_type_select\\direct_ip\\cap_direct_ip_options"

static struct
{
	/* the address typed (never shown again once entered) */
	char text[DIRECT_JOIN_TEXT_SIZE];
	/* the recent address chosen (NONE: the one typed) */
	short recent;
	/* the on-screen keyboard up for it, and its text */
	boolean keyboard;
	wchar_t keyboard_text[DIRECT_IP_KEYBOARD_LENGTH];
} direct_ip;

static void direct_ip_typed(char const *text)
{
	snprintf(direct_ip.text, sizeof(direct_ip.text), "%s", text);
	if (text[0])
		direct_ip.recent = NONE;
}

/* "direct ip connect init" */
static boolean direct_ip_initialize(void)
{
	csmemset(direct_ip.text, 0, sizeof(direct_ip.text));
	direct_ip.keyboard = FALSE;
	/* (the last one joined, ready for JOIN: a LAN party's host again) */
	direct_ip.recent = direct_join_saved_count() ? 0 : NONE;
	direct_join_screen_alive();
	return TRUE;
}

/* each frame the screen is up (its widgets' or the overlay's,
menu_direct_ip.c): the join kept, the on-screen keyboard's words taken once
it closes with them */
static void direct_ip_frame(void)
{
	short index;

	direct_join_screen_alive();
	if (direct_ip.keyboard && !virtual_keyboard_active())
	{
		direct_ip.keyboard = FALSE;
		if (virtual_keyboard_last_exit_saved_text())
		{
			char typed[DIRECT_IP_KEYBOARD_LENGTH];

			for (index = 0; direct_ip.keyboard_text[index] && index < DIRECT_IP_KEYBOARD_LENGTH - 1; index++)
				typed[index] = direct_ip.keyboard_text[index] < 0x80 ? (char)direct_ip.keyboard_text[index] : '?';
			typed[index] = 0;
			direct_ip_typed(typed);
			csmemset(typed, 0, sizeof(typed));
		}
		csmemset(direct_ip.keyboard_text, 0, sizeof(direct_ip.keyboard_text));
	}
	if (direct_ip.recent >= direct_join_saved_count())
		direct_ip.recent = NONE;
}

/* SERVER ADDRESS's value (stars for an address typed, a host name as it
is) and RECENT's (NONE) */
static void direct_ip_values(char *address, int address_size, char *recent, int recent_size)
{
	if (direct_ip.recent == NONE || !direct_join_saved_name(direct_ip.recent, address, address_size))
		direct_address_shown(direct_ip.text, address, address_size);
	if (direct_ip.recent == NONE || !direct_join_saved_name(direct_ip.recent, recent, recent_size))
		snprintf(recent, recent_size, "NONE");
}

/* "direct ip connect update": the rows' values, the help line */
static void direct_ip_update(struct widget_instance *list)
{
	struct widget_instance *address_row = named(list, "op_server_address", 0);
	struct widget_instance *help = list->parameters.list.extended_description;
	char name[DIRECT_JOIN_NAME_SIZE + 16], recent[DIRECT_JOIN_NAME_SIZE + 16];
	wchar_t text[DIRECT_JOIN_STATUS_SIZE];
	short index;

	direct_ip_frame();
	direct_ip_values(name, sizeof(name), recent, sizeof(recent));
	if (text_field_editing(address_row))
		text_field_show(named(list, "server_address_value_label", 0), "", TRUE);
	else
		text_field_show(named(list, "server_address_value_label", 0), name, FALSE);
	text_field_show(named(list, "server_password_value_label", 0), recent, FALSE);
	/* (how the join goes, else the screen's own line) */
	if (help)
	{
		char const *status = direct_join_status();

		if (status[0])
		{
			short used = 0, line = 0;
			char const *word = status;

			/* (wrapped at a space before the box's edge, a line break as
			the menus' strings have it: a refusal's sentence is never cut) */
			while (*word && used < DIRECT_JOIN_STATUS_SIZE - 3)
			{
				short length = (short)strcspn(word, " ");

				if (line && line + 1 + length > DIRECT_IP_HELP_LINE)
				{
					text[used++] = L'\r';
					text[used++] = L'\n';
					line = 0;
				}
				else if (line)
				{
					text[used++] = L' ';
					line++;
				}
				for (index = 0; index < length && used < DIRECT_JOIN_STATUS_SIZE - 3; index++)
					text[used++] = (wchar_t)(unsigned char)word[index];
				line = (short)(line + length);
				word += length;
				while (*word == ' ')
					word++;
			}
			text[used] = 0;
		}
		else
			string_get(DIRECT_IP_HELP, 0, text);
		text_set_length(named(help, "direct_ip_help_text", 0), text, DIRECT_JOIN_STATUS_SIZE);
	}
}

/* RECENT's A: the next saved address (after the last, none) */
static boolean direct_ip_recent_next(void)
{
	short count = direct_join_saved_count();

	if (!count)
		return campaign_fail();
	direct_ip.recent = direct_ip.recent == NONE ? 0 : direct_ip.recent + 1 < count ? direct_ip.recent + 1 : NONE;
	if (direct_ip.recent != NONE)
		csmemset(direct_ip.text, 0, sizeof(direct_ip.text));
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* the on-screen keyboard for SERVER ADDRESS (a controller's way) */
static boolean direct_ip_keyboard(void)
{
	if (direct_join_active())
		direct_join_cancel();
	csmemset(direct_ip.keyboard_text, 0, sizeof(direct_ip.keyboard_text));
	direct_ip.keyboard = virtual_keyboard_launch_plain(direct_ip.keyboard_text, sizeof(direct_ip.keyboard_text),
		L"Address");
	return direct_ip.keyboard;
}

/* "direct ip edit field": A on SERVER ADDRESS types an address (a new one:
the one before is never shown to edit), on RECENT the next saved one */
static boolean direct_ip_edit(struct widget_instance *widget)
{
	struct widget_instance *screen = screen_of(widget);
	struct widget_instance *row = named(screen, "op_server_address", 0);

	if (widget->name && strstr(widget->name, "password"))
		return direct_ip_recent_next();
	if (!row)
		return FALSE;
	if (text_field_editing(row))
	{
		text_field_end(TRUE);
		return TRUE;
	}
	if (direct_join_active())
		direct_join_cancel();
	/* (the keys type already; a controller gets the on-screen keyboard) */
	if (ui_overlay_keyboard())
	{
		text_field_begin(row, "", DIRECT_JOIN_TEXT_SIZE - 1, direct_ip_typed);
		return TRUE;
	}
	return direct_ip_keyboard();
}

static boolean direct_ip_join(void);

/* "direct ip connect go" on DIRECT IP's JOIN: the address typed, else the
recent one chosen, joined (direct_join.c says how it goes) */
static boolean direct_ip_go(struct widget_instance *widget)
{
	struct widget_instance *row = named(screen_of(widget), "op_server_address", 0);
	boolean started;

	if (row && text_field_editing(row))
		text_field_end(TRUE);
	return direct_ip_join();
}

/* JOIN: the address typed, else the recent one chosen */
static boolean direct_ip_join(void)
{
	boolean started;

	if (direct_join_active())
		return TRUE;
	if (!direct_ip.text[0] && direct_ip.recent != NONE)
		started = direct_join_saved_start(direct_ip.recent);
	else
		started = direct_join_start(direct_ip.text);
	if (!started)
		return campaign_fail();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* ---- the same DIRECT IP drawn on the overlay (menu_direct_ip.c) */

void pc_menu_direct_ip_open(void)
{
	direct_ip_initialize();
}

void pc_menu_direct_ip_frame(void)
{
	direct_ip_frame();
}

void pc_menu_direct_ip_values(char *address, int address_size, char *recent, int recent_size)
{
	direct_ip_values(address, address_size, recent, recent_size);
}

/* the help line: how the join goes, else the screen's own words */
void pc_menu_direct_ip_help(char *text, int size)
{
	char const *status = direct_join_status();
	wchar_t help[ROW_TEXT_LENGTH];
	int index;

	if (status[0])
	{
		snprintf(text, size, "%s", status);
		return;
	}
	string_get(DIRECT_IP_HELP, 0, help);
	for (index = 0; index < size - 1 && help[index]; index++)
		text[index] = help[index] < 0x80 ? (char)help[index] : '?';
	if (size > 0)
		text[index] = 0;
}

boolean pc_menu_direct_ip_recent_next(void)
{
	return direct_ip_recent_next();
}

boolean pc_menu_direct_ip_keyboard(void)
{
	return direct_ip_keyboard();
}

/* the keys' words, once typed (Enter, or JOIN) */
void pc_menu_direct_ip_typed(char const *text)
{
	direct_ip_typed(text);
}

boolean pc_menu_direct_ip_join(void)
{
	return direct_ip_join();
}
#endif

/* "gamespy screen update": the games' rows (name, map, gametype, players),
the one chosen's line, the counts over the titles (the PC version's: its
players, page, servers) */
static void browser_update(struct widget_instance *list)
{
	struct widget_instance *row;
	struct widget_instance *stats = list->parameters.list.extended_description;
	short focused = browser_row_index(list->focused_child);

	{
		wchar_t filter[32];
		char label[32];

		snprintf(label, sizeof(label), "%s", browser_list_filter_label());
		text_to_wide(label, filter, NUMBEROF(filter));
		text_set(named(screen_of(list), "join_game_button_filters", 0), filter);
	}
	if (multiplayer.mode == _multiplayer_mode_server_browser)
	{
		lobby_browser_update(list);
		return;
	}
	browser_games_read();
	if (focused != NONE && focused < multiplayer.game_count)
		multiplayer.game_chosen = focused;
	for (row = list->child; row; row = row->next)
	{
		short index = browser_row_index(row);
		struct advertised_game *game;
		wchar_t text[ROW_TEXT_LENGTH];

		if (index == NONE)
			continue;
		row->visible = index < multiplayer.game_count;
		if (index >= multiplayer.game_count)
			continue;
		game = multiplayer.games[index];
		ustrncpy(text, game->game_name, NUMBEROF(game->game_name) - 1);
		text[NUMBEROF(game->game_name) - 1] = 0;
		text_set(named(row, "server_item_server_name", 0), text);
		game_map_name(game, text);
		text_set(named(row, "server_item_map", 0), text);
		text_set(named(row, "server_item_type", 0), game_type_name(game->engine_type));
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%d/%d", game->player_count, game->maximum_player_count);
		text_set(named(row, "server_item_players", 0), text);
		text_set(named(row, "server_item_ping", 0), advertised_in_progress(game) ? L"LIVE" : L"");
		visible_set(named(row, "server_item_locked", 0), FALSE);
		visible_set(named(row, "server_item_dedicated", 0), FALSE);
		visible_set(named(row, "server_item_classic", 0), FALSE);
	}
	{
		wchar_t text[ROW_TEXT_LENGTH * 2];

		if (multiplayer.mode == _multiplayer_mode_server_browser)
			text[0] = 0;
		else if (!multiplayer.game_count)
		{
			usnprintf(text, NUMBEROF(text) - 1, L"%s", multiplayer.mode == _multiplayer_mode_direct_link ?
				L"Copy an invite link, then PASTE LINK." :
				L"Looking for games on your LAN...");
		}
		else
		{
			struct advertised_game *game = multiplayer.games[multiplayer.game_chosen];

			usnprintf(text, NUMBEROF(text) - 1, L"%d players of %d, on %d machines%s", game->player_count,
				game->maximum_player_count, game->machine_count, advertised_in_progress(game) ? L": under way" : L"");
		}
		text[NUMBEROF(text) - 1] = 0;
		text_set(named(list, "ticker_player_info", 0), text);
		/* (an OpenCE dedicated server's game, by its advertisement: the
		lists' neutral label; or the project of a host of another project's
		code, by its Delta tag) */
		text[0] = 0;
#ifdef HALO_GAME_BROWSER
		if (multiplayer.mode != _multiplayer_mode_server_browser && multiplayer.game_count)
		{
			struct advertised_game *chosen = multiplayer.games[multiplayer.game_chosen];
			char const *project = network_game_client_advertised_game_project(global_network_game_client_get(), chosen);

			if (network_game_client_advertised_game_opence_server(global_network_game_client_get(), chosen))
				usnprintf(text, NUMBEROF(text) - 1, L"%s", JOIN_WIDE(HOST_LABEL_OPENCE_SERVER));
			else if (project)
			{
				int index;

				for (index = 0; project[index] && index < (int)NUMBEROF(text) - 1; index++)
					text[index] = (wchar_t)(unsigned char)project[index];
				text[index] = 0;
			}
		}
#endif
		text[NUMBEROF(text) - 1] = 0;
		text_set(named(list, "ticker_rules_info", 0), text);
	}
	if (stats)
	{
		wchar_t label[ROW_TEXT_LENGTH], text[ROW_TEXT_LENGTH];
		long players = 0;
		short index;

		for (index = 0; index < multiplayer.game_count; index++)
			players += multiplayer.games[index]->player_count;
		string_get(JOIN_GAME_LABELS, _join_game_label_players, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %ld", label, players);
		text_set(named(stats, "player_count_label", 0), text);
		/* (one page: the list holds every game found) */
		string_get(JOIN_GAME_LABELS, _join_game_label_page, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s 1/1", label);
		text_set(named(stats, "page_count_label", 0), text);
		string_get(JOIN_GAME_LABELS, _join_game_label_servers, label);
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s %d", label, multiplayer.game_count);
		text_set(named(stats, "server_count_label", 0), text);
	}
	browser_focus(list);
}

/* "direct ip connect go" (Direct Link's PASTE LINK): the invite
link on the clipboard reached, its game then in the list */
static boolean direct_link_from_clipboard(void)
{
	char text[TEXT_FIELD_LENGTH];
	char *link = text;
	size_t length;

	if (!platform_clipboard_get(text, sizeof(text)))
		text[0] = 0;
	while (*link == ' ' || *link == '\t' || *link == '\r' || *link == '\n')
		link++;
	for (length = strlen(link); length && (link[length - 1] == ' ' || link[length - 1] == '\t' ||
		link[length - 1] == '\r' || link[length - 1] == '\n'); length--)
		link[length - 1] = 0;
	if (!*link || !p2p_join_invite(link))
	{
		platform_log("menus: the clipboard has no invite link");
		return campaign_fail();
	}
	return TRUE;
}

/* joining the game chosen: player 1 in, then the lobby */
static boolean browser_join_chosen(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	if (multiplayer.game_chosen >= multiplayer.game_count)
		return campaign_fail();
	if (!multiplayer_player(controller))
		return FALSE;
	return ui_widget_port_join(widget, multiplayer.games[multiplayer.game_chosen], LOBBY_NAME, widget_deleted);
}

/* "gamespy select item" (a row: joins its game) and "gamespy select button"
(Join) */
static boolean browser_select(struct widget_instance *widget, struct event_record *event, short controller,
	boolean *widget_deleted)
{
	short row = browser_row_index(widget);

	if (strstr(widget->name, "button_filters"))
	{
		browser_list_filter_cycle();
		multiplayer.game_chosen = 0;
		lobby_browser.chosen = lobby_browser.first = 0;
		ui_play_audio_feedback_sound(SOUND_FORWARD);
		return TRUE;
	}
	if (multiplayer.mode == _multiplayer_mode_server_browser)
		return lobby_browser_select(widget, controller, row, widget_deleted);
	if (row != NONE)
		multiplayer.game_chosen = row;
	if (row != NONE || strstr(widget->name, "button_join"))
	{
		/* (a game under way: its lobby first, then JOIN GAME) */
		if (multiplayer.game_chosen < multiplayer.game_count &&
			advertised_in_progress(multiplayer.games[multiplayer.game_chosen]))
		{
			/* (player 1 joining it: others join them there) */
			if (!multiplayer_player(controller))
				return FALSE;
			csmemcpy(multiplayer.preview_key_id, multiplayer.games[multiplayer.game_chosen]->key_id,
				sizeof(multiplayer.preview_key_id));
			csmemcpy(multiplayer.preview_xnaddr, multiplayer.games[multiplayer.game_chosen]->xnaddr,
				sizeof(multiplayer.preview_xnaddr));
			return ui_widget_port_open(widget, PREVIEW_NAME, widget_deleted);
		}
		return browser_join_chosen(widget, controller, widget_deleted);
	}
	return TRUE;
}

/* "player profile save changes" (Settings' OK, the profile being edited):
saved if it has changes, as the Xbox's (the saving screen follows); if it
has none (the settings' own screens write theirs to config.toml as their OK
is chosen), editing ends and the previous screen comes back, as CANCEL
(the Xbox's called that a failure, and closed every screen) */
static boolean profile_save_changes(struct widget_instance *widget, boolean *widget_deleted)
{
	if (player_ui_edit_profile_is_dirty())
	{
		if (profile_save_edited())
			return TRUE;
		platform_log("menus: could not save the profile's changes");
		return campaign_fail();
	}
	player_ui_end_editing_profile();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* "port pause end game" (the in-game pause menu's END GAME, the host's:
menu_tags.c's pause_patch): the game ends as its time limit would, its
players staying for the next (the carnage report, then the host's PICK GAME) */
static boolean pause_end_game(void)
{
	if (!global_network_game_server_get() || !game_engine_running())
		return campaign_fail();
	game_engine_end_game();
	return TRUE;
}

/* "port pause change teams" (a team game's pause menu's CHANGE TEAMS, Halo
PC's): the menu's player asks to be put on the other team (team_change.c,
which tells them what came of it); the menu closes either way */
static boolean pause_change_teams(struct widget_instance *widget)
{
	extern boolean team_change_ask(short local_player_index);

	if (!game_engine_running())
		return campaign_fail();
	team_change_ask(widget->local_player_index);
	return TRUE;
}

/* "port pause moderation" (the host's pause menu's MODERATION: menu_tags.c):
the Moderation screen over the pause menu (moderation_screen.c), its players
to kick or ban */
static boolean pause_moderation(void)
{
#ifdef HALO_GAME_BROWSER
	extern boolean moderation_screen_open(void);

	return moderation_screen_open() ? TRUE : campaign_fail();
#else
	return campaign_fail();
#endif
}

/* ---------- SETUP (port/assets/menus/chupathingy/setup_entry.xml): back to
the setup screen, by starting Chupathingy again on it (launcher.c); in the
menus' settings of every menu set, unless launcher.menu_entry is false (the
builds without the setup screen have none) */

boolean pc_menu_setup_offered(void)
{
#ifdef HALO_LAUNCHER
	return config_boolean("launcher.menu_entry") != 0;
#else
	return FALSE;
#endif
}

/* the menus' own map didn't load (main_new_map: a pack's maps the game can't
read): the setup screen, which shows the folder's maps and why, rather than a
blue screen. FALSE in a run nobody watches and in the builds without it */
boolean pc_menu_setup_after_failed_menus(char const *map_name)
{
#ifdef HALO_LAUNCHER
	extern BOOL platform_run_is_unwatched(void);

	if (platform_run_is_unwatched())
		return FALSE;
	platform_log("the menus' map '%s' doesn't load: starting again on the setup screen", map_name);
	return launcher_restart_to_setup() != 0;
#else
	(void)map_name;
	return FALSE;
#endif
}

/* "port setup open" (its A) */
boolean pc_menu_setup_open(void)
{
#ifdef HALO_LAUNCHER
	return launcher_restart_to_setup() != 0;
#else
	return FALSE;
#endif
}

/* "port pause guide" (the pause menu's DELTA: menu_tags.c): the Guide over
the pause menu (guide.c), which B closes back to it */
static boolean pause_guide(struct widget_instance *widget)
{
#ifdef HALO_GUIDE
	extern void guide_open(void);

	/* (the first player's alone) */
	if (widget->local_player_index != 0)
		return FALSE;
	guide_open();
	return TRUE;
#else
	(void)widget;
	return FALSE;
#endif
}

/* "port delta open" (the main menus' DELTA, menu_tags.c and
chupathingy/main_menu.xml): DELTA over the menu, on PARTY, which B closes
back to it */
static boolean delta_open(struct widget_instance *widget)
{
#ifdef HALO_GUIDE
	extern void guide_open_party(void);

	/* (the main menu is any controller's: NONE there; a split screen
	player's own screen, the first player's alone) */
	if (widget->local_player_index > 0)
		return FALSE;
	guide_open_party();
	return TRUE;
#else
	(void)widget;
	return FALSE;
#endif
}

/* "port about open" (Settings' ABOUT, in the Gearbox and Chupathingy
menus): the About screen, in the Guide (guide.c), which B closes back to
Settings. Without the Guide (the consoles), the Chupathingy menus' picture
shows the build instead */
static boolean about_open(struct widget_instance *widget)
{
#ifdef HALO_GUIDE
	extern void guide_about_open(void);

	if (widget->local_player_index != 0)
		return FALSE;
	guide_about_open();
	return TRUE;
#else
	(void)widget;
	return FALSE;
#endif
}

/* "port pause controls" (the pause menu's CONTROLS: menu_tags.c): the
Gearbox menus' opens their Controls Setup (its handler's
widget), on player 1's profile, edited for it if none is (OK saves it); the
Xbox's, which have no such screen, the Controls screen over the pause menu
(controls_screen.c), for the menu's player */
static boolean controls_open(struct widget_instance *widget)
{
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_CONTROLS)
	extern short pc_menus_set(void);
	extern void controls_screen_open(short local_player_index, short page);

	if (pc_menus_set() == 0)
		controls_screen_open(widget->local_player_index, -1);
	else if (!player_ui_get_edit_player_profile() && pc_menu_profile_edit_begin())
		controls_page.own_edit = TRUE;
	return TRUE;
#else
	(void)widget;
	return FALSE;
#endif
}

/* ---- the lobby: the game's players (up to the port's 128), its map and
gametype, the countdown */

static struct network_player *lobby_players[HALO_PORT_MAXIMUM_NETWORK_PLAYERS];
static short lobby_player_count;

/* split screen: up to 4 players on this machine. In the lobby, a controller
not playing presses START to join ("port lobby join"), then chooses a
profile (its screen, "port lobby player choose"); ADD PLAYER ("port lobby
add player") gives one gamepad its own controller first (as it shares
player 1's: pc_menu_split_players). A player's B leaves the game alone ("port
lobby leave"; the machine's last leaves it). In game, a player's pause menu's
QUIT is theirs (the Xbox's "mp game player quit") */
static struct
{
	/* ADD PLAYER chosen: one gamepad is the new player's */
	boolean adding;
	/* the controller choosing its profile, NONE if none */
	short controller;
} lobby_join = { FALSE, NONE };

/* the client's player of the controller on this machine, NULL if none */
static struct network_player *lobby_local_player(short controller)
{
	void *client = global_network_game_client_get();
	struct network_game *game = client ? network_game_client_get_game(client) : NULL;
	short machine_index = network_game_client_get_local_machine_index();
	short index;

	for (index = 0; game && machine_index != NONE && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *player = &game->players[index];

		if (network_player_is_valid(player) && (short)player->machine_index == machine_index &&
			(short)player->controller_index == controller)
		{
			return player;
		}
	}
	return NULL;
}

/* whether the controller plays (or is to: joined, not yet added) */
static boolean lobby_controller_playing(short controller)
{
	return player_ui_local_player_wants_to_play_multiplayer(controller) || lobby_local_player(controller);
}

/* this machine's players in the network game (or to be) */
static short lobby_local_player_count(void)
{
	short controller, count = 0;

	if (!global_network_game_client_get())
		return 0;
	for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
		count += lobby_controller_playing(controller) ? 1 : 0;
	return count;
}

/* the players of a split screen game of this machine alone (the Xbox
menus' split screen setup), from its network game: a map's pause menu is
made while it loads, before the game has its local players
(players_port_local_player_count is 0 then), and the setup has no lobby or
client players to count. The multiplayer bots, machines of their own, are
not players at this machine */
#if HALO_MPBOTS
int mpbots_machine_is_bot(long machine_index);
#endif
static short split_local_player_count(void)
{
	void *server = global_network_game_server_get();
	struct network_game *game;
	short index, count = 0;

	if (!server || !network_game_is_splitscreen_local())
		return 0;
	game = network_game_server_get_game(server);
	for (index = 0; game && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		struct network_player *player = &game->players[index];

		if (!network_player_is_valid(player))
			continue;
#if HALO_MPBOTS
		if (mpbots_machine_is_bot(player->machine_index))
			continue;
#endif
		count++;
	}
	return count;
}

/* (xinput_sdl.c) whether this machine has, or is adding, a second player: co-op,
or split screen in a network game (a player who quit keeps their part of the
screen until the game ends). Then one gamepad is its own controller, not
sharing player 1's with the keyboard */
unsigned char pc_menu_split_players(void)
{
	return player_spawn_count >= 2 || lobby_join.adding || lobby_join.controller != NONE ||
		lobby_local_player_count() >= 2 || players_port_local_player_count() >= 2 ||
		split_local_player_count() >= 2;
}

/* the split screen setup's SELECT PROFILE: a box for each controller,
whose A joins its player */
#define SPLIT_SETUP_SCREEN \
	"ui\\shell\\main_menu\\multiplayer_type_select\\split_screen\\4way_profile_select\\4way_start2join_screen"

/* (xinput_sdl.c) whether the split screen setup's SELECT PROFILE is up.
Asked on every input poll while one gamepad is connected, in game too, so it
looks at the screen that is up (one name compare) rather than walking every
tag with tag_loaded. ui_widget_port_active_screen_tag is built only with the
Guide (ui_widget.c): the desktop and Android. The dedicated servers and the
consoles, which have no keyboard player to set apart, say no */
unsigned char pc_menu_split_setup_shown(void)
{
#if defined(HALO_GUIDE) && (!defined(HALO_MCC) || HALO_MCC)
	extern long ui_widget_port_active_screen_tag(void);
	extern char *tag_get_name(long tag_index);
	extern unsigned long tag_get_group_tag(long tag_index);
	long tag = ui_widget_port_active_screen_tag();

	return tag != NONE && tag_get_group_tag(tag) == 'DeLa' && !_stricmp(tag_get_name(tag), SPLIT_SETUP_SCREEN);
#else
	return FALSE;
#endif
}

/* (xinput_sdl.c) whether the controller has joined multiplayer on this
machine, or plays in the network game */
unsigned char pc_menu_controller_joined(short controller)
{
	return controller >= 0 && controller < MAXIMUM_LOCAL_PLAYERS && lobby_controller_playing(controller);
}

/* the lobby's widget that has the focus (the one a press goes to) */
static struct widget_instance *focused_leaf(struct widget_instance *widget)
{
	while (widget->parent)
		widget = widget->parent;
	while (widget->focused_child)
		widget = widget->focused_child;
	return widget;
}

/* "port lobby open" (the lobby made, or come back to): no player being added */
static boolean lobby_join_reset(void)
{
	lobby_join.adding = FALSE;
	lobby_join.controller = NONE;
	return TRUE;
}

/* "port lobby add player" (ADD PLAYER): the next START of another controller
joins (one gamepad leaves the keyboard's controller for its own) */
static boolean lobby_add_player(void)
{
	if (lobby_local_player_count() >= MAXIMUM_LOCAL_PLAYERS)
		return campaign_fail();
	lobby_join.adding = TRUE;
	return TRUE;
}

/* "port lobby join" (START): a controller not playing joins, choosing its
profile next (FALSE: no profile screen); a player's START is the focused
button's */
static boolean lobby_join_start(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	void *client = global_network_game_client_get();
	struct network_game *game = client ? network_game_client_get_game(client) : NULL;
	short state_data;

	if (lobby_controller_playing(controller))
	{
		ui_widget_port_dispatch_event(focused_leaf(widget), BUTTON_START, controller, widget_deleted);
		return FALSE;
	}
	if (!game || network_game_client_get_state(client, &state_data) != _client_state_pregame)
		return campaign_fail();
	if (lobby_player_count >= game->maximum_players)
	{
		display_error_text_deferred(L"The game is full.", NONE);
		return campaign_fail();
	}
	lobby_join.controller = controller;
	return TRUE;
}

/* "port lobby leave" (B): a player leaves the game, the machine's last
leaving it (TRUE: back from the lobby); a controller not playing cancels
ADD PLAYER */
static boolean lobby_leave(struct widget_instance *widget, struct event_record *event, short controller,
	boolean *widget_deleted)
{
	if (!lobby_controller_playing(controller))
	{
		lobby_join_reset();
		return FALSE;
	}
	return ui_widget_port_unjoin_player(widget, event, widget_deleted);
}

/* "port lobby player list initialize": on the joining controller's profile,
else the first no other player of this machine has */
static boolean lobby_player_list_initialize(struct widget_instance *list)
{
	long mine = lobby_join.controller != NONE ? player_ui_get_active_player_profile_index(lobby_join.controller) : NONE;
	short index, controller;

	profile_list_read(TRUE);
	profile_list.chosen = 0;
	for (index = profile_list.count - 1; index >= 0; index--)
	{
		boolean taken = FALSE;

		for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
		{
			taken |= controller != lobby_join.controller && lobby_controller_playing(controller) &&
				player_ui_get_active_player_profile_index(controller) == profile_list.indices[index];
		}
		if (!taken)
			profile_list.chosen = index;
	}
	for (index = 0; index < profile_list.count && mine != NONE; index++)
	{
		if (profile_list.indices[index] == mine)
			profile_list.chosen = index;
	}
	profile_list.first = (short)PIN(profile_list.chosen - PROFILE_ROWS / 2, 0,
		MAX(0, profile_list.count + 1 - PROFILE_ROWS));
	focus_row(list, (short)(profile_list.chosen - profile_list.first));
	return TRUE;
}

/* "port lobby player choose": the joining controller's player on the profile
chosen (the lobby's "net splitscreen prejoin players" adds them) */
static boolean lobby_player_choose(void)
{
	short controller = lobby_join.controller;

	if (controller == NONE || profile_list.chosen >= profile_list.count ||
		!ui_widget_port_multiplayer_player(controller, profile_list.indices[profile_list.chosen]))
	{
		return campaign_fail();
	}
	return TRUE;
}

/* the lobby's line under its players: how another player joins */
static void lobby_join_help(struct widget_instance *list)
{
	struct widget_instance *help = named(screen_of(list), "lobby_join_help", 0);
	wchar_t const *text = L"";
	short controller;

	if (lobby_join.adding)
	{
		text = L"New player: press START.";
	}
	else if (lobby_local_player_count() < MAXIMUM_LOCAL_PLAYERS)
	{
		for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
		{
			if (input_has_gamepad(controller) && !lobby_controller_playing(controller))
				text = L"Another controller: press START.";
		}
	}
	text_set(help, text);
}

static void lobby_row_text(short row, wchar_t *text)
{
	struct network_player *player = lobby_players[multiplayer.lobby_first + row];
	struct network_game *game = network_game_client_get_game(global_network_game_client_get());
	wchar_t name[PROFILE_NAME_LENGTH > NUMBEROF(player->name) + 1 ? PROFILE_NAME_LENGTH : NUMBEROF(player->name) + 1];

	ustrncpy(name, player->name, NUMBEROF(player->name));
	name[NUMBEROF(player->name)] = 0;
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	/* (a player who shares their Delta profile, by its name: profile_names.c) */
	if (game && player >= game->players && player < game->players + NUMBEROF(game->players))
	{
		wchar_t profile_name[PROFILE_NAME_LENGTH];

		if (profile_names_player((long)(player - game->players), profile_name, PROFILE_NAME_LENGTH))
			usnprintf(name, NUMBEROF(name), L"%s", profile_name);
	}
#endif
	if (game && game->variant.universal_variant.teams)
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s  (%s)", name, player->team_index ? L"BLUE" : L"RED");
	else
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s", name);
	/* (this machine's players, when it has more than one: their controllers) */
	if (lobby_local_player_count() >= 2 && (short)player->machine_index == network_game_client_get_local_machine_index())
	{
		size_t length = ustrlen(text);

		usnprintf(text + length, ROW_TEXT_LENGTH - 1 - length, L"  [P%d]", player->controller_index + 1);
	}
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* ---- text boxes' own colours: a text box given one shows its text in it
in place of its definition's (ui_widget.c asks, for each text box it draws:
pc_menu_text_color), while the one who gave it keeps giving it (a widget
is drawn each frame its screen is up, and a gone widget's place may come to
hold another) */

#define MAXIMUM_TEXT_COLORS 48
/* a colour given this long ago is forgotten */
#define TEXT_COLOR_LIFETIME 250

static struct
{
	struct widget_instance const *widget;
	real_rgb_color rgb;
	unsigned long time;
} text_colors[MAXIMUM_TEXT_COLORS];

static void text_color_set(struct widget_instance const *widget, real red, real green, real blue)
{
	short index, free_index = NONE;

	if (!widget)
		return;
	for (index = 0; index < MAXIMUM_TEXT_COLORS; index++)
	{
		if (text_colors[index].widget == widget ||
			system_milliseconds() - text_colors[index].time > TEXT_COLOR_LIFETIME)
		{
			free_index = index;
			if (text_colors[index].widget == widget)
				break;
		}
	}
	if (free_index == NONE)
		return;
	text_colors[free_index].widget = widget;
	text_colors[free_index].rgb.red = red;
	text_colors[free_index].rgb.green = green;
	text_colors[free_index].rgb.blue = blue;
	text_colors[free_index].time = system_milliseconds();
}

static void text_color_clear(struct widget_instance const *widget)
{
	short index;

	for (index = 0; widget && index < MAXIMUM_TEXT_COLORS; index++)
	{
		if (text_colors[index].widget == widget)
			text_colors[index].widget = NULL;
	}
}

/* a value too long for its spinner scrolls (a marquee) while its row has
the focus (the pointer over it gives it): Audio Setup's OUTPUT DEVICE, whose
names the system gives. ui_widget.c asks for each spinner it draws whether
to scroll its value: how long it has had the focus, in milliseconds, else
NONE */
long pc_menu_text_marquee(struct widget_instance const *widget, boolean focus)
{
	static struct widget_instance const *shown;
	static unsigned long since, seen;
	struct pc_menu_setting *setting;
	unsigned long now = system_milliseconds();

	if (!focus || spinner_item(widget) || !(setting = pc_menu_setting_get(widget->definition_tag_index)) ||
		strcmp(setting->setting, "audio.device"))
	{
		return NONE;
	}
	/* (from the start each time it gets the focus) */
	if (widget != shown || now - seen > 200)
	{
		shown = widget;
		since = now;
	}
	seen = now;
	return (long)(now - since);
}

boolean pc_menu_text_color(struct widget_instance const *widget, real_rgb_color *rgb)
{
	short index;

	for (index = 0; index < MAXIMUM_TEXT_COLORS; index++)
	{
		if (text_colors[index].widget == widget &&
			system_milliseconds() - text_colors[index].time <= TEXT_COLOR_LIFETIME)
		{
			*rgb = text_colors[index].rgb;
			return TRUE;
		}
	}
	return FALSE;
}

/* the lobby's rows' players in their teams' colours (a game with teams),
as the scores show them */
static void lobby_rows_color(struct widget_instance *list, struct network_game const *game)
{
	struct widget_instance *row;
	short index = 0;

	for (row = list->child; row && index < LOBBY_ROWS; row = row->next, index++)
	{
		struct widget_instance *text = named(row, "list_item_text", 0);
		struct network_player const *player;

		if (strncmp(row->name, "list_item_", 10))
			break;
		player = index < lobby_player_count - multiplayer.lobby_first ? lobby_players[multiplayer.lobby_first + index] :
			NULL;
		if (!player || !game || !game->variant.universal_variant.teams)
			text_color_clear(text);
		else if (player->team_index)
			text_color_set(text, 0.38f, 0.58f, 1.0f);
		else
			text_color_set(text, 1.0f, 0.36f, 0.36f);
	}
}

/* the lobby's panel's map: its picture and name */
static void lobby_map_show(struct widget_instance *description, char const *map_name)
{
	char const *const *names;
	short count, map = 19, index;
	short level = campaign_level_of(map_name);

	/* (every row, a map a map chooser's view leaves out too) */
	ui_widget_port_multiplayer_maps(&names, NULL);
	count = (short)ui_map_list_count_all();
	struct widget_instance *widget;

	for (index = 0; index < count; index++)
	{
		if (!_stricmp(names[index], map_name))
			map = index;
	}
	/* (a network co-op game's level: its picture and name, sp_levels' and
	map_list's, in the place of the map's) */
	visible_set(named(description, "lobby_map_pic", 0), level == NONE);
	visible_set(named(description, "lobby_map_name", 0), level == NONE);
	visible_set(named(description, "replay_level_right_pic", 0), level != NONE);
	visible_set(named(description, "replay_level_right_name", 0), level != NONE);
	if ((widget = named(description, "lobby_map_pic", 0)) != NULL)
		widget->animation.current_frame_index = map < count ? multiplayer_map_picture(map) : map;
	if ((widget = named(description, "lobby_map_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = map < count ?
			multiplayer_map_string(map, _ui_map_list_string_lobby_name) : map;
	if (level == NONE)
		return;
	if ((widget = named(description, "replay_level_right_pic", 0)) != NULL)
		widget->animation.current_frame_index = level;
	if ((widget = named(description, "replay_level_right_name", 0)) != NULL)
		widget->parameters.text_box.string_list_index = level;
}

/* (the status, ASCII, as wide text after what text holds) */
static void append_hosting_status(wchar_t *text, size_t count, wchar_t const *separator, char const *status)
{
	size_t length = ustrlen(text);

	for (; *separator && length < count - 1; separator++)
		text[length++] = *separator;
	for (; *status && length < count - 1; status++)
		text[length++] = (wchar_t)(unsigned char)*status;
	text[length] = 0;
}

/* "port lobby update" */
static void lobby_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	void *client = global_network_game_client_get();
	struct network_game *game = client ? network_game_client_get_game(client) : NULL;
	short state_data, state = client ? network_game_client_get_state(client, &state_data) : NONE;
	wchar_t text[LOBBY_TEXT_LENGTH];
	short index;

	lobby_player_count = 0;
	for (index = 0; game && state >= _client_state_pregame && index < HALO_PORT_MAXIMUM_NETWORK_PLAYERS; index++)
	{
		if (network_player_is_valid(&game->players[index]))
			lobby_players[lobby_player_count++] = &game->players[index];
	}
	list_scroll(list, &multiplayer.lobby_first, lobby_player_count, LOBBY_ROWS);
	if (multiplayer.lobby_first > MAX(0, lobby_player_count - LOBBY_ROWS))
		multiplayer.lobby_first = (short)MAX(0, lobby_player_count - LOBBY_ROWS);
	rows_update(list, (short)MIN(lobby_player_count, LOBBY_ROWS), lobby_row_text);
	lobby_rows_color(list, game);
	lobby_join_help(list);
	visible_set(named(list, "lobby_button_team", 0), game && game->variant.universal_variant.teams);
	/* (the buttons' focus, off Switch Team when it is hidden) */
	focus_off_hidden(named(list, "lobby_button_bar", 0));
	visible_set(named(description, "lobby_right_item", 0), game != NULL && state >= _client_state_pregame);
	if (!game || state < _client_state_pregame)
	{
		profile_name_show(description);
		return;
	}
	lobby_map_show(description, game->map.name);
	{
		short seconds = network_game_client_get_seconds_to_game_start(client);
		char link[TEXT_FIELD_LENGTH];
		wchar_t gametype[NUMBEROF(game->variant.human_readable_game_description) + 1];

		ustrncpy(gametype, game->variant.human_readable_game_description, NUMBEROF(gametype) - 1);
		gametype[NUMBEROF(gametype) - 1] = 0;
		usnprintf(text, NUMBEROF(text) - 1, L"%s\r\n%s\r\n%d of %d players\r\n\r\n%s", gametype,
			ENGINE_NAME(game->variant.game_engine_index), lobby_player_count, game->maximum_players,
			seconds > 0 ? L"Starting in:" :
				game->machine_count < 2 && !network_game_solo_game() ? L"Waiting for players" : L"");
		text[NUMBEROF(text) - 1] = 0;
		if (seconds > 0)
		{
			size_t length = ustrlen(text);

			usnprintf(text + length, NUMBEROF(text) - 1 - length, L" %d", seconds);
		}
		/* (copied by itself only with network.copy_to_clipboard:
		sdl_platform.c) */
		if (global_network_game_server_get() && config_boolean("network.copy_to_clipboard") &&
			p2p_invite_link(link, sizeof(link)))
		{
			size_t length = ustrlen(text);

			usnprintf(text + length, NUMBEROF(text) - 1 - length, L"\r\n\r\nInvite link copied.");
		}
		/* (the host of an internet game: whether players can reach it) */
		{
			char status[192];

			if (global_network_game_server_get() && p2p_invite_link(link, sizeof(link)) &&
				p2p_hosting_status(status, sizeof(status)))
				append_hosting_status(text, NUMBEROF(text), L"\r\n\r\n", status);
		}
		text_set_length(named(description, "lobby_game_data", 0), text, LOBBY_TEXT_LENGTH);
	}
	profile_name_show(description);
}

/* ---- an in-progress game's lobby, before joining it (Direct Link and
LAN's rows of games under way): what its advertisement tells (no players'
names: they come with joining), JOIN GAME. Split screen players join here
as in the lobby (lobby_join), for the game starts at once for a machine
that joins it: player 1 as it opens, the others with START */

/* the previewed game, found again among the client's (NULL: gone) */
static struct advertised_game *preview_game(void)
{
	void *client = global_network_game_client_get();
	struct advertised_game *games = client ? network_game_client_get_available_games(client) : NULL;
	short index;

	for (index = 0; games && index < MAXIMUM_ADVERTISED_GAMES; index++)
	{
		if (network_game_client_advertised_game_is_valid(&games[index]) &&
			!csmemcmp(games[index].key_id, multiplayer.preview_key_id, sizeof(multiplayer.preview_key_id)) &&
			!csmemcmp(games[index].xnaddr, multiplayer.preview_xnaddr, sizeof(multiplayer.preview_xnaddr)))
		{
			return &games[index];
		}
	}
	return NULL;
}

/* the preview's status's end: the players joining from here, when there
are more than one (split screen) */
static void preview_players_text(wchar_t *text, short size)
{
	short controller;
	size_t length;

	if (lobby_local_player_count() < 2)
		return;
	length = ustrlen(text);
	usnprintf(text + length, size - 1 - length, L"\r\n\r\nJoining from here:");
	for (controller = 0; controller < MAXIMUM_LOCAL_PLAYERS; controller++)
	{
		struct player_profile profile;
		wchar_t name[NUMBEROF(profile.player_name) + 1];

		if (!player_ui_local_player_wants_to_play_multiplayer(controller))
			continue;
		player_ui_get_active_player_profile(controller, &profile);
		ustrncpy(name, profile.player_name, NUMBEROF(profile.player_name));
		name[NUMBEROF(profile.player_name)] = 0;
		text[size - 1] = 0;
		length = ustrlen(text);
		usnprintf(text + length, size - 1 - length, L"\r\n%s  [P%d]", name, controller + 1);
	}
	text[size - 1] = 0;
}

/* "port lobby preview update" */
static void preview_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct advertised_game *game = preview_game();
	boolean valid = game != NULL;
	wchar_t text[LOBBY_TEXT_LENGTH], name[NUMBEROF(game->game_name) + 1];

	visible_set(named(description, "lobby_right_item", 0), valid);
	if (valid)
	{
		lobby_map_show(description, game->map_name);
		usnprintf(text, NUMBEROF(text) - 1, L"%s\r\n%d of %d players\r\non %d machines", game_type_name(game->engine_type),
			game->player_count, game->maximum_player_count, game->machine_count);
		text[NUMBEROF(text) - 1] = 0;
		text_set_length(named(description, "lobby_game_data", 0), text, LOBBY_TEXT_LENGTH);
		ustrncpy(name, game->game_name, NUMBEROF(game->game_name));
		name[NUMBEROF(game->game_name)] = 0;
		/* (the text box does not wrap: lines of up to 28 characters) */
		usnprintf(text, NUMBEROF(text) - 1, L"%s\r\n\r\nGame in progress.%s", name,
			game->open ? L"" : L"\r\n\r\nCan't be joined now.");
		text[NUMBEROF(text) - 1] = 0;
		preview_players_text(text, NUMBEROF(text));
	}
	else
		usnprintf(text, NUMBEROF(text) - 1, L"The game is gone.");
	text[NUMBEROF(text) - 1] = 0;
	text_set_length(named(list, "preview_status", 0), text, LOBBY_TEXT_LENGTH);
	lobby_join_help(list);
	profile_name_show(description);
}

/* "port lobby preview add" (START): as the lobby's ("port lobby join"), a
controller not joining chooses its profile, to join with the others; a
joining player's START is the focused button's */
static boolean preview_add(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	struct advertised_game *game = preview_game();
	short count = lobby_local_player_count();

	if (lobby_controller_playing(controller))
	{
		ui_widget_port_dispatch_event(focused_leaf(widget), BUTTON_START, controller, widget_deleted);
		return FALSE;
	}
	if (!game || !game->open || count >= MAXIMUM_LOCAL_PLAYERS)
		return campaign_fail();
	if (game->player_count + count >= game->maximum_player_count)
	{
		display_error_text_deferred(L"The game is full.", NONE);
		return campaign_fail();
	}
	lobby_join.controller = controller;
	return TRUE;
}

/* "port lobby preview leave" (B): a joining player stays out, the last of
them backing out (TRUE); a controller not joining cancels ADD PLAYER, else
backs out for them all (the game is not joined yet: none is kept here) */
static boolean preview_leave(short controller)
{
	short index;

	if (!lobby_controller_playing(controller))
	{
		if (lobby_join.adding)
		{
			lobby_join_reset();
			return FALSE;
		}
		for (index = 0; index < MAXIMUM_LOCAL_PLAYERS; index++)
			player_ui_local_player_left_multiplayer_game(index);
		return TRUE;
	}
	player_ui_local_player_left_multiplayer_game(controller);
	return lobby_local_player_count() == 0;
}

/* "port lobby preview join": with the players joining from here (player 1,
as the preview opened, and those added), whom the lobby asks the host for
all at once ("net splitscreen prejoin players"): it starts the machine in
the game once it has them all */
static boolean preview_join(struct widget_instance *widget, short controller, boolean *widget_deleted)
{
	struct advertised_game *game = preview_game();

	if (!game || !game->open)
		return campaign_fail();
	if (!lobby_local_player_count() && !multiplayer_player(controller))
		return FALSE;
	return ui_widget_port_join(widget, game, LOBBY_NAME, widget_deleted);
}

/* ---- the gametype editor: Edit Gametypes' list (the built-in gametypes
and those saved), the gametype being edited (player_ui's) or Server Setup's
(a copy of the game's gametype), its options' screens: each option a
spinner, found by its name (the PC version's screens put them in another
order than the Xbox's, whose functions of the same names walk them by
place) */

boolean ui_widget_port_gametype_edit_begin(long profile_index);
boolean ui_widget_port_gametype_save(struct widget_instance *widget, boolean *widget_deleted);
boolean ui_widget_port_game_variant_set(struct game_variant *variant, struct game_variant_options const *options,
	byte const *modes);
byte *player_ui_get_edit_mode_options(void);
void player_ui_set_game_mode_options(byte const *modes);
byte const *player_ui_get_game_mode_options(void);
boolean ui_widget_port_gametype_delete(long profile_index);

#define GAMETYPE_EDIT_ROWS 11

static struct
{
	/* the list's */
	long gametypes[MAXIMUM_GAMETYPES];
	short count, first, chosen;
	boolean stale;
	long deleting;
	/* Server Setup's copy of the game's gametype, edited in place of
	player_ui's (setup) */
	boolean setup;
	struct game_variant setup_variant;
	struct game_variant_options setup_options;
	/* (and the gametype's further options, the game modes layer's) */
	byte setup_modes[16];
	/* the vehicle screen's side shown */
	short vehicle_side;
} gametype_edit = { { 0 }, 0, 0, 0, TRUE, NONE, FALSE };

static struct game_variant *edit_variant(void)
{
	return gametype_edit.setup ? &gametype_edit.setup_variant : player_ui_get_edit_playlist_profile();
}

static struct game_variant_options *edit_options(void)
{
	return gametype_edit.setup ? &gametype_edit.setup_options : player_ui_get_edit_playlist_options();
}

/* (the further options being edited: the game modes layer's 16 bytes) */
static byte *edit_modes(void)
{
	return gametype_edit.setup ? gametype_edit.setup_modes : player_ui_get_edit_mode_options();
}

enum
{
	_option_long,		/* a long of the variant */
	_option_byte,		/* a byte of the variant */
	_option_flag,		/* a bit of the variant's flags (argument), set by value 1 */
	_option_health,		/* the variant's health, tenths */
	_option_short,		/* a short of the options */
	_option_option_byte,	/* a byte of the options */
	_option_radar,		/* the options' radar players, and the variant's flag */
	_option_mode_byte	/* a byte of the further options (the game modes layer's) */
};

struct gametype_option
{
	char const *spinner;
	short kind;
	short offset;
	unsigned long argument;
	short count;
	long values[16];
};

#define VARIANT_FIELD(field) (short)offsetof(struct game_variant, field)
#define OPTIONS_FIELD(field) (short)offsetof(struct game_variant_options, field)
#define TIME_LIMITS { 0, 10, 15, 20, 25, 30, 45 }

static struct gametype_option const gametype_options[] =
{
	/* player options */
	{ "number_of_lives_spinner", _option_long, VARIANT_FIELD(universal_variant.lives), 0, 4, { 0, 1, 3, 5 } },
	{ "maximum_health_spinner", _option_health, 0, 0, 6, { 5, 10, 15, 20, 30, 40 } },
	{ "shields_spinner", _option_flag, 0, FLAG(_game_variant_no_shields_bit), 2, { 0, 1 } },
	{ "respawn_time_spinner", _option_long, VARIANT_FIELD(universal_variant.respawn_time), 0, 4, { 0, 150, 300, 450 } },
	{ "respawn_time_growth_spinner", _option_long, VARIANT_FIELD(universal_variant.respawn_time_growth), 0, 4,
		{ 0, 150, 300, 450 } },
	{ "odd_man_out_spinner", _option_byte, VARIANT_FIELD(universal_variant.odd_man_out), 0, 2, { 1, 0 } },
	{ "invisible_players_spinner", _option_flag, 0, FLAG(_game_variant_always_invisible_bit), 2, { 1, 0 } },
	{ "suicide_penalty_spinner", _option_long, VARIANT_FIELD(universal_variant.suicide_penalty), 0, 4,
		{ 0, 150, 300, 450 } },
	/* item options (weapon sets: the PC's list, then the Xbox's NO GRENADES) */
	{ "item_options_infinite_grenades_spinner", _option_flag, 0, FLAG(_game_variant_infinite_grenades_bit), 2,
		{ 1, 0 } },
	{ "item_options_weapon_set_spinner", _option_long, VARIANT_FIELD(universal_variant.weapon_set), 0, 14,
		{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 10 } },
	{ "item_options_starting_equipment_spinner", _option_flag, 0, FLAG(_game_variant_generic_starting_equipment_bit),
		2, { 0, 1 } },
	{ "map_weapons_spinner", _option_option_byte, OPTIONS_FIELD(no_map_weapons), 0, 2, { 0, 1 } },
	/* (the loadout: the weapon set's, or each player's two weapons) */
	{ "loadout_spinner", _option_option_byte, OPTIONS_FIELD(loadout), 0, 2, { _loadout_category, _loadout_custom } },
	{ "primary_weapon_spinner", _option_option_byte, OPTIONS_FIELD(primary_weapon), 0, NUMBER_OF_LOADOUT_WEAPONS,
		{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 } },
	{ "secondary_weapon_spinner", _option_option_byte, OPTIONS_FIELD(secondary_weapon), 0, NUMBER_OF_LOADOUT_WEAPONS,
		{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 } },
	/* indicator options */
	{ "indicator_options_radar display_spinner", _option_long, VARIANT_FIELD(universal_variant.goal_radar), 0, 3,
		{ 0, 1, 2 } },
	{ "indicator_options_players_on_radar_spinner", _option_radar, OPTIONS_FIELD(radar_players), 0, 3,
		{ _radar_players_all, _radar_players_friends, _radar_players_none } },
	{ "indicator_options_friends_on_screen_spinner", _option_flag, 0, FLAG(_game_variant_allow_friendly_navpoints_bit),
		2, { 1, 0 } },
	/* capture the flag */
	{ "assault_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.ctf.assault), 0, 2, { 1, 0 } },
	{ "single_flag_spinner", _option_long, VARIANT_FIELD(game_engine_variant.ctf.single_flag_time), 0, 6,
		{ 0, 1800, 3600, 5400, 9000, 18000 } },
	{ "flag_must_reset_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.ctf.flag_must_reset), 0, 2,
		{ 1, 0 } },
	{ "flag_at_home_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.ctf.flag_at_home_to_score), 0, 2,
		{ 1, 0 } },
	{ "captures_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 5,
		{ 1, 3, 5, 10, 15 } },
	{ "time_limit_spinner", _option_short, OPTIONS_FIELD(time_limit), 0, 7, TIME_LIMITS },
	/* king of the hill */
	{ "koth_moving_hill_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.king.moving_hill), 0, 2, { 1, 0 } },
	{ "koth_score_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 5,
		{ 1, 2, 5, 10, 15 } },
	{ "koth_team_play_spinner", _option_byte, VARIANT_FIELD(universal_variant.teams), 0, 2, { 1, 0 } },
	/* oddball */
	{ "trait_with_ball_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.trait_with_ball), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "trait_without_ball_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.trait_without_ball), 0, 4,
		{ 0, 1, 2, 3 } },
	{ "speed_with_ball_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.speed_with_ball), 0, 3,
		{ 1, 0, 2 } },
	{ "ball_type_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.oddball_ball_type), 0, 3,
		{ 0, 1, 2 } },
	{ "random_start_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.oddball.random_start), 0, 2, { 1, 0 } },
	{ "ball_spawn_count_spinner", _option_long, VARIANT_FIELD(game_engine_variant.oddball.ball_spawn_count), 0, 16,
		{ 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 } },
	{ "score_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 5, { 1, 2, 5, 10, 15 } },
	/* (Slayer's, Oddball's and Race's) */
	{ "team_play_spinner", _option_byte, VARIANT_FIELD(universal_variant.teams), 0, 2, { 1, 0 } },
	/* race */
	{ "team_scoring_spinner", _option_long, VARIANT_FIELD(game_engine_variant.race.team_scoring), 0, 3, { 0, 1, 2 } },
	{ "race_type_spinner", _option_long, VARIANT_FIELD(game_engine_variant.race.race_type), 0, 3, { 0, 1, 2 } },
	{ "laps_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 6,
		{ 1, 3, 5, 10, 15, 25 } },
	/* slayer (the PC's rows' names and labels are crossed: kill_penalty's
	row is labelled KILL IN ORDER, kill_in_order's KILL PENALTY; each sets
	what its label says) */
	{ "death_bonus_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.slayer.no_death_bonus), 0, 2, { 0, 1 } },
	{ "kill_penalty_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.slayer.kill_in_order), 0, 2, { 1, 0 } },
	{ "kill_in_order_spinner", _option_byte, VARIANT_FIELD(game_engine_variant.slayer.no_kill_penalty), 0, 2,
		{ 0, 1 } },
	/* (up to 500, for big games: tools/port_settings.py's STRING_INSERTS) */
	{ "kills_to_win_spinner", _option_long, VARIANT_FIELD(universal_variant.score_to_win), 0, 11,
		{ 5, 10, 15, 25, 50, 75, 100, 150, 200, 250, 500 } },
	/* team options */
	{ "friendly_fire_spinner", _option_short, OPTIONS_FIELD(friendly_fire), 0, 4,
		{ _friendly_fire_off, _friendly_fire_on, _friendly_fire_shields_only, _friendly_fire_explosives_only } },
	{ "friendly_fire_penalty_spinner", _option_short, OPTIONS_FIELD(friendly_fire_penalty), 0, 4, { 0, 5, 10, 15 } },
	{ "autobalance_spinner", _option_option_byte, OPTIONS_FIELD(auto_team_balance), 0, 2, { 0, 1 } },
	/* vehicle options (the side's set and counts: vehicles_update) */
	{ "vehicles_respawn_spinner", _option_short, OPTIONS_FIELD(vehicle_respawn_time), 0, 7,
		{ 0, 30, 60, 90, 120, 180, 300 } },
	/* the game modes layer's (docs/modes.md): Slayer's MODE (NONE, SWAT) and
	the player options' HARDCORE (OFF, ON), bytes 0 and 1 of the further
	options */
	{ "mode_spinner", _option_mode_byte, 0, 0, 2, { 0, 1 } },
	{ "hardcore_spinner", _option_mode_byte, 1, 0, 2, { 0, 1 } },
};

/* (an instance's name is its definition's cut to 31 characters:
"item_options_infinite_grenades_") */
#define WIDGET_NAME_LENGTH 31

static struct gametype_option const *gametype_option_named(char const *spinner)
{
	short index;

	for (index = 0; index < NUMBEROF(gametype_options); index++)
	{
		if (!strncmp(gametype_options[index].spinner, spinner, WIDGET_NAME_LENGTH))
			return &gametype_options[index];
	}
	return NULL;
}

static long gametype_option_value(struct gametype_option const *option, struct game_variant *variant,
	struct game_variant_options *options, byte const *modes)
{
	byte *v = (byte *)variant;
	byte *o = (byte *)options;

	switch (option->kind)
	{
	case _option_long: return *(long *)(v + option->offset);
	case _option_byte: return v[option->offset] != 0;
	case _option_flag: return (variant->universal_variant.flags & option->argument) != 0;
	case _option_health: return (long)(variant->universal_variant.health * 10.0f + 0.5f);
	case _option_short: return *(short *)(o + option->offset);
	case _option_option_byte: return o[option->offset];
	case _option_radar: return options->radar_players;
	case _option_mode_byte: return modes ? modes[option->offset] : 0;
	}
	return 0;
}

static void gametype_option_value_set(struct gametype_option const *option, long value, struct game_variant *variant,
	struct game_variant_options *options, byte *modes)
{
	byte *v = (byte *)variant;
	byte *o = (byte *)options;

	switch (option->kind)
	{
	case _option_mode_byte:
		if (modes)
			modes[option->offset] = (byte)value;
		break;
	case _option_long: *(long *)(v + option->offset) = value; break;
	case _option_byte: v[option->offset] = (byte)value; break;
	case _option_flag:
		if (value)
			variant->universal_variant.flags |= option->argument;
		else
			variant->universal_variant.flags &= ~option->argument;
		break;
	case _option_health: variant->universal_variant.health = (real)value / 10.0f; break;
	case _option_short: *(short *)(o + option->offset) = (short)value; break;
	case _option_option_byte: o[option->offset] = (byte)value; break;
	case _option_radar:
		/* (and the Xbox's flag: other players on the tracker or not) */
		options->radar_players = (byte)value;
		if (value == _radar_players_none)
			variant->universal_variant.flags &= ~FLAG(_game_variant_draw_object_in_motion_sensor_bit);
		else
			variant->universal_variant.flags |= FLAG(_game_variant_draw_object_in_motion_sensor_bit);
		break;
	}
}

/* the value's place in the option's list: its own, else the nearest */
static short gametype_option_index(struct gametype_option const *option, long value)
{
	short index, best = 0;
	long best_distance = 0x7FFFFFFF;

	for (index = 0; index < option->count; index++)
	{
		long distance = option->values[index] > value ? option->values[index] - value : value - option->values[index];

		if (distance < best_distance)
		{
			best_distance = distance;
			best = index;
		}
	}
	return best;
}

/* each of the screen's option rows' spinner, with the option */
static void gametype_options_each(struct widget_instance *list, boolean save)
{
	struct game_variant *variant = edit_variant();
	struct game_variant_options *options = edit_options();
	byte *modes = edit_modes();
	struct widget_instance *row;

	if (!variant || !options)
		return;
	for (row = list->child; row; row = row->next)
	{
		struct widget_instance *spinner;

		for (spinner = row->child; spinner; spinner = spinner->next)
		{
			/* (a spinner: its label's name, cut to 31 characters, can be
			the same as its own) */
			struct gametype_option const *option = spinner->type == 2 ? gametype_option_named(spinner->name) : NULL;

			if (!option)
				continue;
			if (save)
			{
				short index = (short)PIN(spinner->parameters.list.selected_index, 0, option->count - 1);

				gametype_option_value_set(option, option->values[index], variant, options, modes);
			}
			else
				spinner->parameters.list.selected_index =
					gametype_option_index(option, gametype_option_value(option, variant, options, modes));
		}
	}
}

/* the options' list of a button of its bar (OK's): the one above it whose
rows are its options */
static struct widget_instance *gametype_options_list(struct widget_instance *widget)
{
	struct widget_instance *list;

	for (list = widget; list; list = list->parent)
	{
		struct widget_instance *child;

		for (child = list->child; child; child = child->next)
		{
			if (!strncmp(child->name, "op_", 3))
				return list;
		}
	}
	return NULL;
}

/* ---- the vehicle options: a side's (red's, blue's) set and counts, on
the spinners while its side is shown */

static char const *const vehicle_spinners[NUMBER_OF_VARIANT_VEHICLES] =
{
	"warthog_spinner", "ghost_spinner", "scorpion_spinner", "rwarthog_spinner", "banshee_spinner", "cgturret_spinner"
};
/* (the presets' spinner: the vehicle sets 0 to 7, then PC and CUSTOM) */
#define VEHICLE_PRESET_PC 8
#define VEHICLE_PRESET_CUSTOM 9

static struct widget_instance *vehicle_spinner(struct widget_instance *list, char const *name)
{
	struct widget_instance *row;

	for (row = list->child; row; row = row->next)
	{
		struct widget_instance *spinner = named(row, name, 0);

		if (spinner)
			return spinner;
	}
	return NULL;
}

static void vehicles_show(struct widget_instance *list)
{
	struct game_variant_options *options = edit_options();
	struct widget_instance *spinner;
	short side = gametype_edit.vehicle_side, index;

	if (!options)
		return;
	if ((spinner = vehicle_spinner(list, "team_spinner")) != NULL)
		spinner->parameters.list.selected_index = side;
	if ((spinner = vehicle_spinner(list, "vehicle_presets_spinner")) != NULL)
		spinner->parameters.list.selected_index = options->vehicle_set[side] == VARIANT_VEHICLE_SET_CUSTOM ?
			VEHICLE_PRESET_CUSTOM : options->vehicle_set[side] == VARIANT_VEHICLE_SET_PC ?
			VEHICLE_PRESET_PC : (short)MIN(options->vehicle_set[side], VEHICLE_PRESET_PC - 1);
	for (index = 0; index < NUMBER_OF_VARIANT_VEHICLES; index++)
	{
		if ((spinner = vehicle_spinner(list, vehicle_spinners[index])) != NULL)
			spinner->parameters.list.selected_index =
				(short)MIN(options->vehicle_counts[side][index], MAXIMUM_VARIANT_VEHICLE_COUNT);
	}
}

/* the side shown's spinners kept (and the Xbox's vehicle set: red's, if it
is one of the Xbox's) */
static void vehicles_keep(struct widget_instance *list)
{
	struct game_variant *variant = edit_variant();
	struct game_variant_options *options = edit_options();
	struct widget_instance *spinner;
	short side = gametype_edit.vehicle_side, index;

	if (!options || !variant)
		return;
	if ((spinner = vehicle_spinner(list, "vehicle_presets_spinner")) != NULL)
		options->vehicle_set[side] = spinner->parameters.list.selected_index >= VEHICLE_PRESET_CUSTOM ?
			VARIANT_VEHICLE_SET_CUSTOM : spinner->parameters.list.selected_index == VEHICLE_PRESET_PC ?
			VARIANT_VEHICLE_SET_PC : (byte)spinner->parameters.list.selected_index;
	for (index = 0; index < NUMBER_OF_VARIANT_VEHICLES; index++)
	{
		if ((spinner = vehicle_spinner(list, vehicle_spinners[index])) != NULL)
			options->vehicle_counts[side][index] =
				(byte)PIN(spinner->parameters.list.selected_index, 0, MAXIMUM_VARIANT_VEHICLE_COUNT);
	}
	variant->universal_variant.vehicle_set = options->vehicle_set[0] <= 4 ? options->vehicle_set[0] : 0;
}

/* "mp prof vehicles update": the side changed (the one left kept, the other
shown); a count changed makes the side's set CUSTOM */
static void vehicles_update(struct widget_instance *list)
{
	struct game_variant_options *options = edit_options();
	struct widget_instance *team = vehicle_spinner(list, "team_spinner");
	struct widget_instance *preset = vehicle_spinner(list, "vehicle_presets_spinner");
	short index;

	if (!options)
		return;
	if (team && team->parameters.list.selected_index != gametype_edit.vehicle_side)
	{
		vehicles_keep(list);
		gametype_edit.vehicle_side = (short)PIN(team->parameters.list.selected_index, 0, 1);
		vehicles_show(list);
		return;
	}
	for (index = 0; preset && index < NUMBER_OF_VARIANT_VEHICLES; index++)
	{
		struct widget_instance *spinner = vehicle_spinner(list, vehicle_spinners[index]);

		if (spinner && spinner->parameters.list.selected_index !=
			options->vehicle_counts[gametype_edit.vehicle_side][index])
		{
			options->vehicle_counts[gametype_edit.vehicle_side][index] = (byte)spinner->parameters.list.selected_index;
			preset->parameters.list.selected_index = VEHICLE_PRESET_CUSTOM;
		}
	}
}

/* "mp profile init X" (the list's creation): its spinners from the gametype */
static boolean gametype_options_init(struct widget_instance *list)
{
	if (!edit_variant())
		return campaign_fail();
	gametype_options_each(list, FALSE);
	if (named(list, "op_team", 0))
		vehicles_show(list);
	return TRUE;
}

/* "mp profile set X" (OK): the gametype from its spinners */
static boolean gametype_options_save(struct widget_instance *widget)
{
	struct widget_instance *list = gametype_options_list(widget);

	if (!list || !edit_variant())
		return campaign_fail();
	if (named(list, "op_team", 0))
		vehicles_keep(list);
	gametype_options_each(list, TRUE);
	return TRUE;
}

/* ---- Server Setup's options: a copy of the game's gametype (the one chosen
before), edited by the editor's screens, the game's on START GAME */

static void gametype_setup_begin(void)
{
	if (gametype_edit.setup)
		return;
	if (!player_ui_game_variant_specified(&gametype_edit.setup_variant))
		return;
	gametype_edit.setup_options = *player_ui_get_game_variant_options();
	csmemcpy(gametype_edit.setup_modes, player_ui_get_game_mode_options(), sizeof(gametype_edit.setup_modes));
	gametype_edit.setup = TRUE;
	gametype_edit.vehicle_side = 0;
}

static void gametype_setup_end(void)
{
	gametype_edit.setup = FALSE;
}

static boolean gametype_setup_apply(void)
{
	boolean applied = !gametype_edit.setup ||
		ui_widget_port_game_variant_set(&gametype_edit.setup_variant, &gametype_edit.setup_options,
			gametype_edit.setup_modes);

	gametype_edit.setup = FALSE;
	return applied;
}

/* the game type row's: the gametype's name and type */
static void gametype_setup_type(wchar_t *text)
{
	wchar_t name[NUMBEROF(gametype_edit.setup_variant.human_readable_game_description) + 1];

	text[0] = 0;
	if (!gametype_edit.setup)
		return;
	ustrncpy(name, gametype_edit.setup_variant.human_readable_game_description, NUMBEROF(name) - 1);
	name[NUMBEROF(name) - 1] = 0;
	usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s (%s%s)", name,
		ENGINE_NAME(gametype_edit.setup_variant.game_engine_index),
		gametype_edit.setup_variant.universal_variant.teams ? L", TEAMS" : L"");
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* "port setup edit" (a Server Setup option's row): its screen edits the copy */
static boolean gametype_setup_edit(void)
{
	gametype_setup_begin();
	return gametype_edit.setup || campaign_fail();
}

/* ---- Edit Gametypes' list */

static void gametype_edit_read(void)
{
	short last;

	gametype_edit.count = ui_widget_port_gametypes(gametype_edit.gametypes, MAXIMUM_GAMETYPES, &last);
	gametype_edit.chosen = (short)MIN(gametype_edit.chosen, MAX(0, gametype_edit.count - 1));
	gametype_edit.stale = FALSE;
}

/* "mp profiles list initialize" (Edit Gametypes'): on the gametype used last */
static boolean gametype_edit_list_initialize(struct widget_instance *list)
{
	short last;

	gametype_edit.setup = FALSE;
	gametype_edit.count = ui_widget_port_gametypes(gametype_edit.gametypes, MAXIMUM_GAMETYPES, &last);
	gametype_edit.chosen = last;
	gametype_edit.first = (short)MAX(0, MIN(last - GAMETYPE_EDIT_ROWS / 2, gametype_edit.count - GAMETYPE_EDIT_ROWS));
	gametype_edit.stale = FALSE;
	focus_row(list, (short)(gametype_edit.chosen - gametype_edit.first));
	return TRUE;
}

static void gametype_edit_row_text(short row, wchar_t *text)
{
	gametype_display_name(gametype_edit.gametypes[gametype_edit.first + row], text);
}

/* "gt edit list update": the rows (scrolled), the gametype chosen's
picture, name and rules */
static void gametype_edit_list_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *widget;
	short focused;

	if (gametype_edit.stale)
		gametype_edit_read();
	focused = list_scroll(list, &gametype_edit.first, gametype_edit.count, GAMETYPE_EDIT_ROWS);
	if (focused != NONE)
		gametype_edit.chosen = (short)MAX(0, MIN(focused, gametype_edit.count - 1));
	rows_update(list, (short)MIN(gametype_edit.count, GAMETYPE_EDIT_ROWS), gametype_edit_row_text);
	visible_set(named(description, "gametype_right_item", 0), gametype_edit.count > 0);
	if (gametype_edit.chosen < gametype_edit.count)
	{
		long profile_index = gametype_edit.gametypes[gametype_edit.chosen];
		struct game_variant variant;
		wchar_t text[ROW_TEXT_LENGTH * 2];

		visible_set(named(description, "locked_gametype_icon", 0),
			((unsigned long)profile_index & PLAYLIST_READ_ONLY_BIT) != 0);
		gametype_display_name(profile_index, text);
		text_set(named(description, "gametype_right_name", 0), text);
		if (playlist_profile_get(profile_index, &variant))
		{
			long engine = PIN(variant.game_engine_index, 0, (long)NUMBEROF(engine_names) - 1);

			/* (the pictures are the Xbox's game types': Bomb's is Oddball's
			skull, the bomb being the map's oddball) */
			if ((widget = named(description, "gametype_right_pic", 0)) != NULL)
				widget->animation.current_frame_index = (short)(engine == game_engine_bomb ? game_engine_oddball :
					engine <= 5 ? engine : 0);
			usnprintf(text, NUMBEROF(text) - 1, L"%s\r\n%s\r\nScore to win: %ld", engine_names[engine],
				variant.universal_variant.teams ? L"Teams" : L"Free for all", variant.universal_variant.score_to_win);
			text[NUMBEROF(text) - 1] = 0;
			text_set(named(description, "gametype_right_data", 0), text);
		}
	}
	profile_name_show(description);
}

/* "mp profile begin editing" (the list's custom activation: OK, a row's A) */
static boolean gametype_edit_begin(void)
{
	if (gametype_edit.chosen >= gametype_edit.count)
		return campaign_fail();
	gametype_edit.setup = FALSE;
	gametype_edit.vehicle_side = 0;
	return ui_widget_port_gametype_edit_begin(gametype_edit.gametypes[gametype_edit.chosen]);
}

/* "request del playlist profile" (X, DELETE): not a built-in one */
static boolean gametype_delete_request(void)
{
	long profile_index = gametype_edit.chosen < gametype_edit.count ? gametype_edit.gametypes[gametype_edit.chosen] :
		NONE;

	if (profile_index == NONE || ((unsigned long)profile_index & PLAYLIST_READ_ONLY_BIT))
		return campaign_fail();
	gametype_edit.deleting = profile_index;
	return TRUE;
}

/* "final del playlist profile" */
static boolean gametype_delete_final(void)
{
	boolean deleted = gametype_edit.deleting != NONE && ui_widget_port_gametype_delete(gametype_edit.deleting);

	gametype_edit.deleting = NONE;
	gametype_edit.stale = TRUE;
	return deleted;
}

/* ---- the gametype's screen and the gametype type's */

/* "get edit game settings name": the gametype's name */
static void gametype_edit_name(struct widget_instance *text_box)
{
	struct game_variant *variant = edit_variant();
	wchar_t name[NUMBEROF(variant->human_readable_game_description) + 1];

	if (!variant)
		return;
	ustrncpy(name, variant->human_readable_game_description, NUMBEROF(name) - 1);
	name[NUMBEROF(name) - 1] = 0;
	text_set(text_box, name);
}

/* "game settings lists text update": the help of the option with the
focus, for its value (the description's strings are each option's values'
helps in turn), as the Xbox's, which stops the game on the buttons' row */
static void gametype_option_help(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct widget_instance *row;
	short index = 0;

	/* (Item Options: the weapon set's row for a category loadout, the two
	weapons' for a custom one) */
	if (named(list, "loadout_spinner", 0))
	{
		boolean custom = named(list, "loadout_spinner", 0)->parameters.list.selected_index == _loadout_custom;

		visible_set(named(list, "op_weapon_set", 0), !custom);
		visible_set(named(list, "op_primary_weapon", 0), custom);
		visible_set(named(list, "op_secondary_weapon", 0), custom);
	}
	/* (the server browser's filters, hidden: their helps are fewer than
	their values) */
	if (!description || !list->focused_child || !strncmp(list->name, "filters", 7))
		return;
	for (row = list->child; row; row = row->next)
	{
		struct widget_instance *spinner;

		for (spinner = row->child; spinner && spinner->type != 2 /* spinner */; spinner = spinner->next)
			;
		if (row == list->focused_child)
		{
			if (spinner)
				description->parameters.text_box.string_list_index = (short)(index + spinner->parameters.list.selected_index);
			return;
		}
		if (spinner)
			index += spinner->parameters.list.number_of_items;
	}
}

static char const *const engine_items[] =
{
	/* (the type list's rows, in order: game_engine_ctf and so on) */
	"gametype_select_ctf_item", "gametype_select_koth_item", "gametype_select_slayer_item",
	"gametype_select_oddball_item", "gametype_select_race_item"
};
static long const engine_of_item[] = { 1, 4, 2, 3, 5 };

/* "mp profile init game engine": the gametype's type focused */
static boolean gametype_engine_init(struct widget_instance *list)
{
	struct game_variant *variant = edit_variant();
	short index;

	if (!variant)
		return campaign_fail();
	for (index = 0; index < NUMBEROF(engine_items); index++)
	{
		if (engine_of_item[index] == variant->game_engine_index)
			focus_row(list, index);
	}
	return TRUE;
}

/* "mp profile set game engine" (a type's A): another type clears the type's
own rules (as the Xbox's) */
static boolean gametype_engine_set(struct widget_instance *item)
{
	struct game_variant *variant = edit_variant();
	short index;

	if (!variant)
		return campaign_fail();
	for (index = 0; index < NUMBEROF(engine_items); index++)
	{
		if (!strcmp(item->name, engine_items[index]))
		{
			if (variant->game_engine_index != engine_of_item[index])
				csmemset(&variant->game_engine_variant, 0, sizeof(variant->game_engine_variant));
			variant->game_engine_index = engine_of_item[index];
			return TRUE;
		}
	}
	return campaign_fail();
}

/* "mp edit profile set rule text": the gametype's type (its string in
ui\multiplayer_game_text, as the Xbox's: capture the flag 3, slayer 4,
oddball 5, king of the hill 6, race 7, unknown 8) */
static void gametype_engine_name(struct widget_instance *text_box)
{
	static short const strings[] = { 8, 3, 4, 5, 6, 7, 8 };
	struct game_variant *variant = edit_variant();

	if (variant)
	{
		text_box->parameters.text_box.string_list_index =
			strings[PIN(variant->game_engine_index, 0, (long)NUMBEROF(strings) - 1)];
	}
}

/* ---------- the Chupathingy menus' GAME SETUP and game type editor
(port/assets/menus/chupathingy/host_setup.xml)

GAME SETUP comes between the Xbox's Select Gametype and its lobby when this
machine hosts (menu_tags.c points the gametype's choice here): the game's
name, its most players, its listing and password (Server Setup's, shared
with it), the internet play port, the game type (left and right choose
another, Y or A edits it), and the host's rules of config.toml
(network.team_change and its margin, network.chat_filter,
network.block_mouse_aim_assist, network.allow_player_names,
network.allow_follow_camera, network.air_turn_aim, network.opence_welcome), written as START GAME (A)
opens the lobby.
The host's rules are a nested list, as the settings screens' are: HOST
RULES opens it, and B goes back out of it. B leaves them as they were.

The editor shows every setting of the game type, as the dedicated server's
game type files have them (port/linux/host/server_config.c's table), a page at
a time (GENERAL, PLAYERS, WEAPONS, VEHICLES, INDICATORS: each page its own
screen, which the bumpers replace with the next). A saves it: as a file of
the save folder's gametypes/ and as a saved gametype of its name
(gametype_files.c), so that every gametype list has it and a dedicated
server can play the file, and makes it the game's. A setting given its
base's value is left out of the file, so a game type nobody changed is its
base's. B leaves it as it was.

The rows are the lists' own (row_0 and on): each frame ("port host
update") fills them with the rows the screen shows, and their events
("port host row ...") change the row in their place. What a row shows and
does is worked out from the rows alone, not the widgets (host_view_build,
host_change, host_page_defaults), so that another drawing of the screens
can use it. */

/* the screens and the lobby START GAME opens (the Xbox's, as the
gametype's choice did) */
#define HOST_EDIT_SCREEN "pc\\chupathingy\\host\\edit_general"
#define HOST_LOBBY_SCREEN "ui\\shell\\main_menu\\multiplayer_type_select\\connected\\pregame\\connected_pregame_screen"
#define HOST_SETUP_SCREEN "pc\\chupathingy\\host\\setup_screen"
#define HOST_SETUP_ROWS 8
#define HOST_EDIT_ROWS 10
/* a message (a game type not saved) shows this long in place of the help */
#define HOST_MESSAGE_DURATION 4000
/* the internet play ports offered (0: the game picks one), and the one set */
static long const host_ports[] = { 0, 2302, 2303, 2304, 2305, 2306, 2307, 2308, 2309, 2310 };
/* (network.team_change's words: off first, the default, as on the Xbox) */
static char const *const host_team_changes[] = { "off", "balanced", "allow" };

enum
{
	_host_row_name,
	_host_row_maximum_players,
	_host_row_public,
	_host_row_password,
	_host_row_port,
	_host_row_game_type,
	_host_row_team_change,
	_host_row_team_change_margin,
	_host_row_chat_filter,
	_host_row_aim_assist,
	_host_row_player_names,
	_host_row_follow_camera,
	_host_row_air_turn_aim,
	_host_row_opence_welcome,
	/* (the row that opens the host's rules, those above) */
	_host_row_rules,
	_host_row_start,
	NUMBER_OF_HOST_ROWS
};

static wchar_t const *const host_row_labels[NUMBER_OF_HOST_ROWS] =
{
	L"GAME NAME:", L"MAX PLAYERS:", L"PUBLIC LOBBY:", L"PASSWORD:", L"PORT:", L"GAME TYPE:", L"TEAM SWITCHING:",
	L"TEAM SWITCH MARGIN:", L"CHAT FILTER:", L"MOUSE AIM ASSIST:", L"PLAYER NAMES:",
	L"FOLLOW CAMERA:", L"180 GLITCH:", L"LEGACY WELCOME:", L"HOST RULES", L"START GAME",
};

/* the editor's pages, by their screens' names */
enum
{
	_host_page_general,
	_host_page_players,
	_host_page_weapons,
	_host_page_vehicles,
	_host_page_indicators,
	NUMBER_OF_HOST_PAGES,
	/* (GAME SETUP's) */
	_host_page_setup = NUMBER_OF_HOST_PAGES
};

static char const *const host_page_screens[NUMBER_OF_HOST_PAGES] =
{
	"edit_general", "edit_players", "edit_weapons", "edit_vehicles", "edit_indicators",
};

static struct
{
	/* the game the choices are for (a new one starts again from config.toml) */
	void *server;
	short team_change;
	short team_change_margin;
	boolean chat_filter;
	boolean block_aim_assist;
	boolean player_names;
	boolean follow_camera;
	boolean air_turn_aim;
	boolean opence_welcome;
	long port;
	/* the rows shown, in their places */
	short rows[64];
	short row_count;
	short first;
	short focused;
	/* a message in place of the help, and when it was given */
	wchar_t message[128];
	unsigned long message_time;
	/* whether GAME SETUP shows the host's rules (HOST RULES' nested list) */
	boolean rules_open;
#ifdef HALO_GAME_BROWSER
	/* the game type being edited, and its base's values */
	boolean editing;
	struct server_gametype gametype;
	int base_cached;
	struct game_variant base_variant;
	struct game_variant_options base_options;
#endif
} host_setup = { NULL, 0, 1, TRUE, FALSE, FALSE, FALSE, FALSE, FALSE, 0, { 0 }, 0, 0, 0, { 0 }, 0 };

long config_integer(char const *name);

static short host_page(struct widget_instance *list)
{
	short page;

	for (page = 0; list && list->parent && page < NUMBER_OF_HOST_PAGES; page++)
	{
		if (!strcmp(list->parent->name, host_page_screens[page]))
			return page;
	}
	return _host_page_setup;
}

static void host_message(wchar_t const *text)
{
	ustrncpy(host_setup.message, text, NUMBEROF(host_setup.message) - 1);
	host_setup.message[NUMBEROF(host_setup.message) - 1] = 0;
	host_setup.message_time = system_milliseconds();
	ui_play_audio_feedback_sound(SOUND_ERROR);
}

/* a value's text in a spinner of ours (its arrows drawn: it has no strings
of its own) */
static void host_value_set(struct widget_instance *spinner, wchar_t const *text)
{
	if (!spinner)
		return;
	if (!spinner->parameters.list.item_text)
	{
		spinner->parameters.list.item_text = ui_widget_realloc(NULL, ROW_TEXT_LENGTH * sizeof(wchar_t), __FILE__,
			__LINE__);
	}
	if (spinner->parameters.list.item_text)
	{
		ustrncpy(spinner->parameters.list.item_text, text, ROW_TEXT_LENGTH - 1);
		spinner->parameters.list.item_text[ROW_TEXT_LENGTH - 1] = 0;
	}
}

/* co-op's difficulties, in the game's order */
static wchar_t const *const host_difficulty_names[NUMBER_OF_GAME_DIFFICULTY_LEVELS] =
{
	L"EASY", L"NORMAL", L"HEROIC", L"LEGENDARY",
};

/* co-op's rules as config.toml has them (network.coop_friendly_fire,
network.coop_player_collisions, network.coop_ally_friendly_fire), which
Server Setup starts with too; its extra enemies the host reads as the game
begins (coop_enemies.c) */
static void host_cooperative_rules(void)
{
	static char const *const friendly_fire_names[] = { "off", "on", "shields_only", "explosives_only" };
	char text[32];
	short index, friendly_fire = _friendly_fire_on;

	if (config_text("network.coop_friendly_fire", text, sizeof(text)))
	{
		for (index = 0; index < NUMBEROF(friendly_fire_names); index++)
		{
			if (!strcmp(text, friendly_fire_names[index]))
				friendly_fire = cooperative_friendly_fire_modes[index];
		}
	}
	network_game_server_port_set_cooperative_friendly_fire(friendly_fire);
	network_game_server_port_set_cooperative_player_collisions(config_boolean("network.coop_player_collisions") != 0);
	network_game_server_port_set_cooperative_ally_damage(config_boolean("network.coop_ally_friendly_fire") != 0);
}

#ifdef HALO_GAME_BROWSER
/* whether the Xbox's Select Map (the Chupathingy menus') lists the
campaign's levels after the maps: when this machine hosts over the network
(System Link, Online Games), which network co-op needs, as the Gearbox
menus' map list has them (map_list_update) */
boolean pc_menus_host_cooperative_shown(void)
{
	return pc_menus_chupathingy() && global_network_game_server_get() != NULL && !network_game_is_splitscreen_local();
}

/* a campaign level chosen there: the network co-op game set up at the
difficulty last played (GAME SETUP changes it), then GAME SETUP in the
gametypes' place. FALSE stays on Select Map. */
boolean pc_menus_host_cooperative_choose(struct widget_instance *widget, char const *map_name,
	boolean *widget_deleted)
{
	short difficulty = (short)PIN(main_get_difficulty(), 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1);

	/* (no co-op while a machine that does not play it, the original Xbox,
	is in the game: Delta's platform policy) */
	if (!delta_peer_host_coop())
	{
		platform_log("Delta Peer: co-op is not offered while a machine that does not play it is in the game");
		return campaign_fail();
	}
	if (!ui_widget_port_cooperative_level_choose(map_name, difficulty))
		return campaign_fail();
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return ui_widget_port_open(widget, HOST_SETUP_SCREEN, widget_deleted);
}
#endif

/* ---- GAME SETUP's rows */

/* the choices of config.toml (each new game: the settings' own) */
static void host_setup_read(void)
{
	char text[32];
	short index;

	host_setup.team_change = 0;
	if (config_text("network.team_change", text, sizeof(text)))
	{
		for (index = 0; index < NUMBEROF(host_team_changes); index++)
		{
			if (!strcmp(text, host_team_changes[index]))
				host_setup.team_change = index;
		}
	}
	host_setup.team_change_margin = (short)PIN(config_integer("network.team_change_margin"), 0, 16);
	host_setup.chat_filter = config_boolean("network.chat_filter") != 0;
	host_setup.block_aim_assist = config_boolean("network.block_mouse_aim_assist") != 0;
	host_setup.player_names = config_boolean("network.allow_player_names") != 0;
	host_setup.follow_camera = config_boolean("network.allow_follow_camera") != 0;
	host_setup.air_turn_aim = config_boolean("network.air_turn_aim") != 0;
	host_setup.opence_welcome = config_boolean("network.opence_welcome") != 0;
	host_setup.port = PIN(config_integer("network.tunnel_port"), 0, 65535);
}

/* whether the game is listed (an internet game's choice) */
static boolean host_listing_shown(void)
{
	return config_boolean("network.online") && config_boolean("network.public_lobby");
}

/* whether a row is one of the host's rules (HOST RULES' nested list) */
static boolean host_rules_row(short row)
{
	return row >= _host_row_team_change && row <= _host_row_opence_welcome;
}

static void host_setup_rows(void)
{
	short row;

	host_setup.row_count = 0;
	for (row = 0; row < NUMBER_OF_HOST_ROWS; row++)
	{
		if (host_rules_row(row) != host_setup.rules_open ||
			(row == _host_row_public && !host_listing_shown()) ||
			(row == _host_row_password && (!host_listing_shown() || multiplayer.game_private)) ||
			(row == _host_row_team_change_margin && host_setup.team_change != 1))
		{
			continue;
		}
		host_setup.rows[host_setup.row_count++] = row;
	}
}

/* the game's gametype: its name and type */
static void host_game_type_text(wchar_t *text)
{
	struct game_variant variant;
	wchar_t name[NUMBEROF(variant.human_readable_game_description) + 1];

	if (!player_ui_game_variant_specified(&variant))
	{
		ustrncpy(text, L"NONE", ROW_TEXT_LENGTH - 1);
		return;
	}
	ustrncpy(name, variant.human_readable_game_description, NUMBEROF(name) - 1);
	name[NUMBEROF(name) - 1] = 0;
	usnprintf(text, ROW_TEXT_LENGTH - 1, L"%s", name);
	text[ROW_TEXT_LENGTH - 1] = 0;
}

/* a row's value (and whether left and right change it) */
static boolean host_setup_value(short row, wchar_t *text)
{
	char ascii[TEXT_FIELD_LENGTH];
	short index;

	text[0] = 0;
	switch (row)
	{
	case _host_row_maximum_players:
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%d",
			maximum_players[PIN(*server_settings_maximum_players_index(), 0, NUMBEROF(maximum_players) - 1)]);
		return TRUE;
	case _host_row_public:
		ustrncpy(text, multiplayer.game_private ? L"OFF" : L"ON", ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_password:
		for (index = 0; multiplayer.game_password[index] && index < ROW_TEXT_LENGTH - 1; index++)
			text[index] = L'*';
		text[index] = 0;
		if (!index)
			ustrncpy(text, L"NONE", ROW_TEXT_LENGTH - 1);
		return FALSE;
	case _host_row_port:
		if (host_setup.port)
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"%ld", host_setup.port);
		else
			ustrncpy(text, L"RANDOM", ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_game_type:
		/* (co-op's: its difficulty) */
		if (hosting_cooperative())
		{
			ustrncpy(text, host_difficulty_names[PIN(main_get_difficulty(), 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1)],
				ROW_TEXT_LENGTH - 1);
			return TRUE;
		}
		host_game_type_text(text);
		return TRUE;
	case _host_row_team_change:
		ustrncpy(text, host_setup.team_change == 1 ? L"BALANCED" : host_setup.team_change == 2 ? L"ALLOW" : L"OFF",
			ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_team_change_margin:
		usnprintf(text, ROW_TEXT_LENGTH - 1, L"%d", host_setup.team_change_margin);
		return TRUE;
	case _host_row_chat_filter:
		ustrncpy(text, host_setup.chat_filter ? L"ON" : L"OFF", ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_aim_assist:
		ustrncpy(text, host_setup.block_aim_assist ? L"BLOCKED" : L"ALLOWED", ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_player_names:
		ustrncpy(text, host_setup.player_names ? L"ALLOWED" : L"OFF", ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_follow_camera:
		ustrncpy(text, host_setup.follow_camera ? L"ALLOWED" : L"OFF", ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_air_turn_aim:
		ustrncpy(text, host_setup.air_turn_aim ? L"FIXED" : L"XBOX", ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_opence_welcome:
		ustrncpy(text, host_setup.opence_welcome ? L"ON" : L"OFF", ROW_TEXT_LENGTH - 1);
		return TRUE;
	case _host_row_name:
		wide_to_text(multiplayer.game_name, ascii, sizeof(ascii));
		for (index = 0; ascii[index] && index < ROW_TEXT_LENGTH - 1; index++)
			text[index] = (wchar_t)(unsigned char)ascii[index];
		text[index] = 0;
		return FALSE;
	}
	return FALSE;
}

/* the host's reachability (p2p_hosting_status) after a row's help, on a
line of its own, for an internet game: wide text in buffer */
static wchar_t const *host_help_with_status(wchar_t const *help, wchar_t *buffer, size_t count)
{
	char status[192];

	if (multiplayer.mode == _multiplayer_mode_host_lan || !p2p_hosting_status(status, sizeof(status)))
		return help;
	ustrncpy(buffer, help, count - 1);
	buffer[count - 1] = 0;
	append_hosting_status(buffer, count, L"\r\n", status);
	return buffer;
}

static wchar_t const *host_setup_help(short row)
{
	static wchar_t with_status[ROW_TEXT_LENGTH * 3];

	switch (row)
	{
	case _host_row_name:
		return L"The game's name in the game list.";
	case _host_row_maximum_players:
		return L"The most players allowed in the game.";
	case _host_row_public:
		return multiplayer.game_private ? L"Only players with your invite link can join." :
			L"Anyone can join from Online Games.";
	case _host_row_password:
		return L"Required to join from the game list.";
	case _host_row_port:
		return host_help_with_status(L"The UDP port for hosting. Forward it if friends can't join.",
			with_status, NUMBEROF(with_status));
	case _host_row_game_type:
		if (hosting_cooperative())
			return L"The campaign's difficulty for everyone.";
		return L"Choose the game type. %a-button edits it.";
	case _host_row_team_change:
		return host_setup.team_change == 1 ? L"Players can change teams within the margin." :
			host_setup.team_change == 2 ? L"Players can change teams at any time." :
			L"Players keep the team they joined, as on the Xbox.";
	case _host_row_team_change_margin:
		return L"How uneven the teams can get.";
	case _host_row_chat_filter:
		return L"Block chat lines with blocked words.";
	case _host_row_aim_assist:
		return host_setup.block_aim_assist ? L"Aim assist is off for mouse players." :
			L"Each player's own aim assist setting decides.";
	case _host_row_player_names:
		return host_setup.player_names ? L"Players can show names above heads." :
			L"Names show only on the player aimed at, as on the Xbox.";
	case _host_row_follow_camera:
		return host_setup.follow_camera ? L"Players can watch a teammate while they respawn." :
			L"Only the death camera while you wait, as on the Xbox.";
	case _host_row_air_turn_aim:
		return host_setup.air_turn_aim ? L"Shots after a mid-air turn go where players aim." :
			L"Mid-air turn shots leave at an angle, as on the Xbox.";
	case _host_row_opence_welcome:
		return host_setup.opence_welcome ? L"Legacy players get one line about Chupathingy." :
			L"Legacy players get no line from you.";
	case _host_row_rules:
		return L"Team switching, chat filter, aim assist and more.";
	case _host_row_start:
		return host_help_with_status(L"Open the lobby.", with_status, NUMBEROF(with_status));
	}
	return L"";
}

static short host_step(short value, short count, short direction)
{
	return (short)((value + direction + count) % count);
}

/* left and right on GAME SETUP's row: TRUE if it changed */
static boolean host_setup_change(short row, short direction)
{
	short index;

	switch (row)
	{
	case _host_row_maximum_players:
	{
		short *index_chosen = server_settings_maximum_players_index();

		*index_chosen = (short)PIN(*index_chosen + direction, 0, maximum_players_choices() - 1);
		return TRUE;
	}
	case _host_row_public:
		multiplayer.game_private = !multiplayer.game_private;
		p2p_set_hosting_public(!multiplayer.game_private);
		return TRUE;
	case _host_row_port:
		for (index = 0; index < NUMBEROF(host_ports) - 1 && host_ports[index] < host_setup.port; index++)
			;
		if (host_ports[index] != host_setup.port && direction > 0)
			index--;
		host_setup.port = host_ports[host_step(index, NUMBEROF(host_ports), direction)];
		return TRUE;
	case _host_row_game_type:
	{
		long gametypes[MAXIMUM_GAMETYPES];
		short last;
		short count;

		/* (co-op's difficulty, the server's too) */
		if (hosting_cooperative())
		{
			short difficulty = host_step((short)PIN(main_get_difficulty(), 0, NUMBER_OF_GAME_DIFFICULTY_LEVELS - 1),
				NUMBER_OF_GAME_DIFFICULTY_LEVELS, direction);

			main_set_difficulty(difficulty);
			network_game_server_port_set_cooperative(global_network_game_server_get(), difficulty);
			return TRUE;
		}
		count = ui_widget_port_gametypes(gametypes, MAXIMUM_GAMETYPES, &last);

		return count > 0 && ui_widget_port_gametype_choose(gametypes[host_step(last, count, direction)]);
	}
	case _host_row_team_change:
		host_setup.team_change = host_step(host_setup.team_change, NUMBEROF(host_team_changes), direction);
		return TRUE;
	case _host_row_team_change_margin:
		host_setup.team_change_margin = (short)PIN(host_setup.team_change_margin + direction, 0, 16);
		return TRUE;
	case _host_row_chat_filter:
		host_setup.chat_filter = !host_setup.chat_filter;
		return TRUE;
	case _host_row_aim_assist:
		host_setup.block_aim_assist = !host_setup.block_aim_assist;
		return TRUE;
	case _host_row_player_names:
		host_setup.player_names = !host_setup.player_names;
		return TRUE;
	case _host_row_follow_camera:
		host_setup.follow_camera = !host_setup.follow_camera;
		return TRUE;
	case _host_row_air_turn_aim:
		host_setup.air_turn_aim = !host_setup.air_turn_aim;
		return TRUE;
	case _host_row_opence_welcome:
		host_setup.opence_welcome = !host_setup.opence_welcome;
		return TRUE;
	}
	return FALSE;
}

static void host_write(char const *name, char const *value)
{
	char text[64];

	if (config_text(name, text, sizeof(text)) && !strcmp(text, value))
		return;
	if (!config_write(name, value))
		platform_log("menus: could not write %s to config.toml", name);
}

/* START GAME: the game's settings, the host's rules written, then the lobby */
static boolean host_setup_start(struct widget_instance *widget, boolean *widget_deleted)
{
	char text[16];

	if (text_field_editing(NULL))
		text_field_end(TRUE);
	if (!global_network_game_server_get())
		return campaign_fail();
	network_game_server_port_set_settings(multiplayer.game_name,
		maximum_players[PIN(*server_settings_maximum_players_index(), 0, NUMBEROF(maximum_players) - 1)]);
	/* (co-op's rules: the settings' own, as Server Setup starts them) */
	if (hosting_cooperative())
		host_cooperative_rules();
	p2p_set_hosting_public(host_listing_shown() && !multiplayer.game_private);
	p2p_set_hosting_password(host_listing_shown() && !multiplayer.game_private ? multiplayer.game_password : NULL);
	host_write("network.team_change", host_team_changes[PIN(host_setup.team_change, 0, 2)]);
	snprintf(text, sizeof(text), "%d", host_setup.team_change_margin);
	host_write("network.team_change_margin", text);
	host_write("network.chat_filter", host_setup.chat_filter ? "true" : "false");
	host_write("network.block_mouse_aim_assist", host_setup.block_aim_assist ? "true" : "false");
	host_write("network.allow_player_names", host_setup.player_names ? "true" : "false");
	host_write("network.allow_follow_camera", host_setup.follow_camera ? "true" : "false");
	host_write("network.air_turn_aim", host_setup.air_turn_aim ? "true" : "false");
	host_write("network.opence_welcome", host_setup.opence_welcome ? "true" : "false");
	snprintf(text, sizeof(text), "%ld", host_setup.port);
	host_write("network.tunnel_port", text);
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	/* (opened from the Chupathingy menus' lobby (its GAME SETUP), whose
	pregame screen is right under: back to it, not a second one over it) */
#if defined(HALO_GUIDE) && (!defined(HALO_MCC) || HALO_MCC)
	{
		long ui_widget_port_history_top(void);
		long pregame = tag_loaded('DeLa', HOST_LOBBY_SCREEN);

		if (pregame != NONE && ui_widget_port_history_top() == pregame)
		{
			ui_widget_port_go_back(widget);
			*widget_deleted = TRUE;
			return TRUE;
		}
	}
#endif
	/* (the Chupathingy menus' lobby over it: its countdown waits for
	START GAME, lobby_screen.c, the game list's builds alone) */
#ifdef HALO_GAME_BROWSER
	{
		void lobby_screen_hosted_opened(void);

		lobby_screen_hosted_opened();
	}
#endif
	return ui_widget_port_open(widget, HOST_LOBBY_SCREEN, widget_deleted);
}

/* X: the host's rules as config.toml has them by default */
static void host_setup_defaults(void)
{
	char text[32];
	short index;

	host_setup.team_change = 0;
	if (config_default("network.team_change", text, sizeof(text)))
	{
		for (index = 0; index < NUMBEROF(host_team_changes); index++)
		{
			if (strstr(text, host_team_changes[index]))
				host_setup.team_change = index;
		}
	}
	host_setup.team_change_margin = config_default("network.team_change_margin", text, sizeof(text)) ?
		(short)PIN(atoi(text), 0, 16) : 1;
	host_setup.chat_filter = !config_default("network.chat_filter", text, sizeof(text)) || !strcmp(text, "true");
	host_setup.block_aim_assist = config_default("network.block_mouse_aim_assist", text, sizeof(text)) &&
		!strcmp(text, "true");
	host_setup.player_names = config_default("network.allow_player_names", text, sizeof(text)) && !strcmp(text, "true");
	host_setup.follow_camera = config_default("network.allow_follow_camera", text, sizeof(text)) &&
		!strcmp(text, "true");
	host_setup.air_turn_aim = config_default("network.air_turn_aim", text, sizeof(text)) &&
		!strcmp(text, "true");
	host_setup.opence_welcome = config_default("network.opence_welcome", text, sizeof(text)) &&
		!strcmp(text, "true");
	host_setup.port = config_default("network.tunnel_port", text, sizeof(text)) ? atol(text) : 0;
	multiplayer.maximum_players_index = HOST_DEFAULT_MAXIMUM_PLAYERS_INDEX;
	multiplayer.game_private = !config_boolean("network.host_public");
	p2p_set_hosting_public(!multiplayer.game_private);
}

/* ---- the game type editor's rows */

#ifdef HALO_GAME_BROWSER

/* each page's settings, in order (those of another game engine's, and those
of no use with the others' choices, are not shown: host_edit_shown) */
static short const host_page_fields[NUMBER_OF_HOST_PAGES][24] =
{
	{
		SERVER_GAMETYPE_NAME, SERVER_GAMETYPE_BASE, SERVER_GAMETYPE_SCORE_LIMIT, SERVER_GAMETYPE_TIME_LIMIT,
		SERVER_GAMETYPE_TEAMS, SERVER_GAMETYPE_FRIENDLY_FIRE, SERVER_GAMETYPE_FRIENDLY_FIRE_PENALTY,
		SERVER_GAMETYPE_AUTO_BALANCE, SERVER_GAMETYPE_CTF_ASSAULT, SERVER_GAMETYPE_CTF_SINGLE_FLAG_TIME,
		SERVER_GAMETYPE_CTF_FLAG_MUST_RESET, SERVER_GAMETYPE_CTF_FLAG_AT_HOME_TO_SCORE,
		SERVER_GAMETYPE_CTF_RESET_ON_CAPTURE, SERVER_GAMETYPE_SLAYER_DEATH_BONUS, SERVER_GAMETYPE_SLAYER_KILL_PENALTY,
		SERVER_GAMETYPE_SLAYER_KILL_IN_ORDER, SERVER_GAMETYPE_KING_MOVING_HILL, SERVER_GAMETYPE_ODDBALL_BALL_TYPE,
		SERVER_GAMETYPE_ODDBALL_BALLS, SERVER_GAMETYPE_ODDBALL_RANDOM_START, SERVER_GAMETYPE_ODDBALL_SPAWN_DELAY,
		SERVER_GAMETYPE_ODDBALL_SPEED_WITH_BALL, SERVER_GAMETYPE_ODDBALL_TRAIT_WITH_BALL, NONE
	},
	{
		SERVER_GAMETYPE_LIVES, SERVER_GAMETYPE_HEALTH, SERVER_GAMETYPE_SHIELDS, SERVER_GAMETYPE_RESPAWN_TIME,
		SERVER_GAMETYPE_RESPAWN_GROWTH, SERVER_GAMETYPE_SUICIDE_PENALTY, SERVER_GAMETYPE_ODD_MAN_OUT,
		SERVER_GAMETYPE_INVISIBLE, NONE
	},
	{
		SERVER_GAMETYPE_WEAPON_SET, SERVER_GAMETYPE_LOADOUT, SERVER_GAMETYPE_PRIMARY_WEAPON,
		SERVER_GAMETYPE_SECONDARY_WEAPON, SERVER_GAMETYPE_STARTING_EQUIPMENT, SERVER_GAMETYPE_MAP_WEAPONS,
		SERVER_GAMETYPE_INFINITE_GRENADES, NONE
	},
	{
		SERVER_GAMETYPE_VEHICLE_RESPAWN, SERVER_GAMETYPE_RED_VEHICLES, SERVER_GAMETYPE_RED_WARTHOG,
		SERVER_GAMETYPE_RED_GHOST, SERVER_GAMETYPE_RED_SCORPION, SERVER_GAMETYPE_RED_ROCKET_WARTHOG,
		SERVER_GAMETYPE_RED_BANSHEE, SERVER_GAMETYPE_RED_GUN_TURRET, SERVER_GAMETYPE_BLUE_VEHICLES,
		SERVER_GAMETYPE_BLUE_WARTHOG, SERVER_GAMETYPE_BLUE_GHOST, SERVER_GAMETYPE_BLUE_SCORPION,
		SERVER_GAMETYPE_BLUE_ROCKET_WARTHOG, SERVER_GAMETYPE_BLUE_BANSHEE, SERVER_GAMETYPE_BLUE_GUN_TURRET, NONE
	},
	{
		SERVER_GAMETYPE_OBJECTIVES, SERVER_GAMETYPE_PLAYERS_ON_RADAR, SERVER_GAMETYPE_FRIENDS_ON_SCREEN, NONE
	},
};

/* (GENERAL's last, past its room in the table above; and the game modes
layer's MODE and HARDCORE, docs/modes.md) */
static short const host_general_more[] = { SERVER_GAMETYPE_ODDBALL_TRAIT_WITHOUT_BALL, SERVER_GAMETYPE_RACE_TYPE,
	SERVER_GAMETYPE_RACE_TEAM_SCORING, SERVER_GAMETYPE_MODE, SERVER_GAMETYPE_HARDCORE };

/* the base's values, for the settings the game type does not give */
static void host_edit_base(void)
{
	int base = PIN(host_setup.gametype.values[SERVER_GAMETYPE_BASE], 0, server_builtin_count - 1);

	if (host_setup.base_cached == base + 1)
		return;
	game_engine_get_variant_by_name(&host_setup.base_variant, server_builtins[base].name);
	game_variant_options_default(&host_setup.base_variant, &host_setup.base_options);
	host_setup.base_cached = base + 1;
}

static int host_edit_engine(void)
{
	return server_builtins[PIN(host_setup.gametype.values[SERVER_GAMETYPE_BASE], 0, server_builtin_count - 1)].engine;
}

/* a setting's value: the game type's, else its base's */
static long host_edit_value(short field)
{
	if (host_setup.gametype.set[field])
		return host_setup.gametype.values[field];
	/* (the further options' settings: the base's own) */
	if (field == SERVER_GAMETYPE_MODE || field == SERVER_GAMETYPE_HARDCORE)
	{
		return server_gametype_base_mode_value(PIN(host_setup.gametype.values[SERVER_GAMETYPE_BASE], 0,
			server_builtin_count - 1), field);
	}
	host_edit_base();
	return server_gametype_variant_value(field, &host_setup.base_variant, &host_setup.base_options);
}

static boolean host_edit_shown(short field)
{
	int engine = server_gametype_fields[field].engine;
	boolean teams = host_edit_engine() == SERVER_ENGINE_CTF || host_edit_value(SERVER_GAMETYPE_TEAMS);

	if (engine && engine != host_edit_engine())
		return FALSE;
	switch (field)
	{
	case SERVER_GAMETYPE_FRIENDLY_FIRE:
	case SERVER_GAMETYPE_FRIENDLY_FIRE_PENALTY:
	case SERVER_GAMETYPE_AUTO_BALANCE:
	case SERVER_GAMETYPE_BLUE_VEHICLES:
		return teams;
	case SERVER_GAMETYPE_PRIMARY_WEAPON:
	case SERVER_GAMETYPE_SECONDARY_WEAPON:
		return host_edit_value(SERVER_GAMETYPE_LOADOUT) == _loadout_custom;
	/* (no Hardcore on a Bomb game type) */
	case SERVER_GAMETYPE_HARDCORE:
		return host_edit_engine() != SERVER_ENGINE_BOMB;
	}
	if (field >= SERVER_GAMETYPE_RED_WARTHOG && field <= SERVER_GAMETYPE_RED_GUN_TURRET)
		return host_edit_value(SERVER_GAMETYPE_RED_VEHICLES) == SERVER_VEHICLES_CUSTOM;
	if (field >= SERVER_GAMETYPE_BLUE_WARTHOG && field <= SERVER_GAMETYPE_BLUE_GUN_TURRET)
		return teams && host_edit_value(SERVER_GAMETYPE_BLUE_VEHICLES) == SERVER_VEHICLES_CUSTOM;
	return TRUE;
}

static void host_edit_rows(short page)
{
	short index;

	host_setup.row_count = 0;
	for (index = 0; host_page_fields[page][index] != NONE && index < NUMBEROF(host_page_fields[page]); index++)
	{
		if (host_edit_shown(host_page_fields[page][index]))
			host_setup.rows[host_setup.row_count++] = host_page_fields[page][index];
	}
	for (index = 0; page == _host_page_general && index < NUMBEROF(host_general_more); index++)
	{
		if (host_edit_shown(host_general_more[index]))
			host_setup.rows[host_setup.row_count++] = host_general_more[index];
	}
}

/* (labels shorter than the table's, where its are long) */
static wchar_t const *host_edit_label(short field, wchar_t *text)
{
	char const *label = server_gametype_fields[field].label;
	short length = 0;

	switch (field)
	{
	case SERVER_GAMETYPE_NAME: return L"NAME:";
	case SERVER_GAMETYPE_BASE: return L"BASE GAME TYPE:";
	case SERVER_GAMETYPE_SCORE_LIMIT:
		return host_edit_engine() == SERVER_ENGINE_CTF ? L"CAPTURES TO WIN:" :
			host_edit_engine() == SERVER_ENGINE_RACE ? L"LAPS TO WIN:" :
			host_edit_engine() == SERVER_ENGINE_SLAYER ? L"KILLS TO WIN:" : L"MINUTES TO WIN:";
	case SERVER_GAMETYPE_PLAYERS_ON_RADAR: return L"PLAYERS ON TRACKER:";
	case SERVER_GAMETYPE_OBJECTIVES: return L"OBJECTIVES:";
	case SERVER_GAMETYPE_RED_VEHICLES: return host_edit_value(SERVER_GAMETYPE_TEAMS) ? L"RED VEHICLES:" : L"VEHICLES:";
	case SERVER_GAMETYPE_BLUE_VEHICLES: return L"BLUE VEHICLES:";
	}
	for (; label && *label && length < ROW_TEXT_LENGTH - 2; label++)
	{
		if (*label != '\'')
			text[length++] = (wchar_t)(*label >= 'a' && *label <= 'z' ? *label - 'a' + 'A' : *label);
	}
	text[length++] = L':';
	text[length] = 0;
	return text;
}

/* a setting's value as shown (and whether left and right change it) */
static boolean host_edit_value_text(short field, wchar_t *text)
{
	struct server_gametype_field const *description = &server_gametype_fields[field];
	long value = host_edit_value(field);
	short index, length = 0;

	text[0] = 0;
	if (field == SERVER_GAMETYPE_NAME)
	{
		for (index = 0; host_setup.gametype.title[index] && index < ROW_TEXT_LENGTH - 1; index++)
			text[index] = (wchar_t)(unsigned char)host_setup.gametype.title[index];
		text[index] = 0;
		return FALSE;
	}
	switch (description->kind)
	{
	case SERVER_FIELD_BOOLEAN:
		ustrncpy(text, value ? L"ON" : L"OFF", ROW_TEXT_LENGTH - 1);
		break;
	case SERVER_FIELD_CHOICE:
		for (index = 0; index < description->choice_count; index++)
		{
			char const *name = description->choices[index].name;

			if (description->choices[index].value != value)
				continue;
			for (; *name && length < ROW_TEXT_LENGTH - 1; name++)
				text[length++] = *name == '_' ? L' ' : (wchar_t)(*name >= 'a' && *name <= 'z' ? *name - 'a' + 'A' : *name);
			text[length] = 0;
		}
		break;
	default:
		if (!value && field == SERVER_GAMETYPE_LIVES)
			ustrncpy(text, L"UNLIMITED", ROW_TEXT_LENGTH - 1);
		else if (!value && field == SERVER_GAMETYPE_TIME_LIMIT)
			ustrncpy(text, L"NONE", ROW_TEXT_LENGTH - 1);
		else if (!value && field == SERVER_GAMETYPE_VEHICLE_RESPAWN)
			ustrncpy(text, L"NEVER", ROW_TEXT_LENGTH - 1);
		else if (!value && field == SERVER_GAMETYPE_CTF_SINGLE_FLAG_TIME)
			ustrncpy(text, L"OFF", ROW_TEXT_LENGTH - 1);
		else if (description->unit && !strcmp(description->unit, "percent"))
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"%ld%%", value);
		else if (description->unit && !strncmp(description->unit, "seconds", 7))
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"%ld SEC", value);
		else if (description->unit && !strncmp(description->unit, "minutes", 7))
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"%ld MIN", value);
		else
			usnprintf(text, ROW_TEXT_LENGTH - 1, L"%ld", value);
		break;
	}
	/* (capture the flag is played in teams) */
	return !(field == SERVER_GAMETYPE_TEAMS && host_edit_engine() == SERVER_ENGINE_CTF);
}

static void host_edit_help(short field, wchar_t *text, short size)
{
	static struct
	{
		short field;
		wchar_t const *help;
	} const helps[] =
	{
		{ SERVER_GAMETYPE_NAME, L"The game type's name, up to 11 characters." },
		{ SERVER_GAMETYPE_BASE, L"The built-in game type it starts from." },
		{ SERVER_GAMETYPE_SCORE_LIMIT, L"The score that wins the game, up to 9999." },
		{ SERVER_GAMETYPE_TIME_LIMIT, L"How long the game lasts." },
		{ SERVER_GAMETYPE_TEAMS, L"Red against blue, or everyone for themselves." },
		{ SERVER_GAMETYPE_LIVES, L"Lives per player." },
		{ SERVER_GAMETYPE_SHIELDS, L"No shields: one headshot kills." },
		{ SERVER_GAMETYPE_LOADOUT, L"The starting weapons." },
		{ SERVER_GAMETYPE_PRIMARY_WEAPON, L"Everyone spawns with this weapon." },
		{ SERVER_GAMETYPE_SECONDARY_WEAPON, L"Everyone spawns with this second weapon." },
		{ SERVER_GAMETYPE_MAP_WEAPONS, L"Weapons placed on the map." },
		{ SERVER_GAMETYPE_RED_VEHICLES, L"Red's vehicles." },
		{ SERVER_GAMETYPE_BLUE_VEHICLES, L"Blue's vehicles." },
		{ SERVER_GAMETYPE_PLAYERS_ON_RADAR, L"Which players the motion tracker shows." },
	};
	struct server_gametype_field const *description = &server_gametype_fields[field];
	short index;

	text[0] = 0;
	for (index = 0; index < NUMBEROF(helps); index++)
	{
		if (helps[index].field == field)
			ustrncpy(text, helps[index].help, size - 1);
	}
	if (!text[0])
	{
		short length = 0;
		char const *part;

		for (part = description->label; part && *part && length < size - 1; part++)
			text[length++] = (wchar_t)*part;
		for (part = description->unit ? ": " : ""; *part && length < size - 1; part++)
			text[length++] = (wchar_t)*part;
		for (part = description->unit ? description->unit : ""; *part && length < size - 1; part++)
			text[length++] = (wchar_t)*part;
		if (length < size - 1)
			text[length++] = L'.';
		text[length] = 0;
	}
}

/* the next value of a setting left (-1) or right (1) */
static long host_edit_step(short field, long value, short direction)
{
	struct server_gametype_field const *description = &server_gametype_fields[field];
	long size = direction > 0 ? value : value - 1;
	long step = 1;
	short index;

	switch (description->kind)
	{
	case SERVER_FIELD_BOOLEAN:
		return !value;
	case SERVER_FIELD_CHOICE:
		for (index = 0; index < description->choice_count && description->choices[index].value != value; index++)
			;
		index = index >= description->choice_count ? 0 : host_step(index, (short)description->choice_count, direction);
		return description->choices[index].value;
	}
	if (field == SERVER_GAMETYPE_HEALTH)
		step = 25;
	else if (field == SERVER_GAMETYPE_SCORE_LIMIT)
		step = size < 10 ? 1 : size < 50 ? 5 : size < 200 ? 10 : size < 1000 ? 50 : 500;
	else if (field == SERVER_GAMETYPE_TIME_LIMIT)
		step = size < 10 ? 1 : size < 60 ? 5 : size < 240 ? 30 : 60;
	else if (description->unit && !strncmp(description->unit, "seconds", 7))
		step = size < 10 ? 1 : size < 60 ? 5 : size < 300 ? 30 : 300;
	else if (field == SERVER_GAMETYPE_LIVES)
		step = size < 10 ? 1 : 5;
	/* (on the steps' marks, then by them) */
	value = direction > 0 ? (value / step + 1) * step : ((value + step - 1) / step - 1) * step;
	return PIN(value, description->minimum, description->maximum);
}

/* a setting given a value: left out where it is the base's */
static void host_edit_set(short field, long value)
{
	struct server_gametype *gametype = &host_setup.gametype;
	short other;

	gametype->values[field] = (int)value;
	gametype->set[field] = TRUE;
	if (field == SERVER_GAMETYPE_BASE)
	{
		/* (another base: the other engines' settings go, and capture the
		flag's teams) */
		for (other = 0; other < SERVER_GAMETYPE_FIELDS; other++)
		{
			if (server_gametype_fields[other].engine && server_gametype_fields[other].engine != host_edit_engine())
				gametype->set[other] = FALSE;
		}
		if (host_edit_engine() == SERVER_ENGINE_CTF)
			gametype->set[SERVER_GAMETYPE_TEAMS] = FALSE;
		return;
	}
	gametype->set[field] = FALSE;
	if (host_edit_value(field) != value)
		gametype->set[field] = TRUE;
}

/* the game's gametype edited: as a file of it has it */
static void host_edit_begin(void)
{
	struct game_variant variant;
	struct game_variant_options options;
	char title[SERVER_GAMETYPE_TITLE_SIZE];
	short index;

	/* (none chosen, as when the screen is opened on its own: the one used
	last, else Slayer) */
	if (!player_ui_game_variant_specified(&variant))
	{
		long gametypes[MAXIMUM_GAMETYPES];
		short last;

		if (ui_widget_port_gametypes(gametypes, MAXIMUM_GAMETYPES, &last) > 0)
			ui_widget_port_gametype_choose(gametypes[last]);
	}
	if (!player_ui_game_variant_specified(&variant))
	{
		game_engine_get_variant_by_name(&variant, "slayer");
		game_variant_options_default(&variant, &options);
	}
	else
		options = *player_ui_get_game_variant_options();
	for (index = 0; index < SERVER_GAMETYPE_TITLE_SIZE - 1 && variant.human_readable_game_description[index]; index++)
	{
		wchar_t character = variant.human_readable_game_description[index];

		title[index] = character >= 0x20 && character <= 0x7E ? (char)character : '?';
	}
	title[index] = 0;
	server_gametype_variant_capture(&variant, &options, title, &host_setup.gametype);
	/* (and its further options, the game modes layer's) */
	server_gametype_variant_capture_modes(&host_setup.gametype, player_ui_get_game_mode_options());
	host_setup.base_cached = 0;
	host_setup.editing = TRUE;
}

static void host_title_done(char const *text)
{
	short length = 0;

	for (; *text && length < SERVER_GAMETYPE_TITLE_SIZE - 1; text++)
	{
		if (*text >= 0x20 && *text <= 0x7E)
			host_setup.gametype.title[length++] = *text;
	}
	host_setup.gametype.title[length] = 0;
	host_setup.gametype.set[SERVER_GAMETYPE_NAME] = length > 0;
}

/* whether a built-in gametype has the name (saving it would make another of
the same name) */
static boolean host_title_built_in(char const *title)
{
	long gametypes[MAXIMUM_GAMETYPES];
	short last;
	short count = ui_widget_port_gametypes(gametypes, MAXIMUM_GAMETYPES, &last);
	short index;

	for (index = 0; index < count; index++)
	{
		wchar_t name[MAX_GAMENAME];
		char shown[SERVER_GAMETYPE_TITLE_SIZE];

		if (!((unsigned long)gametypes[index] & PLAYLIST_READ_ONLY_BIT) ||
			!playlist_profile_get_display_name(gametypes[index], name))
		{
			continue;
		}
		wide_to_text(name, shown, sizeof(shown));
		if (!_stricmp(shown, title))
			return TRUE;
	}
	return FALSE;
}

/* SAVE: the file and the saved gametype, made the game's */
static boolean host_edit_save(struct widget_instance *widget, boolean *widget_deleted)
{
	struct game_variant variant;
	struct game_variant_options options;
	byte modes[16];
	short index;

	if (text_field_editing(NULL))
		text_field_end(TRUE);
	if (!host_setup.gametype.title[0])
	{
		host_message(L"Name the game type first.");
		return FALSE;
	}
	if (host_title_built_in(host_setup.gametype.title))
	{
		host_message(L"A built-in game type has that name.");
		return FALSE;
	}
	if (gametype_files_save(&host_setup.gametype, NULL, 0) == NONE)
	{
		host_message(L"Could not save the game type. See debug.txt.");
		return FALSE;
	}
	server_gametype_variant_build(&host_setup.gametype, &variant, &options);
	server_gametype_mode_options(&host_setup.gametype, modes);
	for (index = 0; index < NUMBEROF(variant.human_readable_game_description) - 1 && host_setup.gametype.title[index];
		index++)
	{
		variant.human_readable_game_description[index] = (wchar_t)(unsigned char)host_setup.gametype.title[index];
	}
	for (; index < NUMBEROF(variant.human_readable_game_description); index++)
		variant.human_readable_game_description[index] = 0;
	ui_widget_port_game_variant_set(&variant, &options, modes);
	host_setup.editing = FALSE;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

#endif

/* ---- the lists */

/* "port host init" (a list's creation): GAME SETUP's choices for a new
game; the game's gametype for the editor */
static boolean host_initialize(struct widget_instance *list)
{
	void *server = global_network_game_server_get();
	short page = host_page(list);

	host_setup.first = 0;
	host_setup.focused = 0;
	host_setup.message[0] = 0;
	host_setup.rules_open = FALSE;
	if (page == _host_page_setup)
	{
		if (server != host_setup.server || !server)
		{
			host_setup.server = server;
			multiplayer.cooperative_maximum_players_set = FALSE;
			host_setup_read();
			/* (the network looked at now: the reachability the help shows
			is known before the game starts) */
			p2p_check_network();
			multiplayer.game_private = !config_boolean("network.host_public");
			multiplayer.game_password[0] = 0;
			if (!multiplayer.game_name[0] && player_ui_get_active_player_profile_index(0) != NONE)
			{
				struct player_profile profile;

				player_ui_get_active_player_profile(0, &profile);
				ustrncpy(multiplayer.game_name, profile.player_name, NUMBEROF(multiplayer.game_name) - 1);
			}
		}
		/* (none chosen, as when the screen is opened on its own: the one used
		last; co-op has none) */
		if (!hosting_cooperative())
		{
			struct game_variant variant;

			if (!player_ui_game_variant_specified(&variant))
			{
				long gametypes[MAXIMUM_GAMETYPES];
				short last;

				if (ui_widget_port_gametypes(gametypes, MAXIMUM_GAMETYPES, &last) > 0)
					ui_widget_port_gametype_choose(gametypes[last]);
			}
		}
		/* (debug.menu_open's "...#view=rules": HOST RULES open, to look at it) */
		if (strstr(config_string("debug.menu_open"), "#view=rules"))
			host_setup.rules_open = TRUE;
		return TRUE;
	}
#ifdef HALO_GAME_BROWSER
	if (!host_setup.editing)
		host_edit_begin();
	return TRUE;
#else
	return campaign_fail();
#endif
}

/* the row in a row widget's place (its list's nth), else NONE */
static short host_row_of(struct widget_instance *row)
{
	short slot = sibling_index(row);

	return slot >= 0 && host_setup.first + slot < host_setup.row_count ? host_setup.rows[host_setup.first + slot] :
		NONE;
}

/* GAME SETUP's and the editor's rows as they are shown, built from the
rows alone (no widgets): the page, each place's row (NONE: none there) with
its label, its value and whether left and right change it, a text field's
text (the game's name, its password, the game type's name), and the help of
the row chosen (or the message in its place). "port host update" fills the
list's rows with it. */
struct host_slot
{
	short row;
	wchar_t label[ROW_TEXT_LENGTH];
	wchar_t value[ROW_TEXT_LENGTH];
	boolean arrows;
	/* a text field: its text (field_text), the value's while it isn't
	edited */
	boolean field;
	char field_text[TEXT_FIELD_LENGTH];
	/* (its row's widget edits it) */
	boolean editing;
};

static struct
{
	short page;
	short slot_count;
	/* the place chosen (NONE: none) */
	short focused;
	struct host_slot slots[HOST_EDIT_ROWS];
	wchar_t help[ROW_TEXT_LENGTH * 3];
} host_view;

/* the rows of the page, from the first shown, in slots places; the help of
the row in focused's */
static void host_view_build(short page, short slots, short focused)
{
	short slot;

	host_view.page = page;
	host_view.slot_count = (short)MIN(slots, HOST_EDIT_ROWS);
	host_view.focused = focused;
	host_view.help[0] = 0;
	for (slot = 0; slot < host_view.slot_count; slot++)
	{
		struct host_slot *view = &host_view.slots[slot];
		short shown = host_setup.first + slot < host_setup.row_count ? host_setup.rows[host_setup.first + slot] : NONE;

		view->row = shown;
		view->label[0] = 0;
		view->value[0] = 0;
		view->arrows = FALSE;
		view->field = FALSE;
		view->field_text[0] = 0;
		view->editing = FALSE;
		if (shown == NONE)
			continue;
		if (page == _host_page_setup)
		{
			ustrncpy(view->label, shown == _host_row_game_type && hosting_cooperative() ? L"DIFFICULTY:" :
				host_row_labels[shown], ROW_TEXT_LENGTH - 1);
			view->label[ROW_TEXT_LENGTH - 1] = 0;
			view->arrows = host_setup_value(shown, view->value);
			if (slot == focused)
				ustrncpy(host_view.help, host_setup_help(shown), NUMBEROF(host_view.help) - 1);
		}
#ifdef HALO_GAME_BROWSER
		else
		{
			wchar_t label[ROW_TEXT_LENGTH];

			ustrncpy(view->label, host_edit_label(shown, label), ROW_TEXT_LENGTH - 1);
			view->label[ROW_TEXT_LENGTH - 1] = 0;
			view->arrows = host_edit_value_text(shown, view->value);
			if (slot == focused)
				host_edit_help(shown, host_view.help, NUMBEROF(host_view.help));
		}
#endif
		if (!view->arrows && ((page == _host_page_setup && shown == _host_row_name) ||
#ifdef HALO_GAME_BROWSER
			(page != _host_page_setup && shown == SERVER_GAMETYPE_NAME) ||
#endif
			shown == _host_row_password))
		{
			view->field = TRUE;
			wide_to_text(view->value, view->field_text, sizeof(view->field_text));
		}
	}
	if (host_setup.message[0] && system_milliseconds() - host_setup.message_time < HOST_MESSAGE_DURATION)
		ustrncpy(host_view.help, host_setup.message, NUMBEROF(host_view.help) - 1);
	host_view.help[NUMBEROF(host_view.help) - 1] = 0;
}

/* "port host update": the rows shown, scrolled to the focus, the help of the
one with it */
static void host_update(struct widget_instance *list)
{
	struct widget_instance *help = list->parameters.list.extended_description;
	struct widget_instance *row;
	short page = host_page(list);
	short slots = page == _host_page_setup ? HOST_SETUP_ROWS : HOST_EDIT_ROWS;
	short slot, focused = NONE;

	if (page == _host_page_setup)
	{
		host_setup_rows();
		/* (co-op has no game type to edit: no Y) */
		visible_set(named(list->parent, "y", 0), !hosting_cooperative());
		visible_set(named(list->parent, "edit_game_type", 0), !hosting_cooperative());
	}
#ifdef HALO_GAME_BROWSER
	else
		host_edit_rows(page);
#endif
	/* (the focus at an edge scrolls the rows a row; wrapped round, to the
	other end) */
	for (row = list->child, slot = 0; row; row = row->next, slot++)
	{
		if (row == list->focused_child)
			focused = slot;
	}
	if (focused != NONE && host_setup.row_count > slots && list_scrolls_at_end())
	{
		if (focused == 0 && host_setup.focused == slots - 1)
			host_setup.first = 0;
		else if (focused == slots - 1 && host_setup.focused == 0)
			host_setup.first = (short)(host_setup.row_count - slots);
		else if (focused == slots - 1 && host_setup.first + slots < host_setup.row_count)
		{
			host_setup.first++;
			focus_row(list, --focused);
		}
		else if (focused == 0 && host_setup.first > 0)
		{
			host_setup.first--;
			focus_row(list, ++focused);
		}
	}
	host_setup.first = (short)PIN(host_setup.first, 0, MAX(0, host_setup.row_count - slots));
	if (focused != NONE && focused >= host_setup.row_count - host_setup.first)
		focus_row(list, focused = (short)MAX(0, host_setup.row_count - host_setup.first - 1));
	host_setup.focused = focused;
	/* (the list's row in each place: the model's) */
	for (row = list->child, slot = 0; row && slot < slots; row = row->next, slot++)
		;
	host_view_build(page, slot, focused);
	for (row = list->child, slot = 0; row && slot < host_view.slot_count; row = row->next, slot++)
	{
		struct host_slot const *view = &host_view.slots[slot];

		row->visible = view->row != NONE;
		if (view->row == NONE)
			continue;
		text_set(named(row, "label", 0), view->label);
		visible_set(named(row, "value", 0), view->arrows);
		visible_set(named(row, "shown", 0), !view->arrows);
		if (view->arrows)
			host_value_set(named(row, "value", 0), view->value);
		else if (view->field)
		{
			host_view.slots[slot].editing = text_field_editing(row);
			text_field_show(named(row, "shown", 0), view->field_text, view->editing);
		}
		else
			text_set(named(row, "shown", 0), view->value);
	}
	if (help)
		text_set_length(help, host_view.help, NUMBEROF(host_view.help));
}

/* HOST RULES' nested list opened (the focus on its first row) or closed
(the focus back on HOST RULES) */
static void host_rules_show(struct widget_instance *list, boolean open)
{
	short slot = 0;

	host_setup.rules_open = open;
	host_setup.first = 0;
	host_setup_rows();
	while (!open && slot < host_setup.row_count - 1 && host_setup.rows[slot] != _host_row_rules)
		slot++;
	if (list)
		focus_row(list, slot);
	host_setup.focused = slot;
	ui_play_audio_feedback_sound(open ? SOUND_FORWARD : SOUND_BACK);
}

static void host_name_done(char const *text)
{
	game_name_done(text);
}

/* "port host row a": a name or password edited, the game type edited, else
START GAME (the editor's: SAVE) */
static boolean host_row_a(struct widget_instance *row, boolean *widget_deleted)
{
	short shown = host_row_of(row);
	boolean setup = host_page(row->parent) == _host_page_setup;
	char text[TEXT_FIELD_LENGTH];

	if (shown == NONE)
		return FALSE;
	if (text_field_editing(row))
	{
		text_field_end(TRUE);
		return TRUE;
	}
	if (setup && shown == _host_row_name)
	{
		wide_to_text(multiplayer.game_name, text, sizeof(text));
		text_field_begin(row, text, NUMBEROF(multiplayer.game_name) - 1, host_name_done);
		return TRUE;
	}
	if (setup && shown == _host_row_password)
	{
		text_field_begin_masked(row, multiplayer.game_password, PASSWORD_LENGTH, server_password_done);
		return TRUE;
	}
	if (setup && shown == _host_row_rules)
	{
		host_rules_show(row->parent, TRUE);
		return TRUE;
	}
#ifdef HALO_GAME_BROWSER
	if (setup && shown == _host_row_game_type && hosting_cooperative())
		return TRUE;
	if (setup && shown == _host_row_game_type)
	{
		host_setup.editing = FALSE;
		return ui_widget_port_open(row, HOST_EDIT_SCREEN, widget_deleted);
	}
	if (!setup && shown == SERVER_GAMETYPE_NAME)
	{
		text_field_begin(row, host_setup.gametype.title, SERVER_GAMETYPE_TITLE_SIZE - 1, host_title_done);
		return TRUE;
	}
	if (!setup)
		return host_edit_save(row, widget_deleted);
#endif
	return host_setup_start(row, widget_deleted);
}

/* left (-1) or right (1) on a row of the page: TRUE if it changed */
static boolean host_change(short page, short shown, short direction)
{
	if (page == _host_page_setup)
		return host_setup_change(shown, direction);
#ifdef HALO_GAME_BROWSER
	{
		wchar_t value[ROW_TEXT_LENGTH];

		if (shown != SERVER_GAMETYPE_NAME && host_edit_value_text(shown, value))
		{
			host_edit_set(shown, host_edit_step(shown, host_edit_value(shown), direction));
			return TRUE;
		}
	}
#endif
	return FALSE;
}

/* "port host row left" and "right" */
static boolean host_row_change(struct widget_instance *row, short direction)
{
	short shown = host_row_of(row);

	if (shown == NONE || text_field_editing(NULL))
		return TRUE;
	if (host_change(host_page(row->parent), shown, direction))
		ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* X: GAME SETUP's host rules, or the page's settings as the base has them */
static void host_page_defaults(short page)
{
	if (page == _host_page_setup)
		host_setup_defaults();
#ifdef HALO_GAME_BROWSER
	else
	{
		short index;

		for (index = 0; host_page_fields[page][index] != NONE && index < NUMBEROF(host_page_fields[page]); index++)
		{
			if (host_page_fields[page][index] != SERVER_GAMETYPE_NAME &&
				host_page_fields[page][index] != SERVER_GAMETYPE_BASE)
			{
				host_setup.gametype.set[host_page_fields[page][index]] = FALSE;
			}
		}
		for (index = 0; page == _host_page_general && index < NUMBEROF(host_general_more); index++)
			host_setup.gametype.set[host_general_more[index]] = FALSE;
	}
#endif
}

/* "port host defaults" (X) */
static boolean host_defaults(struct widget_instance *list)
{
	host_page_defaults(host_page(list));
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* "port host edit" (GAME SETUP's Y) */
static boolean host_edit(struct widget_instance *widget, boolean *widget_deleted)
{
#ifdef HALO_GAME_BROWSER
	if (text_field_editing(NULL))
		text_field_end(TRUE);
	/* (co-op has no game type to edit) */
	if (hosting_cooperative())
		return campaign_fail();
	host_setup.editing = FALSE;
	return ui_widget_port_open(widget, HOST_EDIT_SCREEN, widget_deleted);
#else
	(void)widget;
	(void)widget_deleted;
	return campaign_fail();
#endif
}

/* "port host back" (B): a field's edit cancelled, else back (the editor's
changes left) */
static boolean host_back(struct widget_instance *widget, boolean *widget_deleted)
{
	if (text_field_editing(NULL))
	{
		text_field_end(FALSE);
		return TRUE;
	}
	if (host_setup.rules_open && named(widget, "setup_list", 0))
	{
		host_rules_show(named(widget, "setup_list", 0), FALSE);
		return TRUE;
	}
#ifdef HALO_GAME_BROWSER
	host_setup.editing = FALSE;
#endif
	ui_play_audio_feedback_sound(SOUND_BACK);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	return TRUE;
}

/* a page of the editor opened in place of the one shown (any field's edit
kept): as a screen opens with nothing before it, the screen shown is
deleted, and the history is left as it is */
static boolean host_page_load(short page)
{
	char name[64];

	if (text_field_editing(NULL))
		text_field_end(TRUE);
	snprintf(name, sizeof(name), "pc\\chupathingy\\host\\%s", host_page_screens[page]);
	if (!ui_widget_load_by_name_or_tag(name, NONE, NULL, NONE, NONE, NONE, 0))
		return FALSE;
	ui_play_audio_feedback_sound(SOUND_FORWARD);
	return TRUE;
}

/* "port host page previous" and "next" (the editor's bumpers and
triggers), and "port host page" (a tab's A, which a click on it sends: its
page): the page opened in the screen's place, with no history of its own,
so that B goes back to GAME SETUP from any page. (The tags' replace swaps a
widget among its parent's children: a screen has none, and the editor
closed, back to GAME SETUP) */
static boolean host_page_open(struct widget_instance *widget, short direction, boolean *widget_deleted)
{
	struct widget_instance *screen = widget;
	char name[64];
	short shown;
	short page;

	while (screen->parent)
		screen = screen->parent;
	for (shown = 0; shown < NUMBER_OF_HOST_PAGES && strcmp(screen->name, host_page_screens[shown]); shown++)
		;
	if (shown == NUMBER_OF_HOST_PAGES)
		return FALSE;
	if (direction)
	{
		page = (short)((shown + direction + NUMBER_OF_HOST_PAGES) % NUMBER_OF_HOST_PAGES);
	}
	else
	{
		/* (the tab's name: tab_players_off is edit_players') */
		for (page = 0; page < NUMBER_OF_HOST_PAGES; page++)
		{
			snprintf(name, sizeof(name), "tab_%s_", host_page_screens[page] + strlen("edit_"));
			if (!strncmp(widget->name, name, strlen(name)))
				break;
		}
		if (page == NUMBER_OF_HOST_PAGES)
			return FALSE;
		if (page == shown)
			return TRUE;
	}
	if (!host_page_load(page))
		return FALSE;
	*widget_deleted = TRUE;
	return TRUE;
}

#ifdef HALO_GUIDE
void pc_menu_host_view(struct menu_host_view *view)
{
	short slot;

	memset(view, 0, sizeof(*view));
	view->page = host_view.page;
	view->slot_count = (short)MIN(host_view.slot_count, MENU_HOST_SLOTS);
	view->focused = host_view.focused;
	view->cooperative = hosting_cooperative();
	for (slot = 0; slot < view->slot_count; slot++)
	{
		struct host_slot const *shown = &host_view.slots[slot];
		wchar_t text[TEXT_FIELD_LENGTH + 2];

		view->shown[slot] = shown->row != NONE;
		if (shown->row == NONE)
			continue;
		view->arrows[slot] = shown->arrows;
		wide_to_text(shown->label, view->label[slot], sizeof(view->label[slot]));
		if (shown->field)
		{
			text_field_text(shown->field_text, shown->editing, text);
			wide_to_text(text, view->value[slot], sizeof(view->value[slot]));
		}
		else
			wide_to_text(shown->value, view->value[slot], sizeof(view->value[slot]));
	}
	wide_to_text(host_view.help, view->help, sizeof(view->help));
}

/* (a click on an editor's tab) */
boolean pc_menu_host_page_open(short page)
{
	long ui_widget_port_active_screen_tag(void);
	long tag = ui_widget_port_active_screen_tag();
	char const *name = tag != NONE ? tag_get_name(tag) : NULL;
	char shown[64];

	if (page < 0 || page >= NUMBER_OF_HOST_PAGES || !name)
		return FALSE;
	snprintf(shown, sizeof(shown), "pc\\chupathingy\\host\\%s", host_page_screens[page]);
	if (!_stricmp(name, shown))
		return TRUE;
	return host_page_load(page);
}
#endif

/* ---------- Delta Profile (port/linux/game/profile_screen.c): the
Chupathingy menus' screen of it (chupathingy/delta_profile.xml), filled
with what profile_screen.c says of each section; Profiles' DELTA
row and its summary, and a Halo profile's "Delta:" line; Gearbox's Select
Profile's DELTA button, which opens the screen of code */

#define DELTA_PROFILE_SCREEN_NAME "pc\\chupathingy\\delta_profile\\screen"
#define DELTA_PRIVACY_SCREEN_NAME "pc\\chupathingy\\settings\\delta_privacy_setup_screen"
#define DELTA_SIDE_LINES 2
#define DELTA_STATS 6
#define DELTA_LINES 16
#define DELTA_SUMMARY_ROWS 5
/* the clan's emblem on the panel (640 by 480) */
#define DELTA_EMBLEM_X 294.0f
#define DELTA_EMBLEM_Y 116.0f
#define DELTA_EMBLEM_SIZE 60.0f
/* the help's lines are broken at this many characters */
#define DELTA_HELP_WIDTH 40
#define DELTA_HELP_LENGTH 256

#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)

void browser_screen_open(void);

static struct
{
	/* Online Games' Start opened it: back there when it closes */
	boolean from_online_games;
	short section;
} delta_menus;

static void utf8_wide_text(char const *text, wchar_t *wide, long size)
{
	unsigned char const *cursor = (unsigned char const *)text;
	long used = 0;

	while (*cursor && used < size - 1)
	{
		unsigned int character;

		if (*cursor < 0x80)
			character = *cursor++;
		else if ((*cursor & 0xE0) == 0xC0 && cursor[1])
		{
			character = ((cursor[0] & 0x1Fu) << 6) | (cursor[1] & 0x3Fu);
			cursor += 2;
		}
		else if ((*cursor & 0xF0) == 0xE0 && cursor[1] && cursor[2])
		{
			character = ((cursor[0] & 0x0Fu) << 12) | ((cursor[1] & 0x3Fu) << 6) | (cursor[2] & 0x3Fu);
			cursor += 3;
		}
		else
		{
			character = '?';
			cursor++;
			while ((*cursor & 0xC0) == 0x80)
				cursor++;
		}
		wide[used++] = (wchar_t)(character == '\t' ? ' ' : character);
	}
	wide[used] = 0;
}

/* a widget's text from UTF-8 (NULL or empty: none) */
static void delta_text(struct widget_instance *widget, char const *text)
{
	wchar_t wide[ROW_TEXT_LENGTH];

	utf8_wide_text(text ? text : "", wide, ROW_TEXT_LENGTH);
	text_set(widget, wide);
}

/* a line's label and value (a tab between them; none: the label alone) */
static void delta_split(char *text, char const **label, char const **value)
{
	char *tab = strchr(text, '\t');

	*label = text;
	*value = "";
	if (tab)
	{
		*tab = 0;
		*value = tab + 1;
	}
}

/* text broken into lines of DELTA_HELP_WIDTH characters at most, at spaces,
appended to help */
static void delta_help_append_width(char *help, char const *text, long width)
{
	long used = (long)strlen(help);

	if (used && used < DELTA_HELP_LENGTH - 2)
	{
		help[used++] = '\n';
		help[used] = 0;
	}
	while (*text && used < DELTA_HELP_LENGTH - 2)
	{
		long length = (long)strlen(text), take = length, at;

		if (length > width)
		{
			for (take = width; take > 0 && text[take] != ' '; take--)
				;
			if (!take)
				take = width;
		}
		for (at = 0; at < take && used < DELTA_HELP_LENGTH - 2; at++)
			help[used++] = text[at];
		text += take;
		while (*text == ' ')
			text++;
		if (*text && used < DELTA_HELP_LENGTH - 2)
			help[used++] = '\n';
		help[used] = 0;
	}
}

static void delta_help_append(char *help, char const *text)
{
	delta_help_append_width(help, text, DELTA_HELP_WIDTH);
}

/* the widget named prefix and a number ("line_label_" 3) */
static struct widget_instance *delta_named(struct widget_instance *widget, char const *prefix, short number)
{
	char name[64];

	snprintf(name, sizeof(name), "%s%d", prefix, number);
	return named(widget, name, 0);
}

/* text cut to at most limit characters (UTF-8), ending "..." when cut */
static void delta_fit(char const *text, long limit, char *fitted, long size)
{
	long characters = 0, at = 0, cut = 0;

	while (text[at])
	{
		if (((unsigned char)text[at] & 0xC0) != 0x80)
		{
			if (characters == limit - 3)
				cut = at;
			characters++;
		}
		at++;
	}
	if (characters <= limit || limit <= 3)
	{
		snprintf(fitted, (size_t)size, "%s", text);
		return;
	}
	while (cut > 0 && text[cut - 1] == ' ')
		cut--;
	snprintf(fitted, (size_t)size, "%.*s...", (int)cut, text);
}

/* a widget's text, cut to fit limit characters */
static void delta_text_fit(struct widget_instance *widget, char const *text, long limit)
{
	char fitted[256];

	delta_fit(text ? text : "", limit, fitted, sizeof(fitted));
	delta_text(widget, fitted);
}

/* how many characters UTF-8 text has */
static long delta_length(char const *text)
{
	long count = 0;

	for (; *text; text++)
		count += ((unsigned char)*text & 0xC0) != 0x80;
	return count;
}

/* Profiles' panel: the DELTA row's summary (its Spartan, name and
rows), or a Halo profile's "Delta:" line */
static void profile_delta_card(struct widget_instance *description, boolean delta_row)
{
	struct profile_line lines[8];
	char delta_line[96];
	short count = 0, index, slot = 0;
	boolean line_shown = !delta_row && profile_list.chosen < profile_list.count &&
		profile_screen_delta_line(delta_line, sizeof(delta_line));
	struct widget_instance *widget;

	if (!description)
		return;
	visible_set(named(description, "delta_line", 0), line_shown);
	if (line_shown)
		delta_text(named(description, "delta_line", 0), delta_line);
	if ((widget = named(description, "help", 0)) != NULL)
		widget->parameters.text_box.string_list_index = 0;
	visible_set(named(description, "help", 0), !delta_row);
	visible_set(named(description, "player_profile_right_name", 0), !delta_row);
	visible_set(named(description, "player_profile_right_data", 0), !delta_row);
	if (delta_row)
	{
		struct player_profile active;

		count = profile_screen_summary(lines, NUMBEROF(lines));
		/* (the Spartan of player 1's profile) */
		visible_set(named(description, "qtr_screen_profile_color_pic", 0), TRUE);
		if (player_ui_get_active_player_profile_index(0) != NONE &&
			(widget = named(description, "qtr_screen_profile_color_pic", 0)) != NULL)
		{
			player_ui_get_active_player_profile(0, &active);
			widget->animation.current_frame_index = (short)PIN(active.primary_color_index, 0, COLOR_COUNT - 1);
		}
	}
	visible_set(named(description, "delta_title", 0), delta_row);
	if (!delta_row)
		count = 0;
	for (index = 0; index < count; index++)
	{
		char const *label, *value;

		if (lines[index].style == _profile_line_title)
		{
			delta_text_fit(named(description, "delta_title", 0), lines[index].text, 15);
			continue;
		}
		if (slot >= DELTA_SUMMARY_ROWS)
			break;
		delta_split(lines[index].text, &label, &value);
		delta_text_fit(delta_named(description, "delta_label_", slot), label, value[0] ? 14 : 24);
		delta_text_fit(delta_named(description, "delta_value_", slot), value, 10);
		slot++;
	}
	for (index = 0; index < DELTA_SUMMARY_ROWS; index++)
	{
		visible_set(delta_named(description, "delta_label_", index), index < slot);
		visible_set(delta_named(description, "delta_value_", index), index < slot);
	}
}


/* ---- the screen (chupathingy/delta_profile.xml) */

static void delta_section_text(short row, wchar_t *text)
{
	utf8_wide_text(profile_screen_section_name(row), text, ROW_TEXT_LENGTH);
}

/* a slot of the panel: its label, a recent game's place, and its value at
the right; the label quiet (grey), a warning (amber) or text (white) */
static void delta_slot(struct widget_instance *description, short slot, char const *label, char const *place,
	char const *value, short style)
{
	struct widget_instance *widget = delta_named(description, "line_label_", slot);
	long value_length = delta_length(value);

	/* (the label's room: the panel's 40 characters, less the value's and
	the place's) */
	delta_text_fit(widget, label, place[0] ? 20 : value[0] ? MAX(12, 38 - value_length) : 40);
	delta_text_fit(delta_named(description, "line_place_", slot), place, 11);
	delta_text_fit(delta_named(description, "line_value_", slot), value, place[0] ? 6 : 20);
	if (style == _profile_line_dim)
		text_color_set(widget, 0.56f, 0.65f, 0.78f);
	else if (style == _profile_line_warn)
		text_color_set(widget, 0.94f, 0.63f, 0.44f);
	else if (style == _profile_line_text || style == _profile_line_title)
		text_color_set(widget, 1.0f, 1.0f, 1.0f);
	else
		text_color_set(widget, 0.157f, 0.588f, 1.0f);
}

/* the panel's slots from slot on, filled with lines: a label and its value
in one slot, a recent game's map, place and kills-deaths in theirs, text
broken over as many slots as it takes. The next slot */
static short delta_fill_lines(struct widget_instance *description, short slot, struct profile_line *lines, short count)
{
	short index;

	for (index = 0; index < count && slot < DELTA_LINES; index++)
	{
		struct profile_line *line = &lines[index];
		char const *label, *value;

		if (line->style == _profile_line_game || line->style == _profile_line_head)
		{
			/* (map, type, place, kills-deaths: the type left out here) */
			char *columns[4] = { line->text, "", "", "" };
			short column;

			for (column = 1; column < 4; column++)
			{
				char *tab = strchr(columns[column - 1], '\t');

				if (!tab)
					break;
				*tab = 0;
				columns[column] = tab + 1;
			}
			delta_slot(description, slot++, columns[0], columns[2], columns[3], line->style);
			continue;
		}
		if (line->style == _profile_line_tile)
			continue;
		delta_split(line->text, &label, &value);
		if (value[0] || delta_length(label) <= 40)
		{
			delta_slot(description, slot++, label, "", value, line->style);
			continue;
		}
		{
			/* (over as many slots as it takes) */
			char wrapped[DELTA_HELP_LENGTH] = "";
			char *each, *next;

			delta_help_append(wrapped, label);
			for (each = wrapped; each && *each && slot < DELTA_LINES; each = next)
			{
				next = strchr(each, '\n');
				if (next)
					*next++ = 0;
				delta_slot(description, slot++, each, "", "", line->style);
			}
		}
	}
	return slot;
}

/* "port delta profile update" (the sections' list's): the sections, and
the one chosen in the panel */
static void delta_profile_update(struct widget_instance *list)
{
	struct widget_instance *description = list->parameters.list.extended_description;
	struct profile_line lines[24];
	short section = focused_row(list), count, index, side = 0, slot = 0, first = 0, stat = 0;
	boolean beside, clan;
	struct widget_instance *row;

	rows_update(list, profile_screen_section_count(), delta_section_text);
	/* (Devices and Roles greyed while there is no profile to show) */
	for (row = list->child, index = 0; row && index < profile_screen_section_count(); row = row->next, index++)
	{
		if (!profile_screen_section_open(index))
			text_color_set(named(row, "list_item_text", 0), 0.34f, 0.41f, 0.54f);
	}
	if (section == NONE)
		section = delta_menus.section;
	delta_menus.section = section;
	if (!description)
		return;
	count = profile_screen_panel_lines(section, lines, NUMBEROF(lines));
	delta_text(named(description, "kind", 0), profile_screen_section_name(section));
	/* the overview of a profile: the Spartan; beside it the name, handle,
	badges and record; the recent games under them */
	beside = section == 0 && count > 1 && lines[0].style == _profile_line_title && lines[1].style == _profile_line_sub;
	visible_set(named(description, "qtr_screen_profile_color_pic", 0), beside);
	visible_set(named(description, "title", 0), beside);
	/* the clan: its emblem (drawn over the panel: profile_screen.c), its
	name, tag and motto beside it, its members under them */
	clan = section == PROFILE_SCREEN_SECTION_CLAN && count > 1 && lines[0].style == _profile_line_title &&
		lines[1].style == _profile_line_sub;
	visible_set(named(description, "clan_title", 0), clan);
	if (!clan)
		profile_screen_card_emblem(0.0f, 0.0f, 0.0f);
	for (index = 0; index < DELTA_SIDE_LINES; index++)
		visible_set(delta_named(description, "clan_side_", index), clan);
	if (clan)
	{
		short side_line = 0;

		delta_text_fit(named(description, "clan_title", 0), lines[0].text, 20);
		for (first = 1; first < count && (lines[first].style == _profile_line_sub || lines[first].style == _profile_line_badges);
			first++)
		{
			if (side_line < DELTA_SIDE_LINES)
				delta_text_fit(delta_named(description, "clan_side_", side_line++), lines[first].text, 33);
		}
		for (index = side_line; index < DELTA_SIDE_LINES; index++)
			delta_text(delta_named(description, "clan_side_", index), "");
		profile_screen_card_emblem(DELTA_EMBLEM_X, DELTA_EMBLEM_Y, DELTA_EMBLEM_SIZE);
		/* (the members under the emblem) */
		slot = 4;
	}
	if (beside)
	{
		struct player_profile active;
		struct widget_instance *picture = named(description, "qtr_screen_profile_color_pic", 0);

		if (picture && player_ui_get_active_player_profile_index(0) != NONE)
		{
			player_ui_get_active_player_profile(0, &active);
			picture->animation.current_frame_index = (short)PIN(active.primary_color_index, 0, COLOR_COUNT - 1);
		}
		delta_text_fit(named(description, "title", 0), lines[0].text, 15);
		for (first = 1; first < count && (lines[first].style == _profile_line_sub || lines[first].style == _profile_line_badges ||
			lines[first].style == _profile_line_tile); first++)
		{
			if (lines[first].style == _profile_line_tile)
			{
				char const *label, *value;

				if (stat >= DELTA_STATS)
					continue;
				delta_split(lines[first].text, &label, &value);
				delta_text(delta_named(description, "stat_label_", stat), label);
				delta_text_fit(delta_named(description, "stat_value_", stat), value, 12);
				stat++;
			}
			else if (side < DELTA_SIDE_LINES)
				delta_text_fit(delta_named(description, "side_", side++), lines[first].text, 25);
		}
		/* (the rest under the picture) */
		slot = 11;
	}
	for (index = side; index < DELTA_SIDE_LINES; index++)
		delta_text(delta_named(description, "side_", index), "");
	for (index = 0; index < DELTA_STATS; index++)
	{
		visible_set(delta_named(description, "stat_label_", index), index < stat);
		visible_set(delta_named(description, "stat_value_", index), index < stat);
	}
	for (index = 0; index < slot; index++)
		delta_slot(description, index, "", "", "", _profile_line_row);
	slot = delta_fill_lines(description, slot, lines + first, (short)(count - first));
	for (index = slot; index < DELTA_LINES; index++)
		delta_slot(description, index, "", "", "", _profile_line_row);
}

/* "port delta profile choose" (a section's A): Privacy's page,
or the section's dialog */
static boolean delta_profile_choose(struct widget_instance *widget, boolean *widget_deleted)
{
	short section = delta_menus.section;

	if (section == PROFILE_SCREEN_SECTION_PRIVACY)
	{
#ifdef HALO_GUIDE
		/* (on the overlay, when display.menus_engine says so: menu_screens.c) */
		if (menu_screens_open_in_place_of(DELTA_PRIVACY_SCREEN_NAME))
		{
			ui_play_audio_feedback_sound(SOUND_FORWARD);
			return TRUE;
		}
#endif
		return ui_widget_port_open(widget, DELTA_PRIVACY_SCREEN_NAME, widget_deleted);
	}
	if (!profile_screen_section_open(section) || !profile_screen_section_action(section))
		ui_play_audio_feedback_sound(SOUND_ERROR);
	return TRUE;
}

/* the screen opened from a widget (Profiles' row), else from Online Games
(its Start: ui_widget_port_open_screen) */
static boolean delta_profile_open_from(struct widget_instance *widget, boolean *widget_deleted)
{
	delta_menus.from_online_games = FALSE;
	delta_menus.section = 0;
	profile_screen_refresh();
	return ui_widget_port_open(widget, DELTA_PROFILE_SCREEN_NAME, widget_deleted);
}

boolean pc_menu_delta_profile_open(void)
{
	extern boolean ui_widget_port_open_screen(char const *name);

	delta_menus.section = 0;
	profile_screen_refresh();
#ifdef HALO_GUIDE
	/* (on the overlay, when display.menus_engine says so: menu_delta_profile.c) */
	if (menu_screens_open_in_place_of(DELTA_PROFILE_SCREEN_NAME))
	{
		delta_menus.from_online_games = TRUE;
		return TRUE;
	}
#endif
	if (!ui_widget_port_open_screen(DELTA_PROFILE_SCREEN_NAME))
		return FALSE;
	delta_menus.from_online_games = TRUE;
	return TRUE;
}

#ifdef HALO_GUIDE
/* the screen on the overlay closed: back to Online Games if it opened it */
boolean pc_menu_delta_profile_close(void)
{
	if (!delta_menus.from_online_games)
		return FALSE;
	delta_menus.from_online_games = FALSE;
	browser_screen_open();
	return TRUE;
}
#endif

/* "port delta profile back": back, to Online Games if it opened it */
static void delta_profile_back(struct widget_instance *widget, boolean *widget_deleted)
{
	profile_screen_card_emblem(0.0f, 0.0f, 0.0f);
	ui_widget_port_go_back(widget);
	*widget_deleted = TRUE;
	if (delta_menus.from_online_games)
	{
		delta_menus.from_online_games = FALSE;
		browser_screen_open();
	}
}

/* whether the A was on Profiles' DELTA row */
static boolean profile_list_delta_chosen(struct widget_instance const *widget)
{
	return widget->parent && widget->parent == profile_list.list && profile_list_delta_row() &&
		profile_list.chosen == profile_list.count + 1;
}

#endif

#ifdef HALO_GUIDE
/* ---------- Profiles drawn on the overlay (menu_profiles.c): the same
list, rows and card as the widgets' */

void game_report_utf8(const unsigned short *name, int length, char *text, int size);

void pc_menu_profiles_open(void)
{
	long active = player_ui_get_active_player_profile_index(0);
	short index;

	profile_list_read(TRUE);
	if (active == NONE)
		active = player_ui_get_player1_last_used_profile_index();
	profile_list.chosen = 0;
	profile_list.to_delete = NONE;
	profile_list.list = NULL;
	for (index = 0; index < profile_list.count; index++)
	{
		if (profile_list.indices[index] == active)
			profile_list.chosen = index;
	}
}

/* the rows: the profiles, Create New Profile, and DELTA (where it shows);
the profiles read again first when they changed */
short pc_menu_profiles_items(void)
{
	profile_list_read(FALSE);
	return profile_list_items();
}

short pc_menu_profiles_chosen(void)
{
	return profile_list.chosen;
}

void pc_menu_profiles_choose(short item)
{
	profile_list.chosen = (short)PIN(item, 0, profile_list_items() - 1);
}

/* a row's text, in UTF-8 */
void pc_menu_profiles_row(short item, char *text, int size)
{
	wchar_t wide[ROW_TEXT_LENGTH + 1];
	short first = profile_list.first;

	profile_list.first = 0;
	memset(wide, 0, sizeof(wide));
	profile_row_text(item, wide);
	profile_list.first = first;
	game_report_utf8((unsigned short const *)wide, ROW_TEXT_LENGTH, text, size);
}

/* the card of the row chosen */
void pc_menu_profiles_card(struct menu_profile_card *card)
{
	short chosen = profile_list.chosen;

	memset(card, 0, sizeof(*card));
	card->color = NONE;
	card->level = NONE;
	card->difficulty = NONE;
	card->kind = chosen < profile_list.count ? _menu_profile_row_profile :
		chosen == profile_list.count ? _menu_profile_row_new : _menu_profile_row_delta;
	if (card->kind == _menu_profile_row_profile)
	{
		struct player_profile *profile = &profile_list.profiles[chosen];
		short level, difficulty;

		game_report_utf8((unsigned short const *)profile->player_name, MAXIMUM_PLAYER_PROFILE_NAME_LENGTH, card->name,
			sizeof(card->name));
		card->color = (short)PIN(profile->primary_color_index, 0, COLOR_COUNT - 1);
		card->level = (short)PIN(profile->last_single_player_map_played, 0, NUMBER_OF_SINGLE_PLAYER_LEVELS - 1);
		card->inverted = profile->controller_settings.invert_look != 0;
		player_profile_get_highest_completed_solo_level(profile, &level, &difficulty);
		if (level != NONE)
			card->difficulty = difficulty;
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
		if (!profile_screen_delta_line(card->delta_line, sizeof(card->delta_line)))
			card->delta_line[0] = 0;
#endif
	}
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	else if (card->kind == _menu_profile_row_delta)
	{
		struct profile_line lines[8];
		short count = profile_screen_summary(lines, NUMBEROF(lines)), index;

		/* (the Spartan of player 1's profile; none chosen yet, the first's,
		as the widgets' picture kept the last profile's) */
		if (player_ui_get_active_player_profile_index(0) != NONE)
		{
			struct player_profile active;

			player_ui_get_active_player_profile(0, &active);
			card->color = (short)PIN(active.primary_color_index, 0, COLOR_COUNT - 1);
		}
		else
			card->color = profile_list.count ? (short)PIN(profile_list.profiles[0].primary_color_index, 0, COLOR_COUNT - 1) : 0;
		for (index = 0; index < count; index++)
		{
			char const *label, *value;

			if (lines[index].style == _profile_line_title)
			{
				snprintf(card->delta_title, sizeof(card->delta_title), "%s", lines[index].text);
				continue;
			}
			if (card->delta_rows >= MENU_PROFILE_DELTA_ROWS)
				break;
			delta_split(lines[index].text, &label, &value);
			snprintf(card->delta_label[card->delta_rows], sizeof(card->delta_label[0]), "%s", label);
			snprintf(card->delta_value[card->delta_rows], sizeof(card->delta_value[0]), "%s", value);
			card->delta_rows++;
		}
	}
#endif
}

/* the profile chosen made player 1's ("profile manager select"); FALSE
for a row that isn't one */
boolean pc_menu_profiles_select(short controller)
{
	return profile_choose(controller);
}

/* "request del player profile" and "final del player profile" for the row
chosen, and the question's CANCEL */
boolean pc_menu_profiles_delete_request(void)
{
	return profile_delete_request();
}

boolean pc_menu_profiles_delete(void)
{
	return profile_delete();
}

void pc_menu_profiles_delete_cancel(void)
{
	profile_list.to_delete = NONE;
}

/* the DELTA row's A: Delta Profile's screen over the main menu, as the
row's widget opened it; Profiles comes back when it closes */
boolean pc_menu_profiles_delta_open(void)
{
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	if (!profile_list_delta_row())
		return FALSE;
	delta_menus.from_online_games = FALSE;
	delta_menus.section = 0;
	profile_screen_refresh();
	/* (on the overlay too, menu_delta_profile.c, and PROFILES back after
	it; else its widgets) */
	return menu_screens_open_in_place_of(DELTA_PROFILE_SCREEN_NAME) || menu_screens_open_widget(DELTA_PROFILE_SCREEN_NAME);
#else
	return FALSE;
#endif
}
#endif

/* ---------- public code */

boolean pc_menu_event_function_invoke(
	struct widget_instance *widget,
	struct event_record *event,
	long function_index,
	boolean *widget_deleted)
{
	short controller = event_controller(widget, event);

	switch (function_index)
	{
	case _pc_menu_function_quit_game:
		platform_request_quit();
		return TRUE;
	case _pc_menu_function_setting_load:
		return setting_load(widget);
	case _pc_menu_function_setting_save:
		return setting_save(widget);
	}
	{
		char const *name = pc_menu_function_name(function_index);

		if (!name)
			return FALSE;
		if (!strcmp(name, "main menu quit game"))
		{
			platform_request_quit();
		}
		else if (!strcmp(name, "profile set edit begin"))
		{
			return pc_menu_profile_edit_begin();
		}
		/* (the press posted is the controller's that chose the button: a
		split screen player's LEAVE is theirs) */
		else if (!strcmp(name, "mouse emit accept event"))
		{
			event_manager_post_button(controller, BUTTON_A);
		}
		else if (!strcmp(name, "mouse emit back event"))
		{
			event_manager_post_button(controller, BUTTON_B);
		}
		else if (!strcmp(name, "mouse emit x event"))
		{
			event_manager_post_button(controller, BUTTON_X);
		}
		else if (!strcmp(name, "emit custom activation event"))
		{
			struct widget_instance *top = widget;

			while (top->parent)
				top = top->parent;
			boolean deleted;

			ui_widget_port_dispatch_event(top, EVENT_CUSTOM_ACTIVATION, event_controller(widget, event), &deleted);
			if (deleted)
				*widget_deleted = TRUE;
		}
		else if (!strcmp(name, "mp type set mode"))
		{
			lan_mode = strstr(widget->name, "_lan_") != NULL;
			multiplayer_mode_set(widget);
			/* (Create's: the map list only for a game made, "join controller
			to mp game" before; it fails with the game's port in use, by
			another copy of the game) */
			if ((multiplayer.mode == _multiplayer_mode_host_internet ||
				multiplayer.mode == _multiplayer_mode_host_lan) && !global_network_game_server_get())
			{
				platform_log("menus: the game could not be made (is its port in use?)");
				return campaign_fail();
			}
		}
		else if (!strcmp(name, "gamespy screen init"))
		{
			return browser_initialize(widget, event, widget_deleted);
		}
		else if (!strcmp(name, "gamespy select item") || !strcmp(name, "gamespy select button"))
		{
			return browser_select(widget, event, controller, widget_deleted);
		}
		else if (!strcmp(name, "gamespy select header") && multiplayer.mode == _multiplayer_mode_server_browser)
		{
			return lobby_browser_sort_select(widget);
		}
		else if (!strcmp(name, "gamespy back handler") && text_field_editing(NULL))
		{
			text_field_end(FALSE);
		}
		else if (!strcmp(name, "port host init"))
		{
			return host_initialize(widget);
		}
		else if (!strcmp(name, "port host row a"))
		{
			return host_row_a(widget, widget_deleted);
		}
		else if (!strcmp(name, "port host row left") || !strcmp(name, "port host row right"))
		{
			return host_row_change(widget, (short)(!strcmp(name, "port host row left") ? -1 : 1));
		}
		else if (!strcmp(name, "port host defaults"))
		{
			return host_defaults(widget);
		}
		else if (!strcmp(name, "port host edit"))
		{
			return host_edit(widget, widget_deleted);
		}
		else if (!strcmp(name, "port host back"))
		{
			return host_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "port host page previous") || !strcmp(name, "port host page next") ||
			!strcmp(name, "port host page"))
		{
			return host_page_open(widget,
				(short)(!strcmp(name, "port host page previous") ? -1 : !strcmp(name, "port host page next") ? 1 : 0),
				widget_deleted);
		}
		else if (!strcmp(name, "port setup edit"))
		{
			return gametype_setup_edit();
		}
		else if (!strcmp(name, "mp profile save changes"))
		{
			return ui_widget_port_gametype_save(widget, widget_deleted);
		}
		else if (!strcmp(name, "mp profile begin editing"))
		{
			return gametype_edit_begin();
		}
		else if (!strcmp(name, "request del playlist profile"))
		{
			return gametype_delete_request();
		}
		else if (!strcmp(name, "final del playlist profile"))
		{
			return gametype_delete_final();
		}
		else if (!strcmp(name, "mp profile init game engine"))
		{
			return gametype_engine_init(widget);
		}
		else if (!strcmp(name, "mp profile set game engine"))
		{
			return gametype_engine_set(widget);
		}
		else if (!strncmp(name, "mp profile init ", 16) || !strcmp(name, "mp prof init teamplay options") ||
			!strcmp(name, "mp prof init vehicle options"))
		{
			return gametype_options_init(widget);
		}
		else if ((!strncmp(name, "mp profile set ", 15) && strcmp(name, "mp profile set for game")) ||
			!strcmp(name, "mp prof save teamplay options") || !strcmp(name, "mp prof save vehicle options"))
		{
			return gametype_options_save(widget);
		}
		else if (!strcmp(name, "port lobby preview join"))
		{
			return preview_join(widget, controller, widget_deleted);
		}
		else if (!strcmp(name, "gamespy screen dispose"))
		{
			lobby_browser_end();
		}
		else if (!strcmp(name, "port pause end game"))
		{
			return pause_end_game();
		}
		else if (!strcmp(name, "port pause change teams"))
		{
			return pause_change_teams(widget);
		}
		else if (!strcmp(name, "port pause moderation"))
		{
			return pause_moderation();
		}
		else if (!strcmp(name, "port setup open"))
		{
			return pc_menu_setup_open();
		}
		else if (!strcmp(name, "port pause guide"))
		{
			return pause_guide(widget);
		}
		else if (!strcmp(name, "port about open"))
		{
			return about_open(widget);
		}
		else if (!strcmp(name, "port delta open"))
		{
			return delta_open(widget);
		}
		else if (!strcmp(name, "port pause controls"))
		{
			return controls_open(widget);
		}
#ifndef HALO_CONSOLE_NO_CONTROLS
		else if (!strcmp(name, "controller screen init"))
		{
			return controller_screen_init(widget);
		}
		else if (!strcmp(name, "controller screen defaults"))
		{
			return controller_screen_defaults(widget);
		}
		else if (!strcmp(name, "controller begin binding"))
		{
			return controller_capture_begin(widget);
		}
#endif
		else if (!strcmp(name, "player profile save changes"))
		{
			return profile_save_changes(widget, widget_deleted);
		}
		else if (!strcmp(name, "direct ip connect go"))
		{
#ifdef HALO_GAME_BROWSER
			/* (DIRECT IP's JOIN; else Direct Link's PASTE LINK) */
			if (widget->name && strstr(widget->name, "direct_ip"))
				return direct_ip_go(widget);
#endif
			return direct_link_from_clipboard();
		}
#ifdef HALO_GAME_BROWSER
		else if (!strcmp(name, "direct ip connect init"))
		{
			return direct_ip_initialize();
		}
		else if (!strcmp(name, "direct ip edit field"))
		{
			return direct_ip_edit(widget);
		}
#endif
		else if (!strcmp(name, "join controller to mp game"))
		{
			return multiplayer_host(widget, event, controller, widget_deleted);
		}
		else if (!strcmp(name, "mp level list initialize"))
		{
			return map_list_initialize(widget);
		}
		else if (!strcmp(name, "mp level select"))
		{
			return map_list_choose(widget, widget_deleted);
		}
		else if (!strcmp(name, "port map list back"))
		{
			return map_list_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "mp profiles list initialize"))
		{
			if (!strcmp(widget->name, "playlist_select_list"))
				return gametype_edit_list_initialize(widget);
			return gametype_list_initialize(widget);
		}
		else if (!strcmp(name, "mp profile set for game"))
		{
			return gametype_choose();
		}
		else if (!strcmp(name, "server settings init"))
		{
			return server_settings_initialize(widget);
		}
		else if (!strcmp(name, "ss edit server name"))
		{
			return server_name_edit(widget);
		}
		else if (!strcmp(name, "ss edit server password"))
		{
			return server_password_edit(widget);
		}
		else if (!strcmp(name, "port password init"))
		{
			return password_screen_initialize(widget);
		}
		else if (!strcmp(name, "port password edit"))
		{
			return password_screen_edit(widget, widget_deleted);
		}
		else if (!strcmp(name, "port password join"))
		{
			return password_screen_join(widget, widget_deleted);
		}
		else if (!strcmp(name, "port password back"))
		{
			return password_screen_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "ss copy invite"))
		{
			return invite_copy();
		}
		else if (!strcmp(name, "ss start game"))
		{
			return server_start();
		}
		else if (!strcmp(name, "single prev cl item activated"))
		{
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
			/* (Profiles' DELTA row: Delta Profile's screen) */
			if (profile_list_delta_chosen(widget))
				return delta_profile_open_from(widget, widget_deleted);
#endif
			item_activated(widget, event_controller(widget, event), widget_deleted);
		}
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
		else if (!strcmp(name, "port delta profile choose"))
		{
			return delta_profile_choose(widget, widget_deleted);
		}
		else if (!strcmp(name, "port delta profile back"))
		{
			delta_profile_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "port delta profile refresh"))
		{
			profile_screen_refresh();
		}
		else if (!strcmp(name, "port delta profile copies"))
		{
			if (delta_menus.section == 1)
				profile_screen_section_action(1);
		}
		else if (!strcmp(name, "port delta profile open"))
		{
			if (profile_screen_available())
				profile_screen_open(FALSE);
		}
#endif
		else if (!strcmp(name, "port settings save"))
		{
			settings_each(screen_of(widget), setting_changed_save_preset);
			settings_each(screen_of(widget), setting_changed_save_lighting);
			settings_each(screen_of(widget), setting_changed_save_others);
			platform_display_apply();
		}
		else if (!strcmp(name, "port settings defaults"))
		{
			struct widget_instance *list = views_list(screen_of(widget));

			if (list)
				settings_each_in_view(list, settings_view, setting_default_show);
			else
				settings_each(screen_of(widget), setting_default_show);
		}
		else if (!strcmp(name, "port settings views init"))
		{
			return settings_views_init(widget);
		}
		else if (!strcmp(name, "port settings view"))
		{
			return settings_view_open(widget);
		}
		else if (!strcmp(name, "port settings back"))
		{
			return settings_view_back(widget, widget_deleted);
		}
		else if (!strcmp(name, "port settings accept"))
		{
			return settings_accept(widget, widget_deleted);
		}
#ifdef MENU_INSTALL_UPDATE
		else if (!strcmp(name, "port update install"))
		{
			return install_update_begin(widget);
		}
#endif
		else if (!strcmp(name, "port controls init"))
		{
			return controls_page_init(widget);
		}
		else if (!strcmp(name, "port controls defaults"))
		{
			return controls_page_defaults(widget);
		}
		else if (!strcmp(name, "port controls accept"))
		{
			return controls_page_accept(widget);
		}
		else if (!strcmp(name, "port controls closed"))
		{
			return controls_page_closed();
		}
		else if (!strcmp(name, "controls screen init") || !strcmp(name, "controls screen defaults"))
		{
			return controls_load(!strcmp(name, "controls screen defaults"));
		}
		else if (!strcmp(name, "controls screen change set"))
		{
			return controls_save();
		}
		else if (!strcmp(name, "controls begin binding"))
		{
			return control_capture_begin(widget);
		}
		else if (!strcmp(name, "player profile list initialize"))
		{
			return profile_list_initialize(widget);
		}
		else if (!strcmp(name, "profile manager select"))
		{
			return profile_choose(controller);
		}
		else if (!strcmp(name, "port lobby open"))
		{
			return lobby_join_reset();
		}
		else if (!strcmp(name, "port lobby add player"))
		{
			return lobby_add_player();
		}
		else if (!strcmp(name, "port lobby join"))
		{
			return lobby_join_start(widget, controller, widget_deleted);
		}
		else if (!strcmp(name, "port lobby leave"))
		{
			return lobby_leave(widget, event, controller, widget_deleted);
		}
		else if (!strcmp(name, "port lobby player list initialize"))
		{
			return lobby_player_list_initialize(widget);
		}
		else if (!strcmp(name, "port lobby player choose"))
		{
			return lobby_player_choose();
		}
		else if (!strcmp(name, "port lobby preview add"))
		{
			return preview_add(widget, controller, widget_deleted);
		}
		else if (!strcmp(name, "port lobby preview leave"))
		{
			return preview_leave(controller);
		}
		else if (!strcmp(name, "port coop begin"))
		{
			return coop_begin(controller);
		}
		else if (!strcmp(name, "port coop player 2 list initialize"))
		{
			return coop_player2_list_initialize(widget);
		}
		else if (!strcmp(name, "port coop player 2"))
		{
			return coop_player2_choose(controller);
		}

		else if (!strcmp(name, "request del player profile"))
		{
			return profile_delete_request();
		}
		else if (!strcmp(name, "final del player profile"))
		{
			return profile_delete();
		}
		else if (!strcmp(name, "color picker menu initialize"))
		{
			return color_list_initialize(widget);
		}
		else if (!strcmp(name, "color picker select color"))
		{
			return color_choose();
		}
		else if (!strcmp(name, "controls binding slot"))
		{
			controls_screen.slot = (short)!controls_screen.slot;
		}
		else if (!strcmp(name, "campaign menu init"))
		{
			return campaign_menu_initialize(controller);
		}
		else if (!strcmp(name, "campaign menu continue"))
		{
			return campaign_continue(controller);
		}
		else if (!strcmp(name, "initialize sp level list solo"))
		{
			return level_list_initialize(widget, controller);
		}
		else if (!strcmp(name, "solo level set map"))
		{
			return level_choose(controller);
		}
		else if (!strcmp(name, "difficulty item select"))
		{
			return difficulty_start(sibling_index(widget), controller);
		}
		else if (!strcmp(name, "set difficulty"))
		{
			main_set_difficulty(PIN(difficulty_shown(widget), 0, 3));
		}
		else if (!strcmp(name, "load game menu init"))
		{
			return saved_game_list_initialize(widget, controller);
		}
		else if (!strcmp(name, "load game menu activated"))
		{
			return saved_game_continue(controller);
		}
		else if (!strcmp(name, "load game menu delete request"))
		{
			return saved_game_delete_request();
		}
		else if (!strcmp(name, "load game menu delete finish"))
		{
			return saved_game_delete(controller);
		}
		else if (!strcmp(name, "controls back handler") || !strcmp(name, "gamespy back handler") ||
			!strcmp(name, "gamespy dismiss error") || !strcmp(name, "gamespy dismiss filters"))
		{
			ui_widget_port_go_back(widget);
			*widget_deleted = TRUE;
		}
		return TRUE;
	}
}

void pc_menu_game_data_function_invoke(
	struct widget_instance *widget,
	long function)
{
	char const *name = pc_menu_game_data_input_name(function);

	if (!name)
		return;
	/* (a text field whose screen has gone: let go of; a map chooser's Search
	too) */
	if (text_field.row && system_milliseconds() - text_field_shown_time > 500)
		text_field_end(FALSE);
	if (map_view_typing && system_milliseconds() - map_view_typing_time > 500)
		map_view_let_go();
	if (!strcmp(name, "solo map list update"))
		level_list_update(widget);
	else if (!strcmp(name, "mp map list update"))
		map_list_update(widget);
	else if (!strcmp(name, "gt select list update"))
		gametype_list_update(widget);
	else if (!strcmp(name, "server settings update"))
		server_settings_update(widget);
	else if (!strcmp(name, "port password update"))
		password_screen_update(widget);
#ifdef HALO_GAME_BROWSER
	else if (!strcmp(name, "direct ip connect update"))
		direct_ip_update(widget);
#endif
	else if (!strcmp(name, "gamespy screen update"))
		browser_update(widget);
	else if (!strcmp(name, "gt edit list update"))
		gametype_edit_list_update(widget);
	else if (!strcmp(name, "get edit game settings name"))
		gametype_edit_name(widget);
	else if (!strcmp(name, "game settings lists text update"))
		gametype_option_help(widget);
	else if (!strcmp(name, "mp edit profile set rule text"))
		gametype_engine_name(widget);
	else if (!strcmp(name, "mp prof vehicles update"))
		vehicles_update(widget);
	else if (!strcmp(name, "port lobby preview update"))
		preview_update(widget);
	else if (!strcmp(name, "port lobby update"))
		lobby_update(widget);
	else if (!strcmp(name, "port settings help"))
	{
		/* (a screen of nested lists: the one open's rows; Resolution and
		Window Size are the screen's own) */
		if (views_list(widget) == widget)
			views_show(widget, settings_view);
		if (views_list(widget) != widget || !strcmp(settings_view, "main"))
			video_rows_show(widget);
		settings_help(widget);
	}
	else if (!strcmp(name, "port controls update"))
		controls_page_update(widget);
	else if (!strcmp(name, "controls update menu"))
		controls_update(widget);
#ifndef HALO_CONSOLE_NO_CONTROLS
	else if (!strcmp(name, "controller update menu"))
		controller_update(widget);
#endif
	else if (!strcmp(name, "color picker update"))
		color_list_update(widget);
	else if (!strcmp(name, "3wide player profile list update"))
		profile_list_update(widget);
#if defined(HALO_GAME_BROWSER) && !defined(HALO_CONSOLE_NO_DELTA_PROFILE)
	else if (!strcmp(name, "port delta profile update"))
		delta_profile_update(widget);
#endif
	else if (!strcmp(name, "load game list update"))
		saved_game_list_update(widget);
	else if (!strcmp(name, "port gamepad layout preview"))
		profile_gamepad_layout(widget);
	else if (!strcmp(name, "chupathingy settings picture"))
		chupathingy_settings_picture(widget);
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
	else if (!strcmp(name, "port duct tape logo"))
		duct_tape_logo_update(widget);
#endif
	else if (!strcmp(name, "port host update"))
		host_update(widget);
}

/* ---------- the Delta Guide's Workshop PLAY (guide_workshop.c): the item
handed to the menus' own flows, in each menu set, never a launch of its own.
A multiplayer item: Online Games' Create Game (its Y, browser_screen.c), the
item's maps first in the map list and its first map chosen (game type, game
setup and the lobby follow as ever; B goes back to Multiplayer, for System
Link or Split Screen). A campaign item: the campaign's level select, on the
item's first level, its levels first among the MCC rows (difficulty next).
In a game or a lobby, the menus' own question first (invite_prompt_ask, as
the lobby's MCC map switch asks): yes leaves it as the pause menu's QUIT or
the Multiplayer menu does, and the item is handed over once the main menu is
back. */

#if defined(HALO_GUIDE) && (!defined(HALO_MCC) || HALO_MCC)

#define XBOX_SOLO_LEVEL_SELECT "ui\\shell\\main_menu\\solo_level_select\\solo_level_select_screen"
#define GEARBOX_SOLO_LEVEL_SELECT "pc\\main_menu\\solo_level_select\\solo_level_select_screen"
/* (the screens the menus open the level select from, under the main menu:
the Xbox's and Chupathingy's CAMPAIGN, Gearbox's CAMPAIGN then NEW CAMPAIGN) */
#define XBOX_CAMPAIGN_PROFILE "ui\\shell\\main_menu\\load_campaign_player_profile"
#define GEARBOX_CAMPAIGN_MENU "pc\\main_menu\\campaign_select\\campaign_menu"
/* (Gearbox's menus are up: their level select is there, the Chupathingy
menus' not being the menus up) */
#define GEARBOX_MENUS_UP() (!pc_menus_chupathingy() && tag_loaded('DeLa', GEARBOX_SOLO_LEVEL_SELECT) != NONE)
/* (the longest wait for the main menu after leaving a game) */
#define WORKSHOP_PLAY_WAIT 60000
#define WORKSHOP_PLAY_SETTLE 500
/* (the longest wait for the screen opened to come up) */
#define WORKSHOP_PLAY_OPEN_WAIT 5000

enum
{
	_workshop_play_none,
	_workshop_play_asking,
	_workshop_play_waiting,
};

static struct
{
	short state;
	boolean campaign;
	char item[32];
	unsigned long time;
	/* when the main menu was first seen back (0: not yet) */
	unsigned long settled;
	/* the item's maps lead the lists (mcc_maps_set_first_item) while the
	screen opened, screen, is up or behind the one up */
	boolean pinned;
	long screen;
	/* (the screen up when it was opened, and when) */
	long from;
	unsigned long pinned_time;
} workshop_play;

void invite_prompt_ask(char const *title, char const *question, char const *detail,
	void (*answer_function)(boolean yes));
void ui_widget_port_quit_to_main_menu(void);
void ui_widget_port_end_network_game(void);
void ui_widget_port_campaign_solo(void);
long ui_widget_port_active_screen_tag(void);
boolean ui_widget_port_screen_shown_or_behind(long tag);
boolean ui_widget_port_open_screen(char const *name);
boolean browser_screen_create_game(void);
void main_screen_shell_load(void);
boolean ui_widget_port_history_set(long const *screens, short count, long opened);
long ui_widget_port_history_top(void);
char const *pc_menus_main_menu_name(void);

/* back from the screen PLAY opened goes where it goes from the menus'
own: its history made theirs, down to the main menu (never none, which
left the menus' world with no menu up: #1133). A screen of it not loaded:
the main menu alone */
static void workshop_play_history(long under)
{
	long screens[2];
	short count = 0;

	screens[count++] = tag_loaded('DeLa', pc_menus_main_menu_name());
	if (screens[0] == NONE)
		return;
	if (under != NONE && under != screens[0])
		screens[count++] = under;
	if (!ui_widget_port_history_set(screens, count, NONE))
		ui_widget_port_history_set(screens, 1, NONE);
}

/* a game under way, or a network game's lobby (hosted, or joined: a client
past searching for games) */
static boolean workshop_play_leaves_game(void)
{
	void *client = global_network_game_client_get();

	return !main_menu_is_active() || global_network_game_server_get() ||
		(client && network_game_client_get_state(client, NULL) != _client_state_searching);
}

/* the item's screen, at the main menu */
static boolean workshop_play_open(void)
{
	/* (Create Game, as Online Games' Y: the Multiplayer menu under it, then
	the main menu, as the menus' MULTIPLAYER leaves them. The list opens on
	the item's first map, which leads it: the map used last is left as it
	is) */
	if (!workshop_play.campaign)
	{
		if (!browser_screen_create_game())
			return FALSE;
		workshop_play_history(ui_widget_port_history_top());
		return TRUE;
	}
	/* (player 1's profile, as the level select needs one: the one used
	last, else the profile screen first, which makes one) */
	if (player_ui_get_active_player_profile_index(0) == NONE)
	{
		struct player_profile profile;
		long profile_index = player_ui_get_player1_last_used_profile_index();

		/* (none used last: the first there is, as Online Games takes) */
		if (profile_index == NONE || !TEST_FLAG(profile_index, _saved_game_file_index_valid_bit))
		{
			long profile_indices[MAXIMUM_PROFILES];
			word profile_count = NUMBEROF(profile_indices);

			player_profiles_enumerate_available_to_local_player_index(0, &profile_count, profile_indices, FALSE);
			profile_index = profile_count ? profile_indices[0] : NONE;
		}
		if (profile_index == NONE || !player_profile_get(profile_index, &profile))
		{
			if (!ui_widget_port_open_screen(GEARBOX_MENUS_UP() ? GEARBOX_CAMPAIGN_MENU :
				"ui\\shell\\main_menu\\player_profiles_select\\solo_game_player_profile_select_screen"))
			{
				return FALSE;
			}
			workshop_play_history(NONE);
			return TRUE;
		}
		player_ui_set_active_player_profile(0, profile_index, &profile);
	}
	ui_widget_port_campaign_solo();
	/* (Gearbox's menus' own, else the Xbox's: the Xbox's and Chupathingy's;
	under it the screen CAMPAIGN opens, then the main menu) */
	if (GEARBOX_MENUS_UP())
	{
		if (!ui_widget_port_open_screen(GEARBOX_SOLO_LEVEL_SELECT))
			return FALSE;
		workshop_play_history(tag_loaded('DeLa', GEARBOX_CAMPAIGN_MENU));
		return TRUE;
	}
	if (!ui_widget_port_open_screen(XBOX_SOLO_LEVEL_SELECT))
		return FALSE;
	workshop_play_history(tag_loaded('DeLa', XBOX_CAMPAIGN_PROFILE));
	return TRUE;
}

/* the item's maps lead the lists while the screen opened is up or behind
the one up (workshop_play_update lets them go) */
static void workshop_play_unpin(void)
{
	if (workshop_play.pinned)
		platform_log("Workshop: PLAY's item %s no longer leads the map lists", workshop_play.item);
	workshop_play.pinned = FALSE;
	workshop_play.screen = NONE;
	mcc_maps_set_first_item(NULL);
}

static boolean workshop_play_hand_over(void)
{
	/* (the screen opened is known once it is up, in place of the one up
	now: some open at once, some the next frame) */
	long from = ui_widget_port_active_screen_tag();

	mcc_maps_set_first_item(workshop_play.item);
	if (!workshop_play_open())
	{
		workshop_play_unpin();
		return FALSE;
	}
	workshop_play.screen = NONE;
	workshop_play.from = from;
	workshop_play.pinned_time = system_milliseconds();
	workshop_play.pinned = TRUE;
	return TRUE;
}

static void workshop_play_answer(boolean yes)
{
	if (!yes || workshop_play.state != _workshop_play_asking)
	{
		workshop_play.state = _workshop_play_none;
		return;
	}
	platform_log("Workshop: PLAY leaves the game for item %s", workshop_play.item);
	workshop_play.state = _workshop_play_waiting;
	workshop_play.time = system_milliseconds();
	workshop_play.settled = 0;
	if (main_menu_is_active())
	{
		/* (a lobby: ended as the Multiplayer menu ends one, the main menu again) */
		ui_widget_port_end_network_game();
		main_screen_shell_load();
	}
	else
		ui_widget_port_quit_to_main_menu();
}

/* PLAY: the item's maps (mcc_maps.c's catalog: mcc_maps\<item>\<map>) */
boolean pc_menu_workshop_play(char const *item, char const *title)
{
	char prefix[48];
	short index, count = mcc_maps_count(FALSE), campaign = 0, multiplayer = 0;

	snprintf(prefix, sizeof(prefix), MCC_MAPS_LEVEL_PREFIX "%s\\", item);
	for (index = 0; index < count; index++)
	{
		char const *name = mcc_maps_level_name(index);

		if (!name || _strnicmp(name, prefix, strlen(prefix)))
			continue;
		if (mcc_maps_campaign(index))
			campaign++;
		else
			multiplayer++;
	}
	if (!campaign && !multiplayer)
		return FALSE;
	/* (a campaign item's own levels lead: its multiplayer maps are extras) */
	workshop_play.campaign = campaign > 0;
	snprintf(workshop_play.item, sizeof(workshop_play.item), "%s", item);
	platform_log("Workshop: PLAY item %s: %s (%d campaign, %d multiplayer maps)", item,
		workshop_play.campaign ? "the level select" : "Create Game", campaign, multiplayer);
	if (workshop_play_leaves_game())
	{
		char question[64];
		void *server = global_network_game_server_get();

		snprintf(question, sizeof(question), "Leave this game to play %s?", title && *title ? title : "this item");
		workshop_play.state = _workshop_play_asking;
		invite_prompt_ask("PLAY", question, server && !network_game_is_splitscreen_local() ?
			"Your lobby closes for everyone in it." : "You leave the game you're in.", workshop_play_answer);
		return TRUE;
	}
	workshop_play.state = _workshop_play_none;
	return workshop_play_hand_over();
}

/* each frame (guide_workshop_update): once the main menu is back from the
game left, the item handed over */
void pc_menu_workshop_play_update(void)
{
	/* (the screen opened once it is up; let go once it is left, by back or
	a game started from it, or if it never came up) */
	if (workshop_play.pinned && workshop_play.state != _workshop_play_waiting)
	{
		long active = ui_widget_port_active_screen_tag();
		long root = tag_loaded('DeLa', pc_menus_main_menu_name());

		if (workshop_play.screen == NONE && active != NONE && active != workshop_play.from)
			workshop_play.screen = active;
		/* (kept through the screens after it, as the difficulty after the
		level select, and back again; let go at the main menu's own screen
		or once a game starts) */
		if (!main_menu_is_active() || (workshop_play.screen == NONE ?
			system_milliseconds() - workshop_play.pinned_time > WORKSHOP_PLAY_OPEN_WAIT :
			active != NONE && active == root))
		{
			workshop_play_unpin();
		}
		/* (a screen after the one opened: the item's levels lead again, and
		take the focus, when the player comes back to it) */
		else if (workshop_play.screen != NONE && active != NONE && active != workshop_play.screen)
			mcc_maps_set_first_item(workshop_play.item);
	}
	if (workshop_play.state != _workshop_play_waiting)
		return;
	if (system_milliseconds() - workshop_play.time > WORKSHOP_PLAY_WAIT)
	{
		platform_log("Workshop: PLAY gave up waiting for the main menu");
		workshop_play.state = _workshop_play_none;
		workshop_play_unpin();
		return;
	}
	if (workshop_play_leaves_game() || !ui_widgets_active())
	{
		workshop_play.settled = 0;
		return;
	}
	/* (the main menu settled a moment, and the buttons pressed meanwhile,
	the question's A among them, not taken by the screen opened) */
	if (!workshop_play.settled)
		workshop_play.settled = system_milliseconds() | 1;
	if (system_milliseconds() - workshop_play.settled < WORKSHOP_PLAY_SETTLE)
		return;
	event_manager_flush();
	workshop_play.state = _workshop_play_none;
	if (!workshop_play_hand_over())
		platform_log("Workshop: PLAY could not open the item's screen");
}

#endif
