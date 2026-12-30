/*
DIRECTOR.C

symbols in this file:
000747D0 0040:
	_director_get (0000)
00074810 0020:
	_director_initialize (0000)
00074830 0010:
	_director_dispose (0000)
00074840 0050:
	_director_inhibit_facing (0000)
00074890 0050:
	_director_inhibit_input (0000)
000748E0 0050:
	_director_inhibited_facing (0000)
00074930 0050:
	_director_inhibited_input (0000)
00074980 0050:
	_director_set_mode (0000)
000749D0 00b0:
	_director_save_camera (0000)
00074A80 00a0:
	_director_get_perspective (0000)
00074B20 00f0:
	_director_desired_perspective (0000)
00074C10 0060:
	_director_set_camera (0000)
00074C70 0070:
	_director_initialize_variables (0000)
00074CE0 0220:
	_director_process_variables (0000)
00074F00 0070:
	_director_dispose_from_old_map (0000)
00074F70 0150:
	_director_load_camera (0000)
000750C0 0130:
	_director_rotate_cameras (0000)
000751F0 0060:
	_director_camera_deterministic (0000)
00075250 00d0:
	_director_choose_game_perspective (0000)
00075320 0130:
	_director_script_camera (0000)
00075450 01c0:
	_director_choose_camera_game (0000)
00075610 00b0:
	_director_choose_camera_editor (0000)
000756C0 00c0:
	_director_choose_camera_script_camera_record (0000)
00075780 03c0:
	_director_update_controls (0000)
00075B40 0050:
	_director_choose_camera (0000)
00075B90 00d0:
	_director_initialize_for_new_map (0000)
00075C60 01f0:
	_director_update (0000)
00075E50 0020:
	_director_initialize_for_saved_game (0000)
00256B18 0008:
	_director_game_camera_modes (0000)
00256B20 0008:
	_director_script_camera_record_camera_modes (0000)
00256B28 0004:
	_ticks_per_millisecond (0000)
00256B2C 0004:
	_friction (0000)
00256B30 0004:
	_acceleration_scale (0000)
00256B34 0004:
	_genius_boy (0000)
00256B38 000d:
	??_C@_0N@PCFDPHGK@first?5person?$AA@ (0000)
00256B48 0007:
	??_C@_06GIFLLBB@editor?$AA@ (0000)
00256B50 0007:
	??_C@_06CPNKLHAC@flying?$AA@ (0000)
00256B58 0009:
	??_C@_08GFACNFFL@orbiting?$AA@ (0000)
00256B64 000a:
	??_C@_09BEIPBMDN@following?$AA@ (0000)
00256B70 004c:
	??_C@_0EM@JCKEKCNI@local_player_index?$DO?$DN0?5?$CG?$CG?5local_p@ (0000)
00256BBC 0021:
	??_C@_0CB@MLDELAOE@c?3?2halo?2SOURCE?2camera?2director?4c@ (0000)
00256BE0 0013:
	??_C@_0BD@CNMFAHOJ@director?5scripting?$AA@ (0000)
00256BF4 002e:
	??_C@_0CO@JGFKNOPP@mode?$DO?$DN0?5?$CG?$CG?5mode?$DMNUMBER_OF_DIRECT@ (0000)
00256C24 0004:
	??_C@_03PPOCCAPH@?$CFf?6?$AA@ (0000)
00256C28 000a:
	??_C@_09MALOBAAJ@?$CFf?5?$CFf?5?$CFf?6?$AA@ (0000)
00256C34 000e:
	??_C@_0O@EOBEHDJM@d?3?2camera?4txt?$AA@ (0000)
00256C44 000a:
	??_C@_09LKGGBKMJ@?$CFs?5camera?$AA@ (0000)
00256C50 0004:
	__real@bb4de32e (0000)
00256C54 0004:
	__real@b851b717 (0000)
00256C58 0004:
	__real@3851b717 (0000)
00256C5C 0004:
	__real@37a4b5be (0000)
00256C60 0004:
	__real@b824b5be (0000)
002DCBA0 0018:
	_director_camera_mode_names (0000)
002DCBB8 0070:
	_variables (0000)
0031D048 03ea:
	_director_globals (0000)
	_director_camera_switch_fast (03e8)
*/

/* ---------- headers */

#include "director.h"
#include "mcc_camera.h" /* port: port/common/mcc/game/mcc_camera.c */
#include "stubbs_mode.h" /* port: port/common/modes/stubbs/game/stubbs_mode.c */
#include "stubbs_player.h" /* port: port/common/modes/stubbs/game/stubbs_player.c */

#include "camera_scripting.h"
#include "dead_camera.h"
#include "coop_spectate.h" /* port: port/linux/game/coop_spectate.c */
#include "follow_camera.h" /* port: port/common/ui/game/follow_camera.c */
#include "late_join.h" /* port: port/linux/game/late_join.c */
#include "host_rules.h" /* port: port/linux/game/host_rules.c */
#include "editor_flying_camera.h"
#include "first_person_camera.h"
#include "flying_camera.h"
#include "following_camera.h"
#include "observer.h"
#include "orbiting_camera.h"

#include "editor/editor_stubs.h"
#include "game/players.h"
#include "input/input.h"
#include "main/console.h"
#include "saved games/game_state.h"

#include "units/unit_definitions.h"
#include "units/units.h"
#ifndef HALO_CONSOLE_NO_FORGE
#include "forge.h" /* port: port/common/modes/forge/game/forge.c */
#endif

/* network_game_globals.c's */
boolean network_game_distributed_client(void);

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct camera_control
{
	short local_player_index;
	boolean active;
	byte pad3;
	real seconds_elapsed;
	real_euler_angles3d facing_delta;
	real_vector3d position_delta;
	real wheel_delta;
};

/* port: the debug camera's mouse and keyboard (director_debug_keys_read) */
struct director_debug_keys
{
	boolean middle;
	boolean up;
	boolean down;
	boolean switch_key;
	real wheel;
};

enum camera_control_flags
{
	_camera_control_forward_bit = 0,
	_camera_control_reverse_bit,
	_camera_control_left_bit,
	_camera_control_right_bit,
	_camera_control_up_bit,
	_camera_control_down_bit,
	_camera_control_roll_left_bit,
	_camera_control_roll_right_bit
};

static void director_process_variables(
	short local_player_index,
	unsigned long control_flags,
	real speed_delta);
static boolean director_update_controls(
	short local_player_index,
	struct camera_control *controls);

/* ---------- globals */

static char const *director_camera_mode_names[NUMBER_OF_DIRECTOR_CAMERA_MODES] =
{
	"following",
	"orbiting",
	"flying",
	"editor",
	"first person"
};

static short const director_game_camera_modes[3] =
{
	_camera_first_person,
	_camera_flying,
	_camera_following
};

static short const director_script_camera_record_camera_modes[4] =
{
	_camera_first_person,
	_camera_flying,
	_camera_following,
	_camera_orbiting
};

static real const ticks_per_millisecond = 0.03f;
static real const friction = 5.f;
static real const acceleration_scale = 25.f;
static real const genius_boy = 1.3f;
/* port: the debug camera's speed at full throttle, at debug input scale 1,
in world units a second: what the controller's old raw-stick formula gave at
full deflection (32767 stick units times its 0.00005), now that the camera
flies by the player's throttle, -1 to 1 */
static real const debug_full_throttle_speed = 32767.f * 0.00005f;

static struct director_variable_definition variables[NUMBER_OF_DIRECTOR_VARIABLES] =
{
	{ 5, 4, NONE, { 0, 0 }, 0.15f, 0.f, -REAL_MAX, REAL_MAX, TRUE, { 0, 0, 0 } },
	{ 6, 7, NONE, { 0, 0 }, 0.075f, 0.f, -REAL_MAX, REAL_MAX, FALSE, { 0, 0, 0 } },
	{ 1, 0, NONE, { 0, 0 }, 0.075f, 0.f, -REAL_MAX, REAL_MAX, TRUE, { 0, 0, 0 } },
	{ 3, 2, NONE, { 0, 0 }, 0.075f, 0.f, -REAL_MAX, REAL_MAX, TRUE, { 0, 0, 0 } }
};

static struct director_globals director_globals = {0};
boolean director_camera_switch_fast = FALSE;
static boolean hyper_key_down = FALSE;
boolean *director_camera_scripted;

/* ---------- public code */

#ifndef HALO_CONSOLE_NO_DEBUG_CAMERA_KEYS
/* port/common/input/host/xinput_sdl.c */
int halo_linux_debug_camera_input(short gamepad_index, int free_camera, int *up, int *down, int *switch_key,
	float *wheel);
#endif

/* port: the debug camera's mouse and keyboard for the player on the
gamepad (the desktop's first: halo_linux_debug_camera_input): the middle
button held flies a free camera, R raises it and F lowers it, the wheel
turned while the middle button is held changes its speed (up faster), and
Backspace held switches the camera (as the black button, RB, does outside a
game: director_update_controls). None on a console
(HALO_CONSOLE_NO_DEBUG_CAMERA_KEYS). */
static void director_debug_keys_read(
	short gamepad_index,
	boolean free_camera,
	struct director_debug_keys *keys)
{
	csmemset(keys, 0, sizeof(*keys));
#ifndef HALO_CONSOLE_NO_DEBUG_CAMERA_KEYS
	{
		int up;
		int down;
		int switch_key;
		float wheel;

		keys->middle = halo_linux_debug_camera_input(
			gamepad_index,
			free_camera,
			&up,
			&down,
			&switch_key,
			&wheel) != 0;
		keys->up = up != 0;
		keys->down = down != 0;
		keys->switch_key = switch_key != 0;
		keys->wheel = (real)wheel;
	}
#else
	(void)gamepad_index;
	(void)free_camera;
#endif

	return;
}

/* port: Backspace's hold count, in 30 Hz ticks as the black button's
(input_xbox.c's update_hold_ticks): 1 the frame it goes down, then the
ticks it has been held, at least 2 */
static byte director_debug_switch_key_ticks(
	short local_player_index,
	boolean down)
{
	static real held_seconds[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];
	static byte ticks[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

	if (!down)
	{
		ticks[local_player_index] = 0;
	}
	else if (ticks[local_player_index] == 0)
	{
		ticks[local_player_index] = 1;
		held_seconds[local_player_index] = 0.f;
	}
	else
	{
		held_seconds[local_player_index] += director_globals.dtime;
		ticks[local_player_index] = (byte)PIN(
			1.f + held_seconds[local_player_index] * TICKS_PER_SECOND,
			2.f,
			(real)UNSIGNED_CHAR_MAX);
	}

	return ticks[local_player_index];
}

static struct director *director_get(
	short local_player_index)
{
	match_assert("c:\\halo\\SOURCE\\camera\\director.c", 179, local_player_index>=0 && local_player_index<MAXIMUM_NUMBER_OF_LOCAL_PLAYERS);
	return &director_globals.local_players[local_player_index];
}

void director_initialize(
	void)
{
	director_camera_scripted = game_state_malloc("director scripting", NULL, 4);
	*director_camera_scripted = FALSE;
	return;
}

void director_dispose(
	void)
{
	return;
}

void director_dispose_from_old_map(
	void)
{
	short local_player_index;

	for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		struct director *director = director_get(local_player_index);

		director->camera_proc = NULL;
		director->debug_input_scale = 1.f;
		director->debug_controls = FALSE;
	}

	*director_camera_scripted = FALSE;
	/* port: (Stubbs mode: camera_scripting.c) */
	if (stubbs_mode_active())
		scripted_camera_forget_animation();
	return;
}

void director_inhibit_facing(
	short local_player_index)
{
	director_get(local_player_index)->inhibited_facing = TRUE;
	return;
}

void director_inhibit_input(
	short local_player_index)
{
	director_get(local_player_index)->inhibited_input = TRUE;
	return;
}

boolean director_inhibited_facing(
	short local_player_index)
{
	return director_get(local_player_index)->inhibited_facing;
}

boolean director_inhibited_input(
	short local_player_index)
{
	return director_get(local_player_index)->inhibited_input;
}

/* port: (director.h) */
boolean director_port_first_person(
	short local_player_index)
{
	if (local_player_index < 0 || local_player_index >= MAXIMUM_NUMBER_OF_LOCAL_PLAYERS)
		return FALSE;
	return director_globals.local_players[local_player_index].camera_proc == first_person_camera_update;
}

director_perspective director_get_perspective(
	short local_player_index)
{
	struct director *camera;

	camera = director_get(local_player_index);

	if (camera->camera_proc == first_person_camera_update)
	{
		if (camera->camera_change_pause == 0.f)
			camera->perspective = 0;
	}
	else if (camera->camera_proc == following_camera_update)
	{
		camera->perspective = 1;
	}
	else if (camera->camera_proc == (director_camera_update_proc)scripted_camera_update)
	{
		camera->perspective = 2;
	}
	else
	{
		camera->perspective = 3;
	}

	return camera->perspective;
}

short director_desired_perspective(
	long unit_index,
	director_perspective *perspective)
{
	short following = FALSE;

	*perspective = 0;
	if (unit_index != NONE)
	{
		struct unit_datum *unit = unit_get(unit_index);
		if (unit->object.parent_object_index != NONE)
		{
			struct object_datum *parent_object = object_get(unit->object.parent_object_index);
			if (TEST_FLAG(_object_mask_unit, parent_object->object.type))
			{
				boolean third_person_on_enter;
				struct unit_seat *seat = TAG_BLOCK_GET_ELEMENT(
					&unit_definition_get(parent_object->definition_index)->unit.seats,
					unit->unit.parent_seat_index,
					struct unit_seat);

				third_person_on_enter = TEST_FLAG(seat->flags, _unit_seat_third_person_on_enter_bit);
				if (TEST_FLAG(seat->flags, _unit_seat_third_person_camera_bit))
					following = TRUE;
				HALO2({ /* port: every seat of a Halo 3 vehicle is third person (the Mongoose's
					passenger seat, its stand-in's, was first person) */ boolean h3_vehicle_seat_third_person(long vehicle_index);
					if (h3_vehicle_seat_third_person(unit->object.parent_object_index)) following = TRUE; })
				if (third_person_on_enter)
				{
					if (unit->unit.animation.state == _unit_state_entering_seat)
						*perspective = 1;
					else if (unit->unit.animation.state == _unit_state_exiting_seat)
						*perspective = 3;
					else
						*perspective = 2;
				}
				else
				{
					*perspective = 2;
				}
			}
			else
			{
				*perspective = 2;
			}
		}

		if (*perspective == 1 || *perspective == 3)
			following = TRUE;
	}

	/* port: MCC weapon cameras must select the same perspective for display
	 * and deterministic aiming. The adapter leaves legacy maps and seats alone. */
	if (mcc_camera_weapon_following(unit_index))
	{
		*perspective = _director_perspective_third_person;
		following = TRUE;
	}
	/* port: a Halo 3 turret carried off its mount (missile pod,
	flamethrower) seen from behind, as Halo 3 shows it: no first-person model
	for it in the maps (h3_weapon_camera.c) */
	HALO2({ boolean h3_weapon_camera_following(long unit_index); if (h3_weapon_camera_following(unit_index)) {
		*perspective = _director_perspective_third_person; following = TRUE; } })
	/* port: Stubbs mode's camera behind Stubbs, the same for drawing and
	aiming (port/common/modes/stubbs/game/stubbs_player.c) */
	if (stubbs_mode_active() && stubbs_player_camera_following(unit_index, perspective))
		following = TRUE;

	return following;
}

void director_set_mode(
	short mode)
{
	match_assert("c:\\halo\\SOURCE\\camera\\director.c", 384, mode>=0 && mode<NUMBER_OF_DIRECTOR_GAME_MODES);
	if (director_globals.game_mode != mode)
	{
		director_globals.game_mode = mode;
		director_globals.initialize_camera = TRUE;
	}

	return;
}

/* port: the debug camera's file, d:\camera.txt as on the Xbox; on the
desktops it is the player's, in the save root (port/linux/src/xbox_files.c),
not beside the maps. Saving and loading act on the first local player, the
one whose view is shown (the active player need not be the first slot: a
game started from a controller in another port), and do nothing with none
(a dedicated server). A downloaded map's scripts can't save it
(hs_functions_denied_to_downloaded_maps): such a map must not write files. */
void director_save_camera(
	void)
{
	FILE *file;
	short local_player_index = local_player_get_next(NONE);

	if (local_player_index == NONE)
		return;
	file = fopen("d:\\camera.txt", "w");
	if (file)
	{
		struct observer_result const *camera;

		camera = observer_get_camera(local_player_index);
		fprintf(file, "%f %f %f\n", camera->position.x, camera->position.y, camera->position.z);
		fprintf(file, "%f %f %f\n", camera->forward.i, camera->forward.j, camera->forward.k);
		fprintf(file, "%f %f %f\n", camera->up.i, camera->up.j, camera->up.k);
		fprintf(file, "%f\n", camera->field_of_view);
		fclose(file);
	}

	return;
}

static void director_set_camera(
	short local_player_index,
	director_camera_update_proc camera_proc,
	boolean interpolate)
{
	struct director *director = director_get(local_player_index);

	director->camera_proc = camera_proc;
	director->debug_input_scale = 1.f;
	director->debug_controls = FALSE;
	if (interpolate)
		director->camera_change_pause = 1.f;

	return;
}

void director_load_camera(
	void)
{
	FILE *file;
	short local_player_index = local_player_get_next(NONE);

	if (local_player_index == NONE)
		return;
	file = fopen("d:\\camera.txt", "r");
	if (file)
	{
		real_point3d position;
		real_vector3d forward;
		real_vector3d derived_up;
		real_vector3d stored_up;
		real_vector3d cross_product;
		real field_of_view;
		struct director *director = director_get(local_player_index);
		struct flying_camera *camera =
			(struct flying_camera *)director->camera_data;

		fscanf(file, "%f %f %f\n", &position.x, &position.y, &position.z);
		fscanf(file, "%f %f %f\n", &forward.i, &forward.j, &forward.k);
		fscanf(file, "%f %f %f\n", &stored_up.i, &stored_up.j, &stored_up.k);
		fscanf(file, "%f\n", &field_of_view);
		fclose(file);

		flying_camera_new_from_point_and_vector(camera, &position, &forward);
		observer_up_from_forward(&forward, &derived_up);
		camera->roll = angle_between_vectors3d(&stored_up, &derived_up);
		cross_product3d(&stored_up, &derived_up, &cross_product);
		if (dot_product3d(&cross_product, &forward) > 0.f)
			camera->roll = -camera->roll;
		camera->field_of_view = field_of_view;
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)flying_camera_update,
			FALSE);
		director->camera_mode_index = _camera_flying;
	}

	return;
}

/* port: the debug camera of director_load_camera at a position and facing of
the caller's, for the audio probe (port/linux/game/audio_probe.c) */
void director_set_flying_camera(
	short local_player_index,
	real_point3d const *position,
	real_vector3d const *forward)
{
	struct director *director = director_get(local_player_index);

	flying_camera_new_from_point_and_vector(
		(struct flying_camera *)director->camera_data,
		position,
		forward);
	director_set_camera(
		local_player_index,
		(director_camera_update_proc)flying_camera_update,
		FALSE);
	director->camera_mode_index = _camera_flying;

	return;
}

static void director_initialize_variables(
	short local_player_index)
{
	short variable_index;
	struct director *director = director_get(local_player_index);

	for (variable_index = 0;
		variable_index < NUMBER_OF_DIRECTOR_VARIABLES;
		variable_index++)
	{
		director->debug_variables[variable_index].value = variables[variable_index].initial_value;
		director->debug_variables[variable_index].delta = 0.f;
		director->debug_variables[variable_index].velocity = 0.f;
	}

	return;
}

static void director_process_variables(
	short local_player_index,
	unsigned long control_flags,
	real speed_delta)
{
	short variable_index;
	struct director *director = director_get(local_player_index);

	director->debug_input_scale *=
		(real)pow((double)genius_boy, (double)speed_delta);
	director->debug_input_scale =
		PIN(director->debug_input_scale, 0.01f, 50.f);

	for (variable_index = 0;
		variable_index < NUMBER_OF_DIRECTOR_VARIABLES;
		variable_index++)
	{
		struct director_variable_definition const *definition =
			&variables[variable_index];
		struct director_variable_instance *instance =
			&director->debug_variables[variable_index];
		real hyper_scale = definition->has_hyper_scale
			? director->debug_input_scale
			: 1.f;
		real velocity_scale =
			1.f - PIN(friction * director_globals.dtime, 0.f, 1.f);
		boolean negative = definition->negative_bit != NONE &&
			TEST_FLAG(control_flags, definition->negative_bit);
		boolean positive = definition->positive_bit != NONE &&
			TEST_FLAG(control_flags, definition->positive_bit);
		boolean reset = definition->reset_bit != NONE &&
			TEST_FLAG(control_flags, definition->reset_bit);

		instance->velocity *= velocity_scale;
		if (negative && !positive)
		{
			instance->velocity -=
				definition->scale * director_globals.dtime * hyper_scale * acceleration_scale;
		}
		else if (positive && !negative)
		{
			instance->velocity +=
				definition->scale * director_globals.dtime * hyper_scale * acceleration_scale;
		}
		else if (game_in_editor())
		{
			instance->velocity = 0.f;
		}

		instance->delta = director_globals.dtime * instance->velocity;
		if (reset)
			instance->value = definition->initial_value;
		else
			instance->value += instance->delta;
		instance->value =
			PIN(instance->value, definition->minimum, definition->maximum);
	}

	return;
}

static void director_rotate_cameras(
	short local_player_index,
	short const *camera_modes,
	short camera_mode_count)
{
	short camera_mode;
	struct director *director = director_get(local_player_index);

	director->camera_mode_index = (director->camera_mode_index + 1) % camera_mode_count;
	camera_mode = camera_modes[director->camera_mode_index];
	switch (camera_mode)
	{
	case _camera_following:
		following_camera_new((struct following_camera *)director->camera_data);
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)following_camera_update,
			TRUE);
		break;

	case _camera_orbiting:
		orbiting_camera_new(
			(struct orbiting_camera *)director->camera_data,
			director->command.focus_distance,
			&director->command.forward);
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)orbiting_camera_update,
			TRUE);
		break;

	case _camera_flying:
		flying_camera_new_from_point_and_vector(
			(struct flying_camera *)director->camera_data,
			&director->command.focus_position,
			&director->command.forward);
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)flying_camera_update,
			TRUE);
		break;

	case _camera_editor:
		break;

	case _camera_first_person:
		first_person_camera_new((struct first_person_camera *)director->camera_data);
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)first_person_camera_update,
			TRUE);
		break;

	default:
		display_assert(NULL, "c:\\halo\\SOURCE\\camera\\director.c", 512, TRUE);
		system_exit(NONE);
		break;
	}

	console_printf(
		FALSE,
		"%s camera",
		director_camera_mode_names[camera_modes[director->camera_mode_index]]);
	return;
}

HALO2(boolean h3_chase_camera_cut(long unit_index);)
static void director_choose_game_perspective(
	short local_player_index,
	boolean force)
{
	director_perspective perspective;
	short following;
	long unit_index;
	struct director *director = director_get(local_player_index);

	unit_index = player_control_get_unit_index(local_player_index);
	following = director_desired_perspective(unit_index, &perspective);
	if (force || director->seat_state != perspective)
	{
		if (following == TRUE)
		{
			if (force || director->camera_proc == (director_camera_update_proc)first_person_camera_update)
			{
				following_camera_new((struct following_camera *)director->camera_data);
				director_set_camera(
					local_player_index,
					(director_camera_update_proc)following_camera_update,
					!force HALO2(&& !h3_chase_camera_cut(unit_index)));
			}
		}
		else if (force || director->camera_proc == (director_camera_update_proc)following_camera_update)
		{
			first_person_camera_new((struct first_person_camera *)director->camera_data);
			director_set_camera(
				local_player_index,
				(director_camera_update_proc)first_person_camera_update,
				!force);
		}

		director->seat_state = perspective;
	}

	return;
}

void director_script_camera(
	boolean scripted)
{
	short local_player_index;

	*director_camera_scripted = scripted;
	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		director_get(local_player_index);

		if (scripted)
		{
			director_set_camera(
				local_player_index,
				(director_camera_update_proc)scripted_camera_update,
				FALSE);
		}
		else
		{
			director_choose_game_perspective(local_player_index, TRUE);
		}

		scripted_camera_enable(scripted);
	}

	return;
}

static void director_choose_camera_game(
	short local_player_index,
	boolean initialize,
	boolean key)
{
	struct director *director = director_get(local_player_index);

	if (initialize)
	{
		first_person_camera_new((struct first_person_camera *)director->camera_data);
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)first_person_camera_update,
			FALSE);
		return;
	}
	else
	{
		long player_index = local_player_get_player_index(local_player_index);
		struct player_datum *player = player_get(player_index);
		/* port: and a network co-op player who hasn't spawned yet, waiting for
		the level's first checkpoint, watches too */
		boolean use_dead_camera = player->unit_index == NONE &&
			(player->statistics.deaths > 0 || players_coop_waiting_to_start(player_index) ||
				late_join_waiting(player_index) || host_rules_host_spectates(player_index));

		/* (port: not a client in another's game, the host's rules: a flying
		camera would see all of it, and one behind the player round its
		corners) */
		if (key && !network_game_distributed_client())
			director_rotate_cameras(local_player_index, director_game_camera_modes, 3);
		if (!*director_camera_scripted)
		{
			director_choose_game_perspective(local_player_index, initialize);
			if (use_dead_camera)
			{
				/* port: a dead network co-op player watches a living teammate
				(port/linux/game/coop_spectate.c), or its own body if nobody is
				alive; in multiplayer, one with a long wait to respawn follows a
				living player once the death camera is done
				(port/common/ui/game/follow_camera.c) */
				boolean coop = coop_spectating();
				long watched_unit_index = coop ? coop_spectate_unit(local_player_index) :
					follow_camera_unit(local_player_index);
				/* port: NONE asks dead_camera_new for the body. A respawn and
				another death can fall between frames, leaving the camera on
				the last teammate. In co-op, compare the actual target in
				either case. */
				long target_unit_index = watched_unit_index != NONE ? watched_unit_index : player->dead_unit_index;

				if (director->camera_proc != (director_camera_update_proc)dead_camera_update ||
					(coop && ((struct dead_camera *)director->camera_data)->unit_index != target_unit_index) ||
					(!coop && watched_unit_index != NONE &&
						((struct dead_camera *)director->camera_data)->unit_index != watched_unit_index))
				{
					dead_camera_new(
						(struct dead_camera *)director->camera_data,
						local_player_index,
						watched_unit_index);
					/* port: and in network co-op the camera stays on the body until
					coop_spectate_unit moves it to a teammate, rather than going round
					the living itself */
					if (coop)
						((struct dead_camera *)director->camera_data)->switch_timer = FLT_MAX;
					director_set_camera(
						local_player_index,
						(director_camera_update_proc)dead_camera_update,
						TRUE);
				}
				if (watched_unit_index != NONE)
					coop_spectate_camera((struct dead_camera *)director->camera_data);
			}
			else if (director->camera_proc == (director_camera_update_proc)dead_camera_update)
			{
				director_choose_game_perspective(local_player_index, TRUE);
			}
		}
	}

	return;
}

static void director_choose_camera_editor(
	short local_player_index,
	boolean initialize,
	boolean key)
{
	struct director *director = director_get(local_player_index);

	if (initialize || director->camera_proc != (director_camera_update_proc)editor_camera_update)
	{
		editor_camera_new(
			(struct flying_camera *)director->camera_data,
			local_player_index);
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)editor_camera_update,
			FALSE);
	}

	return;
}

static void director_choose_camera_script_camera_record(
	short local_player_index,
	boolean initialize,
	boolean key)
{
	if (initialize)
	{
		struct director *director = director_get(local_player_index);

		first_person_camera_new((struct first_person_camera *)director->camera_data);
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)first_person_camera_update,
			FALSE);
	}
	else if (key)
	{
		director_rotate_cameras(
			local_player_index,
			director_script_camera_record_camera_modes,
			4);
	}

	return;
}

static boolean director_update_controls(
	short local_player_index,
	struct camera_control *controls)
{
	boolean switch_camera = FALSE;
	long player_index;
	struct director *director = director_get(local_player_index);

	csmemset(controls, 0, sizeof(*controls));
	controls->local_player_index = local_player_index;
	controls->seconds_elapsed = director_globals.dtime;
#ifndef HALO_CONSOLE_NO_FORGE
	/* port: Forge's monitor (port/common/modes/forge/game/forge.c) flies the flying
	camera by its own controls; the player's are not read */
	{
		struct forge_camera_input forge_input;

		if (forge_camera_input(local_player_index, director_globals.dtime, &forge_input))
		{
			controls->facing_delta.yaw = forge_input.facing_delta.yaw;
			controls->facing_delta.pitch = forge_input.facing_delta.pitch;
			controls->position_delta = forge_input.translation;
			controls->active = TRUE;
			director_inhibit_input(local_player_index);
			director_inhibit_facing(local_player_index);
			return FALSE;
		}
	}
#endif
	player_index = player_get(
		local_player_get_player_index(local_player_index))->local_player_index;
	if (player_index != NONE && input_has_gamepad((short)player_index))
	{
		struct gamepad_state const *gamepad =
			input_get_gamepad_state((short)player_index);
		/* port: a free camera, the flying one: not the player's own view */
		boolean free_camera =
			director->camera_proc !=
				(director_camera_update_proc)first_person_camera_update &&
			director->camera_proc !=
				(director_camera_update_proc)following_camera_update;
		struct director_debug_keys keys;
		byte key_ticks;
		byte ticks;

		/* port: the mouse and keyboard's, read every frame (the wheel's
		notches are counted once) */
		director_debug_keys_read((short)player_index, free_camera, &keys);
		key_ticks = director_debug_switch_key_ticks(local_player_index, keys.switch_key);
		/* port: in a game the black button is a player's control (switch
		grenades, or melee in Bumper Jumper), and holding it never switched
		the camera there in retail, whose director_choose_camera_game leaves
		the switch unread: only the editor's and the script camera
		recorder's switch with it (game issue #2471: a player holding it
		cycled from first person to the flying and following cameras each
		second). Backspace still switches in a game */
		ticks = director_globals.game_mode == _director_mode_game ||
			director_globals.game_mode == _director_mode_netgame ? key_ticks :
			MAX(gamepad->buttons[_gamepad_analog_button_black], key_ticks); HALO2({ /* port: not in Halo 3, where the button is RB (enter/leave a seat); h3_spec_vehicles.c */ boolean h3_camera_switch_by_pad(void); if (!h3_camera_switch_by_pad()) ticks = key_ticks; })

		if (director_camera_switch_fast)
		{
			switch_camera = ticks == 1;
		}
		else
		{
			/* The hold count is in 30 Hz ticks (input_xbox.c) and this runs
			once a frame, several frames a tick: switch once per second held,
			on the frame the count reaches it. */
			static byte last_ticks[MAXIMUM_NUMBER_OF_LOCAL_PLAYERS];

			switch_camera = ticks > 0 && ticks % TICKS_PER_SECOND == 0 &&
				ticks != last_ticks[local_player_index];
			last_ticks[local_player_index] = ticks;
		}

		if (free_camera)
		{
			/* port: the controller's right stick click turns its flying on
			and off; the middle mouse button flies only while held, and
			never changes the controller's (the mouse's wins a frame both
			want). Both fly by the player's movement and look as player
			control made them (player_control_get_debug_camera_input):
			the sticks, keys and mouse, with the player's sensitivity and
			inversion. */
			if (gamepad->buttons[_gamepad_binary_button_right_thumb] == 1)
				director->debug_controls = !director->debug_controls;
			if (keys.middle || director->debug_controls)
			{
				unsigned long control_flags = 0;
				real_vector2d throttle;
				real_euler_angles2d facing_delta;

				player_control_get_debug_camera_input(
					local_player_index,
					&throttle,
					&facing_delta);
				if (keys.middle)
				{
					SET_FLAG(control_flags, _camera_control_up_bit, keys.up);
					SET_FLAG(control_flags, _camera_control_down_bit, keys.down);
					controls->wheel_delta = keys.wheel;
				}
				else
				{
					SET_FLAG(
						control_flags,
						_camera_control_up_bit,
						gamepad->buttons[_gamepad_analog_button_right_trigger] != 0 || keys.up);
					SET_FLAG(
						control_flags,
						_camera_control_down_bit,
						gamepad->buttons[_gamepad_analog_button_left_trigger] != 0 || keys.down);
					controls->wheel_delta =
						(real)((gamepad->buttons[_gamepad_binary_button_dpad_up] > 1) -
							(gamepad->buttons[_gamepad_binary_button_dpad_down] > 1)) * 0.4f;
				}
				director_process_variables(
					local_player_index,
					control_flags,
					controls->wheel_delta);
				controls->facing_delta.yaw = facing_delta.yaw;
				controls->facing_delta.pitch = facing_delta.pitch;
				controls->position_delta.i = throttle.i *
					director->debug_input_scale * director_globals.dtime * debug_full_throttle_speed;
				controls->position_delta.j = throttle.j *
					director->debug_input_scale * director_globals.dtime * debug_full_throttle_speed;
				controls->position_delta.k +=
					director->debug_variables[_variable_height].delta;
				controls->active = TRUE;
				director_inhibit_input(local_player_index);
				director_inhibit_facing(local_player_index);
			}
		}
	}

	return switch_camera;
}

static void director_choose_camera(
	short local_player_index,
	boolean initialize,
	boolean key)
{
	switch (director_globals.game_mode)
	{
	case _director_mode_game:
	case _director_mode_netgame:
		director_choose_camera_game(local_player_index, initialize, key);
		return;

	case _director_mode_editor:
		director_choose_camera_editor(local_player_index, initialize, key);
		return;

	case _director_mode_script_camera_record:
		director_choose_camera_script_camera_record(local_player_index, initialize, key);
		return;
	}

	return;
}

void director_initialize_for_new_map(
	void)
{
	short local_player_index;

	director_globals.game_mode = game_in_editor() ? _director_mode_editor : _director_mode_game;
	director_globals.initialize_camera = FALSE;
	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		struct director *director = director_get(local_player_index);

		director->bored = FALSE;
		director->bored_time = 0;
		director->camera_change_pause = 0.f;
		director_choose_camera(local_player_index, TRUE, FALSE);
		director_initialize_variables(local_player_index);
	}

	return;
}

void director_update(
	real time_delta_sec)
{
	short local_player_index;

	director_globals.dtime = time_delta_sec;
	for (local_player_index = 0;
		local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS;
		local_player_index++)
	{
		if (local_player_get_player_index(local_player_index) != NONE)
		{
			boolean switch_camera;
			struct camera_control controls;
			struct observer_command command;
			struct director *director = director_get(local_player_index);

			director->inhibited_facing = FALSE;
			director->inhibited_input = FALSE;
			switch_camera =
				director_update_controls(local_player_index, &controls);
			director_choose_camera(
				local_player_index,
				director_globals.initialize_camera,
				switch_camera);
			director_globals.initialize_camera = FALSE;
			csmemset(&command, 0, sizeof(command));

			if (director->camera_proc &&
				(director->camera_proc !=
					(director_camera_update_proc)scripted_camera_update ||
				local_player_index == local_player_get_next(NONE)))
			{
				director->camera_proc(
					director->camera_data,
					&controls,
					&command);
			}

			if (TEST_FLAG(command.flags, _observer_command_valid_bit))
			{
				if (director->camera_change_pause != 0.f)
				{
					if (director->camera_change_pause < 0.2f &&
						director->camera_proc ==
							(director_camera_update_proc)first_person_camera_update)
					{
						director->camera_change_pause = 0.f;
						command.parameter_timers[0] = 0.f;
						command.parameter_flags[0] =
							FLAG(_observer_time_valid_bit) |
							FLAG(_observer_time_force_bit);
						command.parameter_timers[2] = 0.f;
						command.parameter_flags[2] =
							FLAG(_observer_time_valid_bit) |
							FLAG(_observer_time_force_bit);
					}
					else
					{
						command.timer = MAX(
							command.timer,
							director->camera_change_pause);
					}

					director->camera_change_pause = MAX(
						0.f,
						director->camera_change_pause - time_delta_sec);
				}

				director->command = command;
			}
			else
			{
				SET_FLAG(
					director->command.flags,
					_observer_command_valid_bit,
					FALSE);
			}

			HALO2(if (__extension__ ({ boolean halo3_mode_active(void); boolean halo3odst_mode_active(void); halo3_mode_active() || halo3odst_mode_active(); }) && __extension__ ({ boolean h3_theater_camera(short, struct observer_command const *); h3_theater_camera(local_player_index, &director->command); })) continue; /* port: a Halo 3 film's Theater camera; the director as recorded (port/linux/game/halo2/h3_theater.c) */) observer_set_camera(local_player_index, &director->command);
		}
	}

	return;
}

#ifndef HALO_CONSOLE_NO_FORGE
/* port: Forge's monitor (port/common/modes/forge/game/forge.c): the flying camera at
position looking along forward, as debug_camera_load puts it (fly), or the
player's own camera again */
void director_forge_camera(
	short local_player_index,
	boolean fly,
	real_point3d const *position,
	real_vector3d const *forward)
{
	struct director *director = director_get(local_player_index);

	if (fly)
	{
		flying_camera_new_from_point_and_vector(
			(struct flying_camera *)director->camera_data,
			position,
			forward);
		director_set_camera(
			local_player_index,
			(director_camera_update_proc)flying_camera_update,
			FALSE);
		director->camera_mode_index = _camera_flying;
	}
	else
	{
		director_choose_game_perspective(local_player_index, TRUE);
	}

	return;
}

#endif
void director_initialize_for_saved_game(
	void)
{
	director_initialize_for_new_map();
	director_script_camera(*director_camera_scripted);

	return;
}

short director_camera_deterministic(
	long unit_index,
	real_point3d *position,
	real_vector3d *forward)
{
	director_perspective perspective;
	short following;

	following = director_desired_perspective(unit_index, &perspective);
	if (!following)
		first_person_camera_deterministic(unit_index, position, forward);
	else
		following_camera_deterministic(unit_index, position, forward);

	return following;
}

/* ---------- private code */
