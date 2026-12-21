/*
XBOX_ADPCM_ENCODER.C

16-bit PCM written as Xbox ADPCM, the format the mixer decodes
(dsound_sdl.c, decode_adpcm_blocks): per block and channel, the first
sample and the step index in a 4-byte header, then 63 nibbles in 4-byte
groups alternating between channels, low nibble first, and a padding
nibble of 0. The encoder predicts with the decoder's own arithmetic, so
what is played is what the encoder chose, and carries its step index from
block to block. Used for Halo Custom Edition's Ogg Vorbis permutations
(ogg_sound.c) and its 16-bit PCM ones (custom_edition_sounds.c), which the
sound cache holds as Xbox ADPCM; and, with its rate converter and block
decoder, for its 44 kHz mono sounds (Xbox ADPCM or 16-bit PCM), which the
game plays at 22 kHz only, and its Ogg Vorbis streams of another rate than
their sound's.
*/

#include "xbox_adpcm_encoder.h"
#include "../content_audio.h"

#include <string.h>

/* ---------- IMA ADPCM

(the step, its tables, the quantizer, the block coder and the block decoder
are content_audio.c's, shared with MCC's Halo 1 sounds: the same arithmetic
as the decoder's, dsound_sdl.c) */

/* ---------- blocks */

/* the block's frames encoded only for the step index they leave (the
encoder warmed) */
static void block_warm(struct xbox_adpcm_encoder *encoder)
{
	int channel;

	for (channel = 0; channel < encoder->channels; channel++)
	{
		int predictor = encoder->block[0][channel];
		int index = encoder->step_index[channel];
		int sample;

		for (sample = 1; sample < XBOX_ADPCM_BLOCK_SAMPLES; sample++)
			content_ima_quantize(encoder->block[sample][channel], &predictor, &index);
		encoder->step_index[channel] = index;
	}
	encoder->block_frames = 0;
}

/* (a sink's) the staged blocks given to it */
static void staging_flush(struct xbox_adpcm_encoder *encoder)
{
	if (!encoder->sink || !encoder->staged_blocks || encoder->stopped)
	{
		encoder->staged_blocks = 0;
		return;
	}
	if (!encoder->sink(encoder->sink_context, encoder->output, encoder->staged_blocks * encoder->block_bytes,
		(encoder->blocks_written - encoder->staged_blocks) * encoder->block_bytes))
	{
		encoder->stopped = 1;
		encoder->full = 1;
	}
	encoder->staged_blocks = 0;
}

static void block_encode(struct xbox_adpcm_encoder *encoder)
{
	int channels = encoder->channels;
	uint8_t *data;
	int channel;
	int frame;

	/* (a part block is held: the last sample repeats, which the ear does
	not hear where silence would click) */
	for (frame = encoder->block_frames; frame < XBOX_ADPCM_BLOCK_SAMPLES; frame++)
		for (channel = 0; channel < channels; channel++)
			encoder->block[frame][channel] = frame ? encoder->block[frame - 1][channel] : 0;

	data = encoder->output +
		(encoder->sink ? encoder->staged_blocks : encoder->blocks_written) * encoder->block_bytes;
	content_xbox_adpcm_encode(&encoder->block[0][0], XBOX_ADPCM_MAXIMUM_CHANNELS, channels, encoder->step_index, data);
	encoder->blocks_written++;
	encoder->block_frames = 0;
	if (encoder->blocks_written >= encoder->output_blocks)
		encoder->full = 1;
	if (encoder->sink && ++encoder->staged_blocks >= encoder->staging_blocks)
		staging_flush(encoder);
}

/* ---------- public code */

uint32_t xbox_adpcm_bytes(uint32_t frames, int channels)
{
	uint32_t blocks = frames / XBOX_ADPCM_BLOCK_SAMPLES + (frames % XBOX_ADPCM_BLOCK_SAMPLES ? 1 : 0);

	if (channels < 1 || channels > XBOX_ADPCM_MAXIMUM_CHANNELS)
		return 0;
	return blocks * XBOX_ADPCM_BLOCK_BYTES * (uint32_t)channels;
}

int xbox_adpcm_encoder_begin(
	struct xbox_adpcm_encoder *encoder,
	void *output,
	uint32_t output_bytes,
	int channels)
{
	memset(encoder, 0, sizeof(*encoder));
	if (!output || channels < 1 || channels > XBOX_ADPCM_MAXIMUM_CHANNELS)
	{
		encoder->full = 1;
		return 0;
	}
	encoder->output = (uint8_t *)output;
	encoder->channels = channels;
	encoder->block_bytes = XBOX_ADPCM_BLOCK_BYTES * (uint32_t)channels;
	encoder->output_blocks = output_bytes / encoder->block_bytes;
	encoder->full = encoder->output_blocks == 0;
	return 1;
}

void xbox_adpcm_encoder_warm(
	struct xbox_adpcm_encoder *encoder,
	uint32_t frames)
{
	if (frames < (uint32_t)encoder->block_frames)
	{
		encoder->block_frames = 0;
		encoder->warm_frames = frames;
		return;
	}
	encoder->warm_frames = frames - (uint32_t)encoder->block_frames;
	if (encoder->block_frames == XBOX_ADPCM_BLOCK_SAMPLES)
		block_warm(encoder);
}

/* (xbox_adpcm_encoder_continue and _continue_sink) the next output: a
plain one at `output`, or with a sink one of `output_bytes` staged in
`output` (`staging_bytes`) */
static int encoder_continue(
	struct xbox_adpcm_encoder *encoder,
	void *output,
	uint32_t output_bytes,
	uint32_t staging_bytes,
	xbox_adpcm_sink_proc sink,
	void *sink_context)
{
	encoder->blocks_written = 0;
	encoder->truncated = 0;
	encoder->sum_of_squares = 0.0;
	encoder->peak = 0;
	/* (a sink's fields are this output's alone: one left from the output
	before would take this one's blocks, at the staging's place) */
	encoder->sink = NULL;
	encoder->sink_context = NULL;
	encoder->staging_blocks = 0;
	encoder->staged_blocks = 0;
	encoder->stopped = 0;
	if (!output || encoder->channels < 1 || encoder->channels > XBOX_ADPCM_MAXIMUM_CHANNELS ||
		(sink && staging_bytes < encoder->block_bytes))
	{
		encoder->output = NULL;
		encoder->output_blocks = 0;
		encoder->full = 1;
		encoder->frames = 0;
		return 0;
	}
	encoder->output = (uint8_t *)output;
	encoder->output_blocks = output_bytes / encoder->block_bytes;
	if (sink)
	{
		encoder->sink = sink;
		encoder->sink_context = sink_context;
		encoder->staging_blocks = staging_bytes / encoder->block_bytes;
	}
	encoder->full = encoder->output_blocks == 0;
	/* (the frames held are this output's first, unless they warm it) */
	encoder->frames = encoder->warm_frames ? 0 : (uint32_t)encoder->block_frames;
	if (!encoder->full && !encoder->warm_frames && encoder->block_frames == XBOX_ADPCM_BLOCK_SAMPLES)
		block_encode(encoder);
	return 1;
}

int xbox_adpcm_encoder_continue(
	struct xbox_adpcm_encoder *encoder,
	void *output,
	uint32_t output_bytes)
{
	return encoder_continue(encoder, output, output_bytes, 0, NULL, NULL);
}

int xbox_adpcm_encoder_continue_sink(
	struct xbox_adpcm_encoder *encoder,
	void *staging,
	uint32_t staging_bytes,
	uint32_t output_bytes,
	xbox_adpcm_sink_proc sink,
	void *sink_context)
{
	if (!sink)
		return encoder_continue(encoder, NULL, 0, 0, NULL, NULL);
	return encoder_continue(encoder, staging, output_bytes, staging_bytes, sink, sink_context);
}

int xbox_adpcm_encoder_begin_sink(
	struct xbox_adpcm_encoder *encoder,
	void *staging,
	uint32_t staging_bytes,
	uint32_t output_bytes,
	int channels,
	xbox_adpcm_sink_proc sink,
	void *sink_context)
{
	if (!sink || !xbox_adpcm_encoder_begin(encoder, staging, output_bytes, channels))
	{
		memset(encoder, 0, sizeof(*encoder));
		encoder->full = 1;
		return 0;
	}
	encoder->staging_blocks = staging_bytes / encoder->block_bytes;
	if (!encoder->staging_blocks)
	{
		memset(encoder, 0, sizeof(*encoder));
		encoder->full = 1;
		return 0;
	}
	encoder->sink = sink;
	encoder->sink_context = sink_context;
	return 1;
}

void xbox_adpcm_encoder_frame(
	struct xbox_adpcm_encoder *encoder,
	int const *frame)
{
	int channel;

	if (encoder->skip_frames)
	{
		encoder->skip_frames--;
		return;
	}
	if (encoder->warm_frames)
	{
		for (channel = 0; channel < encoder->channels; channel++)
		{
			int value = frame[channel];

			encoder->block[encoder->block_frames][channel] =
				(short)(value > 32767 ? 32767 : value < -32768 ? -32768 : value);
		}
		encoder->warm_frames--;
		if (++encoder->block_frames == XBOX_ADPCM_BLOCK_SAMPLES)
			block_warm(encoder);
		return;
	}
	if (encoder->full)
	{
		if (encoder->hold && encoder->output && encoder->block_frames < XBOX_ADPCM_BLOCK_SAMPLES)
		{
			for (channel = 0; channel < encoder->channels; channel++)
			{
				int value = frame[channel];

				encoder->block[encoder->block_frames][channel] =
					(short)(value > 32767 ? 32767 : value < -32768 ? -32768 : value);
			}
			encoder->block_frames++;
			return;
		}
		encoder->truncated = 1;
		return;
	}
	for (channel = 0; channel < encoder->channels; channel++)
	{
		int value = frame[channel];

		if (value > 32767)
			value = 32767;
		if (value < -32768)
			value = -32768;
		encoder->block[encoder->block_frames][channel] = (short)value;
		encoder->sum_of_squares += (double)value * value;
		if (value < 0)
			value = -value;
		if (value > encoder->peak)
			encoder->peak = value;
	}
	encoder->frames++;
	if (++encoder->block_frames == XBOX_ADPCM_BLOCK_SAMPLES)
		block_encode(encoder);
}

void xbox_adpcm_encoder_pcm(
	struct xbox_adpcm_encoder *encoder,
	uint8_t const *pcm,
	uint32_t bytes)
{
	uint32_t frame_bytes = 2 * (uint32_t)encoder->channels;
	uint32_t frames;
	uint32_t index;

	if (!pcm || encoder->channels < 1 || encoder->channels > XBOX_ADPCM_MAXIMUM_CHANNELS)
		return;
	frames = bytes / frame_bytes;
	for (index = 0; index < frames; index++)
	{
		uint8_t const *bytes_of_frame = pcm + index * frame_bytes;
		int frame[XBOX_ADPCM_MAXIMUM_CHANNELS];
		int channel;

		if (encoder->full)
		{
			encoder->truncated = 1;
			return;
		}
		for (channel = 0; channel < encoder->channels; channel++)
			frame[channel] = (int16_t)(uint16_t)(bytes_of_frame[2 * channel] | bytes_of_frame[2 * channel + 1] << 8);
		xbox_adpcm_encoder_frame(encoder, frame);
	}
	return;
}

uint32_t xbox_adpcm_encoder_finish(
	struct xbox_adpcm_encoder *encoder)
{
	uint32_t output_frames = encoder->output_blocks * XBOX_ADPCM_BLOCK_SAMPLES;

	if (!encoder->output)
		return 0;
	if (encoder->block_frames && !encoder->full)
		block_encode(encoder);
	/* the rest is silence: blocks of zeros (a first sample of 0 and
	nibbles of 0 are 0 throughout); a sink's staged a block at a time */
	if (encoder->sink)
	{
		while (encoder->blocks_written < encoder->output_blocks && !encoder->stopped)
		{
			memset(encoder->output + encoder->staged_blocks * encoder->block_bytes, 0, encoder->block_bytes);
			encoder->blocks_written++;
			if (++encoder->staged_blocks >= encoder->staging_blocks)
				staging_flush(encoder);
		}
		staging_flush(encoder);
		encoder->full = 1;
	}
	else if (encoder->blocks_written < encoder->output_blocks)
	{
		memset(encoder->output + encoder->blocks_written * encoder->block_bytes, 0,
			(size_t)(encoder->output_blocks - encoder->blocks_written) * encoder->block_bytes);
		encoder->blocks_written = encoder->output_blocks;
		encoder->full = 1;
	}
	return encoder->frames < output_frames ? output_frames - encoder->frames : 0;
}

/* ---------- rates */

static int rate_within(long input_rate, long output_rate)
{
	return input_rate >= XBOX_ADPCM_MINIMUM_RATE && input_rate <= XBOX_ADPCM_MAXIMUM_INPUT_RATE &&
		output_rate >= XBOX_ADPCM_MINIMUM_RATE && output_rate <= XBOX_ADPCM_MAXIMUM_OUTPUT_RATE;
}

int xbox_adpcm_rate_begin(
	struct xbox_adpcm_rate *rate,
	struct xbox_adpcm_encoder *encoder,
	long input_rate,
	long output_rate)
{
	memset(rate, 0, sizeof(*rate));
	rate->encoder = encoder;
	if (!encoder || !rate_within(input_rate, output_rate))
	{
		rate->encoder = NULL;
		return 0;
	}
	rate->input_rate = (uint32_t)input_rate;
	rate->output_rate = (uint32_t)output_rate;
	rate->mode = input_rate == output_rate ? _xbox_adpcm_rate_same :
		input_rate == 2 * output_rate ? _xbox_adpcm_rate_halved : _xbox_adpcm_rate_linear;
	return 1;
}

/* (linear) the output frames that lie between the last frame and `frame` */
static void rate_interpolate(struct xbox_adpcm_rate *rate, int const *frame)
{
	int channels = rate->encoder->channels;
	int channel;

	if (!rate->have_last)
	{
		for (channel = 0; channel < channels; channel++)
			rate->last[channel] = frame[channel];
		rate->have_last = 1;
		rate->position = 0;
		return;
	}
	/* (an encoder that holds what follows a full output takes the rest:
	ogg_sound.c's pieces) */
	while (rate->position < rate->output_rate && (!rate->encoder->full || rate->encoder->hold))
	{
		int output[XBOX_ADPCM_MAXIMUM_CHANNELS];

		for (channel = 0; channel < channels; channel++)
		{
			output[channel] = rate->last[channel] + (int)((int64_t)(frame[channel] - rate->last[channel]) *
				(int64_t)rate->position / (int64_t)rate->output_rate);
		}
		xbox_adpcm_encoder_frame(rate->encoder, output);
		rate->position += rate->input_rate;
	}
	/* (the output full: the place no longer matters) */
	if (rate->position >= rate->output_rate)
		rate->position -= rate->output_rate;
	for (channel = 0; channel < channels; channel++)
		rate->last[channel] = frame[channel];
}

/* (linear) a frame through the low-pass when the rate goes down: each
frame given out as (1 2 1)/4 of it and its neighbours, one frame late */
static void rate_filter(struct xbox_adpcm_rate *rate, int const *frame)
{
	int channels = rate->encoder->channels;
	int filtered[XBOX_ADPCM_MAXIMUM_CHANNELS];
	int channel;

	if (rate->input_rate <= rate->output_rate)
	{
		rate_interpolate(rate, frame);
		return;
	}
	if (rate->filter_frames == 0)
	{
		for (channel = 0; channel < channels; channel++)
			rate->filter[0][channel] = rate->filter[1][channel] = frame[channel];
		rate->filter_frames = 1;
		return;
	}
	for (channel = 0; channel < channels; channel++)
	{
		filtered[channel] = (rate->filter[0][channel] + 2 * rate->filter[1][channel] + frame[channel]) / 4;
		rate->filter[0][channel] = rate->filter[1][channel];
		rate->filter[1][channel] = frame[channel];
	}
	rate_interpolate(rate, filtered);
}

void xbox_adpcm_rate_frame(
	struct xbox_adpcm_rate *rate,
	int const *frame)
{
	int channels;
	int channel;

	if (!rate->encoder)
		return;
	channels = rate->encoder->channels;
	if (rate->encoder->full)
	{
		rate->encoder->truncated = 1;
		return;
	}
	switch (rate->mode)
	{
	case _xbox_adpcm_rate_same:
		xbox_adpcm_encoder_frame(rate->encoder, frame);
		break;
	case _xbox_adpcm_rate_halved:
		if (!rate->have_pending)
		{
			for (channel = 0; channel < channels; channel++)
				rate->pending[channel] = frame[channel];
			rate->have_pending = 1;
			break;
		}
		for (channel = 0; channel < channels; channel++)
		{
			int middle = rate->pending[channel];

			rate->pending[channel] = (rate->previous[channel] + 2 * middle + frame[channel]) / 4;
			rate->previous[channel] = frame[channel];
		}
		rate->have_pending = 0;
		xbox_adpcm_encoder_frame(rate->encoder, rate->pending);
		break;
	default:
		rate_filter(rate, frame);
		break;
	}
}

void xbox_adpcm_rate_finish(
	struct xbox_adpcm_rate *rate)
{
	int channels;
	int channel;

	if (!rate->encoder || rate->encoder->full)
		return;
	channels = rate->encoder->channels;
	if (rate->mode == _xbox_adpcm_rate_halved && rate->have_pending)
	{
		/* (the last frame of an odd count) */
		xbox_adpcm_encoder_frame(rate->encoder, rate->pending);
		rate->have_pending = 0;
	}
	else if (rate->mode == _xbox_adpcm_rate_linear)
	{
		int last[XBOX_ADPCM_MAXIMUM_CHANNELS];

		/* the low-pass's last frame, then the output frames up to the
		input's end (the last frame held) */
		if (rate->input_rate > rate->output_rate && rate->filter_frames)
		{
			for (channel = 0; channel < channels; channel++)
				last[channel] = (rate->filter[0][channel] + 3 * rate->filter[1][channel]) / 4;
			rate->filter_frames = 0;
			rate_interpolate(rate, last);
		}
		if (rate->have_last)
		{
			for (channel = 0; channel < channels; channel++)
				last[channel] = rate->last[channel];
			rate_interpolate(rate, last);
			rate->have_last = 0;
		}
	}
}

uint64_t xbox_adpcm_rate_start(
	uint32_t first_frame,
	int halved,
	uint32_t unit_frames,
	uint32_t *skip_frames,
	uint32_t *warm_frames)
{
	/* the block before warms the encoder (from cold: near the whole's step
	index), from output frame `warm_from` */
	uint32_t warm_from = first_frame >= XBOX_ADPCM_BLOCK_SAMPLES ? first_frame - XBOX_ADPCM_BLOCK_SAMPLES : 0;
	/* (halved: output frame k is (1 2 1)/4 of input frames 2k-1 to 2k+1,
	the pairs taken from an even frame with the frame before the pair kept:
	from frame 2k-2, frame k-1 made, with the wrong frame before it, and
	skipped) */
	uint64_t input_frame = halved ? (warm_from ? 2 * ((uint64_t)warm_from - 1) : 0) : warm_from;

	if (unit_frames > 1)
		input_frame -= input_frame % unit_frames;
	*warm_frames = first_frame - warm_from;
	*skip_frames = warm_from - (uint32_t)(halved ? input_frame / 2 : input_frame);
	return input_frame;
}

uint32_t xbox_adpcm_rate_frames(
	uint64_t input_frames,
	long input_rate,
	long output_rate)
{
	uint64_t frames;

	if (!rate_within(input_rate, output_rate) || input_frames > UINT32_MAX)
		return 0;
	if (input_rate == output_rate)
		return (uint32_t)input_frames;
	if (input_rate == 2 * output_rate)
		return (uint32_t)((input_frames + 1) / 2);
	/* (the output frames k with k * input_rate below input_frames * output_rate) */
	frames = (input_frames * (uint64_t)output_rate + (uint64_t)input_rate - 1) / (uint64_t)input_rate;
	return frames > UINT32_MAX ? 0 : (uint32_t)frames;
}

/* ---------- decoding */

void xbox_adpcm_block_decode(
	uint8_t const *block,
	int channels,
	short frames[XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_MAXIMUM_CHANNELS])
{
	int channel;

	if (channels < 1 || channels > XBOX_ADPCM_MAXIMUM_CHANNELS)
		return;
	for (channel = 0; channel < channels; channel++)
		content_xbox_adpcm_decode(block, channels, channel, frames + channel, channels);
}
