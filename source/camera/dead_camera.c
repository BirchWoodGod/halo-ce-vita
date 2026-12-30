/*
DEAD_CAMERA.C

symbols in this file:
000740B0 0070:
	_player_has_allies (0000)
00074120 00b0:
	_player_get_next_player_with_a_unit (0000)
000741D0 0120:
	_dead_camera_new (0000)
000742F0 04e0:
	_dead_camera_update (0000)
00256AE8 000c:
	_dead_camera_constants (0000)
00256AF4 0024:
	??_C@_0CE@LCNMEPOD@c?3?2halo?2SOURCE?2camera?2dead_camer@ (0000)
*/

/* ---------- headers */

#include "dead_camera.h"
#include "observer.h"
#include "static_camera.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "game/game_globals.h"
#include "scenario/scenario.h"
#include "spv3_mode.h" /* port: port/common/modes/spv3/game/spv3_mode.c */

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct camera_control
{
	long unknown0;
	real seconds_elapsed;
};

struct dead_camera_command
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

typedef char dead_camera_command_size_assert[
	sizeof(struct dead_camera_command) == 0x68 ? 1 : -1];

struct dead_camera_constants
{
	real dead_timer;
	real multiplayer_switch_timer;
	real singleplayer_switch_timer;
};

/* ---------- prototypes */

static boolean player_has_allies(
	long player_index);
static long player_get_next_player_with_a_unit(
	long player_index,
	long old_player_index,
	boolean match_team);

/* ---------- globals */

static struct dead_camera_constants const dead_camera_constants =
{
	3.f,
	15.f,
	3.f
};

/* port_config.c's (port) */
const char *config_string(const char *name);
unsigned long config_changes(void);

/* ---------- private code */

/* port: how long a multiplayer death camera watches before it moves on to
another player: the original 15 seconds, or for ever with
display.death_camera "body" (only this machine's view) */
static real dead_camera_multiplayer_switch_timer(
	void)
{
	static unsigned long read_at = (unsigned long)-1;
	static boolean stays = FALSE;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		stays = !csstrcmp(config_string("display.death_camera"), "body");
	}
	return stays ? FLT_MAX : dead_camera_constants.multiplayer_switch_timer;
}

#ifdef HALO_HALO2
/* port: a Halo 2 level's death camera on a body falling to its death, as
Halo 2's spectator watches one (Kirk's decompilation, cameras/
camera_director_and_spectator.cpp camera_spectator_on_update @retail
0x23de50, k_spectator_fall_seconds 0.33): after a third of a second of the
fall the camera stays where it is and turns to follow the body down. This
camera followed it, into the fog under Lockout, and the screen was flat
fog until the respawn. A body falling faster than the globals' deadly fall
speed is falling to its death here */
struct game_globals_falling_damage_h2
{
	long falling_unused[2];
	real falling_distance_lower_bound;
	real falling_distance_upper_bound;
	struct tag_reference falling_damage;
	long terminal_velocity_unused[2];
	real maximum_distance;
	struct tag_reference maximum_distance_damage;
	struct tag_reference vehicle_hit_environment_damage_effect;
	struct tag_reference vehicle_killed_unit_damage_effect;
	struct tag_reference vehicle_collision_damage;
	struct tag_reference flaming_death_damage;
	long unused7c[4];
	real runtime_maximum_falling_velocity;
	real runtime_minimum_damage_velocity;
	real runtime_maximum_damage_velocity;
};

#define DEAD_CAMERA_H2_FALL_SECONDS 0.33f

static struct
{
	struct dead_camera const *camera;
	long unit_index;
	real falling_seconds;
	boolean fixed;
	real_point3d eye, last_eye, target;
} dead_camera_h2_falls[MAXIMUM_LOCAL_PLAYERS];

static void dead_camera_h2_fall(
	struct dead_camera const *camera,
	struct object_datum const *unit,
	real seconds_elapsed,
	struct dead_camera_command *result)
{
	struct game_globals *globals = scenario_get_game_globals();
	short k, slot = NONE, free_slot = NONE;
	real_vector3d direction;
	real distance;

	for (k = 0; k < MAXIMUM_LOCAL_PLAYERS && slot == NONE; k++)
	{
		if (dead_camera_h2_falls[k].camera == camera)
			slot = k;
		else if (free_slot == NONE && !dead_camera_h2_falls[k].camera)
			free_slot = k;
	}
	if (slot == NONE)
	{
		slot = free_slot != NONE ? free_slot : 0;
		dead_camera_h2_falls[slot].camera = camera;
		dead_camera_h2_falls[slot].unit_index = NONE;
	}
	/* (a new body watched: its fall begins again) */
	if (dead_camera_h2_falls[slot].unit_index != camera->unit_index)
	{
		dead_camera_h2_falls[slot].unit_index = camera->unit_index;
		dead_camera_h2_falls[slot].falling_seconds = 0.f;
		dead_camera_h2_falls[slot].fixed = FALSE;
		dead_camera_h2_falls[slot].last_eye = result->position;
	}
	if (unit)
		dead_camera_h2_falls[slot].target = result->position;
	if (!dead_camera_h2_falls[slot].fixed)
	{
		if (unit && unit->object.type == _object_type_biped && globals && globals->falling_damage.count > 0 &&
			(dead_camera_h2_falls[slot].falling_seconds > 0.f ||
				unit->object.translational_velocity.k < -TAG_BLOCK_GET_ELEMENT(&globals->falling_damage, 0,
					struct game_globals_falling_damage_h2)->runtime_maximum_falling_velocity))
		{
			dead_camera_h2_falls[slot].falling_seconds += seconds_elapsed;
		}
		if (dead_camera_h2_falls[slot].falling_seconds < DEAD_CAMERA_H2_FALL_SECONDS)
		{
			/* (where this camera looks from: its body less its distance along its forward) */
			dead_camera_h2_falls[slot].last_eye.x = result->position.x - result->forward.i * result->depth;
			dead_camera_h2_falls[slot].last_eye.y = result->position.y - result->forward.j * result->depth;
			dead_camera_h2_falls[slot].last_eye.z = result->position.z - result->forward.k * result->depth;
			return;
		}
		dead_camera_h2_falls[slot].fixed = TRUE;
		dead_camera_h2_falls[slot].eye = dead_camera_h2_falls[slot].last_eye;
	}
	vector_from_points3d(&dead_camera_h2_falls[slot].eye, &dead_camera_h2_falls[slot].target, &direction);
	distance = magnitude3d(&direction);
	if (distance < 0.01f || distance > 4000.f)
		return;
	scale_vector3d(&direction, 1.f / distance, &direction);
	result->position = dead_camera_h2_falls[slot].target;
	result->forward = direction;
	observer_up_from_forward(&result->forward, &result->up);
	result->depth = distance;
	result->distance_timer = 0.f;
	result->distance_flags = 3;
}
#endif

/* ---------- public code */

void dead_camera_new(
	struct dead_camera *camera,
	short local_player_index,
	long unit_index)
{
	struct observer_result const *observer = observer_get_camera(local_player_index);
	real pitch;
	real switch_timer;

	match_assert("c:\\halo\\SOURCE\\camera\\dead_camera.c", 23, camera);
	camera->position = observer->position;
	camera->field_of_view = DEGREES_TO_RADIANS(70.f);
	camera->distance = real_local_random_range(2.f, 6.f);
	camera->facing.yaw = real_local_random_range(0.f, 2.f * _pi);
	pitch = real_local_random_range(0.47123894f, 1.0995574f);
	camera->facing.pitch = -pitch;
	camera->timer = dead_camera_constants.dead_timer;
	if (unit_index != NONE)
	{
		switch_timer = FLT_MAX;
	}
	else
	{
		switch_timer = game_engine_running()
			? dead_camera_multiplayer_switch_timer()
			: dead_camera_constants.singleplayer_switch_timer;
	}
	camera->switch_timer = switch_timer;
	camera->player_index = local_player_get_player_index(local_player_index);
	camera->unit_index = unit_index == NONE
		? player_get(camera->player_index)->dead_unit_index
		: unit_index;
	camera->current_player_index = camera->player_index;

	return;
}

void dead_camera_update(
	struct dead_camera *camera,
	struct camera_control const *controls,
	struct dead_camera_command *result)
{
	struct object_datum *unit;

	unit = camera->unit_index == NONE
		? NULL
		: object_try_and_get(camera->unit_index);
	if (unit)
	{
		result->position = unit->object.bounding_sphere_center;
	}
	else
	{
		result->position = camera->position;
	}
	/* port: SPV3's trap for cheat_all_weapons (cheats.c) throws the dead
	body about 1e12 units out of the world. Halo PC's release build has no
	check here and goes on; in SPV3 mode the camera stays at the last place
	the body was in the world (where the player died) instead of halting.
	Stock maps keep the check. */
	if (spv3_mode_active())
	{
		real_point3d const *p = &result->position;

		if (valid_real(p->x) && p->x >= -5000.f && p->x <= 5000.f &&
			valid_real(p->y) && p->y >= -5000.f && p->y <= 5000.f &&
			valid_real(p->z) && p->z >= -5000.f && p->z <= 5000.f)
		{
			camera->position = *p;
		}
		else
		{
			static long logged_unit_index = NONE;

			if (logged_unit_index != camera->unit_index)
			{
				spv3_mode_log("dead camera: the body left the world; the view stays where the player died");
				logged_unit_index = camera->unit_index;
			}
			result->position = camera->position;
		}
	}

	result->depth = camera->distance;
	vector3d_from_euler_angles2d(&result->forward, &camera->facing);
	observer_up_from_forward(&result->forward, &result->up);
	result->field_of_view = camera->field_of_view;
	result->offset = *global_zero_vector3d;
	result->velocity = *global_zero_vector3d;
	result->flags = FLAG(0);
	result->timer = MAX(0.f, camera->timer);
	result->position_timer = 0.f;
	result->position_flags = 3;

	if (camera->timer == dead_camera_constants.dead_timer)
	{
		result->depth = 0.5f;
		result->distance_timer = 0.f;
		result->distance_flags = 3;
	}

	camera->timer -= controls->seconds_elapsed;
	camera->switch_timer = MAX(
		0.f,
		camera->switch_timer - controls->seconds_elapsed);

	if (0.f == camera->switch_timer && !game_time_get_paused())
	{
		long next_player_index;
		long next_unit_index;
		boolean match_team;

		match_team = player_has_allies(camera->player_index);
		next_player_index = player_get_next_player_with_a_unit(
			camera->player_index,
			camera->current_player_index,
			match_team);
		camera->current_player_index = next_player_index;

		if (next_player_index != NONE)
		{
			next_unit_index = player_get(next_player_index)->unit_index;
		}
		else
		{
			next_unit_index = NONE;
		}
		/* With no living player, keep observing the dead unit/current position. */

		if (next_unit_index != camera->unit_index && next_unit_index != NONE)
		{
			camera->timer = dead_camera_constants.dead_timer;
			camera->unit_index = next_unit_index;
		}

		camera->switch_timer = game_engine_running()
			? dead_camera_multiplayer_switch_timer()
			: dead_camera_constants.singleplayer_switch_timer;
	}

#ifdef HALO_HALO2
	{
		boolean h2_rules_level(void);

		if (h2_rules_level())
			dead_camera_h2_fall(camera, unit, controls->seconds_elapsed, result);
	}
#endif
	match_vassert(
		"c:\\halo\\SOURCE\\camera\\dead_camera.c",
		158,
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

static boolean player_has_allies(
	long player_index)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long team_index;
	boolean found;

	team_index = player_get(player_index)->team_index;
	found = FALSE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (iterator.datum_index != player_index && player->team_index == team_index)
		{
			found = TRUE;
			break;
		}
	}

	return found;
}

static long player_get_next_player_with_a_unit(
	long player_index,
	long old_player_index,
	boolean match_team)
{
	struct data_iterator iterator;
	struct player_datum *player;
	long first_player_index;
	long next_player_index;
	long team_index;

	team_index = match_team ? player_get(player_index)->team_index : NONE;
	first_player_index = NONE;
	data_iterator_new(&iterator, player_data);
	while ((player = (struct player_datum *)data_iterator_next(&iterator)) != NULL)
	{
		if (iterator.datum_index != player_index &&
			player->unit_index != NONE &&
			(!match_team || player->team_index == team_index))
		{
			if (first_player_index == NONE)
			{
				first_player_index = iterator.datum_index;
			}
			else if ((iterator.datum_index & 0xFFFF) >
				(old_player_index & 0xFFFF))
			{
				first_player_index = iterator.datum_index;
				break;
			}
		}
	}

	next_player_index = first_player_index == NONE
		? old_player_index
		: first_player_index;
	return next_player_index;
}
