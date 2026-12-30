/*
INPUT_ABSTRACTION.H

header included in hcex build.
*/

#ifndef __INPUT_ABSTRACTION_H
#define __INPUT_ABSTRACTION_H
#pragma once

/* ---------- headers */

#include "cseries/cseries.h"

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct game_input_preferences
{
	real yaw_rate;
	real pitch_rate;
	byte game_control_to_xbox_buttons[12];
	short joystick_controls;
	boolean invert_look;
	boolean invert_look_aircraft_control;
};

struct game_input_state;

typedef char verify_game_input_preferences_size[
	sizeof(struct game_input_preferences) == 0x18 ? 1 : -1];

/* ---------- prototypes/INPUT_ABSTRACTION.C */

void input_abstraction_initialize(
	void);
void input_abstraction_dispose(
	void);
void input_abstraction_update(
	void);
void input_abstraction_update_device_changes(
	unsigned long device_change_flags);
void input_abstraction_reset_controller_detection_timer(
	void);
void input_abstraction_get_local_player_preferences(
	short local_player_index,
	struct game_input_preferences *preferences);
void input_abstraction_update_local_player_preferences(
	short controller_index,
	struct game_input_preferences const *preferences);
struct game_input_state *input_abstraction_get_input_state(
	short local_player_index);
/* port: the keyboard and mouse's own controls (input_abstraction.c) */
boolean input_abstraction_port_reload(
	short controller_index);
byte input_abstraction_port_accept(
	short controller_index);
byte input_abstraction_port_back(
	short controller_index);
boolean input_abstraction_port_action_only(
	short controller_index);
boolean input_abstraction_port_crouch(
	short controller_index);
real input_abstraction_port_primary_trigger(
	short controller_index);
/* port: the keyboard's key for a button icon (hud_messaging.c and
ui_widget.c's hud_icon_type), while it shows the keys (Halo PC's prompts) */
boolean input_abstraction_port_icon_key(
	short local_player_index,
	short icon_type,
	boolean menus,
	wchar_t *text,
	long count);
void input_abstraction_port_back_word(
	wchar_t *message,
	long count);
#ifdef HALO_CUSTOM_EDITION
/* port: Halo PC's movement settings a map's scripts set for a local player
(set_digital_forward_throttle and the rest, hs.c): how far the movement keys
move it, forward and sideways, and how far a stick must be pushed to move it
at full speed, forward and sideways. All 1 at each map's start (the keys'
whole way, a stick's whole push: as without them) */
enum
{
	_input_script_digital_forward_throttle,
	_input_script_digital_strafe_throttle,
	_input_script_gamepad_forward_threshold,
	_input_script_gamepad_strafe_threshold,
	NUMBER_OF_INPUT_SCRIPT_MOVEMENT_SETTINGS
};
void input_abstraction_script_movement_set(
	short local_player_index,
	short setting,
	real value);
real input_abstraction_script_movement_get(
	short local_player_index,
	short setting);
void input_abstraction_script_movement_reset(
	void);
#endif

/* ---------- globals */

/* ---------- public code */

#endif // __INPUT_ABSTRACTION_H
