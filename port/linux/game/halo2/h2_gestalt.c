/*
H2_GESTALT.C

Halo 2 (MCC)'s sound gestalt read for the game (h2_gestalt.h).
*/

/* ---------- headers */

#include "h2_gestalt.h"
#include "h2_map_source.h"

#include <stdlib.h>
#include <string.h>

#undef malloc
#undef free
#undef calloc
#undef realloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */

/* ---------- constants */

enum
{
	GESTALT_BLOCKS = 15,
	GESTALT_CODEC_BLOCK = 0,
	GESTALT_CODECS = 16,
	GESTALT_PLAYBACK_BLOCK = 1,
	GESTALT_SCALE_BLOCK = 2,
	GESTALT_PITCH_PARAMETERS_BLOCK = 4,
	GESTALT_RANGE_BLOCK = 5,
	GESTALT_PERMUTATION_BLOCK = 6,
	GESTALT_CHUNK_BLOCK = 12,
	GESTALT_PROMOTION_BLOCK = 13,
	XBOX_PROMOTION_BLOCK = 9,
	/* (a promotion: its stages (count, address), its counters (count,
	address) and three times; a stage 16 bytes) */
	PROMOTION_BYTES = 28,
	PROMOTION_STAGE_BYTES = 16,

	PLAYBACK_BYTES = 56,
	SCALE_BYTES = 20,
	RANGE_BYTES = 12,
	PERMUTATION_BYTES = 16,
	LANGUAGE_RECORD_BYTES = 8,
	CHUNK_BYTES = 16,
	SOUND_BYTES = 28,
	CHUNK_SIZE_MASK = 0x1FFFFFFF,
	GESTALT_GROUP = 'ugh!',

	/* the Xbox's gestalt (read from the retail maps, field by field
	against MCC's; the block names as the community's Halo 2 Xbox tag layouts
	name them): 11 blocks - playback parameters 0 (56 bytes), scales 1 (20),
	import names 2, pitch range parameters 3, pitch ranges 4 (12),
	permutations 5 (16 bytes: the import name's index at +0, the Xbox ADPCM
	bytes at +8, the first chunk and the chunk count at +12 and +14), custom
	playbacks 6, runtime permutation flags 7, chunks 8 (12 bytes: the raw
	data's pointer, its size - flags in the high bits - and the runtime
	index), promotions 9, extra infos 10. No platform codec table: a snd! tag
	(20 bytes) has its sample rate, encoding and compression at +3..+5. No
	languages: the dialogue is in the maps. A chunk's pointer says its file
	in its top two bits: 0 the map itself, 1 mainmenu.map, 2 shared.map, 3
	single_player_shared.map */
	XBOX_GESTALT_BLOCKS = 11,
	XBOX_PLAYBACK_BLOCK = 0,
	XBOX_SCALE_BLOCK = 1,
	XBOX_PITCH_PARAMETERS_BLOCK = 3,
	PITCH_PARAMETERS_BYTES = 10,
	XBOX_RANGE_BLOCK = 4,
	XBOX_PERMUTATION_BLOCK = 5,
	XBOX_CHUNK_BLOCK = 8,
	XBOX_CHUNK_BYTES = 12,
	XBOX_SOUND_BYTES = 20,
	XBOX_CHUNK_SIZE_MASK = 0x3FFFFFFF,
	XBOX_CHUNK_OFFSET_MASK = 0x3FFFFFFF,
	XBOX_ADPCM_MONO_BLOCK_BYTES = 36,
	XBOX_ADPCM_BLOCK_FRAMES = 64
};

/* ---------- structures */

struct h2_gestalt
{
	struct h2_cache const *cache;
	/* (the Xbox's layout: above) */
	boolean is_xbox;
	long playback_block, scale_block, range_block, permutation_block, promotion_block;
	struct
	{
		unsigned long count;
		unsigned long address;
	} block[GESTALT_BLOCKS];
	/* the chunk lists of the languages (block 12's records) */
	struct
	{
		unsigned long count;
		unsigned long address;
	} languages[H2_SOUND_LANGUAGES];
	long language_count;
	/* the map's own platform codecs (block 0, 3 bytes each: sample rate,
	encoding, compression), which a snd! tag's byte 3 indexes - not the
	same table in every map (shared.map's has 8, zanzibar.map's 4,
	mainmenu.map's 5) */
	long codec_count;
	unsigned char codecs[GESTALT_CODECS][3];
};

/* ---------- private code */

static unsigned long le32(unsigned char const *p)
{
	return (unsigned long)p[0] | (unsigned long)p[1] << 8 | (unsigned long)p[2] << 16 | (unsigned long)p[3] << 24;
}

static short le16s(unsigned char const *p)
{
	return (short)((unsigned)p[0] | (unsigned)p[1] << 8);
}

/* element `index` of block `block`, `bytes` of it, or NULL */
static unsigned char const *element(
	struct h2_gestalt const *gestalt,
	long block,
	long index,
	unsigned long bytes)
{
	if (index < 0 || (unsigned long)index >= gestalt->block[block].count || !gestalt->block[block].address)
		return NULL;
	return (unsigned char const *)h2_cache_at(gestalt->cache, gestalt->block[block].address + (unsigned long)index * bytes, bytes);
}

/* ---------- public code */

struct h2_gestalt *h2_gestalt_open(
	struct h2_cache const *cache)
{
	long count = h2_cache_tag_count(cache);
	long i;

	for (i = 0; i < count; i++)
	{
		struct h2_cache_tag tag;

		if (h2_cache_tag_get(cache, i, &tag) && tag.group_tag == GESTALT_GROUP && tag.address &&
			tag.size >= 8 * GESTALT_BLOCKS)
		{
			unsigned char const *p = (unsigned char const *)h2_cache_at(cache, tag.address, 8 * GESTALT_BLOCKS);
			struct h2_gestalt *gestalt = p ? (struct h2_gestalt *)calloc(1, sizeof(*gestalt)) : NULL;
			long block;

			if (!gestalt)
				return NULL;
			gestalt->cache = cache;
			for (block = 0; block < GESTALT_BLOCKS; block++)
			{
				gestalt->block[block].count = le32(p + 8 * block);
				gestalt->block[block].address = le32(p + 8 * block + 4);
			}
			gestalt->playback_block = GESTALT_PLAYBACK_BLOCK;
			gestalt->scale_block = GESTALT_SCALE_BLOCK;
			gestalt->range_block = GESTALT_RANGE_BLOCK;
			gestalt->permutation_block = GESTALT_PERMUTATION_BLOCK;
			gestalt->promotion_block = GESTALT_PROMOTION_BLOCK;
			if (h2_map_source_kind(cache) == _h2_map_source_xbox)
			{
				gestalt->is_xbox = TRUE;
				for (block = XBOX_GESTALT_BLOCKS; block < GESTALT_BLOCKS; block++)
					gestalt->block[block].count = gestalt->block[block].address = 0;
				gestalt->playback_block = XBOX_PLAYBACK_BLOCK;
				gestalt->scale_block = XBOX_SCALE_BLOCK;
				gestalt->range_block = XBOX_RANGE_BLOCK;
				gestalt->permutation_block = XBOX_PERMUTATION_BLOCK;
				gestalt->promotion_block = XBOX_PROMOTION_BLOCK;
				/* (one chunk list, every language's) */
				gestalt->languages[0].count = gestalt->block[XBOX_CHUNK_BLOCK].count;
				gestalt->languages[0].address = gestalt->block[XBOX_CHUNK_BLOCK].address;
				gestalt->language_count = 1;
				return gestalt;
			}
			/* its platform codecs */
			{
				unsigned long n = gestalt->block[GESTALT_CODEC_BLOCK].count;
				unsigned char const *c;

				if (n > GESTALT_CODECS)
					n = GESTALT_CODECS;
				c = n && gestalt->block[GESTALT_CODEC_BLOCK].address ?
					(unsigned char const *)h2_cache_at(cache, gestalt->block[GESTALT_CODEC_BLOCK].address, n * 3) : NULL;
				if (c)
				{
					memcpy(gestalt->codecs, c, n * 3);
					gestalt->codec_count = (long)n;
				}
			}
			/* the languages' chunk lists */
			if (gestalt->block[GESTALT_CHUNK_BLOCK].count > 0 && gestalt->block[GESTALT_CHUNK_BLOCK].address)
			{
				unsigned long n = gestalt->block[GESTALT_CHUNK_BLOCK].count;
				unsigned char const *l;

				if (n > H2_SOUND_LANGUAGES)
					n = H2_SOUND_LANGUAGES;
				l = (unsigned char const *)h2_cache_at(cache, gestalt->block[GESTALT_CHUNK_BLOCK].address, n * 8);
				if (l)
				{
					unsigned long k;

					for (k = 0; k < n; k++)
					{
						gestalt->languages[k].count = le32(l + 8 * k);
						gestalt->languages[k].address = le32(l + 8 * k + 4);
					}
					gestalt->language_count = (long)n;
				}
			}
			return gestalt;
		}
	}
	return NULL;
}

void h2_gestalt_close(
	struct h2_gestalt *gestalt)
{
	free(gestalt);
}

int h2_gestalt_codec_channels(
	int codec)
{
	switch (codec)
	{
		case H2_SOUND_CODEC_ADPCM_MONO_44:
		case H2_SOUND_CODEC_ADPCM_MONO_22:
		case H2_SOUND_CODEC_ADPCM_MONO_32:
		case H2_SOUND_CODEC_OPUS_MONO:
			return 1;
		case H2_SOUND_CODEC_ADPCM_STEREO_44:
		case H2_SOUND_CODEC_ADPCM_STEREO_44_B:
		case H2_SOUND_CODEC_OPUS_STEREO:
		case H2_SOUND_CODEC_OPUS_STEREO_B:
		/* (the main menu music: its WAVEFORMATEX's, checked as it decodes) */
		case H2_SOUND_CODEC_WMA:
			return 2;
	}
	return 0;
}

long h2_gestalt_codec_rate(
	int codec)
{
	switch (codec)
	{
		case H2_SOUND_CODEC_ADPCM_MONO_44:
		case H2_SOUND_CODEC_ADPCM_STEREO_44:
		case H2_SOUND_CODEC_ADPCM_STEREO_44_B:
		case H2_SOUND_CODEC_WMA:
			return 44100;
		case H2_SOUND_CODEC_ADPCM_MONO_22:
			return 22050;
		case H2_SOUND_CODEC_ADPCM_MONO_32:
			return 32000;
		case H2_SOUND_CODEC_OPUS_STEREO:
		case H2_SOUND_CODEC_OPUS_MONO:
		case H2_SOUND_CODEC_OPUS_STEREO_B:
			return 48000;
	}
	return 0;
}

boolean h2_gestalt_codec_is_opus(
	int codec)
{
	return codec == H2_SOUND_CODEC_OPUS_STEREO || codec == H2_SOUND_CODEC_OPUS_MONO || codec == H2_SOUND_CODEC_OPUS_STEREO_B;
}

/* a snd! tag's codec byte (an index into its map's platform codecs) as
this file's codecs (H2_SOUND_CODEC_...): by the entry's compression - 1
Xbox ADPCM (its encoding 0 mono, 1 stereo; sample rate 0 22 kHz, 1 44.1),
5 Opus (48 kHz), 4 WMA (MCC's mainmenu.map's music: its chunks an
AM_MEDIA_TYPE of WMA version 2 and its packets, in sounds_neutral.dat) -
and, for a compression not known here (3), shared.map's index as the
audit numbered them (the byte as it is) */
static unsigned char h2_gestalt_codec_triple(
	unsigned char const *c,
	unsigned char index)
{
	switch (c[2])
	{
		case 1:
			if (c[1] == 0)
				return c[0] == 0 ? H2_SOUND_CODEC_ADPCM_MONO_22 : c[0] == 2 ? H2_SOUND_CODEC_ADPCM_MONO_32 : H2_SOUND_CODEC_ADPCM_MONO_44;
			if (c[1] == 1 && c[0] == 1)
				return H2_SOUND_CODEC_ADPCM_STEREO_44;
			break;
		case 4:
			return H2_SOUND_CODEC_WMA;
		case 5:
			if (c[1] == 0)
				return H2_SOUND_CODEC_OPUS_MONO;
			if (c[1] == 1)
				return H2_SOUND_CODEC_OPUS_STEREO_B;
			break;
	}
	return index;
}

static unsigned char h2_gestalt_codec(
	struct h2_gestalt const *gestalt,
	unsigned char index)
{
	if (index >= gestalt->codec_count)
		return index;
	return h2_gestalt_codec_triple(gestalt->codecs[index], index);
}

boolean h2_gestalt_sound(
	struct h2_gestalt const *gestalt,
	unsigned long address,
	struct h2_snd *sound)
{
	unsigned char const *p = (unsigned char const *)h2_cache_at(gestalt->cache, address,
		gestalt->is_xbox ? XBOX_SOUND_BYTES : SOUND_BYTES);

	if (!p)
		return FALSE;
	sound->flags = (unsigned short)((unsigned)p[0] | (unsigned)p[1] << 8);
	/* (MCC's flags have two more bits, 10 and 11, ahead of the Xbox's 10 to
	13 - its class distance flags among them -, which are its 12 to 15: put
	where the Xbox has them, the flags read alike for either map; on
	Coagulation every sound both have reads the same) */
	if (!gestalt->is_xbox)
		sound->flags = (unsigned short)((sound->flags & 0x3FF) | ((sound->flags >> 2) & 0x3C00));
	sound->sound_class = p[2];
	/* (the Xbox's: its encoding 2, "codec", a whole ASF file of WMA - the
	announcer's compression 4, the main menu music's 1 -: h2_sound_codec.c) */
	sound->codec = gestalt->is_xbox ? (p[4] == 2 ? H2_SOUND_CODEC_WMA : h2_gestalt_codec_triple(p + 3, 0xFF)) :
		h2_gestalt_codec(gestalt, p[3]);
	sound->playback_index = le16s(p + 6);
	sound->first_range = le16s(p + 8);
	sound->range_count = (signed char)p[10];
	sound->scale_index = (signed char)p[11];
	sound->promotion_index = (signed char)p[12];
	sound->maximum_play_ms = (long)le32(p + 16);
	sound->source_rate = h2_gestalt_codec_rate(sound->codec);
	if (!gestalt->is_xbox && p[3] < gestalt->codec_count)
	{
		/* (its sample rate: 0 22.05 kHz, 1 44.1, 2 32, 3 48 - Opus's) */
		static long const rates[] = { 22050, 44100, 32000, 48000 };
		unsigned char rate_index = gestalt->codecs[p[3]][0];

		sound->source_rate = rate_index < sizeof(rates) / sizeof(rates[0]) ? rates[rate_index] : 0;
	}
	return TRUE;
}

boolean h2_gestalt_playback(
	struct h2_gestalt const *gestalt,
	long index,
	struct h2_snd_playback *playback)
{
	unsigned char const *p = element(gestalt, gestalt->playback_block, index, PLAYBACK_BYTES);
	union
	{
		unsigned long bits;
		float value;
	} u;

	if (!p)
		return FALSE;
#define FLOAT_AT(offset) (u.bits = le32(p + (offset)), u.value)
	playback->minimum_distance = FLOAT_AT(0);
	playback->maximum_distance = FLOAT_AT(4);
	/* (+12 is the maximum bend a second, an engine's pitch) */
	playback->skip_fraction = FLOAT_AT(8);
	playback->gain_db = FLOAT_AT(16);
	playback->gain_variance_db = FLOAT_AT(20);
#undef FLOAT_AT
	playback->pitch_lower_cents = le16s(p + 24);
	playback->pitch_upper_cents = le16s(p + 26);
	return TRUE;
}

boolean h2_gestalt_scale(
	struct h2_gestalt const *gestalt,
	long index,
	struct h2_snd_scale *scale)
{
	unsigned char const *p = element(gestalt, gestalt->scale_block, index, SCALE_BYTES);
	union
	{
		unsigned long bits;
		float value;
	} u;

	if (!p)
		return FALSE;
#define FLOAT_AT(offset) (u.bits = le32(p + (offset)), u.value)
	scale->gain_lower_db = FLOAT_AT(0);
	scale->gain_upper_db = FLOAT_AT(4);
	scale->skip_lower = FLOAT_AT(12);
	scale->skip_upper = FLOAT_AT(16);
#undef FLOAT_AT
	scale->pitch_lower_cents = le16s(p + 8);
	scale->pitch_upper_cents = le16s(p + 10);
	return TRUE;
}

boolean h2_gestalt_promotion(
	struct h2_gestalt const *gestalt,
	long index,
	struct h2_snd_promotion *promotion)
{
	unsigned char const *p = element(gestalt, gestalt->promotion_block, index, PROMOTION_BYTES);
	unsigned long count;
	unsigned long k;
	unsigned char const *q;

	if (!p)
		return FALSE;
	count = le32(p);
	if (count < 1 || count > H2_SOUND_PROMOTION_STAGES)
		return FALSE;
	q = (unsigned char const *)h2_cache_at(gestalt->cache, le32(p + 4), count * PROMOTION_STAGE_BYTES);
	if (!q)
		return FALSE;
	promotion->stage_count = (long)count;
	for (k = 0; k < count; k++)
	{
		struct h2_snd_promotion_stage *stage = &promotion->stages[k];
		unsigned char const *r = q + k * PROMOTION_STAGE_BYTES;
		unsigned long bits = le32(r + 4);

		stage->pitch_range = le16s(r);
		stage->count = le16s(r + 2);
		memcpy(&stage->duration, &bits, sizeof(stage->duration));
		stage->threshold = (long)le32(r + 8);
		stage->increment = (long)le32(r + 12);
		if (!(stage->duration >= 0.f && stage->duration < 3600.f) || stage->threshold < 0 || stage->increment < 0)
			return FALSE;
	}
	return TRUE;
}

boolean h2_gestalt_range(
	struct h2_gestalt const *gestalt,
	long index,
	struct h2_snd_range *range)
{
	unsigned char const *p = element(gestalt, gestalt->range_block, index, RANGE_BYTES);

	if (!p)
		return FALSE;
	range->first_permutation = le16s(p + 8);
	range->permutation_count = le16s(p + 10);
	range->have_pitch = FALSE;
	{
		/* (+2: its record in the pitch range parameters, 10 bytes: the
		natural pitch, the bend bounds and the pitch bounds - block 3 on the
		Xbox, 4 in MCC's) */
		unsigned char const *q = element(gestalt, gestalt->is_xbox ? XBOX_PITCH_PARAMETERS_BLOCK : GESTALT_PITCH_PARAMETERS_BLOCK,
			le16s(p + 2), PITCH_PARAMETERS_BYTES);

		if (q)
		{
			range->have_pitch = TRUE;
			range->natural_pitch_cents = le16s(q);
			range->bend_lower_cents = le16s(q + 2);
			range->bend_upper_cents = le16s(q + 4);
			range->pitch_lower_cents = le16s(q + 6);
			range->pitch_upper_cents = le16s(q + 8);
		}
	}
	return TRUE;
}

boolean h2_gestalt_permutation(
	struct h2_gestalt const *gestalt,
	long index,
	long language,
	struct h2_snd_permutation *permutation)
{
	unsigned char const *p = element(gestalt, gestalt->permutation_block, index, PERMUTATION_BYTES);
	unsigned char const *record;

	if (!p || language < 0 || language >= H2_SOUND_LANGUAGES)
		return FALSE;
	if (gestalt->is_xbox)
	{
		/* (its Xbox ADPCM bytes: 36 a mono block of 64 frames, 72 a stereo
		one's - either way 128 bytes of 16-bit PCM for each 36) */
		permutation->name = (unsigned long)(unsigned short)le16s(p);
		/* (its gain, dB, added to the sound's as it plays) */
		permutation->gain_db = (float)(signed char)p[4];
		permutation->decoded_bytes = le32(p + 8) / XBOX_ADPCM_MONO_BLOCK_BYTES * XBOX_ADPCM_BLOCK_FRAMES * 2;
		permutation->first_chunk = le16s(p + 12);
		permutation->chunk_count = le16s(p + 14);
		return TRUE;
	}
	permutation->name = le32(p);
	permutation->gain_db = 0.f;
	/* (the per-language records: 9 of 8 bytes) */
	record = (unsigned char const *)h2_cache_at(gestalt->cache, le32(p + 12) + (unsigned long)language * LANGUAGE_RECORD_BYTES,
		LANGUAGE_RECORD_BYTES);
	if (!record)
		return FALSE;
	permutation->decoded_bytes = le32(record);
	permutation->first_chunk = le16s(record + 4);
	permutation->chunk_count = le16s(record + 6);
	return TRUE;
}

boolean h2_gestalt_chunk(
	struct h2_gestalt const *gestalt,
	long language,
	long index,
	struct h2_snd_chunk *chunk)
{
	unsigned char const *p;

	if (gestalt->is_xbox)
		language = 0;
	if (language < 0 || language >= gestalt->language_count || index < 0 ||
		(unsigned long)index >= gestalt->languages[language].count || !gestalt->languages[language].address)
		return FALSE;
	if (gestalt->is_xbox)
	{
		p = (unsigned char const *)h2_cache_at(gestalt->cache, gestalt->languages[0].address + (unsigned long)index * XBOX_CHUNK_BYTES,
			XBOX_CHUNK_BYTES);
		if (!p)
			return FALSE;
		chunk->offset = le32(p) & XBOX_CHUNK_OFFSET_MASK;
		chunk->file = (short)(le32(p) >> 30);
		chunk->flags = le32(p + 4);
		chunk->bytes = chunk->flags & XBOX_CHUNK_SIZE_MASK;
		chunk->decoded_bytes = chunk->bytes / XBOX_ADPCM_MONO_BLOCK_BYTES * XBOX_ADPCM_BLOCK_FRAMES * 2;
		return TRUE;
	}
	p = (unsigned char const *)h2_cache_at(gestalt->cache, gestalt->languages[language].address + (unsigned long)index * CHUNK_BYTES,
		CHUNK_BYTES);
	if (!p)
		return FALSE;
	chunk->file = NONE;
	chunk->offset = le32(p);
	chunk->flags = le32(p + 4);
	chunk->bytes = chunk->flags & CHUNK_SIZE_MASK;
	chunk->decoded_bytes = le32(p + 8);
	return TRUE;
}

boolean h2_gestalt_is_xbox(
	struct h2_gestalt const *gestalt)
{
	return gestalt && gestalt->is_xbox;
}
