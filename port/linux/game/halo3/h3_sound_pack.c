/*
H3_SOUND_PACK.C

A Halo 3 level's sounds made on a PC for a build with no XMA2 decoder
(h3_sound_pack.h).

Most of a multiplayer level's sounds (the weapons', the announcer's, the
footsteps' and impacts': nine tenths of Guardian's) are in shared.map, which
every level reads. So there are two files: the level's own pack, and one
pack of the shared map's sounds for every level made from it.

	vitamaps/halo3/<level>/<level>.h3sound   the level's: an entry for each
	                                         of its gestalt's permutations, the
	                                         ones whose data is in the level's
	                                         map with their bytes, the ones in
	                                         shared.map by their key
	vitamaps/halo3/sounds/shared.h3sound     the shared map's sounds the
	                                         levels made so far name, by key,
	                                         in the keys' order (each make adds
	                                         the ones it names that it lacks)

A shared sound's key is a 64-bit FNV-1a sum of where its stream lies in the
shared map - its resource's pages' own records (the file, the place, the
sizes, the checksums: h3_cache_page_record) and offsets, the stream's offset
and size in the resource - and its frames, rate and channels: the same in
every level that names it. Every number in the files is little-endian at a
fixed width (pack_record.h), so a 64-bit PC writes what a 32-bit Vita reads.

	a level's pack:
	header, 64 bytes:
	  0  magic 'h3sd'            4  layout version (1)
	  8  the maker's version (H3_SOUND_PACK_VERSION)
	 12  the level's map: size  16  its check (h3_level_vita_map_check: the
	                                compiled folder's manifest gives the same)
	 20  shared.map: size       24  its check
	 28  the gestalt's permutations (the index's entries)
	 32  the entries with sound 36  the index's offset (64)
	 40  the data's offset      44  the data's bytes
	 48  the source's XMA2 bytes 52  the sound's frames, all entries (at their rates)
	 56  the entries in the shared pack   60  zero
	index, 16 bytes an entry, one for each of the gestalt's permutations:
	  0  the entry's offset in the data, or its key's low half (shared)
	  4  its bytes (0: no sound), or its key's high half (shared)
	  8  its frames (the source's count)
	 12  its rate (low 24 bits), its channels (bits 24-30), shared (bit 31)
	data: each own entry's Xbox ADPCM (XBOX_ADPCM_BLOCK_BYTES a channel for
	  each 64 frames, the channels interleaved block by block, as the mixer
	  plays it), one after another
	footer, pack_record.h's eight words: 'h3sd', the entries, the data's
	  offset, its bytes, the maker's version, zero, zero, the layout version

	the shared pack:
	header, 64 bytes: 0 'h3ss', 4 layout (1), 8 the maker's version,
	  12 shared.map's size, 16 its check, 20 the entries, 24 the index's
	  offset (64), 28 the data's offset, 32 the data's bytes, then zeros
	index, 24 bytes an entry, in the keys' order: 0 the key (8 bytes), 8 the
	  offset in the data, 12 the bytes, 16 the frames, 20 rate and channels
	data, footer ('h3ss' ... the layout version) as the level's

The maker reads the map's sound tags (snd!) as h3_sound1.c does: a tag's
codec (XMA2, compression 7, its rate and channels), its pitch ranges in the
gestalt (ugh!) and their permutations, each permutation's chunks one stream
of 2048-byte XMA2 packets in the tag's resource. Each permutation is decoded
by FFmpeg's xma2 decoder (LGPL, the one the desktop builds link and play
these sounds with) to 16-bit PCM and made Xbox ADPCM at its own rate and
channels (xbox_adpcm_encoder.c). Nothing is resampled or mixed down: the
Vita's mixer resamples to its output as it does the PC's samples.

The reader keeps each entry's file, offset and size (8 bytes an entry) and
the two file handles; a permutation is one read. The sound pool is one
memory block (mmap: on the Vita a block of its own, host/vita_memory.c),
handed out first fit with neighbours joined when given back.
*/

#include "cseries.h"
#include "h3_cache.h"
#include "h3_level.h"
#include "made_delta.h"
#include "pack_record.h"
#include "xbox_adpcm_encoder.h"
#include "h3_sound_pack.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(HALO_BINK_FFMPEG)
#include <sys/mman.h>
#endif

#if defined(HALO_BINK_FFMPEG)
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/samplefmt.h>
#endif

/* (the C library's heap: nothing made here is handed to the game's units -
the maker's batches are larger than the 64-bit builds' Xbox window heap) */
#undef malloc
#undef free
#undef realloc
#undef calloc

void platform_log(char const *format, ...);
char const *h3_maps_directory_of(char const *name);
unsigned long long vita_host_time_us(void);

/* ---------- constants */

enum
{
	SOUND_PACK_MAGIC = 0x68337364,      /* 'h3sd' */
	SHARED_PACK_MAGIC = 0x68337373,     /* 'h3ss' */
	SOUND_PACK_LAYOUT = 1,
	SOUND_PACK_HEADER = 64,
	SOUND_PACK_ENTRY = 16,
	SHARED_PACK_ENTRY = 24,
	SOUND_PACK_MAXIMUM_ENTRIES = 1 << 20,
	XMA_PACKET = 2048,
	/* the gestalt (MCC's layout, as translated: h3_sound1.c's) */
	UGH_CODECS = 0x4,
	UGH_PITCH_RANGES = 0x40,
	UGH_PERMUTATIONS = 0x4C,
	UGH_CHUNKS = 0xA4,
};

#define SOUND_PACK_SHARED_BIT 0x80000000UL

/* (a word of a file: little-endian, 32 bits) */
static void put32(unsigned char **p, unsigned long value)
{
	pack_put(p, value & 0xFFFFFFFFUL, 4);
}

static unsigned long get32(unsigned char const **p)
{
	return (unsigned long)pack_get(p, 4);
}

/* ---------- the PC's maker */

#if defined(HALO_BINK_FFMPEG)

/* (the computer's own paths: the C library's rename and remove, not the modes' Xbox ones, h2_port.h) */
#undef rename
#undef remove

static int host_replace(char const *from, char const *to)
{
	/* (Windows renames nothing over a file) */
	remove(to);
	return rename(from, to);
}

struct maker_entry
{
	long resource;
	unsigned long offset, size, frames;
	int channels;
	long rate;
	int sound_class;
	boolean shared;             /* (its stream in shared.map: in the shared pack by key) */
	unsigned long long key;
	/* (made) */
	unsigned char *xma;
	unsigned char *adpcm;
	unsigned long adpcm_bytes;
	boolean wanted;             /* (to be decoded: own, or shared and not in the shared pack yet) */
	unsigned long decode_us;    /* (its decoding's time, on its thread) */
	boolean failed, read_failed;
	/* (a shared one: where its bytes are, in the old shared pack or the file of the new ones) */
	boolean have;
	boolean in_old;
	unsigned long long at;
};

struct maker_batch
{
	struct maker_entry *entries;
	long next, end;
	pthread_mutex_t lock;
};

/* a shared pack's entry (the old one's, read) */
struct shared_entry
{
	unsigned long long key;
	unsigned long offset, bytes, frames, format;
	/* (when merged: from the old file, or the new ones') */
	boolean old;
	unsigned long long at;
};

static unsigned long long key_add(unsigned long long key, void const *bytes, unsigned long size)
{
	unsigned char const *p = bytes;
	unsigned long k;

	for (k = 0; k < size; k++)
		key = (key ^ p[k]) * 0x100000001B3ULL;
	return key;
}

static unsigned long long key_add32(unsigned long long key, unsigned long value)
{
	unsigned char b[4];
	unsigned char *p = b;

	pack_put(&p, value & 0xFFFFFFFFUL, 4);
	return key_add(key, b, 4);
}

/* an entry's XMA2 stream (e->xma, e->size bytes) decoded and made Xbox ADPCM
at its own rate and channels (e->adpcm) */
static boolean entry_make(struct maker_entry *e)
{
	AVCodecContext *context = NULL;
	AVPacket *packet = NULL;
	AVFrame *frame = NULL;
	const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_XMA2);
	struct xbox_adpcm_encoder encoder;
	uint8_t extra[34];
	unsigned long at, mask = e->channels == 2 ? 3 : 4, frames = 0, bytes;
	boolean ok = FALSE;

	/* (a damaged map's frame count: no more than its stream could hold - 64
	samples a byte -, as h3_sound1.c refuses it) */
	if (!codec || e->channels < 1 || e->channels > 2 || e->frames > e->size * 64UL || !e->frames)
		return FALSE;
	bytes = xbox_adpcm_bytes((uint32_t)e->frames, e->channels);
	if (!bytes || !(e->adpcm = calloc(1, bytes)))
		return FALSE;
	/* XMA2WAVEFORMATEX's extension, as h3_sound1.c gives it */
	memset(extra, 0, sizeof(extra));
	extra[0] = 1;
	extra[2] = (uint8_t)mask;
	extra[6] = (uint8_t)e->frames, extra[7] = (uint8_t)(e->frames >> 8), extra[8] = (uint8_t)(e->frames >> 16), extra[9] = (uint8_t)(e->frames >> 24);
	extra[12] = 1;
	extra[31] = 4;
	extra[32] = 1;
	context = avcodec_alloc_context3(codec);
	packet = av_packet_alloc();
	frame = av_frame_alloc();
	if (!context || !packet || !frame)
		goto done;
	context->sample_rate = (int)e->rate;
	av_channel_layout_default(&context->ch_layout, e->channels);
	context->block_align = XMA_PACKET;
	context->extradata = av_mallocz(sizeof(extra) + AV_INPUT_BUFFER_PADDING_SIZE);
	if (!context->extradata)
		goto done;
	memcpy(context->extradata, extra, sizeof(extra));
	context->extradata_size = sizeof(extra);
	if (avcodec_open2(context, codec, NULL) < 0 || !xbox_adpcm_encoder_begin(&encoder, e->adpcm, (uint32_t)bytes, e->channels))
		goto done;
	for (at = 0; at <= e->size; at += XMA_PACKET)
	{
		if (at < e->size)
		{
			if (av_new_packet(packet, XMA_PACKET) < 0)
				break;
			memcpy(packet->data, e->xma + at, XMA_PACKET);
			avcodec_send_packet(context, packet);
			av_packet_unref(packet);
		}
		else
			avcodec_send_packet(context, NULL);
		while (avcodec_receive_frame(context, frame) == 0)
		{
			int n, c, channels = frame->ch_layout.nb_channels;

			/* (wmapro's output is planar floats: as h3_sound1.c, any other format not read) */
			if (frame->format != AV_SAMPLE_FMT_FLTP || channels < 1)
			{
				av_frame_unref(frame);
				continue;
			}
			for (n = 0; n < frame->nb_samples && frames < e->frames; n++, frames++)
			{
				int sample[2];

				for (c = 0; c < e->channels; c++)
				{
					float v = ((float const *)frame->extended_data[c < channels ? c : 0])[n];
					int s = (int)lrintf(v * 32767.0f);

					sample[c] = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
				}
				xbox_adpcm_encoder_frame(&encoder, sample);
			}
			av_frame_unref(frame);
		}
	}
	xbox_adpcm_encoder_finish(&encoder);
	e->adpcm_bytes = bytes;
	ok = frames > 0;
done:
	if (context)
		avcodec_free_context(&context);
	av_packet_free(&packet);
	av_frame_free(&frame);
	if (!ok)
	{
		free(e->adpcm);
		e->adpcm = NULL;
		e->adpcm_bytes = 0;
	}
	return ok;
}

/* (the decoder's tables made once, on this thread, before any decoding thread: the build's FFmpeg has no threads of its
own, so its "once" is a plain flag, and two threads opening their first decoders at once made the tables twice -
"incorrect codes", an assertion in vlc.c) */
static void maker_decoder_tables(void)
{
	static boolean made;
	const AVCodec *codec;
	AVCodecContext *context;
	uint8_t extra[34];

	if (made || !(codec = avcodec_find_decoder(AV_CODEC_ID_XMA2)) || !(context = avcodec_alloc_context3(codec)))
		return;
	memset(extra, 0, sizeof(extra));
	extra[0] = 1;
	extra[2] = 4;
	extra[12] = 1;
	extra[31] = 4;
	extra[32] = 1;
	context->sample_rate = 44100;
	av_channel_layout_default(&context->ch_layout, 1);
	context->block_align = XMA_PACKET;
	if ((context->extradata = av_mallocz(sizeof(extra) + AV_INPUT_BUFFER_PADDING_SIZE)) != NULL)
	{
		memcpy(context->extradata, extra, sizeof(extra));
		context->extradata_size = sizeof(extra);
		made = avcodec_open2(context, codec, NULL) >= 0;
	}
	avcodec_free_context(&context);
}

static void *maker_thread(void *context)
{
	struct maker_batch *batch = context;

	for (;;)
	{
		long k;

		pthread_mutex_lock(&batch->lock);
		k = batch->next < batch->end ? batch->next++ : NONE;
		pthread_mutex_unlock(&batch->lock);
		if (k == NONE)
			break;
		if (batch->entries[k].xma)
		{
			unsigned long long t0 = vita_host_time_us();

			if (!entry_make(&batch->entries[k]))
				batch->entries[k].failed = TRUE;
			batch->entries[k].decode_us = (unsigned long)(vita_host_time_us() - t0);
		}
		free(batch->entries[k].xma);
		batch->entries[k].xma = NULL;
	}
	return NULL;
}

/* the permutations every sound tag of the map names, as h3_sound1.c reads them */
static long maker_gather(struct h3_cache *cache, struct maker_entry *entries, long count)
{
	long tags = h3_cache_tag_count(cache), tag, gathered = 0;
	long gestalt = h3_cache_find_tag(cache, 'ugh!', NULL), codec_count, range_count, permutation_count, chunk_count;
	unsigned long codecs, ranges, permutations, chunks;
	struct h3_cache_tag g;

	if (gestalt == NONE || !h3_cache_tag_get(cache, gestalt, &g) || !g.address ||
		!h3_cache_block(cache, g.address + UGH_CODECS, 3, &codec_count, &codecs) ||
		!h3_cache_block(cache, g.address + UGH_PITCH_RANGES, 0xC, &range_count, &ranges) ||
		!h3_cache_block(cache, g.address + UGH_PERMUTATIONS, 0x14, &permutation_count, &permutations) ||
		!h3_cache_block(cache, g.address + UGH_CHUNKS, 0x20, &chunk_count, &chunks) || permutation_count != count)
	{
		return -1;
	}
	for (tag = 0; tag < tags; tag++)
	{
		struct h3_cache_tag t;
		unsigned char const *head, *codec;
		short codec_index, first_range;
		long range_number, r, channels, rate;
		unsigned long resource;

		if (!h3_cache_tag_get(cache, tag, &t) || t.group_tag != 'snd!' || !t.address || !(head = h3_cache_at(cache, t.address, 8)))
			continue;
		range_number = head[3];
		codec_index = h3_cache_read16(cache, t.address + 4);
		first_range = h3_cache_read16(cache, t.address + 6);
		resource = h3_cache_read32(cache, t.address + 0x18);
		if (codec_index < 0 || codec_index >= codec_count || first_range < 0 || first_range + range_number > range_count ||
			!(codec = h3_cache_at(cache, codecs + 3 * (unsigned long)codec_index, 3)) || codec[2] != 7 || resource == 0xFFFFFFFFUL)
		{
			continue;
		}
		channels = codec[1] == 1 ? 2 : 1;
		rate = codec[0] == 1 ? 44100 : codec[0] == 2 ? 32000 : codec[0] == 3 ? 48000 : 22050;
		for (r = 0; r < range_number; r++)
		{
			unsigned long encoded = h3_cache_read32(cache, ranges + 0xC * (unsigned long)(first_range + r) + 8);
			long first = (long)(encoded & 0xFFFFF), n = (long)((encoded >> 20) & 0x3F), k;

			if (first + n > permutation_count)
				continue;
			for (k = 0; k < n; k++)
			{
				long p = first + k, first_chunk, chunk_number, c;
				unsigned long pa = permutations + 0x14 * (unsigned long)p;
				struct maker_entry *e = &entries[p];

				if (e->size)
					continue;
				first_chunk = (long)h3_cache_read32(cache, pa + 8);
				chunk_number = h3_cache_read16(cache, pa + 0xC);
				if (chunk_number < 1 || first_chunk < 0 || first_chunk + chunk_number > chunk_count)
					continue;
				e->offset = h3_cache_read32(cache, chunks + 0x20 * (unsigned long)first_chunk);
				e->size = h3_cache_read32(cache, chunks + 0x20 * (unsigned long)first_chunk + 4) & 0x3FFFFFFUL;
				for (c = 1; c < chunk_number; c++)
				{
					unsigned long at = chunks + 0x20 * (unsigned long)(first_chunk + c);

					if (h3_cache_read32(cache, at) != e->offset + e->size)
						break;
					e->size += h3_cache_read32(cache, at + 4) & 0x3FFFFFFUL;
				}
				e->frames = h3_cache_read32(cache, pa + 4);
				e->channels = (int)channels;
				e->rate = rate;
				e->resource = (long)(resource & 0xFFFF);
				e->sound_class = head[2] < 64 ? head[2] : 63;
				if (c < chunk_number || !e->size || e->size % XMA_PACKET || !e->frames)
				{
					e->size = 0;
					continue;
				}
				gathered++;
			}
		}
	}
	return gathered;
}

/* where an entry's stream lies: in the level's map or in a shared map, its key (a shared one's) */
static boolean entry_place(struct h3_cache *cache, struct maker_entry *e, struct h3_resource const *r)
{
	unsigned char record[H3_CACHE_PAGE_RECORD_SIZE];
	unsigned long long key = 14695981039346656037ULL;
	int part;

	e->shared = FALSE;
	for (part = 0; part < 2; part++)
	{
		if (r->page[part] == NONE)
		{
			key = key_add32(key, 0xFFFFFFFFUL);
			continue;
		}
		if (!h3_cache_page_record(cache, r->page[part], record, sizeof(record)))
			return FALSE;
		/* (the record's file: -1 the level's own map) */
		if ((short)(record[4] | (record[5] << 8)) >= 0)
			e->shared = TRUE;
		key = key_add(key, record + 4, sizeof(record) - 4);
		key = key_add32(key, r->offset[part]);
		key = key_add32(key, r->part_size[part]);
	}
	key = key_add32(key, e->offset);
	key = key_add32(key, e->size);
	key = key_add32(key, e->frames);
	key = key_add32(key, ((unsigned long)e->channels << 24) | (unsigned long)e->rate);
	e->key = key;
	return TRUE;
}

/* the shared pack at path read (its index; its data stays in the file): the entries in keys' order, NULL none (or not
of this shared map or maker) */
static struct shared_entry *shared_read(char const *path, unsigned long shared_size, unsigned long shared_check, long *count,
	FILE **file_out)
{
	FILE *platform_host_fopen(const char *path, const char *mode);
	unsigned char header[SOUND_PACK_HEADER], *index = NULL;
	unsigned char const *q = header;
	struct shared_entry *entries = NULL;
	unsigned long v[9];
	FILE *file = platform_host_fopen(path, "rb");
	long k;

	*count = 0;
	*file_out = NULL;
	if (!file)
		return NULL;
	if (fread(header, 1, sizeof(header), file) != sizeof(header))
		goto fail;
	for (k = 0; k < 9; k++)
		v[k] = get32(&q);
	if (v[0] != SHARED_PACK_MAGIC || v[1] != SOUND_PACK_LAYOUT || v[2] != H3_SOUND_PACK_VERSION || v[3] != shared_size ||
		v[4] != shared_check || v[5] > SOUND_PACK_MAXIMUM_ENTRIES || v[6] != SOUND_PACK_HEADER ||
		v[7] != SOUND_PACK_HEADER + v[5] * (unsigned long)SHARED_PACK_ENTRY)
	{
		goto fail;
	}
	entries = calloc(v[5] ? v[5] : 1, sizeof(*entries));
	index = malloc(v[5] ? v[5] * SHARED_PACK_ENTRY : 1);
	if (!entries || !index || fread(index, SHARED_PACK_ENTRY, v[5], file) != v[5])
		goto fail;
	for (k = 0, q = index; k < (long)v[5]; k++)
	{
		entries[k].key = pack_get(&q, 8);
		entries[k].offset = get32(&q);
		entries[k].bytes = get32(&q);
		entries[k].frames = get32(&q);
		entries[k].format = get32(&q);
		entries[k].old = TRUE;
		entries[k].at = v[7] + entries[k].offset;
		if (k && entries[k].key <= entries[k - 1].key)
			goto fail;
	}
	free(index);
	*count = (long)v[5];
	*file_out = file;
	return entries;
fail:
	free(index);
	free(entries);
	fclose(file);
	return NULL;
}

static long shared_find(struct shared_entry const *entries, long count, unsigned long long key)
{
	long lo = 0, hi = count - 1;

	while (lo <= hi)
	{
		long mid = lo + (hi - lo) / 2;

		if (entries[mid].key == key)
			return mid;
		if (entries[mid].key < key)
			lo = mid + 1;
		else
			hi = mid - 1;
	}
	return NONE;
}

static int shared_compare(void const *a, void const *b)
{
	struct shared_entry const *x = a, *y = b;

	return x->key < y->key ? -1 : x->key > y->key ? 1 : 0;
}

/* (the data's order: the old pack's entries where they were, then the new ones as they were added) */
static int shared_data_compare(void const *a, void const *b)
{
	struct shared_entry const *x = *(struct shared_entry const *const *)a, *y = *(struct shared_entry const *const *)b;

	if (x->old != y->old)
		return x->old ? -1 : 1;
	return x->at < y->at ? -1 : x->at > y->at ? 1 : 0;
}

/* bytes copied from one file's place to another's end */
static boolean file_copy(FILE *from, unsigned long long at, unsigned long bytes, FILE *to)
{
	unsigned char buffer[65536];

	if (fseek(from, (long)at, SEEK_SET) != 0)
		return FALSE;
	while (bytes)
	{
		unsigned long n = bytes < sizeof(buffer) ? bytes : (unsigned long)sizeof(buffer);

		if (fread(buffer, 1, n, from) != n || fwrite(buffer, 1, n, to) != n)
			return FALSE;
		bytes -= n;
	}
	return TRUE;
}

/* the shared pack written again at path: the old one's entries and the new ones (their bytes in added); the index in
keys' order, the data with the old entries' bytes first, in their old order, and the new ones after them - so the file a
card has is the new one's chunks but for the index and the end, and a send carries little more than what was added */
static boolean shared_write(char const *path, struct shared_entry *entries, long count, FILE *old, FILE *added,
	unsigned long shared_size, unsigned long shared_check, char *why, long why_size)
{
	FILE *platform_host_fopen(const char *path, const char *mode);
	char temporary[700];
	unsigned char header[SOUND_PACK_HEADER], raw[PACK_FOOTER_BYTES], *index, *q;
	unsigned long data_offset = SOUND_PACK_HEADER + (unsigned long)count * SHARED_PACK_ENTRY, data_bytes = 0, footer[PACK_FOOTER_WORDS];
	struct shared_entry **order = NULL;
	FILE *file = NULL;
	long k;
	boolean ok = FALSE;

	qsort(entries, (size_t)count, sizeof(*entries), shared_compare);
	snprintf(temporary, sizeof(temporary), "%s.new", path);
	if (!(index = malloc(count ? (size_t)count * SHARED_PACK_ENTRY : 1)) || !(order = malloc(count ? (size_t)count * sizeof(*order) : 1)) ||
		!(file = platform_host_fopen(temporary, "wb")))
	{
		free(index);
		free(order);
		snprintf(why, (size_t)why_size, "%s cannot be written", temporary);
		return FALSE;
	}
	if (fseek(file, (long)data_offset, SEEK_SET) != 0)
		goto done;
	for (k = 0; k < count; k++)
		order[k] = &entries[k];
	qsort(order, (size_t)count, sizeof(*order), shared_data_compare);
	for (k = 0; k < count; k++)
	{
		struct shared_entry *e = order[k];

		if (!file_copy(e->old ? old : added, e->at, e->bytes, file))
			goto done;
		e->offset = data_bytes;
		data_bytes += e->bytes;
	}
	for (k = 0, q = index; k < count; k++)
	{
		struct shared_entry const *e = &entries[k];

		pack_put(&q, e->key, 8);
		put32(&q, e->offset);
		put32(&q, e->bytes);
		put32(&q, e->frames);
		put32(&q, e->format);
	}
	q = header;
	put32(&q, SHARED_PACK_MAGIC);
	put32(&q, SOUND_PACK_LAYOUT);
	put32(&q, H3_SOUND_PACK_VERSION);
	put32(&q, shared_size);
	put32(&q, shared_check);
	put32(&q, (unsigned long)count);
	put32(&q, SOUND_PACK_HEADER);
	put32(&q, data_offset);
	put32(&q, data_bytes);
	while (q < header + sizeof(header))
		put32(&q, 0);
	footer[0] = SHARED_PACK_MAGIC;
	footer[1] = (unsigned long)count;
	footer[2] = data_offset;
	footer[3] = data_bytes;
	footer[4] = H3_SOUND_PACK_VERSION;
	footer[5] = footer[6] = 0;
	footer[7] = SOUND_PACK_LAYOUT;
	pack_footer_put(raw, footer);
	ok = fwrite(raw, 1, sizeof(raw), file) == sizeof(raw) && fseek(file, 0, SEEK_SET) == 0 &&
		fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
		fwrite(index, SHARED_PACK_ENTRY, (size_t)count, file) == (size_t)count;
done:
	if (fclose(file) != 0)
		ok = FALSE;
	free(index);
	free(order);
	if (!ok)
	{
		snprintf(why, (size_t)why_size, "%s cannot be written (out of disk space?)", temporary);
		return FALSE;
	}
	return TRUE;
}

boolean h3_sound_pack_write(struct h3_cache *cache, char const *map_name, char const *path, char const *shared_path, char *summary,
	long summary_size, char *why, long why_size)
{
	FILE *platform_host_fopen(const char *path, const char *mode);
	long gestalt = h3_cache_find_tag(cache, 'ugh!', NULL), count = 0, gathered, k, made = 0, failed = 0, shared_count = 0;
	long old_count = 0, added_count = 0, merged_count = 0;
	unsigned long class_bytes[64], class_frames[64], class_count[64], read_failed = 0, own_bytes = 0, added_bytes = 0;
	unsigned long data_bytes = 0, xma_bytes = 0, frames = 0, map_size = 0, map_check = 0, shared_size = 0, shared_check = 0;
	unsigned long data_offset, footer[PACK_FOOTER_WORDS];
	unsigned long long added_at = 0, started = vita_host_time_us(), decode_us = 0, decoded_frames = 0;
	struct maker_entry *entries = NULL;
	struct shared_entry *old = NULL, *merged = NULL;
	unsigned char *index = NULL, header[SOUND_PACK_HEADER], raw[PACK_FOOTER_BYTES], *q;
	struct h3_cache_tag g;
	char map[700], added_path[700];
	FILE *file = NULL, *old_file = NULL, *added = NULL;
	boolean ok = FALSE;
	int threads = 8;

	summary[0] = why[0] = 0;
	added_path[0] = 0;
	memset(class_bytes, 0, sizeof(class_bytes));
	memset(class_frames, 0, sizeof(class_frames));
	memset(class_count, 0, sizeof(class_count));
	if (!h3_cache_is_x360(cache))
	{
		snprintf(why, (size_t)why_size, "this level's map is not an Xbox 360 one (MCC's sounds are FMOD banks, not read)");
		return FALSE;
	}
	if (gestalt == NONE || !h3_cache_tag_get(cache, gestalt, &g) || !g.address ||
		!h3_cache_block(cache, g.address + UGH_PERMUTATIONS, 0x14, &count, &data_offset) || count < 1 ||
		count > SOUND_PACK_MAXIMUM_ENTRIES)
	{
		snprintf(why, (size_t)why_size, "the map has no sound gestalt");
		return FALSE;
	}
	snprintf(map, sizeof(map), "%s%s.map", h3_maps_directory_of(map_name), map_name);
	if (!h3_level_vita_map_check(map, &map_size, &map_check))
	{
		snprintf(why, (size_t)why_size, "the level's map cannot be read");
		return FALSE;
	}
	snprintf(map, sizeof(map), "%sshared.map", h3_maps_directory_of(map_name));
	if (!h3_level_vita_map_check(map, &shared_size, &shared_check))
		shared_size = shared_check = 0;
	entries = calloc((size_t)count, sizeof(*entries));
	index = calloc((size_t)count, SOUND_PACK_ENTRY);
	if (!entries || !index)
	{
		snprintf(why, (size_t)why_size, "out of memory");
		goto done;
	}
	if ((gathered = maker_gather(cache, entries, count)) < 0)
	{
		snprintf(why, (size_t)why_size, "the map's sound gestalt cannot be read");
		goto done;
	}
	/* (where each stream lies; the shared ones the shared pack has already are not made again) */
	if (shared_path && *shared_path && shared_size)
		old = shared_read(shared_path, shared_size, shared_check, &old_count, &old_file);
	for (k = 0; k < count; k++)
	{
		struct maker_entry *e = &entries[k];
		struct h3_resource r;
		long found;

		if (!e->size)
			continue;
		if (!h3_cache_resource_get(cache, e->resource, &r))
		{
			e->failed = e->read_failed = TRUE;
			continue;
		}
		if (!entry_place(cache, e, &r))
			e->failed = e->read_failed = TRUE;
		h3_resource_free(&r);
		/* (a shared one goes to the shared pack only when there is one to write) */
		if (e->shared && !(shared_path && *shared_path && shared_size))
			e->shared = FALSE;
		e->wanted = !e->failed;
		if (e->shared && !e->failed && old && (found = shared_find(old, old_count, e->key)) != NONE)
		{
			e->wanted = FALSE;
			e->have = e->in_old = TRUE;
			e->at = old[found].at;
			e->adpcm_bytes = old[found].bytes;
		}
	}
	file = platform_host_fopen(path, "wb");
	if (!file)
	{
		snprintf(why, (size_t)why_size, "%s cannot be written", path);
		goto done;
	}
	snprintf(added_path, sizeof(added_path), "%s.adding", shared_path ? shared_path : path);
	data_offset = SOUND_PACK_HEADER + (unsigned long)count * SOUND_PACK_ENTRY;
	if (fseek(file, (long)data_offset, SEEK_SET) != 0)
	{
		snprintf(why, (size_t)why_size, "%s cannot be written", path);
		goto done;
	}
	{
		char const *setting = getenv("HALO_H3_SOUND_PACK_THREADS");
		int wanted = setting ? atoi(setting) : 0;

		if (wanted > 0)
			threads = wanted > 32 ? 32 : wanted;
	}
	/* (in batches of about 16 MB of XMA2: read on this thread - the cache is
	one reader -, decoded on threads; the level's own written in the index's
	order, the new shared ones to a file of their own until the shared pack is
	written again) */
	for (k = 0; k < count;)
	{
		struct maker_batch batch;
		pthread_t handles[32];
		unsigned long batch_bytes = 0;
		long end = k, t, started = 0;

		while (end < count && batch_bytes < (16UL << 20))
		{
			struct maker_entry *e = &entries[end];
			struct h3_resource r;

			if (e->wanted && h3_cache_resource_get(cache, e->resource, &r))
			{
				if ((e->xma = malloc(e->size)) && !h3_resource_data_read(cache, &r, e->offset, e->size, e->xma))
				{
					free(e->xma);
					e->xma = NULL;
				}
				h3_resource_free(&r);
				if (!e->xma)
					e->failed = e->read_failed = TRUE;
				else
					batch_bytes += e->size;
			}
			else if (e->wanted)
				e->failed = e->read_failed = TRUE;
			end++;
		}
		maker_decoder_tables();
		memset(&batch, 0, sizeof(batch));
		batch.entries = entries;
		batch.next = k;
		batch.end = end;
		pthread_mutex_init(&batch.lock, NULL);
		for (t = 0; t < threads; t++)
			if (pthread_create(&handles[started], NULL, maker_thread, &batch) == 0)
				started++;
		if (!started)
			maker_thread(&batch);
		for (t = 0; t < started; t++)
			pthread_join(handles[t], NULL);
		pthread_mutex_destroy(&batch.lock);
		for (; k < end; k++)
		{
			struct maker_entry *e = &entries[k];

			if (e->adpcm && e->shared)
			{
				if (!added && !(added = platform_host_fopen(added_path, "w+b")))
				{
					snprintf(why, (size_t)why_size, "%s cannot be written", added_path);
					goto done;
				}
				if (fwrite(e->adpcm, 1, e->adpcm_bytes, added) != e->adpcm_bytes)
				{
					snprintf(why, (size_t)why_size, "%s cannot be written (out of disk space?)", added_path);
					goto done;
				}
				e->have = TRUE;
				e->at = added_at;
				added_at += e->adpcm_bytes;
				added_count++;
				added_bytes += e->adpcm_bytes;
			}
			else if (e->adpcm)
			{
				if (fwrite(e->adpcm, 1, e->adpcm_bytes, file) != e->adpcm_bytes)
				{
					snprintf(why, (size_t)why_size, "%s cannot be written (out of disk space?)", path);
					goto done;
				}
				e->have = TRUE;
				own_bytes += e->adpcm_bytes;
			}
			free(e->adpcm);
			e->adpcm = NULL;
			if (e->decode_us)
			{
				decode_us += e->decode_us;
				decoded_frames += e->frames;
			}
			q = index + (unsigned long)k * SOUND_PACK_ENTRY;
			if (e->have && e->shared)
			{
				put32(&q, (unsigned long)(e->key & 0xFFFFFFFFUL));
				put32(&q, (unsigned long)(e->key >> 32));
				put32(&q, e->frames);
				put32(&q, SOUND_PACK_SHARED_BIT | ((unsigned long)e->channels << 24) | ((unsigned long)e->rate & 0xFFFFFF));
				shared_count++;
			}
			else if (e->have)
			{
				put32(&q, data_bytes);
				put32(&q, e->adpcm_bytes);
				put32(&q, e->frames);
				put32(&q, ((unsigned long)e->channels << 24) | ((unsigned long)e->rate & 0xFFFFFF));
				data_bytes += e->adpcm_bytes;
			}
			if (e->have)
			{
				xma_bytes += e->size;
				frames += e->frames;
				class_bytes[e->sound_class] += e->adpcm_bytes;
				class_frames[e->sound_class] += e->frames;
				class_count[e->sound_class]++;
				made++;
			}
			else if (e->failed)
			{
				failed++;
				read_failed += e->read_failed;
			}
		}
	}
	q = header;
	put32(&q, SOUND_PACK_MAGIC);
	put32(&q, SOUND_PACK_LAYOUT);
	put32(&q, H3_SOUND_PACK_VERSION);
	put32(&q, map_size);
	put32(&q, map_check);
	put32(&q, shared_size);
	put32(&q, shared_check);
	put32(&q, (unsigned long)count);
	put32(&q, (unsigned long)made);
	put32(&q, SOUND_PACK_HEADER);
	put32(&q, data_offset);
	put32(&q, data_bytes);
	put32(&q, xma_bytes);
	put32(&q, frames);
	put32(&q, (unsigned long)shared_count);
	put32(&q, 0);
	footer[0] = SOUND_PACK_MAGIC;
	footer[1] = (unsigned long)count;
	footer[2] = data_offset;
	footer[3] = data_bytes;
	footer[4] = H3_SOUND_PACK_VERSION;
	footer[5] = footer[6] = 0;
	footer[7] = SOUND_PACK_LAYOUT;
	pack_footer_put(raw, footer);
	if (fwrite(raw, 1, sizeof(raw), file) != sizeof(raw) || fseek(file, 0, SEEK_SET) != 0 ||
		fwrite(header, 1, sizeof(header), file) != sizeof(header) ||
		fwrite(index, SOUND_PACK_ENTRY, (size_t)count, file) != (size_t)count)
	{
		snprintf(why, (size_t)why_size, "%s cannot be written (out of disk space?)", path);
		goto done;
	}
	/* (the shared pack: the old one's entries and the ones this level adds; unchanged when it adds none) */
	if (added_count)
	{
		if (!(merged = calloc((size_t)(old_count + added_count), sizeof(*merged))))
		{
			snprintf(why, (size_t)why_size, "out of memory");
			goto done;
		}
		for (k = 0; k < old_count; k++)
			merged[merged_count++] = old[k];
		for (k = 0; k < count; k++)
		{
			struct maker_entry const *e = &entries[k];
			struct shared_entry *m;
			long j;

			if (!e->have || !e->shared || e->in_old)
				continue;
			/* (two permutations of one stream: one entry) */
			for (j = old_count; j < merged_count && merged[j].key != e->key; j++)
				;
			if (j < merged_count)
				continue;
			m = &merged[merged_count++];
			m->key = e->key;
			m->bytes = e->adpcm_bytes;
			m->frames = e->frames;
			m->format = ((unsigned long)e->channels << 24) | ((unsigned long)e->rate & 0xFFFFFF);
			m->old = FALSE;
			m->at = e->at;
		}
		fflush(added);
		if (!shared_write(shared_path, merged, merged_count, old_file, added, shared_size, shared_check, why, why_size))
			goto done;
		if (old_file)
			fclose(old_file);
		old_file = NULL;
		snprintf(map, sizeof(map), "%s.new", shared_path);
		if (host_replace(map, shared_path) != 0)
		{
			snprintf(why, (size_t)why_size, "%s cannot be put in place", shared_path);
			goto done;
		}
	}
	else
		merged_count = old_count;
	snprintf(summary, (size_t)summary_size,
		"sound_version %d\nsound_permutations %ld\nsound_made %ld\nsound_failed %ld\nsound_not_named %ld\nsound_kb %lu\nsound_xma_kb %lu\n"
		"sound_seconds_44k %.0f\nsound_shared %lu %08lx\nsound_read_failed %lu\nsound_own_kb %lu\nsound_in_shared %ld\n"
		"sound_shared_added %ld %lu\nsound_shared_entries %ld\nsound_make_seconds %.1f\nsound_decode %.1f s for %.0f s of sound (%d threads)\n",
		(int)H3_SOUND_PACK_VERSION, count, made, failed, count - gathered, (data_offset + data_bytes + PACK_FOOTER_BYTES) / 1024,
		xma_bytes / 1024, (double)frames / 44100.0, shared_size, shared_check, read_failed, own_bytes / 1024, shared_count,
		added_count, added_bytes / 1024, merged_count, (double)(vita_host_time_us() - started) / 1e6, (double)decode_us / 1e6,
		(double)decoded_frames / 44100.0, threads);
	for (k = 0; k < 64; k++)
	{
		size_t used = strlen(summary);

		if (class_count[k])
			snprintf(summary + used, (size_t)summary_size - used, "sound_class %ld %lu %lu %.0f\n", k, class_count[k],
				class_bytes[k] / 1024, (double)class_frames[k] / 44100.0);
	}
	ok = TRUE;
done:
	if (file && fclose(file) != 0 && ok)
	{
		snprintf(why, (size_t)why_size, "%s cannot be written (out of disk space?)", path);
		ok = FALSE;
	}
	if (old_file)
		fclose(old_file);
	if (added)
	{
		fclose(added);
		remove(added_path);
	}
	if (entries)
	{
		for (k = 0; k < count; k++)
		{
			free(entries[k].xma);
			free(entries[k].adpcm);
		}
	}
	free(entries);
	free(index);
	free(old);
	free(merged);
	return ok;
}

#else

boolean h3_sound_pack_write(struct h3_cache *cache, char const *map_name, char const *path, char const *shared_path, char *summary,
	long summary_size, char *why, long why_size)
{
	(void)cache;
	(void)map_name;
	(void)path;
	(void)shared_path;
	(void)summary_size;
	summary[0] = 0;
	snprintf(why, (size_t)why_size, "this build has no XMA2 decoder");
	return FALSE;
}

#endif

/* ---------- the reader */

static struct
{
	FILE *file, *shared;
	pthread_mutex_t lock;
	boolean lock_made;
	long count;
	unsigned long data_offset, data_bytes, shared_data_offset;
	/* (by entry: its offset in its file's data; its bytes, its channels less one in bit 30, in the shared pack in bit 31) */
	unsigned long *offsets;
	unsigned long *sizes;
} pack;

static void pack_path(char const *map_name, char *path, size_t size)
{
	snprintf(path, size, "d:\\vitamaps\\halo3\\%s\\%s.h3sound", map_name, map_name);
}

boolean h3_sound_pack_present(char const *map_name)
{
	char path[300];
	FILE *file;

	if (!map_name || !map_name[0])
		return FALSE;
	pack_path(map_name, path, sizeof(path));
	if (!(file = fopen(path, "rb")))
		return FALSE;
	fclose(file);
	return TRUE;
}

void h3_sound_pack_close(void)
{
	if (pack.file)
		fclose(pack.file);
	if (pack.shared)
		fclose(pack.shared);
	free(pack.offsets);
	free(pack.sizes);
	pack.file = pack.shared = NULL;
	pack.offsets = pack.sizes = NULL;
	pack.count = 0;
}

boolean h3_sound_pack_is_open(void)
{
	return pack.file != NULL;
}

/* (h3_sound_pack_open) the shared pack opened, checked against the level's pack's shared map, and the level's shared
entries found in it by their keys: the ones it lacks have no sound */
static long shared_resolve(unsigned long shared_size, unsigned long shared_check, unsigned long long *keys, char *why, long why_size)
{
	unsigned char header[SOUND_PACK_HEADER], *index = NULL;
	unsigned char const *q = header;
	unsigned long v[9];
	char settle_why[MADE_DELTA_WHY];
	long k, n, lacking = 0;

	/* (what a send to the card left in the shared folder put in place first, as a level's folder's) */
	if (!made_delta_settle("d:\\vitamaps\\halo3\\sounds\\", settle_why, sizeof(settle_why)))
		platform_log("h3 sound: vitamaps/halo3/sounds: a send to the card could not be put in place whole: %s", settle_why);
	if (!(pack.shared = fopen("d:\\vitamaps\\halo3\\sounds\\shared.h3sound", "rb")))
	{
		snprintf(why, (size_t)why_size, "no shared sound pack (vitamaps/halo3/sounds/shared.h3sound)");
		return -1;
	}
	setvbuf(pack.shared, NULL, _IONBF, 0);
	if (fread(header, 1, sizeof(header), pack.shared) != sizeof(header))
	{
		snprintf(why, (size_t)why_size, "the shared sound pack is cut short");
		return -1;
	}
	for (k = 0; k < 9; k++)
		v[k] = get32(&q);
	if (v[0] != SHARED_PACK_MAGIC || v[1] != SOUND_PACK_LAYOUT || v[2] != H3_SOUND_PACK_VERSION || v[3] != shared_size ||
		v[4] != shared_check || v[5] > SOUND_PACK_MAXIMUM_ENTRIES || v[6] != SOUND_PACK_HEADER ||
		v[7] != SOUND_PACK_HEADER + v[5] * (unsigned long)SHARED_PACK_ENTRY)
	{
		snprintf(why, (size_t)why_size, "the shared sound pack is another version's or another shared map's");
		return -1;
	}
	n = (long)v[5];
	pack.shared_data_offset = v[7];
	if (!(index = malloc(n ? (size_t)n * SHARED_PACK_ENTRY : 1)) || fread(index, SHARED_PACK_ENTRY, (size_t)n, pack.shared) != (size_t)n)
	{
		free(index);
		snprintf(why, (size_t)why_size, "the shared sound pack's index cannot be read");
		return -1;
	}
	for (k = 0; k < pack.count; k++)
	{
		long lo = 0, hi = n - 1, found = NONE;

		if (!(pack.sizes[k] & SOUND_PACK_SHARED_BIT))
			continue;
		while (lo <= hi)
		{
			long mid = lo + (hi - lo) / 2;
			unsigned char const *e = index + (unsigned long)mid * SHARED_PACK_ENTRY;
			unsigned long long key = pack_get(&e, 8);

			if (key == keys[k])
			{
				found = mid;
				break;
			}
			if (key < keys[k])
				lo = mid + 1;
			else
				hi = mid - 1;
		}
		if (found == NONE)
		{
			pack.offsets[k] = 0;
			pack.sizes[k] = 0;
			lacking++;
			continue;
		}
		{
			unsigned char const *e = index + (unsigned long)found * SHARED_PACK_ENTRY + 8;
			unsigned long offset = get32(&e), bytes = get32(&e);

			if (offset > v[8] || bytes > v[8] - offset || bytes >= (1UL << 30))
				offset = bytes = 0;
			pack.offsets[k] = offset;
			pack.sizes[k] = bytes ? (pack.sizes[k] & ((1UL << 31) | (1UL << 30))) | bytes : 0;
		}
	}
	free(index);
	return lacking;
}

boolean h3_sound_pack_open(char const *map_name, long permutation_count, char *why, long why_size)
{
	unsigned char header[SOUND_PACK_HEADER], *index = NULL;
	unsigned char const *q = header;
	unsigned long v[16], map_size = 0, map_check = 0;
	unsigned long long *keys = NULL;
	char path[600];
	long k, shared = 0, lacking = 0;
	boolean ok = FALSE;

	h3_sound_pack_close();
	why[0] = 0;
	if (!pack.lock_made)
	{
		pthread_mutex_init(&pack.lock, NULL);
		pack.lock_made = TRUE;
	}
	pack_path(map_name, path, sizeof(path));
	if (!(pack.file = fopen(path, "rb")))
	{
		snprintf(why, (size_t)why_size, "no sound pack (vitamaps/halo3/%s/%s.h3sound)", map_name, map_name);
		return FALSE;
	}
	/* (a read is one permutation's bytes: no buffer of the library's between) */
	setvbuf(pack.file, NULL, _IONBF, 0);
	if (fread(header, 1, sizeof(header), pack.file) != sizeof(header))
	{
		snprintf(why, (size_t)why_size, "the sound pack is cut short");
		goto done;
	}
	for (k = 0; k < 16; k++)
		v[k] = get32(&q);
	if (v[0] != SOUND_PACK_MAGIC || v[1] != SOUND_PACK_LAYOUT || v[2] != H3_SOUND_PACK_VERSION)
	{
		snprintf(why, (size_t)why_size, "the sound pack was made by another version (layout %lu, maker %lu; this build reads %d, %d)", v[1],
			v[2], (int)SOUND_PACK_LAYOUT, (int)H3_SOUND_PACK_VERSION);
		goto done;
	}
	if ((long)v[7] != permutation_count || v[9] != SOUND_PACK_HEADER ||
		v[10] != SOUND_PACK_HEADER + v[7] * (unsigned long)SOUND_PACK_ENTRY)
	{
		snprintf(why, (size_t)why_size, "the sound pack has %lu permutations, the map's gestalt %ld", v[7], permutation_count);
		goto done;
	}
	snprintf(path, sizeof(path), "%s%s.map", h3_maps_directory_of(map_name), map_name);
	if (!h3_level_vita_map_check(path, &map_size, &map_check) || map_size != v[3] || map_check != v[4])
	{
		snprintf(why, (size_t)why_size, "the sound pack was made from another map (%lu bytes, check %08lx; this card's is %lu bytes, check %08lx)",
			v[3], v[4], map_size, map_check);
		goto done;
	}
	pack.count = (long)v[7];
	pack.data_offset = v[10];
	pack.data_bytes = v[11];
	pack.offsets = malloc((size_t)pack.count * sizeof(*pack.offsets));
	pack.sizes = malloc((size_t)pack.count * sizeof(*pack.sizes));
	index = malloc((size_t)pack.count * SOUND_PACK_ENTRY);
	if (v[14])
		keys = malloc((size_t)pack.count * sizeof(*keys));
	if (!pack.offsets || !pack.sizes || !index || (v[14] && !keys) ||
		fread(index, SOUND_PACK_ENTRY, (size_t)pack.count, pack.file) != (size_t)pack.count)
	{
		snprintf(why, (size_t)why_size, "the sound pack's index cannot be read");
		goto done;
	}
	for (k = 0, q = index; k < pack.count; k++)
	{
		unsigned long low = get32(&q), high = get32(&q), format, channels;

		get32(&q);
		format = get32(&q);
		channels = (format >> 24) & 0x7F;
		if (channels < 1 || channels > 2)
		{
			pack.offsets[k] = pack.sizes[k] = 0;
			continue;
		}
		if (format & SOUND_PACK_SHARED_BIT)
		{
			if (keys)
				keys[k] = (unsigned long long)low | ((unsigned long long)high << 32);
			pack.offsets[k] = 0;
			pack.sizes[k] = SOUND_PACK_SHARED_BIT | ((channels - 1) << 30);
			shared++;
			continue;
		}
		if (low > pack.data_bytes || high > pack.data_bytes - low || high >= (1UL << 30))
			low = high = 0;
		pack.offsets[k] = low;
		pack.sizes[k] = high ? high | ((channels - 1) << 30) : 0;
	}
	if (shared && (lacking = shared_resolve(v[5], v[6], keys, why, why_size)) < 0)
		goto done;
	if (lacking)
		platform_log("h3 sound: %s: %ld of the level's %ld shared sounds are not in the shared sound pack (make the level again in "
			"Setup): they are not played", map_name, lacking, shared);
	ok = TRUE;
done:
	free(index);
	free(keys);
	if (!ok)
		h3_sound_pack_close();
	return ok;
}

unsigned long h3_sound_pack_bytes(long permutation, int *channels)
{
	if (!pack.file || permutation < 0 || permutation >= pack.count)
		return 0;
	if (channels)
		*channels = (int)((pack.sizes[permutation] >> 30) & 1) + 1;
	return pack.sizes[permutation] & ((1UL << 30) - 1);
}

boolean h3_sound_pack_read(long permutation, void *out, unsigned long size)
{
	unsigned long bytes = h3_sound_pack_bytes(permutation, NULL);
	boolean ok, shared;
	FILE *file;

	if (!bytes || size < bytes)
		return FALSE;
	shared = (pack.sizes[permutation] & SOUND_PACK_SHARED_BIT) != 0;
	pthread_mutex_lock(&pack.lock);
	file = shared ? pack.shared : pack.file;
	ok = file && fseek(file, (long)((shared ? pack.shared_data_offset : pack.data_offset) + pack.offsets[permutation]), SEEK_SET) == 0 &&
		fread(out, 1, bytes, file) == bytes;
	pthread_mutex_unlock(&pack.lock);
	return ok;
}

/* ---------- the sound pool */

/* (a part: its size, with the low bit set while it is given out, before
its bytes; parts lie one after another to the pool's end) */
enum { POOL_ALIGN = 16, POOL_HEAD = 16 };

static struct
{
	unsigned char *base;
	unsigned long size;
	pthread_mutex_t lock;
} pool;

boolean h3_sound_pool_make(unsigned long bytes)
{
	bytes = (bytes + 0xFFFFUL) & ~0xFFFFUL;
	if (pool.base)
		return pool.size >= bytes;
#if !defined(HALO_BINK_FFMPEG)
	{
		void *base = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

		if (base == MAP_FAILED || !base)
			return FALSE;
		pool.base = base;
	}
#else
	if (!(pool.base = malloc(bytes)))
		return FALSE;
#endif
	pool.size = bytes;
	pthread_mutex_init(&pool.lock, NULL);
	*(unsigned long *)pool.base = bytes;
	return TRUE;
}

unsigned long h3_sound_pool_size(void)
{
	return pool.size;
}

void *h3_sound_pool_alloc(unsigned long bytes)
{
	unsigned long at = 0, need;
	void *given = NULL;

	if (!pool.base || !bytes || bytes > pool.size)
		return NULL;
	need = (bytes + POOL_HEAD + POOL_ALIGN - 1) & ~(unsigned long)(POOL_ALIGN - 1);
	pthread_mutex_lock(&pool.lock);
	while (at < pool.size)
	{
		unsigned long *head = (unsigned long *)(pool.base + at), size = *head & ~1UL;

		if (!size)
			break;
		if (!(*head & 1))
		{
			/* (free: joined with the free ones after it first) */
			while (at + size < pool.size && !(*(unsigned long *)(pool.base + at + size) & 1))
				size += *(unsigned long *)(pool.base + at + size);
			*head = size;
			if (size >= need)
			{
				if (size - need >= POOL_HEAD + POOL_ALIGN)
				{
					*(unsigned long *)(pool.base + at + need) = size - need;
					size = need;
				}
				*head = size | 1;
				given = pool.base + at + POOL_HEAD;
				break;
			}
		}
		at += size;
	}
	pthread_mutex_unlock(&pool.lock);
	return given;
}

/* (debug, the console's memory ledger - HALO_HEAP_LEDGER) the pool and the open packs at a moment the log names */
void h3_sound_pack_ledger(char const *what)
{
	unsigned long at = 0, used = 0, blocks = 0, largest_free = 0;

	if (pool.base)
	{
		pthread_mutex_lock(&pool.lock);
		while (at < pool.size)
		{
			unsigned long head = *(unsigned long *)(pool.base + at), size = head & ~1UL;

			if (!size)
				break;
			if (head & 1)
			{
				used += size;
				blocks++;
			}
			else if (size > largest_free)
				largest_free = size;
			at += size;
		}
		pthread_mutex_unlock(&pool.lock);
	}
	platform_log("heap ledger (%s): the sound pool %lu KB (outside the window, kept from level to level): %lu KB in %lu "
		"sounds, the largest free piece %lu KB; the level's sound pack %s, the shared one %s, %ld entries (%lu KB of tables)",
		what, pool.size >> 10, used >> 10, blocks, largest_free >> 10, pack.file ? "open" : "closed",
		pack.shared ? "open" : "closed", pack.count, (unsigned long)pack.count * 2 * sizeof(unsigned long) >> 10);
}

void h3_sound_pool_free(void *pointer)
{
	unsigned char *p = pointer;

	if (!p || !pool.base || p < pool.base + POOL_HEAD || p >= pool.base + pool.size)
		return;
	pthread_mutex_lock(&pool.lock);
	*(unsigned long *)(p - POOL_HEAD) &= ~1UL;
	pthread_mutex_unlock(&pool.lock);
}
