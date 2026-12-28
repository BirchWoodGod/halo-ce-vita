/*
H3_FRONT_SCENE.INC

The background of Chupathingy's own Halo 3 front end (h3_front_screens.inc,
included by halo2/h3_menu_basic.c): a multiplayer level of the player's own
Halo 3 files, loaded as this engine's main menu loads its map - the shell
level halo2_mode.c already loads when there is no ui.map (no player made in
it, no game variant run; every return to the menus comes back to it) - and
seen through a camera of our own, high over the level's middle, turning
slowly about it.

- Which level ([halo3] menu_background_map, else the one last played): one
  of the open-air levels below, where its map is in the files in use. A
  level that is enclosed (The Pit, Foundry, Epitaph...) would show its roof.
- The camera's path from the level itself, once it is loaded: the middle and
  the spread of its players' starting places (the made scenario's players
  block - Halo 3's spawn points), the camera at 0.85 of the spread from the
  middle and above the highest of them by 0.8 of it (22 at least: cliffs and
  towers stand well above where players start), looking down; brought in
  where the level stands in its way at that height; one turn in
  H3FS_TURN_MS. "still": held at its first place.
- [halo3] menu_background: "level" (the default), "still", "plain" (no
  level: this engine's main menu's own map stays under our backdrop).

Nothing of the level is changed: it is loaded and drawn as any.
*/

#include <math.h>

extern unsigned long halo_map_generation;
void scripted_camera_set_camera_point_absolute(real_point3d const *position, real_vector3d const *forward, real_vector3d const *up,
	real field_of_view, word transition_time);

enum
{
	/* (one turn of the camera about the level's middle) */
	H3FS_TURN_MS = 240000,
	H3FS_LEVEL_NAME = 40,
};

/* the open-air levels, in the order one is picked when none was played: Halo 3's own maps first, then the map packs'.
Valhalla first: wide open, its middle seen from above. Guardian's spawn points sit close around its towers, which
fill the view. (The level is made again at each return to the menus, 14 to 22 s on its own thread for either) */
static char const *const h3fs_levels[] =
{
	"riverworld", "deadlock", "snowbound", "guardian", "chill", "isolation", "zanzibar", "shrine",
	"sidewinder", "spacecamp", "docks", "ghosttown", "s3d_edge", "s3d_waterfall", "construct",
};

static struct
{
	char last_played[H3FS_LEVEL_NAME];
	char level[H3FS_LEVEL_NAME];
	char map[128];
	/* the camera's path, read from the level once it is up (scenario: the one read) */
	long scenario;
	long generation;
	boolean path_known;
	real_point3d middle;
	float radius, height;
	/* (how far out the camera is now, a share of its path's: eased in where the level stands between it and the middle) */
	float reach;
	/* (how far above its path the camera is risen: where something of the level stands between it and the middle - a
	bridge, a tower's top -, it rises slowly until the middle is seen, and comes back down as slowly once it is) */
	float lift;
	unsigned long since;
	boolean logged;
} h3fs = { "", "", "", NONE, -1, FALSE };

/* [halo3] menu_background: 0 level, 1 still, 2 plain */
static int h3fs_background(void)
{
	char const *value = config_string("halo3.menu_background");

	if (value && !strcmp(value, "plain"))
		return 2;
	if (value && !strcmp(value, "still"))
		return 1;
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

	if (!h3_front_ours() || (getenv("HALO_DEDICATED") && getenv("HALO_DEDICATED")[0]))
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
	if (background == 2)
		return NULL;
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

/* (each frame) a multiplayer level played is remembered for the next background */
static void h3fs_remember_played(void)
{
	char level[H3FS_LEVEL_NAME + 8];

	if (main_menu_is_active() || !game_in_progress() || !game_engine_running())
		return;
	h3fs_scenario_level(level, sizeof(level));
	if (level[0] && strlen(level) < H3FS_LEVEL_NAME && _stricmp(level, h3fs.last_played) && halo2_mode_multiplayer_map(level))
		snprintf(h3fs.last_played, sizeof(h3fs.last_played), "%s", level);
}

/* the camera's path from the level's players' starting places; FALSE: none (the camera left as it is) */
static boolean h3fs_path_read(void)
{
	struct scenario *scenario = global_scenario_get();
	struct tag_block *players = scenario ? &scenario->players : NULL;
	float low[3] = { 1e30f, 1e30f, 1e30f }, high[3] = { -1e30f, -1e30f, -1e30f }, sum[3] = { 0.0f, 0.0f, 0.0f };
	long k, count = players ? players->count : 0;

	if (count <= 0)
		return FALSE;
	for (k = 0; k < count; k++)
	{
		struct player_starting_location const *at = TAG_BLOCK_GET_ELEMENT(players, k, struct player_starting_location);
		float p[3];
		int c;

		p[0] = at->position.x, p[1] = at->position.y, p[2] = at->position.z;
		for (c = 0; c < 3; c++)
		{
			sum[c] += p[c];
			if (p[c] < low[c])
				low[c] = p[c];
			if (p[c] > high[c])
				high[c] = p[c];
		}
	}
	h3fs.middle.x = sum[0] / (float)count;
	h3fs.middle.y = sum[1] / (float)count;
	h3fs.middle.z = sum[2] / (float)count;
	h3fs.radius = 0.5f * sqrtf((high[0] - low[0]) * (high[0] - low[0]) + (high[1] - low[1]) * (high[1] - low[1]));
	if (h3fs.radius < 8.0f)
		h3fs.radius = 8.0f;
	/* (high over the highest starting place: a level's cliffs and towers stand well above where its players start) */
	h3fs.height = high[2] + (0.8f * h3fs.radius > 22.0f ? 0.8f * h3fs.radius : 22.0f);
	h3fs.reach = 1.0f;
	h3fs.lift = 0.0f;
	platform_log("h3 front: the background %s: %ld starting places, middle %.1f %.1f %.1f, the camera %.1f out and at %.1f",
		h3fs.level, count, h3fs.middle.x, h3fs.middle.y, h3fs.middle.z, 0.85f * h3fs.radius, h3fs.height);
	return TRUE;
}

/* (each frame the front end is up over the background level) the camera placed on its path */
static void h3fs_camera_update(unsigned long now)
{
	real_point3d position;
	real_vector3d forward, up, side;
	float angle, length;

	if (h3fs.scenario != global_scenario_index || h3fs.generation != (long)halo_map_generation)
	{
		h3fs.scenario = global_scenario_index;
		h3fs.generation = (long)halo_map_generation;
		h3fs.path_known = h3fs_path_read();
		h3fs.since = now;
	}
	if (!h3fs.path_known)
		return;
	angle = h3fs_background() == 1 ? 0.0f : 6.2831853f * (float)((now - h3fs.since) % H3FS_TURN_MS) / (float)H3FS_TURN_MS;
	position.x = h3fs.middle.x + 0.85f * h3fs.radius * cosf(angle);
	position.y = h3fs.middle.y + 0.85f * h3fs.radius * sinf(angle);
	position.z = h3fs.height + h3fs.lift;
	/* (the camera never inside the level: where the level line out to it - from over the middle at the camera's own
	height - meets the level or an object standing in it - a tower, a cliff -, the camera comes in to just short of it, at
	once, and back out slowly as the way clears. Tested at its height, not from the middle below: a valley's own slopes
	would pull it down to the ground) */
	{
		struct collision_result hit;
		real_point3d from;
		real_vector3d out;
		float wanted = 1.0f, ease = h3fs_background() == 1 ? 1.0f : 0.03f;

		from.x = h3fs.middle.x, from.y = h3fs.middle.y, from.z = position.z;
		out.i = position.x - from.x, out.j = position.y - from.y, out.k = position.z - from.z;
		if (collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_back_facing_surfaces_bit) |
			FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | _collision_test_objects_sight_blocking_flags,
			&from, &out, NONE, &hit))
		{
			float length = sqrtf(out.i * out.i + out.j * out.j + out.k * out.k);

			wanted = hit.t - (length > 0.0f ? 3.0f / length : 0.0f);
			if (wanted < 0.25f)
				wanted = 0.25f;
		}
		/* (in at once - never through a wall -, back out slowly) */
		if (wanted < h3fs.reach)
			h3fs.reach = wanted;
		else
			h3fs.reach += ease * (wanted - h3fs.reach);
		position.x = from.x + h3fs.reach * out.i;
		position.y = from.y + h3fs.reach * out.j;
		position.z = from.z + h3fs.reach * out.k;
		/* (the view to the middle: blocked in its nearer two thirds, the camera rises; clear, it comes down) */
		{
			real_point3d to;
			real_vector3d view;
			boolean blocked;

			to.x = h3fs.middle.x, to.y = h3fs.middle.y, to.z = h3fs.middle.z + 3.0f;
			view.i = to.x - position.x, view.j = to.y - position.y, view.k = to.z - position.z;
			blocked = collision_test_vector(FLAG(_collision_test_front_facing_surfaces_bit) | FLAG(_collision_test_back_facing_surfaces_bit) |
				FLAG(_collision_test_structure_bit) | FLAG(_collision_test_objects_bit) | _collision_test_objects_sight_blocking_flags,
				&position, &view, NONE, &hit) && hit.t < 0.66f;
			if (blocked && h3fs.lift < 0.8f * h3fs.radius)
				h3fs.lift += (h3fs_background() == 1 ? 0.05f : 0.004f) * h3fs.radius;
			else if (!blocked && h3fs.lift > 0.0f)
				h3fs.lift -= 0.001f * h3fs.radius;
			if (h3fs.lift < 0.0f)
				h3fs.lift = 0.0f;
		}
	}
	forward.i = h3fs.middle.x - position.x;
	forward.j = h3fs.middle.y - position.y;
	forward.k = h3fs.middle.z - position.z;
	length = sqrtf(forward.i * forward.i + forward.j * forward.j + forward.k * forward.k);
	if (length <= 0.0f)
		return;
	forward.i /= length, forward.j /= length, forward.k /= length;
	/* (up: square to forward, in its vertical plane) */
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
	scripted_camera_set_camera_point_absolute(&position, &forward, &up, 70.0f * 0.01745329f, 0);
	if (!h3fs.logged)
	{
		h3fs.logged = TRUE;
		platform_log("h3 front: the background's camera at %.1f %.1f %.1f", position.x, position.y, position.z);
	}
}
