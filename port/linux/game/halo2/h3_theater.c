/*
H3_THEATER.C

Halo 3's Theater while one of its films plays (h3_theater.h; the film, its
playback and its seeking are h3_film.c's). The rules are Halo 3's own:

- A plays or pauses. RT plays at a speed by how far it is pressed,
  (most + 1)^amount - 1 - a light press slow motion, a full one the most -,
  and letting go of it pauses. The speed is 0 to 3; the most is the globals
  tag's camera block's saved film playback speed.
- The d-pad's left and right skip back and forward between Halo 3's marks,
  every 300 ticks (10 s): back to the last mark (the one before it when the
  film is on a mark, or within half a second of the last skip), forward to
  the next. (Halo 3 kept a game state at each mark it passed; this engine
  replays the film's ticks to the mark: h3_film_theater_seek.)
- X (or START) opens the control pad, its six places Halo 3's: take a
  screenshot; record a clip (it starts where the film is) or, while one is
  recorded, stop recording (the clip is saved); skip back; play or pause,
  or at the film's end restart the film; skip forward; exit (asked first).
- B steps the HUD: the HUD and the film bar, the HUD alone, nothing (in the
  free camera: the film bar or nothing).
- Cameras (switched as Halo 3's observer does): the watched player's own
  view (first person), following him, orbiting him, and the free camera.
  LB and RB the previous and next player (not in the free camera); the right
  stick's click first person <-> following; the left stick's click following
  <-> orbiting, and moving a stick while following orbits; Y following <->
  the free camera. A dead player's camera orbits his body.
- The free camera flies with the left stick (or the keys that move), looks
  with the right (or the mouse), up and down with RB and LB (E and Q),
  faster with LT (Shift); its left stick's click held keeps it level, its
  right stick's click zooms. Its speeds, the orbiting camera's distances,
  height and pitch and the playback's most are the globals tag's camera
  block, read from the player's map;
  where the map has none they are stand-ins, said in the log.

The camera only changes the view: the game's own director runs as when the
film was recorded (a local player's first-person view moves where his shots
start, first_person_weapon_get_marker_by_name), so the film stays in step.

Keyboard: Space plays or pauses, Up held fast forward, Down held slow motion,
Left and Right skip, Tab or Escape the control pad, H the HUD, F the free
camera, Q and E the players (in the free camera: down and up), 1 first
person / following, 2 following / orbiting.

HALO_TEST_H3_THEATER="<seconds>:<step>,...": scripted steps, each at that
many seconds after the film's first tick, or "end" at its end (tests): a, b, x, y, lb, rb, ls,
rs, left, right, up, down (presses), rt<amount>/<seconds> (RT held), fly<seconds>
(the free camera flown ahead and turned), seek<tick>, pad:<row> (a control
pad row chosen: play, pause, replay, skip_back, skip_forward,
start_recording, set_start - a clip's start moved to where the film is -,
set_end, take_screenshot, exit), shot (the window's picture, tests), log
(the Theater's state logged).
*/

#include "cseries.h"
#include "game/game.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "game/player_control.h"
#include "input/input.h"
#include "interface/interface.h"
#include "math/real_math.h"
#include "memory/data.h"
#include "objects/objects.h"
#include "render/render.h"
#include "units/units.h"
#include "camera/observer.h"
#include "camera/director.h"
#include "camera/first_person_camera.h"
#include "camera/following_camera.h"
#include "physics/collision_usage.h"
#include "physics/collisions.h"
#include "rasterizer/rasterizer.h"
#include "scenario/scenario.h"

#include "h3_cache.h"
#include "h3_film.h"
#include "h3_hud_parts.h"
#include "h3_theater.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

void platform_log(char const *format, ...);
unsigned long system_milliseconds(void);
boolean halo3_mode_active(void);
boolean halo3odst_mode_active(void);
int h3_hud_draw(short local_player_index, long unit_index);
boolean h3_hud_canvas_begin(void);
void h3_hud_waypoints_players(short local_player_index);
void h3_hud_messages_draw(short local_player_index);
#ifdef HALO_CAPTURE
void capture_request_screenshot(void);
#endif
void halo_test_screenshot(void);

enum
{
	_h3t_camera_first_person,
	_h3t_camera_following,
	_h3t_camera_orbiting,
	_h3t_camera_flying,
	NUMBER_OF_H3T_CAMERAS
};

/* the Theater's buttons */
enum
{
	_h3t_a,
	_h3t_b,
	_h3t_x,
	_h3t_y,
	_h3t_lb,
	_h3t_rb,
	_h3t_ls,
	_h3t_rs,
	_h3t_left,
	_h3t_right,
	_h3t_up,
	_h3t_down,
	_h3t_start,
	NUMBER_OF_H3T_BUTTONS
};

/* the control pad's rows: Halo 3's (saved_film_control_buttons' items: play_film, pause_film, replay_film, skip_back,
skip_forward, record_clip, stop_recording - set_end here -, take_screenshot, eject; set_start is the tests' alone) */
enum
{
	_h3t_row_play,
	_h3t_row_pause,
	_h3t_row_replay,
	_h3t_row_skip_back,
	_h3t_row_skip_forward,
	_h3t_row_start_recording,
	_h3t_row_set_start,
	_h3t_row_set_end,
	_h3t_row_take_screenshot,
	_h3t_row_exit,
	NUMBER_OF_H3T_ROWS
};

static char const *const h3t_row_ids[NUMBER_OF_H3T_ROWS] =
{
	"play", "pause", "replay", "skip_back", "skip_forward", "start_recording", "set_start", "set_end",
	"take_screenshot", "exit",
};
static char const *const h3t_row_words[NUMBER_OF_H3T_ROWS] =
{
	"Play", "Pause", "Restart Film", "Skip Back", "Skip Forward", "Record Clip", "Set Clip Start", "Stop Recording",
	"Take Screenshot", "End Film",
};

enum
{
	/* Halo 3's marks: every 300 updates */
	H3T_MARK_TICKS = 300,
	H3T_STICK = 8000,
	/* (the control pad opens on play or pause: h3t_pad_rows' fourth) */
	H3T_PAD_FIRST_FOCUS = 3,
	H3T_TEST_STEPS = 64,
};

/* the globals tag's camera block (0x90 bytes, after the block's 0x10 default
camera track) - the fields the Theater uses */
struct h3t_camera_globals
{
	float yaw_scale, pitch_scale, forward_scale, side_scale, up_scale;
	float boost_scale, boost_time;
	float flying_camera_field_of_view, flying_camera_look_scale, collision_radius;
	float orbiting_camera_minimum_distance, orbiting_camera_maximum_distance, orbiting_camera_transition_time;
	float orbiting_camera_height, orbiting_camera_maximum_pitch, orbiting_camera_minimum_pitch;
	float saved_film_maximum_playback_speed, following_camera_transition_time;
};

static struct
{
	boolean on;
	unsigned long began;
	/* the player watched (a player's datum index, NONE none), and the camera */
	long watched;
	short camera;
	/* the camera a watched player's view goes back to */
	short player_camera;
	/* 0 the HUD and the film bar, 1 the HUD, 2 nothing */
	short hud;
	/* RT held: the speed its own */
	boolean adjusting;
	/* the camera's transition this frame (seconds; 0 a cut) */
	real transition;
	/* the orbiting camera */
	real_euler_angles2d orbit_angles;
	real orbit_distance;
	unsigned long camera_logged;
	/* the free camera */
	real_point3d fly_position;
	real_euler_angles2d fly_angles;
	real fly_boost_time;
	boolean fly_zoomed;
	/* the view last drawn */
	real_point3d view_position;
	real_vector3d view_forward;
	boolean view_valid;
	/* the buttons down last frame */
	boolean held[NUMBER_OF_H3T_BUTTONS];
	unsigned long last_skip;
	/* the control pad */
	boolean pad_open;
	short pad_rows[NUMBER_OF_H3T_ROWS];
	short pad_count, pad_focus;
	boolean pad_asking_exit;
	short pad_answer;
	/* a clip: 0 none, 2 being recorded - its end to be set; its start, and its end once set (saved when the playback
	has stopped there; NONE none) */
	short clip_state;
	long clip_start;
	long clip_pending_end;
	/* the watched player dead: the camera orbits his body until he lives again */
	boolean dead_orbit;
	/* the film's end seen (the control pad opened there) */
	boolean end_seen;
	/* a line said over the bar for a while (clip saved, screenshot taken) */
	char note[96];
	unsigned long note_until;
	/* frames the Theater's own drawing is left out of (a screenshot's) */
	short hidden_frames;
	/* the camera block */
	struct h3t_camera_globals globals;
	unsigned long globals_generation;
	boolean globals_read;
	/* the tests' steps */
	struct { float at; char what[24]; boolean done; } steps[H3T_TEST_STEPS];
	short step_count;
	boolean steps_read;
	/* a scripted press this frame, RT held until, its amount; the free camera flown until */
	boolean pressed[NUMBER_OF_H3T_BUTTONS];
	unsigned long rt_until;
	float rt_amount;
	unsigned long fly_until;
} h3t;

/* ---------- the camera block */

extern unsigned long halo_map_generation;

static float h3t_positive(float value, float fallback)
{
	return value > 0.0f && value < 1000.0f ? value : fallback;
}

/* (MCC's matg, as h3_cache gives every map: the camera block at 0x3F8, three blocks before the difficulty's at
0x410; the Xbox 360's own layout has it at 0xF8) */
static void h3t_globals_read(void)
{
	struct h3_cache *cache;
	long tag;
	struct h3_cache_tag t;
	static unsigned long const offsets[] = { 0x3F8, 0xF8 };
	float options[0x90 / 4];
	boolean found = FALSE;
	short which;

	if (h3t.globals_read && h3t.globals_generation == halo_map_generation)
		return;
	h3t.globals_read = TRUE;
	h3t.globals_generation = halo_map_generation;
	csmemset(options, 0, sizeof(options));
	cache = h3_hud_parts_cache();
	tag = cache ? h3_cache_find_tag(cache, 'matg', NULL) : NONE;
	for (which = 0; !found && tag != NONE && which < (short)NUMBEROF(offsets); which++)
	{
		long count = 0;
		unsigned long elements = 0;

		if (!h3_cache_tag_get(cache, tag, &t) || !t.address ||
			!h3_cache_block(cache, t.address + offsets[which], 0xA0, &count, &elements) || count < 1 ||
			!h3_cache_read(cache, elements + 0x10, sizeof(options), options))
		{
			continue;
		}
		/* (taken when its distances and speed are a camera's: the orbit's least under its most, a speed of play) */
		if (options[0x64 / 4] > 0.0f && options[0x68 / 4] > options[0x64 / 4] && options[0x68 / 4] < 100.0f &&
			options[0x7C / 4] > 0.0f && options[0x7C / 4] <= 10.0f)
		{
			found = TRUE;
			platform_log("h3 theater: the globals' camera block (matg %#lx): orbit %.2f..%.2f height %.2f pitch %.2f..%.2f, "
				"fly forward %.2f side %.2f up %.2f boost %.2f in %.2f s, fov %.1f, most speed %.2f",
				offsets[which], options[0x64 / 4], options[0x68 / 4], options[0x70 / 4], options[0x78 / 4], options[0x74 / 4],
				options[0x0C / 4], options[0x10 / 4], options[0x14 / 4], options[0x3C / 4], options[0x40 / 4],
				options[0x48 / 4], options[0x7C / 4]);
		}
	}
	if (!found)
	{
		csmemset(options, 0, sizeof(options));
		platform_log("h3 theater: the globals' camera block not found: stand-ins (unmeasured) for the cameras' speeds");
	}
	/* (stand-ins where the block has none: unmeasured, chosen to fly as this engine's own debug camera does) */
	h3t.globals.yaw_scale = h3t_positive(options[0x04 / 4], 1.0f);
	h3t.globals.pitch_scale = h3t_positive(options[0x08 / 4], 1.0f);
	h3t.globals.forward_scale = h3t_positive(options[0x0C / 4], 6.0f);
	h3t.globals.side_scale = h3t_positive(options[0x10 / 4], 6.0f);
	h3t.globals.up_scale = h3t_positive(options[0x14 / 4], 4.0f);
	h3t.globals.boost_scale = h3t_positive(options[0x3C / 4], 3.0f);
	h3t.globals.boost_time = h3t_positive(options[0x40 / 4], 1.0f);
	h3t.globals.flying_camera_field_of_view = h3t_positive(options[0x48 / 4], 25.0f);
	h3t.globals.flying_camera_look_scale = h3t_positive(options[0x4C / 4], 0.5f);
	h3t.globals.collision_radius = h3t_positive(options[0x50 / 4], 0.3f);
	h3t.globals.orbiting_camera_minimum_distance = h3t_positive(options[0x64 / 4], 1.0f);
	h3t.globals.orbiting_camera_maximum_distance = h3t_positive(options[0x68 / 4], 8.0f);
	h3t.globals.orbiting_camera_transition_time = h3t_positive(options[0x6C / 4], 0.5f);
	h3t.globals.orbiting_camera_height = options[0x70 / 4] > -10.0f && options[0x70 / 4] < 10.0f ? options[0x70 / 4] : 0.5f;
	h3t.globals.orbiting_camera_maximum_pitch = options[0x74 / 4] > -1.6f && options[0x74 / 4] < 1.6f ? options[0x74 / 4] : 1.4f;
	h3t.globals.orbiting_camera_minimum_pitch = options[0x78 / 4] > -1.6f && options[0x78 / 4] < 1.6f ? options[0x78 / 4] : -1.4f;
	h3t.globals.saved_film_maximum_playback_speed = h3t_positive(options[0x7C / 4], 3.0f);
	h3t.globals.following_camera_transition_time = h3t_positive(options[0x88 / 4], 0.5f);
}

/* ---------- players */

static boolean h3t_title(void)
{
	return halo3_mode_active() || halo3odst_mode_active();
}

/* the unit a player is seen by: living, or his body */
static long h3t_player_unit(long player_index, boolean *dead)
{
	struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;

	if (dead)
		*dead = FALSE;
	if (!player)
		return NONE;
	if (player->unit_index != NONE && object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit))
		return player->unit_index;
	if (player->dead_unit_index != NONE && object_try_and_get_and_verify_type(player->dead_unit_index, _object_mask_unit))
	{
		if (dead)
			*dead = TRUE;
		return player->dead_unit_index;
	}
	return NONE;
}

/* the next (step 1) or previous (-1) player with a living unit after the one watched, in slot order (as
Halo 3's director steps) */
static long h3t_next_player(long from, short step)
{
	long slots = player_data ? player_data->maximum_count : 0;
	long start = from != NONE ? DATUM_INDEX_TO_ABSOLUTE_INDEX(from) : (step > 0 ? -1 : 0);
	long index;

	for (index = 1; index <= slots; index++)
	{
		long slot = ((start + step * index) % slots + slots) % slots;
		struct player_datum *player = (struct player_datum *)((byte *)xbox_pointer(player_data->data) + player_data->size * slot);

		if (((struct datum_header *)player)->identifier != 0 && player->unit_index != NONE && object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit))
			return ((long)(word)((struct datum_header *)player)->identifier << 16) | slot;
	}
	return NONE;
}

static void h3t_note(char const *text)
{
	snprintf(h3t.note, sizeof(h3t.note), "%s", text);
	h3t.note_until = system_milliseconds() + 3000;
	platform_log("h3 theater: %s", text);
}

/* ---------- cameras */

static void h3t_camera_set(short camera, real transition)
{
	if (camera == h3t.camera)
		return;
	h3t.camera = camera;
	h3t.transition = transition;
	platform_log("h3 theater: camera %s", camera == _h3t_camera_first_person ? "first person" : camera == _h3t_camera_following ?
		"following" : camera == _h3t_camera_orbiting ? "orbiting" : "free");
}

static void h3t_orbit_begin(long unit_index)
{
	real_vector3d forward = h3t.view_forward;
	struct unit_datum *unit = unit_index != NONE ? (struct unit_datum *)object_try_and_get_and_verify_type(unit_index, _object_mask_unit) : NULL;

	if (unit)
		forward = unit->unit.aiming_vector;
	if (!h3t.view_valid && !unit)
		set_real_vector3d(&forward, 1.0f, 0.0f, 0.0f);
	euler_angles2d_from_vector3d(&h3t.orbit_angles, &forward);
	h3t.orbit_distance = h3t.globals.orbiting_camera_maximum_distance;
}

static void h3t_fly_begin(void)
{
	h3t.fly_position = h3t.view_position;
	euler_angles2d_from_vector3d(&h3t.fly_angles, &h3t.view_forward);
	h3t.fly_boost_time = 0.0f;
	h3t.fly_zoomed = FALSE;
}

static void h3t_watch(long player_index)
{
	if (player_index == h3t.watched)
		return;
	h3t.watched = player_index;
	h3t.transition = 0.0f;
	{
		struct player_datum *player = player_index != NONE ? player_try_and_get(player_index) : NULL;
		char name[17];
		long index;

		for (index = 0; index < 16 && player && player->name[index]; index++)
			name[index] = (char)(player->name[index] < 128 ? player->name[index] : '?');
		name[player ? index : 0] = 0;
		platform_log("h3 theater: watching player %ld (%s)", player_index, name);
	}
}

/* the left stick's or the keys' movement and the right stick's or the mouse's look, as player control read them for
this frame (its sensitivity and inversion), and the triggers and bumpers */
struct h3t_input
{
	real_vector2d throttle;
	real_euler_angles2d look;
	float left_trigger, right_trigger;
	boolean lb, rb, ls, boost_key;
	boolean any_stick;
};

static void h3t_input_read(struct h3t_input *input)
{
	struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;

	csmemset(input, 0, sizeof(*input));
	player_control_get_debug_camera_input(0, &input->throttle, &input->look);
	if (pad)
	{
		input->left_trigger = (float)pad->analog_buttons[_gamepad_analog_button_left_trigger] / 255.0f;
		input->right_trigger = (float)pad->analog_buttons[_gamepad_analog_button_right_trigger] / 255.0f;
		input->lb = pad->buttons[_gamepad_analog_button_white] != 0;
		input->rb = pad->buttons[_gamepad_analog_button_black] != 0;
		input->ls = pad->buttons[_gamepad_binary_button_left_thumb] != 0;
	}
	if (input_key_is_down(_key_q))
		input->lb = TRUE;
	if (input_key_is_down(_key_e))
		input->rb = TRUE;
	input->boost_key = input_key_is_down(_key_left_shift) || input_key_is_down(_key_right_shift);
	/* (a test's free camera: ahead, turning) */
	if (h3t.fly_until && system_milliseconds() < h3t.fly_until)
	{
		input->throttle.i = 1.0f;
		input->look.yaw = 0.01f;
	}
	input->any_stick = input->throttle.i != 0.0f || input->throttle.j != 0.0f || input->look.yaw != 0.0f ||
		input->look.pitch != 0.0f;
}

static void h3t_command_common(struct observer_command *command)
{
	command->flags = FLAG(_observer_command_valid_bit);
	command->timer = h3t.transition;
	csmemset(command->parameter_flags, 0, sizeof(command->parameter_flags));
	csmemset(command->parameter_timers, 0, sizeof(command->parameter_timers));
}

/* HALO_H3_THEATER_CAMERA_LOG=1: the orbiting camera logged once a second */
static boolean h3t_camera_log(void)
{
	static int answer = -1;

	if (answer < 0)
		answer = getenv("HALO_H3_THEATER_CAMERA_LOG") && atoi(getenv("HALO_H3_THEATER_CAMERA_LOG")) ? 1 : 0;
	return answer == 1;
}

/* ---------- the orbiting camera's collision: Halo 3's observer's (observer.cpp's observer_update_collision, for
the orbiting camera's command - orbiting_camera.cpp's c_orbiting_camera::update) */

/* what the camera stops at: the structure and water, and vehicles, scenery and machines (Halo 3's observer's
object types, observer_get_collision_flags: its crates and giants are no types of this engine's; bipeds are not
among them) - the focus's own root object left out */
static unsigned long h3t_camera_collision_flags(boolean underwater)
{
	unsigned long flags = FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_structure_bit) |
		FLAG(_collision_test_media_bit) | FLAG(_collision_test_objects_bit) | FLAG(_collision_test_objects_vehicles_bit) |
		FLAG(_collision_test_objects_scenery_bit) | FLAG(_collision_test_objects_machines_bit);

	if (underwater)
		SET_FLAG(flags, _collision_test_media_bit, FALSE);
	return flags;
}

/* the first hit on the line from one point to the other (t 0 to 1): FALSE none */
static boolean h3t_camera_hit(real_point3d const *from, real_point3d const *to, long ignore_object_index, boolean underwater,
	struct collision_result *collision)
{
	real_vector3d vector;
	boolean hit;

	if (global_current_collision_user_depth >= MAXIMUM_COLLISION_USER_STACK_DEPTH)
		return FALSE;
	global_current_collision_users[global_current_collision_user_depth++] = _collision_user_observer;
	vector_from_points3d(from, to, &vector);
	hit = collision_test_vector(h3t_camera_collision_flags(underwater), from, &vector, ignore_object_index, collision);
	global_current_collision_user_depth--;
	return hit;
}

static boolean h3t_camera_hit_t(real_point3d const *from, real_point3d const *to, long ignore_object_index, boolean underwater,
	real *t)
{
	struct collision_result collision;

	if (!h3t_camera_hit(from, to, ignore_object_index, underwater, &collision))
		return FALSE;
	*t = collision.t;
	return TRUE;
}

/* the camera back along forward from the focus by distance, moved by offset times amount */
static void h3t_camera_point(real_point3d const *focus, real_vector3d const *forward, real distance, real_vector3d const *offset,
	real amount, real_point3d *point)
{
	point->x = focus->x - forward->i * distance + (offset ? offset->i * amount : 0.0f);
	point->y = focus->y - forward->j * distance + (offset ? offset->j * amount : 0.0f);
	point->z = focus->z - forward->k * distance + (offset ? offset->k * amount : 0.0f);
}

/* the command's focus and distance kept out of what the camera stops at, as Halo 3's observer keeps an orbiting
camera's, root the focus's root object (left out of the tests) and center the middle of its body (Halo 3's
parent position, its centre of mass: here its bounding sphere's centre):
- a focus inside something is moved to where the line from the centre meets it, 0.05 short of it
  (observer_fix_focus_position_to_safe_position);
- the distance is cut to the first hit on the line back from the focus to the camera, or on one of four lines
  beside it, the distance x 0.174 up, down, left and right of its end, the nearest's edge found in ten halvings
  (observer_handle_camera_collision);
- a camera whose near clipping corners (the sphere through them: the near distance x the root of 1 + the two half
  tangents squared, observer_compute_collision_radius) would reach the structure is moved, the focus with it, back
  along the line from the centre to it to where that line meets the structure (observer_fix_point_for_collision:
  the line's hit, the near sphere's size short of it, stands in for its test against the sphere's surfaces) */
static void h3t_orbit_collision(long root, struct observer_command *command)
{
	struct object_datum *object = object_get(root);
	real_point3d center = object->object.bounding_sphere_center;
	real_point3d *focus = &command->focus_position;
	real_vector3d const *forward = &command->forward;
	real distance = command->focus_distance;
	struct location location;
	boolean underwater;
	struct collision_result collision;
	real first_t = 1.0f, best_t, t;
	real_vector3d offsets[2];
	real_vector3d const *best_offset = NULL;
	real best_sign = 0.0f;
	short k;

	scenario_location_from_point(&location, focus);
	underwater = scenario_location_underwater(&location, focus, NULL);
	if (collision_test_point(h3t_camera_collision_flags(TRUE), focus, root) &&
		h3t_camera_hit(&center, focus, root, underwater, &collision))
	{
		real_vector3d back;

		vector_from_points3d(focus, &center, &back);
		*focus = collision.point;
		if (magnitude_squared3d(&back) > 0.05f * 0.05f && normalize3d(&back) != 0.0f)
			point_from_line3d(focus, &back, 0.05f, focus);
	}
	if (distance <= 0.0f)
		return;
	{
		real_point3d end;

		h3t_camera_point(focus, forward, distance, NULL, 0.0f, &end);
		h3t_camera_hit_t(focus, &end, root, underwater, &first_t);
		best_t = first_t;
		offsets[0] = command->up;
		cross_product3d(&command->up, forward, &offsets[1]);
		scale_vector3d(&offsets[0], distance * 0.174f, &offsets[0]);
		scale_vector3d(&offsets[1], distance * 0.174f, &offsets[1]);
		for (k = 0; k < 4; k++)
		{
			real sign = (k & 2) ? 1.0f : -1.0f;

			h3t_camera_point(focus, forward, distance, &offsets[k & 1], sign, &end);
			if (h3t_camera_hit_t(focus, &end, root, underwater, &t) && t < best_t)
			{
				best_t = t;
				best_offset = &offsets[k & 1];
				best_sign = sign;
			}
		}
		if (best_offset)
		{
			real lower = 0.0f, upper = best_sign, last_miss_t = first_t, last_hit_t = best_t, edge;

			for (k = 0; k < 10; k++)
			{
				real middle = 0.5f * (lower + upper);
				boolean hit;

				h3t_camera_point(focus, forward, distance, best_offset, middle, &end);
				hit = h3t_camera_hit_t(focus, &end, root, underwater, &t);
				if (hit && fabsf(t - last_hit_t) < 0.1f)
				{
					upper = middle;
					last_hit_t = t;
				}
				else
				{
					lower = middle;
					last_miss_t = hit ? t : 1.0f;
				}
			}
			edge = fabsf(last_miss_t < last_hit_t ? lower : upper);
			distance *= edge * first_t + (1.0f - edge) * best_t;
		}
		else
			distance *= first_t;
	}
	{
		real half_across = tanf(0.5f * command->field_of_view);
		/* (this engine's view is 16:9 when the window is: its height's half tangent at most the width's x 9/16) */
		real half_up = half_across * 9.0f / 16.0f;
		real radius = rasterizer_globals.near_clip_distance * sqrtf(1.0f + half_across * half_across + half_up * half_up);
		real_point3d camera, moved;
		real_vector3d along;
		real length;

		h3t_camera_point(focus, forward, distance, NULL, 0.0f, &camera);
		vector_from_points3d(&center, &camera, &along);
		length = normalize3d(&along);
		if (radius > 0.0f && length > 0.0f)
		{
			real_point3d beyond;

			point_from_line3d(&camera, &along, radius, &beyond);
			if (h3t_camera_hit(&center, &beyond, root, underwater, &collision) &&
				collision.t * (length + radius) < length + radius)
			{
				point_from_line3d(&center, &along, MAX(collision.t * (length + radius) - radius, 0.0f), &moved);
				focus->x += moved.x - camera.x;
				focus->y += moved.y - camera.y;
				focus->z += moved.z - camera.z;
			}
		}
	}
	command->focus_distance = distance;
}

/* the orbiting camera: around the unit's root at the block's height, at a distance between the
block's least and most (a vehicle's scaled by its size), pitch between the block's two */
static void h3t_orbit(long unit_index, struct h3t_input const *input, real seconds, struct observer_command *command)
{
	struct object_datum *object = object_get(unit_index);
	long root = unit_index;
	real height_scale = 1.0f, low, high, minimum, maximum;
	real scale = (real)pow((double)h3t.globals.boost_scale, (double)(input->boost_key ? 1.0f : input->left_trigger));

	while (object_get(root)->object.parent_object_index != NONE)
		root = object_get(root)->object.parent_object_index;
	h3t.orbit_angles.yaw += input->look.yaw * h3t.globals.yaw_scale;
	h3t.orbit_angles.pitch += input->look.pitch * h3t.globals.pitch_scale;
	if (h3t.orbit_distance > 0.0f)
	{
		real adjust = input->throttle.j / h3t.orbit_distance * h3t.globals.side_scale * scale * seconds;

		h3t.orbit_angles.yaw -= PIN(adjust, -1.5707964f, 1.5707964f);
	}
	h3t.orbit_distance -= input->throttle.i * h3t.globals.forward_scale * scale * seconds;
	if (input->rb)
		h3t.orbit_angles.pitch -= h3t.globals.up_scale / MAX(h3t.orbit_distance, 0.1f) * scale * seconds;
	else if (input->lb)
		h3t.orbit_angles.pitch += h3t.globals.up_scale / MAX(h3t.orbit_distance, 0.1f) * scale * seconds;
	low = -h3t.globals.orbiting_camera_minimum_pitch;
	high = -h3t.globals.orbiting_camera_maximum_pitch;
	h3t.orbit_angles.pitch = PIN(h3t.orbit_angles.pitch, MIN(low, high), MAX(low, high));
	if (object_get(root)->object.type == _object_type_vehicle)
		height_scale = MAX(object_get(root)->object.bounding_sphere_radius * 1.5f, 1.0f);
	minimum = MAX(h3t.globals.orbiting_camera_minimum_distance * height_scale, object_get(root)->object.bounding_sphere_radius * 1.1f);
	maximum = MAX(h3t.globals.orbiting_camera_maximum_distance * height_scale, minimum);
	h3t.orbit_distance = PIN(h3t.orbit_distance, minimum, maximum);
	while (h3t.orbit_angles.yaw < 0.0f)
		h3t.orbit_angles.yaw += 6.2831855f;
	while (h3t.orbit_angles.yaw > 6.2831855f)
		h3t.orbit_angles.yaw -= 6.2831855f;
	h3t_command_common(command);
	/* (Halo 3's: the unit's own first node - its pelvis, on foot or in a seat -, at the block's height) */
	command->focus_position = object_get(unit_index)->object.node_matrices.size >= (short)sizeof(real_matrix4x3) ?
		object_get_node_matrix(unit_index, 0)->position : object_get(unit_index)->object.position;
	command->focus_position.z += h3t.globals.orbiting_camera_height;
	object_get_velocities(unit_index, &command->focus_velocity, NULL);
	set_real_vector3d(&command->focus_offset, 0.0f, 0.0f, 0.0f);
	command->focus_distance = h3t.orbit_distance;
	command->field_of_view = DEGREES_TO_RADIANS(70.0f);
	vector3d_from_euler_angles2d(&command->forward, &h3t.orbit_angles);
	observer_up_from_forward(&command->forward, &command->up);
	{
		real_point3d wanted = command->focus_position;

		h3t_orbit_collision(root, command);
		if (h3t_camera_log() && system_milliseconds() - h3t.camera_logged >= 1000)
		{
			struct object_datum *unit = object_get(unit_index);

			h3t.camera_logged = system_milliseconds();
			platform_log("h3 theater: orbit of %08lx (at %.2f %.2f %.2f, sphere r %.2f at z %.2f): focus %.2f %.2f %.2f -> "
				"%.2f %.2f %.2f, distance %.2f -> %.2f, pitch %.2f", (unsigned long)unit_index, unit->object.position.x,
				unit->object.position.y, unit->object.position.z, unit->object.bounding_sphere_radius,
				unit->object.bounding_sphere_center.z, wanted.x, wanted.y, wanted.z, command->focus_position.x,
				command->focus_position.y, command->focus_position.z, h3t.orbit_distance, command->focus_distance,
				h3t.orbit_angles.pitch);
		}
	}
}

/* the free camera */
static void h3t_fly(struct h3t_input const *input, real seconds, struct observer_command *command)
{
	real scale = 1.0f, look = h3t.fly_zoomed ? h3t.globals.flying_camera_look_scale : 1.0f;
	real_vector3d forward, left, up;
	float boost_amount = input->boost_key ? 1.0f : input->left_trigger;

	h3t.fly_angles.yaw += input->look.yaw * look * h3t.globals.yaw_scale;
	h3t.fly_angles.pitch = PIN(h3t.fly_angles.pitch + input->look.pitch * look * h3t.globals.pitch_scale, -1.4922565f, 1.4922565f);
	if (boost_amount > 0.0f)
	{
		real boost = 1.0f + (h3t.globals.boost_scale - 1.0f) * boost_amount;

		/* (the boost reached over the block's boost time: linear, the block's transition function not read) */
		if (h3t.globals.boost_time > 0.0f && boost > 1.0f)
			boost = 1.0f + (boost - 1.0f) * PIN(h3t.fly_boost_time / h3t.globals.boost_time, 0.0f, 1.0f);
		scale *= MAX(boost, 1.0f);
		h3t.fly_boost_time += seconds;
	}
	else
		h3t.fly_boost_time = 0.0f;
	vector3d_from_euler_angles2d(&forward, &h3t.fly_angles);
	cross_product3d(global_up3d, &forward, &left);
	normalize3d(&left);
	/* (the left stick's click held: level, the xy plane) */
	if (input->ls)
	{
		forward.k = 0.0f;
		normalize3d(&forward);
	}
	h3t.fly_position.x += forward.i * input->throttle.i * h3t.globals.forward_scale * scale * seconds +
		left.i * input->throttle.j * h3t.globals.side_scale * scale * seconds;
	h3t.fly_position.y += forward.j * input->throttle.i * h3t.globals.forward_scale * scale * seconds +
		left.j * input->throttle.j * h3t.globals.side_scale * scale * seconds;
	h3t.fly_position.z += forward.k * input->throttle.i * h3t.globals.forward_scale * scale * seconds +
		left.k * input->throttle.j * h3t.globals.side_scale * scale * seconds;
	vector3d_from_euler_angles2d(&forward, &h3t.fly_angles);
	observer_up_from_forward(&forward, &up);
	{
		real vertical = ((input->rb ? 1.0f : 0.0f) - (input->lb ? 1.0f : 0.0f)) * h3t.globals.up_scale * scale * seconds;

		h3t.fly_position.x += up.i * vertical;
		h3t.fly_position.y += up.j * vertical;
		h3t.fly_position.z += up.k * vertical;
	}
	h3t.fly_position.x = PIN(h3t.fly_position.x, -4000.0f, 4000.0f);
	h3t.fly_position.y = PIN(h3t.fly_position.y, -4000.0f, 4000.0f);
	h3t.fly_position.z = PIN(h3t.fly_position.z, -4000.0f, 4000.0f);
	h3t_command_common(command);
	command->flags |= FLAG(_observer_command_ignore_obstructions_bit);
	command->focus_position = h3t.fly_position;
	set_real_vector3d(&command->focus_offset, 0.0f, 0.0f, 0.0f);
	set_real_vector3d(&command->focus_velocity, 0.0f, 0.0f, 0.0f);
	command->focus_distance = 0.0f;
	command->field_of_view = h3t.fly_zoomed ? DEGREES_TO_RADIANS(h3t.globals.flying_camera_field_of_view) : DEGREES_TO_RADIANS(70.0f);
	command->forward = forward;
	command->up = up;
}

boolean h3_theater_camera(short local_player_index, struct observer_command const *game_command)
{
	/* (the observer keeps the command's address until its update) */
	static struct observer_command command;
	struct h3t_input input;
	real seconds = 1.0f / 60.0f;
	boolean dead = FALSE;
	long unit_index;

	(void)game_command;
	if (!h3t.on || local_player_index != 0)
		return FALSE;
	h3t_input_read(&input);
	if (h3t.pad_open)
		csmemset(&input, 0, sizeof(input));
	{
		static unsigned long last;
		unsigned long now = system_milliseconds();

		if (last && now > last)
			seconds = PIN((real)(now - last) / 1000.0f, 0.0f, 0.1f);
		last = now;
	}
	csmemset(&command, 0, sizeof(command));
	if (h3t.camera != _h3t_camera_flying)
	{
		if (h3t.watched == NONE || !player_try_and_get(h3t.watched))
			h3t_watch(h3t_next_player(NONE, 1));
		unit_index = h3t_player_unit(h3t.watched, &dead);
		/* (Halo 3's: a dead player's camera orbits his body; his own camera again once he lives) */
		if (dead && !h3t.dead_orbit)
		{
			h3t.dead_orbit = TRUE;
			h3t_orbit_begin(unit_index);
		}
		else if (!dead && unit_index != NONE && h3t.dead_orbit)
		{
			h3t.dead_orbit = FALSE;
			h3t.camera = h3t.player_camera;
			if (h3t.camera == _h3t_camera_orbiting)
				h3t_orbit_begin(unit_index);
		}
		/* (nobody to watch, or nobody there yet: where the view was, or the game's own) */
		if (unit_index == NONE)
		{
			if (!h3t.view_valid)
				return FALSE;
			h3t_command_common(&command);
			command.focus_position = h3t.view_position;
			command.forward = h3t.view_forward;
			observer_up_from_forward(&command.forward, &command.up);
			command.field_of_view = DEGREES_TO_RADIANS(70.0f);
		}
		else if (h3t.dead_orbit || h3t.camera == _h3t_camera_orbiting)
			h3t_orbit(unit_index, &input, seconds, &command);
		else if (h3t.camera == _h3t_camera_following)
		{
			/* (moving a stick while following orbits, as Halo 3's) */
			if (input.any_stick)
			{
				h3t_orbit_begin(unit_index);
				h3t_camera_set(_h3t_camera_orbiting, h3t.globals.orbiting_camera_transition_time);
				h3t.player_camera = _h3t_camera_orbiting;
				h3t_orbit(unit_index, &input, seconds, &command);
			}
			else
			{
				h3t_command_common(&command);
				following_camera_deterministic(unit_index, &command.focus_position, &command.forward);
				observer_up_from_forward(&command.forward, &command.up);
				object_get_velocities(unit_index, &command.focus_velocity, NULL);
				command.field_of_view = DEGREES_TO_RADIANS(70.0f);
			}
		}
		else
		{
			first_person_camera_fake(unit_index, (struct camera_command *)&command);
			command.flags = FLAG(_observer_command_valid_bit);
			command.timer = h3t.transition;
		}
	}
	else
		h3t_fly(&input, seconds, &command);
	h3t.transition = 0.0f;
	h3t.view_position = command.focus_position;
	if (command.focus_distance > 0.0f)
	{
		h3t.view_position.x -= command.forward.i * command.focus_distance;
		h3t.view_position.y -= command.forward.j * command.focus_distance;
		h3t.view_position.z -= command.forward.k * command.focus_distance;
	}
	h3t.view_forward = command.forward;
	h3t.view_valid = TRUE;
	observer_set_camera(local_player_index, &command);
	return TRUE;
}

long h3_theater_first_person_unit(short local_player_index)
{
	if (!h3t.on || local_player_index != 0 || h3t.camera != _h3t_camera_first_person || h3t.dead_orbit)
		return NONE;
	return h3t_player_unit(h3t.watched, NULL);
}

boolean h3_theater_hides(long object_index, short local_player_index, long *own_unit_index)
{
	long unit_index;

	if (!h3t.on || local_player_index != 0)
		return FALSE;
	unit_index = h3_theater_first_person_unit(local_player_index);
	if (object_index != NONE && object_index == unit_index)
		return TRUE;
	/* (the local player's own body drawn unless the view is his eyes) */
	if (own_unit_index && *own_unit_index != unit_index)
		*own_unit_index = NONE;
	return FALSE;
}

/* the watched player's living unit while the view is his eyes, NONE otherwise */
static long h3t_first_person_living_unit(void)
{
	struct player_datum *player;

	if (!h3t.on || h3t.camera != _h3t_camera_first_person || h3t.dead_orbit || h3t.watched == NONE)
		return NONE;
	player = player_try_and_get(h3t.watched);
	return player && player->unit_index != NONE && object_try_and_get_and_verify_type(player->unit_index, _object_mask_unit) ?
		player->unit_index : NONE;
}

boolean h3_theater_hides_first_person_weapon(short local_player_index)
{
	if (!h3t.on || local_player_index != 0)
		return FALSE;
	/* (the weapon and arms in the watched player's own view only: the local player's own, or another player's drawn
	from a state of the view's own, first_person_weapons.c's first_person_weapon_view_update) */
	return h3t_first_person_living_unit() == NONE;
}

long h3_theater_first_person_view_unit(void)
{
	long unit_index = h3t_first_person_living_unit();

	/* (the local player's own eyes are his own state's) */
	if (unit_index == NONE || h3t.watched == local_player_get_player_index(0))
		return NONE;
	return unit_index;
}

boolean h3_theater_names_all(void)
{
	return h3t.on && h3t.hud != 2;
}

static void h3t_state_log(char const *why);

/* ---------- playback */

static void h3t_skip(short direction)
{
	long now = h3_film_theater_tick(), first = h3_film_theater_first_tick(), length = h3_film_theater_length();
	long mark = now / H3T_MARK_TICKS * H3T_MARK_TICKS, target;
	unsigned long clock = system_milliseconds();

	if (direction < 0)
	{
		/* (Halo 3's seek: the mark at or before the tick, or the one before it when the film is on it or
		was skipped to within half a second) */
		target = (mark == now || clock - h3t.last_skip <= 500) ? mark - H3T_MARK_TICKS : mark;
		target = MAX(target, first);
	}
	else
		target = MIN(mark + H3T_MARK_TICKS, length);
	h3t.last_skip = clock;
	if (!h3_film_theater_seek(target))
		platform_log("h3 theater: skip %s: no mark there", direction < 0 ? "back" : "forward");
}

static void h3t_pad_rows(void)
{
	real speed = h3_film_theater_speed();

	/* (the elements of Halo 3's saved_film_control_buttons its pad leaves enabled, in their order - six, the pad's
	places: the screenshot; record a clip, or stop recording while one is recorded; skip back; restart at the film's
	end, else pause a film that plays and play one that does not; skip forward; exit) */
	h3t.pad_count = 0;
	h3t.pad_rows[h3t.pad_count++] = _h3t_row_take_screenshot;
	h3t.pad_rows[h3t.pad_count++] = h3t.clip_state == 0 ? _h3t_row_start_recording : _h3t_row_set_end;
	h3t.pad_rows[h3t.pad_count++] = _h3t_row_skip_back;
	h3t.pad_rows[h3t.pad_count++] = h3_film_theater_at_end() ? _h3t_row_replay : speed > 0.0f ? _h3t_row_pause : _h3t_row_play;
	h3t.pad_rows[h3t.pad_count++] = _h3t_row_skip_forward;
	h3t.pad_rows[h3t.pad_count++] = _h3t_row_exit;
	h3t.pad_focus = PIN(h3t.pad_focus, 0, h3t.pad_count - 1);
}

static void h3t_screenshot(void)
{
	/* (the Theater's bar and pad left out of the picture: the frame after this one is taken) */
	h3t.hidden_frames = 3;
	h3t.pad_open = FALSE;
#ifdef HALO_CAPTURE
	capture_request_screenshot();
#else
	halo_test_screenshot();
#endif
	platform_log("h3 theater: screenshot taken at tick %ld", h3_film_theater_tick());
}

static void h3t_row_do(short row)
{
	switch (row)
	{
	case _h3t_row_play:
		h3_film_theater_set_speed(1.0f);
		h3t.adjusting = FALSE;
		break;
	case _h3t_row_pause:
		h3_film_theater_set_speed(0.0f);
		break;
	case _h3t_row_replay:
		/* (Halo 3's "Restart Film", its pad's row at the film's end) */
		if (h3_film_theater_seek(h3_film_theater_first_tick()))
		{
			h3_film_theater_set_speed(1.0f);
			h3t.adjusting = FALSE;
		}
		break;
	case _h3t_row_skip_back:
		h3t_skip(-1);
		break;
	case _h3t_row_skip_forward:
		h3t_skip(1);
		break;
	case _h3t_row_start_recording:
	case _h3t_row_set_start:
		/* (Halo 3's "Record Clip": the clip starts where the film is, and its row becomes "Stop Recording") */
		h3t.clip_start = h3_film_theater_tick();
		h3t.clip_state = 2;
		{
			char text[64];

			snprintf(text, sizeof(text), "Recording a clip from %ld:%02ld", h3t.clip_start / 1800, h3t.clip_start / 30 % 60);
			h3t_note(text);
		}
		break;
	case _h3t_row_set_end:
	{
		long end = h3_film_theater_tick();

		if (end <= h3t.clip_start)
		{
			h3t_note("The clip's end must be after its start");
			break;
		}
		/* (set_end: the playback paused there, then the clip saved) */
		h3_film_theater_set_speed(0.0f);
		h3t.clip_state = 0;
		h3t.clip_pending_end = end;
		break;
	}
	case _h3t_row_take_screenshot:
		h3t_screenshot();
		break;
	case _h3t_row_exit:
		h3t.pad_asking_exit = TRUE;
		h3t.pad_answer = 1;
		break;
	}
	platform_log("h3 theater: control pad: %s", h3t_row_ids[row]);
}

static boolean h3t_row_by_name(char const *name)
{
	short row;

	for (row = 0; row < NUMBER_OF_H3T_ROWS; row++)
	{
		if (!strcmp(name, h3t_row_ids[row]))
		{
			if (row == _h3t_row_exit)
			{
				platform_log("h3 theater: control pad: exit (test: answered yes)");
				h3_film_theater_leave();
			}
			else
				h3t_row_do(row);
			return TRUE;
		}
	}
	return FALSE;
}

/* ---------- controls */

static boolean h3t_button_down(short button)
{
	struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;

	if (h3t.pressed[button])
		return TRUE;
	switch (button)
	{
	case _h3t_a: return (pad && pad->buttons[_gamepad_analog_button_a]) || input_key_is_down(_key_space) ||
		(h3t.pad_open && input_key_is_down(_key_return));
	case _h3t_b: return (pad && pad->buttons[_gamepad_analog_button_b]) || input_key_is_down(_key_h);
	case _h3t_x: return (pad && pad->buttons[_gamepad_analog_button_x]) || input_key_is_down(_key_tab);
	case _h3t_y: return (pad && pad->buttons[_gamepad_analog_button_y]) || input_key_is_down(_key_f);
	case _h3t_lb: return (pad && pad->buttons[_gamepad_analog_button_white]) || input_key_is_down(_key_q);
	case _h3t_rb: return (pad && pad->buttons[_gamepad_analog_button_black]) || input_key_is_down(_key_e);
	case _h3t_ls: return (pad && pad->buttons[_gamepad_binary_button_left_thumb]) || input_key_is_down(_key_2);
	case _h3t_rs: return (pad && pad->buttons[_gamepad_binary_button_right_thumb]) || input_key_is_down(_key_1);
	case _h3t_left: return (pad && pad->buttons[_gamepad_binary_button_dpad_left]) || input_key_is_down(_key_left_arrow);
	case _h3t_right: return (pad && pad->buttons[_gamepad_binary_button_dpad_right]) || input_key_is_down(_key_right_arrow);
	case _h3t_up: return (pad && (pad->buttons[_gamepad_binary_button_dpad_up] || pad->sticks[_gamepad_stick_left].y > H3T_STICK * 2)) ||
		input_key_is_down(_key_up_arrow);
	case _h3t_down: return (pad && (pad->buttons[_gamepad_binary_button_dpad_down] || pad->sticks[_gamepad_stick_left].y < -H3T_STICK * 2)) ||
		input_key_is_down(_key_down_arrow);
	case _h3t_start: return (pad && pad->buttons[_gamepad_binary_button_start]) || input_key_is_down(_key_escape);
	}
	return FALSE;
}

/* the RT's amount: the pad's, the keyboard's (Up held: all of it; Down held: a fifth), a test's */
static float h3t_right_trigger(void)
{
	struct gamepad_state const *pad = input_has_gamepad(0) ? input_get_gamepad_state(0) : NULL;
	float amount = pad ? (float)pad->analog_buttons[_gamepad_analog_button_right_trigger] / 255.0f : 0.0f;

	if (h3t.rt_until && system_milliseconds() < h3t.rt_until)
		amount = h3t.rt_amount;
	else if (input_key_is_down(_key_up_arrow))
		amount = 1.0f;
	else if (input_key_is_down(_key_down_arrow))
		amount = 0.2f;
	return amount;
}

static void h3t_steps_read(void)
{
	char const *text = getenv("HALO_TEST_H3_THEATER");
	char copy[1024];
	char *token, *save = NULL;

	h3t.steps_read = TRUE;
	h3t.step_count = 0;
	if (!text || !text[0])
		return;
	snprintf(copy, sizeof(copy), "%s", text);
	for (token = strtok_r(copy, ",", &save); token && h3t.step_count < H3T_TEST_STEPS; token = strtok_r(NULL, ",", &save))
	{
		char *colon = strchr(token, ':');

		if (!colon)
			continue;
		*colon = 0;
		/* ("end": at the film's end) */
		h3t.steps[h3t.step_count].at = !strcmp(token, "end") ? -1.0f : (float)atof(token);
		snprintf(h3t.steps[h3t.step_count].what, sizeof(h3t.steps[0].what), "%s", colon + 1);
		h3t.steps[h3t.step_count].done = FALSE;
		h3t.step_count++;
	}
	platform_log("h3 theater: test: %d steps", (int)h3t.step_count);
}

static void h3t_state_log(char const *why)
{
	long checks = 0, failed = 0;

	h3_film_theater_in_sync(&checks, &failed);
	platform_log("h3 theater: %s: tick %ld of %ld, speed %.2f, camera %d, watching %ld, hud %d, checks %ld (%ld out of sync)",
		why, h3_film_theater_tick(), h3_film_theater_length(), h3_film_theater_speed(), (int)h3t.camera, h3t.watched,
		(int)h3t.hud, checks, failed);
}

static void h3t_steps_update(void)
{
	static char const *const presses[NUMBER_OF_H3T_BUTTONS] =
	{
		"a", "b", "x", "y", "lb", "rb", "ls", "rs", "left", "right", "up", "down", "start",
	};
	float seconds = (float)(system_milliseconds() - h3t.began) / 1000.0f;
	short index;

	if (!h3t.steps_read)
		h3t_steps_read();
	for (index = 0; index < h3t.step_count; index++)
	{
		char const *what = h3t.steps[index].what;
		short button;

		if (h3t.steps[index].done || (h3t.steps[index].at >= 0.0f ? seconds < h3t.steps[index].at : !h3_film_theater_at_end()))
			continue;
		/* (one step a frame, a seek's after its ticks have run) */
		if (h3_film_theater_seeking())
			return;
		h3t.steps[index].done = TRUE;
		platform_log("h3 theater: test: %s at %.1f s", what, seconds);
		for (button = 0; button < NUMBER_OF_H3T_BUTTONS; button++)
		{
			if (!strcmp(what, presses[button]))
			{
				h3t.pressed[button] = TRUE;
				break;
			}
		}
		if (button < NUMBER_OF_H3T_BUTTONS)
			return;
		if (!strncmp(what, "rt", 2))
		{
			char const *slash = strchr(what, '/');

			h3t.rt_amount = (float)atof(what + 2);
			h3t.rt_until = system_milliseconds() + (unsigned long)(1000.0f * (slash ? (float)atof(slash + 1) : 1.0f));
		}
		else if (!strncmp(what, "fly", 3))
			h3t.fly_until = system_milliseconds() + (unsigned long)(1000.0f * (float)atof(what + 3));
		else if (!strncmp(what, "seek", 4))
			h3_film_theater_seek(atol(what + 4));
		else if (!strncmp(what, "pad:", 4))
			h3t_row_by_name(what + 4);
		else if (!strcmp(what, "shot"))
			halo_test_screenshot();
		else if (!strcmp(what, "log"))
			h3t_state_log("test");
		return;
	}
}

static void h3t_press(short button)
{
	if (h3t.pad_open)
	{
		if (h3t.pad_asking_exit)
		{
			if (button == _h3t_up || button == _h3t_down)
				h3t.pad_answer = (short)!h3t.pad_answer;
			else if (button == _h3t_a)
			{
				h3t.pad_asking_exit = FALSE;
				if (h3t.pad_answer == 0)
				{
					h3t.pad_open = FALSE;
					h3_film_theater_leave();
				}
			}
			else if (button == _h3t_b)
				h3t.pad_asking_exit = FALSE;
			return;
		}
		switch (button)
		{
		case _h3t_up: case _h3t_left: h3t.pad_focus = (short)((h3t.pad_focus + h3t.pad_count - 1) % h3t.pad_count); break;
		case _h3t_down: case _h3t_right: h3t.pad_focus = (short)((h3t.pad_focus + 1) % h3t.pad_count); break;
		case _h3t_a: h3t_row_do(h3t.pad_rows[h3t.pad_focus]); h3t_pad_rows(); break;
		case _h3t_b: case _h3t_x: case _h3t_start: h3t.pad_open = FALSE; platform_log("h3 theater: control pad closed"); break;
		}
		return;
	}
	switch (button)
	{
	case _h3t_a:
		/* (Halo 3's: A plays a paused film, else pauses it) */
		if (h3_film_theater_speed() == 0.0f)
		{
			h3_film_theater_set_speed(1.0f);
			h3t.adjusting = FALSE;
		}
		else
			h3_film_theater_set_speed(0.0f);
		break;
	case _h3t_x:
	case _h3t_start:
		h3t.pad_open = TRUE;
		h3t.pad_asking_exit = FALSE;
		h3t.pad_focus = H3T_PAD_FIRST_FOCUS;
		h3t_pad_rows();
		platform_log("h3 theater: control pad opened");
		break;
	case _h3t_b:
		/* (Halo 3's HUD steps: three for a player's cameras, two for the free one) */
		if (h3t.camera != _h3t_camera_flying)
			h3t.hud = (short)((h3t.hud + 1) % 3);
		else
			h3t.hud = (short)(h3t.hud == 0 ? 2 : 0);
		platform_log("h3 theater: HUD %s", h3t.hud == 0 ? "and film bar" : h3t.hud == 1 ? "alone" : "off");
		break;
	case _h3t_y:
		if (h3t.camera == _h3t_camera_flying)
		{
			if (h3t.watched == NONE || h3t_player_unit(h3t.watched, NULL) == NONE)
				h3t_watch(h3t_next_player(h3t.watched, 1));
			h3t_camera_set(_h3t_camera_following, 0.0f);
			h3t.player_camera = _h3t_camera_following;
		}
		else if (h3t.view_valid)
		{
			h3t_fly_begin();
			h3t_camera_set(_h3t_camera_flying, 0.0f);
		}
		break;
	case _h3t_lb:
	case _h3t_rb:
		if (h3t.camera != _h3t_camera_flying)
		{
			long next = h3t_next_player(h3t.watched, button == _h3t_rb ? 1 : -1);

			if (next != NONE)
			{
				h3t_watch(next);
				h3t.camera = h3t.player_camera;
				if (h3t.camera == _h3t_camera_orbiting)
					h3t_orbit_begin(h3t_player_unit(next, NULL));
			}
		}
		break;
	case _h3t_ls:
		if (h3t.camera == _h3t_camera_orbiting)
		{
			h3t_camera_set(_h3t_camera_following, h3t.globals.orbiting_camera_transition_time);
			h3t.player_camera = _h3t_camera_following;
		}
		else if (h3t.camera == _h3t_camera_following)
		{
			h3t_orbit_begin(h3t_player_unit(h3t.watched, NULL));
			h3t_camera_set(_h3t_camera_orbiting, h3t.globals.orbiting_camera_transition_time);
			h3t.player_camera = _h3t_camera_orbiting;
		}
		break;
	case _h3t_rs:
		if (h3t.camera == _h3t_camera_first_person)
		{
			h3t_camera_set(_h3t_camera_following, 0.0f);
			h3t.player_camera = _h3t_camera_following;
		}
		else if (h3t.camera == _h3t_camera_following || h3t.camera == _h3t_camera_orbiting)
		{
			h3t_camera_set(_h3t_camera_first_person, 0.0f);
			h3t.player_camera = _h3t_camera_first_person;
		}
		else
			h3t.fly_zoomed = !h3t.fly_zoomed;
		break;
	case _h3t_left:
	case _h3t_right:
		h3t_skip(button == _h3t_left ? -1 : 1);
		break;
	}
}

void h3_theater_update(void)
{
	boolean watching = h3t_title() && h3_film_theater_watching();
	short button;

	if (!watching)
	{
		if (h3t.on)
		{
			platform_log("h3 theater: the film's view left");
			h3t.on = FALSE;
		}
		/* (a film the Theater is starting: its view begins anew) */
		if (!h3_film_theater_active())
			h3t.steps_read = FALSE;
		return;
	}
	if (!h3t.on)
	{
		csmemset(&h3t, 0, sizeof(h3t));
		h3t.on = TRUE;
		h3t.began = system_milliseconds();
		h3t.watched = NONE;
		h3t.camera = _h3t_camera_first_person;
		h3t.player_camera = _h3t_camera_first_person;
		h3t.clip_pending_end = NONE;
		h3t_globals_read();
		/* (Halo 3's films play at once) */
		platform_log("h3 theater: the film's view: first person, the most speed %.2f", h3t.globals.saved_film_maximum_playback_speed);
	}
	h3t_globals_read();
	/* (a clip's end set: saved once the playback has stopped on it) */
	if (h3t.clip_pending_end != NONE && !h3_film_theater_seeking())
	{
		/* (the tick the playback stopped on: the one asked, or the next where a tick was under way) */
		long end = h3_film_theater_tick();

		h3t.clip_pending_end = NONE;
		if (end > h3t.clip_start && h3_film_theater_save_clip(h3t.clip_start, end, NULL))
			h3t_note("Clip saved to My Films");
		else
			h3t_note("The clip could not be saved");
	}
	/* (Halo 3's: the control pad opens at the film's end) */
	if (h3_film_theater_at_end() && !h3t.end_seen)
	{
		h3t.end_seen = TRUE;
		h3t.pad_open = TRUE;
		h3t.pad_asking_exit = FALSE;
		h3t.pad_focus = H3T_PAD_FIRST_FOCUS;
		h3t_pad_rows();
		h3t_state_log("the film's end");
	}
	else if (!h3_film_theater_at_end())
		h3t.end_seen = FALSE;
	csmemset(h3t.pressed, 0, sizeof(h3t.pressed));
	h3t_steps_update();
	if (h3t.hidden_frames > 0)
		h3t.hidden_frames--;
	/* RT: its speed while it is held (Halo 3's: (most + 1)^amount - 1); let go, paused */
	if (!h3t.pad_open)
	{
		float amount = h3t_right_trigger();

		if (amount > 0.0f)
		{
			h3t.adjusting = TRUE;
			h3_film_theater_set_speed((real)pow((double)(h3t.globals.saved_film_maximum_playback_speed + 1.0f), (double)amount) - 1.0f);
		}
		else if (h3t.adjusting)
		{
			h3t.adjusting = FALSE;
			h3_film_theater_set_speed(0.0f);
		}
	}
	for (button = 0; button < NUMBER_OF_H3T_BUTTONS; button++)
	{
		boolean down = h3t_button_down(button);

		/* (the keyboard's Up and Down are the trigger's, not presses, outside the pad) */
		if (down && !h3t.held[button] && !(!h3t.pad_open && (button == _h3t_up || button == _h3t_down) &&
			!h3t.pressed[button] && input_key_is_down(button == _h3t_up ? _key_up_arrow : _key_down_arrow)))
		{
			h3t_press(button);
		}
		h3t.held[button] = down && !h3t.pressed[button];
	}
	if (h3t.pad_open)
		h3t_pad_rows();
}

boolean h3_theater_start_pressed(void)
{
	return h3t.on;
}

/* ---------- drawing */

static void h3t_rectangle(float x0, float y0, float x1, float y1, float const *rgb, float alpha)
{
	h3_hud_parts_rectangle(NULL, x0, y0, x1, y1, 0.0f, 0.0f, 1.0f, 1.0f, h3_hud_parts_color(rgb, alpha, h3_hud_parts_premultiplied()),
		FALSE);
}

static void h3t_time(char *out, long size, long ticks)
{
	long seconds = MAX(ticks, 0) / 30;

	snprintf(out, (size_t)size, "%ld:%02ld", seconds / 60, seconds % 60);
}

/* the film bar (Halo 3's saved film chud's place: its position, length, speed and marks; drawn plainly here) */
static void h3t_bar_draw(void)
{
	static float const white[3] = { 1.0f, 1.0f, 1.0f }, grey[3] = { 0.35f, 0.38f, 0.42f }, blue[3] = { 0.45f, 0.70f, 1.0f },
		amber[3] = { 1.0f, 0.75f, 0.25f }, red[3] = { 1.0f, 0.3f, 0.25f };
	float width = h3_hud_parts_width(), height = h3_hud_parts_height();
	float left = width * 0.2f, right = width * 0.8f, y = height - 70.0f;
	long length = MAX(h3_film_theater_length(), 1), tick = h3_film_theater_tick(), first = h3_film_theater_first_tick();
	long mark, checks = 0, failed = 0;
	char line[96], now[16], all[16];

	h3t_rectangle(left - 12.0f, y - 30.0f, right + 12.0f, y + 22.0f, grey, 0.45f);
	h3t_rectangle(left, y, right, y + 6.0f, grey, 0.9f);
	h3t_rectangle(left, y, left + (right - left) * (float)PIN(tick, 0, length) / (float)length, y + 6.0f, blue, 1.0f);
	for (mark = H3T_MARK_TICKS; mark < length; mark += H3T_MARK_TICKS)
	{
		float x = left + (right - left) * (float)mark / (float)length;

		h3t_rectangle(x - 1.0f, y - 3.0f, x + 1.0f, y + 9.0f, white, 0.6f);
	}
	if (first > 0)
	{
		float x = left + (right - left) * (float)first / (float)length;

		h3t_rectangle(x - 2.0f, y - 6.0f, x + 2.0f, y + 12.0f, amber, 1.0f);
	}
	if (h3t.clip_state == 2)
	{
		float x = left + (right - left) * (float)h3t.clip_start / (float)length;

		h3t_rectangle(x - 2.0f, y - 6.0f, x + 2.0f, y + 12.0f, amber, 1.0f);
	}
	h3t_time(now, sizeof(now), tick);
	h3t_time(all, sizeof(all), length);
	if (h3_film_theater_seeking())
		snprintf(line, sizeof(line), "%s / %s   SEEKING", now, all);
	else if (h3_film_theater_at_end())
		snprintf(line, sizeof(line), "%s / %s   END OF FILM", now, all);
	else if (h3_film_theater_speed() == 0.0f)
		snprintf(line, sizeof(line), "%s / %s   PAUSED", now, all);
	else
		snprintf(line, sizeof(line), "%s / %s   x%.2f", now, all, h3_film_theater_speed());
	h3_hud_parts_text(line, left, y - 24.0f, 14.0f, white, 1.0f);
	if (h3t.clip_state)
		h3_hud_parts_text("RECORDING CLIP", right - 150.0f, y - 24.0f, 14.0f, amber, 1.0f);
	if (!h3_film_theater_in_sync(&checks, &failed))
		h3_hud_parts_text("OUT OF SYNC", (left + right) * 0.5f - 50.0f, y - 24.0f, 14.0f, red, 1.0f);
}

/* under the map's own film bar, which has no words: the film seeking, a clip being recorded, the film out of step
(plain lines: Halo 3 has no words for these on its bar) */
static void h3t_status_draw(struct h3_theater_view const *view)
{
	static float const white[3] = { 1.0f, 1.0f, 1.0f }, amber[3] = { 1.0f, 0.75f, 0.25f }, red[3] = { 1.0f, 0.3f, 0.25f };
	float x = h3_hud_parts_width() * 0.2f, y = h3_hud_parts_height() - 94.0f;

	if (view->seeking)
		h3_hud_parts_text("SEEKING", x, y, 14.0f, white, 1.0f);
	else if (view->clip_state)
		h3_hud_parts_text("RECORDING CLIP", x, y, 14.0f, amber, 1.0f);
	if (view->out_of_sync)
		h3_hud_parts_text("OUT OF SYNC", x + 180.0f, y, 14.0f, red, 1.0f);
}

static void h3t_pad_draw(void)
{
	static float const white[3] = { 1.0f, 1.0f, 1.0f }, panel[3] = { 0.06f, 0.09f, 0.13f }, bar[3] = { 0.30f, 0.50f, 0.75f };
	float width = h3_hud_parts_width(), height = h3_hud_parts_height();
	float x0 = width * 0.5f - 160.0f, x1 = width * 0.5f + 160.0f, y0 = height * 0.5f - 150.0f, row_height = 28.0f;
	short row;

	h3t_rectangle(x0, y0, x1, y0 + 40.0f + row_height * (float)h3t.pad_count, panel, 0.85f);
	h3_hud_parts_text("FILM CONTROLS", x0 + 16.0f, y0 + 10.0f, 16.0f, white, 1.0f);
	for (row = 0; row < h3t.pad_count; row++)
	{
		float y = y0 + 40.0f + row_height * (float)row;

		if (row == h3t.pad_focus)
			h3t_rectangle(x0 + 6.0f, y - 2.0f, x1 - 6.0f, y + row_height - 4.0f, bar, 0.9f);
		h3_hud_parts_text(h3t_row_words[h3t.pad_rows[row]], x0 + 20.0f, y + 4.0f, 14.0f, white, 1.0f);
	}
	if (h3t.pad_asking_exit)
	{
		float y = y0 + 50.0f + row_height * (float)h3t.pad_count;

		h3t_rectangle(x0, y, x1, y + 96.0f, panel, 0.95f);
		h3_hud_parts_text("End the film and return to the Theater Lobby?", x0 + 12.0f, y + 10.0f, 12.0f, white, 1.0f);
		h3t_rectangle(x0 + 6.0f, y + 34.0f + 28.0f * (float)h3t.pad_answer, x1 - 6.0f, y + 58.0f + 28.0f * (float)h3t.pad_answer, bar, 0.9f);
		h3_hud_parts_text("Yes", x0 + 20.0f, y + 38.0f, 14.0f, white, 1.0f);
		h3_hud_parts_text("No", x0 + 20.0f, y + 66.0f, 14.0f, white, 1.0f);
	}
}

static void h3t_view_make(struct h3_theater_view *view)
{
	long checks = 0, failed = 0;
	short row;

	csmemset(view, 0, sizeof(*view));
	view->tick = h3_film_theater_tick();
	view->length = h3_film_theater_length();
	view->first_tick = h3_film_theater_first_tick();
	view->speed = (float)h3_film_theater_speed();
	view->seeking = h3_film_theater_seeking();
	view->at_end = h3_film_theater_at_end();
	view->out_of_sync = !h3_film_theater_in_sync(&checks, &failed);
	view->mark_ticks = H3T_MARK_TICKS;
	view->clip_state = h3t.clip_state;
	view->clip_start = h3t.clip_start;
	view->pad_open = h3t.pad_open;
	view->row_count = MIN(h3t.pad_count, H3_THEATER_ROWS);
	view->focus = h3t.pad_focus;
	for (row = 0; row < view->row_count; row++)
		snprintf(view->rows[row], sizeof(view->rows[row]), "%s", h3t_row_ids[h3t.pad_rows[row]]);
	view->asking_exit = h3t.pad_asking_exit;
	view->answer = h3t.pad_answer;
	if (h3t.camera != _h3t_camera_flying && h3t.watched != NONE && player_try_and_get(h3t.watched))
	{
		struct player_datum *player = player_try_and_get(h3t.watched);

		for (row = 0; row < 15 && player->name[row]; row++)
			view->watched[row] = (wchar_t)player->name[row];
	}
	snprintf(view->camera, sizeof(view->camera), "%s", h3t.dead_orbit ? "orbiting" : h3t.camera == _h3t_camera_first_person ?
		"first person" : h3t.camera == _h3t_camera_following ? "following" : h3t.camera == _h3t_camera_orbiting ? "orbiting" : "free");
	if (h3t.note[0] && system_milliseconds() < h3t.note_until)
		snprintf(view->note, sizeof(view->note), "%s", h3t.note);
}

int h3_theater_hud_draw(short local_player_index)
{
	struct h3_theater_view view;
	static float const white[3] = { 1.0f, 1.0f, 1.0f };
	long unit_index;

	if (!h3t.on || local_player_index != 0)
		return FALSE;
	unit_index = h3t.camera != _h3t_camera_flying ? h3t_player_unit(h3t.watched, NULL) : NONE;
	/* (Halo 3's: not with nothing shown, nor in the free camera) */
	if (h3t.hud != 2 && unit_index != NONE && h3t.camera != _h3t_camera_flying && !h3t.hidden_frames &&
		player_try_and_get(h3t.watched) && player_try_and_get(h3t.watched)->unit_index == unit_index)
	{
		h3_hud_draw(local_player_index, unit_index);
	}
	if (!h3_hud_canvas_begin())
		return TRUE;
	/* (a clip's ticks before its start run unseen) */
	if (h3_film_theater_seeking() && h3_film_theater_tick() < h3_film_theater_first_tick())
	{
		static float const black[3] = { 0.0f, 0.0f, 0.0f };

		h3t_rectangle(0.0f, 0.0f, h3_hud_parts_width(), h3_hud_parts_height(), black, 1.0f);
		h3_hud_parts_text("LOADING CLIP", h3_hud_parts_width() * 0.5f - 60.0f, h3_hud_parts_height() * 0.5f, 16.0f, white, 1.0f);
		return TRUE;
	}
	if (h3t.hud != 2 && !h3t.hidden_frames)
		h3_hud_waypoints_players(local_player_index);
	if (h3t.hidden_frames)
		return TRUE;
	h3t_view_make(&view);
	/* (Halo 3's: the film bar with the HUD's first step) */
	if (h3t.hud == 0 || h3t.pad_open || h3_film_theater_at_end())
	{
		if (!h3_theater_ui_bar_draw(&view))
			h3t_bar_draw();
		/* (the map's bar says none of these: a line said for a while, and what the film is doing besides playing) */
		else
			h3t_status_draw(&view);
		if (view.note[0])
			h3_hud_parts_text(view.note, h3_hud_parts_width() * 0.2f, h3_hud_parts_height() - 120.0f, 14.0f, white, 1.0f);
	}
	if (h3t.pad_open && !h3_theater_ui_pad_draw(&view))
		h3t_pad_draw();
	return TRUE;
}
