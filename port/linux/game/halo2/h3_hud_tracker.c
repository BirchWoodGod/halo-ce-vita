/*
H3_HUD_TRACKER.C

Halo 3's motion tracker contacts, drawn over the tracker of the map's own HUD
(h3_hud.c draws its disc, its range word and its ping from the HUD
definition; this file the blips, in place of this engine's motion sensor).

What is read (the chud globals, 'chgd', MCC's layout: Assembly's Halo 3
plugin's names, a reference): the first HUD globals' blip colours (self
0x24, enemy 0x28, neutral 0x2C, friend 0x30; h3_hud.c's dynamic colours 8 to
11) and its first curvature's sensor origin, sensor radius and blip radius
(0x18, 0x20, 0x24 of the curvature: h3_hud.c reads the first two); the
globals' own blip scales (medium 0x80, large 0x88) and the blip texture
(0x98, 'ui\chud\bitmaps\sensor_blips': its first sprite, a round dot).

Who shows: Halo 3's own rule (h3t_update below, from the decomp's motion sensor): a unit within the sensor's range
that moves at 1.05 times the globals' sneak speed or more (a player's; a crouched player's ground speed counted half, a
climb or fall a third; anything else at 0.03 wu/s), that fired its weapon a moment ago, or a teammate just spawned;
at most 20 of them, the nearest. A vehicle shows as one larger blip, in its gunner's color, else its driver's, or the
neutral one empty; the player himself (or his vehicle) at the middle in his own color, by the same rule. Where:
its place from the player along the ground, height left out, turned so his facing is up, out to the sensor's radius
at the sensor's range (25 meters in multiplayer, 8 world units in campaign); nothing beyond that.

How: a blip appears two updates after its unit is noticed, small, and grows
to its size over eight; follows its unit while noticed; then stays where it
was last and fades over eight updates as it spreads a third larger. Noticed
again while it fades, it is back the next update, small and growing in again.
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_spartan.h"
#include "h3_hud_parts.h"
#include "h3_hud_tracker.h"
#include "game/game.h"
#include "game/game_allegiance.h"
#include "game/game_engine.h"
#include "game/players.h"
#include "items/weapons.h"
#include "objects/objects.h"
#include "units/units.h"
#include "units/bipeds.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void platform_log(char const *format, ...);

enum
{
	H3T_UNITS = 128,
	/* (a blip is drawn this many updates after its unit is noticed) */
	H3T_DELAY = 2,
	/* (it grows to its size over these updates; fades over these) */
	H3T_GROW = 8,
	H3T_FADE = 8,
	/* (one that fired stays noticed this long after its last round) */
	H3T_FIRED = 9
};

/* the blip sprite's half width, in blip radii */
static float const h3t_sprite = 1.42f;

/* a unit the tracker follows: where it was at the last update, and its blip (NONE: none) */
struct h3t_unit
{
	long object_index;
	long checked;               /* (the update it was last looked at) */
	real_point3d last;          /* (its place then) */
	long shown_until;           /* (a teammate just spawned: shown whatever his speed until this update) */
	long noticed_first;         /* (the blip's: the first and last update its unit was noticed; NONE none) */
	long noticed_last;
	real_point3d position;      /* (the blip's place: its unit's while noticed) */
	short kind;                 /* (0 enemy, 1 friend, 2 neutral, 3 the player himself) */
	boolean large;
};

static struct
{
	struct h3t_unit units[H3T_UNITS];
	long unit_count;
	long update_time;
	long player_unit;
	unsigned long serial;
	boolean read;
	float medium_scale, large_scale, blip_radius;
	struct bitmap_data *blip;
	float blip_window[4];
} h3t;

static char const *h3t_setting_of(char const *value)
{
	return value && *value ? value : NULL;
}

/* (a setting's text is read from the environment once, and again when the
settings change, by the line that asks: HALO_ENV_TICK. The name is a string
literal) */
#define h3t_setting(name) h3t_setting_of(HALO_ENV_TICK("" name))

boolean h3_hud_tracker_enabled(void)
{
	char const *value = h3t_setting("HALO_H3_HUD_TRACKER");

	return !(value && atoi(value) == 0);
}

/* the tracker's range, world units: in multiplayer the trait's - 25 meters by default, times 0.328084 (a world unit 10
feet: update_user_properties, chud_motion_sensor.cpp:264) -; in campaign the 8.0 wu its sensor starts with
(chud_persistent_user_data_initialize, chud.cpp) */
static real h3t_range(void)
{
	return game_engine_running() ? 25.0f * 0.328084f : 8.0f;
}

/* the blip's look from the chud globals of the level's map (cache; NULL: none): its scales, its radius and its sprite */
static void h3t_read_from(struct h3_cache *cache)
{
	long tag = cache ? h3_cache_find_tag(cache, 'chgd', NULL) : NONE, count = 0, sequences_count = 0, sprites_count = 0;
	struct h3_cache_tag t;
	unsigned long bipeds = 0, curvatures = 0, sequences = 0, sprites = 0;

	h3t.read = TRUE;
	h3t.medium_scale = 1.0f;
	h3t.large_scale = 1.8f;
	h3t.blip_radius = 4.0f;
	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t))
		return;
	if (h3_cache_readf(cache, t.address + 0x80) > 0.1f && h3_cache_readf(cache, t.address + 0x80) < 10.0f)
		h3t.medium_scale = h3_cache_readf(cache, t.address + 0x80);
	if (h3_cache_readf(cache, t.address + 0x88) > 0.1f && h3_cache_readf(cache, t.address + 0x88) < 10.0f)
		h3t.large_scale = h3_cache_readf(cache, t.address + 0x88);
	if (h3_cache_block(cache, t.address, 0x1C8, &count, &bipeds) && count > 0 &&
		h3_cache_block(cache, bipeds + 0x74, 0x64, &count, &curvatures) && count > 0 &&
		h3_cache_readf(cache, curvatures + 0x24) > 0.5f && h3_cache_readf(cache, curvatures + 0x24) < 40.0f)
		h3t.blip_radius = h3_cache_readf(cache, curvatures + 0x24);
	tag = h3_cache_reference(cache, t.address + 0x98);
	if (tag != NONE && h3_cache_tag_get(cache, tag, &t) &&
		h3_cache_block(cache, t.address + 0x54, 0x40, &sequences_count, &sequences) && sequences_count > 0 &&
		h3_cache_block(cache, sequences + 0x34, 0x20, &sprites_count, &sprites) && sprites_count > 0)
	{
		unsigned char *pixels = NULL;
		unsigned long width = 0, height = 0;
		float rect[4];

		rect[0] = h3_cache_readf(cache, sprites + 8);
		rect[1] = h3_cache_readf(cache, sprites + 0xC);
		rect[2] = h3_cache_readf(cache, sprites + 0x10);
		rect[3] = h3_cache_readf(cache, sprites + 0x14);
		h3_bitmaps_read_rgba(cache, &tag, 1, &pixels, &width, &height);
		if (pixels && width >= 4 && height >= 4 && !(width & (width - 1)) && !(height & (height - 1)) &&
			rect[0] >= 0.0f && rect[1] <= 1.0f && rect[0] < rect[1] && rect[2] >= 0.0f && rect[3] <= 1.0f && rect[2] < rect[3])
		{
			/* (BGRA, its colour white and its coverage - the brightest of its channels, drawn additive on black - its alpha) */
			unsigned char *bgra = malloc((size_t)width * height * 4);
			unsigned long k;

			if (bgra)
			{
				for (k = 0; k < width * height; k++)
				{
					unsigned char const *p = pixels + 4 * k;
					unsigned char cover = MAX(MAX(p[0], p[1]), p[2]);

					bgra[4 * k] = bgra[4 * k + 1] = bgra[4 * k + 2] = 255;
					bgra[4 * k + 3] = (unsigned char)((unsigned)cover * p[3] / 255);
				}
				h3t.blip = h3_hud_parts_texture_new((long)width, (long)height, bgra);
				free(bgra);
				memcpy(h3t.blip_window, rect, sizeof(rect));
			}
		}
		if (pixels)
			h3_bitmap_free(pixels);
	}
	platform_log("h3 hud tracker: blip radius %.1f, scales %.2f %.2f, sprite %s (%.3f..%.3f, %.3f..%.3f)", h3t.blip_radius, h3t.medium_scale,
		h3t.large_scale, h3t.blip ? "read" : "not read (a plain dot)", h3t.blip_window[0], h3t.blip_window[1], h3t.blip_window[2], h3t.blip_window[3]);
}

/* (the map opened for the read is closed after it: left open, each level of a run kept its map's file and tables, and
an Xbox 360 map's translated tags, for good) */
static void h3t_read(void)
{
	struct h3_cache *cache = h3_hud_parts_cache();

	h3t_read_from(cache);
	h3_cache_close(cache);
}

static struct h3t_unit *h3t_unit_of(long object_index, long now)
{
	long k, oldest = NONE;

	for (k = 0; k < h3t.unit_count; k++)
		if (h3t.units[k].object_index == object_index)
			return &h3t.units[k];
	if (h3t.unit_count < H3T_UNITS)
		k = h3t.unit_count++;
	else
	{
		/* (full: the one looked at longest ago gives its place) */
		for (k = 0; k < H3T_UNITS; k++)
			if (oldest == NONE || h3t.units[k].checked < h3t.units[oldest].checked)
				oldest = k;
		k = oldest;
	}
	memset(&h3t.units[k], 0, sizeof(h3t.units[k]));
	h3t.units[k].object_index = object_index;
	h3t.units[k].checked = NONE;
	h3t.units[k].noticed_first = h3t.units[k].noticed_last = NONE;
	(void)now;
	return &h3t.units[k];
}

/* the team a unit plays for: a vehicle's, its driver's or gunner's (NONE: empty) */
static short h3t_team(long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);

	if (object_get_type(unit_index) == _object_type_vehicle)
	{
		long seat = unit->unit.gunner_object_index != NONE ? unit->unit.gunner_object_index : unit->unit.driver_object_index;

		return seat != NONE && unit_try_and_get(seat) ? unit_get(seat)->object.owner_team_index : NONE;
	}
	return unit->object.owner_team_index;
}

/* the last update the unit's weapon fired (NONE never) */
static long h3t_fired(long unit_index)
{
	struct unit_datum *unit = unit_get(unit_index);
	long weapon_index;

	if (unit->unit.current_weapon_index < 0 || unit->unit.current_weapon_index >= MAXIMUM_WEAPONS_PER_UNIT)
		return NONE;
	weapon_index = unit->unit.weapon_object_indices[unit->unit.current_weapon_index];
	if (weapon_index == NONE || !object_try_and_get_and_verify_type(weapon_index, _object_mask_weapon))
		return NONE;
	return weapon_get(weapon_index)->weapon.game_time_last_fired;
}

/* Halo 3's motion sensor (c_chud_motion_sensor, tu/interfacelibxbox/chud_motion_sensor.cpp, Aaron Summers' Halo 3 decomp
at f0728e3): who it tracks and who of those shows.
- Tracked (update_tracked_entities, :296; object_should_be_tracked, :338): a unit within the tracking distance across
  the ground from the player's head - 10 wu in campaign (chud_persistent_user_data_initialize), in multiplayer the
  trait's range in meters times 0.328084 rounded up to a whole world unit (update_user_properties, :264; the trait
  stack is not read here yet: the default 25 m) -, friend or foe by the sensor's mode ("normal": both; the other
  modes come with the traits). At most 20 (new_tracked_entity, :385, gives the farthest one's place to a new one).
- Shown (entity_create_blip, :630): within the sensor's range across the ground (8.0 wu in campaign, the trait's range
  - 25 m, 8.2 wu - in multiplayer), not dead, and moving (object_velocity_exceeds_threshold, :475: its speed with
  the vertical counted 0.33, a crouched player's ground speed counted half, at least 1.05 times the globals' sneak
  forward speed for a player's unit and 0.03 wu/s for anything else - no smoothing) or busy (its weapon fired: retail's
  dual_error_ticks, which this engine has not, so the 9 updates after its last round as before) or new: a teammate
  just spawned in a team game shows for a second whatever its speed (new_tracked_entity's delay, game_tick_rate()).
- Its color (object_get_blip_type, :201): a vehicle's gunner's team first, then its driver's; empty, neutral.
Not ported: the spawned teammate's extra "spawn" blip every 6 ticks (shape 3), the noise maker's blips, the sensor's
history of 10 contacts - the drawing keeps the measured appear, grow and fade below */
enum { H3T_TRACKED = 20 };

static real h3t_tracking_distance(void)
{
	return game_engine_running() ? (real)(long)(ceilf(h3t_range()) + 0.5f) : 10.0f;
}

/* the speed a unit's blip needs (object_velocity_exceeds_threshold): TRUE moving */
static boolean h3t_moving(long index, struct unit_datum const *unit)
{
	real_vector3d const *v = &unit->object.translational_velocity;
	real vi = v->i * (real)TICKS_PER_SECOND, vj = v->j * (real)TICKS_PER_SECOND, vk = v->k * (real)TICKS_PER_SECOND * 0.33f, speed;
	real h3_gameplay_sneak_forward(void);
	real sneak = h3_gameplay_sneak_forward();

	if (unit->unit.player_index != NONE && object_get_type(index) == _object_type_biped &&
		((struct biped_datum const *)unit)->biped.crouch > 0.5f)
	{
		vi *= 0.5f, vj *= 0.5f;
	}
	speed = sqrtf(vi * vi + vj * vj + vk * vk);
	if (unit->unit.player_index != NONE)
		return sneak > 0.0f ? speed >= 1.05f * sneak : speed >= 1.0f;
	return speed >= 0.03f;
}

/* one update of the units: who is tracked, and who of them is noticed */
static void h3t_update(long player_unit, long now)
{
	short own_team = unit_get(player_unit)->object.owner_team_index;
	long own_vehicle = unit_get(player_unit)->object.parent_object_index, k, tracked = 0;
	struct object_iterator iterator;
	real_point3d head;
	real tracking = h3t_tracking_distance();
	struct { long slot; real distance; } near[H3T_TRACKED];

	unit_get_camera_position(player_unit, &head);
	object_iterator_new(&iterator, _object_mask_unit, TRUE);
	while (object_iterator_next(&iterator))
	{
		long index = iterator.index, fired;
		struct unit_datum *unit = unit_try_and_get(index);
		struct h3t_unit *u;
		real_point3d center;
		real radius, dx, dy, distance;
		boolean vehicle, noticed, first;
		short team;

		if (!unit || TEST_FLAG(unit->object.damage_flags, _object_dead_bit))
			continue;
		vehicle = object_get_type(index) == _object_type_vehicle;
		/* (one in a seat shows as his vehicle) */
		if (!vehicle && unit->object.parent_object_index != NONE)
			continue;
		object_get_bounding_sphere(index, &center, &radius);
		u = h3t_unit_of(index, now);
		first = u->checked == NONE;
		u->checked = now;
		u->last = center;
		dx = center.x - head.x, dy = center.y - head.y;
		distance = dx * dx + dy * dy;
		if (!(distance < tracking * tracking) && index != player_unit && index != own_vehicle)
			continue;
		team = h3t_team(index);
		noticed = h3t_moving(index, unit);
		fired = vehicle ? NONE : h3t_fired(index);
		if (fired != NONE && now - fired >= 0 && now - fired <= H3T_FIRED)
			noticed = TRUE;
		/* (a teammate just spawned: a second, whatever his speed) */
		if (first && now > TICKS_PER_SECOND && game_engine_running() && game_engine_has_teams() && unit->unit.player_index != NONE &&
			team != NONE && !game_team_is_enemy(team, own_team))
		{
			u->shown_until = now + TICKS_PER_SECOND;
		}
		if (u->shown_until > now)
			noticed = TRUE;
		if (!noticed)
			continue;
		/* (at most 20: the farthest gives its place) */
		if (index != player_unit && index != own_vehicle)
		{
			long slot = (long)(u - h3t.units), farthest = NONE, j;

			if (tracked < H3T_TRACKED)
			{
				near[tracked].slot = slot, near[tracked].distance = distance;
				tracked++;
			}
			else
			{
				for (j = 0; j < H3T_TRACKED; j++)
					if (farthest == NONE || near[j].distance > near[farthest].distance)
						farthest = j;
				if (near[farthest].distance <= distance)
					continue;
				h3t.units[near[farthest].slot].noticed_last = now - H3T_DELAY - H3T_FADE;
				near[farthest].slot = slot, near[farthest].distance = distance;
			}
		}
		/* (noticed again: while its blip still fades, back the next update, small and growing in again where it is;
		after it faded, a new blip) */
		if (u->noticed_first != NONE && now - u->noticed_last > 1 && now - u->noticed_last < H3T_DELAY + H3T_FADE)
			u->noticed_first = now - H3T_DELAY + 1;
		else if (u->noticed_first == NONE || now - u->noticed_last > 1)
			u->noticed_first = now;
		u->noticed_last = now;
		u->position = center;
		u->large = vehicle;
		/* (the player himself, or the vehicle he is in: his own colour) */
		u->kind = index == player_unit || index == own_vehicle ? 3 : team == NONE ? 2 : game_team_is_enemy(team, own_team) ? 0 : 1;
	}
	/* (those gone from the world: their blips fade where they were) */
	for (k = 0; k < h3t.unit_count; k++)
		if (h3t.units[k].checked != now && h3t.units[k].noticed_last != NONE && now - h3t.units[k].noticed_last > H3T_DELAY + H3T_FADE)
			h3t.units[k].noticed_first = h3t.units[k].noticed_last = NONE;
	h3t.update_time = now;
	h3t.player_unit = player_unit;
}

boolean h3_hud_tracker_draw(short local_player_index, float alpha)
{
	long player_index = local_player_get_player_index(local_player_index), unit_index, k, now;
	float center[2], radius;
	real_point3d eye;
	real yaw, range = h3t_range(), forward[2], left[2];

	if (!h3_hud_tracker_enabled() || !h3_hud_parts_ready())
		return FALSE;
	if (h3t.serial != h3_hud_parts_serial())
	{
		if (h3t.blip)
			h3_hud_parts_texture_free(h3t.blip);
		memset(&h3t, 0, sizeof(h3t));
		h3t.update_time = NONE;
		h3t.serial = h3_hud_parts_serial();
	}
	if (!h3t.read)
		h3t_read();
	if (player_index == NONE || (unit_index = player_get(player_index)->unit_index) == NONE || !unit_try_and_get(unit_index))
		return TRUE;
	now = game_time_get();
	if (h3t.update_time != now || h3t.player_unit != unit_index)
		h3t_update(unit_index, now);
	h3_hud_parts_sensor(center, &radius);
	unit_get_camera_position(unit_index, &eye);
	yaw = player_control_get_facing_angles(local_player_index)->yaw;
	forward[0] = cosf(yaw), forward[1] = sinf(yaw);
	left[0] = -sinf(yaw), left[1] = cosf(yaw);
	for (k = 0; k < h3t.unit_count; k++)
	{
		struct h3t_unit const *u = &h3t.units[k];
		real dx, dy, f, l;
		float x, y, size, fade = 1.0f, grow = 1.0f, a, corners[4][2];
		float const *rgb;
		long shown, faded;
		pixel32 color;

		if (u->noticed_first == NONE || now - u->noticed_first < H3T_DELAY)
			continue;
		shown = now - u->noticed_first - H3T_DELAY;
		faded = now - u->noticed_last - H3T_DELAY;
		if (faded >= H3T_FADE)
			continue;
		dx = u->position.x - eye.x, dy = u->position.y - eye.y;
		if (dx * dx + dy * dy > range * range)
			continue;
		f = dx * forward[0] + dy * forward[1];
		l = dx * left[0] + dy * left[1];
		/* (its size coming in: two thirds growing to the whole over eight updates) */
		if (shown < H3T_GROW)
			grow = 0.67f + 0.33f * (float)shown / (float)H3T_GROW;
		/* (fading: down a half cosine over eight updates, a third larger at the end) */
		if (faded > 0)
		{
			fade = 0.5f + 0.5f * cosf(3.1415927f * (float)faded / (float)H3T_FADE);
			grow *= 1.0f + 0.3f * (float)faded / (float)H3T_FADE;
		}
		/* (the original's blips sit 0.85 units left of and 0.64 under the point the rule gives, measured) */
		x = center[0] - l * radius / range - 0.85f;
		y = center[1] - f * radius / range + 0.64f;
		size = h3t_sprite * h3t.blip_radius * (u->large ? h3t.large_scale : h3t.medium_scale) * grow;
		rgb = h3_hud_parts_global_color(u->kind == 0 ? 9 : u->kind == 1 ? 11 : u->kind == 3 ? 8 : 10);
		a = alpha * fade;
		color = ((pixel32)(255.0f * a + 0.5f) << 24) | ((pixel32)(255.0f * h3_hud_parts_encode(rgb[0]) + 0.5f) << 16) |
			((pixel32)(255.0f * h3_hud_parts_encode(rgb[1]) + 0.5f) << 8) | (pixel32)(255.0f * h3_hud_parts_encode(rgb[2]) + 0.5f);
		/* (the sprite flat - a dot - about its point on the curve) */
		h3_hud_parts_point(x, y, TRUE, &x, &y);
		size *= h3_hud_parts_scale();
		corners[0][0] = x - size, corners[0][1] = y - size;
		corners[1][0] = x + size, corners[1][1] = y - size;
		corners[2][0] = x + size, corners[2][1] = y + size;
		corners[3][0] = x - size, corners[3][1] = y + size;
		h3_hud_parts_quad(h3t.blip, (float const (*)[2])corners, h3t.blip_window[0], h3t.blip_window[2], h3t.blip_window[1],
			h3t.blip_window[3], color, FALSE);
	}
	return TRUE;
}
