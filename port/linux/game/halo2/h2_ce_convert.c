/*
H2_CE_CONVERT.C

(port) A Custom Edition or MCC Halo 1 map's tags made what the kit's
builder reads (h2_ce_map.h, scene_pack_ce.c): where Halo PC's tags differ
from the Xbox's in what the builder and the pack's check take, they are
made the Xbox's, in the reader's own memory, before they move:

- shaders: Halo PC numbers its shader types one past the Xbox's from
  transparent chicago extended (scex, 7) on, so water is 8 where the
  Xbox's is 7, glass 9, meter 10, plasma 11; each is given its group's
  Xbox number. An extended chicago shader becomes a chicago one (schi):
  its four-stage maps where a chicago shader's are (its two-stage ones
  where it has none: what Halo PC drew on every card then), its extra
  flags moved up to a chicago shader's, the rest padding - as the game
  makes a Custom Edition map's when it loads (ce_models.c,
  ce_shaders_tags_loaded);
- bitmaps: each bitmap points back at the tag that holds it now, by this
  map's handle (one copied in from bitmaps.map came with another map's),
  and is marked as never yet drawn: its runtime fields (texture cache
  index, hardware format, base address) emptied. The tag's color plate,
  which only the tools read, is emptied too. An unswizzled,
  uncompressed 2D bitmap without mipmaps whose sides are not powers of two
  is laid out as a linear one, which is how this build draws such sides
  (Halo: CE Anniversary's HUD message icons, rebuilt by Invader, are not
  marked so);
- sounds: each permutation not yet played, of its own tag. The kit's
  builder makes every permutation Xbox ADPCM (scene_pack_ce.c,
  scene_pack_ce_permutation_write) from what it is: Ogg Vorbis, 16-bit
  PCM or Xbox ADPCM, at the rate the game plays (mono sounds at 22 kHz
  only: a 44 kHz mono sound is halved, its permutations marked
  CUSTOM_EDITION_PERMUTATION_*_HALVED), at most OGG_SOUND_MAXIMUM_ADPCM_BYTES
  each. Here each permutation is given the Xbox ADPCM size it makes (its
  buffer size), the sound the Xbox's compression and rate, and what cannot
  be made so - a permutation of another compression than its sound's
  Ogg Vorbis, Halo PC's IMA ADPCM, ADPCM that is not whole blocks, PCM that
  is not whole frames - silent (its sizes 0) or, for a whole sound, left
  with no pitch ranges, so there is nothing of it to play;
- effects: their flags read as the Xbox's, as the game reads a Custom
  Edition or MCC map's (ce_effect_flags.h: Gearbox moved "must be
  deterministic" up a bit);
- weapons: Halo PC's exported functions "primary firing on" and "secondary
  firing on" (17 and 18) are the Xbox's primary and secondary firing (15
  and 16) - as DamnationCE first read them (MrBruh, OpenCE f823a18d, CC0),
  and as the game reads an MCC map's (mcc_tags.c).

Every block read is checked to lie in the tags (h2_ce_tags_block), and a
tag whose root does not is passed over: the tags are checked whole against
Halo PC's layout after this (h2_ce_check.c), and the pack the builder
writes is checked again, as any pack is, when it is loaded.

Formats: Reclaimers' c20 (shader, bitmap, sound, weapon), and the game's
own definitions (sound_definitions.h, bitmap_group.h).
*/

#include "cseries.h"

#include "cache_file_formats.h"
#include "h2_ce_map.h"
#include "../ce_effect_flags.h"
#include "ogg_sound.h"

#include <string.h>

/* ---------- constants */

enum
{
	INSTANCE_GROUP_OFFSET = 0x00,
	INSTANCE_PARENTS_OFFSET = 0x04,
	INSTANCE_HANDLE_OFFSET = 0x0c,
	NO_GROUP = 0xffffffff,

	/* a shader's type, and a chicago shader's maps and extra flags; an
	extended one's two-stage maps and extra flags (c20, ce_models.c) */
	SHADER_TYPE_OFFSET = 0x24,
	CHICAGO_MAPS_OFFSET = 0x54,
	CHICAGO_EXTRA_FLAGS_OFFSET = 0x60,
	CHICAGO_BYTES = 0x6c,
	CHICAGO_EXTENDED_TWO_STAGE_MAPS_OFFSET = 0x60,
	CHICAGO_EXTENDED_EXTRA_FLAGS_OFFSET = 0x6c,
	CHICAGO_EXTENDED_BYTES = 0x70,
	BLOCK_BYTES = 12,
	SHADER_TYPE_CHICAGO = 6,

	/* a bitmap tag's bitmaps (bitmap_group.h's bitmap_data) */
	BITMAP_COLOR_PLATE_DATA_OFFSET = 0x1c,
	TAG_DATA_BYTES = 0x14,
	BITMAP_BITMAPS_OFFSET = 0x60,
	BITMAP_BYTES = 0x30,
	BITMAP_WIDTH_OFFSET = 0x04,
	BITMAP_HEIGHT_OFFSET = 0x06,
	BITMAP_TYPE_OFFSET = 0x0a,
	BITMAP_FLAGS_OFFSET = 0x0e,
	BITMAP_MIPMAPS_OFFSET = 0x14,
	BITMAP_TAG_INDEX_OFFSET = 0x20,
	BITMAP_CACHE_BLOCK_OFFSET = 0x24,
	BITMAP_HARDWARE_FORMAT_OFFSET = 0x28,
	BITMAP_BASE_ADDRESS_OFFSET = 0x2c,
	BITMAP_TYPE_2D = 0,
	BITMAP_POWER_OF_TWO_FLAG = 0x01,
	BITMAP_COMPRESSED_FLAG = 0x02,
	BITMAP_SWIZZLED_FLAG = 0x08,
	BITMAP_LINEAR_FLAG = 0x10,

	/* a sound (sound_definitions.h's sound_definition), its pitch ranges
	and their permutations */
	SOUND_BYTES = 0xa4,
	SOUND_RATE_OFFSET = 0x06,
	SOUND_ENCODING_OFFSET = 0x6c,
	SOUND_COMPRESSION_OFFSET = 0x6e,
	SOUND_PITCH_RANGES_OFFSET = 0x98,
	PITCH_RANGE_BYTES = 0x48,
	PITCH_RANGE_PERMUTATIONS_OFFSET = 0x3c,
	PERMUTATION_BYTES = 0x7c,
	PERMUTATION_COMPRESSION_OFFSET = 0x28,
	/* (its sound cache's fields: unknown0 to unknown3 there) */
	PERMUTATION_CACHE_BLOCK_OFFSET = 0x2c,
	PERMUTATION_CACHE_ADDRESS_OFFSET = 0x30,
	PERMUTATION_CACHE_TAG_OFFSET = 0x34,
	PERMUTATION_BUFFER_SIZE_OFFSET = 0x38,
	PERMUTATION_RUNTIME_TAG_OFFSET = 0x3c,
	PERMUTATION_SAMPLES_SIZE_OFFSET = 0x40,
	RATE_22KHZ = 0,
	RATE_44KHZ = 1,
	ENCODING_STEREO = 1,
	COMPRESSION_NONE = 0,
	COMPRESSION_XBOX_ADPCM = 1,
	COMPRESSION_OGG_VORBIS = 3,
	/* Xbox ADPCM: a block of 64 frames, 36 bytes a channel */
	ADPCM_BLOCK_FRAMES = 64,

	/* a weapon's exported functions (c20: weapon, "a in" to "d in") */
	WEAPON_BYTES = 0x508,
	WEAPON_FUNCTIONS_OFFSET = 0x330,
	WEAPON_FUNCTION_COUNT = 4,
	FUNCTION_PRIMARY_FIRING = 15,
	FUNCTION_PC_PRIMARY_FIRING_ON = 17,
	FUNCTION_PC_SECONDARY_FIRING_ON = 18,
};

#define GROUP(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

/* the shader groups and the Xbox's number for each (shader_definitions.h's
shader types) */
static struct
{
	uint32_t group;
	short type;
} const shader_types[] =
{
	{ GROUP('s', 'e', 'n', 'v'), 3 },
	{ GROUP('s', 'o', 's', 'o'), 4 },
	{ GROUP('s', 'o', 't', 'r'), 5 },
	{ GROUP('s', 'c', 'h', 'i'), 6 },
	{ GROUP('s', 'c', 'e', 'x'), 6 },
	{ GROUP('s', 'w', 'a', 't'), 7 },
	{ GROUP('s', 'g', 'l', 'a'), 8 },
	{ GROUP('s', 'm', 'e', 't'), 9 },
	{ GROUP('s', 'p', 'l', 'a'), 10 },
};

/* ---------- private code */

static int power_of_two(uint32_t value)
{
	return value && !(value & (value - 1));
}

/* a shader given its group's Xbox type; an extended chicago one made a
chicago one, its instance too */
static void shader_convert(unsigned char *instance, unsigned char *shader, short type, boolean extended,
	struct h2_ce_conversion *report)
{
	if ((short)h2_ce_u16(shader + SHADER_TYPE_OFFSET) != type)
	{
		h2_ce_put_u16(shader + SHADER_TYPE_OFFSET, (uint16_t)type);
		report->shaders_renumbered++;
	}
	if (!extended)
		return;
	{
		uint32_t extra_flags = h2_ce_u32(shader + CHICAGO_EXTENDED_EXTRA_FLAGS_OFFSET);

		if (!h2_ce_u32(shader + CHICAGO_MAPS_OFFSET))
			memcpy(shader + CHICAGO_MAPS_OFFSET, shader + CHICAGO_EXTENDED_TWO_STAGE_MAPS_OFFSET, BLOCK_BYTES);
		memset(shader + CHICAGO_EXTRA_FLAGS_OFFSET, 0, CHICAGO_BYTES - CHICAGO_EXTRA_FLAGS_OFFSET);
		h2_ce_put_u32(shader + CHICAGO_EXTRA_FLAGS_OFFSET, extra_flags);
	}
	h2_ce_put_u32(instance + INSTANCE_GROUP_OFFSET, GROUP('s', 'c', 'h', 'i'));
	h2_ce_put_u32(instance + INSTANCE_PARENTS_OFFSET, GROUP('s', 'h', 'd', 'r'));
	h2_ce_put_u32(instance + INSTANCE_PARENTS_OFFSET + 4, NO_GROUP);
	report->chicago_extended_shaders++;
}

static void bitmaps_convert(struct h2_ce_map_tags const *tags, unsigned char *tag, uint32_t handle,
	struct h2_ce_conversion *report)
{
	uint32_t count, k;
	unsigned char *bitmap = h2_ce_tags_block(tags, tag + BITMAP_BITMAPS_OFFSET, BITMAP_BYTES, &count);

	/* (its color plate is the tools' alone, which no map's player reads:
	none, wherever the map or its resource left it) */
	memset(tag + BITMAP_COLOR_PLATE_DATA_OFFSET, 0, TAG_DATA_BYTES);
	if (!bitmap)
		return;
	for (k = 0; k < count; k++, bitmap += BITMAP_BYTES)
	{
		uint16_t flags = h2_ce_u16(bitmap + BITMAP_FLAGS_OFFSET);
		uint16_t width = h2_ce_u16(bitmap + BITMAP_WIDTH_OFFSET), height = h2_ce_u16(bitmap + BITMAP_HEIGHT_OFFSET);

		h2_ce_put_u32(bitmap + BITMAP_TAG_INDEX_OFFSET, handle);
		h2_ce_put_u32(bitmap + BITMAP_CACHE_BLOCK_OFFSET, 0xffffffff);
		h2_ce_put_u32(bitmap + BITMAP_HARDWARE_FORMAT_OFFSET, 0);
		h2_ce_put_u32(bitmap + BITMAP_BASE_ADDRESS_OFFSET, 0);
		report->bitmaps_prepared++;
		if (h2_ce_u16(bitmap + BITMAP_TYPE_OFFSET) == BITMAP_TYPE_2D && !h2_ce_u16(bitmap + BITMAP_MIPMAPS_OFFSET) &&
			!(flags & (BITMAP_COMPRESSED_FLAG | BITMAP_SWIZZLED_FLAG | BITMAP_LINEAR_FLAG)) && width && height &&
			(!power_of_two(width) || !power_of_two(height)))
		{
			h2_ce_put_u16(bitmap + BITMAP_FLAGS_OFFSET, (uint16_t)((flags | BITMAP_LINEAR_FLAG) & ~BITMAP_POWER_OF_TWO_FLAG));
			report->bitmaps_made_linear++;
		}
	}
}

/* the Xbox ADPCM bytes frames of channels take, halved in rate when
halved; and whether that is at most the most a permutation is given */
static uint32_t adpcm_bytes(uint32_t frames, int channels, boolean halved, boolean *fits)
{
	uint32_t block_bytes = OGG_SOUND_ADPCM_BLOCK_BYTES * (uint32_t)channels;
	uint32_t most = OGG_SOUND_MAXIMUM_ADPCM_BYTES / block_bytes;
	uint32_t blocks;

	if (halved)
		frames = (frames + 1) / 2;
	blocks = (frames + ADPCM_BLOCK_FRAMES - 1) / ADPCM_BLOCK_FRAMES;
	*fits = blocks <= most;
	return (blocks <= most ? blocks : most) * block_bytes;
}

static void sound_convert(struct h2_ce_map_tags const *tags, unsigned char *sound, uint32_t handle,
	struct h2_ce_conversion *report)
{
	short compression = (short)h2_ce_u16(sound + SOUND_COMPRESSION_OFFSET);
	int channels = h2_ce_u16(sound + SOUND_ENCODING_OFFSET) == ENCODING_STEREO ? 2 : 1;
	uint32_t frame_bytes = 2 * (uint32_t)channels;
	uint32_t block_bytes = OGG_SOUND_ADPCM_BLOCK_BYTES * (uint32_t)channels;
	boolean playable = compression == COMPRESSION_NONE || compression == COMPRESSION_XBOX_ADPCM ||
		compression == COMPRESSION_OGG_VORBIS;
	boolean halved = playable && channels == 1 && h2_ce_u16(sound + SOUND_RATE_OFFSET) == RATE_44KHZ;
	uint32_t range_count, r;
	unsigned char *range = h2_ce_tags_block(tags, sound + SOUND_PITCH_RANGES_OFFSET, PITCH_RANGE_BYTES, &range_count);

	if (!range)
		return;
	for (r = 0; r < range_count; r++, range += PITCH_RANGE_BYTES)
	{
		uint32_t count, k;
		unsigned char *permutation = h2_ce_tags_block(tags, range + PITCH_RANGE_PERMUTATIONS_OFFSET, PERMUTATION_BYTES,
			&count);

		if (!permutation)
			continue;
		for (k = 0; k < count; k++, permutation += PERMUTATION_BYTES)
		{
			short own = (short)h2_ce_u16(permutation + PERMUTATION_COMPRESSION_OFFSET);
			uint32_t samples = h2_ce_u32(permutation + PERMUTATION_SAMPLES_SIZE_OFFSET);
			boolean fits;

			/* (not played yet, and its own tag's) */
			h2_ce_put_u32(permutation + PERMUTATION_CACHE_BLOCK_OFFSET, 0xffffffff);
			h2_ce_put_u32(permutation + PERMUTATION_CACHE_ADDRESS_OFFSET, 0);
			h2_ce_put_u32(permutation + PERMUTATION_CACHE_TAG_OFFSET, handle);
			h2_ce_put_u32(permutation + PERMUTATION_RUNTIME_TAG_OFFSET, handle);
			if (compression == COMPRESSION_OGG_VORBIS)
			{
				/* (Halo PC's buffer size: the 16-bit PCM the stream decodes
				to. One that is no whole frames, or more than a permutation
				is given, is scrambled - protected maps -: 0, which the
				builder measures from the stream) */
				uint32_t pcm = h2_ce_u32(permutation + PERMUTATION_BUFFER_SIZE_OFFSET);
				uint32_t bytes = 0;

				if (own != COMPRESSION_OGG_VORBIS)
				{
					playable = FALSE;
					continue;
				}
				if (pcm && !(pcm % frame_bytes))
				{
					bytes = adpcm_bytes(pcm / frame_bytes, channels, halved, &fits);
					if (!fits)
						bytes = 0;
				}
				h2_ce_put_u32(permutation + PERMUTATION_BUFFER_SIZE_OFFSET, bytes);
				report->permutations_ogg_vorbis++;
			}
			else if (own == COMPRESSION_NONE)
			{
				/* (16-bit PCM, encoded by the builder; none if it is no whole
				frames) */
				uint32_t bytes = samples && !(samples % frame_bytes) ?
					adpcm_bytes(samples / frame_bytes, channels, halved, &fits) : 0;

				h2_ce_put_u32(permutation + PERMUTATION_BUFFER_SIZE_OFFSET, bytes);
				if (!bytes)
					report->permutations_silent++;
				else if (halved)
					h2_ce_put_u16(permutation + PERMUTATION_COMPRESSION_OFFSET, CUSTOM_EDITION_PERMUTATION_PCM_HALVED);
			}
			else if (own == COMPRESSION_XBOX_ADPCM)
			{
				/* (as it is, if it is whole blocks; halved by the builder) */
				if (samples % block_bytes)
				{
					h2_ce_put_u32(permutation + PERMUTATION_SAMPLES_SIZE_OFFSET, 0);
					report->permutations_silent++;
				}
				else if (halved && samples)
				{
					uint32_t blocks = (samples / block_bytes + 1) / 2;
					uint32_t most = OGG_SOUND_MAXIMUM_ADPCM_BYTES / block_bytes;

					h2_ce_put_u32(permutation + PERMUTATION_BUFFER_SIZE_OFFSET, (blocks <= most ? blocks : most) * block_bytes);
					h2_ce_put_u16(permutation + PERMUTATION_COMPRESSION_OFFSET, CUSTOM_EDITION_PERMUTATION_XBOX_ADPCM_HALVED);
				}
			}
			else if (!CUSTOM_EDITION_PERMUTATION_IS_MCC_CELT((uint16_t)own))
			{
				/* (an MCC CELT stream is the sound bank's, sized by its
				mapping: h2_ce_mcc_sounds.c) */
				playable = FALSE;
			}
		}
	}
	if (!playable)
	{
		h2_ce_put_u32(sound + SOUND_PITCH_RANGES_OFFSET, 0);
		report->sounds_unplayable++;
		return;
	}
	if (compression == COMPRESSION_OGG_VORBIS)
		report->sounds_ogg_vorbis++;
	h2_ce_put_u16(sound + SOUND_COMPRESSION_OFFSET, COMPRESSION_XBOX_ADPCM);
	if (halved)
		h2_ce_put_u16(sound + SOUND_RATE_OFFSET, RATE_22KHZ);
}

static void weapon_convert(unsigned char *weapon, struct h2_ce_conversion *report)
{
	int k;

	for (k = 0; k < WEAPON_FUNCTION_COUNT; k++)
	{
		unsigned char *function = weapon + WEAPON_FUNCTIONS_OFFSET + 2 * k;
		uint16_t value = h2_ce_u16(function);

		if (value == FUNCTION_PC_PRIMARY_FIRING_ON || value == FUNCTION_PC_SECONDARY_FIRING_ON)
		{
			h2_ce_put_u16(function, (uint16_t)(value - FUNCTION_PC_PRIMARY_FIRING_ON + FUNCTION_PRIMARY_FIRING));
			report->weapon_functions++;
		}
	}
}

/* ---------- public code */

void h2_ce_convert(
	struct h2_ce_map_tags const *tags,
	struct h2_ce_conversion *report)
{
	int32_t index;

	memset(report, 0, sizeof(*report));
	for (index = 0; index < tags->tag_count; index++)
	{
		unsigned char *instance = h2_ce_tags_instance(tags, index);
		uint32_t group, handle;
		unsigned char *root;
		size_t k;

		if (!instance)
			return;
		group = h2_ce_u32(instance + INSTANCE_GROUP_OFFSET);
		handle = h2_ce_u32(instance + INSTANCE_HANDLE_OFFSET);
		if (group == GROUP('b', 'i', 't', 'm'))
		{
			if ((root = h2_ce_tags_root(tags, index, BITMAP_BITMAPS_OFFSET + BLOCK_BYTES)) != NULL)
				bitmaps_convert(tags, root, handle, report);
			continue;
		}
		if (group == GROUP('s', 'n', 'd', '!'))
		{
			if ((root = h2_ce_tags_root(tags, index, SOUND_BYTES)) != NULL)
				sound_convert(tags, root, handle, report);
			continue;
		}
		if (group == GROUP('e', 'f', 'f', 'e'))
		{
			/* (as the game reads a Custom Edition or MCC map's: once more
			reads them the same) */
			if ((root = h2_ce_tags_root(tags, index, 4)) != NULL)
				h2_ce_put_u32(root, (uint32_t)ce_effect_flags_from_gearbox(h2_ce_u32(root)));
			continue;
		}
		if (group == GROUP('w', 'e', 'a', 'p'))
		{
			if ((root = h2_ce_tags_root(tags, index, WEAPON_BYTES)) != NULL)
				weapon_convert(root, report);
			continue;
		}
		for (k = 0; k < sizeof(shader_types) / sizeof(shader_types[0]); k++)
		{
			boolean extended = group == GROUP('s', 'c', 'e', 'x');

			if (shader_types[k].group != group)
				continue;
			if ((root = h2_ce_tags_root(tags, index, extended ? CHICAGO_EXTENDED_BYTES : SHADER_TYPE_OFFSET + 2)) != NULL)
				shader_convert(instance, root, shader_types[k].type, extended, report);
			break;
		}
	}
}
