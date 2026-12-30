/* Not yet confirmed against the original game. The rule (1) here was
taken from Halo 2 decompilations; their citations are gone and each rule
is kept as it is until it is derived again from what can be observed -
the real game (MCC, or the H2EK's tag test run as a program) against
this port on the retail maps.
  (1)   the effect play distances: an impact effect (a projectile's material
        effects, not its detonations) is made within the always distance,
        not past the never distance, and between them only in a cluster
        visible last frame; no distances, no cluster or a cinematic playing:
        made. Observe: bullet impacts (10 and 50 units in the MCC maps) on a
        wall seen from 5, 30 and 60 units, and around a corner at 30, in
        MCC. */

/*
H2_PLAY_DISTANCE.C

(port) Halo 2's effect play distances, for a Halo 2 level's projectile
impacts. Halo 2's effect tag has an "always play distance" and a "never
play distance" (MCC cache 0x28 and 0x2C; the converter keeps them in this
engine's effect, h2_effects.c: unused00c[0] and [1]). Halo 2 asks (rule 1 above),
before it makes an effect whose creation data carries a collision (a
projectile's impact material effects - not its detonation effects):
- no definition, no collision, its location in no cluster, or a cinematic
  playing: made;
- either distance 0 ("does not have play distances set"): made;
- the nearest local observer camera (up to four) closer than the always
  play distance: made; farther than the never play distance: NOT made;
- between the two: made only when the impact's cluster is one the renderer
  found visible (render_visibility_collection's cluster bit vector, the last
  frame drawn).
In the MCC maps the bullet and plasma impacts have it (10 and 50 world
units); explosions, detonations and every other effect do not.

Here: the renderer notes its primary windows' visible clusters each frame
(h2_play_distance_note_visible: the union of the local players' windows -
Halo 2 keeps the last window's; with one window the same), and the tick
takes them once at objects_update's start (h2_play_distance_tick_begin);
no frame drawn yet, or another BSP's, counts as visible. HALO_H2_PLAY_DISTANCE=0: every
impact made, as before (re-read at @set). HALO_H2_PLAY_DISTANCE_LOG=1: a
line every 300 ticks with what the rule decided.
*/

/* ---------- headers */

#include "cseries.h"
#include "real_math.h"
#include "game/game.h"
#include "game/players.h"
#include "camera/observer.h"
#include "cutscene/cinematics.h"
#include "effects/effect_definitions.h"
#include "effects/particles.h"
#include "memory/data.h"
#include "physics/collisions.h"
#include "scenario/scenario.h"
#include "structures/structures.h"
#include "tag_files/tag_groups.h"
#include "h2_particle_styles.h"

#include <stdlib.h>
#include <string.h>

/* ---------- prototypes */

boolean h2_rules_level(void);
void platform_log(char const *format, ...);
boolean h2_play_distance_allows(long effect_definition_index, struct collision_result const *collision);
void h2_play_distance_note_visible(short local_player_index, unsigned long const *cluster_flags, long cluster_count);
void h2_play_distance_tick_begin(void);
boolean h2_effect_particle_in_distance(long const *mark, long const *distances, real_point3d const *point);
boolean h2_effect_emission(short shape, real_euler_angles2d const *angles, real radius, real cone_angle,
	real_vector3d *offset, real_vector3d *direction);
boolean h2_effect_marker_forward(char const *name, short count, char const *const *names, real_vector3d const *forwards,
	real_vector3d *forward);
void h2_projectile_surface_hit(long projectile_index, real_vector3d const *normal);
void h2_projectile_surface_normal(long projectile_index, real_vector3d *normal);
void h3_projectile_surface_normal(long projectile_index, real_vector3d *normal);
int h2_particle_rules(void);   /* (h2_particle_draw.c) */
boolean h3_level_direct_loaded(void);
boolean h3_effect_emission_place(short shape, real_euler_angles2d const *angles, real radius, real_vector3d *offset, real_vector3d *direction);
long h3_effect_gust_count(long const *wave, long count);

/* ---------- globals */

enum
{
	H2_PLAY_DISTANCE_LOG_TICKS = 300,
	H2_PLAY_DISTANCE_WINDOWS = 4,
};

/* (written by the renderer, read by the tick: each word is whole; a frame
half old is a frame the rule could have seen anyway) */
static struct
{
	short bsp_index[H2_PLAY_DISTANCE_WINDOWS];
	unsigned long frame[H2_PLAY_DISTANCE_WINDOWS];
	unsigned long flags[H2_PLAY_DISTANCE_WINDOWS][MAXIMUM_CLUSTERS_PER_STRUCTURE / LONG_BITS];
} visible = {{NONE, NONE, NONE, NONE}};

static struct
{
	long tick;
	unsigned long asked, unset, cinematic, near, visible, hidden, far;
} census = {NONE};

/* ---------- code */

static boolean play_distance_enabled(
	void)
{
	extern volatile unsigned long halo_settings_generation;
	static unsigned long settings_seen;
	static int enabled = -1;

	if (enabled < 0 || settings_seen != halo_settings_generation)
	{
		char const *setting = getenv("HALO_H2_PLAY_DISTANCE");

		settings_seen = halo_settings_generation;
		enabled = setting ? atoi(setting) != 0 : 1;
	}
	return enabled;
}

void h2_play_distance_note_visible(
	short local_player_index,
	unsigned long const *cluster_flags,
	long cluster_count)
{
	if (local_player_index < 0 || local_player_index >= H2_PLAY_DISTANCE_WINDOWS ||
		cluster_count <= 0 || cluster_count > MAXIMUM_CLUSTERS_PER_STRUCTURE)
		return;
	memcpy(visible.flags[local_player_index], cluster_flags, BIT_VECTOR_SIZE_IN_BYTES(cluster_count));
	visible.bsp_index[local_player_index] = global_structure_bsp_index_get();
	visible.frame[local_player_index]++;
}

/* (the tick's view of it, taken once at objects_update's start on the
tick's thread - h2_play_distance_tick_begin: every impact of a tick, a
parallel tick's speculated ones too, asks the same frame's clusters) */
static struct
{
	boolean any;
	unsigned long flags[MAXIMUM_CLUSTERS_PER_STRUCTURE / LONG_BITS];
	/* (the local observers' camera positions, taken with them) */
	short camera_count;
	real_point3d cameras[H2_PLAY_DISTANCE_WINDOWS];
} tick_visible;

void h2_play_distance_tick_begin(
	void)
{
	short bsp_index = global_structure_bsp_index_get();
	short window;
	long word;

	memset(&tick_visible, 0, sizeof(tick_visible));
	for (window = 0; window < H2_PLAY_DISTANCE_WINDOWS && window < local_player_count(); window++)
	{
		struct observer_result const *camera;

		if (local_player_get_player_index(window) == NONE || !(camera = observer_get_camera(window)))
			continue;
		tick_visible.cameras[tick_visible.camera_count++] = camera->position;
	}
	for (window = 0; window < H2_PLAY_DISTANCE_WINDOWS; window++)
	{
		if (!visible.frame[window] || visible.bsp_index[window] != bsp_index)
			continue;
		tick_visible.any = TRUE;
		for (word = 0; word < MAXIMUM_CLUSTERS_PER_STRUCTURE / LONG_BITS; word++)
			tick_visible.flags[word] |= visible.flags[window][word];
	}
}

static boolean play_distance_cluster_visible(
	short cluster_index)
{
	/* (nothing drawn of this BSP yet: visible) */
	return !tick_visible.any || BIT_VECTOR_TEST_FLAG(tick_visible.flags, cluster_index);
}

static void play_distance_census(
	void)
{
	static int log_enabled = -1;
	long now = game_time_get();

	if (log_enabled < 0)
		log_enabled = getenv("HALO_H2_PLAY_DISTANCE_LOG") != NULL;
	if (!log_enabled)
		return;
	if (census.tick == NONE || now < census.tick)
		census.tick = now;
	if (now - census.tick >= H2_PLAY_DISTANCE_LOG_TICKS)
	{
		platform_log("h2 play distance (%ld ticks to tick %ld): impacts %lu - no distances %lu, cinematic %lu, near %lu, "
			"visible %lu, NOT made: hidden %lu, far %lu",
			now - census.tick, now, census.asked, census.unset, census.cinematic, census.near, census.visible,
			census.hidden, census.far);
		memset(&census, 0, sizeof(census));
		census.tick = now;
	}
}

boolean h2_play_distance_allows(
	long effect_definition_index,
	struct collision_result const *collision)
{
	struct effect_definition const *definition;
	real always, never, nearest = REAL_MAX;
	short local_player_index, cluster_index;

	if (effect_definition_index == NONE || !collision || !play_distance_enabled() || !h2_rules_level())
		return TRUE;
	play_distance_census();
	census.asked++;
	cluster_index = collision->location.cluster_index;
	if (cluster_index == NONE || cluster_index < 0 || cluster_index >= MAXIMUM_CLUSTERS_PER_STRUCTURE)
		return TRUE;
	if (cinematic_in_progress())
	{
		census.cinematic++;
		return TRUE;
	}
	definition = (struct effect_definition const *)tag_get(EFFECT_DEFINITION_TAG, effect_definition_index);
	always = definition->unused00c[0];
	never = definition->unused00c[1];
	if (always == 0.0f || never == 0.0f)
	{
		census.unset++;
		return TRUE;
	}
	for (local_player_index = 0; local_player_index < tick_visible.camera_count; local_player_index++)
	{
		real distance_squared = distance_squared3d(&tick_visible.cameras[local_player_index], &collision->point);

		if (distance_squared < nearest)
			nearest = distance_squared;
	}
	if (always * always > nearest)
	{
		census.near++;
		return TRUE;
	}
	if (nearest > never * never)
	{
		census.far++;
		return FALSE;
	}
	if (play_distance_cluster_visible(cluster_index))
	{
		census.visible++;
		return TRUE;
	}
	census.hidden++;
	return FALSE;
}

/* whether a particle of a Halo 2 effect's emitter is made at point. Halo 2
multiplies an emitter's rate by its particle system's distance fade (0 to
its near distance, up to 1 over the near range, down to 0 over the range
before its far distance; Kirk's halo2-decompiled): here each
particle has the fade's chance of being made, the nearest local camera's.
mark and distances are the effect's particles entry's unused078 and
unused0d0: no mark (Halo CE's effects) or no far distance, always. The
draw is the local random seed's, as the particle's own */
/* an effect's particles entry marked as one generation's (h2_effects.c: a
looped Halo 3 beam's or light volume's sprite, made again each tick it
loops): as the first of a tick is made, those of the ticks before are let
go. Particles are made by the game's ticks and aged by the frames drawn, so
a life of about a tick left none, one or two ticks' sprites in a frame as
the frame rate went. The entry's particle is its own (h2_effects.c writes a
particle tag an emitter), so the particles of that tag are the entry's */
static void h2_effect_one_generation(
	long const *mark)
{
	enum { ENTRIES = 256 };
	static struct
	{
		long definition_index, tick;
	} seen[ENTRIES];
	static long seen_tick = NONE;
	long tick = game_time_get(), definition_index, particle_index, next;
	unsigned long slot;

	/* (the entry's particle reference at 0x54, its tag index at 0x60; the mark at 0x78) */
	memcpy(&definition_index, (char const *)mark - 0x18, sizeof(definition_index));
	if (definition_index == NONE)
		return;
	/* (another game: its ticks begin again, its tags are others) */
	if (seen_tick == NONE || tick < seen_tick)
		memset(seen, 0xFF, sizeof(seen));
	seen_tick = tick;
	slot = ((unsigned long)definition_index & 0xFFFF) % ENTRIES;
	if (seen[slot].definition_index == definition_index && seen[slot].tick == tick)
		return;
	seen[slot].definition_index = definition_index;
	seen[slot].tick = tick;
	for (particle_index = data_next_index(particle_data, NONE); particle_index != NONE; particle_index = next)
	{
		next = data_next_index(particle_data, particle_index);
		if (particle_get(particle_index)->definition_index == definition_index)
			particle_delete(particle_index);
	}
}

boolean h2_effect_particle_in_distance(
	long const *mark,
	long const *distances,
	real_point3d const *point)
{
	real range[4], nearest = REAL_MAX, distance, fade;
	short local_player_index;

	if ((unsigned long)mark[0] != H2_EFFECT_SHAPE_MARK)
		return TRUE;
	if (mark[2] & 1)
		h2_effect_one_generation(mark);
	memcpy(range, distances, sizeof(range));
	if (!(range[2] > 0.0f))
		return TRUE;
	for (local_player_index = 0; local_player_index < MAXIMUM_NUMBER_OF_LOCAL_PLAYERS; local_player_index++)
	{
		struct observer_result const *camera;

		if (local_player_get_player_index(local_player_index) == NONE)
			continue;
		camera = observer_get_camera(local_player_index);
		if (camera)
			nearest = MIN(nearest, distance_squared3d(&camera->position, point));
	}
	/* (no camera: nothing to thin for) */
	if (nearest == REAL_MAX)
		return TRUE;
	distance = square_root(nearest);
	if (distance <= range[0] || distance >= range[2])
		return FALSE;
	if (distance < range[0] + range[1])
		fade = (distance - range[0]) / range[1];
	else if (distance > range[2] - range[3])
		fade = (range[2] - distance) / range[3];
	else
		return TRUE;
	return real_seed_random_range(get_global_local_random_seed_address(), 0.0f, 1.0f) < fade;
}

/* where a Halo 2 emitter makes a particle and which way it flies, both in
its marker's space. The shape gives the two
together, in the emitter's own frame (x its direction, y left, z up):
- a sprayer: at the emitter itself, its radius unused, within its angle;
- a disc: on a ring across the direction, straight out from its centre;
- a globe: on a sphere, straight out; an implosion: straight in;
- a tube: on the ring, leaning out by the whole of its angle;
- a halo: anywhere on a sphere, within its angle;
- debris: over the disc, straight up;
- a line: along y, within its angle.
An impact's contour and area take the size of what was hit, which this
engine's effects do not carry: none, as Halo 2 without one. FALSE: a shape
placed as Halo CE's particles are. */
boolean h2_effect_emission(
	short shape,
	real_euler_angles2d const *angles,
	real radius,
	real cone_angle,
	real_vector3d *offset,
	real_vector3d *direction)
{
	unsigned long *seed = get_global_local_random_seed_address();
	real_vector3d place, way, forward, left, up;
	real around, off, y, z;

	if (shape < H2_EMISSION_SHAPE_SPRAYER || shape > H2_EMISSION_SHAPE_LINE)
		return FALSE;
	around = real_seed_random_range(seed, 0.0f, 2.0f * _pi);
	y = sine(around);
	z = cosine(around);
	off = shape == H2_EMISSION_SHAPE_TUBE || shape == H2_EMISSION_SHAPE_IMPACT_CONTOUR ? cone_angle :
		real_seed_random_range(seed, 0.0f, 1.0f) * cone_angle;
	set_real_vector3d(&place, 0.0f, 0.0f, 0.0f);
	set_real_vector3d(&way, cosine(off), y * sine(off), z * sine(off));

	switch (shape)
	{
	case H2_EMISSION_SHAPE_DISC:
		set_real_vector3d(&place, 0.0f, y * radius, z * radius);
		set_real_vector3d(&way, 0.0f, y, z);
		break;
	case H2_EMISSION_SHAPE_GLOBE:
		seed_random_direction3d(seed, &way);
		scale_vector3d(&way, radius, &place);
		break;
	case H2_EMISSION_SHAPE_IMPLODE:
		seed_random_direction3d(seed, &way);
		scale_vector3d(&way, radius, &place);
		scale_vector3d(&way, -1.0f, &way);
		break;
	case H2_EMISSION_SHAPE_TUBE:
		set_real_vector3d(&place, 0.0f, y * radius, z * radius);
		break;
	case H2_EMISSION_SHAPE_HALO:
		seed_random_direction3d(seed, &place);
		scale_vector3d(&place, radius, &place);
		break;
	case H2_EMISSION_SHAPE_DEBRIS:
		radius *= real_seed_random_range(seed, 0.0f, 1.0f);
		set_real_vector3d(&place, 0.0f, y * radius, z * radius);
		set_real_vector3d(&way, 0.0f, 0.0f, 1.0f);
		break;
	case H2_EMISSION_SHAPE_LINE:
		place.j = real_seed_random_range(seed, -radius, radius);
		break;
	}

	set_real_vector3d(&forward, cosine(angles->yaw) * cosine(angles->pitch), sine(angles->yaw) * cosine(angles->pitch), sine(angles->pitch));
	set_real_vector3d(&left, -sine(angles->yaw), cosine(angles->yaw), 0.0f);
	cross_product3d(&forward, &left, &up);
	offset->i = forward.i * place.i + left.i * place.j + up.i * place.k;
	offset->j = forward.j * place.i + left.j * place.j + up.j * place.k;
	offset->k = forward.k * place.i + left.k * place.j + up.k * place.k;
	direction->i = forward.i * way.i + left.i * way.j + up.i * way.k;
	direction->j = forward.j * way.i + left.j * way.j + up.j * way.k;
	direction->k = forward.k * way.i + left.k * way.j + up.k * way.k;
	return TRUE;
}

/* (a test's, HALO_H3_FX_EMIT_LOG=1) a line for each particle placed by its Halo 3 emitter's shape and for each event
counted from a gust's wave; at most 20000 lines */
static boolean h3_effect_emission_logging(
	void)
{
	static int wanted = -1;
	static long lines;

	if (wanted < 0)
		wanted = getenv("HALO_H3_FX_EMIT_LOG") && atoi(getenv("HALO_H3_FX_EMIT_LOG")) != 0;
	return wanted && lines++ < 20000;
}

/* where a Halo 3 emitter's shape makes a particle and which way it flies, in its marker's space (the emitter's frame
as h2_effect_emission's: x its direction, y left, z up). Halo 3's emitters name Halo 2's shapes; on a Halo 3 level this
engine placed every particle as Halo CE's are - any way out from the emitter by its radius, a ball. By shape:
- a disc: across the direction at the particle's own radius from the middle (a radius read between two ends fills the
  disc), flying straight out from the middle in the disc's plane (a rocket's ring of fiery smoke spreads over the
  ground; HALO_H3_FX_DISC_OUT=0: along the emitter's direction, as before);
- a tube: on the ring across the direction at the particle's radius, leaning out from the middle by the angle its way
  was drawn at within the emitter's angle (a hollow cone, as Halo 2's tube; the way's angle from the direction kept);
- a line: along y, anywhere within its radius each side; its way as drawn.
direction: in, the way drawn within the emitter's angle about its direction; out, the shape's.
HALO_H3_FX_SHAPES=0: every shape a ball, as before; 1: discs alone. FALSE: placed as before */
boolean h3_effect_emission_place(
	short shape,
	real_euler_angles2d const *angles,
	real radius,
	real_vector3d *offset,
	real_vector3d *direction)
{
	static int wanted = -1, outward = -1;
	unsigned long *seed = get_global_local_random_seed_address();
	real_vector3d place, way, forward, left, up;
	real around, along, across;

	if (wanted < 0)
	{
		char const *v = getenv("HALO_H3_FX_SHAPES");
		char const *o = getenv("HALO_H3_FX_DISC_OUT");

		wanted = v && *v ? atoi(v) : 2;
		outward = o && *o ? atoi(o) : 1;
	}
	if (wanted <= 0 || !h3_level_direct_loaded())
		return FALSE;
	if (shape != H2_EMISSION_SHAPE_DISC && !(wanted >= 2 && (shape == H2_EMISSION_SHAPE_TUBE || shape == H2_EMISSION_SHAPE_LINE)))
		return FALSE;
	set_real_vector3d(&forward, cosine(angles->yaw) * cosine(angles->pitch), sine(angles->yaw) * cosine(angles->pitch), sine(angles->pitch));
	set_real_vector3d(&left, -sine(angles->yaw), cosine(angles->yaw), 0.0f);
	cross_product3d(&forward, &left, &up);
	/* (the way as drawn, in the emitter's frame) */
	set_real_vector3d(&way, dot_product3d(direction, &forward), dot_product3d(direction, &left), dot_product3d(direction, &up));
	if (shape == H2_EMISSION_SHAPE_LINE)
		set_real_vector3d(&place, 0.0f, real_seed_random_range(seed, -radius, radius), 0.0f);
	else
	{
		around = real_seed_random_range(seed, 0.0f, 2.0f * _pi);
		set_real_vector3d(&place, 0.0f, sine(around) * radius, cosine(around) * radius);
		if (shape == H2_EMISSION_SHAPE_DISC && outward)
			set_real_vector3d(&way, 0.0f, sine(around), cosine(around));
		else if (shape == H2_EMISSION_SHAPE_TUBE)
		{
			along = way.i > 1.0f ? 1.0f : way.i < -1.0f ? -1.0f : way.i;
			across = square_root(1.0f - along * along);
			set_real_vector3d(&way, along, sine(around) * across, cosine(around) * across);
		}
	}
	offset->i = forward.i * place.i + left.i * place.j + up.i * place.k;
	offset->j = forward.j * place.i + left.j * place.j + up.j * place.k;
	offset->k = forward.k * place.i + left.k * place.j + up.k * place.k;
	direction->i = forward.i * way.i + left.i * way.j + up.i * way.k;
	direction->j = forward.j * way.i + left.j * way.j + up.j * way.k;
	direction->k = forward.k * way.i + left.k * way.j + up.k * way.k;
	if (h3_effect_emission_logging())
		platform_log("h3 effects: placed: tick %ld shape %d radius %.3f at %.3f %.3f %.3f of its emitter (along, left, up %.3f %.3f %.3f) way %.3f %.3f %.3f",
			(long)game_time_get(), (int)shape, radius, offset->i, offset->j, offset->k, place.i, place.j, place.k, way.i, way.j, way.k);
	return TRUE;
}

/* how many particles an event of a Halo 3 emitter makes when its rate is a wave of the game's time (the wave as
h2_effects.c wrote it beside the emitter's count: its frequency a second, its phase, and its two ends as fractions of
the count - a cosine from the first to the second and back). The count is the wave's peak's; under the wave's zero
nothing is made: paper along a street in gusts, none between them. A part of a particle is a chance of one (the
effects' own random numbers, no game state). On a Halo 3 level alone */
long h3_effect_gust_count(
	long const *wave,
	long count)
{
	real values[4], at, pieces;
	long whole;

	memcpy(values, wave, sizeof(values));
	if (!(values[0] > 0.0f) || count <= 0 || !h3_level_direct_loaded())
		return count;
	at = 0.5f - 0.5f * cosine(2.0f * _pi * (values[0] * (real)game_time_get() / (real)TICKS_PER_SECOND + values[1]));
	pieces = (real)count * (values[2] + (values[3] - values[2]) * at);
	if (!(pieces > 0.0f))
	{
		if (h3_effect_emission_logging())
			platform_log("h3 effects: gust: tick %ld count 0 of %ld (the wave at %.3f)", (long)game_time_get(), count, at);
		return 0;
	}
	whole = (long)pieces;
	if (real_seed_random_range(get_global_local_random_seed_address(), 0.0f, 1.0f) < pieces - (real)whole)
		whole++;
	if (h3_effect_emission_logging())
		platform_log("h3 effects: gust: tick %ld count %ld of %ld (the wave at %.3f)", (long)game_time_get(), whole < count ? whole : count, count, at);
	return whole < count ? whole : count;
}

/* the way of a marker a Halo 2 effect names and the effect's maker did not
give. Halo 2's impacts and detonations always have "up", the world's, and
"backward", against the projectile's way; this engine's have neither, and
took the first marker's: a grenade's blast, all of it at "up", went the way
the grenade lay, into the floor as often as not, where its particles are
not made. FALSE: another name, or no Halo 2 level */
boolean h2_effect_marker_forward(
	char const *name,
	short count,
	char const *const *names,
	real_vector3d const *forwards,
	real_vector3d *forward)
{
	short marker_index;

	if (!names || count < 1 || !h2_particle_rules())
		return FALSE;
	if (!strcmp(name, "up"))
	{
		*forward = *global_up3d;
		return TRUE;
	}
	if (strcmp(name, "backward"))
		return FALSE;
	/* (an impact's first is its surface's normal: the projectile's way is
	its "negative incident") */
	for (marker_index = count - 1; marker_index > 0 && strcmp(names[marker_index], "negative incident"); marker_index--)
		;
	scale_vector3d(&forwards[marker_index], -1.0f, forward);
	return TRUE;
}

/* the surface each projectile last hit, for its detonation's material
effect: "normal" there is that surface's, straight up before any (Halo 2
keeps it in the projectile). For effects alone: the newest hits, by slot */
static struct
{
	long projectile_index;
	real_vector3d normal;
} h2_surface_hits[256];

void h2_projectile_surface_hit(
	long projectile_index,
	real_vector3d const *normal)
{
	h2_surface_hits[projectile_index & 255].projectile_index = projectile_index;
	h2_surface_hits[projectile_index & 255].normal = *normal;
}

/* (a Halo 3 level's: the surface a projectile last hit, up when none - its detonation effect's "normal", where a
rocket's screen effect plays (its strength falls with the angle from that way: h3_frame.c); nothing on another level.
HALO_H3_DETONATION_NORMAL=0: the projectile's way, as before) */
void h3_projectile_surface_normal(
	long projectile_index,
	real_vector3d *normal)
{
	boolean halo3_mode_active(void);
	static int wanted = -1;

	if (wanted < 0)
		wanted = !getenv("HALO_H3_DETONATION_NORMAL") || atoi(getenv("HALO_H3_DETONATION_NORMAL")) != 0;
	if (!wanted || !halo3_mode_active())
		return;
	*normal = h2_surface_hits[projectile_index & 255].projectile_index == projectile_index ?
		h2_surface_hits[projectile_index & 255].normal : *global_up3d;
}

void h2_projectile_surface_normal(
	long projectile_index,
	real_vector3d *normal)
{
	if (!h2_particle_rules())
		return;
	*normal = h2_surface_hits[projectile_index & 255].projectile_index == projectile_index ?
		h2_surface_hits[projectile_index & 255].normal : *global_up3d;
}
