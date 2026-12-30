/*
H3_FX_TAGS.C

Halo 3's effects tags read once for every Halo 3 mode user (h3_fx_tags.h
says what each is and what is shared).

Which user's code each piece is (three readers made one):
- a property's function read: the menu's (fxm_function_read: its bytes made
  the host's by the cache's endianness - the water's took them big-endian
  always, right on the retail 360 maps only), in the campaign's room (0x200
  bytes), with the water's modifier bytes and constant (0x18);
- a type 8 curve walked: the campaign's (h3fx_segments_value: a segment's
  kind its word's top byte, else its bottom - MCC's); each user's answer to
  a bad curve: the menu's value so far (the water's too: its own - the
  curve left out - made no difference on its maps), the campaign's 1;
- the evaluation: the menu's (fxm_fraction, fxm_value, fxm_color), the
  water's differences as rules (h3_fx_tags.h's H3FXT_RULE_*); the campaign does
  not evaluate here - it samples the functions into Halo 2's (h3_effects.inc);
- a render method's option and map by name: the menu's and campaign's (the
  same code), the water's by-index read of the blend mode and black point
  now by name too;
- a bitmap's sprites: one reader (the menu keeps the sprites of the other
  images: H3FXT_RULE_ALL_IMAGES);
- an emitter's and a particle's fields: every property any of the three read.

The fingerprint: a 64-bit FNV-1a of what a user read, value by value (a
float its bits, a string its characters), so two builds' reads of the same
map can be compared without their structures being alike.
*/

#include "cseries.h"
#include "h3_fx_tags.h"
#include "h3_cache.h"
#include "h3_level.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (the make's sorts and float maths the same on every machine, #4383) */
#include "h3_make_portable.h"

void platform_log(const char *format, ...);

/* ---------- public code: the fingerprint */

int h3fxt_fingerprint_level(void)
{
	static int level = -1;

	if (level < 0)
	{
		char const *v = getenv("HALO_H3_FX_FINGERPRINT");

		level = v ? atoi(v) : 0;
		if (level < 0)
			level = 0;
	}
	return level;
}

void h3fxt_hash_begin(struct h3fxt_hash *h)
{
	h->value = 0xCBF29CE484222325ULL;
	h->count = 0;
}

void h3fxt_hash_bytes(struct h3fxt_hash *h, void const *bytes, unsigned long size)
{
	unsigned char const *p = bytes;
	unsigned long i;

	for (i = 0; i < size; i++)
	{
		h->value ^= p[i];
		h->value *= 0x100000001B3ULL;
	}
	h->count++;
}

void h3fxt_hash_float(struct h3fxt_hash *h, float value)
{
	unsigned int bits;

	memcpy(&bits, &value, 4);
	h3fxt_hash_bytes(h, &bits, 4);
}

void h3fxt_hash_long(struct h3fxt_hash *h, long value)
{
	long long v = value;

	h3fxt_hash_bytes(h, &v, sizeof(v));
}

void h3fxt_hash_string(struct h3fxt_hash *h, char const *text)
{
	h3fxt_hash_bytes(h, text ? text : "", text ? (unsigned long)strlen(text) + 1 : 1);
}

void h3fxt_hash_hash(struct h3fxt_hash *h, struct h3fxt_hash const *other)
{
	h3fxt_hash_bytes(h, &other->value, sizeof(other->value));
	h->count += other->count - 1;
}

void h3fxt_hash_log(char const *user, char const *what, struct h3fxt_hash const *h)
{
	platform_log("h3 fx fingerprint: %s %s: %016llx (%ld values)", user, what, h->value, h->count);
}

float h3fxt_grid_x(int index)
{
	return (float)index / (float)(H3FXT_GRID_X - 1);
}

float h3fxt_grid_range(int index)
{
	return (float)index / (float)(H3FXT_GRID_RANGE - 1);
}

/* ---------- public code: functions */

void h3fxt_function_read(struct h3_cache *cache, unsigned long address, struct h3fxt_function *f)
{
	unsigned char head[4];

	memset(f, 0, sizeof(*f));
	f->constant = h3_cache_readf(cache, address + 0x18);
	if (!h3_cache_read(cache, address, 4, head))
		return;
	f->input = head[0], f->range = head[1], f->modifier = head[2], f->modifier_input = head[3];
	h3fxt_function_data(cache, address + 4, f);
}

/* a function's data alone (a data reference at address: a tag's function with no property about it - a wind's):
what h3fxt_function_read reads past the property's head, into f as it stands */
void h3fxt_function_data(struct h3_cache *cache, unsigned long address, struct h3fxt_function *f)
{
	unsigned char bytes[H3FXT_FUNCTION_BYTES];
	unsigned long size = 0, at = 0, k;

	if (!h3_cache_data(cache, address, &size, &at))
		return;
	f->size = size;
	if (size < 0x20 || size > sizeof(bytes) || !h3_cache_read(cache, at, size, bytes))
		return;
	/* (every word from 4 on a 32-bit value: a 360 map's big-endian) */
	if (h3_cache_is_x360(cache))
	{
		for (k = 4; k + 4 <= size; k += 4)
		{
			unsigned char t = bytes[k];

			bytes[k] = bytes[k + 3], bytes[k + 3] = t;
			t = bytes[k + 1], bytes[k + 1] = bytes[k + 2], bytes[k + 2] = t;
		}
	}
	f->present = TRUE;
	f->little = !h3_cache_is_x360(cache);
	f->type = bytes[0];
	f->flags = bytes[1];
	f->ranged = (bytes[1] & 1) != 0;
	f->colors = bytes[2];
	memcpy(&f->minimum, bytes + 4, 4);
	memcpy(&f->maximum, bytes + 8, 4);
	for (k = 0; k < 4; k++)
	{
		unsigned int v;

		memcpy(&v, bytes + 4 + 4 * k, 4);
		f->color[k][0] = (float)((v >> 16) & 0xFF) / 255.0f;
		f->color[k][1] = (float)((v >> 8) & 0xFF) / 255.0f;
		f->color[k][2] = (float)(v & 0xFF) / 255.0f;
	}
	f->word_count = (long)(size - 0x20) / 4;
	memcpy(f->words, bytes + 0x20, 4 * (size_t)f->word_count);
}

static float h3fxt_clamp01(float v)
{
	return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

static unsigned int h3fxt_word(float const *s)
{
	unsigned int u;

	memcpy(&u, s, 4);
	return u;
}

float h3fxt_curve(float const *s, long words, boolean little, float x, long *used, float *split, long *segments, int *status)
{
	long count, k, at = 1;
	float value = 0.0f;
	boolean found = FALSE;

	*segments = 0;
	*used = words;
	*split = 1.0f;
	*status = H3FXT_CURVE_COUNT;
	if (words < 1)
		return value;
	count = (long)h3fxt_word(s);
	if (count < 1 || count > 16)
		return value;
	for (k = 0; k < count; k++)
	{
		unsigned int w, kind;
		float c[4] = { 0.0f, 0.0f, 0.0f, 0.0f }, end, t = x;

		if (at + 2 > words)
		{
			*status = H3FXT_CURVE_SHORT;
			return value;
		}
		w = h3fxt_word(s + at);
		/* (its first byte: read as the top byte unless that was 0, MCC's padding - 0xCD - was taken for the kind and every
		curve of MCC's files counted bad: its value 1 - a particle's fade over its life held at full, Narrows' man cannon's
		smoke and glow drawn as bright squares, a contrail's colour and width kept to their ends) */
		kind = little ? w & 0xFF : (w >> 24) & 0xFF;
		end = s[at + 1];
		at += 2;
		if (k == 0 && count > 1)
			*split = end;
		if (kind == 4 && at + 2 <= words)
		{
			c[2] = s[at], c[3] = s[at + 1];
			at += 2;
		}
		else if (kind == 7 && at + 4 <= words)
		{
			c[0] = s[at], c[1] = s[at + 1], c[2] = s[at + 2], c[3] = s[at + 3];
			at += 4;
		}
		else if (kind == 10 && at + 7 <= words)
		{
			c[0] = s[at], c[1] = s[at + 1], c[2] = s[at + 2], c[3] = s[at + 3];
			t = s[at + 5] > 0.0f ? h3fxt_clamp01((x - s[at + 4]) / s[at + 5]) : 0.0f;
			at += 7;
		}
		else
		{
			*status = H3FXT_CURVE_KIND;
			return value;
		}
		if (!found && (x <= end || k == count - 1))
		{
			found = TRUE;
			value = ((c[0] * t + c[1]) * t + c[2]) * t + c[3];
		}
	}
	*used = at;
	*segments = count;
	*status = H3FXT_CURVE_OK;
	return value;
}

/* an input's value: the menu's masked index, else (H3FXT_RULE_INPUT_BOUNDS) none past the count */
static float h3fxt_input(float const *inputs, long input_count, unsigned char index, float none, unsigned long rules)
{
	if (rules & H3FXT_RULE_INPUT_BOUNDS)
		return (long)index < input_count ? inputs[index] : none;
	return inputs[index & (input_count - 1)];
}

float h3fxt_fraction(struct h3fxt_function const *f, float const *inputs, long input_count, unsigned long tick, unsigned long rules)
{
	float x = h3fxt_input(inputs, input_count, f->input, 0.0f, rules), r = h3fxt_input(inputs, input_count, f->range, 0.5f, rules), a, b, split;
	float basic = f->ranged ? r : 0.0f;
	long used = 0, more = 0, segments = 0;
	int status;

	switch (f->type)
	{
		case 1:
			return basic;
		case 8:
			a = h3fxt_curve(f->words, f->word_count, f->little, x, &used, &split, &segments, &status);
			if (f->ranged && used < f->word_count)
			{
				b = h3fxt_curve(f->words + used, f->word_count - used, f->little, x, &more, &split, &segments, &status);
				a += (b - a) * r;
			}
			return (rules & H3FXT_RULE_UNCLAMPED) ? a : h3fxt_clamp01(a);
		case 3:
		{
			unsigned int kind;
			float v;

			if (f->word_count < 5)
				return 0.0f;
			/* (its first byte, as a curve's kind: MCC's padding read as the kind made every periodic one noise) */
			kind = f->little ? h3fxt_word(f->words) & 0xFF : (h3fxt_word(f->words) >> 24) & 0xFF;
			if (kind == 0)
				v = 1.0f;
			else if (kind == 1)
				v = 0.0f;
			else if (kind >= 8)
			{
				/* (noise, jitter, wander, spark: a random a tick) */
				unsigned long h = tick * 2654435761UL + 0x9E3779B9UL;

				h ^= h >> 15, h *= 2246822519UL, h ^= h >> 13;
				v = (rules & H3FXT_RULE_NOISE_HELD) ? 1.0f : (float)(h & 0xFFFF) / 65535.0f;
			}
			else
				v = 0.5f - 0.5f * cosf(6.2831853f * (x * f->words[1] + f->words[2]));
			v = f->words[3] + (f->words[4] - f->words[3]) * v;
			return (rules & H3FXT_RULE_UNCLAMPED) ? v : h3fxt_clamp01(v);
		}
		default:
			return 0.0f;
	}
}

float h3fxt_value(struct h3fxt_function const *f, float const *inputs, long input_count, unsigned long tick, unsigned long rules)
{
	float lo = f->minimum, hi = f->maximum, v;

	if (!f->present)
	{
		if (!(rules & H3FXT_RULE_CONSTANT))
			return 0.0f;
		/* (the water's: a basic function of the property's constant) */
		lo = hi = f->constant;
		v = lo + (hi - lo) * 0.0f;
	}
	else
	{
		if ((rules & H3FXT_RULE_CONSTANT) && (!(fabsf(lo) < 1e6f) || !(fabsf(hi) < 1e6f)))
			lo = hi = 0.0f;
		v = lo + (hi - lo) * h3fxt_fraction(f, inputs, input_count, tick, rules);
	}
	if (rules & H3FXT_RULE_MODIFIER)
	{
		if (f->modifier == 1 && (long)f->modifier_input < input_count)
			v += inputs[f->modifier_input];
		else if (f->modifier == 2 && (long)f->modifier_input < input_count)
			v *= inputs[f->modifier_input];
	}
	return v;
}

void h3fxt_color(struct h3fxt_function const *f, float const *inputs, long input_count, unsigned long tick, unsigned long rules, float rgb[3])
{
	float v, const *a, *b;
	short k;

	if (rules & H3FXT_RULE_RAMP_TWO)
	{
		if (!f->present || !f->colors)
		{
			rgb[0] = rgb[1] = rgb[2] = 1.0f;
			return;
		}
		v = h3fxt_clamp01(h3fxt_fraction(f, inputs, input_count, tick, rules));
		for (k = 0; k < 3; k++)
			rgb[k] = f->color[0][k] + (f->color[3][k] - f->color[0][k]) * v;
		return;
	}
	if (!f->present || f->colors < 1 || f->colors > 4)
	{
		rgb[0] = rgb[1] = rgb[2] = 1.0f;
		return;
	}
	if (f->colors == 1)
	{
		memcpy(rgb, f->color[0], sizeof(f->color[0]));
		return;
	}
	v = h3fxt_fraction(f, inputs, input_count, tick, rules);
	if (f->colors == 2)
		a = f->color[0], b = f->color[3];
	else if (f->colors == 3)
	{
		a = v < 0.5f ? f->color[0] : f->color[1], b = v < 0.5f ? f->color[1] : f->color[3];
		v = v < 0.5f ? v * 2.0f : v * 2.0f - 1.0f;
	}
	else
	{
		short piece = v < 1.0f / 3.0f ? 0 : v < 2.0f / 3.0f ? 1 : 2;

		a = f->color[piece], b = f->color[piece + 1];
		v = v * 3.0f - (float)piece;
	}
	for (k = 0; k < 3; k++)
		rgb[k] = a[k] + (b[k] - a[k]) * v;
}

/* ---------- public code: render methods, bitmaps */

short h3fxt_rm_option(struct h3_cache *cache, unsigned long rm, char const *category, char const **name)
{
	struct h3_cache_tag d;
	long definition = h3_cache_reference(cache, rm), count, options, i;
	unsigned long categories, values;

	if (name)
		*name = "";
	if (definition == NONE || !h3_cache_tag_get(cache, definition, &d) || !h3_cache_block(cache, d.address + 0x10, 0x18, &count, &categories) ||
		!h3_cache_block(cache, rm + H3FXT_RM_OPTIONS, 2, &options, &values))
	{
		return -1;
	}
	for (i = 0; i < count && i < options; i++)
	{
		if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, categories + 0x18 * (unsigned long)i)), category))
		{
			short value = h3_cache_read16(cache, values + 2 * (unsigned long)i);
			long option_count;
			unsigned long option_names;

			if (name && value >= 0 && h3_cache_block(cache, categories + 0x18 * (unsigned long)i + 4, 0x1C, &option_count, &option_names) &&
				value < option_count)
				*name = h3_cache_string(cache, h3_cache_read32(cache, option_names + 0x1C * (unsigned long)value));
			return value;
		}
	}
	return -1;
}

long h3fxt_rm_bitmap(struct h3_cache *cache, unsigned long rm, char const *name)
{
	long count, i, post_count, name_count, texture_count;
	unsigned long parameters, post, names, textures;
	/* (a postprocess texture: 0x1C each, Halo 3: ODST's 0x18 - Assembly's ODSTMCC plugin, checked against the hub's 643
	particles: read as 0x1C each, every texture after the first was another's bytes, and a smoke whose base map is the
	white default and whose shape is its alpha map was drawn as plain squares) */
	unsigned long texture_size = h3fxt_odst() ? 0x18 : 0x1C;
	struct h3_cache_tag template_info;

	if (h3_cache_block(cache, rm + H3FXT_RM_PARAMETERS, H3FXT_PRT3_PARAMETER_SIZE, &count, &parameters))
	{
		for (i = 0; i < count; i++)
		{
			unsigned long p = parameters + H3FXT_PRT3_PARAMETER_SIZE * (unsigned long)i;

			if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, p)), name) && h3_cache_reference(cache, p + 8) != NONE)
				return h3_cache_reference(cache, p + 8);
		}
	}
	if (h3_cache_block(cache, rm + H3FXT_RM_POSTPROCESS, 0x8C, &post_count, &post) && post_count > 0 &&
		h3_cache_tag_get(cache, h3_cache_reference(cache, post), &template_info) &&
		h3_cache_block(cache, template_info.address + 0x6C, 4, &name_count, &names) && h3_cache_block(cache, post + 0x10, texture_size, &texture_count, &textures))
	{
		for (i = 0; i < name_count && i < texture_count; i++)
		{
			if (!strcmp(h3_cache_string(cache, h3_cache_read32(cache, names + 4 * (unsigned long)i)), name))
				return h3_cache_reference(cache, textures + texture_size * (unsigned long)i);
		}
	}
	return NONE;
}

long h3fxt_sequence_count(struct h3_cache *cache, long bitm)
{
	struct h3_cache_tag t;
	long count = 0;
	unsigned long sequences;

	if (bitm == NONE || !h3_cache_tag_get(cache, bitm, &t) || !h3_cache_block(cache, t.address + H3FXT_BITM_SEQUENCES, H3FXT_BITM_SEQUENCE_SIZE, &count, &sequences))
		return 0;
	return count;
}

long h3fxt_sprites(struct h3_cache *cache, long bitm, long sequence, unsigned long rules, struct h3fxt_sprite *out, long most)
{
	struct h3_cache_tag t;
	long count = 0, sprite_count = 0, i, n = 0;
	unsigned long sequences, sprites;

	if (bitm == NONE || !h3_cache_tag_get(cache, bitm, &t) || !h3_cache_block(cache, t.address + H3FXT_BITM_SEQUENCES, H3FXT_BITM_SEQUENCE_SIZE, &count, &sequences) ||
		sequence < 0 || sequence >= count ||
		!h3_cache_block(cache, sequences + H3FXT_BITM_SEQUENCE_SIZE * (unsigned long)sequence + H3FXT_SEQUENCE_SPRITES, H3FXT_BITM_SPRITE_SIZE, &sprite_count, &sprites))
	{
		return 0;
	}
	for (i = 0; i < sprite_count && n < most; i++)
	{
		unsigned long at = sprites + H3FXT_BITM_SPRITE_SIZE * (unsigned long)i;
		short image = h3_cache_read16(cache, at), k;

		if (image != 0 && !(rules & H3FXT_RULE_ALL_IMAGES))
			continue;
		out[n].image = image;
		for (k = 0; k < 4; k++)
			out[n].bounds[k] = h3_cache_readf(cache, at + 8 + 4 * (unsigned long)k);
		out[n].registration[0] = h3_cache_readf(cache, at + 0x18);
		out[n].registration[1] = h3_cache_readf(cache, at + 0x1C);
		n++;
	}
	return n;
}

/* ---------- public code: emitters, particles */

boolean h3fxt_odst(void)
{
	static int wanted = -1;

	if (wanted < 0)
		wanted = !(getenv("HALO_H3_FX_ODST") && !atoi(getenv("HALO_H3_FX_ODST")));
	return wanted && h3_level_odst();
}

unsigned long h3fxt_emitter_size(struct h3_cache *cache)
{
	if (!h3fxt_odst())
		return H3FXT_EMITTER_SIZE;
	return h3_cache_is_x360(cache) ? H3FXT_EMITTER_SIZE_ODST_360 : H3FXT_EMITTER_SIZE_ODST;
}

unsigned long h3fxt_emitter_at(unsigned long field)
{
	return field >= 0x8 && h3fxt_odst() ? field + H3FXT_EMITTER_ODST_SHIFT : field;
}

void h3fxt_emitter_read(struct h3_cache *cache, unsigned long address, struct h3fxt_emitter *e)
{
	unsigned char shape = 0;
	short k;

	memset(e, 0, sizeof(*e));
	if (h3_cache_read(cache, address + H3FXT_EMITTER_SHAPE, 1, &shape))
		e->shape = shape;
	for (k = 0; k < 3; k++)
	{
		e->offset_from[k] = h3_cache_readf(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_OFFSET_FROM) + 4 * (unsigned long)k);
		e->offset_to[k] = h3_cache_readf(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_OFFSET_TO) + 4 * (unsigned long)k);
		e->acceleration_from[k] = h3_cache_readf(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_ACCELERATION_ENDS) + 4 * (unsigned long)k);
		e->acceleration_to[k] = h3_cache_readf(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_ACCELERATION_ENDS) + 0xC + 4 * (unsigned long)k);
	}
	if (h3fxt_odst())
	{
		/* (ODST's first end is a vector: the yaw and pitch it points along, as Halo 3's first end's angles) */
		float v[3], flat;

		for (k = 0; k < 3; k++)
			v[k] = h3_cache_readf(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_DIRECTION_ENDS) + 4 * (unsigned long)k);
		flat = sqrtf(v[0] * v[0] + v[1] * v[1]);
		if (flat > 0.0f || v[2] != 0.0f)
		{
			e->direction_angles[0] = flat > 0.0f ? atan2f(v[1], v[0]) : 0.0f;
			e->direction_angles[1] = atan2f(v[2], flat);
		}
	}
	else
	{
		e->direction_angles[0] = h3_cache_readf(cache, address + H3FXT_EMITTER_DIRECTION_ANGLES);
		e->direction_angles[1] = h3_cache_readf(cache, address + H3FXT_EMITTER_DIRECTION_ANGLES + 4);
	}
	e->physics = h3_cache_reference(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_PHYSICS));
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_OFFSET), &e->offset);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_RADIUS), &e->radius);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_ANGLE), &e->angle);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_START), &e->start);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_MAXIMUM), &e->maximum);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_RATE), &e->rate);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_LIFE), &e->life);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_ACCELERATION), &e->acceleration);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_VELOCITY), &e->velocity);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_ROTATION), &e->rotation);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_SPIN), &e->spin);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_SIZE_PROPERTY), &e->size);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_SCALE), &e->scale);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_TINT), &e->tint);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_ALPHA), &e->alpha);
	h3fxt_function_read(cache, address + h3fxt_emitter_at(H3FXT_EMITTER_BLACK_POINT), &e->black_point);
}

boolean h3fxt_particle_read(struct h3_cache *cache, long prt3, struct h3fxt_particle *p)
{
	struct h3_cache_tag t;
	unsigned long a;

	memset(p, 0, sizeof(*p));
	p->model = NONE;
	if (prt3 == NONE || !h3_cache_tag_get(cache, prt3, &t) || t.group_tag != 'prt3' || !t.address)
		return FALSE;
	a = p->address = t.address;
	p->appearance = h3_cache_read32(cache, a + H3FXT_PRT3_APPEARANCE);
	p->billboard = h3_cache_read16(cache, a + H3FXT_PRT3_BILLBOARD);
	p->edge_fade[0] = h3_cache_readf(cache, a + 0x28);
	p->edge_fade[1] = h3_cache_readf(cache, a + 0x2C);
	p->first_sequence = h3_cache_read16(cache, a + H3FXT_PRT3_FIRST_SEQUENCE);
	p->sequence_count = h3_cache_read16(cache, a + H3FXT_PRT3_SEQUENCE_COUNT);
	p->center[0] = h3_cache_readf(cache, a + H3FXT_PRT3_CENTER);
	p->center[1] = h3_cache_readf(cache, a + H3FXT_PRT3_CENTER + 4);
	p->model = h3_cache_reference(cache, a + H3FXT_PRT3_MODEL);
	h3fxt_function_read(cache, a + H3FXT_PRT3_COLOR, &p->color);
	h3fxt_function_read(cache, a + H3FXT_PRT3_INTENSITY, &p->intensity);
	h3fxt_function_read(cache, a + H3FXT_PRT3_ALPHA, &p->alpha);
	h3fxt_function_read(cache, a + H3FXT_PRT3_FRAME, &p->frame);
	h3fxt_function_read(cache, a + H3FXT_PRT3_PALETTE, &p->palette);
	h3fxt_function_read(cache, a + H3FXT_PRT3_ASPECT, &p->aspect);
	return TRUE;
}
