/*
INPUT_ABSTRACTION.C

symbols in this file:
000BDA30 0020:
	_input_abstraction_dispose (0000)
000BDA50 0010:
	_input_abstraction_reset_controller_detection_timer (0000)
000BDA60 0080:
	_input_abstraction_get_local_player_preferences (0000)
000BDAE0 00b0:
	_input_abstraction_update_local_player_preferences (0000)
000BDB90 0050:
	_input_abstraction_get_input_state (0000)
000BDBE0 0080:
	_input_abstraction_update_device_changes (0000)
000BDC60 00e0:
	_code_000bdc60 (0000)
000BDD40 0050:
	_code_000bdd40 (0000)
000BDD90 00a0:
	_input_abstraction_initialize (0000)
000BDE30 0950:
	_input_abstraction_update (0000)
0026F3A0 0014:
	_rdata_0026f3a0 (0000)
0026F3B4 000c:
	??_C@_0M@OAMDCHEH@preferences?$AA@ (0000)
0026F3C0 0041:
	??_C@_0EB@NBKADHOE@?$CIlocal_player_index?$DO?$DN0?$CJ?5?$CG?$CG?5?$CIloca@ (0000)
0026F404 0029:
	??_C@_0CJ@KPJFDJEG@c?3?2halo?2SOURCE?2input?2input_abstr@ (0000)
0026F430 0041:
	??_C@_0EB@LOCNLGGH@invalid?5controller?5preferences?$DL?5@ (0000)
0026F474 003d:
	??_C@_0DN@PDKODJDH@?$CIcontroller_index?$DO?$DN0?$CJ?5?$CG?$CG?5?$CIcontro@ (0000)
0026F4B4 0039:
	??_C@_0DJ@DKGJGJAM@stopping?5bink?5playback?5to?5due?5to@ (0000)
0026F4F0 004c:
	??_C@_0EM@DKLJMFDI@?$CIcontroller_index?$DO?$DN0?$CJ?5?$CG?$CG?5?$CIcontro@ (0000)
0026F53C 0018:
	??_C@_0BI@DEJBIOHJ@unknown?5joystick?5preset?$AA@ (0000)
0026F558 0008:
	__real@3fc6571840000000 (0000)
0026F560 0008:
	__real@3ffa313e30a3879f (0000)
0026F568 0008:
	__real@3fe38c3550000000 (0000)
004535C0 00e0:
	_input_abstraction_globals (0000)
*/

/* ---------- headers */

#include "cseries/cseries.h"
#include "bink/bink_playback.h"
#include "cseries/errors.h"
#include "cseries/cseries_windows.h"
#include "game/game_globals.h"
#include "game/players.h"
#include "input/input.h"
#include "input/input_abstraction.h"
#include "interface/player_ui.h"
#include "interface/ui_widget.h"
#include "interface/virtual_keyboard.h"
#include "math/real_math.h"
#include "networking/network_game_globals.h"
#include "scenario/scenario.h"
#include "units/vehicle_definitions.h"
#include "units/vehicles.h"
#include "halo_keyboard.h" /* port */
#if !defined(HALO_CONSOLE_NO_CONTROLS) && !defined(HALO_CONSOLE_NO_STUBBS)
#include "stubbs_mode.h" /* port: Stubbs mode's default buttons */
#include "../../port/linux/src/controller_layout.h"
#endif

#ifndef HALO_CONSOLE_NO_FORGE
/* port: port/common/modes/forge/game/forge.c's */
extern boolean forge_takes_dpad_up(short gamepad_index);
#endif

/* ---------- constants */

enum
{
	_game_control_jump,
	_game_control_switch_grenades,
	_game_control_action,
	_game_control_switch_weapons,
	_game_control_melee,
	_game_control_flashlight,
	_game_control_grenade,
	_game_control_primary_trigger,
	_game_control_start,
	_game_control_back,
	_game_control_crouch,
	_game_control_zoom,
	NUMBER_OF_GAME_CONTROLS,
};

enum
{
	_joystick_controls_default,
	_joystick_controls_southpaw,
	_joystick_controls_legacy,
	_joystick_controls_legacy_southpaw,
	NUMBER_OF_JOYSTICK_CONTROLS,
};

enum
{
	_vehicle_type_human_plane = 3,
	_vehicle_type_alien_fighter = 5,
};

/* January promotes the rounded 45- and 10-degree single-precision constants
 * before subtracting them; the 35-degree window and its reciprocal are double. */
#define STICK_DIAGONAL_ANGLE 0.7853981852531433f
#define STICK_SECOND_QUADRANT_DIAGONAL_ANGLE 2.356194496154785f
#define RIGHT_STICK_DIAGONAL_SNAP_ANGLE ((double)0.1745329201221466f)
#define LEFT_STICK_DIAGONAL_SNAP_ANGLE ((double)STICK_DIAGONAL_ANGLE - RIGHT_STICK_DIAGONAL_SNAP_ANGLE)
#define STICK_DIAGONAL_BLEND_SCALE (1.0 / LEFT_STICK_DIAGONAL_SNAP_ANGLE)

/* ---------- macros */

/* ---------- structures */

struct game_input_state
{
	byte buttons[NUMBER_OF_GAME_CONTROLS];
	real forward_movement;
	real strafe;
	real yaw;
	real pitch;
};

/* Vehicle tags remain opaque in the shared header. This authenticated prefix
 * is sufficient for the aircraft-type check; it is not a complete tag layout. */
struct vehicle_definition
{
	struct unit_definition unit;
	unsigned long flags;
	short vehicle_type;
};

typedef char verify_input_vehicle_type_offset[
	offsetof(struct vehicle_definition, vehicle_type) == 0x2F4 ? 1 : -1];

struct input_abstraction_runtime_globals
{
	struct game_input_preferences player_control_preferences[MAXIMUM_GAMEPADS];
	struct game_input_state input_states[MAXIMUM_GAMEPADS];
	unsigned long device_enumeration_startup_timer;
	boolean controller_available[MAXIMUM_GAMEPADS];
	boolean initialized;
	unsigned long time_of_first_device_insertion;
};

typedef char verify_game_input_state_size[
	sizeof(struct game_input_state) == 0x1C ? 1 : -1];
typedef char verify_input_abstraction_input_states_offset[
	offsetof(struct input_abstraction_runtime_globals, input_states) == 0x60 ? 1 : -1];
typedef char verify_input_abstraction_device_timer_offset[
	offsetof(struct input_abstraction_runtime_globals, device_enumeration_startup_timer) == 0xD0 ? 1 : -1];
typedef char verify_input_abstraction_controller_available_offset[
	offsetof(struct input_abstraction_runtime_globals, controller_available) == 0xD4 ? 1 : -1];
typedef char verify_input_abstraction_initialized_offset[
	offsetof(struct input_abstraction_runtime_globals, initialized) == 0xD8 ? 1 : -1];
typedef char verify_input_abstraction_first_insertion_offset[
	offsetof(struct input_abstraction_runtime_globals, time_of_first_device_insertion) == 0xDC ? 1 : -1];
typedef char verify_input_abstraction_runtime_globals_size[
	sizeof(struct input_abstraction_runtime_globals) == 0xE0 ? 1 : -1];

/* ---------- prototypes */

static void set_default_game_input_preferences(
	struct game_input_preferences *preferences);
static boolean local_player_is_piloting_aircraft(
	short controller_index);

/* ---------- globals */

struct input_abstraction_runtime_globals input_abstraction_globals = {0};
static real const gamepad_axis_normalization_scale = 1.f / SHORT_MAX;
static real const stick_direction_angles[] =
{
	STICK_DIAGONAL_ANGLE,
	STICK_SECOND_QUADRANT_DIAGONAL_ANGLE,
	-STICK_DIAGONAL_ANGLE,
	-STICK_SECOND_QUADRANT_DIAGONAL_ANGLE,
};

/* port: the keyboard and mouse's own controls (port/linux/include/
halo_keyboard.h): the actions held, taken as the controller's game controls
(held for as many ticks as input_xbox.c counts a button), its movement, and
reloading; Start and Back they press on the controller itself */
static signed char const keyboard_game_controls[NUMBER_OF_GAME_CONTROLS] =
{
	HALO_KEYBOARD_JUMP,
	HALO_KEYBOARD_SWITCH_GRENADE,
	HALO_KEYBOARD_ACTION,
	HALO_KEYBOARD_SWITCH_WEAPON,
	HALO_KEYBOARD_MELEE,
	HALO_KEYBOARD_FLASHLIGHT,
	HALO_KEYBOARD_THROW_GRENADE,
	HALO_KEYBOARD_FIRE,
	-1,
	-1,
	HALO_KEYBOARD_CROUCH,
	HALO_KEYBOARD_ZOOM,
};

static struct
{
	byte ticks[NUMBER_OF_GAME_CONTROLS];
	long down_times[NUMBER_OF_GAME_CONTROLS];
	byte reload_ticks;
	long reload_down_time;
} keyboard_controls[MAXIMUM_GAMEPADS];

static void keyboard_hold_ticks(
	byte *ticks,
	long *down_time,
	boolean down)
{
	/* (the clock is read only for a control held: this runs for every
	control each tick) */
	if (!down)
	{
		*ticks = 0;
	}
	else if (*ticks == 0)
	{
		*ticks = 1;
		*down_time = (long)system_milliseconds();
	}
	else
	{
		long held = (long)system_milliseconds() - *down_time;

		held = held < 0 ? 0 : MIN(held, (long)UNSIGNED_CHAR_MAX * 1000 / TICKS_PER_SECOND);
		*ticks = (byte)PIN(1 + held * TICKS_PER_SECOND / 1000, 2, UNSIGNED_CHAR_MAX);
	}
	return;
}

static boolean local_player_is_seated(short controller_index);

#ifdef HALO_CUSTOM_EDITION
/* port: Halo PC's movement settings, as a map's scripts set them
(input_abstraction.h), by local player. Halo PC keeps them in the player's
profile (haloce.exe 1.0.10: four reals at 0x6ABB38 on, 0x85C a player); here
they are the map's and start over with each map */
static real input_script_movement[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS][NUMBER_OF_INPUT_SCRIPT_MOVEMENT_SETTINGS] =
{
	{ 1.f, 1.f, 1.f, 1.f }, { 1.f, 1.f, 1.f, 1.f }, { 1.f, 1.f, 1.f, 1.f }, { 1.f, 1.f, 1.f, 1.f },
};

void input_abstraction_script_movement_set(
	short local_player_index,
	short setting,
	real value)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ||
		setting < 0 || setting >= NUMBER_OF_INPUT_SCRIPT_MOVEMENT_SETTINGS)
	{
		return;
	}
	/* (0 to 1, as Halo PC pins them; NaN taken as 0) */
	if (!(value >= 0.f))
		value = 0.f;
	input_script_movement[local_player_index][setting] = MIN(value, 1.f);

	return;
}

real input_abstraction_script_movement_get(
	short local_player_index,
	short setting)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS ||
		setting < 0 || setting >= NUMBER_OF_INPUT_SCRIPT_MOVEMENT_SETTINGS)
	{
		return 0.f;
	}

	return input_script_movement[local_player_index][setting];
}

void input_abstraction_script_movement_reset(
	void)
{
	short local_player_index;
	short setting;

	for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		for (setting = 0; setting < NUMBER_OF_INPUT_SCRIPT_MOVEMENT_SETTINGS; setting++)
			input_script_movement[local_player_index][setting] = 1.f;
	}

	return;
}

/* a stick's movement with Halo PC's threshold: pushed that far (or further)
it moves at full speed, and less in proportion (1, the whole push, is the
stick as it is; 0 any push at all) */
static real input_script_stick_movement(
	real movement,
	real threshold)
{
	if (threshold >= 1.f)
		return movement;
	if (threshold <= 0.f)
		return movement > 0.f ? 1.f : movement < 0.f ? -1.f : 0.f;

	return PIN(movement / threshold, -1.f, 1.f);
}
#endif

static void keyboard_controls_update(
	long controller_index,
	struct game_input_state *state)
{
	unsigned long held = halo_keyboard_actions((short)controller_index);
	long control_index;
	long x, y;

	HALO2({ extern unsigned long halo2_mode_controls_keyboard(short, unsigned long, boolean); /* port: Halo 2 and Halo 3 modes' own actions' keys given to the game's controls (halo2_mode.c; the controller's own switch weapon button, keyboard_game_controls' fourth, told apart from them); Halo's own as they are */ held = halo2_mode_controls_keyboard((short)controller_index, held, state->buttons[3] != 0); })
	/* (controls.vehicle_secondary_fire, when it has a key: in a vehicle's
	seat the grenade control, a vehicle's secondary fire, is its key's and
	not the grenade key's) */
#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
	if (halo_keyboard_action_bound(HALO_KEYBOARD_VEHICLE_SECONDARY_FIRE) &&
		local_player_is_seated((short)controller_index))
	{
		SET_FLAG(held, HALO_KEYBOARD_THROW_GRENADE, TEST_FLAG(held, HALO_KEYBOARD_VEHICLE_SECONDARY_FIRE));
	}
#endif

	for (control_index = 0; control_index < NUMBER_OF_GAME_CONTROLS; control_index++)
	{
		if (keyboard_game_controls[control_index] < 0)
			continue;
		keyboard_hold_ticks(
			&keyboard_controls[controller_index].ticks[control_index],
			&keyboard_controls[controller_index].down_times[control_index],
			TEST_FLAG(held, keyboard_game_controls[control_index]));
		state->buttons[control_index] = MAX(state->buttons[control_index],
			keyboard_controls[controller_index].ticks[control_index]);
	}
	keyboard_hold_ticks(
		&keyboard_controls[controller_index].reload_ticks,
		&keyboard_controls[controller_index].reload_down_time,
		TEST_FLAG(held, HALO_KEYBOARD_RELOAD));
	x = TEST_FLAG(held, HALO_KEYBOARD_STRAFE_RIGHT) - TEST_FLAG(held, HALO_KEYBOARD_STRAFE_LEFT);
	y = TEST_FLAG(held, HALO_KEYBOARD_MOVE_FORWARD) - TEST_FLAG(held, HALO_KEYBOARD_MOVE_BACKWARD);
	if (x || y)
	{
		/* (diagonals on the unit circle) */
		real length = x && y ? 0.70710678f : 1.f;

#if !defined(HALO_CONSOLE) && !defined(HALO_XBOX_CONSOLE)
		/* (controls.walk, when it has a key: held, the keyboard moves at
		half speed, as a stick pushed halfway) */
		if (halo_keyboard_action_bound(HALO_KEYBOARD_WALK) && TEST_FLAG(held, HALO_KEYBOARD_WALK))
			length *= 0.5f;
#endif
		state->forward_movement = y * length;
		state->strafe = -x * length;
#ifdef HALO_CUSTOM_EDITION
		/* (Halo PC's digital throttles a map's scripts set: the keys move
		that far) */
		state->forward_movement *= input_abstraction_script_movement_get((short)controller_index,
			_input_script_digital_forward_throttle);
		state->strafe *= input_abstraction_script_movement_get((short)controller_index,
			_input_script_digital_strafe_throttle);
#endif
	}
	return;
}

/* port: whether the controller's player holds the keyboard's reload key, and
for how many ticks its jump key (which skips cutscenes, as the
controller's A does) */
boolean input_abstraction_port_reload(
	short controller_index)
{
	return controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS &&
		keyboard_controls[controller_index].reload_ticks != 0;
}

/* port: the button icons of the HUD's messages and of the menus' text
(hud_messaging.c and ui_widget.c's hud_icon_type): the Xbox's buttons,
then the game's controls, then accept, back, move and look */
enum
{
	_port_icon_a_button,
	_port_icon_b_button,
	_port_icon_x_button,
	_port_icon_y_button,
	_port_icon_black_button,
	_port_icon_white_button,
	_port_icon_dpad_up = 8,
	_port_icon_dpad_down,
	_port_icon_dpad_left,
	_port_icon_dpad_right,
	_port_icon_start_button,
	_port_icon_back_button,
	_port_icon_left_stick = 16,
	_port_icon_right_stick,
	_port_icon_action,
	_port_icon_crouch = 27,
	_port_icon_accept,
	_port_icon_back,
	_port_icon_move,
	_port_icon_look,
};

/* (the keyboard's action of each of the game's controls' icons, action to
crouch: retail's maps put zoom before crouch) */
static long const port_icon_keyboard_actions[_port_icon_crouch - _port_icon_action + 1] =
{
	HALO_KEYBOARD_ACTION,
	HALO_KEYBOARD_THROW_GRENADE,
	HALO_KEYBOARD_FIRE,
	HALO_KEYBOARD_FLASHLIGHT,
	HALO_KEYBOARD_JUMP,
	HALO_KEYBOARD_MELEE,
	HALO_KEYBOARD_SWITCH_WEAPON,
	HALO_KEYBOARD_SWITCH_GRENADE,
	HALO_KEYBOARD_ZOOM,
	HALO_KEYBOARD_CROUCH,
};

/* the keyboard's action for one of the Xbox's buttons in a game: the game
control the player's layout puts on it (Start pauses, Back the
scoreboard), else NONE */
static long port_icon_button_action(
	short local_player_index,
	short button)
{
	struct game_input_preferences preferences;
	long control_index;

	if (button == _port_icon_start_button)
		return HALO_KEYBOARD_PAUSE;
	if (button == _port_icon_back_button)
		return HALO_KEYBOARD_SCOREBOARD;
	input_abstraction_get_local_player_preferences(local_player_index, &preferences);
	for (control_index = 0; control_index < NUMBER_OF_GAME_CONTROLS; control_index++)
	{
		if (preferences.game_control_to_xbox_buttons[control_index] == button &&
			keyboard_game_controls[control_index] >= 0)
		{
			return keyboard_game_controls[control_index];
		}
	}
	return NONE;
}

/* port: whether the prompts name keys in capitals, "[SPACE]" and "Hold TAB
for score", as the Xbox's own prompts name BACK: with the Chupathingy menus
(menu_tags.c's pc_menus_set). The Xbox's menus keep Halo PC's wording,
"[Space]" and 'Hold "Tab" for score'. */
boolean input_abstraction_port_prompt_capitals(
	void)
{
#ifdef HALO_GAME_BROWSER
	short pc_menus_set(void);

	return pc_menus_set() == 2;
#else
	return FALSE;
#endif
}

/* port: the keyboard's key for a button icon, "[E]", while the prompts
show the keys (halo_keyboard_prompts: Halo PC's prompts, the keyboard or
mouse used last), for the first player, whose controls they are; FALSE
draws the controller's icon. The game's controls are their keys; the
Xbox's buttons are the menus' keys in the menus (Enter accepts, Escape
backs out: xinput_sdl.c's keyboard_gamepad), and in a game the key of the
control the player's layout puts on them. */
boolean input_abstraction_port_icon_key(
	short local_player_index,
	short icon_type,
	boolean menus,
	wchar_t *text,
	long count)
{
	char shown[64] = "";
	long action = NONE;
	long index;

	if (local_player_index == NONE)
		local_player_index = 0;
	if (local_player_index != 0 || count < 4 ||
		!HALO2_ELSE(/* port: Halo 2 and Halo 3 modes, split screen: the first player's own devices decide, not another player's controller (xinput_sdl.c) */ __extension__ ({ extern int halo2_mode_game(void); halo2_mode_game() ? halo_keyboard_prompts_player(0) : halo_keyboard_prompts(); }), halo_keyboard_prompts()))
	{
		return FALSE;
	}
	if (icon_type == _port_icon_accept)
		icon_type = menus ? _port_icon_start_button : _port_icon_a_button;
	else if (icon_type == _port_icon_back)
		icon_type = _port_icon_b_button;
	else if (icon_type == _port_icon_left_stick)
		icon_type = _port_icon_move;
	else if (icon_type == _port_icon_right_stick)
		icon_type = _port_icon_look;

	if (icon_type >= _port_icon_action && icon_type <= _port_icon_crouch)
		action = port_icon_keyboard_actions[icon_type - _port_icon_action];
	else if (icon_type == _port_icon_look)
		csstrcpy(shown, "Mouse");
	else if (icon_type == _port_icon_move)
	{
		/* (the four keys together, "WASD", where each is one letter; else
		forward's) */
		static long const moves[4] =
			{ HALO_KEYBOARD_MOVE_FORWARD, HALO_KEYBOARD_STRAFE_LEFT, HALO_KEYBOARD_MOVE_BACKWARD, HALO_KEYBOARD_STRAFE_RIGHT };
		char key[64];

		for (index = 0; index < 4; index++)
		{
			if (!halo_keyboard_action_shown(moves[index], key, sizeof(key)) || key[1])
				break;
			shown[index] = key[0];
			shown[index + 1] = 0;
		}
		if (index < 4)
			action = HALO_KEYBOARD_MOVE_FORWARD;
	}
	else if (menus)
	{
		switch (icon_type)
		{
		case _port_icon_a_button: case _port_icon_start_button: csstrcpy(shown, "Enter"); break;
		case _port_icon_b_button: csstrcpy(shown, "Backspace"); break;
		case _port_icon_x_button: csstrcpy(shown, "E"); break;
		case _port_icon_y_button: csstrcpy(shown, "Tab"); break;
		case _port_icon_black_button: csstrcpy(shown, "C"); break;
		case _port_icon_back_button: csstrcpy(shown, "F1"); break;
		case _port_icon_dpad_up: csstrcpy(shown, "Up"); break;
		case _port_icon_dpad_down: csstrcpy(shown, "Down"); break;
		case _port_icon_dpad_left: csstrcpy(shown, "Left"); break;
		case _port_icon_dpad_right: csstrcpy(shown, "Right"); break;
		default: return FALSE;
		}
	}
	else if (icon_type >= _port_icon_a_button && icon_type < _port_icon_left_stick)
		action = port_icon_button_action(local_player_index, icon_type);
	else
		return FALSE;

	if (action != NONE && !halo_keyboard_action_shown(action, shown, sizeof(shown)))
		return FALSE;
	if (!shown[0])
		return FALSE;
	/* (in capitals with the Chupathingy menus: "[SPACE]") */
	if (input_abstraction_port_prompt_capitals())
	{
		for (index = 0; shown[index]; index++)
		{
			if (shown[index] >= 'a' && shown[index] <= 'z')
				shown[index] = (char)(shown[index] - 'a' + 'A');
		}
	}
	text[0] = L'[';
	for (index = 0; shown[index] && index < count - 3; index++)
		text[index + 1] = (wchar_t)(unsigned char)shown[index];
	text[index + 1] = L']';
	text[index + 2] = 0;
	return TRUE;
}

/* port: the keyboard's key for the multiplayer HUD's "Hold BACK for score"
(game_engine.c): the word BACK becomes the scoreboard key, in quotes, as
Halo PC words it ('Hold "Tab" for score'), while the prompts show the keys;
in capitals and without quotes with the Chupathingy menus ("Hold TAB for
score", as the Xbox's BACK: input_abstraction_port_prompt_capitals); a
controller's stays the Xbox's, BACK with none */
void input_abstraction_port_back_word(
	wchar_t *message,
	long count)
{
	wchar_t key[40];
	long start, length, key_length, index, quotes;

	if (!message || !input_abstraction_port_icon_key(0, _port_icon_back_button, FALSE, key, NUMBEROF(key)))
		return;
	for (length = 0; message[length]; length++)
		;
	for (start = 0; start + 4 <= length; start++)
	{
		if (message[start] == L'B' && message[start + 1] == L'A' && message[start + 2] == L'C' &&
			message[start + 3] == L'K')
		{
			break;
		}
	}
	/* (the key without its brackets: the sentence names it) */
	for (key_length = 0; key[key_length + 1] && key[key_length + 1] != L']'; key_length++)
		;
	/* (quoted, unless the text quotes it already, or the key is in
	capitals: "Hold TAB for score") */
	quotes = input_abstraction_port_prompt_capitals() ||
		(start > 0 && start + 4 < length && message[start - 1] == L'"' && message[start + 4] == L'"') ? 0 : 2;
	if (start + 4 > length || length - 4 + key_length + quotes >= count)
		return;
	memmove(message + start + key_length + quotes, message + start + 4, (length - start - 4 + 1) * sizeof(wchar_t));
	if (quotes)
		message[start] = message[start + key_length + 1] = L'"';
	for (index = 0; index < key_length; index++)
		message[start + quotes / 2 + index] = key[index + 1];
	return;
}

/* port: whether the controller's player holds the keyboard's crouch key: a
keyboard always moves at full speed, so it crouches while moving, as Halo
PC's keyboard does (player_control.c) */
boolean input_abstraction_port_crouch(
	short controller_index)
{
	return controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS &&
		keyboard_controls[controller_index].ticks[_game_control_crouch] != 0;
}

boolean input_abstraction_port_action_only(
	short controller_index)
{
	return controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS &&
		keyboard_controls[controller_index].ticks[_game_control_action] != 0;
}

byte input_abstraction_port_accept(
	short controller_index)
{
	return controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS ?
		keyboard_controls[controller_index].ticks[_game_control_jump] : 0;
}

/* port: for how many ticks the controller's player holds the keyboard's key
for the game's back, the control their layout puts on B: the key the
prompts show for it (input_abstraction_port_icon_key). Scripts ask for it
(player_action_test_back: the Pillar of Autumn's look inversion), and the
keyboard had no way to give it */
byte input_abstraction_port_back(
	short controller_index)
{
	struct game_input_preferences preferences;
	long control_index;

	if (controller_index < 0 || controller_index >= MAXIMUM_GAMEPADS)
		return 0;
	input_abstraction_get_local_player_preferences(controller_index, &preferences);
	for (control_index = 0; control_index < NUMBER_OF_GAME_CONTROLS; control_index++)
	{
		if (preferences.game_control_to_xbox_buttons[control_index] == _port_icon_b_button &&
			keyboard_game_controls[control_index] >= 0)
		{
			return keyboard_controls[controller_index].ticks[control_index];
		}
	}
	return 0;
}

/* port: which way the controller's player cycles a dead player's follow
camera (port/common/ui/game/follow_camera.c) on the keyboard: the flashlight key
(Q) back, the action key (E) or switch weapons (Tab) on, as held this tick */
short input_abstraction_port_follow_cycle(
	short controller_index)
{
	byte const *ticks;

	if (controller_index < 0 || controller_index >= MAXIMUM_GAMEPADS)
		return 0;
	ticks = keyboard_controls[controller_index].ticks;
	if (ticks[_game_control_action] || ticks[_game_control_switch_weapons])
		return 1;
	if (ticks[_game_control_flashlight])
		return -1;
	return 0;
}

/* port: how far the controller's player pulls the fire control, which a
trigger with an analog rate of fire reads (weapons.c): a game input state's
buttons count the ticks a control is held, not its pressure, so a click
reads as no pull at all. The keyboard and mouse pull all the way. */
real input_abstraction_port_primary_trigger(
	short controller_index)
{
	struct gamepad_state const *gamepad;
	short button_index;

	if (controller_index < 0 || controller_index >= MAXIMUM_GAMEPADS)
		return 0.f;
	if (keyboard_controls[controller_index].ticks[_game_control_primary_trigger])
		return 1.f;
	gamepad = input_get_gamepad_state(controller_index);
	if (!gamepad)
		return 0.f;
	button_index = input_abstraction_globals.player_control_preferences[controller_index].game_control_to_xbox_buttons[_game_control_primary_trigger];
	if (button_index < NUMBER_OF_GAMEPAD_ANALOG_BUTTONS)
		return gamepad->analog_buttons[button_index] * (1.f / 255.f);
	return gamepad->buttons[button_index] ? 1.f : 0.f;
}

/* ---------- public code */

void input_abstraction_initialize(
	void)
{
	long controller_index;

	csmemset(
		&input_abstraction_globals,
		0,
		offsetof(struct input_abstraction_runtime_globals, time_of_first_device_insertion));
	for (controller_index = 0; controller_index < MAXIMUM_GAMEPADS; controller_index++)
	{
		set_default_game_input_preferences(
			&input_abstraction_globals.player_control_preferences[controller_index]);
		input_abstraction_globals.controller_available[controller_index] =
			input_has_gamepad((short)controller_index);
	}
	input_abstraction_reset_controller_detection_timer();
	input_abstraction_globals.initialized = TRUE;

	return;
}

void input_abstraction_dispose(
	void)
{
	csmemset(
		&input_abstraction_globals,
		0,
		offsetof(struct input_abstraction_runtime_globals, time_of_first_device_insertion));

	return;
}

void input_abstraction_reset_controller_detection_timer(
	void)
{
	input_abstraction_globals.device_enumeration_startup_timer = system_milliseconds();

	return;
}

void input_abstraction_get_local_player_preferences(
	short local_player_index,
	struct game_input_preferences *preferences)
{
	match_assert(
		"c:\\halo\\SOURCE\\input\\input_abstraction.c",
		495,
		(local_player_index>=0) && (local_player_index<MAXIMUM_GAMEPADS));
	match_assert(
		"c:\\halo\\SOURCE\\input\\input_abstraction.c",
		496,
		preferences);

	csmemcpy(
		preferences,
		&input_abstraction_globals.player_control_preferences[local_player_index],
		sizeof(*preferences));

	return;
}

void input_abstraction_update_local_player_preferences(
	short controller_index,
	struct game_input_preferences const *preferences)
{
	match_assert(
		"c:\\halo\\SOURCE\\input\\input_abstraction.c",
		507,
		(controller_index>=0) && (controller_index<MAXIMUM_GAMEPADS));
	match_assert(
		"c:\\halo\\SOURCE\\input\\input_abstraction.c",
		508,
		preferences);
	match_vassert(
		"c:\\halo\\SOURCE\\input\\input_abstraction.c",
		511,
		preferences->game_control_to_xbox_buttons[8] == _gamepad_binary_button_start &&
			preferences->game_control_to_xbox_buttons[9] == _gamepad_binary_button_back,
		"invalid controller preferences; can't remap start & back buttons");

	csmemcpy(
		&input_abstraction_globals.player_control_preferences[controller_index],
		preferences,
		sizeof(*preferences));

	return;
}

struct game_input_state *input_abstraction_get_input_state(
	short local_player_index)
{
	match_assert(
		"c:\\halo\\SOURCE\\input\\input_abstraction.c",
		521,
		(local_player_index>=0) && (local_player_index<MAXIMUM_GAMEPADS));

	return &input_abstraction_globals.input_states[local_player_index];
}

void input_abstraction_update_device_changes(
	unsigned long device_change_flags)
{
	if (input_abstraction_globals.initialized)
	{
		if (device_change_flags &&
			(system_milliseconds() - input_abstraction_globals.device_enumeration_startup_timer >= 2000 ||
			(input_abstraction_globals.time_of_first_device_insertion &&
			system_milliseconds() - input_abstraction_globals.time_of_first_device_insertion >= 2000)))
		{
			error(
				_error_silent,
				"stopping bink playback to due to change in input devices");
			bink_playback_stop();
		}

		if ((device_change_flags & 0xFFF000) &&
			!input_abstraction_globals.time_of_first_device_insertion)
		{
			input_abstraction_globals.time_of_first_device_insertion = system_milliseconds();
		}
	}

	return;
}

void input_abstraction_update(
	void)
{
	long controller_index;

	TAG_BLOCK_GET_ELEMENT(
		&scenario_get_game_globals()->player_control,
		0,
		struct game_globals_player_control);
	for (controller_index = 0; controller_index < MAXIMUM_GAMEPADS; controller_index++)
	{
		struct gamepad_state const *gamepad = input_get_gamepad_state((short)controller_index);

		if (gamepad)
		{
			struct game_input_state *state = &input_abstraction_globals.input_states[controller_index];
			real left_angle;
			real right_angle;
			real_point2d left_stick;
			real_point2d right_stick;
			long control_index;
			boolean invert_look;
			byte dpad_up;

			player_look_yaw_rate[controller_index] = input_abstraction_globals.player_control_preferences[controller_index].yaw_rate;
			player_look_pitch_rate[controller_index] = input_abstraction_globals.player_control_preferences[controller_index].pitch_rate;
			{
				real scale;

				left_angle = arctangent(gamepad->sticks[_gamepad_stick_left].y, gamepad->sticks[_gamepad_stick_left].x);
				scale = 1.0 / MAX(fabs(sine(left_angle)), fabs(cosine(left_angle)));
				left_stick.x = PIN(gamepad->sticks[_gamepad_stick_left].x * gamepad_axis_normalization_scale * scale, -1.f, 1.f);
				left_stick.y = PIN(gamepad->sticks[_gamepad_stick_left].y * gamepad_axis_normalization_scale * scale, -1.f, 1.f);
			}
			{
				real scale;

				right_angle = arctangent(gamepad->sticks[_gamepad_stick_right].y, gamepad->sticks[_gamepad_stick_right].x);
				scale = 1.0 / MAX(fabs(sine(right_angle)), fabs(cosine(right_angle)));
				right_stick.x = PIN(gamepad->sticks[_gamepad_stick_right].x * gamepad_axis_normalization_scale * scale, -1.f, 1.f);
				right_stick.y = PIN(gamepad->sticks[_gamepad_stick_right].y * gamepad_axis_normalization_scale * scale, -1.f, 1.f);
			}
			for (control_index = 0; control_index < NUMBER_OF_GAME_CONTROLS; control_index++)
			{
				state->buttons[control_index] =
					gamepad->buttons[input_abstraction_globals.player_control_preferences[controller_index].game_control_to_xbox_buttons[control_index]];
			}

			if (input_abstraction_globals.player_control_preferences[controller_index].joystick_controls == _joystick_controls_legacy ||
				input_abstraction_globals.player_control_preferences[controller_index].joystick_controls == _joystick_controls_legacy_southpaw)
			{
				short left_quadrant = (left_stick.x < 0.f ? 1 : 0) | (left_stick.y < 0.f ? 2 : 0);
				short right_quadrant = (right_stick.x < 0.f ? 1 : 0) | (right_stick.y < 0.f ? 2 : 0);
				real left_difference = left_angle - stick_direction_angles[left_quadrant];
				real right_difference = right_angle - stick_direction_angles[right_quadrant];
				real left_magnitude = square_root(left_stick.x * left_stick.x + left_stick.y * left_stick.y);
				real right_magnitude = square_root(right_stick.x * right_stick.x + right_stick.y * right_stick.y);

				if (fabs(left_difference) < LEFT_STICK_DIAGONAL_SNAP_ANGLE)
				{
					real absolute_angle = fabs(left_angle);

					if (absolute_angle < STICK_DIAGONAL_ANGLE ||
						absolute_angle > STICK_SECOND_QUADRANT_DIAGONAL_ANGLE)
					{
						left_stick.x = (left_stick.x < 0.f ? -1 : 1) * left_magnitude;
						left_stick.y = (left_stick.y < 0.f ? -1 : 1) * left_magnitude *
							(1.0 - fabs(left_difference) * STICK_DIAGONAL_BLEND_SCALE);
					}
					else
					{
						left_stick.y = (left_stick.y < 0.f ? -1 : 1) * left_magnitude;
						left_stick.x = (left_stick.x < 0.f ? -1 : 1) * left_magnitude *
							(1.0 - fabs(left_difference) * STICK_DIAGONAL_BLEND_SCALE);
					}
				}
				else
				{
					if (fabs(left_stick.x) > fabs(left_stick.y))
					{
						left_stick.x = (left_stick.x < 0.f ? -1 : 1) * left_magnitude;
						left_stick.y = 0.f;
					}
					else
					{
						left_stick.y = (left_stick.y < 0.f ? -1 : 1) * left_magnitude;
						left_stick.x = 0.f;
					}
				}

				if (fabs(right_difference) < RIGHT_STICK_DIAGONAL_SNAP_ANGLE)
				{
					real absolute_angle = fabs(right_angle);

					if (absolute_angle < STICK_DIAGONAL_ANGLE ||
						absolute_angle > STICK_SECOND_QUADRANT_DIAGONAL_ANGLE)
					{
						right_stick.x = (right_stick.x < 0.f ? -1 : 1) * right_magnitude;
						right_stick.y = (right_stick.y < 0.f ? -1 : 1) * right_magnitude *
							(1.0 - fabs(right_difference) * STICK_DIAGONAL_BLEND_SCALE);
					}
					else
					{
						right_stick.y = (right_stick.y < 0.f ? -1 : 1) * right_magnitude;
						right_stick.x = (right_stick.x < 0.f ? -1 : 1) * right_magnitude *
							(1.0 - fabs(right_difference) * STICK_DIAGONAL_BLEND_SCALE);
					}
				}
				else
				{
					if (fabs(right_stick.x) > fabs(right_stick.y))
					{
						right_stick.x = (right_stick.x < 0.f ? -1 : 1) * right_magnitude;
						right_stick.y = 0.f;
					}
					else
					{
						right_stick.y = (right_stick.y < 0.f ? -1 : 1) * right_magnitude;
						right_stick.x = 0.f;
					}
				}
			}

			invert_look = input_abstraction_globals.player_control_preferences[controller_index].invert_look;
			if (!invert_look && input_abstraction_globals.player_control_preferences[controller_index].invert_look_aircraft_control)
			{
				invert_look = local_player_is_piloting_aircraft((short)controller_index);
			}
			/* port: in a Forge session its player's d-pad up is the monitor
			and Spartan button (port/common/modes/forge/game/forge.c): not a step forward
			or a look up for its Spartan */
			dpad_up = gamepad->buttons[_gamepad_binary_button_dpad_up];
#ifndef HALO_CONSOLE_NO_FORGE
			if (dpad_up && forge_takes_dpad_up((short)controller_index))
				dpad_up = 0;
#endif
			switch (input_abstraction_globals.player_control_preferences[controller_index].joystick_controls)
			{
				case _joystick_controls_default:
					if (gamepad->buttons[_gamepad_binary_button_dpad_left])
					{
						state->strafe = 1.f;
					}
					else if (gamepad->buttons[_gamepad_binary_button_dpad_right])
					{
						state->strafe = -1.f;
					}
					else
					{
						state->strafe = -left_stick.x;
					}
					if (dpad_up)
					{
						state->forward_movement = 1.f;
					}
					else if (gamepad->buttons[_gamepad_binary_button_dpad_down])
					{
						state->forward_movement = -1.f;
					}
					else
					{
						state->forward_movement = left_stick.y;
					}
					state->yaw = -right_stick.x;
					state->pitch = (invert_look ? -1.f : 1.f) * right_stick.y;
					break;
				case _joystick_controls_southpaw:
					if (gamepad->buttons[_gamepad_binary_button_dpad_left])
					{
						state->yaw = 1.f;
					}
					else if (gamepad->buttons[_gamepad_binary_button_dpad_right])
					{
						state->yaw = -1.f;
					}
					else
					{
						state->yaw = -left_stick.x;
					}
					if (dpad_up)
					{
						state->pitch = invert_look ? -1.f : 1.f;
					}
					else if (gamepad->buttons[_gamepad_binary_button_dpad_down])
					{
						state->pitch = invert_look ? 1.f : -1.f;
					}
					else
					{
						state->pitch = (invert_look ? -1.f : 1.f) * left_stick.y;
					}
					state->forward_movement = right_stick.y;
					state->strafe = -right_stick.x;
					break;
				case _joystick_controls_legacy:
					if (gamepad->buttons[_gamepad_binary_button_dpad_left])
					{
						state->yaw = 1.f;
					}
					else if (gamepad->buttons[_gamepad_binary_button_dpad_right])
					{
						state->yaw = -1.f;
					}
					else
					{
						state->yaw = -left_stick.x;
					}
					if (dpad_up)
					{
						state->forward_movement = 1.f;
					}
					else if (gamepad->buttons[_gamepad_binary_button_dpad_down])
					{
						state->forward_movement = -1.f;
					}
					else
					{
						state->forward_movement = left_stick.y;
					}
					state->strafe = -right_stick.x;
					state->pitch = (invert_look ? -1.f : 1.f) * right_stick.y;
					break;
				case _joystick_controls_legacy_southpaw:
					if (gamepad->buttons[_gamepad_binary_button_dpad_left])
					{
						state->strafe = 1.f;
					}
					else if (gamepad->buttons[_gamepad_binary_button_dpad_right])
					{
						state->strafe = -1.f;
					}
					else
					{
						state->strafe = -left_stick.x;
					}
					if (dpad_up)
					{
						state->pitch = invert_look ? -1.f : 1.f;
					}
					else if (gamepad->buttons[_gamepad_binary_button_dpad_down])
					{
						state->pitch = invert_look ? 1.f : -1.f;
					}
					else
					{
						state->pitch = (invert_look ? -1.f : 1.f) * left_stick.y;
					}
					state->forward_movement = right_stick.y;
					state->yaw = -right_stick.x;
					break;
				default:
					error(_error_silent, "unknown joystick preset");
					break;
			}
#ifdef HALO_CUSTOM_EDITION
			/* port: Halo PC's gamepad thresholds a map's scripts set (1, the
			stick as it is, unless they do) */
			if (controller_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
			{
				state->forward_movement = input_script_stick_movement(state->forward_movement,
					input_script_movement[controller_index][_input_script_gamepad_forward_threshold]);
				state->strafe = input_script_stick_movement(state->strafe,
					input_script_movement[controller_index][_input_script_gamepad_strafe_threshold]);
			}
#endif
			keyboard_controls_update(controller_index, state);
			input_abstraction_globals.controller_available[controller_index] = TRUE;
		}
		else
		{
			if (input_abstraction_globals.controller_available[controller_index])
			{
				short error_controller = (short)controller_index;
				short error_code;
				boolean pause_game;
				boolean show_error = TRUE;

				if (main_menu_is_active())
				{
					long available_controllers = 0;
					long index = 0;

					do
					{
						if (input_abstraction_globals.controller_available[index])
						{
							available_controllers++;
						}
						index++;
					}
					while (index < MAXIMUM_GAMEPADS);
					pause_game = FALSE;
					error_code = _error_controller_unplugged;
					if (available_controllers >= 2)
					{
						if (player_ui_get_single_player_local_player_controller(0) != controller_index &&
							player_ui_get_single_player_local_player_controller(1) != controller_index &&
							player_ui_get_single_player_local_player_controller(2) != controller_index &&
							player_ui_get_single_player_local_player_controller(3) != controller_index &&
							!player_ui_local_player_wants_to_play_multiplayer((short)controller_index))
						{
							show_error = FALSE;
						}
					}
					else
					{
						if (player_ui_get_single_player_local_player_controller(0) != controller_index &&
							player_ui_get_single_player_local_player_controller(1) != controller_index &&
							player_ui_get_single_player_local_player_controller(2) != controller_index &&
							player_ui_get_single_player_local_player_controller(3) != controller_index &&
							!player_ui_local_player_wants_to_play_multiplayer((short)controller_index))
						{
							error_controller = NONE;
						}
					}
				}
				else if (global_network_game_client_get())
				{
					pause_game = FALSE;
					error_code = _error_controller_unplugged;
					show_error = local_player_exists(controller_index);
				}
				else
				{
					pause_game = TRUE;
					error_code = _error_controller_unplugged_start_to_continue;
					show_error = local_player_exists(controller_index);
				}
				if (show_error == TRUE)
				{
					if (virtual_keyboard_active())
					{
						virtual_keyboard_close();
					}
					display_error_deferred(error_code, error_controller, pause_game, pause_game);
				}
			}
			input_abstraction_globals.controller_available[controller_index] = FALSE;
		}
	}

	return;
}

/* ---------- private code */

/* port: whether the controller's local player sits in a vehicle's seat */
static boolean local_player_is_seated(
	short controller_index)
{
	long player_index;
	struct player_datum *player;
	struct unit_datum *unit;

	if (controller_index < 0 || controller_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return FALSE;
	player_index = local_player_get_player_index(controller_index);
	player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	unit = player ? unit_try_and_get(player->unit_index) : NULL;
	return unit && unit->object.parent_object_index != NONE && unit->unit.parent_seat_index != NONE;
}

static boolean local_player_is_piloting_aircraft(
	short controller_index)
{
	boolean piloting_aircraft = FALSE;
	long player_index;

	match_assert(
		"c:\\halo\\SOURCE\\input\\input_abstraction.c",
		569,
		(controller_index>=0) && (controller_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS));
	player_index = local_player_get_player_index(controller_index);
	if (player_index != NONE)
	{
		struct player_datum *player = player_try_and_get(player_index);

		if (player)
		{
			struct unit_datum *unit = unit_try_and_get(player->unit_index);

			if (unit && unit->object.parent_object_index != NONE && unit->unit.parent_seat_index != NONE)
			{
				struct unit_datum *vehicle = vehicle_get(unit->object.parent_object_index);
				struct vehicle_definition *definition = vehicle_specific_definition_get(vehicle->definition_index);

				if (definition->vehicle_type == _vehicle_type_human_plane ||
					definition->vehicle_type == _vehicle_type_alien_fighter)
				{
					struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
						&definition->unit.unit.seats,
						unit->unit.parent_seat_index,
						struct unit_seat);

					if (TEST_FLAG(seat->flags, _unit_seat_driver_bit))
					{
						piloting_aircraft = TRUE;
					}
				}
			}
		}
	}

	return piloting_aircraft;
}

static void set_default_game_input_preferences(
	struct game_input_preferences *preferences)
{
	preferences->pitch_rate = 60.f;
	preferences->yaw_rate = 120.f;
	preferences->game_control_to_xbox_buttons[_game_control_jump] = _gamepad_analog_button_a;
	preferences->game_control_to_xbox_buttons[_game_control_switch_grenades] = _gamepad_analog_button_black;
	preferences->game_control_to_xbox_buttons[_game_control_action] = _gamepad_analog_button_x;
	preferences->game_control_to_xbox_buttons[_game_control_switch_weapons] = _gamepad_analog_button_y;
	preferences->game_control_to_xbox_buttons[_game_control_melee] = _gamepad_analog_button_b;
	preferences->game_control_to_xbox_buttons[_game_control_flashlight] = _gamepad_analog_button_white;
	preferences->game_control_to_xbox_buttons[_game_control_grenade] = _gamepad_analog_button_left_trigger;
	preferences->game_control_to_xbox_buttons[_game_control_primary_trigger] = _gamepad_analog_button_right_trigger;
	preferences->game_control_to_xbox_buttons[_game_control_start] = _gamepad_binary_button_start;
	preferences->game_control_to_xbox_buttons[_game_control_back] = _gamepad_binary_button_back;
	preferences->game_control_to_xbox_buttons[_game_control_crouch] = _gamepad_binary_button_left_thumb;
	preferences->game_control_to_xbox_buttons[_game_control_zoom] = _gamepad_binary_button_right_thumb;
	preferences->joystick_controls = _joystick_controls_default;
	preferences->invert_look = FALSE;
	preferences->invert_look_aircraft_control = FALSE; HALO2_HOOK_GAME_BUTTONS(preferences->game_control_to_xbox_buttons)
#if !defined(HALO_CONSOLE_NO_CONTROLS) && !defined(HALO_CONSOLE_NO_STUBBS)
	/* port: Stubbs mode's default is Stubbs the Zombie's own (A jump, B
	flatulence, X melee, Y use: port/common/input/host/controller_layout.c) */
	if (stubbs_mode_active())
	{
		controller_layout_set_stubbs(TRUE);
		controller_layout_preset(CONTROLLER_PRESET_DEFAULT, NULL, preferences->game_control_to_xbox_buttons);
	}
#endif

	return;
}

HALO2(boolean input_abstraction_default_stick_layout(short controller_index) { /* port: whether the left stick moves the player (the default layout: Halo 3's stick reading, h3_spec_physics.c) */ return controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS && input_abstraction_globals.player_control_preferences[controller_index].joystick_controls == _joystick_controls_default; })
HALO2(void input_abstraction_test_stick_layout(short controller_index, short layout) { /* port, tests only: "@equip gp phys layout N" (h3_spec_physics.c) */ if (controller_index >= 0 && controller_index < MAXIMUM_GAMEPADS) input_abstraction_globals.player_control_preferences[controller_index].joystick_controls = layout; })
