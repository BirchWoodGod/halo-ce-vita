/*
H2_CE_MAP.H

(port) The Halo 1 map Halo 2 and Halo 3 modes' kit is made from, when it
is a Custom Edition map or MCC's own (h2_ce_map.c): its identity, its tags
read by the game's own readers of those maps, and their pixels' and
samples' offsets made one space (scene_pack_ce.c's).
*/

#ifndef __H2_CE_MAP_H
#define __H2_CE_MAP_H

#include "cseries.h"

#include <stdint.h>

struct cache_file_source;

enum
{
	/* the most structure BSPs an MCC map's tags name that are kept */
	H2_CE_MAP_MAXIMUM_BSPS = 32,
};

/* a map's cache file header, as far as the kit asks it */
struct h2_ce_map_identity
{
	/* MCC's own (version 13), else Custom Edition's (609) */
	boolean mcc;
	uint32_t file_size;
	uint32_t tag_data_offset;
	uint32_t tag_data_size;
	uint32_t checksum;
	/* its scenario type (CONTENT_MAP_TYPE_*) */
	short scenario_type;
	char name[33];
};

/* an MCC map's structure BSP in its file */
struct h2_ce_map_bsp
{
	uint32_t file_offset;
	uint32_t size;
	uint32_t linked_address;
	uint32_t vertices_offset;
	uint32_t vertices_size;
};

/* a map's tags, read into the reader's memory (data, bytes of them) but
still linked where the map links them (linked_address) */
struct h2_ce_map_tags
{
	unsigned char *data;
	uint32_t bytes;
	uint32_t linked_address;
	/* of them, the resource maps' tags copied in (Custom Edition's) */
	uint32_t resource_tag_bytes;
	int32_t tag_count;
	/* the model data: its offset in the file, its index data's in it, and
	its size */
	uint32_t model_data_offset;
	uint32_t model_index_data_offset;
	uint32_t model_data_bytes;
	/* (MCC's) */
	long bsp_count;
	struct h2_ce_map_bsp bsps[H2_CE_MAP_MAXIMUM_BSPS];
};

/* ---------- the tags, read where they are linked (before they move) */

/* little-endian fields of any alignment */
static inline uint32_t h2_ce_u32(void const *at)
{
	unsigned char const *b = at;

	return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

static inline uint16_t h2_ce_u16(void const *at)
{
	unsigned char const *b = at;

	return (uint16_t)(b[0] | b[1] << 8);
}

static inline void h2_ce_put_u32(void *at, uint32_t value)
{
	unsigned char *b = at;

	b[0] = (unsigned char)value;
	b[1] = (unsigned char)(value >> 8);
	b[2] = (unsigned char)(value >> 16);
	b[3] = (unsigned char)(value >> 24);
}

static inline void h2_ce_put_u16(void *at, uint16_t value)
{
	unsigned char *b = at;

	b[0] = (unsigned char)value;
	b[1] = (unsigned char)(value >> 8);
}

/* the size bytes at a linked address, if they are all in the tags */
unsigned char *h2_ce_tags_at(struct h2_ce_map_tags const *tags, uint32_t address, uint32_t size);
/* the elements of the tag block at field (each element_size bytes), if they
are all in the tags, their count in *count; NULL (and 0) for an empty block,
or one that is not */
unsigned char *h2_ce_tags_block(struct h2_ce_map_tags const *tags, unsigned char const *field, uint32_t element_size,
	uint32_t *count);
/* a tag's instance (32 bytes), its first size bytes, and its name; NULL if
it is not in the tags */
unsigned char *h2_ce_tags_instance(struct h2_ce_map_tags const *tags, int32_t index);
unsigned char *h2_ce_tags_root(struct h2_ce_map_tags const *tags, int32_t index, uint32_t size);
char const *h2_ce_tags_name(struct h2_ce_map_tags const *tags, int32_t index);

/* ---------- reading the map */

/* the map's header: a Custom Edition or MCC Halo 1 map's, uncompressed,
whose tag data is in the file; FALSE if not */
boolean h2_ce_map_identify(struct cache_file_source *source, struct h2_ce_map_identity *identity);

/* the resource maps the kit's map needs beside it (1 << each
resource_map_type): all three for Custom Edition's, none for MCC's */
uint32_t h2_ce_map_resource_maps_needed(struct h2_ce_map_identity const *identity);

/* the map's tags into buffer (room bytes), checked by the game's reader of
its kind: Custom Edition's by its checks (path, as the game opens it, and
its resource maps the maps folder's), MCC's by its MCC reader (source).
FALSE, and why, if it is refused */
boolean h2_ce_map_load(char const *path, char const *map_name, struct cache_file_source *source,
	struct h2_ce_map_identity const *identity, unsigned char *buffer, uint32_t room, struct h2_ce_map_tags *tags,
	char *why, long why_size);

/* each bitmap's pixels and sound's samples in a file beside the map given
an offset in one space: bitmaps.map's past bitmaps_offset, sounds.map's (or
MCC's sound bank's) past sounds_offset, the map's own as they are */
void h2_ce_map_combine(struct h2_ce_map_tags const *tags, uint32_t bitmaps_offset, uint32_t sounds_offset);

/* ---------- made what the builder reads (h2_ce_convert.c) */

/* what the conversion made (logged) */
struct h2_ce_conversion
{
	long shaders_renumbered;
	long chicago_extended_shaders;
	long bitmaps_prepared;
	long bitmaps_made_linear;
	long sounds_ogg_vorbis;
	long permutations_ogg_vorbis;
	long permutations_silent;
	long sounds_unplayable;
	long weapon_functions;
};

/* the tags' shaders, bitmaps, sounds and weapons made the Xbox's where
Halo PC's differ, as the builder and the pack's check read them */
void h2_ce_convert(struct h2_ce_map_tags const *tags, struct h2_ce_conversion *report);

/* what the HUD conversion made (logged) */
struct h2_ce_hud_report
{
	long placements;
	long globals;
	long numbers;
};

/* the HUD interfaces drawn on the Xbox's canvas as the game draws the same
map's: Halo PC's high resolution scale taken in (a Custom Edition map's),
or MCC's canvas brought to the Xbox's (mcc) (h2_ce_hud.c) */
void h2_ce_hud_convert(struct h2_ce_map_tags const *tags, boolean mcc, struct h2_ce_hud_report *report);

/* what giving an MCC map's sounds their samples made (logged) */
struct h2_ce_mcc_sound_report
{
	int32_t mcc_sounds_mapped;
	int32_t mcc_sound_permutations_mapped;
	int32_t mcc_sounds_celt_mapped;
	int32_t mcc_sound_celt_permutations_mapped;
	int32_t mcc_sounds_mismatched;
	int32_t mcc_sounds_unlisted;
	int32_t mcc_sounds_in_celt_banks;
	uint64_t mcc_sound_adpcm_bytes;
	uint64_t mcc_sound_celt_adpcm_bytes;
};

/* an MCC map's sounds given their samples from MCC's banks, as the source
custom_edition_cache_convert_mcc_sounds set says (h2_ce_mcc_sounds.c); none
when it set none */
void h2_ce_mcc_sounds_map(struct h2_ce_map_tags const *tags, struct h2_ce_mcc_sound_report *report);

/* what trimming the pause menus made (logged) */
struct h2_ce_pause_list_report
{
	int pause_menu_trimmed;
	int solo_pause_save_removed;
};

/* the multiplayer pause menu kept to the Xbox's resume and quit, and the
campaign one's SAVE LAST CHECKPOINT taken out (h2_ce_pause_lists.c) */
void h2_ce_pause_lists_trim(struct h2_ce_map_tags const *tags, struct h2_ce_pause_list_report *report);

#endif
