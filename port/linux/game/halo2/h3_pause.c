/*
H3_PAUSE.C

Halo 3's pause menu on a Halo 3 level (h3_pause.h), opened by the first
controller's START in this engine's place as a Halo 2 level's is (h2_menu.c):
the GAME tab's rows are Halo 3's - a multiplayer game's CHANGE TEAMS, LEAVE
GAME, END GAME, a mission's REVERT TO LAST SAVE, RESTART MISSION, SAVE AND
QUIT -, each there only where it does something here, and asked about first as
Halo 3 asks; the SETTINGS tab's open this engine's settings at that subject. In a Forge
game the SETTINGS tab has Halo 3's CAMERA SETTINGS too: its PANNING, SPEED and
THRUST, stepped there (game.forge_camera_*; forge_halo3.inc reads them).
LB and RB (Q and E on a keyboard) go between the tabs, B goes back.

HALO_H3_PAUSE=0: this engine's own pause menu.
HALO_H3_PAUSE_TAGS=0: the menu built without the map's screens.
HALO_TEST_H3_PAUSE="<ticks>:<presses>": once the level has played that many
ticks the menu is opened and the presses given, one each second: u, d, a, b,
l (LB), r (RB).
*/

#include "cseries.h"
#include "halo2_mode.h"
#include "h3_level.h"
#include "h3_pause.h"
#include "h3_menu_pointer.h"
#include "h3_sound.h"
#include "h3_appearance.h"
#include "h3_theater.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "input/input.h"
#include "interface/ui_widget.h"
#include "main/main.h"
#include "render/render.h"
#include "networking/network_game_globals.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "sound/game_sound.h"
#include "sound/sound_definitions.h"
#include "tag_files/tag_groups.h"
#include "../guide.h"
#include "../forge.h"
#include "../team_change.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);
char const *config_string(char const *name);
int config_write(const char *name, const char *value);
boolean h3_menu_scene(void);
boolean network_coop_active(void);
extern unsigned long halo_map_generation;

enum
{
	_h3_pause_up,
	_h3_pause_down,
	_h3_pause_accept,
	_h3_pause_back,
	_h3_pause_tab_left,
	_h3_pause_tab_right,
	NUMBER_OF_H3_PAUSE_INPUTS,

	H3_PAUSE_REPEAT_FIRST_MS = 400,
	H3_PAUSE_REPEAT_MS = 120,
	H3_PAUSE_STICK = 16000,
	H3_PAUSE_TEST_PRESS_MS = 1000,
};

static struct
{
	boolean open;
	/* (the game's time stopped by it: a game of this machine alone, a mission) */
	boolean paused;
	/* (closed, its last press not let go of yet) */
	boolean release;
	unsigned long generation;
	struct h3_pause_ui_view view;
	/* the row the question is about */
	char asked[32];
	boolean held[NUMBER_OF_H3_PAUSE_INPUTS];
	unsigned long next_repeat[NUMBER_OF_H3_PAUSE_INPUTS];
	/* what a settings row opens, from the main loop: a settings key, or this engine's pause */
	char const *settings;
	/* (opened on SETTINGS from a Forge game's FORGE pane: LB goes back to it) */
	boolean forge_tabs;
	/* (the SETTINGS tab's CAMERA SETTINGS list, a Forge game's) */
	boolean camera;
	/* the controller that opened it and its local player (split screen: the menu in that player's view) */
	short controller;
	short local_player;
} h3_pause;

/* Halo 3's camera settings (its settings_camera screen; c_player_profile.cpp of summers-aaron/halo-3 fd0106503): each
row's setting and its values, the words' ids "<value id>" */
static struct
{
	char const *id;
	char const *key;
	char const *values[4];
	char const *words[4];
} const camera_rows[] =
{
	{ "camera_panning", "game.forge_camera_panning", { "hold", "toggle" }, { "camera_panning_hold", "camera_panning_toggle" } },
	{ "camera_speed", "game.forge_camera_speed", { "slow", "normal", "fast", "very_fast" },
		{ "camera_speed_slow", "camera_speed_normal", "camera_speed_fast", "camera_speed_very_fast" } },
	{ "camera_thrust", "game.forge_camera_thrust", { "slow", "normal", "fast" },
		{ "camera_thrust_slow", "camera_thrust_normal", "camera_thrust_fast" } },
};

/* (forge_menu_halo3.inc) Start in a Forge game on a Halo 3 map: Halo 3's FORGE pane in place of the GAME tab */
boolean forge_menu_halo3_pause_open(void);
static boolean h3_pause_settings_asked;

/* ---------- private code */

static void sound_play(char const *name)
{
	long tag = tag_loaded(SOUND_DEFINITION_TAG, name);

	if (tag != NONE)
		scripted_sound_new(tag, NONE, 1.0f);
}

static void row_add(char const *id)
{
	struct h3_pause_ui_view *view = &h3_pause.view;

	if (view->row_count >= H3_PAUSE_ROWS)
		return;
	snprintf(view->ids[view->row_count], sizeof(view->ids[0]), "%s", id);
	h3_pause_ui_words(id, view->rows[view->row_count], sizeof(view->rows[0]));
	view->row_count++;
}

/* a camera row's value now: its index in its values (the first, an unknown one) */
static short camera_value(short row)
{
	char const *now = config_string(camera_rows[row].key);
	short k;

	for (k = 0; k < (short)NUMBEROF(camera_rows[row].values) && camera_rows[row].values[k]; k++)
		if (now && !strcmp(now, camera_rows[row].values[k]))
			return k;
	return 0;
}

static void camera_values(void)
{
	struct h3_pause_ui_view *view = &h3_pause.view;
	short k;

	for (k = 0; k < (short)NUMBEROF(camera_rows) && k < view->row_count; k++)
		h3_pause_ui_words(camera_rows[k].words[camera_value(k)], view->values[k], sizeof(view->values[0]));
}

/* a camera row's value stepped, wrapping, and kept in config.toml */
static void camera_step(short row, short step)
{
	short count = 0, k;

	while (count < (short)NUMBEROF(camera_rows[row].values) && camera_rows[row].values[count])
		count++;
	k = (short)((camera_value(row) + count + step) % count);
	config_write(camera_rows[row].key, camera_rows[row].values[k]);
	platform_log("h3 pause: %s %s", camera_rows[row].key, camera_rows[row].values[k]);
	camera_values();
}

/* the tab's rows: those that do something in this game */
static void rows_make(void)
{
	struct h3_pause_ui_view *view = &h3_pause.view;

	view->row_count = 0;
	view->focus = 0;
	memset(view->values, 0, sizeof(view->values));
	if (h3_pause.camera)
	{
		short k;

		for (k = 0; k < (short)NUMBEROF(camera_rows); k++)
			row_add(camera_rows[k].id);
		camera_values();
	}
	else if (view->tab == H3_PAUSE_TAB_SETTINGS)
	{
		row_add("controls_settings");
		/* (Halo 3's, in a Forge game: CAMERA SETTINGS under CONTROLS) */
		if (forge_game_active())
			row_add("camera_settings");
		row_add("voice_settings");
		row_add("display_settings");
	}
	else if (!view->campaign)
	{
		if (team_change_pause_offered())
			row_add("change_teams");
		row_add("leave_game");
		if (global_network_game_server_get())
			row_add("end_game");
	}
	else if (network_coop_active())
		row_add("leave_game");
	else
	{
		row_add("revert_to_last_save");
		row_add("restart_level");
		row_add("save_and_quit");
	}
}

static void pause_close(char const *why)
{
	if (!h3_pause.open)
		return;
	h3_pause.open = FALSE;
	h3_pause.forge_tabs = FALSE;
	h3_pause.camera = FALSE;
	if (h3_pause.paused)
		game_time_set_paused(FALSE);
	h3_pause.paused = FALSE;
	h3_pause.release = TRUE;
	platform_log("h3 pause: closed (%s)", why);
}

/* the question a row asks first */
static char const *question_of(char const *id)
{
	return !strcmp(id, "leave_game") ? "in_match_leave_game_one_profile" : !strcmp(id, "end_game") ? "in_game_end_game" :
		!strcmp(id, "revert_to_last_save") ? "in_campaign_revert_to_last_save" : !strcmp(id, "restart_level") ? "in_campaign_restart_level" :
		!strcmp(id, "save_and_quit") ? "in_campaign_save_and_quit" : NULL;
}

static void row_do(char const *id)
{
	pause_close(id);
	if (!strcmp(id, "change_teams"))
		team_change_ask(0);
	else if (!strcmp(id, "leave_game"))
		network_game_client_local_player_quit(0);
	else if (!strcmp(id, "end_game"))
	{
		/* (the game ends as its time limit would, its players staying) */
		if (global_network_game_server_get() && game_engine_running())
			game_engine_end_game();
	}
	else if (!strcmp(id, "revert_to_last_save"))
		main_revert_map();
	else if (!strcmp(id, "restart_level"))
		main_reset_map();
	else if (!strcmp(id, "save_and_quit"))
	{
		game_state_save_to_persistent_storage();
		main_goto_main_menu();
	}
	/* (opened by the main loop, this menu gone) */
	else if (!strcmp(id, "controls_settings"))
#ifdef HALO_CONSOLE_HANDHELD_BUTTONS
		/* (a handheld: its own buttons in this game, the port's setting) */
		h3_pause.settings = "vita_buttons_halo3.preset";
#else
		h3_pause.settings = "input.button_style";
#endif
	else if (!strcmp(id, "voice_settings"))
	{
		/* (the Guide's SOUND page, where VOICE's rows are: opened at its own first row - the voice rows are the
		page's lines, not rows the Guide can be opened at) */
		h3_pause.settings = "audio.hit_sounds";
	}
	else if (!strcmp(id, "display_settings"))
		h3_pause.settings = "display.field_of_view";
}

/* a letter key held while the keyboard is the menus' pad (xinput_sdl.c: the letters reach no key check then) */
static boolean letter_down(char letter)
{
	unsigned long halo_keyboard_menu_letters(void);

	return (halo_keyboard_menu_letters() & (1UL << (letter - 'a'))) != 0;
}

static boolean input_down(short input)
{
	short controller = h3_pause.controller;
	struct gamepad_state const *pad = input_has_gamepad(controller) ? input_get_gamepad_state(controller) : NULL;

	/* (the keyboard is the first controller's) */
	if (controller != 0)
	{
		switch (input)
		{
		case _h3_pause_up: return pad && (pad->sticks[_gamepad_stick_left].y > H3_PAUSE_STICK || pad->buttons[_gamepad_binary_button_dpad_up]);
		case _h3_pause_down: return pad && (pad->sticks[_gamepad_stick_left].y < -H3_PAUSE_STICK || pad->buttons[_gamepad_binary_button_dpad_down]);
		case _h3_pause_accept: return pad && pad->buttons[_gamepad_analog_button_a];
		case _h3_pause_back: return pad && (pad->buttons[_gamepad_analog_button_b] || pad->buttons[_gamepad_binary_button_start]);
		case _h3_pause_tab_left: return pad && (pad->buttons[_gamepad_analog_button_white] || pad->buttons[_gamepad_binary_button_dpad_left]);
		case _h3_pause_tab_right: return pad && (pad->buttons[_gamepad_analog_button_black] || pad->buttons[_gamepad_binary_button_dpad_right]);
		}
		return FALSE;
	}

	switch (input)
	{
	case _h3_pause_up:
		return (pad && (pad->sticks[_gamepad_stick_left].y > H3_PAUSE_STICK || pad->buttons[_gamepad_binary_button_dpad_up])) ||
			input_key_is_down(_key_up_arrow);
	case _h3_pause_down:
		return (pad && (pad->sticks[_gamepad_stick_left].y < -H3_PAUSE_STICK || pad->buttons[_gamepad_binary_button_dpad_down])) ||
			input_key_is_down(_key_down_arrow);
	case _h3_pause_accept:
		return (pad && pad->buttons[_gamepad_analog_button_a]) || input_key_is_down(_key_return);
	case _h3_pause_back:
		return (pad && (pad->buttons[_gamepad_analog_button_b] || pad->buttons[_gamepad_binary_button_start])) || input_key_is_down(_key_escape);
	case _h3_pause_tab_left:
		return (pad && (pad->buttons[_gamepad_analog_button_white] || pad->buttons[_gamepad_binary_button_dpad_left])) ||
			input_key_is_down(_key_q) || letter_down('q') || input_key_is_down(_key_left_arrow);
	case _h3_pause_tab_right:
		return (pad && (pad->buttons[_gamepad_analog_button_black] || pad->buttons[_gamepad_binary_button_dpad_right])) ||
			input_key_is_down(_key_e) || letter_down('e') || input_key_is_down(_key_right_arrow);
	}
	return FALSE;
}

static boolean input_pressed(short input, unsigned long now)
{
	boolean down = input_down(input), result = FALSE;

	if (down && !h3_pause.held[input])
	{
		result = TRUE;
		h3_pause.next_repeat[input] = now + H3_PAUSE_REPEAT_FIRST_MS;
	}
	else if (down && input <= _h3_pause_down && (long)(now - h3_pause.next_repeat[input]) >= 0)
	{
		result = TRUE;
		h3_pause.next_repeat[input] = now + H3_PAUSE_REPEAT_MS;
	}
	h3_pause.held[input] = down;
	return result;
}

static void press(short input)
{
	struct h3_pause_ui_view *view = &h3_pause.view;

	if (view->message[0])
	{
		switch (input)
		{
		case _h3_pause_up: case _h3_pause_down:
			view->answer = (short)!view->answer;
			sound_play(H3_MENU_SOUND_CURSOR);
			break;
		case _h3_pause_accept:
			view->message[0] = 0;
			sound_play(H3_MENU_SOUND_ACCEPT);
			if (view->answer == 0)
				row_do(h3_pause.asked);
			break;
		case _h3_pause_back:
			view->message[0] = 0;
			sound_play(H3_MENU_SOUND_BACK);
			break;
		}
		return;
	}
	switch (input)
	{
	case _h3_pause_up: case _h3_pause_down:
		if (view->row_count > 1)
		{
			view->focus = (short)((view->focus + (input == _h3_pause_down ? 1 : view->row_count - 1)) % view->row_count);
			sound_play(H3_MENU_SOUND_CURSOR);
		}
		break;
	case _h3_pause_tab_left: case _h3_pause_tab_right:
		/* (CAMERA SETTINGS: left and right step the focused value, as Halo 3's spinners do) */
		if (h3_pause.camera)
		{
			if (view->focus < (short)NUMBEROF(camera_rows))
			{
				camera_step(view->focus, input == _h3_pause_tab_right ? 1 : -1);
				sound_play(H3_MENU_SOUND_CURSOR_HORIZONTAL);
			}
			break;
		}
		/* (opened from the FORGE pane: its tab to the left is the FORGE pane again) */
		if (h3_pause.forge_tabs && input == _h3_pause_tab_left)
		{
			pause_close("the FORGE pane");
			forge_menu_halo3_pause_open();
			break;
		}
		if ((input == _h3_pause_tab_right) != (view->tab == H3_PAUSE_TAB_SETTINGS))
		{
			view->tab = input == _h3_pause_tab_right ? H3_PAUSE_TAB_SETTINGS : H3_PAUSE_TAB_GAME;
			rows_make();
			sound_play(H3_MENU_SOUND_CURSOR_HORIZONTAL);
		}
		break;
	case _h3_pause_accept:
		if (h3_pause.camera)
		{
			if (view->focus < (short)NUMBEROF(camera_rows))
			{
				camera_step(view->focus, 1);
				sound_play(H3_MENU_SOUND_ACCEPT);
			}
			break;
		}
		if (view->focus < view->row_count && !strcmp(view->ids[view->focus], "camera_settings"))
		{
			sound_play(H3_MENU_SOUND_ACCEPT);
			h3_pause.camera = TRUE;
			rows_make();
			break;
		}
		if (view->focus < view->row_count)
		{
			char const *question = question_of(view->ids[view->focus]);

			sound_play(H3_MENU_SOUND_ACCEPT);
			snprintf(h3_pause.asked, sizeof(h3_pause.asked), "%s", view->ids[view->focus]);
			if (question)
			{
				char title[64];

				/* (the question's own title, "END GAME?") */
				snprintf(title, sizeof(title), "%s_title", question);
				h3_pause_ui_words(title, view->title, sizeof(view->title));
				h3_pause_ui_words(question, view->message, sizeof(view->message));
				h3_pause_ui_words("global_yes", view->answers[0], sizeof(view->answers[0]));
				h3_pause_ui_words("global_no", view->answers[1], sizeof(view->answers[1]));
				/* (No first, as Halo 3 has it) */
				view->answer = 1;
			}
			else
				row_do(h3_pause.asked);
		}
		break;
	case _h3_pause_back:
		sound_play(H3_MENU_SOUND_BACK);
		/* (CAMERA SETTINGS: back to the SETTINGS tab, at its row) */
		if (h3_pause.camera)
		{
			short k;

			h3_pause.camera = FALSE;
			rows_make();
			for (k = 0; k < view->row_count; k++)
				if (!strcmp(view->ids[k], "camera_settings"))
					view->focus = k;
			break;
		}
		pause_close("back");
		break;
	}
}

static void test_update(unsigned long now)
{
	static char const *script = (char const *)-1;
	static unsigned long done_for, next;
	static char const *at;

	if (script == (char const *)-1)
		script = HALO_ENV_TICK("HALO_TEST_H3_PAUSE");
	if (!script || !strchr(script, ':'))
		return;
	if (!at && done_for != halo_map_generation && game_in_progress() && !h3_menu_scene() && game_time_get() >= atol(script))
	{
		done_for = halo_map_generation;
		{
			/* ("<ticks>:<presses>:<controller>": opened by that controller) */
			char const *third = strchr(strchr(script, ':') + 1, ':');

			platform_log("h3 pause test: %s", h3_pause_open_controller(third ? (short)atoi(third + 1) : 0) ? "opened" : "NOT opened");
		}
		at = strchr(script, ':') + 1;
		next = now + H3_PAUSE_TEST_PRESS_MS;
	}
	if (at && !*at)
		at = NULL;
	if (at && (long)(now - next) >= 0)
	{
		char const *presses = "udablr", *which = strchr(presses, *at);

		next = now + H3_PAUSE_TEST_PRESS_MS;
		if (which && h3_pause.open)
		{
			press((short)(which - presses));
			platform_log("h3 pause test: %c: tab %d, row %d of %d%s", *at, (int)h3_pause.view.tab, (int)h3_pause.view.focus,
				(int)h3_pause.view.row_count, h3_pause.view.message[0] ? ", asked" : "");
		}
		at++;
	}
}

/* ---------- public code */

boolean h3_pause_open(void)
{
	return h3_pause_open_controller(0);
}

/* (START of that controller) Halo 3's menu. In split screen a mission's is
opened by any of its players, in that player's view, and stops the game for
all of them, as alone; a multiplayer game's split screen keeps this engine's
(each player's in their own quarter). HALO_H3_PAUSE_SPLIT=0: this engine's in
split screen, as before */
boolean h3_pause_open_controller(short controller)
{
	char const *setting = getenv("HALO_H3_PAUSE");
	char const *split = getenv("HALO_H3_PAUSE_SPLIT");
	char const *scenario = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	short local_player = controller;
	long player_index = controller >= 0 && controller < MAXIMUM_LOCAL_PLAYERS ? local_player_get_player_index(controller) : NONE;
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	struct h3_appearance appearance;
	boolean campaign = !game_engine_running();
	short k;

	if (h3_pause.open)
		return TRUE;
	/* (a Forge game: Halo 3's start menu there opens on its FORGE pane; its SETTINGS tab is this menu's) */
	if (!h3_pause_settings_asked && h3_level_direct_loaded() && local_player_count() <= 1 && forge_menu_halo3_pause_open())
		return TRUE;
	/* (a film the Theater plays: START is its control pad's - h3_theater.c) */
	if (h3_theater_start_pressed())
		return TRUE;
	/* (split screen: a mission's Halo 3's, a multiplayer game's this engine's, each player's in their own quarter) */
	if ((setting && !atoi(setting)) || !scenario || strncmp(scenario, "h3\\", 3) || h3_menu_scene() ||
		(local_player_count() > 1 && (!campaign || player_index == NONE || (split && !atoi(split)))) ||
		(local_player_count() <= 1 && controller != 0) ||
		(game_engine_running() && game_engine_force_single_screen()) ||
		!h3_pause_ui_available(campaign))
	{
		return FALSE;
	}
	memset(&h3_pause.view, 0, sizeof(h3_pause.view));
	h3_pause.view.campaign = campaign;
	h3_pause.controller = controller;
	h3_pause.local_player = local_player;
	for (k = 0; player && k < (short)NUMBEROF(h3_pause.view.player_name) - 1 && k < (short)NUMBEROF(player->name) && player->name[k]; k++)
		h3_pause.view.player_name[k] = (wchar_t)player->name[k];
	h3_pause.view.player_color = 0x5E6A73;
	if (player && h3_appearance_player(player_index, &appearance))
	{
		h3_pause.view.player_color = (unsigned long)appearance.colors[0][0] << 16 | (unsigned long)appearance.colors[0][1] << 8 |
			appearance.colors[0][2];
		memcpy(h3_pause.view.emblem, appearance.emblem, sizeof(h3_pause.view.emblem));
		h3_pause.view.has_emblem = TRUE;
	}
	rows_make();
	/* (the press that opened it is not its first: held until let go) */
	for (k = 0; k < NUMBER_OF_H3_PAUSE_INPUTS; k++)
		h3_pause.held[k] = TRUE;
	h3_pause.paused = campaign && !network_coop_active() && !game_time_get_paused();
	if (h3_pause.paused)
		game_time_set_paused(TRUE);
	h3_pause.generation = halo_map_generation;
	h3_pause.open = TRUE;
	sound_play(H3_MENU_SOUND_START);
	platform_log("h3 pause: opened (%s, %d rows) by controller %d", campaign ? "a mission" : "a multiplayer game", (int)h3_pause.view.row_count,
		(int)controller);
	return TRUE;
}

/* (forge_menu_halo3.inc: the FORGE pane's bumpers) the menu opened on its SETTINGS tab */
boolean h3_pause_open_settings(void)
{
	boolean opened;

	h3_pause_settings_asked = TRUE;
	opened = h3_pause_open();
	h3_pause_settings_asked = FALSE;
	if (!opened)
		return FALSE;
	h3_pause.view.tab = H3_PAUSE_TAB_SETTINGS;
	rows_make();
	h3_pause.forge_tabs = TRUE;
	return TRUE;
}

void h3_pause_update(void)
{
	unsigned long now = system_milliseconds();
	short k;

	if (h3_pause.settings)
	{
		char const *key = h3_pause.settings;

		h3_pause.settings = NULL;
#ifdef HALO_GUIDE
		guide_open_setting(key);
		if (!guide_active())
#endif
		{
			ui_widget_load_by_name_or_tag(h3_pause.view.campaign ? "ui\\shell\\solo_game\\pause_game\\pause_game" :
				"ui\\shell\\multiplayer_game\\pause_game\\1p_pause_game", NONE, NULL, 0, NONE, NONE, NONE);
		}
		platform_log("h3 pause: settings at %s", key);
	}
	test_update(now);
	if (!h3_pause.open)
		return;
	/* (the level gone, or its game over: the scores are the game's) */
	if (h3_pause.generation != halo_map_generation || !game_in_progress() || (!h3_pause.view.campaign && !game_engine_running()) ||
		(game_engine_running() && game_engine_force_single_screen()))
	{
		/* (another level's time is not this menu's to start) */
		h3_pause.paused = h3_pause.paused && h3_pause.generation == halo_map_generation;
		pause_close("the game over");
		return;
	}
	for (k = 0; k < NUMBER_OF_H3_PAUSE_INPUTS && h3_pause.open; k++)
	{
		struct h3_pointer *pointer = h3_pause_ui_pointer();

		/* (the mouse's presses, read as the pad's: h3_pause_pointer_take) */
		if (input_pressed(k, now) || (pointer && h3_pointer_take_press(pointer, k)))
			press(k);
	}
}

/* the mouse over the menu, on top of its presses as Halo 3's own screens take a focus and an A (c_gui_list_widget::
set_focused_item_index, c_gui_screen_widget::handle_controller_input_message): a hover focuses the row or the answer
under it, a left click presses A on it - on a tab, LB or RB to it -, a right click B, the wheel up and down */
boolean h3_pause_pointer_take(struct halo_ui_pointer *pointer)
{
	struct h3_pointer *p = h3_pause_ui_pointer();
	struct h3_pause_ui_view *view = &h3_pause.view;
	struct h3_pointer_target const *t;
	short k;

	if (!h3_pause.open || !p || !h3_pointer_shown(p))
		return FALSE;
	if (pointer->moved && (t = h3_pointer_at(p, pointer->x, pointer->y, NULL)) != NULL)
	{
		if (t->kind == H3_PAUSE_TARGET_ROW && !view->message[0] && view->focus != (short)t->value)
		{
			view->focus = (short)t->value;
			sound_play(H3_MENU_SOUND_CURSOR);
		}
		else if (t->kind == H3_PAUSE_TARGET_ANSWER && view->message[0] && view->answer != (short)t->value)
		{
			view->answer = (short)t->value;
			sound_play(H3_MENU_SOUND_CURSOR);
		}
	}
	if (pointer->left_clicks)
		h3_pointer_dump(p, "pause", pointer->click_x, pointer->click_y);
	if (pointer->left_clicks && (t = h3_pointer_at(p, pointer->click_x, pointer->click_y, NULL)) != NULL)
	{
		if (t->kind == H3_PAUSE_TARGET_TAB && !view->message[0])
		{
			if ((short)t->value != view->tab)
				h3_pointer_press(p, t->value == H3_PAUSE_TAB_SETTINGS ? _h3_pause_tab_right : _h3_pause_tab_left);
		}
		else if (t->kind == H3_PAUSE_TARGET_ROW && !view->message[0])
		{
			view->focus = (short)t->value;
			h3_pointer_press(p, _h3_pause_accept);
		}
		else if (t->kind == H3_PAUSE_TARGET_ANSWER && view->message[0])
		{
			view->answer = (short)t->value;
			h3_pointer_press(p, _h3_pause_accept);
		}
	}
	if (pointer->right_clicks)
		h3_pointer_press(p, _h3_pause_back);
	for (k = 0; k < ABS(pointer->wheel_steps) && k < 4; k++)
		h3_pointer_press(p, pointer->wheel_steps > 0 ? _h3_pause_up : _h3_pause_down);
	h3_pointer_used(pointer);
	return TRUE;
}

int h3_pause_draw(void)
{
	/* (split screen: in the view of the player who opened it; the others' views keep their HUDs) */
	if (h3_pause.open && local_player_count() > 1 && render.local_player_index != h3_pause.local_player)
		return FALSE;
	return h3_pause.open && h3_pause_ui_draw(&h3_pause.view);
}

boolean h3_pause_has_controller(short gamepad_index)
{
	short k;

	if (gamepad_index != h3_pause.controller)
		return FALSE;
	if (h3_pause.open)
		return TRUE;
	if (!h3_pause.release)
		return FALSE;
	/* (the press that closed it is let go of first: not a jump or a melee) */
	for (k = 0; k < NUMBER_OF_H3_PAUSE_INPUTS; k++)
		if ((k == _h3_pause_accept || k == _h3_pause_back) && input_down(k))
			return TRUE;
	h3_pause.release = FALSE;
	return FALSE;
}
