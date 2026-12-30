/*
H3_SOUND.C

Halo 3's own sounds in a Halo 3 level played by this engine, from the
player's Xbox 360 maps (h3_x360.h): as Halo 2's (h2_sound.c), the level's
stand-in sounds - the Custom Edition ones of the kit the level carries - named
in the table below are given Halo 3's permutations, and the sound cache makes
their Xbox ADPCM as it loads them (source/cache/xbox_sound_cache.c's two
HALO2() lines: h2_sound_cache_bytes and h2_sound_cache_load, which hand a
Halo 3 permutation to h3_sound_cache_load).

What is reused: h2_sound.c's way in (a permutation marked with
H2_SOUND_PERMUTATION_COMPRESSION, its made bytes in sample_buffer_size) and
its sound cache hooks; xbox_adpcm_encoder.c (Ark's) for the rate and the
encoding; h3_cache.c's resources and page reads.

What the 360's sound is (the retail maps, a local extractor checked with
FFmpeg; Assembly's Halo 3 ugh! plugin and Blamite's SoundPitchRange.cs for
the names and the packed counts): every codec of the gestalt is XMA v2
(compression 7) at 44.1 kHz, mono or stereo. A snd! tag (MCC's layout, as
translated): its pitch range count at 3, its codec at 4, its first pitch
range at 6, its resource at 0x18. The gestalt (MCC's layout): codecs at 4
(3 bytes: rate, encoding, compression), pitch ranges at 0x40 (0xC: at 8 the
first permutation in the low 20 bits, the count in the 6 above), permutations
at 0x4C (0x14: the sample count at 4, the first chunk at 8, the chunk count
at 0xC), chunks at 0xA4 (0x20: the offset in the sound's resource data at 0,
the size in the low 26 bits of 4). A permutation's chunks are XMA2 packets
of 2048 bytes, one stream (mono or two channels) - decoded by FFmpeg's xma2
decoder (wmapro), given the XMA2WAVEFORMATEX it wants.

A build with no FFmpeg (the Vita) plays a level's sounds from its sound
pack, made on the PC from the same map (../halo3/h3_sound_pack.h): h3_sound1
plays Halo 3's own from it, and the engine loops' rows below are made from
its Xbox ADPCM as they load. A level without one keeps its stand-ins.
HALO_H3_SOUND_PACK_WRITE=PATH (the PC's --make-vita-maps): the level's
(HALO_H3_SOUND_PACK_LEVEL's) pack written there, what it holds written to
HALO_H3_SOUND_PACK_RESULT, and the program ends.

HALO_H3_SOUND=0: the stand-ins as before.
*/

#include "cseries.h"
#include "tag_files/tag_groups.h"
#include "sound/sound_definitions.h"
#include "h3_cache.h"
#include "h3_sound.h"
#include "h2_sound.h"
#include "xbox_adpcm_encoder.h"
#include "h3_sound1.h"
#include "../halo3/h3_sound_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_BINK_FFMPEG)
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#endif

#undef malloc
#undef free
#undef realloc
#undef calloc
#include "h2_heap.h" /* (64-bit: the C heap in the Xbox address space) */
/* (the reads of the level's map through the sound's mirror: h3_sound_mirror.c) */
#include "../halo3/h3_sound_mirror.h"

void platform_log(char const *format, ...);
struct h3_cache *h3_level_map_open(char const *name, char *why, long why_size);
void h3_sound1_mirror_walk(void);
void h3_sound1_mirror_rebind(struct h3_cache *cache);

/* ---------- constants */

enum
{
	H3_SOUND_MAGIC = 0x68337370,          /* 'h3sp': a permutation's samples.pad */
	H3_SOUND_MAXIMUM = 4096,
	H3_SOUND_RANGE_PERMUTATIONS = 32,
	H3_SOUND_OUTPUT_RATE = 22050,
	UGH_CODECS = 0x4,
	UGH_PITCH_RANGES = 0x40,
	UGH_PERMUTATIONS = 0x4C,
	UGH_CHUNKS = 0xA4,
	XMA_PACKET = 2048,
};

/* the stand-ins and the Halo 3 sounds that replace them ('|' apart: their
first pitch ranges' permutations taken together) */
static struct
{
	char const *stand_in;
	char const *h3;
} const h3_sound_rows[] =
{
	{ "sound\\sfx\\weapons\\assault rifle\\fire", "weapons\\assault_rifle\\ar_fire" },
	{ "sound\\sfx\\weapons\\weapon_anims\\ar_reload", "weapons\\assault_rifle\\ar_reload" },
	{ "sound\\sfx\\weapons\\assault rifle\\weapon ready", "weapons\\assault_rifle\\ar_ready" },
	{ "sound\\sfx\\weapons\\weapon_anims\\ar_melee", "weapons\\assault_rifle\\ar_melee1|weapons\\assault_rifle\\ar_melee2" },
	{ "sound\\sfx\\weapons\\pistol\\fire", "weapons\\magnum\\magnum_fire" },
	{ "sound\\sfx\\weapons\\pistol\\dryfire", "weapons\\magnum\\magnum_dryfire" },
	{ "sound\\sfx\\weapons\\pistol\\eject", "weapons\\magnum\\magnum_eject" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\pistol_ammo", "weapons\\magnum\\magnum_ammo" },
	{ "sound\\sfx\\weapons\\shotgun\\fire", "weapons\\shotgun\\fire" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\shotgun_ammo", "weapons\\shotgun\\shotgun_ammo" },
	{ "sound\\sfx\\weapons\\sniper rifle\\fire", "weapons\\sniper_rifle\\sniper_fire_h3" },
	{ "sound\\sfx\\weapons\\sniper rifle\\sniper_2x_zoom", "weapons\\sniper_rifle\\zoom_in" },
	{ "sound\\sfx\\weapons\\sniper rifle\\sniper_10x_zoom", "weapons\\sniper_rifle\\zoom_in" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\sniper_ammo", "weapons\\sniper_rifle\\sniper_ammo" },
	{ "sound\\sfx\\weapons\\rocket launcher\\fire", "weapons\\rocket_launcher\\rocket_fire_h3" },
	{ "sound\\sfx\\weapons\\weapon_anims\\rocket_reload_f", "weapons\\rocket_launcher\\rocket_reload" },
	{ "sound\\sfx\\weapons\\weapon_anims\\rocket_reload_e", "weapons\\rocket_launcher\\rocket_reload" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\rocket_ammo", "weapons\\rocket_launcher\\rocket_ammo" },
	{ "sound\\sfx\\weapons\\needler\\fire", "weapons\\needler\\fire" },
	{ "sound\\sfx\\weapons\\needler\\dryfire", "weapons\\needler\\dryfire" },
	{ "sound\\sfx\\weapons\\needler\\expl", "weapons\\needler\\expl" },
	{ "sound\\sfx\\impulse\\impacts\\needler_super_expl", "weapons\\needler\\needler_super_expl" },
	{ "sound\\sfx\\weapons\\plasma rifle\\fire", "weapons\\plasma_rifle\\plas_rifle_fire" },
	{ "sound\\sfx\\weapons\\plasma rifle\\overheat", "weapons\\plasma_rifle\\plasrifle_overheat" },
	{ "sound\\sfx\\weapons\\plasma rifle\\chargefire", "weapons\\plasma_pistol\\chargefire" },
	{ "sound\\sfx\\weapons\\frag grenade\\throwgren", "weapons\\frag_grenade\\frag_throw" },
	{ "sound\\sfx\\weapons\\frag grenade\\expl", "weapons\\frag_grenade\\frag_expl" },
	{ "sound\\sfx\\weapons\\frag grenade\\bouncedirt", "weapons\\frag_grenade\\frag_bnc_dirt" },
	{ "sound\\sfx\\weapons\\frag grenade\\bouncemetal", "weapons\\frag_grenade\\frag_bnc_metal" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\grenade_ammo", "weapons\\frag_grenade\\frag_ammo" },
	{ "sound\\sfx\\weapons\\plasma grenade\\plasmagrenexpl", "weapons\\plasma_grenade\\plasma_expl_h3" },
	{ "sound\\sfx\\weapons\\weapon_pickup_ammo\\grenade_plas_ammo", "weapons\\plasma_grenade\\grenade_plas_ammo" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\dirt\\walk", "characters\\footsteps\\chief\\dirt\\walk" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\dirt\\run", "characters\\footsteps\\chief\\dirt\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\dirt\\shuffle", "characters\\footsteps\\chief\\dirt\\shuffle" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\dirt\\jump", "characters\\footsteps\\chief\\dirt\\jump" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\gravel\\walk", "characters\\footsteps\\chief\\gravel\\walk" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\gravel\\run", "characters\\footsteps\\chief\\gravel\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\gravel\\jump", "characters\\footsteps\\chief\\gravel\\jump" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grtcement\\walk", "characters\\footsteps\\chief\\concrete_h3\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grtcement\\run", "characters\\footsteps\\chief\\concrete_h3\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grtcement\\shuffle", "characters\\footsteps\\chief\\concrete_h3\\shuf" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grtcement\\jump", "characters\\footsteps\\chief\\concrete_h3\\jump" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grating\\walk", "characters\\footsteps\\chief\\grating\\walk" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\grating\\run", "characters\\footsteps\\chief\\grating\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\wood\\walk", "characters\\footsteps\\chief\\organic_wood\\run" },
	{ "sound\\sfx\\impulse\\footsteps\\cyborg\\wood\\run", "characters\\footsteps\\chief\\organic_wood\\run" },
	/* vehicles' engines (the first pitch range: the engine loops' ranges are speeds) */
	{ "sound\\sfx\\vehicles\\warthog_engine_start", "vehicles\\warthog\\new_warthog_left\\track1\\in" },
	{ "sound\\sfx\\vehicles\\warthog_engine", "vehicles\\warthog\\new_warthog_left\\track1\\loop" },
	{ "sound\\sfx\\vehicles\\warthog_engine_stop", "vehicles\\warthog\\new_warthog_left\\track1\\out" },
	{ "sound\\sfx\\vehicles\\warthog_7_in", "vehicles\\warthog\\new_warthog_right\\track1\\in" },
	{ "sound\\sfx\\vehicles\\warthog_7_engine", "vehicles\\warthog\\new_warthog_right\\track1\\loop" },
	{ "sound\\sfx\\vehicles\\warthog_7_out", "vehicles\\warthog\\new_warthog_right\\track1\\out" },
	{ "sound\\sfx\\vehicles\\warthog_engine5", "vehicles\\warthog\\new_warthog_left\\track1\\loop" },
	{ "sound\\sfx\\vehicles\\ghost_in", "vehicles\\ghost\\ghost_left\\track1\\in" },
	{ "sound\\sfx\\vehicles\\ghost_lp", "vehicles\\ghost\\ghost_left\\track1\\loop" },
	{ "sound\\sfx\\vehicles\\ghost_out", "vehicles\\ghost\\ghost_left\\track1\\out" },
	/* the interface: shields, pickups, the multiplayer game's */
	{ "sound\\sfx\\ui\\shield_hit", "game_sfx\\ui\\shield_hit" },
	{ "sound\\sfx\\ui\\shield_charge", "game_sfx\\ui\\shield_charge\\charge\\loop" },
	{ "sound\\sfx\\ui\\shield_low", "game_sfx\\ui\\shield_low\\low\\loop" },
	{ "sound\\sfx\\ui\\shield_depleted", "game_sfx\\ui\\shield_depleted\\deplete\\loop" },
	{ "sound\\sfx\\ui\\pickup_health", "game_sfx\\multiplayer\\pickup_health" },
	{ "sound\\sfx\\ui\\pickup_invis", "game_sfx\\multiplayer\\pickup_invis" },
	{ "sound\\sfx\\ui\\countdown_for_respawn", "game_sfx\\multiplayer\\countdown_for_respawn" },
	{ "sound\\sfx\\ui\\player_respawn", "game_sfx\\multiplayer\\player_respawn" },
	{ "sound\\sfx\\ui\\teleporter_activate", "game_sfx\\multiplayer\\teleporter_activate" },
	{ "sound\\sfx\\ui\\cursor", "game_sfx\\ui\\button_based_ui_sounds\\cursor_vertical" },
	{ "sound\\sfx\\ui\\forward", "game_sfx\\ui\\button_based_ui_sounds\\a_button" },
	{ "sound\\sfx\\ui\\back", "game_sfx\\ui\\button_based_ui_sounds\\b_button" },
	{ NULL, NULL }
};

/* the stand-ins' loops a projectile carries in flight (the engine's looping
sounds, given Halo 3's samples also when Halo 3's sound plays natively): the
rocket's (Halo 3's rocket_proj lsnd's loop) and the plasma grenade's (its
projectile's attached lsnd, plas_proj: its first track's loop) */
static struct
{
	char const *stand_in;
	char const *h3;
} const h3_projectile_loop_rows[] =
{
	{ "sound\\sfx\\weapons\\rocket launcher\\rl_projectile", "weapons\\rocket_launcher\\rocket_proj\\projectile\\loop" },
	{ "sound\\sfx\\weapons\\plasma grenade\\plasma_projectile", "weapons\\plasma_grenade\\plas_proj" },
	{ NULL, NULL }
};

/* the main menu level's: the front end's cursor, accept and back (h3_menu.c plays the stand-ins) */
static struct
{
	char const *stand_in;
	char const *h3;
} const h3_menu_sound_rows[] =
{
	{ H3_MENU_SOUND_CURSOR, "game_sfx\\ui\\button_based_ui_sounds\\cursor_vertical" },
	{ H3_MENU_SOUND_ACCEPT, "game_sfx\\ui\\button_based_ui_sounds\\a_button" },
	{ H3_MENU_SOUND_BACK, "game_sfx\\ui\\button_based_ui_sounds\\b_button" },
	{ H3_MENU_SOUND_START, "game_sfx\\ui\\button_based_ui_sounds\\start_button" },
	{ H3_MENU_SOUND_ERROR, "game_sfx\\ui\\error" },
	{ H3_MENU_SOUND_CURSOR_HORIZONTAL, "game_sfx\\ui\\button_based_ui_sounds\\cursor_horzontal" },
	/* (the scene's: its lightning, its air - the level's ambience loop) */
	{ H3_MENU_SOUND_LIGHTNING, "levels\\main_menu\\lightning" },
	{ H3_MENU_SOUND_AMBIENCE, "levels\\main_menu\\voi_exterior\\track1\\loop" },
	/* (the main menu's music: main_menu_music's lsnd, wigl 0x40 - its track's
	in and loop, played in turn by h3_menu.c; the pistol's fire and the
	rifle's are fired by no one there) */
	{ H3_MENU_MUSIC_IN, "music\\main_menu_delta\\delta_menu\\in" },
	{ H3_MENU_MUSIC_LOOP, "music\\main_menu_delta\\delta_menu\\loop" },
	{ NULL, NULL }
};

/* ---------- structures */

struct h3_sound_permutation
{
	long resource;          /* the snd! tag's resource (a datum's index) */
	unsigned long offset;   /* the stream's place in the resource's data */
	unsigned long size;
	unsigned long frames;   /* at the source's rate */
	int channels;
	long rate;
	long gestalt;           /* (its permutation in the gestalt: the sound pack's entry) */
};

static struct
{
	struct h3_cache *cache;
	struct h3_sound_permutation permutations[H3_SOUND_MAXIMUM];
	long count;
	unsigned long made, failed;
} h3_sound;

/* ---------- private code */

static unsigned long field32(struct h3_cache *cache, unsigned long address)
{
	return h3_cache_read32(cache, address);
}

/* a looping sound's (lsnd) first track's loop sound (its tracks 0x28, 0x90
each: the loop at 0x24, as h3_sound1.c's loops read them), NONE if none */
static long lsnd_first_loop(struct h3_cache *cache, char const *path)
{
	long tag = h3_cache_find_tag(cache, 'lsnd', path), count = 0;
	unsigned long at = 0;
	struct h3_cache_tag t;

	if (tag == NONE || !h3_cache_tag_get(cache, tag, &t) || !t.address ||
		!h3_cache_block(cache, t.address + 0x28, 0x90, &count, &at) || count < 1)
	{
		return NONE;
	}
	return h3_cache_reference(cache, at + 0x24);
}

/* a Halo 3 sound's first pitch range's permutations added to out (at most
room): FALSE if the sound (a snd!, else an lsnd's first loop) is not in the map */
static long sound_permutations_read(struct h3_cache *cache, char const *name, long *out, long room)
{
	char path[256];
	long tag, gestalt, count = 0, range_count, codecs_count, ranges_count, permutations_count, chunks_count, k;
	unsigned long codecs, ranges, permutations, chunks;
	struct h3_cache_tag t, g;
	unsigned char codec[3];
	short first_range, codec_index;
	unsigned long encoded, resource;

	snprintf(path, sizeof(path), "sound\\%s", name);
	tag = h3_cache_find_tag(cache, 'snd!', path);
	if (tag == NONE)
		tag = lsnd_first_loop(cache, path);
	gestalt = h3_cache_find_tag(cache, 'ugh!', NULL);
	if (tag == NONE || gestalt == NONE || !h3_cache_tag_get(cache, tag, &t) || !h3_cache_tag_get(cache, gestalt, &g))
		return 0;
	range_count = ((unsigned char const *)h3_cache_at(cache, t.address, 4))[3];
	codec_index = h3_cache_read16(cache, t.address + 4);
	first_range = h3_cache_read16(cache, t.address + 6);
	resource = field32(cache, t.address + 0x18);
	if (range_count < 1 || resource == 0xFFFFFFFFUL ||
		!h3_cache_block(cache, g.address + UGH_CODECS, 3, &codecs_count, &codecs) || codec_index < 0 || codec_index >= codecs_count ||
		!h3_cache_block(cache, g.address + UGH_PITCH_RANGES, 0xC, &ranges_count, &ranges) || first_range < 0 || first_range >= ranges_count ||
		!h3_cache_block(cache, g.address + UGH_PERMUTATIONS, 0x14, &permutations_count, &permutations) ||
		!h3_cache_block(cache, g.address + UGH_CHUNKS, 0x20, &chunks_count, &chunks) ||
		!h3_cache_read(cache, codecs + 3 * (unsigned long)codec_index, 3, codec) || codec[2] != 7)
	{
		return 0;
	}
	encoded = field32(cache, ranges + 0xC * (unsigned long)first_range + 8);
	for (k = 0; k < (long)((encoded >> 20) & 0x3F) && count < room && h3_sound.count < H3_SOUND_MAXIMUM; k++)
	{
		long p = (long)(encoded & 0xFFFFF) + k, first_chunk, chunk_count;
		struct h3_sound_permutation *s = &h3_sound.permutations[h3_sound.count];

		if (p < 0 || p >= permutations_count)
			break;
		first_chunk = (long)field32(cache, permutations + 0x14 * (unsigned long)p + 8);
		chunk_count = h3_cache_read16(cache, permutations + 0x14 * (unsigned long)p + 0xC);
		/* (its chunks one stream: each where the one before ends - the
		music's; one chunk the others this table names) */
		if (chunk_count < 1 || first_chunk < 0 || first_chunk + chunk_count > chunks_count)
			continue;
		s->resource = (long)(resource & 0xFFFF);
		s->gestalt = p;
		s->offset = field32(cache, chunks + 0x20 * (unsigned long)first_chunk);
		s->size = field32(cache, chunks + 0x20 * (unsigned long)first_chunk + 4) & 0x3FFFFFFUL;
		{
			long c;

			for (c = 1; c < chunk_count; c++)
			{
				unsigned long at = chunks + 0x20 * (unsigned long)(first_chunk + c);

				if (field32(cache, at) != s->offset + s->size)
					break;
				s->size += field32(cache, at + 4) & 0x3FFFFFFUL;
			}
			if (c < chunk_count)
				continue;
		}
		s->frames = field32(cache, permutations + 0x14 * (unsigned long)p + 4);
		s->channels = codec[1] == 1 ? 2 : 1;
		s->rate = codec[0] == 1 ? 44100 : codec[0] == 2 ? 32000 : codec[0] == 3 ? 48000 : 22050;
		if (!s->size || !s->frames || s->size % XMA_PACKET)
			continue;
		out[count++] = h3_sound.count++;
	}
	return count;
}

static void row_apply(char const *stand_in, char const *h3)
{
	char names[512], *name, *next;
	long found[H3_SOUND_RANGE_PERMUTATIONS], count = 0, tag_index, k;
	unsigned long cache_tag_index = 0;
	struct sound_definition *d;
	struct sound_pitch_range *range;
	struct sound_permutation *permutations;

	tag_index = tag_loaded(SOUND_DEFINITION_TAG, stand_in);
	if (tag_index == NONE || !(d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index)))
		return;
	snprintf(names, sizeof(names), "%s", h3);
	for (name = names; name && count < H3_SOUND_RANGE_PERMUTATIONS; name = next)
	{
		next = strchr(name, '|');
		if (next)
			*next++ = 0;
		count += sound_permutations_read(h3_sound.cache, name, found + count, H3_SOUND_RANGE_PERMUTATIONS - count);
	}
	if (!count)
		return;
	range = calloc(1, sizeof(*range));
	permutations = calloc((size_t)count, sizeof(*permutations));
	if (!range || !permutations)
	{
		free(range);
		free(permutations);
		return;
	}
	/* (the sound cache's fields of a permutation of the stand-in's - its
	cache tag index, unknown2, which the cache asserts is set, and its
	runtime tag index, unknown3: xbox_sound_cache.c's names - kept) */
	if (d->pitch_ranges.count > 0)
	{
		struct sound_pitch_range const *old = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);

		memcpy(range, old, sizeof(*range));
		if (old->permutations.count > 0)
		{
			struct sound_permutation const *q = TAG_BLOCK_GET_ELEMENT(&old->permutations, 0, struct sound_permutation);

			cache_tag_index = q->unknown2;
		}
	}
	else
		range->natural_pitch = 1.0f;
	for (k = 0; k < count; k++)
	{
		struct h3_sound_permutation const *s = &h3_sound.permutations[found[k]];
		struct sound_permutation *p = &permutations[k];
		uint32_t frames = xbox_adpcm_rate_frames(s->frames, s->rate, H3_SOUND_OUTPUT_RATE);

		snprintf(p->name, sizeof(p->name), "h3 %ld", found[k]);
		p->gain = 1.0f;
		p->compression = H2_SOUND_PERMUTATION_COMPRESSION;
		p->next_permutation_index = NONE;
		p->unknown0 = NONE;
		p->unknown2 = cache_tag_index ? cache_tag_index : (unsigned long)tag_index;
		p->unknown3 = (unsigned long)tag_index;
		p->sample_buffer_size = xbox_adpcm_bytes(frames ? frames : 1, 1);
		p->samples.size = (long)s->size;
		p->samples.file_offset = found[k];
		p->samples.pad = H3_SOUND_MAGIC;
	}
	range->permutations.count = count;
	range->permutations.address = XBOX_ADDRESS(permutations);
	range->actual_permutation_count = (short)count;
	range->played_permutation_mask = 0;
	range->previous_permutation_index = NONE;
	range->forced_permutation_index = NONE;
	d->pitch_ranges.count = 1;
	d->pitch_ranges.address = XBOX_ADDRESS(range);
	d->sample_rate = 0;
	d->encoding = 0;
	d->compression = 1;
	SET_FLAG(d->flags, _sound_definition_linked_permutations_bit, FALSE);
}

/* (HALO_H3_SOUND_PACK_WRITE) the level's sound pack written to path (the
computer's), its result to HALO_H3_SOUND_PACK_RESULT; the program then ends */
static void sound_pack_write(char const *map_name, char const *path, char const *open_why)
{
	FILE *platform_host_fopen(const char *path, const char *mode);
	char const *result_path = getenv("HALO_H3_SOUND_PACK_RESULT");
	char summary[4096] = "", why[300];
	boolean made = FALSE;
	FILE *file;

	if (h3_sound.cache)
		made = h3_sound_pack_write(h3_sound.cache, map_name, path, getenv("HALO_H3_SOUND_PACK_SHARED"), summary, sizeof(summary), why,
			sizeof(why));
	else
		snprintf(why, sizeof(why), "the level's map cannot be opened (%s)", open_why);
	platform_log("h3 sound: %s: the sound pack %s%s", map_name, made ? "written to " : "not written: ", made ? path : why);
	if (result_path && *result_path && (file = platform_host_fopen(result_path, "w")) != NULL)
	{
		fprintf(file, "made %d\nwhy %s\nlevel %s\n%s", made ? 1 : 0, made ? "" : why, map_name, made ? summary : "");
		fclose(file);
	}
	fflush(NULL);
	_exit(made ? 0 : 3);
}

/* ---------- public code */

void h3_sounds_map_loaded(char const *map_name)
{
	char why[160];
	char const *setting = getenv("HALO_H3_SOUND");
	long row, before = 0, sounds = 0;

	h3_sounds_unloaded();
	if (!map_name || (setting && !atoi(setting)))
		return;
#if !defined(HALO_BINK_FFMPEG)
	/* (a build without FFmpeg decodes no
	XMA2 - a stand-in given Halo 3's samples would play silence -: a level's
	stand-ins keep their own sounds, as HALO_H3_SOUND=0, unless the level's
	folder has its sound pack. Not the main menu:
	its rows carry the menu's music, interface sounds and lightning on kit
	weapon sounds, so they keep Halo 3's (silent here, as before) rather than
	play a pistol's dry fire for the cursor) */
	if (strcmp(map_name, "mainmenu") && !h3_sound_pack_present(map_name))
	{
		platform_log("h3 sound: %s: this build has no FFmpeg (no XMA2 decoder) and the level has no sound pack: the stand-in sounds "
			"play as they are", map_name);
		return;
	}
#endif
	h3_sound.cache = h3_level_map_open(map_name, why, sizeof(why));
	/* (the PC's make of the Vita's levels: the level's sound pack written, and the copy ends) */
	{
		char const *write = getenv("HALO_H3_SOUND_PACK_WRITE"), *level = getenv("HALO_H3_SOUND_PACK_LEVEL");

		/* (the level asked for: not the interface's map loaded before it) */
		if (write && *write && (!level || !*level || !strcmp(level, map_name)))
			sound_pack_write(map_name, write, why);
	}
	if (!h3_sound.cache)
	{
		platform_log("h3 sound: %s: %s", map_name, why);
		return;
	}
	/* (its reads noted from now on, for a mirror the cache can close for) */
	h3sm_level_begin(h3_sound.cache);
	if (!h3_cache_is_x360(h3_sound.cache))
	{
		/* (MCC's maps' sounds are FMOD banks: not read here) */
		h3_sounds_unloaded();
		return;
	}
#if !defined(HALO_BINK_FFMPEG)
	/* (the level's sound pack, checked against this map and its gestalt:
	without one that is this map's, the stand-ins as they are) */
	if (strcmp(map_name, "mainmenu"))
	{
		long gestalt = h3_cache_find_tag(h3_sound.cache, 'ugh!', NULL), permutations = 0;
		unsigned long at = 0;
		struct h3_cache_tag g;

		if (gestalt == NONE || !h3_cache_tag_get(h3_sound.cache, gestalt, &g) ||
			!h3_cache_block(h3_sound.cache, g.address + UGH_PERMUTATIONS, 0x14, &permutations, &at))
		{
			permutations = 0;
		}
		if (!h3_sound_pack_open(map_name, permutations, why, sizeof(why)))
		{
			platform_log("h3 sound: %s: %s: the stand-in sounds play as they are", map_name, why);
			h3_sounds_unloaded();
			return;
		}
		platform_log("h3 sound: %s: Halo 3's sounds from the level's sound pack (%ld permutations)", map_name, permutations);
	}
#endif
	/* (a Halo 3 level's own sound played natively - h3_sound1.c -,
	no stand-in given Halo 3's; the main menu as before. HALO_H3_SOUND1=0: the stand-ins given Halo 3's samples) */
	if (strcmp(map_name, "mainmenu") && h3_sound1_wanted())
	{
		/* (but the vehicles' engine loops, their in and out parts with them:
		the engine's looping sounds keep the stand-ins' Halo 3 samples until
		h3_sound1 plays the engines' left/right pairs itself, as Halo 3 does -
		not done yet. An in or out started as an impulse is h3_sound1's route,
		the engine's kept silent) */
		for (row = 0; h3_sound_rows[row].stand_in; row++)
		{
			char const *stand_in = h3_sound_rows[row].stand_in;

			if (!strstr(stand_in, "\\vehicles\\"))
				continue;
			before = h3_sound.count;
			row_apply(stand_in, h3_sound_rows[row].h3);
			sounds += h3_sound.count > before;
		}
		for (row = 0; h3_projectile_loop_rows[row].stand_in; row++)
		{
			before = h3_sound.count;
			row_apply(h3_projectile_loop_rows[row].stand_in, h3_projectile_loop_rows[row].h3);
			sounds += h3_sound.count > before;
		}
		platform_log("h3 sound: %s: %ld engine and projectile loops and their parts given Halo 3's as B.3 (the rest played by h3_sound1)", map_name, sounds);
		h3_sound1_level_loaded(h3_sound.cache, map_name);
		return;
	}
	for (row = 0; h3_sound_rows[row].stand_in; row++)
	{
		before = h3_sound.count;
		row_apply(h3_sound_rows[row].stand_in, h3_sound_rows[row].h3);
		sounds += h3_sound.count > before;
	}
	/* (the main menu's level: the front end's sounds, h3_menu.c's, carried by kit sounds no
	one plays there - the kit has no interface sounds of its own) */
	if (!strcmp(map_name, "mainmenu"))
	{
		for (row = 0; h3_menu_sound_rows[row].stand_in; row++)
		{
			before = h3_sound.count;
			row_apply(h3_menu_sound_rows[row].stand_in, h3_menu_sound_rows[row].h3);
			sounds += h3_sound.count > before;
		}
	}
	platform_log("h3 sound: %s: %ld stand-in sounds given Halo 3's (%ld permutations, XMA2 made Xbox ADPCM as they load)", map_name,
		sounds, h3_sound.count);
}

float h3_sound_stand_in_seconds(char const *stand_in)
{
	long tag_index = tag_loaded(SOUND_DEFINITION_TAG, stand_in);
	struct sound_definition *d;
	struct sound_pitch_range const *range;
	struct sound_permutation const *p;

	if ((!h3_sound.cache && !h3sm_frozen()) || tag_index == NONE || !(d = (struct sound_definition *)tag_get(SOUND_DEFINITION_TAG, tag_index)) ||
		d->pitch_ranges.count < 1)
	{
		return 0.0f;
	}
	range = TAG_BLOCK_GET_ELEMENT(&d->pitch_ranges, 0, struct sound_pitch_range);
	if (range->permutations.count < 1)
		return 0.0f;
	p = TAG_BLOCK_GET_ELEMENT(&range->permutations, 0, struct sound_permutation);
	if (!h3_sound_permutation(p) || h3_sound.permutations[p->samples.file_offset].rate <= 0)
		return 0.0f;
	return (float)h3_sound.permutations[p->samples.file_offset].frames / (float)h3_sound.permutations[p->samples.file_offset].rate;
}

void h3_sounds_unloaded(void)
{
	/* (its cache is h3_sound1's while a level plays) */
	h3_sound1_level_unloaded();
	if (h3_sound.cache)
		h3_cache_close(h3_sound.cache);
	h3_sound.cache = NULL;
	h3sm_level_end();
	h3_sound.count = 0;
#if !defined(HALO_BINK_FFMPEG)
	h3_sound_pack_close();
#endif
}

/* (a console's Halo 3 level settled, port/linux/game/halo3/h3_settle.c) a
level playing its sound pack: what the sound may read of the map kept in the
sound's mirror, and the map's cache closed, so its tag section's translation
can be let go. The mirror's KB, -1 if the cache stays open */
long h3_sounds_cache_release(void)
{
	long kb = -1;

#if !defined(HALO_BINK_FFMPEG)
	if (!h3_sound.cache || !h3_sound_pack_is_open())
		return -1;
	h3_sound1_cache_lock(TRUE);
	/* (tests: HALO_H3_SOUND_MIRROR_WALK=0 no walk first, HALO_H3_SOUND_MIRROR_CLOSE=0 the mirror made, the cache kept open) */
	if (!(getenv("HALO_H3_SOUND_MIRROR_WALK") && !atoi(getenv("HALO_H3_SOUND_MIRROR_WALK"))))
		h3_sound1_mirror_walk();
	kb = h3sm_freeze();
	if (kb >= 0 && !(getenv("HALO_H3_SOUND_MIRROR_CLOSE") && !atoi(getenv("HALO_H3_SOUND_MIRROR_CLOSE"))))
	{
		h3_cache_close(h3_sound.cache);
		h3_sound.cache = NULL;
		/* (the sound's reads name a token from now on, not the freed cache: an address in the
		system's unmapped first page, so a read that went past the mirror faults where it is) */
		h3sm_rebind((struct h3_cache *)(unsigned long)0x100);
		h3_sound1_mirror_rebind((struct h3_cache *)(unsigned long)0x100);
	}
	h3_sound1_cache_lock(FALSE);
#endif
	return kb;
}

boolean h3_sound_permutation(struct sound_permutation const *permutation)
{
	return (h3_sound.cache || h3sm_frozen()) && (unsigned long)permutation->samples.pad == H3_SOUND_MAGIC &&
		permutation->compression == H2_SOUND_PERMUTATION_COMPRESSION &&
		permutation->samples.file_offset >= 0 && permutation->samples.file_offset < h3_sound.count;
}

#if !defined(HALO_BINK_FFMPEG)
/* (a build with no FFmpeg) a permutation's Xbox ADPCM from the level's sound
pack made mono at the output rate, into buffer (bytes), as decode below
makes it from the XMA2 */
static boolean decode_from_pack(struct h3_sound_permutation const *s, unsigned char *buffer, unsigned long bytes)
{
	int channels = 1;
	unsigned long size = h3_sound_pack_bytes(s->gestalt, &channels), at;
	unsigned long block_bytes = XBOX_ADPCM_BLOCK_BYTES * (unsigned long)channels, frames = 0;
	unsigned char *stream;
	struct xbox_adpcm_encoder encoder;
	struct xbox_adpcm_rate rate;
	boolean ok = FALSE;

	if (!size || channels != s->channels || !(stream = malloc(size)))
		return FALSE;
	if (h3_sound_pack_read(s->gestalt, stream, size) && xbox_adpcm_encoder_begin(&encoder, buffer, (uint32_t)bytes, 1) &&
		xbox_adpcm_rate_begin(&rate, &encoder, s->rate, H3_SOUND_OUTPUT_RATE))
	{
		for (at = 0; at + block_bytes <= size; at += block_bytes)
		{
			short samples[XBOX_ADPCM_BLOCK_SAMPLES * XBOX_ADPCM_MAXIMUM_CHANNELS];
			int n;

			xbox_adpcm_block_decode(stream + at, channels, samples);
			for (n = 0; n < XBOX_ADPCM_BLOCK_SAMPLES && frames < s->frames; n++, frames++)
			{
				int mono = channels == 2 ? (samples[2 * n] + samples[2 * n + 1]) / 2 : samples[n];

				xbox_adpcm_rate_frame(&rate, &mono);
			}
		}
		xbox_adpcm_rate_finish(&rate);
		xbox_adpcm_encoder_finish(&encoder);
		ok = TRUE;
	}
	free(stream);
	return ok;
}
#endif

#if defined(HALO_BINK_FFMPEG)
/* a permutation's XMA2 stream decoded and made Xbox ADPCM, mono, at the
output rate, into buffer (bytes) */
static boolean decode(struct h3_sound_permutation const *s, unsigned char *buffer, unsigned long bytes)
{
	struct h3_resource r;
	unsigned char *stream = NULL;
	AVCodecContext *context = NULL;
	AVPacket *packet = NULL;
	AVFrame *frame = NULL;
	struct xbox_adpcm_encoder encoder;
	struct xbox_adpcm_rate rate;
	boolean ok = FALSE;
	unsigned long at;
	uint8_t extra[34];
	unsigned long mask = s->channels == 2 ? 3 : 4;
	const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_XMA2);

	h3_sound1_cache_lock(TRUE);
	if (!codec || !h3_cache_resource_get(h3_sound.cache, s->resource, &r))
	{
		h3_sound1_cache_lock(FALSE);
		return FALSE;
	}
	if (getenv("HALO_H3_SOUND_LOG"))
		platform_log("h3 sound: decoding resource %ld page %ld at %lu+%lu (%lu bytes)", s->resource, r.page[0], r.offset[0], s->offset, s->size);
	/* (a sound's data its required part's, then its optional part's: The
	assault rifle's first permutation in the first, the next two in the
	second) */
	if (!(stream = malloc(s->size)) || !h3_resource_data_read(h3_sound.cache, &r, s->offset, s->size, stream))
	{
		h3_sound1_cache_lock(FALSE);
		goto done;
	}
	h3_sound1_cache_lock(FALSE);
	/* XMA2WAVEFORMATEX's extension: one stream, its channel mask, its samples,
	the block's bytes, play and loop ranges none, encoder version 4, blocks */
	memset(extra, 0, sizeof(extra));
	extra[0] = 1;
	extra[2] = (uint8_t)mask;
	extra[6] = (uint8_t)s->frames, extra[7] = (uint8_t)(s->frames >> 8), extra[8] = (uint8_t)(s->frames >> 16), extra[9] = (uint8_t)(s->frames >> 24);
	extra[12] = 1;   /* 0x10000 a block */
	extra[31] = 4;
	extra[32] = 1;
	context = avcodec_alloc_context3(codec);
	packet = av_packet_alloc();
	frame = av_frame_alloc();
	if (!context || !packet || !frame)
		goto done;
	context->sample_rate = (int)s->rate;
	av_channel_layout_default(&context->ch_layout, s->channels);
	context->block_align = XMA_PACKET;
	context->extradata = av_mallocz(sizeof(extra) + AV_INPUT_BUFFER_PADDING_SIZE);
	if (!context->extradata)
		goto done;
	memcpy(context->extradata, extra, sizeof(extra));
	context->extradata_size = sizeof(extra);
	if (avcodec_open2(context, codec, NULL) < 0)
		goto done;
	if (!xbox_adpcm_encoder_begin(&encoder, buffer, (uint32_t)bytes, 1) ||
		!xbox_adpcm_rate_begin(&rate, &encoder, s->rate, H3_SOUND_OUTPUT_RATE))
	{
		goto done;
	}
	for (at = 0; at <= s->size; at += XMA_PACKET)
	{
		int status;

		if (at < s->size)
		{
			if (av_new_packet(packet, XMA_PACKET) < 0)
				break;
			memcpy(packet->data, stream + at, XMA_PACKET);
			status = avcodec_send_packet(context, packet);
			av_packet_unref(packet);
		}
		else
			status = avcodec_send_packet(context, NULL);
		(void)status;
		while (avcodec_receive_frame(context, frame) == 0)
		{
			int n, c, channels = frame->ch_layout.nb_channels;

			for (n = 0; n < frame->nb_samples; n++)
			{
				float sum = 0.0f;
				int mono;

				/* (wmapro's: planar floats) */
				for (c = 0; c < channels && c < 8; c++)
					sum += ((float const *)frame->extended_data[c])[n];
				sum /= (float)(channels > 0 ? channels : 1);
				mono = (int)(sum * 32767.0f);
				mono = mono > 32767 ? 32767 : mono < -32768 ? -32768 : mono;
				xbox_adpcm_rate_frame(&rate, &mono);
			}
			av_frame_unref(frame);
		}
	}
	xbox_adpcm_rate_finish(&rate);
	xbox_adpcm_encoder_finish(&encoder);
	ok = TRUE;
done:
	if (context)
		avcodec_free_context(&context);
	av_packet_free(&packet);
	av_frame_free(&frame);
	free(stream);
	h3_resource_free(&r);
	return ok;
}
#endif

boolean h3_sound_cache_load(struct sound_permutation *permutation, void *buffer, boolean *loaded)
{
	boolean ok = FALSE;

	if (!h3_sound_permutation(permutation))
		return FALSE;
	memset(buffer, 0, permutation->sample_buffer_size);
#if defined(HALO_BINK_FFMPEG)
	ok = decode(&h3_sound.permutations[permutation->samples.file_offset], buffer, permutation->sample_buffer_size);
#else
	ok = h3_sound_pack_is_open() &&
		decode_from_pack(&h3_sound.permutations[permutation->samples.file_offset], buffer, permutation->sample_buffer_size);
#endif
	if (ok)
		h3_sound.made++;
	else
		h3_sound.failed++;
	if (!ok || !(h3_sound.made & (h3_sound.made - 1)))
		platform_log("h3 sound: permutation %ld %s (%lu made, %lu not)", (long)permutation->samples.file_offset, ok ? "made" : "not made",
			h3_sound.made, h3_sound.failed);
	*loaded = TRUE;
	return TRUE;
}
