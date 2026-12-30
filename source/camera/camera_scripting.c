/*
CAMERA_SCRIPTING.C

symbols in this file:
00073650 0020:
	_scripted_camera_enable (0000)
00073670 00d0:
	_scripted_camera_set_animation (0000)
00073740 0040:
	_scripted_camera_set_first_person (0000)
00073780 0040:
	_scripted_camera_set_dead (0000)
000737C0 0030:
	_scripted_camera_object_is_first_person_camera (0000)
000737F0 00e0:
	_scripted_camera_set (0000)
000738D0 0020:
	_scripted_camera_set_absolute (0000)
000738F0 00d0:
	_scripted_camera_set_camera_point_relative (0000)
000739C0 0030:
	_scripted_camera_set_camera_point_absolute (0000)
000739F0 0010:
	_scripted_camera_next_camera_point (0000)
00073A00 0010:
	_scripted_camera_object_relative_to (0000)
00073A10 0020:
	_scripted_camera_time (0000)
00073A30 0680:
	_scripted_camera_update (0000)
00256A7C 003d:
	??_C@_0DN@JNLEKBID@cannot?5set?5first?5person?5camera?5o@ (0000)
00256ABC 0029:
	??_C@_0CJ@GLCFCHKA@c?3?2halo?2SOURCE?2camera?2camera_scr@ (0000)
002DCB60 0040:
	_camera_script_globals (0000)
*/

/* ---------- headers */

#include "camera_scripting.h"
#include "director.h"
#include "observer.h" /* port: (scripted_camera_mark_cut) */

#include "cseries/cseries.h"
#include "cseries/errors.h"
#include "game/game.h"
#include "math/real_math.h"
#include "models/model_animation_definitions.h"
#include "objects/objects.h"
#include "scenario/scenario.h"
#include "scenario/scenario_definitions.h"
#include "tag_files/tag_groups.h"
#include "game/players.h" /* port: (scripted_camera_mark_cut) */
#include "spv3_mode.h" /* port: port/common/modes/spv3/game/spv3_mode.c */
#include "opensauce.h" /* port: port/common/modes/opensauce/game/opensauce_map.c */
#include "opensauce_survey.h" /* port: port/common/modes/opensauce/game/opensauce_survey.c */

/* ---------- constants */

enum
{
	_camera_script_mode_point = 0,
	_camera_script_mode_animation,
	_camera_script_mode_first_person,
	_camera_script_mode_dead,
	NUMBER_OF_CAMERA_SCRIPT_MODES,
};

/* ---------- macros */

/* ---------- structures */

struct camera_control
{
#ifdef HALO_BIG_ENDIAN
	/* port: as director.c writes it: a long read here would have the short in its high half */
	short local_player_index;
	boolean active;
	byte pad3;
#else
	long unknown0;
#endif
	real seconds_elapsed;
};

struct dead_camera
{
	real_point3d position;
	real_euler_angles2d facing;
	real distance;
	real field_of_view;
	real timer;
	long player_index;
	long current_player_index;
	long unit_index;
	real switch_timer;
};

struct scripted_camera_command
{
	long flags;
	real_point3d position;
	real_vector3d offset;
	real depth;
	real field_of_view;
	real_vector3d forward;
	real_vector3d up;
	real_vector3d velocity;
	real timer;
	byte position_flags;
	byte offset_flags;
	byte distance_flags;
	byte field_of_view_flags;
	byte orientation_flags;
	byte pad51[3];
	real position_timer;
	real offset_timer;
	real distance_timer;
	real field_of_view_timer;
	real orientation_timer;
};

struct scripted_camera_globals
{
	boolean enabled;
	boolean first_update;
	short mode;
	short camera_point_index;
	byte pad06[2];
	real timer;
	real_point3d point;
	real_vector3d forward;
	real_vector3d up;
	real field_of_view;
	long relative_object_index;
	long animation_graph_index;
	short animation_index;
};

typedef char scripted_camera_command_size_assert[
	sizeof(struct scripted_camera_command) == 0x68 ? 1 : -1];
typedef char scripted_camera_globals_size_assert[
	sizeof(struct scripted_camera_globals) == 0x40 ? 1 : -1];

/* ---------- prototypes */

void scripted_camera_set(
	short camera_point_index,
	word transition_time,
	long relative_object_index);
void first_person_camera_fake(
	long unit_index,
	struct scripted_camera_command *result);
void dead_camera_new(
	struct dead_camera *camera,
	short local_player_index,
	long unit_index);
void dead_camera_update(
	struct dead_camera *camera,
	struct camera_control const *controls,
	struct scripted_camera_command *result);

/* ---------- globals */

/* name from the 2003 PC demo PDB and the HCEX PDB (camera_scripting file static); January's 64 bytes are
 * identical to the demo's and it has no public for it (static) */
static struct scripted_camera_globals camera_script_globals =
{
	FALSE,
	FALSE,
	NONE,
	NONE,
	{ 0, 0 },
	0.f,
	{ { 0.f, 0.f, 0.f } },
	{ { 0.f, 0.f, 1.f } },
	{ { 0.f, 1.f, 0.f } },
	1.22173047f,
	NONE,
	NONE,
	0
};

/* port: camera_time counted in game ticks (#2263). The camera's timer
counts down in the director's update, by each drawn frame's time, and
camera_time read it. On the Xbox a frame was a tick. With frames drawn
between ticks, frame times that vary from run to run, or a network game
whose ticks follow the clock, the frames' times added up to a tick more or
less on one run than on another: a script's (sleep (camera_time)) woke a
tick apart, and the level played out two ways from there (a30 from tick
315). The scripts now read a copy of the timer counted down by a thirtieth
of a second each game tick, as the Xbox's was at a frame a tick (the same
float steps), while the scripted camera is on (the director counts it down
only then). The camera itself still moves by the frames' timer, as before. */
static struct
{
	real timer;
	/* the game tick it has been counted down to, or NONE while the
	scripted camera is off */
	long counted_to;
} camera_script_ticks = { 0.f, NONE };

static long scripted_camera_ticks_now(
	void)
{
	return game_time_initialized() ? game_time_get() : NONE;
}

/* (the ticks run since it was last counted; none before the tick it
counted to: a checkpoint reverted to before it, or a new map's game time) */
static void scripted_camera_ticks_count(
	void)
{
	long now = scripted_camera_ticks_now();

	if (camera_script_ticks.counted_to == NONE || now == NONE)
		return;
	while (camera_script_ticks.counted_to < now && camera_script_ticks.timer > 0.f)
	{
		camera_script_ticks.timer = MAX(0.f, camera_script_ticks.timer - 1.f / 30.f);
		camera_script_ticks.counted_to++;
	}
	camera_script_ticks.counted_to = now;
	return;
}

static void scripted_camera_timer_set(
	real seconds)
{
	camera_script_globals.timer = seconds;
	camera_script_ticks.timer = seconds;
	camera_script_ticks.counted_to = camera_script_globals.enabled ? scripted_camera_ticks_now() : NONE;
	return;
}

/* ---------- public code */

void scripted_camera_enable(
	boolean enabled)
{
	/* port: (camera_script_ticks; director_script_camera calls this once
	for each local player) */
	if (enabled && camera_script_ticks.counted_to == NONE)
	{
		camera_script_ticks.counted_to = scripted_camera_ticks_now();
	}
	else if (!enabled && camera_script_ticks.counted_to != NONE)
	{
		scripted_camera_ticks_count();
		camera_script_ticks.counted_to = NONE;
	}
	camera_script_globals.enabled = enabled;
	camera_script_globals.first_update = TRUE;
	return;
}

/* port: the scripted camera's animation, forgotten. These globals are not
game state and outlive the map: the animation graph a level's last
(camera_set_animation) named is a tag of that level. Stubbs's c10 turns the
scripted camera on and sleeps before it sets a camera, so the camera's
update read b30's animation graph in c10's tags and the game halted
("expected tag group 'antr' but got 'snd!'"; the retail game has no such
check and reads whatever tag is there). Stubbs mode forgets it when a map
is let go (director_dispose_from_old_map); a Halo game is as it was. */
void scripted_camera_forget_animation(
	void)
{
	if (camera_script_globals.mode == _camera_script_mode_animation)
	{
		camera_script_globals.mode = NONE;
		camera_script_globals.animation_graph_index = NONE;
		camera_script_globals.animation_index = 0;
	}
	return;
}

void scripted_camera_set_animation(
	long animation_graph_index,
	char const *animation_name)
{
	struct animation_graph *animation_graph;
	struct animation *animation;
	short animation_index;

	if (animation_graph_index != NONE)
	{
		animation_graph = animation_graph_definition_get(animation_graph_index);
		if (animation_graph->nodes.count == 1)
		{
			animation_index = 0;
			while (animation_index < animation_graph->animations.count)
			{
				animation = TAG_BLOCK_GET_ELEMENT(
					&animation_graph->animations,
					animation_index,
					struct animation);
				if (!_stricmp(animation_name, animation->name))
				{
					camera_script_globals.camera_point_index = NONE;
					camera_script_globals.relative_object_index = NONE;
					camera_script_globals.mode = _camera_script_mode_animation;
					camera_script_globals.first_update = TRUE;
					camera_script_globals.animation_index = animation_index;
					camera_script_globals.animation_graph_index = animation_graph_index;
					camera_script_globals.field_of_view = 1.22173047f;
					scripted_camera_timer_set((real)(animation->frame_count / TICKS_PER_SECOND));
					break;
				}

				animation_index++;
			}
		}
	}

	return;
}

void scripted_camera_set_first_person(
	long unit_index)
{
	if (unit_index != NONE)
	{
		camera_script_globals.mode = _camera_script_mode_first_person;
		camera_script_globals.first_update = TRUE;
		camera_script_globals.relative_object_index = unit_index;
	}
	else
	{
		error(
			_error_silent,
			"cannot set first person camera on a unit that doesn't exist.");
	}

	return;
}

void scripted_camera_set_dead(
	long unit_index)
{
	if (unit_index != NONE)
	{
		camera_script_globals.mode = _camera_script_mode_dead;
		camera_script_globals.first_update = TRUE;
		camera_script_globals.relative_object_index = unit_index;
	}
	else
	{
		error(
			_error_silent,
			"cannot set first person camera on a unit that doesn't exist.");
	}

	return;
}

boolean scripted_camera_object_is_first_person_camera(
	long object_index)
{
	return camera_script_globals.enabled &&
		camera_script_globals.mode == _camera_script_mode_first_person &&
		camera_script_globals.relative_object_index == object_index;
}

void scripted_camera_set(
	short camera_point_index,
	word transition_time,
	long relative_object_index)
{
	struct scenario_cutscene_camera_point *camera_point;
	long camera_time;

	camera_point = TAG_BLOCK_GET_ELEMENT(
		&global_scenario_get()->cutscene_camera_points,
		camera_point_index,
		struct scenario_cutscene_camera_point);
	camera_time = (short)transition_time / TICKS_PER_SECOND;
	camera_script_globals.mode = _camera_script_mode_point;
	camera_script_globals.first_update = TRUE;
	camera_script_globals.camera_point_index = camera_point_index;
	camera_script_globals.point = camera_point->position;
	vectors3d_from_euler_angles3d(
		&camera_script_globals.forward,
		&camera_script_globals.up,
		&camera_point->orientation);
	if (camera_point->field_of_view != 0.f)
		camera_script_globals.field_of_view = camera_point->field_of_view;
	else
		camera_script_globals.field_of_view = 1.22173047f;
	/* port: an OpenSauce map's camera points may be wider than the Xbox's
	camera takes (SPV3's menus' is 95 degrees); on such a map, and in SPV3
	mode, they are narrowed to it, and logged (opensauce_survey.c). Only the
	Custom Edition builds load OpenSauce maps (opensauce_map.c) */
	if ((spv3_mode_active()
#ifdef HALO_CUSTOM_EDITION
		|| opensauce_map_active()
#endif
		) && camera_script_globals.field_of_view > _pi / 2.f)
	{
		char what[96];

		snprintf(what, sizeof(what), "camera point %d's field of view %.3f narrowed to %.3f", camera_point_index,
			camera_script_globals.field_of_view, _pi / 2.f);
		opensauce_survey_note_correction(what);
		camera_script_globals.field_of_view = _pi / 2.f;
	}
	camera_script_globals.relative_object_index = relative_object_index;
	scripted_camera_timer_set((real)camera_time);

	director_update(0.f);
	observer_update(0.0001f);
	return;
}

void scripted_camera_set_absolute(
	short camera_point_index,
	word transition_time)
{
	scripted_camera_set(camera_point_index, transition_time, NONE);
	return;
}

void scripted_camera_set_camera_point_relative(
	real_point3d const *position,
	real_vector3d const *forward,
	real_vector3d const *up,
	real field_of_view,
	word transition_time,
	long relative_object_index)
{
	camera_script_globals.mode = _camera_script_mode_point;
	camera_script_globals.camera_point_index = NONE;
	camera_script_globals.point = *position;
	camera_script_globals.forward = *forward;
	camera_script_globals.up = *up;
	if (field_of_view != 0.f)
		camera_script_globals.field_of_view = field_of_view;
	else
		camera_script_globals.field_of_view = 1.22173047f;
	scripted_camera_timer_set((real)((short)transition_time / TICKS_PER_SECOND));
	camera_script_globals.relative_object_index = relative_object_index;

	director_update(0.f);
	observer_update(0.0001f);
	return;
}

void scripted_camera_set_camera_point_absolute(
	real_point3d const *position,
	real_vector3d const *forward,
	real_vector3d const *up,
	real field_of_view,
	word transition_time)
{
	scripted_camera_set_camera_point_relative(
		position,
		forward,
		up,
		field_of_view,
		transition_time,
		NONE);
	return;
}

short scripted_camera_next_camera_point(
	void)
{
	return camera_script_globals.camera_point_index;
}

long scripted_camera_object_relative_to(
	void)
{
	return camera_script_globals.relative_object_index;
}

short scripted_camera_time(
	void)
{
	/* port: counted in game ticks (camera_script_ticks) */
	scripted_camera_ticks_count();
	return (short)(camera_script_ticks.timer * 30.f);
}

/* port: the cuts a script's camera commands make, marked for the frames
drawn between ticks (render_interpolation.c, render_interpolation_camera_cut):
the camera is not blended across them, however near the two shots are (the
a10 opening has four cuts a world unit or a quarter turn apart, drawn as
quick whips). Only the scripts' commands mark cuts, at their entry points
(hs.c): a co-op client puts the host's camera in the scripted camera with
scripted_camera_set_camera_point_relative every tick, as the editor's camera
does, and neither is a cut.

A command is a cut only when the observer takes it at once.
observer_update_command keeps a transition still running for a command that
does not force its time: a camera point relative to an object (its focus),
a unit's eyes, and the player's own camera after camera_control false all
finish the running transition first. The scripted camera's other commands
force their time. Each local player whose observer has no transition
running is marked. */
static void scripted_camera_mark_cut(
	boolean when_settled)
{
	short local_player_index;

	for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		if (local_player_get_player_index(local_player_index) != NONE &&
			(!when_settled || observer_command_has_finished(local_player_index)))
		{
			render_interpolation_camera_cut(local_player_index);
		}
	}

	return;
}

/* camera_control */
void scripted_camera_control_from_script(
	boolean scripted)
{
	boolean was_scripted = camera_script_globals.enabled;

	director_script_camera(scripted);
	/* (the scripted camera's first command, if it has no transition of its
	own; the player's camera after it once its transition has finished: the
	observer has not taken either yet) */
	if (scripted && !was_scripted && camera_script_globals.enabled && !(camera_script_globals.timer > 0.f))
		scripted_camera_mark_cut(FALSE);
	else if (!scripted && was_scripted && !camera_script_globals.enabled)
		scripted_camera_mark_cut(TRUE);

	return;
}

/* camera_set and camera_set_relative: the observer has taken the command
(scripted_camera_set's observer_update), its time kept if still running */
void scripted_camera_set_from_script(
	short camera_point_index,
	word transition_time,
	long relative_object_index)
{
	scripted_camera_set(camera_point_index, transition_time, relative_object_index);
	if (camera_script_globals.enabled)
		scripted_camera_mark_cut(TRUE);

	return;
}

void scripted_camera_set_absolute_from_script(
	short camera_point_index,
	word transition_time)
{
	scripted_camera_set_from_script(camera_point_index, transition_time, NONE);
	return;
}

/* camera_set_animation: its first frame at once (an animation that was not
found changes nothing) */
void scripted_camera_set_animation_from_script(
	long animation_graph_index,
	char const *animation_name)
{
	boolean first_update = camera_script_globals.first_update;

	camera_script_globals.first_update = FALSE;
	scripted_camera_set_animation(animation_graph_index, animation_name);
	if (camera_script_globals.first_update)
	{
		if (camera_script_globals.enabled)
			scripted_camera_mark_cut(FALSE);
	}
	else
	{
		camera_script_globals.first_update = first_update;
	}

	return;
}

/* camera_set_first_person: the unit's eyes, if no transition is still
running (the observer has not taken the command yet) */
void scripted_camera_set_first_person_from_script(
	long unit_index)
{
	scripted_camera_set_first_person(unit_index);
	if (unit_index != NONE && camera_script_globals.enabled)
		scripted_camera_mark_cut(TRUE);

	return;
}

#if defined(HALO_PORT_FRAMES_BETWEEN_TICKS) && !defined(HALO_CONSOLE_VIEW_INTERPOLATION)
/* port: a camera animation is played by the director every frame, from a
timer the frames count down, and the frame it shows is the whole frame the
timer has reached. At one frame a tick (the Xbox) that is a new frame of the
animation every frame. With frames drawn between ticks the shown frame
changed on whichever drawn frame the timer crossed it, out of step with the
ticks the camera is blended between (render_interpolation.c), so a cutscene
camera moved by two frames of its animation one tick and none the next.
Here the camera is placed between the animation's frame and the next one by
how far the timer is between them, so it moves smoothly with the timer. Two
frames too far apart to be one move (a cut inside the animation) are not
blended. */
static void scripted_camera_animation_between_frames(
	struct animation *animation,
	real position,
	real_matrix4x3 *root_matrix)
{
	long frame_count = animation->frame_count;
	short frame;
	real along;
	real_matrix4x3 next;
	real_vector3d moved;
	real dot;

	if (!(position >= 0.f) || position >= (real)(frame_count - 1))
	{
		return;
	}
	frame = (short)position;
	along = position - (real)frame;
	if (along <= 0.f)
	{
		return;
	}
	animation_get_root_matrix(NULL, animation, (short)(frame + 1), &next);
	moved.i = next.position.x - root_matrix->position.x;
	moved.j = next.position.y - root_matrix->position.y;
	moved.k = next.position.z - root_matrix->position.z;
	if (!(dot_product3d(&moved, &moved) <= 3.f * 3.f) ||
		!(dot_product3d(&root_matrix->forward, &next.forward) >= 0.5f))
	{
		return;
	}
	root_matrix->position.x += moved.i * along;
	root_matrix->position.y += moved.j * along;
	root_matrix->position.z += moved.k * along;
	root_matrix->forward.i += (next.forward.i - root_matrix->forward.i) * along;
	root_matrix->forward.j += (next.forward.j - root_matrix->forward.j) * along;
	root_matrix->forward.k += (next.forward.k - root_matrix->forward.k) * along;
	root_matrix->up.i += (next.up.i - root_matrix->up.i) * along;
	root_matrix->up.j += (next.up.j - root_matrix->up.j) * along;
	root_matrix->up.k += (next.up.k - root_matrix->up.k) * along;
	normalize3d(&root_matrix->forward);
	/* (up kept square to forward) */
	dot = dot_product3d(&root_matrix->up, &root_matrix->forward);
	root_matrix->up.i -= root_matrix->forward.i * dot;
	root_matrix->up.j -= root_matrix->forward.j * dot;
	root_matrix->up.k -= root_matrix->forward.k * dot;
	normalize3d(&root_matrix->up);
	cross_product3d(&root_matrix->up, &root_matrix->forward, &root_matrix->left);

	return;
}

#endif
void scripted_camera_update(
	struct dead_camera *camera,
	struct camera_control const *controls,
	struct scripted_camera_command *result)
{
	real_point3d focus_position;
	real speed;

	focus_position = *global_origin3d;
	speed = game_time_get_speed();
	result->flags = FLAG(3);
	if (game_time_get_paused())
	{
		result->flags |= FLAG(5);
	}
	else
	{
		result->flags &= ~FLAG(5);
	}

	HALO2({ real_point3d h2_point; real_vector3d h2_forward, h2_up; real h2_field_of_view; if (h2_cinematics_camera_frame(&h2_point, &h2_forward, &h2_up, &h2_field_of_view)) { camera_script_globals.mode = _camera_script_mode_point; camera_script_globals.camera_point_index = NONE; camera_script_globals.relative_object_index = NONE; camera_script_globals.point = h2_point; camera_script_globals.forward = h2_forward; camera_script_globals.up = h2_up; camera_script_globals.field_of_view = h2_field_of_view; camera_script_globals.timer = 0.f; } }) switch (camera_script_globals.mode)
	{
	case _camera_script_mode_point:
		if (camera_script_globals.relative_object_index != NONE)
		{
			struct object_datum *object;

			object = object_try_and_get_and_verify_type(
				camera_script_globals.relative_object_index,
				_object_mask_all);
			if (!object)
			{
				break;
			}
			focus_position = object->object.bounding_sphere_center;
		}

		result->timer = speed != 0.f
			? camera_script_globals.timer / speed
			: 0.f;
		result->field_of_view = camera_script_globals.field_of_view;
		result->forward = camera_script_globals.forward;
		result->up = camera_script_globals.up;
		if (camera_script_globals.relative_object_index != NONE)
		{
			real angle;
			real cosine_value;
			real dot;
			real rotated_offset_i;
			real sine_value;
			real_vector3d offset;

			angle = arctangent(result->forward.j, result->forward.i);
			dot = dot_product3d(
				(real_vector3d const *)&camera_script_globals.point,
				&result->forward);
			if (dot > 0.f)
			{
				dot = 0.f;
			}

			result->depth = -dot;
			result->position = focus_position;
			offset.i = camera_script_globals.point.x - dot * result->forward.i;
			offset.j = camera_script_globals.point.y - dot * result->forward.j;
			offset.k = camera_script_globals.point.z - dot * result->forward.k;
			result->position_timer = 0.f;
			result->position_flags = 1;
			sine_value = sine(angle);
			cosine_value = cosine(angle);
			rotated_offset_i = offset.i * cosine_value;
			rotated_offset_i += sine_value * offset.j;
			result->offset.i = rotated_offset_i;
			result->offset.j = sine_value * offset.i - cosine_value * offset.j;
			result->offset.k = offset.k;
			result->flags |= FLAG(0);
		}
		else
		{
			result->position = camera_script_globals.point;
			result->flags |= FLAG(0);
		}
		break;

	case _camera_script_mode_animation:
		{
			struct animation_graph *animation_graph;
			struct animation *animation;
			short frame;
			long frame_count;
			real_matrix4x3 root_matrix;

			animation_graph = animation_graph_definition_get(
				camera_script_globals.animation_graph_index);
			animation = TAG_BLOCK_GET_ELEMENT(
				&animation_graph->animations,
				camera_script_globals.animation_index,
				struct animation);
			frame_count = animation->frame_count;
			frame = (short)(frame_count - camera_script_globals.timer * 30.f);
			animation_get_root_matrix(
				NULL,
				animation,
				frame < 0 ? 0 : MIN(frame, frame_count - 1),
				&root_matrix);
#if defined(HALO_PORT_FRAMES_BETWEEN_TICKS) && !defined(HALO_CONSOLE_VIEW_INTERPOLATION)
			if (halo_interpolation_enabled())
			{
				scripted_camera_animation_between_frames(
					animation,
					(real)frame_count - camera_script_globals.timer * 30.f,
					&root_matrix);
			}
#endif
			result->forward = root_matrix.forward;
			result->up = root_matrix.up;
			result->field_of_view = DEGREES_TO_RADIANS(70.f);
			result->position = root_matrix.position;
			result->depth = 0.f;
			result->timer = 0.f;
			result->flags |= FLAG(0);
		}
		break;

	case _camera_script_mode_first_person:
		if (object_try_and_get_and_verify_type(
			camera_script_globals.relative_object_index,
			_object_mask_unit))
		{
			first_person_camera_fake(
				camera_script_globals.relative_object_index,
				result);
		}
		break;

	case _camera_script_mode_dead:
		if (object_try_and_get_and_verify_type(
			camera_script_globals.relative_object_index,
			_object_mask_unit))
		{
			if (camera_script_globals.first_update)
			{
				dead_camera_new(
					camera,
#ifdef HALO_BIG_ENDIAN
					controls->local_player_index, /* port: (the struct above) */
#else
					(short)controls->unknown0,
#endif
					camera_script_globals.relative_object_index);
			}
			dead_camera_update(camera, controls, result);
		}
		break;
	}

	camera_script_globals.timer = MAX(
		0.f,
		camera_script_globals.timer - speed * controls->seconds_elapsed);
	camera_script_globals.first_update = FALSE;

	match_vassert(
		"c:\\halo\\SOURCE\\camera\\camera_scripting.c",
		0x172,
		!(result->flags & FLAG(0)) ||
		(valid_real_vector3d_axes2(&result->forward, &result->up) &&
			valid_real(result->position.x) && result->position.x>=-5000.f && result->position.x<=5000.f &&
			valid_real(result->position.y) && result->position.y>=-5000.f && result->position.y<=5000.f &&
			valid_real(result->position.z) && result->position.z>=-5000.f && result->position.z<=5000.f &&
			valid_real(result->offset.i) && result->offset.i>=-5000.f && result->offset.i<=5000.f &&
			valid_real(result->offset.j) && result->offset.j>=-5000.f && result->offset.j<=5000.f &&
			valid_real(result->offset.k) && result->offset.k>=-5000.f && result->offset.k<=5000.f &&
			valid_real_vector3d(&result->velocity) &&
			valid_real(result->depth) && result->depth>=0.f && result->depth<=5000.f &&
			valid_real(result->field_of_view) && result->field_of_view>=0.001f && result->field_of_view<=_pi / 2.f &&
			valid_real(result->timer) && result->timer>=0.f && result->timer<=3600.f),
		csprintf(
			temporary,
			"Invalid camera command.\nF: (%f, %f, %f) U: (%f, %f, %f)\nP: (%f, %f, %f) O: (%f, %f, %f)\nD: %f V: (%f, %f, %f), FOV: %f, T: %f, FL: %ld",
			result->forward.i,
			result->forward.j,
			result->forward.k,
			result->up.i,
			result->up.j,
			result->up.k,
			result->position.x,
			result->position.y,
			result->position.z,
			result->offset.i,
			result->offset.j,
			result->offset.k,
			result->depth,
			result->velocity.i,
			result->velocity.j,
			result->velocity.k,
			result->field_of_view,
			result->timer,
			result->flags));

	return;
}

/* ---------- private code */
