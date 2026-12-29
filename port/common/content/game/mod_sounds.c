/*
MOD_SOUNDS.C

The sounds of mods (mods.c): each of a map's sound tags that a mod has a
tag file of (tags\sound\...\name.sound) is played from that file instead of
the map, and mods_reload, typed at the console, reads them again: a changed
file is taken, a removed one gives the map's sound back.

A tag file is the Halo Editing Kit's (big-endian, version 4): the sound,
the path of its promotion sound, its pitch ranges, then each range's
permutations, each followed by its samples, mouth data and subtitle data.
Every count, size and offset is checked against the file, which must end
where the last of them does, and every value the game divides by or steps
through against what the game takes; a file that is not is said and left
out. Its samples (16-bit PCM, Xbox ADPCM or Ogg Vorbis, mono or stereo at
22 or 44 kHz) are made what this build plays as a Custom Edition map's
sounds are (ce_resources.c, content_vorbis.c): Xbox ADPCM as it is, 16-bit PCM
in the host's byte order (the file's is big-endian), Ogg Vorbis decoded to
PCM; mono at 22 kHz, stereo at its own rate, as the Xbox's channels take
them (sound_manager.c), so they play through the map's channels as its
sounds do. The values a map's
build (tool.exe, Invader) fills in are filled in as it does: the defaults
of the sound's class, the pitch ranges' playback rates, the per-tick bend.
The longest permutation length is Tool's measure of a permutation, a split
(linked) sound's chain of them summed: the whole chain plays, and the
scripts and AI speech that wait for a sound wait for it (on the host, the
only machine of a network game that runs them).

The map's definition takes the file's values in place, so everything that
holds the sound keeps holding it; only what the game counts as it plays
(promotion counter and time, scripting time and sound) stays the map's
definition's own, kept across a reload or switch. The map's own values come
back when the file goes. The samples are read into the sound cache from
memory (mod_sounds_read, xbox_sound_cache.c).

A sound playing holds its permutation by index and the sound cache by
address, so nothing is changed under one: when a reload changes anything,
every sound stops and the sound cache lets go what is not playing first,
then the definitions change, and the permutations that went are freed once
no cache block holds them (at the latest when the map goes).

Based on MrBruh's mod_sounds.c in OpenCE (71bf206b and dd16971b, CC0,
before its license changed), thanks! Reworked for this tree: its 64-bit
builds' Xbox addresses in the tags, and its own PCM and Ogg Vorbis path.
*/

#ifdef HALO_MODS

/* ---------- headers */

#include "cseries.h"
#include "errors.h"
#include "cache/cache_files.h"
#include "cache/sound_cache.h"
#include "main/console.h"
#include "sound/sound_definitions.h"
#include "sound/sound_manager.h"
#include "tag_files/tag_groups.h"
#include "cache/physical_memory_map.h"
#include "../../../linux/game/mods.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* the game's (port) */
char *tag_get_name(long tag_index);
/* a Custom Edition map's Ogg Vorbis sounds' decoder and resampler
(port/common/content/game/content_vorbis.c) */
int ce_vorbis_decode(const unsigned char *data, int size, int *channels, int *sample_rate, short **samples);
int ce_vorbis_resample(short **samples, int frames, int channels, int rate, int wanted);
void ce_vorbis_free(short *samples);

/* ---------- constants */

/* a sound tag's file: tags\<its name>.sound */
#define TAG_FILE_EXTENSION ".sound"

/* the sizes of a tag file's sound, pitch range and permutation
(sound_definitions.h's structures, as the file has them) */
#define SOUND_SIZE 0xA4
#define PITCH_RANGE_SIZE 0x48
#define PERMUTATION_SIZE 0x7C
typedef char mod_sound_size_assert[sizeof(struct sound_definition) == SOUND_SIZE ? 1 : -1];
typedef char mod_pitch_range_size_assert[sizeof(struct sound_pitch_range) == PITCH_RANGE_SIZE ? 1 : -1];
typedef char mod_permutation_size_assert[sizeof(struct sound_permutation) == PERMUTATION_SIZE ? 1 : -1];
/* Tool's ranges for what the mixer divides by or scales with: a denormal
pitch would make its rate infinite, a huge gain would clip everything */
#define MINIMUM_PITCH 0.001f
#define MAXIMUM_PITCH 1000.f
#define MAXIMUM_GAIN 16.f

#define SOUND_COMPRESSION_NONE 0
#define SOUND_COMPRESSION_XBOX_ADPCM 1
#define SOUND_COMPRESSION_OGG_VORBIS 3
#define ADPCM_BLOCK_BYTES 36

/* (sound_classes.c) */
#define NUMBER_OF_SOUND_CLASSES 51

enum
{
	_class_projectile_impact = 0,
	_class_projectile_detonation = 1,
	_class_weapon_fire = 4,
	_class_weapon_ready = 5,
	_class_weapon_reload = 6,
	_class_weapon_empty = 7,
	_class_weapon_charge = 8,
	_class_weapon_overheat = 9,
	_class_weapon_idle = 10,
	_class_object_impacts = 13,
	_class_particle_impacts = 14,
	_class_slow_particle_impacts = 15,
	_class_unit_footsteps = 18,
	_class_unit_dialog = 19,
	_class_vehicle_collision = 22,
	_class_vehicle_engine = 23,
	_class_device_door = 26,
	_class_device_force_field = 27,
	_class_device_machinery = 28,
	_class_device_nature = 29,
	_class_device_computers = 30,
	_class_music = 32,
	_class_ambient_nature = 33,
	_class_ambient_machinery = 34,
	_class_ambient_computers = 35,
	_class_first_person_damage = 39,
	_class_scripted_dialog_player = 44,
	_class_scripted_effect = 45,
	_class_scripted_dialog_other = 46,
	_class_scripted_dialog_force_unspatialized = 47,
	_class_game_event = 50,
};

/* ---------- structures */

/* a sound tag file read, and what it makes */
struct mod_sound
{
	struct mod_sound *next;
	long tag_index;
	/* the file, kept to tell whether it changed (its mouth and subtitle
	data are read from it) */
	byte *file;
	unsigned long file_size;
	/* the definition it makes (its counters unused), its pitch ranges and
	their permutations, and each permutation's samples */
	struct sound_definition definition;
	struct sound_pitch_range *ranges;
	struct sound_permutation *permutations;
	long permutation_count;
	unsigned long kept_bytes;
};

/* a sound of the map played from a file: the map's own values, given back
when it goes */
struct mod_sound_override
{
	struct mod_sound *sound;
	struct sound_definition map_definition;
};

static struct
{
	/* by the map's sound tag, its override (none: the map's own) */
	struct mod_sound_override *overrides;
	long override_count;
	/* the sounds made and not yet let go: those of the overrides, and those
	gone but still in the sound cache */
	struct mod_sound *sounds;
} mod_sounds_globals;

/* ---------- private code */

static void mod_sound_free(
	struct mod_sound *sound)
{
	long permutation_index;

	for (permutation_index = 0; permutation_index < sound->permutation_count; permutation_index++)
	{
		if (sound->permutations[permutation_index].samples.address)
			free(xbox_pointer(sound->permutations[permutation_index].samples.address));
	}
	/* (the game's free, debug_free, does not take NULL) */
	if (sound->permutations)
		free(sound->permutations);
	if (sound->ranges)
		free(sound->ranges);
	if (sound->file)
		free(sound->file);
	free(sound);

	return;
}

/* the defaults of a class for a sound's distances, which a map's build
fills in for none (Invader's, as tool.exe's) */
static void class_distances(
	short sound_class,
	real *minimum,
	real *maximum)
{
	switch (sound_class)
	{
	case _class_device_machinery: case _class_device_force_field: case _class_ambient_machinery:
	case _class_ambient_nature: case _class_device_door: case _class_music: case _class_device_nature:
		*minimum = 0.9f; *maximum = 5.f;
		break;
	case _class_weapon_empty: case _class_weapon_idle: case _class_weapon_ready:
	case _class_weapon_reload: case _class_weapon_charge: case _class_weapon_overheat:
		*minimum = 1.f; *maximum = 9.f;
		break;
	case _class_scripted_dialog_other: case _class_scripted_dialog_player: case _class_game_event:
	case _class_unit_dialog: case _class_scripted_dialog_force_unspatialized:
		*minimum = 3.f; *maximum = 20.f;
		break;
	case _class_first_person_damage: case _class_object_impacts: case _class_ambient_computers:
	case _class_particle_impacts: case _class_device_computers: case _class_slow_particle_impacts:
		*minimum = 0.5f; *maximum = 3.f;
		break;
	case _class_vehicle_engine: case _class_projectile_impact: case _class_vehicle_collision:
		*minimum = 1.4f; *maximum = 8.f;
		break;
	case _class_weapon_fire:
		*minimum = 4.f; *maximum = 70.f;
		break;
	case _class_scripted_effect:
		*minimum = 2.f; *maximum = 5.f;
		break;
	case _class_projectile_detonation:
		*minimum = 8.f; *maximum = 120.f;
		break;
	case _class_unit_footsteps:
		*minimum = 0.9f; *maximum = 10.f;
		break;
	default:
		*minimum = 0.f; *maximum = 0.f;
		break;
	}

	return;
}

/* the defaults a map's build fills in for none (Invader's, as tool.exe's) */
static void definition_defaults(
	struct sound_definition *definition)
{
	real minimum_distance;
	real maximum_distance;

	if (definition->zero_skip_fraction_modifier == 0.f && definition->one_skip_fraction_modifier == 0.f)
	{
		definition->zero_skip_fraction_modifier = 1.f;
		definition->one_skip_fraction_modifier = 1.f;
	}
	if (definition->random_pitch_bounds.lower == 0.f)
		definition->random_pitch_bounds.lower = 1.f;
	if (definition->random_pitch_bounds.upper == 0.f)
		definition->random_pitch_bounds.upper = 1.f;
	if (definition->zero_gain_modifier == 0.f && definition->one_gain_modifier == 0.f)
	{
		definition->one_gain_modifier = 1.f;
		switch (definition->sound_class)
		{
		case _class_object_impacts: case _class_particle_impacts: case _class_slow_particle_impacts:
		case _class_unit_dialog: case _class_music: case _class_ambient_nature: case _class_ambient_machinery:
		case _class_ambient_computers: case _class_scripted_dialog_player: case _class_scripted_dialog_other:
		case _class_scripted_dialog_force_unspatialized: case _class_scripted_effect:
			definition->zero_gain_modifier = 0.f;
			break;
		default:
			definition->zero_gain_modifier = 1.f;
			break;
		}
	}
	if (definition->zero_pitch_modifier == 0.f && definition->one_pitch_modifier == 0.f)
	{
		definition->zero_pitch_modifier = 1.f;
		definition->one_pitch_modifier = 1.f;
	}
	class_distances(definition->sound_class, &minimum_distance, &maximum_distance);
	if (definition->minimum_distance == 0.f)
		definition->minimum_distance = minimum_distance;
	if (definition->maximum_distance == 0.f)
		definition->maximum_distance = maximum_distance;
	/* (a map holds the bend a tick, the file a second) */
	definition->maximum_bend_per_second = definition->maximum_bend_per_second > 0.f ?
		(real)pow(definition->maximum_bend_per_second, 1.0 / 30.0) : 0.f;

	return;
}

/* Tool's measure of a permutation of `size` bytes in `compression` (and,
for Ogg Vorbis, of `buffer_size` decoded), in milliseconds (Invader's
SoundPermutation length, as tool.exe's) */
static real permutation_length(
	struct sound_definition const *definition,
	struct sound_pitch_range const *range,
	short compression,
	unsigned long size,
	unsigned long buffer_size,
	long rate)
{
	real channel_modifier = definition->encoding == 0 ? 1.f : 0.5f;
	real samples;
	real format_modifier;
	real slowest = MIN(definition->random_pitch_bounds.lower, definition->random_pitch_bounds.upper) *
		MIN(definition->zero_pitch_modifier, definition->one_pitch_modifier);

	switch (compression)
	{
	case SOUND_COMPRESSION_NONE:
		samples = (real)size;
		format_modifier = 0.5f;
		break;
	case SOUND_COMPRESSION_OGG_VORBIS:
		samples = (real)buffer_size / 4.f;
		format_modifier = 2.2f;
		break;
	default:
		samples = (real)size;
		format_modifier = 2.f;
		break;
	}

	return samples * 1000.f * channel_modifier * format_modifier * range->natural_pitch / ((real)rate * slowest);
}

/* The permutation's samples `data` (`size` bytes of `compression`,
`channels` channels at `rate`) as this build plays them at `encoded_rate`:
Xbox ADPCM as it is, 16-bit PCM in the host's order (the file's is
big-endian), Ogg Vorbis decoded to PCM (content_vorbis.c), at half or twice the
rate brought to it. A buffer of the game's allocator of *made_bytes, its
compression in *made_compression; NULL with *reason when they cannot be. */
static byte *samples_make(
	byte const *data,
	unsigned long size,
	short compression,
	long channels,
	long rate,
	long encoded_rate,
	unsigned long *made_bytes,
	short *made_compression,
	char const **reason)
{
	short *made;
	unsigned long frames;

	*made_bytes = 0;
	*made_compression = SOUND_COMPRESSION_NONE;
	if (compression == SOUND_COMPRESSION_XBOX_ADPCM)
	{
		byte *copy;

		if (rate != encoded_rate)
		{
			*reason = "a mono Xbox ADPCM permutation at 44 kHz, which the Xbox's channels do not play";
			return NULL;
		}
		copy = malloc(size);
		if (!copy)
		{
			*reason = "out of memory";
			return NULL;
		}
		memcpy(copy, data, size);
		*made_bytes = size;
		*made_compression = SOUND_COMPRESSION_XBOX_ADPCM;
		return copy;
	}
	if (compression == SOUND_COMPRESSION_NONE)
	{
		unsigned long index;

		frames = size / (2 * (unsigned long)channels);
		if (frames == 0 || size > 0x7fffffff)
		{
			*reason = "a permutation's PCM samples are not whole frames";
			return NULL;
		}
		made = malloc(size);
		if (!made)
		{
			*reason = "out of memory";
			return NULL;
		}
		for (index = 0; index < size / 2; index++)
			made[index] = (short)(((unsigned)data[index * 2] << 8) | data[index * 2 + 1]);
		/* (mono at 44 kHz comes down to the 22 kHz the Xbox's channels take,
		through content_vorbis.c's half-band low pass, in place) */
		if (rate != encoded_rate)
		{
			int halved;

			if (rate != encoded_rate * 2)
			{
				free(made);
				*reason = "a permutation's rate is neither the sound's nor twice it";
				return NULL;
			}
			halved = ce_vorbis_resample(&made, (int)frames, (int)channels, (int)rate, (int)encoded_rate);
			if (halved <= 0)
			{
				free(made);
				*reason = "a permutation's PCM samples are not whole frames";
				return NULL;
			}
			frames = (unsigned long)halved;
		}
	}
	else
	{
		/* (content_vorbis.c allocates with the C library's malloc, not the game's:
		its samples are copied into the game's memory and freed with
		ce_vorbis_free, on every path) */
		short *decoded = NULL;
		int decoded_channels = 0;
		int decoded_rate = (int)rate;
		int decoded_frames;

		if (size > 0x7fffffff)
		{
			*reason = "a permutation's Ogg Vorbis is too large";
			return NULL;
		}
		decoded_frames = ce_vorbis_decode(data, (int)size, &decoded_channels, &decoded_rate, &decoded);
		if (decoded_frames <= 0 || !decoded)
		{
			if (decoded)
				ce_vorbis_free(decoded);
			*reason = "a permutation's Ogg Vorbis cannot be decoded";
			return NULL;
		}
		if (decoded_channels != channels)
		{
			ce_vorbis_free(decoded);
			*reason = "a permutation's Ogg Vorbis has not the sound's channels";
			return NULL;
		}
		if (decoded_rate != encoded_rate)
		{
			int resampled = ce_vorbis_resample(&decoded, decoded_frames, (int)channels, decoded_rate, (int)encoded_rate);

			if (resampled <= 0)
			{
				ce_vorbis_free(decoded);
				*reason = "a permutation's rate is neither the sound's nor half or twice it";
				return NULL;
			}
			decoded_frames = resampled;
		}
		frames = (unsigned long)decoded_frames;
		if (frames > MAXIMUM_SOUND_DATA_SIZE / (2 * (unsigned long)channels))
		{
			ce_vorbis_free(decoded);
			*reason = "a permutation is longer than a sound cache block takes";
			return NULL;
		}
		made = malloc(frames * 2 * (unsigned long)channels);
		if (!made)
		{
			ce_vorbis_free(decoded);
			*reason = "out of memory";
			return NULL;
		}
		memcpy(made, decoded, frames * 2 * (unsigned long)channels);
		ce_vorbis_free(decoded);
	}
	*made_bytes = frames * 2 * (unsigned long)channels;
	*made_compression = SOUND_COMPRESSION_NONE;
	return (byte *)made;
}

/* The sound the tag file `file` makes for the map's sound tag
`tag_index`, or NULL with *reason saying why not. */
static struct mod_sound *mod_sound_new(
	long tag_index,
	byte *file,
	unsigned long file_size,
	char const **reason)
{
	struct mod_sound *sound;
	struct sound_definition *definition;
	byte const *root = file + MOD_TAG_FILE_HEADER_SIZE;
	unsigned long cursor = MOD_TAG_FILE_HEADER_SIZE + SOUND_SIZE;
	unsigned long range_count;
	unsigned long promotion_length;
	unsigned long range_index;
	long permutation_total = 0;
	boolean linked;
	long rate;
	long encoded_rate;
	long channels;
	real longest = 0.f;

	*reason = "not a sound tag file of this version";
	if (file_size < MOD_TAG_FILE_HEADER_SIZE + SOUND_SIZE ||
		!mods_tag_file_header_valid(file, SOUND_DEFINITION_TAG, SOUND_DEFINITION_VERSION))
	{
		return NULL;
	}
	sound = malloc(sizeof(*sound));
	if (!sound)
	{
		*reason = "out of memory";
		return NULL;
	}
	memset(sound, 0, sizeof(*sound));
	sound->tag_index = tag_index;
	definition = &sound->definition;

	/* the sound's values */
#define SOUND_SHORT(field) definition->field = mods_read_short(root + offsetof(struct sound_definition, field))
#define SOUND_REAL(field) definition->field = mods_read_real(root + offsetof(struct sound_definition, field))
	definition->flags = mods_read_be32(root + offsetof(struct sound_definition, flags));
	SOUND_SHORT(sound_class);
	SOUND_SHORT(sample_rate);
	SOUND_SHORT(encoding);
	SOUND_SHORT(compression);
	SOUND_SHORT(promotion_count);
	SOUND_REAL(minimum_distance);
	SOUND_REAL(maximum_distance);
	SOUND_REAL(skip_fraction);
	SOUND_REAL(random_pitch_bounds.lower);
	SOUND_REAL(random_pitch_bounds.upper);
	SOUND_REAL(inner_cone_angle);
	SOUND_REAL(outer_cone_angle);
	SOUND_REAL(outer_cone_gain);
	SOUND_REAL(gain_modifier);
	SOUND_REAL(maximum_bend_per_second);
	SOUND_REAL(zero_skip_fraction_modifier);
	SOUND_REAL(zero_gain_modifier);
	SOUND_REAL(zero_pitch_modifier);
	SOUND_REAL(one_skip_fraction_modifier);
	SOUND_REAL(one_gain_modifier);
	SOUND_REAL(one_pitch_modifier);
#undef SOUND_SHORT
#undef SOUND_REAL
	*reason = "a value of the sound is out of range";
	if (definition->sound_class < 0 || definition->sound_class >= NUMBER_OF_SOUND_CLASSES ||
		(definition->sample_rate != 0 && definition->sample_rate != 1) ||
		(definition->encoding != 0 && definition->encoding != 1) ||
		definition->promotion_count < 0 ||
		!mods_finite_real(definition->minimum_distance) || !mods_finite_real(definition->maximum_distance) ||
		definition->minimum_distance < 0.f || definition->maximum_distance < 0.f ||
		!mods_finite_real(definition->skip_fraction) ||
		!mods_finite_real(definition->random_pitch_bounds.lower) || !mods_finite_real(definition->random_pitch_bounds.upper) ||
		definition->random_pitch_bounds.lower < 0.f || definition->random_pitch_bounds.upper < 0.f ||
		!mods_finite_real(definition->inner_cone_angle) || !mods_finite_real(definition->outer_cone_angle) ||
		!mods_finite_real(definition->outer_cone_gain) || !mods_finite_real(definition->gain_modifier) ||
		!mods_finite_real(definition->maximum_bend_per_second) || definition->maximum_bend_per_second < 0.f ||
		!mods_finite_real(definition->zero_skip_fraction_modifier) || !mods_finite_real(definition->one_skip_fraction_modifier) ||
		!mods_finite_real(definition->zero_gain_modifier) || !mods_finite_real(definition->one_gain_modifier) ||
		!mods_finite_real(definition->zero_pitch_modifier) || !mods_finite_real(definition->one_pitch_modifier) ||
		definition->zero_pitch_modifier < 0.f || definition->one_pitch_modifier < 0.f)
	{
		goto refused;
	}
	*reason = "its samples are IMA ADPCM, which this build does not decode";
	if (definition->compression != SOUND_COMPRESSION_NONE &&
		definition->compression != SOUND_COMPRESSION_XBOX_ADPCM &&
		definition->compression != SOUND_COMPRESSION_OGG_VORBIS)
	{
		goto refused;
	}
	definition_defaults(definition);
	*reason = "a value of the sound is out of Tool's range";
	if (!mods_finite_real(definition->maximum_bend_per_second) ||
		definition->random_pitch_bounds.lower < MINIMUM_PITCH || definition->random_pitch_bounds.lower > MAXIMUM_PITCH ||
		definition->random_pitch_bounds.upper < MINIMUM_PITCH || definition->random_pitch_bounds.upper > MAXIMUM_PITCH ||
		definition->zero_pitch_modifier < MINIMUM_PITCH || definition->zero_pitch_modifier > MAXIMUM_PITCH ||
		definition->one_pitch_modifier < MINIMUM_PITCH || definition->one_pitch_modifier > MAXIMUM_PITCH ||
		definition->zero_gain_modifier < 0.f || definition->zero_gain_modifier > MAXIMUM_GAIN ||
		definition->one_gain_modifier < 0.f || definition->one_gain_modifier > MAXIMUM_GAIN ||
		definition->gain_modifier < -MAXIMUM_GAIN || definition->gain_modifier > MAXIMUM_GAIN ||
		definition->skip_fraction < 0.f || definition->skip_fraction > 1.f ||
		definition->zero_skip_fraction_modifier < 0.f || definition->zero_skip_fraction_modifier > MAXIMUM_GAIN ||
		definition->one_skip_fraction_modifier < 0.f || definition->one_skip_fraction_modifier > MAXIMUM_GAIN ||
		definition->maximum_distance > 100000.f || definition->minimum_distance > definition->maximum_distance ||
		definition->maximum_bend_per_second > MAXIMUM_PITCH)
	{
		goto refused;
	}
	linked = TEST_FLAG(definition->flags, _sound_definition_linked_permutations_bit);
	channels = definition->encoding == 0 ? 1 : 2;
	rate = definition->sample_rate == 0 ? 22050 : 44100;
	/* (what this build plays: mono at 22 kHz, stereo at either) */
	encoded_rate = channels == 1 ? 22050 : rate;

	/* the promotion sound: one of the map's, or none */
	promotion_length = mods_read_be32(root + offsetof(struct sound_definition, promotion_sound.name_length));
	definition->promotion_sound.group_tag = SOUND_DEFINITION_TAG;
	definition->promotion_sound.index = NONE;
	definition->promotion_sound.name = XBOX_NULL;
	definition->promotion_sound.name_length = 0;
	if (promotion_length)
	{
		char promotion[256];
		long promotion_index;

		*reason = "the promotion sound's name is not in the file";
		if (promotion_length >= sizeof(promotion) || !mods_in_file(cursor, promotion_length + 1, file_size) ||
			file[cursor + promotion_length] != 0 || memchr(file + cursor, 0, promotion_length))
		{
			goto refused;
		}
		memcpy(promotion, file + cursor, promotion_length + 1);
		cursor += promotion_length + 1;
		promotion_index = tag_loaded(SOUND_DEFINITION_TAG, promotion);
		if (promotion_index != NONE)
		{
			definition->promotion_sound.index = promotion_index;
			definition->promotion_sound.name = xbox_address(tag_get_name(promotion_index));
			definition->promotion_sound.name_length = (long)strlen(tag_get_name(promotion_index));
		}
	}

	/* the pitch ranges, then each one's permutations and their data */
	range_count = mods_read_be32(root + offsetof(struct sound_definition, pitch_ranges.count));
	*reason = "its pitch ranges are not in the file";
	if (range_count < 1 || range_count > MAXIMUM_PITCH_RANGES_PER_SOUND ||
		!mods_in_file(cursor, range_count * PITCH_RANGE_SIZE, file_size))
	{
		goto refused;
	}
	for (range_index = 0; range_index < range_count; range_index++)
	{
		/* (no more than a range takes: a larger count is refused below) */
		permutation_total += (long)MIN(mods_read_be32(file + cursor + range_index * PITCH_RANGE_SIZE +
			offsetof(struct sound_pitch_range, permutations.count)), MAXIMUM_PERMUTATIONS_PER_PITCH_RANGE);
	}
	sound->ranges = malloc(range_count * sizeof(*sound->ranges));
	sound->permutations = malloc((size_t)MAX(permutation_total, 1) * sizeof(*sound->permutations));
	*reason = "out of memory";
	if (!sound->ranges || !sound->permutations)
	{
		goto refused;
	}
	memset(sound->ranges, 0, range_count * sizeof(*sound->ranges));
	memset(sound->permutations, 0, (size_t)MAX(permutation_total, 1) * sizeof(*sound->permutations));
	{
		byte const *ranges = file + cursor;

		cursor += range_count * PITCH_RANGE_SIZE;
		for (range_index = 0; range_index < range_count; range_index++)
		{
			byte const *range_bytes = ranges + range_index * PITCH_RANGE_SIZE;
			struct sound_pitch_range *range = &sound->ranges[range_index];
			unsigned long count = mods_read_be32(range_bytes + offsetof(struct sound_pitch_range, permutations.count));
			struct sound_permutation *permutations = sound->permutations + sound->permutation_count;
			byte const *permutation_bytes = file + cursor;
			unsigned long permutation_index;
			real *lengths;

			*reason = count < 1 ? "a pitch range has no permutations (an empty sound)" :
				"a pitch range's permutations are not in the file";
			if (count < 1 || count > MAXIMUM_PERMUTATIONS_PER_PITCH_RANGE ||
				!mods_in_file(cursor, count * PERMUTATION_SIZE, file_size))
			{
				goto refused;
			}
			cursor += count * PERMUTATION_SIZE;
			memcpy(range->name, range_bytes, sizeof(range->name));
			range->name[sizeof(range->name) - 1] = 0;
			range->natural_pitch = mods_read_real(range_bytes + offsetof(struct sound_pitch_range, natural_pitch));
			range->bend_bounds.lower = mods_read_real(range_bytes + offsetof(struct sound_pitch_range, bend_bounds.lower));
			range->bend_bounds.upper = mods_read_real(range_bytes + offsetof(struct sound_pitch_range, bend_bounds.upper));
			range->actual_permutation_count = linked ?
				mods_read_short(range_bytes + offsetof(struct sound_pitch_range, actual_permutation_count)) : (short)count;
			*reason = "a value of a pitch range is out of range";
			if (!mods_finite_real(range->natural_pitch) || !mods_finite_real(range->bend_bounds.lower) ||
				!mods_finite_real(range->bend_bounds.upper) ||
				range->actual_permutation_count < 1 ||
				range->actual_permutation_count > MAXIMUM_PERMUTATIONS_PER_RANDOM_PITCH_RANGE ||
				(unsigned long)range->actual_permutation_count > count)
			{
				goto refused;
			}
			/* (as a map's build makes them) */
			if (range->natural_pitch == 0.f)
				range->natural_pitch = 1.f;
			range->bend_bounds.lower = MIN(range->bend_bounds.lower, range->natural_pitch);
			range->bend_bounds.upper = MAX(range->bend_bounds.upper, range->natural_pitch);
			*reason = "a pitch range's pitch is out of Tool's range";
			if (range->natural_pitch < MINIMUM_PITCH || range->natural_pitch > MAXIMUM_PITCH ||
				range->bend_bounds.lower < 0.f || range->bend_bounds.upper > MAXIMUM_PITCH)
			{
				goto refused;
			}
			range->playback_rate = 1.f / range->natural_pitch;
			range->played_permutation_mask = 0xFFFFFFFF;
			range->previous_permutation_index = NONE;
			range->forced_permutation_index = NONE;
			range->permutations.count = (long)count;
			range->permutations.address = xbox_address(permutations);
			range->permutations.definition = XBOX_NULL;

			/* each permutation, its samples made this build's */
			lengths = (real *)malloc(count * sizeof(real));
			if (!lengths)
			{
				*reason = "out of memory";
				goto refused;
			}
			for (permutation_index = 0; permutation_index < count; permutation_index++)
			{
				byte const *bytes = permutation_bytes + permutation_index * PERMUTATION_SIZE;
				struct sound_permutation *permutation = &permutations[permutation_index];
				unsigned long samples_size = mods_read_be32(bytes + offsetof(struct sound_permutation, samples.size));
				unsigned long mouth_size = mods_read_be32(bytes + offsetof(struct sound_permutation, mouth_data.size));
				unsigned long subtitle_size = mods_read_be32(bytes + offsetof(struct sound_permutation, subtitle_data.size));
				unsigned long buffer_size = mods_read_be32(bytes + offsetof(struct sound_permutation, sample_buffer_size));
				short compression = mods_read_short(bytes + offsetof(struct sound_permutation, compression));
				short next = mods_read_short(bytes + offsetof(struct sound_permutation, next_permutation_index));
				byte const *samples = file + cursor;
				unsigned long encoded_bytes = 0;
				short made_compression = SOUND_COMPRESSION_NONE;

				sound->permutation_count++;
				*reason = "a permutation's data is not in the file";
				if (samples_size == 0 || samples_size > MAXIMUM_MOD_TAG_FILE_SIZE ||
					mouth_size > MAXIMUM_SOUND_MOUTH_DATA_SIZE || subtitle_size > MAXIMUM_SOUND_SUBTITLE_DATA_SIZE ||
					!mods_in_file(cursor, samples_size, file_size) ||
					!mods_in_file(cursor + samples_size, mouth_size, file_size) ||
					!mods_in_file(cursor + samples_size + mouth_size, subtitle_size, file_size))
				{
					free(lengths);
					goto refused;
				}
				*reason = "a permutation's values are out of range";
				memcpy(permutation->name, bytes, sizeof(permutation->name));
				permutation->name[sizeof(permutation->name) - 1] = 0;
				permutation->skip_fraction = mods_read_real(bytes + offsetof(struct sound_permutation, skip_fraction));
				permutation->gain = mods_read_real(bytes + offsetof(struct sound_permutation, gain));
				if (compression != definition->compression ||
					!mods_finite_real(permutation->skip_fraction) || !mods_finite_real(permutation->gain) ||
					permutation->skip_fraction < 0.f || permutation->skip_fraction > 1.f ||
					permutation->gain < 0.f || permutation->gain > MAXIMUM_GAIN ||
					(linked && next != NONE && (next < 0 || (unsigned long)next >= count)) ||
					(compression == SOUND_COMPRESSION_XBOX_ADPCM && samples_size % (ADPCM_BLOCK_BYTES * channels)) ||
					(compression == SOUND_COMPRESSION_NONE && samples_size % (2 * channels)))
				{
					free(lengths);
					goto refused;
				}
				permutation->next_permutation_index = linked ? next : NONE;
				lengths[permutation_index] = permutation_length(definition, range, compression,
					samples_size, buffer_size, rate);

				/* the samples, made what this build plays */
				{
					byte *made = samples_make(samples, samples_size, compression, channels, rate, encoded_rate,
						&encoded_bytes, &made_compression, reason);

					if (!made)
					{
						free(lengths);
						goto refused;
					}
					if (encoded_bytes > MAXIMUM_SOUND_DATA_SIZE || encoded_bytes > SOUND_CACHE_SIZE)
					{
						*reason = "a permutation is longer than a sound cache block takes";
						free(made);
						free(lengths);
						goto refused;
					}
					permutation->samples.address = xbox_address(made);
				}
				permutation->samples.size = (long)encoded_bytes;
				permutation->samples.file_offset = 0;
				permutation->compression = made_compression;
				permutation->sample_buffer_size = 0;
				sound->kept_bytes += encoded_bytes;
				cursor += samples_size;
				/* (the mouth and subtitle data stay in the file kept) */
				permutation->mouth_data.size = (long)mouth_size;
				permutation->mouth_data.address = mouth_size ? xbox_address(file + cursor) : XBOX_NULL;
				cursor += mouth_size;
				permutation->subtitle_data.size = (long)subtitle_size;
				permutation->subtitle_data.address = subtitle_size ? xbox_address(file + cursor) : XBOX_NULL;
				cursor += subtitle_size;
				/* the sound cache's (xbox_sound_cache.c: block, address, tag) */
				permutation->unknown0 = NONE;
				permutation->unknown1 = 0;
				permutation->unknown2 = (unsigned long)tag_index;
				permutation->unknown3 = (unsigned long)tag_index;
			}

			/* a map's build's gains, and the longest the range plays: a
			permutation, or a chain of them that must end */
			for (permutation_index = 0; permutation_index < (unsigned long)range->actual_permutation_count; permutation_index++)
			{
				struct sound_permutation *first = &permutations[permutation_index];
				short link = first->next_permutation_index;
				real length = lengths[permutation_index];
				unsigned long steps = 0;

				if (first->gain == 0.f)
					first->gain = 1.f;
				while (link != NONE)
				{
					if (++steps > count)
					{
						*reason = "a chain of permutations never ends";
						free(lengths);
						goto refused;
					}
					permutations[link].gain = first->gain;
					permutations[link].skip_fraction = 0.f;
					length += lengths[link];
					link = permutations[link].next_permutation_index;
				}
				longest = MAX(longest, length);
			}
			if (!linked)
			{
				for (permutation_index = 0; permutation_index < count; permutation_index++)
				{
					longest = MAX(longest, lengths[permutation_index]);
				}
			}
			free(lengths);
		}
	}
	*reason = "the file goes on past its last permutation";
	if (cursor != file_size || !(longest < 2147483647.f))
	{
		goto refused;
	}

	definition->longest_permutation_length = (long)longest;
	/* (every permutation's: Xbox ADPCM stays, the rest is PCM now) */
	definition->compression = definition->compression == SOUND_COMPRESSION_XBOX_ADPCM ?
		SOUND_COMPRESSION_XBOX_ADPCM : SOUND_COMPRESSION_NONE;
	definition->sample_rate = encoded_rate == 44100 ? 1 : 0;
	definition->pitch_ranges.count = (long)range_count;
	definition->pitch_ranges.address = xbox_address(sound->ranges);
	sound->file = file;
	sound->file_size = file_size;
	sound->kept_bytes += file_size;

	return sound;

refused:
	mod_sound_free(sound);

	return NULL;
}

/* Gives `definition` the values `from` has of a sound tag, keeping what
the game counts as it plays the sound (from promotion_counter on). */
static void definition_set(
	struct sound_definition *definition,
	struct sound_definition const *from)
{
	memcpy(definition, from, offsetof(struct sound_definition, promotion_counter));
	definition->pitch_ranges = from->pitch_ranges;

	return;
}

/* Lets go of the sounds not in use: none of an override's, and none that
holds a sound cache block (the cache's blocks point at their permutations). */
static void sounds_let_go(
	boolean all)
{
	struct mod_sound **reference = &mod_sounds_globals.sounds;

	while (*reference)
	{
		struct mod_sound *sound = *reference;
		boolean in_use = FALSE;
		long index;

		if (!all)
		{
			struct mod_sound_override const *override =
				&mod_sounds_globals.overrides[DATUM_INDEX_TO_ABSOLUTE_INDEX(sound->tag_index)];

			in_use = override->sound == sound;
			for (index = 0; !in_use && index < sound->permutation_count; index++)
			{
				in_use = (long)sound->permutations[index].unknown0 != NONE;
			}
		}
		if (in_use)
		{
			reference = &sound->next;
		}
		else
		{
			*reference = sound->next;
			mods_memory_give(sound->kept_bytes);
			mod_sound_free(sound);
		}
	}

	return;
}

/* the override of the sound tag `tag_index` */
static struct mod_sound_override *override_get(
	long tag_index)
{
	long absolute_index = DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_index);

	return absolute_index >= 0 && absolute_index < mod_sounds_globals.override_count ?
		&mod_sounds_globals.overrides[absolute_index] : NULL;
}

/* Makes the table of overrides, one for each of the map's tags up to its
last sound tag; FALSE when it cannot be. */
static boolean overrides_new(
	void)
{
	struct tag_iterator iterator;
	long tag_index;
	long count = 0;

	if (mod_sounds_globals.overrides)
	{
		return TRUE;
	}
	tag_iterator_new(&iterator, SOUND_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		count = MAX(count, DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_index) + 1);
	}
	if (count <= 0 || !(mod_sounds_globals.overrides = malloc((size_t)count * sizeof(struct mod_sound_override))))
	{
		return FALSE;
	}
	memset(mod_sounds_globals.overrides, 0, (size_t)count * sizeof(struct mod_sound_override));
	mod_sounds_globals.override_count = count;

	return TRUE;
}

/* ---------- public code */

long mod_sounds_update(
	boolean remove_all,
	boolean at_load)
{
	struct tag_iterator iterator;
	long tag_index;
	struct mod_sound *made = NULL;
	long loaded_count = 0;
	long removed_count = 0;
	long refused_count = 0;
	long played_count = 0;
	boolean stopped = FALSE;

	if (!mods_map_loaded() || !overrides_new())
	{
		return 0;
	}

	/* what each file makes, before anything is changed */
	tag_iterator_new(&iterator, SOUND_DEFINITION_TAG);
	while ((tag_index = tag_iterator_next(&iterator)) != NONE)
	{
		struct mod_sound_override *override = override_get(tag_index);
		long file_index = remove_all ? NONE : mods_tag_file_find(tag_index, TAG_FILE_EXTENSION);
		byte *file = NULL;
		unsigned long file_size = 0;
		char const *reason = NULL;

		if (!override)
		{
			continue;
		}
		if (file_index != NONE)
		{
			file = mods_tag_file_read(file_index, &file_size, &reason);
			if (!file)
			{
				error(_error_silent, "mods: %s left out: %s", port_mods_file_path(file_index), reason);
				console_warning("mods: %s.sound of %s left out: %s", tag_get_name(tag_index),
					port_mods_file_mod(file_index), reason);
				refused_count++;
				continue;
			}
		}
		if (file && override->sound && override->sound->file_size == file_size &&
			!memcmp(override->sound->file, file, file_size))
		{
			/* (unchanged) */
			free(file);
			continue;
		}
		if (file)
		{
			/* (refused before its samples are decoded when the file alone
			is more than the mods may keep) */
			struct mod_sound *sound = mods_memory_left() < file_size ? NULL :
				mod_sound_new(tag_index, file, file_size, &reason);

			if (!sound && mods_memory_left() < file_size)
			{
				reason = "the mods' tags already hold too much memory";
			}
			if (sound && !mods_memory_take(sound->kept_bytes))
			{
				reason = "the mods' tags already hold too much memory";
				sound->file = NULL;
				mod_sound_free(sound);
				sound = NULL;
			}
			if (!sound)
			{
				/* (one refused leaves what was played before) */
				error(_error_silent, "mods: %s left out: %s", port_mods_file_path(file_index), reason);
				console_warning("mods: %s.sound of %s left out: %s", tag_get_name(tag_index),
					port_mods_file_mod(file_index), reason);
				free(file);
				refused_count++;
				continue;
			}
			sound->next = made;
			made = sound;
		}
		else if (!override->sound)
		{
			continue;
		}

		/* a change: nothing plays while it is made */
		if (!stopped && !at_load)
		{
			sound_stop_all();
			sound_cache_flush();
			stopped = TRUE;
		}
		if (override->sound)
		{
			definition_set(sound_definition_get(tag_index), &override->map_definition);
			override->sound = NULL;
			if (!file)
				removed_count++;
		}
		if (file)
		{
			struct sound_definition *definition = sound_definition_get(tag_index);

			memcpy(&override->map_definition, definition, sizeof(*definition));
			definition_set(definition, &made->definition);
			override->sound = made;
			loaded_count++;
		}
	}

	/* the sounds made join those kept, and those no longer played go */
	while (made)
	{
		struct mod_sound *next = made->next;

		made->next = mod_sounds_globals.sounds;
		mod_sounds_globals.sounds = made;
		made = next;
	}
	sounds_let_go(FALSE);

	for (tag_index = 0; tag_index < mod_sounds_globals.override_count; tag_index++)
	{
		if (mod_sounds_globals.overrides[tag_index].sound)
			played_count++;
	}
	if (!at_load || loaded_count || refused_count)
	{
		error(_error_silent, "mods: %ld sounds from their files (%ld new), %ld given back, %ld left out",
			played_count, loaded_count, removed_count, refused_count);
		if (!at_load && mods_say())
		{
			console_printf(FALSE, "mods: %ld sounds from their files (%ld new), %ld given back, %ld left out",
				played_count, loaded_count, removed_count, refused_count);
		}
	}

	return played_count;
}

/* (once the sound cache is closed: no block holds a permutation) */
void mod_sounds_tags_unloaded(
	void)
{
	sounds_let_go(TRUE);
	if (mod_sounds_globals.overrides)
		free(mod_sounds_globals.overrides);
	memset(&mod_sounds_globals, 0, sizeof(mod_sounds_globals));

	return;
}

boolean mod_sounds_read(
	struct sound_permutation const *permutation,
	void *buffer)
{
	struct mod_sound const *sound;

	for (sound = mod_sounds_globals.sounds; sound; sound = sound->next)
	{
		if (permutation >= sound->permutations && permutation < sound->permutations + sound->permutation_count)
		{
			memcpy(buffer, xbox_pointer(permutation->samples.address), (size_t)permutation->samples.size);
			return TRUE;
		}
	}

	return FALSE;
}

#endif /* HALO_MODS */
