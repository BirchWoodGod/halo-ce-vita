/*
PLAYER_CONTROL.C

symbols in this file:
000A56F0 0050:
	_player_control_get (0000)
000A5740 0020:
	_player_control_initialize (0000)
000A5760 0010:
	_player_control_dispose (0000)
000A5770 0010:
	_player_control_dispose_from_old_map (0000)
000A5780 0020:
	_player_control_camera_control_is_active (0000)
000A57A0 0030:
	_scripted_player_control_set_camera_control (0000)
000A57D0 0060:
	_player_control_inhibit_buttons (0000)
000A5830 00f0:
	_evaluate_piecewise_linear_function (0000)
000A5920 0010:
	_player_action_clear (0000)
000A5930 0060:
	_player_control_get_aiming_unit_index (0000)
000A5990 0070:
	_player_control_get_target_object_index (0000)
000A5A00 00b0:
	_player_control_get_field_of_view (0000)
000A5AB0 0130:
	_player_control_get_unit_camera_info (0000)
000A5BE0 0050:
	_player_control_get_unit_index (0000)
000A5C30 0080:
	_player_control_get_desired_weapon (0000)
000A5CB0 0050:
	_player_control_get_autoaim_level (0000)
000A5D00 0040:
	_unit_get_local_player_index (0000)
000A5D40 0050:
	_players_unzoom_all (0000)
000A5D90 0050:
	_player_control_unzoom (0000)
000A5DE0 0020:
	_player_control_get_zoom_level (0000)
000A5E00 0020:
	_player_control_action_test_reset (0000)
000A5E20 0020:
	_player_control_action_test_accept (0000)
000A5E40 0020:
	_player_control_action_test_back (0000)
000A5E60 0020:
	_player_control_action_test_action (0000)
000A5E80 0010:
	_player_control_action_test_jump (0000)
000A5E90 0010:
	_player_control_action_test_primary_trigger (0000)
000A5EA0 0010:
	_player_control_action_test_grenade_trigger (0000)
000A5EB0 0010:
	_player_control_action_test_zoom (0000)
000A5EC0 0020:
	_player_control_action_test_move_relative_all_directions (0000)
000A5EE0 0020:
	_player_control_action_test_look_relative_all_directions (0000)
000A5F00 0010:
	_player_control_action_test_look_relative_left (0000)
000A5F10 0010:
	_player_control_action_test_look_relative_right (0000)
000A5F20 0010:
	_player_control_action_test_look_relative_up (0000)
000A5F30 0010:
	_player_control_action_test_look_relative_down (0000)
000A5F40 0200:
	_player_control_action_test_check_reset_input_blob (0000)
000A6140 0040:
	_signed_angular_difference (0000)
000A6180 0050:
	_limit2d (0000)
000A61D0 0040:
	_interpolate_scalar (0000)
000A6210 0120:
	_player_control_set_facing (0000)
000A6330 00f0:
	_player_control_new_unit (0000)
000A6420 0d80:
	_get_local_player_input_blob (0000)
000A71A0 00e0:
	_player_control_get_facing_angles (0000)
000A7280 0030:
	_player_control_get_facing_direction (0000)
000A72B0 0050:
	_player_control_set_desired_weapon (0000)
000A7300 0630:
	_player_control_modify_desired_angles (0000)
000A7930 0090:
	_player_control_initialize_for_new_map (0000)
000A79C0 0620:
	_handle_one_player_input (0000)
000A7FE0 0080:
	_player_control_update (0000)
000A8060 0040:
	_player_control_permanent_impulse (0000)
0025C614 0016:
	??_C@_0BG@KLOMMKO@player_control_update?$AA@ (0000)
0025C62C 000c:
	_MOUSE_YAW_SCALE (0000)
	_MOUSE_PITCH_SCALE (0004)
0025C638 0025:
	??_C@_0CF@CDJDDDIC@c?3?2halo?2SOURCE?2game?2player_contr@ (0000)
0025C660 0017:
	??_C@_0BH@GDMLDNGJ@player?5control?5globals?$AA@ (0000)
0025C678 0046:
	??_C@_0EG@FFIEHMMD@function?5?$CG?$CG?5low_index?$DO?$DN0?5?$CG?$CG?5low_@ (0000)
0025C6C0 0004:
	__real@3f9c61aa (0000)
0025C6C4 000c:
	??_C@_0M@KHNJLLND@camera_info?$AA@ (0000)
0025C6D0 0004:
	__real@c0490fdb (0000)
0025C6D4 0023:
	??_C@_0CD@PHGHILFD@player_control?9?$DOdesired_angles?4y@ (0000)
0025C6F8 0025:
	??_C@_0CF@JIDICGJ@player_control?9?$DOdesired_angles?4p@ (0000)
0025C720 0017:
	??_C@_0BH@BJMHFMPG@input?9?$DOprimary_trigger?$AA@ (0000)
0025C738 0004:
	__real@3f75dcc7 (0000)
0025C73C 0004:
	__real@3d567750 (0000)
0025C740 0004:
	__real@bd567750 (0000)
0025C744 0004:
	__real@3dd67750 (0000)
0025C748 0004:
	__real@bdd67750 (0000)
0025C74C 0027:
	??_C@_0CH@OIFLGJJD@constants?9?$DOlook_acceleration_tim@ (0000)
0025C774 0021:
	??_C@_0CB@KGNPCEEG@constants?9?$DOlook_function?4count?$DO1@ (0000)
0025C798 002e:
	??_C@_0CO@HHADHJPE@valid_euler_angles2d?$CI?$CGplayer?9?$DOde@ (0000)
0025C7C8 0004:
	__real@bfbf0243 (0000)
0025C7CC 0004:
	__real@3fbf0243 (0000)
0025C7D0 0004:
	__real@3c490fdb (0000)
0025C7D4 0004:
	__real@bc490fdb (0000)
0025C7D8 0004:
	__real@3da3d70a (0000)
0025C7DC 001d:
	??_C@_0BN@JFNDAOJI@player?9?$DOdesired_angles?4pitch?$AA@ (0000)
0025C800 0008:
	__real@3fe45f3060000000 (0000)
0025C808 001a:
	??_C@_0BK@GKNPAGDI@action?4desired_facing?4yaw?$AA@ (0000)
0025C824 001c:
	??_C@_0BM@BMIDFCCA@action?4desired_facing?4pitch?$AA@ (0000)
0025C840 0018:
	??_C@_0BI@OPEALALJ@player?9?$DOprimary_trigger?$AA@ (0000)
0025C858 001b:
	??_C@_0BL@MOACFICP@player?9?$DOdesired_angles?4yaw?$AA@ (0000)
0025C874 0006:
	??_C@_05NCGEDJPM@delta?$AA@ (0000)
002DE808 0600:
	_player_autoaim_flag (0000)
	_player_magnetism_flag (0001)
	_controls_swapped (0002)
	_player_look_zoomed_scale (0004)
0043EE30 002b:
	_player_control_globals (0000)
	_debug_input_target (0004)
	_player_look_yaw_rate (0008)
	_player_look_pitch_rate (0018)
	_controls_enable_crouch (0028)
	_controls_enable_doubled_spin (0029)
	_controls_swap_doubled_spin_state (002a)
*/

/* ---------- headers */

#include "cseries.h"
#define limit2d limit2d_inline
#include "game/game.h"
#undef limit2d
#include "game/player_control_runtime.h"
#include "players.h"
#include "player_queues_new.h"

#include "game/aim_assist.h"
#include "game/game_globals.h"
#include "camera/director.h"
#include "cseries/profile.h"
#include "cutscene/cinematics.h"
#include "input/input.h"
#include "input/input_abstraction.h"
#include "interface/ui_widget.h"
#include "interface/player_ui.h"
#include "items/weapons.h"
#include "main/main.h"
#include "objects/objects.h"
#include "physics/collision_usage.h"
#include "saved games/game_state.h"
#include "scenario/scenario.h"
#include "units/bipeds.h"
#include "units/unit_definitions.h"
#include "units/units.h"
#include "units/vehicle_definitions.h"
#include "units/vehicles.h"
#include "mcc_seats.h" /* port: port/common/mcc/game/mcc_seats.c */

#include "real_math.h"
#include "network_coop.h" /* port: port/linux/game/network_coop.c */
#include "stubbs_mode.h" /* port: port/common/modes/stubbs/game/stubbs_mode.c */
#include "shadowrun_mode.h" /* port: port/common/modes/shadowrun/game/shadowrun_mode.c */
#include "shadowrun_buy_menu.h" /* port: port/common/modes/shadowrun/game/shadowrun_buy_menu.c */
#include "shadowrun_test_carry.h"
#include "stubbs_functions.h" /* port: port/common/modes/stubbs/game/stubbs_functions.c */
#include "stubbs_engine.h" /* port: port/common/modes/stubbs/game/stubbs_engine.c */
#include "stubbs_possession.h" /* port: port/common/modes/stubbs/game/stubbs_possession.c */
#include "main/console.h" /* port: console_is_active */

/* ---------- constants */

enum control_button
{
	_button_jump = 0,
	_button_switch_grenade,
	_button_action_reload,
	_button_switch_weapon,
	_button_melee_attack,
	_button_flashlight,
	_button_throw_grenade,
	_button_fire,
	_button_start,
	_button_back,
	_button_crouch,
	_button_scope_zoom,
	NUMBER_OF_ACTION_CONTROL_BUTTONS,
};

enum mouse_button
{
	_mouse_button_left = 0,
	_mouse_button_middle,
	_mouse_button_right,
	NUMBER_OF_MOUSE_BUTTONS = 4,
};

real const MOUSE_YAW_SCALE = 0.0031415927f;
real const MOUSE_PITCH_SCALE = 0.0031415927f;

enum
{
	_player_control_action_bit,
	_player_control_jump_bit,
	_player_control_accept_bit,
	_player_control_back_bit,
	_player_control_primary_trigger_bit,
	_player_control_grenade_trigger_bit,
	_player_control_zoom_bit,
	_player_control_look_relative_up_bit,
	_player_control_look_relative_down_bit,
	_player_control_look_relative_left_bit,
	_player_control_look_relative_right_bit,
	_player_control_move_relative_forward_bit,
	_player_control_move_relative_backward_bit,
	_player_control_move_relative_right_bit,
	_player_control_move_relative_left_bit,
};

enum
{
	_player_control_camera_control_disabled_bit,
	_player_control_look_relative_all_directions_flags = 0x780,
	_player_control_move_relative_all_directions_flags = 0x7800,
};

enum
{
	_player_control_rotate_weapons_bit,
	_player_control_rotate_grenades_bit,
	_player_control_input_zoom_bit,
	_player_control_debug_rotate_units_bit,
	_player_control_debug_rotate_all_units_bit,
	_player_control_debug_ninja_rope_bit,
};

/* ---------- macros */

#define valid_euler_angles2d(angles) ( \
	valid_real((angles)->pitch) && \
	(angles)->pitch <= DEGREES_TO_RADIANS(85.5f) && \
	(angles)->pitch >= -DEGREES_TO_RADIANS(85.5f) && \
	valid_real((angles)->yaw) && \
	(angles)->yaw <= _pi * 2.f && \
	(angles)->yaw >= 0.f)

/* ---------- structures */

struct input_blob
{
	real_vector2d throttle;
	real primary_trigger;
	real_euler_angles2d facing_delta;
	boolean accept;
	boolean back;
	byte pad16[2];
	unsigned long unit_control_flags;
	unsigned long player_control_flags;
};

struct game_input_state
{
	byte buttons[12];
	real forward_movement;
	real strafe;
	real yaw;
	real pitch;
};

struct mouse_state
{
	long x;
	long y;
	long wheel;
	byte buttons[NUMBER_OF_MOUSE_BUTTONS];
};

typedef char input_blob_size_assert[
	sizeof(struct input_blob) == sizeof(struct player_action) ? 1 : -1];
typedef char game_input_state_size_assert[
	sizeof(struct game_input_state) == 0x1C ? 1 : -1];
typedef char mouse_state_size_assert[
	sizeof(struct mouse_state) == 0x10 ? 1 : -1];
typedef char mouse_state_buttons_offset_assert[
	offsetof(struct mouse_state, buttons) == 0xC ? 1 : -1];

struct player_control_globals_data
{
	unsigned long action_flags;
	unsigned long action_test_flags;
	unsigned long suppressed_action_flags;
	unsigned long flags;
	struct player_control players[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
};

typedef char player_control_globals_size_assert[
	sizeof(struct player_control_globals_data) == 0x110 ? 1 : -1];
typedef char player_control_globals_players_offset_assert[
	offsetof(struct player_control_globals_data, players) == 0x10 ? 1 : -1];
typedef char player_control_globals_action_test_flags_offset_assert[
	offsetof(struct player_control_globals_data, action_test_flags) == 0x4 ? 1 : -1];
typedef char player_control_globals_suppressed_action_flags_offset_assert[
	offsetof(struct player_control_globals_data, suppressed_action_flags) == 0x8 ? 1 : -1];
typedef char player_control_globals_flags_offset_assert[
	offsetof(struct player_control_globals_data, flags) == 0xC ? 1 : -1];

/* ---------- prototypes */

struct player_control *player_control_get(
	short local_player_index);
void player_control_dispose_from_old_map(
	void);
static void player_control_modify_desired_angles(
	short local_player_index,
	real delta_yaw,
	real delta_pitch);
static void player_action_clear(
	struct input_blob *input);
static void player_control_action_test_check_reset_input_blob(
	short local_player_index,
	struct input_blob *input);
static void get_local_player_input_blob(
	short local_player_index,
	real time_delta_sec,
	struct input_blob *input);
static void handle_one_player_input(
	short local_player_index,
	real time_delta_sec);
long player_control_get_desired_weapon(
	short local_player_index,
	long unit_index);
static boolean player_control_camera_control_is_active(
	void);

/* ---------- globals */

boolean player_autoaim_flag = TRUE;
boolean player_magnetism_flag = TRUE;
boolean controls_swapped = TRUE;
real player_look_zoomed_scale = 0.5f;

/* port: how much a zoomed view turns, on top of the zoom's own slowing
(retail's turn divided by the magnification): input.mouse_zoom_sensitivity
for the mouse and input.stick_zoom_sensitivity for the stick, 1 (100%) by
default; a build without them (the original Xbox's) reads 0, retail's 1 */
static real player_control_zoom_sensitivity(
	boolean mouse)
{
	extern double config_real(char const *name);
	extern unsigned long config_changes(void);
	static unsigned long read_at = (unsigned long)-1;
	static real sensitivities[2] = { 1.f, 1.f };

	if (read_at != config_changes())
	{
		short index;

		read_at = config_changes();
		for (index = 0; index < 2; index++)
		{
			real value = (real)config_real(index ? "input.mouse_zoom_sensitivity" : "input.stick_zoom_sensitivity");

			sensitivities[index] = valid_real(value) && value > 0.f ? PIN(value, 0.1f, 4.f) : 1.f;
		}
	}
	return sensitivities[mouse ? 1 : 0];
}

static struct profile_section player_control_update_section = {"player_control_update", NONE, TRUE};

static struct player_control_globals_data *player_control_globals;
short debug_input_target = 0;
real player_look_yaw_rate[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS] = {0};
real player_look_pitch_rate[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS] = {0};
boolean controls_enable_crouch = FALSE;
/* (port: a game mode's say over the crouch button - Halo 3 mode's "toggle crouch" setting, h3_menu.c -,
given the local player and whether the button is held, answering whether the unit crouches; NULL,
as on every other build: the button itself) */
boolean (*player_control_crouch_filter)(short local_player_index, boolean held) = NULL;
boolean controls_enable_doubled_spin = FALSE;
boolean controls_swap_doubled_spin_state = FALSE;
/* The native builds read input once a frame and draw several frames per
30 Hz tick (port/linux/game/render_interpolation.c). The pitch autolevel and
limits were stepped once per input update, a tick on the Xbox, so they step
by the ticks the frame lasted; an impulse applied from a tick steps by one. */
static real player_control_angle_step_ticks = 1.f;
static real player_control_autolevel_time[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
/* port: each local player's movement and look change as player control
made them from the sticks, keys and mouse (sensitivity and inversion
applied), kept before the director's inhibit zeroes them: the debug camera
flies by them (player_control_get_debug_camera_input, director.c) */
static real_vector2d player_control_debug_camera_throttle[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
static real_euler_angles2d player_control_debug_camera_facing[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

/* ---------- public code */

short unit_get_local_player_index(
	long unit_index)
{
	long player_index = unit_get(unit_index)->unit.player_index;

	if (player_index!=NONE)
	{
		/* port: a unit can keep the index of a player who is gone, and the
		renderer asks between ticks (render_interpolation_view_turn). A gone
		player is no local player; one still there answers as before */
		struct player_datum *player = player_try_and_get(player_index);

		return player ? player->local_player_index : NONE;
	}

	return NONE;
}


void player_control_initialize(
	void)
{
	player_control_globals = game_state_malloc(
		"player control globals",
		NULL,
		sizeof(*player_control_globals));
	return;
}

struct player_control *player_control_get(
	short local_player_index)
{
	match_assert("c:\\halo\\SOURCE\\game\\player_control.c", 0xB1,
		local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);
	return &player_control_globals->players[local_player_index];
}

void player_control_dispose(
	void)
{
	return;
}

void player_control_dispose_from_old_map(
	void)
{
	return;
}

static boolean player_control_camera_control_is_active(
	void)
{
	return (boolean)(!TEST_FLAG(
		player_control_globals->flags,
		_player_control_camera_control_disabled_bit) &&
		!game_time_get_paused());
}

boolean scripted_player_control_set_camera_control(
	boolean camera_control)
{
	SET_FLAG(
		player_control_globals->flags,
		_player_control_camera_control_disabled_bit,
		!camera_control);
	return camera_control;
}

void player_control_inhibit_buttons(
	short local_player_index,
	word action_flags,
	boolean persistent)
{
	struct player_control *control = player_control_get(local_player_index);

	control->inhibited_button_bit_vector |= action_flags;
	if (persistent)
	{
		control->reset_button_when_released_bit_vector |= action_flags;
	}
	return;
}

long player_control_get_target_object_index(
	short local_player_index)
{
	struct player_control *control = player_control_get(local_player_index);

	if (object_try_and_get(control->target_object_index))
	{
		return control->target_object_index;
	}
	return NONE;
}

real player_control_get_field_of_view(
	short local_player_index)
{
	struct player_control *control = player_control_get(local_player_index);
	real field_of_view = DEGREES_TO_RADIANS(70.f);

	if (control->unit_index != NONE)
	{
		struct unit_datum *unit = unit_get(control->unit_index);
		struct unit_definition *definition = unit_definition_get(unit->definition_index);
		long weapon_index = unit_inventory_get_weapon(
			control->unit_index,
			unit->unit.current_weapon_index);

		if (weapon_index != NONE)
		{
			field_of_view = weapon_get_field_of_view(
				weapon_index,
				definition->unit.camera_field_of_view,
				control->zoom_level);
		}
		else
		{
			field_of_view = definition->unit.camera_field_of_view;
		}
	}
	return field_of_view;
}

void player_control_get_unit_camera_info(
	short local_player_index,
	struct player_control_unit_camera_info *camera_info)
{
	struct player_control *control;
	struct unit_datum *unit;

	match_assert("c:\\halo\\SOURCE\\game\\player_control.c", 0x402, camera_info);
	camera_info->camera = NULL;
	control = player_control_get(local_player_index);
	camera_info->unit_index = control->unit_index;
	camera_info->seat_index = NONE;

	if (camera_info->unit_index != NONE)
	{
		unit = unit_get(camera_info->unit_index);
		unit_get_camera_position(camera_info->unit_index, &camera_info->position);

		if (unit->object.parent_object_index != NONE)
		{
			struct unit_datum *vehicle = vehicle_try_and_get(
				unit->object.parent_object_index);

			if (vehicle)
			{
				struct unit_definition *definition = vehicle_definition_get(
					vehicle->definition_index);
				struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
					&definition->unit.seats,
					unit->unit.parent_seat_index,
					struct unit_seat);

				camera_info->unit_index = unit->object.parent_object_index;
				camera_info->camera = &seat->camera;
				camera_info->seat_index = unit->unit.parent_seat_index;
				unit = unit_get(camera_info->unit_index);
			}
		}

		/* port: MCC biped seats carry the same authored camera as vehicles. */
		mcc_seat_camera(camera_info);
		if (camera_info->seat_index == NONE)
		{
			camera_info->camera = &unit_definition_get(unit->definition_index)->unit.camera;
		}
	}
	return;
}

real evaluate_piecewise_linear_function(
	short count,
	real const *function,
	real input)
{
	boolean negate = TRUE;
	short low_index;
	short high_index;
	real result;

	if (!(input < 0.f))
	{
		negate = FALSE;
	}
	input = PIN(fabs(input) * (count - 1), 0.0, (real)count - 1.f);
	low_index = PIN((short)input, 0, count - 1);
	high_index = MIN(low_index + 1, count - 1);
	match_assert("c:\\halo\\SOURCE\\game\\player_control.c", 0x14B,
		function && low_index>=0 && low_index<=high_index && high_index<count);
	result = (function[high_index] - function[low_index]) *
		(input - low_index) + function[low_index];
	if (negate)
	{
		result = -result;
	}
	return result;
}

static void player_action_clear(
	struct input_blob *input)
{
	csmemset(
		input,
		0,
		sizeof(*input));

	return;
}

/* port: whether a menu of the player's own is up (a network game's pause
menu, which pauses nothing): its controller drives the menu, not the player,
whose D-pad and sticks would otherwise move them as they move about it. The
buttons still held as it closes are let go of first (ui_widget_delete). */
static boolean player_control_port_menu_has_controller(
	short local_player_index)
{
	long player_index = local_player_get_player_index(local_player_index);
	struct player_datum *player;
	short gamepad_index;

	/* (none when the player has just left the game: the local player still
	names them until the game exits, and player_get faulted, macOS crash
	report on 0.8.0c) */
	player = player_index != NONE ? player_try_and_get(player_index) : NULL;
	if (!player)
		return FALSE;
	gamepad_index = player->local_player_index;
#ifdef HALO_GUIDE
	/* (the Guide: the first player's controls are its own while it is
	open, port/common/ui/game/guide.c) */
	{
		extern boolean guide_takes_player(void);

		if (gamepad_index == 0 && guide_takes_player())
			return TRUE;
	}
#endif
	HALO2({ extern boolean h2_menu_pause_has_controller(short); /* port: a Halo 2 level's pause has the first controller (h2_menu.c) */ if (h2_menu_pause_has_controller(gamepad_index)) return TRUE; extern boolean h3_pause_has_controller(short); /* (a Halo 3 level's, h3_pause.c) */ if (h3_pause_has_controller(gamepad_index)) return TRUE; })
	return gamepad_index >= 0 && gamepad_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS &&
		ui_widgets_active_for_local_player(gamepad_index);
}

static void handle_one_player_input(
	short local_player_index,
	real time_delta_sec)
{
	struct player_control *player = player_control_get(local_player_index);
	struct game_globals_player_control *constants = TAG_BLOCK_GET_ELEMENT(
		&scenario_get_game_globals()->player_control,
		0,
		struct game_globals_player_control);
	struct input_blob input;
	long current_weapon_index;

	csmemset(
		&input,
		0xFA,
		sizeof(input));
	get_local_player_input_blob(
		local_player_index,
		time_delta_sec,
		&input);
	if (local_player_get_player_index(local_player_index) != NONE)
	{
		match_assert_valid_real(
			"c:\\halo\\SOURCE\\game\\player_control.c",
			0x2CE,
			player->desired_angles.pitch);
		match_assert_valid_real(
			"c:\\halo\\SOURCE\\game\\player_control.c",
			0x2CF,
			player->desired_angles.yaw);
	}

	/* port: (a menu over the player's controller takes its input before
	the debug camera's copy is kept; the director's inhibit after it) */
	if (player_control_port_menu_has_controller(local_player_index))
	{
		csmemset(&input, 0, sizeof(input));
	}
	player_control_debug_camera_throttle[local_player_index] = input.throttle;
	player_control_debug_camera_facing[local_player_index] = input.facing_delta;
	if (director_inhibited_input(local_player_index))
	{
		csmemset(&input, 0, sizeof(input));
	}

	if (game_connection() == _game_connection_local)
	{
		if (TEST_FLAG(input.player_control_flags, _player_control_debug_rotate_units_bit) ||
			TEST_FLAG(input.player_control_flags, _player_control_debug_rotate_all_units_bit))
		{
			long unit_index = TEST_FLAG(
				input.player_control_flags,
				_player_control_debug_rotate_all_units_bit)
				? units_debug_get_next_unit(player->unit_index)
				: units_debug_get_closest_unit(player->unit_index);

			if (unit_index != NONE)
			{
				players_set_local_player_unit(local_player_index, unit_index);
			}
		}
		/* port: Stubbs's hand (Stubbs mode only: port/common/modes/stubbs/game/stubbs_engine.c) */
		if (stubbs_mode_active())
			stubbs_engine_player_input(local_player_index, &input.player_control_flags,
				FLAG(_player_control_rotate_grenades_bit), FLAG(_player_control_rotate_weapons_bit),
				&input.unit_control_flags, &input.throttle);
		/* port: and the hand on a human's head (port/common/modes/stubbs/game/stubbs_possession.c) */
		if (stubbs_mode_active())
			stubbs_possession_player_input(local_player_index, input.unit_control_flags);
		if (TEST_FLAG(input.player_control_flags, _player_control_debug_ninja_rope_bit) &&
			player->unit_index != NONE)
		{
			unit_debug_ninja_rope(player->unit_index);
		}
	}

	/* port: the Shadowrun prototype's buy menu, magic wheel and casts take
	their buttons and stick first (port/common/modes/shadowrun/game/shadowrun_buy_menu.c) */
	if (shadowrun_mode_active())
	{
		shadowrun_buy_menu_player_input(local_player_index, &input.throttle.i, &input.throttle.j,
			&input.unit_control_flags, input.accept, input.back);
		shadowrun_test_carry_input(local_player_index, &input.throttle.i, &input.throttle.j, &input.unit_control_flags);
	}

	if (player->unit_index != NONE)
	{
		struct unit_datum *unit = unit_get(player->unit_index);
		short must_be_readied_weapon;

		unit_definition_get(unit->definition_index);
		current_weapon_index = unit_inventory_get_weapon(
			player->unit_index,
			unit->unit.current_weapon_index);
		if (player->desired_weapon_index == NONE ||
			unit_inventory_get_weapon(
				player->unit_index,
				player->desired_weapon_index) == NONE)
		{
			player->desired_weapon_index = unit->unit.desired_weapon_index;
		}

		if (TEST_FLAG(input.player_control_flags, _player_control_rotate_weapons_bit) ||
			unit_inventory_get_weapon(
				player->unit_index,
				player->desired_weapon_index) == NONE ||
			player->desired_weapon_index == NONE)
		{
			player->desired_weapon_index = unit_inventory_next_weapon(
				player->unit_index,
				player->desired_weapon_index,
				TEST_FLAG(input.player_control_flags, _player_control_rotate_weapons_bit));
			player->zoom_level = NONE;
		}

		must_be_readied_weapon = unit_inventory_get_must_be_readied_weapon(
			player->unit_index);
		HALO2({ extern boolean h2_assault_carrier_swap(long, short, boolean); /* port: Halo 2's Assault, the carrier's weapon switch drops the bomb: his action asks for no weapon, which players.c takes as the drop on every machine, in place of the bomb chosen again (h2_assault.c) */ if (must_be_readied_weapon != NONE && h2_assault_carrier_swap(player->unit_index, must_be_readied_weapon, TEST_FLAG(input.player_control_flags, _player_control_rotate_weapons_bit))) { must_be_readied_weapon = NONE; player->desired_weapon_index = NONE; } })
		if (must_be_readied_weapon != NONE &&
			player->desired_weapon_index != must_be_readied_weapon)
		{
			player->desired_weapon_index = must_be_readied_weapon;
			player->zoom_level = NONE;
		}

		if (player->desired_grenade_index == NONE ||
			!unit_get_grenade_count(
				player->unit_index,
				player->desired_grenade_index))
		{
			player->desired_grenade_index = unit->unit.desired_grenade_index;
		}
		if (TEST_FLAG(input.player_control_flags, _player_control_rotate_grenades_bit) ||
			!unit_get_grenade_count(
				player->unit_index,
				player->desired_grenade_index) ||
			player->desired_grenade_index == NONE)
		{
			player->desired_grenade_index = unit_inventory_next_grenade(
				player->unit_index,
				player->desired_grenade_index,
				1);
		}

		if (TEST_FLAG(input.player_control_flags, _player_control_input_zoom_bit) &&
			player_control_camera_control_is_active() &&
			current_weapon_index != NONE &&
			!cinematic_in_progress())
		{
			player->zoom_level = weapon_rotate_zoom_level(
				current_weapon_index,
				player->zoom_level);
		}

		HALO2({ void h2_scripts_look_test_input(real *, real *); /* port: Halo 2's look test (01a): the stick's push noted, the view turned only up or down while it runs (h2_scripts.c; a Halo 2 level only) */ h2_scripts_look_test_input(&input.facing_delta.yaw, &input.facing_delta.pitch); })
		if (!director_inhibited_facing(local_player_index))
		{
			player_control_angle_step_ticks = time_delta_sec * TICKS_PER_SECOND;
			player_control_modify_desired_angles(
				local_player_index,
				input.facing_delta.yaw,
				input.facing_delta.pitch);
			player_control_angle_step_ticks = 1.f;
		}

		if (unit->object.parent_object_index == NONE)
		{
			if (player_ui_autolevel_enabled(local_player_index) &&
				fabs(player->throttle.i) > 0.5 &&
				input.facing_delta.pitch < 0.0001f &&
				player->magnetism_level < 0.0001f)
			{
				/* count ticks, not frames (see player_control_angle_step_ticks) */
				long ticks;

				player_control_autolevel_time[local_player_index] += time_delta_sec * TICKS_PER_SECOND;
				ticks = (long)player_control_autolevel_time[local_player_index];
				player_control_autolevel_time[local_player_index] -= (real)ticks;
				player->autolevel_ticks = (char)PIN(
					player->autolevel_ticks + ticks,
					0,
					127);
				player->use_autolevel =
					player->autolevel_ticks > constants->minimum_autolevel_enabled_ticks;
			}
			else
			{
				player_control_autolevel_time[local_player_index] = 0.f;
				player->autolevel_ticks = 0;
				player->use_autolevel = FALSE;
			}
		}
		else
		{
			player->use_autolevel = FALSE;
		}
	}

	HALO2_RANGE({ extern real h2_range_trigger_override(void); real range_trigger = h2_range_trigger_override(); if (range_trigger >= 0.0f && local_player_index == 0) { input.primary_trigger = range_trigger; SET_FLAG(input.unit_control_flags, _unit_control_weapon_primary_trigger_bit, range_trigger > 0.0f); } { extern unsigned long h2_range_control_flags(real *forward); real range_forward = 0.0f; unsigned long range_flags = h2_range_control_flags(&range_forward); if (local_player_index == 0) { input.unit_control_flags |= range_flags; if (range_forward != 0.0f) input.throttle.i = range_forward; } } }) player->control_flags = input.unit_control_flags;
	player->throttle = input.throttle;
	player->primary_trigger = input.primary_trigger;
	match_assert_valid_real(
		"c:\\halo\\SOURCE\\game\\player_control.c",
		0x351,
		player->primary_trigger);

	if (local_player_get_player_index(local_player_index) != NONE)
	{
		struct player_action action;

		match_assert_valid_real(
			"c:\\halo\\SOURCE\\game\\player_control.c",
			0x35D,
			player->desired_angles.pitch);
		match_assert_valid_real(
			"c:\\halo\\SOURCE\\game\\player_control.c",
			0x35E,
			player->desired_angles.yaw);
		match_assert_valid_real(
			"c:\\halo\\SOURCE\\game\\player_control.c",
			0x35F,
			player->primary_trigger);

		action.desired_facing = player->desired_angles;
		action.control_flags = player->control_flags;
		action.desired_weapon_index = player->desired_weapon_index;
		action.desired_grenade_index = player->desired_grenade_index;
		action.desired_zoom_level = player->zoom_level;
		action.throttle = player->throttle;
		action.primary_trigger = player->primary_trigger;

		match_assert_valid_real(
			"c:\\halo\\SOURCE\\game\\player_control.c",
			0x369,
			action.desired_facing.pitch);
		match_assert_valid_real(
			"c:\\halo\\SOURCE\\game\\player_control.c",
			0x36A,
			action.desired_facing.yaw);
		update_client_queue(&action);
	}

	return;
}

/* port: a local player's movement (throttle, -1 to 1 forward and left) and
look change (radians this update) as player control last made them, before
the director's inhibit (the debug camera's: director.c) */
void player_control_get_debug_camera_input(
	short local_player_index,
	real_vector2d *throttle,
	real_euler_angles2d *facing_delta)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
	{
		csmemset(throttle, 0, sizeof(*throttle));
		csmemset(facing_delta, 0, sizeof(*facing_delta));
		return;
	}
	*throttle = player_control_debug_camera_throttle[local_player_index];
	*facing_delta = player_control_debug_camera_facing[local_player_index];

	return;
}

boolean player_control_update(
	real time_delta_sec)
{
	short local_player_index;

	profile_enter(player_control_update_section);
	collision_log_begin_period(2);
	update_client_queue_push();
	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		handle_one_player_input(local_player_index, time_delta_sec);
	}
	collision_log_end_period();
	profile_exit(player_control_update_section);

	return FALSE;
}

long player_control_get_aiming_unit_index(
	short local_player_index)
{
	struct player_control *control = player_control_get(local_player_index);

	return unit_get_aiming_unit_index(control->unit_index);
}

long player_control_get_unit_index(
	short local_player_index)
{
	match_assert("c:\\halo\\SOURCE\\game\\player_control.c", 0xB1,
		local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);
	return player_control_globals->players[local_player_index].unit_index;
}

short player_control_get_zoom_level(
	short local_player_index)
{
	short zoom_level = NONE;

	if (local_player_index != NONE)
	{
		zoom_level = player_control_get(local_player_index)->zoom_level;
	}
	return zoom_level;
}

real player_control_get_autoaim_level(
	short local_player_index)
{
	match_assert("c:\\halo\\SOURCE\\game\\player_control.c", 0xB1,
		local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);
	return player_control_globals->players[local_player_index].autoaim_level;
}

long player_control_get_desired_weapon(
	short local_player_index,
	long unit_index)
{
	struct player_control *control = player_control_get(local_player_index);
	long weapon_index = NONE;

	if (control->unit_index != unit_index ||
		(weapon_index = unit_inventory_get_weapon(
			unit_index,
			control->desired_weapon_index)) == NONE)
	{
		weapon_index = unit_inventory_get_weapon(
			unit_index,
			unit_get(unit_index)->unit.current_weapon_index);
	}
	return weapon_index;
}

void players_unzoom_all(
	void)
{
	short local_player_index;

	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		player_control_get(local_player_index)->zoom_level = NONE;
	}
	return;
}

void player_control_unzoom(
	long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long player_index = unit->unit.player_index;

	if (player_index != NONE)
	{
		struct player_datum *player = player_get(player_index);

		if (player->local_player_index != NONE)
		{
			player_control_get(player->local_player_index)->zoom_level = NONE;
		}
#ifdef HALO_SERVER
		/* port: a Custom Edition player's choices are kept for it as a local
		player's are here (port/common/server/host/server_ce.c) */
		else
		{
			void server_ce_unzoom(long player_index);

			server_ce_unzoom(player_index);
		}
#endif
	}
	return;
}

real_euler_angles2d const *player_control_get_facing_angles(
	short local_player_index)
{
	struct player_control *player = player_control_get(local_player_index);

	match_assert(
		"c:\\halo\\SOURCE\\game\\player_control.c",
		0x3C0,
		valid_euler_angles2d(&player->desired_angles));
	return &player->desired_angles;
}

real_vector3d *player_control_get_facing_direction(
	short local_player_index,
	real_vector3d *facing_direction)
{
	player_aiming_vector_from_facing(
		local_player_get_player_index(local_player_index),
		facing_direction,
		player_control_get_facing_angles(local_player_index));
	return facing_direction;
}

void player_control_set_desired_weapon(
	long unit_index,
	short desired_weapon_index)
{
	struct unit_datum *unit = unit_get(unit_index);

	if (unit->unit.player_index != NONE)
	{
		struct player_datum *player = player_get(unit->unit.player_index);

		if (player->local_player_index != NONE)
		{
			player_control_get(player->local_player_index)->desired_weapon_index =
				desired_weapon_index;
		}
#ifdef HALO_SERVER
		/* port: (as player_control_unzoom's) */
		else
		{
			void server_ce_set_desired_weapon(long player_index, short desired_weapon_index);

			server_ce_set_desired_weapon(unit->unit.player_index, desired_weapon_index);
		}
#endif
	}
	return;
}

boolean limit2d(
	real_vector2d *vector,
	real length)
{
	real dot = vector->i * vector->i + vector->j * vector->j;

	if (dot > length * length)
	{
		scale_vector2d(
			vector,
			length / square_root(dot),
			vector);

		return TRUE;
	}

	return FALSE;
}

void player_control_set_facing(
	short local_player_index,
	real_vector3d const *facing_direction)
{
	struct player_control *player_control = player_control_get(local_player_index);
	/* port: a facing straight up or down (a script teleporting a player onto
	a cutscene flag that faces so, #2372) has no yaw and a pitch past what a
	player can look: the yaw stays the one the player had, and the pitch
	stops where a player's look does, so player_control_get_facing_angles'
	check holds. Halo's own flags never face so; any other facing is as
	before. */
	real old_yaw = player_control->desired_angles.yaw;
	boolean vertical = facing_direction->i * facing_direction->i +
		facing_direction->j * facing_direction->j < _real_epsilon * _real_epsilon;

	euler_angles2d_from_vector3d(
		&player_control->desired_angles,
		facing_direction);
	if (vertical)
		player_control->desired_angles.yaw = valid_real(old_yaw) ? old_yaw : 0.f;
	player_control->desired_angles.pitch = PIN(player_control->desired_angles.pitch,
		-DEGREES_TO_RADIANS(85.5f), DEGREES_TO_RADIANS(85.5f));
	match_assert_valid_real(
		"c:\\halo\\SOURCE\\game\\player_control.c",
		0xBB,
		player_control->desired_angles.pitch);
	match_assert_valid_real(
		"c:\\halo\\SOURCE\\game\\player_control.c",
		0xBC,
		player_control->desired_angles.yaw);
	if (player_control->desired_angles.yaw < 0.f)
	{
		player_control->desired_angles.yaw += _pi * 2.f;
	}
	return;
}

void player_control_new_unit(
	short local_player_index,
	long unit_index)
{
	struct player_control *control = player_control_get(local_player_index);

	csmemset(control, 0, sizeof(*control));
	control->unit_index = unit_index;
	control->desired_weapon_index = NONE;
	control->desired_grenade_index = NONE;
	control->zoom_level = NONE;
	control->use_autolevel = FALSE;
	control->target_object_index = NONE;
	control->pitch_maximum = DEGREES_TO_RADIANS(85.5f);
	control->pitch_minimum = -DEGREES_TO_RADIANS(85.5f);
	control->inhibited_button_bit_vector = 0;
	control->reset_button_when_released_bit_vector = 0;

	if (unit_index != NONE)
	{
		struct unit_datum *unit = unit_get(unit_index);

		euler_angles2d_from_vector3d(
			&control->desired_angles,
			&unit->unit.desired_facing_vector);
		if (control->desired_angles.yaw < 0.f)
		{
			control->desired_angles.yaw += _pi * 2.f;
		}
		control->desired_weapon_index = unit->unit.desired_weapon_index;
		control->desired_grenade_index = unit->unit.desired_grenade_index;
		control->zoom_level = unit->unit.desired_zoom_level;
	}
	return;
}

static void get_local_player_input_blob(
	short local_player_index,
	real time_delta_sec,
	struct input_blob *input)
{
	long player_index = local_player_get_player_index(local_player_index);

	player_action_clear(input);
	if (player_index != NONE)
	{
		struct player_control *control = player_control_get(local_player_index);
		struct player_datum *player = player_get(player_index);
		short gamepad_index = player->local_player_index;
		boolean is_primary_player = gamepad_index == debug_input_target;

		if (gamepad_index != NONE && input_has_gamepad(gamepad_index))
		{
			struct game_globals_player_control *constants = TAG_BLOCK_GET_ELEMENT(
				&scenario_get_game_globals()->player_control,
				0,
				struct game_globals_player_control);
			struct gamepad_state const *gamepad = input_get_gamepad_state(gamepad_index);
			struct game_input_state *input_state = input_abstraction_get_input_state(gamepad_index);
			real look_yaw_rate = 0.f;
			real look_pitch_rate = 0.f;

			if (player->unit_index != NONE)
			{
				struct unit_datum *unit = unit_get(player->unit_index);

				look_yaw_rate = DEGREES_TO_RADIANS(
					player_look_yaw_rate[local_player_index]) *
					(1.f / TICKS_PER_SECOND);
				look_pitch_rate = DEGREES_TO_RADIANS(
					player_look_pitch_rate[local_player_index]) *
					(1.f / TICKS_PER_SECOND);
				if (unit->object.parent_object_index != NONE &&
					unit->unit.parent_seat_index != NONE)
				{
					struct unit_datum *parent_unit = unit_get(
						unit->object.parent_object_index);
					struct unit_definition *parent_definition = unit_definition_get(
						parent_unit->definition_index);
					struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
						&parent_definition->unit.seats,
						unit->unit.parent_seat_index,
						struct unit_seat);

					if (seat->yaw_rate > 0.f)
					{
						look_yaw_rate = DEGREES_TO_RADIANS(seat->yaw_rate) *
							(1.f / TICKS_PER_SECOND);
					}
					if (seat->pitch_rate > 0.f)
					{
						look_pitch_rate = DEGREES_TO_RADIANS(seat->pitch_rate) *
							(1.f / TICKS_PER_SECOND);
					}
				}
			}

			input->throttle.i = input_state->forward_movement;
			input->throttle.j = input_state->strafe; HALO2({ void h3_phys_throttle(real_vector2d *, short, long); /* port: Halo 3's stick in fifteenths (h3_spec_physics.c) */ h3_phys_throttle(&input->throttle, gamepad_index, player->unit_index); })
			{
				real absolute_pitch = fabs(input_state->pitch);
				real absolute_yaw = fabs(input_state->yaw);
				real look_scale = 1.f;
				real clamped_yaw;
				real clamped_pitch;

				if (absolute_pitch > 0.1f && absolute_yaw > 0.1f)
				{
					if (absolute_pitch > absolute_yaw)
					{
						absolute_yaw /= absolute_pitch;
						absolute_pitch = 1.f;
					}
					else
					{
						absolute_pitch /= absolute_yaw;
						absolute_yaw = 1.f;
					}
					look_scale = square_root(
						absolute_pitch * absolute_pitch +
						absolute_yaw * absolute_yaw);
				}
				clamped_yaw = PIN(input_state->yaw * look_scale, -1.f, 1.f);
				clamped_pitch = PIN(input_state->pitch * look_scale, -1.f, 1.f);

				if (player_control_camera_control_is_active())
				{
					long doubled_spin;
					real yaw_spin_scale;
					real pitch_spin_scale;
					real_euler_angles2d look_delta;

					if (input_state->buttons[_button_scope_zoom] &&
						controls_enable_doubled_spin)
					{
						doubled_spin = !controls_swap_doubled_spin_state;
					}
					else
					{
						doubled_spin = controls_swap_doubled_spin_state;
					}
					pitch_spin_scale = (real)(doubled_spin + 1);
					if (!input_state->buttons[_button_scope_zoom] ||
						!controls_enable_doubled_spin)
					{
						doubled_spin = controls_swap_doubled_spin_state;
					}
					else
					{
						doubled_spin = !controls_swap_doubled_spin_state;
					}
					yaw_spin_scale = (real)(doubled_spin + 1);
					match_assert(
						"c:\\halo\\SOURCE\\game\\player_control.c",
						0x1C8,
						constants->look_function.count>1);
					look_delta.yaw = evaluate_piecewise_linear_function(
						constants->look_function.count,
						xbox_pointer(constants->look_function.address),
						clamped_yaw) * yaw_spin_scale * look_yaw_rate;
					look_delta.pitch = evaluate_piecewise_linear_function(
						constants->look_function.count,
						xbox_pointer(constants->look_function.address),
						clamped_pitch) * pitch_spin_scale * look_pitch_rate;

					if (player->unit_index != NONE && control->zoom_level != NONE)
					{
						real inverse_zoom = 1.f / unit_get_zoom_magnification(
							player->unit_index,
							control->zoom_level);

						/* port: input.stick_zoom_sensitivity */
						inverse_zoom *= player_control_zoom_sensitivity(FALSE);
						look_delta.yaw *= inverse_zoom;
						look_delta.pitch *= inverse_zoom;
					}
					if (player->unit_index != NONE)
					{
						struct game_globals_player_information *player_information =
							TAG_BLOCK_GET_ELEMENT(
								&scenario_get_game_globals()->player_information,
								0,
								struct game_globals_player_information);
						struct unit_datum *unit = unit_get(player->unit_index);
						real stun_scale = 1.f - unit->unit.body_stun *
							player_information->stun_turning_penalty;

						look_delta.yaw *= stun_scale;
						look_delta.pitch *= stun_scale;
					}

					match_assert(
						"c:\\halo\\SOURCE\\game\\player_control.c",
						0x1E3,
						constants->look_acceleration_time>0.0f);
					if (fabs(clamped_yaw) >= constants->look_pegging_threshold)
					{
						real acceleration = PIN(
							control->look_acceleration_time /
								constants->look_acceleration_time,
							0.f,
							1.f);

						look_delta.yaw *= (constants->look_acceleration_scale - 1.f) *
							acceleration + 1.f;
						control->look_acceleration_time += time_delta_sec;
					}
					else
					{
						control->look_acceleration_time = 0.f;
					} HALO2({ void h2_spec_look_pitch_ramp(short, real, real, real *); /* port: Halo 2 ramps the pitch as it does the yaw, by its own time and scale (h2_spec_play.c) */ h2_spec_look_pitch_ramp(local_player_index, clamped_pitch, time_delta_sec, &look_delta.pitch); }) HALO2({ void h2_spec_foot_look(long, short, real, real, real *); /* port: a Halo 2 player on foot turns by Halo 2's look ramp, before aim assist (h2_spec_play.c) */ h2_spec_foot_look(player->unit_index, local_player_index, clamped_yaw, time_delta_sec, &look_delta.yaw); })

					{
						real_euler_angles2d target_angular_position;
						real_euler_angles2d target_angular_velocity;

						control->target_object_index = local_player_aim_assist(
							local_player_index,
							&control->autoaim_level,
							&control->magnetism_level,
							&target_angular_position,
							&target_angular_velocity);
						{
							/* no magnetism for the mouse (port/common/input/host/xinput_sdl.c) */
							extern int halo_linux_mouse_aiming(short gamepad_index);

							if (halo_linux_mouse_aiming(gamepad_index))
							{
								control->magnetism_level = 0.f;
							}
						}
						if (player_magnetism_flag && control->magnetism_level > 0.f &&
							(fabs(clamped_yaw) > _real_epsilon ||
							fabs(clamped_pitch) > _real_epsilon ||
							fabs(input->throttle.i) > _real_epsilon ||
							fabs(input->throttle.j) > _real_epsilon))
						{
							real game_speed = game_time_get_speed();
							real input_scale = 1.f - control->magnetism_level *
								PIN(constants->magnetism_friction, 0.f, 1.f);
							real magnetism_scale = control->magnetism_level *
								PIN(constants->magnetism_adhesion, 0.f, 1.f);

							if (game_players_are_double_speed())
							{
								game_speed *= 0.5f;
							}
							target_angular_velocity.yaw *= game_speed;
							target_angular_velocity.pitch *= game_speed;
							target_angular_velocity.yaw = PIN(
								target_angular_velocity.yaw,
								-DEGREES_TO_RADIANS(6.f),
								DEGREES_TO_RADIANS(6.f));
							target_angular_velocity.pitch = PIN(
								target_angular_velocity.pitch,
								-DEGREES_TO_RADIANS(3.f),
								DEGREES_TO_RADIANS(3.f));
							look_delta.yaw = target_angular_velocity.yaw * magnetism_scale +
								look_delta.yaw * input_scale;
							look_delta.pitch = target_angular_velocity.pitch * magnetism_scale +
								look_delta.pitch * input_scale;
						}
					}

					{
						real facing_scale = time_delta_sec * TICKS_PER_SECOND;

						input->facing_delta.yaw = facing_scale * look_delta.yaw;
						input->facing_delta.pitch = facing_scale * look_delta.pitch; HALO2({ void h2_spec_seat_look(long, short, real, real, real *); /* port: a Halo 2 driver's look rate (h2_spec_play.c) */ h2_spec_seat_look(player->unit_index, local_player_index, clamped_yaw, facing_scale, &input->facing_delta.yaw); void vehphys1_seat_look(long, short, real, real, real *); /* port: a Halo 3 driver's look 2.0 -> 5.0 deg an update (h2_vehphys1.inc) */ vehphys1_seat_look(player->unit_index, local_player_index, clamped_yaw, facing_scale, &input->facing_delta.yaw); })
					}
					{
						/* direct mouse aim (port/common/input/host/xinput_sdl.c) */
						extern int halo_linux_mouse_look(short gamepad_index, real *yaw, real *pitch);
						real mouse_yaw;
						real mouse_pitch;
						boolean mouse_free = TRUE;

#ifndef HALO_CONSOLE_NO_FORGE
						/* (port: Forge's monitor reads the mouse for its camera,
						after this, port/common/modes/forge/game/forge.c; its hidden unit
						does not take it) */
						{
							extern boolean forge_monitor_takes_mouse(short local_player_index);

							mouse_free = !forge_monitor_takes_mouse(local_player_index);
						}
#endif
						/* (port: read, and let go of, while the console is open) */
						if (mouse_free && halo_linux_mouse_look(gamepad_index, &mouse_yaw, &mouse_pitch) &&
							!console_is_active())
						{
							if (player->unit_index != NONE && control->zoom_level != NONE)
							{
								real inverse_zoom = 1.f / unit_get_zoom_magnification(
									player->unit_index,
									control->zoom_level);

								/* port: input.mouse_zoom_sensitivity */
								inverse_zoom *= player_control_zoom_sensitivity(TRUE);
								mouse_yaw *= inverse_zoom;
								mouse_pitch *= inverse_zoom;
							}
							input->facing_delta.yaw += mouse_yaw;
							input->facing_delta.pitch += mouse_pitch;
						}
					}
#ifdef HALO_PORT_GYRO_AIM
					{
						/* port: the controller's gyroscope (port/common/input/host/xinput_sdl.c),
						as the mouse's turn above, with its own invert; with
						input.gyro_aim = "zoom" only while zoomed in, for fine aiming
						(read and dropped otherwise, so that zooming in does not jump;
						and while the console is open, as the mouse's) */
						extern int halo_linux_gyro_look(short gamepad_index, real *yaw, real *pitch);
						extern int halo_linux_gyro_zoom_only(void);
						real gyro_yaw;
						real gyro_pitch;

						if (halo_linux_gyro_look(gamepad_index, &gyro_yaw, &gyro_pitch) &&
							!(control->zoom_level == NONE && halo_linux_gyro_zoom_only()) &&
							!console_is_active())
						{
							if (player->unit_index != NONE && control->zoom_level != NONE)
							{
								real inverse_zoom = 1.f / unit_get_zoom_magnification(
									player->unit_index,
									control->zoom_level);

								gyro_yaw *= inverse_zoom;
								gyro_pitch *= inverse_zoom;
							}
							input->facing_delta.yaw += gyro_yaw;
							input->facing_delta.pitch += gyro_pitch;
						}
					}
#endif
				}
				else
				{
					input->facing_delta.yaw = 0.f;
					input->facing_delta.pitch = 0.f;
				}
			}

			{
				byte effective_buttons[NUMBER_OF_ACTION_CONTROL_BUTTONS] = {0};
				word buttons_to_reset =
					control->inhibited_button_bit_vector &
					control->reset_button_when_released_bit_vector;
				long button_index;

				if (buttons_to_reset)
				{
					for (button_index = 0;
						button_index < NUMBER_OF_ACTION_CONTROL_BUTTONS;
						button_index++)
					{
						if (TEST_FLAG(buttons_to_reset, button_index) &&
							!input_state->buttons[button_index])
						{
							SET_FLAG(
								control->inhibited_button_bit_vector,
								button_index,
								FALSE);
							SET_FLAG(
								control->reset_button_when_released_bit_vector,
								button_index,
								FALSE);
						}
					}
				}
				for (button_index = 0;
					button_index < NUMBER_OF_ACTION_CONTROL_BUTTONS;
					button_index++)
				{
					if (!TEST_FLAG(
						control->inhibited_button_bit_vector,
						button_index))
					{
						effective_buttons[button_index] =
							input_state->buttons[button_index];
					}
				}

				if (player->unit_index != NONE)
				{
					struct biped_datum *biped = biped_try_and_get(player->unit_index);

					/* (crouching takes a stick short of all the way; port: the
					keyboard always moves all the way, so its crouch key
					crouches at any speed, as Halo PC's does) */
					if (biped &&
						(controls_enable_crouch ||
						TEST_FLAG(biped->biped.flags, _biped_airborne_bit) ||
						magnitude_squared2d(&input->throttle) < 0.98f * 0.98f ||
						input_abstraction_port_crouch(gamepad_index) HALO2(|| __extension__ ({ boolean h3_anim_spec(void); /* port: Halo 3 crouches at a full stick (crouch-walk 0.90 wu/s) */ h3_anim_spec(); })) HALO2(|| __extension__ ({ boolean h2_spec_crouch_full_stick(void); /* port: Halo 2 crouches at a full stick too (0.90 wu/s, h2_spec_play.c) */ h2_spec_crouch_full_stick(); }))))
					{
						SET_FLAG(
							input->unit_control_flags,
							_unit_control_crouch_modifier_bit,
							player_control_crouch_filter ?
								player_control_crouch_filter(local_player_index, effective_buttons[_button_crouch]!=0) :
								effective_buttons[_button_crouch]); HALO2({ boolean h2_spec_crouch_latch(short, boolean, boolean, real, boolean, boolean); /* port: Halo 2's crouch latches at its press, with the stick under half way or in the air (h2_spec_play.c) */ SET_FLAG(input->unit_control_flags, _unit_control_crouch_modifier_bit, h2_spec_crouch_latch(local_player_index, effective_buttons[_button_crouch] != 0, TEST_FLAG(biped->biped.flags, _biped_airborne_bit), magnitude_squared2d(&input->throttle), input_abstraction_port_crouch(gamepad_index), TEST_FLAG(input->unit_control_flags, _unit_control_crouch_modifier_bit))); })
					}
				}

				/* port: the fire control's pull, not how long it is held
				(input_abstraction_port_primary_trigger) */
				input->primary_trigger = effective_buttons[_button_fire] ?
					input_abstraction_port_primary_trigger(gamepad_index) : 0.f;
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_weapon_primary_trigger_bit,
					effective_buttons[_button_fire]);
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_throw_grenade_bit,
					effective_buttons[_button_throw_grenade]);
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_weapon_secondary_trigger_bit,
					effective_buttons[_button_throw_grenade]);
				SET_FLAG(
					input->player_control_flags,
					_player_control_input_zoom_bit,
					effective_buttons[_button_scope_zoom] == TRUE);
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_action_bit,
					effective_buttons[_button_action_reload]); HALO2({ extern void h3_spec_seat_hold(long unit_index, long held_ticks, boolean action_only, unsigned long *unit_control_flags); h3_spec_seat_hold(player->unit_index, effective_buttons[_button_action_reload], input_abstraction_port_action_only(gamepad_index), &input->unit_control_flags); /* port: Halo 3 takes a seat once the button has been held, not at its press (h3_spec_rules.c) */ })
				/* port: the keyboard's reload key (port/linux/include/
				halo_keyboard.h), which the controller's X shares with the
				action */
				if (!TEST_FLAG(control->inhibited_button_bit_vector, _button_action_reload) &&
					input_abstraction_port_reload(gamepad_index))
				{
					SET_FLAG(input->unit_control_flags, _unit_control_weapon_reload_bit, TRUE);
				}
				/* port: and its action key acts only, never reloading */
				if (TEST_FLAG(input->unit_control_flags, _unit_control_action_bit) &&
					input_abstraction_port_action_only(gamepad_index))
				{
					SET_FLAG(input->unit_control_flags, UNIT_CONTROL_PORT_ACTION_ONLY_BIT, TRUE);
				}
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_swap_weapons_bit,
					effective_buttons[_button_action_reload] >=
						constants->minimum_weapon_swap_ticks HALO2(+ __extension__ ({ short h3_anim_swap_ticks_extra(long, short, short); /* port: Halo 3 swaps in the 12th update after RB */ h3_anim_swap_ticks_extra(player->unit_index, constants->minimum_weapon_swap_ticks, effective_buttons[_button_action_reload]); })));
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_integrated_light_bit,
					effective_buttons[_button_flashlight]);
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_jump_bit,
					effective_buttons[_button_jump]);
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_use_equipment_bit,
					effective_buttons[_button_melee_attack]);
				SET_FLAG(
					input->player_control_flags,
					_player_control_rotate_weapons_bit,
					effective_buttons[_button_switch_weapon] == TRUE);
				HALO2({ boolean h3_anim_switch_on_release(short gamepad_index, byte held, boolean *rotate); boolean h3_rotate = FALSE; /* port: spec h3/animation.md AN-9: Halo 3's switch begins on Y's release */ if (h3_anim_switch_on_release((short)gamepad_index, effective_buttons[_button_switch_weapon], &h3_rotate)) SET_FLAG(input->player_control_flags, _player_control_rotate_weapons_bit, h3_rotate); }) HALO2({ boolean h2_dual_wield_switch_button(long, short, byte, boolean *, boolean *, boolean *); boolean h2_rotate = FALSE, h2_take = FALSE, h2_drop = FALSE; /* port: Halo 2's Y while dual wielding: held over a weapon that pairs it asks the take in the action, else it drops the left weapon on its release (h2_dual_wield.c) */ if (h2_dual_wield_switch_button(player->unit_index, (short)gamepad_index, effective_buttons[_button_switch_weapon], &h2_rotate, &h2_take, &h2_drop)) SET_FLAG(input->player_control_flags, _player_control_rotate_weapons_bit, h2_rotate); SET_FLAG(input->unit_control_flags, _unit_control_dual_wield_bit, h2_take); SET_FLAG(input->unit_control_flags, _unit_control_drop_left_bit, h2_drop); })
				SET_FLAG(
					input->player_control_flags,
					_player_control_rotate_grenades_bit,
					effective_buttons[_button_switch_grenade] == TRUE);
				HALO2({ boolean h3_level_direct_loaded(void); boolean h3_dual_wield_bumpers(long, short, byte, byte, boolean *); boolean h3_take = FALSE; /* port: a Halo 3 level's pad: the left bumper held over a weapon that pairs takes it into the left hand, and each bumper reloads its own hand's weapon while two are held (h2_dual_wield.c) */ if (h3_level_direct_loaded() && h3_dual_wield_bumpers(player->unit_index, (short)gamepad_index, effective_buttons[_button_switch_grenade], effective_buttons[_button_action_reload], &h3_take)) { SET_FLAG(input->player_control_flags, _player_control_rotate_grenades_bit, FALSE); if (h3_take) SET_FLAG(input->unit_control_flags, _unit_control_dual_wield_bit, TRUE); } })

				if (!TEST_FLAG(
					control->inhibited_button_bit_vector,
					_button_back))
				{
					input->back = gamepad->buttons[_gamepad_analog_button_b];
					/* port: and the keyboard's key for it */
					if (!input->back)
						input->back = input_abstraction_port_back(gamepad_index);
				}
				if (!TEST_FLAG(
					control->inhibited_button_bit_vector,
					_button_action_reload))
				{
					input->accept = gamepad->buttons[_gamepad_analog_button_a];
					/* port: and the keyboard's jump key */
					if (!input->accept)
						input->accept = input_abstraction_port_accept(gamepad_index);
				}
			}
		}
		else
		{
			struct mouse_state const *mouse = input_get_mouse_state();

			if (mouse && is_primary_player)
			{
				mouse = input_get_mouse_state();
				input->throttle.i =
					(real)(!!input_key_is_down(_key_w) - !!input_key_is_down(_key_s));
				input->throttle.j =
					(real)(!!input_key_is_down(_key_a) - !!input_key_is_down(_key_d));
				if (player_control_camera_control_is_active())
				{
					input->facing_delta.yaw = -(real)mouse->x * MOUSE_YAW_SCALE;
					input->facing_delta.pitch = -(real)mouse->y * MOUSE_PITCH_SCALE;
				}
				else
				{
					input->facing_delta.yaw = 0.f;
					input->facing_delta.pitch = 0.f;
				}

				SET_FLAG(
					input->unit_control_flags,
					_unit_control_look_dont_turn_bit,
					input_key_is_down(_key_shift));
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_force_alert_bit,
					input_key_is_down(_key_alt));
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_crouch_modifier_bit,
					input_key_is_down(_key_control));
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_jump_bit,
					input_key_is_down(_key_space));
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_action_bit,
					input_key_is_down(_key_q));
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_integrated_light_bit,
					input_key_is_down(_key_x));
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_weapon_reload_bit,
					input_key_is_down(_key_r));
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_weapon_primary_trigger_bit,
					mouse->buttons[_mouse_button_left]);
				SET_FLAG(
					input->unit_control_flags,
					_unit_control_throw_grenade_bit,
					mouse->buttons[_mouse_button_right]);
				SET_FLAG(
					input->player_control_flags,
					_player_control_input_zoom_bit,
					input_key_is_down(_key_z) == TRUE);
				SET_FLAG(
					input->player_control_flags,
					_player_control_rotate_weapons_bit,
					input_key_is_down(_key_e) == TRUE);
				input->primary_trigger = TEST_FLAG(
					input->unit_control_flags,
					_unit_control_weapon_primary_trigger_bit) ? 1.f : 0.f;
			}
		}

		SET_FLAG(
			input->player_control_flags,
			_player_control_debug_rotate_units_bit,
			input_key_is_down(_key_backslash) == TRUE);
		SET_FLAG(
			input->player_control_flags,
			_player_control_debug_rotate_all_units_bit,
			input_key_is_down(_key_right_bracket) == TRUE);
		SET_FLAG(
			input->player_control_flags,
			_player_control_debug_ninja_rope_bit,
			input_key_is_down(_key_left_bracket) == TRUE);
		SET_FLAG(
			input->unit_control_flags,
			_unit_control_user_animation1_bit,
			input_key_is_down(_key_1) == TRUE);
		SET_FLAG(
			input->unit_control_flags,
			_unit_control_user_animation2_bit,
			input_key_is_down(_key_2) == TRUE);

		if (magnitude_squared2d(&input->throttle) > 1.f HALO2(&& magnitude_squared2d(&input->throttle) > __extension__ ({ real h3_phys_throttle_most(long); /* port: Halo 3's full diagonal, 2.244 wu/s (h3_spec_physics.c) */ h3_phys_throttle_most(player->unit_index); })))
		{
			real scale = 1.f / square_root(magnitude_squared2d(&input->throttle));

			input->throttle.i *= scale;
			input->throttle.j *= scale;
		}
	}

	/* port: and Stubbs the Zombie's action tests, beside Halo's (Stubbs mode
	only: port/common/modes/stubbs/game/stubbs_functions.c) */
	if (stubbs_mode_active())
	{
		stubbs_functions_action_note(local_player_index, input->unit_control_flags,
			TEST_FLAG(input->player_control_flags, _player_control_rotate_grenades_bit),
			TEST_FLAG(input->player_control_flags, _player_control_rotate_weapons_bit),
			input->throttle.i, input->throttle.j);
	}
	player_control_action_test_check_reset_input_blob(local_player_index, input);
	match_assert_valid_real(
		"c:\\halo\\SOURCE\\game\\player_control.c",
		0x2B6,
		input->primary_trigger);

	return;
}

void player_control_action_test_reset(
	void)
{
	struct player_control_globals_data *globals = player_control_globals;

	globals->action_flags = 0;
	globals->action_test_flags = 0;
	/* port: Stubbs the Zombie's too (Stubbs mode only) */
	if (stubbs_mode_active())
		stubbs_functions_action_reset();
	return;
}

boolean player_control_action_test_accept(
	void)
{
	struct player_control_globals_data *globals = player_control_globals;

	globals->action_test_flags |= FLAG(_player_control_accept_bit);
	globals->suppressed_action_flags |= FLAG(_player_control_accept_bit);
	return TEST_FLAG(
		globals->action_flags,
		_player_control_accept_bit);
}

boolean player_control_action_test_back(
	void)
{
	struct player_control_globals_data *globals = player_control_globals;

	globals->action_test_flags |= FLAG(_player_control_back_bit);
	globals->suppressed_action_flags |= FLAG(_player_control_back_bit);
	return TEST_FLAG(
		globals->action_flags,
		_player_control_back_bit);
}

boolean player_control_action_test_action(
	void)
{
	struct player_control_globals_data *globals = player_control_globals;

	globals->action_test_flags |= FLAG(_player_control_action_bit);
	globals->suppressed_action_flags |= FLAG(_player_control_action_bit);
	return TEST_FLAG(
		globals->action_flags,
		_player_control_action_bit);
}

boolean player_control_action_test_jump(
	void)
{
	return TEST_FLAG(
		player_control_globals->action_flags,
		_player_control_jump_bit);
}

boolean player_control_action_test_primary_trigger(
	void)
{
	return TEST_FLAG(
		player_control_globals->action_flags,
		_player_control_primary_trigger_bit);
}

boolean player_control_action_test_grenade_trigger(
	void)
{
	return TEST_FLAG(
		player_control_globals->action_flags,
		_player_control_grenade_trigger_bit);
}

boolean player_control_action_test_zoom(
	void)
{
	return TEST_FLAG(
		player_control_globals->action_flags,
		_player_control_zoom_bit);
}

boolean player_control_action_test_look_relative_left(
	void)
{
	return TEST_FLAG(
		player_control_globals->action_flags,
		_player_control_look_relative_left_bit);
}

boolean player_control_action_test_look_relative_right(
	void)
{
	return TEST_FLAG(
		player_control_globals->action_flags,
		_player_control_look_relative_right_bit);
}

boolean player_control_action_test_look_relative_up(
	void)
{
	return TEST_FLAG(
		player_control_globals->action_flags,
		_player_control_look_relative_up_bit);
}

boolean player_control_action_test_look_relative_down(
	void)
{
	return TEST_FLAG(
		player_control_globals->action_flags,
		_player_control_look_relative_down_bit);
}

boolean player_control_action_test_move_relative_all_directions(
	void)
{
	return !(~player_control_globals->action_flags &
		_player_control_move_relative_all_directions_flags);
}

boolean player_control_action_test_look_relative_all_directions(
	void)
{
	return !(~player_control_globals->action_flags &
		_player_control_look_relative_all_directions_flags);
}

/* The actions the scripts test for (player_control_action_test_*) that a
player's unit control, turning, sticks and trigger show. A local player's
come from its input blob; in network co-op the host's scripts count a
client's too (port/linux/game/network_distributed.c), so Pillar of
Autumn's tutorial goes on for whichever player does what it asks. */
void player_control_action_test_note(
	unsigned long unit_control_flags,
	real_euler_angles2d const *facing_delta,
	real_vector2d const *throttle,
	real primary_trigger)
{
	struct player_control_globals_data *globals = player_control_globals;

	if (TEST_FLAG(unit_control_flags, _unit_control_action_bit))
	{
		globals->action_flags |= FLAG(_player_control_action_bit);
	}
	if (TEST_FLAG(unit_control_flags, _unit_control_jump_bit))
	{
		globals->action_flags |= FLAG(_player_control_jump_bit);
	}
	if (TEST_FLAG(unit_control_flags, _unit_control_throw_grenade_bit))
	{
		globals->action_flags |= FLAG(_player_control_grenade_trigger_bit);
	}
	if (primary_trigger > 0.f)
	{
		globals->action_flags |= FLAG(_player_control_primary_trigger_bit);
	}

	if (facing_delta->pitch > 0.f)
	{
		globals->action_flags |= FLAG(_player_control_look_relative_up_bit);
	}
	else if (facing_delta->pitch < 0.f)
	{
		globals->action_flags |= FLAG(_player_control_look_relative_down_bit);
	}
	if (facing_delta->yaw > 0.f)
	{
		globals->action_flags |= FLAG(_player_control_look_relative_left_bit);
	}
	else if (facing_delta->yaw < 0.f)
	{
		globals->action_flags |= FLAG(_player_control_look_relative_right_bit);
	}
	if (throttle->i > 0.f)
	{
		globals->action_flags |= FLAG(_player_control_move_relative_forward_bit);
	}
	else if (throttle->i < 0.f)
	{
		globals->action_flags |= FLAG(_player_control_move_relative_backward_bit);
	}
	if (throttle->j > 0.f)
	{
		globals->action_flags |= FLAG(_player_control_move_relative_right_bit);
	}
	else if (throttle->j < 0.f)
	{
		globals->action_flags |= FLAG(_player_control_move_relative_left_bit);
	}
}

/* port: the reverts there had been when the skip button was last seen up.
A cinematic is skipped by reverting to its checkpoint, and a10's start
checkpoint is its opening cinematic's, so after a revert the cinematic can be
skipped again: A held on (the skip's own press, or the one that took the
pause menu's REVERT TO CHECKPOINT) skipped it once more on every tick it was
down. A press skips only once the button has been let go since the last
revert. (Let go is read from the controllers and the keyboard themselves:
the player's input has no accept on some frames while the button is still
down) */
static unsigned long player_control_skip_up_reverts;

static boolean player_control_skip_button_down(
	void)
{
	short gamepad_index;

	for (gamepad_index = 0; gamepad_index < MAXIMUM_GAMEPADS; gamepad_index++)
	{
		struct gamepad_state const *gamepad = input_has_gamepad(gamepad_index) ?
			input_get_gamepad_state(gamepad_index) : NULL;

		if ((gamepad && gamepad->buttons[_gamepad_analog_button_a]) ||
			input_abstraction_port_accept(gamepad_index))
		{
			return TRUE;
		}
	}
	return FALSE;
}

static boolean player_control_skip_press_new(
	boolean accept)
{
	unsigned long reverts = game_state_port_revert_count();
	extern boolean determinism_check_active(void);

	/* port: a determinism check's game plays its cutscenes through
	(port/linux/game/determinism_check.c) */
	if (determinism_check_active())
		return FALSE;
	if (!accept && !player_control_skip_button_down())
	{
		player_control_skip_up_reverts = reverts;
		return FALSE;
	}
	return accept && player_control_skip_up_reverts == reverts;
}

static void player_control_action_test_check_reset_input_blob(
	short local_player_index,
	struct input_blob *input)
{
	struct player_control_globals_data *globals;

	if (player_control_skip_press_new(input->accept != 0) &&
		(cinematic_can_be_skipped() HALO2(&& __extension__ ({ boolean h2_bugfix1_cinematic_skip_allowed(void); /* port: Halo 2's skip rules (h2_bugfix1.c) */ h2_bugfix1_cinematic_skip_allowed(); })) || network_coop_skip_offered()))
	{
		/* port: in network co-op the players vote to skip, each their own
		vote (network_coop.c) */
		if (!network_coop_vote_skip(local_player_index))
			main_skip_cinematic();
	}

	player_control_action_test_note(input->unit_control_flags, &input->facing_delta, &input->throttle,
		input->primary_trigger);
	globals = player_control_globals;
	if (input->accept)
	{
		globals->action_flags |= FLAG(_player_control_accept_bit);
	}
	if (input->back)
	{
		globals->action_flags |= FLAG(_player_control_back_bit);
	}
	if (TEST_FLAG(input->player_control_flags, _player_control_input_zoom_bit))
	{
		globals->action_flags |= FLAG(_player_control_zoom_bit);
	}

	if (!TEST_FLAG(globals->action_test_flags, _player_control_action_bit))
	{
		if (!TEST_FLAG(globals->suppressed_action_flags, _player_control_action_bit))
		{
			goto check_accept;
		}
		SET_FLAG(
			globals->suppressed_action_flags,
			_player_control_action_bit,
			TEST_FLAG(input->unit_control_flags, _unit_control_action_bit));
	}
	SET_FLAG(input->unit_control_flags, _unit_control_action_bit, FALSE);

check_accept:
	if (!controls_swapped)
	{
		if (!TEST_FLAG(globals->action_test_flags, _player_control_accept_bit))
		{
			if (!TEST_FLAG(globals->suppressed_action_flags, _player_control_accept_bit))
			{
				goto check_back_unswapped;
			}
			SET_FLAG(
				globals->suppressed_action_flags,
				_player_control_accept_bit,
				TEST_FLAG(input->unit_control_flags, _unit_control_action_bit));
		}
		SET_FLAG(input->unit_control_flags, _unit_control_action_bit, FALSE);

	check_back_unswapped:
		if (!TEST_FLAG(globals->action_test_flags, _player_control_back_bit))
		{
			if (!TEST_FLAG(globals->suppressed_action_flags, _player_control_back_bit))
			{
				return;
			}
			SET_FLAG(
				globals->suppressed_action_flags,
				_player_control_back_bit,
				TEST_FLAG(input->player_control_flags, _player_control_rotate_weapons_bit));
		}
		SET_FLAG(input->player_control_flags, _player_control_rotate_weapons_bit, FALSE);
	}
	else
	{
		if (!TEST_FLAG(globals->action_test_flags, _player_control_accept_bit))
		{
			if (!TEST_FLAG(globals->suppressed_action_flags, _player_control_accept_bit))
			{
				goto check_back_swapped;
			}
			SET_FLAG(
				globals->suppressed_action_flags,
				_player_control_accept_bit,
				TEST_FLAG(input->unit_control_flags, _unit_control_jump_bit));
		}
		SET_FLAG(input->unit_control_flags, _unit_control_jump_bit, FALSE);

	check_back_swapped:
		if (!TEST_FLAG(globals->action_test_flags, _player_control_back_bit))
		{
			if (!TEST_FLAG(globals->suppressed_action_flags, _player_control_accept_bit))
			{
				return;
			}
			SET_FLAG(
				globals->suppressed_action_flags,
				_player_control_accept_bit,
				TEST_FLAG(input->player_control_flags, _player_control_rotate_grenades_bit));
		}
		SET_FLAG(input->player_control_flags, _player_control_rotate_grenades_bit, FALSE);
	}

	return;
}

void player_control_initialize_for_new_map(
	void)
{
	short local_player_index;

	player_control_globals->action_test_flags = 0;
	player_control_globals->action_flags = 0;
	player_control_globals->suppressed_action_flags = 0;
	player_control_globals->flags = 0;

	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		struct game_globals_player_control *constants = TAG_BLOCK_GET_ELEMENT(
			&scenario_get_game_globals()->player_control,
			0,
			struct game_globals_player_control);

		player_control_new_unit(local_player_index, NONE);
		if (player_look_pitch_rate[local_player_index] == 0.f)
		{
			player_look_pitch_rate[local_player_index] =
				constants->look_default_pitch_rate;
		}
		if (player_look_yaw_rate[local_player_index] == 0.f)
		{
			player_look_yaw_rate[local_player_index] =
				constants->look_default_yaw_rate;
		}
	}
	return;
}

void player_control_permanent_impulse(
	short local_player_index,
	real_euler_angles2d const *delta)
{
	match_assert("c:\\halo\\SOURCE\\game\\player_control.c", 0x467, delta);
	player_control_modify_desired_angles(
		local_player_index,
		delta->yaw,
		delta->pitch);
	return;
}

/* ---------- private code */

static void player_control_modify_desired_angles(
	short local_player_index,
	real delta_yaw,
	real delta_pitch)
{
	struct player_control *player = player_control_get(local_player_index);
	struct game_globals_player_control *constants = TAG_BLOCK_GET_ELEMENT(
		&scenario_get_game_globals()->player_control,
		0,
		struct game_globals_player_control);
	struct player_control_unit_camera_info camera_info;
	real pitch_minimum = -DEGREES_TO_RADIANS(85.5f);
	real pitch_maximum = DEGREES_TO_RADIANS(85.5f);

	match_assert(
		"c:\\halo\\SOURCE\\game\\player_control.c",
		0x494,
		valid_euler_angles2d(&player->desired_angles));
	player_control_get_unit_camera_info(local_player_index, &camera_info);

	player->desired_angles.yaw += delta_yaw;
	if (camera_info.seat_index != NONE)
	{
		struct unit_datum *unit = unit_get(camera_info.unit_index);
		struct unit_definition *definition = unit_definition_get(unit->definition_index);
		struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
			&definition->unit.seats,
			camera_info.seat_index,
			struct unit_seat);

		if (seat->yaw_minimum != 0.f || seat->yaw_maximum != 0.f)
		{
			struct object_marker marker;
			real_euler_angles2d marker_angles;
			real yaw_minimum;
			real yaw_maximum;
			real arc;
			real to_maximum;
			real to_minimum;

			object_get_marker_by_name(
				camera_info.unit_index,
				seat->marker_name,
				&marker,
				1);
			euler_angles2d_from_vector3d(&marker_angles, &marker.matrix.forward);
			yaw_minimum = marker_angles.yaw + seat->yaw_minimum;
			yaw_maximum = marker_angles.yaw + seat->yaw_maximum;
			arc = signed_angular_difference(yaw_minimum, yaw_maximum);
			to_maximum = signed_angular_difference(player->desired_angles.yaw, yaw_maximum);
			to_minimum = signed_angular_difference(yaw_minimum, player->desired_angles.yaw);
			if (arc < 0.f)
			{
				arc += _pi * 2.f;
			}

			if (!(to_maximum >= 0.f && to_maximum < arc) &&
				!(to_minimum >= 0.f && to_minimum < arc))
			{
				if (fabs(to_minimum) < fabs(to_maximum))
				{
					player->desired_angles.yaw = yaw_minimum;
				}
				else
				{
					player->desired_angles.yaw = yaw_maximum;
				}
			}
		}
	}

	while (player->desired_angles.yaw < 0.f)
	{
		player->desired_angles.yaw += _pi * 2.f;
	}
	while (player->desired_angles.yaw > _pi * 2.f)
	{
		player->desired_angles.yaw -= _pi * 2.f;
	}

	if (camera_info.camera)
	{
		struct unit_datum *unit = unit_get(camera_info.unit_index);
		real pitch_autolevel = camera_info.camera->pitch_autolevel;

		if (camera_info.camera->pitch_maximum != 0.f ||
			camera_info.camera->pitch_minimum != 0.f)
		{
			pitch_minimum = camera_info.camera->pitch_minimum;
			pitch_maximum = camera_info.camera->pitch_maximum;

			if (camera_info.seat_index != NONE && unit->object.up.k > 0.2f HALO2(&& !__extension__ ({ boolean h3_spec_player_seat_look(long, short, unsigned long *); /* port: a Halo 3 seat's range is not tilted with the vehicle (h3_spec_player.c, #4458) */ h3_spec_player_seat_look(camera_info.unit_index, camera_info.seat_index, NULL); })))
			{
				real_euler_angles2d look_angles;
				real_vector3d look_vector;
				real tilt;

				look_angles.yaw = player->desired_angles.yaw;
				look_angles.pitch = 0.f;
				vector3d_from_euler_angles2d(&look_vector, &look_angles);
				tilt = _pi / 2.f - angle_between_vectors3d(&look_vector, &unit->object.up);
				pitch_minimum -= tilt;
				pitch_maximum -= tilt;
				pitch_autolevel -= tilt;
			}

			pitch_minimum = PIN(
				pitch_minimum,
				-DEGREES_TO_RADIANS(85.5f),
				DEGREES_TO_RADIANS(85.5f));
			pitch_maximum = PIN(
				pitch_maximum,
				-DEGREES_TO_RADIANS(85.5f),
				DEGREES_TO_RADIANS(85.5f));
		}

		if (pitch_autolevel != 0.f || player->use_autolevel)
		{
			real error = fabs(player->desired_angles.pitch - pitch_autolevel) * 0.63661975f;

			match_assert_valid_real(
				"c:\\halo\\SOURCE\\game\\player_control.c",
				0x4F2,
				player->desired_angles.pitch);
			error *= player_control_angle_step_ticks;
			if (pitch_autolevel != 0.f)
			{
				interpolate_scalar(
					&player->desired_angles.pitch,
					pitch_autolevel,
					error * 0.08f * magnitude3d(&unit->object.translational_velocity) HALO2(* __extension__ ({ real h3_spec_player_level_speed_scale(long, short, real); /* port: Halo 3 counts at most 3 wu/s */ h3_spec_player_level_speed_scale(camera_info.unit_index, camera_info.seat_index, magnitude3d(&unit->object.translational_velocity)); })));
			}
			else
			{
				interpolate_scalar(
					&player->desired_angles.pitch,
					pitch_autolevel,
					error * constants->look_autolevel_scale *
						magnitude3d(&unit->object.translational_velocity) HALO2(* __extension__ ({ real h3_spec_player_level_speed_scale(long, short, real); /* port: Halo 3 counts at most 3 wu/s */ h3_spec_player_level_speed_scale(camera_info.unit_index, camera_info.seat_index, magnitude3d(&unit->object.translational_velocity)); })));
			}
			match_assert_valid_real(
				"c:\\halo\\SOURCE\\game\\player_control.c",
				0x4FD,
				player->desired_angles.pitch);
		}
	}

	interpolate_scalar(&player->pitch_minimum, pitch_minimum, _pi / 256.f * player_control_angle_step_ticks);
	interpolate_scalar(&player->pitch_maximum, pitch_maximum, _pi / 256.f * player_control_angle_step_ticks);

	player->desired_angles.pitch += delta_pitch;
	player->desired_angles.pitch = PIN(
		player->desired_angles.pitch,
		player->pitch_minimum,
		player->pitch_maximum);
	HALO2({ void h3_spec_player_seat_look_clamp(long, short, long, real_euler_angles2d *); /* port: a Halo 3 seat's range in the vehicle's frame (h3_spec_player.c) */ h3_spec_player_seat_look_clamp(camera_info.unit_index, camera_info.seat_index, player->unit_index, &player->desired_angles); })

	return;
}

#ifdef HALO_HALO2
/* (port) Halo 2 mode's campaign harness (Project Ark's player_control.c):
every action the scripts test for seen, as if the player had pressed
everything since the last reset - a tutorial's "press X" waits passed */
void player_control_action_test_pretend(
	void)
{
	player_control_globals->action_flags = 0xFFFFFFFF;
}
#endif

#ifdef HALO_HALO2
/* (port) Halo 2 and Halo 3 modes: the campaign harnesses' "@aim" (Project
Ark's player_control.c): "face"/"near" [visible] [fight]: the first local
player turned to the nearest living enemy (walked up to it), "object",
"point", "look", "angles", and "pad lx ly rx ry buttons reads": the sticks
and buttons held for that many pad reads (xinput_sdl.c) */
#include "camera/observer.h"
#include "game/game_allegiance.h"
#include "physics/collisions.h"
#include "scenario/scenario_definitions.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
void platform_log(char const *format, ...);

static long aim_test_last = NONE, aim_test_ignored = NONE, aim_test_ignored_until, aim_test_repeats;
static real aim_test_last_body;

void player_control_aim_test_command(
	char const *arguments)
{
	char word[16] = "";

	/* (HALO_H2_RUN_AIM=0: the harnesses' aim and presses left out, as before
	this engine had them) */
	if (getenv("HALO_H2_RUN_AIM") && !atoi(getenv("HALO_H2_RUN_AIM")))
		return;
	sscanf(arguments, " %15s", word);
	/* (a scripted fight's turns and trigger pulls wait out a cutscene, as
	a player watching it would: a press there skips it) */
	if ((!strcmp(word, "face") || !strcmp(word, "near") || !strcmp(word, "pad")) && strstr(arguments, " fight") &&
		cinematic_in_progress())
	{
		return;
	}
	if (!strcmp(word, "angles"))
	{
		/* (the first local player's facing, in degrees, and on the
		desktop whether the mouse aims: run_mouse_look_test.sh) */
		struct player_control *control = player_control_get(0);
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct object_datum *unit = player && player->unit_index != NONE ? object_try_and_get(player->unit_index) : NULL;
		boolean alive = unit && !TEST_FLAG(unit->object.damage_flags, _object_dead_bit);

		platform_log("aim test: angles %.3f %.3f", (double)RADIANS_TO_DEGREES(control->desired_angles.yaw),
			(double)RADIANS_TO_DEGREES(control->desired_angles.pitch));
		/* (whether those are a living player's: a dead one's camera turns
		nothing, run_mouse_look_test.sh's multiplayer cases) */
		platform_log("aim test: player alive %d", alive ? 1 : 0);
	}
	else if (!strcmp(word, "object"))
	{
		/* ("object <name>": the player turned to face a named object - a
		target a script waits to be shot, 04b's cables) */
		char name[40] = "";
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct scenario *scenario = global_scenario_get();
		long object_index = NONE;
		short n;

		sscanf(arguments, " %*s %39s", name);
		for (n = 0; n < scenario->object_names.count && object_index == NONE; n++)
		{
			if (!strcmp(TAG_BLOCK_GET_ELEMENT(&scenario->object_names, n, struct scenario_object_name)->name, name))
				object_index = object_index_from_name_index(n);
		}
		if (!player || player->unit_index == NONE || object_index == NONE)
		{
			platform_log("aim test: no %s to face", name);
			return;
		}
		{
			real_point3d eye;
			real_vector3d direction;

			object_get_origin(player->unit_index, &eye);
			eye.z += 0.6f;
			vector_from_points3d(&eye, &object_get(object_index)->object.bounding_sphere_center, &direction);
			if (normalize3d(&direction) <= 0.f || !valid_real_normal3d(&direction))
				return;
			player_control_get(0)->desired_angles.yaw = (real)atan2(direction.j, direction.i);
			if (player_control_get(0)->desired_angles.yaw < 0.f)
				player_control_get(0)->desired_angles.yaw += 2.f * _pi;
			if (!(player_control_get(0)->desired_angles.yaw >= 0.f && player_control_get(0)->desired_angles.yaw < 2.f * _pi))
				player_control_get(0)->desired_angles.yaw = 0.f;
			player_control_get(0)->desired_angles.pitch = (real)asin(PIN(direction.k, -0.98f, 0.98f));
			platform_log("aim test: facing %s", name);
		}
	}
	else if (!strcmp(word, "point"))
	{
		/* ("point x y z": the player turned to a point of the world) */
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		real_point3d point, eye;
		real_vector3d direction;

		if (sscanf(arguments, " %*s %f %f %f", &point.x, &point.y, &point.z) != 3 || !player || player->unit_index == NONE)
			return;
		object_get_origin(player->unit_index, &eye);
		eye.z += 0.6f;
		vector_from_points3d(&eye, &point, &direction);
		if (normalize3d(&direction) <= 0.f || !valid_real_normal3d(&direction))
			return;
		player_control_get(0)->desired_angles.yaw = (real)atan2(direction.j, direction.i);
		if (player_control_get(0)->desired_angles.yaw < 0.f)
			player_control_get(0)->desired_angles.yaw += 2.f * _pi;
		if (!(player_control_get(0)->desired_angles.yaw >= 0.f && player_control_get(0)->desired_angles.yaw < 2.f * _pi))
			player_control_get(0)->desired_angles.yaw = 0.f;
		player_control_get(0)->desired_angles.pitch = (real)asin(PIN(direction.k, -0.98f, 0.98f));
		platform_log("aim test: facing %.2f %.2f %.2f", (double)point.x, (double)point.y, (double)point.z);
	}
	else if (!strcmp(word, "look"))
	{
		/* ("look <yaw> <pitch>", degrees: the first local player turned there) */
		float yaw = 0.f, pitch = 0.f;
		real_euler_angles2d angles;
		real_vector3d facing;

		sscanf(arguments, " %*s %f %f", &yaw, &pitch);
		angles.yaw = DEGREES_TO_RADIANS(yaw);
		angles.pitch = DEGREES_TO_RADIANS(pitch);
		vector3d_from_euler_angles2d(&facing, &angles);
		player_control_set_facing(0, &facing);
	}
	else if (!strcmp(word, "face") || !strcmp(word, "near"))
	{
		long player_index = local_player_get_player_index(0);
		struct player_datum *player = player_index != NONE ? player_get(player_index) : NULL;
		struct observer_result const *camera = observer_get_camera(0);
		struct object_iterator iterator;
		struct object_datum *object;
		long nearest_index = NONE;
		long living_count = 0, enemy_count = 0;
		int team_counts[16] = { 0 };
		real nearest_distance = 0.f;
		real_vector3d nearest_direction = {0.f, 0.f, 0.f};

		if (!player || player->unit_index == NONE)
		{
			platform_log("aim test: no player to turn");
			return;
		}
		/* (from the player's own head, not the camera's - a cinematic's or
		the debug camera can be far away) */
		{
			static struct observer_result eye;

			eye = *camera;
			object_get_origin(player->unit_index, &eye.position);
			eye.position.z += 0.6f;
			camera = &eye;
		}
		/* (a Halo CE campaign level: the player's unit's team - the player's
		own is the multiplayer one, 0 - and never the player's or the humans'
		team (1, 2): its allegiance table holds only each team's own until a
		script's ai_allegiance - the campaign harness shot a10's crew) */
		boolean h2_scripts_level(void);
		boolean ce_campaign = !h2_scripts_level_fast() && global_scenario_get()->type == _scenario_type_solo;
		short our_team = ce_campaign ? object_get(player->unit_index)->object.owner_team_index : (short)player->team_index;

		object_iterator_new(&iterator, _object_mask_biped, 0);
		while ((object = object_iterator_next(&iterator)) != NULL)
		{
			real_vector3d direction;
			real distance;
			boolean enemy = game_team_is_enemy(our_team, object->object.owner_team_index) &&
				!(ce_campaign && (object->object.owner_team_index == 1 || object->object.owner_team_index == 2));

			if (iterator.index != player->unit_index && !TEST_FLAG(object->object.damage_flags, _object_dead_bit))
			{
				living_count++;
				if (object->object.owner_team_index >= 0 && object->object.owner_team_index < 16)
					team_counts[object->object.owner_team_index]++;
				if (enemy)
					enemy_count++;
			}
			/* ("face ally": the nearest friend instead, the friendly reticle's test) */
			if (iterator.index == player->unit_index || TEST_FLAG(object->object.damage_flags, _object_dead_bit) ||
				(strstr(arguments, " ally") ? enemy : !enemy) ||
				(iterator.index == aim_test_ignored && game_time_get() < aim_test_ignored_until))
			{
				continue;
			}
			vector_from_points3d(&camera->position, &object->object.bounding_sphere_center, &direction);
			/* ("face ... head": at his head, the headshot reticle's test) */
			if (strstr(arguments, " head"))
			{
				real_point3d head;

				unit_get_head_position(iterator.index, &head);
				vector_from_points3d(&camera->position, &head, &direction);
			}
			/* ("face visible": only an enemy the level's structure does not
			hide, the campaign playthroughs' scripted fights) */
			if (strstr(arguments, "visible"))
			{
				struct collision_result collision;

				/* (a hit at the target's own bounds is no wall between) */
				if (collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
					&camera->position, &direction, NONE, &collision) &&
					collision.t * magnitude3d(&direction) < magnitude3d(&direction) - object->object.bounding_sphere_radius)
				{
					continue;
				}
			}
			distance = normalize3d(&direction);
			if (distance > 0.f && distance < 80.f && (nearest_index == NONE || distance < nearest_distance))
			{
				nearest_index = iterator.index;
				nearest_distance = distance;
				nearest_direction = direction;
			}
		}
		if (nearest_index == NONE)
		{
			platform_log("aim test: no enemy to face (%ld living bipeds, %ld enemies of team %d; teams 0-7: %d %d %d %d %d %d %d %d)",
				living_count, enemy_count, (int)player->team_index, team_counts[0], team_counts[1], team_counts[2], team_counts[3],
				team_counts[4], team_counts[5], team_counts[6], team_counts[7]);
			return;
		}
		/* ("near": the player first stood 5 m short of it on the way
		there, where the level has room - a campaign playthrough's player
		walking up to the fight) */
		/* (only a player on foot: a seated unit's position is its place in the seat, relative to the vehicle - a world
		point written there threw the rider 150 m off its Banshee, and 04a's (volume_test_objects vol_04a_game_won
		(players)) never saw the player the harness flew there. HALO_H2_RUN_NEAR_SEATED=1: the old walk-up) */
		if (!strcmp(word, "near") && nearest_distance > 6.f &&
			(object_get(player->unit_index)->object.parent_object_index == NONE || HALO_ENV_ONCE("HALO_H2_RUN_NEAR_SEATED")))
		{
			real_point3d at;
			struct collision_result collision;
			real_vector3d down = { 0.f, 0.f, -3.f };

			real along;
			boolean found = FALSE;

			/* (5 m short of it, else further back along the way) */
			for (along = nearest_distance - 5.f; along > 1.f && !found; along -= 3.f)
			{
				point_from_line3d(&camera->position, &nearest_direction, along, &at);
				at.z += 0.5f;
				found = scenario_leaf_index_from_point(&at) != NONE &&
					collision_test_vector(FLAG(_collision_test_structure_bit) | FLAG(_collision_test_front_facing_surfaces_bit),
						&at, &down, NONE, &collision);
			}
			if (found)
			{
				at = collision.point;
				at.z += 0.05f;
				object_set_position(player->unit_index, &at, NULL, NULL);
				vector_from_points3d(&at, &object_get(nearest_index)->object.bounding_sphere_center, &nearest_direction);
				at.z += 0.6f;
				vector_from_points3d(&at, &object_get(nearest_index)->object.bounding_sphere_center, &nearest_direction);
				nearest_distance = normalize3d(&nearest_direction);
			}
		}
		if (!valid_real_normal3d(&nearest_direction))
			return;
		player_control_get(0)->desired_angles.yaw = (real)atan2(nearest_direction.j, nearest_direction.i);
		/* (in 0..2pi, as the desired angles are kept: atan2's negative
		half failed player_control_modify_desired_angles' assert) */
		if (player_control_get(0)->desired_angles.yaw < 0.f)
			player_control_get(0)->desired_angles.yaw += 2.f * _pi;
		player_control_get(0)->desired_angles.pitch = (real)asin(PIN(nearest_direction.k, -0.98f, 0.98f));
		if (!(player_control_get(0)->desired_angles.yaw >= 0.f && player_control_get(0)->desired_angles.yaw < 2.f * _pi))
			player_control_get(0)->desired_angles.yaw = 0.f;
		/* (one faced again and again and not hurt - behind something the
		ray missed -: left alone a while; "face watch": never - a capture
		that keeps the view on the fight, the hurt or not) */
		if (strstr(arguments, "watch"))
			aim_test_repeats = 0;
		else if (nearest_index == aim_test_last && object_get(nearest_index)->object.body_vitality >= aim_test_last_body)
		{
			if (++aim_test_repeats > 8)
			{
				aim_test_ignored = nearest_index;
				aim_test_ignored_until = game_time_get() + 900;
				aim_test_repeats = 0;
			}
		}
		else
			aim_test_repeats = 0;
		aim_test_last = nearest_index;
		aim_test_last_body = object_get(nearest_index)->object.body_vitality;
		platform_log("aim test: facing %lx at %.2f (%s, body %.2f shield %.2f, parent %lx)", (unsigned long)nearest_index,
			(double)nearest_distance, tag_get_name(object_get(nearest_index)->definition_index),
			(double)object_get(nearest_index)->object.body_vitality, (double)object_get(nearest_index)->object.shield_vitality,
			(unsigned long)object_get(nearest_index)->object.parent_object_index);
	}
	else if (!strcmp(word, "pad"))
	{
		extern void test_input_hold_pad(float lx, float ly, float rx, float ry, int trigger, int reads);
		float lx = 0.f, ly = 0.f, rx = 0.f, ry = 0.f;
		int trigger = 0, reads = 1;

		sscanf(arguments, " %*s %f %f %f %f %d %d", &lx, &ly, &rx, &ry, &trigger, &reads);
		test_input_hold_pad(lx, ly, rx, ry, trigger, reads);
	}
	else
	{
		platform_log("aim test: unknown \"%s\"", arguments);
	}
}
#endif
