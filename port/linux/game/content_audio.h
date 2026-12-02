/*
CONTENT_AUDIO.H

IMA ADPCM's step, and its tables (the Xbox's ADPCM is IMA's), one copy for the
desktop mixer's decoder (dsound_sdl.c), the hit tone's (hit_sound_decode.h)
and MCC's coder (mcc_audio.c); and the Xbox ADPCM block decoder the mixer and
the hit tone share. content_audio.c. The retail game's own copy stays in
source/sound/ima_adpcm.c, the same numbers.
*/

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

#endif
