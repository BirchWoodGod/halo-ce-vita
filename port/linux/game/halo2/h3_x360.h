/*
H3_X360.H

The Xbox 360's Halo 3 maps (the retail disc's, build 11855: cache version
11, big-endian), read by h3_cache.c as if they were MCC's: this unit is the
360 map source's adapter, as h2_map_source.h / h2_xbox_tags.c are Halo 2's
Xbox one.

- The tag section is rebuilt in memory in MCC's layout, little-endian
  (h3x_translate): each tag group's fields lined up with MCC's by the
  tables of h3_x360_tags.inc (written by tools/h3_x360_tables.py
  from the public Assembly plugins' Halo3 and Halo3MCC layouts: offsets and
  sizes, no code). The 360's lightmap BSPs, which are elements of its
  scenario lightmap tag's block, become MCC's lightmap BSP tags ('Lbsp'),
  appended to the tag index.
- A string id's set is its bits 16..23 (MCC: 19..26), each set's place in
  the table a constant of the build (Assembly's H3_StringIDs.xml).
- Resources: the zone and play tags come out of the translation in MCC's
  layout; their pages are raw deflate as MCC's (codec 0, none when -1).
  Their controls (the resources' definitions) are big-endian:
  h3x_swap_control. Their pages' data (vertices, indices, collision) are
  too: the makers that read them call h3x_swap_* when the map is a 360's.
*/

#ifndef __H3_X360_H
#define __H3_X360_H

#include "cseries.h"

enum
{
	H3X_HEADER_SIZE = 0x3000,
	H3X_VERSION = 11,
	/* (the build's text: 11855.07.08.20.2317.halo3_ship, ODST's 13895.09.04.27.2201.atlas_relea) */
	H3X_BUILD_OFFSET = 0x11C,
};

/* the translated tag section */
struct h3x_section
{
	unsigned char *data;        /* MCC's layout, little-endian; an address is an offset in it */
	unsigned long size;
	long tag_count;             /* the map's tags, then the lightmap BSPs made from its sLdT */
	long map_tag_count;
	unsigned long *tag_groups;
	unsigned long *tag_addresses; /* 0: no data (a group the tables do not know) */
	long untranslated;          /* (the log) tags of groups with no table */
};

/* the 360 tag section (big-endian, as in the file; its virtual base and the
index's virtual address from the header) translated; FALSE and why if it
cannot be. A translated pointer is written as MCC writes one: the address
over four (h3_cache.c's address_of_pointer with a virtual base of 0) */
boolean h3x_translate(
	unsigned char const *tags,
	unsigned long tags_size,
	unsigned long virtual_base,
	unsigned long index_address,
	boolean odst,
	struct h3x_section *section,
	char *why,
	long why_size);
void h3x_section_free(
	struct h3x_section *section);

/* whether a 360 header (size bytes of it) is Halo 3: ODST's, build 13895:
its tags are read by ODST's tables (h3_x360_odst_tags.inc) into MCC ODST's
layout, and its string ids by ODST's sets. Halo 3's own discs and the
Mythic map pack's (build 12065, Halo 3's layout) are not */
boolean h3x_header_is_odst(
	unsigned char const *header,
	unsigned long size);

/* a 360 string id's place in the string table (NONE: none), by its game's
sets (odst: h3x_header_is_odst) */
long h3x_string_index(
	boolean odst,
	unsigned long string_id);

/* a resource's control (big-endian, as read) made little-endian, by the
resource type's name: every word swapped, and the 16-bit pairs of the
types that have them; before the fixups are applied */
void h3x_swap_control(
	char const *type_name,
	unsigned char *control,
	unsigned long size,
	unsigned long root);

/* a vertex buffer's bytes (of declaration and stride) made little-endian */
void h3x_swap_vertices(
	short declaration,
	short stride,
	unsigned char *data,
	unsigned long size);
/* 16-bit indices made little-endian */
void h3x_swap16(
	unsigned char *data,
	unsigned long size);
void h3x_swap_collision(
	int k,
	unsigned char *data,
	long count);
void h3x_swap32(
	unsigned char *data,
	unsigned long size);

/* a tiled texture's level's bytes (its sides in blocks, its blocks' bytes) */
unsigned long h3x_tiled_size(
	unsigned long blocks_wide,
	unsigned long blocks_high,
	unsigned long block_bytes);
/* the bytes a tiled level's blocks actually reach: the last block's end
(a level less than 32 blocks high does not fill its last row of tiles: the
retail disc stores Snowbound's aurora_base, 64x16 blocks, in 14336 bytes,
not the padded 16384). Never more than h3x_tiled_size */
unsigned long h3x_tiled_extent(
	unsigned long blocks_wide,
	unsigned long blocks_high,
	unsigned long block_bytes);
/* a 360 texture's level untiled (in: its tiled bytes) into out (linear),
each word of word bytes (2, 4; 1: none) made little-endian; FALSE if in is
short of the tiles */
boolean h3x_untile(
	unsigned char const *in,
	unsigned long in_size,
	unsigned char *out,
	unsigned long blocks_wide,
	unsigned long blocks_high,
	unsigned long block_bytes,
	int word);

/* a 360 texture's level stored linear - not tiled: its bitmap resource's
word 0x30 without bit 0x100 (the retail disc: the small HUD sheets, the
shield meter 311x28, the divider 2x24) - into out: rows of blocks a pitch
of 32 blocks apart (the last row only as wide as the level), each word of
word bytes made little-endian; FALSE if in is short */
#define H3X_TEXTURE_TILED_WORD 0x30
#define H3X_TEXTURE_TILED_BIT 0x100UL
unsigned long h3x_linear_size(
	unsigned long blocks_wide,
	unsigned long blocks_high,
	unsigned long block_bytes);
boolean h3x_unlinear(
	unsigned char const *in,
	unsigned long in_size,
	unsigned char *out,
	unsigned long blocks_wide,
	unsigned long blocks_high,
	unsigned long block_bytes,
	int word);

/* a model's vertices (the 360's rigid, 24 bytes, or skinned, 32 bytes:
compressed position and texture coordinates, packed normal, tangent and
binormal, then nodes and weights) in MCC's layout (36 / 44 bytes: the
frame as 16-bit fractions); NULL if the stride is no 360's. The caller
frees it */
unsigned char *h3x_model_vertices(
	unsigned char const *in,
	long count,
	short stride,
	short *mcc_stride);

/* an animation's data (its static and animated codec blocks, their node
flags, its movement data) made little-endian */
void h3x_swap_animation(
	unsigned char *data,
	unsigned long static_size,
	unsigned long animated_size,
	unsigned long static_flags,
	unsigned long animated_flags,
	unsigned long movement);

/* the same, the level's blocks from (x0, y0) of the tiled surface: the
second of an interleaved pair of small images */
boolean h3x_untile_at(
	unsigned char const *in,
	unsigned long in_size,
	unsigned char *out,
	unsigned long blocks_wide,
	unsigned long blocks_high,
	unsigned long block_bytes,
	int word,
	unsigned long x0,
	unsigned long y0);

#endif
