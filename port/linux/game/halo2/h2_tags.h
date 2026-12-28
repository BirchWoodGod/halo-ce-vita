/*
H2_TAGS.H

Halo 2's tags where they lie: the native tag core (docs/halo2-native.md).
A map is opened as its own set's files are, and its tags are read in place
on the tag table shared with Halo 3 (native_tags.h):

- the Xbox's map (cache version 8): the file mapped read-only; a stored
  pointer is an address in the original's tag memory (from 0x80061000, its
  base: the index at the base, the tag data at the top of the resident span,
  the structure BSP between them), turned into a place in the file by
  subtracting its span's base. Nothing is copied or swapped: the Xbox's
  words are little-endian, as ours.
- MCC's map (cache version 13): the file after its header is deflated in
  256 KB chunks, so its image is inflated where it is first read
  (native_pages.h), into memory reserved once; shared.map's beside it, for
  the tags this map lists without data. A stored pointer is its address less
  the map's base (the mask at +0x2D0 less the index's offset).

What is Halo 2's own: its tag blocks (8 bytes: count, pointer) and
references (8: group, datum), its string ids (the index in the low 24 bits),
its structure BSPs (the Xbox's loaded one at a time, at one address) and the
layouts of the few groups the two sets lay out differently.

The layout read is the Xbox's: Halo 2's game code (Kirk's decomp) reads the
Xbox's structs, and the game plays by the Xbox's rules. A tag whose MCC
layout differs (phmo, lsnd, char) is read on MCC's set through its layout
(h2_tag_layout_*): a field asked for at its Xbox offset is found at MCC's.
Every other group is laid out alike on both sets.

A view is good until the map is closed. Reads are safe from any thread
(MCC's pages inflate under a lock); native_tag_find_key makes its keys on
first use (call it once on the opening thread before others do).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H2_TAGS_H
#define __H2_TAGS_H

#include "cseries.h"
#include "../../../common/native/game/native_tags.h"

/* ---------- constants */

enum
{
	H2_TAG_BLOCK_SIZE = 8,
	H2_TAG_REFERENCE_SIZE = 8,
	/* (the most a block's count may be) */
	H2_TAG_COUNT_MAXIMUM = 0x1000000,
	/* the address the Xbox's tag memory begins at (every retail map's) */
	H2_TAGS_XBOX_BASE = 0x80061000UL,
	H2_TAGS_MAXIMUM_STRUCTURES = 32,
};

enum h2_tags_set
{
	_h2_tags_set_xbox = 0,
	_h2_tags_set_mcc,
};

/* ---------- structures */

struct h2_tags;
struct h2_tag_layout;

/* what an open cost (the tests and the log) */
struct h2_tags_stats
{
	unsigned long long open_microseconds;
	/* the files mapped, their bytes (virtual: the system reads what is touched) */
	unsigned long long mapped_bytes;
	/* (MCC) the images reserved, and what of them is inflated so far */
	unsigned long long image_bytes;
	unsigned long long inflated_bytes;
	long pages_inflated;
	/* the C heap's: the tables made at open */
	unsigned long long table_bytes;
};

/* ---------- prototypes/H2_TAGS.C: the map */

/* maps_directory/name.map opened in place (an MCC map's shared.map with it);
NULL and why if not */
struct h2_tags *h2_tags_open(
	char const *maps_directory,
	char const *name,
	char *why,
	long why_size);
void h2_tags_close(
	struct h2_tags *tags);

enum h2_tags_set h2_tags_set(
	struct h2_tags const *tags);
/* its name and its scenario's path, as its header says */
char const *h2_tags_name(
	struct h2_tags const *tags);
char const *h2_tags_scenario_path(
	struct h2_tags const *tags);
/* the tag table (native_tags.h: groups, salts, names, keys) */
struct native_tags *h2_tags_table(
	struct h2_tags *tags);
/* the scenario's and the globals' tag (NONE: none) */
long h2_tags_scenario(
	struct h2_tags const *tags);
long h2_tags_globals(
	struct h2_tags const *tags);
void h2_tags_stats(
	struct h2_tags const *tags,
	struct h2_tags_stats *stats);

/* ---------- prototypes/H2_TAGS.C: tags and fields */

/* tag_get: a tag's definition, its bytes there (index: a datum's low 16
bits, or the absolute index); NULL if it has none here */
void const *h2_tag_get(
	struct h2_tags *tags,
	long index);
/* the definition's bytes (as the index says) */
unsigned long h2_tag_size(
	struct h2_tags const *tags,
	long index);
/* tag_try_and_get: the definition if datum names a tag of group_tag or a
group under it (NONE: any) */
void const *h2_tag_try_get(
	struct h2_tags *tags,
	unsigned long group_tag,
	unsigned long datum);
/* a stored pointer's size bytes (NULL: not all in this map's memory) */
void const *h2_tag_pointer(
	struct h2_tags *tags,
	unsigned long pointer,
	unsigned long long size);

/* a little-endian word, half-word and real at p + at */
unsigned long h2_tag_u32(
	void const *p,
	unsigned long at);
short h2_tag_s16(
	void const *p,
	unsigned long at);
float h2_tag_real(
	void const *p,
	unsigned long at);

/* a tag block at field: its elements (NULL: none, or not all of count *
element_size here) and their count (0 then) */
void const *h2_tag_block(
	struct h2_tags *tags,
	void const *field,
	unsigned long element_size,
	long *count);
/* tag_block_get_element: element index (NULL: past its count, not here) */
void const *h2_tag_block_element(
	struct h2_tags *tags,
	void const *field,
	long index,
	unsigned long element_size);
/* a tag reference at field: the tag it names, its salt checked (NONE: none) */
long h2_tag_reference(
	struct h2_tags const *tags,
	void const *field);
/* the reference's group (0: none) */
unsigned long h2_tag_reference_group(
	void const *field);
/* a string id's text ("" none) */
char const *h2_tags_string(
	struct h2_tags *tags,
	unsigned long string_id);

/* ---------- prototypes/H2_TAGS.C: structure BSPs */

long h2_tags_structure_count(
	struct h2_tags *tags);
/* (the Xbox's: one at a time, at one address, as the original's
cache_files_load_structure_bsp) structure BSP index made the one the BSP's
addresses and its structure and lightmap tags read; MCC's are tags as any
(TRUE). FALSE: no such BSP */
boolean h2_tags_structure_select(
	struct h2_tags *tags,
	long index);
long h2_tags_structure_selected(
	struct h2_tags const *tags);

/* ---------- prototypes/H2_TAGS.C: words of the game's own */

/* the word at field read as bits from now on (the title update's values,
the Xbox's rules on MCC's files): the Xbox's page made the process's own
copy, MCC's image written. FALSE: not this map's, or not here */
boolean h2_tags_word_set(
	struct h2_tags *tags,
	void const *field,
	unsigned long bits);

/* ---------- prototypes/H2_TAGS.C: the layouts that differ */

/* a group's root as this map's set lays it out (NULL: as the Xbox's) */
struct h2_tag_layout const *h2_tag_layout_root(
	struct h2_tags const *tags,
	unsigned long group_tag);
/* the elements of the block at xbox_offset of a struct (NULL: as the Xbox's) */
struct h2_tag_layout const *h2_tag_layout_block(
	struct h2_tag_layout const *layout,
	unsigned long xbox_offset);
/* a struct's size in this set (xbox_size the Xbox's) */
unsigned long h2_tag_layout_size(
	struct h2_tag_layout const *layout,
	unsigned long xbox_size);
/* the field at xbox_offset (size bytes) of a struct laid out so (NULL: not
in this set's struct) */
void const *h2_tag_layout_field(
	struct h2_tag_layout const *layout,
	void const *structure,
	unsigned long xbox_offset,
	unsigned long size);

#endif
