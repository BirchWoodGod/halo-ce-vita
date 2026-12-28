/*
H3_SURVIVAL_VARIANT.INC (halo2/h3_survival.c)

port: a Firefight game variant from MCC's ODST files (game_variants\odst_ff_*.bin, and
hopper_game_variants\ for the matchmaking ones), read as the game begins.

A file is BLF chunks; its gvar chunk is Halo 3's game variant written as a bit stream, high bit
first: a 4-bit game engine index - 11 for Firefight, an engine the Xbox 360's Halo 3 and ODST do
not have -, then 8 bits that only these files carry (2 in each), then Halo 3's base variant
(c_game_engine_base_variant::decode: its metadata, the miscellaneous, respawn, social and map
override options, four player traits blocks, the powerups' durations, the team scoring), with the
metadata's insertion point and game id 11 bits shorter than the 360's. Then Firefight's own part,
read here by comparing the 35 files MCC ships against what their names say:
- 14 bits, two flags, 8 bits (0x19 in every file), all not read;
- the set limit (4 bits: 1 in the "1set" variants, 0 none) and the wave limit (4 bits: 5 in the
  "1round" ones, 1 in the one-wave test variant, 0 none) - MCC's scripts end the game after the waves
  survival_mode_get_set_count gives, a set's bonus round counted as a wave;
- the team's shared lives (8 bits: 255 no limit);
- the skulls on all game long (a skull unit, below), a player traits block (71 bits), 7 bits;
- three rounds, each a skull unit then its initial, main and boss waves;
- the skulls of sets 1, 2, 3 and 4 (and on), a bit, the bonus round's length in seconds (8 bits),
  7 bits, the bonus round's skulls and its wave (without its last 7 bits).
A skull unit is 64 bits: 48 not read, Halo 3's nine primary skulls (an integer of 9 bits, bit n
skull n: iron, black eye, tough luck, catch, fog, famine, thunderstorm, tilt, mythic), 7 bits
(the secondary skulls, none set in any file: not read). A wave is a 2-bit kind (not known), its
squad count (8 bits), five squad types (8 bits each) and 7 bits. Which squads a squad type
names is not known yet: the waves' squads are still picked from the level's own survival squads
by the wave's kind.

classic's skulls come out as ODST's Firefight plays: round 1 Tough Luck, round 2 and Catch, round
3 and Black Eye; set 2 Tilt, set 3 and Famine, set 4 and Mythic; its lives 7.

HALO_H3_SURVIVAL_VARIANT=name (no folder, no .bin): another variant than odst_ff_classic; "none":
none read (the stand-ins, as the 360's files).
*/

struct h3_survival_wave_definition
{
	short kind, count;
	unsigned char squads[5];
};

static struct
{
	boolean read;
	char file[64];
	char name[17];
	long lives;                     /* (NONE: no limit) */
	short set_limit, wave_limit;    /* (0: none) */
	long time_limit_minutes;
	long bonus_seconds;
	unsigned short skulls_always, skulls_round[3], skulls_set[4], skulls_bonus;
	struct h3_survival_wave_definition waves[3][3], bonus_wave;
} h3vv;

struct h3vv_bits
{
	unsigned char const *data;
	unsigned long size, at;     /* (bits) */
};

static unsigned long h3vv_read(struct h3vv_bits *bits, int count)
{
	unsigned long value = 0;
	int k;

	for (k = 0; k < count; k++, bits->at++)
		value = (value << 1) | (bits->at < bits->size ? (bits->data[bits->at >> 3] >> (7 - (bits->at & 7))) & 1 : 0);
	return value;
}

/* a string of up to most characters of width bits, ended by 0: the first 16 kept in out (NULL: none) */
static void h3vv_string(struct h3vv_bits *bits, int width, int most, char *out)
{
	int k, kept = 0;

	for (k = 0; k < most; k++)
	{
		unsigned long c = h3vv_read(bits, width);

		if (!c)
			break;
		if (out && kept < 16)
			out[kept++] = c < 0x80 ? (char)c : '?';
	}
	if (out)
		out[kept] = 0;
}

/* a player traits block: shield and vitality, weapons, movement, appearance, sensors */
static void h3vv_traits(struct h3vv_bits *bits)
{
	bits->at += (4 + 4 + 3 + 2 + 3) + (4 + 8 + 8 + 2 + 2 + 2 + 2) + (4 + 3 + 2) + (3 + 2 + 3 + 4) + (3 + 3);
}

static unsigned short h3vv_skulls(struct h3vv_bits *bits)
{
	unsigned short skulls;

	bits->at += 48;
	skulls = (unsigned short)h3vv_read(bits, 9);
	bits->at += 7;
	return skulls;
}

static void h3vv_wave(struct h3vv_bits *bits, struct h3_survival_wave_definition *wave, boolean last)
{
	int k;

	wave->kind = (short)h3vv_read(bits, 2);
	wave->count = (short)h3vv_read(bits, 8);
	for (k = 0; k < 5; k++)
		wave->squads[k] = (unsigned char)h3vv_read(bits, 8);
	if (!last)
		bits->at += 7;
}

static boolean h3vv_decode(unsigned char const *data, unsigned long size)
{
	struct h3vv_bits bits = { data, size * 8, 0 };
	int r, w;

	if (h3vv_read(&bits, 4) != 11)
		return FALSE;
	bits.at += 8 + 64;
	h3vv_string(&bits, 16, 16, h3vv.name);
	h3vv_string(&bits, 8, 128, NULL);
	h3vv_string(&bits, 8, 16, NULL);
	/* (the file type, the author online, the author's id, the size, the date, the length, the campaign and map ids,
	the engine, the difficulty, then 72 bits to the game id's end) */
	bits.at += 5 + 1 + 64 + 64 + 64 + 32 + 32 + 32 + 4 + 72;
	/* (the built-in flag, the teams, the round resets) */
	bits.at += 4;
	h3vv.time_limit_minutes = (long)h3vv_read(&bits, 8);
	bits.at += 4 + 4;
	/* (the respawn options: four flags, lives 6 and team lives 7, five times, its traits) */
	bits.at += 4 + 6 + 7 + 8 + 8 + 8 + 4 + 6;
	h3vv_traits(&bits);
	/* (the social options, the map overrides' two flags, the base traits, the weapon and vehicle sets, the powerups' traits
	and durations, the team scoring) */
	bits.at += 1 + 2 + 5 + 2;
	h3vv_traits(&bits);
	bits.at += 8 + 8;
	h3vv_traits(&bits);
	h3vv_traits(&bits);
	h3vv_traits(&bits);
	bits.at += 7 * 3 + 3;
	/* (Firefight's own) */
	bits.at += 14 + 1 + 1 + 8;
	h3vv.set_limit = (short)h3vv_read(&bits, 4);
	h3vv.wave_limit = (short)h3vv_read(&bits, 4);
	h3vv.lives = (long)h3vv_read(&bits, 8);
	if (h3vv.lives == 255)
		h3vv.lives = NONE;
	h3vv.skulls_always = h3vv_skulls(&bits);
	h3vv_traits(&bits);
	bits.at += 7;
	for (r = 0; r < 3; r++)
	{
		h3vv.skulls_round[r] = h3vv_skulls(&bits);
		for (w = 0; w < 3; w++)
			h3vv_wave(&bits, &h3vv.waves[r][w], FALSE);
	}
	for (r = 0; r < 4; r++)
		h3vv.skulls_set[r] = h3vv_skulls(&bits);
	bits.at += 1;
	h3vv.bonus_seconds = (long)h3vv_read(&bits, 8);
	bits.at += 7;
	h3vv.skulls_bonus = h3vv_skulls(&bits);
	h3vv_wave(&bits, &h3vv.bonus_wave, TRUE);
	/* (every file MCC ships ends 5 bits on) */
	return bits.at <= bits.size && bits.size - bits.at < 64;
}

void platform_translate_path(const char *xbox_path, char *host_path, unsigned long host_path_size);

/* a file beside the maps' folder (its parent's folder `folder`) opened through the host's own file system: the engine's paths
skip "..", and the maps' folder may be a link into MCC's install, whose parent holds the variants */
static FILE *h3vv_open(char const *folder, char const *name)
{
	char maps[1024], path[1200];
	size_t length;

	platform_translate_path(H3_MAPS_FOLDER, maps, sizeof(maps));
	length = strlen(maps);
	while (length > 0 && maps[length - 1] == '/')
		maps[--length] = 0;
	if (!length || snprintf(path, sizeof(path), "%s/../%s/%s.bin", maps, folder, name) >= (int)sizeof(path))
		return NULL;
#pragma push_macro("fopen")
#undef fopen
	return fopen(path, "rb");
#pragma pop_macro("fopen")
}

/* the variant's file read and decoded: FALSE not there, or not one */
static boolean h3vv_load(char const *name)
{
	static char const *const folders[] = { "game_variants", "hopper_game_variants" };
	unsigned char data[4096];
	size_t size = 0;
	int f;

	for (f = 0; f < (int)NUMBEROF(folders) && !size; f++)
	{
		FILE *file = h3vv_open(folders[f], name);

		if (file)
		{
			size = fread(data, 1, sizeof(data), file);
			fclose(file);
		}
	}
	/* (the chunks: tag, size - the header's 12 bytes with it -, major and minor version) */
	{
		size_t at = 0;

		while (at + 12 <= size)
		{
			unsigned long chunk = ((unsigned long)data[at + 4] << 24) | ((unsigned long)data[at + 5] << 16) | ((unsigned long)data[at + 6] << 8) | data[at + 7];

			if (!memcmp(data + at, "gvar", 4) && chunk > 12 && at + chunk <= size)
				return h3vv_decode(data + at + 12, (unsigned long)chunk - 12);
			if (!memcmp(data + at, "_eof", 4) || chunk < 12)
				break;
			at += chunk;
		}
	}
	return FALSE;
}

static void h3vv_begin(void)
{
	char const *name = HALO_ENV_TICK("HALO_H3_SURVIVAL_VARIANT");

	memset(&h3vv, 0, sizeof(h3vv));
	snprintf(h3vv.file, sizeof(h3vv.file), "%s", name && name[0] ? name : "odst_ff_classic");
	if (!strcmp(h3vv.file, "none"))
		return;
	h3vv.read = h3vv_load(h3vv.file);
	if (!h3vv.read)
	{
		platform_log("h3 survival: no game variant %s read (not in the maps' game_variants or hopper_game_variants): the stand-ins",
			h3vv.file);
		return;
	}
	platform_log("h3 survival: game variant %s (\"%s\"): lives %ld, set limit %d, wave limit %d, time limit %ld min, bonus round %ld s; "
		"skulls always %03x, rounds %03x %03x %03x, sets %03x %03x %03x %03x, bonus %03x", h3vv.file, h3vv.name, h3vv.lives, (int)h3vv.set_limit,
		(int)h3vv.wave_limit, h3vv.time_limit_minutes, h3vv.bonus_seconds, h3vv.skulls_always, h3vv.skulls_round[0], h3vv.skulls_round[1],
		h3vv.skulls_round[2], h3vv.skulls_set[0], h3vv.skulls_set[1], h3vv.skulls_set[2], h3vv.skulls_set[3], h3vv.skulls_bonus);
	{
		int r, w;

		for (r = 0; r < 3; r++)
			for (w = 0; w < 3; w++)
				platform_log("h3 survival: variant round %d %s wave: kind %d, %d squads, types %d %d %d %d %d", r + 1,
					w == 0 ? "initial" : w == 1 ? "main" : "boss", (int)h3vv.waves[r][w].kind, (int)h3vv.waves[r][w].count,
					h3vv.waves[r][w].squads[0], h3vv.waves[r][w].squads[1], h3vv.waves[r][w].squads[2], h3vv.waves[r][w].squads[3],
					h3vv.waves[r][w].squads[4]);
	}
}
