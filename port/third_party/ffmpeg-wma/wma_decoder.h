/*
 * WMA version 1 and 2 decoder: FFmpeg's (libavcodec/wmadec.c, wma.c,
 * FFmpeg 8.1.1) made a library of its own for Halo 2 (MCC)'s WMA sounds
 * (port/linux/src/h2_sound_codec.c): no libavcodec, libavutil or AVFrame -
 * its own bit reader, its own VLC decoding, its own inverse MDCT (FFmpeg's
 * former mdct_template.c's, on a radix-2 FFT) - one packet (block_align
 * bytes) at a time, each decoded frame given to the caller, no memory
 * allocated but the decoder itself (wma_decoder_size bytes, the caller's).
 *
 * Copyright (c) 2002-2007 The FFmpeg Project
 *
 * This file is part of FFmpeg.
 *
 * FFmpeg is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * FFmpeg is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with FFmpeg; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#ifndef WMA_DECODER_H
#define WMA_DECODER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the most samples a channel a frame gives */
#define WMA_DECODER_MAXIMUM_FRAME 2048

struct wma_decoder;

/* each decoded frame: `count` samples a channel, -1..1, channels[1] NULL
for a mono stream */
typedef void (*wma_decoder_frame_proc)(void *context, float const *const *channels, int count);

/* the bytes a decoder takes (its tables and buffers: some 350 KB) */
size_t wma_decoder_size(void);

/* a decoder made in `memory` (wma_decoder_size bytes):
version 1 (0x160) or 2 (0x161), the WAVEFORMATEX's channels, rate,
average bytes a second and block alignment, and its extra data (WMA v2: 10
bytes, its flags at 4); 0 on success */
int wma_decoder_init(
	void *memory,
	int version,
	int channels,
	int sample_rate,
	int average_bytes_per_second,
	int block_align,
	uint8_t const *extra,
	int extra_size);

/* the samples a channel the decoder's first output holds before the
stream's first (FFmpeg's avctx->delay, skipped as libavcodec skips them:
twice a frame) */
int wma_decoder_delay(
	struct wma_decoder const *decoder);

/* the end: the last frame's second half given (FFmpeg's decode of an empty
packet); its count */
int wma_decoder_flush(
	struct wma_decoder *decoder,
	wma_decoder_frame_proc give,
	void *context);

/* one packet (block_align bytes) decoded, its frames given to `give`; the
frames given, or < 0 for a damaged packet (the bit reservoir is then
emptied, the next packet decodes as the first) */
int wma_decoder_packet(
	struct wma_decoder *decoder,
	uint8_t const *packet,
	int size,
	wma_decoder_frame_proc give,
	void *context);

#ifdef __cplusplus
}
#endif

#endif /* WMA_DECODER_H */
