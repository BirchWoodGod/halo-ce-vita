/*
NATIVE_TAGS.H

A title's tags read where they lie: the parts every title's native tag
reader shares (Halo 3's h3_tags.h, Halo 2's after it). Each title opens its
own maps its own way (its header, its sections, its string ids, its tag
blocks' and references' layouts); what is the same for all of them is here:

- a file's bytes mapped read-only in place (native_file_map), so a tag
  section is the file's own pages: nothing copied, nothing converted, the
  pages shared with the system's file cache and given back under pressure;
- the tag instance table: each tag's groups (its own and its two parents',
  as a cache file's group table holds them), its salt and where its
  definition is - tag_get as a pointer, as the original engines do it;
- a stored 32-bit pointer turned into an offset in the section, by a rule
  each title gives (Halo 3 MCC: the pointer times four less the section's
  virtual base);
- the name-keyed network tag ids (native_tag_key): a tag's group and its
  name in lower case through FNV-1a, which two machines make alike for one
  tag whatever its index in their files.

The engines' own versions, for reference: Aaron Summers' Halo 3 decomp
(summers-aaron, commit f0728e3), include/tag_files/tag_groups.h (tag_get,
tag_block_get_element_with_size) and tu/blamlibxbox/cache_files.cpp
(tag_instance_try_and_get, tag_try_and_get_unsafe, tag_iterator_next).

Read only. Every offset is checked against the section: the file is
anyone's. Host memory only (the C library's): nothing here is in the Xbox
address space, and no 32-bit field ever points to it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __NATIVE_TAGS_H
#define __NATIVE_TAGS_H

#include "cseries.h"

#include <stddef.h>

/* ---------- constants */

enum
{
	/* an offset that is none (no pointer, or outside the section) */
	NATIVE_TAG_NO_OFFSET = 0xFFFFFFFFUL,
	/* a key that is none (NONE's bits) */
	NATIVE_TAG_NO_KEY = 0xFFFFFFFFUL,
};

/* ---------- structures */

/* bytes of a file held in place: mapped read-only where the system can
(data is the first byte asked for), else read into memory of their own.
Mapped on Linux, macOS, Android and the BSDs; not yet on Windows or the
Vita (native_file_mapping_available) */
struct native_file_map
{
	unsigned char const *data;
	unsigned long long size;
	boolean mapped;             /* (FALSE: read into memory) */
	void *base;                 /* (what was mapped or allocated) */
	unsigned long long base_size;
};

/* one tag of the table */
struct native_tag_instance
{
	unsigned long group_tags[3];   /* its group, its parent, its parent's parent (NONE: none) */
	unsigned long offset;          /* its definition's offset in the section (NATIVE_TAG_NO_OFFSET: no data here) */
	unsigned short salt;
	unsigned short group_index;    /* (the file's own group number; 0xFFFF none) */
};

/* a stored pointer's rule: offset = (pointer << shift) - virtual_base */
struct native_tag_pointer_rule
{
	unsigned long long virtual_base;
	int shift;
};

/* a title's tags in place */
struct native_tags
{
	unsigned char const *section;
	unsigned long section_size;
	struct native_tag_pointer_rule pointers;
	long count;
	struct native_tag_instance *instances;
	/* the names (NULL: none): each tag's offset in names, -1 none */
	char const *names;
	unsigned long names_size;
	long const *name_offsets;
	long name_count;
	/* (native_tag_find_key) keys made on first use */
	unsigned long *keys;
	long *key_slots;
	unsigned long key_mask;
	long key_duplicates;
};

/* ---------- prototypes/NATIVE_TAGS.C: files in place */

/* size bytes at offset of the file at path held read-only; FALSE if they
cannot be (not there, too short). allow_mapping FALSE: read into memory */
boolean native_file_map_open(
	struct native_file_map *map,
	char const *path,
	unsigned long long offset,
	unsigned long long size,
	boolean allow_mapping);
void native_file_map_close(
	struct native_file_map *map);
/* (a reader done with its pages for a while) the resident pages given back:
mapped ones are read again from the file when next touched */
void native_file_map_release(
	struct native_file_map *map);
/* whether this build maps files (FALSE: native_file_map reads them) */
boolean native_file_mapping_available(void);

/* ---------- prototypes/NATIVE_TAGS.C: the tag table */

/* an empty table over section (size bytes) with count instances made (all
none); FALSE out of memory. The title fills each instance */
boolean native_tags_begin(
	struct native_tags *tags,
	unsigned char const *section,
	unsigned long section_size,
	struct native_tag_pointer_rule const *pointers,
	long count);
void native_tags_end(
	struct native_tags *tags);

/* a stored pointer's offset in the section, if size bytes there are in it
(NATIVE_TAG_NO_OFFSET: none) */
unsigned long native_tag_offset(
	struct native_tags const *tags,
	unsigned long pointer,
	unsigned long long size);
/* size bytes at offset of the section (NULL: not all in it) */
void const *native_tag_bytes(
	struct native_tags const *tags,
	unsigned long offset,
	unsigned long long size);

/* tag_get: the tag's definition (index: a datum's low 16 bits, or the
absolute index); NULL if it has no data here */
void const *native_tag_get(
	struct native_tags const *tags,
	long index);
/* tag_try_and_get: the definition if the datum's salt and index name a tag
of group_tag or a group under it (NONE: any group); NULL if not */
void const *native_tag_try_get(
	struct native_tags const *tags,
	unsigned long group_tag,
	unsigned long datum);
/* the absolute index a datum names, its salt checked (NONE: none) */
long native_tag_index(
	struct native_tags const *tags,
	unsigned long datum);
/* a tag's datum (salt and index; NONE: none) */
unsigned long native_tag_datum(
	struct native_tags const *tags,
	long index);
/* a tag's group (0: none) */
unsigned long native_tag_group(
	struct native_tags const *tags,
	long index);
/* whether the tag is of group_tag or a group under it */
boolean native_tag_is_group(
	struct native_tags const *tags,
	long index,
	unsigned long group_tag);
/* a tag's name ("" if none) */
char const *native_tag_name(
	struct native_tags const *tags,
	long index);
/* the next tag from *next of group_tag or under it (NONE any), that has
data; NONE past the last (tag_iterator_next) */
long native_tag_next(
	struct native_tags const *tags,
	unsigned long group_tag,
	long *next);
/* the first tag of group_tag (exactly, NONE any) named name (NULL any) that
has data; NONE if none */
long native_tag_find(
	struct native_tags const *tags,
	unsigned long group_tag,
	char const *name);

/* ---------- prototypes/NATIVE_TAGS.C: network ids by name */

/* a tag's key: FNV-1a over its group's four bytes (high first) and its
name in lower case; never 0 nor NATIVE_TAG_NO_KEY (made 1). The same
scheme as Halo 2's h2_tag_map.c (#4372), so both titles share one */
unsigned long native_tag_key(
	unsigned long group_tag,
	char const *name);
/* (two tags of one group and name) the next one's key: the key hashed again
with "#n", n its count from 1 (h2_tag_map.c's way) */
unsigned long native_tag_key_again(
	unsigned long key,
	long occurrence);
/* the table's tag of a key (NONE: none) and a tag's key (NATIVE_TAG_NO_KEY:
none); the keys made on first use, in index order (a second tag of one key
keyed again by its count) */
long native_tag_find_key(
	struct native_tags *tags,
	unsigned long key);
unsigned long native_tag_index_key(
	struct native_tags *tags,
	long index);

#endif
