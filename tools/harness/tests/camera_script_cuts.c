#include "harness.h"

#include <math.h>

/* The cuts a script's camera commands mark for the frames drawn between ticks
(camera_scripting.c's scripted_camera_mark_cut and the script entry points,
observer.c's observer_update_command and observer_command_has_finished): a
scripted camera point with no transition is a cut, one with a transition is
not, nor is one relative to an object while a transition is still running,
nor the player's camera after camera_control false while one is; and a
co-op client's camera, set each tick with
scripted_camera_set_camera_point_relative, never is. */

typedef unsigned short word;
typedef struct { real yaw, pitch, roll; } real_euler_angles3d;
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define _pi 3.14159265f
#define TICKS_PER_SECOND 30
#define MAXIMUM_NUMBER_OF_LOCAL_PLAYERS 4
#define match_assert_valid_observer_command(file, line, command) ((void)(command))
#define error(priority, ...) ((void)0)

#include "config.inc"

struct scenario_cutscene_camera_point
{
	real_point3d position;
	real_euler_angles3d orientation;
	real field_of_view;
};

static struct scenario_cutscene_camera_point camera_points[2] =
{
	{ { 10.0f, 0.0f, 2.0f }, { 0.0f, 0.0f, 0.0f }, 0.0f },
	/* a world unit and a quarter turn from the first: near, still a cut */
	{ { 11.0f, 0.0f, 2.0f }, { 1.5707963f, 0.0f, 0.0f }, 0.0f },
};
struct scenario { int cutscene_camera_points; };
static struct scenario the_scenario;
#define global_scenario_get() (&the_scenario)
#define TAG_BLOCK_GET_ELEMENT(block, index, type) (&camera_points[(index)])
#define spv3_mode_active() 0
#define opensauce_survey_note_correction(what) ((void)(what))

static void vectors3d_from_euler_angles3d(real_vector3d *forward, real_vector3d *up, real_euler_angles3d const *angles)
{
	forward->i = cosf(angles->yaw);
	forward->j = sinf(angles->yaw);
	forward->k = 0.0f;
	up->i = 0.0f;
	up->j = 0.0f;
	up->k = 1.0f;
}

static struct scripted_camera_globals camera_script_globals = { FALSE, FALSE, 0, NONE, { 0, 0 }, 0.0f };

/* one local player, its observer */
struct observer
{
	struct observer_command *pending_command;
	struct observer_command last_command;
};
static struct observer_command pending;
static struct observer the_observer = { &pending };
static struct observer *observer_get(short local_player_index) { return &the_observer; }
static long local_player_get_player_index(short local_player_index) { return local_player_index == 0 ? 0 : NONE; }

static int cuts;
static void render_interpolation_camera_cut(short local_player_index) { cuts++; }

/* the director's command for the player: the scripted camera's as
scripted_camera_update makes it (its time forced; an object's camera point
times its focus apart, not forced), or the player's own camera's (nothing
forced, no time) */
static void director_update(real seconds)
{
	memset(&pending, 0, sizeof(pending));
	pending.flags = FLAG(_observer_command_valid_bit);
	if (camera_script_globals.enabled)
	{
		pending.flags |= FLAG(_observer_command_force_time_bit);
		pending.timer = camera_script_globals.timer;
		if (camera_script_globals.relative_object_index != NONE)
		{
			pending.parameter_flags[_observer_command_parameter_focus_position] = FLAG(_observer_time_valid_bit);
			pending.parameter_timers[_observer_command_parameter_focus_position] = 0.0f;
		}
		camera_script_globals.timer = MAX(0.0f, camera_script_globals.timer - seconds);
	}
}

static void observer_update_command(short local_player_index);
boolean observer_command_has_finished(short local_player_index);

static void observer_update(real seconds)
{
	short index;

	observer_update_command(0);
	for (index = 0; index < NUMBER_OF_OBSERVER_COMMAND_PARAMETERS; index++)
		the_observer.last_command.parameter_timers[index] = MAX(0.0f, the_observer.last_command.parameter_timers[index] - seconds);
}

static void scripted_camera_enable(boolean enabled);
static void director_script_camera(boolean scripted) { scripted_camera_enable(scripted); }
static void scripted_camera_set_animation(long animation_graph_index, char const *animation_name) {}
static void scripted_camera_set_first_person(long unit_index) {}

static void tick(void)
{
	director_update(1.0f / 30.0f);
	observer_update(1.0f / 30.0f);
}

static void ticks(int count)
{
	while (count-- > 0)
		tick();
}

#include "under_test.inc"

/* a co-op client's camera, put where the host's is each tick */
static void coop_client_camera(real x)
{
	real_point3d position = { x, 0.0f, 2.0f };
	real_vector3d forward = { 1.0f, 0.0f, 0.0f }, up = { 0.0f, 0.0f, 1.0f };

	scripted_camera_set_camera_point_relative(&position, &forward, &up, 1.2f, 0, NONE);
}

int main(int argc, char **argv)
{
	const char *case_name = argv[1];

	camera_script_globals.relative_object_index = NONE;
	scripted_camera_control_from_script(TRUE);
	ticks(10);
	cuts = 0;

	/* a co-op client's camera follows the host's: never a cut */
	CASE("coop-client")
	{
		int index;

		for (index = 0; index < 60; index++)
		{
			coop_client_camera(10.0f + (real)index * 0.1f);
			tick();
		}
		CHECK(cuts == 0, "a co-op client's camera set %d cuts", cuts);
		return 0;
	}
	/* camera_set with no transition, a world unit and a quarter turn away: a cut */
	CASE("script-cut")
	{
		scripted_camera_set_absolute_from_script(0, 0);
		ticks(5);
		cuts = 0;
		scripted_camera_set_absolute_from_script(1, 0);
		CHECK(cuts == 1, "camera_set with no transition marked %d cuts", cuts);
		return 0;
	}
	/* camera_set with a transition: no cut, and a camera_set with none
	while it runs is (its time forced) */
	CASE("script-transition")
	{
		scripted_camera_set_absolute_from_script(0, 0);
		ticks(5);
		cuts = 0;
		scripted_camera_set_absolute_from_script(1, 90);
		CHECK(cuts == 0, "camera_set over 90 ticks marked %d cuts", cuts);
		ticks(10);
		scripted_camera_set_absolute_from_script(0, 0);
		CHECK(cuts == 1, "camera_set with no transition during one marked %d cuts", cuts);
		return 0;
	}
	/* camera_set_relative with no transition while one runs: its focus
	finishes the running transition, no cut; once settled, a cut */
	CASE("relative-during-transition")
	{
		scripted_camera_set_absolute_from_script(1, 60);
		ticks(10);
		cuts = 0;
		scripted_camera_set_from_script(0, 0, 7);
		CHECK(cuts == 0, "camera_set_relative during a transition marked %d cuts", cuts);
		ticks(90);
		scripted_camera_set_from_script(1, 0, 7);
		CHECK(cuts == 1, "camera_set_relative once settled marked %d cuts", cuts);
		return 0;
	}
	/* camera_control false while a transition runs: the player's camera
	finishes it, no cut; camera_control false once settled, and true, are cuts */
	CASE("control")
	{
		scripted_camera_set_absolute_from_script(1, 60);
		ticks(10);
		cuts = 0;
		scripted_camera_control_from_script(FALSE);
		CHECK(cuts == 0, "camera_control false during a transition marked %d cuts", cuts);
		ticks(90);
		scripted_camera_set_absolute_from_script(0, 0);
		CHECK(cuts == 0, "camera_set with the scripted camera off marked %d cuts", cuts);
		scripted_camera_control_from_script(TRUE);
		CHECK(cuts == 1, "camera_control true marked %d cuts", cuts);
		ticks(5);
		scripted_camera_control_from_script(TRUE);
		CHECK(cuts == 1, "camera_control true again marked a cut");
		scripted_camera_control_from_script(FALSE);
		CHECK(cuts == 2, "camera_control false once settled marked %d cuts", cuts - 1);
		return 0;
	}

	fprintf(stderr, "no case %s\n", case_name);
	return 2;
}
