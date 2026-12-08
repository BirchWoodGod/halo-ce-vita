/*
H3_FX_TAGS.C

Halo 3's effects tags read once for every Halo 3 mode user (h3_fx_tags.h
says what each is).

The fingerprint: a 64-bit FNV-1a of what a user read, value by value (a
float its bits, a string its characters), so two builds' reads of the same
map can be compared without their structures being alike.
*/

#include "cseries.h"
#include "h3_fx_tags.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
