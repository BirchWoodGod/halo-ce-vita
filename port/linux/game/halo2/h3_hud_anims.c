/*
H3_HUD_ANIMS.C

The animations of Halo 3's HUD widgets, played as the map defines them
(h3_hud.c draws the widgets; nothing of the tags is kept in any file).

What is read (in the layouts h3_cache.c gives, from an MCC or Xbox 360 map;
the public plugin layouts serve as a map of the fields only):
- a widget's animation data (0x78): six slots of 0x14 - flags 0 (bit 0:
  played backwards), input 2 (0 the time, 1 and 2 the widget's two external
  inputs), a chud animation tag 4;
- a chud animation ('chad'): flags 0 (bit 1 it loops, bit 2 it runs there
  and back), seven track blocks of 0xC from 4 - position, rotation, scale,
  colour, alpha, flash, texture -, each of none or one element of 0x20 (its
  keys' block 0, its function's data 0xC), and its period in milliseconds
  0x58. A key is its time (milliseconds, a 32-bit integer) and its values
  (floats): position 3, rotation 3 (radians; the first turns it on the
  screen, clockwise), scale 2, colour one 16-bit colour source, alpha 1,
  flash 1, texture 4 (the share of the sprite drawn across and down, and
  where it starts);
- a track's function (bytes as the map's machine wrote them: big-endian in
  an Xbox 360 map): its kind 0 (2 the time as it is, 8 pieces), the least
  and the most of what it gives 4 and 8, its data's size 0x1C, the data from
  0x20 - the pieces' count, then each piece: its kind (4 a line, two
  coefficients; 7 a cubic, four, the highest power first), the fraction it
  ends at, its coefficients.

How a track is read: the fraction of the whole period gone is put through
the function, and the keys are read (straight lines between them) at that
fraction of the period (the sensor's ping reaches its full size 28.6 updates
after it starts, as on the original). The clock is the game's: updates of
30 Hz, here with the frame's share of the next update.

The six slots, in the order they are asked each frame: 5 while the widget
leaves (its states no longer hold; it is drawn until the animation ends),
4 once when it comes (its states come to hold; again at a change of the
weapon in hand for a widget flagged so), 1 once from when the HUD was made
(the player's spawn), 3 while one of its warnings is on, else 2; 6 once on
top of those at a pickup. A widget of a collection that "dies" is gone once
its first animation has ended.

Not Halo 3's (stated): the position's third value (toward the eye: only
the scopes' "zoom_scope" has one, and the scopes come as hud1_zoom.c times
them); the colour track is read and handed on but no tag of the maps read
has one, so nothing draws with it; a piece of a kind other than 4 and 7 (one
tag, "flicker", ends on a kind 10) is read as the time as it is.

PC only, Halo 3's HUD only (HALO_H3_HUD_ANIMS=0: no animation is read or
played - the HUD as before).
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_hud_anims.h"
#include "game/game.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !(defined(HALO_GXM_NULL) || (defined(HALO_VITA) && defined(HALO_VITA_NO_H3_HUD)))

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

void platform_log(char const *format, ...);
real render_interpolation_fraction(void);
unsigned long long vita_host_time_us(void);
extern volatile unsigned long halo_settings_generation;

/* ---------- constants */

enum
{
	ANIM_SLOT_START_UP = 0,
	ANIM_SLOT_STEADY,
	ANIM_SLOT_FLASHING,
	ANIM_SLOT_APPEAR,
	ANIM_SLOT_DISAPPEAR,
	ANIM_SLOT_IMPULSE,
	ANIM_SLOT_COUNT,

	ANIM_TRACK_POSITION = 0,
	ANIM_TRACK_ROTATION,
	ANIM_TRACK_SCALE,
	ANIM_TRACK_COLOR,
	ANIM_TRACK_ALPHA,
	ANIM_TRACK_FLASH,
	ANIM_TRACK_TEXTURE,
	ANIM_TRACK_COUNT,

	ANIM_FLAG_LOOP = 1 << 1,
	ANIM_FLAG_SEESAW = 1 << 2,
	ANIM_SLOT_FLAG_REVERSE = 1 << 0,

	ANIM_MAXIMUM_TAGS = 128,
	ANIM_MAXIMUM_KEYS = 256,
	ANIM_MAXIMUM_PIECES = 8,
	ANIM_MAXIMUM_PLAYERS = 4,
	ANIM_MAXIMUM_WEAPONS = 4,
};

#define ANIM_UPDATE_MILLISECONDS (1000.0 / 30.0)

/* ---------- structures */

struct anim_track
{
	short key_count, width;      /* (width: a key's values) */
	float *keys;                 /* each key: its time (milliseconds), then its values */
	short piece_count;           /* (0: the time as it is) */
	float least, most;
	struct { float end; float c[4]; } pieces[ANIM_MAXIMUM_PIECES];
};

struct anim_tag
{
	long tag;
	char name[32];
	unsigned short flags;
	float period;                /* (milliseconds) */
	struct anim_track tracks[ANIM_TRACK_COUNT];
};

struct anim_slot
{
	short animation;             /* (NONE: none) */
	unsigned short flags;
	short input;
};

struct anim_widget
{
	char name[32];
	struct anim_slot slots[ANIM_SLOT_COUNT];
};

/* a widget as a player's HUD has it */
struct anim_instance
{
	unsigned long life;          /* (the player's life it was made in: 0 never) */
	unsigned long frame;         /* (the player's frame it was last asked in) */
	unsigned long swap;
	boolean shown, leaving, flashing;
	short slot;                  /* (the slot played last: the log's) */
	double born, came, left, flashed;   /* (updates) */
};

struct anim_player
{
	long unit_index, weapon_index;
	unsigned long life, frame, swap;
	double now;
	short grenades[4];
	double grenade_time[4];      /* (when a grenade of the kind was last picked up; < 0 never) */
	short grenade_gained[4];
	struct { long weapon_index; long rounds, gained; double time; unsigned long frame; } weapons[ANIM_MAXIMUM_WEAPONS];
	double pickup_time;          /* (of the weapon whose HUD is drawn) */
	long pickup_gained;
};

static struct
{
	long tag_count, widget_count, widget_capacity;
	struct anim_tag tags[ANIM_MAXIMUM_TAGS];
	struct anim_widget *widgets;
	struct anim_instance *instances;   /* (a widget's, a player's: widget x ANIM_MAXIMUM_PLAYERS + player) */
	float impulse_longest;             /* (the longest pickup animation read, milliseconds) */
	struct anim_player players[ANIM_MAXIMUM_PLAYERS];
	short player;
	double made_seconds;               /* (the log's: the sprites' making since its last line) */
	unsigned long made_frames;
} anims;

/* ---------- private code */

static char const *anim_setting(char const *name)
{
	return getenv(name);
}

static boolean anim_log(void)
{
	static unsigned long seen = ~0UL;
	static boolean on;

	if (seen != halo_settings_generation)
	{
		seen = halo_settings_generation;
		on = anim_setting("HALO_H3_HUD_ANIMS_LOG") && atoi(anim_setting("HALO_H3_HUD_ANIMS_LOG"));
	}
	return on;
}

static float function_float(unsigned char const *p, boolean big_endian)
{
	unsigned char b[4];
	float f;

	if (big_endian)
		b[0] = p[3], b[1] = p[2], b[2] = p[1], b[3] = p[0];
	else
		memcpy(b, p, 4);
	memcpy(&f, b, 4);
	return f == f ? f : 0.0f;
}

static unsigned long function_long(unsigned char const *p, boolean big_endian)
{
	return big_endian ? ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | (unsigned long)p[3] :
		((unsigned long)p[3] << 24) | ((unsigned long)p[2] << 16) | ((unsigned long)p[1] << 8) | (unsigned long)p[0];
}

/* a track's function read (left the time as it is where it is not pieces,
or a piece is of a kind not known) */
static void function_read(struct h3_cache *cache, unsigned long field, struct anim_track *track)
{
	unsigned long size, bytes, at, count, k;
	unsigned char const *p;
	boolean big_endian = h3_cache_is_x360(cache);

	track->piece_count = 0;
	track->least = 0.0f;
	track->most = 1.0f;
	if (!h3_cache_data(cache, field, &size, &bytes) || size < 0x24 || size > 0x400 || !(p = h3_cache_at(cache, bytes, size)) || p[0] != 8)
		return;
	track->least = function_float(p + 4, big_endian);
	track->most = function_float(p + 8, big_endian);
	count = function_long(p + 0x20, big_endian);
	at = 0x24;
	for (k = 0; k < count && k < ANIM_MAXIMUM_PIECES; k++)
	{
		int kind, terms, j;

		if (at + 8 > size)
			break;
		kind = p[at];
		terms = kind == 4 ? 2 : kind == 7 ? 4 : 0;
		if (!terms || at + 8 + 4 * (unsigned long)terms > size)
			break;
		track->pieces[k].end = function_float(p + at + 4, big_endian);
		for (j = 0; j < 4; j++)
			track->pieces[k].c[j] = 0.0f;
		/* (the highest power first: a line's two are the cubic's last two) */
		for (j = 0; j < terms; j++)
			track->pieces[k].c[4 - terms + j] = function_float(p + at + 8 + 4 * j, big_endian);
		at += 8 + 4 * (unsigned long)terms;
	}
	/* (all of it or none: half a function is not the tag's) */
	track->piece_count = k == count ? (short)k : 0;
	if (!track->piece_count)
		track->least = 0.0f, track->most = 1.0f;
}

/* an animation tag read (once): its index, NONE */
static short tag_read(struct h3_cache *cache, long tag)
{
	static short const widths[ANIM_TRACK_COUNT] = { 3, 3, 2, 1, 1, 1, 4 };
	struct h3_cache_tag t;
	struct anim_tag *a;
	char const *name, *last;
	long k;
	int track_index;

	for (k = 0; k < anims.tag_count; k++)
	{
		if (anims.tags[k].tag == tag)
			return (short)k;
	}
	if (anims.tag_count >= ANIM_MAXIMUM_TAGS || !h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'chad' || !t.address)
		return NONE;
	a = &anims.tags[anims.tag_count];
	memset(a, 0, sizeof(*a));
	a->tag = tag;
	name = h3_cache_tag_name(cache, tag);
	last = strrchr(name, '\\');
	snprintf(a->name, sizeof(a->name), "%s", last ? last + 1 : name);
	a->flags = (unsigned short)h3_cache_read16(cache, t.address);
	a->period = (float)(long)h3_cache_read32(cache, t.address + 0x58);
	if (!(a->period >= 0.0f && a->period < 3.6e6f))
		a->period = 0.0f;
	for (track_index = 0; track_index < ANIM_TRACK_COUNT; track_index++)
	{
		struct anim_track *track = &a->tracks[track_index];
		short width = widths[track_index];
		unsigned long key_size = 4 + 4 * (unsigned long)width, blocks, keys;
		long block_count, key_count, j;
		int v;

		if (!h3_cache_block(cache, t.address + 4 + 0xC * (unsigned long)track_index, 0x20, &block_count, &blocks) || block_count < 1 ||
			!h3_cache_block(cache, blocks, key_size, &key_count, &keys) || key_count < 1 || key_count > ANIM_MAXIMUM_KEYS)
		{
			continue;
		}
		track->keys = malloc((size_t)key_count * (size_t)(1 + width) * sizeof(float));
		if (!track->keys)
			continue;
		track->width = width;
		for (j = 0; j < key_count; j++)
		{
			unsigned long at = keys + key_size * (unsigned long)j;
			float *key = track->keys + j * (1 + width);

			key[0] = (float)(long)h3_cache_read32(cache, at);
			for (v = 0; v < width; v++)
				key[1 + v] = track_index == ANIM_TRACK_COLOR ? (float)h3_cache_read16(cache, at + 4) : h3_cache_readf(cache, at + 4 + 4 * (unsigned long)v);
		}
		track->key_count = (short)key_count;
		function_read(cache, blocks + 0xC, track);
	}
	if (anim_log())
	{
		static char const *const names[ANIM_TRACK_COUNT] = { "position", "rotation", "scale", "colour", "alpha", "flash", "texture" };

		platform_log("h3 hud anims: tag %s: flags %04x, %.0f ms", a->name, (unsigned)a->flags, a->period);
		for (track_index = 0; track_index < ANIM_TRACK_COUNT; track_index++)
		{
			struct anim_track const *track = &a->tracks[track_index];
			char text[512];
			int at = 0, j, v;

			if (!track->key_count)
				continue;
			for (j = 0; j < track->key_count && at < (int)sizeof(text) - 80; j++)
			{
				at += snprintf(text + at, sizeof(text) - (size_t)at, " %.0f:", track->keys[j * (1 + track->width)]);
				for (v = 0; v < track->width; v++)
					at += snprintf(text + at, sizeof(text) - (size_t)at, "%s%.4g", v ? "," : "", track->keys[j * (1 + track->width) + 1 + v]);
			}
			for (j = 0; j < track->piece_count && at < (int)sizeof(text) - 80; j++)
				at += snprintf(text + at, sizeof(text) - (size_t)at, " | to %.4g: %.4g %.4g %.4g %.4g", track->pieces[j].end < 1.0e30f ? track->pieces[j].end : 1.0f,
					track->pieces[j].c[0], track->pieces[j].c[1], track->pieces[j].c[2], track->pieces[j].c[3]);
			platform_log("h3 hud anims:   %s%s (%.2g..%.2g)", names[track_index], text, track->least, track->most);
		}
	}
	return (short)anims.tag_count++;
}

/* a fraction of a track's period through its function */
static float function_at(struct anim_track const *track, float x)
{
	int k;

	if (!track->piece_count)
		return x;
	for (k = 0; k < track->piece_count - 1 && x > track->pieces[k].end; k++)
		;
	{
		float const *c = track->pieces[k].c;
		float y = ((c[0] * x + c[1]) * x + c[2]) * x + c[3];

		return track->least + (track->most - track->least) * y;
	}
}

/* a track's values at a time of its animation (milliseconds) */
static void track_at(struct anim_track const *track, float period, float time, float *out)
{
	short width = track->width, k;
	int v;
	float const *a = track->keys, *b;

	if (period > 0.0f)
		time = period * function_at(track, time / period);
	for (k = 0; k < track->key_count - 1 && time >= track->keys[(k + 1) * (1 + width)]; k++)
		;
	a = track->keys + k * (1 + width);
	if (k >= track->key_count - 1 || time <= a[0])
	{
		for (v = 0; v < width; v++)
			out[v] = a[1 + v];
		return;
	}
	b = a + 1 + width;
	{
		float span = b[0] - a[0], f = span > 0.0f ? (time - a[0]) / span : 1.0f;

		for (v = 0; v < width; v++)
			out[v] = a[1 + v] + (b[1 + v] - a[1 + v]) * f;
	}
}

static struct anim_tag const *slot_tag(struct anim_widget const *widget, int slot)
{
	short animation = widget->slots[slot].animation;

	return animation != NONE ? &anims.tags[animation] : NULL;
}

/* where a slot's animation is, `elapsed` updates after it began: its time
(milliseconds); TRUE once it has ended (one that loops, or follows an input,
never ends) */
static boolean slot_time(struct anim_widget const *widget, int slot, double elapsed, float const *externals, float *time)
{
	struct anim_tag const *a = slot_tag(widget, slot);
	struct anim_slot const *s = &widget->slots[slot];
	double t = elapsed * ANIM_UPDATE_MILLISECONDS, period;
	boolean ended = FALSE;

	if (!a)
		return TRUE;
	period = (double)a->period;
	if (s->input == 1 || s->input == 2)
	{
		float value = externals ? externals[s->input - 1] : 0.0f;

		t = period * (double)(value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value);
	}
	else if (period <= 0.0)
	{
		t = 0.0;
		ended = TRUE;
	}
	else if (a->flags & ANIM_FLAG_SEESAW)
	{
		t = fmod(t < 0.0 ? 0.0 : t, 2.0 * period);
		if (t > period)
			t = 2.0 * period - t;
	}
	else if (a->flags & ANIM_FLAG_LOOP)
	{
		/* (a lap counts from 0 to its period inclusive and then starts again: an update longer than the period) */
		t = fmod(t < 0.0 ? 0.0 : t, period + ANIM_UPDATE_MILLISECONDS);
		t = t > period ? period : t;
	}
	else
	{
		ended = t >= period;
		t = t < 0.0 ? 0.0 : t > period ? period : t;
	}
	if (s->flags & ANIM_SLOT_FLAG_REVERSE)
		t = period - t;
	*time = (float)t;
	return ended;
}

/* an animation's tracks at a time, over the pose: a track it has not leaves
what was there */
static void pose_apply(struct anim_tag const *a, float time, struct h3_hud_anim_pose *pose)
{
	float values[4];

	if (a->tracks[ANIM_TRACK_POSITION].key_count)
		track_at(&a->tracks[ANIM_TRACK_POSITION], a->period, time, pose->position);
	if (a->tracks[ANIM_TRACK_ROTATION].key_count)
		track_at(&a->tracks[ANIM_TRACK_ROTATION], a->period, time, pose->rotation);
	if (a->tracks[ANIM_TRACK_SCALE].key_count)
		track_at(&a->tracks[ANIM_TRACK_SCALE], a->period, time, pose->scale);
	if (a->tracks[ANIM_TRACK_COLOR].key_count)
	{
		/* (a colour source is not blended: the key at or before the time) */
		struct anim_track const *track = &a->tracks[ANIM_TRACK_COLOR];
		short k;

		for (k = 0; k < track->key_count - 1 && time >= track->keys[(k + 1) * 2]; k++)
			;
		pose->color = (short)track->keys[k * 2 + 1];
	}
	if (a->tracks[ANIM_TRACK_ALPHA].key_count)
		track_at(&a->tracks[ANIM_TRACK_ALPHA], a->period, time, &pose->alpha);
	/* (the flash at the update's step, as the original shows it: a meter's sprite is made again only when its
	flash changes, at most once an update, not every frame) */
	if (a->tracks[ANIM_TRACK_FLASH].key_count)
		track_at(&a->tracks[ANIM_TRACK_FLASH], a->period, (float)(floor(time / ANIM_UPDATE_MILLISECONDS) * ANIM_UPDATE_MILLISECONDS),
			&pose->flash);
	if (a->tracks[ANIM_TRACK_TEXTURE].key_count)
	{
		track_at(&a->tracks[ANIM_TRACK_TEXTURE], a->period, time, values);
		pose->texture_scale[0] = values[0];
		pose->texture_scale[1] = values[1];
		pose->texture_offset[0] = values[2];
		pose->texture_offset[1] = values[3];
		pose->textured = TRUE;
	}
}

static double anim_now(void)
{
	return (double)game_time_get() + (double)render_interpolation_fraction();
}

/* ---------- public code */

static boolean anim_sensor_own_ping;

void h3_hud_anims_sensor(boolean own_ping)
{
	anim_sensor_own_ping = own_ping;
}

boolean h3_hud_anims_sweep_hidden(void)
{
	return anim_sensor_own_ping;
}

double h3_hud_anims_clock(void)
{
	return anim_log() ? 1.0e-6 * (double)vita_host_time_us() : 0.0;
}

void h3_hud_anims_measure(double since)
{
	if (since > 0.0)
		anims.made_seconds += h3_hud_anims_clock() - since;
}

boolean h3_hud_anims_enabled(void)
{
	static unsigned long seen = ~0UL;
	static boolean on = TRUE;

	if (seen != halo_settings_generation)
	{
		char const *value = anim_setting("HALO_H3_HUD_ANIMS");

		seen = halo_settings_generation;
		on = !(value && *value && atoi(value) == 0);
	}
	return on;
}

void h3_hud_anims_discard(void)
{
	long k;
	int track_index;

	for (k = 0; k < anims.tag_count; k++)
	{
		for (track_index = 0; track_index < ANIM_TRACK_COUNT; track_index++)
			free(anims.tags[k].tracks[track_index].keys);
	}
	free(anims.widgets);
	free(anims.instances);
	anims.widgets = NULL;
	anims.instances = NULL;
	anims.tag_count = anims.widget_count = anims.widget_capacity = 0;
	anims.impulse_longest = 0.0f;
	/* (nothing a player's HUD had is the new map's) */
	for (k = 0; k < ANIM_MAXIMUM_PLAYERS; k++)
		anims.players[k].unit_index = NONE;
}

long h3_hud_anims_read(struct h3_cache *cache, unsigned long field, char const *name)
{
	struct anim_widget *widget;
	long count;
	unsigned long elements;
	int slot;
	boolean any = FALSE;

	if (!h3_hud_anims_enabled())
		return NONE;
	if (anims.widget_count >= anims.widget_capacity)
	{
		long capacity = anims.widget_capacity ? 2 * anims.widget_capacity : 512;
		struct anim_widget *grown = realloc(anims.widgets, (size_t)capacity * sizeof(*grown));

		if (!grown)
			return NONE;
		anims.widgets = grown;
		anims.widget_capacity = capacity;
	}
	/* (what was a player's is of the widgets as they were) */
	free(anims.instances);
	anims.instances = NULL;
	widget = &anims.widgets[anims.widget_count];
	memset(widget, 0, sizeof(*widget));
	snprintf(widget->name, sizeof(widget->name), "%s", name ? name : "");
	for (slot = 0; slot < ANIM_SLOT_COUNT; slot++)
		widget->slots[slot].animation = NONE;
	if (h3_cache_block(cache, field, ANIM_SLOT_COUNT * 0x14, &count, &elements) && count > 0)
	{
		for (slot = 0; slot < ANIM_SLOT_COUNT; slot++)
		{
			unsigned long at = elements + 0x14 * (unsigned long)slot;
			long tag = h3_cache_reference(cache, at + 4);

			if (tag == NONE)
				continue;
			widget->slots[slot].flags = (unsigned short)h3_cache_read16(cache, at);
			widget->slots[slot].input = h3_cache_read16(cache, at + 2);
			widget->slots[slot].animation = tag_read(cache, tag);
			if (widget->slots[slot].animation == NONE)
				continue;
			any = TRUE;
			if (slot == ANIM_SLOT_IMPULSE && anims.tags[widget->slots[slot].animation].period > anims.impulse_longest)
				anims.impulse_longest = anims.tags[widget->slots[slot].animation].period;
		}
	}
	if (any && anim_log())
	{
		char text[256];
		int at = 0;

		for (slot = 0; slot < ANIM_SLOT_COUNT; slot++)
		{
			if (widget->slots[slot].animation != NONE)
				at += snprintf(text + at, sizeof(text) - (size_t)at, " %d:%s%s%s", slot + 1, anims.tags[widget->slots[slot].animation].name,
					widget->slots[slot].flags & ANIM_SLOT_FLAG_REVERSE ? " backwards" : "", widget->slots[slot].input ? " by an input" : "");
		}
		platform_log("h3 hud anims: widget %ld %s:%s", anims.widget_count, widget->name, text);
	}
	return anims.widget_count++;
}

void h3_hud_anims_begin(short local_player_index, long unit_index, long weapon_index, short const *grenade_counts)
{
	struct anim_player *p;
	double now = anim_now();
	int k;

	if (local_player_index < 0 || local_player_index >= ANIM_MAXIMUM_PLAYERS)
		local_player_index = 0;
	anims.player = local_player_index;
	p = &anims.players[local_player_index];
	/* (another unit, or the game's time gone back - a new game -: a HUD made anew) */
	if (p->unit_index != unit_index || now < p->now - 1.0 || !p->life)
	{
		p->life++;
		p->unit_index = unit_index;
		p->weapon_index = weapon_index;
		for (k = 0; k < 4; k++)
		{
			p->grenades[k] = grenade_counts[k];
			p->grenade_time[k] = -1.0;
		}
		for (k = 0; k < ANIM_MAXIMUM_WEAPONS; k++)
			p->weapons[k].weapon_index = NONE;
		if (anim_log())
			platform_log("h3 hud anims: player %d: a new HUD at update %.2f", (int)local_player_index, now);
	}
	p->frame++;
	p->now = now;
	if (local_player_index == 0 && anim_log() && ++anims.made_frames >= 600)
	{
		platform_log("h3 hud anims: sprites made in %.1f us a frame (%lu frames)", 1.0e6 * anims.made_seconds / (double)anims.made_frames,
			anims.made_frames);
		anims.made_seconds = 0.0;
		anims.made_frames = 0;
	}
	if (p->weapon_index != weapon_index)
	{
		p->weapon_index = weapon_index;
		p->swap++;
	}
	for (k = 0; k < 4; k++)
	{
		if (grenade_counts[k] > p->grenades[k])
		{
			p->grenade_time[k] = now;
			p->grenade_gained[k] = (short)(grenade_counts[k] - p->grenades[k]);
		}
		p->grenades[k] = grenade_counts[k];
	}
	p->pickup_time = -1.0;
	p->pickup_gained = 0;
}

void h3_hud_anims_weapon(long weapon_index, long rounds)
{
	struct anim_player *p = &anims.players[anims.player];
	int k, spare = 0;

	p->pickup_time = -1.0;
	p->pickup_gained = 0;
	if (weapon_index == NONE)
		return;
	for (k = 0; k < ANIM_MAXIMUM_WEAPONS && p->weapons[k].weapon_index != weapon_index; k++)
	{
		/* (room for one not known: a place not used, else the one longest not drawn) */
		if (p->weapons[spare].weapon_index != NONE && (p->weapons[k].weapon_index == NONE || p->weapons[k].frame < p->weapons[spare].frame))
			spare = k;
	}
	if (k == ANIM_MAXIMUM_WEAPONS)
	{
		k = spare;
		p->weapons[k].weapon_index = weapon_index;
		p->weapons[k].rounds = rounds;
		p->weapons[k].time = -1.0;
	}
	if (rounds > p->weapons[k].rounds)
	{
		p->weapons[k].time = p->now;
		p->weapons[k].gained = rounds - p->weapons[k].rounds;
	}
	p->weapons[k].rounds = rounds;
	p->weapons[k].frame = p->frame;
	p->pickup_time = p->weapons[k].time;
	p->pickup_gained = p->weapons[k].gained;
}

long h3_hud_anims_gained(short grenade)
{
	struct anim_player const *p = &anims.players[anims.player];

	return grenade >= 0 && grenade < 4 ? p->grenade_gained[grenade] : p->pickup_gained;
}

unsigned short h3_hud_anims_pickups(void)
{
	struct anim_player const *p = &anims.players[anims.player];
	double longest = (double)anims.impulse_longest / ANIM_UPDATE_MILLISECONDS;
	unsigned short bits = 0;
	int k;

	for (k = 0; k < 4; k++)
	{
		if (p->grenade_time[k] >= 0.0 && p->now - p->grenade_time[k] < longest)
			bits |= (unsigned short)(1 << k);
	}
	if (p->pickup_time >= 0.0 && p->now - p->pickup_time < longest)
		bits |= 1 << 4;
	return bits;
}

boolean h3_hud_anims_widget(long index, boolean shown, boolean flashing, short grenade, float const *externals, boolean swaps,
	boolean dies, struct h3_hud_anim_pose *pose)
{
	struct anim_player const *p = &anims.players[anims.player];
	struct anim_widget const *widget;
	struct anim_instance *instance;
	struct anim_tag const *a;
	double now = p->now, pickup;
	float time = 0.0f;
	boolean seen, was_shown, startup_ended;
	int slot = NONE;

	memset(pose, 0, sizeof(*pose));
	pose->scale[0] = pose->scale[1] = 1.0f;
	pose->alpha = 1.0f;
	pose->texture_scale[0] = pose->texture_scale[1] = 1.0f;
	pose->color = NONE;
	if (index < 0 || index >= anims.widget_count)
		return shown;
	if (!anims.instances)
	{
		anims.instances = calloc((size_t)anims.widget_count * ANIM_MAXIMUM_PLAYERS, sizeof(*anims.instances));
		if (!anims.instances)
			return shown;
	}
	widget = &anims.widgets[index];
	instance = &anims.instances[index * ANIM_MAXIMUM_PLAYERS + anims.player];
	if (instance->life != p->life)
	{
		memset(instance, 0, sizeof(*instance));
		instance->life = p->life;
		instance->born = now;
		instance->swap = p->swap;
	}
	/* (asked this frame or the one before: else it was not on the HUD at all) */
	seen = instance->frame == p->frame || instance->frame + 1 == p->frame;
	was_shown = seen && instance->shown;
	if (shown && (!was_shown || (swaps && instance->swap != p->swap)))
	{
		instance->came = now;
		instance->leaving = FALSE;
	}
	if (!shown)
	{
		if (was_shown && slot_tag(widget, ANIM_SLOT_DISAPPEAR))
		{
			instance->leaving = TRUE;
			instance->left = now;
		}
		else if (!seen)
			instance->leaving = FALSE;
	}
	if (flashing && !(seen && instance->flashing))
		instance->flashed = now;
	instance->flashing = flashing;
	instance->shown = shown;
	instance->frame = p->frame;
	instance->swap = p->swap;

	startup_ended = slot_time(widget, ANIM_SLOT_START_UP, now - instance->born, externals, &time);
	if (dies && startup_ended)
		return FALSE;
	if (!shown)
	{
		if (!instance->leaving || slot_time(widget, ANIM_SLOT_DISAPPEAR, now - instance->left, externals, &time))
		{
			instance->leaving = FALSE;
			return FALSE;
		}
		slot = ANIM_SLOT_DISAPPEAR;
	}
	else if (!slot_time(widget, ANIM_SLOT_APPEAR, now - instance->came, externals, &time))
		slot = ANIM_SLOT_APPEAR;
	else if (!slot_time(widget, ANIM_SLOT_START_UP, now - instance->born, externals, &time))
		slot = ANIM_SLOT_START_UP;
	else if (flashing && slot_tag(widget, ANIM_SLOT_FLASHING))
	{
		slot_time(widget, ANIM_SLOT_FLASHING, now - instance->flashed, externals, &time);
		slot = ANIM_SLOT_FLASHING;
	}
	else if ((a = slot_tag(widget, ANIM_SLOT_STEADY)) != NULL)
	{
		/* (one that loops keeps the clock of the HUD's making - the sensor's first ping at the spawn -; one that runs
		once starts when the widget comes) */
		slot_time(widget, ANIM_SLOT_STEADY, now - ((a->flags & (ANIM_FLAG_LOOP | ANIM_FLAG_SEESAW)) ? instance->born : instance->came), externals, &time);
		slot = ANIM_SLOT_STEADY;
	}
	if (slot != NONE && (a = slot_tag(widget, slot)) != NULL)
		pose_apply(a, time, pose);
	if (instance->slot != slot + 1 && anim_log())
	{
		platform_log("h3 hud anims: player %d at %.2f: widget %ld %s: slot %d%s%s (alpha %.2f flash %.2f)", (int)anims.player, now, index, widget->name, slot + 1,
			shown ? "" : ", leaving", flashing ? ", flashing" : "", pose->alpha, pose->flash);
		instance->slot = (short)(slot + 1);
	}
	/* (a pickup's, on top while it lasts) */
	pickup = grenade >= 0 && grenade < 4 ? p->grenade_time[grenade] : p->pickup_time;
	if ((a = slot_tag(widget, ANIM_SLOT_IMPULSE)) != NULL)
	{
		if (pickup >= 0.0 && !slot_time(widget, ANIM_SLOT_IMPULSE, now - pickup, externals, &time))
			pose_apply(a, time, pose);
		/* (a widget that is a pickup's alone - the count's twin - is there for the pickup only) */
		else if (slot == NONE)
			return FALSE;
	}
	return pose->alpha > 0.002f && pose->scale[0] != 0.0f && pose->scale[1] != 0.0f;
}

#else

boolean h3_hud_anims_enabled(void) { return FALSE; }
boolean h3_hud_anims_sweep_hidden(void) { return FALSE; }

#endif
