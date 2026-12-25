/*
PACK_RECORD.H - the modes' made files' records, the same on every build

A file a PC makes for the Vita (and the Vita for itself) holds records of this engine's structures. They are never
written as the build lays a structure out - a 64-bit PC's longs and pointers and padding are not the Vita's - but field
by field: integers little-endian at a fixed width, floats as their bits, a pointer only as whether it is set. These are
the writers and readers (each moves the cursor past what it wrote or read), shared by Halo 3's pixel pack (h3_level.c),
the frozen graphs (h2_animation.c), the first-person and vehicle graphs (h3_weapons.c, h3_vehicles.c) and whatever
Halo 2's made files keep the same way.

A made file ends in a footer of eight 32-bit words, the first its kind's magic and the last its kind's version
(pack_footer_put, pack_footer_get): a reader refuses a file whose magic or version is not its own.
*/

#ifndef __PACK_RECORD_H
#define __PACK_RECORD_H

#include <string.h>

enum { PACK_FOOTER_WORDS = 8, PACK_FOOTER_BYTES = 4 * PACK_FOOTER_WORDS };

static void pack_put(unsigned char **p, unsigned long long value, int bytes)
{
	int k;

	for (k = 0; k < bytes; k++)
		(*p)[k] = (unsigned char)(value >> (8 * k));
	*p += bytes;
}

static unsigned long long pack_get(unsigned char const **p, int bytes)
{
	unsigned long long value = 0;
	int k;

	for (k = 0; k < bytes; k++)
		value |= (unsigned long long)(*p)[k] << (8 * k);
	*p += bytes;
	return value;
}

static void pack_put_float(unsigned char **p, float value)
{
	unsigned int bits;

	memcpy(&bits, &value, 4);
	pack_put(p, bits, 4);
}

static float pack_get_float(unsigned char const **p)
{
	unsigned int bits = (unsigned int)pack_get(p, 4);
	float value;

	memcpy(&value, &bits, 4);
	return value;
}

static void pack_put_double(unsigned char **p, double value)
{
	unsigned long long bits;

	memcpy(&bits, &value, 8);
	pack_put(p, bits, 8);
}

static double pack_get_double(unsigned char const **p)
{
	unsigned long long bits = pack_get(p, 8);
	double value;

	memcpy(&value, &bits, 8);
	return value;
}

static void pack_put_bytes(unsigned char **p, void const *bytes, unsigned long size)
{
	if (size)
		memcpy(*p, bytes, size);
	*p += size;
}

static void pack_get_bytes(unsigned char const **p, void *bytes, unsigned long size)
{
	if (size)
		memcpy(bytes, *p, size);
	*p += size;
}

/* a string field of size bytes: its text to its end, then zeros (what lies past a string's end in memory - another
build's leftovers - is never written) */
static void pack_put_string(unsigned char **p, char const *text, unsigned long size)
{
	unsigned long n;

	for (n = 0; n + 1 < size && text[n]; n++)
		(*p)[n] = (unsigned char)text[n];
	for (; n < size; n++)
		(*p)[n] = 0;
	*p += size;
}

/* (a made file's last 32 bytes) */
static void pack_footer_put(unsigned char *out, unsigned long const *words)
{
	int k;

	for (k = 0; k < PACK_FOOTER_WORDS; k++)
		pack_put(&out, words[k] & 0xFFFFFFFFUL, 4);
}

static void pack_footer_get(unsigned char const *in, unsigned long *words)
{
	int k;

	for (k = 0; k < PACK_FOOTER_WORDS; k++)
		words[k] = (unsigned long)pack_get(&in, 4);
}

#endif
