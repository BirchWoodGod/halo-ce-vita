/*
H3_TAGS.H

Halo 3's tags where they lie: the native tag core (docs/halo3-native.md).
A map opened by h3_cache_open holds its tag section in place - MCC's (cache
version 13) mapped read-only from the file, the Xbox 360's (version 11)
translated once at open into MCC's layout (h3_x360.h) - and a tag table over
it (native_tags.h, shared with Halo 2). Here is what is Halo 3's own: its
tag blocks (12 bytes: count, pointer, definition), references (16: group,
name, name length, datum) and data (20: size, flags, stream position,
pointer, definition), and its stored pointers (MCC's: the address over four;
h3_cache.h). A field is given as a pointer to it, in the section.

As Halo 3's engine reads them (Aaron Summers' Halo 3 decomp, summers-aaron,
commit f0728e3: include/tag_files/tag_types.h s_tag_block, s_tag_reference,
s_tag_data; include/tag_files/tag_groups.h tag_block_get_element_with_size,
tag_data_get_pointer): an element is the block's address plus its index
times its size, a data's bytes are at its address. Every one is checked
against the section here (the file is anyone's).

The views are good until the cache is closed. Reading them is safe from any
thread; native_tag_find_key makes its keys on first use (call it once on the
opening thread before others do).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H3_TAGS_H
#define __H3_TAGS_H

#include "cseries.h"
#include "../../../common/native/game/native_tags.h"

/* ---------- constants */

enum
{
	H3_TAG_BLOCK_SIZE = 0x0C,
	H3_TAG_REFERENCE_SIZE = 0x10,
	H3_TAG_DATA_SIZE = 0x14,
	/* (the most a block's count or a data's size may be: h3_cache.c's limits) */
	H3_TAG_COUNT_MAXIMUM = 0x1000000,
};

/* ---------- prototypes/H3_CACHE.C */

struct h3_cache;

/* the map's tags in place (NULL: not here - the Vita, a map that could not
be mapped) */
struct native_tags *h3_cache_tags(
	struct h3_cache *cache);
/* whether the cache's own reads (h3_cache_at, h3_cache_read ...) are
served from the section in place (HALO_H3_MAPPED_TAGS=0: MCC's through its
blocks, as before) */
boolean h3_cache_in_place(
	struct h3_cache const *cache);

/* ---------- prototypes/H3_TAGS.C */

/* a little-endian word, half-word and real at p + at */
unsigned long h3_tag_u32(
	void const *p,
	unsigned long at);
short h3_tag_s16(
	void const *p,
	unsigned long at);
float h3_tag_real(
	void const *p,
	unsigned long at);

/* a field's offset in the section (NATIVE_TAG_NO_OFFSET: not in it): the
address h3_cache's readers take */
unsigned long h3_tag_offset_of(
	struct native_tags const *tags,
	void const *field);

/* a tag block at field: its elements (NULL: none, or not all of count *
element_size in the section) and their count (0 then) */
void const *h3_tag_block(
	struct native_tags const *tags,
	void const *field,
	unsigned long element_size,
	long *count);
/* tag_block_get_element: element index of the block at field (NULL: past
its count, or not in the section) */
void const *h3_tag_block_element(
	struct native_tags const *tags,
	void const *field,
	long index,
	unsigned long element_size);
/* a tag data at field: its bytes (NULL: empty, or not in the section) and
their size (0 then) */
void const *h3_tag_data(
	struct native_tags const *tags,
	void const *field,
	unsigned long *size);
/* a tag reference at field: the tag it names (its datum's low 16 bits, as
h3_cache_reference reads it; NONE: none, or no data here) */
long h3_tag_reference(
	struct native_tags const *tags,
	void const *field);
/* the reference's group (0: none) */
unsigned long h3_tag_reference_group(
	void const *field);

#endif
