/*
 * WMA version 1 and 2 decoder (wma_decoder.h): FFmpeg's libavcodec/wmadec.c
 * and wma.c (FFmpeg 8.1.1), the decoding unchanged; what libavcodec gave
 * them is this file's own:
 * - the bit reader (get_bits.h's, most significant bit first, reads past
 *   the end giving zeros);
 * - VLC decoding: a binary tree walked a bit at a time, built from the
 *   tables' codes and lengths (vlc_init) or from lengths alone, the codes
 *   assigned in the table's order (ff_vlc_init_from_lengths);
 * - the inverse MDCT: FFmpeg's former libavcodec/mdct_template.c
 *   (ff_imdct_half_c, ff_imdct_calc_c: pre-rotation, an n/4-point complex
 *   FFT, post-rotation, scale 1/32768) on a radix-2 FFT of its own;
 * - the sine windows (sinewin_tablegen.h's formula) and float_dsp's
 *   vector_fmul_add, vector_fmul_reverse and butterflies_float, in C.
 * No memory is allocated: the decoder lives in the caller's memory.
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

#include "wma_decoder.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define BLOCK_MIN_BITS 7
#define BLOCK_MAX_BITS 11
#define BLOCK_MAX_SIZE (1 << BLOCK_MAX_BITS)
#define BLOCK_NB_SIZES (BLOCK_MAX_BITS - BLOCK_MIN_BITS + 1)
#define HIGH_BAND_MAX_SIZE 16
#define WMA_NB_LSP_COEFS 10
#define MAX_CODED_SUPERFRAME_SIZE 32768
#define MAX_CHANNELS 2
#define NOISE_TAB_SIZE 8192
#define LSP_POW_BITS 7
#define PADDING 64
/* the most codes a VLC table has (coef2's), its tree's nodes */
#define MAXIMUM_CODES 1336
#define MAXIMUM_NODES (2 * MAXIMUM_CODES)

struct wma_coef_vlc_table
{
	int n;
	int max_level;
	uint32_t const *huffcodes;
	uint8_t const *huffbits;
	uint16_t const *levels;
};

#include "wma_tables.h"

/* ---------- the bit reader */

struct bits
{
	uint8_t const *buffer;
	int size_in_bits;
	int index;
};

static void bits_init(struct bits *b, uint8_t const *buffer, int bit_size)
{
	b->buffer = buffer;
	b->size_in_bits = bit_size < 0 ? 0 : bit_size;
	b->index = 0;
}

static unsigned bits_get1(struct bits *b)
{
	unsigned v = 0;

	if (b->index < b->size_in_bits)
		v = (b->buffer[b->index >> 3] >> (7 - (b->index & 7))) & 1;
	b->index++;
	return v;
}

static unsigned bits_get(struct bits *b, int n)
{
	unsigned v = 0;

	while (n-- > 0)
		v = (v << 1) | bits_get1(b);
	return v;
}

static int bits_left(struct bits const *b)
{
	return b->size_in_bits - b->index;
}

static void bits_skip(struct bits *b, int n)
{
	b->index += n;
}

static void bits_align(struct bits *b)
{
	b->index = (b->index + 7) & ~7;
}

/* ---------- VLC: a tree; node[k][bit] >= 0 the next node, < 0 a leaf,
-(symbol + 1); 0 (the root never a child) no code */

struct vlc
{
	int nodes;
	int16_t node[MAXIMUM_NODES][2];
};

static void vlc_start(struct vlc *v)
{
	v->nodes = 1;
	v->node[0][0] = v->node[0][1] = 0;
}

static int vlc_add(struct vlc *v, uint32_t code, int length, int symbol)
{
	int at = 0, k;

	if (length < 1 || length > 32)
		return -1;
	for (k = length - 1; k > 0; k--)
	{
		int bit = (code >> k) & 1;

		if (v->node[at][bit] < 0)
			return -1;
		if (!v->node[at][bit])
		{
			if (v->nodes >= MAXIMUM_NODES)
				return -1;
			v->node[v->nodes][0] = v->node[v->nodes][1] = 0;
			v->node[at][bit] = (int16_t)v->nodes++;
		}
		at = v->node[at][bit];
	}
	if (v->node[at][code & 1])
		return -1;
	if (symbol < 0 || symbol > 32000)
		return -1;
	v->node[at][code & 1] = (int16_t)-(symbol + 1);
	return 0;
}

/* the codes and lengths given (vlc_init's), symbol i the i-th */
static int vlc_from_codes(struct vlc *v, int n, uint8_t const *bits, uint32_t const *codes)
{
	int i;

	vlc_start(v);
	for (i = 0; i < n; i++)
	{
		if (bits[i] && vlc_add(v, codes[i], bits[i], i) < 0)
			return -1;
	}
	return 0;
}

/* lengths only, the codes assigned in the table's order
(ff_vlc_init_from_lengths): symbols[i] + offset */
static int vlc_from_lengths(struct vlc *v, int n, uint8_t const (*table)[2], int offset)
{
	uint64_t code = 0;
	int i;

	vlc_start(v);
	for (i = 0; i < n; i++)
	{
		int length = table[i][1];

		if (length > 0)
		{
			if (vlc_add(v, (uint32_t)(code >> (32 - length)), length, table[i][0] + offset + 1024) < 0)
				return -1;
			code += (uint64_t)1 << (32 - length);
		}
	}
	return 0;
}

/* a symbol (vlc_from_lengths' with its +1024 taken off by the caller);
-1 for a code not in the table */
static int vlc_get(struct vlc const *v, struct bits *b)
{
	int at = 0, guard;

	for (guard = 0; guard < 40; guard++)
	{
		int next = v->node[at][bits_get1(b)];

		if (next < 0)
			return -next - 1;
		if (!next)
			return -1;
		at = next;
	}
	return -1;
}

/* ---------- the inverse MDCT (mdct_template.c's) */

struct mdct
{
	int nbits;                       /* n = 1 << nbits outputs */
	float tcos[BLOCK_MAX_SIZE / 2];  /* n / 4 */
	float tsin[BLOCK_MAX_SIZE / 2];
	uint16_t revtab[BLOCK_MAX_SIZE / 2];
	float fft_cos[BLOCK_MAX_SIZE / 4];   /* the FFT's twiddles: cos and sin of 2 pi k / (n / 4) */
	float fft_sin[BLOCK_MAX_SIZE / 4];
};

static void mdct_init(struct mdct *m, int nbits, float scale)
{
	int n = 1 << nbits, n4 = n >> 2, fft_bits = nbits - 2, i;
	double theta = 1.0 / 8.0 + (scale < 0 ? n4 : 0);

	/* (the scale split between the two rotations) */
	scale = (float)sqrt(fabs(scale));
	m->nbits = nbits;
	for (i = 0; i < n4; i++)
	{
		double alpha = 2 * M_PI * (i + theta) / n;
		int j, r = 0;

		m->tcos[i] = (float)(-cos(alpha) * scale);
		m->tsin[i] = (float)(-sin(alpha) * scale);
		for (j = 0; j < fft_bits; j++)
			r |= ((i >> j) & 1) << (fft_bits - 1 - j);
		m->revtab[i] = (uint16_t)r;
	}
	for (i = 0; i < n4 / 2; i++)
	{
		m->fft_cos[i] = (float)cos(2 * M_PI * i / n4);
		m->fft_sin[i] = (float)sin(2 * M_PI * i / n4);
	}
}

/* an in-place complex FFT of n4 points in bit-reversed order, the inverse
one (e^+i, not normalised): the IMDCT's (ff_fft_init(..., inverse 1)) */
static void fft_calc(struct mdct const *m, float *z, int n4)
{
	int size, half, i, k;

	for (size = 2; size <= n4; size <<= 1)
	{
		int step = n4 / size;

		half = size >> 1;
		for (i = 0; i < n4; i += size)
		{
			for (k = 0; k < half; k++)
			{
				float wr = m->fft_cos[k * step], wi = m->fft_sin[k * step];
				float *a = z + 2 * (i + k), *b = z + 2 * (i + k + half);
				float tr = b[0] * wr - b[1] * wi, ti = b[0] * wi + b[1] * wr;

				b[0] = a[0] - tr;
				b[1] = a[1] - ti;
				a[0] += tr;
				a[1] += ti;
			}
		}
	}
}

#define CMUL(dre, dim, are, aim, bre, bim) do { \
	float _are = (are), _aim = (aim), _bre = (bre), _bim = (bim); \
	(dre) = _are * _bre - _aim * _bim; \
	(dim) = _are * _bim + _aim * _bre; \
} while (0)

static void imdct_half(struct mdct const *m, float *output, float const *input)
{
	int n = 1 << m->nbits, n2 = n >> 1, n4 = n >> 2, n8 = n >> 3, k;
	float const *in1 = input, *in2 = input + n2 - 1;
	float *z = output;

	for (k = 0; k < n4; k++)
	{
		int j = m->revtab[k];

		CMUL(z[2 * j], z[2 * j + 1], *in2, *in1, m->tcos[k], m->tsin[k]);
		in1 += 2;
		in2 -= 2;
	}
	fft_calc(m, z, n4);
	for (k = 0; k < n8; k++)
	{
		float r0, i0, r1, i1;

		CMUL(r0, i1, z[2 * (n8 - k - 1) + 1], z[2 * (n8 - k - 1)], m->tsin[n8 - k - 1], m->tcos[n8 - k - 1]);
		CMUL(r1, i0, z[2 * (n8 + k) + 1], z[2 * (n8 + k)], m->tsin[n8 + k], m->tcos[n8 + k]);
		z[2 * (n8 - k - 1)] = r0;
		z[2 * (n8 - k - 1) + 1] = i0;
		z[2 * (n8 + k)] = r1;
		z[2 * (n8 + k) + 1] = i1;
	}
}

static void imdct_calc(struct mdct const *m, float *output, float const *input)
{
	int n = 1 << m->nbits, n2 = n >> 1, n4 = n >> 2, k;

	imdct_half(m, output + n4, input);
	for (k = 0; k < n4; k++)
	{
		output[k] = -output[n2 - k - 1];
		output[n - k - 1] = output[n2 + k];
	}
}

/* ---------- the decoder (wma.h's WMACodecContext) */

typedef float WMACoef;

struct wma_decoder
{
	int channels;
	int sample_rate;
	long bit_rate;
	int block_align;
	int version;
	int use_bit_reservoir;
	int use_variable_block_len;
	int use_exp_vlc;
	int use_noise_coding;
	int byte_offset_bits;
	int exponent_sizes[BLOCK_NB_SIZES];
	uint16_t exponent_bands[BLOCK_NB_SIZES][25];
	int high_band_start[BLOCK_NB_SIZES];
	int coefs_start;
	int coefs_end[BLOCK_NB_SIZES];
	int exponent_high_sizes[BLOCK_NB_SIZES];
	int exponent_high_bands[BLOCK_NB_SIZES][HIGH_BAND_MAX_SIZE];
	int high_band_coded[MAX_CHANNELS][HIGH_BAND_MAX_SIZE];
	int high_band_values[MAX_CHANNELS][HIGH_BAND_MAX_SIZE];
	uint16_t run_table[2][MAXIMUM_CODES];
	float level_table[2][MAXIMUM_CODES];
	int frame_len;
	int frame_len_bits;
	int nb_block_sizes;
	int reset_block_lengths;
	int block_len_bits;
	int next_block_len_bits;
	int prev_block_len_bits;
	int block_len;
	int block_num;
	int block_pos;
	uint8_t ms_stereo;
	uint8_t channel_coded[MAX_CHANNELS];
	int exponents_bsize[MAX_CHANNELS];
	float exponents[MAX_CHANNELS][BLOCK_MAX_SIZE];
	float max_exponent[MAX_CHANNELS];
	WMACoef coefs1[MAX_CHANNELS][BLOCK_MAX_SIZE];
	float coefs[MAX_CHANNELS][BLOCK_MAX_SIZE];
	float output[BLOCK_MAX_SIZE * 2];
	float windows[BLOCK_NB_SIZES][BLOCK_MAX_SIZE];
	float frame_out[MAX_CHANNELS][BLOCK_MAX_SIZE * 2];
	uint8_t last_superframe[MAX_CODED_SUPERFRAME_SIZE + PADDING];
	int last_bitoffset;
	int last_superframe_len;
	int exponents_initialized[MAX_CHANNELS];
	float noise_table[NOISE_TAB_SIZE];
	int noise_index;
	float noise_mult;
	float lsp_cos_table[BLOCK_MAX_SIZE];
	float lsp_pow_e_table[256];
	float lsp_pow_m_table1[1 << LSP_POW_BITS];
	float lsp_pow_m_table2[1 << LSP_POW_BITS];
	struct bits gb;
	struct vlc exp_vlc;
	struct vlc hgain_vlc;
	struct vlc coef_vlc[2];
	struct mdct mdct[BLOCK_NB_SIZES];
};

static int av_log2(unsigned v)
{
	int n = 0;

	while (v >>= 1)
		n++;
	return n;
}

static int total_gain_to_bits(int total_gain)
{
	if (total_gain < 15)
		return 13;
	else if (total_gain < 32)
		return 12;
	else if (total_gain < 40)
		return 11;
	else if (total_gain < 45)
		return 10;
	else
		return 9;
}

static int frame_len_bits_of(int sample_rate, int version)
{
	if (sample_rate <= 16000)
		return 9;
	if (sample_rate <= 22050 || (sample_rate <= 32000 && version == 1))
		return 10;
	return 11;
}

/* wma.c's init_coef_vlc */
static int init_coef_vlc(struct wma_decoder *s, int index, struct wma_coef_vlc_table const *t)
{
	int i = 2, level = 1, k = 0, j, l;

	if (t->n > MAXIMUM_CODES || vlc_from_codes(&s->coef_vlc[index], t->n, t->huffbits, t->huffcodes) < 0)
		return -1;
	memset(s->run_table[index], 0, sizeof(s->run_table[index]));
	memset(s->level_table[index], 0, sizeof(s->level_table[index]));
	while (i < t->n)
	{
		l = t->levels[k++];
		for (j = 0; j < l && i < t->n; j++)
		{
			s->run_table[index][i] = (uint16_t)j;
			s->level_table[index][i] = (float)level;
			i++;
		}
		level++;
	}
	return 0;
}

/* wma.c's ff_wma_init */
static int wma_init(struct wma_decoder *s, int flags2)
{
	int channels = s->channels, i, coef_vlc_table, sample_rate1;
	float bps1, high_freq, bps;

	if (s->sample_rate > 50000 || channels > 2 || channels < 1 || s->bit_rate <= 0 || s->sample_rate < 1000)
		return -1;
	s->frame_len_bits = frame_len_bits_of(s->sample_rate, s->version);
	s->next_block_len_bits = s->frame_len_bits;
	s->prev_block_len_bits = s->frame_len_bits;
	s->block_len_bits = s->frame_len_bits;
	s->frame_len = 1 << s->frame_len_bits;
	if (s->use_variable_block_len)
	{
		int nb_max, nb;

		nb = ((flags2 >> 3) & 3) + 1;
		if ((s->bit_rate / channels) >= 32000)
			nb += 2;
		nb_max = s->frame_len_bits - BLOCK_MIN_BITS;
		if (nb > nb_max)
			nb = nb_max;
		s->nb_block_sizes = nb + 1;
	}
	else
		s->nb_block_sizes = 1;

	s->use_noise_coding = 1;
	high_freq = s->sample_rate * 0.5f;
	sample_rate1 = s->sample_rate;
	if (s->version == 2)
	{
		if (sample_rate1 >= 44100)
			sample_rate1 = 44100;
		else if (sample_rate1 >= 22050)
			sample_rate1 = 22050;
		else if (sample_rate1 >= 16000)
			sample_rate1 = 16000;
		else if (sample_rate1 >= 11025)
			sample_rate1 = 11025;
		else if (sample_rate1 >= 8000)
			sample_rate1 = 8000;
	}
	bps = (float)s->bit_rate / (float)(channels * s->sample_rate);
	s->byte_offset_bits = av_log2((int)(bps * s->frame_len / 8.0 + 0.5)) + 2;
	if (s->byte_offset_bits + 3 > 25)
		return -1;
	bps1 = bps;
	if (channels == 2)
		bps1 = bps * 1.6f;
	if (sample_rate1 == 44100)
	{
		if (bps1 >= 0.61f)
			s->use_noise_coding = 0;
		else
			high_freq = high_freq * 0.4f;
	}
	else if (sample_rate1 == 22050)
	{
		if (bps1 >= 1.16f)
			s->use_noise_coding = 0;
		else if (bps1 >= 0.72f)
			high_freq = high_freq * 0.7f;
		else
			high_freq = high_freq * 0.6f;
	}
	else if (sample_rate1 == 16000)
	{
		if (bps > 0.5f)
			high_freq = high_freq * 0.5f;
		else
			high_freq = high_freq * 0.3f;
	}
	else if (sample_rate1 == 11025)
		high_freq = high_freq * 0.7f;
	else if (sample_rate1 == 8000)
	{
		if (bps <= 0.625f)
			high_freq = high_freq * 0.5f;
		else if (bps > 0.75f)
			s->use_noise_coding = 0;
		else
			high_freq = high_freq * 0.65f;
	}
	else
	{
		if (bps >= 0.8f)
			high_freq = high_freq * 0.75f;
		else if (bps >= 0.6f)
			high_freq = high_freq * 0.6f;
		else
			high_freq = high_freq * 0.5f;
	}

	/* the scale factor band sizes for each MDCT block size */
	{
		int a, b, pos, lpos, k, block_len, j, n;
		uint8_t const *table;

		s->coefs_start = s->version == 1 ? 3 : 0;
		for (k = 0; k < s->nb_block_sizes; k++)
		{
			block_len = s->frame_len >> k;
			if (s->version == 1)
			{
				lpos = 0;
				for (i = 0; i < 25; i++)
				{
					a = ff_wma_critical_freqs[i];
					b = s->sample_rate;
					pos = ((block_len * 2 * a) + (b >> 1)) / b;
					if (pos > block_len)
						pos = block_len;
					s->exponent_bands[0][i] = (uint16_t)(pos - lpos);
					if (pos >= block_len)
					{
						i++;
						break;
					}
					lpos = pos;
				}
				s->exponent_sizes[0] = i;
			}
			else
			{
				table = NULL;
				a = s->frame_len_bits - BLOCK_MIN_BITS - k;
				if (a < 3)
				{
					if (s->sample_rate >= 44100)
						table = exponent_band_44100[a];
					else if (s->sample_rate >= 32000)
						table = exponent_band_32000[a];
					else if (s->sample_rate >= 22050)
						table = exponent_band_22050[a];
				}
				if (table)
				{
					n = *table++;
					for (i = 0; i < n; i++)
						s->exponent_bands[k][i] = table[i];
					s->exponent_sizes[k] = n;
				}
				else
				{
					j = 0;
					lpos = 0;
					for (i = 0; i < 25; i++)
					{
						a = ff_wma_critical_freqs[i];
						b = s->sample_rate;
						pos = ((block_len * 2 * a) + (b << 1)) / (4 * b);
						pos <<= 2;
						if (pos > block_len)
							pos = block_len;
						if (pos > lpos)
							s->exponent_bands[k][j++] = (uint16_t)(pos - lpos);
						if (pos >= block_len)
							break;
						lpos = pos;
					}
					s->exponent_sizes[k] = j;
				}
			}
			s->coefs_end[k] = (s->frame_len - ((s->frame_len * 9) / 100)) >> k;
			s->high_band_start[k] = (int)((block_len * 2 * high_freq) / s->sample_rate + 0.5f);
			n = s->exponent_sizes[k];
			j = 0;
			pos = 0;
			for (i = 0; i < n; i++)
			{
				int start, end;

				start = pos;
				pos += s->exponent_bands[k][i];
				end = pos;
				if (start < s->high_band_start[k])
					start = s->high_band_start[k];
				if (end > s->coefs_end[k])
					end = s->coefs_end[k];
				if (end > start && j < HIGH_BAND_MAX_SIZE)
					s->exponent_high_bands[k][j++] = end - start;
			}
			s->exponent_high_sizes[k] = j;
		}
	}

	/* the MDCT windows: sine windows (sinewin_tablegen.h's) */
	for (i = 0; i < s->nb_block_sizes; i++)
	{
		int n = 1 << (s->frame_len_bits - i), k;

		for (k = 0; k < n; k++)
			s->windows[i][k] = (float)sin((k + 0.5) * (M_PI / (2.0 * n)));
	}
	s->reset_block_lengths = 1;
	if (s->use_noise_coding)
	{
		unsigned int seed = 1;
		float norm;

		s->noise_mult = s->use_exp_vlc ? 0.02f : 0.04f;
		norm = (float)((1.0 / (float)(1LL << 31)) * sqrt(3) * s->noise_mult);
		for (i = 0; i < NOISE_TAB_SIZE; i++)
		{
			seed = seed * 314159 + 1;
			s->noise_table[i] = (float)((int)seed) * norm;
		}
	}
	coef_vlc_table = 2;
	if (s->sample_rate >= 32000)
	{
		if (bps1 < 0.72f)
			coef_vlc_table = 0;
		else if (bps1 < 1.16f)
			coef_vlc_table = 1;
	}
	if (init_coef_vlc(s, 0, &wma_coef_vlcs[coef_vlc_table * 2]) < 0 ||
		init_coef_vlc(s, 1, &wma_coef_vlcs[coef_vlc_table * 2 + 1]) < 0)
	{
		return -1;
	}
	return 0;
}

/* ---------- wmadec.c */

static float pow_m1_4(struct wma_decoder *s, float x)
{
	union
	{
		float f;
		unsigned int v;
	} u, t;
	unsigned int e, m;
	float a, b;

	u.f = x;
	e = u.v >> 23;
	m = (u.v >> (23 - LSP_POW_BITS)) & ((1 << LSP_POW_BITS) - 1);
	t.v = ((u.v << LSP_POW_BITS) & ((1 << 23) - 1)) | (127 << 23);
	a = s->lsp_pow_m_table1[m];
	b = s->lsp_pow_m_table2[m];
	return s->lsp_pow_e_table[e & 255] * (a + b * t.f);
}

static void wma_lsp_to_curve_init(struct wma_decoder *s, int frame_len)
{
	float wdel, a, b;
	int i, e, m;

	wdel = (float)(M_PI / frame_len);
	for (i = 0; i < frame_len; i++)
		s->lsp_cos_table[i] = 2.0f * (float)cos(wdel * i);
	for (i = 0; i < 256; i++)
	{
		e = i - 126;
		s->lsp_pow_e_table[i] = (float)pow(2.0, e * -0.25);
	}
	b = 1.0f;
	for (i = (1 << LSP_POW_BITS) - 1; i >= 0; i--)
	{
		m = (1 << LSP_POW_BITS) + i;
		a = (float)m * (0.5f / (1 << LSP_POW_BITS));
		a = (float)(1 / sqrt(sqrt(a)));
		s->lsp_pow_m_table1[i] = 2 * a - b;
		s->lsp_pow_m_table2[i] = b - a;
		b = a;
	}
}

static void wma_lsp_to_curve(struct wma_decoder *s, float *out, float *val_max_ptr, int n, float *lsp)
{
	int i, j;
	float p, q, w, v, val_max;

	val_max = 0;
	for (i = 0; i < n; i++)
	{
		p = 0.5f;
		q = 0.5f;
		w = s->lsp_cos_table[i];
		for (j = 1; j < WMA_NB_LSP_COEFS; j += 2)
		{
			q *= w - lsp[j - 1];
			p *= w - lsp[j];
		}
		p *= p * (2.0f - w);
		q *= q * (2.0f + w);
		v = p + q;
		v = pow_m1_4(s, v);
		if (v > val_max)
			val_max = v;
		out[i] = v;
	}
	*val_max_ptr = val_max;
}

static void decode_exp_lsp(struct wma_decoder *s, int ch)
{
	float lsp_coefs[WMA_NB_LSP_COEFS];
	int val, i;

	for (i = 0; i < WMA_NB_LSP_COEFS; i++)
	{
		if (i == 0 || i >= 8)
			val = (int)bits_get(&s->gb, 3);
		else
			val = (int)bits_get(&s->gb, 4);
		lsp_coefs[i] = ff_wma_lsp_codebook[i][val];
	}
	wma_lsp_to_curve(s, s->exponents[ch], &s->max_exponent[ch], s->block_len, lsp_coefs);
}

/* pow(10, i / 16.0) for i in -60..95 (wmadec.c's pow_tab) */
static float pow_tab_at(int i)
{
	static float table[156];
	static int made;

	if (!made)
	{
		int k;

		for (k = 0; k < 156; k++)
			table[k] = (float)pow(10.0, (k - 60) / 16.0);
		made = 1;
	}
	return table[i + 60];
}

static int decode_exp_vlc(struct wma_decoder *s, int ch)
{
	int last_exp, n, code;
	uint16_t const *ptr;
	float v, max_scale;
	float *q, *q_end;

	ptr = s->exponent_bands[s->frame_len_bits - s->block_len_bits];
	q = s->exponents[ch];
	q_end = q + s->block_len;
	max_scale = 0;
	if (s->version == 1)
	{
		last_exp = (int)bits_get(&s->gb, 5) + 10;
		v = pow_tab_at(last_exp);
		max_scale = v;
		n = *ptr++;
		n = n ? n : 4;   /* (the original's unrolled loop writes 4 for 0) */
		while (n-- > 0 && q < q_end)
			*q++ = v;
	}
	else
		last_exp = 36;
	while (q < q_end)
	{
		code = vlc_get(&s->exp_vlc, &s->gb);
		if (code < 0)
			return -1;
		last_exp += code - 60;
		if ((unsigned)last_exp + 60 >= 156)
			return -1;
		v = pow_tab_at(last_exp);
		if (v > max_scale)
			max_scale = v;
		n = *ptr++;
		n = n ? n : 4;   /* (the original's unrolled loop writes 4 for 0) */
		while (n-- > 0 && q < q_end)
			*q++ = v;
	}
	s->max_exponent[ch] = max_scale;
	return 0;
}

static void vector_fmul_add(float *dst, float const *src0, float const *src1, float const *src2, int len)
{
	int i;

	for (i = 0; i < len; i++)
		dst[i] = src0[i] * src1[i] + src2[i];
}

static void vector_fmul_reverse(float *dst, float const *src0, float const *src1, int len)
{
	int i;

	src1 += len - 1;
	for (i = 0; i < len; i++)
		dst[i] = src0[i] * src1[-i];
}

static void wma_window(struct wma_decoder *s, float *out)
{
	float *in = s->output;
	int block_len, bsize, n;

	if (s->block_len_bits <= s->prev_block_len_bits)
	{
		block_len = s->block_len;
		bsize = s->frame_len_bits - s->block_len_bits;
		vector_fmul_add(out, in, s->windows[bsize], out, block_len);
	}
	else
	{
		block_len = 1 << s->prev_block_len_bits;
		n = (s->block_len - block_len) / 2;
		bsize = s->frame_len_bits - s->prev_block_len_bits;
		vector_fmul_add(out + n, in + n, s->windows[bsize], out + n, block_len);
		memcpy(out + n + block_len, in + n + block_len, n * sizeof(float));
	}
	out += s->block_len;
	in += s->block_len;
	if (s->block_len_bits <= s->next_block_len_bits)
	{
		block_len = s->block_len;
		bsize = s->frame_len_bits - s->block_len_bits;
		vector_fmul_reverse(out, in, s->windows[bsize], block_len);
	}
	else
	{
		block_len = 1 << s->next_block_len_bits;
		n = (s->block_len - block_len) / 2;
		bsize = s->frame_len_bits - s->next_block_len_bits;
		memcpy(out, in, n * sizeof(float));
		vector_fmul_reverse(out + n, in + n, s->windows[bsize], block_len);
		memset(out + n + block_len, 0, n * sizeof(float));
	}
}

/* wma.c's ff_wma_run_level_decode (version 0) */
static int run_level_decode(struct wma_decoder *s, int tindex, WMACoef *ptr, int offset, int num_coefs, int block_len,
	int frame_len_bits, int coef_nb_bits)
{
	int code, level, sign;
	unsigned coef_mask = (unsigned)block_len - 1;

	for (; offset < num_coefs; offset++)
	{
		code = vlc_get(&s->coef_vlc[tindex], &s->gb);
		if (code < 0)
			return -1;
		if (code > 1)
		{
			offset += s->run_table[tindex][code];
			sign = bits_get1(&s->gb);
			ptr[offset & coef_mask] = sign ? s->level_table[tindex][code] : -s->level_table[tindex][code];
		}
		else if (code == 1)
			break;
		else
		{
			level = (int)bits_get(&s->gb, coef_nb_bits);
			offset += (int)bits_get(&s->gb, frame_len_bits);
			sign = bits_get1(&s->gb);
			ptr[offset & coef_mask] = (float)(sign ? level : -level);
		}
	}
	if (offset > num_coefs)
		return -1;
	return 0;
}

static int wma_decode_block(struct wma_decoder *s)
{
	int channels = s->channels;
	int n, v, a, bsize, ch, i, j;
	int coef_nb_bits, total_gain;
	int nb_coefs[MAX_CHANNELS];
	float mdct_norm;

	if (s->use_variable_block_len)
	{
		n = av_log2(s->nb_block_sizes - 1) + 1;
		if (s->reset_block_lengths)
		{
			s->reset_block_lengths = 0;
			v = (int)bits_get(&s->gb, n);
			if (v >= s->nb_block_sizes)
				return -1;
			s->prev_block_len_bits = s->frame_len_bits - v;
			v = (int)bits_get(&s->gb, n);
			if (v >= s->nb_block_sizes)
				return -1;
			s->block_len_bits = s->frame_len_bits - v;
		}
		else
		{
			s->prev_block_len_bits = s->block_len_bits;
			s->block_len_bits = s->next_block_len_bits;
		}
		v = (int)bits_get(&s->gb, n);
		if (v >= s->nb_block_sizes)
			return -1;
		s->next_block_len_bits = s->frame_len_bits - v;
	}
	else
	{
		s->next_block_len_bits = s->frame_len_bits;
		s->prev_block_len_bits = s->frame_len_bits;
		s->block_len_bits = s->frame_len_bits;
	}
	if (s->frame_len_bits - s->block_len_bits >= s->nb_block_sizes)
		return -1;
	s->block_len = 1 << s->block_len_bits;
	if ((s->block_pos + s->block_len) > s->frame_len)
		return -1;
	if (channels == 2)
		s->ms_stereo = (uint8_t)bits_get1(&s->gb);
	v = 0;
	for (ch = 0; ch < channels; ch++)
	{
		a = (int)bits_get1(&s->gb);
		s->channel_coded[ch] = (uint8_t)a;
		v |= a;
	}
	bsize = s->frame_len_bits - s->block_len_bits;
	if (!v)
		goto next;

	total_gain = 1;
	for (;;)
	{
		if (bits_left(&s->gb) < 7)
			return -1;
		a = (int)bits_get(&s->gb, 7);
		total_gain += a;
		if (a != 127)
			break;
	}
	coef_nb_bits = total_gain_to_bits(total_gain);
	n = s->coefs_end[bsize] - s->coefs_start;
	for (ch = 0; ch < channels; ch++)
		nb_coefs[ch] = n;

	if (s->use_noise_coding)
	{
		for (ch = 0; ch < channels; ch++)
		{
			if (s->channel_coded[ch])
			{
				n = s->exponent_high_sizes[bsize];
				for (i = 0; i < n; i++)
				{
					a = (int)bits_get1(&s->gb);
					s->high_band_coded[ch][i] = a;
					if (a)
						nb_coefs[ch] -= s->exponent_high_bands[bsize][i];
				}
			}
		}
		for (ch = 0; ch < channels; ch++)
		{
			if (s->channel_coded[ch])
			{
				int val = (int)0x80000000, have = 0;

				n = s->exponent_high_sizes[bsize];
				for (i = 0; i < n; i++)
				{
					if (s->high_band_coded[ch][i])
					{
						if (!have)
						{
							val = (int)bits_get(&s->gb, 7) - 19;
							have = 1;
						}
						else
						{
							int code = vlc_get(&s->hgain_vlc, &s->gb);

							if (code < 0)
								return -1;
							val += code - 1024;
						}
						s->high_band_values[ch][i] = val;
					}
				}
			}
		}
	}

	if ((s->block_len_bits == s->frame_len_bits) || bits_get1(&s->gb))
	{
		for (ch = 0; ch < channels; ch++)
		{
			if (s->channel_coded[ch])
			{
				if (s->use_exp_vlc)
				{
					if (decode_exp_vlc(s, ch) < 0)
						return -1;
				}
				else
					decode_exp_lsp(s, ch);
				s->exponents_bsize[ch] = bsize;
				s->exponents_initialized[ch] = 1;
			}
		}
	}
	for (ch = 0; ch < channels; ch++)
	{
		if (s->channel_coded[ch] && !s->exponents_initialized[ch])
			return -1;
	}

	for (ch = 0; ch < channels; ch++)
	{
		if (s->channel_coded[ch])
		{
			int tindex = (ch == 1 && s->ms_stereo);
			WMACoef *ptr = &s->coefs1[ch][0];

			memset(ptr, 0, s->block_len * sizeof(WMACoef));
			if (run_level_decode(s, tindex, ptr, 0, nb_coefs[ch], s->block_len, s->frame_len_bits, coef_nb_bits) < 0)
				return -1;
		}
		if (s->version == 1 && channels >= 2)
			bits_align(&s->gb);
	}

	{
		int n4 = s->block_len / 2;

		mdct_norm = 1.0f / (float)n4;
		if (s->version == 1)
			mdct_norm *= (float)sqrt(n4);
	}

	for (ch = 0; ch < channels; ch++)
	{
		if (s->channel_coded[ch])
		{
			WMACoef *coefs1;
			float *coefs, *exponents, mult, mult1, noise;
			int n1, last_high_band, esize;
			float exp_power[HIGH_BAND_MAX_SIZE];

			coefs1 = s->coefs1[ch];
			exponents = s->exponents[ch];
			esize = s->exponents_bsize[ch];
			mult = (float)pow(10.0, total_gain * 0.05) / s->max_exponent[ch];
			mult *= mdct_norm;
			coefs = s->coefs[ch];
			if (s->use_noise_coding)
			{
				mult1 = mult;
				for (i = 0; i < s->coefs_start; i++)
				{
					*coefs++ = s->noise_table[s->noise_index] * exponents[i << bsize >> esize] * mult1;
					s->noise_index = (s->noise_index + 1) & (NOISE_TAB_SIZE - 1);
				}
				n1 = s->exponent_high_sizes[bsize];
				exponents = s->exponents[ch] + (s->high_band_start[bsize] << bsize >> esize);
				last_high_band = 0;
				for (j = 0; j < n1; j++)
				{
					n = s->exponent_high_bands[s->frame_len_bits - s->block_len_bits][j];
					if (s->high_band_coded[ch][j])
					{
						float e2 = 0, vv;

						for (i = 0; i < n; i++)
						{
							vv = exponents[i << bsize >> esize];
							e2 += vv * vv;
						}
						exp_power[j] = e2 / n;
						last_high_band = j;
					}
					exponents += n << bsize >> esize;
				}
				exponents = s->exponents[ch] + (s->coefs_start << bsize >> esize);
				for (j = -1; j < n1; j++)
				{
					if (j < 0)
						n = s->high_band_start[bsize] - s->coefs_start;
					else
						n = s->exponent_high_bands[s->frame_len_bits - s->block_len_bits][j];
					if (j >= 0 && s->high_band_coded[ch][j])
					{
						mult1 = (float)sqrt(exp_power[j] / exp_power[last_high_band]);
						mult1 = mult1 * (float)pow(10.0, s->high_band_values[ch][j] * 0.05);
						mult1 = mult1 / (s->max_exponent[ch] * s->noise_mult);
						mult1 *= mdct_norm;
						for (i = 0; i < n; i++)
						{
							noise = s->noise_table[s->noise_index];
							s->noise_index = (s->noise_index + 1) & (NOISE_TAB_SIZE - 1);
							*coefs++ = noise * exponents[i << bsize >> esize] * mult1;
						}
						exponents += n << bsize >> esize;
					}
					else
					{
						for (i = 0; i < n; i++)
						{
							noise = s->noise_table[s->noise_index];
							s->noise_index = (s->noise_index + 1) & (NOISE_TAB_SIZE - 1);
							*coefs++ = ((*coefs1++) + noise) * exponents[i << bsize >> esize] * mult;
						}
						exponents += n << bsize >> esize;
					}
				}
				n = s->block_len - s->coefs_end[bsize];
				mult1 = mult * exponents[(-(1 << bsize)) >> esize];
				for (i = 0; i < n; i++)
				{
					*coefs++ = s->noise_table[s->noise_index] * mult1;
					s->noise_index = (s->noise_index + 1) & (NOISE_TAB_SIZE - 1);
				}
			}
			else
			{
				for (i = 0; i < s->coefs_start; i++)
					*coefs++ = 0.0f;
				n = nb_coefs[ch];
				for (i = 0; i < n; i++)
					*coefs++ = coefs1[i] * exponents[i << bsize >> esize] * mult;
				n = s->block_len - s->coefs_end[bsize];
				for (i = 0; i < n; i++)
					*coefs++ = 0.0f;
			}
		}
	}

	if (s->ms_stereo && s->channel_coded[1])
	{
		if (!s->channel_coded[0])
		{
			memset(s->coefs[0], 0, sizeof(float) * s->block_len);
			s->channel_coded[0] = 1;
		}
		/* (butterflies_float) */
		for (i = 0; i < s->block_len; i++)
		{
			float t = s->coefs[0][i] - s->coefs[1][i];

			s->coefs[0][i] += s->coefs[1][i];
			s->coefs[1][i] = t;
		}
	}

next:
	for (ch = 0; ch < channels; ch++)
	{
		int n4, index;

		n4 = s->block_len / 2;
		if (s->channel_coded[ch])
			imdct_calc(&s->mdct[bsize], s->output, s->coefs[ch]);
		else if (!(s->ms_stereo && ch == 1))
			memset(s->output, 0, sizeof(s->output));
		index = (s->frame_len / 2) + s->block_pos - n4;
		wma_window(s, &s->frame_out[ch][index]);
	}
	s->block_num++;
	s->block_pos += s->block_len;
	if (s->block_pos >= s->frame_len)
		return 1;
	return 0;
}

static int wma_decode_frame(struct wma_decoder *s, wma_decoder_frame_proc give, void *context)
{
	float const *channels[MAX_CHANNELS];
	int ch;

	s->block_num = 0;
	s->block_pos = 0;
	for (;;)
	{
		int ret = wma_decode_block(s);

		if (ret < 0)
			return ret;
		if (ret)
			break;
	}
	channels[0] = s->frame_out[0];
	channels[1] = s->channels == 2 ? s->frame_out[1] : NULL;
	if (give)
		give(context, channels, s->frame_len);
	for (ch = 0; ch < s->channels; ch++)
		memmove(&s->frame_out[ch][0], &s->frame_out[ch][s->frame_len], s->frame_len * sizeof(float));
	return 0;
}

int wma_decoder_delay(
	struct wma_decoder const *s)
{
	return s ? 2 * s->frame_len : 0;
}

int wma_decoder_flush(
	struct wma_decoder *s,
	wma_decoder_frame_proc give,
	void *context)
{
	float const *channels[MAX_CHANNELS];

	if (!s)
		return 0;
	channels[0] = s->frame_out[0];
	channels[1] = s->channels == 2 ? s->frame_out[1] : NULL;
	if (give)
		give(context, channels, s->frame_len);
	s->last_superframe_len = 0;
	return s->frame_len;
}

size_t wma_decoder_size(void)
{
	return sizeof(struct wma_decoder);
}

int wma_decoder_init(
	void *memory,
	int version,
	int channels,
	int sample_rate,
	int average_bytes_per_second,
	int block_align,
	uint8_t const *extra,
	int extra_size)
{
	struct wma_decoder *s = (struct wma_decoder *)memory;
	int flags2 = 0, i;

	if (!s || (version != 1 && version != 2) || block_align <= 0 || block_align > MAX_CODED_SUPERFRAME_SIZE)
		return -1;
	memset(s, 0, sizeof(*s));
	s->version = version;
	s->channels = channels;
	s->sample_rate = sample_rate;
	s->bit_rate = (long)average_bytes_per_second * 8;
	s->block_align = block_align;
	if (version == 1 && extra && extra_size >= 4)
		flags2 = extra[2] | extra[3] << 8;
	else if (version == 2 && extra && extra_size >= 6)
		flags2 = extra[4] | extra[5] << 8;
	s->use_exp_vlc = flags2 & 0x0001;
	s->use_bit_reservoir = flags2 & 0x0002;
	s->use_variable_block_len = flags2 & 0x0004;
	if (version == 2 && extra_size >= 8 && flags2 == 0xd && s->use_variable_block_len)
		s->use_variable_block_len = 0;
	for (i = 0; i < MAX_CHANNELS; i++)
		s->max_exponent[i] = 1.0f;
	(void)pow_tab_at(0);
	if (wma_init(s, flags2) < 0)
		return -1;
	for (i = 0; i < s->nb_block_sizes; i++)
		mdct_init(&s->mdct[i], s->frame_len_bits - i + 1, 1.0f / 32768.0f);
	if (s->use_noise_coding && vlc_from_lengths(&s->hgain_vlc, 37, ff_wma_hgain_hufftab, -18) < 0)
		return -1;
	if (s->use_exp_vlc)
	{
		if (vlc_from_codes(&s->exp_vlc, 121, ff_aac_scalefactor_bits, ff_aac_scalefactor_code) < 0)
			return -1;
	}
	else
		wma_lsp_to_curve_init(s, s->frame_len);
	return 0;
}

int wma_decoder_packet(
	struct wma_decoder *s,
	uint8_t const *buf,
	int buf_size,
	wma_decoder_frame_proc give,
	void *context)
{
	int nb_frames, bit_offset, pos, len, frames = 0, i;
	uint8_t *q;

	if (!s || !buf || buf_size < s->block_align)
		return -1;
	buf_size = s->block_align;
	bits_init(&s->gb, buf, buf_size * 8);
	if (s->use_bit_reservoir)
	{
		bits_skip(&s->gb, 4);
		nb_frames = (int)bits_get(&s->gb, 4) - (s->last_superframe_len <= 0);
		if (nb_frames <= 0)
		{
			if (nb_frames < 0 || bits_left(&s->gb) <= 8)
				goto fail;
			if ((s->last_superframe_len + buf_size - 1) > MAX_CODED_SUPERFRAME_SIZE)
				goto fail;
			q = s->last_superframe + s->last_superframe_len;
			len = buf_size - 1;
			while (len > 0)
			{
				*q++ = (uint8_t)bits_get(&s->gb, 8);
				len--;
			}
			memset(q, 0, PADDING);
			s->last_superframe_len += 8 * buf_size - 8;
			return 0;
		}
	}
	else
		nb_frames = 1;

	if (s->use_bit_reservoir)
	{
		bit_offset = (int)bits_get(&s->gb, s->byte_offset_bits + 3);
		if (bit_offset > bits_left(&s->gb))
			goto fail;
		if (s->last_superframe_len > 0)
		{
			if ((s->last_superframe_len + ((bit_offset + 7) >> 3)) > MAX_CODED_SUPERFRAME_SIZE)
				goto fail;
			q = s->last_superframe + s->last_superframe_len;
			len = bit_offset;
			while (len > 7)
			{
				*q++ = (uint8_t)bits_get(&s->gb, 8);
				len -= 8;
			}
			if (len > 0)
				*q++ = (uint8_t)(bits_get(&s->gb, len) << (8 - len));
			memset(q, 0, PADDING);
			bits_init(&s->gb, s->last_superframe, s->last_superframe_len * 8 + bit_offset);
			if (s->last_bitoffset > 0)
				bits_skip(&s->gb, s->last_bitoffset);
			if (wma_decode_frame(s, give, context) < 0)
				goto fail;
			frames++;
			nb_frames--;
		}
		pos = bit_offset + 4 + 4 + s->byte_offset_bits + 3;
		if (pos >= MAX_CODED_SUPERFRAME_SIZE * 8 || pos > buf_size * 8)
			goto fail;
		bits_init(&s->gb, buf + (pos >> 3), (buf_size - (pos >> 3)) * 8);
		len = pos & 7;
		if (len > 0)
			bits_skip(&s->gb, len);
		s->reset_block_lengths = 1;
		for (i = 0; i < nb_frames; i++)
		{
			if (wma_decode_frame(s, give, context) < 0)
				goto fail;
			frames++;
		}
		pos = s->gb.index + ((bit_offset + 4 + 4 + s->byte_offset_bits + 3) & ~7);
		s->last_bitoffset = pos & 7;
		pos >>= 3;
		len = buf_size - pos;
		if (len > MAX_CODED_SUPERFRAME_SIZE || len < 0)
			goto fail;
		s->last_superframe_len = len;
		memcpy(s->last_superframe, buf + pos, len);
	}
	else
	{
		if (wma_decode_frame(s, give, context) < 0)
			goto fail;
		frames++;
	}
	return frames;

fail:
	s->last_superframe_len = 0;
	return -1;
}
