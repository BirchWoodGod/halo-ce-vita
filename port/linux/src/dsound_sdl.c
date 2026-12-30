/*
DSOUND_SDL.C

Xbox DirectSound for the Linux build: a software mixer on an SDL3 audio
stream.

The game plays nearly everything through DirectSound streams: 16-bit stereo
PCM (music and other uncompressed sounds) and Xbox ADPCM, mono or stereo, at
22 or 44 kHz; the loading screen's tones are buffers, played as streams of
one looping packet (buffers). A packet is decoded to 16-bit PCM when the game submits it, since
the sound cache may reuse its memory once the packet completes (with
HALO_CONSOLE_DECODE_IN_MIXER, an ADPCM stream packet is decoded by the mixer
a block at a time as it plays it, before it completes: voice_packet_decode). The mixer
runs on SDL's audio thread; for every voice it resamples to the output rate
through the Xbox's own low pass (which is how SetFrequency changes pitch;
resampling) and applies:
	- the stream volume (millibels),
	- the front left and right mix bin volumes of 2D voices,
	- for 3D voices, DirectSound's inverse distance rolloff between the
	  minimum and maximum distance, an equal power pan from the source's
	  direction in listener space, and the I3DL2 direct path, obstruction
	  and occlusion levels, their high frequency levels a low pass at the
	  environment's HF reference: a sound behind a wall is muffled.
3D voices also send to the Xbox's reverb of the environment the listener is
in (reverb: dsound_xbox_reverb.inl). On stereo output with the HRTF on
(audio.spatial "headphones"), 3D voices go through the Xbox's HRTF instead of the pan (hrtf:
dsound_xbox_hrtf.inl). A moving 3D voice is
Doppler shifted (doppler_ratio; audio.doppler = false leaves it), and a
voice whose tag gives it a sound cone is quieter facing away
(voice_cone_gain), as DirectSound did both. A change of a voice's volume,
pan, pitch or low passes ramps over PARAMETER_RAMP_FRAMES, as an Xbox's did
(mix_voice). The sum plays at half its level, as an Xbox's did
(OUTPUT_LEVEL_XBOX; audio.loudness = "louder" keeps it whole), what is below
hearing is taken out of it (subsonic), and a look-ahead limiter keeps it
under full scale (limit).

The output is stereo, 5.1 or 7.1 (audio.channels; "auto" is 5.1 or 7.1 on
a device of 6 or 8 channels, else stereo). For surround the speaker config
reports AC-3, as an Xbox set to Dolby Digital does: the game then sends its
2D voices to the center and back mix bins too (dsound_initialize_channel).
3D voices are panned around the speakers the Xbox's DirectSound panned them
between, the front and back pairs (and on 7.1 the sides), not the center,
which is the 2D voices' (surround_pan). The reverb plays from those
speakers too, each its own mix of the late reverberation. The mix bins 0-5
are in SDL's channel order (FL, FR, FC, LFE, BL, BR; 7.1 adds SL, SR), so
bin n is output channel n; on 7.1 the back bins play from the side and back
pairs. The game sends nothing to the LFE bin, and neither does the mixer: a
receiver's bass management takes the low end of the other speakers to the
subwoofer, as it did for the Xbox. Stereo output mixes exactly as before.

Packets the mixer has finished are completed from DirectSoundDoWork, which
the game calls every frame, and from Flush, never from the audio thread:
the game's completion callback is not meant to run concurrently with it.

Without an audio device, a clock thread runs the same mixer into a scratch
buffer, so streams still drain at their real rate.

The audio probe (port/linux/game/audio_probe.c) records the mixer's output,
and the reverb's input and output apart (recording).

audio.volume sets the master volume (default 1.0); audio.loudness the
output's level ("xbox" or "louder"); audio.spatial turns the
reverb and the HRTF on or off (port_config.c's config_audio_reverb and
config_audio_hrtf, an older file's audio.reverb and audio.hrtf while it
isn't set); audio.resampling = "sinc" resamples with a longer
windowed sinc, "linear" by linear interpolation (resampling);
audio.enabled = false skips opening a
device; audio.buffer_frames sets the device's buffer; audio.channels
chooses stereo or 5.1 (port_config.c).
*/

#include "platform.h"
#include "sdl_platform.h"
#include "port_config.h"
#include "thread_stop.h"
#include "capture.h"
#include "../game/content_audio.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

#define OUTPUT_RATE 48000
#define OUTPUT_CHANNELS 2 /* the stereo mix's, and the reverb's outputs */
#define MAXIMUM_OUTPUT_CHANNELS 8
#define MAXIMUM_STREAM_PACKETS 64
/* (the most mixed at once, under mixer_lock: the game's thread waits out a
chunk's mix to start, stop or change a sound, so a chunk is about 5 ms of
sound - at 1024, up to 2.7 ms of the Switch's game thread for each such call
in a busy firefight) */
#define MIX_CHUNK_FRAMES 256

#define XBOX_ADPCM_BLOCK_BYTES CONTENT_XBOX_ADPCM_BLOCK_BYTES
#define XBOX_ADPCM_BLOCK_SAMPLES CONTENT_XBOX_ADPCM_BLOCK_SAMPLES

/* the resampler (resampling) */
#define RESAMPLER_ZERO_CROSSINGS 16
#define RESAMPLER_TABLE_STEPS 256
#define RESAMPLER_CUTOFF 0.96
#define RESAMPLER_KAISER_BETA 6.5
#define RESAMPLER_MAXIMUM_STRETCH 2
#define RESAMPLER_HISTORY 128
#define RESAMPLER_TAPS (2 * RESAMPLER_ZERO_CROSSINGS)
/* the Xbox's own low pass (audio.resampling = "xbox": xbox_phases): a sinc
at the source's Nyquist rate over XBOX_RESAMPLER_ZERO_CROSSINGS source frames
each side, Kaiser windowed */
#define XBOX_RESAMPLER_ZERO_CROSSINGS 4
#define XBOX_RESAMPLER_KAISER_BETA 8.3
#define XBOX_RESAMPLER_TAPS (2 * XBOX_RESAMPLER_ZERO_CROSSINGS)

/* the frames a voice cut off by Flush fades out over (voice_cut_tail): 5 ms.
Each weapon fires on its object's one channel, so a weapon that fires faster
than its sound lasts (the plasma pistol and rifle) cuts its last shot off at
every shot; dropped from wherever it was to silence, each cut clicked */
#define CUT_FADE_FRAMES 240
/* (Halo 2 mode: Halo 2 let a stopped voice's envelope run out, a tenth of a
second - cut_fade_frames) the longest fade */
#define CUT_FADE_MAXIMUM_FRAMES 4800

/* the frames a voice's volume, pan, pitch (its Doppler shift too), low
passes and way through the HRTF take to move to new ones: 64 (1.3 ms),
however many frames the mixes have, a ramp going on from one mix into the
next (mix_voice). An Xbox's took 1 to 2 ms: recorded by the OpenH1 team, a
step of each settled from 10% to 90% within them */
#define PARAMETER_RAMP_FRAMES 64

/* the default mix's blocks (mix_voice): at most MIX_BLOCK_FRAMES output
frames, over which the voice's frames move on at most MIX_BLOCK_SPAN (with
the low pass's reach on each side, inside RESAMPLER_HISTORY). MIXER_BLOCKS 0
mixes every voice a frame at a time */
#define MIX_BLOCK_FRAMES 32
#define MIX_BLOCK_SPAN 64
#ifndef MIXER_BLOCKS
#define MIXER_BLOCKS 1
#endif

/* The output's level (audio.loudness: output_loudness_read). An Xbox played
every sound at exactly half of the sum (-6.02 dB), 2D and 3D voices, the
reverb, on stereo and on AC-3 alike, and a sum over full scale still came
out whole up to twice it: measured on an Xbox by goatbutt and the OpenH1
team. "xbox" (the default) does the same, the limiter acting only on a sum
over twice full scale (limit); "louder" keeps the level before 0.9.2, the
whole sum into a limiter at -1 dBFS. */
#define OUTPUT_LEVEL_XBOX 0.5f
#define LIMITER_CEILING_XBOX 1.0f
#define OUTPUT_LEVEL_LOUDER 1.0f
#define LIMITER_CEILING_LOUDER 0.891f /* -1 dBFS */
#if defined(__GNUC__) || defined(__clang__)
#define MIXER_ALIGNED __attribute__((aligned(16)))
#else
#define MIXER_ALIGNED
#endif

/* the HRTF (hrtf; dsound_xbox_types.h: its constants and a voice's
parameters), and how long turning it on or off fades */
#include "dsound_xbox_types.h"
#define HRTF_FADE_SECONDS 0.1f

/* ---------- voices */

struct voice_packet
{
	XMEDIAPACKET packet;
	short *samples;           /* interleaved, source channel count */
	unsigned long frames;
	BOOL finished;            /* played out by the mixer, not yet completed */
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
	/* the frames of samples decoded so far: an ADPCM stream packet's are
	decoded by the mixer a block at a time as it reaches them, samples
	NULL until its first (voice_packet_decode); every other packet's are
	all its frames */
	unsigned long decoded_frames;
#endif
};

struct sdl_stream
{
	/* must be first: in C an IDirectSoundStream is just { lpVtbl } */
	IDirectSoundStream object;
	struct sdl_stream *next;
	ULONG reference_count;
	LPFNXMEDIAOBJECTCALLBACK callback;
	LPVOID context;

	/* format */
	BOOL adpcm;
	unsigned long channels;
	DWORD sample_rate;
	DWORD frequency;

	BOOL paused;
	/* a buffer played with DSBPLAY_LOOPING (buffers): its one packet starts
	over at its end, and never finishes */
	BOOL looping;

	/* 2D gains */
	float volume;             /* SetVolume */
	float mix_left, mix_right;
	float headroom;
	/* on surround output: the gains from each source channel to each
	speaker mix bin (SetMixBins, SetMixBinVolumes) */
	float surround_bins[2][MAXIMUM_OUTPUT_CHANNELS];

	/* 3D */
	BOOL has_3d;
	DWORD mode;
	float position[3];
	float minimum_distance, maximum_distance;
	/* the I3DL2 direct path's level and high frequency level, in millibels
	with obstruction and occlusion (SetI3DL2Source) */
	LONG direct, direct_hf;
	/* the I3DL2 room (reverb) send's level and high frequency level, in
	millibels with occlusion and obstruction (SetI3DL2Source). Its room
	rolloff factor is not kept: an Xbox's did nothing (voice_gains) */
	LONG room, room_hf;
	/* SetVelocity (units a second: doppler_ratio); SetConeAngles
	(degrees), SetConeOrientation and SetConeOutsideVolume (millibels):
	voice_cone_gain */
	float velocity[3];
#ifdef HALO_HALO2
	/* (port, Halo 2 mode: how much of Halo 2's Doppler shift the voice's
	sound takes, its sound class's factor - dsound_sdl_stream_doppler_factor;
	1 from the start) */
	float doppler_factor;
#endif
	DWORD cone_inside, cone_outside;
	float cone_orientation[3];
	LONG cone_outside_volume;

	struct voice_packet packets[MAXIMUM_STREAM_PACKETS];
	unsigned long packet_head;
	unsigned long packet_count;
	/* the next frame to take from the first packet not finished */
	unsigned long cursor;
	/* the resampler's (resampler_reset): the last RESAMPLER_HISTORY frames
	taken, each channel's apart and each frame twice, RESAMPLER_HISTORY apart,
	so that the frames a low pass reaches are side by side however the ring
	wraps (resampler_dot); how many were taken, the frame the output is at and
	how far past it, and the frames of silence taken since the packets ran
	out */
	float history[2][2 * RESAMPLER_HISTORY];
	unsigned long history_count;
	unsigned long center;
	double phase;
	unsigned long silence;
	/* the gains, low pass coefficients and Doppler shift where the last mix
	left them, the ones they ramp to (target_) and the frames of the ramp
	left (ramp_frames): the mixer ramps between them to avoid clicks
	(mix_voice) */
	float current_left, current_right, current_room;
	float current_direct_lowpass, current_room_lowpass;
	float current_surround[2][MAXIMUM_OUTPUT_CHANNELS];
	float target_left, target_right, target_room;
	float target_direct_lowpass, target_room_lowpass;
	float target_surround[2][MAXIMUM_OUTPUT_CHANNELS];
	unsigned long ramp_frames;
	/* the step through the frames (the frequency, Doppler shifted, over
	the output rate), ramped as the gains are */
	double current_step, target_step;
	BOOL gains_valid;
	/* the direct path's low pass, for each channel, and the room send's */
	float direct_lowpass[2];
	float room_lowpass;
	/* the HRTF's (hrtf, dsound_xbox_hrtf.inl): the parameters the voice is
	at (its bands' weights, its delays and its gain, which hrtf_process ramps
	to each mix's), each ear's last frames (the delays read them), the band
	low passes' states, and whether any of it is set yet (none while
	hrtf_valid is FALSE) */
	struct hrtf_parameters hrtf_current, hrtf_target;
	unsigned long hrtf_ramp_frames;
	float hrtf_frames[2][HRTF_FRAMES];
	float hrtf_bands[HRTF_BANDS - 1][2];
	BOOL hrtf_valid;

	/* the fade of the voice Flush cut off (voice_cut_tail): cut_tail_frames
	frames of the output's channels (cut_tail_channels of them), then as
	many of the reverb's send, already faded; the frames of it left to play
	and where they start. Made the first time the stream is cut. flushing
	is set while Flush runs: the game's callback, called as each packet is
	given back, may flush the stream again */
	float *cut_tail;
	unsigned long cut_tail_channels;
	unsigned long cut_tail_frames;
	unsigned long cut_tail_left;
	unsigned long cut_tail_read;
	BOOL flushing;
};

static pthread_mutex_t mixer_lock = PTHREAD_MUTEX_INITIALIZER;
/* The mixer holds mixer_lock a voice at a time, not for a whole chunk's mix
(mix): the game's thread, which takes it to start, stop, feed or change a
sound, waited out every voice's mix, 7% of a Switch's game thread in a
30-player match. The game's every taking of the lock counts in
mixer_lock_wanted, and between voices the mixer lets it in (musl's mutex
hands the lock to no waiter: unlocked and taken again at once, the mixer
would most often have it back first). Between voices the next stream to mix
is mix_cursor, which a stream let go then moves past it (stream_release). */
static int mixer_lock_wanted;
static struct sdl_stream *mix_cursor;
#define mixer_lock_take() \
	do \
	{ \
		__atomic_add_fetch(&mixer_lock_wanted, 1, __ATOMIC_RELAXED); \
		pthread_mutex_lock(&mixer_lock); \
		__atomic_sub_fetch(&mixer_lock_wanted, 1, __ATOMIC_RELAXED); \
	} \
	while (0)
static struct sdl_stream *streams;
/* the DirectSound buffers' voices (buffers) */
static struct sdl_stream *buffers;

/* the listener, in DirectSound's left-handed +y up space */
static struct
{
	float position[3];
	float front[3];
	float top[3];
	float rolloff_factor;
	/* meters a unit (SetDistanceFactor): the game sets 3.048, a world unit
	being 10 feet. Only Doppler uses it (doppler_ratio) */
	float distance_factor;
	/* SetVelocity: units a second (the game leaves it 0, giving each
	voice's velocity relative to the listener) */
	float velocity[3];
} listener = { { 0, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, 1.0f, 1.0f, { 0, 0, 0 } };

static float master_volume = 1.0f;
/* audio.loudness (output_loudness_read): what the sum of the voices and the
reverb is played at, and the level over which the limiter turns it down */
static float output_level = OUTPUT_LEVEL_XBOX;
static float limiter_ceiling = LIMITER_CEILING_XBOX;
/* 2, 6 or 8 (audio.channels: stereo, 5.1, 7.1), chosen when the device
first opens; the game sets its mix bins by it, so it holds while the game
runs (another device is given the same channels, which SDL converts) */
static unsigned long output_channels = 2;

/* the I3DL2 listener properties (SetI3DL2Listener), which the reverb models:
DirectSound's defaults until the game sets an environment, their room level
leaving it silent; serial counts the changes */
static DSI3DL2LISTENER environment =
{
	DSBVOLUME_MIN, 0, 0.0f, 1.49f, 0.83f, -2602, 0.007f, 200, 0.011f, 100.0f, 100.0f, 5000.0f
};
static unsigned long environment_serial;
/* the reverb (audio.spatial: config_audio_reverb) */
static BOOL reverb_enabled = TRUE;
/* audio.resampling: the Xbox's low pass ("xbox", the default), the long
windowed sinc ("sinc") or between the frames either side ("linear") */
enum resampling_mode
{
	RESAMPLING_XBOX,
	RESAMPLING_SINC,
	RESAMPLING_LINEAR
};
static enum resampling_mode resampling_mode = RESAMPLING_XBOX;

/* audio.loudness: the Xbox's level, or "louder", the one before 0.9.2 */
static void output_loudness_read(void)
{
	const char *setting = config_string("audio.loudness");
	BOOL louder = setting && !strcmp(setting, "louder");

	output_level = louder ? OUTPUT_LEVEL_LOUDER : OUTPUT_LEVEL_XBOX;
	limiter_ceiling = louder ? LIMITER_CEILING_LOUDER : LIMITER_CEILING_XBOX;
}

static enum resampling_mode resampling_mode_read(void)
{
	const char *setting = config_string("audio.resampling");

	if (setting && !strcmp(setting, "sinc"))
		return RESAMPLING_SINC;
	return setting && !strcmp(setting, "linear") ? RESAMPLING_LINEAR : RESAMPLING_XBOX;
}
/* the HRTF (audio.spatial: config_audio_hrtf): whether 3D voices are rendered for headphones (hrtf_update),
and how far the mixer has faded to it (0 to 1) */
static volatile BOOL hrtf_wanted = FALSE;
/* audio.doppler */
static BOOL doppler_enabled = TRUE;
static float hrtf_level = 0.0f;
/* the 3D voices of the mix going, and those through the HRTF (mix_voice,
for mix_cost_add) */
static unsigned long mix_voices_now, mix_hrtf_voices_now;

static float gain_from_millibels(LONG millibels)
{
	if (millibels <= DSBVOLUME_MIN)
		return 0.0f;
	return powf(10.0f, (float)millibels / 2000.0f);
}

/* The Xbox's quiet floor: what it played a voice's gain at. Measured on an
Xbox by goatbutt and the OpenH1 team, a gain came out exact down to about
-44 dB (QUIET_FLOOR_KNEE_DB), then fell away on a straight line in dB to
silence at -57 dB (QUIET_FLOOR_SILENCE_DB). The line here ends at
DirectSound's silence, -100 dB, at -57 dB in; below it a voice is silent.
A 2D voice's floor is of its volume at each mix bin; a 3D voice's of twice
its volume and distance rolloff, with its direct level (obstruction and
occlusion) on the direct path, without on the reverb send (direct_level,
voice_gains). Before, the quiet tails of distant sounds went on at levels
an Xbox never played. */
#define QUIET_FLOOR_KNEE_DB (-44.0f)
#define QUIET_FLOOR_SILENCE_DB (-57.0f)
#define QUIET_FLOOR_BOTTOM_DB (-100.0f)

static float quiet_floor(float gain)
{
	const float knee = 0.0063095734f; /* -44 dB */
	const float silence = 0.0014125375f; /* -57 dB */
	float decibels;

	if (gain >= knee)
		return gain;
	if (gain <= silence)
		return 0.0f;
	decibels = 20.0f * log10f(gain);
	decibels = QUIET_FLOOR_KNEE_DB + (decibels - QUIET_FLOOR_KNEE_DB) *
		((QUIET_FLOOR_KNEE_DB - QUIET_FLOOR_BOTTOM_DB) / (QUIET_FLOOR_KNEE_DB - QUIET_FLOOR_SILENCE_DB));
	return powf(10.0f, decibels / 20.0f);
}

/* value, or 0 once it is far too small to hear: the state of a filter or of
the reverb fed silence decays into the denormals, which many CPUs work out
slowly, and neither x86 nor ARM flushes them to zero by default */
static float flush_denormal(float value)
{
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
	/* (the same, without the compare's move of the flags to the core: on
	a Cortex-A9 that waits for every float instruction before it, and the
	mixer and the reverb flush a value a frame or more each) */
	float32x2_t values = vdup_n_f32(value);
	uint32x2_t tiny = vcalt_f32(values, vdup_n_f32(1.0e-20f));

	return vget_lane_f32(vreinterpret_f32_u32(vbic_u32(vreinterpret_u32_f32(values), tiny)), 0);
#else
	return fabsf(value) < 1.0e-20f ? 0.0f : value;
#endif
}

/* a float's magnitude (its bits without the sign; a NaN's 0), which orders as
the magnitudes do, read from memory as an integer: the limiter's and the
reverb's tests of their samples, which a float compare would make wait for the
float instructions before it on a Cortex-A9 (flush_denormal) */
#define FLOAT_ONE 0x3f800000u
static uint32_t float_magnitude(const float *value)
{
	uint32_t bits;

	memcpy(&bits, value, sizeof(bits));
	bits &= 0x7fffffffu;
	return bits > 0x7f800000u ? 0 : bits;
}

/* cos(2 pi f / OUTPUT_RATE) of a filter's frequency f, within what the
output rate holds */
static float frequency_cosine(float frequency)
{
	if (frequency < 20.0f)
		frequency = 20.0f;
	if (frequency > 0.45f * OUTPUT_RATE)
		frequency = 0.45f * OUTPUT_RATE;
	return cosf(2.0f * 3.14159265f * frequency / OUTPUT_RATE);
}

/* the coefficient a of the one-pole low pass y = x + a (y' - x) whose gain is
gain (at most 1) at the frequency of cosine (frequency_cosine) */
static float lowpass_coefficient(float gain, float cosine)
{
	float a, b;

	if (gain >= 1.0f)
		return 0.0f;
	if (gain < 0.001f)
		gain = 0.001f;
	a = 1.0f - gain * gain;
	b = 1.0f - gain * gain * cosine;
	return (b - sqrtf(b * b - a * a)) / a;
}

/* ---------- decoding (IMA ADPCM's step: content_audio.c) */

/* Xbox ADPCM: per block, a 4-byte header per channel (first sample, step
index), then 4-byte groups of eight nibbles, low nibble first, alternating
between channels; 64 samples per channel. The header's sample is the block's
first, and the nibbles code the 63 after it: the 64th nibble only pads the
block (the maps' sounds always have 0 there), and decoding it in place of the
header's sample put a wrong sample in every 64, a buzz at 344 Hz in 22 kHz
sounds. The block decoder is content_audio.c's (content_xbox_adpcm_decode),
the hit tone's too; the consoles' below is the same loop from tables. */
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
/* IMA ADPCM's expansion from tables (HALO_CONSOLE_DECODE_IN_MIXER): the
difference each nibble makes at each step index and the step index it leads
to, worked out once with content_ima_expand's own integer arithmetic
(content_audio.c), so the samples are the same. From Lord BirchWood's Vita
port, where it halved a packet's decode on a Pi 4 */
static int ima_difference_table[89][16];
static unsigned char ima_next_index_table[89][16];
static BOOL ima_tables_built;

static void ima_build_tables(void)
{
	int index, nibble;

	if (ima_tables_built)
		return;
	for (index = 0; index < 89; index++)
	{
		for (nibble = 0; nibble < 16; nibble++)
		{
			int step = content_ima_steps[index];
			int difference = step >> 3;
			int next = index + content_ima_changes[nibble];

			if (nibble & 1) difference += step >> 2;
			if (nibble & 2) difference += step >> 1;
			if (nibble & 4) difference += step;
			if (nibble & 8) difference = -difference;
			if (next < 0) next = 0;
			if (next > 88) next = 88;
			ima_difference_table[index][nibble] = difference;
			ima_next_index_table[index][nibble] = (unsigned char)next;
		}
	}
	ima_tables_built = TRUE;
}

static inline int ima_expand_table(int nibble, int *predictor, int *index)
{
	int value = *predictor + ima_difference_table[*index][nibble];

	if (value > 32767) value = 32767;
	if (value < -32768) value = -32768;
	*predictor = value;
	*index = ima_next_index_table[*index][nibble];
	return value;
}

/* blocks [first, end) of an Xbox ADPCM packet into samples, which hold the
whole packet's (a block is decoded from its own header alone) */
static void decode_adpcm_blocks(const unsigned char *source, unsigned long channels, short *samples,
	unsigned long first, unsigned long end)
{
	unsigned long block_bytes = XBOX_ADPCM_BLOCK_BYTES * channels;
	unsigned long block, channel;

	for (block = first; block < end; block++)
	{
		const unsigned char *data = source + block * block_bytes;
		short *output = samples + block * XBOX_ADPCM_BLOCK_SAMPLES * channels;

		for (channel = 0; channel < channels; channel++)
		{
			const unsigned char *header = data + channel * 4;
			int predictor = (short)(header[0] | (header[1] << 8));
			int index = header[2] > 88 ? 88 : header[2];
			unsigned long group, byte;

			output[channel] = (short)predictor;
			for (group = 0; group < 8; group++)
			{
				const unsigned char *nibbles = data + 4 * channels + (group * channels + channel) * 4;

				for (byte = 0; byte < 4; byte++)
				{
					/* nibble n codes sample n + 1 */
					unsigned long sample = group * 8 + byte * 2 + 1;

					output[sample * channels + channel] = (short)ima_expand_table(nibbles[byte] & 0xf, &predictor, &index);
					if (sample + 1 < XBOX_ADPCM_BLOCK_SAMPLES)
						output[(sample + 1) * channels + channel] = (short)ima_expand_table(nibbles[byte] >> 4, &predictor, &index);
				}
			}
		}
	}
}
#endif

static short *decode_adpcm(const unsigned char *source, unsigned long size, unsigned long channels,
	unsigned long *frame_count)
{
	unsigned long block_bytes = XBOX_ADPCM_BLOCK_BYTES * channels;
	unsigned long blocks = size / block_bytes;
	short *samples = malloc((blocks ? blocks : 1) * XBOX_ADPCM_BLOCK_SAMPLES * channels * sizeof(short));
#ifndef HALO_CONSOLE_DECODE_IN_MIXER
	unsigned long block, channel;
#endif

	if (!samples)
	{
		*frame_count = 0;
		return NULL;
	}
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
	ima_build_tables();
	decode_adpcm_blocks(source, channels, samples, 0, blocks);
#else
	for (block = 0; block < blocks; block++)
	{
		for (channel = 0; channel < channels; channel++)
		{
			content_xbox_adpcm_decode(source + block * block_bytes, (int)channels, (int)channel,
				samples + block * XBOX_ADPCM_BLOCK_SAMPLES * channels + channel, (long)channels);
		}
	}
#endif
	*frame_count = blocks * XBOX_ADPCM_BLOCK_SAMPLES;
	return samples;
}

#ifdef HALO_CONSOLE_CACHE_SCREEN
/* (the first start's screens, before there is a mixer: steamlink_cache_screen.c) */
short *console_decode_adpcm(const unsigned char *source, unsigned long size, unsigned long *frames);
short *console_decode_adpcm(const unsigned char *source, unsigned long size, unsigned long *frames)
{
	return decode_adpcm(source, size, 1, frames);
}
#endif

static short *decode_pcm(const unsigned char *source, unsigned long size, unsigned long channels,
	unsigned long *frame_count)
{
	unsigned long frames = size / (2 * channels);
	short *samples = malloc((frames ? frames : 1) * channels * sizeof(short));

	if (samples)
	{
#ifdef HALO_BIG_ENDIAN
		/* (the maps' samples are little-endian) */
		unsigned long index;

		for (index = 0; index < frames * channels; index++)
			samples[index] = (short)(source[index * 2] | (source[index * 2 + 1] << 8));
#else
		memcpy(samples, source, frames * channels * sizeof(short));
#endif
	}
	*frame_count = samples ? frames : 0;
	return samples;
}

/* ---------- 3D */

static float dot3(const float *a, const float *b)
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/* DirectSound's inverse distance law, held beyond the maximum distance. The
game sets a voice's maximum distance before its minimum, so the maximum can
be under the minimum for a moment: it is held at the minimum */
#ifdef HALO_HALO2
/* (port, Halo 2 mode: set while a Halo 2 level's sounds are loaded
(h2_sound.c). The Xbox's Halo 2 sets DirectSound's rolloff to nothing and
works out a sound's distance gain itself: inverse distance from the
minimum distance, times a linear fade from 1 at the minimum to silence at
the maximum (the game gives each voice its sound's maximum distance then,
sound_manager.c) */
int dsound_sdl_falloff_halo2;
/* (and a stereo sound placed in the world: the Xbox's Halo 2 sends both of
its channels, each at its sound mix's "stereo to 3D" gain, into the one 3D
voice at the sound's place, so the two are summed there and placed as a
mono sound is. The gain, 0 while there is none: each channel then goes to
its own side by the pan, as before) */
float dsound_sdl_stereo_3d_gain;
#endif

static float distance_attenuation(const struct sdl_stream *stream, float distance, float rolloff_factor)
{
	float minimum = stream->minimum_distance;
	float maximum = stream->maximum_distance > minimum ? stream->maximum_distance : minimum;

#ifdef HALO_HALO2
	if (dsound_sdl_falloff_halo2 && minimum > 0.0f && maximum > minimum && maximum < 1.0e6f)
	{
		float fade;

		if (distance <= minimum)
			return 1.0f;
		if (distance >= maximum)
			return 0.0f;
		fade = (maximum - distance) / (maximum - minimum);
		return minimum / distance * fade;
	}
#endif
	if (minimum <= 0.0f || distance <= minimum)
		return 1.0f;
	if (distance > maximum)
		distance = maximum;
	return minimum / (minimum + rolloff_factor * (distance - minimum));
}

static float clamp_real(float value, float minimum, float maximum);

static float clamp_unit(float value)
{
	return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

/* where a 3D voice is from the listener: to the right, up and ahead, in the
game's units */
static void voice_direction(const struct sdl_stream *stream, float *side, float *up, float *ahead)
{
	float offset[3], right_axis[3];
	int axis;

	if (stream->mode == DS3DMODE_HEADRELATIVE)
	{
		*side = stream->position[0];
		*up = stream->position[1];
		*ahead = stream->position[2];
		return;
	}
	for (axis = 0; axis < 3; axis++)
		offset[axis] = stream->position[axis] - listener.position[axis];
	/* left-handed: right = top x front */
	right_axis[0] = listener.top[1] * listener.front[2] - listener.top[2] * listener.front[1];
	right_axis[1] = listener.top[2] * listener.front[0] - listener.top[0] * listener.front[2];
	right_axis[2] = listener.top[0] * listener.front[1] - listener.top[1] * listener.front[0];
	*side = dot3(offset, right_axis);
	*up = dot3(offset, listener.top);
	*ahead = dot3(offset, listener.front);
}

/* DirectSound's sound cone: a voice is at its full level inside half its
inside angle of where it faces, at its outside volume beyond half its
outside angle, and between the two in between (in millibels). The game
sets each sound's cone from its tag; the retail maps' sounds leave the
angles 0 (and the channels start at 0), which the Xbox played as no cone,
as it does 360. The I3DL2 room send is not coned: the room still hears a
sound facing away */
static float voice_cone_gain(const struct sdl_stream *stream)
{
	float to_listener[3], length, facing, angle, inside, outside, fraction;
	int axis;

	if (!stream->cone_outside || (stream->cone_inside >= 360 && stream->cone_outside >= 360))
		return 1.0f;
	for (axis = 0; axis < 3; axis++)
	{
		to_listener[axis] = stream->mode == DS3DMODE_HEADRELATIVE ? -stream->position[axis] :
			listener.position[axis] - stream->position[axis];
	}
	length = sqrtf(dot3(to_listener, to_listener)) * sqrtf(dot3(stream->cone_orientation, stream->cone_orientation));
	if (length <= 1.0e-6f)
		return 1.0f;
	facing = dot3(to_listener, stream->cone_orientation) / length;
	angle = acosf(facing < -1.0f ? -1.0f : facing > 1.0f ? 1.0f : facing) * 57.29578f;
	inside = 0.5f * (float)stream->cone_inside;
	outside = 0.5f * (float)(stream->cone_outside > stream->cone_inside ? stream->cone_outside : stream->cone_inside);
	if (angle <= inside)
		return 1.0f;
	if (angle >= outside || outside <= inside)
		return gain_from_millibels(stream->cone_outside_volume);
	fraction = (angle - inside) / (outside - inside);
	return gain_from_millibels((LONG)(fraction * (float)stream->cone_outside_volume));
}

/* The Doppler shift of a 3D voice, the factor its frequency is played at,
as an Xbox shifted the game's moving sounds (a Warthog, a Banshee, a
projectile going past): the first order 1 + (vl + vs) / c, vl and vs the
listener's and the voice's speeds towards each other along the line between
them, c the speed of sound, the velocities turned into meters a second by
the distance factor (the game: 3.048); the game gives each voice's velocity
relative to the listener. Recorded on an Xbox by the OpenH1 team, a source
passing at 20 units a second was shifted 1.178 coming and 0.822 going, and
at 40, 1.356 and 0.644: the same either way and twice as far at twice the
speed, which (c + vl) / (c - vs), as this mixer had it, is not (1.216 and
0.849, then 1.551 and 0.738: fast passes rose higher than on an Xbox). Each
speed is held within the speed of sound, and the shift to an octave either
way, so that a projectile passing close by, or a velocity that jumps (a
teleport), takes no voice out of hearing.

The shift is the one the voice's position and velocities give at each mix,
moved to over PARAMETER_RAMP_FRAMES as any change of its pitch is
(mix_voice): an Xbox's moved with each of the game's updates and settled
within 2 ms. Recorded, a source passing at 40 units a second stepped its
pitch at each set of its position; a glide (this mixer glided over a tick,
OpenH1's over 80 ms) lags those steps. The game's velocities step little
from one tick to the next since the listener's is taken over the ticks it
was made in (observer.c), so the steps are small. */
#define DOPPLER_SPEED_OF_SOUND 343.0f
#define DOPPLER_MAXIMUM 2.0f
#ifdef HALO_HALO2
/* (port, Halo 2 mode: set while a Halo 2 level's sounds are loaded
(h2_sound.c). The Xbox's Halo 2 leaves DirectSound's Doppler out and bends
a moving sound's pitch itself: by (c + vl) / (c - vs), the speed of sound
111.548553 of the game's units a second, the shift held between three
octaves down and two up) */
int dsound_sdl_doppler_halo2;
#define DOPPLER_HALO2_SPEED_OF_SOUND 111.548553f
#define DOPPLER_HALO2_MINIMUM 0.125f
#define DOPPLER_HALO2_MAXIMUM 4.0f
#endif

static float doppler_ratio(const struct sdl_stream *stream)
{
	float to_listener[3], length, listener_speed = 0.0f, source_speed, ratio;
	int axis;

	if (!doppler_enabled || !stream->has_3d || stream->mode == DS3DMODE_DISABLE)
		return 1.0f;
	for (axis = 0; axis < 3; axis++)
	{
		to_listener[axis] = stream->mode == DS3DMODE_HEADRELATIVE ? -stream->position[axis] :
			listener.position[axis] - stream->position[axis];
	}
	length = sqrtf(dot3(to_listener, to_listener));
	if (length <= 1.0e-4f)
		return 1.0f;
	/* (towards the listener: the voice's velocity along the line, and the
	listener's along it the other way) */
	source_speed = dot3(stream->velocity, to_listener) / length * listener.distance_factor;
	if (stream->mode != DS3DMODE_HEADRELATIVE)
		listener_speed = -dot3(listener.velocity, to_listener) / length * listener.distance_factor;
#ifdef HALO_HALO2
	if (dsound_sdl_doppler_halo2)
	{
		float away = DOPPLER_HALO2_SPEED_OF_SOUND - source_speed / listener.distance_factor;

		ratio = (DOPPLER_HALO2_SPEED_OF_SOUND + listener_speed / listener.distance_factor) / (away > 0.001f ? away : 0.001f);
		ratio = clamp_real(ratio, DOPPLER_HALO2_MINIMUM, DOPPLER_HALO2_MAXIMUM);
		/* (the shift, in cents, times the sound class's Doppler factor: none
		for a class of 0, Halo 2's dialog) */
		if (stream->doppler_factor <= 0.0f)
			return 1.0f;
		return stream->doppler_factor == 1.0f ? ratio : powf(ratio, stream->doppler_factor);
	}
#endif
	source_speed = clamp_real(source_speed, -DOPPLER_SPEED_OF_SOUND, DOPPLER_SPEED_OF_SOUND);
	listener_speed = clamp_real(listener_speed, -DOPPLER_SPEED_OF_SOUND, DOPPLER_SPEED_OF_SOUND);
	ratio = 1.0f + (listener_speed + source_speed) / DOPPLER_SPEED_OF_SOUND;
	return clamp_real(ratio, 1.0f / DOPPLER_MAXIMUM, DOPPLER_MAXIMUM);
}

/* a 3D voice's direct path level before its pan, cone and the master volume:
its volume, distance rolloff and direct level (with obstruction and
occlusion), through the Xbox's quiet floor, which takes twice it
(quiet_floor) */
static float direct_level(const struct sdl_stream *stream, float rolloff)
{
	return 0.5f * quiet_floor(2.0f * stream->volume * rolloff * gain_from_millibels(stream->direct));
}

/* the gains of a 3D voice to the left and right (its direct_level, panned and
coned), and its distance rolloff (the direct path's, which its room send
takes too: voice_gains) */
static void spatialize(const struct sdl_stream *stream, float *left, float *right, float *rolloff)
{
	float distance, attenuation, pan, side, up, ahead;

	voice_direction(stream, &side, &up, &ahead);
	/* in the game's units, those of the minimum and maximum distances: the
	distance factor turns units into meters for Doppler, and scaling by it
	here put every 3D sound 3 times as far away, up to 10 dB quieter */
	distance = sqrtf(side * side + up * up + ahead * ahead);
	attenuation = distance_attenuation(stream, distance, listener.rolloff_factor);
	*rolloff = attenuation;

	/* equal power pan; close sources and sources straight ahead or behind
	stay centred, and neither ear drops below a quarter */
	{
		float horizontal = sqrtf(side * side + ahead * ahead);
		float angle;

		pan = horizontal > 1.0e-4f ? side / horizontal : 0.0f;
		if (distance < stream->minimum_distance && stream->minimum_distance > 0.0f)
			pan *= distance / stream->minimum_distance;
		pan *= 0.75f;
		angle = (pan + 1.0f) * 0.25f * 3.14159265f;
		*left = cosf(angle) * 1.41421356f * 0.70710678f;
		*right = sinf(angle) * 1.41421356f * 0.70710678f;
	}
	{
		float level = direct_level(stream, attenuation) * voice_cone_gain(stream);

		*left *= level;
		*right *= level;
	}
}

/* the voice's gains to the left and right, and to the reverb (only 3D voices
send to it, as their I3DL2 mix bin did on the Xbox), with the coefficients of
the low passes of its direct path (3D voices: obstruction and occlusion
muffle it) and of the send.

The send is twice the voice's room level (the listener's and its own, with
occlusion and obstruction) at the direct path's distance rolloff, with no
cap. Measured on an Xbox by goatbutt and the OpenH1 team: a 3D voice's
reverb was 6.0 dB over its room level and direct rolloff from half a unit
to 20 units, and the room rolloff factor (the environment's or the
voice's) changed nothing. The game sets 0 for each voice and every map's
environment has 0 too, so taken as I3DL2 has it the reverb never fell off
with distance: 6 dB under the Xbox's at the minimum distance, the same at
twice it, and 6, 14 and 20 dB over at 4, 10 and 20 times it. */
static void voice_gains(const struct sdl_stream *stream, float *left, float *right, float *room,
	float *direct_lowpass, float *room_lowpass)
{
	*room = 0.0f;
	*direct_lowpass = 0.0f;
	*room_lowpass = 0.0f;
	if (stream->has_3d && stream->mode != DS3DMODE_DISABLE)
	{
		float rolloff, cosine = frequency_cosine(environment.flHFReference);

		spatialize(stream, left, right, &rolloff);
		if (stream->direct_hf < stream->direct)
			*direct_lowpass = lowpass_coefficient(gain_from_millibels(stream->direct_hf - stream->direct), cosine);
		if (reverb_enabled)
		{
			LONG level = environment.lRoom + stream->room;
			LONG high_level = environment.lRoom + environment.lRoomHF + stream->room_hf;

			/* (the quiet floor's of twice the volume and rolloff) */
			*room = gain_from_millibels(level) * quiet_floor(2.0f * stream->volume * rolloff);
			if (*room > 0.0f && high_level < level)
				*room_lowpass = lowpass_coefficient(gain_from_millibels(high_level - level), cosine);
		}
	}
	else
	{
		*left = quiet_floor(stream->volume * stream->mix_left);
		*right = quiet_floor(stream->volume * stream->mix_right);
	}
	*left *= master_volume;
	*right *= master_volume;
	*room *= master_volume;
}

/* the speakers 3D voices are panned between, clockwise from the front right,
and their directions in radians clockwise from straight ahead. On 5.1 these
are the Xbox's four 3D speakers, the front and back pairs (ITU-R BS.775: the
fronts at 30 degrees, the backs at 110): its DirectSound panned 3D voices
around them and kept the center for 2D voices (the game's mono ones,
dsound_initialize_channel), so a sound straight ahead is between the front
pair. On 7.1 the sides are at 90 degrees and the backs at 150 */
struct surround_speaker
{
	unsigned long channel;
	float angle;
};

#define SURROUND_51_SPEAKERS 4
#define SURROUND_71_SPEAKERS 6
static const struct surround_speaker surround_51[SURROUND_51_SPEAKERS] =
{
	{ 1, 0.52359878f }, { 5, 1.91986218f }, { 4, 4.36332313f }, { 0, 5.75958653f },
};
static const struct surround_speaker surround_71[SURROUND_71_SPEAKERS] =
{
	{ 1, 0.52359878f }, { 7, 1.57079633f }, { 5, 2.61799388f }, { 4, 3.66519143f }, { 6, 4.71238898f },
	{ 0, 5.75958653f },
};

static const struct surround_speaker *surround_speakers(unsigned long *count)
{
	*count = output_channels == 8 ? SURROUND_71_SPEAKERS : SURROUND_51_SPEAKERS;
	return output_channels == 8 ? surround_71 : surround_51;
}

/* the speaker gains of a sound from a direction, side (right) and ahead: an
equal power pan between the two speakers either side of it, blended (in
power) towards all of them equally by spread, 0 to 1. Their power sums to 1,
as the stereo pan's does */
static void surround_pan(float side, float ahead, float spread, float *gains)
{
	unsigned long count, index, speaker;
	const struct surround_speaker *speakers = surround_speakers(&count);
	float angle = atan2f(side, ahead), from, width, position;

	for (speaker = 0; speaker < MAXIMUM_OUTPUT_CHANNELS; speaker++)
		gains[speaker] = 0.0f;
	if (angle < 0.0f)
		angle += 6.28318531f;
	/* the pair either side: index and the next, the last pair across the
	front */
	for (index = 0; index + 1 < count && angle >= speakers[index + 1].angle; index++)
		;
	if (angle < speakers[0].angle || index == count - 1)
	{
		index = count - 1;
		from = speakers[index].angle;
		width = speakers[0].angle + 6.28318531f - from;
		position = (angle < speakers[0].angle ? angle + 6.28318531f : angle) - from;
	}
	else
	{
		from = speakers[index].angle;
		width = speakers[index + 1].angle - from;
		position = angle - from;
	}
	position = clamp_unit(position / width);
	gains[speakers[index].channel] = cosf(position * 1.57079633f);
	gains[speakers[(index + 1) % count].channel] = sinf(position * 1.57079633f);
	for (index = 0; index < count; index++)
	{
		float *gain = &gains[speakers[index].channel];

		*gain = sqrtf((1.0f - spread) * *gain * *gain + spread / (float)count);
	}
}

/* on surround output, a voice's gains from each source channel to each
speaker (the direct path's; its room send and low passes are voice_gains'):
	- a 3D voice is panned around the 3D speakers from its direction, a
	  little spread so that it never vanishes between two, spread out
	  towards all of them inside its minimum distance and above or below, as
	  the stereo pan centres those;
	- a 2D voice goes by its mix bins: on 7.1 the Xbox's back bins play from
	  the side and back pairs. */
static void voice_surround_gains(const struct sdl_stream *stream, float gains[2][MAXIMUM_OUTPUT_CHANNELS])
{
	unsigned long speaker;

	memset(gains, 0, 2 * sizeof(gains[0]));
	if (stream->has_3d && stream->mode != DS3DMODE_DISABLE)
	{
		float side, up, ahead, distance, horizontal, attenuation, spread = 0.1f;

		voice_direction(stream, &side, &up, &ahead);
		horizontal = sqrtf(side * side + ahead * ahead);
		distance = sqrtf(side * side + up * up + ahead * ahead);
		if (horizontal <= 1.0e-4f)
			spread = 1.0f;
		else if (distance > 1.0e-4f && 0.5f * (1.0f - horizontal / distance) > spread)
			spread = 0.5f * (1.0f - horizontal / distance);
		if (distance < stream->minimum_distance && stream->minimum_distance > 0.0f &&
			1.0f - distance / stream->minimum_distance > spread)
		{
			spread = 1.0f - distance / stream->minimum_distance;
		}
		surround_pan(side, ahead, spread, gains[0]);
		attenuation = direct_level(stream, distance_attenuation(stream, distance, listener.rolloff_factor)) *
			voice_cone_gain(stream);
		for (speaker = 0; speaker < MAXIMUM_OUTPUT_CHANNELS; speaker++)
		{
			gains[0][speaker] *= attenuation;
			/* a stereo 3D voice: both channels from where it is */
			if (stream->channels == 2)
				gains[1][speaker] = gains[0][speaker] *= 0.5f;
		}
	}
	else
	{
		memcpy(gains, stream->surround_bins, 2 * sizeof(gains[0]));
		if (stream->channels == 1)
			memset(gains[1], 0, sizeof(gains[1]));
		/* (each of the Xbox's mix bins through its quiet floor) */
		for (speaker = 0; speaker < MAXIMUM_OUTPUT_CHANNELS; speaker++)
		{
			gains[0][speaker] = quiet_floor(stream->volume * gains[0][speaker]);
			gains[1][speaker] = quiet_floor(stream->volume * gains[1][speaker]);
		}
		if (output_channels == 8)
		{
			int row;

			for (row = 0; row < 2; row++)
			{
				gains[row][6] = gains[row][4] *= 0.70710678f;
				gains[row][7] = gains[row][5] *= 0.70710678f;
			}
		}
	}
	for (speaker = 0; speaker < MAXIMUM_OUTPUT_CHANNELS; speaker++)
	{
		gains[0][speaker] *= master_volume;
		gains[1][speaker] *= master_volume;
	}
}

/* ---------- the HRTF

The HRTF on (audio.spatial "headphones", or "auto" on an output whose name says
it is headphones: config_audio_hrtf) renders 3D voices on stereo output through the Xbox's own
head-related transfer function, as measured on an Xbox (dsound_xbox_hrtf.inl:
each ear's level in nine bands and its delay, for every direction, fitted to
recordings of an Xbox's output; OpenH1's model, brought over by chester in
GulchCE). The Xbox's DirectSound filtered every 3D voice through it (the game
asks for DirectSoundUseFullHRTF), on TV stereo too, so a sound behind or
above was told from one ahead. The model places a voice (hrtf_place) and
renders it (hrtf_process); this mixer keeps its own way around them: a
voice's share of the rendering fades in and out with hrtf_level
(hrtf_share), the rest of it the stereo pan's, and the parameters ramp over
PARAMETER_RAMP_FRAMES as the gains do (hrtf_mix). Inside a voice's minimum
distance (at least HRTF_NEAR) the model fades a sound to the middle, as the
pan keeps the player's own weapon and footsteps in the head.
2D voices, the reverb and surround output are as they were. */

/* (whether the band low passes are set: hrtf_initialize) */
static BOOL hrtf_ready;

#include "dsound_xbox_hrtf.inl"

/* how much of a 3D voice the HRTF takes (0 to 1), the rest the stereo
pan's: none on surround output or with the HRTF off, and the fade between
while it is turned on or off */
static float hrtf_share(const struct sdl_stream *stream)
{
	if (hrtf_level <= 0.0f || output_channels != 2 || !stream->has_3d || stream->mode == DS3DMODE_DISABLE)
		return 0.0f;
	return hrtf_level;
}

/* a voice's target for this mix (hrtf_place, centered inside the voice's
minimum distance as spatialize's pan is), its gain the pan's in the middle
(-3 dB an ear) with the voice's direct_level (its distance, direct path and
volume, through the quiet floor) and cone, at share of it */
static float hrtf_target(const struct sdl_stream *stream, float share, struct hrtf_parameters *target)
{
	float side, up, ahead, distance;

	voice_direction(stream, &side, &up, &ahead);
	distance = sqrtf(side * side + up * up + ahead * ahead);
	hrtf_place(side, up, ahead, distance, stream->minimum_distance, FALSE, target);
	target->gain = 0.70710678f * share * direct_level(stream, distance_attenuation(stream, distance,
		listener.rolloff_factor)) * voice_cone_gain(stream) * master_volume;
	target->pair[0] = 1.0f;
	target->pair[1] = 0.0f;
	return target->gain;
}

/* a voice starting (over), or taken up by the rendering again: silence
behind it */
static void hrtf_reset(struct sdl_stream *stream)
{
	memset(&stream->hrtf_current, 0, sizeof(stream->hrtf_current));
	memset(stream->hrtf_frames, 0, sizeof(stream->hrtf_frames));
	memset(stream->hrtf_bands, 0, sizeof(stream->hrtf_bands));
	stream->hrtf_ramp_frames = 0;
	stream->hrtf_valid = FALSE;
}

/* the rendering of a voice's mono direct path, mono (frames of it, at most
MIX_CHUNK_FRAMES), added to output (frames of stereo), its parameters
ramped from where they are to target over PARAMETER_RAMP_FRAMES, as the
gains are (mix_voice), a ramp going on into the next mix: a voice starting
is at the target at once, but for its gain, which comes up from silence.
Recorded by the OpenH1 team, a step of an Xbox's position through its HRTF
settled within 1 ms */
static void hrtf_mix(struct sdl_stream *stream, const float *mono, float *output, unsigned long frames,
	const struct hrtf_parameters *target)
{
	if (!hrtf_ready)
	{
		hrtf_initialize();
		hrtf_ready = TRUE;
	}
	if (!stream->hrtf_valid)
	{
		stream->hrtf_current = *target;
		stream->hrtf_current.gain = 0.0f;
		stream->hrtf_target = stream->hrtf_current;
		stream->hrtf_valid = TRUE;
	}
	if (memcmp(target, &stream->hrtf_target, sizeof(*target)))
	{
		stream->hrtf_target = *target;
		stream->hrtf_ramp_frames = PARAMETER_RAMP_FRAMES;
	}
	hrtf_process(stream, mono, output, frames, stream->hrtf_ramp_frames, target, 1.0f, 0.0f, 1.0f);
	stream->hrtf_ramp_frames = stream->hrtf_ramp_frames > frames ? stream->hrtf_ramp_frames - frames : 0;
}

/* ---------- resampling

Each voice is resampled to the output rate by band-limited interpolation (J.
O. Smith's): an output sample is the source frames around its moment, each
weighted by a windowed sinc low pass centred there. The low pass is half
down at RESAMPLER_CUTOFF of the source's band and takes the images of it
out: linear interpolation, which the mixer did before, left them only 8 to
20 dB down, a gritty haze above 11 kHz over every 22 kHz voice. For a 22 kHz
voice (most of Halo's) it keeps the band to 9.7 kHz within 0.5 dB and is
1.4 dB down at 10 kHz, and the images from 12 kHz up are 70 dB down or more;
only the top half kHz's (which the game's sounds hold little of) leave
images 11 to 11.5 kHz, 13 to 30 dB down. (At 0.88 it had cut from 8.5 kHz,
6 dB down at 9.7 kHz: duller than the Xbox. A longer low pass would take
those last images out too, at more work a voice than the consoles have.) A voice
played faster than the output rate takes its frames (a step over 1) gets the
low pass narrowed to match, up to RESAMPLER_MAXIMUM_STRETCH times, so it
does not alias. The frames come from the voice's packets in turn, so the low
pass reads straight across a packet's end into the next.

The default, audio.resampling = "xbox", is shorter: the Xbox's own low pass
(xbox_phases), which leaves a little of those images, as the Xbox did; this
long one is "sinc". audio.resampling = "linear" interpolates between the two
frames around the moment instead, as the mixer did before: brighter to some
ears, for the images it leaves. It is a choice of its own: turning the
reverb off left the low pass on. */

/* the low pass's one side, RESAMPLER_TABLE_STEPS values a source frame */
static float resampler_table[RESAMPLER_ZERO_CROSSINGS * RESAMPLER_TABLE_STEPS + 2];
/* the same low pass as the weights of a voice's taps 1 - RESAMPLER_ZERO_CROSSINGS
to RESAMPLER_ZERO_CROSSINGS, at each of RESAMPLER_TABLE_STEPS phases between two
source frames (and one row more, for the last's blend): a voice at the output
rate or slower blends two rows by its phase, which is what the table gave tap
by tap, a third of the work. resampler_deltas holds each row's step to the
next, so the blend is a multiply and an add a tap */
static float resampler_phases[RESAMPLER_TABLE_STEPS + 1][RESAMPLER_TAPS] MIXER_ALIGNED;
static float resampler_deltas[RESAMPLER_TABLE_STEPS][RESAMPLER_TAPS] MIXER_ALIGNED;

static double bessel_i0(double x)
{
	double sum = 1.0, term = 1.0;
	int k;

	for (k = 1; k < 64 && term > 1.0e-12 * sum; k++)
	{
		term *= (x / (2.0 * k)) * (x / (2.0 * k));
		sum += term;
	}
	return sum;
}

static void resampler_initialize(void)
{
	unsigned long index;

	for (index = 0; index <= RESAMPLER_ZERO_CROSSINGS * RESAMPLER_TABLE_STEPS; index++)
	{
		double distance = (double)index / RESAMPLER_TABLE_STEPS;
		double edge = distance / RESAMPLER_ZERO_CROSSINGS;
		double angle = 3.14159265358979 * RESAMPLER_CUTOFF * distance;
		double sinc = index ? sin(angle) / angle : 1.0;
		double window = bessel_i0(RESAMPLER_KAISER_BETA * sqrt(1.0 - edge * edge)) / bessel_i0(RESAMPLER_KAISER_BETA);

		resampler_table[index] = (float)(RESAMPLER_CUTOFF * sinc * window);
	}
	resampler_table[RESAMPLER_ZERO_CROSSINGS * RESAMPLER_TABLE_STEPS + 1] = 0.0f;
}

/* the low pass, distance source frames from its centre times
RESAMPLER_TABLE_STEPS */
static float resampler_weight(float distance)
{
	unsigned long index = (unsigned long)distance;
	float fraction;

	if (index >= RESAMPLER_ZERO_CROSSINGS * RESAMPLER_TABLE_STEPS)
		return 0.0f;
	fraction = distance - (float)index;
	return resampler_table[index] + (resampler_table[index + 1] - resampler_table[index]) * fraction;
}

static void resampler_phases_initialize(void)
{
	unsigned long phase, tap;

	for (phase = 0; phase <= RESAMPLER_TABLE_STEPS; phase++)
	{
		for (tap = 0; tap < 2 * RESAMPLER_ZERO_CROSSINGS; tap++)
		{
			float distance = fabsf((float)((long)tap + 1 - RESAMPLER_ZERO_CROSSINGS) -
				(float)phase / RESAMPLER_TABLE_STEPS);

			resampler_phases[phase][tap] = resampler_weight(distance * RESAMPLER_TABLE_STEPS);
		}
	}
}

static void resampler_deltas_initialize(void)
{
	unsigned long phase, tap;

	for (phase = 0; phase < RESAMPLER_TABLE_STEPS; phase++)
	{
		for (tap = 0; tap < RESAMPLER_TAPS; tap++)
			resampler_deltas[phase][tap] = resampler_phases[phase + 1][tap] - resampler_phases[phase][tap];
	}
}

/* The Xbox's own resampler (audio.resampling = "xbox", the default): a sinc
low pass at the source's Nyquist rate, never narrowed for a voice played
faster, over XBOX_RESAMPLER_ZERO_CROSSINGS source frames each side, Kaiser
windowed. Recorded on an Xbox by the OpenH1 team (one-sample clicks as 2D
voices at 22.05, 32 and 44.1 kHz, pitched 0.75 to 1.5), a click at 24 kHz,
half the output's rate, sampled the Xbox's low pass halfway between frames
at 0.598, -0.120, 0.024 and -0.003; this one gives 0.599, -0.120, 0.023 and
-0.002 (a beta of 8 to 9 fits, and over three frames each side none does),
and the images it leaves above a voice's Nyquist rate are the Xbox's within
3 dB at 24 to 66 kHz. It is shorter than the sinc's (RESAMPLER_TAPS) and
lets a little of those images through, as the Xbox did: the top of a 22 kHz
voice is a little brighter, and costs less. A row a phase, and its step to
the next, as resampler_phases and resampler_deltas */
static float xbox_phases[RESAMPLER_TABLE_STEPS + 1][XBOX_RESAMPLER_TAPS] MIXER_ALIGNED;
static float xbox_deltas[RESAMPLER_TABLE_STEPS][XBOX_RESAMPLER_TAPS] MIXER_ALIGNED;

static void xbox_resampler_initialize(void)
{
	unsigned long phase, tap;

	for (phase = 0; phase <= RESAMPLER_TABLE_STEPS; phase++)
	{
		for (tap = 0; tap < XBOX_RESAMPLER_TAPS; tap++)
		{
			double distance = (double)((long)tap + 1 - XBOX_RESAMPLER_ZERO_CROSSINGS) -
				(double)phase / RESAMPLER_TABLE_STEPS;
			double angle = 3.14159265358979 * distance, edge = distance / XBOX_RESAMPLER_ZERO_CROSSINGS;

			/* (on a frame, exactly it, and 0 at the others) */
			if (phase % RESAMPLER_TABLE_STEPS == 0)
				xbox_phases[phase][tap] = distance == 0.0 ? 1.0f : 0.0f;
			else if (fabs(edge) >= 1.0)
				xbox_phases[phase][tap] = 0.0f;
			else
			{
				xbox_phases[phase][tap] = (float)(sin(angle) / angle *
					bessel_i0(XBOX_RESAMPLER_KAISER_BETA * sqrt(1.0 - edge * edge)) /
					bessel_i0(XBOX_RESAMPLER_KAISER_BETA));
			}
		}
	}
	for (phase = 0; phase < RESAMPLER_TABLE_STEPS; phase++)
	{
		for (tap = 0; tap < XBOX_RESAMPLER_TAPS; tap++)
			xbox_deltas[phase][tap] = xbox_phases[phase + 1][tap] - xbox_phases[phase][tap];
	}
}

/* The low pass over a voice's frames, the sum of each frame times its weight:
four taps at a time where the compiler has vectors (SSE, NEON, AltiVec),
summed in four lanes, then the lanes together. Only the order of the
additions differs from tap by tap, a difference of the order of float's
rounding (-126 dB of the peak at most); MIXER_SCALAR adds them tap by tap,
the same to the bit as before. */
#if (defined(__GNUC__) || defined(__clang__)) && !defined(MIXER_SCALAR)
typedef float resampler_vector __attribute__((vector_size(16)));
typedef float resampler_unaligned_vector __attribute__((vector_size(16), aligned(4)));
/* (each row of the phase tables whole vectors, aligned) */
typedef char resampler_taps_in_fours[RESAMPLER_TAPS % 4 || XBOX_RESAMPLER_TAPS % 4 ? -1 : 1];
#define MIXER_LANES 4
#else
#define MIXER_LANES 1
#endif

/* frames[0, RESAMPLER_TAPS) weighted by the phase table's row, blended blend
of the way to the next */
static float resampler_dot(const float *frames, const float *weights, const float *deltas, float blend)
{
#if MIXER_LANES == 4
	resampler_vector sum = { 0.0f, 0.0f, 0.0f, 0.0f }, blends = { blend, blend, blend, blend };
	int tap;

	for (tap = 0; tap < RESAMPLER_TAPS; tap += 4)
	{
		resampler_vector weight = *(const resampler_vector *)(weights + tap) +
			*(const resampler_vector *)(deltas + tap) * blends;

		sum += *(const resampler_unaligned_vector *)(frames + tap) * weight;
	}
	return (sum[0] + sum[1]) + (sum[2] + sum[3]);
#else
	float sum = 0.0f;
	int tap;

	for (tap = 0; tap < RESAMPLER_TAPS; tap++)
		sum += frames[tap] * (weights[tap] + deltas[tap] * blend);
	return sum;
#endif
}

/* resampler_dot of two channels' frames, with the same weights */
static void resampler_dot2(const float *left_frames, const float *right_frames, const float *weights,
	const float *deltas, float blend, float *left, float *right)
{
#if MIXER_LANES == 4
	resampler_vector left_sum = { 0.0f, 0.0f, 0.0f, 0.0f }, right_sum = left_sum;
	resampler_vector blends = { blend, blend, blend, blend };
	int tap;

	for (tap = 0; tap < RESAMPLER_TAPS; tap += 4)
	{
		resampler_vector weight = *(const resampler_vector *)(weights + tap) +
			*(const resampler_vector *)(deltas + tap) * blends;

		left_sum += *(const resampler_unaligned_vector *)(left_frames + tap) * weight;
		right_sum += *(const resampler_unaligned_vector *)(right_frames + tap) * weight;
	}
	*left = (left_sum[0] + left_sum[1]) + (left_sum[2] + left_sum[3]);
	*right = (right_sum[0] + right_sum[1]) + (right_sum[2] + right_sum[3]);
#else
	*left = resampler_dot(left_frames, weights, deltas, blend);
	*right = resampler_dot(right_frames, weights, deltas, blend);
#endif
}

/* frames[0, XBOX_RESAMPLER_TAPS) weighted by a row of xbox_phases, as
resampler_dot */
static float xbox_dot(const float *frames, const float *weights, const float *deltas, float blend)
{
#if MIXER_LANES == 4
	resampler_vector sum = { 0.0f, 0.0f, 0.0f, 0.0f }, blends = { blend, blend, blend, blend };
	int tap;

	for (tap = 0; tap < XBOX_RESAMPLER_TAPS; tap += 4)
	{
		resampler_vector weight = *(const resampler_vector *)(weights + tap) +
			*(const resampler_vector *)(deltas + tap) * blends;

		sum += *(const resampler_unaligned_vector *)(frames + tap) * weight;
	}
	return (sum[0] + sum[1]) + (sum[2] + sum[3]);
#else
	float sum = 0.0f;
	int tap;

	for (tap = 0; tap < XBOX_RESAMPLER_TAPS; tap++)
		sum += frames[tap] * (weights[tap] + deltas[tap] * blend);
	return sum;
#endif
}

/* a voice starting (over): silence before its first frame, which the output
starts at */
static void resampler_reset(struct sdl_stream *stream)
{
	memset(stream->history, 0, sizeof(stream->history));
	stream->history_count = RESAMPLER_ZERO_CROSSINGS * RESAMPLER_MAXIMUM_STRETCH;
	stream->center = stream->history_count;
	stream->phase = 0.0;
	stream->silence = 0;
}

static float packet_sample(const struct voice_packet *packet, unsigned long frame, unsigned long channel,
	unsigned long channels)
{
	return packet->samples[frame * channels + channel] * (1.0f / 32768.0f);
}

#ifdef HALO_CONSOLE_DECODE_IN_MIXER
/* an ADPCM stream packet decoded through frame end at least, a whole block
at a time from where it got to, on the mixer's thread with the lock held
(take_frame): its samples made at its first. stream_process left it to the
mixer, as the game's thread (on a console, the tick's) queued tens of
packets a frame in a fight; its memory is the sound cache's, which the game
keeps until the packet completes, after the mixer has played it. A packet
whose samples can't be had has no frames, as stream_process gave it */
static void voice_packet_decode(const struct sdl_stream *stream, struct voice_packet *packet, unsigned long end)
{
	unsigned long first, last;

	if (!packet->samples)
	{
		ima_build_tables();
		packet->samples = malloc(packet->frames * stream->channels * sizeof(short));
		if (!packet->samples)
		{
			packet->frames = 0;
			return;
		}
	}
	first = packet->decoded_frames / XBOX_ADPCM_BLOCK_SAMPLES;
	last = (end + XBOX_ADPCM_BLOCK_SAMPLES - 1) / XBOX_ADPCM_BLOCK_SAMPLES;
	decode_adpcm_blocks((const unsigned char *)packet->packet.pvBuffer, stream->channels, packet->samples, first, last);
	packet->decoded_frames = last * XBOX_ADPCM_BLOCK_SAMPLES;
}
#endif

/* the voice's next frame, finishing the packets it passes; FALSE once they
run out */
static BOOL take_frame(struct sdl_stream *stream, float *frame)
{
	for (;;)
	{
		struct voice_packet *packet = NULL;
		unsigned long position;

		for (position = 0; position < stream->packet_count; position++)
		{
			struct voice_packet *candidate = &stream->packets[(stream->packet_head + position) % MAXIMUM_STREAM_PACKETS];

			if (!candidate->finished)
			{
				packet = candidate;
				break;
			}
		}
		if (!packet)
			return FALSE;
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
		if (stream->cursor < packet->frames && stream->cursor >= packet->decoded_frames)
			voice_packet_decode(stream, packet, stream->cursor + 1);
#endif
		if (stream->cursor < packet->frames)
		{
			frame[0] = packet_sample(packet, stream->cursor, 0, stream->channels);
			frame[1] = packet_sample(packet, stream->cursor, stream->channels - 1, stream->channels);
			stream->cursor++;
			return TRUE;
		}
		stream->cursor = 0;
		if (stream->looping && packet->frames)
			continue;
		packet->finished = TRUE;
	}
}

/* the block mix's take_frame: count frames into the voice's history (each
slot written twice, as take_frame's callers write it), a run of a packet at
a time; after the last packet, silence. The same frames as count calls of
take_frame (the game adds no packet while the mixer holds the lock, so once
the packets run out they stay out for the voice's mix) */
static void history_fill(struct sdl_stream *stream, unsigned long count, unsigned long *history_count,
	unsigned long *silence)
{
	unsigned long taken = *history_count;

	while (count)
	{
		struct voice_packet *packet = NULL;
		unsigned long position, run, channels = stream->channels, last = channels - 1, index;
		const short *samples;

		for (position = 0; position < stream->packet_count; position++)
		{
			struct voice_packet *candidate = &stream->packets[(stream->packet_head + position) % MAXIMUM_STREAM_PACKETS];

			if (!candidate->finished)
			{
				packet = candidate;
				break;
			}
		}
		if (!packet)
		{
			for (; count; count--, taken++)
			{
				unsigned long slot = taken % RESAMPLER_HISTORY;

				stream->history[0][slot] = stream->history[0][slot + RESAMPLER_HISTORY] = 0.0f;
				stream->history[1][slot] = stream->history[1][slot + RESAMPLER_HISTORY] = 0.0f;
				(*silence)++;
			}
			break;
		}
		if (stream->cursor >= packet->frames)
		{
			stream->cursor = 0;
			if (!(stream->looping && packet->frames))
				packet->finished = TRUE;
			continue;
		}
		run = packet->frames - stream->cursor;
		if (run > count)
			run = count;
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
		if (stream->cursor + run > packet->decoded_frames)
			voice_packet_decode(stream, packet, stream->cursor + run);
		/* (a packet whose samples could not be had has no frames) */
		if (stream->cursor >= packet->frames)
			continue;
		if (stream->cursor + run > packet->frames)
			run = packet->frames - stream->cursor;
#endif
		samples = packet->samples + stream->cursor * channels;
		for (index = 0; index < run; index++, taken++, samples += channels)
		{
			unsigned long slot = taken % RESAMPLER_HISTORY;
			float left = samples[0] * (1.0f / 32768.0f), right = samples[last] * (1.0f / 32768.0f);

			stream->history[0][slot] = stream->history[0][slot + RESAMPLER_HISTORY] = left;
			stream->history[1][slot] = stream->history[1][slot + RESAMPLER_HISTORY] = right;
		}
		stream->cursor += run;
		count -= run;
		*silence = 0;
	}
	*history_count = taken;
}

#ifdef HALO_CONSOLE_STEADY_MIX
/* (HALO_CONSOLE_STEADY_MIX) history_fill for a steady block's frames at
once, as far as the packets have them: up to count frames into the voice's
history, never silence; the frames taken. What it takes, finishes and
decodes is what history_fill would, asked for the same frames a few at a
time (a block's frames each asked for theirs: a call a frame, whose way to
the packet cost more than the frames). The frames after the packets' end,
if the block reaches them, are history_fill's to take, a frame's at a time
as before, so the voice's silence is counted and stops it where it did. */
static unsigned long history_take(struct sdl_stream *stream, unsigned long count, unsigned long *history_count,
	unsigned long *silence)
{
	unsigned long taken = *history_count, wanted = count;
	const unsigned long channels = stream->channels;
	float (*history)[2 * RESAMPLER_HISTORY] = stream->history;

	while (count)
	{
		struct voice_packet *packet = NULL;
		unsigned long position, run;
		const short *samples;

		for (position = 0; position < stream->packet_count; position++)
		{
			struct voice_packet *candidate = &stream->packets[(stream->packet_head + position) % MAXIMUM_STREAM_PACKETS];

			if (!candidate->finished)
			{
				packet = candidate;
				break;
			}
		}
		if (!packet)
			break;
		if (stream->cursor >= packet->frames)
		{
			stream->cursor = 0;
			if (!(stream->looping && packet->frames))
				packet->finished = TRUE;
			continue;
		}
		run = packet->frames - stream->cursor;
		if (run > count)
			run = count;
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
		if (stream->cursor + run > packet->decoded_frames)
			voice_packet_decode(stream, packet, stream->cursor + run);
		/* (a packet whose samples could not be had has no frames) */
		if (stream->cursor >= packet->frames)
			continue;
		if (stream->cursor + run > packet->frames)
			run = packet->frames - stream->cursor;
#endif
		samples = packet->samples + stream->cursor * channels;
		stream->cursor += run;
		count -= run;
		*silence = 0;
		while (run)
		{
			/* (as far as the ring goes before it wraps) */
			unsigned long slot = taken % RESAMPLER_HISTORY, span = RESAMPLER_HISTORY - slot, index = 0;
			float *left = history[0] + slot, *right = history[1] + slot;

			if (span > run)
				span = run;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
			/* (a 16-bit sample is a float exactly, and so is it over 32768:
			four at a time are the same floats) */
			if (channels == 1)
			{
				for (; index + 4 <= span; index += 4)
				{
					float32x4_t frames = vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(vld1_s16(samples + index))), 1.0f / 32768.0f);

					vst1q_f32(left + index, frames);
					vst1q_f32(left + index + RESAMPLER_HISTORY, frames);
					vst1q_f32(right + index, frames);
					vst1q_f32(right + index + RESAMPLER_HISTORY, frames);
				}
			}
			else
			{
				for (; index + 4 <= span; index += 4)
				{
					int16x4x2_t pairs = vld2_s16(samples + index * 2);
					float32x4_t lefts = vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(pairs.val[0])), 1.0f / 32768.0f);
					float32x4_t rights = vmulq_n_f32(vcvtq_f32_s32(vmovl_s16(pairs.val[1])), 1.0f / 32768.0f);

					vst1q_f32(left + index, lefts);
					vst1q_f32(left + index + RESAMPLER_HISTORY, lefts);
					vst1q_f32(right + index, rights);
					vst1q_f32(right + index + RESAMPLER_HISTORY, rights);
				}
			}
#endif
			for (; index < span; index++)
			{
				float first = samples[index * channels] * (1.0f / 32768.0f);
				float last = samples[index * channels + channels - 1] * (1.0f / 32768.0f);

				left[index] = left[index + RESAMPLER_HISTORY] = first;
				right[index] = right[index + RESAMPLER_HISTORY] = last;
			}
			samples += span * channels;
			taken += span;
			run -= span;
		}
	}
	*history_count = taken;
	return wanted - count;
}
#endif

/* whether the voice has a frame to take; the packets with none left are
marked finished on the way, as take_frame marks them */
static BOOL voice_has_frames(struct sdl_stream *stream)
{
	unsigned long position;

	for (position = 0; position < stream->packet_count; position++)
	{
		struct voice_packet *packet = &stream->packets[(stream->packet_head + position) % MAXIMUM_STREAM_PACKETS];

		if (packet->finished)
			continue;
		if (stream->cursor < packet->frames)
			return TRUE;
		stream->cursor = 0;
		packet->finished = TRUE;
	}
	return FALSE;
}

#ifdef HALO_CONSOLE_STEADY_MIX
/* HALO_CONSOLE_STEADY_MIX: the default mix's blocks (mix_voice) whose voice
is at its gains, pitch and low pass - no ramp going on - and sends nothing
to the reverb, with linear resampling, mixed in passes of their own: the
frames' places, then the frames between each two taken into a row, the
direct path's low pass over the row, and the row added to the output four
frames at a time. The arithmetic of each frame is the block mix's own, in
its order, so the output is the same to the bit; what is left out is what
a steady block has no use for (the low pass's table rows, the ramps' adds
of nothing and tests, a mono voice's second low pass of the same frames).
HALO_AUDIO_STEADY_MIX=0 mixes every block as before.
HALO_AUDIO_STEADY_MIX_CHECK=1 (a check, never for play) mixes every voice
both ways, from the same state, and counts the mixes whose frames or whose
voice's state after differ: a line in the log every ten seconds. */
static BOOL steady_mix = TRUE, steady_mix_check = FALSE;
static unsigned long steady_mix_frames, steady_mix_voice_frames;

/* (a value that adding nothing to leaves the same to the bit: any but -0) */
static BOOL steady_value(float value)
{
	uint32_t bits;

	memcpy(&bits, &value, sizeof(bits));
	return bits != 0x80000000u;
}
#endif

/* ---------- mixing */

/* mixes one voice into output (frames of output_channels floats), and into
the reverb's send (frames of mono).

A voice starting is at once at its gains, pitch and way through the HRTF. A
change to any of them from the last mix's ramps from where they are to the
new ones over PARAMETER_RAMP_FRAMES, then holds them: a ramp the mix's frames
end goes on in the next mix, and one changed before its end ramps on from
where it got to, so that a change takes the same time however many frames
the mixes have (SDL asks for any number; a mix is at most MIX_CHUNK_FRAMES).
Ramped over each whole mix, as they were, a change took 5 ms in a mix of 256
frames and a fraction of a millisecond in the short mix that ends a
device's request, a click. */
static void mix_voice(struct sdl_stream *stream, float *output, float *send, unsigned long frames)
{
	double step, ramp_step, base_step, target_step;
	float target_left, target_right, target_room, left, right, room, ramp_left, ramp_right, ramp_room, scale;
	float target_direct_lowpass, target_room_lowpass, direct_lowpass, room_lowpass;
	float ramp_direct_lowpass, ramp_room_lowpass, ramp_share;
	float direct_state[2], room_state;
	long width;
	unsigned long frame, ramp_frames;
	double voice_phase;
	unsigned long voice_center, voice_history_count, voice_silence, voice_channels;
	/* on surround output, the speakers' gains (voice_surround_gains) */
	BOOL surround = output_channels > 2;
	float target_surround[2][MAXIMUM_OUTPUT_CHANNELS], surround_gains[2][MAXIMUM_OUTPUT_CHANNELS];
	float ramp_surround[2][MAXIMUM_OUTPUT_CHANNELS];
	unsigned long speaker;
	/* on stereo output with the HRTF on, the binaural rendering's share of a
	3D voice, and its targets (hrtf) */
	float share, target_hrtf = 0.0f;
	struct hrtf_parameters hrtf_parameters;
	float hrtf_mono[MIX_CHUNK_FRAMES];
	BOOL binaural;
#ifdef HALO_HALO2
	/* a stereo 3D voice's channels summed at this gain (dsound_sdl_stereo_3d_gain) */
	float stereo_3d_gain = stream->channels == 2 && stream->has_3d && stream->mode != DS3DMODE_DISABLE ?
		dsound_sdl_stereo_3d_gain : 0.0f;
#endif

	if (stream->paused || !stream->packet_count || !stream->sample_rate)
		return;
	base_step = (double)(stream->frequency ? stream->frequency : stream->sample_rate) / OUTPUT_RATE;
	target_step = base_step * doppler_ratio(stream);
	{
	}
	/* the low pass narrowed for a voice taking frames faster than the output
	rate (at the fastest it is in this mix), and the frames it reaches on
	each side */
	{
		double fastest = stream->gains_valid && stream->current_step > target_step ? stream->current_step :
			target_step;

		scale = fastest > 1.0 ? (float)(1.0 / (fastest < RESAMPLER_MAXIMUM_STRETCH ? fastest :
			RESAMPLER_MAXIMUM_STRETCH)) : 1.0f;
	}
	width = (long)ceilf(RESAMPLER_ZERO_CROSSINGS / scale);
	/* a voice that ran dry and stopped (below) starts over once it has
	frames again: stream_process starts over only a stream with no packets,
	and the next can come before the finished ones are completed */
	if (stream->silence > (unsigned long)(2 * width))
	{
		if (!voice_has_frames(stream))
			return;
		resampler_reset(stream);
		stream->gains_valid = FALSE;
	}
	voice_gains(stream, &target_left, &target_right, &target_room, &target_direct_lowpass, &target_room_lowpass);
	if (surround)
		voice_surround_gains(stream, target_surround);
	share = frames <= MIX_CHUNK_FRAMES ? hrtf_share(stream) : 0.0f;
	if (!stream->gains_valid)
		hrtf_reset(stream);
	if (share > 0.0f)
	{
		target_hrtf = hrtf_target(stream, share, &hrtf_parameters);
		target_left *= 1.0f - share;
		target_right *= 1.0f - share;
	}
	/* (a voice turned all the way down needs none of it) */
	/* (and never in a mix longer than hrtf_mono holds: a voice whose
	rendering was fading out when such a mix came had it written past the
	end. Its rendering ends there, as for a voice that needs none) */
	binaural = frames <= MIX_CHUNK_FRAMES &&
		(target_hrtf > 0.0f || (stream->hrtf_valid && stream->hrtf_current.gain > 0.0f));
	if (!stream->gains_valid)
	{
		if (surround)
		{
			memcpy(stream->current_surround, target_surround, sizeof(target_surround));
			memcpy(stream->target_surround, target_surround, sizeof(target_surround));
		}
		stream->current_left = stream->target_left = target_left;
		stream->current_right = stream->target_right = target_right;
		stream->current_room = stream->target_room = target_room;
		stream->current_step = stream->target_step = target_step;
		stream->current_direct_lowpass = stream->target_direct_lowpass = target_direct_lowpass;
		stream->current_room_lowpass = stream->target_room_lowpass = target_room_lowpass;
		stream->direct_lowpass[0] = stream->direct_lowpass[1] = 0.0f;
		stream->room_lowpass = 0.0f;
		stream->ramp_frames = 0;
		stream->gains_valid = TRUE;
	}
	else if (target_left != stream->target_left || target_right != stream->target_right ||
		target_room != stream->target_room || target_step != stream->target_step ||
		target_direct_lowpass != stream->target_direct_lowpass ||
		target_room_lowpass != stream->target_room_lowpass ||
		(surround && memcmp(target_surround, stream->target_surround, sizeof(target_surround))))
	{
		stream->target_left = target_left;
		stream->target_right = target_right;
		stream->target_room = target_room;
		stream->target_step = target_step;
		stream->target_direct_lowpass = target_direct_lowpass;
		stream->target_room_lowpass = target_room_lowpass;
		if (surround)
			memcpy(stream->target_surround, target_surround, sizeof(target_surround));
		stream->ramp_frames = PARAMETER_RAMP_FRAMES;
	}
	ramp_frames = stream->ramp_frames;
	ramp_share = ramp_frames ? 1.0f / (float)ramp_frames : 0.0f;
	step = stream->current_step;
	ramp_step = ramp_frames ? (target_step - step) / (double)ramp_frames : 0.0;
	left = stream->current_left;
	right = stream->current_right;
	room = stream->current_room;
	direct_lowpass = stream->current_direct_lowpass;
	room_lowpass = stream->current_room_lowpass;
	/* the low passes' states, here while the mix writes the output (which
	the compiler cannot tell from them) */
	direct_state[0] = stream->direct_lowpass[0];
	direct_state[1] = stream->direct_lowpass[1];
	room_state = stream->room_lowpass;
	ramp_left = (target_left - left) * ramp_share;
	ramp_right = (target_right - right) * ramp_share;
	ramp_room = (target_room - room) * ramp_share;
	ramp_direct_lowpass = (target_direct_lowpass - direct_lowpass) * ramp_share;
	ramp_room_lowpass = (target_room_lowpass - room_lowpass) * ramp_share;
	if (surround)
	{
		for (speaker = 0; speaker < MAXIMUM_OUTPUT_CHANNELS; speaker++)
		{
			surround_gains[0][speaker] = stream->current_surround[0][speaker];
			surround_gains[1][speaker] = stream->current_surround[1][speaker];
			ramp_surround[0][speaker] = (target_surround[0][speaker] - surround_gains[0][speaker]) * ramp_share;
			ramp_surround[1][speaker] = (target_surround[1][speaker] - surround_gains[1][speaker]) * ramp_share;
		}
	}

	/* the voice's place in its frames and its channels, here while the mix
	writes the output: the builds read memory as any type
	(-fno-strict-aliasing), so each store to the output had them read again
	from the stream, every frame of every voice; put back after */
	voice_phase = stream->phase;
	voice_center = stream->center;
	voice_history_count = stream->history_count;
	voice_silence = stream->silence;
	voice_channels = stream->channels;
	if (MIXER_BLOCKS && !surround && !binaural &&
#ifdef HALO_HALO2
		/* (a stereo 3D voice's summed channels: the frame at a time mix) */
		!stereo_3d_gain &&
#endif
		(resampling_mode == RESAMPLING_XBOX || resampling_mode == RESAMPLING_LINEAR))
	{
		/* the default mix (stereo, the Xbox's low pass or linear, no HRTF), in blocks:
		the same arithmetic as a frame at a time (below), in the same
		order, in three passes over up to MIX_BLOCK_FRAMES frames. First
		each frame's place in the voice's frames (its center, and the row
		and blend of xbox_phases), then the frames the low pass reaches
		taken (and the voice's end found), then the frames mixed. A block
		ends where a ramp does, so the gains' and low passes' tests hold
		for all of its frames: none of the float compares, and only one
		float-to-integer move, a frame (on a Cortex-A9 each waits for the
		float instructions before it) */
		BOOL linear = resampling_mode == RESAMPLING_LINEAR;

		frame = 0;
		while (frame < frames)
		{
			unsigned long centers[MIX_BLOCK_FRAMES + 1], rows[MIX_BLOCK_FRAMES];
			float blends[MIX_BLOCK_FRAMES];
			double phases[MIX_BLOCK_FRAMES + 1], steps[MIX_BLOCK_FRAMES + 1];
			double block_ramp_step = ramp_step;
			unsigned long count = frames - frame, planned, mixed, index;
			unsigned long block_center = voice_center;
			BOOL quiet, direct_on, room_on;

			if (count > MIX_BLOCK_FRAMES)
				count = MIX_BLOCK_FRAMES;
			if (ramp_frames > frame && ramp_frames - frame < count)
				count = ramp_frames - frame;
#ifdef HALO_CONSOLE_STEADY_MIX
			/* (a steady block: HALO_CONSOLE_STEADY_MIX. No ramp reaches it, so
			the gains, the low pass and the step are the same for all of its
			frames, and adding the ramps' zeros would leave them so) */
			if (steady_mix && linear && ramp_frames <= frame && ramp_step == 0.0 && step > 0.0 && !room && !ramp_left &&
				!ramp_right && !ramp_room && !ramp_direct_lowpass && !ramp_room_lowpass && steady_value(left) &&
				steady_value(right) && steady_value(room) && steady_value(direct_lowpass) && steady_value(room_lowpass))
			{
				float lefts[MIX_BLOCK_FRAMES], rights[MIX_BLOCK_FRAMES];

				for (planned = 0; planned < count && voice_center - block_center <= MIX_BLOCK_SPAN; planned++)
				{
					unsigned long whole;

					centers[planned] = voice_center;
					phases[planned] = voice_phase;
					voice_phase += step;
					whole = (unsigned long)voice_phase;
					voice_phase -= (double)whole;
					voice_center += whole;
				}
				centers[planned] = voice_center;
				phases[planned] = voice_phase;
				/* (the frames the block's last frame reaches, taken at once as
				far as the packets go: history_take; then each frame's as
				before, which takes only what is past the packets' end) */
				if (planned)
				{
					long wanted = (long)(centers[planned - 1] + (unsigned long)width + 1 - voice_history_count);

					if (wanted > 0)
						history_take(stream, (unsigned long)wanted, &voice_history_count, &voice_silence);
				}
				if (planned && (long)(centers[planned - 1] + (unsigned long)width + 1 - voice_history_count) <= 0 &&
					voice_silence <= (unsigned long)(2 * width))
				{
					/* (the last frame has its frames, so each before it has:
					nothing more to take, and the silence stays as it is) */
					mixed = planned;
				}
				else
				{
					for (mixed = 0; mixed < planned; mixed++)
					{
						long wanted = (long)(centers[mixed] + (unsigned long)width + 1 - voice_history_count);

						if (wanted > 0)
							history_fill(stream, (unsigned long)wanted, &voice_history_count, &voice_silence);
						if (voice_silence > (unsigned long)(2 * width))
							break;
					}
				}
				if (mixed < planned)
				{
					voice_phase = phases[mixed];
					voice_center = centers[mixed];
				}
				steady_mix_frames += mixed;
				if (!left && !right)
				{
					/* (turned all the way down: only its low pass's state
					moves on) */
					if (direct_lowpass)
					{
						for (index = 0; index < mixed; index++)
						{
							float sample_left = 0.0f, sample_right = 0.0f;

							sample_left = flush_denormal(sample_left + direct_lowpass * (direct_state[0] - sample_left));
							sample_right = flush_denormal(sample_right + direct_lowpass * (direct_state[1] - sample_right));
							direct_state[0] = sample_left;
							direct_state[1] = sample_right;
						}
					}
					else if (mixed)
						direct_state[0] = direct_state[1] = 0.0f;
				}
				else if (mixed)
				{
					const float *history_left = stream->history[0], *history_right = stream->history[1];
					const float *mixed_rights = rights;
					float *out = output + frame * 2;
					BOOL alike;

					if (voice_channels == 1)
					{
						/* (a mono voice's two channels are the same frames:
						take_frame, history_fill) */
						for (index = 0; index < mixed; index++)
						{
							unsigned long a = centers[index] % RESAMPLER_HISTORY;
							float fraction = (float)phases[index];
							float left_first = history_left[a];

							lefts[index] = left_first + (history_left[a + 1] - left_first) * fraction;
						}
						mixed_rights = lefts;
					}
					else
					{
						for (index = 0; index < mixed; index++)
						{
							unsigned long a = centers[index] % RESAMPLER_HISTORY;
							float fraction = (float)phases[index];
							float left_first = history_left[a], right_first = history_right[a];

							lefts[index] = left_first + (history_left[a + 1] - left_first) * fraction;
							rights[index] = right_first + (history_right[a + 1] - right_first) * fraction;
						}
					}
					/* (and from the same state, one low pass is both) */
					alike = voice_channels == 1 && !memcmp(&direct_state[0], &direct_state[1], sizeof(float));
					if (direct_lowpass)
					{
						float state_left = direct_state[0], state_right = direct_state[1];

						if (alike)
						{
							for (index = 0; index < mixed; index++)
							{
								state_left = flush_denormal(lefts[index] + direct_lowpass * (state_left - lefts[index]));
								lefts[index] = state_left;
							}
						}
						else
						{
							/* (a mono voice whose low passes are apart: its
							second from a row of its own) */
							if (mixed_rights == lefts)
							{
								memcpy(rights, lefts, mixed * sizeof(float));
								mixed_rights = rights;
							}
							for (index = 0; index < mixed; index++)
							{
								state_left = flush_denormal(lefts[index] + direct_lowpass * (state_left - lefts[index]));
								state_right = flush_denormal(rights[index] + direct_lowpass * (state_right - rights[index]));
								lefts[index] = state_left;
								rights[index] = state_right;
							}
						}
					}
					direct_state[0] = lefts[mixed - 1];
					direct_state[1] = mixed_rights[mixed - 1];
					index = 0;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
					for (; index + 4 <= mixed; index += 4)
					{
						float32x4x2_t pairs = vld2q_f32(out + index * 2);

						pairs.val[0] = vaddq_f32(pairs.val[0], vmulq_n_f32(vld1q_f32(lefts + index), left));
						pairs.val[1] = vaddq_f32(pairs.val[1], vmulq_n_f32(vld1q_f32(mixed_rights + index), right));
						vst2q_f32(out + index * 2, pairs);
					}
#endif
					for (; index < mixed; index++)
					{
						out[index * 2] += lefts[index] * left;
						out[index * 2 + 1] += mixed_rights[index] * right;
					}
				}
				frame += mixed;
				if (mixed < planned)
					break;
				continue;
			}
#endif
			/* (a block's centers move on at most MIX_BLOCK_SPAN frames, so that
			the frames its last takes leave the first's in the history) */
			for (planned = 0; planned < count && voice_center - block_center <= MIX_BLOCK_SPAN; planned++)
			{
				double position = voice_phase * RESAMPLER_TABLE_STEPS;
				unsigned long row = (unsigned long)position, whole;

				centers[planned] = voice_center;
				phases[planned] = voice_phase;
				steps[planned] = step;
				rows[planned] = row;
				blends[planned] = (float)(position - (double)row);
				voice_phase += step;
				/* (the whole frames passed, taken off at once: each 1.0 taken
				off by itself was exact, and so is their sum) */
				whole = (unsigned long)voice_phase;
				voice_phase -= (double)whole;
				voice_center += whole;
				if (frame + planned + 1 == ramp_frames)
				{
					step = target_step;
					ramp_step = 0.0;
				}
				else
					step += ramp_step;
			}
			centers[planned] = voice_center;
			phases[planned] = voice_phase;
			steps[planned] = step;
			/* the frames ahead the low pass reaches; after the last packet,
			silence, until what was taken has played out */
			for (mixed = 0; mixed < planned; mixed++)
			{
				long wanted = (long)(centers[mixed] + (unsigned long)width + 1 - voice_history_count);

				if (wanted > 0)
					history_fill(stream, (unsigned long)wanted, &voice_history_count, &voice_silence);
				if (voice_silence > (unsigned long)(2 * width))
					break;
			}
			if (mixed < planned)
			{
				/* (it ran dry: the frames from there on are not mixed) */
				voice_phase = phases[mixed];
				voice_center = centers[mixed];
				step = steps[mixed];
				ramp_step = block_ramp_step;
			}
			quiet = !left && !right && !room && !ramp_left && !ramp_right && !ramp_room;
			direct_on = direct_lowpass || ramp_direct_lowpass;
			room_on = room || ramp_room;
			for (index = 0; index < mixed; index++, frame++)
			{
				float sample_left = 0.0f, sample_right = 0.0f;

				/* (a voice turned all the way down, and not sending to the
				reverb, only moves on) */
				if (quiet)
				{
				}
				else if (linear)
				{
					/* (audio.resampling "linear": between the frames either
					side, as the frame at a time mix below) */
					unsigned long a = centers[index] % RESAMPLER_HISTORY;
					const float *left_frames = stream->history[0] + a, *right_frames = stream->history[1] + a;
					float fraction = (float)phases[index];

					sample_left = left_frames[0] + (left_frames[1] - left_frames[0]) * fraction;
					sample_right = right_frames[0] + (right_frames[1] - right_frames[0]) * fraction;
				}
				else
				{
					unsigned long first = (centers[index] + 1 - XBOX_RESAMPLER_ZERO_CROSSINGS) % RESAMPLER_HISTORY;
					const float *weights = xbox_phases[rows[index]], *deltas = xbox_deltas[rows[index]];

					sample_left = xbox_dot(stream->history[0] + first, weights, deltas, blends[index]);
					sample_right = voice_channels == 1 ? sample_left :
						xbox_dot(stream->history[1] + first, weights, deltas, blends[index]);
				}
				if (room_on)
				{
					float mono = voice_channels == 1 ? sample_left : 0.5f * (sample_left + sample_right);

					room_state = flush_denormal(mono + room_lowpass * (room_state - mono));
					send[frame] += room_state * room;
				}
				if (direct_on)
				{
					sample_left = flush_denormal(sample_left + direct_lowpass * (direct_state[0] - sample_left));
					sample_right = flush_denormal(sample_right + direct_lowpass * (direct_state[1] - sample_right));
				}
				direct_state[0] = sample_left;
				direct_state[1] = sample_right;
				if (!quiet)
				{
					output[frame * 2] += sample_left * left;
					output[frame * 2 + 1] += sample_right * right;
				}
				if (frame + 1 == ramp_frames)
				{
					left = target_left;
					right = target_right;
					room = target_room;
					direct_lowpass = target_direct_lowpass;
					room_lowpass = target_room_lowpass;
					ramp_left = ramp_right = ramp_room = ramp_direct_lowpass = ramp_room_lowpass = 0.0f;
				}
				else
				{
					left += ramp_left;
					right += ramp_right;
					room += ramp_room;
					direct_lowpass += ramp_direct_lowpass;
					room_lowpass += ramp_room_lowpass;
				}
			}
			if (mixed < planned)
				break;
		}
	}
	else
		for (frame = 0; frame < frames; frame++)
		{
			float sample_left = 0.0f, sample_right = 0.0f;
			long tap;

			/* the frames ahead the low pass reaches; after the last packet,
			silence, until what was taken has played out */
			while ((long)(voice_history_count - voice_center) <= width)
			{
				unsigned long slot = voice_history_count % RESAMPLER_HISTORY;
				float taken[2];

				if (take_frame(stream, taken))
				{
					voice_silence = 0;
				}
				else
				{
					taken[0] = taken[1] = 0.0f;
					voice_silence++;
				}
				stream->history[0][slot] = stream->history[0][slot + RESAMPLER_HISTORY] = taken[0];
				stream->history[1][slot] = stream->history[1][slot + RESAMPLER_HISTORY] = taken[1];
				voice_history_count++;
			}
			if (voice_silence > (unsigned long)(2 * width))
				break;

			if (!left && !right && !room && !ramp_left && !ramp_right && !ramp_room && !binaural)
			{
				/* a voice turned all the way down (out of earshot), and not
				sending to the reverb, only moves on */
			}
			else if (resampling_mode == RESAMPLING_LINEAR)
			{
				unsigned long a = voice_center % RESAMPLER_HISTORY;
				const float *left_frames = stream->history[0] + a, *right_frames = stream->history[1] + a;
				float fraction = (float)voice_phase;

				sample_left = left_frames[0] + (left_frames[1] - left_frames[0]) * fraction;
				sample_right = right_frames[0] + (right_frames[1] - right_frames[0]) * fraction;
			}
			else if (resampling_mode == RESAMPLING_XBOX)
			{
				/* the Xbox's own low pass (xbox_phases), never narrowed */
				double position = voice_phase * RESAMPLER_TABLE_STEPS;
				unsigned long row = (unsigned long)position;
				float blend = (float)(position - (double)row);
				unsigned long first = (voice_center + 1 - XBOX_RESAMPLER_ZERO_CROSSINGS) % RESAMPLER_HISTORY;

				sample_left = xbox_dot(stream->history[0] + first, xbox_phases[row], xbox_deltas[row], blend);
				sample_right = voice_channels == 1 ? sample_left :
					xbox_dot(stream->history[1] + first, xbox_phases[row], xbox_deltas[row], blend);
			}
			else if (scale == 1.0f)
			{
				double position = voice_phase * RESAMPLER_TABLE_STEPS;
				unsigned long row = (unsigned long)position;
				float blend = (float)(position - (double)row);
				unsigned long first = (voice_center + 1 - RESAMPLER_ZERO_CROSSINGS) % RESAMPLER_HISTORY;

				/* (a mono voice's two channels are the same: take_frame) */
				if (voice_channels == 1)
				{
					sample_left = sample_right = resampler_dot(stream->history[0] + first, resampler_phases[row],
						resampler_deltas[row], blend);
				}
				else
				{
					resampler_dot2(stream->history[0] + first, stream->history[1] + first, resampler_phases[row],
						resampler_deltas[row], blend, &sample_left, &sample_right);
				}
			}
			else
			{
				unsigned long first = (voice_center + 1 - (unsigned long)width) % RESAMPLER_HISTORY;
				const float *left_frames = stream->history[0] + first, *right_frames = stream->history[1] + first;

				for (tap = 1 - width; tap <= width; tap++)
				{
					float weight = scale * resampler_weight(fabsf((float)tap - (float)voice_phase) * scale * RESAMPLER_TABLE_STEPS);

					sample_left += left_frames[tap + width - 1] * weight;
					if (voice_channels == 2)
						sample_right += right_frames[tap + width - 1] * weight;
				}
				if (voice_channels == 1)
					sample_right = sample_left;
			}
#ifdef HALO_HALO2
			if (stereo_3d_gain)
				sample_left = sample_right = stereo_3d_gain * (sample_left + sample_right);
#endif
			/* the room send, with its own low pass */
			if (room || ramp_room)
			{
				float mono = voice_channels == 1 ? sample_left : 0.5f * (sample_left + sample_right);

				room_state = flush_denormal(mono + room_lowpass * (room_state - mono));
				send[frame] += room_state * room;
			}
			/* the direct path, muffled, or as it is; a mono voice's mix bins or pan
			split it across the speakers */
			if (direct_lowpass || ramp_direct_lowpass)
			{
				sample_left = flush_denormal(sample_left + direct_lowpass * (direct_state[0] - sample_left));
				sample_right = flush_denormal(sample_right + direct_lowpass * (direct_state[1] - sample_right));
			}
			direct_state[0] = sample_left;
			direct_state[1] = sample_right;
			if (binaural)
				hrtf_mono[frame] = voice_channels == 1 ? sample_left : 0.5f * (sample_left + sample_right);
			if (surround)
			{
				/* the first row's gains take the left (a mono voice's only)
				channel, the second the right */
				float *speakers = output + frame * output_channels;
				float first = sample_left;
				float second = voice_channels == 2 ? sample_right : 0.0f;

				for (speaker = 0; speaker < output_channels; speaker++)
				{
					speakers[speaker] += first * surround_gains[0][speaker] + second * surround_gains[1][speaker];
					surround_gains[0][speaker] += ramp_surround[0][speaker];
					surround_gains[1][speaker] += ramp_surround[1][speaker];
				}
			}
			else if (voice_channels == 1)
			{
				output[frame * 2] += sample_left * left;
				output[frame * 2 + 1] += sample_left * right;
			}
			else
			{
				output[frame * 2] += sample_left * left;
				output[frame * 2 + 1] += sample_right * right;
			}
			voice_phase += step;
			while (voice_phase >= 1.0)
			{
				voice_phase -= 1.0;
				voice_center++;
			}
			/* (at the ramp's end, exactly the new ones, held) */
			if (frame + 1 == ramp_frames)
			{
				left = target_left;
				right = target_right;
				room = target_room;
				direct_lowpass = target_direct_lowpass;
				room_lowpass = target_room_lowpass;
				step = target_step;
				ramp_left = ramp_right = ramp_room = ramp_direct_lowpass = ramp_room_lowpass = 0.0f;
				ramp_step = 0.0;
				if (surround)
				{
					memcpy(surround_gains, target_surround, sizeof(surround_gains));
					memset(ramp_surround, 0, sizeof(ramp_surround));
				}
			}
			else
			{
				left += ramp_left;
				right += ramp_right;
				room += ramp_room;
				direct_lowpass += ramp_direct_lowpass;
				room_lowpass += ramp_room_lowpass;
				step += ramp_step;
			}
		}
	stream->phase = voice_phase;
	stream->center = voice_center;
	stream->history_count = voice_history_count;
	stream->silence = voice_silence;
	stream->direct_lowpass[0] = direct_state[0];
	stream->direct_lowpass[1] = direct_state[1];
	stream->room_lowpass = room_state;
#ifdef HALO_CONSOLE_STEADY_MIX
	steady_mix_voice_frames += frame;
#endif
	/* (the frames mixed: all of them, or those before the voice ran dry) */
	if (stream->has_3d)
		mix_voices_now++;
	if (binaural && frame)
	{
		mix_hrtf_voices_now++;
		hrtf_mix(stream, hrtf_mono, output, frame, &hrtf_parameters);
	}
	else if (!binaural && stream->hrtf_valid)
		hrtf_reset(stream);
	/* where the ramp got to, and the frames of it left */
	stream->current_left = left;
	stream->current_right = right;
	stream->current_room = room;
	stream->current_step = step;
	stream->current_direct_lowpass = direct_lowpass;
	stream->current_room_lowpass = room_lowpass;
	if (surround)
		memcpy(stream->current_surround, surround_gains, sizeof(surround_gains));
	stream->ramp_frames = ramp_frames > frame ? ramp_frames - frame : 0;
}

/* (h2_sound.c, a Halo 2 level's sounds loaded) the frames a cut voice
fades out over there, 0 this mixer's own (CUT_FADE_FRAMES) */
unsigned long dsound_sdl_cut_fade_frames;

static unsigned long cut_fade_frames(void)
{
	unsigned long frames = dsound_sdl_cut_fade_frames ? dsound_sdl_cut_fade_frames : CUT_FADE_FRAMES;

	return frames < CUT_FADE_MAXIMUM_FRAMES ? frames : CUT_FADE_MAXIMUM_FRAMES;
}

/* the voice's next frames (cut_fade_frames of them), mixed now at its gains
and faded out from whole to nothing over them (a half cosine), kept to be
played under whatever the stream plays next (voice_cut_tail_mix): Flush
gives its packets back to the game at once, and the game refills them, so
nothing of theirs is kept but these frames. What was left of an earlier
cut's fade plays on under this one. Called with the lock held */
static void voice_cut_tail(struct sdl_stream *stream)
{
	static float output[CUT_FADE_MAXIMUM_FRAMES * MAXIMUM_OUTPUT_CHANNELS], send[CUT_FADE_MAXIMUM_FRAMES];
	unsigned long channels = output_channels, frames = cut_fade_frames(), frame, channel, count;

	if (stream->paused || !stream->packet_count || !stream->gains_valid || channels > MAXIMUM_OUTPUT_CHANNELS)
		return;
	memset(output, 0, frames * channels * sizeof(float));
	memset(send, 0, frames * sizeof(float));
	/* (the earlier fade's rest first: its memory may be made again below) */
	if (stream->cut_tail && stream->cut_tail_channels == channels)
	{
		const float *old_send = stream->cut_tail + stream->cut_tail_frames * channels;

		count = stream->cut_tail_left < frames ? stream->cut_tail_left : frames;
		for (frame = 0; frame < count; frame++)
		{
			for (channel = 0; channel < channels; channel++)
				output[frame * channels + channel] = stream->cut_tail[(stream->cut_tail_read + frame) * channels + channel];
			send[frame] = old_send[stream->cut_tail_read + frame];
		}
	}
	if (!stream->cut_tail || stream->cut_tail_channels != channels || stream->cut_tail_frames != frames)
	{
		float *tail = realloc(stream->cut_tail, frames * (channels + 1) * sizeof(float));

		if (!tail)
		{
			stream->cut_tail_left = 0;
			return;
		}
		stream->cut_tail = tail;
		stream->cut_tail_channels = channels;
		stream->cut_tail_frames = frames;
	}
	/* (a mix's length at a time, as the mixer plays the voice) */
	{
		float *voice = stream->cut_tail, *voice_send = stream->cut_tail + frames * channels;

		memset(voice, 0, frames * (channels + 1) * sizeof(float));
		for (frame = 0; frame < frames; frame += count)
		{
			count = frames - frame < CUT_FADE_FRAMES ? frames - frame : CUT_FADE_FRAMES;
			if (stream->packet_count)
				mix_voice(stream, voice + frame * channels, voice_send + frame, count);
		}
		for (frame = 0; frame < frames; frame++)
		{
			float gain = 0.5f + 0.5f * cosf(3.14159265f * ((float)frame + 0.5f) / (float)frames);

			for (channel = 0; channel < channels; channel++)
				voice[frame * channels + channel] = voice[frame * channels + channel] * gain + output[frame * channels + channel];
			voice_send[frame] = voice_send[frame] * gain + send[frame];
		}
	}
	stream->cut_tail_left = frames;
	stream->cut_tail_read = 0;
}

/* the cut voice's fade (voice_cut_tail), as much of it as the mix has room
for, into output and the reverb's send */
static void voice_cut_tail_mix(struct sdl_stream *stream, float *output, float *send, unsigned long frames)
{
	unsigned long channels = stream->cut_tail_channels, count, frame, channel;
	const float *tail, *tail_send;

	if (!stream->cut_tail_left)
		return;
	/* (the output changed its channels since: let go) */
	if (channels != output_channels)
	{
		stream->cut_tail_left = 0;
		return;
	}
	count = frames < stream->cut_tail_left ? frames : stream->cut_tail_left;
	tail = stream->cut_tail + stream->cut_tail_read * channels;
	tail_send = stream->cut_tail + stream->cut_tail_frames * channels + stream->cut_tail_read;
	for (frame = 0; frame < count; frame++)
	{
		for (channel = 0; channel < channels; channel++)
			output[frame * channels + channel] += tail[frame * channels + channel];
		send[frame] += tail_send[frame];
	}
	stream->cut_tail_read += count;
	stream->cut_tail_left -= count;
}

/* ---------- reverb

The Xbox's own reverb (dsound_xbox_reverb.inl): the I3DL2 reverb of the
effects image the game downloads to the Xbox's DSP, redone in floating
point, with DirectSound's conversion of the listener properties into its
parameters; OpenH1's reconstruction, measured against the Xbox, brought
over by chester in GulchCE. It takes the place of the generic I3DL2 reverb
this mixer had (an 8-line feedback delay network). The mixer feeds it as
before: each 3D voice's room send, at the listener's and its own room
levels with occlusion, low passed at the HF reference (voice_gains), on a
mono bus (reverb.send); it plays from the front and back pairs on
surround output, and on stereo each side's back channel at -3 dB with its
front, as the Xbox's stereo downmix did. The reverb off (audio.spatial "off" or
"hrtf": config_audio_reverb) fades it out and stops it. */

#include "dsound_xbox_reverb.inl"

/* ---------- subsonic filter

The output loses what is below hearing before the limiter: a fourth-order
Butterworth high pass at 20 Hz, two second-order sections (-3 dB at 20 Hz,
-0.17 at 30, -0.02 at 40; -10 dB at 15 Hz, -24 at 10). The maps' sounds
carry some, as the OpenH1 team found: the title music's second section is
mostly 0-20 Hz under its notes, louder than all it has above 30 Hz, and
a30's opening a steady offset. Nobody hears it, but it pumps speakers, makes
the limiter turn the mix down for nothing and sets off headphones' loudness
warnings. Fourth order, not second: that music's energy is at 10-20 Hz, by
the corner. The state is double: with poles this near 1, a float's rounding
is itself a low rumble. Coefficients for OUTPUT_RATE (48 kHz), the bilinear
transform's, Q 0.5412 and 1.3066. */

static const double subsonic_sections[2][5] =
{
	/* b0, b1, b2, a1, a2 */
	{ 0.9975854184988755, -1.995170836997751, 0.9975854184988755, -1.9951674183225134, 0.9951742556729882 },
	{ 0.9989974292265931, -1.9979948584531861, 0.9989974292265931, -1.9979914349390586, 0.9979982819673134 },
};

typedef char subsonic_rate[OUTPUT_RATE == 48000 ? 1 : -1];

/* each channel's sections' two states (transposed direct form II) */
static double subsonic_state[MAXIMUM_OUTPUT_CHANNELS][2][2];

static void subsonic(float *output, unsigned long frames)
{
	unsigned long frame, channel, section;

	if (output_channels == 2)
	{
		/* (stereo: both channels' two sections a frame at a time, the same
		arithmetic as below, four filters' work side by side instead of each
		waiting on its last result) */
		const double *k = subsonic_sections[0], *q = subsonic_sections[1];
		double l1 = subsonic_state[0][0][0], l2 = subsonic_state[0][0][1];
		double r1 = subsonic_state[1][0][0], r2 = subsonic_state[1][0][1];
		double m1 = subsonic_state[0][1][0], m2 = subsonic_state[0][1][1];
		double n1 = subsonic_state[1][1][0], n2 = subsonic_state[1][1][1];

		for (frame = 0; frame < frames; frame++)
		{
			double left = output[frame * 2], right = output[frame * 2 + 1];
			double left_out = k[0] * left + l1, right_out = k[0] * right + r1;
			double left_second, right_second;

			l1 = k[1] * left - k[3] * left_out + l2;
			r1 = k[1] * right - k[3] * right_out + r2;
			l2 = k[2] * left - k[4] * left_out;
			r2 = k[2] * right - k[4] * right_out;
			/* (the second section takes the first's output as the float it
			was stored as) */
			left = (float)left_out;
			right = (float)right_out;
			left_second = q[0] * left + m1;
			right_second = q[0] * right + n1;
			m1 = q[1] * left - q[3] * left_second + m2;
			n1 = q[1] * right - q[3] * right_second + n2;
			m2 = q[2] * left - q[4] * left_second;
			n2 = q[2] * right - q[4] * right_second;
			output[frame * 2] = (float)left_second;
			output[frame * 2 + 1] = (float)right_second;
		}
		subsonic_state[0][0][0] = fabs(l1) < 1e-30 ? 0.0 : l1;
		subsonic_state[0][0][1] = fabs(l2) < 1e-30 ? 0.0 : l2;
		subsonic_state[1][0][0] = fabs(r1) < 1e-30 ? 0.0 : r1;
		subsonic_state[1][0][1] = fabs(r2) < 1e-30 ? 0.0 : r2;
		subsonic_state[0][1][0] = fabs(m1) < 1e-30 ? 0.0 : m1;
		subsonic_state[0][1][1] = fabs(m2) < 1e-30 ? 0.0 : m2;
		subsonic_state[1][1][0] = fabs(n1) < 1e-30 ? 0.0 : n1;
		subsonic_state[1][1][1] = fabs(n2) < 1e-30 ? 0.0 : n2;
		return;
	}
	for (channel = 0; channel < output_channels; channel++)
	{
		for (section = 0; section < 2; section++)
		{
			const double *k = subsonic_sections[section];
			double s1 = subsonic_state[channel][section][0], s2 = subsonic_state[channel][section][1];

			for (frame = 0; frame < frames; frame++)
			{
				double in = output[frame * output_channels + channel];
				double out = k[0] * in + s1;

				s1 = k[1] * in - k[3] * out + s2;
				s2 = k[2] * in - k[4] * out;
				output[frame * output_channels + channel] = (float)out;
			}
			/* (denormals flushed: silence decays the state toward them) */
			subsonic_state[channel][section][0] = fabs(s1) < 1e-30 ? 0.0 : s1;
			subsonic_state[channel][section][1] = fabs(s2) < 1e-30 ? 0.0 : s2;
		}
	}
}

/* ---------- limiter

The game sets its mix bins' headroom to 0 (sound_dsound_xbox.c), so the voices
sum at their full level, as on the Xbox, and a pile of loud ones goes over
full scale (at the Xbox's output level, OUTPUT_LEVEL_XBOX, a sum over twice
full scale does). Clipping each sample, or bending it near full scale,
distorts the sound: dialogue over gunfire crackled. Instead the whole mix is turned down
for as long as it would go over, both channels alike. The output is delayed
LIMITER_LOOKAHEAD - 1 frames (1.3 ms), so that the gain comes down smoothly
before each peak: the smallest gain the frames ahead need, averaged over the
last LIMITER_LOOKAHEAD frames, is never more than a peak needs when it plays.
The gain comes back up over LIMITER_RELEASE_SECONDS. */

#define LIMITER_LOOKAHEAD 64
#define LIMITER_RELEASE_SECONDS 0.1f

static struct
{
	/* the frames the output is delayed by, and the gain each needs */
	float delay[LIMITER_LOOKAHEAD][MAXIMUM_OUTPUT_CHANNELS];
	float needed[LIMITER_LOOKAHEAD];
	/* how many of them are under 1: none while nothing is too loud, when the
	smallest is 1 without looking */
	unsigned long limiting;
	/* the gain held down to what the frames ahead need, coming back up */
	float held;
	/* its last LIMITER_LOOKAHEAD values, and their sum */
	float history[LIMITER_LOOKAHEAD];
	double history_sum;
	unsigned long position;
	BOOL initialized;
} limiter;

static void limit(float *output, unsigned long frames)
{
	float release = 1.0f - expf(-1.0f / (LIMITER_RELEASE_SECONDS * OUTPUT_RATE));
	unsigned long frame, index, channel;

	if (!limiter.initialized)
	{
		for (index = 0; index < LIMITER_LOOKAHEAD; index++)
		{
			limiter.needed[index] = 1.0f;
			limiter.history[index] = 1.0f;
		}
		limiter.held = 1.0f;
		limiter.history_sum = LIMITER_LOOKAHEAD;
		limiter.initialized = TRUE;
	}
	uint32_t ceiling = float_magnitude(&limiter_ceiling);

	for (frame = 0; frame < frames; frame++)
	{
		float *sample = output + frame * output_channels;
		unsigned long position = limiter.position;
		unsigned long oldest = (position + 1) % LIMITER_LOOKAHEAD;
		uint32_t peak = 0;
		float lowest, gain;

		/* the new frame takes the slot of the oldest, which has played. (The
		tests are of the floats' magnitudes as integers: float_magnitude) */
		for (channel = 0; channel < output_channels; channel++)
		{
			uint32_t magnitude = float_magnitude(&sample[channel]);

			if (magnitude > peak)
				peak = magnitude;
			limiter.delay[position][channel] = sample[channel];
		}
		limiter.limiting -= float_magnitude(&limiter.needed[position]) < FLOAT_ONE;
		if (peak > ceiling)
		{
			float loudest;

			memcpy(&loudest, &peak, sizeof(loudest));
			limiter.needed[position] = limiter_ceiling / loudest;
		}
		else
			limiter.needed[position] = 1.0f;
		limiter.limiting += float_magnitude(&limiter.needed[position]) < FLOAT_ONE;
		if (!limiter.limiting)
		{
			/* (1, which the held gain is never under) */
			lowest = 1.0f;
			limiter.held += (lowest - limiter.held) * release;
		}
		else
		{
			/* the smallest gain needed (none is negative) */
			uint32_t smallest = float_magnitude(&limiter.needed[0]);

			for (index = 1; index < LIMITER_LOOKAHEAD; index++)
			{
				uint32_t needed = float_magnitude(&limiter.needed[index]);

				if (needed < smallest)
					smallest = needed;
			}
			memcpy(&lowest, &smallest, sizeof(lowest));
			if (lowest < limiter.held)
				limiter.held = lowest;
			else
				limiter.held += (lowest - limiter.held) * release;
		}
		limiter.history_sum += limiter.held - limiter.history[position];
		limiter.history[position] = limiter.held;
		gain = (float)(limiter.history_sum / LIMITER_LOOKAHEAD);
		/* the frame LIMITER_LOOKAHEAD - 1 frames old plays */
		for (channel = 0; channel < output_channels; channel++)
			sample[channel] = limiter.delay[oldest][channel] * gain;
		limiter.position = oldest;
	}
}

/* ---------- recording

What the mixer plays, for the audio probe (port/linux/game/audio_probe.c,
audio_probe.h): <prefix>-final.wav is the output as it goes to the device,
<prefix>-dry.wav the voices' mix before the reverb, <prefix>-reverb.wav the
reverb's output (the reflections and the late reverberation, at the reverb's
level), each 32-bit float at OUTPUT_RATE, as many channels as the output's (stereo or
5.1). The final mix comes through
the limiter, LIMITER_LOOKAHEAD - 1 frames behind the other two. The mixer
puts what it mixes in a ring; the game's thread writes it out
(audio_capture_update), so the audio thread never waits on a file. */

#define CAPTURE_BUSES 3
#define CAPTURE_RING_FRAMES (OUTPUT_RATE * 4)

static const char *const capture_bus_names[CAPTURE_BUSES] = { "final", "dry", "reverb" };

static pthread_mutex_t capture_lock = PTHREAD_MUTEX_INITIALIZER;
static struct
{
	volatile BOOL on;
	/* CAPTURE_BUSES rings of CAPTURE_RING_FRAMES frames */
	float *ring;
	/* frames put in the rings and taken out, from the start */
	unsigned long put, taken;
	/* frames mixed since the start (put, and any the full rings lost) */
	unsigned long frames;
	unsigned long lost;
	/* the output's channels when the recording started */
	unsigned long channels;
	FILE *files[CAPTURE_BUSES];
	unsigned long file_frames;
	/* the mixer's (mix) */
	float dry[MIX_CHUNK_FRAMES * MAXIMUM_OUTPUT_CHANNELS];
	float reverb[MIX_CHUNK_FRAMES * MAXIMUM_OUTPUT_CHANNELS];
} capture;

static void capture_push(const float *output, unsigned long frames)
{
	const float *buses[CAPTURE_BUSES];
	unsigned long bus, frame, channel;

	buses[0] = output;
	buses[1] = capture.dry;
	buses[2] = capture.reverb;
	pthread_mutex_lock(&capture_lock);
	/* (stopped since this mix began) */
	if (!capture.on)
	{
		pthread_mutex_unlock(&capture_lock);
		return;
	}
	if (capture.put - capture.taken + frames > CAPTURE_RING_FRAMES)
	{
		capture.lost += frames;
	}
	else
	{
		for (frame = 0; frame < frames; frame++)
		{
			unsigned long slot = (capture.put + frame) % CAPTURE_RING_FRAMES;

			for (bus = 0; bus < CAPTURE_BUSES; bus++)
			{
				float *ring = capture.ring + (bus * CAPTURE_RING_FRAMES + slot) * capture.channels;

				for (channel = 0; channel < capture.channels; channel++)
					ring[channel] = buses[bus][frame * capture.channels + channel];
			}
		}
		capture.put += frames;
	}
	capture.frames += frames;
	pthread_mutex_unlock(&capture_lock);
}

static void capture_write_u32(FILE *file, unsigned long value)
{
	unsigned char bytes[4];

	bytes[0] = (unsigned char)value;
	bytes[1] = (unsigned char)(value >> 8);
	bytes[2] = (unsigned char)(value >> 16);
	bytes[3] = (unsigned char)(value >> 24);
	fwrite(bytes, 1, 4, file);
}

static void capture_write_u16(FILE *file, unsigned int value)
{
	unsigned char bytes[2];

	bytes[0] = (unsigned char)value;
	bytes[1] = (unsigned char)(value >> 8);
	fwrite(bytes, 1, 2, file);
}

/* a WAVE header of 32-bit float frames */
static void capture_write_header(FILE *file, unsigned long frames)
{
	unsigned long data_bytes = frames * capture.channels * sizeof(float);

	fwrite("RIFF", 1, 4, file);
	capture_write_u32(file, 4 + 8 + 18 + 8 + data_bytes);
	fwrite("WAVEfmt ", 1, 8, file);
	capture_write_u32(file, 18);
	capture_write_u16(file, 3); /* WAVE_FORMAT_IEEE_FLOAT */
	capture_write_u16(file, capture.channels);
	capture_write_u32(file, OUTPUT_RATE);
	capture_write_u32(file, OUTPUT_RATE * capture.channels * sizeof(float));
	capture_write_u16(file, capture.channels * sizeof(float));
	capture_write_u16(file, 32);
	capture_write_u16(file, 0);
	fwrite("data", 1, 4, file);
	capture_write_u32(file, data_bytes);
}

int audio_capture_start(char const *path_prefix)
{
	unsigned long bus;

	if (capture.on)
		return 0;
	capture.channels = output_channels;
	capture.ring = calloc((size_t)CAPTURE_BUSES * CAPTURE_RING_FRAMES * capture.channels, sizeof(float));
	if (!capture.ring)
		return 0;
	for (bus = 0; bus < CAPTURE_BUSES; bus++)
	{
		char name[512], path[1024];

		/* (the probe's path is the game's, an Xbox path) */
		snprintf(name, sizeof(name), "%s-%s.wav", path_prefix, capture_bus_names[bus]);
		platform_translate_path(name, path, sizeof(path));
		capture.files[bus] = fopen(path, "wb");
		if (!capture.files[bus])
		{
			platform_log("audio probe: cannot write %s", path);
			while (bus-- > 0)
				fclose(capture.files[bus]);
			free(capture.ring);
			capture.ring = NULL;
			return 0;
		}
		capture_write_header(capture.files[bus], 0);
	}
	pthread_mutex_lock(&capture_lock);
	capture.put = capture.taken = capture.frames = capture.lost = 0;
	capture.file_frames = 0;
	capture.on = TRUE;
	pthread_mutex_unlock(&capture_lock);
	platform_log("audio probe: recording the mixer (audio.volume %.2f, output level %.2f, reverb %s, %s resampling, "
		"the final mix %d frames behind the buses)", master_volume, output_level, reverb_enabled ? "on" : "off",
		resampling_mode == RESAMPLING_LINEAR ? "linear" : resampling_mode == RESAMPLING_SINC ? "sinc" : "xbox",
		LIMITER_LOOKAHEAD - 1);
	return 1;
}

unsigned long audio_capture_frames(void)
{
	unsigned long frames;

	pthread_mutex_lock(&capture_lock);
	frames = capture.frames;
	pthread_mutex_unlock(&capture_lock);
	return frames;
}

unsigned long audio_capture_rate(void)
{
	return OUTPUT_RATE;
}

char const *audio_capture_platform(void)
{
	return "pc";
}

void audio_capture_update(void)
{
	unsigned long put, bus;

	if (!capture.ring)
		return;
	pthread_mutex_lock(&capture_lock);
	put = capture.put;
	pthread_mutex_unlock(&capture_lock);
	/* (the frames between taken and put are the mixer's no longer) */
	while (capture.taken != put)
	{
		unsigned long slot = capture.taken % CAPTURE_RING_FRAMES;
		unsigned long count = put - capture.taken;

		if (count > CAPTURE_RING_FRAMES - slot)
			count = CAPTURE_RING_FRAMES - slot;
		for (bus = 0; bus < CAPTURE_BUSES; bus++)
			fwrite(capture.ring + (bus * CAPTURE_RING_FRAMES + slot) * capture.channels, sizeof(float) * capture.channels,
				count, capture.files[bus]);
		capture.file_frames += count;
		pthread_mutex_lock(&capture_lock);
		capture.taken += count;
		pthread_mutex_unlock(&capture_lock);
	}
}

void audio_capture_stop(void)
{
	unsigned long bus;

	if (!capture.on)
		return;
	pthread_mutex_lock(&capture_lock);
	capture.on = FALSE;
	pthread_mutex_unlock(&capture_lock);
	audio_capture_update();
	for (bus = 0; bus < CAPTURE_BUSES; bus++)
	{
		fseek(capture.files[bus], 0, SEEK_SET);
		capture_write_header(capture.files[bus], capture.file_frames);
		fclose(capture.files[bus]);
		capture.files[bus] = NULL;
	}
	if (capture.lost)
		platform_log("audio probe: the recording lost %lu frames (the game's thread was held up); what follows is "
			"that much early", capture.lost);
	platform_log("audio probe: recorded %lu frames", capture.file_frames);
	free(capture.ring);
	capture.ring = NULL;
}

/* hrtf_level moved towards the HRTF's setting (hrtf_update) */
static void hrtf_fade(unsigned long frames)
{
	float target = hrtf_wanted && output_channels == 2 ? 1.0f : 0.0f;
	float step = (float)frames / (HRTF_FADE_SECONDS * OUTPUT_RATE);

	hrtf_level = clamp_real(target, hrtf_level - step, hrtf_level + step);
}

/* the voices' sum (frames of output_channels) at the output's level
(OUTPUT_LEVEL_XBOX), and the reverb's send (frames of mono) with it, the
reverb playing at it too. A change of audio.loudness moves to the new level
over PARAMETER_RAMP_FRAMES, as a voice's volume does, so that it does not
click */
static void output_scale(float *output, float *send, unsigned long frames, float level)
{
	/* (the level the last frame played at; below 0 before the first mix) */
	static float applied = -1.0f;
	const float step = (OUTPUT_LEVEL_LOUDER - OUTPUT_LEVEL_XBOX) / (float)PARAMETER_RAMP_FRAMES;
	unsigned long index, channel;

	if (applied < 0.0f)
		applied = level;
	if (applied == level)
	{
		if (level == 1.0f)
			return;
		for (index = 0; index < frames * output_channels; index++)
			output[index] *= level;
		for (index = 0; index < frames; index++)
			send[index] *= level;
		return;
	}
	for (index = 0; index < frames; index++)
	{
		applied = clamp_real(level, applied - step, applied + step);
		for (channel = 0; channel < output_channels; channel++)
			output[index * output_channels + channel] *= applied;
		send[index] *= applied;
	}
}

/* ---------- what the mixer costs: its time against the time it mixed, and
its 3D voices, those through the HRTF, told in debug.txt once a minute by
the game's thread (mix_cost_say), so that a report from a slow phone or
console says whether the sound is what holds it up. Written by the mixer's
thread alone, read and emptied by the game's */
static struct
{
	/* (microseconds and frames: a minute's fits a 32-bit word, which the
	32-bit consoles' atomics take) */
	unsigned long microseconds, frames;
	/* the slowest mix's time over its own frames' (per mille), and the most
	voices and HRTF voices in one */
	unsigned long peak, voices, hrtf_voices;
} mix_cost;

static unsigned long mix_clock(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (unsigned long)now.tv_sec * 1000000ul + (unsigned long)(now.tv_nsec / 1000);
}

/* a mix's cost added to the minute's */
static void mix_cost_add(unsigned long started, unsigned long frames)
{
	unsigned long took = mix_clock() - started;
	/* (per mille of the mix's own time) */
	unsigned long share = frames ? (unsigned long)((double)took * OUTPUT_RATE / 1000.0 / frames) : 0;

	__atomic_fetch_add(&mix_cost.microseconds, took, __ATOMIC_RELAXED);
	__atomic_fetch_add(&mix_cost.frames, frames, __ATOMIC_RELAXED);
	if (share > __atomic_load_n(&mix_cost.peak, __ATOMIC_RELAXED))
		__atomic_store_n(&mix_cost.peak, share, __ATOMIC_RELAXED);
	if (mix_voices_now > __atomic_load_n(&mix_cost.voices, __ATOMIC_RELAXED))
		__atomic_store_n(&mix_cost.voices, mix_voices_now, __ATOMIC_RELAXED);
	if (mix_hrtf_voices_now > __atomic_load_n(&mix_cost.hrtf_voices, __ATOMIC_RELAXED))
		__atomic_store_n(&mix_cost.hrtf_voices, mix_hrtf_voices_now, __ATOMIC_RELAXED);
}

/* the last minute's cost in debug.txt, if anything was mixed (the game's
thread) */
static void mix_cost_say(void)
{
	static unsigned long said_at;
	unsigned long now = (unsigned long)SDL_GetTicks();
	unsigned long microseconds, frames, peak, voices, hrtf_voices;

	if (!said_at)
		said_at = now;
	if (now - said_at < 60000)
		return;
	said_at = now;
	microseconds = __atomic_exchange_n(&mix_cost.microseconds, 0, __ATOMIC_RELAXED);
	frames = __atomic_exchange_n(&mix_cost.frames, 0, __ATOMIC_RELAXED);
	peak = __atomic_exchange_n(&mix_cost.peak, 0, __ATOMIC_RELAXED);
	voices = __atomic_exchange_n(&mix_cost.voices, 0, __ATOMIC_RELAXED);
	hrtf_voices = __atomic_exchange_n(&mix_cost.hrtf_voices, 0, __ATOMIC_RELAXED);
	if (!frames)
		return;
#ifdef HALO_GAME_BROWSER
	/* (not on a dedicated server or the probe, where nobody hears it: its
	log had this line every minute) */
	{
		int browser_headless(void);

		if (browser_headless())
			return;
	}
#endif
	platform_log("audio: the mixer took %.1f%% of a core over the last minute (its slowest mix %.1f%% of the "
		"time it played), up to %lu 3D voices at once, %lu of them through the HRTF",
		(double)microseconds * OUTPUT_RATE / 1.0e4 / (double)frames, (double)peak / 10.0, voices, hrtf_voices);
}

#ifdef HALO_CONSOLE_STEADY_MIX
/* (HALO_AUDIO_STEADY_MIX_CHECK) the voice mixed as before and by the steady
blocks, each from the state it is in, into buffers of their own: the frames
and the state it is left in must be the same to the bit. The steady blocks'
frames then go to the output (added after the voice's own sum, not frame by
frame into the output's: the check's output is not the play's to the bit) */
static void mix_voice_check(struct sdl_stream *stream, float *output, float *send, unsigned long frames)
{
	static struct sdl_stream before, after;
	static float plain[MIX_CHUNK_FRAMES * 2], plain_send[MIX_CHUNK_FRAMES];
	static float steady[MIX_CHUNK_FRAMES * 2], steady_send[MIX_CHUNK_FRAMES];
	static unsigned long mixes, different, logged, frames_since;
	unsigned long index, voices = mix_voices_now, was_steady = steady_mix_frames, was_all = steady_mix_voice_frames;

	if (frames > MIX_CHUNK_FRAMES || output_channels != 2)
	{
		mix_voice(stream, output, send, frames);
		return;
	}
	memset(plain, 0, frames * 2 * sizeof(float));
	memset(plain_send, 0, frames * sizeof(float));
	memset(steady, 0, frames * 2 * sizeof(float));
	memset(steady_send, 0, frames * sizeof(float));
	before = *stream;
	steady_mix = FALSE;
	mix_voice(stream, plain, plain_send, frames);
	after = *stream;
	*stream = before;
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
	/* (a packet's samples made by the first mix are decoded into again) */
	for (index = 0; index < MAXIMUM_STREAM_PACKETS; index++)
		stream->packets[index].samples = after.packets[index].samples;
#endif
	mix_voices_now = voices;
	steady_mix_frames = was_steady;
	steady_mix_voice_frames = was_all;
	steady_mix = TRUE;
	mix_voice(stream, steady, steady_send, frames);
	mixes++;
	if (memcmp(plain, steady, frames * 2 * sizeof(float)) || memcmp(plain_send, steady_send, frames * sizeof(float)) ||
		memcmp(&after, stream, sizeof(after)))
	{
		different++;
		if (logged++ < 8)
		{
			platform_log("audio: steady mix check: a voice's mix differs (frames %d, send %d, state %d; %lu Hz, %lu channels, 3D %d)",
				memcmp(plain, steady, frames * 2 * sizeof(float)) != 0, memcmp(plain_send, steady_send, frames * sizeof(float)) != 0,
				memcmp(&after, stream, sizeof(after)) != 0, (unsigned long)stream->sample_rate, stream->channels, (int)stream->has_3d);
		}
	}
	for (index = 0; index < frames * 2; index++)
		output[index] += steady[index];
	for (index = 0; index < frames; index++)
		send[index] += steady_send[index];
	frames_since += frames;
	if (frames_since >= OUTPUT_RATE * 10ul * 8ul)
	{
		/* (about ten seconds of eight voices) */
		frames_since = 0;
		platform_log("audio: steady mix check: %lu voice mixes, %lu differ; %lu of %lu voice frames in steady blocks",
			mixes, different, steady_mix_frames, steady_mix_voice_frames);
	}
}
#define mix_voice_play(stream, output, send, frames) \
	(steady_mix_check ? mix_voice_check(stream, output, send, frames) : mix_voice(stream, output, send, frames))
#else
#define mix_voice_play mix_voice
#endif

/* a stream's part of a mix: what it plays, and the fade of what Flush cut
off. A stream being flushed plays nothing: Flush gives its packets back one
at a time and lets the lock go around the game's callback for each, and a
mix that came in between played the start of the next packet at full gain
over the fade (a click, whenever a sound with more than one packet queued
was cut: music, the long sounds) */
static void mix_stream(struct sdl_stream *stream, float *output, float *send, unsigned long frames)
{
	if (!stream->flushing)
		mix_voice_play(stream, output, send, frames);
	voice_cut_tail_mix(stream, output, send, frames);
}

/* one mix at a time: the device's callback and the silent clock's thread
(silent_clock_thread) hand over as a device closes or opens */
static pthread_mutex_t mix_running = PTHREAD_MUTEX_INITIALIZER;

static void mix(float *output, unsigned long frames)
{
	unsigned long started;
	struct sdl_stream *stream;
	DSI3DL2LISTENER properties;
	BOOL enabled = reverb_enabled, changed = FALSE;
	BOOL capturing = capture.on && frames <= MIX_CHUNK_FRAMES;
	unsigned long serial = 0, index;
	float level;

	pthread_mutex_lock(&mix_running);
	started = mix_clock();
	memset(output, 0, frames * output_channels * sizeof(float));
	memset(reverb.send, 0, frames * sizeof(float));
	mix_voices_now = mix_hrtf_voices_now = 0;
	hrtf_fade(frames);
	pthread_mutex_lock(&mixer_lock);
	/* (a voice at a time, the game let in between them: mixer_lock_wanted) */
	for (stream = streams; stream; stream = mix_cursor)
	{
		mix_stream(stream, output, reverb.send, frames);
		mix_cursor = stream->next;
		if (mix_cursor && __atomic_load_n(&mixer_lock_wanted, __ATOMIC_RELAXED))
		{
			pthread_mutex_unlock(&mixer_lock);
			sched_yield();
			pthread_mutex_lock(&mixer_lock);
		}
	}
	mix_cursor = NULL;
	for (stream = buffers; stream; stream = stream->next)
		mix_voice_play(stream, output, reverb.send, frames);
	level = output_level;
	/* a new environment, once the fade to the last is over */
	if (reverb.serial != environment_serial && !reverb.fade)
	{
		properties = environment;
		serial = environment_serial;
		changed = TRUE;
	}
	pthread_mutex_unlock(&mixer_lock);
	if (changed)
		reverb_update(&properties, serial);
	output_scale(output, reverb.send, frames, level);
	if (capturing)
		memcpy(capture.dry, output, frames * capture.channels * sizeof(float));
	/* the reverb runs while something reverberates, and stops once it is
	turned off and faded out, or quiet */
	if (!reverb.silent || (enabled && reverb_sent(reverb.send, frames)))
	{
		reverb_process(reverb.send, output, frames, enabled ? 1.0f : 0.0f);
		if ((!enabled && reverb.level <= 0.0f) || reverb.quiet > REVERB_QUIET_FRAMES)
			reverb_clear();
	}
	if (capturing)
	{
		for (index = 0; index < frames * capture.channels; index++)
			capture.reverb[index] = output[index] - capture.dry[index];
	}
	subsonic(output, frames);
	limit(output, frames);
	if (capturing)
		capture_push(output, frames);
#ifdef HALO_CAPTURE
	/* (the clips' sound, when they are on: capture_clips.c) */
	capture_clip_audio(output, frames, output_channels);
#endif
	mix_cost_add(started, frames);
	pthread_mutex_unlock(&mix_running);
}

/* ---------- output */

static SDL_AudioStream *audio_stream;
static BOOL audio_started = FALSE;
static BOOL audio_silent_clock = FALSE;
static SDL_AudioSpec audio_spec;
/* audio.device as the stream was opened for it ("" for the system's) */
static char audio_device_name[256];
/* the output it plays on (SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK for the system's) */
static SDL_AudioDeviceID audio_device = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;

static void SDLCALL audio_callback(void *userdata, SDL_AudioStream *stream, int additional_amount, int total_amount)
{
	float buffer[MIX_CHUNK_FRAMES * MAXIMUM_OUTPUT_CHANNELS];

	(void)userdata;
	(void)total_amount;
	while (additional_amount > 0)
	{
		unsigned long frames = (unsigned long)additional_amount / (output_channels * sizeof(float));

		if (frames > MIX_CHUNK_FRAMES)
			frames = MIX_CHUNK_FRAMES;
		if (!frames)
			frames = 1;
		mix(buffer, frames);
		SDL_PutAudioStreamData(stream, buffer, (int)(frames * output_channels * sizeof(float)));
		additional_amount -= (int)(frames * output_channels * sizeof(float));
	}
}

/* without a device, drain voices in real time */
static void *silent_clock_thread(void *parameter)
{
	float buffer[480 * MAXIMUM_OUTPUT_CHANNELS];
	struct timespec next;

	(void)parameter;
	clock_gettime(CLOCK_MONOTONIC, &next);
	/* (until the game's end asks the platform layer's threads to stop,
	thread_stop.h) */
	while (!thread_stop_requested())
	{
		/* (stopped while a stream opened later, on another audio.device,
		plays) */
		if (!audio_stream)
		{
			/* (10 ms, in chunks of MIX_CHUNK_FRAMES at most) */
			mix(buffer, 240);
			mix(buffer, 240);
		}
		next.tv_nsec += 10000000L;
		if (next.tv_nsec >= 1000000000L)
		{
			next.tv_nsec -= 1000000000L;
			next.tv_sec++;
		}
		platform_sleep_until(&next);
	}
	return NULL;
}

/* the playback device named so (SDL's name for it), else the system's
default output, which SDL moves to wherever the system's default goes.
audio.device chooses the game's; a voice output of its own, later, would
open its stream on audio.voice_device's the same way. */
static SDL_AudioDeviceID audio_device_listed(char const *name);

static SDL_AudioDeviceID audio_device_named(char const *name)
{
	SDL_AudioDeviceID found = audio_device_listed(name);

	if (found == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK && name && name[0] && strcmp(name, "default"))
		platform_log("audio: there is no output named \"%s\"; the system's default plays", name);
	return found;
}

/* audio_device_named's lookup, saying nothing: the output of that name
plugged in now, else the system's default */
static SDL_AudioDeviceID audio_device_listed(char const *name)
{
	SDL_AudioDeviceID found = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
	SDL_AudioDeviceID *devices;
	int count = 0, index;

	if (!name || !name[0] || !strcmp(name, "default"))
		return found;
	devices = SDL_GetAudioPlaybackDevices(&count);
	for (index = 0; devices && index < count; index++)
	{
		char const *device_name = SDL_GetAudioDeviceName(devices[index]);

		if (device_name && !strcmp(device_name, name))
		{
			found = devices[index];
			break;
		}
	}
	SDL_free(devices);
	return found;
}

/* the playback devices' names (for Audio Setup's Output Device: the
menus' copies of them), at most maximum; 0 without SDL's audio */
int platform_audio_device_names(char const **names, int maximum)
{
	static char stored[32][256];
	SDL_AudioDeviceID *devices;
	int count = 0, index, written = 0;

	if (!config_boolean("audio.enabled") || !platform_sdl_initialize())
		return 0;
	devices = SDL_GetAudioPlaybackDevices(&count);
	for (index = 0; devices && index < count && written < maximum && written < 32; index++)
	{
		char const *name = SDL_GetAudioDeviceName(devices[index]);

		if (!name || !name[0])
			continue;
		snprintf(stored[written], sizeof(stored[written]), "%s", name);
		names[written] = stored[written];
		written++;
	}
	SDL_free(devices);
	return written;
}

/* the microphones' names (for Audio Setup's Microphone: voice.c opens the
one audio.voice_input_device names), at most maximum; 0 without SDL's audio,
and on a dedicated server, which has no microphone (HALO_PORT_VOICE_AUDIO,
halo_port_features.h) and whose Windows SDL lists no recording devices */
int platform_audio_input_device_names(char const **names, int maximum)
{
#ifdef HALO_SERVER
	(void)names;
	(void)maximum;
	return 0;
#else
	static char stored[32][256];
	SDL_AudioDeviceID *devices;
	int count = 0, index, written = 0;

	if (!config_boolean("audio.enabled") || !platform_sdl_initialize())
		return 0;
	devices = SDL_GetAudioRecordingDevices(&count);
	for (index = 0; devices && index < count && written < maximum && written < 32; index++)
	{
		char const *name = SDL_GetAudioDeviceName(devices[index]);

		if (!name || !name[0])
			continue;
		snprintf(stored[written], sizeof(stored[written]), "%s", name);
		names[written] = stored[written];
		written++;
	}
	SDL_free(devices);
	return written;
#endif
}

static void audio_silent_clock_start(void)
{
	if (audio_silent_clock)
		return;
	audio_silent_clock = TRUE;
	thread_stop_create("silent audio clock", silent_clock_thread, NULL);
}

/* the stream opened on audio.device's output (else the default's); FALSE
when none opens */
static BOOL audio_stream_open(void)
{
	char const *name = config_string("audio.device");

	snprintf(audio_device_name, sizeof(audio_device_name), "%s", name);
	audio_device = audio_device_named(name);
	audio_stream = SDL_OpenAudioDeviceStream(audio_device, &audio_spec, audio_callback, NULL);
	if (!audio_stream && audio_device != SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK)
	{
		platform_log("audio: cannot open \"%s\" (%s); the system's default plays", name, SDL_GetError());
		audio_device = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
		audio_stream = SDL_OpenAudioDeviceStream(audio_device, &audio_spec, audio_callback, NULL);
	}
	if (!audio_stream)
		return FALSE;
	SDL_ResumeAudioStreamDevice(audio_stream);
	return TRUE;
}

/* audio.device changed (Audio Setup's OK): the stream closed (which waits
out the mixer's callback) and opened on the new one, on the game's thread */
static void audio_device_update(void)
{
	char const *name = config_string("audio.device");

	if (!audio_stream || !strcmp(name, audio_device_name))
		return;
	if (audio_device_named(name) == audio_device)
	{
		/* the same output (an unknown name plays on the default) */
		snprintf(audio_device_name, sizeof(audio_device_name), "%s", name);
		return;
	}
	SDL_DestroyAudioStream(audio_stream);
	audio_stream = NULL;
	if (!audio_stream_open())
	{
		platform_log("cannot open an audio device (%s); sound is silent", SDL_GetError());
		audio_silent_clock_start();
	}
}

/* (the game's thread, every frame) the output looked at again every
AUDIO_DEVICE_WATCH_MILLISECONDS: with none open (none at the start, or
none would open on a change), one opened when one can be; on audio.device's
output, a new stream on the system's default once it is unplugged, and
back on it once it is plugged in again (the system's default SDL moves by
itself) */
enum { AUDIO_DEVICE_WATCH_MILLISECONDS = 2000 };

static BOOL audio_sdl_output;
static SDL_AudioDeviceID audio_device_refused;

static void audio_device_watch(void)
{
	static Uint64 checked_at;
	Uint64 now = SDL_GetTicks();
	SDL_AudioDeviceID wanted;

	if (!audio_sdl_output || now - checked_at < AUDIO_DEVICE_WATCH_MILLISECONDS)
		return;
	checked_at = now;
	if (!audio_stream)
	{
		if (audio_stream_open())
			platform_log("audio: an output opened; sound plays again");
		return;
	}
	if (!audio_device_name[0] || !strcmp(audio_device_name, "default"))
		return;
	wanted = audio_device_listed(audio_device_name);
	/* (an output that refused to open, audio_stream_open, isn't tried
	again until it is plugged in again) */
	if (wanted == audio_device || wanted == audio_device_refused)
		return;
	platform_log(wanted == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ?
		"audio: \"%s\" was unplugged; the system's default plays" :
		"audio: \"%s\" is back; it plays again", audio_device_name);
	SDL_DestroyAudioStream(audio_stream);
	audio_stream = NULL;
	if (!audio_stream_open())
		platform_log("cannot open an audio device (%s); sound is silent until one opens", SDL_GetError());
	audio_device_refused = audio_stream && audio_device != wanted ? wanted : 0;
}

/* whether the output's name says it is headphones (a headset, earbuds),
for audio.spatial = "auto": SDL does not say what is plugged in, but the
systems name a headphone output so (macOS "External Headphones", AirPods,
PipeWire's and Windows' "Headphones", a USB or Bluetooth headset) */
static BOOL audio_output_is_headphones(char *name, unsigned long name_size)
{
	static const char *const words[] = { "headphone", "headset", "airpods", "earbuds", "earphone", "buds", "beats" };
	char lowered[256];
	const char *device_name;
	unsigned long index;

	name[0] = '\0';
	if (!audio_stream)
		return FALSE;
	device_name = SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(audio_stream));
	if (!device_name)
		return FALSE;
	snprintf(name, name_size, "%s", device_name);
	for (index = 0; device_name[index] && index + 1 < sizeof(lowered); index++)
		lowered[index] = (char)(device_name[index] >= 'A' && device_name[index] <= 'Z' ? device_name[index] + 32 :
			device_name[index]);
	lowered[index] = '\0';
	for (index = 0; index < sizeof(words) / sizeof(words[0]); index++)
	{
		if (strstr(lowered, words[index]))
			return TRUE;
	}
	return FALSE;
}

/* the HRTF's setting read again (the game's thread, config_audio_hrtf):
"on", "off", or "auto" for on
when the output is headphones, checked again as the output changes; the
responses loaded the first time they are wanted, here, not on the mixer's
thread */
static BOOL hrtf_automatic = FALSE;

static void hrtf_update(void)
{
	static int logged = -1;
	const char *setting = config_audio_hrtf();
	char name[256] = "";
	BOOL wanted;

	hrtf_automatic = !strcmp(setting, "auto");
	if (!strcmp(setting, "on"))
		wanted = TRUE;
	else if (!strcmp(setting, "auto"))
		wanted = audio_output_is_headphones(name, sizeof(name));
	else
		wanted = FALSE;
	if (wanted && output_channels != 2)
		wanted = FALSE;
	if ((int)wanted != logged)
	{
		platform_log("audio: the Xbox's HRTF (audio.spatial \"%s\") %s%s%s%s",
			config_audio_spatial_word() ? config_audio_spatial_word() : setting, wanted ? "on" : "off",
			name[0] ? " (output \"" : "", name, name[0] ? "\")" : "");
		logged = (int)wanted;
	}
	hrtf_wanted = wanted;
}

/* audio.channels: "stereo", "5.1", "7.1", or "auto": 5.1 when the device
has six (or seven) channels, 7.1 when it has eight, else stereo. A device
of some other count is an interface's outputs more likely than speakers
around the room, so it plays stereo. Android plays stereo */
static unsigned long choose_output_channels(SDL_AudioDeviceID device)
{
#if defined(HALO_ANDROID) || defined(HALO_ARM64_GUEST)
	(void)device;
	return 2;
#else
	const char *setting = config_string("audio.channels");
	SDL_AudioSpec format;

	if (!strcmp(setting, "stereo"))
		return 2;
	if (!strcmp(setting, "5.1"))
		return 6;
	if (!strcmp(setting, "7.1"))
		return 8;
	if (strcmp(setting, "auto"))
		platform_log("audio.channels \"%s\" is not \"auto\", \"stereo\", \"5.1\" or \"7.1\"; using auto", setting);
	if (!SDL_GetAudioDeviceFormat(device, &format, NULL) &&
		!SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &format, NULL))
	{
		return 2;
	}
	platform_log("audio: the output has %d channels", format.channels);
	if (format.channels == 6 || format.channels == 7)
		return 6;
	if (format.channels == 8)
		return 8;
	return 2;
#endif
}

#ifdef HALO_CONSOLE_AUDIO_OUTPUT
/* the port's: plays channels of float samples at rate from mix, called on
an output thread of its own for each buffer it fills; FALSE if it cannot */
int console_audio_start(int rate, int channels, void (*mix)(float *output, unsigned long frames));
#endif

static void audio_start(void)
{
	long buffer_frames;
	char frames[16];

	if (audio_started)
		return;
	audio_started = TRUE;
#ifdef HALO_CONSOLE_STEADY_MIX
	steady_mix = !getenv("HALO_AUDIO_STEADY_MIX") || atoi(getenv("HALO_AUDIO_STEADY_MIX")) != 0;
	steady_mix_check = steady_mix && getenv("HALO_AUDIO_STEADY_MIX_CHECK") && atoi(getenv("HALO_AUDIO_STEADY_MIX_CHECK")) != 0;
	if (!steady_mix || steady_mix_check)
		platform_log("audio: steady blocks %s (HALO_AUDIO_STEADY_MIX%s)", steady_mix ? "checked against the block mix" : "off",
			steady_mix_check ? "_CHECK" : "");
#endif
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
	ima_build_tables();
#endif
	master_volume = (float)config_real("audio.volume");
	output_loudness_read();
	reverb_enabled = config_audio_reverb();
	resampling_mode = resampling_mode_read();
	doppler_enabled = config_boolean("audio.doppler");
	resampler_initialize();
	resampler_phases_initialize();
	resampler_deltas_initialize();
	xbox_resampler_initialize();
	reverb_initialize();

	if (config_boolean("audio.enabled") && platform_sdl_initialize())
	{
		output_channels = choose_output_channels(audio_device_named(config_string("audio.device")));
		platform_log("sound: %s", output_channels == 8 ? "7.1 surround" : output_channels == 6 ? "5.1 surround" : "stereo");
		audio_spec.format = SDL_AUDIO_F32;
		audio_spec.channels = (int)output_channels;
		audio_spec.freq = OUTPUT_RATE;
		/* audio.buffer_frames: the device's buffer (port_config.c) */
		buffer_frames = config_integer("audio.buffer_frames");
		if (buffer_frames < 64)
			buffer_frames = 64;
		if (buffer_frames > 8192)
			buffer_frames = 8192;
		snprintf(frames, sizeof(frames), "%ld", buffer_frames);
		SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, frames);
		if (audio_stream_open())
		{
			audio_sdl_output = TRUE;
			return;
		}
#ifdef HALO_CONSOLE_AUDIO_OUTPUT
		/* the console's own output, where SDL has none (the Steam Link's:
		its HDMI audio is the firmware's own SDL's) */
		output_channels = 2;
		if (console_audio_start(OUTPUT_RATE, (int)output_channels, mix))
		{
			platform_log("sound: the console's own output");
			return;
		}
#endif
		platform_log("cannot open an audio device (%s); sound is silent until one opens", SDL_GetError());
		/* (the stream opened later, audio_device_watch, plays the stereo
		the silent clock mixes until then) */
		output_channels = 2;
		audio_spec.channels = (int)output_channels;
		audio_sdl_output = TRUE;
	}
	audio_silent_clock_start();
}

/* ---------- completion */

static void packet_release(struct voice_packet *entry)
{
	free(entry->samples);
	entry->samples = NULL;
}

/* completes the head packet; called with the lock held, which the game's
callback runs without */
static void stream_complete_head(struct sdl_stream *stream, DWORD status, DWORD completed_size)
{
	struct voice_packet *entry = &stream->packets[stream->packet_head];
	XMEDIAPACKET packet = entry->packet;

	/* (one not played to its end, flushed: the cursor was its place, and the
	mixer may take the next while the lock is let go below) */
	if (!entry->finished)
		stream->cursor = 0;
	packet_release(entry);
	entry->finished = FALSE;
	stream->packet_head = (stream->packet_head + 1) % MAXIMUM_STREAM_PACKETS;
	stream->packet_count--;
	if (packet.pdwCompletedSize)
		*packet.pdwCompletedSize = completed_size;
	if (packet.pdwStatus)
		*packet.pdwStatus = status;
	if (stream->callback)
	{
		pthread_mutex_unlock(&mixer_lock);
		stream->callback(stream->context, packet.pContext, status);
		mixer_lock_take();
	}
	else if (packet.hCompletionEvent)
	{
		SetEvent(packet.hCompletionEvent);
	}
}

/* (on the game's thread each frame: with the mixer mixing, the lock is not
waited for but tried again the next frame, a stream's finished packets told a
frame later - waited for, it was up to an eighth of the Switch's game thread
in a busy match; a fifth frame in a row waits) */
static void streams_complete_finished(void)
{
	static int missed;
	struct sdl_stream *stream;

	if (pthread_mutex_trylock(&mixer_lock) != 0)
	{
		if (++missed < 5)
			return;
		mixer_lock_take();
	}
	missed = 0;
	for (stream = streams; stream; stream = stream->next)
	{
		while (stream->packet_count && stream->packets[stream->packet_head].finished)
			stream_complete_head(stream, XMEDIAPACKET_STATUS_SUCCESS, stream->packets[stream->packet_head].packet.dwMaxSize);
	}
	pthread_mutex_unlock(&mixer_lock);
}

/* ---------- stream interface */

static struct sdl_stream *stream_from_interface(void *stream)
{
	return (struct sdl_stream *)stream;
}

static ULONG STDMETHODCALLTYPE stream_add_reference(IDirectSoundStream *object)
{
	struct sdl_stream *stream = stream_from_interface(object);
	ULONG count;

	mixer_lock_take();
	count = ++stream->reference_count;
	pthread_mutex_unlock(&mixer_lock);
	return count;
}

static void stream_cut(struct sdl_stream *stream, BOOL fade);

static ULONG STDMETHODCALLTYPE stream_release(IDirectSoundStream *object)
{
	struct sdl_stream *stream = stream_from_interface(object);
	struct sdl_stream **link;
	ULONG count;

	mixer_lock_take();
	count = --stream->reference_count;
	pthread_mutex_unlock(&mixer_lock);
	if (count)
		return count;

	/* (no fade: nothing would play it) */
	stream_cut(stream, FALSE);
	mixer_lock_take();
	for (link = &streams; *link; link = &(*link)->next)
	{
		if (*link == stream)
		{
			*link = stream->next;
			/* (the mixer, between voices, goes on from the next) */
			if (mix_cursor == stream)
				mix_cursor = stream->next;
			break;
		}
	}
	pthread_mutex_unlock(&mixer_lock);
	free(stream->cut_tail);
	free(stream);
	return 0;
}

static HRESULT STDMETHODCALLTYPE stream_get_info(IDirectSoundStream *object, LPXMEDIAINFO information)
{
	struct sdl_stream *stream = stream_from_interface(object);

	memset(information, 0, sizeof(*information));
	information->dwFlags = XMO_STREAMF_FIXED_SAMPLE_SIZE | XMO_STREAMF_INPUT_ASYNC;
	information->dwInputSize = stream->adpcm ? XBOX_ADPCM_BLOCK_BYTES * stream->channels : 2 * stream->channels;
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE stream_get_status(IDirectSoundStream *object, LPDWORD status)
{
	struct sdl_stream *stream = stream_from_interface(object);

	mixer_lock_take();
	*status = stream->packet_count < MAXIMUM_STREAM_PACKETS ? XMO_STATUSF_ACCEPT_INPUT_DATA : 0;
	pthread_mutex_unlock(&mixer_lock);
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE stream_process(IDirectSoundStream *object, LPCXMEDIAPACKET input, LPCXMEDIAPACKET output)
{
	struct sdl_stream *stream = stream_from_interface(object);
	struct voice_packet *entry;
	unsigned long frames = 0;
	short *samples;

	(void)output;
	if (!input)
		return E_INVALIDARG;
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
	/* (an ADPCM packet's samples are made by the mixer as it plays it:
	voice_packet_decode. Its frames are counted from its size as the
	decoder counts them. A PCM packet is copied here as before: a proximity
	voice's (dsound_voice_submit) is the caller's, gone once it returns) */
	if (stream->adpcm)
	{
		samples = NULL;
		frames = input->dwMaxSize / (XBOX_ADPCM_BLOCK_BYTES * stream->channels) * XBOX_ADPCM_BLOCK_SAMPLES;
	}
	else
		samples = decode_pcm(input->pvBuffer, input->dwMaxSize, stream->channels, &frames);
#else
	/* decode outside the lock */
	samples = stream->adpcm ?
		decode_adpcm(input->pvBuffer, input->dwMaxSize, stream->channels, &frames) :
		decode_pcm(input->pvBuffer, input->dwMaxSize, stream->channels, &frames);
#endif
	mixer_lock_take();
	if (stream->packet_count == MAXIMUM_STREAM_PACKETS)
	{
		pthread_mutex_unlock(&mixer_lock);
		free(samples);
		return E_OUTOFMEMORY;
	}
	entry = &stream->packets[(stream->packet_head + stream->packet_count) % MAXIMUM_STREAM_PACKETS];
	entry->packet = *input;
	entry->samples = samples;
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
	entry->frames = samples || stream->adpcm ? frames : 0;
	entry->decoded_frames = samples ? entry->frames : 0;
#else
	entry->frames = samples ? frames : 0;
#endif
	entry->finished = FALSE;
	if (input->pdwStatus)
		*input->pdwStatus = XMEDIAPACKET_STATUS_PENDING;
	if (input->pdwCompletedSize)
		*input->pdwCompletedSize = 0;
	if (!stream->packet_count)
	{
		/* a stream that ran dry starts over */
		stream->cursor = 0;
		resampler_reset(stream);
		stream->gains_valid = FALSE;
	}
	stream->packet_count++;
	pthread_mutex_unlock(&mixer_lock);
	return S_OK;
}

static HRESULT STDMETHODCALLTYPE stream_discontinuity(IDirectSoundStream *object)
{
	(void)object;
	return S_OK;
}

/* the stream's packets given back to the game, flushed; faded out over
its fade's frames first (voice_cut_tail) when fade is set */
static void stream_cut(struct sdl_stream *stream, BOOL fade)
{
	mixer_lock_take();
	/* (a flush under way: the game's callback flushing again as a packet
	comes back goes on with it, not over) */
	if (stream->flushing)
	{
		pthread_mutex_unlock(&mixer_lock);
		return;
	}
	stream->flushing = TRUE;
	if (fade)
		voice_cut_tail(stream);
	while (stream->packet_count)
	{
		struct voice_packet *head = &stream->packets[stream->packet_head];

		/* Cancellation is synchronous. SUCCESS would let the game's
		completion callback refill the stream we are stopping. */
		stream_complete_head(stream, XMEDIAPACKET_STATUS_FLUSHED,
			head->finished ? head->packet.dwMaxSize : 0);
	}
	stream->cursor = 0;
	resampler_reset(stream);
	stream->flushing = FALSE;
	pthread_mutex_unlock(&mixer_lock);
}

static HRESULT STDMETHODCALLTYPE stream_flush(IDirectSoundStream *object)
{
	stream_cut(stream_from_interface(object), TRUE);
	return S_OK;
}

static IDirectSoundStreamVtbl stream_vtable =
{
	stream_add_reference,
	stream_release,
	stream_get_info,
	stream_get_status,
	stream_process,
	stream_discontinuity,
	stream_flush,
};

/* ---------- the DirectSound object */

struct sdl_direct_sound
{
	ULONG reference_count;
};

static struct sdl_direct_sound direct_sound = { 0 };

HRESULT WINAPI DirectSoundCreate(LPGUID device_id, LPDIRECTSOUND *result, LPUNKNOWN outer)
{
	(void)device_id;
	(void)outer;
	audio_start();
	direct_sound.reference_count++;
	*result = (LPDIRECTSOUND)&direct_sound;
	return DS_OK;
}

ULONG WINAPI IDirectSound_Release(LPDIRECTSOUND sound)
{
	(void)sound;
	return direct_sound.reference_count ? --direct_sound.reference_count : 0;
}

VOID WINAPI DirectSoundDoWork(void)
{
	static unsigned long volume_read_at = (unsigned long)-1;

	/* (audio.volume, audio.loudness, audio.spatial, audio.resampling and
	audio.device read again when the settings change: on the game's thread,
	not the mixer's, whose lock the config's file I/O would hold) */
	if (volume_read_at != config_changes())
	{
		volume_read_at = config_changes();
		master_volume = (float)config_real("audio.volume");
		output_loudness_read();
		reverb_enabled = config_audio_reverb();
		resampling_mode = resampling_mode_read();
		doppler_enabled = config_boolean("audio.doppler");
		audio_device_update();
		hrtf_update();
	}
	else if (hrtf_automatic)
	{
		static unsigned long checked_at;
		unsigned long now = (unsigned long)SDL_GetTicks();

		/* (the system's output may have moved to headphones, or off them) */
		if (now - checked_at > 1000)
		{
			checked_at = now;
			hrtf_update();
		}
	}
	audio_device_watch();
	streams_complete_finished();
	mix_cost_say();
}

VOID WINAPI DirectSoundUseFullHRTF(void)
{
}

HRESULT WINAPI IDirectSound_GetCaps(LPDIRECTSOUND sound, LPDSCAPS caps)
{
	(void)sound;
	memset(caps, 0, sizeof(*caps));
	caps->dwFree2DBuffers = 64;
	caps->dwFree3DBuffers = 64;
	caps->dwFreeBufferSGEs = 2047;
	caps->dwMemoryAllocated = 0;
	return DS_OK;
}

HRESULT WINAPI IDirectSound_GetSpeakerConfig(LPDIRECTSOUND sound, LPDWORD speaker_config)
{
	(void)sound;
	*speaker_config = output_channels > 2 ? DSSPEAKER_ENABLE_AC3 : DSSPEAKER_STEREO;
	return DS_OK;
}

HRESULT WINAPI IDirectSound_DownloadEffectsImage(LPDIRECTSOUND sound, LPCVOID image, DWORD image_size,
	LPCDSEFFECTIMAGELOC image_location, LPDSEFFECTIMAGEDESC *image_description)
{
	(void)sound;
	(void)image;
	(void)image_size;
	(void)image_location;
	if (image_description)
		*image_description = NULL;
	return DS_OK;
}

HRESULT WINAPI IDirectSound_CommitDeferredSettings(LPDIRECTSOUND sound) { (void)sound; return DS_OK; }
HRESULT WINAPI IDirectSound_SetMixBinHeadroom(LPDIRECTSOUND sound, DWORD mix_bin_mask, DWORD headroom) { (void)sound; (void)mix_bin_mask; (void)headroom; return DS_OK; }
HRESULT WINAPI IDirectSound_SetI3DL2Listener(LPDIRECTSOUND sound, LPCDSI3DL2LISTENER listener_properties, DWORD apply)
{
	(void)sound;
	(void)apply;
	mixer_lock_take();
	environment = *listener_properties;
	/* (no shorter a decay, and no lower a high frequency ratio, than
	I3DL2's least, 0.1: the reverb divides by both, dsound_xbox_reverb.inl.
	A map's empty sound environment has 0 for each) */
	if (!(environment.flDecayTime >= 0.1f))
		environment.flDecayTime = 0.1f;
	if (!(environment.flDecayHFRatio >= 0.1f))
		environment.flDecayHFRatio = 0.1f;
	environment_serial++;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSound_SetDistanceFactor(LPDIRECTSOUND sound, FLOAT factor, DWORD apply)
{
	(void)sound;
	(void)apply;
	mixer_lock_take();
	listener.distance_factor = factor > 0.0f ? factor : 1.0f;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSound_SetRolloffFactor(LPDIRECTSOUND sound, FLOAT factor, DWORD apply)
{
	(void)sound;
	(void)apply;
	mixer_lock_take();
	listener.rolloff_factor = factor >= 0.0f ? factor : 1.0f;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSound_SetPosition(LPDIRECTSOUND sound, FLOAT x, FLOAT y, FLOAT z, DWORD apply)
{
	(void)sound;
	(void)apply;
	mixer_lock_take();
	listener.position[0] = x;
	listener.position[1] = y;
	listener.position[2] = z;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSound_SetVelocity(LPDIRECTSOUND sound, FLOAT x, FLOAT y, FLOAT z, DWORD apply)
{
	(void)sound;
	(void)apply;
	mixer_lock_take();
	listener.velocity[0] = x;
	listener.velocity[1] = y;
	listener.velocity[2] = z;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

static void normalize3(float *vector)
{
	float length = sqrtf(dot3(vector, vector));

	if (length > 1.0e-6f)
	{
		vector[0] /= length;
		vector[1] /= length;
		vector[2] /= length;
	}
}

HRESULT WINAPI IDirectSound_SetOrientation(LPDIRECTSOUND sound, FLOAT x_front, FLOAT y_front, FLOAT z_front,
	FLOAT x_top, FLOAT y_top, FLOAT z_top, DWORD apply)
{
	(void)sound;
	(void)apply;
	mixer_lock_take();
	listener.front[0] = x_front;
	listener.front[1] = y_front;
	listener.front[2] = z_front;
	listener.top[0] = x_top;
	listener.top[1] = y_top;
	listener.top[2] = z_top;
	normalize3(listener.front);
	normalize3(listener.top);
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSound_CreateSoundStream(LPDIRECTSOUND sound, LPCDSSTREAMDESC description,
	LPDIRECTSOUNDSTREAM *result, LPUNKNOWN outer)
{
	struct sdl_stream *stream = calloc(1, sizeof(*stream));
	const WAVEFORMATEX *format = description->lpwfxFormat;

	(void)sound;
	(void)outer;
	if (!stream)
		return E_OUTOFMEMORY;
	stream->object.lpVtbl = &stream_vtable;
	stream->reference_count = 1;
	stream->callback = description->lpfnCallback;
	stream->context = description->lpvContext;
	stream->adpcm = format && format->wFormatTag == WAVE_FORMAT_XBOX_ADPCM;
	stream->channels = format && format->nChannels == 2 ? 2 : 1;
	stream->sample_rate = format ? format->nSamplesPerSec : 0;
	stream->frequency = stream->sample_rate;
	stream->volume = 1.0f;
	/* DirectSound's default mix bins: a mono voice to both fronts, a
	stereo voice's channels to the front left and right */
	stream->mix_left = 1.0f;
	stream->mix_right = 1.0f;
	stream->surround_bins[0][0] = 1.0f;
	stream->surround_bins[stream->channels - 1][1] = 1.0f;
	stream->has_3d = (description->dwFlags & DSSTREAMCAPS_CTRL3D) != 0;
	stream->mode = DS3DMODE_NORMAL;
#ifdef HALO_HALO2
	stream->doppler_factor = 1.0f;
#endif
	stream->minimum_distance = DS3D_DEFAULTMINDISTANCE;
	stream->maximum_distance = DS3D_DEFAULTMAXDISTANCE;
	/* DirectSound's defaults: no cone, facing +z */
	stream->cone_inside = stream->cone_outside = 360;
	stream->cone_orientation[2] = 1.0f;
	resampler_reset(stream);
	mixer_lock_take();
	stream->next = streams;
	streams = stream;
	pthread_mutex_unlock(&mixer_lock);
	*result = &stream->object;
	return DS_OK;
}

/* January-era DirectSound exports the game declares itself
(sound_dsound_xbox.c); the XDK 3911 headers no longer carry them */

void __stdcall DirectSoundStopStream(LPDIRECTSOUNDSTREAM stream)
{
	stream_flush(stream);
}

unsigned long __stdcall DirectSoundGetStreamVoiceStatus(LPDIRECTSOUNDSTREAM stream)
{
	struct sdl_stream *record = stream_from_interface(stream);
	unsigned long active;

	mixer_lock_take();
	active = record->packet_count != 0;
	pthread_mutex_unlock(&mixer_lock);
	return active;
}

#define STREAM_SETTER(body) \
	struct sdl_stream *record = stream_from_interface(stream); \
	mixer_lock_take(); \
	body; \
	pthread_mutex_unlock(&mixer_lock); \
	return DS_OK;

HRESULT WINAPI IDirectSoundStream_SetFrequency(LPDIRECTSOUNDSTREAM stream, DWORD frequency)
{
	STREAM_SETTER(record->frequency = frequency ? frequency : record->sample_rate)
}

HRESULT WINAPI IDirectSoundStream_SetVolume(LPDIRECTSOUNDSTREAM stream, LONG volume)
{
	STREAM_SETTER(record->volume = gain_from_millibels(volume))
}

/* the speaker bins of a mask, for 5.1, in the order of its set bits: a stereo
voice sends its left channel to the first, third, ... and its right to the
second, fourth, ... (the game's stereo voices on AC-3 take front left, front
right, back left, back right). The crosstalk, reverb and effect sends are not
speakers. volumes is NULL for 0 dB. */
static void stream_set_surround_bins(struct sdl_stream *record, DWORD mix_bin_mask, const LONG *volumes, BOOL clear)
{
	unsigned long bit, index = 0;

	if (clear)
		memset(record->surround_bins, 0, sizeof(record->surround_bins));
	for (bit = 0; bit < 32; bit++)
	{
		if (!(mix_bin_mask & (1UL << bit)))
			continue;
		if ((1UL << bit) & DSMIXBIN_SPEAKER_MASK)
		{
			record->surround_bins[record->channels == 2 ? index & 1 : 0][bit] =
				volumes ? gain_from_millibels(volumes[index]) : 1.0f;
		}
		index++;
	}
}

HRESULT WINAPI IDirectSoundStream_SetMixBins(LPDIRECTSOUNDSTREAM stream, DWORD mix_bin_mask)
{
	STREAM_SETTER(
		record->mix_left = (mix_bin_mask & DSMIXBIN_FRONT_LEFT) ? 1.0f : 0.0f;
		record->mix_right = (mix_bin_mask & DSMIXBIN_FRONT_RIGHT) ? 1.0f : 0.0f;
		stream_set_surround_bins(record, mix_bin_mask, NULL, TRUE))
}

/* volumes come in the order of the set bits of the mask */
HRESULT WINAPI IDirectSoundStream_SetMixBinVolumes(LPDIRECTSOUNDSTREAM stream, DWORD mix_bin_mask, const LONG *volumes)
{
	struct sdl_stream *record = stream_from_interface(stream);
	unsigned long bit, index = 0;

	mixer_lock_take();
	for (bit = 0; bit < 32; bit++)
	{
		if (!(mix_bin_mask & (1UL << bit)))
			continue;
		if ((1UL << bit) == DSMIXBIN_FRONT_LEFT)
			record->mix_left = gain_from_millibels(volumes[index]);
		else if ((1UL << bit) == DSMIXBIN_FRONT_RIGHT)
			record->mix_right = gain_from_millibels(volumes[index]);
		index++;
	}
	stream_set_surround_bins(record, mix_bin_mask, volumes, FALSE);
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSoundStream_SetMode(LPDIRECTSOUNDSTREAM stream, DWORD mode, DWORD apply)
{
	(void)apply;
	STREAM_SETTER(record->mode = mode)
}

HRESULT WINAPI IDirectSoundStream_SetPosition(LPDIRECTSOUNDSTREAM stream, FLOAT x, FLOAT y, FLOAT z, DWORD apply)
{
	(void)apply;
	STREAM_SETTER(record->position[0] = x; record->position[1] = y; record->position[2] = z)
}

HRESULT WINAPI IDirectSoundStream_SetMinDistance(LPDIRECTSOUNDSTREAM stream, FLOAT distance, DWORD apply)
{
	(void)apply;
	STREAM_SETTER(record->minimum_distance = distance)
}

HRESULT WINAPI IDirectSoundStream_SetMaxDistance(LPDIRECTSOUNDSTREAM stream, FLOAT distance, DWORD apply)
{
	(void)apply;
	STREAM_SETTER(record->maximum_distance = distance)
}

#ifdef HALO_HALO2
/* (port, Halo 2 mode: the Doppler factor of the sound a voice is about to
play, its Halo 2 sound class's - sound_dsound_xbox.c gives it when the sound
starts; doppler_ratio) */
void dsound_sdl_stream_doppler_factor(void *stream, float factor)
{
	struct sdl_stream *record = stream_from_interface(stream);

	if (!record || record->doppler_factor == factor)
		return;
	mixer_lock_take();
	record->doppler_factor = factor;
	pthread_mutex_unlock(&mixer_lock);
}
#endif

/* a voice's I3DL2 source properties as the levels the mixer plays them at,
in millibels: the direct path's and its high frequency level, and the room
send's and its high frequency level.

The direct path: at low frequencies obstruction and occlusion take their LF
ratio of their high frequency levels, which (with the source's own) muffle
it above the HF reference.

The room send: occlusion turns it down as it does the direct path, and
obstruction's high frequency level muffles it too; only obstruction's LF
ratio part is the direct path's alone. Measured on an Xbox by goatbutt and
the OpenH1 team, a voice obstructed at -1200 (LF ratio 0) reverberated just
as one occluded at -1200 did. Before, obstruction did not reach the send, and
an obstructed voice (a sound around a corner) kept its whole reverb.

The source's own Room HF does nothing: recorded on an Xbox by the OpenH1
team, the cave's reverb of a voice at a Room HF of -1204 was as loud at 10
kHz as at 250 Hz, and one at a Room and Room HF of -1204 (what the game sets
for most of its 3D sounds) was 12 dB down at every frequency. Taken as the
I3DL2 level it is, it muffled the reverberation of nearly every 3D sound by
12 dB more at the HF reference than the Xbox's; the environment's Room HF,
occlusion and obstruction still muffle the send (voice_gains). */
static void i3dl2_source_levels(const DSI3DL2BUFFER *source, LONG *direct, LONG *direct_hf, LONG *room,
	LONG *room_hf)
{
	*direct = source->lDirect +
		(LONG)(source->Obstruction.lHFLevel * source->Obstruction.flLFRatio) +
		(LONG)(source->Occlusion.lHFLevel * source->Occlusion.flLFRatio);
	if (*direct > 0)
		*direct = 0;
	*direct_hf = source->lDirect + source->lDirectHF + source->Obstruction.lHFLevel + source->Occlusion.lHFLevel;
	*room = source->lRoom + (LONG)(source->Occlusion.lHFLevel * source->Occlusion.flLFRatio);
	*room_hf = source->lRoom + source->Occlusion.lHFLevel + source->Obstruction.lHFLevel;
}

HRESULT WINAPI IDirectSoundStream_SetI3DL2Source(LPDIRECTSOUNDSTREAM stream, LPCDSI3DL2BUFFER source, DWORD apply)
{
	LONG direct, direct_hf, room, room_hf;

	(void)apply;
	i3dl2_source_levels(source, &direct, &direct_hf, &room, &room_hf);
	{
		STREAM_SETTER(
			record->direct = direct;
			record->direct_hf = direct_hf;
			record->room = room;
			record->room_hf = room_hf)
	}
}

HRESULT WINAPI IDirectSoundStream_Pause(LPDIRECTSOUNDSTREAM stream, DWORD pause)
{
	STREAM_SETTER(record->paused = pause == DSSTREAMPAUSE_PAUSE)
}

HRESULT WINAPI IDirectSoundStream_SetVelocity(LPDIRECTSOUNDSTREAM stream, FLOAT x, FLOAT y, FLOAT z, DWORD apply)
{
	(void)apply;
	STREAM_SETTER(record->velocity[0] = x; record->velocity[1] = y; record->velocity[2] = z)
}
HRESULT WINAPI IDirectSoundStream_SetConeAngles(LPDIRECTSOUNDSTREAM stream, DWORD inside, DWORD outside, DWORD apply)
{
	(void)apply;
	STREAM_SETTER(record->cone_inside = inside; record->cone_outside = outside)
}
HRESULT WINAPI IDirectSoundStream_SetConeOrientation(LPDIRECTSOUNDSTREAM stream, FLOAT x, FLOAT y, FLOAT z, DWORD apply)
{
	(void)apply;
	STREAM_SETTER(record->cone_orientation[0] = x; record->cone_orientation[1] = y; record->cone_orientation[2] = z)
}
HRESULT WINAPI IDirectSoundStream_SetConeOutsideVolume(LPDIRECTSOUNDSTREAM stream, LONG volume, DWORD apply)
{
	(void)apply;
	STREAM_SETTER(record->cone_outside_volume = volume)
}

/* ---------- buffers

The game has two buffers: the silent looping one that keeps the voice
processor busy (on mix bins that are not the speakers), and the loading
screen's four tones (progress_bar.c), Xbox ADPCM looping at a pitch of their
own, their volumes following the progress. A buffer is a voice like a
stream's, its data decoded once into one packet, which loops while it is
played with DSBPLAY_LOOPING. Buffers are mixed from a list of their own, out
of the streams' completion: the packet is the buffer's, never the game's to
take back. Loop regions are not modelled: the game's are the whole buffer. */

static struct sdl_stream *buffer_from_interface(LPDIRECTSOUNDBUFFER buffer)
{
	return (struct sdl_stream *)buffer;
}

HRESULT WINAPI DirectSoundCreateBuffer(LPCDSBUFFERDESC description, LPDIRECTSOUNDBUFFER *result)
{
	struct sdl_stream *buffer = calloc(1, sizeof(*buffer));
	const WAVEFORMATEX *format = description->lpwfxFormat;

	if (!buffer)
		return E_OUTOFMEMORY;
	buffer->reference_count = 1;
	buffer->adpcm = format && format->wFormatTag == WAVE_FORMAT_XBOX_ADPCM;
	buffer->channels = format && format->nChannels == 2 ? 2 : 1;
	buffer->sample_rate = format ? format->nSamplesPerSec : 0;
	buffer->frequency = buffer->sample_rate;
	buffer->volume = 1.0f;
	/* the mix bins asked for, else DirectSound's default, both fronts */
	buffer->mix_left = !description->dwMixBinMask || (description->dwMixBinMask & DSMIXBIN_FRONT_LEFT) ? 1.0f : 0.0f;
	buffer->mix_right = !description->dwMixBinMask || (description->dwMixBinMask & DSMIXBIN_FRONT_RIGHT) ? 1.0f : 0.0f;
	/* stopped until Play */
	buffer->paused = TRUE;
	resampler_reset(buffer);
	mixer_lock_take();
	buffer->next = buffers;
	buffers = buffer;
	pthread_mutex_unlock(&mixer_lock);
	*result = (LPDIRECTSOUNDBUFFER)buffer;
	return DS_OK;
}

HRESULT WINAPI IDirectSound_CreateSoundBuffer(LPDIRECTSOUND sound, LPCDSBUFFERDESC description,
	LPDIRECTSOUNDBUFFER *result, LPUNKNOWN outer)
{
	(void)sound;
	(void)outer;
	return DirectSoundCreateBuffer(description, result);
}

ULONG WINAPI IDirectSoundBuffer_Release(LPDIRECTSOUNDBUFFER buffer)
{
	struct sdl_stream *record = buffer_from_interface(buffer);
	struct sdl_stream **link;
	ULONG count;

	mixer_lock_take();
	count = --record->reference_count;
	if (!count)
	{
		for (link = &buffers; *link; link = &(*link)->next)
		{
			if (*link == record)
			{
				*link = record->next;
				break;
			}
		}
	}
	pthread_mutex_unlock(&mixer_lock);
	if (count)
		return count;
	packet_release(&record->packets[0]);
	free(record);
	return 0;
}

HRESULT WINAPI IDirectSoundBuffer_SetBufferData(LPDIRECTSOUNDBUFFER buffer, LPVOID data, DWORD size)
{
	struct sdl_stream *record = buffer_from_interface(buffer);
	struct voice_packet *entry = &record->packets[0];
	unsigned long frames = 0;
	short *samples, *old_samples;

	/* decode outside the lock */
	samples = !data || !size ? NULL : record->adpcm ?
		decode_adpcm(data, size, record->channels, &frames) :
		decode_pcm(data, size, record->channels, &frames);
	mixer_lock_take();
	old_samples = entry->samples;
	memset(entry, 0, sizeof(*entry));
	entry->samples = samples;
	entry->frames = samples ? frames : 0;
#ifdef HALO_CONSOLE_DECODE_IN_MIXER
	/* (a buffer's data is decoded whole here, as before: the game may let
	its memory go) */
	entry->decoded_frames = entry->frames;
#endif
	record->packet_head = 0;
	record->packet_count = samples ? 1 : 0;
	record->cursor = 0;
	resampler_reset(record);
	record->gains_valid = FALSE;
	pthread_mutex_unlock(&mixer_lock);
	free(old_samples);
	return DS_OK;
}

HRESULT WINAPI IDirectSoundBuffer_Play(LPDIRECTSOUNDBUFFER buffer, DWORD reserved1, DWORD reserved2, DWORD flags)
{
	struct sdl_stream *record = buffer_from_interface(buffer);

	(void)reserved1;
	(void)reserved2;
	mixer_lock_take();
	record->looping = (flags & DSBPLAY_LOOPING) != 0;
	/* (one played to its end plays again from the start) */
	if (record->packets[0].finished)
	{
		record->packets[0].finished = FALSE;
		record->cursor = 0;
		resampler_reset(record);
		record->gains_valid = FALSE;
	}
	record->paused = FALSE;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSoundBuffer_Stop(LPDIRECTSOUNDBUFFER buffer)
{
	struct sdl_stream *record = buffer_from_interface(buffer);

	mixer_lock_take();
	record->paused = TRUE;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

/* in bytes of the buffer's data; in ADPCM, to the start of its block */
HRESULT WINAPI IDirectSoundBuffer_SetCurrentPosition(LPDIRECTSOUNDBUFFER buffer, DWORD play_cursor)
{
	struct sdl_stream *record = buffer_from_interface(buffer);
	unsigned long frame = record->adpcm ?
		play_cursor / (XBOX_ADPCM_BLOCK_BYTES * record->channels) * XBOX_ADPCM_BLOCK_SAMPLES :
		play_cursor / (2 * record->channels);

	mixer_lock_take();
	record->packets[0].finished = FALSE;
	record->cursor = frame < record->packets[0].frames ? frame : 0;
	resampler_reset(record);
	record->gains_valid = FALSE;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetLoopRegion(LPDIRECTSOUNDBUFFER buffer, DWORD loop_start, DWORD loop_length) { (void)buffer; (void)loop_start; (void)loop_length; return DS_OK; }

/* the Xbox's pitch: 1/4096 octaves from 48 kHz (XAudioCalculatePitch), the
rate the voice plays its frames at */
HRESULT WINAPI IDirectSoundBuffer_SetPitch(LPDIRECTSOUNDBUFFER buffer, LONG pitch)
{
	struct sdl_stream *record = buffer_from_interface(buffer);
	DWORD frequency = (DWORD)(48000.0 * pow(2.0, (double)pitch / 4096.0) + 0.5);

	mixer_lock_take();
	record->frequency = frequency ? frequency : 1;
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

HRESULT WINAPI IDirectSoundBuffer_SetVolume(LPDIRECTSOUNDBUFFER buffer, LONG volume)
{
	struct sdl_stream *record = buffer_from_interface(buffer);

	mixer_lock_take();
	record->volume = gain_from_millibels(volume);
	pthread_mutex_unlock(&mixer_lock);
	return DS_OK;
}

/* ---------- voice chat's voices (port/linux/src/voice.c)

Each speaker heard in voice chat plays through a voice of its own here,
beside the game's: mono 16-bit PCM at the output rate (no resampling), fed
20 ms at a time as it is decoded. A voice heard from where its speaker is
(a proximity voice) is a 3D voice placed at the speaker, so it takes the
mixer's distance rolloff, its pan or Headphone 3D (audio.spatial) and the
reverb's send like the game's own sounds. Any other plays in the middle, at
its gain. With audio.voice_positional off a proximity voice is panned and
faded by distance alone (dsound_voice_place). Called on the game's thread,
as the game's streams are. */

#ifdef HALO_PORT_VOICE_AUDIO

void *dsound_voice_open(void);
void dsound_voice_close(void *voice);
int dsound_voice_submit(void *voice, const short *samples, unsigned long frames);
unsigned long dsound_voice_queued(void *voice);
void dsound_voice_place(void *voice, int mode, const float *position, float minimum_distance, float maximum_distance,
	float gain);

void *dsound_voice_open(void)
{
	WAVEFORMATEX format;
	DSSTREAMDESC description;
	LPDIRECTSOUNDSTREAM stream = NULL;
	struct sdl_stream *record;

	memset(&format, 0, sizeof(format));
	format.wFormatTag = WAVE_FORMAT_PCM;
	format.nChannels = 1;
	format.nSamplesPerSec = OUTPUT_RATE;
	format.wBitsPerSample = 16;
	format.nBlockAlign = 2;
	format.nAvgBytesPerSec = OUTPUT_RATE * 2;
	memset(&description, 0, sizeof(description));
	description.dwFlags = DSSTREAMCAPS_CTRL3D;
	description.lpwfxFormat = &format;
	if (IDirectSound_CreateSoundStream(NULL, &description, &stream, NULL) != DS_OK || !stream)
		return NULL;
	record = stream_from_interface(stream);
	mixer_lock_take();
	record->mode = DS3DMODE_DISABLE;
	pthread_mutex_unlock(&mixer_lock);
	return stream;
}

void dsound_voice_close(void *voice)
{
	if (voice)
		stream_release((IDirectSoundStream *)voice);
}

int dsound_voice_submit(void *voice, const short *samples, unsigned long frames)
{
	XMEDIAPACKET packet;

	if (!voice || !samples || !frames)
		return 0;
	memset(&packet, 0, sizeof(packet));
	packet.pvBuffer = (LPVOID)samples;
	packet.dwMaxSize = frames * 2;
	return stream_process((IDirectSoundStream *)voice, &packet, NULL) == S_OK;
}

/* the frames waiting to play */
unsigned long dsound_voice_queued(void *voice)
{
	struct sdl_stream *stream = stream_from_interface(voice);
	unsigned long position, frames = 0;
	BOOL first = TRUE;

	if (!voice)
		return 0;
	mixer_lock_take();
	for (position = 0; position < stream->packet_count; position++)
	{
		struct voice_packet *packet = &stream->packets[(stream->packet_head + position) % MAXIMUM_STREAM_PACKETS];

		if (packet->finished)
			continue;
		frames += packet->frames - (first && stream->cursor < packet->frames ? stream->cursor : 0);
		first = FALSE;
	}
	pthread_mutex_unlock(&mixer_lock);
	return frames;
}

/* where a voice plays from: mode 0 in the middle; 1 a 3D voice at position
(the game's world units, x y z) between the distances; 2 from position by
gain and pan alone (OpenCE's way: full within the minimum distance, then
down to a fifth at the maximum, panned by the side it is on); and its gain */
void dsound_voice_place(void *voice, int mode, const float *position, float minimum_distance, float maximum_distance,
	float gain)
{
	struct sdl_stream *stream = stream_from_interface(voice);

	if (!voice)
		return;
	mixer_lock_take();
	stream->volume = gain < 0.0f ? 0.0f : gain;
	stream->mix_left = stream->mix_right = 1.0f;
	if (mode && position)
	{
		/* (DirectSound's space: y up, as the game sets it, sound_dsound_xbox.c) */
		stream->position[0] = position[0];
		stream->position[1] = position[2];
		stream->position[2] = position[1];
		stream->minimum_distance = minimum_distance > 0.0f ? minimum_distance : 1.0f;
		stream->maximum_distance = maximum_distance > stream->minimum_distance ? maximum_distance :
			stream->minimum_distance;
		stream->direct = stream->direct_hf = 0;
		stream->room = stream->room_hf = 0;
	}
	if (mode == 1 && position)
	{
		stream->mode = DS3DMODE_NORMAL;
	}
	else if (mode == 2 && position)
	{
		float side, up, ahead, distance, fade, pan;

		stream->mode = DS3DMODE_NORMAL;
		voice_direction(stream, &side, &up, &ahead);
		stream->mode = DS3DMODE_DISABLE;
		distance = sqrtf(side * side + up * up + ahead * ahead);
		fade = distance <= stream->minimum_distance ? 1.0f :
			1.0f - 0.8f * clamp_unit((distance - stream->minimum_distance) /
				(stream->maximum_distance - stream->minimum_distance + 1.0e-3f));
		pan = distance > 1.0e-3f ? 0.8f * side / distance : 0.0f;
		stream->mix_left = fade * sqrtf(0.5f * (1.0f - pan)) * 1.41421356f;
		stream->mix_right = fade * sqrtf(0.5f * (1.0f + pan)) * 1.41421356f;
	}
	else
	{
		stream->mode = DS3DMODE_DISABLE;
	}
	pthread_mutex_unlock(&mixer_lock);
}

#endif
