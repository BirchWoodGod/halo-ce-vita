/*
H3_SAVED_FILES.C

Halo 3's saved files as the Xbox 360 writes them (h3_saved_files.h).

The container. A file is a run of chunks, each with a 12-byte head: its kind (four characters), its size with the
head, a major and a minor version. The first is the start-of-file chunk ('_blf', version 1): its byte order mark,
0xFFFE in the file's order, says how every number after it is stored (big-endian on the Xbox 360). The last is the
end-of-file chunk ('_eof'): the size of the file before it, and how what is before it is checked (none, a CRC-32,
a hash, a signature). A file is read only when every chunk lies inside it, the start and end chunks are where they
must be and the end chunk's size and check are right; the Xbox 360 pads the file after its end chunk. Inside a save
package the file is found by looking for a start-of-file chunk that reads whole.

The content header ('chdr', version 9): the build number, the map's slot, then the item's metadata - its unique id,
its name (16 UTF-16 characters), description (128 bytes), author (16), file type, whether the author was online, the
author's id, the size, the date, length, campaign, map id, game engine, difficulty, insertion point and game id.

A game variant ('mpvr', version 3): the game engine's number and the variant object's own memory, 0x260 bytes. That
object begins with the room of its function table (the bytes are kept, never used), a checksum, the same metadata,
then every game type's options: the rounds (teams, what a round resets, its minutes, how many, the early victory
count), the respawns (lives, a team's lives, the times, the trait set a respawned player has and for how long), the
social options (friendly fire...), the map's (grenades and indestructible vehicles, the base trait set, the weapon
and vehicle sets, the three powerups' trait sets and times) and the team scoring. After those, from 0x1B0, the game
engine's own (Slayer's points and leader traits, CTF's flag rules, and so on). A trait set is 28 bytes of choices.

A map variant ('mapv', version 12): four bytes, then the map variant object, 0xE090 bytes: the metadata, the version,
the scenario's object count and the variant's, the quota count, the map id, the bounds, the game engine subtype, the
budget and what is spent, the CRC-32 of the map file's header signature it was saved on, 640 objects (flags, its
quota, its place as three vectors, the parent it was spawned from, its multiplayer settings), where each of 14 object
types starts in the list, 256 quotas (the object's tag as that map numbers it, the least, the most, how many are
placed, the most allowed, the price) and the simulation's indices.

The layouts are Halo 3's original's: Aaron Summers' halo-3 source, networking/tools/network_blf.cpp (the container),
saved_games/saved_game_files.cpp and saved_game_variant_file_types.h (the files), game/game_variant.h and the game
engines' variant headers, game/map_variant.h and scenario/scenario_map_variant.cpp.
*/

#include "h3_saved_files.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------- numbers in the file's order */

struct h3sf_in
{
	uint8_t const *data;
	size_t size;
	int big_endian;
};

static uint16_t in16(struct h3sf_in const *in, size_t at)
{
	uint8_t const *p = in->data + at;

	if (at + 2 > in->size)
		return 0;
	return in->big_endian ? (uint16_t)((p[0] << 8) | p[1]) : (uint16_t)((p[1] << 8) | p[0]);
}

static uint32_t in32(struct h3sf_in const *in, size_t at)
{
	uint8_t const *p = in->data + at;

	if (at + 4 > in->size)
		return 0;
	return in->big_endian ? ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3] :
		((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
}

static uint64_t in64(struct h3sf_in const *in, size_t at)
{
	uint64_t a = in32(in, at), b = in32(in, at + 4);

	return in->big_endian ? (a << 32) | b : (b << 32) | a;
}

static float inf32(struct h3sf_in const *in, size_t at)
{
	uint32_t word = in32(in, at);
	float value;

	memcpy(&value, &word, sizeof(value));
	return value;
}

static uint8_t in8(struct h3sf_in const *in, size_t at)
{
	return at < in->size ? in->data[at] : 0;
}

/* (written big-endian, as the Xbox 360 writes them) */
static void out16(uint8_t *p, uint16_t value)
{
	p[0] = (uint8_t)(value >> 8); p[1] = (uint8_t)value;
}

static void out32(uint8_t *p, uint32_t value)
{
	p[0] = (uint8_t)(value >> 24); p[1] = (uint8_t)(value >> 16); p[2] = (uint8_t)(value >> 8); p[3] = (uint8_t)value;
}

static void out64(uint8_t *p, uint64_t value)
{
	out32(p, (uint32_t)(value >> 32));
	out32(p + 4, (uint32_t)value);
}

static void outf32(uint8_t *p, float value)
{
	uint32_t word;

	memcpy(&word, &value, sizeof(word));
	out32(p, word);
}

static int why_set(char *why, size_t why_size, char const *format, ...)
{
	va_list arguments;

	if (why && why_size)
	{
		va_start(arguments, format);
		vsnprintf(why, why_size, format, arguments);
		va_end(arguments);
	}
	return 0;
}

static uint32_t fourcc(char const *name)
{
	return ((uint32_t)(uint8_t)name[0] << 24) | ((uint32_t)(uint8_t)name[1] << 16) | ((uint32_t)(uint8_t)name[2] << 8) | (uint8_t)name[3];
}

uint32_t h3sf_crc32(uint32_t crc, void const *data, size_t size)
{
	static uint32_t table[256];
	static int built;
	uint8_t const *bytes = data;
	size_t k;

	if (!built)
	{
		uint32_t i, value;
		int bit;

		for (i = 0; i < 256; i++)
		{
			for (value = i, bit = 0; bit < 8; bit++)
				value = value & 1 ? (value >> 1) ^ 0xEDB88320u : value >> 1;
			table[i] = value;
		}
		built = 1;
	}
	for (k = 0; k < size; k++)
		crc = (crc >> 8) ^ table[(crc ^ bytes[k]) & 0xFF];
	return crc;
}

/* ---------- the container */

enum
{
	BLF_HEAD_SIZE = 12,
	BLF_START_SIZE = 0x30,
	BLF_END_SIZE = 0x11,
	BLF_CONTENT_HEADER_SIZE = 0x108,
	/* the most a saved file is (a film's are bigger: never read here) */
	BLF_MAXIMUM_FILE_SIZE = 0x100000,
};

static int blf_read_at(uint8_t const *data, size_t size, size_t start, struct h3sf_blf *blf, char *why, size_t why_size)
{
	struct h3sf_in in;
	size_t at;
	uint8_t const *p = data + start;

	memset(blf, 0, sizeof(*blf));
	if (start > size || size - start < BLF_START_SIZE + BLF_END_SIZE)
		return why_set(why, why_size, "it is too short to be a Halo 3 file");
	/* the byte order mark, 0xFFFE in the file's own order */
	if (p[12] == 0xFF && p[13] == 0xFE)
		in.big_endian = 1;
	else if (p[12] == 0xFE && p[13] == 0xFF)
		in.big_endian = 0;
	else
		return why_set(why, why_size, "it doesn't begin with a Halo 3 start-of-file chunk");
	in.data = p;
	in.size = size - start;
	if (in32(&in, 0) != fourcc("_blf") || (int16_t)in16(&in, 8) != 1)
		return why_set(why, why_size, "it doesn't begin with a Halo 3 start-of-file chunk");
	blf->big_endian = in.big_endian;
	blf->start = start;
	memcpy(blf->name, p + 14, 32);
	blf->name[32] = 0;
	for (at = 0;;)
	{
		struct h3sf_chunk *chunk;
		uint32_t type, chunk_size;

		if (at + BLF_HEAD_SIZE > in.size)
			return why_set(why, why_size, "it ends inside a chunk's head, before its end-of-file chunk");
		type = in32(&in, at);
		chunk_size = in32(&in, at + 4);
		if (chunk_size < BLF_HEAD_SIZE || chunk_size > in.size - at)
			return why_set(why, why_size, "a chunk's size (%lu at byte %lu) is past the file's end", (unsigned long)chunk_size, (unsigned long)at);
		if (blf->chunk_count >= H3SF_MAXIMUM_CHUNKS)
			return why_set(why, why_size, "it has more chunks than a saved file has");
		if (at == 0 && chunk_size != BLF_START_SIZE)
			return why_set(why, why_size, "its start-of-file chunk is %lu bytes, not %d", (unsigned long)chunk_size, BLF_START_SIZE);
		chunk = &blf->chunks[blf->chunk_count++];
		chunk->type = type;
		chunk->offset = (uint32_t)at;
		chunk->size = chunk_size;
		chunk->major = (int16_t)in16(&in, at + 8);
		chunk->minor = (int16_t)in16(&in, at + 10);
		if (chunk->major < 0 || chunk->minor < 0)
			return why_set(why, why_size, "a chunk's version is negative");
		if (type == fourcc("_eof"))
		{
			if (chunk->major != 1 || chunk_size < BLF_END_SIZE)
				return why_set(why, why_size, "its end-of-file chunk is not one Halo 3 writes");
			blf->end_total = in32(&in, at + 12);
			blf->authentication = in8(&in, at + 16);
			if (blf->end_total != at)
				return why_set(why, why_size, "its end-of-file chunk says the file is %lu bytes before it, not %lu: cut or added to",
					(unsigned long)blf->end_total, (unsigned long)at);
			if (blf->authentication == _h3sf_authentication_crc)
			{
				if (chunk_size < BLF_END_SIZE + 4)
					return why_set(why, why_size, "its end-of-file chunk has no room for its CRC-32");
				if (h3sf_crc32(0xFFFFFFFFu, p, at) != in32(&in, at + BLF_END_SIZE))
					return why_set(why, why_size, "its CRC-32 is wrong: the file is damaged");
			}
			else if (blf->authentication != _h3sf_authentication_none)
			{
				/* (a hash or signature: the title servers' files, which a player's own saves never are) */
				return why_set(why, why_size, "it is signed for Xbox LIVE (check %d): not a player's own saved file", blf->authentication);
			}
			blf->size = at + chunk_size;
			return 1;
		}
		at += chunk_size;
	}
}

int h3sf_blf_read(uint8_t const *data, size_t size, struct h3sf_blf *blf, char *why, size_t why_size)
{
	if (!data || !blf)
		return why_set(why, why_size, "no file");
	return blf_read_at(data, size, 0, blf, why, why_size);
}

int h3sf_blf_find(uint8_t const *data, size_t size, struct h3sf_blf *blf, char *why, size_t why_size)
{
	char first[H3SF_WHY_SIZE] = "";
	long furthest = -1;
	size_t at;

	if (!data || !blf)
		return why_set(why, why_size, "no file");
	for (at = 0; at + BLF_START_SIZE + BLF_END_SIZE <= size; at++)
	{
		char here[H3SF_WHY_SIZE];

		if (memcmp(data + at, "_blf", 4) && memcmp(data + at, "flb_", 4))
			continue;
		if (blf_read_at(data, size, at, blf, here, sizeof(here)))
			return 1;
		/* (the reason given: the one of the place read furthest, the likeliest to be the file) */
		if (blf->chunk_count > furthest)
		{
			furthest = blf->chunk_count;
			snprintf(first, sizeof(first), "%s", here);
		}
	}
	memset(blf, 0, sizeof(*blf));
	if (first[0])
		return why_set(why, why_size, "the Halo 3 file inside it is not whole: %s", first);
	return why_set(why, why_size, "no Halo 3 file is inside it");
}

struct h3sf_chunk const *h3sf_blf_chunk(struct h3sf_blf const *blf, char const *type, int major)
{
	long k;

	for (k = 0; blf && k < blf->chunk_count; k++)
	{
		if (blf->chunks[k].type == fourcc(type) && (major < 0 || blf->chunks[k].major == major))
			return &blf->chunks[k];
	}
	return NULL;
}

int h3sf_kind(struct h3sf_blf const *blf, char *why, size_t why_size)
{
	if (h3sf_blf_chunk(blf, "mpvr", 3))
		return _h3sf_kind_game_variant;
	if (h3sf_blf_chunk(blf, "mapv", H3SF_MAP_VARIANT_VERSION))
		return _h3sf_kind_map_variant;
	if (h3sf_blf_chunk(blf, "mpvr", -1) || h3sf_blf_chunk(blf, "mapv", -1))
		return why_set(why, why_size, "its variant is of a version Halo 3 doesn't write (another game's or build's)");
	if (h3sf_blf_chunk(blf, "mvar", -1))
		return why_set(why, why_size, "it is a map variant in the Collection's form: select it as it is, it needs no import");
	if (h3sf_blf_chunk(blf, "gvar", -1))
		return why_set(why, why_size, "it is a game variant in the Collection's form, which isn't imported yet");
	if (h3sf_blf_chunk(blf, "flmh", -1) || h3sf_blf_chunk(blf, "flmd", -1))
		return why_set(why, why_size, "it is a saved film, not a game variant or a map variant");
	if (h3sf_blf_chunk(blf, "scnd", -1) || h3sf_blf_chunk(blf, "scnc", -1))
		return why_set(why, why_size, "it is a screenshot, not a game variant or a map variant");
	return why_set(why, why_size, "it holds no Halo 3 game variant or map variant");
}

/* ---------- the content header and metadata */

static void metadata_read(struct h3sf_in const *in, size_t at, struct h3sf_metadata *m)
{
	int k;

	memset(m, 0, sizeof(*m));
	m->unique_id = in64(in, at);
	for (k = 0; k < H3SF_NAME_LENGTH; k++)
		m->name[k] = in16(in, at + 8 + 2 * (size_t)k);
	memcpy(m->description, in->data + at + 0x28, H3SF_DESCRIPTION_SIZE);
	memcpy(m->author, in->data + at + 0xA8, H3SF_AUTHOR_SIZE);
	m->file_type = (int32_t)in32(in, at + 0xB8);
	m->author_is_online = in8(in, at + 0xBC);
	m->author_id = in64(in, at + 0xC0);
	m->size_in_bytes = in64(in, at + 0xC8);
	m->date = in64(in, at + 0xD0);
	m->length_seconds = (int32_t)in32(in, at + 0xD8);
	m->campaign_id = (int32_t)in32(in, at + 0xDC);
	m->map_id = (int32_t)in32(in, at + 0xE0);
	m->game_engine_type = (int32_t)in32(in, at + 0xE4);
	m->campaign_difficulty = (int32_t)in32(in, at + 0xE8);
	m->campaign_insertion_point = in16(in, at + 0xEC);
	m->campaign_survival_enabled = (int16_t)in16(in, at + 0xEE);
	m->game_id = in64(in, at + 0xF0);
}

static void metadata_write(uint8_t *p, struct h3sf_metadata const *m)
{
	int k;

	out64(p, m->unique_id);
	for (k = 0; k < H3SF_NAME_LENGTH; k++)
		out16(p + 8 + 2 * k, m->name[k]);
	memcpy(p + 0x28, m->description, H3SF_DESCRIPTION_SIZE);
	memcpy(p + 0xA8, m->author, H3SF_AUTHOR_SIZE);
	out32(p + 0xB8, (uint32_t)m->file_type);
	p[0xBC] = m->author_is_online;
	memset(p + 0xBD, 0, 3);
	out64(p + 0xC0, m->author_id);
	out64(p + 0xC8, m->size_in_bytes);
	out64(p + 0xD0, m->date);
	out32(p + 0xD8, (uint32_t)m->length_seconds);
	out32(p + 0xDC, (uint32_t)m->campaign_id);
	out32(p + 0xE0, (uint32_t)m->map_id);
	out32(p + 0xE4, (uint32_t)m->game_engine_type);
	out32(p + 0xE8, (uint32_t)m->campaign_difficulty);
	out16(p + 0xEC, m->campaign_insertion_point);
	out16(p + 0xEE, (uint16_t)m->campaign_survival_enabled);
	out64(p + 0xF0, m->game_id);
}

/* a metadata's texts end inside their room: the name by a zero character or its 16th, the others by a zero byte */
static int metadata_check(struct h3sf_metadata const *m, char const *whose, char *why, size_t why_size)
{
	int k;

	for (k = 0; k < H3SF_NAME_LENGTH && m->name[k]; k++)
	{
		if (m->name[k] < 0x20 || (m->name[k] >= 0xD800 && m->name[k] < 0xE000))
			return why_set(why, why_size, "%s name has a character no name has (0x%04X)", whose, m->name[k]);
	}
	if (!memchr(m->description, 0, H3SF_DESCRIPTION_SIZE))
		return why_set(why, why_size, "%s description doesn't end", whose);
	if (!memchr(m->author, 0, H3SF_AUTHOR_SIZE))
		return why_set(why, why_size, "%s author's name doesn't end", whose);
	return 1;
}

void h3sf_name_text(uint16_t const *name, char *out, size_t size)
{
	size_t k = 0;
	int i;

	if (!size)
		return;
	for (i = 0; i < H3SF_NAME_LENGTH && name[i] && k + 1 < size; i++)
		out[k++] = name[i] >= 0x20 && name[i] < 0x7F ? (char)name[i] : '?';
	out[k] = 0;
}

static int content_header_read(struct h3sf_in const *in, struct h3sf_blf const *blf, struct h3sf_content_header *header, char *why,
	size_t why_size)
{
	struct h3sf_chunk const *chunk = h3sf_blf_chunk(blf, "chdr", 9);

	memset(header, 0, sizeof(*header));
	if (!chunk)
		return why_set(why, why_size, "it has no content header (a saved file's name, author and map)");
	if (chunk->size < BLF_CONTENT_HEADER_SIZE)
		return why_set(why, why_size, "its content header is %lu bytes, not %d", (unsigned long)chunk->size, BLF_CONTENT_HEADER_SIZE);
	header->build_number = in16(in, chunk->offset + 12);
	header->scenario_slot = in16(in, chunk->offset + 14);
	metadata_read(in, chunk->offset + 16, &header->metadata);
	return metadata_check(&header->metadata, "its content header's", why, why_size);
}

/* the start-of-file chunk, the content header and, at end, the end-of-file chunk, as the Xbox 360 writes them */
static void file_head_write(uint8_t *out, char const *name, struct h3sf_content_header const *header)
{
	out32(out, fourcc("_blf"));
	out32(out + 4, BLF_START_SIZE);
	out16(out + 8, 1);
	out16(out + 10, 2);
	out16(out + 12, 0xFFFE);
	memset(out + 14, 0, 34);
	memcpy(out + 14, name, strlen(name) < 32 ? strlen(name) : 32);
	out32(out + 0x30, fourcc("chdr"));
	out32(out + 0x34, BLF_CONTENT_HEADER_SIZE);
	out16(out + 0x38, 9);
	out16(out + 0x3A, 2);
	out16(out + 0x3C, header->build_number);
	out16(out + 0x3E, header->scenario_slot);
	metadata_write(out + 0x40, &header->metadata);
}

static void file_end_write(uint8_t *out, size_t at)
{
	out32(out + at, fourcc("_eof"));
	out32(out + at + 4, BLF_END_SIZE);
	out16(out + at + 8, 1);
	out16(out + at + 10, 1);
	out32(out + at + 12, (uint32_t)at);
	out[at + 16] = _h3sf_authentication_none;
}

/* ---------- a game variant */

enum
{
	/* the variant object's bytes begin 4 into the payload (after the engine's number); its fields from there */
	GV_OBJECT = 4,
	GV_CHECKSUM = 0x04,
	GV_METADATA = 0x08,
	GV_MISCELLANEOUS = 0x100,
	GV_RESPAWN = 0x104,
	GV_RESPAWN_TRAITS = 0x10C,
	GV_SOCIAL = 0x128,
	GV_MAP = 0x12C,
	GV_BASE_TRAITS = 0x130,
	GV_WEAPON_SET = 0x14C,
	GV_VEHICLE_SET = 0x14E,
	GV_RED_TRAITS = 0x150,
	GV_BLUE_TRAITS = 0x16C,
	GV_YELLOW_TRAITS = 0x188,
	GV_POWERUP_SECONDS = 0x1A4,
	GV_FLAGS = 0x1A8,
	GV_TEAM_SCORING = 0x1AA,
	GV_ENGINE = 0x1B0,
	GV_TRAITS_SIZE = 28,
};

static void traits_read(struct h3sf_in const *in, size_t at, struct h3sf_traits *t)
{
	t->damage_resistance = in8(in, at);
	t->shield_recharge_rate = in8(in, at + 1);
	t->vampirism = in8(in, at + 2);
	t->headshot_immunity = in8(in, at + 3);
	t->shield_multiplier = in8(in, at + 4);
	t->grenade_count = (int16_t)in16(in, at + 8);
	t->primary_weapon = (int8_t)in8(in, at + 10);
	t->secondary_weapon = (int8_t)in8(in, at + 11);
	t->damage_modifier = in8(in, at + 12);
	t->recharging_grenades = in8(in, at + 13);
	t->infinite_ammo = in8(in, at + 14);
	t->weapon_pickup = in8(in, at + 15);
	t->speed = in8(in, at + 16);
	t->gravity = in8(in, at + 17);
	t->vehicle_usage = in8(in, at + 18);
	t->active_camo = in8(in, at + 20);
	t->waypoint = in8(in, at + 21);
	t->aura = in8(in, at + 22);
	t->forced_change_color = in8(in, at + 23);
	t->motion_tracker = in16(in, at + 24);
	t->motion_tracker_range = in16(in, at + 26);
}

static void traits_write(uint8_t *p, struct h3sf_traits const *t)
{
	p[0] = t->damage_resistance;
	p[1] = t->shield_recharge_rate;
	p[2] = t->vampirism;
	p[3] = t->headshot_immunity;
	p[4] = t->shield_multiplier;
	out16(p + 8, (uint16_t)t->grenade_count);
	p[10] = (uint8_t)t->primary_weapon;
	p[11] = (uint8_t)t->secondary_weapon;
	p[12] = t->damage_modifier;
	p[13] = t->recharging_grenades;
	p[14] = t->infinite_ammo;
	p[15] = t->weapon_pickup;
	p[16] = t->speed;
	p[17] = t->gravity;
	p[18] = t->vehicle_usage;
	p[20] = t->active_camo;
	p[21] = t->waypoint;
	p[22] = t->aura;
	p[23] = t->forced_change_color;
	out16(p + 24, t->motion_tracker);
	out16(p + 26, t->motion_tracker_range);
}

/* each choice inside the original's range (player_traits.h: the numbers a choice can be) */
static int traits_check(struct h3sf_traits const *t, char const *which, char *why, size_t why_size)
{
	static struct { char const *name; int most; } const limits[] =
	{
		{ "damage resistance", 12 }, { "shield recharge rate", 9 }, { "vampirism", 5 }, { "headshot immunity", 2 },
		{ "shield multiplier", 5 }, { "grenade count", 2 }, { "damage modifier", 12 }, { "recharging grenades", 2 },
		{ "infinite ammo", 2 }, { "weapon pick-up", 2 }, { "speed", 10 }, { "gravity", 5 }, { "vehicle use", 3 },
		{ "active camo", 4 }, { "waypoint", 3 }, { "aura", 4 }, { "forced change colour", 15 }, { "motion tracker", 4 },
		{ "motion tracker range", 7 },
	};
	int const values[] =
	{
		t->damage_resistance, t->shield_recharge_rate, t->vampirism, t->headshot_immunity, t->shield_multiplier, t->grenade_count,
		t->damage_modifier, t->recharging_grenades, t->infinite_ammo, t->weapon_pickup, t->speed, t->gravity, t->vehicle_usage,
		t->active_camo, t->waypoint, t->aura, t->forced_change_color, t->motion_tracker, t->motion_tracker_range,
	};
	size_t k;

	for (k = 0; k < sizeof(values) / sizeof(values[0]); k++)
	{
		if (values[k] < 0 || values[k] > limits[k].most)
			return why_set(why, why_size, "the %s traits' %s is %d, past the original's %d", which, limits[k].name, values[k], limits[k].most);
	}
	if (t->primary_weapon < -3 || t->secondary_weapon < -3)
		return why_set(why, why_size, "the %s traits name a weapon that isn't one", which);
	return 1;
}

static void traits_unchanged(struct h3sf_traits *t)
{
	memset(t, 0, sizeof(*t));
	t->primary_weapon = t->secondary_weapon = -1;
}

/* where each engine keeps its trait sets (0: none) */
static unsigned const gv_engine_traits[NUMBER_OF_H3SF_ENGINES][4] =
{
	/* none */        { 0, 0, 0, 0 },
	/* ctf */         { 0x1BC, 0, 0, 0 },
	/* slayer */      { 0x1C0, 0, 0, 0 },
	/* oddball */     { 0x1C0, 0, 0, 0 },
	/* king */        { 0x1BC, 0, 0, 0 },
	/* sandbox */     { 0x1B4, 0, 0, 0 },
	/* vip */         { 0x1C2, 0x1DE, 0x1FA, 0 },
	/* juggernaut */  { 0x1C0, 0, 0, 0 },
	/* territories */ { 0x1B8, 0x1D4, 0, 0 },
	/* assault */     { 0x1C4, 0x1E0, 0, 0 },
	/* infection */   { 0x1BC, 0x1D8, 0x1F4, 0x210 },
};

/* an engine's own fields: where each is, how wide (1 or 2 bytes, signed or not), which of the variant's numbers it
is, and the most it may be (its width in the original's packed form) */
enum { F_FLAGS = 0, F_SCORE, F_POINTS, F_SETTINGS };
struct gv_field { unsigned short at; signed char size; unsigned char what, index; short least, most; char const *name; };

static struct gv_field const gv_ctf[] =
{
	{ 0x1B0, -1, F_FLAGS, 0, 0, 1, "flags" }, { 0x1B1, -1, F_SETTINGS, 0, 0, 2, "home flag waypoint" },
	{ 0x1B2, -1, F_SETTINGS, 1, 0, 2, "game type" }, { 0x1B3, -1, F_SETTINGS, 2, 0, 3, "respawn" },
	{ 0x1B4, 2, F_SETTINGS, 3, 0, 63, "touch return time" }, { 0x1B6, 2, F_SETTINGS, 4, 0, 511, "sudden death time" },
	{ 0x1B8, -2, F_SCORE, 0, 0, 63, "score to win" }, { 0x1BA, -2, F_SETTINGS, 5, 0, 511, "flag reset time" }, { 0 },
};
static struct gv_field const gv_slayer[] =
{
	{ 0x1B0, -2, F_SCORE, 0, 0, 1023, "score to win" }, { 0x1B2, -2, F_POINTS, 0, -16, 15, "kill points" },
	{ 0x1B4, -1, F_POINTS, 1, -16, 15, "assist points" }, { 0x1B5, -1, F_POINTS, 2, -16, 15, "death points" },
	{ 0x1B6, -1, F_POINTS, 3, -16, 15, "suicide points" }, { 0x1B7, -1, F_POINTS, 4, -16, 15, "betrayal points" },
	{ 0x1B8, -1, F_POINTS, 5, -16, 15, "leader killed points" }, { 0x1B9, -1, F_POINTS, 6, -16, 15, "elimination points" },
	{ 0x1BA, -1, F_POINTS, 7, -16, 15, "assassination points" }, { 0x1BB, -1, F_POINTS, 8, -16, 15, "headshot points" },
	{ 0x1BC, -1, F_POINTS, 9, -16, 15, "melee points" }, { 0x1BD, -1, F_POINTS, 10, -16, 15, "sticky points" },
	{ 0x1BE, -1, F_POINTS, 11, -16, 15, "splatter points" }, { 0x1BF, -1, F_POINTS, 12, -16, 15, "killing spree points" }, { 0 },
};
static struct gv_field const gv_oddball[] =
{
	{ 0x1B0, 4, F_FLAGS, 0, 0, 3, "flags" }, { 0x1B4, -2, F_SCORE, 0, -1, 2047, "score to win" },
	{ 0x1B6, -2, F_POINTS, 0, -16, 15, "carrying points" }, { 0x1B8, -1, F_POINTS, 1, -16, 15, "kill points" },
	{ 0x1B9, -1, F_POINTS, 2, -16, 15, "ball kill points" }, { 0x1BA, -1, F_POINTS, 3, -16, 15, "carrier kill points" },
	{ 0x1BB, -1, F_SETTINGS, 0, 0, 3, "ball count" }, { 0x1BC, -2, F_SETTINGS, 1, 0, 127, "ball spawn delay" },
	{ 0x1BE, -2, F_SETTINGS, 2, 0, 127, "ball respawn delay" }, { 0 },
};
static struct gv_field const gv_king[] =
{
	{ 0x1B0, 4, F_FLAGS, 0, 0, 1, "flags" }, { 0x1B4, -2, F_SCORE, 0, 0, 1023, "score to win" },
	{ 0x1B6, -1, F_SETTINGS, 0, 0, 15, "moving hill" }, { 0x1B7, -1, F_SETTINGS, 1, 0, 3, "moving hill order" },
	{ 0x1B8, -1, F_POINTS, 0, -16, 15, "inside the hill points" }, { 0x1B9, -1, F_POINTS, 1, -16, 15, "outside the hill points" },
	{ 0x1BA, -1, F_POINTS, 2, -16, 15, "uncontested hill bonus" }, { 0x1BB, -1, F_POINTS, 3, -16, 15, "kill points" }, { 0 },
};
static struct gv_field const gv_sandbox[] =
{
	{ 0x1B0, -1, F_FLAGS, 0, 0, 1, "flags" }, { 0x1B1, -1, F_SETTINGS, 0, 0, 3, "edit mode" },
	{ 0x1B2, -2, F_SETTINGS, 1, 0, 63, "respawn time" }, { 0 },
};
static struct gv_field const gv_vip[] =
{
	{ 0x1B0, -2, F_SCORE, 0, 0, 1023, "score to win" }, { 0x1B2, 2, F_FLAGS, 0, 0, 7, "flags" },
	{ 0x1B4, -1, F_POINTS, 0, -16, 15, "kill points" }, { 0x1B5, -1, F_POINTS, 1, -16, 15, "takedown points" },
	{ 0x1B6, -1, F_POINTS, 2, -16, 15, "kill as VIP points" }, { 0x1B7, -1, F_POINTS, 3, -16, 15, "VIP death points" },
	{ 0x1B8, -1, F_POINTS, 4, -16, 15, "destination points" }, { 0x1B9, -1, F_POINTS, 5, -16, 15, "suicide points" },
	{ 0x1BA, -1, F_POINTS, 6, -16, 15, "betrayal points" }, { 0x1BB, -1, F_POINTS, 7, -16, 15, "VIP suicide points" },
	{ 0x1BC, 1, F_SETTINGS, 0, 0, 3, "VIP selection" }, { 0x1BD, 1, F_SETTINGS, 1, 0, 15, "zone movement" },
	{ 0x1BE, 1, F_SETTINGS, 2, 0, 1, "zone order" }, { 0x1C0, 2, F_SETTINGS, 3, 0, 63, "influence radius" }, { 0 },
};
static struct gv_field const gv_juggernaut[] =
{
	{ 0x1B0, -2, F_SCORE, 0, 0, 511, "score to win" }, { 0x1B2, -2, F_SETTINGS, 0, -32768, 32767, "(spare)" },
	{ 0x1B4, 1, F_SETTINGS, 1, 0, 2, "initial juggernaut" }, { 0x1B5, 1, F_SETTINGS, 2, 0, 3, "next juggernaut" },
	{ 0x1B6, 1, F_FLAGS, 0, 0, 7, "flags" }, { 0x1B7, 1, F_SETTINGS, 3, 0, 10, "zone movement" },
	{ 0x1B8, 1, F_SETTINGS, 4, 0, 1, "zone order" }, { 0x1B9, -1, F_POINTS, 0, -16, 15, "kill points" },
	{ 0x1BA, -1, F_POINTS, 1, -16, 15, "juggernaut kill points" }, { 0x1BB, -1, F_POINTS, 2, -16, 15, "kill as juggernaut points" },
	{ 0x1BC, -1, F_POINTS, 3, -16, 15, "destination points" }, { 0x1BD, -1, F_POINTS, 4, -16, 15, "suicide points" },
	{ 0x1BE, -1, F_POINTS, 5, -16, 15, "betrayal points" }, { 0x1BF, 1, F_SETTINGS, 5, 0, 15, "juggernaut delay" }, { 0 },
};
static struct gv_field const gv_territories[] =
{
	{ 0x1B0, 2, F_FLAGS, 0, 0, 3, "flags" }, { 0x1B2, -2, F_SETTINGS, 0, 0, 3, "respawn on capture" },
	{ 0x1B4, -2, F_SETTINGS, 1, 0, 127, "capture time" }, { 0x1B6, -2, F_SETTINGS, 2, -1, 1023, "sudden death time" }, { 0 },
};
static struct gv_field const gv_assault[] =
{
	{ 0x1B0, -2, F_FLAGS, 0, 0, 1, "flags" }, { 0x1B2, -2, F_SETTINGS, 0, 0, 7, "respawn" },
	{ 0x1B4, -2, F_SETTINGS, 1, 0, 3, "game type" }, { 0x1B6, -2, F_SETTINGS, 2, 0, 7, "enemy bomb waypoint" },
	{ 0x1B8, -2, F_SCORE, 0, 0, 63, "score to win" }, { 0x1BA, -2, F_SETTINGS, 3, -256, 255, "sudden death time" },
	{ 0x1BC, -2, F_SETTINGS, 4, 0, 63, "bomb reset time" }, { 0x1BE, -2, F_SETTINGS, 5, 0, 31, "bomb arming time" },
	{ 0x1C0, -2, F_SETTINGS, 6, 0, 31, "bomb disarming time" }, { 0x1C2, -2, F_SETTINGS, 7, 0, 31, "bomb fuse time" }, { 0 },
};
static struct gv_field const gv_infection[] =
{
	{ 0x1B0, -1, F_FLAGS, 0, 0, 1, "flags" }, { 0x1B1, -1, F_SETTINGS, 0, 0, 3, "safe havens" },
	{ 0x1B2, -1, F_SETTINGS, 1, 0, 3, "next zombie" }, { 0x1B3, -1, F_SETTINGS, 2, 0, 31, "initial zombie count" },
	{ 0x1B4, 2, F_SETTINGS, 3, 0, 127, "safe haven movement time" }, { 0x1B6, -1, F_POINTS, 0, -16, 15, "zombie kill points" },
	{ 0x1B7, -1, F_POINTS, 1, -16, 15, "infection points" }, { 0x1B8, -1, F_POINTS, 2, -16, 15, "safe haven arrival points" },
	{ 0x1B9, -1, F_POINTS, 3, -16, 15, "suicide points" }, { 0x1BA, -1, F_POINTS, 4, -16, 15, "betrayal points" },
	{ 0x1BB, -1, F_POINTS, 5, -16, 15, "last man bonus points" }, { 0 },
};
static struct gv_field const *const gv_engine_fields[NUMBER_OF_H3SF_ENGINES] =
{
	NULL, gv_ctf, gv_slayer, gv_oddball, gv_king, gv_sandbox, gv_vip, gv_juggernaut, gv_territories, gv_assault, gv_infection,
};

static char const *const gv_engine_names[NUMBER_OF_H3SF_ENGINES] =
{
	"none", "Capture the Flag", "Slayer", "Oddball", "King of the Hill", "Forge", "VIP", "Juggernaut", "Territories", "Assault", "Infection",
};

static int32_t gv_get(struct h3sf_game_variant const *v, struct gv_field const *f)
{
	switch (f->what)
	{
	case F_FLAGS: return v->engine_flags;
	case F_SCORE: return v->score_to_win;
	case F_POINTS: return v->points[f->index];
	default: return v->settings[f->index];
	}
}

static void gv_set(struct h3sf_game_variant *v, struct gv_field const *f, int32_t value)
{
	switch (f->what)
	{
	case F_FLAGS: v->engine_flags = value; break;
	case F_SCORE: v->score_to_win = (int16_t)value; break;
	case F_POINTS: v->points[f->index] = (int16_t)value; break;
	default: v->settings[f->index] = (int16_t)value; break;
	}
}

static int32_t gv_field_read(struct h3sf_in const *in, size_t at, struct gv_field const *f)
{
	switch (f->size)
	{
	case 1: return in8(in, at);
	case -1: return (int8_t)in8(in, at);
	case 2: return in16(in, at);
	case -2: return (int16_t)in16(in, at);
	default: return (int32_t)in32(in, at);
	}
}

static void gv_field_write(uint8_t *p, struct gv_field const *f, int32_t value)
{
	switch (f->size)
	{
	case 1: case -1: p[0] = (uint8_t)value; break;
	case 2: case -2: out16(p, (uint16_t)value); break;
	default: out32(p, (uint32_t)value); break;
	}
}

static int engine_file_type(int32_t engine)
{
	static int const types[NUMBER_OF_H3SF_ENGINES] =
	{
		-1, _h3sf_file_ctf, _h3sf_file_slayer, _h3sf_file_oddball, _h3sf_file_king, -1, _h3sf_file_vip, _h3sf_file_juggernaut,
		_h3sf_file_territories, _h3sf_file_assault, _h3sf_file_infection,
	};

	return engine > 0 && engine < NUMBER_OF_H3SF_ENGINES ? types[engine] : -1;
}

int h3sf_game_variant_read(uint8_t const *data, struct h3sf_blf const *blf, struct h3sf_game_variant *v, char *why, size_t why_size)
{
	static char const *const trait_names[NUMBER_OF_H3SF_TRAITS] =
	{
		"respawn", "base player", "red powerup", "blue powerup", "yellow powerup", "game type's first", "game type's second",
		"game type's third", "game type's fourth",
	};
	static unsigned short const base_traits[5] = { GV_RESPAWN_TRAITS, GV_BASE_TRAITS, GV_RED_TRAITS, GV_BLUE_TRAITS, GV_YELLOW_TRAITS };
	struct h3sf_in in;
	struct h3sf_chunk const *chunk;
	struct gv_field const *f;
	size_t at, o;
	int k;

	memset(v, 0, sizeof(*v));
	if (!data || !blf || !blf->size)
		return why_set(why, why_size, "no file");
	in.data = data + blf->start;
	in.size = blf->size;
	in.big_endian = blf->big_endian;
	if (!content_header_read(&in, blf, &v->header, why, why_size))
		return 0;
	chunk = h3sf_blf_chunk(blf, "mpvr", 3);
	if (!chunk)
		return why_set(why, why_size, "it has no game variant");
	if (chunk->size != BLF_HEAD_SIZE + H3SF_GAME_VARIANT_PAYLOAD_SIZE)
		return why_set(why, why_size, "its game variant is %lu bytes, not the Xbox 360's %d", (unsigned long)chunk->size - BLF_HEAD_SIZE,
			H3SF_GAME_VARIANT_PAYLOAD_SIZE);
	at = chunk->offset + BLF_HEAD_SIZE;
	memcpy(v->payload, in.data + at, H3SF_GAME_VARIANT_PAYLOAD_SIZE);
	v->engine = (int32_t)in32(&in, at);
	if (v->engine < _h3sf_engine_ctf || v->engine >= NUMBER_OF_H3SF_ENGINES)
		return why_set(why, why_size, "its game engine (%ld) is none of Halo 3's", (long)v->engine);
	o = at + GV_OBJECT;
	v->checksum = in32(&in, o + GV_CHECKSUM);
	metadata_read(&in, o + GV_METADATA, &v->metadata);
	if (!metadata_check(&v->metadata, "its game variant's", why, why_size))
		return 0;
	if (v->engine != _h3sf_engine_sandbox && (v->metadata.file_type != engine_file_type(v->engine) ||
		v->header.metadata.file_type != engine_file_type(v->engine)))
	{
		return why_set(why, why_size, "it says it is a %s variant but its file type is %ld", gv_engine_names[v->engine],
			(long)v->header.metadata.file_type);
	}
	v->miscellaneous_flags = in8(&in, o + GV_MISCELLANEOUS);
	v->round_minutes = in8(&in, o + GV_MISCELLANEOUS + 1);
	v->rounds = in8(&in, o + GV_MISCELLANEOUS + 2);
	v->early_victory_rounds = in8(&in, o + GV_MISCELLANEOUS + 3);
	v->respawn_flags = in8(&in, o + GV_RESPAWN);
	v->lives = in8(&in, o + GV_RESPAWN + 1);
	v->team_lives = in8(&in, o + GV_RESPAWN + 2);
	v->respawn_seconds = in8(&in, o + GV_RESPAWN + 3);
	v->suicide_seconds = in8(&in, o + GV_RESPAWN + 4);
	v->betrayal_seconds = in8(&in, o + GV_RESPAWN + 5);
	v->respawn_growth_seconds = in8(&in, o + GV_RESPAWN + 6);
	v->respawn_traits_seconds = in8(&in, o + GV_RESPAWN + 7);
	v->social_flags = in16(&in, o + GV_SOCIAL);
	v->team_changing = (int16_t)in16(&in, o + GV_SOCIAL + 2);
	v->map_flags = in32(&in, o + GV_MAP);
	v->weapon_set = (int16_t)in16(&in, o + GV_WEAPON_SET);
	v->vehicle_set = (int16_t)in16(&in, o + GV_VEHICLE_SET);
	for (k = 0; k < 3; k++)
		v->powerup_seconds[k] = in8(&in, o + GV_POWERUP_SECONDS + (size_t)k);
	v->variant_flags = in16(&in, o + GV_FLAGS);
	v->team_scoring = (int16_t)in16(&in, o + GV_TEAM_SCORING);
	for (k = 0; k < 5; k++)
		traits_read(&in, o + base_traits[k], &v->traits[k]);
	for (k = 0; k < 4; k++)
	{
		if (gv_engine_traits[v->engine][k])
			traits_read(&in, o + gv_engine_traits[v->engine][k], &v->traits[_h3sf_traits_engine_first + k]);
		else
			traits_unchanged(&v->traits[_h3sf_traits_engine_first + k]);
	}
	for (f = gv_engine_fields[v->engine]; f && f->name; f++)
		gv_set(v, f, gv_field_read(&in, o + f->at, f));
	/* every value in the original's range */
	if (v->miscellaneous_flags > 7 || v->round_minutes > 60 || v->rounds > 15 || v->early_victory_rounds > 15)
		return why_set(why, why_size, "its round options are out of range (%d min, %d rounds)", v->round_minutes, v->rounds);
	if (v->respawn_flags > 15 || v->lives > 63 || v->team_lives > 127)
		return why_set(why, why_size, "its respawn options are out of range (%d lives, %d a team)", v->lives, v->team_lives);
	if (v->social_flags > 31 || v->team_changing < 0 || v->team_changing > 2)
		return why_set(why, why_size, "its social options are out of range");
	if (v->map_flags > 3 || v->weapon_set < -2 || v->vehicle_set < -2)
		return why_set(why, why_size, "its map options are out of range");
	if (v->variant_flags > 1 || v->team_scoring < 0 || v->team_scoring > 7)
		return why_set(why, why_size, "its team scoring (%d) is out of range", v->team_scoring);
	for (k = 0; k < NUMBER_OF_H3SF_TRAITS; k++)
	{
		if (!traits_check(&v->traits[k], trait_names[k], why, why_size))
			return 0;
	}
	for (f = gv_engine_fields[v->engine]; f && f->name; f++)
	{
		int32_t value = gv_get(v, f);

		if (value < f->least || value > f->most)
			return why_set(why, why_size, "its %s %s is %ld, out of the original's range", gv_engine_names[v->engine], f->name, (long)value);
	}
	return 1;
}

void h3sf_game_variant_clear(struct h3sf_game_variant *v, int32_t engine)
{
	int k;

	memset(v, 0, sizeof(*v));
	v->engine = engine;
	v->weapon_set = v->vehicle_set = -1;
	for (k = 0; k < NUMBER_OF_H3SF_TRAITS; k++)
		traits_unchanged(&v->traits[k]);
}

size_t h3sf_game_variant_write(struct h3sf_game_variant const *v, uint8_t *out, size_t room)
{
	static unsigned short const base_traits[5] = { GV_RESPAWN_TRAITS, GV_BASE_TRAITS, GV_RED_TRAITS, GV_BLUE_TRAITS, GV_YELLOW_TRAITS };
	size_t const chunk = 0x138, end = chunk + BLF_HEAD_SIZE + H3SF_GAME_VARIANT_PAYLOAD_SIZE;
	struct gv_field const *f;
	uint8_t *p, *o;
	int k;

	if (!v || !out || room < H3SF_GAME_VARIANT_FILE_SIZE || v->engine < _h3sf_engine_ctf || v->engine >= NUMBER_OF_H3SF_ENGINES)
		return 0;
	memset(out, 0, H3SF_GAME_VARIANT_FILE_SIZE);
	file_head_write(out, "game var", &v->header);
	out32(out + chunk, fourcc("mpvr"));
	out32(out + chunk + 4, BLF_HEAD_SIZE + H3SF_GAME_VARIANT_PAYLOAD_SIZE);
	out16(out + chunk + 8, 3);
	out16(out + chunk + 10, 1);
	p = out + chunk + BLF_HEAD_SIZE;
	memcpy(p, v->payload, H3SF_GAME_VARIANT_PAYLOAD_SIZE);
	out32(p, (uint32_t)v->engine);
	o = p + GV_OBJECT;
	out32(o + GV_CHECKSUM, v->checksum);
	metadata_write(o + GV_METADATA, &v->metadata);
	o[GV_MISCELLANEOUS] = v->miscellaneous_flags;
	o[GV_MISCELLANEOUS + 1] = v->round_minutes;
	o[GV_MISCELLANEOUS + 2] = v->rounds;
	o[GV_MISCELLANEOUS + 3] = v->early_victory_rounds;
	o[GV_RESPAWN] = v->respawn_flags;
	o[GV_RESPAWN + 1] = v->lives;
	o[GV_RESPAWN + 2] = v->team_lives;
	o[GV_RESPAWN + 3] = v->respawn_seconds;
	o[GV_RESPAWN + 4] = v->suicide_seconds;
	o[GV_RESPAWN + 5] = v->betrayal_seconds;
	o[GV_RESPAWN + 6] = v->respawn_growth_seconds;
	o[GV_RESPAWN + 7] = v->respawn_traits_seconds;
	out16(o + GV_SOCIAL, v->social_flags);
	out16(o + GV_SOCIAL + 2, (uint16_t)v->team_changing);
	out32(o + GV_MAP, v->map_flags);
	out16(o + GV_WEAPON_SET, (uint16_t)v->weapon_set);
	out16(o + GV_VEHICLE_SET, (uint16_t)v->vehicle_set);
	for (k = 0; k < 3; k++)
		o[GV_POWERUP_SECONDS + k] = v->powerup_seconds[k];
	out16(o + GV_FLAGS, v->variant_flags);
	out16(o + GV_TEAM_SCORING, (uint16_t)v->team_scoring);
	for (k = 0; k < 5; k++)
		traits_write(o + base_traits[k], &v->traits[k]);
	for (k = 0; k < 4; k++)
	{
		if (gv_engine_traits[v->engine][k])
			traits_write(o + gv_engine_traits[v->engine][k], &v->traits[_h3sf_traits_engine_first + k]);
	}
	for (f = gv_engine_fields[v->engine]; f && f->name; f++)
		gv_field_write(o + f->at, f, gv_get(v, f));
	file_end_write(out, end);
	return H3SF_GAME_VARIANT_FILE_SIZE;
}

/* ---------- a map variant */

enum
{
	MV_OBJECT = 0x10,                  /* (the chunk's head and four bytes, then the map variant object) */
	MV_VERSION = 0xF8,
	MV_SCENARIO_OBJECTS = 0xFA,
	MV_VARIANT_OBJECTS = 0xFC,
	MV_QUOTA_COUNT = 0xFE,
	MV_MAP_ID = 0x100,
	MV_BOUNDS = 0x104,
	MV_ENGINE_SUBTYPE = 0x11C,
	MV_BUDGET = 0x120,
	MV_SPENT = 0x124,
	MV_FLAG = 0x128,
	MV_BUILT_IN = 0x129,
	MV_SIGNATURE_HASH = 0x12C,
	MV_OBJECTS = 0x130,
	MV_OBJECT_SIZE = 0x54,
	MV_TYPE_START = 0xD330,
	MV_QUOTAS = 0xD34C,
	MV_QUOTA_SIZE = 12,
	MV_SIMULATION = 0xDF4C,
};

static int finite3(float const *v)
{
	return __builtin_isfinite(v[0]) && __builtin_isfinite(v[1]) && __builtin_isfinite(v[2]);
}

static float length3(float const *v)
{
	return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

int h3sf_map_variant_read(uint8_t const *data, struct h3sf_blf const *blf, struct h3sf_map_variant *v, char *why, size_t why_size)
{
	struct h3sf_in in;
	struct h3sf_chunk const *chunk;
	size_t o;
	long i;
	int k;

	memset(v, 0, sizeof(*v));
	if (!data || !blf || !blf->size)
		return why_set(why, why_size, "no file");
	in.data = data + blf->start;
	in.size = blf->size;
	in.big_endian = blf->big_endian;
	if (!content_header_read(&in, blf, &v->header, why, why_size))
		return 0;
	if (v->header.metadata.file_type != _h3sf_file_map_variant)
		return why_set(why, why_size, "its content header says it is no map variant (file type %ld)", (long)v->header.metadata.file_type);
	chunk = h3sf_blf_chunk(blf, "mapv", H3SF_MAP_VARIANT_VERSION);
	if (!chunk)
		return why_set(why, why_size, "it has no map variant");
	if (chunk->size != MV_OBJECT + H3SF_MAP_VARIANT_SIZE)
		return why_set(why, why_size, "its map variant is %lu bytes, not the Xbox 360's %d", (unsigned long)chunk->size, MV_OBJECT + H3SF_MAP_VARIANT_SIZE);
	o = chunk->offset + MV_OBJECT;
	metadata_read(&in, o, &v->metadata);
	if (!metadata_check(&v->metadata, "its map variant's", why, why_size))
		return 0;
	v->version = (int16_t)in16(&in, o + MV_VERSION);
	v->scenario_objects = (int16_t)in16(&in, o + MV_SCENARIO_OBJECTS);
	v->variant_objects = (int16_t)in16(&in, o + MV_VARIANT_OBJECTS);
	v->quota_count = (int16_t)in16(&in, o + MV_QUOTA_COUNT);
	v->map_id = (int32_t)in32(&in, o + MV_MAP_ID);
	for (k = 0; k < 6; k++)
		v->bounds[k] = inf32(&in, o + MV_BOUNDS + 4 * (size_t)k);
	v->engine_subtype = (int32_t)in32(&in, o + MV_ENGINE_SUBTYPE);
	v->budget = inf32(&in, o + MV_BUDGET);
	v->spent = inf32(&in, o + MV_SPENT);
	v->flag = in8(&in, o + MV_FLAG);
	v->built_in = in8(&in, o + MV_BUILT_IN);
	v->map_signature_hash = in32(&in, o + MV_SIGNATURE_HASH);
	if (v->version != H3SF_MAP_VARIANT_VERSION)
		return why_set(why, why_size, "its map variant's version is %d, not %d", v->version, H3SF_MAP_VARIANT_VERSION);
	if (v->variant_objects < 0 || v->variant_objects > H3SF_MAP_VARIANT_OBJECTS || v->scenario_objects < 0 ||
		v->scenario_objects > v->variant_objects || v->quota_count < 0 || v->quota_count > H3SF_MAP_VARIANT_QUOTAS)
	{
		return why_set(why, why_size, "its counts are not a map variant's (%d objects, %d the map's, %d quotas)", v->variant_objects,
			v->scenario_objects, v->quota_count);
	}
	if (v->map_id <= 0 || v->map_id != v->metadata.map_id || v->map_id != v->header.metadata.map_id)
		return why_set(why, why_size, "its map ids don't agree (%ld, %ld, %ld)", (long)v->map_id, (long)v->metadata.map_id,
			(long)v->header.metadata.map_id);
	for (k = 0; k < 6; k++)
	{
		if (!__builtin_isfinite(v->bounds[k]) || fabsf(v->bounds[k]) > 100000.0f)
			return why_set(why, why_size, "its bounds are not numbers");
	}
	for (k = 0; k < 3; k++)
	{
		if (v->bounds[2 * k] > v->bounds[2 * k + 1])
			return why_set(why, why_size, "its bounds are inside out");
	}
	if (!__builtin_isfinite(v->budget) || !__builtin_isfinite(v->spent) || v->budget < 0.0f || v->spent < 0.0f || v->budget > 1.0e6f || v->spent > 1.0e6f)
		return why_set(why, why_size, "its budget is not a number");
	if (v->engine_subtype < 0 || v->engine_subtype > 15 || v->built_in > 1)
		return why_set(why, why_size, "its game engine subtype is out of range");
	for (i = 0; i < H3SF_MAP_VARIANT_OBJECTS; i++)
	{
		struct h3sf_map_variant_object *ob = &v->objects[i];
		size_t at = o + MV_OBJECTS + MV_OBJECT_SIZE * (size_t)i;

		ob->flags = in16(&in, at);
		ob->reuse_timeout = (int16_t)in16(&in, at + 2);
		ob->object_index = (int32_t)in32(&in, at + 4);
		ob->helper_object_index = (int32_t)in32(&in, at + 8);
		ob->quota = (int32_t)in32(&in, at + 0xC);
		for (k = 0; k < 3; k++)
		{
			ob->position[k] = inf32(&in, at + 0x10 + 4 * (size_t)k);
			ob->forward[k] = inf32(&in, at + 0x1C + 4 * (size_t)k);
			ob->up[k] = inf32(&in, at + 0x28 + 4 * (size_t)k);
		}
		ob->parent_id = in32(&in, at + 0x34);
		ob->parent_bsp = (int16_t)in16(&in, at + 0x38);
		ob->parent_type = (int8_t)in8(&in, at + 0x3A);
		ob->parent_source = (int8_t)in8(&in, at + 0x3B);
		ob->engine_flags = in16(&in, at + 0x3C);
		ob->placement_flags = in8(&in, at + 0x3E);
		ob->team = in8(&in, at + 0x3F);
		ob->shared = in8(&in, at + 0x40);
		ob->spawn_seconds = in8(&in, at + 0x41);
		ob->type = in8(&in, at + 0x42);
		ob->shape = in8(&in, at + 0x43);
		ob->width = inf32(&in, at + 0x44);
		ob->length = inf32(&in, at + 0x48);
		ob->top = inf32(&in, at + 0x4C);
		ob->bottom = inf32(&in, at + 0x50);
		if (i >= v->variant_objects || !ob->flags)
			continue;
		/* (what the original packs of an object, checked as it packs them: the rest it never reads back) */
		if (ob->quota < -1 || ob->quota >= v->quota_count)
			return why_set(why, why_size, "object %ld names quota %ld of %d", i, (long)ob->quota, v->quota_count);
		if (ob->flags & ~0x3FF)
			return why_set(why, why_size, "object %ld has flags no object has", i);
		if ((ob->flags & 0x02) || i >= v->scenario_objects)
		{
			float const slack = 0.5f;

			if (!finite3(ob->position) || !finite3(ob->forward) || !finite3(ob->up))
				return why_set(why, why_size, "object %ld's place is not numbers", i);
			for (k = 0; k < 3; k++)
			{
				if (ob->position[k] < v->bounds[2 * k] - slack || ob->position[k] > v->bounds[2 * k + 1] + slack)
					return why_set(why, why_size, "object %ld lies outside the variant's bounds", i);
			}
			if (fabsf(length3(ob->forward) - 1.0f) > 0.05f || fabsf(length3(ob->up) - 1.0f) > 0.05f)
				return why_set(why, why_size, "object %ld's axes are no directions", i);
			if (ob->shape > 3 || ob->team > 9)
				return why_set(why, why_size, "object %ld's boundary or team is none Halo 3 has", i);
			if (ob->shape && (!__builtin_isfinite(ob->width) || !__builtin_isfinite(ob->length) || !__builtin_isfinite(ob->top) || !__builtin_isfinite(ob->bottom) ||
				ob->width < 0.0f || ob->width > 60.0f || ob->length < 0.0f || ob->length > 60.0f || ob->top < 0.0f || ob->top > 60.0f ||
				ob->bottom < 0.0f || ob->bottom > 60.0f))
			{
				return why_set(why, why_size, "object %ld's boundary is out of range", i);
			}
		}
	}
	for (k = 0; k < H3SF_OBJECT_TYPES; k++)
	{
		v->type_start[k] = (int16_t)in16(&in, o + MV_TYPE_START + 2 * (size_t)k);
		if (v->type_start[k] < -1 || v->type_start[k] > v->scenario_objects)
			return why_set(why, why_size, "its object type starts are out of range");
	}
	for (i = 0; i < H3SF_MAP_VARIANT_QUOTAS; i++)
	{
		struct h3sf_map_variant_quota *q = &v->quotas[i];
		size_t at = o + MV_QUOTAS + MV_QUOTA_SIZE * (size_t)i;

		q->definition = in32(&in, at);
		q->minimum = in8(&in, at + 4);
		q->maximum = in8(&in, at + 5);
		q->placed = in8(&in, at + 6);
		q->maximum_allowed = in8(&in, at + 7);
		q->price = inf32(&in, at + 8);
		if (i < v->quota_count && (!__builtin_isfinite(q->price) || q->price > 1.0e6f || q->price < -1.0f))
			return why_set(why, why_size, "quota %ld's price is not a number", i);
	}
	for (k = 0; k < H3SF_SIMULATION_INDICES; k++)
		v->simulation[k] = (int32_t)in32(&in, o + MV_SIMULATION + 4 * (size_t)k);
	return 1;
}

size_t h3sf_map_variant_write(struct h3sf_map_variant const *v, uint8_t *out, size_t room)
{
	size_t const chunk = 0x138, end = chunk + MV_OBJECT + H3SF_MAP_VARIANT_SIZE;
	uint8_t *o;
	long i;
	int k;

	if (!v || !out || room < H3SF_MAP_VARIANT_FILE_SIZE)
		return 0;
	memset(out, 0, H3SF_MAP_VARIANT_FILE_SIZE);
	file_head_write(out, "map variant", &v->header);
	out32(out + chunk, fourcc("mapv"));
	out32(out + chunk + 4, MV_OBJECT + H3SF_MAP_VARIANT_SIZE);
	out16(out + chunk + 8, H3SF_MAP_VARIANT_VERSION);
	out16(out + chunk + 10, 1);
	o = out + chunk + MV_OBJECT;
	metadata_write(o, &v->metadata);
	out16(o + MV_VERSION, (uint16_t)v->version);
	out16(o + MV_SCENARIO_OBJECTS, (uint16_t)v->scenario_objects);
	out16(o + MV_VARIANT_OBJECTS, (uint16_t)v->variant_objects);
	out16(o + MV_QUOTA_COUNT, (uint16_t)v->quota_count);
	out32(o + MV_MAP_ID, (uint32_t)v->map_id);
	for (k = 0; k < 6; k++)
		outf32(o + MV_BOUNDS + 4 * k, v->bounds[k]);
	out32(o + MV_ENGINE_SUBTYPE, (uint32_t)v->engine_subtype);
	outf32(o + MV_BUDGET, v->budget);
	outf32(o + MV_SPENT, v->spent);
	o[MV_FLAG] = v->flag;
	o[MV_BUILT_IN] = v->built_in;
	out32(o + MV_SIGNATURE_HASH, v->map_signature_hash);
	for (i = 0; i < H3SF_MAP_VARIANT_OBJECTS; i++)
	{
		struct h3sf_map_variant_object const *ob = &v->objects[i];
		uint8_t *p = o + MV_OBJECTS + MV_OBJECT_SIZE * i;

		out16(p, ob->flags);
		out16(p + 2, (uint16_t)ob->reuse_timeout);
		out32(p + 4, (uint32_t)ob->object_index);
		out32(p + 8, (uint32_t)ob->helper_object_index);
		out32(p + 0xC, (uint32_t)ob->quota);
		for (k = 0; k < 3; k++)
		{
			outf32(p + 0x10 + 4 * k, ob->position[k]);
			outf32(p + 0x1C + 4 * k, ob->forward[k]);
			outf32(p + 0x28 + 4 * k, ob->up[k]);
		}
		out32(p + 0x34, ob->parent_id);
		out16(p + 0x38, (uint16_t)ob->parent_bsp);
		p[0x3A] = (uint8_t)ob->parent_type;
		p[0x3B] = (uint8_t)ob->parent_source;
		out16(p + 0x3C, ob->engine_flags);
		p[0x3E] = ob->placement_flags;
		p[0x3F] = ob->team;
		p[0x40] = ob->shared;
		p[0x41] = ob->spawn_seconds;
		p[0x42] = ob->type;
		p[0x43] = ob->shape;
		outf32(p + 0x44, ob->width);
		outf32(p + 0x48, ob->length);
		outf32(p + 0x4C, ob->top);
		outf32(p + 0x50, ob->bottom);
	}
	for (k = 0; k < H3SF_OBJECT_TYPES; k++)
		out16(o + MV_TYPE_START + 2 * k, (uint16_t)v->type_start[k]);
	for (i = 0; i < H3SF_MAP_VARIANT_QUOTAS; i++)
	{
		struct h3sf_map_variant_quota const *q = &v->quotas[i];
		uint8_t *p = o + MV_QUOTAS + MV_QUOTA_SIZE * i;

		out32(p, q->definition);
		p[4] = q->minimum;
		p[5] = q->maximum;
		p[6] = q->placed;
		p[7] = q->maximum_allowed;
		outf32(p + 8, q->price);
	}
	for (k = 0; k < H3SF_SIMULATION_INDICES; k++)
		out32(o + MV_SIMULATION + 4 * k, (uint32_t)v->simulation[k]);
	file_end_write(out, end);
	return H3SF_MAP_VARIANT_FILE_SIZE;
}
