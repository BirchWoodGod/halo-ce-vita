/*
CONTENT_AUDIO.H

IMA ADPCM's step, and its tables (the Xbox's ADPCM is IMA's), one copy for the
desktop mixer's decoder (dsound_sdl.c), the hit tone's (hit_sound_decode.h)
and MCC's coder (mcc_audio.c); and the Xbox ADPCM block decoder the mixer and
the hit tone share. content_audio.c. The retail game's own copy stays in
source/sound/ima_adpcm.c, the same numbers.

And what the content converters share as they make Xbox ADPCM of other
audio (MCC's Halo 1 sounds, mcc_audio.c; Halo 2 mode's, halo2/): the block
encoder, and a windowed-sinc rate converter.
*/

#include <stddef.h>
#include <stdint.h>

#ifndef CONTENT_AUDIO_H
#define CONTENT_AUDIO_H

#define CONTENT_IMA_STEP_COUNT 89

/* an Xbox ADPCM block's bytes per channel, and its samples per channel */
#define CONTENT_XBOX_ADPCM_BLOCK_BYTES 36
#define CONTENT_XBOX_ADPCM_BLOCK_SAMPLES 64

/* each step index's step size */
extern const int content_ima_steps[CONTENT_IMA_STEP_COUNT];
/* the step index's change after each code */
extern const int content_ima_changes[16];

/* one code (a 4-bit nibble) applied to a sample and its step index, both
kept between 16-bit and 0..88: the new sample */
int content_ima_expand(int code, int *value, int *step);

/* the code (a 4-bit nibble) nearest sample from *value at *step, both then
brought on by it (content_ima_expand) */
unsigned content_ima_quantize(int sample, int *value, int *step);

/* one channel of an Xbox ADPCM block (block: all its channels' bytes, a 4-byte
header per channel, the first sample and the step index, then 4-byte groups of
eight nibbles, low nibble first, alternating between channels) into its 64
samples, at out[0], out[stride], ... The header's sample is the first, and the
nibbles code the 63 after it: the 64th only pads the block */
void content_xbox_adpcm_decode(const unsigned char *block, int channels, int channel, short *out, long stride);

/* one Xbox ADPCM block of `channels` channels (1 or 2) from its 64 frames,
frames[frame * stride + channel], into block (36 bytes a channel), as the
decoder above reads it: each channel's first sample and its step index
(step_index[channel], carried from block to block) in its header, then the
63 samples after it coded from the decoder's own arithmetic, and a padding
nibble of 0 */
void content_xbox_adpcm_encode(const short *frames, long stride, int channels, int *step_index, unsigned char *block);

/* ---------- the rate converter

A windowed-sinc converter (a Blackman window, its cutoff 0.9 of the lower of
the two Nyquists, normalised for unit gain at every phase), on the rational
ratio of the rates: output frame j lies at j * in / out input frames, its
phase one of `out` kernels of `taps` floats computed once. Input frames
before the first and past the last are silence. */

#define CONTENT_RESAMPLE_MAXIMUM_TAPS 96

struct content_resample
{
	/* the ratio in lowest terms; what each output frame adds to its input
	frame (whole, and in 1/out of a frame); the kernel's taps (even), half
	of them, and whether the rates are the same (no kernels) */
	uint32_t in;
	uint32_t out;
	uint32_t step_whole;
	uint32_t step_phase;
	int taps;
	int half;
	int pass_through;
};

/* the kernels' floats for input_rate to output_rate (0 for rates of 0) */
size_t content_resample_kernel_floats(long input_rate, long output_rate);

/* starts converting input_rate to output_rate, its kernels into `kernels`
(kernel_floats of them: content_resample_kernel_floats); 0 when they don't
fit, need more than CONTENT_RESAMPLE_MAXIMUM_TAPS taps, or a rate is not
above 0 */
int content_resample_begin(struct content_resample *resample, long input_rate, long output_rate, float *kernels,
	size_t kernel_floats);

/* output frames first..first + count - 1 of 16-bit `input` (input_frames
frames of `channels` interleaved), into `output` (as many channels,
interleaved), clamped to 16 bits */
void content_resample_frames(const struct content_resample *resample, const float *kernels, const short *input,
	uint32_t input_frames, int channels, uint64_t first, uint32_t count, short *output);

#endif
