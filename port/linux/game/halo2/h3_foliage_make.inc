/*
H3_FOLIAGE_MAKE.INC (included by h3_level.c before its decorators) - a Halo 3 level's decorators kept for
drawing (h3_foliage.h; the layout and rules as measured on the original game).

At the make (decorators_find, decorators_add - every make: the level's, a part's): every decorator set of the BSP
(no name list, no triangle budget, no thinning, not baked into the level), each set's model's variants (one mesh, a
subpart a variant: an unindexed strip, made triangles), its texture (the texture store's: read at the retail map's size and
format), and every cluster's decorator groups' placements (16 bytes each): position (three 16-bit steps from
the group's minimum), variant, orientation (a quaternion of four bytes, not of unit length: its squared length is the
placement's size), its baked light (three colour bytes and a shared exponent: 2^((e - 127) / 4) x RGB / 255). Kept
in a slot of the BSP's, sorted by set, variant and group, so that a visible group's placements of one variant are one
run of the slot's placements. (Earlier, the exponent was read as a size, the colour
bytes as B G R and the light taken from the lightmap under each placement)

Each frame (h3_foliage_level_frame, from h3_foliage.c): the slot of the BSP in, its groups culled - by the view's
planes, and by distance: a group is skipped whole when its sphere lies past its set's cut-off, 1.274 x end fade (measured) -
their runs merged, handed to the GL side (h3_foliage_gl.inc), a draw a set's variant's run.

Switches: HALO_H3_FOLIAGE_ROUND1=0 (the older baked decorators), HALO_H3_FOLIAGE_LOG=1 (the sets and groups read, each
second's counts: groups, placements, draws), HALO_H3_FOLIAGE_DEBUG=n (1 light, 2 albedo, 3 fade),
HALO_H3_FOLIAGE_DUMP=1 (the placements' bytes' statistics per set: the layout check), HALO_H3_FOLIAGE_FADE_FACTOR=x
(1.274), HALO_H3_FOLIAGE_FRONT_CW=0|1 (one-sided sets' outward winding), HALO_H3_FOLIAGE_WIND=0 (the "wind" sets
still, as before).

The wind (foliage_wind_find, foliage_wind_frame): the BSP's wind tag's direction and speed by game time, and its bend,
oscillation and frequency at that speed, handed to the draw each frame for the sets whose render shader is "wind";
the other sets never move. Drawing only: no game state.
*/

#include "h3_foliage.h"

/* a group of a slot: its set, its placements' runs (one a variant), its bounds */
struct foliage_group
{
	short set;
	long first[H3_FOLIAGE_MAXIMUM_VARIANTS], count[H3_FOLIAGE_MAXIMUM_VARIANTS];
	long placements;
	float centre[3], radius;
};

/* a BSP's wind (the scenario's structure BSP's wind tag, else the globals' default): direction (degrees) and speed
(miles an hour) by game time; bend, oscillation and frequency by the speed (0 at no wind, 1 at 200 miles an hour); the
gust size (world units) and the gust noise (the texture store's, NONE none) */
struct foliage_wind
{
	boolean read;
	struct h3fxt_function direction, speed, bend, oscillation, frequency;
	float gust_size;
	long noise;
};

/* a BSP's decorators */
struct foliage_slot
{
	boolean ready;
	unsigned long generation;
	int set_count;
	struct halo_h3_foliage_set sets[H3_FOLIAGE_MAXIMUM_SETS];
	long tex4[H3_FOLIAGE_MAXIMUM_SETS];         /* (the store's texture, NONE none) */
	char names[H3_FOLIAGE_MAXIMUM_SETS][32];
	float cutoff[H3_FOLIAGE_MAXIMUM_SETS];      /* (1.274 x end fade) */
	float mesh_radius[H3_FOLIAGE_MAXIMUM_SETS];
	float *vertices;
	long vertex_count;
	float *instances;
	long instance_count;
	float *light;
	unsigned long light_serial;
	struct foliage_group *groups;
	long group_count;
	struct foliage_wind wind;
	/* (the frame's: the gust noise carried along the wind so far, and the game time it was carried to) */
	float wind_scroll[2], wind_seconds;
	boolean wind_started;
};

static struct
{
	pthread_mutex_t lock;
	boolean lock_made;
	struct foliage_slot slot[H3_FOLIAGE_SLOTS];
	unsigned long generation;
	long single_slot;                           /* (a level not in parts: its BSP's slot) */
	/* (the frame's) */
	struct halo_h3_foliage_draw *draws;
	long draw_capacity;
	double log_time;
	long log_frames;
	double sum_groups, sum_placements, sum_draws, sum_us;
	unsigned long long worst_us;
} foliage = { .single_slot = 0 };

/* (the make's: its sets as decorators_find found them - one make at a time: a level's make joins the parts' worker first) */
struct foliage_set_make
{
	long tex4;
	unsigned char fields[0x80];
	boolean fields_read;
};
static struct foliage_set_make *foliage_make_sets;
static struct foliage_wind foliage_make_wind;

/* whether the "wind" sets sway (HALO_H3_FOLIAGE_WIND=0: every set still, as before) */
H3_ALIGN static boolean foliage_wind_wanted(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = !getenv("HALO_H3_FOLIAGE_WIND") || atoi(getenv("HALO_H3_FOLIAGE_WIND")) != 0;
	return wanted != 0;
}

/* the wind of the BSP being made: the scenario's structure BSP entry of it (0x6C each, the block at 0x18 in MCC's
maps and 0x14 in the 360's, its BSP's reference first, its wind's at 0x58), else the globals' default wind - the layout as
Assembly's plugins give it, the values checked against the maps (Valhalla: direction 270..180, speed 5..10, bend
0..10, oscillation 0.1..9, frequency 0.05..12, gust size 30). A wind tag: five functions (data alone, 0x14 apart from
0), the gust size 0x64, the gust noise bitmap 0x68 */
H3_ALIGN static void foliage_wind_find(struct build *build)
{
	struct h3_cache *cache = build->cache;
	struct foliage_wind *w = &foliage_make_wind;
	struct h3_cache_tag scenario, t;
	long count = 0, i, wind = NONE, noise;
	unsigned long entries = 0;
	boolean found = FALSE;

	memset(w, 0, sizeof(*w));
	w->noise = NONE;
	if (!foliage_wind_wanted())
		return;
	if (h3_cache_tag_get(cache, h3_cache_find_tag(cache, 'scnr', NULL), &scenario))
	{
		/* (the block's place differs between the file sets: the one whose first entry starts with a structure BSP's
		reference) */
		static const unsigned long places[] = { 0x18, 0x14 };
		int k;

		for (k = 0; k < 2 && !found; k++)
		{
			if (!h3_cache_block(cache, scenario.address + places[k], 0x6C, &count, &entries) || count < 1 || count > 64 ||
				h3_cache_read32(cache, entries) != 'sbsp')
			{
				continue;
			}
			for (i = 0; i < count && !found; i++)
			{
				unsigned long entry = entries + 0x6C * (unsigned long)i;

				if (h3_cache_tag_get(cache, h3_cache_reference(cache, entry), &t) && t.address == build->sbsp)
				{
					wind = h3_cache_reference(cache, entry + 0x58);
					found = TRUE;
				}
			}
		}
	}
	if (wind == NONE || !h3_cache_tag_get(cache, wind, &t) || t.group_tag != 'wind')
		wind = h3_cache_find_tag(cache, 'wind', "globals\\default_wind");
	if (wind == NONE)
		wind = h3_cache_find_tag(cache, 'wind', NULL);
	if (wind == NONE || !h3_cache_tag_get(cache, wind, &t) || t.group_tag != 'wind' || !t.address)
		return;
	h3fxt_function_data(cache, t.address + 0x0, &w->direction);
	h3fxt_function_data(cache, t.address + 0x14, &w->speed);
	h3fxt_function_data(cache, t.address + 0x28, &w->bend);
	h3fxt_function_data(cache, t.address + 0x3C, &w->oscillation);
	h3fxt_function_data(cache, t.address + 0x50, &w->frequency);
	w->gust_size = h3_cache_readf(cache, t.address + 0x64);
	if (!(w->gust_size > 0.01f) || w->gust_size > 10000.0f)
		w->gust_size = 1.0f;
	noise = h3_cache_reference(cache, t.address + 0x68);
	if (noise != NONE)
		w->noise = h3t4_texture(build, noise, FALSE);
	w->read = w->speed.present && w->bend.present;
	platform_log("h3 foliage: wind %s (%s): direction type %d %.1f..%.1f, speed type %d %.2f..%.2f, bend %.2f..%.2f, oscillation %.2f..%.2f, "
		"frequency %.2f..%.2f, gust size %.1f, noise %s", h3_cache_tag_name(cache, wind), found ? "the structure BSP's" : "no structure BSP entry found",
		(int)w->direction.type, w->direction.minimum,
		w->direction.maximum, (int)w->speed.type, w->speed.minimum, w->speed.maximum, w->bend.minimum, w->bend.maximum, w->oscillation.minimum,
		w->oscillation.maximum, w->frequency.minimum, w->frequency.maximum, w->gust_size,
		noise != NONE ? h3_cache_tag_name(cache, noise) : "none");
	{
		struct h3fxt_function const *f[2] = { &w->direction, &w->speed };
		int k;

		for (k = 0; k < 2; k++)
		{
			unsigned int word = 0;

			if (f[k]->type != 3 || f[k]->word_count < 5)
				continue;
			memcpy(&word, &f[k]->words[0], 4);
			platform_log("h3 foliage: wind %s periodic kind %u frequency %.4f phase %.4f levels %.3f..%.3f", k ? "speed" : "direction",
				f[k]->little ? word & 0xFF : (word >> 24) & 0xFF, f[k]->words[1], f[k]->words[2], f[k]->words[3], f[k]->words[4]);
		}
	}
}

/* the engine's periodic tables take 25.6 entries a unit of time, their generator 28 units over the 1024 entries (Halo
CE's time x 0.7); Halo 3's input is the generator's own: a time of x reaches the table's entry 1024 x / 28 */
#define FOLIAGE_WIND_TABLE_TIME (40.0f / 28.0f)

/* whether the wind's periodic functions take the engine's tables (HALO_H3_FOLIAGE_WIND_WANDER, default on) */
H3_ALIGN static boolean foliage_wind_wander(void)
{
	static int on = -1;

	if (on < 0)
		on = !getenv("HALO_H3_FOLIAGE_WIND_WANDER") || atoi(getenv("HALO_H3_FOLIAGE_WIND_WANDER")) != 0;
	return on != 0;
}

/* a wind function's value at x (a tag's function, its data alone): from its least to its most by
- 0: x itself (the frequency's);
- 1: a constant (the default wind's direction and speed);
- 8: its curve at x (the bend's, the oscillation's);
- 3, periodic, x seconds: the engine's periodic function of its kind (its first byte) at x times its frequency plus its
  phase, between its two levels. The maps' direction and speed are "wander" (kind 10): the engine's fixed wander table
  (math/periodic_functions.c: products and sums of cosines of its input, 28 units a turn), not a random walk.
  Measured on the original (Valhalla, 46 frames over 27 s, the bend vector of the decorator wind program): with the
  tag's own direction function (wander, 0.05 a second, phase 0, 270 to 180) the direction follows this table within
  0.04 degrees on every frame, and the bend's length rises with the tag's speed function (wander, 0.25 a second, 5 to
  10) on all 46. Table read at Halo CE's pace instead (40 units a turn): 14 degrees off.
  HALO_H3_FOLIAGE_WIND_WANDER=0: a cosine of the function's own frequency, as before */
H3_ALIGN static float foliage_wind_value(struct h3fxt_function const *f, float x)
{
	float v = 0.0f;

	if (!f->present)
		return 0.0f;
	switch (f->type)
	{
		case 0:
			v = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
			break;
		case 8:
		{
			struct h3fxt_function g = *f;

			g.input = 0, g.range = 0, g.ranged = FALSE;
			v = h3fxt_fraction(&g, &x, 1, 0, 0);
			break;
		}
		case 3:
		{
			unsigned int kind, word;

			if (f->word_count < 5)
				break;
			memcpy(&word, &f->words[0], 4);
			kind = f->little ? word & 0xFF : (word >> 24) & 0xFF;
			if (kind == 0)
				v = 1.0f;
			else if (kind == 1)
				v = 0.0f;
			else if (foliage_wind_wander() && kind < 12)
				v = (float)periodic_function_evaluate((short)kind, (x * f->words[1] + f->words[2]) * FOLIAGE_WIND_TABLE_TIME);
			else
				v = 0.5f - 0.5f * cosf(6.2831853f * (x * f->words[1] + f->words[2]));
			v = f->words[3] + (f->words[4] - f->words[3]) * v;
			break;
		}
		default:
			break;
	}
	return f->minimum + (f->maximum - f->minimum) * v;
}

/* the frame's wind for the slot's "wind" sets, as the original's decorator wind program takes it (two constants: the
gust noise's offset and repeat, the bend vector and the noise's amount):
- the direction counts degrees from world +y toward +x, as a compass from north (Valhalla's 270..180 bends its grass
  toward -x, -y). Measured: the original's bend vector over 46 frames of Valhalla follows the tag's direction function
  this way within 0.04 degrees (the other sense, from +x toward +y, keeps 180..270 within itself but misses by 14);
- the speed (miles an hour) read as world units a second (a mile an hour 0.14667 of them), over 200, is the input of
  the bend and oscillation curves - both curves give the same input on every frame measured;
- the bend vector is the bend curve's value along the direction; the oscillation curve's value is how far the gust
  noise moves a vertex (the program adds the noise times it to the bend);
- the gust noise travels along the direction at 3.15 x the speed in world units (measured: 3.15 +- 0.03 over 38
  frames of Valhalla, its speed 5.9..9.5 miles an hour), over the gust size.
The frequency curve is not used by the decorator program; nor is the phase (it is kept for the shader's slot).
Measured on the referee (Valhalla, 46 frames over 27 s). Drawing only: no game state */
H3_ALIGN static void foliage_wind_frame(struct foliage_slot *s, struct h3_foliage_view const *view, struct halo_h3_foliage_frame *frame)
{
	struct foliage_wind const *w = &s->wind;
	float degrees, speed, x, bend, radians, way[2], dt, travel;
	boolean measured = !getenv("HALO_H3_FOLIAGE_WIND_R2") || atoi(getenv("HALO_H3_FOLIAGE_WIND_R2")) == 0;

	frame->wind_texture_id = -1;
	if (!w->read || !foliage_wind_wanted())
		return;
	degrees = foliage_wind_value(&w->direction, view->seconds);
	speed = foliage_wind_value(&w->speed, view->seconds);
	x = measured ? speed * 0.14667f / 200.0f : speed / 200.0f;
	bend = foliage_wind_value(&w->bend, x);
	radians = degrees * 3.14159265f / 180.0f;
	way[0] = sinf(radians), way[1] = cosf(radians);
	frame->wind_bend[0] = bend * way[0];
	frame->wind_bend[1] = bend * way[1];
	frame->wind_oscillation = foliage_wind_value(&w->oscillation, x);
	frame->wind_frequency = foliage_wind_value(&w->frequency, x);
	frame->wind_phase = view->seconds;
	frame->wind_gust = 1.0f / w->gust_size;
	frame->wind_measured = measured;
	/* (the noise carried on by the time since the last frame: none over a pause, a load or a jump of the clock) */
	dt = s->wind_started ? view->seconds - s->wind_seconds : 0.0f;
	if (!(dt > 0.0f) || dt > 0.25f)
		dt = 0.0f;
	s->wind_started = TRUE;
	s->wind_seconds = view->seconds;
	travel = measured ? speed * 0.14667f * 3.15f * dt * frame->wind_gust : -speed * 0.1467f * dt * frame->wind_gust;
	s->wind_scroll[0] += way[0] * travel;
	s->wind_scroll[1] += way[1] * travel;
	s->wind_scroll[0] -= floorf(s->wind_scroll[0]);
	s->wind_scroll[1] -= floorf(s->wind_scroll[1]);
	frame->wind_scroll[0] = s->wind_scroll[0];
	frame->wind_scroll[1] = s->wind_scroll[1];
	if (w->noise != NONE && w->noise < h3t4.texture_count && (h3t4.textures[w->noise].resident || h3t4_bind(0, w->noise, 0)))
		frame->wind_texture_id = (int)w->noise;
	if (view->debug < 0)
	{
		static float logged = -100.0f;

		if (fabsf(view->seconds - logged) >= 1.0f)
		{
			platform_log("h3 foliage: wind at %.1f s: direction %.1f deg, speed %.2f mph, bend %.4f (%.4f %.4f), oscillation %.3f, frequency %.3f, "
				"noise %d at %.3f %.3f", view->seconds, degrees, speed, bend, frame->wind_bend[0], frame->wind_bend[1], frame->wind_oscillation,
				frame->wind_frequency, frame->wind_texture_id, frame->wind_scroll[0], frame->wind_scroll[1]);
			logged = view->seconds;
		}
	}
}

H3_ALIGN static void foliage_lock(void)
{
	if (!foliage.lock_made)
	{
		pthread_mutex_init(&foliage.lock, NULL);
		foliage.lock_made = TRUE;
	}
	pthread_mutex_lock(&foliage.lock);
}

H3_ALIGN static void foliage_unlock(void)
{
	pthread_mutex_unlock(&foliage.lock);
}

H3_ALIGN static void foliage_slot_free(struct foliage_slot *s)
{
	free(s->vertices);
	free(s->instances);
	free(s->light);
	free(s->groups);
	memset(s, 0, sizeof(*s));
}

H3_ALIGN static boolean foliage_wanted(struct build const *build)
{
	return !build->menu_level && h3_foliage_round1();
}

/* a level's make that keeps the older baked decorators: every slot let go (a part's make leaves them) */
H3_ALIGN static void foliage_forget(void)
{
	long i;

	if (make_part.active || !foliage.lock_made)
		return;
	foliage_lock();
	for (i = 0; i < H3_FOLIAGE_SLOTS; i++)
		foliage_slot_free(&foliage.slot[i]);
	foliage.generation++;
	foliage_unlock();
}

/* (rfix10, the rfix9 audit's M2) whether the make keeps the decorators for the instanced draw - else rfix6's baked sets:
the round on, the draw able to run (h3_foliage_draw_possible: the GL side there with a 4.5 context, the frame pass
switched on), on a 360 map or an MCC one (foliage_placement_read reads both layouts). The instanced plants' slots (RF-4,
foliage_keys_alias) follow foliage_wanted alone, so the level's object kinds do not depend on the window count */
H3_ALIGN static boolean foliage_draw_wanted(struct build const *build)
{
	static int logged = -1;
	boolean wanted = foliage_wanted(build) && h3_foliage_draw_possible();

	if (foliage_wanted(build) && logged != (int)wanted)
	{
		platform_log("h3 foliage: %s", wanted ? "decorators drawn instanced" :
			"the instanced draw cannot run here (no GL 4.5 side, or the frame pass off): rfix6's baked decorators kept");
		logged = (int)wanted;
	}
	return wanted;
}

H3_ALIGN static boolean foliage_logging(void)
{
	return HALO_ENV_TICK("HALO_H3_FOLIAGE_LOG") && atoi(HALO_ENV_TICK("HALO_H3_FOLIAGE_LOG")) != 0;
}

/* the slot the make fills: its BSP's (a part's, or the level's first) */
H3_ALIGN static long foliage_make_slot(void)
{
	long bsp = make_part.active ? make_part.bsp : parts.on && parts.bsp_of_ce[0] != NONE ? parts.bsp_of_ce[0] : 0;

	return bsp >= 0 && bsp < H3_FOLIAGE_SLOTS ? bsp : 0;
}

/* (decorators_find) every set of the BSP: its model opened (its buffers asked for by decorators_request, with the
placements' buffers its groups name), its texture the store's */
H3_ALIGN static void foliage_find(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long set_count, i;
	unsigned long sets;

	/* (a level's make, not a part's: the old level's slots let go) */
	if (!make_part.active)
	{
		foliage_lock();
		for (i = 0; i < H3_FOLIAGE_SLOTS; i++)
			foliage_slot_free(&foliage.slot[i]);
		foliage.generation++;
		foliage_unlock();
	}
	free(foliage_make_sets);
	foliage_make_sets = NULL;
	foliage_wind_find(build);
	build->decorators = NULL;
	build->decorator_count = 0;
	if (!h3_cache_block(cache, build->sbsp + H3_SBSP_DECORATOR_SETS, 0x10, &set_count, &sets))
		return;
	if (set_count > H3_FOLIAGE_MAXIMUM_SETS)
		set_count = H3_FOLIAGE_MAXIMUM_SETS;
	build->decorators = calloc(set_count + 1, sizeof(*build->decorators));
	foliage_make_sets = calloc(set_count + 1, sizeof(*foliage_make_sets));
	if (!build->decorators || !foliage_make_sets)
	{
		free(build->decorators);
		build->decorators = NULL;
		return;
	}
	for (i = 0; i < set_count; i++)
	{
		long set = h3_cache_reference(cache, sets + 0x10 * i), model, texture;
		struct h3_cache_tag t, mt;
		struct decorator_set *d = &build->decorators[build->decorator_count];
		struct foliage_set_make *m = &foliage_make_sets[build->decorator_count];
		unsigned char const *fields;

		if (!h3_cache_tag_get(cache, set, &t))
			continue;
		model = h3_cache_reference(cache, t.address);
		texture = h3_cache_reference(cache, t.address + 0x20);
		if (!h3_cache_tag_get(cache, model, &mt) || texture == NONE)
			continue;
		memset(d, 0, sizeof(*d));
		d->set_index = i;
		d->shader = NONE;
		snprintf(d->name, sizeof(d->name), "%s", tag_short_name(h3_cache_tag_name(cache, set)));
		if (!geometry_open(build, &d->geometry, h3_cache_read32(cache, mt.address + H3_MODE_RESOURCE),
			mt.address + H3_MODE_MESHES, mt.address + H3_MODE_COMPRESSION))
		{
			geometry_close(&d->geometry);
			continue;
		}
		d->geometry_open = TRUE;
		m->tex4 = h3t4_texture(build, texture, FALSE);
		fields = h3_cache_at(cache, t.address, sizeof(m->fields));
		if (fields)
		{
			memcpy(m->fields, fields, sizeof(m->fields));
			m->fields_read = TRUE;
		}
		build->decorator_count++;
	}
	if (!build->decorator_count)
		return;
	build->decorator_buffers_open = geometry_open(build, &build->decorator_buffers, h3_cache_read32(cache, build->sbsp + H3_SBSP_DECORATOR_RESOURCE),
		build->sbsp + H3_SBSP_DECORATOR_MESHES, build->sbsp + H3_SBSP_DECORATOR_COMPRESSION);
}

/* a placement's record (16 bytes, the 360's 32-bit words turned by h3_x360.c) read: its position (in the group),
variant, quaternion (x y z w, as stored: not of unit length), baked light (linear), weight */
struct foliage_placement
{
	float position[3];
	int variant;
	float q[4];
	float light[3];
	float weight;
};

/* (the measured record layout; x = the record with each 32-bit word turned: turned byte i of a
word = stored byte 3 - i of it) x, y, z at turned 2, 0, 6 (stored 0-5, big-endian 16-bit steps from the group's
minimum); the variant = the 4th 16-bit word's high byte (stored 6 = turned 5), the weight its low byte / 256 (stored 7 =
turned 4: the wind sets' sway, the sun sets' sun share); the quaternion x y z w = stored 11, 10, 9, 8 = turned 8, 9, 10,
11, signed bytes / 127, not normalised (|q|^2 is the size, A1); the light: red, green, blue = stored 15, 14, 13 = turned
12, 13, 14, the shared exponent e = stored 12 = turned 15, light = 2^((e - 127) / 4) x RGB / 255 (A1, A3: the bytes are
the light itself). MCC's record (little-endian, measured against the disc's Valhalla, the same placements record for
record): x, y, z at 0, 2, 4, the weight at 6, the variant at 7, the quaternion x y z w at 8..11 unsigned, (b - 127.5) /
127.5, the light and its exponent at 12..15 as the turned 360 record has them. rfix9 read the colour bytes the other
way round (B G R), took e as the size (s / 128) and multiplied the colour by the lightmap's light under the placement:
all withdrawn by the spec */
H3_ALIGN static void foliage_placement_read(unsigned char const *x, unsigned char const *group, boolean x360, struct foliage_placement *p)
{
	float scale = exp2f((x[15] - 127) / 4.0f) / 255.0f;
	int c;

	p->position[0] = readf(group + 8) + (unsigned short)read16(x + (x360 ? 2 : 0)) * readf(group + 0x18);
	p->position[1] = readf(group + 12) + (unsigned short)read16(x + (x360 ? 0 : 2)) * readf(group + 0x1C);
	p->position[2] = readf(group + 16) + (unsigned short)read16(x + (x360 ? 6 : 4)) * readf(group + 0x20);
	p->variant = x[x360 ? 5 : 7];
	p->weight = x[x360 ? 4 : 6] / 256.0f;
	/* (ODST's MCC maps hold the quaternion as signed bytes, as the 360's do - read biased as MCC Halo 3's, its
	decorators - Mombasa's papers, rubble, garbage - stood turned every way at twice their size and more (|q|^2 2.7 on
	average, 1.0 read signed). HALO_ODST_FOLIAGE_SIGNED=0: biased, as before) */
	static int odst_signed = -1;

	if (odst_signed < 0)
		odst_signed = !(getenv("HALO_ODST_FOLIAGE_SIGNED") && !atoi(getenv("HALO_ODST_FOLIAGE_SIGNED")));
	for (c = 0; c < 4; c++)
		p->q[c] = x360 || (odst_signed && h3_odst) ? (signed char)x[8 + c] / 127.0f : (x[8 + c] - 127.5f) / 127.5f;
	for (c = 0; c < 3; c++)
		p->light[c] = x[12 + c] * scale;
}

/* a placement's size. Measured: the game decodes the mesh with twice the
render model's compression bounds and turns it by q v q* with q as stored, unnormalised - net 2 |q|^2 x the tag-decoded
mesh (the default; the program is given q of unit length and this size apart). HALO_H3_FOLIAGE_SIZE=q2: |q|^2
alone; q: |q|; e128: the exponent byte / 128 (the withdrawn stand-in) - A/B switches only */
H3_ALIGN static float foliage_size_of(float q2, int exponent_byte)
{
	static int mode = -1;

	if (mode < 0)
	{
		char const *setting = getenv("HALO_H3_FOLIAGE_SIZE");

		mode = setting && !strcmp(setting, "q") ? 1 : setting && !strcmp(setting, "q2") ? 0 : setting && !strcmp(setting, "e128") ? 2 : 3;
	}
	return mode == 1 ? sqrtf(q2) : mode == 2 ? exponent_byte / 128.0f : mode == 0 ? q2 : 2.0f * q2;
}

/* (HALO_H3_FOLIAGE_DUMP) the placements' bytes per set: each byte's least, most and mean; the quaternion's length as
read either way (signed bytes / 127, (b - 128) / 127.5) and its up axis's height for the two byte orders - the layout
check */
struct foliage_dump
{
	long n;
	unsigned char lo[16], hi[16];
	double sum[16];
	double length_err[2], up[2][2];
	double size_sum, size_lo, size_hi;          /* (|q|^2, signed bytes / 127) */
	double exponent_sum;
};

H3_ALIGN static void foliage_dump_add(struct foliage_dump *d, unsigned char const *x, boolean x360)
{
	int b, way, order;

	if (!d->n)
	{
		memset(d->lo, 0xFF, sizeof(d->lo));
		d->size_lo = 1e9, d->size_hi = 0.0;
	}
	d->n++;
	{
		double q2 = 0.0;

		for (b = 8; b < 12; b++)
		{
			double v = x360 ? (signed char)x[b] / 127.0 : (x[b] - 127.5) / 127.5;

			q2 += v * v;
		}
		d->size_sum += q2;
		if (q2 < d->size_lo)
			d->size_lo = q2;
		if (q2 > d->size_hi)
			d->size_hi = q2;
		d->exponent_sum += x[15];
	}
	for (b = 0; b < 16; b++)
	{
		if (x[b] < d->lo[b])
			d->lo[b] = x[b];
		if (x[b] > d->hi[b])
			d->hi[b] = x[b];
		d->sum[b] += x[b];
	}
	for (way = 0; way < 2; way++)
	{
		for (order = 0; order < 2; order++)
		{
			float q[4], length = 0.0f;
			int c;

			for (c = 0; c < 4; c++)
			{
				unsigned char v = x[order ? 11 - c : 8 + c];

				q[c] = way ? (v - 128.0f) / 127.5f : (signed char)v / 127.0f;
				length += q[c] * q[c];
			}
			length = sqrtf(length);
			if (order == 0)
				d->length_err[way] += fabsf(length - 1.0f);
			if (length > 0.01f)
				for (c = 0; c < 4; c++)
					q[c] /= length;
			/* (the up axis's z: 1 - 2 (x^2 + y^2)) */
			d->up[way][order] += 1.0f - 2.0f * (q[0] * q[0] + q[1] * q[1]);
		}
	}
}

/* a placement as collected: its set, variant and group (the order kept), its instance's floats */
struct foliage_sorted
{
	long set, variant, group;
	float data[H3_FOLIAGE_INSTANCE_FLOATS];
	float light[3];
};

H3_ALIGN static int foliage_sorted_compare(void const *a, void const *b)
{
	struct foliage_sorted const *x = a, *y = b;

	if (x->set != y->set)
		return x->set < y->set ? -1 : 1;
	if (x->variant != y->variant)
		return x->variant < y->variant ? -1 : 1;
	if (x->group != y->group)
		return x->group < y->group ? -1 : 1;
	return 0;
}

/* (decorators_add) every set's variants and every group's placements kept in the BSP's slot */
H3_ALIGN static void foliage_collect(struct build *build)
{
	struct h3_cache *cache = build->cache;
	long cluster_count, d, i, j;
	unsigned long clusters;
	struct foliage_slot made;
	boolean x360 = h3_cache_is_x360(cache), dump = getenv("HALO_H3_FOLIAGE_DUMP") != NULL;
	double light_sum[3] = { 0.0, 0.0, 0.0 }, size_sum = 0.0;
	long slot = foliage_make_slot();
	long vertex_capacity = 0, total = 0;
	int variants[H3_FOLIAGE_MAXIMUM_SETS];
	struct foliage_dump *dumps = NULL;
	struct foliage_sorted *items = NULL;
	long item_count = 0, item_capacity = 0;

	memset(&made, 0, sizeof(made));
	if (!build->decorator_count || !build->decorator_buffers_open || !foliage_make_sets ||
		!h3_cache_block(cache, build->sbsp + H3_SBSP_CLUSTERS, H3_CLUSTER_SIZE, &cluster_count, &clusters))
	{
		return;
	}
	if (dump)
		dumps = calloc(build->decorator_count, sizeof(*dumps));
	/* the sets: their variants as triangles, their fields */
	for (d = 0; d < build->decorator_count && made.set_count < H3_FOLIAGE_MAXIMUM_SETS; d++)
	{
		struct decorator_set *set = &build->decorators[d];
		struct foliage_set_make const *m = &foliage_make_sets[d];
		struct halo_h3_foliage_set *out = &made.sets[d];
		struct geometry *g = &set->geometry;
		unsigned char mesh[H3_MESH_SIZE];
		struct vertex_buffer *vb;
		float bounds[10], most = 0.0f;
		long subpart_count;
		unsigned long subparts;
		int variant_count = 0;

		made.set_count = (int)d + 1;
		variants[d] = 0;
		out->texture_id = -1;
		made.tex4[d] = m->tex4;
		snprintf(made.names[d], sizeof(made.names[d]), "%s", set->name);
		/* (the set's own fields, at the offsets where the measured values for Sierra 117's sets lie: 0x30 its flags -
		bit 0 two-sided (inferred: set on the grass, ivy, bushes and vines; checked against Valhalla's rocks) -, 0x31
		the render shader (rhododendron/ivy/bush 5 shaded, leaves_dead 1 still, grass/tree_boundary 0 wind: the
		measured order), 0x32 the light sampling pattern (hanging vines 1), 0x40 the translucency (ivy 0.35,
		rhododendron 0.5), 0x54 / 0x58 shaded dark / bright (rhododendron 0.3 / 1.3), 0x64 / 0x68 start / end fade
		(rhododendron 15 / 18, ivy 13 / 15, leaves_dead 3 / 5, tree_boundary 112 / 120)) */
		out->two_sided = 1;
		out->shader = _h3_foliage_shader_still;
		out->fade_start = 13.0f;
		out->fade_end = 15.0f;
		out->shaded_dark = 0.3f;
		out->shaded_bright = 1.3f;
		if (m->fields_read)
		{
			float start = readf(m->fields + 0x64), end = readf(m->fields + 0x68);

			out->two_sided = (m->fields[0x30] & 1) != 0;
			out->shader = m->fields[0x31] <= _h3_foliage_shader_shaded ? m->fields[0x31] : _h3_foliage_shader_still;
			if (start >= 0.0f && end > start && end < 2000.0f)
				out->fade_start = start, out->fade_end = end;
			out->shaded_dark = readf(m->fields + 0x54);
			out->shaded_bright = readf(m->fields + 0x58);
			if (getenv("HALO_H3_FOLIAGE_ALL_TWO_SIDED"))
				out->two_sided = atoi(getenv("HALO_H3_FOLIAGE_ALL_TWO_SIDED")) != 0 ? 1 : out->two_sided;
		}
		if (m->fields_read && foliage_logging())
		{
			char text[1200] = "";
			int k;

			for (k = 0; k < 0x80; k += 4)
				snprintf(text + strlen(text), sizeof(text) - strlen(text), " %02x:%02x%02x%02x%02x(%.3g)", k, m->fields[k], m->fields[k + 1],
					m->fields[k + 2], m->fields[k + 3], readf(m->fields + k));
			platform_log("h3 foliage: set %ld %s fields%s", (long)set->set_index, set->name, text);
		}
		if (!g->mesh_count || !h3_cache_read(cache, g->meshes, H3_MESH_SIZE, mesh) ||
			read16(mesh + 0x18) < 0 || read16(mesh + 0x18) >= g->vertex_buffer_count || !g->compression_count)
		{
			continue;
		}
		vb = &g->vertex_buffers[read16(mesh + 0x18)];
		if (!vb->data || vb->stride < 12)
			continue;
		for (i = 0; i < 10; i++)
			bounds[i] = h3_cache_readf(cache, g->compression + 4 + 4 * i);
		if (!h3_cache_block(cache, g->meshes + 0xC, 8, &subpart_count, &subparts))
			subpart_count = 0;
		if (foliage_logging())
		{
			char v[100] = "";

			for (j = 0; j < vb->stride && j < 32; j++)
				snprintf(v + 3 * j, 4, "%02x ", vb->data[j]);
			platform_log("h3 foliage: set %s model: vertex stride %d, %ld vertices, %ld subparts, bounds x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f "
				"u %.2f..%.2f v %.2f..%.2f; vertex 0: %s", set->name, (int)vb->stride, (long)vb->count, subpart_count, bounds[0], bounds[1],
				bounds[2], bounds[3], bounds[4], bounds[5], bounds[6], bounds[7], bounds[8], bounds[9], v);
		}
		for (i = 0; i < subpart_count && variant_count < H3_FOLIAGE_MAXIMUM_VARIANTS; i++)
		{
			unsigned char const *sp = h3_cache_at(cache, subparts + 8 * i, 8);
			long first = sp ? (unsigned short)read16(sp) : 0, count = sp ? (unsigned short)read16(sp + 2) : 0, k;
			long start = made.vertex_count;

			if (count < 3 || first + count > vb->count)
				continue;
			if (made.vertex_count + 3 * count > vertex_capacity)
			{
				long capacity = vertex_capacity ? 2 * vertex_capacity : 4096;
				float *grown;

				while (capacity < made.vertex_count + 3 * count)
					capacity *= 2;
				grown = realloc(made.vertices, (size_t)capacity * H3_FOLIAGE_VERTEX_FLOATS * sizeof(float));
				if (!grown)
					break;
				made.vertices = grown;
				vertex_capacity = capacity;
			}
			/* (the strip's triangles, each its own three vertices: the degenerate ones left out, the odd ones turned) */
			for (k = 0; k + 2 < count; k++)
			{
				float corner[3][H3_FOLIAGE_VERTEX_FLOATS];
				int c, e;

				for (c = 0; c < 3; c++)
				{
					long at = first + k + ((k & 1) && c > 0 ? 3 - c : c);
					unsigned char const *x = vb->data + (unsigned long)vb->stride * at;
					static unsigned char const mcc_at[5] = { 0, 2, 4, 8, 10 }, x360_at[5] = { 2, 0, 6, 10, 8 };
					unsigned char const *o = x360 ? x360_at : mcc_at;

					for (e = 0; e < 3; e++)
						corner[c][e] = bounds[2 * e] + (unsigned short)read16(x + o[e]) / 65535.0f * (bounds[2 * e + 1] - bounds[2 * e]);
					for (e = 0; e < 2; e++)
						corner[c][3 + e] = bounds[6 + 2 * e] + (unsigned short)read16(x + o[3 + e]) / 65535.0f * (bounds[7 + 2 * e] - bounds[6 + 2 * e]);
					/* (measured: the normal - bytes 12..15 one big-endian word (the 360's buffer is held
					word-swapped here, so read as it reads): x bits 0..9 signed, y 10..20, z 21..31 signed, normalised. The
					MCC's: three signed 16-bit words at 12, 14, 16 over 32767, measured against the disc's) */
					corner[c][5] = corner[c][6] = corner[c][7] = 0.0f;
					if (!x360 && vb->stride >= 18)
					{
						float n[3], len;

						for (e = 0; e < 3; e++)
							n[e] = read16(x + 12 + 2 * e) / 32767.0f;
						len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
						if (len > 1e-6f)
							for (e = 0; e < 3; e++)
								corner[c][5 + e] = n[e] / len;
					}
					else if (x360 && vb->stride >= 16)
					{
						unsigned long word = (unsigned long)read32(x + 12);
						long nx = (long)(word & 0x3FF), ny = (long)((word >> 10) & 0x7FF), nz = (long)((word >> 21) & 0x7FF);
						float n[3], len;

						nx = nx >= 0x200 ? nx - 0x400 : nx;
						ny = ny >= 0x400 ? ny - 0x800 : ny;
						nz = nz >= 0x400 ? nz - 0x800 : nz;
						n[0] = (float)nx / 511.0f, n[1] = (float)ny / 1023.0f, n[2] = (float)nz / 1023.0f;
						len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
						if (len > 1e-6f)
							for (e = 0; e < 3; e++)
								corner[c][5 + e] = n[e] / len;
					}
				}
				if (!memcmp(corner[0], corner[1], 12) || !memcmp(corner[1], corner[2], 12) || !memcmp(corner[0], corner[2], 12))
					continue;
				for (c = 0; c < 3; c++)
				{
					float r = sqrtf(corner[c][0] * corner[c][0] + corner[c][1] * corner[c][1] + corner[c][2] * corner[c][2]);

					if (r > most)
						most = r;
					memcpy(made.vertices + (size_t)made.vertex_count * H3_FOLIAGE_VERTEX_FLOATS, corner[c], sizeof(corner[c]));
					made.vertex_count++;
				}
			}
			out->variant_first[variant_count] = start;
			out->variant_count[variant_count] = made.vertex_count - start;
			variant_count++;
		}
		variants[d] = variant_count;
		made.mesh_radius[d] = most;
	}
	/* the groups and their placements */
	for (i = 0; i < cluster_count; i++)
	{
		long group_count;
		unsigned long groups;

		if (!h3_cache_block(cache, clusters + H3_CLUSTER_SIZE * i + 0xE8, 0x3C, &group_count, &groups))
			continue;
		for (j = 0; j < group_count; j++)
		{
			unsigned char e[0x3C];
			struct vertex_buffer *pb;
			long n, count, offset, set_of = NONE, k;
			struct foliage_group *grown, *group;
			float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, most_scale = 0.0f;

			if (!h3_cache_read(cache, groups + 0x3C * j, 0x3C, e) || e[3] >= build->decorator_buffers.vertex_buffer_count)
				continue;
			for (k = 0; k < build->decorator_count; k++)
				if (build->decorators[k].set_index == (signed char)e[2])
					set_of = k;
			if (set_of == NONE || !variants[set_of])
				continue;
			pb = &build->decorator_buffers.vertex_buffers[e[3]];
			count = (unsigned short)read16(e);
			offset = (long)read32(e + 4) / 16;
			if (foliage_logging() && made.group_count < 4)
			{
				char text[400] = "";

				for (k = 0; k < 0x3C; k += 4)
					snprintf(text + strlen(text), sizeof(text) - strlen(text), " %02lx:%08lx(%.3g)", k, (unsigned long)read32(e + k), readf(e + k));
				platform_log("h3 foliage: group %ld of cluster %ld: set %s, %ld placements:%s", j, i, made.names[set_of], count, text);
			}
			grown = realloc(made.groups, (size_t)(made.group_count + 1) * sizeof(*grown));
			if (!grown)
				break;
			made.groups = grown;
			group = &made.groups[made.group_count];
			memset(group, 0, sizeof(*group));
			group->set = (short)set_of;
			for (n = 0; n < count && pb->data && (unsigned long)(offset + n + 1) * 16 <= pb->size; n++)
			{
				unsigned char const *x = pb->data + 16 * (offset + n);
				struct foliage_placement p;
				struct foliage_sorted *it;
				float length = 0.0f, scale;
				int c;

				if (dumps)
					foliage_dump_add(&dumps[set_of], x, x360);
				foliage_placement_read(x, e, x360, &p);
				/* (A1: the mesh turned by the quaternion as stored, so sized by its squared length; the program is
				given it of unit length and the size apart) */
				for (c = 0; c < 4; c++)
					length += p.q[c] * p.q[c];
				scale = foliage_size_of(length, x[15]);
				length = sqrtf(length);
				if (length < 0.01f)
					p.q[0] = p.q[1] = p.q[2] = 0.0f, p.q[3] = 1.0f, length = 1.0f, scale = 0.0f;
				if (item_count >= item_capacity)
				{
					long capacity = item_capacity ? 2 * item_capacity : 8192;
					struct foliage_sorted *more = realloc(items, (size_t)capacity * sizeof(*more));

					if (!more)
						break;
					items = more;
					item_capacity = capacity;
				}
				it = &items[item_count++];
				it->set = set_of;
				it->variant = p.variant % variants[set_of];
				it->group = made.group_count;
				memcpy(it->data, p.position, 12);
				it->data[3] = scale;
				for (c = 0; c < 4; c++)
					it->data[4 + c] = p.q[c] / length;
				/* (the colour slot: white - the light is the placement's own, kept in the light buffer - and the weight) */
				it->data[8] = it->data[9] = it->data[10] = 1.0f;
				it->data[11] = p.weight;
				memcpy(it->light, p.light, sizeof(p.light));
				for (c = 0; c < 3; c++)
					light_sum[c] += p.light[c];
				size_sum += scale;
				for (c = 0; c < 3; c++)
				{
					if (p.position[c] < lo[c])
						lo[c] = p.position[c];
					if (p.position[c] > hi[c])
						hi[c] = p.position[c];
				}
				if (scale > most_scale)
					most_scale = scale;
				group->placements++;
			}
			if (!group->placements)
				continue;
			for (k = 0; k < 3; k++)
				group->centre[k] = 0.5f * (lo[k] + hi[k]);
			group->radius = 0.5f * sqrtf((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2])) +
				made.mesh_radius[set_of] * most_scale;
			made.group_count++;
			total += group->placements;
		}
	}
	/* sorted by set, variant and group: each group's runs */
	if (item_count)
		qsort(items, (size_t)item_count, sizeof(*items), foliage_sorted_compare);
	made.instances = malloc((size_t)(item_count + 1) * H3_FOLIAGE_INSTANCE_FLOATS * sizeof(float));
	made.light = malloc((size_t)(item_count + 1) * 3 * sizeof(float));
	if (!made.instances || !made.light)
	{
		free(items);
		free(dumps);
		foliage_slot_free(&made);
		return;
	}
	for (i = 0; i < item_count; i++)
	{
		struct foliage_group *group = &made.groups[items[i].group];
		int v = (int)items[i].variant;

		memcpy(made.instances + (size_t)i * H3_FOLIAGE_INSTANCE_FLOATS, items[i].data, sizeof(items[i].data));
		memcpy(made.light + 3 * i, items[i].light, sizeof(items[i].light));
		if (!group->count[v])
			group->first[v] = i;
		group->count[v]++;
	}
	made.instance_count = item_count;
	free(items);
	for (d = 0; d < made.set_count; d++)
	{
		made.cutoff[d] = 1.274f * made.sets[d].fade_end;
		if (foliage_logging() || dumps)
		{
			long placed = 0;

			for (i = 0; i < made.group_count; i++)
				if (made.groups[i].set == d)
					placed += made.groups[i].placements;
			platform_log("h3 foliage: set %ld %s: %d variants, %ld placements, mesh radius %.2f, fade %.1f..%.1f, %s, shader %d",
				d, made.names[d], variants[d], placed, made.mesh_radius[d], made.sets[d].fade_start, made.sets[d].fade_end,
				made.sets[d].two_sided ? "two-sided" : "one-sided", made.sets[d].shader);
		}
		if (dumps && dumps[d].n)
		{
			struct foliage_dump const *u = &dumps[d];
			char text[900] = "";
			int b;

			for (b = 0; b < 16; b++)
				snprintf(text + strlen(text), sizeof(text) - strlen(text), " %d:%u..%u/%.1f", b, u->lo[b], u->hi[b], u->sum[b] / u->n);
			platform_log("h3 foliage: dump %s (%ld):%s", made.names[d], u->n, text);
			platform_log("h3 foliage: dump %s quaternion: |len-1| signed %.3f biased %.3f; up z signed %.2f/%.2f biased %.2f/%.2f (order 8..11 / 11..8)",
				made.names[d], u->length_err[0] / u->n, u->length_err[1] / u->n, u->up[0][0] / u->n, u->up[0][1] / u->n, u->up[1][0] / u->n,
				u->up[1][1] / u->n);
			platform_log("h3 foliage: dump %s size |q|^2 mean %.3f (%.3f..%.3f), exponent byte mean %.1f, mesh radius %.2f",
				made.names[d], u->size_sum / u->n, u->size_lo, u->size_hi, u->exponent_sum / u->n, made.mesh_radius[d]);
		}
	}
	free(dumps);
	platform_log("h3 foliage: slot %ld: %d sets, %ld groups, %ld placements, %ld vertices; mean baked light %.3f %.3f %.3f, mean size %.2f",
		slot, made.set_count, made.group_count, made.instance_count, made.vertex_count, item_count ? light_sum[0] / item_count : 0.0,
		item_count ? light_sum[1] / item_count : 0.0, item_count ? light_sum[2] / item_count : 0.0, item_count ? size_sum / item_count : 0.0);
	made.light_serial = 1;
	made.wind = foliage_make_wind;
	made.ready = TRUE;
	foliage_lock();
	foliage_slot_free(&foliage.slot[slot]);
	foliage.slot[slot] = made;
	foliage.slot[slot].generation = ++foliage.generation;
	if (!make_part.active)
		foliage.single_slot = slot;
	foliage_unlock();
}

H3_ALIGN static int foliage_draw_compare(void const *a, void const *b)
{
	struct halo_h3_foliage_draw const *x = a, *y = b;

	if (x->set != y->set)
		return x->set < y->set ? -1 : 1;
	if (x->variant != y->variant)
		return x->variant < y->variant ? -1 : 1;
	return x->first < y->first ? -1 : x->first > y->first ? 1 : 0;
}

/* (h3_foliage.c, the player's window's frame) the BSP's decorators the view sees drawn */
void h3_foliage_level_frame(struct h3_foliage_view const *view)
{
	struct foliage_slot *s;
	struct halo_h3_foliage_frame frame;
	long slot, g, draw_count = 0, placements = 0, groups_seen = 0;
	static float fade_factor = -1.0f;
	static int front_cw = -1;
	unsigned long long began = vita_host_time_us();
	int k;

	if (fade_factor < 0.0f)
	{
		fade_factor = env_float("HALO_H3_FOLIAGE_FADE_FACTOR", 1.274f);
		front_cw = getenv("HALO_H3_FOLIAGE_FRONT_CW") ? atoi(getenv("HALO_H3_FOLIAGE_FRONT_CW")) : 0;   /* (counter-clockwise: clockwise showed Valhalla's rocks from inside) */
	}
	if (!halo_h3_foliage_draw || !foliage.lock_made)
		return;
	slot = parts.on ? parts.installed : foliage.single_slot;
	if (slot < 0 || slot >= H3_FOLIAGE_SLOTS)
		return;
	foliage_lock();
	s = &foliage.slot[slot];
	if (!s->ready || !s->instance_count)
	{
		foliage_unlock();
		return;
	}
	for (g = 0; g < s->group_count; g++)
	{
		struct foliage_group *group = &s->groups[g];
		float dx = group->centre[0] - view->camera[0], dy = group->centre[1] - view->camera[1], dz = group->centre[2] - view->camera[2];
		float distance = sqrtf(dx * dx + dy * dy + dz * dz);
		int p, v;
		boolean inside = TRUE;

		/* (wholly past its set's cut-off) */
		if (distance - group->radius > s->cutoff[group->set])
			continue;
		for (p = 0; p < 6 && inside; p++)
			inside = view->planes[p][0] * group->centre[0] + view->planes[p][1] * group->centre[1] + view->planes[p][2] * group->centre[2] +
				view->planes[p][3] >= -group->radius;
		if (!inside)
			continue;
		groups_seen++;
		placements += group->placements;
		for (v = 0; v < H3_FOLIAGE_MAXIMUM_VARIANTS; v++)
		{
			if (!group->count[v])
				continue;
			if (draw_count >= foliage.draw_capacity)
			{
				long capacity = foliage.draw_capacity ? 2 * foliage.draw_capacity : 1024;
				struct halo_h3_foliage_draw *more = realloc(foliage.draws, (size_t)capacity * sizeof(*more));

				if (!more)
					break;
				foliage.draws = more;
				foliage.draw_capacity = capacity;
			}
			foliage.draws[draw_count].set = group->set;
			foliage.draws[draw_count].variant = v;
			foliage.draws[draw_count].first = group->first[v];
			foliage.draws[draw_count].count = group->count[v];
			draw_count++;
		}
	}
	/* (runs that meet made one) */
	if (draw_count > 1)
	{
		long n = 0, i;

		qsort(foliage.draws, (size_t)draw_count, sizeof(*foliage.draws), foliage_draw_compare);
		for (i = 1; i < draw_count; i++)
		{
			struct halo_h3_foliage_draw *last = &foliage.draws[n], const *d = &foliage.draws[i];

			if (d->set == last->set && d->variant == last->variant && d->first == last->first + last->count)
				last->count += d->count;
			else
				foliage.draws[++n] = *d;
		}
		draw_count = n + 1;
	}
	/* (the sets' textures made, the first time each is drawn) */
	for (k = 0; k < s->set_count; k++)
	{
		s->sets[k].texture_id = -1;
		/* (made the first time: h3t4_bind makes it and binds it at a custom program's slot 0 - once; after that only
		its id is handed on, the custom slots left as their own passes set them) */
		if (s->tex4[k] != NONE && s->tex4[k] < h3t4.texture_count && (h3t4.textures[s->tex4[k]].resident || h3t4_bind(0, s->tex4[k], 0)))
		{
			s->sets[k].texture_id = (int)s->tex4[k];
			s->sets[k].texture_linear = h3t4_curve(s->tex4[k]) > 0.5f;
		}
	}
	memset(&frame, 0, sizeof(frame));
	frame.slot = (int)slot;
	frame.generation = s->generation;
	frame.texture_generation = h3t4.generation;
	memcpy(frame.world_to_clip, view->world_to_clip, sizeof(frame.world_to_clip));
	memcpy(frame.camera, view->camera, sizeof(frame.camera));
	memcpy(frame.sun, view->sun, sizeof(frame.sun));
	memcpy(frame.sun_colour, view->sun_colour, sizeof(frame.sun_colour));
	frame.bake_exposure = view->bake_exposure;
	frame.display_scale = view->display_scale;
	frame.fade_factor = fade_factor;
	frame.debug = view->debug;
	frame.front_clockwise = front_cw;
	foliage_wind_frame(s, view, &frame);
	frame.set_count = s->set_count;
	frame.sets = s->sets;
	frame.vertices = s->vertices;
	frame.vertex_count = s->vertex_count;
	frame.instances = s->instances;
	frame.instance_count = s->instance_count;
	frame.light = s->light;
	frame.light_serial = s->light_serial;
	frame.draw_count = (int)draw_count;
	frame.draws = foliage.draws;
	if (draw_count)
		halo_h3_foliage_draw(&frame);
	foliage_unlock();
	/* (each second: the frame's mean counts - groups seen, placements submitted, draws -, the CPU's time) */
	if (foliage_logging())
	{
		double now = vita_host_time_us() / 1e6;
		unsigned long long us = vita_host_time_us() - began;

		foliage.sum_groups += groups_seen;
		foliage.sum_placements += placements;
		foliage.sum_draws += draw_count;
		foliage.sum_us += (double)us;
		if (us > foliage.worst_us)
			foliage.worst_us = us;
		foliage.log_frames++;
		if (now - foliage.log_time >= 1.0)
		{
			platform_log("h3 foliage: slot %ld: a frame %.0f groups, %.0f placements, %.1f draws (%ld frames), CPU %.3f ms (worst %.3f)",
				slot, foliage.sum_groups / foliage.log_frames, foliage.sum_placements / foliage.log_frames, foliage.sum_draws / foliage.log_frames,
				foliage.log_frames, foliage.sum_us / foliage.log_frames / 1e3, foliage.worst_us / 1e3);
			foliage.log_time = now;
			foliage.log_frames = 0;
			foliage.sum_groups = foliage.sum_placements = foliage.sum_draws = foliage.sum_us = 0.0;
			foliage.worst_us = 0;
		}
	}
}

/* (after the object kinds' slots are given) an instanced plant or rock whose (mesh, scale) kind got no
slot of the 300 - drawn nowhere before (Sierra 117's bsp_010: 318 kinds) - is drawn: the slots are first shared out
again while that helps (a left-out kind takes the slot of the kind that loses least - whose placements' size
changes least going to their own mesh's next kind), then each left-out placement is placed as its mesh's kind of the
nearest scale. Its size is that kind's, not its own (logged: the worst ratio): a STAND-IN until instances have a
path of their own (the original game's other way: keyed by mesh, the scale per placement) */
/* the size ratio (>= 1) from a key to the nearest other key of its mesh that has a slot (skip: a key left out of the
search; 1e9 none) */
H3_ALIGN static float foliage_key_nearest(struct build const *build, struct object_key const *key, long skip)
{
	long k;
	float best = 1e9f;

	for (k = 0; k < build->key_count; k++)
	{
		struct object_key const *other = &build->keys[k];
		float ratio;

		if (k == skip || other == key || other->slot == NONE || other->definition != key->definition || other->model == NONE ||
			other->prop != NONE || other->equipment || other->scale <= 0 || key->scale <= 0)
		{
			continue;
		}
		ratio = (float)other->scale / (float)key->scale;
		if (ratio < 1.0f)
			ratio = 1.0f / ratio;
		if (ratio < best)
			best = ratio;
	}
	return best;
}

H3_ALIGN static boolean foliage_key_plain(struct object_key const *key)
{
	return key->model != NONE && !key->equipment && key->prop == NONE;
}

H3_ALIGN static void foliage_keys_alias(struct build *build)
{
	long i, moved = 0, still = 0, traded = 0, round;
	float worst = 1.0f;

	/* (first the slots shared out again while it helps: the left-out kind farthest from its mesh's nearest kind with
	a slot (a mesh with none: the farthest of all) takes the slot of the kind whose placements lose least going to
	their own mesh's nearest other kind) */
	for (round = 0; round < 400; round++)
	{
		long worst_key = NONE, donor = NONE;
		float worst_ratio = 1.05f, donor_cost = 1e9f;

		for (i = 0; i < build->key_count; i++)
		{
			struct object_key const *key = &build->keys[i];
			float ratio;

			if (key->slot != NONE || !foliage_key_plain(key) || !key->uses)
				continue;
			ratio = foliage_key_nearest(build, key, NONE);
			if (ratio > worst_ratio)
				worst_key = i, worst_ratio = ratio;
		}
		if (worst_key == NONE)
			break;
		for (i = 0; i < build->key_count; i++)
		{
			struct object_key const *key = &build->keys[i];
			float cost;

			if (key->slot == NONE || !foliage_key_plain(key))
				continue;
			cost = foliage_key_nearest(build, key, NONE);
			if (cost < donor_cost)
				donor = i, donor_cost = cost;
		}
		if (donor == NONE || donor_cost >= worst_ratio)
			break;
		build->keys[worst_key].slot = build->keys[donor].slot;
		build->slot_key[build->keys[worst_key].slot] = worst_key;
		build->keys[donor].slot = NONE;
		traded++;
	}
	if (traded)
		platform_log("h3 foliage: instances: %ld object kinds' slots given to left-out kinds farther from their mesh's nearest", traded);
	for (i = 0; i < build->instance_count; i++)
	{
		struct instance *instance = &build->instances[i];
		struct object_key const *key;
		long k, best = NONE;
		float best_ratio = 0.0f;

		if (instance->key == NONE || !instance->placed)
			continue;
		key = &build->keys[instance->key];
		if (key->slot != NONE || key->model == NONE || key->equipment || key->prop != NONE)
			continue;
		for (k = 0; k < build->key_count; k++)
		{
			struct object_key const *other = &build->keys[k];
			float ratio;

			if (other->slot == NONE || other->definition != key->definition || other->model == NONE || other->prop != NONE ||
				other->equipment || other->scale <= 0 || key->scale <= 0)
			{
				continue;
			}
			ratio = (float)other->scale / (float)key->scale;
			if (ratio < 1.0f)
				ratio = 1.0f / ratio;
			if (best == NONE || ratio < best_ratio)
				best = k, best_ratio = ratio;
		}
		if (best == NONE)
		{
			still++;
			continue;
		}
		instance->key = best;
		moved++;
		if (best_ratio > worst)
			worst = best_ratio;
	}
	if (moved || still)
		platform_log("h3 foliage: instances: %ld whose kind had no slot placed as their mesh's nearest scale's kind (worst size x %.3f); "
			"%ld still left out (their mesh has no slot)", moved, worst, still);
}
