/*
H3_SAVED_FILES_TEST.C

Halo 3's Xbox 360 saved files (port/linux/game/halo2/h3_saved_files.c), tested on files this test makes itself
(tools/test_h3_saved_files.py): a game variant of every game engine and a map variant written, read back field by
field and written again byte for byte; one found inside other bytes, as in a save package; and every kind of damaged
or foreign file refused, with its reason. A line "ok NAME" for each check that holds, "FAIL NAME: ..." otherwise.

h3_saved_files_test --seeds DIR: the game variant and map variant files written to DIR as well (the fuzz target's
seeds).
*/

#include "../game/halo2/h3_package.h"
#include "../game/halo2/h3_saved_files.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void check(int holds, char const *name, char const *detail)
{
	if (holds)
		printf("ok %s\n", name);
	else
	{
		printf("FAIL %s: %s\n", name, detail ? detail : "");
		failures++;
	}
}

static void put32(uint8_t *p, uint32_t value)
{
	p[0] = (uint8_t)(value >> 24); p[1] = (uint8_t)(value >> 16); p[2] = (uint8_t)(value >> 8); p[3] = (uint8_t)value;
}

static void name_set(uint16_t *name, char const *text)
{
	int k;

	for (k = 0; k < H3SF_NAME_LENGTH - 1 && text[k]; k++)
		name[k] = (uint16_t)(unsigned char)text[k];
}

/* ---------- a game variant */

static void game_variant_make(struct h3sf_game_variant *v, int32_t engine)
{
	static int32_t const file_types[NUMBER_OF_H3SF_ENGINES] = { -1, 1, 2, 3, 4, -1, 9, 5, 6, 7, 8 };
	int k;

	h3sf_game_variant_clear(v, engine);
	v->header.build_number = 11855;
	v->header.scenario_slot = 3;
	v->metadata.unique_id = 0x1122334455667788ull + (uint64_t)engine;
	name_set(v->metadata.name, "Test Variant");
	snprintf(v->metadata.description, sizeof(v->metadata.description), "a test's own variant");
	snprintf(v->metadata.author, sizeof(v->metadata.author), "tester");
	v->metadata.file_type = file_types[engine];
	v->metadata.size_in_bytes = H3SF_GAME_VARIANT_FILE_SIZE;
	v->metadata.map_id = -1;
	v->metadata.game_engine_type = engine;
	v->header.metadata = v->metadata;
	v->checksum = 0xCAFEF00Du;
	v->miscellaneous_flags = 3;
	v->round_minutes = 12;
	v->rounds = 3;
	v->early_victory_rounds = 2;
	v->respawn_flags = 1;
	v->lives = 5;
	v->team_lives = 20;
	v->respawn_seconds = 7;
	v->suicide_seconds = 10;
	v->betrayal_seconds = 5;
	v->respawn_growth_seconds = 2;
	v->respawn_traits_seconds = 4;
	v->social_flags = 0x11;
	v->team_changing = 1;
	v->map_flags = 3;
	v->weapon_set = 4;
	v->vehicle_set = -1;
	v->powerup_seconds[0] = 10;
	v->powerup_seconds[1] = 20;
	v->powerup_seconds[2] = 30;
	v->team_scoring = 1;
	for (k = 0; k < NUMBER_OF_H3SF_TRAITS; k++)
	{
		struct h3sf_traits *t = &v->traits[k];

		t->damage_resistance = (uint8_t)(k % 13);
		t->shield_multiplier = (uint8_t)(k % 6);
		t->gravity = (uint8_t)(k % 6);
		t->speed = (uint8_t)(k % 11);
		t->primary_weapon = (int8_t)(k - 3);
		t->secondary_weapon = -2;
		t->grenade_count = (int16_t)(k % 3);
		t->waypoint = (uint8_t)(k % 4);
		t->motion_tracker = (uint16_t)(k % 5);
		t->motion_tracker_range = (uint16_t)(k % 8);
	}
	v->score_to_win = 25;
	for (k = 0; k < 13; k++)
		v->points[k] = (int16_t)(k % 2 ? -1 : 2);
	for (k = 0; k < 12; k++)
		v->settings[k] = (int16_t)(k % 2);
}

static int traits_same(struct h3sf_traits const *a, struct h3sf_traits const *b)
{
	return !memcmp(a, b, sizeof(*a));
}

static void test_game_variants(char const *seeds)
{
	static uint8_t bytes[H3SF_GAME_VARIANT_FILE_SIZE], again[H3SF_GAME_VARIANT_FILE_SIZE];
	struct h3sf_game_variant *v = malloc(sizeof(*v)), *w = malloc(sizeof(*w));
	char why[H3SF_WHY_SIZE], name[64];
	struct h3sf_blf blf;
	int32_t engine;

	for (engine = _h3sf_engine_ctf; engine < NUMBER_OF_H3SF_ENGINES; engine++)
	{
		size_t size;
		int read, same;

		game_variant_make(v, engine);
		/* (the engine's own fields kept to what each engine has: the reader checks them) */
		if (engine == _h3sf_engine_sandbox)
			v->metadata.file_type = v->header.metadata.file_type = -1;
		size = h3sf_game_variant_write(v, bytes, sizeof(bytes));
		snprintf(name, sizeof(name), "game_variant_%d_written", (int)engine);
		check(size == H3SF_GAME_VARIANT_FILE_SIZE, name, "size");
		read = h3sf_blf_read(bytes, size, &blf, why, sizeof(why)) && h3sf_game_variant_read(bytes, &blf, w, why, sizeof(why));
		snprintf(name, sizeof(name), "game_variant_%d_read", (int)engine);
		check(read, name, why);
		if (!read)
			continue;
		same = w->engine == v->engine && w->miscellaneous_flags == v->miscellaneous_flags && w->round_minutes == v->round_minutes &&
			w->rounds == v->rounds && w->lives == v->lives && w->team_lives == v->team_lives && w->respawn_seconds == v->respawn_seconds &&
			w->social_flags == v->social_flags && w->map_flags == v->map_flags && w->weapon_set == v->weapon_set &&
			w->vehicle_set == v->vehicle_set && w->team_scoring == v->team_scoring && w->checksum == v->checksum &&
			!memcmp(w->metadata.name, v->metadata.name, sizeof(v->metadata.name)) &&
			!strcmp(w->metadata.description, v->metadata.description) && w->header.build_number == 11855 &&
			w->header.scenario_slot == 3 && blf.big_endian == 1;
		{
			int k;

			for (k = 0; k < NUMBER_OF_H3SF_TRAITS && same; k++)
			{
				/* (an engine without a fourth set reads none: unchanged) */
				if (k < _h3sf_traits_engine_first)
					same = traits_same(&w->traits[k], &v->traits[k]);
			}
		}
		snprintf(name, sizeof(name), "game_variant_%d_fields", (int)engine);
		check(same, name, "a field read back differs");
		size = h3sf_game_variant_write(w, again, sizeof(again));
		snprintf(name, sizeof(name), "game_variant_%d_bytes", (int)engine);
		check(size == H3SF_GAME_VARIANT_FILE_SIZE && !memcmp(bytes, again, size), name, "written again, the bytes differ");
	}
	/* Slayer's own: its score, its points, its leader's traits */
	game_variant_make(v, _h3sf_engine_slayer);
	v->score_to_win = 50;
	v->points[0] = 1;
	v->points[3] = -1;
	v->traits[_h3sf_traits_engine_first].gravity = 1;
	h3sf_game_variant_write(v, bytes, sizeof(bytes));
	check(h3sf_blf_read(bytes, sizeof(bytes), &blf, why, sizeof(why)) && h3sf_game_variant_read(bytes, &blf, w, why, sizeof(why)) &&
		w->score_to_win == 50 && w->points[0] == 1 && w->points[3] == -1 && w->traits[_h3sf_traits_engine_first].gravity == 1,
		"game_variant_slayer_own", why);
	if (seeds)
	{
		char path[1024];
		FILE *file;

		snprintf(path, sizeof(path), "%s/game_variant_slayer.bin", seeds);
		if ((file = fopen(path, "wb")) != NULL)
		{
			fwrite(bytes, 1, sizeof(bytes), file);
			fclose(file);
		}
	}
	/* refused: each with its reason */
	{
		static uint8_t bad[H3SF_GAME_VARIANT_FILE_SIZE];
		struct { char const *name; size_t at; uint8_t value; char const *reason; } const cases[] =
		{
			/* the engine's number (the payload's first word, past the chunk's head) */
			{ "game_variant_engine", 0x138 + 12 + 3, 42, "game engine" },
			/* the round minutes (the object's 0x101, 4 into the payload) */
			{ "game_variant_rounds", 0x138 + 12 + 4 + 0x101, 200, "round options" },
			/* the base traits' damage resistance */
			{ "game_variant_traits", 0x138 + 12 + 4 + 0x130, 40, "traits" },
			/* the chunk's major version */
			{ "game_variant_version", 0x138 + 9, 4, "version Halo 3 doesn't write" },
		};
		size_t k;

		game_variant_make(v, _h3sf_engine_slayer);
		h3sf_game_variant_write(v, bytes, sizeof(bytes));
		for (k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
		{
			int refused;

			memcpy(bad, bytes, sizeof(bad));
			bad[cases[k].at] = cases[k].value;
			why[0] = 0;
			refused = !h3sf_blf_read(bad, sizeof(bad), &blf, why, sizeof(why)) ||
				(h3sf_kind(&blf, why, sizeof(why)) == _h3sf_kind_game_variant ? !h3sf_game_variant_read(bad, &blf, w, why, sizeof(why)) : 1);
			check(refused && strstr(why, cases[k].reason) != NULL, cases[k].name, why);
		}
	}
	free(w);
	free(v);
}

/* ---------- a map variant */

static void map_variant_make(struct h3sf_map_variant *v)
{
	int k;
	long i;

	memset(v, 0, sizeof(*v));
	v->header.build_number = 11855;
	v->header.scenario_slot = 0xFFFF;
	v->metadata.unique_id = 0x0102030405060708ull;
	name_set(v->metadata.name, "Test Map");
	snprintf(v->metadata.description, sizeof(v->metadata.description), "a test's own map variant");
	snprintf(v->metadata.author, sizeof(v->metadata.author), "tester");
	v->metadata.file_type = _h3sf_file_map_variant;
	v->metadata.size_in_bytes = H3SF_MAP_VARIANT_FILE_SIZE;
	v->metadata.map_id = 31;
	v->header.metadata = v->metadata;
	v->version = H3SF_MAP_VARIANT_VERSION;
	v->scenario_objects = 2;
	v->variant_objects = 4;
	v->quota_count = 3;
	v->map_id = 31;
	v->bounds[0] = -50.0f; v->bounds[1] = 50.0f; v->bounds[2] = -40.0f; v->bounds[3] = 40.0f; v->bounds[4] = -10.0f; v->bounds[5] = 30.0f;
	v->engine_subtype = 10;
	v->budget = 500.0f;
	v->spent = 120.0f;
	v->built_in = 0;
	v->map_signature_hash = 0xBD822912u;
	for (i = 0; i < H3SF_MAP_VARIANT_OBJECTS; i++)
	{
		struct h3sf_map_variant_object *o = &v->objects[i];

		o->object_index = o->helper_object_index = o->quota = -1;
		o->parent_id = 0xFFFFFFFFu;
		o->parent_bsp = -1;
		o->parent_type = o->parent_source = -1;
		o->placement_flags = 0x0C;
		o->team = 9;
	}
	/* the map's two: one left alone, one moved; the variant's two: a crate and a hill */
	v->objects[0].flags = 0x09;
	v->objects[0].quota = 0;
	v->objects[1].flags = 0x0B;
	v->objects[1].quota = 1;
	v->objects[1].position[0] = 3.5f; v->objects[1].position[1] = -2.25f; v->objects[1].position[2] = 4.0f;
	v->objects[1].forward[0] = 1.0f;
	v->objects[1].up[2] = 1.0f;
	v->objects[1].type = 1;
	for (k = 2; k < 4; k++)
	{
		struct h3sf_map_variant_object *o = &v->objects[k];

		o->flags = 0x01;
		o->quota = 2;
		o->position[0] = 10.0f * (float)k; o->position[1] = 5.0f; o->position[2] = 1.0f;
		o->forward[1] = 1.0f;
		o->up[0] = 0.6f; o->up[2] = 0.8f;
		o->engine_flags = 0x3FF;
		o->team = (uint8_t)k;
		o->spawn_seconds = 30;
	}
	v->objects[3].type = 18;
	v->objects[3].shape = 2;
	v->objects[3].width = 5.0f; v->objects[3].top = 3.0f; v->objects[3].bottom = 1.0f;
	for (k = 0; k < H3SF_OBJECT_TYPES; k++)
		v->type_start[k] = -1;
	v->type_start[1] = 0;
	v->type_start[2] = 1;
	for (i = 0; i < H3SF_MAP_VARIANT_QUOTAS; i++)
		v->quotas[i].definition = 0xFFFFFFFFu, v->quotas[i].maximum_allowed = 255, v->quotas[i].price = -1.0f;
	v->quotas[0].definition = 0xE1230456u; v->quotas[0].price = 0.0f;
	v->quotas[1].definition = 0xE1240457u; v->quotas[1].price = 10.0f; v->quotas[1].maximum = 2;
	v->quotas[2].definition = 0xE1250458u; v->quotas[2].price = 5.0f; v->quotas[2].maximum = 8; v->quotas[2].placed = 2;
	for (k = 0; k < H3SF_SIMULATION_INDICES; k++)
		v->simulation[k] = -1;
}

static void test_map_variants(char const *seeds)
{
	static uint8_t bytes[H3SF_MAP_VARIANT_FILE_SIZE], again[H3SF_MAP_VARIANT_FILE_SIZE], package[0x20000];
	struct h3sf_map_variant *v = malloc(sizeof(*v)), *w = malloc(sizeof(*w));
	char why[H3SF_WHY_SIZE];
	struct h3sf_blf blf;
	size_t size;
	int read;

	map_variant_make(v);
	size = h3sf_map_variant_write(v, bytes, sizeof(bytes));
	check(size == H3SF_MAP_VARIANT_FILE_SIZE, "map_variant_written", "size");
	read = h3sf_blf_read(bytes, size, &blf, why, sizeof(why)) && h3sf_kind(&blf, why, sizeof(why)) == _h3sf_kind_map_variant &&
		h3sf_map_variant_read(bytes, &blf, w, why, sizeof(why));
	check(read, "map_variant_read", why);
	check(read && w->variant_objects == 4 && w->scenario_objects == 2 && w->quota_count == 3 && w->map_id == 31 &&
		w->map_signature_hash == 0xBD822912u && w->objects[1].position[1] == -2.25f && w->objects[3].shape == 2 &&
		w->objects[3].top == 3.0f && w->objects[2].team == 2 && w->quotas[2].placed == 2 && w->quotas[1].definition == 0xE1240457u &&
		w->type_start[2] == 1 && fabsf(w->bounds[5] - 30.0f) < 0.0001f, "map_variant_fields", "a field read back differs");
	size = h3sf_map_variant_write(w, again, sizeof(again));
	check(size == H3SF_MAP_VARIANT_FILE_SIZE && !memcmp(bytes, again, size), "map_variant_bytes", "written again, the bytes differ");
	if (seeds)
	{
		char path[1024];
		FILE *file;

		snprintf(path, sizeof(path), "%s/map_variant.bin", seeds);
		if ((file = fopen(path, "wb")) != NULL)
		{
			fwrite(bytes, 1, sizeof(bytes), file);
			fclose(file);
		}
	}
	/* inside a package: other bytes before and after it */
	{
		size_t k;

		for (k = 0; k < sizeof(package); k++)
			package[k] = (uint8_t)(k * 31 + 7);
		memcpy(package + 0x1234, "_blf", 4);
		memcpy(package + 0xC000, bytes, sizeof(bytes));
		check(!h3sf_blf_read(package, sizeof(package), &blf, why, sizeof(why)), "package_not_bare", "read as a bare file");
		check(h3sf_blf_find(package, sizeof(package), &blf, why, sizeof(why)) && blf.start == 0xC000 &&
			h3sf_map_variant_read(package, &blf, w, why, sizeof(why)) && w->variant_objects == 4, "package_found", why);
		/* a package whose file is split by one of its own blocks: refused, not misread */
		memmove(package + 0xC000 + 0x3000, package + 0xC000 + 0x2000, sizeof(bytes) - 0x2000);
		memset(package + 0xC000 + 0x2000, 0x5A, 0x1000);
		check(!h3sf_blf_find(package, sizeof(package), &blf, why, sizeof(why)) && strstr(why, "not whole") && !strstr(why, "begin"),
			"package_split", why);
	}
	/* refused: each with its reason */
	{
		static uint8_t bad[H3SF_MAP_VARIANT_FILE_SIZE];
		size_t const o = 0x138 + 0x10;
		struct { char const *name; size_t at; uint32_t value; char const *reason; } const cases[] =
		{
			{ "map_variant_end_total", 0xE1D8 + 12, 0x1000, "cut or added" },
			{ "map_variant_chunk_size", 0x138 + 4, 0x7FFFFFFF, "past the file's end" },
			{ "map_variant_object_count", o + 0xFC, 0x02900000, "counts" },
			{ "map_variant_quota", o + 0x130 + 0x54 * 2 + 0xC, 7, "quota" },
			{ "map_variant_place", o + 0x130 + 0x54 * 2 + 0x10, 0x47000000, "outside the variant's bounds" },
			{ "map_variant_not_number", o + 0x130 + 0x54 * 3 + 0x14, 0x7FC00000, "not numbers" },
			{ "map_variant_axes", o + 0x130 + 0x54 * 3 + 0x28, 0x40000000, "no directions" },
			{ "map_variant_map_ids", o + 0x100, 32, "map ids" },
			{ "map_variant_version", o + 0xF8, 0x000D0000, "version" },
			{ "map_variant_start", 12, 0x12340000, "start-of-file" },
			{ "map_variant_file_type", 0x30 + 16 + 0xB8, 2, "no map variant" },
		};
		size_t k;

		for (k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
		{
			int refused;

			memcpy(bad, bytes, sizeof(bad));
			put32(bad + cases[k].at, cases[k].value);
			why[0] = 0;
			refused = !h3sf_blf_read(bad, sizeof(bad), &blf, why, sizeof(why)) || !h3sf_map_variant_read(bad, &blf, w, why, sizeof(why));
			check(refused && strstr(why, cases[k].reason) != NULL, cases[k].name, why);
		}
		/* cut short */
		check(!h3sf_blf_read(bytes, 0x9000, &blf, why, sizeof(why)) && strstr(why, "past the file's end"), "map_variant_cut", why);
		/* a CRC-32 at its end: right, then wrong */
		{
			static uint8_t crc[H3SF_MAP_VARIANT_FILE_SIZE + 4];
			uint32_t value;

			memcpy(crc, bytes, H3SF_MAP_VARIANT_FILE_SIZE);
			put32(crc + 0xE1D8 + 4, 0x15);
			crc[0xE1D8 + 16] = _h3sf_authentication_crc;
			value = h3sf_crc32(0xFFFFFFFFu, crc, 0xE1D8);
			put32(crc + 0xE1D8 + 17, value);
			check(h3sf_blf_read(crc, sizeof(crc), &blf, why, sizeof(why)) && blf.authentication == _h3sf_authentication_crc, "map_variant_crc_right", why);
			crc[0x500] ^= 1;
			check(!h3sf_blf_read(crc, sizeof(crc), &blf, why, sizeof(why)) && strstr(why, "CRC-32 is wrong"), "map_variant_crc_wrong", why);
		}
		/* signed for the title servers: not a player's file */
		memcpy(bad, bytes, sizeof(bad));
		bad[0xE1D8 + 16] = _h3sf_authentication_signature;
		check(!h3sf_blf_read(bad, sizeof(bad), &blf, why, sizeof(why)) && strstr(why, "signed"), "map_variant_signed", why);
	}
	/* foreign files */
	{
		static uint8_t other[0x200];
		size_t k;

		for (k = 0; k < sizeof(other); k++)
			other[k] = (uint8_t)(k * 13);
		check(!h3sf_blf_read(other, sizeof(other), &blf, why, sizeof(why)) && !h3sf_blf_find(other, sizeof(other), &blf, why, sizeof(why)) &&
			strstr(why, "no Halo 3 file"), "foreign_bytes", why);
		/* the Collection's form: a start chunk, an 'mvar' chunk, the end */
		memset(other, 0, sizeof(other));
		memcpy(other, bytes, 0x30);
		put32(other + 0x30, 0x6D766172); /* mvar */
		put32(other + 0x34, 0x40);
		other[0x38] = 0; other[0x39] = 12;
		put32(other + 0x70, 0x5F656F66); /* _eof */
		put32(other + 0x74, 0x11);
		other[0x79] = 1; other[0x7B] = 1;
		put32(other + 0x7C, 0x70);
		check(h3sf_blf_read(other, 0x81, &blf, why, sizeof(why)) && h3sf_kind(&blf, why, sizeof(why)) == _h3sf_kind_none &&
			strstr(why, "Collection's form"), "collection_map_variant", why);
		/* a little-endian file: its start chunk's mark the other way round */
		{
			static uint8_t little[0x41];

			memcpy(little, "flb_", 4);
			little[4] = 0x30; little[8] = 1; little[10] = 2;
			little[12] = 0xFE; little[13] = 0xFF;
			memcpy(little + 0x30, "foe_", 4);
			little[0x34] = 0x11; little[0x38] = 1; little[0x3A] = 1;
			little[0x3C] = 0x30;
			check(h3sf_blf_read(little, sizeof(little), &blf, why, sizeof(why)) && !blf.big_endian && blf.chunk_count == 2, "little_endian", why);
		}
	}
	free(w);
	free(v);
}

/* ---------- content packages (h3_package.c): every package is this test's own, made by h3pkg_write */

static void hex20(uint8_t const *digest, char *out)
{
	int k;

	for (k = 0; k < 20; k++)
		sprintf(out + 2 * k, "%02x", digest[k]);
}

/* (a test's change to a package's header, its hash made right again: what the reader refuses next is past it) */
static void header_rehash(uint8_t *package)
{
	h3pkg_sha1(package + 0x344, 0xA000 - 0x344, package + 0x32C);
}

static void seed_write(char const *seeds, char const *name, uint8_t const *bytes, size_t size)
{
	char path[1024];
	FILE *file;

	if (!seeds)
		return;
	snprintf(path, sizeof(path), "%s/%s", seeds, name);
	if ((file = fopen(path, "wb")) != NULL)
	{
		fwrite(bytes, 1, size, file);
		fclose(file);
	}
}

/* a package written in a layout and read back: the same bytes, a saved file that reads */
static int package_round_trip(uint8_t const *file, size_t size, struct h3pkg_layout const *layout, uint8_t *package, size_t room,
	size_t *written, struct h3pkg_info *info, char *why, size_t why_size)
{
	static uint16_t const name[] = { 'T', 'e', 's', 't', 0 };
	uint8_t *back = NULL;
	size_t back_size = 0;
	struct h3sf_blf blf;
	int same;

	*written = h3pkg_write(file, size, "sandbox.map", name, layout, package, room);
	if (!*written || *written != h3pkg_write(file, size, "sandbox.map", name, layout, NULL, 0))
	{
		snprintf(why, why_size, "not written");
		return 0;
	}
	if (!h3pkg_read(package, *written, info, &back, &back_size, why, why_size))
		return 0;
	same = back_size == size && !memcmp(back, file, size) && h3sf_blf_read(back, back_size, &blf, why, why_size) && info->display_name[0] == 'T';
	free(back);
	if (!same && !why[0])
		snprintf(why, why_size, "read back, the bytes differ");
	return same;
}

static void test_packages(uint8_t const *map_file, size_t map_size, uint8_t const *game_file, size_t game_size, char const *seeds)
{
	static uint8_t package[0x100000];
	struct h3pkg_layout layout;
	struct h3pkg_info info;
	uint8_t digest[20], *back = NULL;
	char why[H3PKG_WHY_SIZE] = "", text[41];
	size_t written, back_size;
	int ok;

	h3pkg_sha1("abc", 3, digest);
	hex20(digest, text);
	check(!strcmp(text, "a9993e364706816aba3e25717850c26c9cd0d89d"), "sha1_abc", text);
	h3pkg_sha1("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, digest);
	hex20(digest, text);
	check(!strcmp(text, "84983e441c3bd26ebaae4aa1f95129e5e54670f1"), "sha1_two_blocks", text);

	/* the layouts a console may leave a file in: each read back to the same bytes */
	memset(&layout, 0, sizeof(layout));
	ok = package_round_trip(game_file, game_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok && info.file_count == 1 && info.top_level == 0 && !info.one_table && info.file_size == game_size, "package_game_variant", why);
	seed_write(seeds, "package_game_variant.bin", package, written);
	ok = package_round_trip(map_file, map_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok && info.file_consecutive && info.file_first_block == 1, "package_map_variant", why);
	layout.one_table = 1;
	ok = package_round_trip(map_file, map_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok && info.one_table, "package_one_table", why);
	memset(&layout, 0, sizeof(layout));
	layout.second_live = 1;
	ok = package_round_trip(map_file, map_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok, "package_second_table_live", why);
	/* split by the package's own blocks: the file starts just before the second group, across its hash tables */
	memset(&layout, 0, sizeof(layout));
	layout.first_block = 0xA5;
	ok = package_round_trip(map_file, map_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok && info.top_level == 1 && info.allocated_blocks == 0xA5 + 15, "package_split_by_tables", why);
	layout.second_live = 1;
	layout.reversed = 1;
	ok = package_round_trip(map_file, map_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok && !info.file_consecutive && info.top_level == 1, "package_split_reversed_second", why);
	layout.one_table = 1;
	layout.second_live = 0;
	ok = package_round_trip(map_file, map_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok && info.one_table && info.top_level == 1, "package_split_one_table", why);
	/* (the fuzz target's seed: a package small enough for it, its blocks chained last to first) */
	memset(&layout, 0, sizeof(layout));
	layout.reversed = 1;
	ok = package_round_trip(map_file, map_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok && !info.file_consecutive && info.top_level == 0, "package_reversed", why);
	seed_write(seeds, "package_map_variant_reversed.bin", package, written);
	memset(&layout, 0, sizeof(layout));
	layout.title_id = H3PKG_TITLE_ODST;
	ok = package_round_trip(game_file, game_size, &layout, package, sizeof(package), &written, &info, why, sizeof(why));
	check(ok && info.title_id == H3PKG_TITLE_ODST, "package_odst", why);

	/* damaged or foreign: refused, each with its reason */
	memset(&layout, 0, sizeof(layout));
	layout.first_block = 0xA5;
	layout.reversed = 1;
	written = h3pkg_write(map_file, map_size, "sandbox.map", NULL, &layout, package, sizeof(package));
#define REFUSED(name, words) do { \
		why[0] = 0; \
		ok = !h3pkg_read(package, written, &info, &back, &back_size, why, sizeof(why)) && !back && strstr(why, words); \
		check(ok, name, why); \
		free(back); \
		back = NULL; \
	} while (0)
	/* a byte of the file changed: its block's hash */
	package[written - 0x2000 + 77] ^= 1;
	REFUSED("package_block_damaged", "doesn't match its hash");
	package[written - 0x2000 + 77] ^= 1;
	/* a first-level table changed: the second level's hash of it */
	{
		size_t table = 0xA000 + (size_t)0xAE * 0x1000;

		package[table + 5] ^= 1;
		REFUSED("package_table_damaged", "hash table of blocks 170 to 339");
		package[table + 5] ^= 1;
	}
	/* the top table changed: the header's hash of it */
	package[0xA000 + 0xAC * 0x1000 + 3] ^= 1;
	REFUSED("package_top_damaged", "top hash table");
	package[0xA000 + 0xAC * 0x1000 + 3] ^= 1;
	/* the header changed */
	package[0x420] ^= 1;
	REFUSED("package_header_damaged", "header doesn't match");
	package[0x420] ^= 1;
	/* cut short */
	written -= 0x1000;
	REFUSED("package_cut_short", "cut short");
	written += 0x1000;
	/* made by Xbox LIVE */
	memcpy(package, "LIVE", 4);
	REFUSED("package_live", "Xbox LIVE");
	memcpy(package, "CON ", 4);
	/* another game's, another content type, a disc's */
	package[0x363] ^= 0x10;
	header_rehash(package);
	REFUSED("package_other_title", "another game's");
	package[0x363] ^= 0x10;
	package[0x347] = 2;
	header_rehash(package);
	REFUSED("package_not_saved_game", "not a saved game");
	package[0x347] = 1;
	package[0x3AC] = 1;
	header_rehash(package);
	REFUSED("package_disc_kind", "another kind");
	package[0x3AC] = 0;
	/* the live-table flag turned: the stale table is read, and its hash is wrong */
	package[0x37B] ^= 2;
	header_rehash(package);
	REFUSED("package_stale_table", "top hash table");
	package[0x37B] ^= 2;
	/* more blocks allocated than are there */
	package[0x397] = 0x10;
	header_rehash(package);
	REFUSED("package_blocks_past_end", "cut short");
	package[0x397] = 0;
	header_rehash(package);
	/* none of it a saved file: a package whose one file is noise reads, and the saved file reader refuses it */
	{
		static uint8_t noise[5000];
		struct h3sf_blf blf;
		size_t k;

		for (k = 0; k < sizeof(noise); k++)
			noise[k] = (uint8_t)(k * 7 + 1);
		written = h3pkg_write(noise, sizeof(noise), "data", NULL, NULL, package, sizeof(package));
		ok = h3pkg_read(package, written, &info, &back, &back_size, why, sizeof(why)) && back_size == sizeof(noise) &&
			!h3sf_blf_read(back, back_size, &blf, why, sizeof(why));
		free(back);
		back = NULL;
		check(ok, "package_noise_file", why);
	}
	/* a package's start and noise */
	memset(package, 0x33, 0x200);
	memcpy(package, "CON ", 4);
	written = 0x200;
	REFUSED("package_header_short", "cut short");
#undef REFUSED
	check(h3pkg_read(package, 0x200, NULL, NULL, NULL, why, sizeof(why)) == 0 && !h3pkg_is_package(game_file, game_size), "package_kind", why);
}

int main(int argc, char **argv)
{
	char const *seeds = argc == 3 && !strcmp(argv[1], "--seeds") ? argv[2] : NULL;

	check(h3sf_crc32(0xFFFFFFFFu, "123456789", 9) == 0x340BC6D9u, "crc32", "Halo 3's CRC-32 of \"123456789\" (not inverted)");
	test_game_variants(seeds);
	test_map_variants(seeds);
	{
		static uint8_t map_file[H3SF_MAP_VARIANT_FILE_SIZE], game_file[H3SF_GAME_VARIANT_FILE_SIZE];
		struct h3sf_map_variant *map = malloc(sizeof(*map));
		struct h3sf_game_variant *game = malloc(sizeof(*game));
		size_t map_size, game_size;

		map_variant_make(map);
		game_variant_make(game, _h3sf_engine_slayer);
		map_size = h3sf_map_variant_write(map, map_file, sizeof(map_file));
		game_size = h3sf_game_variant_write(game, game_file, sizeof(game_file));
		test_packages(map_file, map_size, game_file, game_size, seeds);
		free(game);
		free(map);
	}
	printf("%s: %d failed\n", failures ? "FAIL" : "done", failures);
	return failures != 0;
}
