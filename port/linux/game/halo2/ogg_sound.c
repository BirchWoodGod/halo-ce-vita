/*
OGG_SOUND.C

(port) Halo Custom Edition's Ogg Vorbis sound permutations made Xbox ADPCM
(ogg_sound.h), for the Custom Edition reader (scene_pack_ce.c) as it builds
Halo 2 mode's kit. The stream is read whole and decoded by the game's one
Ogg Vorbis decoder (port/common/content/game/content_vorbis.c, stb_vorbis), then
taken at the sound's rate (xbox_adpcm_encoder.c: as it is, halved, or
interpolated) into whole Xbox ADPCM blocks. The interface is BirchWood's
(Project Ark's ogg_sound.h); the decoding here is this game's.

Pieces of a stream (first_frame, keep) are not kept between calls here:
the reader asks for whole permutations only.
*/

#include "ogg_sound.h"
#include "xbox_adpcm_encoder.h"

#include <stdlib.h>
#include <string.h>

/* (content_vorbis.c) a stream's samples, interleaved 16-bit (malloc'd),
its channels and rate; the frames, or -1 */
int ce_vorbis_decode(const unsigned char *data, int size, int *channels, int *sample_rate, short **samples);

/* the largest stream read whole (Halo PC's longest permutations are a few
hundred KB) */
#define OGG_SOUND_MAXIMUM_INPUT_BYTES (16u * 1024u * 1024u)

uint32_t ogg_sound_adpcm_bytes(uint32_t frames, int channels)
{
	return xbox_adpcm_bytes(frames, channels);
}

uint32_t ogg_sound_output_frames(uint64_t frames, long stream_rate, long rate)
{
	return xbox_adpcm_rate_frames(frames, stream_rate, rate);
}

static uint32_t read_le32(uint8_t const *bytes)
{
	return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

/* an Ogg page's header at bytes (within size): its whole size, or 0 */
static uint32_t page_size(uint8_t const *bytes, uint32_t size)
{
	uint32_t header, body = 0, segment;

	if (size < 27 || memcmp(bytes, "OggS", 4) || bytes[4] != 0)
		return 0;
	header = 27u + bytes[26];
	if (size < header)
		return 0;
	for (segment = 0; segment < bytes[26]; segment++)
		body += bytes[27 + segment];
	return header + body <= size ? header + body : 0;
}

int ogg_sound_measure(
	uint8_t const *head,
	uint32_t head_bytes,
	uint8_t const *tail,
	uint32_t tail_bytes,
	struct ogg_sound_stream_info *info)
{
	uint32_t serial, header, at;
	uint8_t const *packet;
	int found = 0;

	if (!head || !tail || !info)
		return 0;
	memset(info, 0, sizeof(*info));
	/* (the identification header: the first page's first packet) */
	if (!page_size(head, head_bytes))
		return 0;
	header = 27u + head[26];
	if (header + 16 > head_bytes)
		return 0;
	packet = head + header;
	if (packet[0] != 1 || memcmp(packet + 1, "vorbis", 6) || read_le32(packet + 7) != 0)
		return 0;
	info->channels = packet[11];
	info->rate = (long)read_le32(packet + 12);
	serial = read_le32(head + 14);
	if (info->channels < 1 || info->rate <= 0)
		return 0;
	/* (the last whole page of the stream with a granule position) */
	for (at = 0; at + 27 <= tail_bytes; at++)
	{
		uint8_t const *page = tail + at;
		uint32_t low, high;

		if (page[0] != 'O' || !page_size(page, tail_bytes - at) || read_le32(page + 14) != serial)
			continue;
		low = read_le32(page + 6);
		high = read_le32(page + 10);
		if (low == 0xFFFFFFFFu && high == 0xFFFFFFFFu)
			continue;
		info->frames = (uint64_t)high << 32 | low;
		found = 1;
	}
	return found;
}

enum ogg_sound_status ogg_sound_transcode(
	struct ogg_sound_request const *request,
	struct ogg_sound_result *result)
{
	struct xbox_adpcm_encoder encoder;
	struct xbox_adpcm_rate rate;
	unsigned char *input = NULL;
	short *samples = NULL;
	int channels = 0, sample_rate = 0, frames;
	long frame;

	memset(result, 0, sizeof(*result));
	if (!request || !request->read || !request->output || !request->output_bytes || request->input_bytes < 27 ||
		request->input_bytes > OGG_SOUND_MAXIMUM_INPUT_BYTES || request->channels < 1 || request->channels > 2 ||
		request->rate <= 0 || request->rate > OGG_SOUND_MAXIMUM_RATE || request->first_frame || request->sink)
	{
		result->status = _ogg_sound_bad_arguments;
		return result->status;
	}
	memset(request->output, 0, request->output_bytes);
	input = malloc(request->input_bytes);
	if (!input)
	{
		result->status = _ogg_sound_out_of_memory;
		return result->status;
	}
	if (!request->read(request->read_context, 0, request->input_bytes, input))
	{
		free(input);
		result->status = _ogg_sound_read_failed;
		return result->status;
	}
	frames = ce_vorbis_decode(input, (int)request->input_bytes, &channels, &sample_rate, &samples);
	free(input);
	if (frames < 0 || !samples)
	{
		if (samples)
			free(samples);
		result->status = _ogg_sound_not_vorbis;
		return result->status;
	}
	result->stream_channels = channels;
	result->stream_rate = sample_rate;
	result->halved = sample_rate == 2 * request->rate;
	/* (a stream of other channels than its sound's: mono made stereo, or
	stereo made mono, as the frames are taken) */
	if (!xbox_adpcm_encoder_begin(&encoder, request->output, request->output_bytes, (uint32_t)request->channels) ||
		!xbox_adpcm_rate_begin(&rate, &encoder, sample_rate, request->rate))
	{
		free(samples);
		result->status = _ogg_sound_unsupported_format;
		return result->status;
	}
	for (frame = 0; frame < frames && !encoder.full; frame++)
	{
		int values[XBOX_ADPCM_MAXIMUM_CHANNELS];
		short const *in = samples + (size_t)frame * (size_t)channels;

		if (request->channels == channels)
		{
			values[0] = in[0];
			if (channels == 2)
				values[1] = in[1];
		}
		else if (request->channels == 2)
			values[0] = values[1] = in[0];
		else
			values[0] = (in[0] + in[1]) / 2;
		xbox_adpcm_rate_frame(&rate, values);
	}
	result->truncated = frame < frames;
	xbox_adpcm_rate_finish(&rate);
	result->frames_padded = xbox_adpcm_encoder_finish(&encoder);
	result->frames_decoded = encoder.frames;
	result->sum_of_squares = encoder.sum_of_squares;
	result->peak = encoder.peak;
	free(samples);
	result->status = _ogg_sound_ok;
	return result->status;
}

int ogg_sound_kept(
	void const *working,
	size_t working_bytes,
	uint64_t stream_key,
	uint32_t *next_frame)
{
	(void)working;
	(void)working_bytes;
	(void)stream_key;
	if (next_frame)
		*next_frame = 0;
	return 0;
}

char const *ogg_sound_status_describe(enum ogg_sound_status status)
{
	switch (status)
	{
	case _ogg_sound_ok:
		return "decoded";
	case _ogg_sound_read_failed:
		return "the stream could not be read";
	case _ogg_sound_not_vorbis:
		return "not an Ogg Vorbis stream, or a damaged one";
	case _ogg_sound_unsupported_format:
		return "a format this game does not play";
	case _ogg_sound_out_of_memory:
		return "no memory to decode it";
	case _ogg_sound_bad_arguments:
		return "a request this decoder cannot take";
	default:
		return "unknown";
	}
}
