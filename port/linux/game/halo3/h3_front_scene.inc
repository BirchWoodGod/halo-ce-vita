/*
H3_FRONT_SCENE.INC

The background of Chupathingy's own Halo 3 front end (h3_front_screens.inc,
included by halo2/h3_menu_basic.c): a multiplayer level of the player's own
Halo 3 files, loaded as this engine's main menu loads its map - the shell
level halo2_mode.c already loads when there is no ui.map (no player made in
it, no game variant run) - and seen through slow cinematic shots, in the
manner of a game's attract camera: each shot a gentle move along a short
straight path, its start and stop eased, about H3FS_SHOT_MS long, faded in
and out to the next. Also the menus' sounds (below).

- Which level ([halo3] menu_background_map, else the open-air level last
  played, else the first of the list below in the files in use). An
  enclosed level (The Pit, Foundry, Epitaph...) would show its roof.
  Halo 3: ODST has no multiplayer level: its menus have none.
- The shots, up to H3FS_SHOTS, made once the level is up, from the level:
  - first the scenario's own cutscene camera points (scnr 0x434, 0x3C each:
    name 4, position 0x24, yaw 0x30, pitch 0x34, as h3_campaign.c reads
    them), the level makers' views (h3fs_shots_from_points' checks);
  - then shots chosen by sampling: a target among the players' starting
    places (Halo 3's spawn points: where the game is played), a camera
    30..100 units from it at 6..22 degrees up, kept only if it is in the
    open (nothing within H3FS_CLEARANCE on six sides, ground below it, no
    roof just over it) and sees its target, its frame not filled by
    anything nearer than half the way to the target; scored by how open
    it is, how deep its view is and how many other starting places it
    sees; the best, each from a different side, then each one's path
    checked the same way; the target a little right of the frame's
    middle, clear of the menu's rows. A level where fewer than four pass
    (High Ground) gets a looser second sampling: no roof check, 0.6 of the
    room, up to 36 degrees up.
  The level's names, places and pictures are not kept anywhere: the shots
  are made again each time the level is (the same ones: the sampling's
  numbers start from the level's name).
- The camera is never inside the level: a shot whose path or place fails a
  check is not used, and a camera that comes within H3FS_SAFETY of the level
  while a shot plays cuts to the next.
- The stills: each shot's frame, kept for the run and shown in the level's
  place at every return to the menus after the first (no level made again).
- [halo3] menu_background: "level" (the default: the level when the menus
  first come up, its stills at each return after that, so the menus are
  back at once), "live" (the level at every return, made again each time:
  12 to 22 s), "still" (the first shot held), "plain" (no level: this
  engine's main menu's own map stays under our backdrop).

Nothing of the level is changed: it is loaded and drawn as any.
*/

#include <math.h>

extern unsigned long halo_map_generation;
void scripted_camera_set_camera_point_absolute(real_point3d const *position, real_vector3d const *forward, real_vector3d const *up,
	real field_of_view, word transition_time);

enum
{
	H3FS_LEVEL_NAME = 40,
	/* (a shot's length, and its fades in and out to black) */
	H3FS_SHOT_MS = 10000,
	H3FS_FADE_MS = 700,
	H3FS_SHOTS = 8,
	H3FS_CANDIDATES = 240,
};
/* (in world units: the room a camera place keeps on every side; the least, while a shot plays, before it cuts) */
#define H3FS_CLEARANCE 4.0f
#define H3FS_SAFETY 1.5f

/* the open-air levels, in the order one is picked when none was played: Halo 3's own maps first, then the map packs'.
(A level is made each time it is loaded: 12 to 22 s on its own thread) */
static char const *const h3fs_levels[] =
{
	"riverworld", "deadlock", "snowbound", "guardian", "chill", "isolation", "zanzibar", "shrine",
	"sidewinder", "spacecamp", "docks", "ghosttown", "s3d_edge", "s3d_waterfall", "s3d_turf", "construct",
};

/* a shot: the camera from start to end, looking from look_start to look_end */
struct h3fs_shot
{
	real_point3d start, end, look_start, look_end;
	boolean from_point;         /* (one of the level's own camera points: its camera kept nearer the level) */
};

static struct
{
	char last_played[H3FS_LEVEL_NAME];
	char level[H3FS_LEVEL_NAME];
	char map[128];
	/* the shots, made once the level is up (scenario, generation: the level they were made for) */
	long scenario;
	long generation;
	struct h3fs_shot shots[H3FS_SHOTS];
	short shot_count, shot;
	boolean from_points;
	unsigned long shot_at;
	unsigned long random;
	/* (the black over the scene, 0 to 1: the fades between shots; h3_front_screens.inc draws it) */
	float fade;
	/* (a level with few open places - High Ground, Last Resort -: a second, looser sampling; one whose far views are
	too plain - Guardian's fog -: a nearer one, once) */
	boolean relaxed, near, near_tried;
	/* the stills: each shot's frame as drawn, read back once (h3fs_stills_take), shown in the level's place at every
	return to the menus after the first; the level they are of; the shot being taken (NONE none) and the frames
	since its camera was set; the frame asked of the renderer */
	struct
	{
		unsigned char *pixels;
		long width, height;
		boolean dull;           /* (nearly black, or nearly no detail: fog, a wall, the void) */
	} stills[H3FS_SHOTS];
	short still_count;
	char stills_level[H3FS_LEVEL_NAME];
	short taking, taking_frames;   /* (taking: 1 + the shot, 0 none) */
	boolean frame_wanted;
	/* (a game's last frame, 0 none since the menus were last up) */
	unsigned long game_left_at;
	/* (the stills shown now, in the level's place: since when, which) */
	boolean stills_shown;
	unsigned long still_at;
	short still;
} h3fs = { "", "", "", NONE, -1 };

/* [halo3] menu_background: 0 level (its stills at the returns after the first), 1 still, 2 plain, 3 live (the level
at every return) */
static int h3fs_background(void)
{
	char const *value = config_string("halo3.menu_background");

#if defined(HALO_VITA)
	/* (the Vita: plain, whatever the setting - a background level is a second level in its memory, and its stills
	need the level once) */
	(void)value;
	return 2;
#endif
	if (value && !strcmp(value, "plain"))
		return 2;
	if (value && !strcmp(value, "still"))
		return 1;
	if (value && !strcmp(value, "live"))
		return 3;
	return 0;
}

static boolean h3fs_is_open_air(char const *name)
{
	short k;

	for (k = 0; k < (short)NUMBEROF(h3fs_levels); k++)
		if (!_stricmp(h3fs_levels[k], name))
			return TRUE;
	return FALSE;
}

/* the level asked for as the background (a map file's name), "" none */
static void h3fs_pick(char *level, size_t size)
{
	char const *asked = config_string("halo3.menu_background_map");
	short k;

	level[0] = 0;
	if (asked && asked[0] && strlen(asked) < H3FS_LEVEL_NAME && !strchr(asked, '\\') && !strchr(asked, '/') &&
		halo2_mode_multiplayer_map(asked) && halo2_mode_map_installed(asked))
	{
		snprintf(level, size, "%s", asked);
		return;
	}
	if (h3fs.last_played[0] && h3fs_is_open_air(h3fs.last_played) && halo2_mode_map_installed(h3fs.last_played))
	{
		snprintf(level, size, "%s", h3fs.last_played);
		return;
	}
	for (k = 0; k < (short)NUMBEROF(h3fs_levels); k++)
		if (halo2_mode_map_installed(h3fs_levels[k]))
		{
			snprintf(level, size, "%s", h3fs_levels[k]);
			return;
		}
}

/* the loaded scenario's level: its map file's name (the last part of its path), "" none */
static void h3fs_scenario_level(char *level, size_t size)
{
	char const *name = global_scenario_index != NONE ? tag_get_name(global_scenario_index) : NULL;
	char const *last = name ? strrchr(name, '\\') : NULL;

	snprintf(level, size, "%s", last ? last + 1 : name ? name : "");
}

/* (halo2_mode.c, as the main menu's map is asked for) the background level's path, NULL for this engine's own main
menu's map */
char const *h3_front_scene_map(void)
{
	static long asked_generation = -1;
	static char asked_last[H3FS_LEVEL_NAME], asked_background = -1;
	static char const *answer;
	int background;

	/* (Halo 3: ODST has no multiplayer level to put behind its menus: the plain backdrop) */
	if (!h3_front_ours() || halo3odst_mode_active() || (getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0]))
		return NULL;
	background = h3fs_background();
	/* (asked again only once a map has loaded since, the level last played or the setting changed: each ask looks
	in the maps folder) */
	if (asked_generation == (long)halo_map_generation && !strcmp(asked_last, h3fs.last_played) && asked_background == background)
		return answer;
	asked_generation = (long)halo_map_generation;
	snprintf(asked_last, sizeof(asked_last), "%s", h3fs.last_played);
	asked_background = (char)background;
	answer = NULL;
	h3fs.still_at = 0;
	if (background == 2)
	{
		h3fs.stills_shown = FALSE;
		return NULL;
	}
	/* (a return to the menus with the background level's stills taken: those shown, no level made - the level took 12
	to 22 s to make again at each return) */
	if (background == 0 && h3fs.still_count > 0)
	{
		if (!h3fs.stills_shown)
			platform_log("h3 front: the background %s's %d stills in its place: no level made", h3fs.stills_level, (int)h3fs.still_count);
		h3fs.stills_shown = TRUE;
		return NULL;
	}
	h3fs.stills_shown = FALSE;
	h3fs_pick(h3fs.level, sizeof(h3fs.level));
	if (!h3fs.level[0])
	{
		platform_log("h3 front: no open-air multiplayer level in the Halo 3 files: the plain backdrop");
		return NULL;
	}
	snprintf(h3fs.map, sizeof(h3fs.map), "levels\\multi\\%s\\%s", h3fs.level, h3fs.level);
	platform_log("h3 front: the background level %s", h3fs.map);
	answer = h3fs.map;
	return answer;
}

/* whether the background level is the scene up now: this engine's main menu, its map the level asked for */
boolean h3_front_scene_up(void)
{
	char level[H3FS_LEVEL_NAME + 8];

	if (!h3fs.level[0] || !main_menu_is_active() || !game_in_progress())
		return FALSE;
	h3fs_scenario_level(level, sizeof(level));
	return !_stricmp(level, h3fs.level);
}

/* (each frame) a multiplayer level played is remembered for the next background; the time of a game's last frame (how
long the menus took to come back is said with it: h3fs_returned) */
static void h3fs_remember_played(void)
{
	char level[H3FS_LEVEL_NAME + 8];

	if (main_menu_is_active() || !game_in_progress() || !game_engine_running())
		return;
	h3fs.game_left_at = system_milliseconds() | 1;
#if !defined(HALO_RELEASE)
	/* (tests: HALO_TEST_H3_FRONT_LEAVE=<ticks>: each game left that far in, as the pause menu's LEAVE GAME leaves it) */
	{
		static unsigned long left_generation = (unsigned long)-1;
		char const *ticks = getenv("HALO_TEST_H3_FRONT_LEAVE");

		if (ticks && atol(ticks) > 0 && (long)game_time_get() >= atol(ticks) && left_generation != halo_map_generation)
		{
			left_generation = halo_map_generation;
			platform_log("h3 front: test: the game left at tick %ld (HALO_TEST_H3_FRONT_LEAVE)", (long)game_time_get());
			network_game_client_local_player_quit(0);
		}
	}
#endif
	h3fs_scenario_level(level, sizeof(level));
	if (level[0] && strlen(level) < H3FS_LEVEL_NAME && _stricmp(level, h3fs.last_played) && halo2_mode_multiplayer_map(level))
		snprintf(h3fs.last_played, sizeof(h3fs.last_played), "%s", level);
}


/* (the front end shown again) how long after the game's last frame, and over what */
static void h3fs_returned(void)
{
	if (!h3fs.game_left_at)
		return;
	platform_log("h3 front: back in the menus %lu ms after the game's last frame, over %s", system_milliseconds() - h3fs.game_left_at,
		h3fs.stills_shown ? "the background's stills" : h3fs.map[0] && h3_front_scene_map() ? "the background level" : "the plain backdrop");
	h3fs.game_left_at = 0;
}

/* ---------- the shots */

static unsigned long h3fs_next(void)
{
	h3fs.random = h3fs.random * 1103515245UL + 12345UL;
	return (h3fs.random >> 8) & 0xFFFFFF;
}

static float h3fs_unit(void)
{
	return (float)h3fs_next() / (float)0x1000000;
}

/* where a line from a point meets the level or an object standing in it: its share of the way (1: nowhere). Invisible
surfaces - a level's ceilings and walls that keep the players in - are not in the way of a camera */
static float h3fs_ray(real_point3d const *from, float i, float j, float k)
{
	struct collision_result hit;
	real_vector3d out;

	out.i = i, out.j = j, out.k = k;
	if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_back_facing_surfaces_bit) |
		FLAG(_collision_test_ignore_invisible_surfaces_bit) |
		FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | _collision_test_objects_sight_blocking_flags,
		from, &out, NONE, &hit))
	{
		return hit.t;
	}
	return 1.0f;
}

/* how open a place is: the nearest of the level along the six sides, up to 4 x H3FS_CLEARANCE; 0 when there is no
ground under it within 300 units (outside the level) or a roof just over it */
static float h3fs_openness(real_point3d const *at)
{
	static float const sides[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	float reach = 4.0f * H3FS_CLEARANCE, least = reach;
	short k;

	if (h3fs_ray(at, 0.0f, 0.0f, -300.0f) >= 1.0f || (!h3fs.relaxed && h3fs_ray(at, 0.0f, 0.0f, 3.0f * H3FS_CLEARANCE) < 1.0f))
		return 0.0f;
	for (k = 0; k < 6; k++)
	{
		float t = h3fs_ray(at, sides[k][0] * reach, sides[k][1] * reach, sides[k][2] * reach);

		if (t * reach < least)
			least = t * reach;
	}
	return least;
}

/* whether one place sees another, nothing of the level between (the last unit left out: a target on the ground) */
static boolean h3fs_sees(real_point3d const *from, real_point3d const *to)
{
	float i = to->x - from->x, j = to->y - from->y, k = to->z - from->z;
	float length = sqrtf(i * i + j * j + k * k);

	return length <= 1.0f || h3fs_ray(from, i, j, k) >= 1.0f - 1.0f / length;
}

/* a shot's path checked: its two ends and its middle in the open, each seeing its target */
static boolean h3fs_shot_ok(struct h3fs_shot const *shot)
{
	real_point3d middle, look;

	middle.x = 0.5f * (shot->start.x + shot->end.x), middle.y = 0.5f * (shot->start.y + shot->end.y), middle.z = 0.5f * (shot->start.z + shot->end.z);
	look.x = 0.5f * (shot->look_start.x + shot->look_end.x), look.y = 0.5f * (shot->look_start.y + shot->look_end.y);
	look.z = 0.5f * (shot->look_start.z + shot->look_end.z);
	float clearance = h3fs.relaxed ? 0.6f * H3FS_CLEARANCE : H3FS_CLEARANCE;

	return h3fs_openness(&shot->start) >= clearance && h3fs_openness(&shot->end) >= clearance && h3fs_openness(&middle) >= clearance && h3fs_sees(&shot->start, &shot->look_start) && h3fs_sees(&shot->end, &shot->look_end) &&
		h3fs_sees(&middle, &look);
}

/* the scenario's own cutscene camera points (scnr 0x434: their names at 4, 32 characters), as shots - FALSE: none pass.
They are the level makers' own views, so they are not held to the sampled shots' room: a point is used where it is in
the level (ground under it, nothing of the level within 1 unit), not looking straight down (the overview cameras) and
its view not filled close up (no more than two of nine lines across it meeting the level within 6 units - a cutscene's
close-up of a character who is not here). A point followed by the next of its run (Last Resort's tour_1, tour_2...:
the same name but its last digits and letters, within 30 units) is a dolly from the one to the other, the view turning
from the one's to the other's; else the camera pushes 3 units forward along its own view */
enum
{
	H3FS_POINTS = 64,
	H3FS_POINT_NAME = 32,
};

static boolean h3fs_point_ok(real_point3d const *at, float yaw, float pitch)
{
	static float const sides[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
	short k, a, b, near_hits = 0;

	if (pitch < -1.2f || h3fs_ray(at, 0.0f, 0.0f, -300.0f) >= 1.0f)
		return FALSE;
	for (k = 0; k < 6; k++)
		if (h3fs_ray(at, sides[k][0], sides[k][1], sides[k][2]) < 1.0f)
			return FALSE;
	for (a = -1; a <= 1; a++)
		for (b = -1; b <= 1; b++)
		{
			float y2 = yaw + 0.42f * (float)a, p2 = pitch + 0.2f * (float)b;

			near_hits += h3fs_ray(at, 6.0f * cosf(p2) * cosf(y2), 6.0f * cosf(p2) * sinf(y2), 6.0f * sinf(p2)) < 1.0f;
		}
	return near_hits <= 2;
}

/* a point's name without its last digits and letters after an underscore (tour_12a: tour) */
static void h3fs_point_stem(char const *name, char *stem, size_t size)
{
	char const *last = strrchr(name, '_');

	snprintf(stem, size, "%.*s", last ? (int)(last - name) : (int)strlen(name), name);
}

static boolean h3fs_shots_from_points(void)
{
	char why[160];
	struct h3_cache *cache = h3_cache_open(h3_maps_directory_of(h3fs.level), h3fs.level, why, sizeof(why));
	long tag, count = 0, k, n, step, per_pass, read = 0;
	struct h3_cache_tag t;
	unsigned long points = 0;
	struct
	{
		char name[H3FS_POINT_NAME + 1];
		real_point3d at;
		float yaw, pitch;
		boolean ok;
	} point[H3FS_POINTS];

	if (!cache)
		return FALSE;
	if ((tag = h3_cache_find_tag(cache, 'scnr', NULL)) != NONE && h3_cache_tag_get(cache, tag, &t) && t.address &&
		h3_cache_block(cache, t.address + 0x434, 0x3C, &count, &points))
	{
		for (read = 0; read < count && read < H3FS_POINTS; read++)
		{
			unsigned long at = points + 0x3C * (unsigned long)read;
			float position[3];

			memset(point[read].name, 0, sizeof(point[read].name));
			if (!h3_cache_read(cache, at + 4, H3FS_POINT_NAME, point[read].name) || !h3_cache_read(cache, at + 0x24, 12, position))
				break;
			point[read].at.x = position[0], point[read].at.y = position[1], point[read].at.z = position[2];
			point[read].yaw = h3_cache_readf(cache, at + 0x30);
			point[read].pitch = h3_cache_readf(cache, at + 0x34);
			point[read].ok = h3fs_point_ok(&point[read].at, point[read].yaw, point[read].pitch);
		}
	}
	h3_cache_close(cache);
	/* (spread over the list: a level with many - Last Resort's 49 - has them along its cutscenes, one after another;
	every step-th first, then the ones one further on, and so on, each tried once) */
	step = read > H3FS_SHOTS ? read / H3FS_SHOTS : 1;
	per_pass = (read + step - 1) / step;
	for (n = 0; n < per_pass * step && h3fs.shot_count < H3FS_SHOTS; n++)
	{
		struct h3fs_shot shot;
		char stem[H3FS_POINT_NAME + 1], next_stem[H3FS_POINT_NAME + 1];
		float fi, fj, fk, di, dj, dk, d;

		k = (n % per_pass) * step + n / per_pass;
		if (k >= read || !point[k].ok)
			continue;
		fi = cosf(point[k].pitch) * cosf(point[k].yaw), fj = cosf(point[k].pitch) * sinf(point[k].yaw), fk = sinf(point[k].pitch);
		shot.start = point[k].at;
		shot.look_start.x = shot.start.x + 40.0f * fi, shot.look_start.y = shot.start.y + 40.0f * fj, shot.look_start.z = shot.start.z + 40.0f * fk;
		h3fs_point_stem(point[k].name, stem, sizeof(stem));
		next_stem[0] = 0;
		if (k + 1 < read)
			h3fs_point_stem(point[k + 1].name, next_stem, sizeof(next_stem));
		di = k + 1 < read ? point[k + 1].at.x - shot.start.x : 0.0f, dj = k + 1 < read ? point[k + 1].at.y - shot.start.y : 0.0f;
		dk = k + 1 < read ? point[k + 1].at.z - shot.start.z : 0.0f;
		d = sqrtf(di * di + dj * dj + dk * dk);
		if (k + 1 < read && point[k + 1].ok && stem[0] && !strcmp(stem, next_stem) && d > 2.0f && d < 30.0f &&
			h3fs_sees(&shot.start, &point[k + 1].at))
		{
			float gi = cosf(point[k + 1].pitch) * cosf(point[k + 1].yaw), gj = cosf(point[k + 1].pitch) * sinf(point[k + 1].yaw);
			float gk = sinf(point[k + 1].pitch);

			shot.end = point[k + 1].at;
			shot.look_end.x = shot.end.x + 40.0f * gi, shot.look_end.y = shot.end.y + 40.0f * gj, shot.look_end.z = shot.end.z + 40.0f * gk;
		}
		else
		{
			shot.end.x = shot.start.x + 3.0f * fi, shot.end.y = shot.start.y + 3.0f * fj, shot.end.z = shot.start.z + 3.0f * fk;
			shot.look_end.x = shot.end.x + 40.0f * fi, shot.look_end.y = shot.end.y + 40.0f * fj, shot.look_end.z = shot.end.z + 40.0f * fk;
		}
		shot.from_point = TRUE;
		h3fs.shots[h3fs.shot_count++] = shot;
		platform_log("h3 front: the background %s: shot %d from its camera point %s%s", h3fs.level, (int)h3fs.shot_count - 1,
			point[k].name, shot.end.x == point[(k + 1) % read].at.x && shot.end.y == point[(k + 1) % read].at.y ? " to the next" : "");
	}
	if (!h3fs.shot_count)
	{
		if (read)
			platform_log("h3 front: the background %s: none of its %ld cutscene camera points used", h3fs.level, read);
		return FALSE;
	}
	platform_log("h3 front: the background %s: %d shots from its %ld cutscene camera points", h3fs.level, (int)h3fs.shot_count, read);
	return TRUE;
}

/* shots chosen by sampling around the players' starting places */
static void h3fs_shots_sampled(void)
{
	struct scenario *scenario = global_scenario_get();
	struct tag_block *players = scenario ? &scenario->players : NULL;
	long count = players ? players->count : 0, n, k;
	struct
	{
		struct h3fs_shot shot;
		float score, azimuth;
		boolean taken;
	} candidates[H3FS_CANDIDATES];
	short candidate_count = 0, s;
	boolean close_pass = FALSE;
	float spread = 0.0f;
	real_point3d middle = { 0.0f, 0.0f, 0.0f };

	if (count <= 0)
		return;
	for (k = 0; k < count; k++)
	{
		struct player_starting_location const *at = TAG_BLOCK_GET_ELEMENT(players, k, struct player_starting_location);

		middle.x += at->position.x / (float)count, middle.y += at->position.y / (float)count, middle.z += at->position.z / (float)count;
	}
	for (k = 0; k < count; k++)
	{
		struct player_starting_location const *at = TAG_BLOCK_GET_ELEMENT(players, k, struct player_starting_location);
		float dx = at->position.x - middle.x, dy = at->position.y - middle.y, d = sqrtf(dx * dx + dy * dy);

		if (d > spread)
			spread = d;
	}
	for (n = 0; n < H3FS_CANDIDATES * 4 && candidate_count < H3FS_CANDIDATES; n++)
	{
		struct player_starting_location const *target = TAG_BLOCK_GET_ELEMENT(players, (long)(h3fs_next() % (unsigned long)count),
			struct player_starting_location);
		float azimuth = 6.2831853f * h3fs_unit(), elevation = (6.0f + (h3fs.relaxed ? 30.0f : 16.0f) * h3fs_unit()) * 0.01745329f;
		float distance = h3fs.near ? 15.0f + 25.0f * h3fs_unit() :
			30.0f + (spread > 30.0f ? (spread < 100.0f ? spread : 100.0f) - 30.0f : 0.0f) * h3fs_unit();
		float depth = 0.0f;
		short near_hits = 0, low_misses = 0;
		real_point3d camera, look;
		float openness, score;
		long seen = 0;

		look.x = target->position.x, look.y = target->position.y, look.z = target->position.z + 1.5f;
		camera.x = look.x + distance * cosf(elevation) * cosf(azimuth);
		camera.y = look.y + distance * cosf(elevation) * sinf(azimuth);
		camera.z = look.z + distance * sinf(elevation);
		if ((openness = h3fs_openness(&camera)) < (h3fs.relaxed ? 0.6f * H3FS_CLEARANCE : H3FS_CLEARANCE) || !h3fs_sees(&camera, &look))
			continue;
		/* (what the frame holds: nine lines across the view out to 200 units - a view filled by something nearer than
		half the way to its target, a cliff face or a wall, is not one; a deep view scores) */
		{
			float fi = look.x - camera.x, fj = look.y - camera.y, fk = look.z - camera.z;
			float yaw = atan2f(fj, fi), pitch = atan2f(fk, sqrtf(fi * fi + fj * fj));
			short a, b;

			for (a = -1; a <= 1; a++)
				for (b = -1; b <= 1; b++)
				{
					float y2 = yaw + 0.42f * (float)a, p2 = pitch + 0.2f * (float)b;
					float t = h3fs_ray(&camera, 200.0f * cosf(p2) * cosf(y2), 200.0f * cosf(p2) * sinf(y2), 200.0f * sinf(p2));

					depth += t / 9.0f;
					near_hits += 200.0f * t < 0.5f * distance;
					low_misses += b == -1 && t >= 1.0f;
				}
		}
		/* (nor one whose lower edge meets nothing within 200 units: the void or the fog around a level - Guardian's) */
		if (near_hits > (h3fs.relaxed ? 3 : 1) || low_misses > (h3fs.relaxed ? 2 : 1))
			continue;
		/* (the other starting places it sees in front of it: the level's play space in frame) */
		for (k = 0; k < count && k < 24; k++)
		{
			struct player_starting_location const *other = TAG_BLOCK_GET_ELEMENT(players, (k * count) / (count < 24 ? count : 24),
				struct player_starting_location);
			real_point3d o;
			float fi = look.x - camera.x, fj = look.y - camera.y, oi, oj;

			o.x = other->position.x, o.y = other->position.y, o.z = other->position.z + 1.5f;
			oi = o.x - camera.x, oj = o.y - camera.y;
			if (fi * oi + fj * oj > 0.6f * sqrtf((fi * fi + fj * fj) * (oi * oi + oj * oj)) && h3fs_sees(&camera, &o))
				seen++;
		}
		score = 0.5f * openness + 2.0f * (float)seen + 20.0f * depth - fabsf(elevation - 0.22f) * 10.0f;
		{
			struct h3fs_shot *shot = &candidates[candidate_count].shot;
			/* (the move, one of four by the sampling's numbers: a dolly across the view, a sixth of the distance, a
			little nearer at its end; a push in, a tenth of the way; a crane, rising a twelfth of the distance as it
			nears; a turn about the target, an eighth of the way round) */
			float side_i = -sinf(azimuth), side_j = cosf(azimuth), slide = distance / 6.0f, lean = 0.21f * distance;
			unsigned long move = h3fs_next() % 4;

			shot->start = camera, shot->end = camera;
			shot->from_point = FALSE;
			if (move == 0)
			{
				shot->start.x -= 0.5f * slide * side_i, shot->start.y -= 0.5f * slide * side_j;
				shot->end.x += 0.5f * slide * side_i - 0.05f * (camera.x - look.x);
				shot->end.y += 0.5f * slide * side_j - 0.05f * (camera.y - look.y);
				shot->end.z -= 0.05f * (camera.z - look.z);
			}
			else if (move == 1)
			{
				shot->end.x -= 0.1f * (camera.x - look.x), shot->end.y -= 0.1f * (camera.y - look.y);
				shot->end.z -= 0.1f * (camera.z - look.z);
			}
			else if (move == 2)
			{
				shot->start.z -= distance / 24.0f, shot->end.z += distance / 24.0f;
				shot->end.x -= 0.04f * (camera.x - look.x), shot->end.y -= 0.04f * (camera.y - look.y);
			}
			else
			{
				float horizontal = distance * cosf(elevation), turn = 0.3927f;

				shot->start.x = look.x + horizontal * cosf(azimuth - 0.5f * turn), shot->start.y = look.y + horizontal * sinf(azimuth - 0.5f * turn);
				shot->end.x = look.x + horizontal * cosf(azimuth + 0.5f * turn), shot->end.y = look.y + horizontal * sinf(azimuth + 0.5f * turn);
			}
			/* (the target a little right of the frame's middle - the menu's rows are at the left -: the view turned 12
			degrees to its left) */
			shot->look_start = look;
			shot->look_start.x -= lean * side_i, shot->look_start.y -= lean * side_j;
			shot->look_end = shot->look_start;
			if (move == 0)
				shot->look_end.x += 0.15f * slide * side_i, shot->look_end.y += 0.15f * slide * side_j;
		}
		candidates[candidate_count].score = score;
		candidates[candidate_count].azimuth = azimuth;
		candidates[candidate_count].taken = FALSE;
		candidate_count++;
	}
	/* (the best, each from a side of its own - the first six 50 degrees apart at least, the rest, and those the first
	six's spacing leaves out, 25 degrees - whose whole path passes) */
	for (s = h3fs.shot_count; s < H3FS_SHOTS; s++)
	{
		short best = NONE, c, t;
		float apart_least = s < 6 && !close_pass ? 0.87f : 0.44f;

		for (c = 0; c < candidate_count; c++)
		{
			boolean apart = TRUE;

			if (candidates[c].taken || (best != NONE && candidates[c].score <= candidates[best].score))
				continue;
			for (t = 0; t < candidate_count && apart; t++)
			{
				float d = fabsf(candidates[t].azimuth - candidates[c].azimuth);

				if (d > 3.14159265f)
					d = 6.2831853f - d;
				apart = !(candidates[t].taken && candidates[t].score > -1e29f && d < apart_least);
			}
			if (apart)
				best = c;
		}
		if (best == NONE && !close_pass && s < 6)
		{
			close_pass = TRUE;
			s--;
			continue;
		}
		if (best == NONE)
			break;
		candidates[best].taken = TRUE;
		if (h3fs_shot_ok(&candidates[best].shot))
			h3fs.shots[h3fs.shot_count++] = candidates[best].shot;
		else
		{
			candidates[best].score = -1e30f;
			s--;
		}
	}
	platform_log("h3 front: the background %s: %d shots chosen from %d open places about its %ld starting places", h3fs.level,
		(int)h3fs.shot_count, (int)candidate_count, count);
}

static void h3fs_shots_make(void)
{
	char const *name = h3fs.level;

	/* (the same shots each time: the sampling's numbers from the level's name) */
	for (h3fs.random = 2166136261UL; *name; name++)
		h3fs.random = (h3fs.random ^ (unsigned char)*name) * 16777619UL;
	h3fs.relaxed = h3fs.near = h3fs.near_tried = FALSE;
	h3fs.shot_count = 0;
	/* (the level's own camera points first; sampled shots after them, up to H3FS_SHOTS) */
	h3fs.from_points = h3fs_shots_from_points();
	if (h3fs.shot_count < H3FS_SHOTS)
		h3fs_shots_sampled();
	/* (fewer than four: the looser sampling's added - no roof check, 2.4 units' room, up to 36 degrees up) */
	if (h3fs.shot_count < 4)
	{
		h3fs.relaxed = TRUE;
		h3fs_shots_sampled();
		h3fs.relaxed = FALSE;
	}
	h3fs.shot = 0;
}

/* (h3_front_screens.inc) the black over the scene now, 0 to 1 */
static float h3fs_fade_now(void)
{
	return h3fs.fade;
}

/* where a shot's camera, and what it looks at, are at a share t of its path, eased in and out (a smoother step) */
static void h3fs_camera_place(struct h3fs_shot const *shot, float t, real_point3d *position, real_point3d *look)
{
	float eased = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);

	position->x = shot->start.x + eased * (shot->end.x - shot->start.x);
	position->y = shot->start.y + eased * (shot->end.y - shot->start.y);
	position->z = shot->start.z + eased * (shot->end.z - shot->start.z);
	look->x = shot->look_start.x + eased * (shot->look_end.x - shot->look_start.x);
	look->y = shot->look_start.y + eased * (shot->look_end.y - shot->look_start.y);
	look->z = shot->look_start.z + eased * (shot->look_end.z - shot->look_start.z);
}

/* the camera set at a share t of a shot's path */
static void h3fs_camera_on(struct h3fs_shot const *shot, float t)
{
	real_point3d position, look;
	real_vector3d forward, up, side;
	float length;

	h3fs_camera_place(shot, t, &position, &look);
	forward.i = look.x - position.x, forward.j = look.y - position.y, forward.k = look.z - position.z;
	length = sqrtf(forward.i * forward.i + forward.j * forward.j + forward.k * forward.k);
	if (length <= 0.0f)
		return;
	forward.i /= length, forward.j /= length, forward.k /= length;
	side.i = forward.j, side.j = -forward.i, side.k = 0.0f;
	up.i = side.j * forward.k - side.k * forward.j;
	up.j = side.k * forward.i - side.i * forward.k;
	up.k = side.i * forward.j - side.j * forward.i;
	length = sqrtf(up.i * up.i + up.j * up.j + up.k * up.k);
	if (length <= 0.0f)
		return;
	up.i /= length, up.j /= length, up.k /= length;
	if (up.k < 0.0f)
		up.i = -up.i, up.j = -up.j, up.k = -up.k;
	director_script_camera(TRUE);
	scripted_camera_set_camera_point_absolute(&position, &forward, &up, 60.0f * 0.01745329f, 0);
}

/* ---------- the stills

Each shot's frame, as the renderer drew it (without the menus over it: d3d8_gl.c's and d3d8_bgfx.inl's present read the
back buffer back when h3_front_frame_wanted says so), made smaller and kept for the run. Taken once the level is up,
the camera set on each shot's middle under the black the menus are drawn over, then the shots played as before. At
each return to the menus after that the stills are shown in the level's place (h3_front_scene_map: no level made),
each pushed in slowly and faded to the next as the shots are. Nothing is written anywhere. */

enum
{
	/* (the frames a camera is left on its shot before its frame is asked for - the first's longer, as the level's
	textures settle -, and the frames the taking may take at most) */
	H3FS_TAKE_FIRST_FRAMES = 30,
	H3FS_TAKE_FRAMES = 3,
	H3FS_TAKE_MOST = 240,
	/* (a still's height at most, in pixels: the overlay's picture is drawn from its art atlas's last 512 rows in a frame
	that also draws art - the difficulty icons -, so one this high is never made smaller there) */
	H3FS_STILL_HEIGHT = 512,
	/* (a still darker than this on average, 0 to 255, or with less detail - h3_front_frame_taken - is not shown, nor its
	shot: measured on MCC's files, the frames of Guardian's fog, of a sky, of the dark under Edge came to 1.2 to 3.3, the
	views kept to 3.7 and more, most 7 to 18) */
	H3FS_STILL_LIGHT_LEAST = 20,
};
#define H3FS_STILL_DETAIL_LEAST 3.5

static void h3fs_stills_forget(void)
{
	short k;

	/* (this engine's free halts on NULL) */
	for (k = 0; k < H3FS_SHOTS; k++)
	{
		if (h3fs.stills[k].pixels)
			free(h3fs.stills[k].pixels);
		h3fs.stills[k].pixels = NULL;
	}
	h3fs.still_count = 0;
	h3fs.stills_level[0] = 0;
}

/* (the level's shots made) its stills taken, unless they are */
static void h3fs_stills_begin(void)
{
	if (!_stricmp(h3fs.stills_level, h3fs.level) && h3fs.still_count >= h3fs.shot_count)
		return;
	h3fs_stills_forget();
	snprintf(h3fs.stills_level, sizeof(h3fs.stills_level), "%s", h3fs.level);
	h3fs.taking = h3fs.shot_count > 0 ? 1 : 0;
	h3fs.taking_frames = 0;
	h3fs.frame_wanted = FALSE;
}

/* (all taken) the shots whose stills came out dull left out, with their stills - unless all did */
static void h3fs_stills_keep_lively(void)
{
	short k, kept = 0;

	for (k = 0; k < h3fs.still_count; k++)
		kept += h3fs.stills[k].pixels && !h3fs.stills[k].dull;
	if (!kept || kept == h3fs.shot_count)
		return;
	for (k = 0, kept = 0; k < h3fs.shot_count; k++)
	{
		if (k < h3fs.still_count && h3fs.stills[k].pixels && !h3fs.stills[k].dull)
		{
			h3fs.shots[kept] = h3fs.shots[k];
			h3fs.stills[kept] = h3fs.stills[k];
			if (kept != k)
				h3fs.stills[k].pixels = NULL;
			kept++;
			continue;
		}
		if (k < h3fs.still_count && h3fs.stills[k].pixels)
			free(h3fs.stills[k].pixels);
		h3fs.stills[k].pixels = NULL;
	}
	platform_log("h3 front: the background %s: %d of its %d shots kept, the rest too dark or too plain", h3fs.level, (int)kept,
		(int)h3fs.shot_count);
	h3fs.shot_count = h3fs.still_count = kept;
}

/* (each frame, while they are taken) the camera on the shot being taken, its frame asked for; FALSE once all are */
static boolean h3fs_stills_take(unsigned long now)
{
	short k = (short)(h3fs.taking - 1);
	short settle = k == 0 ? H3FS_TAKE_FIRST_FRAMES : H3FS_TAKE_FRAMES;

	if (!h3fs.taking)
		return FALSE;
	h3fs.taking_frames++;
	if (k < h3fs.shot_count && h3fs.taking_frames > settle && !h3fs.frame_wanted && h3fs.stills[k].pixels)
		k++, h3fs.taking++, h3fs.taking_frames = 0, settle = H3FS_TAKE_FRAMES;
	if (k >= h3fs.shot_count || h3fs.taking_frames > H3FS_TAKE_MOST)
	{
		platform_log("h3 front: the background %s: %d of its %d shots' stills taken", h3fs.level, (int)h3fs.still_count,
			(int)h3fs.shot_count);
		h3fs_stills_keep_lively();
		/* (fewer than three left - a level whose far views are lost in its fog, Guardian's -: a nearer sampling's shots
		added, 15 to 40 units from their targets, and their stills taken too) */
		if (h3fs.shot_count < 3 && !h3fs.near_tried && h3fs.taking_frames <= H3FS_TAKE_MOST)
		{
			short before = h3fs.shot_count;

			h3fs.near = TRUE;
			h3fs_shots_sampled();
			h3fs.near = FALSE;
			h3fs.near_tried = TRUE;
			if (h3fs.shot_count > before)
			{
				h3fs.taking = (short)(before + 1);
				h3fs.taking_frames = 0;
				return TRUE;
			}
		}
		h3fs.taking = 0;
		h3fs.frame_wanted = FALSE;
		h3fs.shot = 0;
		h3fs.shot_at = now;
		return FALSE;
	}
	h3fs.fade = 1.0f;
	h3fs_camera_on(&h3fs.shots[k], 0.5f);
	if (h3fs.taking_frames == settle)
		h3fs.frame_wanted = TRUE;
	return TRUE;
}

/* (d3d8_gl.c's and d3d8_bgfx.inl's present) whether this frame's picture is wanted */
int h3_front_frame_wanted(void)
{
	return h3fs.frame_wanted;
}

/* (and the picture, its rows from the top: RGBA, or BGRA) kept as the still of the shot being taken, no more than
H3FS_STILL_HEIGHT high (each of its pixels the mean of those it covers) */
void h3_front_frame_taken(unsigned char const *pixels, long width, long height, int bgra)
{
	short k = (short)(h3fs.taking - 1);
	long out_width, out_height, x, y;
	unsigned char *out;

	h3fs.frame_wanted = FALSE;
	if (k < 0 || k >= H3FS_SHOTS || !pixels || width < 16 || height < 16)
		return;
	out_height = height > H3FS_STILL_HEIGHT ? H3FS_STILL_HEIGHT : height;
	out_width = (long)((double)width * (double)out_height / (double)height + 0.5);
	if (!(out = malloc((size_t)out_width * (size_t)out_height * 4)))
		return;
	for (y = 0; y < out_height; y++)
	{
		long y0 = y * height / out_height, y1 = (y + 1) * height / out_height;

		for (x = 0; x < out_width; x++)
		{
			long x0 = x * width / out_width, x1 = (x + 1) * width / out_width, sum[3] = { 0, 0, 0 }, n = 0, i, j;

			for (j = y0; j < y1; j++)
				for (i = x0; i < x1; i++)
				{
					unsigned char const *p = pixels + ((size_t)j * (size_t)width + (size_t)i) * 4;

					sum[0] += p[bgra ? 2 : 0], sum[1] += p[1], sum[2] += p[bgra ? 0 : 2], n++;
				}
			out[(y * out_width + x) * 4 + 0] = (unsigned char)(n ? sum[0] / n : 0);
			out[(y * out_width + x) * 4 + 1] = (unsigned char)(n ? sum[1] / n : 0);
			out[(y * out_width + x) * 4 + 2] = (unsigned char)(n ? sum[2] / n : 0);
			out[(y * out_width + x) * 4 + 3] = 0xFF;
		}
	}
	/* (how bright and how detailed it is: its mean light, and its mean change from a pixel to the one a 228th of its
	width on - a frame of fog, of a wall close up or of the void under a level has almost none) */
	{
		long step = out_width / 228 > 1 ? out_width / 228 : 1, n = 0;
		double light = 0.0, change = 0.0;

		for (y = 0; y < out_height; y += step)
			for (x = 0; x + step < out_width; x += step)
			{
				unsigned char const *p = out + (y * out_width + x) * 4, *q = p + step * 4;
				double a = 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2], b = 0.299 * q[0] + 0.587 * q[1] + 0.114 * q[2];

				light += a, change += a > b ? a - b : b - a, n++;
			}
		light /= n ? n : 1, change /= n ? n : 1;
		h3fs.stills[k].dull = light < H3FS_STILL_LIGHT_LEAST || change < H3FS_STILL_DETAIL_LEAST;
		platform_log("h3 front: the background %s's shot %d: light %.0f, detail %.1f%s", h3fs.level, (int)k, light, change,
			h3fs.stills[k].dull ? ": too dark or too plain to show" : "");
	}
	if (h3fs.stills[k].pixels)
		free(h3fs.stills[k].pixels);
	h3fs.stills[k].pixels = out;
	h3fs.stills[k].width = out_width;
	h3fs.stills[k].height = out_height;
	if (h3fs.still_count < k + 1)
		h3fs.still_count = (short)(k + 1);
#if !defined(HALO_RELEASE)
	/* (tests: HALO_TEST_H3_FRONT_STILLS=<folder>: each still written there as <level>-<shot>.ppm, this engine's frame) */
	{
		char const *folder = getenv("HALO_TEST_H3_FRONT_STILLS");
		char path[400];
		FILE *file;

		snprintf(path, sizeof(path), "%s/%s-%d.ppm", folder ? folder : "", h3fs.level, (int)k);
#pragma push_macro("fopen")
#undef fopen
		if (folder && folder[0] && (file = fopen(path, "wb")) != NULL)
#pragma pop_macro("fopen")
		{
			fprintf(file, "P6\n%ld %ld\n255\n", out_width, out_height);
			for (y = 0; y < out_width * out_height; y++)
				fwrite(out + y * 4, 1, 3, file);
			fclose(file);
		}
	}
#endif
}

/* (h3_front_screens.inc's backdrop, with no level up) the stills, in turn: each pushed in a little over a shot's time,
faded from and to black as the shots are; FALSE when there are none */
static boolean h3fs_stills_draw(float left, float right, unsigned long now)
{
#if defined(HALO_GAME_BROWSER)
	unsigned long into;
	float t, zoom, width, height, x, y, fade;
	short k;

	if (!h3fs.stills_shown || h3fs.still_count <= 0)
		return FALSE;
	/* (each return to the menus goes on from the next still) */
	if (!h3fs.still_at)
		h3fs.still_at = now | 1, h3fs.still = (short)((h3fs.still + 1) % h3fs.still_count);
	into = now - h3fs.still_at;
	if (h3fs_background() != 1 && into >= H3FS_SHOT_MS)
	{
		h3fs.still = (short)((h3fs.still + 1) % h3fs.still_count);
		h3fs.still_at = now | 1;
		into = 0;
	}
	k = h3fs.still;
	if (!h3fs.stills[k].pixels)
		return FALSE;
	t = h3fs_background() == 1 ? 0.0f : (float)into / (float)H3FS_SHOT_MS;
	t = t * t * (3.0f - 2.0f * t);
	/* (the picture over the whole window at its aspect, a little larger as it goes on, drifting to one side - the
	other with the next) */
	zoom = 1.0f + 0.06f * t;
	height = 480.0f * zoom;
	width = height * (float)h3fs.stills[k].width / (float)h3fs.stills[k].height;
	if (width < (right - left) * zoom)
	{
		width = (right - left) * zoom;
		height = width * (float)h3fs.stills[k].height / (float)h3fs.stills[k].width;
	}
	x = 0.5f * (left + right) - 0.5f * width + ((k & 1) ? -1.0f : 1.0f) * 0.25f * (width - (right - left)) * (2.0f * t - 1.0f);
	y = 240.0f - 0.5f * height;
	ui_overlay_picture(0x48334653 + k, h3fs.stills[k].pixels, (int)h3fs.stills[k].width, (int)h3fs.stills[k].height, x, y,
		width, height, 0xFFFFFFFFu);
	fade = h3fs_background() == 1 ? 0.0f : into < H3FS_FADE_MS ? 1.0f - (float)into / (float)H3FS_FADE_MS :
		into > H3FS_SHOT_MS - H3FS_FADE_MS ? (float)(into - (H3FS_SHOT_MS - H3FS_FADE_MS)) / (float)H3FS_FADE_MS : 0.0f;
	h3fs.fade = fade;
	return TRUE;
#else
	(void)left, (void)right, (void)now;
	return FALSE;
#endif
}

/* (each frame the front end is up over the background level) the camera on its shot */
static void h3fs_camera_update(unsigned long now)
{
	struct h3fs_shot const *shot;
	real_point3d position, look;
	float t, room;
	unsigned long into;
	boolean still = h3fs_background() == 1;

	if (h3fs.scenario != global_scenario_index || h3fs.generation != (long)halo_map_generation)
	{
		h3fs.scenario = global_scenario_index;
		h3fs.generation = (long)halo_map_generation;
		h3fs_shots_make();
		h3fs.shot_at = now;
		h3fs_stills_begin();
	}
	if (h3fs.shot_count <= 0)
	{
		h3fs.fade = 0.0f;
		return;
	}
	if (h3fs_stills_take(now))
		return;
	into = now - h3fs.shot_at;
	if (!still && into >= H3FS_SHOT_MS)
	{
		h3fs.shot = (short)((h3fs.shot + 1) % h3fs.shot_count);
		h3fs.shot_at = now;
		into = 0;
	}
	shot = &h3fs.shots[h3fs.shot];
	t = still ? 0.5f : (float)into / (float)H3FS_SHOT_MS;
	/* (the fades: from black as a shot begins, to black as it ends) */
	h3fs.fade = still ? 0.0f : into < H3FS_FADE_MS ? 1.0f - (float)into / (float)H3FS_FADE_MS :
		into > H3FS_SHOT_MS - H3FS_FADE_MS ? (float)(into - (H3FS_SHOT_MS - H3FS_FADE_MS)) / (float)H3FS_FADE_MS : 0.0f;
	/* (a camera come too near the level - a moving object, a door - cuts to the next shot, under black) */
	h3fs_camera_place(shot, t, &position, &look);
	h3fs.relaxed = TRUE;
	room = h3fs_openness(&position);
	h3fs.relaxed = FALSE;
	if (!still && room < (shot->from_point ? 0.5f : H3FS_SAFETY) && into > H3FS_FADE_MS && into < H3FS_SHOT_MS - H3FS_FADE_MS)
	{
		h3fs.shot_at = now - (H3FS_SHOT_MS - H3FS_FADE_MS);
		platform_log("h3 front: the background's shot %d came near the level: the next", (int)h3fs.shot);
	}
	h3fs_camera_on(shot, t);
}

/* ---------- the menus' sounds

Halo 3's front end's own sounds, which every Halo 3 level's map carries (sound\game_sfx\ui\...): played for the presses
as Halo 3's front end plays them - the cursor's up and down, its sideways (a value or a tab changed), A, B, the error's
(a row that refuses), the bumpers' (SETTINGS' tabs), and the party's when a player joins the lobby. While a Halo 3
level is up - the background, or a game's - each one's samples are copied once (h3_sound1_named_samples) and kept for
the run, so that they play the same over the stills, with no Halo 3 level loaded (h3_sound1_kept_play); until then
they play from the level (h3_sound1_play_named). Nothing is written anywhere. */

enum
{
	_h3fs_sound_cursor = 0,
	_h3fs_sound_cursor_side,
	_h3fs_sound_accept,
	_h3fs_sound_back,
	_h3fs_sound_error,
	_h3fs_sound_left_bumper,
	_h3fs_sound_right_bumper,
	_h3fs_sound_party_up,
	H3FS_SOUNDS
};

static char const *const h3fs_sound_names[H3FS_SOUNDS] =
{
	"sound\\game_sfx\\ui\\button_based_ui_sounds\\cursor_vertical",
	"sound\\game_sfx\\ui\\button_based_ui_sounds\\cursor_horzontal",
	"sound\\game_sfx\\ui\\button_based_ui_sounds\\a_button",
	"sound\\game_sfx\\ui\\button_based_ui_sounds\\b_button",
	"sound\\game_sfx\\ui\\error",
	"sound\\game_sfx\\ui\\button_based_ui_sounds\\bumpers\\left_bumper",
	"sound\\game_sfx\\ui\\button_based_ui_sounds\\bumpers\\right_bumper",
	"sound\\game_sfx\\ui\\button_based_ui_sounds\\party_up",
};

static struct
{
	short *pcm;
	unsigned long frames;
	int channels;
	long rate;
	float gain;
	/* (0 not kept yet, 1 kept, -1 not in the map) */
	signed char state;
} h3fs_sounds[H3FS_SOUNDS];

/* (each frame a Halo 3 level is up) the sounds' samples kept, those made by now */
static void h3fs_sounds_keep(void)
{
	static boolean said;
	short k, kept = 0;

	for (k = 0; k < H3FS_SOUNDS; k++)
	{
		if (!h3fs_sounds[k].state)
		{
			int got = h3_sound1_named_samples(h3fs_sound_names[k], &h3fs_sounds[k].pcm, &h3fs_sounds[k].frames,
				&h3fs_sounds[k].channels, &h3fs_sounds[k].rate, &h3fs_sounds[k].gain);

			if (got != 0)
				h3fs_sounds[k].state = got > 0 ? 1 : -1;
			if (got < 0 && h3_sound1_active())
				platform_log("h3 front: %s: not in the level's map (no sound)", h3fs_sound_names[k]);
			if (got < 0 && !h3_sound1_active())
				h3fs_sounds[k].state = 0;
		}
		kept += h3fs_sounds[k].state != 0;
	}
	if (!said && kept == H3FS_SOUNDS)
	{
		said = TRUE;
		for (k = 0, kept = 0; k < H3FS_SOUNDS; k++)
			kept += h3fs_sounds[k].state > 0;
		platform_log("h3 front: %d of the menus' %d sounds kept from the level up", (int)kept, (int)H3FS_SOUNDS);
	}
}

/* a menu sound played (h3_menu_basic.c, for a press) */
static void h3fs_sound(short which)
{
	static unsigned char said[H3FS_SOUNDS];
	boolean played = FALSE, kept;

	if (which < 0 || which >= H3FS_SOUNDS)
		return;
	kept = h3fs_sounds[which].state > 0;
	if (kept)
		played = h3_sound1_kept_play(h3fs_sounds[which].pcm, h3fs_sounds[which].frames, h3fs_sounds[which].channels,
			h3fs_sounds[which].rate, h3fs_sounds[which].gain);
	else if (h3_sound1_active())
		played = h3_sound1_play_named(h3fs_sound_names[which]) >= 0;
	/* (each one's first play, and whether it was the kept samples or the level's) */
	if (!said[which] || (kept && said[which] == 1))
	{
		said[which] = kept ? 2 : 1;
		platform_log("h3 front: %s %s%s", h3fs_sound_names[which] + 18, kept ? "played (kept)" : "played (the level's)",
			played ? "" : ": nothing played");
	}
}
