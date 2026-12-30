/*
CONTENT_AUDIO.C

IMA ADPCM's step and its tables, the Xbox ADPCM block decoder and encoder,
and the windowed-sinc rate converter (content_audio.h). The encoder and the
converter are Project Ark's (halo2/xbox_adpcm_encoder.c's block coder,
halo2/h2_sound_codec.c's converter), shared.
*/

#include "../../../linux/game/content_audio.h"

#include <math.h>

const int content_ima_steps[CONTENT_IMA_STEP_COUNT] =
{
	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
	50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
	253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
	1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
	3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442,
	11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
	32767,
};

const int content_ima_changes[16] =
{
	-1, -1, -1, -1, 2, 4, 6, 8,
	-1, -1, -1, -1, 2, 4, 6, 8,
};

int content_ima_expand(int code, int *value, int *step)
{
	int size = content_ima_steps[*step];
	int difference = size >> 3;

	code &= 15;
	if (code & 1) difference += size >> 2;
	if (code & 2) difference += size >> 1;
	if (code & 4) difference += size;
	if (code & 8) difference = -difference;
	*value += difference;
	if (*value > 32767) *value = 32767;
	if (*value < -32768) *value = -32768;
	*step += content_ima_changes[code];
	if (*step < 0) *step = 0;
	if (*step > 88) *step = 88;
	return *value;
}

unsigned content_ima_quantize(int sample, int *value, int *step)
{
	int error = sample - *value, divisor = content_ima_steps[*step];
	unsigned code = error < 0 ? 8 : 0, bit;

	if (error < 0) error = -error;
	for (bit = 4; bit; bit >>= 1, divisor >>= 1)
	{
		if (error >= divisor)
		{
			code |= bit;
			error -= divisor;
		}
	}
	content_ima_expand((int)code, value, step);
	return code;
}

void content_xbox_adpcm_decode(const unsigned char *block, int channels, int channel, short *out, long stride)
{
	const unsigned char *header = block + channel * 4;
	int predictor = (short)(header[0] | (header[1] << 8));
	int index = header[2] > 88 ? 88 : header[2];
	int group, byte;

	out[0] = (short)predictor;
	for (group = 0; group < 8; group++)
	{
		const unsigned char *nibbles = block + 4 * channels + (group * channels + channel) * 4;

		for (byte = 0; byte < 4; byte++)
		{
			/* (nibble n codes sample n + 1) */
			int sample = group * 8 + byte * 2 + 1;

			out[sample * stride] = (short)content_ima_expand(nibbles[byte] & 0xf, &predictor, &index);
			if (sample + 1 < CONTENT_XBOX_ADPCM_BLOCK_SAMPLES)
				out[(sample + 1) * stride] = (short)content_ima_expand(nibbles[byte] >> 4, &predictor, &index);
		}
	}
}

void content_xbox_adpcm_encode(const short *frames, long stride, int channels, int *step_index, unsigned char *block)
{
	int channel, sample;

	for (sample = 0; sample < 4 * channels + 32 * channels; sample++)
		block[sample] = 0;
	for (channel = 0; channel < channels; channel++)
	{
		int predictor = frames[channel];
		int index = step_index[channel] < 0 ? 0 : step_index[channel] > 88 ? 88 : step_index[channel];

		block[channel * 4 + 0] = (unsigned char)(predictor & 0xff);
		block[channel * 4 + 1] = (unsigned char)((predictor >> 8) & 0xff);
		block[channel * 4 + 2] = (unsigned char)index;
		block[channel * 4 + 3] = 0;
		for (sample = 1; sample < CONTENT_XBOX_ADPCM_BLOCK_SAMPLES; sample++)
		{
			unsigned nibble = content_ima_quantize(frames[sample * stride + channel], &predictor, &index);
			int group = (sample - 1) / 8;
			int position = (sample - 1) % 8;
			unsigned char *byte = block + 4 * channels + (group * channels + channel) * 4 + position / 2;

			*byte |= (unsigned char)(position & 1 ? nibble << 4 : nibble);
		}
		step_index[channel] = index;
	}
}

/* ---------- the rate converter */

static uint32_t content_gcd(uint32_t a, uint32_t b)
{
	while (b)
	{
		uint32_t t = a % b;

		a = b;
		b = t;
	}
	return a;
}

/* the ratio, the cutoff (a fraction of the input's Nyquist) and the taps */
static int content_resample_shape(struct content_resample *resample, long input_rate, long output_rate,
	double *cutoff)
{
	uint32_t g;

	if (input_rate <= 0 || output_rate <= 0)
		return 0;
	g = content_gcd((uint32_t)input_rate, (uint32_t)output_rate);
	resample->in = (uint32_t)input_rate / g;
	resample->out = (uint32_t)output_rate / g;
	resample->step_whole = resample->in / resample->out;
	resample->step_phase = resample->in % resample->out;
	resample->pass_through = resample->in == resample->out;
	*cutoff = resample->out < resample->in ? 0.9 * (double)resample->out / (double)resample->in : 0.95;
	resample->half = resample->pass_through ? 0 : (int)ceil(8.0 / *cutoff);
	resample->taps = 2 * resample->half;
	return 1;
}

size_t content_resample_kernel_floats(long input_rate, long output_rate)
{
	struct content_resample resample;
	double cutoff;

	if (!content_resample_shape(&resample, input_rate, output_rate, &cutoff) || resample.pass_through)
		return 0;
	return (size_t)resample.out * (size_t)resample.taps;
}

int content_resample_begin(struct content_resample *resample, long input_rate, long output_rate, float *kernels,
	size_t kernel_floats)
{
	double cutoff;
	uint32_t phase;
	int k;

	if (!content_resample_shape(resample, input_rate, output_rate, &cutoff))
		return 0;
	if (resample->pass_through)
		return 1;
	if (resample->taps > CONTENT_RESAMPLE_MAXIMUM_TAPS || !kernels ||
		(uint64_t)resample->out * (uint64_t)resample->taps > (uint64_t)kernel_floats)
	{
		return 0;
	}
	for (phase = 0; phase < resample->out; phase++)
	{
		double fraction = (double)phase / (double)resample->out;
		double sum = 0.0;
		float *kernel = kernels + (size_t)phase * (size_t)resample->taps;

		for (k = 0; k < resample->taps; k++)
		{
			double x = (double)(k - resample->half + 1) - fraction;
			double t = x / (double)resample->half;
			double window = fabs(t) < 1.0 ? 0.42 + 0.5 * cos(3.14159265358979323846 * t) + 0.08 * cos(2.0 * 3.14159265358979323846 * t) : 0.0;
			double sinc = fabs(x) < 1e-9 ? 1.0 : sin(3.14159265358979323846 * cutoff * x) / (3.14159265358979323846 * cutoff * x);
			double weight = cutoff * sinc * window;

			kernel[k] = (float)weight;
			sum += weight;
		}
		for (k = 0; k < resample->taps; k++)
			kernel[k] = (float)((double)kernel[k] / sum);
	}
	return 1;
}

void content_resample_frames(const struct content_resample *resample, const float *kernels, const short *input,
	uint32_t input_frames, int channels, uint64_t first, uint32_t count, short *output)
{
	uint32_t index;

	for (index = 0; index < count; index++)
	{
		uint64_t j = first + index;
		int c;

		if (resample->pass_through)
		{
			for (c = 0; c < channels; c++)
				output[(size_t)index * channels + c] = j < input_frames ? input[(size_t)j * channels + c] : 0;
			continue;
		}
		{
			uint64_t position = j * resample->in / resample->out;
			uint32_t phase = (uint32_t)(j * resample->in % resample->out);
			int64_t start = (int64_t)position - resample->half + 1;
			const float *kernel = kernels + (size_t)phase * (size_t)resample->taps;

			for (c = 0; c < channels; c++)
			{
				float sum = 0.f;
				long value;
				int k;

				for (k = 0; k < resample->taps; k++)
				{
					int64_t m = start + k;

					if (m >= 0 && (uint64_t)m < input_frames)
						sum += kernel[k] * (float)input[(size_t)m * channels + c];
				}
				value = lrintf(sum);
				output[(size_t)index * channels + c] = (short)(value > 32767 ? 32767 : value < -32768 ? -32768 : value);
			}
		}
	}
}
