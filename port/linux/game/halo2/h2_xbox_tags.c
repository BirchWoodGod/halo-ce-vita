/*
H2_XBOX_TAGS.C

The Xbox map source's tag translator (h2_map_source.h): an Xbox Halo 2
map's tags whose layout differs from MCC's made again, in MCC's layout, in
the cache's overlay (h2_cache_overlay_alloc) as the map is opened, so the
makers - written against MCC's tags - read them unchanged.

A translation is a table: for a group, its root's MCC size and the spans
copied from the Xbox's struct (MCC offset, Xbox offset, bytes), and the
blocks in it whose elements differ too, each its own struct table. What a
table does not name is zero in MCC's struct; a block a table does not name
keeps the Xbox's elements (its layout the same in both), its pointer copied
with the span that holds it.

Every table was found by matching the same tags of the owner's own Xbox
maps and MCC maps field by field (work/h2-xbox/tools/layout.py: the values
of each MCC field searched for in the Xbox's struct over every element);
nothing of either program is in it. A table is checked against a tag as it
is applied: an Xbox struct is read whole or the tag is left as it is.

HALO_H2_XBOX_TRANSLATE=0 (h2_cache.c): no tag translated.
*/

/* ---------- headers */

#include "h2_cache.h"
#include "h2_map_source.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(const char *format, ...);

#define H2_ALIGN __attribute__((force_align_arg_pointer))

/* ---------- structures */

struct h2x_span
{
	unsigned short mcc, xb, bytes;
};

struct h2x_struct;

struct h2x_block
{
	/* the block field's offset in MCC's struct and in the Xbox's */
	unsigned short mcc, xb;
	struct h2x_struct const *element;
};

struct h2x_struct
{
	unsigned short mcc_size, xb_size;
	struct h2x_span const *spans;
	short span_count;
	struct h2x_block const *blocks;
	short block_count;
};

struct h2x_group
{
	unsigned long group_tag;
	struct h2x_struct const *root;
};

#define H2X_COUNT(a) ((short)(sizeof(a) / sizeof((a)[0])))
#define H2X_STRUCT(mcc_size, xb_size, spans, blocks) { mcc_size, xb_size, spans, H2X_COUNT(spans), blocks, H2X_COUNT(blocks) }
#define H2X_STRUCT_SPANS(mcc_size, xb_size, spans) { mcc_size, xb_size, spans, H2X_COUNT(spans), NULL, 0 }

/* ---------- the tables */

#include "h2_xbox_tags.inc"

/* ---------- private code */

static unsigned long read_le32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static void write_le32(unsigned char *p, unsigned long v)
{
	p[0] = (unsigned char)v;
	p[1] = (unsigned char)(v >> 8);
	p[2] = (unsigned char)(v >> 16);
	p[3] = (unsigned char)(v >> 24);
}

enum
{
	H2X_MAXIMUM_ELEMENTS = 0x10000,
	H2X_MAXIMUM_DEPTH = 8,
};

static struct
{
	unsigned long structs, bytes, failures;
} h2x_counts;

/* the Xbox's struct at xbox made MCC's into out (mcc_size bytes, zeroed) */
H2_ALIGN static boolean h2x_struct_translate(struct h2_cache *cache, struct h2x_struct const *table, unsigned long xb_address,
	unsigned char *out, int depth)
{
	unsigned char const *in = h2_cache_at(cache, xb_address, table->xb_size);
	short k;

	if (!in || depth > H2X_MAXIMUM_DEPTH)
		return FALSE;
	for (k = 0; k < table->span_count; k++)
	{
		struct h2x_span const *span = &table->spans[k];

		if (span->mcc + span->bytes <= table->mcc_size && span->xb + span->bytes <= table->xb_size)
			memcpy(out + span->mcc, in + span->xb, span->bytes);
	}
	h2x_counts.structs++;
	for (k = 0; k < table->block_count; k++)
	{
		struct h2x_block const *block = &table->blocks[k];
		long count, i;
		unsigned long elements, address;
		unsigned char *made;
		struct h2x_struct const *element = block->element;

		/* (read again: h2_cache_at's bytes are the tag data's, never let go
		for an Xbox map) */
		in = h2_cache_at(cache, xb_address, table->xb_size);
		count = (long)read_le32(in + block->xb);
		elements = read_le32(in + block->xb + 4);
		write_le32(out + block->mcc, 0);
		write_le32(out + block->mcc + 4, 0);
		if (count <= 0 || count > H2X_MAXIMUM_ELEMENTS || !h2_cache_at(cache, elements, (unsigned long)count * element->xb_size))
			continue;
		made = h2_cache_overlay_alloc(cache, (unsigned long)count * element->mcc_size, &address);
		if (!made)
		{
			h2x_counts.failures++;
			continue;
		}
		h2x_counts.bytes += (unsigned long)count * element->mcc_size;
		for (i = 0; i < count; i++)
		{
			if (!h2x_struct_translate(cache, element, elements + (unsigned long)i * element->xb_size,
				made + (unsigned long)i * element->mcc_size, depth + 1))
			{
				h2x_counts.failures++;
			}
		}
		write_le32(out + block->mcc, (unsigned long)count);
		write_le32(out + block->mcc + 4, address);
	}
	return TRUE;
}

/* ---------- public code */

H2_ALIGN void h2_xbox_tags_translate(
	struct h2_cache *cache)
{
	long i, count = h2_cache_tag_count(cache), translated = 0;
	short g;

	if (h2_map_source_kind(cache) != _h2_map_source_xbox)
		return;
	memset(&h2x_counts, 0, sizeof(h2x_counts));
	for (i = 0; i < count; i++)
	{
		struct h2_cache_tag t;

		if (!h2_cache_tag_get(cache, i, &t) || !t.address)
			continue;
		for (g = 0; g < H2X_COUNT(h2x_groups); g++)
		{
			struct h2x_struct const *root = h2x_groups[g].root;
			unsigned char *made;
			unsigned long address;

			if (h2x_groups[g].group_tag != t.group_tag)
				continue;
			made = h2_cache_overlay_alloc(cache, root->mcc_size, &address);
			if (made && h2x_struct_translate(cache, root, t.address, made, 0))
			{
				h2_cache_tag_replace(cache, i, address, root->mcc_size);
				translated++;
			}
			break;
		}
	}
	if (translated)
		platform_log("h2 xbox tags: %s: %ld tags made again in MCC's layout (%lu structs, %lu KB of blocks, %lu not made)",
			h2_cache_name(cache), translated, h2x_counts.structs, h2x_counts.bytes / 1024, h2x_counts.failures);
}
