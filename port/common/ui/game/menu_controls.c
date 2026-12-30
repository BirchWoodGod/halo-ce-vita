/*
MENU_CONTROLS.C

The Chupathingy menus' CONTROLS SETUP on the overlay (issue #1935), in
place of its page of widgets (tools/port_settings.py's CONTROLS_SCREEN,
chupathingy/settings_pages.xml) while display.menus_engine is "overlay".
SETTINGS' CONTROLS SETUP row opens it (and SETTINGS comes back after), and
so does the pause menu's CONTROLS (its function, "port pause controls",
edits player 1's profile for it when none is: menu_functions.c).

The same look as the settings pages (menu_screens.c draws their parts) and
the same rows as the widgets: DEVICE chooses the keyboard and mouse or the
controller. The keyboard and mouse's SHOW chooses a group of keys (each
action's two keys) or the mouse's settings; the controller's SHOW its
settings (BUTTON LAYOUT, then the profile's and config.toml's), its buttons
(each action's) or the gyroscope's settings.

The keys and the buttons are controls_screen.c's (the Xbox menus' Controls):
A on a key's row takes the next key or mouse button (Escape cancels, Delete
clears; left and right, or a click, pick which of its two), a key another
action has is swapped, never dropped, and the keys are written at once. A
on a button's row takes the next button (Start or Back cancel), shows the
swap, and A confirms it (B cancels), making the layout Custom. BUTTON
LAYOUT is put in force as it changes. Those stay when the page is left.

The settings' rows are the widgets' (their labels, values and helps), and
their values are chosen with left and right and written together by X
(ACCEPT), as the widgets' spinners wrote them ("port setting save"):
config.toml's, and the profile's into the profile being edited, which
SETTINGS' SAVE CHANGES saves, or this page when it edits the profile itself
(the pause menu's). Y shows the defaults of the device shown (the keys'
written at once, as a key set is; the layout's put in force); a setting of
config.toml's left at its default then follows the default again, as the
settings pages' DEFAULTS do. B cancels.

With Halo 2 and Halo 3 modes in the build, GAME (the first row) chooses whose
controls the page shows: Halo's (the page as it ever was, [controls] and the
profile's layout), Halo 2's or Halo 3's. A game's keys are its own table's
([controls_halo2], [controls_halo3]: a key changed there is that game's
alone, the rest follow Halo's), with its own actions under SHOW's DUAL WIELD;
its BUTTON LAYOUT is its own list (Halo 2's kept in config.toml, Halo 3's by
its own settings), and BUTTONS, Halo's custom layout, is Halo's alone. The
mouse's and the sticks' settings are the same in every game. The page opens
on the game being played; Halo 2's and Halo 3's own menus open it with
menu_controls_open (halo_menu_screens.h).
*/

#include "halo_console_features.h"
#include "halo_port_features.h"

#if defined(HALO_GUIDE) && !defined(HALO_CONSOLE_NO_CONTROLS)

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "input/input.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "saved games/player_profile.h"
#include "../../../linux/src/controller_layout.h"
#include "../../../linux/src/ui_overlay.h"
#include "halo_ui_pointer.h"
#include "halo_menu_screens.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char const *config_string(char const *name);
int config_setting_kind(char const *name);
int config_reset(char const *name);
void platform_log(char const *format, ...);
int platform_input_scheme(void);
int platform_gamepad_count(void);
boolean pc_menu_setting_text(char const *name, char *text, unsigned int size, boolean default_value);
boolean pc_menu_setting_write(char const *name, char const *value);
boolean pc_menu_controls_overlay_begin(void);
void pc_menu_controls_overlay_end(boolean accepted);

/* (controls_screen.c's keys and buttons) */
void controls_shared_begin(short local_player_index);
boolean controls_shared_poll(void);
boolean controls_shared_capturing(void);
short controls_shared_key_rows(short group);
char const *controls_shared_key_label(short group, short row);
void controls_shared_key_shown(short group, short row, short slot, char *text, size_t size);
short controls_shared_key_capture_slot(short group, short row);
void controls_shared_key_capture(short group, short row, short slot);
void controls_shared_keys_default(void);
void controls_shared_set_game(short game);
short controls_shared_button_preset(void);
void controls_shared_set_button_preset(short button_preset);
void controls_shared_button_label(short row, char *text, size_t size);
void controls_shared_button_shown(short row, char *text, size_t size);
boolean controls_shared_button_capture(short row);
short controls_shared_button_capture_state(void);
char const *controls_shared_pad_name(void);
void controls_shared_show_rebind(void);
void controls_shared_end(void);

/* ---------- constants */

enum
{
	SOUND_CURSOR = 1,
	SOUND_FORWARD = 2,
	SOUND_BACK = 3,
	SOUND_ERROR = 4,

	OPEN_SETTLE = 300,
	MAXIMUM_ROWS = 14,
	MAXIMUM_TARGETS = 20,
	BUTTON_ROWS = 10,
	KEY_BINDINGS = 2,
};

/* the look: the page of widgets' places (640 by 480), drawn as the
settings pages (menu_screens.c: Video Setup's spacing and help) */
#define ROWS_X 54.0f
#define ROWS_WIDTH 511.0f
#define ROWS_TOP 73.0f
#define ROW_SPACING 24.0f
#define ROW_HEIGHT 23.0f
#define TEXT_SIZE 19.5f
#define LABEL_X (ROWS_X + 14.0f)
/* a setting's value and its arrows; DEVICE's and SHOW's, wider; a key's
two, in columns, in the menus' small text */
#define VALUE_X 450.0f
#define VALUE_HALF 78.0f
#define CHOOSER_X 404.5f
#define CHOOSER_HALF 153.5f
#define KEY_X0 330.0f
#define KEY_X1 486.0f
#define KEY_WIDTH 148.0f
#define KEY_SIZE 16.8f
/* (a click from here on picks a key's second binding, as the widgets') */
#define KEY_SECOND_X 408.0f
#define HELP_X 68.0f
#define HELP_TOP 368.0f
#define HELP_SIZE 18.0f
#define PROMPT_Y 418.0f
#define PROMPT_TEXT 19.0f
/* the page of widgets' rows (tools/port_settings.py's, ce/...controls_setup.xml):
DEVICE's and SHOW's, a setting's, a button's and a key's (its label, then its
two bindings), and the help */
#define CONTROLS_WIDGETS "pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\controls_setup\\"
#define ROW_CHOOSER CONTROLS_WIDGETS "op_device"
#define ROW_SETTING CONTROLS_WIDGETS "op_mouse_sensitivity"
#define ROW_BUTTON CONTROLS_WIDGETS "op_button_1"
#define ROW_KEY CONTROLS_WIDGETS "op_command_1"
#define HELP_WIDGET CONTROLS_WIDGETS "help"
#define TITLE_PICTURE \
	"pc\\main_menu\\settings_select\\player_setup\\player_profile_edit\\controls_setup\\header_profile_controls_settings"

enum
{
	COLOR_LABEL = 0x2E8BFFFF,
	COLOR_LABEL_GLOW = 0x2E8BFF50,
	COLOR_LABEL_OFF = 0x4A6A9AFF,
	COLOR_VALUE = 0xE6EEF8FF,
	COLOR_VALUE_OFF = 0x8FA6C8FF,
	COLOR_HELP = 0xE6EEF8FF,
	/* (without the page of widgets' pictures: a row, the row chosen, and
	the shade over another game's menu under the page) */
	COLOR_ROW = 0x06122CB0,
	COLOR_ROW_LIT = 0x1C4F9AE0,
	COLOR_UNDER = 0x020814F2,
};

enum
{
	_device_keyboard_mouse,
	_device_gamepad,
	NUMBER_OF_DEVICES
};

/* the keyboard and mouse's SHOW: the key groups (controls_screen.c's), then
the mouse */
enum
{
	_group_movement,
	_group_weapons,
	_group_actions,
	/* (Halo 2's and Halo 3's own actions: with their game chosen only) */
	_group_game,
	_group_mouse,
	NUMBER_OF_GROUPS
};

/* the controller's SHOW */
enum
{
	_page_settings,
	_page_buttons,
#ifdef HALO_PORT_GYRO_AIM
	_page_gyro,
#endif
	NUMBER_OF_PAGES
};

static char const *const device_names[NUMBER_OF_DEVICES] = { "KEYBOARD/MOUSE", "GAMEPAD" };
static char const *const group_names[NUMBER_OF_GROUPS] = { "MOVEMENT", "WEAPONS", "ACTIONS", "DUAL WIELD", "MOUSE" };

/* GAME's: Halo, and with the modes in the build Halo 2 and Halo 3 (the
numbers halo2_mode_game gives) */
#ifdef HALO_HALO2
static short const game_numbers[] = { 0, 2, 3 };
static char const *const game_names[] = { "HALO", "HALO 2", "HALO 3" };
int halo2_mode_game(void);
void halo2_mode_controls_changed(void);
int config_write(char const *name, char const *value);
boolean h3_menu_button_layout(int set, int *preset);
#define NUMBER_OF_GAMES ((short)NUMBEROF(game_numbers))
#endif
static char const *const page_names[] =
{
	"SETTINGS", "BUTTONS",
#ifdef HALO_PORT_GYRO_AIM
	"GYRO",
#endif
};

/* ---------- the settings' rows: the page of widgets' (MOUSE_ROWS,
GAMEPAD_ROWS and GYRO_ROWS): their labels, helps and values, read and
written as its spinners' ("port setting load" and "port setting save":
config.toml's, or the profile's) */

enum
{
	_setting_mouse,
	_setting_gamepad,
	_setting_gyro,
};

struct setting
{
	short view;
	char const *label;
	/* config.toml's key, or "profile.<field>" */
	char const *key;
	char const *help;
	/* the values and their names ("true|false", "YES|NO"); "%25:200:5" a
	percent's, 25% to 200% in steps of 5, the value a fraction */
	char const *values;
	char const *names;
};

/* (the mouse's: 0.1 to 4 in steps of 0.05, as settings_rows.c has them) */
#define SENSITIVITIES \
	"0.1|0.15|0.2|0.25|0.3|0.35|0.4|0.45|0.5|0.55|0.6|0.65|0.7|0.75|0.8|0.85|0.9|0.95|1|1.05|1.1|" \
	"1.15|1.2|1.25|1.3|1.35|1.4|1.45|1.5|1.55|1.6|1.65|1.7|1.75|1.8|1.85|1.9|1.95|2|2.05|2.1|2.15|" \
	"2.2|2.25|2.3|2.35|2.4|2.45|2.5|2.55|2.6|2.65|2.7|2.75|2.8|2.85|2.9|2.95|3|3.05|3.1|3.15|3.2|" \
	"3.25|3.3|3.35|3.4|3.45|3.5|3.55|3.6|3.65|3.7|3.75|3.8|3.85|3.9|3.95|4"
#define ZOOM_SENSITIVITIES "%25:200:5"
#define GYRO_SENSITIVITIES "0.25|0.5|0.75|1|1.25|1.5|2|2.5|3|4|5|6|7|8|9|10"

static struct setting const settings[] =
{
	{ _setting_mouse, "HORIZONTAL SENSITIVITY", "input.mouse_sensitivity", "Adjust the horizontal look sensitivity.",
		SENSITIVITIES, SENSITIVITIES },
	{ _setting_mouse, "VERTICAL SENSITIVITY", "input.mouse_vertical_sensitivity", "Adjust the vertical look sensitivity.",
		"0|" SENSITIVITIES, "SAME|" SENSITIVITIES },
	{ _setting_mouse, "INVERT VERTICAL AXIS", "input.invert_mouse", "Moving the mouse forward looks down.", "true|false",
		"YES|NO" },
	{ _setting_mouse, "AIM ASSIST", "input.mouse_aim_assist", "Use controller aim assist with the mouse.", "true|false",
		"ON|OFF" },
	{ _setting_mouse, "ZOOM SENSITIVITY", "input.mouse_zoom_sensitivity", "How fast the mouse turns while zoomed in.",
		ZOOM_SENSITIVITIES, NULL },

	{ _setting_gamepad, "LOOK SENSITIVITY", "profile.look_sensitivity", "Adjust the look sensitivity.",
		"1|2|3|4|5|6|7|8|9|10", "1|2|3|4|5|6|7|8|9|10" },
	{ _setting_gamepad, "ZOOM SENSITIVITY", "input.stick_zoom_sensitivity", "How fast the stick turns while zoomed in.",
		ZOOM_SENSITIVITIES, NULL },
	{ _setting_gamepad, "INVERT LOOK", "profile.invert_look", "Pushing the right stick up looks down.", "true|false",
		"YES|NO" },
	{ _setting_gamepad, "INVERT FLIGHT", "profile.flight_inversion", "Pushing up flies down in flying vehicles.",
		"true|false", "YES|NO" },
	{ _setting_gamepad, "AUTO-CENTER LOOK", "profile.autocenter", "Level the view while walking.", "true|false",
		"YES|NO" },
	{ _setting_gamepad, "STICK LAYOUT", "profile.joystick_preset", "Change the thumbstick layout.", "0|1|2|3",
		"DEFAULT|SOUTHPAW|LEGACY|LEGACY SOUTHPAW" },
	{ _setting_gamepad, "VIBRATION", "profile.vibration", "Rumble the controller.", "true|false", "ON|OFF" },
	{ _setting_gamepad, "IN-GAME HELP", "profile.ingame_help", "Show control hints during play.", "true|false",
		"ON|OFF" },

#ifdef HALO_PORT_GYRO_AIM
	{ _setting_gyro, "GYRO AIM", "input.gyro_aim", "Turn the view with the gyroscope.", "true|false|zoom",
		"ON|OFF|ONLY ON ZOOM" },
	{ _setting_gyro, "HORIZONTAL SENSITIVITY", "input.gyro_sensitivity_horizontal",
		"How far the view turns left and right.", GYRO_SENSITIVITIES, GYRO_SENSITIVITIES },
	{ _setting_gyro, "VERTICAL SENSITIVITY", "input.gyro_sensitivity_vertical", "How far the view turns up and down.",
		GYRO_SENSITIVITIES, GYRO_SENSITIVITIES },
	{ _setting_gyro, "HORIZONTAL AXIS", "input.gyro_horizontal_axis", "Turn the controller, or tilt it like a wheel.",
		"yaw|roll", "YAW|ROLL" },
	{ _setting_gyro, "INVERT HORIZONTAL", "input.gyro_invert_horizontal", "Turning it right looks left.", "true|false",
		"YES|NO" },
	{ _setting_gyro, "INVERT VERTICAL", "input.gyro_invert_vertical", "Tilting it up looks down.", "true|false",
		"YES|NO" },
	{ _setting_gyro, "DEADZONE", "input.gyro_deadzone", "Ignore motion slower than this, in degrees a second.",
		"0|0.25|0.5|0.75|1|1.5|2|3|5|10", "OFF|0.25|0.5|0.75|1|1.5|2|3|5|10" },
#endif
};

#define SETTING_COUNT ((short)NUMBEROF(settings))

/* ---------- a view's rows */

enum
{
	_row_game,
	_row_device,
	_row_group,
	_row_page,
	_row_key,
	_row_layout,
	_row_setting,
	_row_button,
};

struct row
{
	short kind;
	/* a key's or a button's row (0 the first), a setting's index */
	short index;
};

struct target
{
	float x0, y0, x1, y1;
	short row;
	short button;
};

static struct
{
	/* GAME's choice (an index of game_numbers; 0, Halo's, without the modes) */
	short game;
	short device;
	short group;
	short page;
	short row;
	/* the binding of a key's row left and right choose */
	short slot;
	/* each setting's value: config.toml's (or the profile's) when the page
	opened, the one shown (-1: none of them, NONE: no such row here), and
	whether Y chose it */
	int loaded[NUMBEROF(settings)];
	int chosen[NUMBEROF(settings)];
	boolean defaulted[NUMBEROF(settings)];
	short target_count;
	struct target targets[MAXIMUM_TARGETS];
	short pointer_x, pointer_y;
} menu_controls;

/* ---------- the settings' values */

/* a percent range's first, last and step ("%25:200:5"): FALSE for a list */
static boolean percents(
	char const *list,
	int *first,
	int *last,
	int *step)
{
	return list[0] == '%' && sscanf(list + 1, "%d:%d:%d", first, last, step) == 3 && *step > 0 && *last >= *first;
}

/* the nth value of a setting (or with names its name) into text */
static boolean list_item(
	char const *list,
	int index,
	boolean name,
	char *text,
	size_t size)
{
	int first, last, step;

	if (index < 0)
		return FALSE;
	if (percents(list, &first, &last, &step))
	{
		int percent = first + index * step;

		if (percent > last)
			return FALSE;
		if (name)
			snprintf(text, size, "%d%%", percent);
		else
			snprintf(text, size, "%g", percent / 100.0);
		return TRUE;
	}
	while (list && index-- > 0)
	{
		list = strchr(list, '|');
		if (list)
			list++;
	}
	if (!list)
		return FALSE;
	snprintf(text, size, "%.*s", (int)strcspn(list, "|"), list);
	return TRUE;
}

static int list_count(
	char const *list)
{
	int count = 1, first, last, step;

	if (percents(list, &first, &last, &step))
		return (last - first) / step + 1;
	for (; *list; list++)
		count += *list == '|';
	return count;
}

static void setting_name(
	short setting,
	int index,
	char *text,
	size_t size)
{
	struct setting const *row = &settings[setting];

	if (!list_item(row->names ? row->names : row->values, index, row->names == NULL, text, size))
		snprintf(text, size, "-");
}

/* whether the setting has a row in this build (config.toml has its key) */
static boolean setting_shown(
	short setting)
{
	return !strncmp(settings[setting].key, "profile.", 8) || config_setting_kind(settings[setting].key) >= 0;
}

/* the index of its value now, or of its default (the same, else the
nearest number, as a spinner shows it); -1 none */
static int setting_index(
	short setting,
	boolean default_value)
{
	char current[64], value[64];
	int index, nearest = -1;
	double distance = 0.0, number;
	char *end;

	if (!pc_menu_setting_text(settings[setting].key, current, sizeof(current), default_value))
		return -1;
	number = strtod(current, &end);
	for (index = 0; list_item(settings[setting].values, index, FALSE, value, sizeof(value)); index++)
	{
		double gap;

		if (!_stricmp(value, current))
			return index;
		if (end == current || *end)
			continue;
		gap = atof(value) - number;
		if (gap < 0.0)
			gap = -gap;
		if (nearest < 0 || gap < distance)
		{
			nearest = index;
			distance = gap;
		}
	}
	return nearest;
}

static void stage_all(
	void)
{
	short setting;

	for (setting = 0; setting < SETTING_COUNT; setting++)
	{
		menu_controls.defaulted[setting] = FALSE;
		menu_controls.loaded[setting] = setting_shown(setting) ? setting_index(setting, FALSE) : NONE;
		menu_controls.chosen[setting] = menu_controls.loaded[setting];
	}
}

/* (the profile's, with no profile being edited: nothing to show) */
static boolean setting_usable(
	short setting)
{
	return menu_controls.chosen[setting] >= 0;
}

static void setting_step(
	short setting,
	short direction)
{
	int count = list_count(settings[setting].values);
	int *chosen = &menu_controls.chosen[setting];

	if (!setting_usable(setting))
	{
		ui_play_audio_feedback_sound(SOUND_ERROR);
		return;
	}
	*chosen = ((*chosen + direction) % count + count) % count;
	menu_controls.defaulted[setting] = FALSE;
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

static void setting_default(
	short setting)
{
	int value;

	if (!setting_shown(setting) || !setting_usable(setting))
		return;
	value = setting_index(setting, TRUE);
	if (value >= 0)
	{
		menu_controls.chosen[setting] = value;
		menu_controls.defaulted[setting] = TRUE;
	}
}

/* those changed written, as the spinners' OK wrote them: config.toml's
(one Y put back to its default following the default again, as the
settings pages' DEFAULTS do), the profile's into the profile being edited */
static void write_all(
	void)
{
	short setting;

	for (setting = 0; setting < SETTING_COUNT; setting++)
	{
		int chosen = menu_controls.chosen[setting];
		char value[64];

		if (chosen < 0 || chosen == menu_controls.loaded[setting] || !setting_shown(setting) ||
			!list_item(settings[setting].values, chosen, FALSE, value, sizeof(value)))
		{
			continue;
		}
		if (menu_controls.defaulted[setting] && strncmp(settings[setting].key, "profile.", 8) &&
			chosen == setting_index(setting, TRUE) && config_reset(settings[setting].key))
		{
			platform_log("menus: %s back to its default", settings[setting].key);
		}
		else if (pc_menu_setting_write(settings[setting].key, value))
			platform_log("menus: %s = %s", settings[setting].key, value);
		else
			platform_log("menus: could not set %s", settings[setting].key);
		menu_controls.loaded[setting] = chosen;
	}
}

/* ---------- the game chosen */

static short game_number(
	void)
{
#ifdef HALO_HALO2
	return game_numbers[menu_controls.game];
#else
	return 0;
#endif
}

/* whether SHOW has the group, or the page, for the game chosen: DUAL WIELD
in Halo 2's and Halo 3's alone, BUTTONS (Halo's custom layout) in Halo's */
static boolean group_shown(
	short group)
{
	return group != _group_game || game_number() != 0;
}

static boolean page_shown(
	short page)
{
	return page != _page_buttons || game_number() == 0;
}

/* a game's BUTTON LAYOUT: Halo's the profile's (controls_screen.c), Halo
2's its own five kept in config.toml, Halo 3's its own six, which its
settings keep (only while Halo 3 is the game being played: no row else) */
static boolean layout_shown(
	void)
{
#ifdef HALO_HALO2
	int preset;

	if (game_number() == 3)
		return h3_menu_button_layout(-1, &preset);
#endif
	return TRUE;
}

static char const *layout_title(
	void)
{
#ifdef HALO_HALO2
	int preset = 0;

	if (game_number() == 2)
	{
		preset = controller_layout_game_preset_named(2, config_string("controls_halo2.button_layout"));
		return controller_layout_game_preset_title(2, preset < 0 ? 0 : preset);
	}
	if (game_number() == 3)
	{
		h3_menu_button_layout(-1, &preset);
		return controller_layout_game_preset_title(3, preset);
	}
#endif
	return controller_layout_preset_title(controls_shared_button_preset());
}

/* the layout stepped (direction 0: the game's default), in force at once
as Halo's is */
static void layout_step(
	short direction)
{
#ifdef HALO_HALO2
	short game = game_number();

	if (game == 2 || game == 3)
	{
		int count = controller_layout_game_preset_count(game), preset = 0;

		if (game == 2)
			preset = controller_layout_game_preset_named(2, config_string("controls_halo2.button_layout"));
		else
			h3_menu_button_layout(-1, &preset);
		preset = direction ? ((preset < 0 ? 0 : preset) + direction + count) % count : 0;
		if (game == 3)
		{
			h3_menu_button_layout(preset, &preset);
			return;
		}
		if (preset == controller_layout_game_preset_named(2, config_string("controls_halo2.button_layout")))
			return;
		platform_log("menus: Halo 2's button layout %s (%s)", controller_layout_game_preset_title(2, preset),
			config_write("controls_halo2.button_layout", controller_layout_game_preset_title(2, preset)) ? "saved" : "not saved");
		/* (in force now when Halo 2 is the game being played) */
		if (halo2_mode_game() == 2)
		{
			controller_layout_set_game_preset(2, preset);
			halo2_mode_controls_changed();
		}
		return;
	}
#endif
	controls_shared_set_button_preset(direction ? (short)(controls_shared_button_preset() + direction) :
		_button_preset_standard);
}

static void game_set(
	short game)
{
#ifdef HALO_HALO2
	menu_controls.game = (short)((game % NUMBER_OF_GAMES + NUMBER_OF_GAMES) % NUMBER_OF_GAMES);
	controls_shared_set_game(game_number());
	if (!group_shown(menu_controls.group))
		menu_controls.group = _group_movement;
	if (!page_shown(menu_controls.page))
		menu_controls.page = _page_settings;
#else
	(void)game;
	menu_controls.game = 0;
#endif
}

/* ---------- the rows */

static short view_rows(
	struct row *rows)
{
	short count = 0, index, view = NONE;

#ifdef HALO_HALO2
	rows[count].kind = _row_game;
	rows[count++].index = 0;
#endif
	rows[count].kind = _row_device;
	rows[count++].index = 0;
	if (menu_controls.device == _device_keyboard_mouse)
	{
		rows[count].kind = _row_group;
		rows[count++].index = 0;
		if (menu_controls.group != _group_mouse)
		{
			short keys = controls_shared_key_rows(menu_controls.group);

			for (index = 0; index < keys && count < MAXIMUM_ROWS; index++)
			{
				rows[count].kind = _row_key;
				rows[count++].index = index;
			}
			return count;
		}
		view = _setting_mouse;
	}
	else
	{
		rows[count].kind = _row_page;
		rows[count++].index = 0;
		if (menu_controls.page == _page_buttons)
		{
			for (index = 0; index < BUTTON_ROWS && count < MAXIMUM_ROWS; index++)
			{
				rows[count].kind = _row_button;
				rows[count++].index = index;
			}
			return count;
		}
		if (menu_controls.page == _page_settings)
		{
			if (layout_shown())
			{
				rows[count].kind = _row_layout;
				rows[count++].index = 0;
			}
			view = _setting_gamepad;
		}
		else
			view = _setting_gyro;
	}
	for (index = 0; index < SETTING_COUNT && count < MAXIMUM_ROWS; index++)
	{
		if (settings[index].view == view && setting_shown(index))
		{
			rows[count].kind = _row_setting;
			rows[count++].index = index;
		}
	}
	return count;
}

static boolean row_now(
	struct row *row)
{
	struct row rows[MAXIMUM_ROWS];
	short count = view_rows(rows);

	if (menu_controls.row < 0 || menu_controls.row >= count)
		return FALSE;
	*row = rows[menu_controls.row];
	return TRUE;
}

/* left (-1) or right (1) on the row chosen */
static void step(
	short direction)
{
	struct row row;

	if (!row_now(&row))
		return;
	switch (row.kind)
	{
	case _row_game:
		game_set((short)(menu_controls.game + direction));
		break;
	case _row_device:
		menu_controls.device = (short)((menu_controls.device + direction + NUMBER_OF_DEVICES) % NUMBER_OF_DEVICES);
		break;
	case _row_group:
		do
			menu_controls.group = (short)((menu_controls.group + direction + NUMBER_OF_GROUPS) % NUMBER_OF_GROUPS);
		while (!group_shown(menu_controls.group));
		break;
	case _row_page:
		do
			menu_controls.page = (short)((menu_controls.page + direction + NUMBER_OF_PAGES) % NUMBER_OF_PAGES);
		while (!page_shown(menu_controls.page));
		break;
	case _row_key:
		menu_controls.slot = (short)(1 - menu_controls.slot);
		break;
	case _row_layout:
		/* (put in force at once, as the widgets' spinner did) */
		layout_step(direction);
		break;
	case _row_setting:
		setting_step(row.index, direction);
		return;
	default:
		return;
	}
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

/* A on the row chosen: a key or a button asked for */
static void change(
	void)
{
	struct row row;

	if (menu_screens_open_time() < OPEN_SETTLE || !row_now(&row))
		return;
	if (row.kind == _row_key)
	{
		controls_shared_key_capture(menu_controls.group, row.index, menu_controls.slot);
		ui_play_audio_feedback_sound(SOUND_FORWARD);
	}
	else if (row.kind == _row_button)
	{
		if (controls_shared_button_capture(row.index))
			ui_play_audio_feedback_sound(SOUND_FORWARD);
		else
			ui_play_audio_feedback_sound(SOUND_ERROR);
	}
}

/* Y: the device shown's defaults */
static void defaults(
	void)
{
	short setting;

	if (menu_controls.device == _device_keyboard_mouse)
		controls_shared_keys_default();
	else
		layout_step(0);
	for (setting = 0; setting < SETTING_COUNT; setting++)
	{
		if ((settings[setting].view == _setting_mouse) == (menu_controls.device == _device_keyboard_mouse))
			setting_default(setting);
	}
	ui_play_audio_feedback_sound(SOUND_CURSOR);
}

static void leave(
	boolean accepted)
{
	if (accepted)
		write_all();
	controls_shared_end();
	pc_menu_controls_overlay_end(accepted);
	ui_play_audio_feedback_sound(accepted ? SOUND_FORWARD : SOUND_BACK);
	menu_screens_close();
}

/* ---------- the screen */

/* what menu_controls_open asked the page to open on */
static struct
{
	boolean on;
	short game;
	short device;
	boolean mouse;
} open_request;

static void controls_open(
	void)
{
	char const *open = config_string("debug.menu_open");
	char const *view = strstr(open, "#view=");

	if (!pc_menu_controls_overlay_begin())
		platform_log("menus: CONTROLS SETUP with no profile to edit");
	controls_shared_begin(0);
	menu_controls.device = platform_input_scheme() == 0 ? _device_keyboard_mouse : _device_gamepad;
	menu_controls.group = _group_movement;
	menu_controls.page = _page_settings;
	menu_controls.row = 0;
	menu_controls.slot = 0;
	menu_controls.target_count = 0;
	menu_controls.game = 0;
#ifdef HALO_HALO2
	/* (the game being played's controls first; another game's menus ask
	for theirs, and the device: menu_controls_open) */
	{
		short game, wanted = (short)(open_request.on ? open_request.game : halo2_mode_game());
		char const *named = strstr(open, "#game=");

		if (!strncmp(open, "settings/controls", 17) && named && !open_request.on)
			wanted = (short)(!_strnicmp(named + 6, "halo3", 5) ? 3 : !_strnicmp(named + 6, "halo2", 5) ? 2 : 0);
		for (game = 0; game < NUMBER_OF_GAMES; game++)
		{
			if (game_numbers[game] == wanted)
				menu_controls.game = game;
		}
		controls_shared_set_game(game_number());
	}
#endif
	if (open_request.on && open_request.device >= 0 && open_request.device < NUMBER_OF_DEVICES)
		menu_controls.device = open_request.device;
	if (open_request.on && open_request.mouse && menu_controls.device == _device_keyboard_mouse)
		menu_controls.group = _group_mouse;
	open_request.on = FALSE;
	stage_all();
	/* (debug.menu_open's "settings/controls#view=<group or page>", and
	"#rebind": MELEE asked for, LT pressed, to look at them) */
	if (!strncmp(open, "settings/controls", 17) && (view || strstr(open, "#rebind")))
	{
		short index;

		for (index = 0; view && index < NUMBER_OF_GROUPS; index++)
		{
			if (!_strnicmp(view + 6, group_names[index], strlen(group_names[index])) && group_shown(index))
			{
				menu_controls.device = _device_keyboard_mouse;
				menu_controls.group = index;
			}
		}
		for (index = 0; view && index < NUMBER_OF_PAGES; index++)
		{
			if (!_strnicmp(view + 6, page_names[index], strlen(page_names[index])) && page_shown(index))
			{
				menu_controls.device = _device_gamepad;
				menu_controls.page = index;
			}
		}
		if (strstr(open, "#rebind") && page_shown(_page_buttons))
		{
			menu_controls.device = _device_gamepad;
			menu_controls.page = _page_buttons;
			menu_controls.row = 4;
			controls_shared_show_rebind();
		}
	}
}

/* each frame: a key or button asked for takes the input (and the frame it
was taken in, its key's) */
static boolean controls_process(
	void)
{
	boolean capturing = controls_shared_capturing();

	return controls_shared_poll() || capturing || controls_shared_capturing();
}

static void controls_press(
	short button)
{
	struct row rows[MAXIMUM_ROWS];
	short count = view_rows(rows);

	switch (button)
	{
	case _gamepad_analog_button_a:
	case _gamepad_binary_button_start:
		change();
		break;
	case _gamepad_analog_button_x:
		if (menu_screens_open_time() >= OPEN_SETTLE)
			leave(TRUE);
		break;
	case _gamepad_analog_button_b:
	case _gamepad_binary_button_back:
		leave(FALSE);
		break;
	case _gamepad_analog_button_y:
		defaults();
		break;
	case _gamepad_binary_button_dpad_up:
	case _gamepad_binary_button_dpad_down:
		if (count > 0)
		{
			menu_controls.row = (short)((menu_controls.row + (button == _gamepad_binary_button_dpad_up ? count - 1 : 1)) %
				count);
			ui_play_audio_feedback_sound(SOUND_CURSOR);
		}
		break;
	case _gamepad_binary_button_dpad_left:
		step(-1);
		break;
	case _gamepad_binary_button_dpad_right:
		step(1);
		break;
	/* (the bumpers too, on a key's row: its other key) */
	case _gamepad_analog_button_white:
	case _gamepad_analog_button_black:
		if (menu_controls.row < count && rows[menu_controls.row].kind == _row_key)
			step(button == _gamepad_analog_button_white ? -1 : 1);
		break;
	default:
		break;
	}
}

static void add_target(
	float x0,
	float y0,
	float x1,
	float y1,
	short row,
	short button)
{
	struct target *target;

	if (menu_controls.target_count >= MAXIMUM_TARGETS)
		return;
	target = &menu_controls.targets[menu_controls.target_count++];
	target->x0 = x0;
	target->y0 = y0;
	target->x1 = x1;
	target->y1 = y1;
	target->row = row;
	target->button = button;
}

static void controls_pointer(
	struct halo_ui_pointer const *pointer)
{
	short index;

	/* (a mouse button asked for is the key's: controls_process) */
	if (controls_shared_capturing())
		return;
	if (pointer->right_clicks)
	{
		controls_press(_gamepad_analog_button_b);
		return;
	}
	if (pointer->wheel_steps)
		controls_press(pointer->wheel_steps > 0 ? _gamepad_binary_button_dpad_up : _gamepad_binary_button_dpad_down);
	if (pointer->moved && !pointer->touch &&
		(pointer->x != menu_controls.pointer_x || pointer->y != menu_controls.pointer_y))
	{
		menu_controls.pointer_x = pointer->x;
		menu_controls.pointer_y = pointer->y;
		for (index = 0; index < menu_controls.target_count; index++)
		{
			struct target const *target = &menu_controls.targets[index];

			if (target->row != NONE && pointer->x >= target->x0 && pointer->x < target->x1 && pointer->y >= target->y0 &&
				pointer->y < target->y1 && menu_controls.row != target->row)
			{
				menu_controls.row = target->row;
				ui_play_audio_feedback_sound(SOUND_CURSOR);
				break;
			}
		}
	}
	if (!pointer->left_clicks)
		return;
	for (index = 0; index < menu_controls.target_count; index++)
	{
		struct target const *target = &menu_controls.targets[index];
		struct row row;

		if (pointer->click_x < target->x0 || pointer->click_x >= target->x1 || pointer->click_y < target->y0 ||
			pointer->click_y >= target->y1)
		{
			continue;
		}
		if (target->button != NONE)
		{
			controls_press(target->button);
			return;
		}
		/* (a click on a row: it is chosen; a key's binding or a button is
		asked for, a value steps, left of its middle back) */
		menu_controls.row = target->row;
		if (!row_now(&row))
			return;
		if (row.kind == _row_key)
		{
			if (pointer->click_x >= KEY_X0 - KEY_WIDTH * 0.5f)
				menu_controls.slot = pointer->click_x >= KEY_SECOND_X;
			change();
		}
		else if (row.kind == _row_button)
			change();
		else if (row.kind == _row_game || row.kind == _row_device || row.kind == _row_group || row.kind == _row_page)
		{
			if (pointer->click_x >= CHOOSER_X - CHOOSER_HALF - 12.0f)
				step(pointer->click_x < CHOOSER_X ? -1 : 1);
		}
		else if (pointer->click_x >= VALUE_X - VALUE_HALF - 12.0f)
			step(pointer->click_x < VALUE_X ? -1 : 1);
		return;
	}
}

/* ---------- drawing */

/* whether the page of widgets' rows are in the map loaded (the Chupathingy
menus' tags: not in another game's own menus, Halo 2's and Halo 3's, which
open this page over theirs) */
static boolean widgets_here(
	void)
{
	struct menu_widget_look look;

	return pc_menu_widget_look(ROW_CHOOSER, &look);
}

/* a row as the page of widgets had it; without its widgets, the same row
in the overlay's own text: the label, the value between its arrows, the row
chosen lit */
static void row_draw(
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
	boolean chooser = !strcmp(row_widget, ROW_CHOOSER);
	float middle = chooser ? CHOOSER_X : VALUE_X, half = chooser ? CHOOSER_HALF : VALUE_HALF;

	if (widgets_here())
	{
		menu_screens_row(row_widget, x, y, lit, label, label_color, value, value_color, arrows);
		return;
	}
	ui_overlay_rect(x, y, ROWS_WIDTH, ROW_HEIGHT, 5.0f, lit ? COLOR_ROW_LIT : COLOR_ROW);
	ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, LABEL_X, y + 1.5f, UI_ALIGN_LEFT, label_color ? label_color : COLOR_LABEL, label);
	if (!value || !value[0])
		return;
	ui_overlay_text(UI_FONT_MENU, menu_screens_fitted_size(UI_FONT_MENU, TEXT_SIZE, half * 2.0f - 28.0f, value), middle,
		y + 1.5f, UI_ALIGN_CENTER, value_color ? value_color : COLOR_VALUE, value);
	if (arrows)
	{
		ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, middle - half, y + 1.5f, UI_ALIGN_LEFT, COLOR_LABEL, "<");
		ui_overlay_text(UI_FONT_MENU, TEXT_SIZE, middle + half, y + 1.5f, UI_ALIGN_RIGHT, COLOR_LABEL, ">");
	}
}

static void render_row(
	struct row const *row,
	short index,
	float y,
	boolean lit)
{
	char label[64], value[64];

	switch (row->kind)
	{
#ifdef HALO_HALO2
	case _row_game:
		row_draw(ROW_CHOOSER, ROWS_X, y, lit, "GAME:", 0, game_names[menu_controls.game], 0, TRUE);
		break;
#endif
	case _row_device:
		row_draw(ROW_CHOOSER, ROWS_X, y, lit, "DEVICE:", 0, device_names[menu_controls.device], 0, TRUE);
		break;
	case _row_group:
		row_draw(ROW_CHOOSER, ROWS_X, y, lit, "SHOW:", 0, group_names[menu_controls.group], 0, TRUE);
		break;
	case _row_page:
		row_draw(ROW_CHOOSER, ROWS_X, y, lit, "SHOW:", 0, page_names[menu_controls.page], 0, TRUE);
		break;
	case _row_layout:
		row_draw(ROW_SETTING, ROWS_X, y, lit, "BUTTON LAYOUT:", 0, layout_title(), 0, TRUE);
		break;
	case _row_setting:
		snprintf(label, sizeof(label), "%s:", settings[row->index].label);
		setting_name(row->index, menu_controls.chosen[row->index], value, sizeof(value));
		row_draw(ROW_SETTING, ROWS_X, y, lit, label, setting_usable(row->index) ? 0 : COLOR_LABEL_OFF, value,
			setting_usable(row->index) ? 0 : COLOR_VALUE_OFF, setting_usable(row->index));
		break;
	case _row_button:
		controls_shared_button_label(row->index, label, sizeof(label));
		controls_shared_button_shown(row->index, value, sizeof(value));
		row_draw(ROW_BUTTON, ROWS_X, y, lit, label, 0, value, 0x2896FFFF, FALSE);
		break;
	case _row_key:
	{
		short capture = controls_shared_key_capture_slot(menu_controls.group, row->index), slot;

		row_draw(ROW_KEY, ROWS_X, y, lit, controls_shared_key_label(menu_controls.group, row->index), 0, NULL, 0,
			FALSE);
		for (slot = 0; slot < KEY_BINDINGS; slot++)
		{
			struct menu_widget_look look;
			char const *binding;
			char name[48], shown[64];
			short x, child_y;

			controls_shared_key_shown(menu_controls.group, row->index, slot, name, sizeof(name));
			if (capture == slot)
				snprintf(shown, sizeof(shown), "PRESS A KEY");
			else if (lit && menu_controls.slot == slot)
				snprintf(shown, sizeof(shown), "> %s <", name);
			else
				snprintf(shown, sizeof(shown), "%s", name);
			/* (the row's binding widgets, a column each) */
			if (!pc_menu_widget_child(ROW_KEY, (short)(1 + slot), &binding, &x, &child_y) ||
				!pc_menu_widget_look(binding, &look) || !menu_widget_text(&look, ROWS_X + x, y + child_y, 0, shown))
			{
				ui_overlay_text(UI_FONT_MENU_SMALL, menu_screens_fitted_size(UI_FONT_MENU_SMALL, KEY_SIZE, KEY_WIDTH, shown),
					slot ? KEY_X1 : KEY_X0, y + (ROW_HEIGHT - KEY_SIZE) * 0.5f + 0.5f, UI_ALIGN_CENTER, COLOR_LABEL, shown);
			}
		}
		break;
	}
	}
	add_target(ROWS_X, y, ROWS_X + ROWS_WIDTH, y + ROW_HEIGHT, index, NONE);
}

/* the help of the row chosen (a button's: its line starts with the button,
drawn as the device used last names it) */
static void render_help(
	struct row const *row)
{
	char const *help = NULL;
	short capture = controls_shared_button_capture_state();

	switch (row->kind)
	{
	case _row_game:
		help = "Choose the game these controls are for.";
		break;
	case _row_device:
		help = "Choose the keyboard and mouse, or a controller.";
		break;
	case _row_group:
		help = "Choose a group of keys, or the mouse.";
		break;
	case _row_page:
#ifdef HALO_PORT_GYRO_AIM
		help = game_number() ? "Choose the controller's settings or gyro." : "Choose the controller's settings, buttons or gyro.";
#else
		help = "Choose the controller's settings or buttons.";
#endif
		break;
	case _row_key:
		if (controls_shared_capturing())
			help = "Press a key or mouse button. Esc cancels, Del clears.";
		else
		{
			struct menu_widget_look look;
			float width = ui_overlay_button(UI_BUTTON_A, UI_PROMPT_BUTTON_SIZE * 0.9f, HELP_X, HELP_TOP + 1.0f, 0xFFFFFFFF);

			if (!pc_menu_widget_look(HELP_WIDGET, &look) ||
				!menu_widget_text(&look, width + 4.0f, 0.0f, 0, "changes a key. Left and right pick which."))
			{
				ui_overlay_text(UI_FONT_MENU, HELP_SIZE, HELP_X + width + 4.0f, HELP_TOP, UI_ALIGN_LEFT, COLOR_HELP,
					"changes a key. Left and right pick which.");
			}
			return;
		}
		break;
	case _row_layout:
		if (game_number() == 0 && controls_shared_button_preset() == _button_preset_bumper_jumper)
			help = "Jump with the left bumper.";
		else
			help = controls_shared_pad_name() ? controls_shared_pad_name() : "No controller connected.";
		break;
	case _row_button:
		if (capture == 1)
			help = "Press a button. Start or Back cancels.";
		else if (capture == 2)
			help = "A confirms, B cancels.";
		else
			help = controls_shared_pad_name() ? "A changes the button." : "Connect a controller to change buttons.";
		break;
	case _row_setting:
		help = settings[row->index].help;
		break;
	}
	if (widgets_here())
		menu_screens_help_widget(HELP_WIDGET, help, 0);
	else if (help && *help)
		ui_overlay_text(UI_FONT_MENU, HELP_SIZE, HELP_X, HELP_TOP, UI_ALIGN_LEFT, COLOR_HELP, help);
}

/* a prompt as the page of widgets had it: the button, then "=WORD"; its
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

extern struct menu_screen_class const menu_controls_screen;

static void controls_render(
	void)
{
	struct row rows[MAXIMUM_ROWS];
	short count = view_rows(rows), index, title_width, title_height;
	/* (more rows than the page of widgets had, GAME's among them: closer,
	to end above the help) */
	float x, spacing = count * ROW_SPACING > HELP_TOP - 6.0f - ROWS_TOP ? (HELP_TOP - 6.0f - ROWS_TOP) / count : ROW_SPACING;

	menu_controls.target_count = 0;
	if (menu_controls.row >= count)
		menu_controls.row = (short)(count ? count - 1 : 0);
	/* (the title the page of widgets has: its picture, else in the
	settings pages' letters) */
	/* (over another game's own menu: that menu shaded out under the page) */
	if (!widgets_here())
		ui_overlay_rect(-400.0f, -200.0f, 1440.0f, 880.0f, 0.0f, COLOR_UNDER);
	if (!menu_screens_widget_frame(menu_controls_screen.tag_name))
	{
		menu_screens_page_frame(menu_picture_size(TITLE_PICTURE, 0, &title_width, &title_height) ? NULL : "CONTROLS SETUP");
		menu_picture(TITLE_PICTURE, 0, 35.0f, 11.0f, 605.0f, 0.0f, 0xFFFFFFFF);
	}
	/* (the row chosen drawn after the others, its frame on top of the next
	row's picture: menu_screens.c's rows) */
	for (index = 0; index < count; index++)
	{
		if (index != menu_controls.row)
			render_row(&rows[index], index, ROWS_TOP + index * spacing, FALSE);
	}
	if (menu_controls.row < count)
		render_row(&rows[menu_controls.row], menu_controls.row, ROWS_TOP + menu_controls.row * spacing, TRUE);
	if (menu_controls.row < count)
		render_help(&rows[menu_controls.row]);
	/* the prompts, where the page of widgets had them */
	{
		char const *const words[4] = { "defaults", "accept", "cancel", "change" };
		short const buttons[4] =
			{ _gamepad_analog_button_y, _gamepad_analog_button_x, _gamepad_analog_button_b, _gamepad_analog_button_a };
		float places[4][4];

		if (menu_screens_prompts(menu_controls_screen.tag_name, words, 4, places))
		{
			for (index = 0; index < 4; index++)
			{
				if (places[index][2] > places[index][0])
					add_target(places[index][0] - 2.0f, places[index][1], places[index][2] + 2.0f, places[index][3], NONE,
						buttons[index]);
			}
		}
		else
		{
			prompt(UI_BUTTON_Y, _gamepad_analog_button_y, "DEFAULTS", 17.0f);
			x = 181.0f;
			x += prompt(UI_BUTTON_X, _gamepad_analog_button_x, "ACCEPT", x) + 22.0f;
			x = MAX(x, 320.0f);
			x += prompt(UI_BUTTON_B, _gamepad_analog_button_b, "CANCEL", x) + 22.0f;
			prompt(UI_BUTTON_A, _gamepad_analog_button_a, "CHANGE", MAX(x, 473.0f));
		}
	}
}

/* the page opened by code over another game's own menus (Halo 2's and Halo
3's settings rows): on a game's controls (0 Halo's, 2, 3) and a device (0
the keyboard and mouse, 1 the controller, -1 the one used last), the
keyboard and mouse's on its MOUSE settings if asked. FALSE without the
overlay */
boolean menu_controls_open(
	int game,
	int device,
	boolean mouse_settings)
{
	open_request.on = TRUE;
	open_request.game = (short)game;
	open_request.device = (short)device;
	open_request.mouse = mouse_settings;
	if (menu_screens_open_class(&menu_controls_screen))
		return TRUE;
	open_request.on = FALSE;
	return FALSE;
}

boolean menu_controls_up(
	void)
{
	return menu_screens_class_up(&menu_controls_screen);
}

struct menu_screen_class const menu_controls_screen =
{
	"pc\\chupathingy\\settings\\controls_setup_screen",
	"settings/controls",
	FALSE,
	controls_open,
	controls_press,
	controls_pointer,
	controls_render,
	NULL,
	controls_process,
};

#endif
