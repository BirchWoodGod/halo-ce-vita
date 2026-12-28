/*
H3_TAGS.C

Halo 3's tag blocks, references and data read where they lie (h3_tags.h).
The layouts are Halo 3's (Aaron Summers' Halo 3 decomp, summers-aaron,
commit f0728e3, include/tag_files/tag_types.h): a block's count at 0 and
pointer at 4; a reference's group at 0 and datum at 0xC; a data's size at 0
and pointer at 0xC. A pointer as MCC stores it: h3_cache.h.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "h3_tags.h"

#include <string.h>

/* ---------- public code */

unsigned long h3_tag_u32(
	void const *p,
	unsigned long at)
{
	unsigned char const *b = (unsigned char const *)p + at;

	return (unsigned long)b[0] | ((unsigned long)b[1] << 8) | ((unsigned long)b[2] << 16) | ((unsigned long)b[3] << 24);
}

short h3_tag_s16(
	void const *p,
	unsigned long at)
{
	unsigned char const *b = (unsigned char const *)p + at;

	return (short)(b[0] | (b[1] << 8));
}

float h3_tag_real(
	void const *p,
	unsigned long at)
{
	unsigned long v = h3_tag_u32(p, at);
	unsigned int w = (unsigned int)v;
	float f;

	memcpy(&f, &w, 4);
	return f;
}

unsigned long h3_tag_offset_of(
	struct native_tags const *tags,
	void const *field)
{
	unsigned char const *p = field;

	if (!tags || !tags->section || !p || p < tags->section || p >= tags->section + tags->section_size)
		return NATIVE_TAG_NO_OFFSET;
	return (unsigned long)(p - tags->section);
}

void const *h3_tag_block(
	struct native_tags const *tags,
	void const *field,
	unsigned long element_size,
	long *count)
{
	unsigned long n, at;

	if (count)
		*count = 0;
	if (h3_tag_offset_of(tags, field) == NATIVE_TAG_NO_OFFSET || !native_tag_bytes(tags, h3_tag_offset_of(tags, field), H3_TAG_BLOCK_SIZE))
		return NULL;
	n = h3_tag_u32(field, 0);
	if (!n || n > H3_TAG_COUNT_MAXIMUM)
		return NULL;
	at = native_tag_offset(tags, h3_tag_u32(field, 4), (unsigned long long)n * element_size);
	if (at == NATIVE_TAG_NO_OFFSET)
		return NULL;
	if (count)
		*count = (long)n;
	return tags->section + at;
}

void const *h3_tag_block_element(
	struct native_tags const *tags,
	void const *field,
	long index,
	unsigned long element_size)
{
	long count;
	unsigned char const *elements = h3_tag_block(tags, field, element_size, &count);

	if (!elements || index < 0 || index >= count)
		return NULL;
	return elements + (unsigned long)index * element_size;
}

void const *h3_tag_data(
	struct native_tags const *tags,
	void const *field,
	unsigned long *size)
{
	unsigned long n, at;

	if (size)
		*size = 0;
	if (h3_tag_offset_of(tags, field) == NATIVE_TAG_NO_OFFSET || !native_tag_bytes(tags, h3_tag_offset_of(tags, field), H3_TAG_DATA_SIZE))
		return NULL;
	n = h3_tag_u32(field, 0);
	if (!n || n > H3_TAG_COUNT_MAXIMUM)
		return NULL;
	at = native_tag_offset(tags, h3_tag_u32(field, 0xC), n);
	if (at == NATIVE_TAG_NO_OFFSET)
		return NULL;
	if (size)
		*size = n;
	return tags->section + at;
}

long h3_tag_reference(
	struct native_tags const *tags,
	void const *field)
{
	unsigned long datum;
	long index;

	if (h3_tag_offset_of(tags, field) == NATIVE_TAG_NO_OFFSET ||
		!native_tag_bytes(tags, h3_tag_offset_of(tags, field), H3_TAG_REFERENCE_SIZE))
	{
		return NONE;
	}
	datum = h3_tag_u32(field, 0xC);
	index = (long)(datum & 0xFFFF);
	if (datum == 0xFFFFFFFFUL || index >= tags->count || tags->instances[index].offset == NATIVE_TAG_NO_OFFSET)
		return NONE;
	return index;
}

unsigned long h3_tag_reference_group(
	void const *field)
{
	unsigned long group = field ? h3_tag_u32(field, 0) : 0;

	return group == 0xFFFFFFFFUL ? 0 : group;
}
