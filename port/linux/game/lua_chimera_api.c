/*
LUA_CHIMERA_API.C

Chimera's Lua API, for mods' scripts written for it (lua_scripting.c loads
them): the functions a script calls, the variables it reads and the
callbacks it sets, with Chimera's names, arguments, results and order, so
that a script behaves as it does under Chimera.

Adapted from Chimera (github.com/SnowyMouse/chimera, by Snowy Mouse, its
current developers Aerocatia and Cambidd, and its contributors), its
src/chimera/lua: lua_callback.cpp (set_callback, the callbacks and their
priorities, the command and rcon message callbacks' block, the precamera
callback's camera, by JerryBrick), lua_game.cpp (console_out,
execute_script, get_tag, get_object, get_player, get_dynamic_player,
spawn_object, delete_object, ticks, tick_rate, get_global, set_global,
set_timer, stop_timer, and the timers' checks from lua_callback.cpp and
lua_script.cpp), lua_io.cpp (read_* and write_*,
read_bit, write_bit, read_string8, write_string8), lua_script.cpp (running
a script and its version check), lua_variables.cpp (the script's
variables, by JerryBrick), lua_filesystem.cpp (the file functions, by
JerryBrick, MangoFizz and Aerocatia) and src/chimera/halo_data/map.cpp
(map_is_protected, by Snowy Mouse (as Kavawuvi) and JerryBrick), each GPL-3.0-only. Rewritten in C for this game: memory goes
through Twiddlings (lua_twiddlings.c), never to an address as given, and
what the game does not do yet is logged once and answered with nil.

A map's own script is found as lua_script.cpp's load_map_script finds it
(by JerryBrick and Aerocatia): lua_chimera_api_embedded_script.

SPDX-FileCopyrightText: Snowy Mouse and the Chimera contributors
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-only
*/

#ifdef HALO_LUA

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include "cache/cache_files.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "hs/hs.h"
#include "interface/ui_widget.h"
#include "interface/ui_widget_definitions.h"
#include "interface/hud_messaging.h"
#include "main/console.h"
#include "main/main.h"
#include "memory/data.h"
#include "networking/network_game_globals.h"
#include "objects/objects.h"
#include "../src/port_config.h"

#include "lua_internal.h"
#include "lua_opensauce.h"
#include "lua_twiddlings.h"
#include "script_rcon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

/* (no Chimera build: scripts that compare it see none) */
#define LUA_CHIMERA_BUILD 0
#define LUA_CHIMERA_FULL_BUILD "Chupathingy"

/* get_tag gave 0 for a tag that is not there until Chimera's API 2.050
(the API it took from its -5xx builds, which scripts asking for 2.042, as
SPV3's do, were written for); nil from then on */
#define LUA_CHIMERA_GET_TAG_NIL_VERSION 2.050

/* Chimera's minimum timer interval (milliseconds) and tick rate
(lua_game.cpp) */
#define LUA_MINIMUM_TIMER_INTERVAL 0.1
#define LUA_MINIMUM_TICK_RATE 0.01
/* a timer's calls in one check at most: a pause (a map loading) owes a
fast timer thousands, which are let go */
#define LUA_MAXIMUM_TIMER_CALLS 100
/* Chimera's timers' arguments as they were before its API 2.03: text */
#define LUA_TIMER_TYPED_ARGUMENTS_VERSION 2.03

/* a tag's path at most, and Halo PC's tag index's instance: its group and
its path's address */
#define LUA_TAG_PATH_LENGTH 256
#define LUA_TAG_INSTANCE_GROUP_OFFSET 0x0
#define LUA_TAG_INSTANCE_NAME_OFFSET 0x10
/* a sandboxed script's (a map's own) wait between two load_ui_widget calls
that open a widget (ticks), and the widgets it may not open: the
stock menus (the main menu, pause, settings, controls, quitting are all
under ui\shell\) */
#define LUA_SANDBOX_WIDGET_INTERVAL_TICKS (2 * TICKS_PER_SECOND)
#define LUA_SANDBOX_WIDGET_REFUSED_PREFIX "ui\\shell\\"

/* the largest file read_file reads, and the most a script's data folder
holds (write_file) */
#define LUA_MAXIMUM_READ_FILE (16u * 1024u * 1024u)
#define LUA_MAXIMUM_DATA_FOLDER (64u * 1024u * 1024u)
/* ... how deep its folders go, and how many files and folders it holds */
#define LUA_MAXIMUM_DATA_DEPTH 16
#define LUA_MAXIMUM_DATA_ENTRIES 10000
/* Halo PC's scenario: its structure BSPs block, and each one's BSP tag's
handle (map.cpp) */
#define LUA_SCENARIO_BSPS_OFFSET 0x5A4
#define LUA_SCENARIO_BSP_SIZE 0x20
#define LUA_SCENARIO_BSP_TAG_INDEX_OFFSET 0x1C
#define LUA_MAXIMUM_SCENARIO_BSPS 32

/* ---------- globals */

extern struct game_variant game_variant_global;

/* map_is_protected, found once a map (lua_chimera_api_map_changed) */
static struct
{
	boolean known;
	boolean protected_map;
} lua_map_protection;

/* the callbacks' names, as set_callback takes them (an underscore is a
space: "map_load" is "map load") */
static char const *const lua_callback_names[number_of_lua_callbacks] =
{
	"command",
	"frame",
	"preframe",
	"map load",
	"map preload",
	"precamera",
	"rcon message",
	"spawn",
	"prespawn",
	"tick",
	"pretick",
	"unload",
};

/* the ones the game calls. The rest (map preload, spawn, prespawn) are
taken and logged once: Chimera takes them too and never calls them
(lua_callback.cpp's setup_callbacks), so a script waits on them in vain
there as well */
static boolean const lua_callback_called[number_of_lua_callbacks] =
{
	TRUE, TRUE, TRUE, TRUE, FALSE, TRUE, TRUE, FALSE, FALSE, TRUE, TRUE, TRUE,
};

/* ---------- private code */

static int lua_pcall_logged(
	lua_State *state,
	int arguments,
	int results,
	char const *where)
{
	int result = lua_script_pcall(state, arguments, results);

	if (result != LUA_OK)
		lua_log_error(state, where);
	return result;
}

static int lua_wrong_arguments(
	lua_State *state,
	char const *function)
{
	return luaL_error(state, "wrong number of arguments in %s", function);
}

/* a function of Chimera's API the game does not have yet: logged once, nil */
static int lua_unsupported(
	lua_State *state)
{
	char const *name = lua_tostring(state, lua_upvalueindex(1));
	char key[96];

	snprintf(key, sizeof(key), "function %s", name);
	lua_log_once(key, "%s: %s is not supported yet: it does nothing", lua_script_from_state(state)->name, name);
	lua_pushnil(state);
	return 1;
}

static void lua_register_unsupported(
	lua_State *state,
	char const *name)
{
	/* (unless the API has its own by that name now) */
	if (lua_getglobal(state, name) != LUA_TNIL)
	{
		lua_pop(state, 1);
		return;
	}
	lua_pop(state, 1);
	lua_pushstring(state, name);
	lua_pushcclosure(state, lua_unsupported, 1);
	lua_setglobal(state, name);
}

/* set_callback's name, with an underscore taken as a space */
static enum lua_callback lua_callback_from_name(
	char const *name)
{
	short callback;

	for (callback = 0; callback < number_of_lua_callbacks; callback++)
	{
		char const *expected = lua_callback_names[callback];
		short index;

		for (index = 0; expected[index] && name[index]; index++)
		{
			char character = name[index] == '_' ? ' ' : name[index];

			if (character != expected[index])
				break;
		}
		if (!expected[index] && !name[index])
			return (enum lua_callback)callback;
	}
	return number_of_lua_callbacks;
}

/* set_callback(callback, [function], [priority]): the function's name, ""
or none to clear it (lua_callback.cpp) */
static int lua_set_callback(
	lua_State *state)
{
	int arguments = lua_gettop(state);
	char const *callback_name;
	char const *function_name = "";
	enum lua_callback callback;
	enum lua_callback_priority priority = _lua_priority_default;
	struct lua_script *script = lua_script_from_state(state);

	if (arguments < 1 || arguments > 3)
		return lua_wrong_arguments(state, "set_callback");
	callback_name = luaL_checkstring(state, 1);
	if (arguments >= 2 && !lua_isnil(state, 2))
		function_name = luaL_checkstring(state, 2);
	if (arguments == 3)
	{
		char const *text = luaL_checkstring(state, 3);

		if (!strcmp(text, "before"))
			priority = _lua_priority_before;
		else if (!strcmp(text, "after"))
			priority = _lua_priority_after;
		else if (!strcmp(text, "final"))
			priority = _lua_priority_final;
	}
	callback = lua_callback_from_name(callback_name);
	if (callback == number_of_lua_callbacks)
		return luaL_error(state, "invalid callback %s", callback_name);
	if (function_name[0] && !lua_callback_called[callback])
	{
		char key[96];

		snprintf(key, sizeof(key), "callback %s", lua_callback_names[callback]);
		lua_log_once(key, "%s: the \"%s\" callback is never called (nor by Chimera)", script->name,
			lua_callback_names[callback]);
	}
	csstrncpy(script->callbacks[callback].function, function_name, LUA_FUNCTION_NAME_LENGTH - 1);
	script->callbacks[callback].function[LUA_FUNCTION_NAME_LENGTH - 1] = 0;
	script->callbacks[callback].priority = priority;
	return 0;
}

/* a value as console_out and hud_message print it */
static char const *lua_message_argument(
	lua_State *state,
	int argument)
{
	if (lua_isboolean(state, argument))
		return lua_toboolean(state, argument) ? "true" : "false";
	if (lua_isnil(state, argument))
		return "(nil)";
	return luaL_checkstring(state, argument);
}

/* console_out(message, [[alpha,] red, green, blue]) */
static int lua_console_out(
	lua_State *state)
{
	int arguments = lua_gettop(state);
	real_argb_color color = { 1.f, 1.f, 1.f, 1.f };
	char const *message;
	int offset = 0;

	if (arguments != 1 && arguments != 4 && arguments != 5)
		return lua_wrong_arguments(state, "console_out");
	message = lua_message_argument(state, 1);
	if (arguments >= 4)
	{
		if (arguments == 5)
		{
			color.alpha = (real)luaL_checknumber(state, 2);
			offset = 1;
		}
		color.red = (real)luaL_checknumber(state, offset + 2);
		color.green = (real)luaL_checknumber(state, offset + 3);
		color.blue = (real)luaL_checknumber(state, offset + 4);
	}
	lua_console_line(&color, message);
	return 0;
}

/* a sandboxed script's (a map's own) HUD lines in a second at most, so that
it can't push the game's own lines (kills, flags) off the HUD */
#define LUA_SANDBOX_HUD_LINES_PER_SECOND 4

/* each script's HUD lines this second (lua_hud_message) */
static struct
{
	long second;
	short lines;
} lua_hud_message_rate[LUA_MAXIMUM_SCRIPTS];

/* TRUE when a sandboxed script may print another HUD line this second */
static boolean lua_hud_message_allowed(
	lua_State *state)
{
	struct lua_script *script = lua_script_from_state(state);
	long slot = (long)(script - lua_scripts);
	long second = game_time_get() / TICKS_PER_SECOND;

	if (!script->sandbox || slot < 0 || slot >= LUA_MAXIMUM_SCRIPTS)
		return TRUE;
	if (lua_hud_message_rate[slot].second != second)
	{
		lua_hud_message_rate[slot].second = second;
		lua_hud_message_rate[slot].lines = 0;
	}
	if (lua_hud_message_rate[slot].lines >= LUA_SANDBOX_HUD_LINES_PER_SECOND)
	{
		lua_log_once("sandbox hud_message", "%s: hud_message: more than %d lines a second from a map's script; "
			"the rest are not shown", script->name, LUA_SANDBOX_HUD_LINES_PER_SECOND);
		return FALSE;
	}
	lua_hud_message_rate[slot].lines++;
	return TRUE;
}

/* hud_message(message): a line in the HUD's messages, where the game's own
go (hud_print_message), the first local player's as Chimera's is (its
hud_output_raw, output.cpp): the message's bytes as characters, the line as
long as the HUD's keeps. Chimera's lua_game.cpp, by JerryBrick */
static int lua_hud_message(
	lua_State *state)
{
	wchar_t text[HUD_MESSAGE_MAXIMUM_LENGTH + 1];
	char const *message;
	short local_player_index;
	long index;

	if (lua_gettop(state) != 1)
		return lua_wrong_arguments(state, "hud_message");
	message = lua_message_argument(state, 1);
	for (index = 0; message[index] && index < (long)NUMBEROF(text) - 1; index++)
		text[index] = (wchar_t)(unsigned char)message[index];
	text[index] = 0;
	if (!game_time_initialized() || !lua_hud_message_allowed(state))
		return 0;
	local_player_index = local_player_get_next(NONE);
	if (local_player_index != NONE)
		hud_print_message(local_player_index, text);
	return 0;
}

static int lua_console_is_open(
	lua_State *state)
{
	lua_pushboolean(state, console_is_active());
	return 1;
}

/* each script's last widget opened (a game tick), for a sandboxed script's
wait between two */
static long lua_load_ui_widget_ticks[LUA_MAXIMUM_SCRIPTS];

/* whether this script may open the widget now: a sandboxed script (a map's
own) never opens a stock menu, nor any while a menu is open for that
player, nor two within LUA_SANDBOX_WIDGET_INTERVAL_TICKS. Global scripts
may, as under Chimera */
static boolean lua_load_ui_widget_allowed(
	lua_State *state,
	char const *path,
	short local_player_index)
{
	struct lua_script *script = lua_script_from_state(state);
	long slot = (long)(script - lua_scripts);
	char const *reason = NULL;
	long now = game_time_initialized() ? game_time_get() : 0;

	if (!script->sandbox)
		return TRUE;
	if (!_strnicmp(path, LUA_SANDBOX_WIDGET_REFUSED_PREFIX, strlen(LUA_SANDBOX_WIDGET_REFUSED_PREFIX)))
		reason = "a stock menu";
	else if (ui_widgets_active_for_local_player(local_player_index))
		reason = "a menu already open";
	else if (slot >= 0 && slot < LUA_MAXIMUM_SCRIPTS && lua_load_ui_widget_ticks[slot] &&
		now >= lua_load_ui_widget_ticks[slot] && now - lua_load_ui_widget_ticks[slot] < LUA_SANDBOX_WIDGET_INTERVAL_TICKS)
	{
		reason = "too soon after the last";
	}
	if (reason)
	{
		char key[96];

		snprintf(key, sizeof(key), "sandbox load_ui_widget %s", reason);
		lua_log_once(key, "%s: load_ui_widget refused for a map's script: %s", script->name, reason);
		return FALSE;
	}
	if (slot >= 0 && slot < LUA_MAXIMUM_SCRIPTS)
		lua_load_ui_widget_ticks[slot] = now ? now : 1;
	return TRUE;
}

/* load_ui_widget(path or tag id): the menu widget opened, as Chimera's
(menu.cpp: its load_ui_widget, the game's function found by Sledmine) opens
it, for the first local player; TRUE when the map has that widget and it
opened.
Chimera's lua_game.cpp, by JerryBrick */
static int lua_load_ui_widget(
	lua_State *state)
{
	char path[LUA_TAG_PATH_LENGTH];
	boolean loaded = FALSE;
	short local_player_index;

	if (lua_gettop(state) != 1)
		return lua_wrong_arguments(state, "load_ui_widget");
	path[0] = 0;
	if (lua_type(state, 1) == LUA_TNUMBER)
	{
		/* (a tag id: its path, from the tag index as Halo PC has it) */
		unsigned int instance = twiddlings_tag_instance_address((long)(unsigned int)lua_tointeger(state, 1));
		unsigned int group = 0, name = 0;

		if (instance && twiddlings_read(instance + LUA_TAG_INSTANCE_GROUP_OFFSET, &group, sizeof(group)) &&
			group == UI_WIDGET_DEFINITION_TAG &&
			twiddlings_read(instance + LUA_TAG_INSTANCE_NAME_OFFSET, &name, sizeof(name)))
		{
			twiddlings_read_string(name, path, sizeof(path));
		}
	}
	else if (lua_type(state, 1) == LUA_TSTRING)
	{
		snprintf(path, sizeof(path), "%s", lua_tostring(state, 1));
	}
	else
	{
		return luaL_error(state, "invalid argument %d in %s", 1, "load_ui_widget");
	}
	local_player_index = local_player_get_next(NONE);
	if (path[0] && local_player_index != NONE && tag_loaded(UI_WIDGET_DEFINITION_TAG, path) != NONE &&
		lua_load_ui_widget_allowed(state, path, local_player_index))
	{
		loaded = ui_widget_load_by_name_or_tag(path, NONE, NULL, local_player_index, NONE, NONE, NONE) != NULL;
	}
	lua_pushboolean(state, loaded);
	return 1;
}

/* create_font_override(font tag, family, size, weight, shadow x, shadow y,
offset x, offset y): Chimera draws the font's text with a system font
instead (draw_text.cpp's override_custom_font). The game draws only fonts
from tags, so the map's own font stays, said once. Chimera's lua_game.cpp,
by Snowy Mouse */
static int lua_create_font_override(
	lua_State *state)
{
	char key[96];

	if (lua_gettop(state) != 8)
		return lua_wrong_arguments(state, "create_font_override");
	snprintf(key, sizeof(key), "create_font_override %s", luaL_checkstring(state, 2));
	lua_log_once(key, "%s: create_font_override: the font tag's own font is drawn, not the system font %s",
		lua_script_from_state(state)->name, lua_tostring(state, 2));
	return 0;
}

/* the frame rate counter as it was before a sandboxed script (a map's own)
changed it, put back when the map ends */
static boolean lua_framerate_changed_by_sandbox;
static boolean lua_framerate_before_sandbox;

/* a setting a sandboxed script (a map's own) changed, as it was: put back
when the map ends */
#define LUA_MAXIMUM_CHANGED_SETTINGS 4
static struct
{
	char const *name;
	char text[32];
} lua_settings_changed_by_sandbox[LUA_MAXIMUM_CHANGED_SETTINGS];

/* what the game does with each command execute_chimera_command takes, as
Chimera's list has them (lua_game.cpp): a command starts with one of these */
enum lua_chimera_command_action
{
	_lua_chimera_command_show_fps,   /* the frame rate counter */
	_lua_chimera_command_setting_real, /* a setting of the game's, a number, for this run */
	_lua_chimera_command_setting_boolean, /* a setting that is one value on, another off */
	_lua_chimera_command_nothing,    /* the game has nothing to block or raise */
	_lua_chimera_command_refused     /* not for a script */
};

static struct lua_chimera_command
{
	char const *name;
	enum lua_chimera_command_action action;
	char const *setting;
	double minimum, maximum;
	char const *on, *off;
	char const *reason;
} const lua_chimera_commands[] =
{
	{ "chimera_show_fps", _lua_chimera_command_show_fps },
	/* (chimera_fov: degrees, as the setting takes them) */
	{ "chimera_fov", _lua_chimera_command_setting_real, "display.field_of_view", 50.0, 120.0 },
	/* (chimera_af: Chimera's is on or off: 16x or none) */
	{ "chimera_af", _lua_chimera_command_setting_boolean, "display.anisotropic_filtering", 0, 0, "16", "0" },
	{ "chimera_mouse_sensitivity", _lua_chimera_command_setting_real, "input.mouse_sensitivity", 0.05, 20.0 },
	{ "chimera_block_zoom_blur", _lua_chimera_command_nothing, NULL, 0, 0, NULL, NULL,
		"the game has no zoom blur to block" },
	{ "chimera_block_hold_f1", _lua_chimera_command_nothing, NULL, 0, 0, NULL, NULL,
		"the game has no hold of F1 to block" },
	{ "chimera_budget", _lua_chimera_command_nothing, NULL, 0, 0, NULL, NULL,
		"the game's limits are raised already" },
	{ "chimera_devmode", _lua_chimera_command_refused, NULL, 0, 0, NULL, NULL,
		"developer mode is not for a script" },
};

/* a setting set for this run (the player's config.toml is not changed); a
map's own script's change is put back when its map ends */
static boolean lua_chimera_set_setting(
	lua_State *state,
	char const *name,
	char const *text)
{
	if (lua_script_from_state(state)->sandbox)
	{
		short index;

		for (index = 0; index < LUA_MAXIMUM_CHANGED_SETTINGS && lua_settings_changed_by_sandbox[index].name; index++)
		{
			if (!strcmp(lua_settings_changed_by_sandbox[index].name, name))
				break;
		}
		if (index == LUA_MAXIMUM_CHANGED_SETTINGS)
			return FALSE;
		if (!lua_settings_changed_by_sandbox[index].name)
		{
			if (!config_text(name, lua_settings_changed_by_sandbox[index].text,
				sizeof(lua_settings_changed_by_sandbox[index].text)))
			{
				return FALSE;
			}
			lua_settings_changed_by_sandbox[index].name = name;
		}
	}
	return config_set(name, text);
}

/* execute_chimera_command(command, save) (lua_game.cpp, by Sledmine): one
of Chimera's commands. The game does the ones it has itself, for this run
only (save is not kept: the player's settings are theirs); the ones it has
nothing for are accepted and said once; the others are refused and logged
(the command's text is not: a script's text is never logged as it is) */
static int lua_execute_chimera_command(
	lua_State *state)
{
	char const *command;
	char const *argument;
	struct lua_chimera_command const *entry = NULL;
	boolean whole_name;
	short index;
	char key[96];
	char const *script_name;

	if (lua_gettop(state) != 2)
		return lua_wrong_arguments(state, "execute_chimera_command");
	command = luaL_checkstring(state, 1);
	script_name = lua_script_from_state(state)->name;
	for (index = 0; index < (short)NUMBEROF(lua_chimera_commands); index++)
	{
		if (!strncmp(command, lua_chimera_commands[index].name, strlen(lua_chimera_commands[index].name)))
		{
			entry = &lua_chimera_commands[index];
			break;
		}
	}
	if (!entry)
	{
		lua_log_once("execute_chimera_command unknown", "%s: execute_chimera_command: refused: not a command the game takes",
			script_name);
		return luaL_error(state, "execute_chimera_command: that command cannot be executed from a script");
	}
	argument = command + strlen(entry->name);
	whole_name = !*argument || *argument == ' ';
	while (*argument == ' ')
		argument++;
	snprintf(key, sizeof(key), "execute_chimera_command %s", entry->name);
	if (!whole_name)
	{
		strncat(key, " (longer)", sizeof(key) - strlen(key) - 1);
		lua_log_once(key, "%s: execute_chimera_command: %s refused: not a command the game takes", script_name,
			entry->name);
		return 0;
	}
	switch (entry->action)
	{
	case _lua_chimera_command_show_fps:
	{
		/* chimera_show_fps [true|false]: the game's own frame rate counter */
		boolean shown = display_framerate;

		if (!strcmp(argument, "true") || !strcmp(argument, "1") || !strcmp(argument, "on"))
			shown = TRUE;
		else if (!strcmp(argument, "false") || !strcmp(argument, "0") || !strcmp(argument, "off"))
			shown = FALSE;
		if (shown != display_framerate)
		{
			/* (a map's script's change lasts its map: lua_chimera_api_map_unload) */
			if (lua_script_from_state(state)->sandbox && !lua_framerate_changed_by_sandbox)
			{
				lua_framerate_changed_by_sandbox = TRUE;
				lua_framerate_before_sandbox = display_framerate;
			}
			display_framerate = shown;
			lua_log("%s: execute_chimera_command: chimera_show_fps %s (the frame rate counter, for this run)",
				script_name, shown ? "on" : "off");
		}
		return 0;
	}
	case _lua_chimera_command_setting_real:
	{
		char *end = NULL;
		double value = strtod(argument, &end);
		char text[32];

		if (!*argument || end == argument || *end || value != value)
		{
			lua_log_once(key, "%s: execute_chimera_command: %s refused: it takes a number", script_name,
				entry->name);
			return 0;
		}
		if (value < entry->minimum)
			value = entry->minimum;
		if (value > entry->maximum)
			value = entry->maximum;
		snprintf(text, sizeof(text), "%.3f", value);
		if (lua_chimera_set_setting(state, entry->setting, text))
			lua_log("%s: execute_chimera_command: %s %s (%s, for this run)", script_name, entry->name, text,
				entry->setting);
		return 0;
	}
	case _lua_chimera_command_setting_boolean:
	{
		boolean on = !*argument || !strcmp(argument, "true") || !strcmp(argument, "1") || !strcmp(argument, "on");

		if (*argument && !on && strcmp(argument, "false") && strcmp(argument, "0") && strcmp(argument, "off"))
		{
			lua_log_once(key, "%s: execute_chimera_command: %s refused: it takes true or false", script_name,
				entry->name);
			return 0;
		}
		if (lua_chimera_set_setting(state, entry->setting, on ? entry->on : entry->off))
			lua_log("%s: execute_chimera_command: %s %s (%s, for this run)", script_name, entry->name,
				on ? "on" : "off", entry->setting);
		return 0;
	}
	case _lua_chimera_command_nothing:
		lua_log_once(key, "%s: execute_chimera_command: %s accepted: %s", script_name, entry->name, entry->reason);
		return 0;
	default:
		break;
	}
	lua_log_once(key, "%s: execute_chimera_command: %s refused: %s", script_name, entry->name,
		entry->reason ? entry->reason : "the game has no such setting for scripts");
	return 0;
}

/* execute_script(expression): one of the game's script functions or
globals, as the console runs it; a function the game does not have is
logged once and skipped (OpenSauce's pp_* among them) */
static int lua_execute_script(
	lua_State *state)
{
	int arguments = lua_gettop(state);
	char const *expression;
	char word[128];
	char const *cursor;
	short length = 0;
	boolean was_running;

	if (arguments != 1 && arguments != 4 && arguments != 5)
		return lua_wrong_arguments(state, "execute_script");
	expression = luaL_checkstring(state, 1);
	for (cursor = expression; *cursor == ' ' || *cursor == '\t' || *cursor == '('; cursor++)
		;
	while (cursor[length] && cursor[length] != ' ' && cursor[length] != '\t' && cursor[length] != ')' &&
		length + 1 < (short)sizeof(word))
	{
		word[length] = cursor[length];
		length++;
	}
	word[length] = 0;
	if (!word[0])
		return 0;
	/* (rcon <password> <command>: to the host's scripts, as Chimera's
	scripts talk to a server's: script_rcon.c) */
	if (!_stricmp(word, "rcon"))
	{
		if (!script_rcon_send(cursor + length))
			lua_log_once("rcon none", "%s: execute_script: rcon: this game's host takes no rcon from scripts",
				lua_script_from_state(state)->name);
		return 0;
	}
	/* (the functions only execute_script may name, Halo PC's and on its maps
	OpenSauce's, are found while it runs: lua_scripting.h) */
	was_running = lua_execute_script_running;
	lua_execute_script_running = TRUE;
	if (hs_find_function_by_name(word) == NONE && hs_find_global_by_name(word) == NONE)
	{
		char key[160];

		lua_execute_script_running = was_running;
		/* (OpenSauce's, on an OpenSauce map: its globals kept, the rest
		logged as OpenSauce's) */
		if (lua_opensauce_script_word(lua_script_from_state(state)->name, word, expression))
			return 0;

		snprintf(key, sizeof(key), "script %s", word);
		lua_log_once(key, "%s: execute_script: the game has no %s: skipped", lua_script_from_state(state)->name,
			word);
		return 0;
	}
	hs_compile_and_evaluate(expression);
	lua_execute_script_running = was_running;
	return 0;
}

/* get_global(name): a map's script global (lua_game.cpp, globals.cpp's
read_global): a boolean, a number, or an error for none or one of a type it
does not give (text, a script) */
static int lua_get_global(
	lua_State *state)
{
	long *value;
	short type;

	if (lua_gettop(state) != 1)
		return lua_wrong_arguments(state, "get_global");
	type = hs_runtime_scenario_global(luaL_checkstring(state, 1), &value);
	switch (type)
	{
	case _hs_unparsed:
	case _hs_special_form:
	case _hs_function_name:
	case _hs_passthrough:
	case _hs_type_void:
	case _hs_type_string:
	case _hs_type_script:
		return luaL_error(state, "global not found");
	case _hs_type_boolean:
		lua_pushboolean(state, (byte)*value != 0);
		break;
	case _hs_type_real:
	{
		real number;

		memcpy(&number, value, sizeof(number));
		lua_pushnumber(state, (lua_Number)number);
		break;
	}
	case _hs_type_short_integer:
		lua_pushinteger(state, (short)*value);
		break;
	default:
		/* (a long, or a handle: an object, a unit, an AI, as Chimera gives
		them) */
		lua_pushinteger(state, (int)*value);
		break;
	}
	return 1;
}

/* set_global(name, value) (lua_game.cpp): a boolean takes a boolean or a
number; the rest a number */
static int lua_set_global(
	lua_State *state)
{
	char const *name;
	long *value;
	short type;

	if (lua_gettop(state) != 2)
		return lua_wrong_arguments(state, "set_global");
	name = luaL_checkstring(state, 1);
	type = hs_runtime_scenario_global(name, &value);
	switch (type)
	{
	case _hs_unparsed:
	case _hs_special_form:
	case _hs_function_name:
	case _hs_passthrough:
	case _hs_type_void:
	case _hs_type_string:
	case _hs_type_script:
		return luaL_error(state, "global not found");
	case _hs_type_boolean:
		if (lua_isboolean(state, 2))
			*value = lua_toboolean(state, 2) ? TRUE : FALSE;
		else if (lua_isnumber(state, 2))
			*value = lua_tointeger(state, 2) != 0 ? TRUE : FALSE;
		else
			return luaL_error(state, "expected number or boolean for argument #%d", 2);
		break;
	case _hs_type_real:
	{
		real number;

		if (!lua_isnumber(state, 2))
			return luaL_error(state, "expected number for argument #%d", 2);
		number = (real)lua_tonumber(state, 2);
		memcpy(value, &number, sizeof(number));
		break;
	}
	case _hs_type_short_integer:
		if (!lua_isnumber(state, 2))
			return luaL_error(state, "expected number for argument #%d", 2);
		*value = (short)lua_tointeger(state, 2);
		break;
	case _hs_type_long_integer:
		if (!lua_isnumber(state, 2))
			return luaL_error(state, "expected number for argument #%d", 2);
		*value = (long)(int)lua_tointeger(state, 2);
		break;
	default:
	{
		/* (a handle, which the game's own lists count: an object list's
		references would go wrong, so a script reads them alone) */
		char key[160];

		snprintf(key, sizeof(key), "set_global %.100s", name);
		lua_log_once(key, "%s: set_global: %.100s holds a handle, which scripts may read here but not set",
			lua_script_from_state(state)->name, name);
		break;
	}
	}
	return 0;
}

/* a timer by its id, or NULL */
static struct lua_timer *lua_timer_find(
	struct lua_script *script,
	long id)
{
	short index;

	for (index = 0; index < script->timer_count; index++)
	{
		if (script->timers[index].id == id)
			return &script->timers[index];
	}
	return NULL;
}

static void lua_timer_remove(
	struct lua_script *script,
	long id)
{
	short index;

	for (index = 0; index < script->timer_count; index++)
	{
		if (script->timers[index].id == id)
		{
			luaL_unref(script->state, LUA_REGISTRYINDEX, script->timers[index].arguments);
			script->timer_count--;
			memmove(&script->timers[index], &script->timers[index + 1],
				(size_t)(script->timer_count - index) * sizeof(script->timers[0]));
			return;
		}
	}
}

/* set_timer(interval, function, ...): its id; the function is called every
interval milliseconds with the arguments given, until it returns false or
stop_timer stops it (lua_game.cpp, lua_script.cpp's check_argument) */
static int lua_set_timer(
	lua_State *state)
{
	int arguments = lua_gettop(state);
	struct lua_script *script = lua_script_from_state(state);
	struct lua_timer *timer;
	double interval;
	char const *function;
	int argument;

	if (arguments < 2)
		return lua_wrong_arguments(state, "set_timer");
	interval = luaL_checknumber(state, 1);
	if (interval < LUA_MINIMUM_TIMER_INTERVAL)
		return luaL_error(state, "interval must be at least 0.1 ms");
	function = luaL_checkstring(state, 2);
	if (script->timer_count >= LUA_MAXIMUM_TIMERS)
		return luaL_error(state, "too many timers (%d)", LUA_MAXIMUM_TIMERS);
	/* (its arguments in a table: booleans, text and nil, and numbers as text
	as Chimera keeps them, or all as text for a script older than 2.03) */
	lua_createtable(state, arguments - 2, 1);
	for (argument = 3; argument <= arguments; argument++)
	{
		if (script->version >= LUA_TIMER_TYPED_ARGUMENTS_VERSION && lua_isboolean(state, argument))
		{
			lua_pushboolean(state, lua_toboolean(state, argument));
		}
		else if (lua_isstring(state, argument))
		{
			lua_pushvalue(state, argument);
			lua_tostring(state, -1);
		}
		else if (script->version >= LUA_TIMER_TYPED_ARGUMENTS_VERSION && lua_isnil(state, argument))
		{
			lua_pushnil(state);
		}
		else
		{
			return luaL_error(state, "invalid timer argument");
		}
		lua_rawseti(state, -2, argument - 2);
	}
	lua_pushinteger(state, arguments - 2);
	lua_setfield(state, -2, "n");
	timer = &script->timers[script->timer_count++];
	memset(timer, 0, sizeof(*timer));
	timer->arguments = luaL_ref(state, LUA_REGISTRYINDEX);
	timer->id = script->next_timer_id++;
	timer->interval = interval;
	csstrncpy(timer->function, function, LUA_FUNCTION_NAME_LENGTH - 1);
	timer->function[LUA_FUNCTION_NAME_LENGTH - 1] = 0;
	lua_pushinteger(state, timer->id);
	return 1;
}

/* stop_timer(id) */
static int lua_stop_timer(
	lua_State *state)
{
	struct lua_script *script = lua_script_from_state(state);
	long id;

	if (lua_gettop(state) != 1)
		return lua_wrong_arguments(state, "stop_timer");
	id = (long)luaL_checkinteger(state, 1);
	if (!lua_timer_find(script, id))
		return luaL_error(state, "timer does not exist");
	lua_timer_remove(script, id);
	return 0;
}

/* the API version a script asks for: its clua_version as it stands (a
script that runs its own code as it loads has set it by then; Chimera reads
it once the script has run), else the API's */
static double lua_api_version(
	lua_State *state)
{
	double version = lua_script_from_state(state)->version;

	if (lua_getglobal(state, "clua_version") == LUA_TNUMBER)
		version = lua_tonumber(state, -1);
	lua_pop(state, 1);
	return version;
}

/* the tag groups by name, as Chimera takes them (and Invader names them) */
static struct
{
	char const *name;
	unsigned long group;
} const lua_tag_groups[] =
{
	{ "actor", 'actr' },
	{ "actor_variant", 'actv' },
	{ "antenna", 'ant!' },
	{ "biped", 'bipd' },
	{ "bitmap", 'bitm' },
	{ "camera_track", 'trak' },
	{ "color_table", 'colo' },
	{ "continuous_damage_effect", 'cdmg' },
	{ "contrail", 'cont' },
	{ "damage_effect", 'jpt!' },
	{ "decal", 'deca' },
	{ "detail_object_collection", 'dobc' },
	{ "device", 'devi' },
	{ "device_control", 'ctrl' },
	{ "device_light_fixture", 'lifi' },
	{ "device_machine", 'mach' },
	{ "dialogue", 'udlg' },
	{ "effect", 'effe' },
	{ "equipment", 'eqip' },
	{ "flag", 'flag' },
	{ "fog", 'fog ' },
	{ "font", 'font' },
	{ "garbage", 'garb' },
	{ "gbxmodel", 'mod2' },
	{ "globals", 'matg' },
	{ "glow", 'glw!' },
	{ "grenade_hud_interface", 'grhi' },
	{ "hud_globals", 'hudg' },
	{ "hud_message_text", 'hmt ' },
	{ "hud_number", 'hud#' },
	{ "item", 'item' },
	{ "item_collection", 'itmc' },
	{ "lens_flare", 'lens' },
	{ "light", 'ligh' },
	{ "light_volume", 'mgs2' },
	{ "lightning", 'elec' },
	{ "material_effects", 'foot' },
	{ "meter", 'metr' },
	{ "model", 'mode' },
	{ "model_animations", 'antr' },
	{ "model_collision_geometry", 'coll' },
	{ "multiplayer_scenario_description", 'mply' },
	{ "object", 'obje' },
	{ "particle", 'part' },
	{ "particle_system", 'pctl' },
	{ "physics", 'phys' },
	{ "placeholder", 'plac' },
	{ "point_physics", 'pphy' },
	{ "preferences_network_game", 'ngpr' },
	{ "projectile", 'proj' },
	{ "scenario", 'scnr' },
	{ "scenario_structure_bsp", 'sbsp' },
	{ "scenery", 'scen' },
	{ "shader", 'shdr' },
	{ "shader_environment", 'senv' },
	{ "shader_model", 'soso' },
	{ "shader_transparent_chicago", 'schi' },
	{ "shader_transparent_chicago_extended", 'scex' },
	{ "shader_transparent_generic", 'sotr' },
	{ "shader_transparent_glass", 'sgla' },
	{ "shader_transparent_meter", 'smet' },
	{ "shader_transparent_plasma", 'spla' },
	{ "shader_transparent_water", 'swat' },
	{ "sky", 'sky ' },
	{ "sound", 'snd!' },
	{ "sound_environment", 'snde' },
	{ "sound_looping", 'lsnd' },
	{ "sound_scenery", 'ssce' },
	{ "string_list", 'str#' },
	{ "tag_collection", 'tagc' },
	{ "ui_widget_collection", 'Soul' },
	{ "ui_widget_definition", 'DeLa' },
	{ "unicode_string_list", 'ustr' },
	{ "unit", 'unit' },
	{ "unit_hud_interface", 'unhi' },
	{ "vehicle", 'vehi' },
	{ "virtual_keyboard", 'vcky' },
	{ "weapon", 'weap' },
	{ "weapon_hud_interface", 'wphi' },
	{ "weather_particle_system", 'rain' },
	{ "wind", 'wind' },
};

/* a tag group a script gives: its name ("weapon") or its four characters
("weap"); FALSE for neither */
static boolean lua_tag_group_from_text(
	char const *text,
	unsigned long *group)
{
	short index;
	size_t length = strlen(text);

	for (index = 0; index < (short)NUMBEROF(lua_tag_groups); index++)
	{
		if (!_stricmp(text, lua_tag_groups[index].name))
		{
			*group = lua_tag_groups[index].group;
			return TRUE;
		}
	}
	if (!length || length > 4)
		return FALSE;
	*group = 0;
	for (index = 0; index < 4; index++)
		*group = (*group << 8) | (unsigned char)(index < (short)length ? text[index] : ' ');
	return TRUE;
}

/* get_tag(id) or get_tag(group, path): the tag's instance in the tag
index, as an address, or nil (0 for a script asking for an API before
2.050) */
static int lua_get_tag(
	lua_State *state)
{
	int arguments = lua_gettop(state);
	unsigned int address = 0;

	if (arguments == 1)
	{
		lua_Integer tag_index = luaL_checkinteger(state, 1);

		if ((unsigned int)tag_index != 0xFFFFFFFFu)
			address = twiddlings_tag_instance_address((long)(unsigned int)tag_index);
	}
	else if (arguments == 2)
	{
		char const *group = luaL_checkstring(state, 1);
		char const *path = luaL_checkstring(state, 2);
		unsigned long group_tag = 0;

		if (!lua_tag_group_from_text(group, &group_tag))
		{
			char key[96];

			snprintf(key, sizeof(key), "group name %s", group);
			lua_log_once(key, "%s: get_tag: %s is not a tag group",
				lua_script_from_state(state)->name, group);
		}
		else
		{
			address = twiddlings_tag_instance_address_by_name(group_tag, path);
		}
	}
	else
	{
		return lua_wrong_arguments(state, "get_tag");
	}
	if (address)
		lua_pushinteger(state, address);
	else if (lua_api_version(state) < LUA_CHIMERA_GET_TAG_NIL_VERSION)
		lua_pushinteger(state, 0);
	else
		lua_pushnil(state);
	return 1;
}

static void lua_push_address(
	lua_State *state,
	unsigned int address)
{
	if (address)
		lua_pushinteger(state, address);
	else
		lua_pushnil(state);
}

/* the local player (Chimera's client player), as a handle */
static long lua_local_player(
	void)
{
	if (!game_time_initialized() || !local_player_exists(0))
		return NONE;
	return local_player_get_player_index(0);
}

/* get_object(id): the object, by its handle or its index alone, as an
address (Twiddlings' stand-in for it), or nil */
static int lua_get_object(
	lua_State *state)
{
	lua_Integer id;

	if (lua_gettop(state) != 1)
		return lua_wrong_arguments(state, "get_object");
	id = luaL_checkinteger(state, 1);
	lua_push_address(state, twiddlings_object_address((long)(unsigned int)id));
	return 1;
}

/* get_player([index]): the local player, or the one at that place in the
player list, as an address, or nil. A nil index is the local player, as the
Chimera SPV3 was written for took it (its players.lua passes
local_player_index, nil at the menus) */
static int lua_get_player(
	lua_State *state)
{
	int arguments = lua_gettop(state);
	long player_index;

	if (arguments > 1)
		return lua_wrong_arguments(state, "get_player");
	if (arguments == 0 || lua_isnil(state, 1))
	{
		player_index = lua_local_player();
		lua_push_address(state, player_index == NONE ? 0 : twiddlings_player_address(player_index));
	}
	else
	{
		lua_push_address(state, twiddlings_player_slot_address((long)luaL_checkinteger(state, 1)));
	}
	return 1;
}

/* get_dynamic_player([index]): that player's object (its unit), or nil */
static int lua_get_dynamic_player(
	lua_State *state)
{
	int arguments = lua_gettop(state);
	long player_index;
	unsigned int address = 0;

	if (arguments > 1)
		return lua_wrong_arguments(state, "get_dynamic_player");
	if (arguments == 0 || lua_isnil(state, 1))
		player_index = lua_local_player();
	else
		player_index = twiddlings_player_by_list_index((long)luaL_checkinteger(state, 1));
	if (player_index != NONE)
	{
		struct player_datum *player = (struct player_datum *)datum_try_and_get(player_data, player_index);

		if (player && player->unit_index != NONE)
			address = twiddlings_object_address(player->unit_index);
	}
	lua_push_address(state, address);
	return 1;
}

/* the object groups spawn_object takes */
static unsigned long const lua_object_groups[] =
{
	'bipd', 'vehi', 'weap', 'eqip', 'garb', 'proj', 'scen', 'mach', 'ctrl', 'lifi', 'plac', 'ssce',
};

/* spawn_object(group, path, x, y, z) or spawn_object(tag id, x, y, z): a
new object of that tag there, its handle (lua_game.cpp). A tag that is none
or not an object's is an error, as in Chimera */
static int lua_spawn_object(
	lua_State *state)
{
	int arguments = lua_gettop(state);
	int first;
	unsigned int instance = 0, group = 0, tag_index = 0xFFFFFFFFu;
	struct object_placement_data data;
	long object_index;
	short index;

	if (arguments != 4 && arguments != 5)
		return lua_wrong_arguments(state, "spawn_object");
	if (lua_isnumber(state, 1))
	{
		instance = twiddlings_tag_instance_address((long)(unsigned int)luaL_checkinteger(state, 1));
		first = 2;
	}
	else
	{
		char const *group_name = luaL_checkstring(state, 1);
		char const *path = luaL_checkstring(state, 2);
		unsigned long group_tag = 0;

		if (lua_tag_group_from_text(group_name, &group_tag))
			instance = twiddlings_tag_instance_address_by_name(group_tag, path);
		first = 3;
	}
	if (instance)
	{
		twiddlings_read(instance, &group, sizeof(group));
		twiddlings_read(instance + 0xC, &tag_index, sizeof(tag_index));
	}
	for (index = 0; index < (short)NUMBEROF(lua_object_groups); index++)
	{
		if (group == (unsigned int)lua_object_groups[index])
			break;
	}
	if (!instance || tag_index == 0xFFFFFFFFu || index == (short)NUMBEROF(lua_object_groups))
		return luaL_error(state, "invalid tag in spawn_object");
	if (!game_time_initialized())
	{
		lua_pushinteger(state, 0xFFFFFFFFu);
		return 1;
	}
	object_placement_data_new(&data, (long)tag_index, NONE);
	data.position.x = (real)luaL_checknumber(state, first);
	data.position.y = (real)luaL_checknumber(state, first + 1);
	data.position.z = (real)luaL_checknumber(state, first + 2);
	object_index = object_new(&data);
	lua_pushinteger(state, (lua_Integer)(unsigned int)object_index);
	return 1;
}

/* delete_object(id) */
static int lua_delete_object(
	lua_State *state)
{
	long object_index;

	if (lua_gettop(state) != 1)
		return lua_wrong_arguments(state, "delete_object");
	object_index = (long)(unsigned int)luaL_checkinteger(state, 1);
	if (object_index == NONE)
		return luaL_error(state, "invalid object id in delete_object");
	if (game_time_initialized() && object_try_and_get(object_index))
		object_delete(object_index);
	return 0;
}

/* ticks(): the game's ticks, and how far into the next this frame is */
static int lua_ticks(
	lua_State *state)
{
	lua_pushnumber(state, game_time_initialized() ? (lua_Number)game_time_get() : 0.0);
	return 1;
}

/* (game_time.c) */
boolean game_time_reset_speed(void);

/* whether a script set the tick rate (put back when the map ends) */
static boolean lua_tick_rate_changed;

/* tick_rate([rate]): the ticks a second, as the game's speed has them (the
game's own 30 at speed 1). Chimera's sets its own tick rate; here it is the
game's speed, rate / 30, the same as the console's game_speed: so not in
another's game (a client of one plays by the host's, a host of a public one
keeps its own: cheats_network_client_enforce puts it back each tick), and
not from a map's own script (game_speed is refused it too). Refused sets
are logged once and the rate read is the game's */
static int lua_tick_rate(
	lua_State *state)
{
	if (lua_gettop(state) == 1)
	{
		lua_Number rate = luaL_checknumber(state, 1);

		if (rate < LUA_MINIMUM_TICK_RATE)
			return luaL_error(state, "tick rate too small");
		if (lua_script_from_state(state)->sandbox)
		{
			lua_log_once("tick_rate set sandbox", "%s: tick_rate: a map's own script may not change the tick rate",
				lua_script_from_state(state)->name);
		}
		else if (!game_time_initialized())
		{
			lua_log_once("tick_rate set none", "%s: tick_rate: no game is running to change the tick rate of",
				lua_script_from_state(state)->name);
		}
		else if (network_game_distributed_client() || network_game_host_cheats_refused())
		{
			lua_log_once("tick_rate set network", "%s: tick_rate: the tick rate of another's game, or a public one, is not a script's to change",
				lua_script_from_state(state)->name);
		}
		else if (rate / TICKS_PER_SECOND > 100.0)
		{
			lua_log_once("tick_rate set high", "%s: tick_rate: no more than 100 times the game's own", lua_script_from_state(state)->name);
		}
		else
		{
			game_time_set_speed((real)(rate / TICKS_PER_SECOND));
			lua_tick_rate_changed = TRUE;
			lua_log_once("tick_rate set", "%s: tick_rate: set (the game's speed, for this map)",
				lua_script_from_state(state)->name);
		}
	}
	lua_pushnumber(state, game_time_initialized() ? (lua_Number)game_time_get_speed() * TICKS_PER_SECOND :
		(lua_Number)TICKS_PER_SECOND);
	return 1;
}

/* ---------- memory (lua_io.cpp), through Twiddlings */

enum lua_memory_type
{
	_lua_memory_i8,
	_lua_memory_i16,
	_lua_memory_i32,
	_lua_memory_u8,
	_lua_memory_u16,
	_lua_memory_u32,
	_lua_memory_f32,
	_lua_memory_f64
};

struct lua_memory_name
{
	char const *name;
	enum lua_memory_type type;
};

/* Chimera's names for them, each a read_ and a write_ */
static struct lua_memory_name const lua_memory_names[] =
{
	{ "i8", _lua_memory_i8 }, { "i16", _lua_memory_i16 }, { "i32", _lua_memory_i32 },
	{ "u8", _lua_memory_u8 }, { "u16", _lua_memory_u16 }, { "u32", _lua_memory_u32 },
	{ "byte", _lua_memory_u8 }, { "word", _lua_memory_u16 }, { "dword", _lua_memory_u32 },
	{ "char", _lua_memory_i8 }, { "short", _lua_memory_i16 }, { "int", _lua_memory_i32 },
	{ "long", _lua_memory_i32 },
	{ "f32", _lua_memory_f32 }, { "f64", _lua_memory_f64 }, { "float", _lua_memory_f32 },
	{ "double", _lua_memory_f64 },
};

static unsigned int lua_memory_size(
	enum lua_memory_type type)
{
	switch (type)
	{
	case _lua_memory_i8:
	case _lua_memory_u8:
		return 1;
	case _lua_memory_i16:
	case _lua_memory_u16:
		return 2;
	case _lua_memory_f64:
		return 8;
	default:
		return 4;
	}
}

static unsigned int lua_check_address(
	lua_State *state,
	int argument)
{
	return (unsigned int)luaL_checkinteger(state, argument);
}

static int lua_read_memory(
	lua_State *state)
{
	enum lua_memory_type type = (enum lua_memory_type)lua_tointeger(state, lua_upvalueindex(1));
	union { signed char i8; short i16; int i32; unsigned char u8; unsigned short u16; unsigned int u32; float f32;
		double f64; } value;
	unsigned int address;

	if (lua_gettop(state) != 1)
		return lua_wrong_arguments(state, "read");
	address = lua_check_address(state, 1);
	twiddlings_read(address, &value, lua_memory_size(type));
	switch (type)
	{
	case _lua_memory_i8: lua_pushinteger(state, value.i8); break;
	case _lua_memory_i16: lua_pushinteger(state, value.i16); break;
	case _lua_memory_i32: lua_pushinteger(state, value.i32); break;
	case _lua_memory_u8: lua_pushinteger(state, value.u8); break;
	case _lua_memory_u16: lua_pushinteger(state, value.u16); break;
	case _lua_memory_u32: lua_pushinteger(state, value.u32); break;
	case _lua_memory_f32: lua_pushnumber(state, value.f32); break;
	case _lua_memory_f64: lua_pushnumber(state, value.f64); break;
	}
	return 1;
}

static int lua_write_memory(
	lua_State *state)
{
	enum lua_memory_type type = (enum lua_memory_type)lua_tointeger(state, lua_upvalueindex(1));
	union { signed char i8; short i16; int i32; unsigned char u8; unsigned short u16; unsigned int u32; float f32;
		double f64; } value;
	unsigned int address;

	if (lua_gettop(state) != 2)
		return lua_wrong_arguments(state, "write");
	address = lua_check_address(state, 1);
	switch (type)
	{
	case _lua_memory_i8: value.i8 = (signed char)luaL_checkinteger(state, 2); break;
	case _lua_memory_i16: value.i16 = (short)luaL_checkinteger(state, 2); break;
	case _lua_memory_i32: value.i32 = (int)luaL_checkinteger(state, 2); break;
	case _lua_memory_u8: value.u8 = (unsigned char)luaL_checkinteger(state, 2); break;
	case _lua_memory_u16: value.u16 = (unsigned short)luaL_checkinteger(state, 2); break;
	case _lua_memory_u32: value.u32 = (unsigned int)luaL_checkinteger(state, 2); break;
	case _lua_memory_f32: value.f32 = (float)luaL_checknumber(state, 2); break;
	case _lua_memory_f64: value.f64 = (double)luaL_checknumber(state, 2); break;
	}
	twiddlings_write(address, &value, lua_memory_size(type));
	return 0;
}

/* read_bit(address, bit): a bit of the 32-bit value there */
static int lua_read_bit(
	lua_State *state)
{
	unsigned int address, value = 0;
	lua_Integer bit;

	if (lua_gettop(state) != 2)
		return lua_wrong_arguments(state, "read_bit");
	address = lua_check_address(state, 1);
	bit = luaL_checkinteger(state, 2);
	if (bit < 0 || bit >= 32)
		return luaL_error(state, "invalid argument 2 in read_bit");
	twiddlings_read(address, &value, sizeof(value));
	lua_pushinteger(state, (value >> bit) & 1);
	return 1;
}

/* write_bit(address, bit, 0 or 1 or a boolean) */
static int lua_write_bit(
	lua_State *state)
{
	unsigned int address, value = 0;
	lua_Integer bit;
	int set;

	if (lua_gettop(state) != 3)
		return lua_wrong_arguments(state, "write_bit");
	address = lua_check_address(state, 1);
	bit = luaL_checkinteger(state, 2);
	if (bit < 0 || bit >= 32)
		return luaL_error(state, "invalid argument 2 in write_bit");
	if (lua_isboolean(state, 3))
	{
		set = lua_toboolean(state, 3);
	}
	else
	{
		lua_Integer given = luaL_checkinteger(state, 3);

		if (given > 1 || given < 0)
			return luaL_error(state, "invalid argument 3 in write_bit");
		set = (int)given;
	}
	if (!twiddlings_read(address, &value, sizeof(value)))
	{
		/* (refused: what is not read is not written) */
		twiddlings_write(address, &value, sizeof(value));
		return 0;
	}
	if (set)
		value |= 1u << bit;
	else
		value &= ~(1u << bit);
	twiddlings_write(address, &value, sizeof(value));
	return 0;
}

static int lua_read_string8(
	lua_State *state)
{
	char text[1024];

	if (lua_gettop(state) != 1)
		return lua_wrong_arguments(state, "read_string");
	twiddlings_read_string(lua_check_address(state, 1), text, sizeof(text));
	lua_pushstring(state, text);
	return 1;
}

static int lua_write_string8(
	lua_State *state)
{
	if (lua_gettop(state) != 2)
		return lua_wrong_arguments(state, "write_string");
	twiddlings_write_string(lua_check_address(state, 1), luaL_checkstring(state, 2));
	return 0;
}

static void lua_register_memory(
	lua_State *state)
{
	short index;

	for (index = 0; index < (short)NUMBEROF(lua_memory_names); index++)
	{
		char name[32];

		snprintf(name, sizeof(name), "read_%s", lua_memory_names[index].name);
		lua_pushinteger(state, lua_memory_names[index].type);
		lua_pushcclosure(state, lua_read_memory, 1);
		lua_setglobal(state, name);
		snprintf(name, sizeof(name), "write_%s", lua_memory_names[index].name);
		lua_pushinteger(state, lua_memory_names[index].type);
		lua_pushcclosure(state, lua_write_memory, 1);
		lua_setglobal(state, name);
	}
	lua_register(state, "read_bit", lua_read_bit);
	lua_register(state, "write_bit", lua_write_bit);
	lua_register(state, "read_string8", lua_read_string8);
	lua_register(state, "write_string8", lua_write_string8);
	lua_register(state, "read_string", lua_read_string8);
	lua_register(state, "write_string", lua_write_string8);
}

/* ---------- map_is_protected (map.cpp) */

/* the tag groups a Custom Edition map's tags may be of, unprotected: every
one Halo PC's tools build but the parents (item, model, object, shader,
unit), which no tag is of */
static unsigned long const lua_map_groups[] =
{
	'actr', 'actv', 'ant!', 'antr', 'bipd', 'bitm', 'boom', 'cdmg', 'coll', 'colo', 'cont', 'ctrl', 'deca', 'DeLa',
	'devc', 'devi', 'dobc', 'effe', 'eqip', 'flag', 'fog ', 'font', 'foot', 'garb', 'glw!', 'grhi', 'hmt ', 'hud#',
	'hudg', 'itmc', 'jpt!', 'lens', 'elec', 'lifi', 'ligh', 'lsnd', 'mach', 'matg', 'metr', 'mgs2', 'mod2', 'mply',
	'ngpr', 'part', 'pctl', 'phys', 'plac', 'pphy', 'proj', 'rain', 'sbsp', 'scen', 'scex', 'schi', 'scnr', 'senv',
	'sgla', 'sky ', 'smet', 'snd!', 'snde', 'soso', 'sotr', 'Soul', 'spla', 'ssce', 'str#', 'swat', 'tagc', 'trak',
	'udlg', 'unhi', 'ustr', 'vcky', 'vehi', 'weap', 'wind', 'wphi',
};

struct lua_tag_name
{
	unsigned long group;
	char const *path;
};

static int lua_compare_tag_names(
	void const *a,
	void const *b)
{
	struct lua_tag_name const *first = (struct lua_tag_name const *)a;
	struct lua_tag_name const *second = (struct lua_tag_name const *)b;

	if (first->group != second->group)
		return first->group < second->group ? -1 : 1;
	return strcmp(first->path, second->path);
}

/* whether the loaded map's tags were hidden from tools, as map protectors
do: a tag of no group a map is built with, a path that is empty, out of the
tag data or the same as another tag's of its group, a scenario that is not
one, or a BSP the scenario does not name. Chimera compares each path with
every other; sorted here, the same answer */
static boolean lua_map_is_protected(
	void)
{
	unsigned int count, index;
	long scenario_tag_index;
	unsigned long group;
	unsigned int data, scenario_data = 0, bsp_count = 0, bsp_block = 0;
	char const *path;
	struct lua_tag_name *names;
	boolean protected_map = FALSE;

	if (!twiddlings_tag_index_count(&count, &scenario_tag_index))
		return FALSE;
	if (!twiddlings_tag_entry((unsigned int)scenario_tag_index & 0xFFFF, &group, &scenario_data, &path) ||
		group != 'scnr')
	{
		return TRUE;
	}
	twiddlings_tag_data_read(scenario_data + LUA_SCENARIO_BSPS_OFFSET, &bsp_count, sizeof(bsp_count));
	twiddlings_tag_data_read(scenario_data + LUA_SCENARIO_BSPS_OFFSET + 4, &bsp_block, sizeof(bsp_block));
	/* (no more than a scenario holds) */
	if (bsp_count > LUA_MAXIMUM_SCENARIO_BSPS)
		return TRUE;
	names = (struct lua_tag_name *)malloc((size_t)(count ? count : 1) * sizeof(*names));
	if (!names)
		return FALSE;
	for (index = 0; index < count && !protected_map; index++)
	{
		short group_index;

		if (!twiddlings_tag_entry(index, &group, &data, &path) || !path || !path[0])
		{
			protected_map = TRUE;
			break;
		}
		if (group == 'sbsp')
		{
			unsigned int bsp;
			boolean named = FALSE;

			for (bsp = 0; bsp < bsp_count && !named; bsp++)
			{
				unsigned short bsp_tag_index = 0xFFFF;

				twiddlings_tag_data_read(bsp_block + bsp * LUA_SCENARIO_BSP_SIZE + LUA_SCENARIO_BSP_TAG_INDEX_OFFSET,
					&bsp_tag_index, sizeof(bsp_tag_index));
				named = bsp_tag_index == index;
			}
			if (!named)
			{
				protected_map = TRUE;
				break;
			}
		}
		names[index].group = group;
		names[index].path = path;
		/* (Invader's stand-ins for tags left out: no data, any group) */
		if (data == 0xFFFFFFFFu && group != 'sbsp')
		{
			names[index].group = 0;
			continue;
		}
		for (group_index = 0; group_index < (short)NUMBEROF(lua_map_groups); group_index++)
		{
			if (group == lua_map_groups[group_index])
				break;
		}
		if (group_index == (short)NUMBEROF(lua_map_groups))
			protected_map = TRUE;
	}
	if (!protected_map)
	{
		qsort(names, count, sizeof(*names), lua_compare_tag_names);
		for (index = 1; index < count && !protected_map; index++)
		{
			protected_map = names[index].group && names[index].group == names[index - 1].group &&
				!strcmp(names[index].path, names[index - 1].path);
		}
	}
	free(names);
	return protected_map;
}

/* ---------- files (lua_filesystem.cpp): in the script's own data folder
alone (lua_script_data_path) */

/* the argument's path in the script's data folder, or a Lua error for one
outside it, as Chimera gives */
static void lua_file_path(
	lua_State *state,
	char const *function,
	int arguments,
	int minimum,
	int maximum,
	char *path,
	size_t size)
{
	char const *relative;

	if (arguments < minimum || arguments > maximum)
	{
		luaL_error(state, "wrong number of arguments in %s", function);
		return;
	}
	relative = luaL_checkstring(state, 1);
	if (!lua_script_data_path(state, relative, path, size))
	{
		char key[LUA_PATH_LENGTH + 32];

		snprintf(key, sizeof(key), "%s %s", function, relative);
		lua_log_once(key, "%s: %s: %s is outside the script's data folder, or a name Windows can't have: refused",
			lua_script_from_state(state)->name, function, relative);
		luaL_error(state, "%s: the path is outside the script's data folder, or a name Windows can't have",
			function);
	}
}

/* (port/linux/src: posix.h, and the game's path's host path) */
int posix_is_link(const char *path);
void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);

/* whether an Xbox path is a link (to anywhere): never followed into */
static boolean lua_path_is_link(
	char const *path)
{
	char host_path[1024];

	platform_translate_path(path, host_path, sizeof(host_path));
	return posix_is_link(host_path) ? TRUE : FALSE;
}

/* 0: nothing there; 1: a file; 2: a folder; 3: a link (left alone) */
static int lua_path_kind(
	char const *path)
{
	DWORD attributes = GetFileAttributesA(path);

	if (attributes != (DWORD)-1 && lua_path_is_link(path))
		return 3;
	if (attributes == (DWORD)-1)
		return 0;
	return (attributes & FILE_ATTRIBUTE_DIRECTORY) ? 2 : 1;
}

/* a folder and everything in it */
static boolean lua_remove_folder(
	char const *path,
	int depth)
{
	WIN32_FIND_DATAA data;
	char pattern[LUA_PATH_LENGTH * 2 + 8];
	HANDLE find;
	boolean removed = TRUE;

	if (depth > 32)
		return FALSE;
	snprintf(pattern, sizeof(pattern), "%s\\*", path);
	find = FindFirstFileA(pattern, &data);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			char inside[LUA_PATH_LENGTH * 2 + 8];

			if (!strcmp(data.cFileName, ".") || !strcmp(data.cFileName, ".."))
				continue;
			snprintf(inside, sizeof(inside), "%s\\%s", path, data.cFileName);
			/* (a link, the link alone: what it leads to is left) */
			if (lua_path_is_link(inside))
				removed = DeleteFileA(inside) && removed;
			else if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				removed = lua_remove_folder(inside, depth + 1) && removed;
			else
				removed = DeleteFileA(inside) && removed;
		} while (FindNextFileA(find, &data));
		CloseHandle(find);
	}
	return RemoveDirectoryA(path) && removed;
}

/* the bytes of the files in a folder and those in it (links not
followed), stopping once past limit; a folder deeper than
LUA_MAXIMUM_DATA_DEPTH, or more than LUA_MAXIMUM_DATA_ENTRIES files and
folders, counts as past it */
static unsigned long long lua_folder_bytes(
	char const *path,
	int depth,
	unsigned long long limit,
	long *entries)
{
	WIN32_FIND_DATAA data;
	char pattern[LUA_PATH_LENGTH * 2 + 8];
	HANDLE find;
	unsigned long long total = 0;

	if (depth > LUA_MAXIMUM_DATA_DEPTH)
		return limit + 1;
	snprintf(pattern, sizeof(pattern), "%s\\*", path);
	find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return 0;
	do
	{
		char inside[LUA_PATH_LENGTH * 2 + 8];

		if (!strcmp(data.cFileName, ".") || !strcmp(data.cFileName, ".."))
			continue;
		if (++*entries > LUA_MAXIMUM_DATA_ENTRIES)
		{
			total = limit + 1;
			break;
		}
		snprintf(inside, sizeof(inside), "%s\\%s", path, data.cFileName);
		if (lua_path_is_link(inside))
			continue;
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			total += lua_folder_bytes(inside, depth + 1, limit, entries);
		else
			total += ((unsigned long long)data.nFileSizeHigh << 32) | data.nFileSizeLow;
	} while (total <= limit && FindNextFileA(find, &data));
	CloseHandle(find);
	return total;
}

/* whether a file of length more bytes would put the script's data folder
past what it may hold */
static boolean lua_file_data_full(
	lua_State *state,
	size_t length)
{
	char folder[LUA_PATH_LENGTH * 2];
	long entries = 0;

	return !lua_script_data_path(state, "", folder, sizeof(folder)) ||
		lua_folder_bytes(folder, 0, LUA_MAXIMUM_DATA_FOLDER, &entries) + length > LUA_MAXIMUM_DATA_FOLDER;
}

/* create_directory(path): it and the folders above it */
static int lua_create_directory(
	lua_State *state)
{
	char path[LUA_PATH_LENGTH * 2];
	size_t index;

	lua_file_path(state, "create_directory", lua_gettop(state), 1, 1, path, sizeof(path));
	if (lua_file_data_full(state, 0))
	{
		lua_pushboolean(state, 0);
		return 1;
	}
	for (index = 0; path[index]; index++)
	{
		if (path[index] == '\\' && index > 3)
		{
			path[index] = 0;
			CreateDirectoryA(path, NULL);
			path[index] = '\\';
		}
	}
	lua_pushboolean(state, CreateDirectoryA(path, NULL) ? 1 : 0);
	return 1;
}

/* remove_directory(path): it and all in it; false for none */
static int lua_remove_directory(
	lua_State *state)
{
	char path[LUA_PATH_LENGTH * 2];

	lua_file_path(state, "remove_directory", lua_gettop(state), 1, 1, path, sizeof(path));
	lua_pushboolean(state, lua_path_kind(path) == 2 && lua_remove_folder(path, 0));
	return 1;
}

/* list_directory(path): its files' and folders' names (a folder's ending
in \), or false for no folder */
static int lua_list_directory(
	lua_State *state)
{
	char path[LUA_PATH_LENGTH * 2], pattern[LUA_PATH_LENGTH * 2 + 8];
	WIN32_FIND_DATAA data;
	HANDLE find;
	lua_Integer entry = 1;

	lua_file_path(state, "list_directory", lua_gettop(state), 1, 1, path, sizeof(path));
	if (lua_path_kind(path) != 2)
	{
		lua_pushboolean(state, 0);
		return 1;
	}
	lua_newtable(state);
	snprintf(pattern, sizeof(pattern), "%s\\*", path);
	find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return 1;
	do
	{
		if (!strcmp(data.cFileName, ".") || !strcmp(data.cFileName, ".."))
			continue;
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			lua_pushfstring(state, "%s\\", data.cFileName);
		else
			lua_pushstring(state, data.cFileName);
		lua_rawseti(state, -2, entry++);
	} while (FindNextFileA(find, &data));
	CloseHandle(find);
	return 1;
}

/* directory_exists(path) */
static int lua_directory_exists(
	lua_State *state)
{
	char path[LUA_PATH_LENGTH * 2];

	lua_file_path(state, "directory_exists", lua_gettop(state), 1, 1, path, sizeof(path));
	lua_pushboolean(state, lua_path_kind(path) == 2);
	return 1;
}

/* write_file(path, text, [append]): whether it was written */
static int lua_write_file(
	lua_State *state)
{
	char path[LUA_PATH_LENGTH * 2];
	int arguments = lua_gettop(state);
	size_t length;
	char const *text;
	boolean append;
	FILE *file;
	boolean written = FALSE;

	lua_file_path(state, "write_file", arguments, 2, 3, path, sizeof(path));
	text = luaL_checklstring(state, 2, &length);
	append = arguments == 3 && lua_isboolean(state, 3) && lua_toboolean(state, 3);
	/* (no more than LUA_MAXIMUM_DATA_FOLDER in its data folder; and not
	through a link) */
	{
		if (lua_path_kind(path) == 3 || lua_file_data_full(state, length))
		{
			char key[LUA_SCRIPT_NAME_LENGTH + 16];

			snprintf(key, sizeof(key), "full %s", lua_script_from_state(state)->name);
			lua_log_once(key, "%s: write_file: its data folder would hold more than %u MB: not written",
				lua_script_from_state(state)->name, LUA_MAXIMUM_DATA_FOLDER >> 20);
			lua_pushboolean(state, 0);
			return 1;
		}
	}
	/* (the game's fopen takes an Xbox path: port/linux/include/stdio.h) */
	file = fopen(path, append ? "ab" : "wb");
	if (file)
	{
		written = fwrite(text, 1, length, file) == length;
		written = fclose(file) == 0 && written;
	}
	lua_pushboolean(state, written);
	return 1;
}

/* read_file(path): its text (a final line's end left off, as Chimera
reads it a line at a time), or nil */
static int lua_read_file(
	lua_State *state)
{
	char path[LUA_PATH_LENGTH * 2];
	FILE *file;
	long length;
	char *buffer;

	lua_file_path(state, "read_file", lua_gettop(state), 1, 1, path, sizeof(path));
	file = lua_path_kind(path) == 1 ? fopen(path, "rb") : NULL;
	if (!file)
	{
		lua_pushnil(state);
		return 1;
	}
	if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 ||
		(unsigned long)length > LUA_MAXIMUM_READ_FILE || fseek(file, 0, SEEK_SET) != 0 ||
		!(buffer = (char *)malloc((size_t)length + 1)))
	{
		fclose(file);
		lua_pushnil(state);
		return 1;
	}
	if (fread(buffer, 1, (size_t)length, file) != (size_t)length)
	{
		free(buffer);
		fclose(file);
		lua_pushnil(state);
		return 1;
	}
	fclose(file);
	/* (Chimera's getline: a \r\n read as text is \n; the last line's end
	dropped) */
	{
		long from, to = 0;

		for (from = 0; from < length; from++)
		{
			if (buffer[from] == '\r' && from + 1 < length && buffer[from + 1] == '\n')
				continue;
			buffer[to++] = buffer[from];
		}
		if (to > 0 && buffer[to - 1] == '\n')
			to--;
		lua_pushlstring(state, buffer, (size_t)to);
	}
	free(buffer);
	return 1;
}

/* delete_file(path): whether a file was there and is gone */
static int lua_delete_file(
	lua_State *state)
{
	char path[LUA_PATH_LENGTH * 2];

	lua_file_path(state, "delete_file", lua_gettop(state), 1, 1, path, sizeof(path));
	lua_pushboolean(state, lua_path_kind(path) == 1 && DeleteFileA(path));
	return 1;
}

/* file_exists(path): a file (not a folder) */
static int lua_file_exists(
	lua_State *state)
{
	char path[LUA_PATH_LENGTH * 2];

	lua_file_path(state, "file_exists", lua_gettop(state), 1, 1, path, sizeof(path));
	lua_pushboolean(state, lua_path_kind(path) == 1);
	return 1;
}

/* ---------- public code */

/* a map's game ends: what its sandboxed scripts changed for it is put back */
void lua_chimera_api_map_unload(
	void)
{
	short index;

	if (lua_tick_rate_changed)
	{
		lua_tick_rate_changed = FALSE;
		game_time_reset_speed();
	}

	if (lua_framerate_changed_by_sandbox)
	{
		display_framerate = lua_framerate_before_sandbox;
		lua_framerate_changed_by_sandbox = FALSE;
	}
	for (index = 0; index < LUA_MAXIMUM_CHANGED_SETTINGS && lua_settings_changed_by_sandbox[index].name; index++)
	{
		config_set(lua_settings_changed_by_sandbox[index].name, lua_settings_changed_by_sandbox[index].text);
		memset(&lua_settings_changed_by_sandbox[index], 0, sizeof(lua_settings_changed_by_sandbox[index]));
	}
}

void lua_chimera_api_register(
	lua_State *state)
{
	static char const *const unsupported[] =
	{
		"draw_text", "hud_message", "load_ui_widget", "create_font_override", "execute_chimera_command",
	};
	short index;

	lua_register(state, "set_callback", lua_set_callback);
	lua_register(state, "console_out", lua_console_out);
	lua_register(state, "console_is_open", lua_console_is_open);
	lua_register(state, "hud_message", lua_hud_message);
	lua_register(state, "execute_script", lua_execute_script);
	lua_register(state, "get_tag", lua_get_tag);
	lua_register(state, "get_object", lua_get_object);
	lua_register(state, "get_player", lua_get_player);
	lua_register(state, "get_dynamic_player", lua_get_dynamic_player);
	lua_register(state, "spawn_object", lua_spawn_object);
	lua_register(state, "delete_object", lua_delete_object);
	lua_register(state, "draw_text", lua_chimera_draw_text);
	lua_register(state, "ticks", lua_ticks);
	lua_register(state, "tick_rate", lua_tick_rate);
	lua_register(state, "get_global", lua_get_global);
	lua_register(state, "set_global", lua_set_global);
	lua_register(state, "set_timer", lua_set_timer);
	lua_register(state, "stop_timer", lua_stop_timer);
	lua_register(state, "load_ui_widget", lua_load_ui_widget);
	lua_register(state, "create_font_override", lua_create_font_override);
	lua_register(state, "execute_chimera_command", lua_execute_chimera_command);
	lua_register(state, "create_directory", lua_create_directory);
	lua_register(state, "remove_directory", lua_remove_directory);
	lua_register(state, "list_directory", lua_list_directory);
	lua_register(state, "directory_exists", lua_directory_exists);
	lua_register(state, "write_file", lua_write_file);
	lua_register(state, "read_file", lua_read_file);
	lua_register(state, "delete_file", lua_delete_file);
	lua_register(state, "file_exists", lua_file_exists);
	lua_register_memory(state);
	for (index = 0; index < (short)NUMBEROF(unsupported); index++)
		lua_register_unsupported(state, unsupported[index]);
	lua_pushinteger(state, LUA_CHIMERA_BUILD);
	lua_setglobal(state, "build");
	lua_pushstring(state, LUA_CHIMERA_FULL_BUILD);
	lua_setglobal(state, "full_build");
	lua_chimera_api_refresh(state);
}

/* (lua_variables.cpp) */
void lua_chimera_api_refresh(
	lua_State *state)
{
	char const *map = "";
	void const *header = cache_file_loaded_header();
	boolean engine = game_time_initialized() && game_engine_running();
	char const *server = "none";
	char name[0x20 + 1];

	if (game_time_initialized() && local_player_exists(0) && local_player_get_player_index(0) != NONE)
		lua_pushinteger(state, local_player_get_player_index(0) & 0xFFFF);
	else
		lua_pushnil(state);
	lua_setglobal(state, "local_player_index");

	/* (the cache header's name, as Chimera's: the scenario's) */
	if (header)
	{
		memcpy(name, (char const *)header + 0x20, 0x20);
		name[0x20] = 0;
		map = name;
	}
	else if (cache_file_loaded_map_name())
	{
		map = cache_file_loaded_map_name();
	}
	lua_pushstring(state, map);
	lua_setglobal(state, "map");

	/* (found once a map: lua_chimera_api_map_changed) */
	if (!lua_map_protection.known && header)
	{
		lua_map_protection.known = TRUE;
		lua_map_protection.protected_map = lua_map_is_protected();
	}
	lua_pushboolean(state, header && lua_map_protection.protected_map);
	lua_setglobal(state, "map_is_protected");

	/* (Chimera's: "dedicated" joined to another machine's game, whatever
	that machine is; "local" for a game of the player's own, hosted or
	not; "none" with no game type running, a campaign. The game type is
	nil in a local game, as Chimera leaves it, and nil for one Halo PC has
	not, Bomb) */
	if (game_time_initialized() && game_connection() == _game_connection_network_client)
		server = "dedicated";
	else if (engine)
		server = "local";
	lua_pushstring(state, server);
	lua_setglobal(state, "server_type");
	if (strcmp(server, "local") && engine)
	{
		switch (game_variant_global.game_engine_index)
		{
		case game_engine_ctf: lua_pushstring(state, "ctf"); break;
		case game_engine_slayer: lua_pushstring(state, "slayer"); break;
		case game_engine_king: lua_pushstring(state, "king"); break;
		case game_engine_oddball: lua_pushstring(state, "oddball"); break;
		case game_engine_race: lua_pushstring(state, "race"); break;
		default: lua_pushnil(state); break;
		}
	}
	else
	{
		lua_pushnil(state);
	}
	lua_setglobal(state, "gametype");
}

void lua_chimera_api_map_changed(
	void)
{
	lua_map_protection.known = FALSE;
}

/* (lua_script.cpp's load_lua_script, after the state is made) */
boolean lua_chimera_api_run(
	struct lua_script *script,
	char const *chunk,
	unsigned int size)
{
	lua_State *state = script->state;
	char chunk_name[LUA_SCRIPT_NAME_LENGTH + 1];

	lua_pushstring(state, script->name);
	lua_setglobal(state, "script_name");
	lua_pushstring(state, script->kind == _lua_script_map ? "map" : "global");
	lua_setglobal(state, "script_type");
	lua_pushboolean(state, script->sandbox);
	lua_setglobal(state, "sandboxed");

	snprintf(chunk_name, sizeof(chunk_name), "=%s", script->name);
	if (luaL_loadbufferx(state, chunk, size, chunk_name, "t") != LUA_OK)
	{
		lua_log_error(state, script->name);
		lua_log("%s: did not load", script->name);
		return FALSE;
	}
	if (lua_pcall_logged(state, 0, 0, script->name) != LUA_OK)
	{
		lua_log("%s: did not load", script->name);
		return FALSE;
	}

	lua_getglobal(state, "clua_version");
	if (lua_isnumber(state, -1))
	{
		double version = lua_tonumber(state, -1);

		if (version > LUA_CHIMERA_API_VERSION)
			lua_log("%s: asks for Chimera's Lua API %.3f, newer than this game's %.3f: it may not work", script->name,
				version, LUA_CHIMERA_API_VERSION);
		else if ((int)version < (int)LUA_CHIMERA_API_VERSION)
			lua_log("%s: asks for Chimera's Lua API %.3f, too old for this game's %.3f: it may not work",
				script->name, version, LUA_CHIMERA_API_VERSION);
		else
			script->version = version;
	}
	else
	{
		lua_log("%s: names no Chimera Lua API version (clua_version): it may not work", script->name);
	}
	lua_pop(state, 1);
	script->loaded = TRUE;
	return TRUE;
}

/* (lua_callback.cpp's basic_callback, at each priority) */
void lua_chimera_api_call(
	enum lua_callback callback)
{
	short priority;

	for (priority = 0; priority < number_of_lua_priorities; priority++)
	{
		int index;

		for (index = 0; index < lua_script_count; index++)
		{
			struct lua_script *script = &lua_scripts[index];
			struct lua_script_callback const *entry = &script->callbacks[callback];
			char where[LUA_SCRIPT_NAME_LENGTH + 32];

			if (!script->loaded || !entry->function[0] || entry->priority != priority)
				continue;
			snprintf(where, sizeof(where), "%s (%s)", script->name, lua_callback_names[callback]);
			lua_getglobal(script->state, entry->function);
			lua_pcall_logged(script->state, 0, 0, where);
		}
	}
}

/* (lua_callback.cpp's allow_string_callback: a false result blocks, or
true for a script older than 2.02; the final priority cannot block) */
boolean lua_chimera_api_call_allow(
	enum lua_callback callback,
	char const *text)
{
	boolean allow = TRUE;
	short priority;

	for (priority = 0; priority < number_of_lua_priorities; priority++)
	{
		int index;

		for (index = 0; index < lua_script_count && allow; index++)
		{
			struct lua_script *script = &lua_scripts[index];
			struct lua_script_callback const *entry = &script->callbacks[callback];
			char where[LUA_SCRIPT_NAME_LENGTH + 32];

			if (!script->loaded || !entry->function[0] || entry->priority != priority)
				continue;
			snprintf(where, sizeof(where), "%s (%s)", script->name, lua_callback_names[callback]);
			lua_getglobal(script->state, entry->function);
			lua_pushstring(script->state, text);
			if (lua_pcall_logged(script->state, 1, 1, where) == LUA_OK)
			{
				if (!lua_isnil(script->state, -1) && priority != _lua_priority_final)
				{
					allow = lua_toboolean(script->state, -1) ? TRUE : FALSE;
					if (script->version < 2.02)
						allow = !allow;
				}
				lua_pop(script->state, 1);
			}
		}
	}
	return allow;
}

/* (lua_callback.cpp's camera_callback: each script's precamera, at each
priority, given the camera and giving it back changed, a number at a time;
the final priority's answer is not taken) */
void lua_chimera_api_precamera(
	float position[3],
	float *field_of_view,
	float forward[3],
	float up[3])
{
	short priority;

	for (priority = 0; priority < number_of_lua_priorities; priority++)
	{
		int index;

		for (index = 0; index < lua_script_count; index++)
		{
			struct lua_script *script = &lua_scripts[index];
			struct lua_script_callback const *entry = &script->callbacks[_lua_callback_precamera];
			lua_State *state = script->state;
			float *values[10];
			char where[LUA_SCRIPT_NAME_LENGTH + 32];
			short value;

			if (!script->loaded || !entry->function[0] || entry->priority != priority)
				continue;
			values[0] = &position[0];
			values[1] = &position[1];
			values[2] = &position[2];
			values[3] = field_of_view;
			values[4] = &forward[0];
			values[5] = &forward[1];
			values[6] = &forward[2];
			values[7] = &up[0];
			values[8] = &up[1];
			values[9] = &up[2];
			snprintf(where, sizeof(where), "%s (%s)", script->name, lua_callback_names[_lua_callback_precamera]);
			lua_getglobal(state, entry->function);
			for (value = 0; value < 10; value++)
				lua_pushnumber(state, *values[value]);
			if (lua_pcall_logged(state, 10, 10, where) != LUA_OK)
				continue;
			if (priority != _lua_priority_final)
			{
				float given[10];

				/* (a number that is not finite is not taken; nor a field of
				view outside (0, pi), nor a forward or up of no length:
				they would wreck the view) */
				for (value = 0; value < 10; value++)
				{
					given[value] = *values[value];
					if (lua_isnumber(state, value - 10))
					{
						lua_Number number = lua_tonumber(state, value - 10);

						if (number == number && number < 1.0e30 && number > -1.0e30)
							given[value] = (float)number;
					}
				}
				if (!(given[3] > 0.f && given[3] < 3.14159265f))
					given[3] = *values[3];
				if (given[4] * given[4] + given[5] * given[5] + given[6] * given[6] < 1.0e-12f)
				{
					given[4] = *values[4];
					given[5] = *values[5];
					given[6] = *values[6];
				}
				if (given[7] * given[7] + given[8] * given[8] + given[9] * given[9] < 1.0e-12f)
				{
					given[7] = *values[7];
					given[8] = *values[8];
					given[9] = *values[9];
				}
				/* (nor a forward and up along one line: no view) */
				{
					float cross_x = given[5] * given[9] - given[6] * given[8];
					float cross_y = given[6] * given[7] - given[4] * given[9];
					float cross_z = given[4] * given[8] - given[5] * given[7];
					float forward_length = given[4] * given[4] + given[5] * given[5] + given[6] * given[6];
					float up_length = given[7] * given[7] + given[8] * given[8] + given[9] * given[9];

					if (cross_x * cross_x + cross_y * cross_y + cross_z * cross_z <
						1.0e-6f * forward_length * up_length)
					{
						for (value = 4; value < 10; value++)
							given[value] = *values[value];
					}
				}
				for (value = 0; value < 10; value++)
					*values[value] = given[value];
			}
			lua_pop(state, 10);
		}
	}
}

/* (lua_callback.cpp's check_timers: real time since the last check, at
each tick and each frame) */
void lua_chimera_api_timers(
	void)
{
	static unsigned long last = 0;
	static boolean started = FALSE;
	unsigned long now = system_milliseconds();
	double elapsed = started ? (double)(unsigned long)(now - last) : 0.0;
	int index;

	last = now;
	started = TRUE;
	for (index = 0; index < lua_script_count; index++)
	{
		struct lua_script *script = &lua_scripts[index];
		long ids[LUA_MAXIMUM_TIMERS];
		short count = script->timer_count, timer_index;

		if (!script->loaded)
			continue;
		/* (the timers as they are now: one a timer sets waits for the next
		check) */
		for (timer_index = 0; timer_index < count; timer_index++)
			ids[timer_index] = script->timers[timer_index].id;
		for (timer_index = 0; timer_index < count; timer_index++)
		{
			struct lua_timer *timer = lua_timer_find(script, ids[timer_index]);
			short calls = 0;

			if (!timer)
				continue;
			timer->passed += elapsed;
			while (timer && script->loaded && timer->passed >= timer->interval)
			{
				lua_State *state = script->state;
				char where[LUA_SCRIPT_NAME_LENGTH + LUA_FUNCTION_NAME_LENGTH + 16];
				long id = timer->id;
				int argument, arguments;
				boolean stop = FALSE;

				if (calls++ >= LUA_MAXIMUM_TIMER_CALLS)
				{
					lua_log_once("timer calls", "%s: timer %s owed more than %d calls at once: the rest let go",
						script->name, timer->function, LUA_MAXIMUM_TIMER_CALLS);
					timer->passed = 0.0;
					break;
				}
				timer->passed -= timer->interval;
				snprintf(where, sizeof(where), "%s (timer %s)", script->name, timer->function);
				lua_getglobal(state, timer->function);
				lua_rawgeti(state, LUA_REGISTRYINDEX, timer->arguments);
				lua_getfield(state, -1, "n");
				arguments = (int)lua_tointeger(state, -1);
				lua_pop(state, 1);
				/* (room for its arguments, which set_timer takes any number
				of: the stack has only LUA_MINSTACK for certain) */
				if (arguments < 0 || !lua_checkstack(state, arguments + 1))
				{
					lua_pop(state, 2);
					lua_log_once("timer arguments", "%s: timer %s has too many arguments: stopped", script->name,
						timer->function);
					lua_timer_remove(script, id);
					timer = NULL;
					break;
				}
				for (argument = 1; argument <= arguments; argument++)
				{
					lua_rawgeti(state, -1 - (argument - 1), argument);
				}
				/* (the table out from under the function's arguments) */
				lua_remove(state, -1 - arguments);
				if (lua_pcall_logged(state, arguments, 1, where) == LUA_OK)
				{
					if (lua_isboolean(state, -1) && !lua_toboolean(state, -1))
						stop = TRUE;
					lua_pop(state, 1);
				}
				/* (the call may have stopped it, or set others) */
				timer = lua_timer_find(script, id);
				if (timer && stop)
				{
					lua_timer_remove(script, id);
					timer = NULL;
				}
			}
		}
	}
}

/* ---------- a map's own script (lua_script.cpp) */

/* Chimera's cache header fields for a map's own script (map.hpp): its
address in the tag data, and its size; the tag data's address (Halo PC's,
and a Custom Edition map's here); how far into the tag data Chimera looks
for it; and the largest read here */
#define LUA_HEADER_TAG_DATA_SIZE_OFFSET 0x14
#define LUA_HEADER_SCRIPT_ADDRESS_OFFSET 0x310
#define LUA_HEADER_SCRIPT_SIZE_OFFSET 0x314
#define LUA_TAG_DATA_ADDRESS 0x40440000u
#define LUA_EMBEDDED_SCRIPT_WINDOW (64u * 1024u * 1024u)
#define LUA_EMBEDDED_SCRIPT_LIMIT (4u * 1024u * 1024u)

/* (lua_script.cpp's load_map_script) */
char *lua_chimera_api_embedded_script(
	char const *map,
	unsigned int *size)
{
#ifdef HALO_CUSTOM_EDITION
	byte const *header = (byte const *)cache_file_loaded_header();
	unsigned int address, script_size, tag_data_size;
	unsigned long cache_size = 0;
	byte const *tag_data;
	char *text;

	if (!header || !cache_file_tags_are_ce())
		return NULL;
	memcpy(&address, header + LUA_HEADER_SCRIPT_ADDRESS_OFFSET, sizeof(address));
	memcpy(&script_size, header + LUA_HEADER_SCRIPT_SIZE_OFFSET, sizeof(script_size));
	memcpy(&tag_data_size, header + LUA_HEADER_TAG_DATA_SIZE_OFFSET, sizeof(tag_data_size));
	if (!address || !script_size)
		return NULL;
	tag_data = (byte const *)cache_files_tag_cache(&cache_size);
	if (tag_data_size > cache_size)
		tag_data_size = (unsigned int)cache_size;
	if (tag_data_size > LUA_EMBEDDED_SCRIPT_WINDOW)
		tag_data_size = LUA_EMBEDDED_SCRIPT_WINDOW;
	/* (as Chimera, only where the tag data is) */
	if (!tag_data || address < LUA_TAG_DATA_ADDRESS || address - LUA_TAG_DATA_ADDRESS >= tag_data_size ||
		script_size > tag_data_size - (address - LUA_TAG_DATA_ADDRESS) || script_size > LUA_EMBEDDED_SCRIPT_LIMIT)
	{
		lua_log("map %s: its own script (%u bytes at %08x) is not in its tag data: not run", map, script_size,
			address);
		return NULL;
	}
	text = (char *)malloc((size_t)script_size + 1);
	if (!text)
		return NULL;
	memcpy(text, tag_data + (address - LUA_TAG_DATA_ADDRESS), script_size);
	text[script_size] = 0;
	*size = script_size;
	return text;
#else
	(void)map;
	(void)size;
	return NULL;
#endif
}

#endif
