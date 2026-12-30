/*
H3_VITA_MAPS.C - the Vita's level files made on a PC: chupathingy --make-vita-maps OUTDIR [TITLE:]LEVEL...

A Vita makes a Halo 3 level from the player's map at every load: on the device that is minutes and most of its
memory. A PC makes the same pieces once, from the same map, as the Vita would (h3_level.c: "the Vita's make on a
PC"), and the player copies them to the card. For each level this runs a copy of this program that makes the level
with the Vita's settings and stops (h3_level.c's vita_make_result), and writes OUTDIR laid out as the Vita's data
folder (ux0:data/warthog-vita-dev/):

	OUTDIR/vitamaps/<title>/<level>/<level>.h3pixels   the level's pixel pack (h3_level.c)
	OUTDIR/vitamaps/<title>/<level>/<level>.h3level    the level's tag image: the tags, the made header and the
	                                                    virtual file's ranges as the make left them (h3_level.c)
	OUTDIR/vitamaps/<title>/<level>/<level>.h3bind     the level's bind: the tables the make fills, as it left them
	                                                    (h3_level.c, made_bind.h): with it the Vita loads the level with
	                                                    no make at all
	OUTDIR/vitamaps/<title>/<level>/<level>.h3sound    the level's sounds, decoded from the map's XMA2 and made Xbox
	                                                    ADPCM (../halo3/h3_sound_pack.h; a third copy, which takes the
	                                                    image and writes it as the level loads): the Vita has no XMA2
	                                                    decoder. An Xbox 360 map's only; a level without it keeps the
	                                                    stand-in sounds
	OUTDIR/vitamaps/<title>/<level>/manifest.txt       what it was made from and with: the title (halo2, halo3), the
	                                                    source map's set, name, size and check, the title's format, the
	                                                    settings, the textures made smaller than the map has them, the
	                                                    counts and the PC make's audit sums
	OUTDIR/vitamaps/<title>/<level>/make.log           the copy's log

A level is TITLE:LEVEL (halo3:guardian, halo2:lockout) or a Halo 3 level's name alone. A Halo 2 level (a multiplayer
level or a mission) is made by one copy, h2_level.c's make at the Vita's tier into a level file, which goes into
vitamaps/halo2/<level>/ as <level>.map with a manifest of the keys the Vita checks (h2_level.c's
h2_level_compiled_path) and the tag cache room the level needs against the Vita's 32 MB.

The Vita takes a level's folder only if its manifest names the map the Vita has (its size and check) and this
format; else it says so in its log and makes the level as before. Progress goes to stdout in plain lines - "level
2/5 halo3/guardian: 40%", "level 2/5 halo3/guardian: done (71 MB)", "level 3/5 halo3/chill: failed: <why>" - which Setup reads
(launcher.c). The copies inherit this process's environment (the data folder, the Halo 3 file set) and are run
with no window and no sound, offline. The exit status: 0 every level made, 1 some failed, 2 a bad command line.

The same on Linux, Windows, macOS and FreeBSD: the copies are run, read and stopped through posix.h's posix_process_*
(a copy never outlives this program), the folders made by posix_make_directory, and the files the Vita reads written
byte for byte ("wb": no line ends of the system's own).
*/

#include "cseries.h"
#include "h3_vita_maps.h"
#include "made_delta.h"
#include "../halo3/h3_sound_pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(HALO_LINUX) && !defined(HALO_VITA) && !defined(__ANDROID__) && !defined(HALO_ANDROID) && !defined(HALO_XBOX_CONSOLE)

#include "../../src/posix.h"

/* (the computer's own paths: this unit's fopen and remove are not the modes' Xbox paths, h2_port.h) */
#undef fopen
#undef remove

enum
{
	VITA_MAPS_LEVELS = 64,
	VITA_MAPS_ARGUMENT = 1024,
};

/* (the game's free - cseries.h's, the debug heap's - refuses NULL: a result the copy never wrote is NULL) */
static void vita_maps_free(void *pointer)
{
	if (pointer)
		free(pointer);
}

/* the command line's arguments, count returned */
static int vita_maps_arguments(char arguments[][VITA_MAPS_ARGUMENT], int most)
{
#ifndef __linux__
	int count = 0;

	while (count < most && posix_command_line_argument(count, arguments[count], VITA_MAPS_ARGUMENT))
		count++;
	return count;
#else
	/* (Linux's own list, whole: posix_command_line_argument reads its first 4096 bytes there) */
	FILE *file = fopen("/proc/self/cmdline", "rb");
	int count = 0, length = 0, c;

	if (!file)
		return 0;
	while ((c = fgetc(file)) != EOF && count < most)
	{
		if (c == 0)
		{
			arguments[count][length] = 0;
			count++;
			length = 0;
		}
		else if (length + 1 < VITA_MAPS_ARGUMENT)
			arguments[count][length++] = (char)c;
	}
	fclose(file);
	return count;
#endif
}

int h3_vita_maps_wanted(void)
{
	static char arguments[2][VITA_MAPS_ARGUMENT];

	return vita_maps_arguments(arguments, 2) >= 2 && (!strcmp(arguments[1], "--make-vita-maps") ||
		!strcmp(arguments[1], "--send-vita-maps"));
}

/* a folder and the ones above it made (a part that is a drive's name alone, "C:", is not one to make) */
static int vita_maps_folder(char const *path)
{
	struct posix_file_information information;
	char partial[VITA_MAPS_ARGUMENT];
	size_t i, length = strlen(path);
	int made = 1;

	if (!length || length >= sizeof(partial))
		return 0;
	for (i = 1; i <= length; i++)
	{
		if ((path[i] == '/' || path[i] == '\\' || path[i] == 0) && !(i == 2 && path[1] == ':') && path[i - 1] != '/' &&
			path[i - 1] != '\\')
		{
			memcpy(partial, path, i);
			partial[i] = 0;
			made = posix_make_directory(partial) == 0 ||
				(posix_stat(partial, &information) == 0 && (information.flags & _posix_file_is_directory));
		}
	}
	return made;
}

/* a level's name as the files have it: lower case, a known name for it taken to its map's (Narrows is chill.map) */
static void vita_maps_level_name(char const *given, char *name, size_t size)
{
	static char const *const names[][2] = {
		{ "narrows", "chill" }, { "valhalla", "riverworld" }, { "the pit", "cyberdyne" }, { "pit", "cyberdyne" },
		{ "high ground", "deadlock" }, { "highground", "deadlock" }, { "last resort", "zanzibar" }, { "lastresort", "zanzibar" },
		{ "sandtrap", "shrine" },
		{ "construct", "construct" }, { "guardian", "guardian" }, { "foundry", "warehouse" }, { "rat's nest", "docks" },
		{ "ratsnest", "docks" }, { "standoff", "bunkerworld" }, { "avalanche", "sidewinder" }, { "blackout", "lockout" },
		{ "ghost town", "ghosttown" }, { "cold storage", "chillout" }, { "orbital", "spacecamp" }, { "assembly", "descent" },
		{ "sandbox", "sandbox" }, { "heretic", "midship" }, { "longshore", "fortress" },
	};
	char lower[256];
	size_t i;

	for (i = 0; given[i] && i + 1 < sizeof(lower); i++)
		lower[i] = (char)(given[i] >= 'A' && given[i] <= 'Z' ? given[i] + 32 : given[i]);
	lower[i] = 0;
	/* (a map file named: its name) */
	if (i > 4 && !strcmp(lower + i - 4, ".map"))
		lower[i - 4] = 0;
	snprintf(name, size, "%s", lower);
	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		if (!strcmp(lower, names[i][0]))
		{
			snprintf(name, size, "%s", names[i][1]);
			return;
		}
	}
}

/* a value of the child's result file ("key value"); "" none */
static void vita_maps_result_value(char const *result, char const *key, char *value, size_t size)
{
	size_t length = strlen(key);
	char const *at = result;

	value[0] = 0;
	while (at && *at)
	{
		if (!strncmp(at, key, length) && at[length] == ' ')
		{
			char const *end = strchr(at, '\n');
			size_t n = end ? (size_t)(end - at) - length - 1 : strlen(at + length + 1);

			if (n >= size)
				n = size - 1;
			memcpy(value, at + length + 1, n);
			value[n] = 0;
			return;
		}
		at = strchr(at, '\n');
		if (at)
			at++;
	}
}

static char *vita_maps_read_text(char const *path)
{
	FILE *file = fopen(path, "rb");
	char *text;
	long size;

	if (!file)
		return NULL;
	fseek(file, 0, SEEK_END);
	size = ftell(file);
	fseek(file, 0, SEEK_SET);
	text = size >= 0 && size < (1L << 24) ? malloc((size_t)size + 1) : NULL;
	if (text && fread(text, 1, (size_t)size, file) != (size_t)size)
	{
		free(text);
		text = NULL;
	}
	if (text)
	{
		long from, to = 0;

		/* (a copy on Windows ends its lines with a carriage return too: not part of any value) */
		for (from = 0; from < size; from++)
		{
			if (text[from] != '\r')
				text[to++] = text[from];
		}
		text[to] = 0;
	}
	fclose(file);
	return text;
}

/* a file's size and FNV-1a sum (whole: the pack, for the manifest) */
static int vita_maps_file_sum(char const *path, unsigned long long *size, unsigned long *sum)
{
	FILE *file = fopen(path, "rb");
	unsigned char buffer[65536];
	size_t n, i;
	unsigned long h = 2166136261UL;

	*size = 0;
	*sum = 0;
	if (!file)
		return 0;
	while ((n = fread(buffer, 1, sizeof(buffer), file)) > 0)
	{
		for (i = 0; i < n; i++)
			h = ((h ^ buffer[i]) * 16777619UL) & 0xFFFFFFFFUL;
		*size += n;
	}
	fclose(file);
	*sum = h;
	return 1;
}

/* seconds since this program first asked */
static double vita_maps_now(void)
{
	static unsigned long first;
	static int asked;
	unsigned long now = posix_process_milliseconds();

	if (!asked)
	{
		asked = 1;
		first = now;
	}
	return (double)((now - first) & 0xFFFFFFFFUL) / 1000.0;
}

/* the settings a Vita make runs with (h3_level.c, "the Vita's make on a PC"), each told in the manifest */
static char const *const vita_maps_settings[][3] = {
	{ "HALO_H3_VITA_MAKE", "1", "the level made as the Vita makes it" },
	{ "HALO_H2_CAPS", "vita", "the Halo 2 / Halo 3 converters' Vita caps (graph animations 1024, variants 3)" },
	{ "HALO_H3_TEX_ROUND4", "0", "no material passes' store (the Vita has none)" },
	{ "HALO_H3_PIXEL_PACK_WRITE", "1", "the pixel pack written" },
	{ "HALO_H3_MAKE_AUDIT", "1", "the make's audit sums logged" },
};

/* the settings a Halo 2 level is made with for the Vita (h2_level.c's make, at the Vita's tier), each told in the
manifest */
static char const *const vita_maps_halo2_settings[][3] = {
	{ "HALO_H3_VITA_MAKE", "1", "the level made as the Vita makes it" },
	{ "HALO_H2_CAPS", "vita", "the Halo 2 converters' Vita caps (graph animations 1024, variants 3)" },
	{ "HALO_H2_DIRECT", "0", "the level made into a level file (the Vita reads it in place of its make)" },
};

/* what a Halo 2 level made for the Vita does without, as the PC's desktop make has it */
static char const *const vita_maps_halo2_reductions[] = {
	"lightmaps: the pages half size each way and 16-bit (the PC's whole, as Halo 2 samples them)",
	"textures: no texture sidecar (the PC's full-size pixels from the map at play); the level's own up to the Vita tier's limit",
	"the PC-only passes: the water flipbook, the pool pass, decorator quads, flat bump maps, the PC's decal sprite sizes",
};

/* what the Vita's make does without, as the PC's desktop make has it (the manifest's "reduction" lines) */
static char const *const vita_maps_reductions[] = {
	"textures: the largest side 256 texels (the PC's 1024), the sandbox's base maps 256: each texture made smaller is listed below",
	"frame pass: none (the level's atmosphere made into its fog and the sky's maps, as a PC without the pass)",
	"water: no Halo 3 water pass (the plain water of a PC without it)",
	"objects' light: no light probes for the objects (their own light as a PC without them)",
	"repeated instances: not baked into the level (drawn one by one)",
	"Forge's objects and the map variant palette's: not made (as a Vita whose Forge is off; it makes them itself when on)",
};

static void vita_maps_manifest(char const *folder, char const *level, char const *result, char const *image_result,
	char const *sound_result, double seconds)
{
	char path[VITA_MAPS_ARGUMENT + 64], pack[VITA_MAPS_ARGUMENT + 64], image[VITA_MAPS_ARGUMENT + 64], bind[VITA_MAPS_ARGUMENT + 64];
	char sound[VITA_MAPS_ARGUMENT + 64], value[512];
	unsigned long long pack_size = 0, image_size = 0, bind_size = 0, sound_size = 0;
	unsigned long pack_sum = 0, image_sum = 0, bind_sum = 0, sound_sum = 0;
	FILE *file;
	size_t i;
	char const *at;

	snprintf(path, sizeof(path), "%s/manifest.txt", folder);
	snprintf(pack, sizeof(pack), "%s/%s.h3pixels", folder, level);
	vita_maps_file_sum(pack, &pack_size, &pack_sum);
	file = fopen(path, "wb");
	if (!file)
		return;
	fprintf(file, "# A Halo 3 level made for Warthog Vita on a PC from the player's own map (chupathingy --make-vita-maps).\n");
	fprintf(file, "# Copy the folder above vitamaps/ onto ux0:data/warthog-vita-dev/. The Vita takes this folder only if\n");
	fprintf(file, "# its own map is the source_map below (size and check) and the format is its own; else it makes the level.\n");
	vita_maps_result_value(result, "format", value, sizeof(value));
	fprintf(file, "format %s\n", value);
	fprintf(file, "title halo3\n");
	snprintf(image, sizeof(image), "%s/%s.h3level", folder, level);
	snprintf(bind, sizeof(bind), "%s/%s.h3bind", folder, level);
	/* (summed before the line is written: the order a call's arguments are worked out in is the compiler's) */
	vita_maps_file_sum(image, &image_size, &image_sum);
	if (image_size)
		vita_maps_file_sum(bind, &bind_size, &bind_sum);
	snprintf(sound, sizeof(sound), "%s/%s.h3sound", folder, level);
	if (sound_result)
		vita_maps_file_sum(sound, &sound_size, &sound_sum);
	fprintf(file, "files h3pixels%s%s%s\n", image_size ? " h3level" : "", image_size && bind_size ? " h3bind" : "",
		sound_size ? " h3sound" : "");
	fprintf(file, "level %s\n", level);
	vita_maps_result_value(result, "source_map", value, sizeof(value));
	fprintf(file, "source_map %s\n", value);
	vita_maps_result_value(result, "source_size", value, sizeof(value));
	fprintf(file, "source_size %s\n", value);
	vita_maps_result_value(result, "source_check", value, sizeof(value));
	fprintf(file, "source_check %s\n", value);
	vita_maps_result_value(result, "source_files", value, sizeof(value));
	fprintf(file, "set %s\n", value);
	fprintf(file, "pack %s.h3pixels\n", level);
	fprintf(file, "pack_size %llu\n", pack_size);
	fprintf(file, "pack_sum %08lx\n", pack_sum);
	if (image_size)
	{
		fprintf(file, "image %s.h3level\n", level);
		fprintf(file, "image_size %llu\n", image_size);
		fprintf(file, "image_sum %08lx\n", image_sum);
	}
	if (image_size && bind_size)
	{
		fprintf(file, "bind %s.h3bind\n", level);
		fprintf(file, "bind_size %llu\n", bind_size);
		fprintf(file, "bind_sum %08lx\n", bind_sum);
	}
	if (sound_size)
	{
		static char const *const keys[] = { "sound_version", "sound_permutations", "sound_made", "sound_failed", "sound_not_named",
			"sound_xma_kb", "sound_seconds_44k", "sound_shared" };

		fprintf(file, "sound %s.h3sound\n", level);
		fprintf(file, "sound_size %llu\n", sound_size);
		fprintf(file, "sound_sum %08lx\n", sound_sum);
		for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
		{
			vita_maps_result_value(sound_result, keys[i], value, sizeof(value));
			fprintf(file, "%s %s\n", keys[i], value);
		}
	}
	vita_maps_result_value(result, "pack_bitmaps", value, sizeof(value));
	fprintf(file, "pack_bitmaps %s\n", value);
	vita_maps_result_value(result, "pack_maps", value, sizeof(value));
	fprintf(file, "pack_maps %s\n", value);
	vita_maps_result_value(result, "pack_pieces", value, sizeof(value));
	fprintf(file, "pack_pieces %s\n", value);
	fprintf(file, "made_on_pc_seconds %.0f\n", seconds);
	for (i = 0; i < sizeof(vita_maps_settings) / sizeof(vita_maps_settings[0]); i++)
		fprintf(file, "setting %s=%s (%s)\n", vita_maps_settings[i][0], vita_maps_settings[i][1], vita_maps_settings[i][2]);
	fprintf(file, "setting then HALO_H3_PIXEL_PACK=1 HALO_H3_LEVEL_IMAGE_WRITE=1 (a second make that reads the pack, as the Vita "
		"does, and writes the tag image of what it leaves)\n");
	if (sound_size)
		fprintf(file, "setting then HALO_H3_PIXEL_PACK=1 HALO_H3_LEVEL_IMAGE=1 HALO_H3_SOUND_PACK_WRITE (a third that takes the "
			"image and writes the sound pack as the level loads)\n");
	for (i = 0; i < sizeof(vita_maps_reductions) / sizeof(vita_maps_reductions[0]); i++)
		fprintf(file, "reduction %s\n", vita_maps_reductions[i]);
	vita_maps_result_value(result, "textures_smaller", value, sizeof(value));
	fprintf(file, "textures_smaller %s\n", value);
	for (at = result; at && *at; at = strchr(at, '\n') ? strchr(at, '\n') + 1 : NULL)
	{
		if (!strncmp(at, "texture ", 8))
		{
			char const *end = strchr(at, '\n');

			fprintf(file, "reduction %.*s\n", end ? (int)(end - at) : (int)strlen(at), at);
		}
	}
	/* (the audit's sums: the image's make's - what the Vita's make reading the pack leaves -, else the pack's make's) */
	for (at = image_result ? image_result : result; at && *at; at = strchr(at, '\n') ? strchr(at, '\n') + 1 : NULL)
	{
		if (!strncmp(at, "audit_pc ", 9))
		{
			char const *end = strchr(at, '\n');

			fprintf(file, "%.*s\n", end ? (int)(end - at) : (int)strlen(at), at);
		}
	}
	fclose(file);
}

/* a Halo 2 level's manifest: what the Vita checks (h2_level.c's h2_level_compiled_path) and what it was made with */
static void vita_maps_halo2_manifest(char const *folder, char const *level, char const *result, double seconds)
{
	static char const *const keys[] = {
		"builder_version", "world_oldest", "world_oldest_xbox", "make_version", "build_switches", "caps_word", "lighting_tier",
		"lighting_key", "texture_limit", "effects_signature", "materials_version", "model_lod", "world_stamp", "sound_files",
		"part_world", "part_menu", "part_hud", "tag_cache_room", "campaign", "tags", "tag_kb", "bsp_kb", "bitmap_kb",
		"lightmap_kb", "geometry_models_kb", "geometry_bsp_kb",
	};
	char path[VITA_MAPS_ARGUMENT + 64], map[VITA_MAPS_ARGUMENT + 64], value[512];
	unsigned long long map_size = 0;
	unsigned long map_sum = 0, room;
	FILE *file;
	size_t i;

	snprintf(path, sizeof(path), "%s/manifest.txt", folder);
	snprintf(map, sizeof(map), "%s/%s.map", folder, level);
	vita_maps_file_sum(map, &map_size, &map_sum);
	file = fopen(path, "wb");
	if (!file)
		return;
	fprintf(file, "# A Halo 2 level made for Warthog Vita on a PC from the player's own map (chupathingy --make-vita-maps).\n");
	fprintf(file, "# Copy the folder above vitamaps/ onto ux0:data/warthog-vita-dev/. The Vita takes this folder only if\n");
	fprintf(file, "# its own map is the source_map below (size and check) and the keys below are its own; else it makes the level.\n");
	vita_maps_result_value(result, "format", value, sizeof(value));
	fprintf(file, "format %s\n", value);
	fprintf(file, "title halo2\n");
	fprintf(file, "files map\n");
	fprintf(file, "level %s\n", level);
	vita_maps_result_value(result, "source_map", value, sizeof(value));
	fprintf(file, "source_map %s\n", value);
	vita_maps_result_value(result, "source_size", value, sizeof(value));
	fprintf(file, "source_size %s\n", value);
	vita_maps_result_value(result, "source_check", value, sizeof(value));
	fprintf(file, "source_check %s\n", value);
	vita_maps_result_value(result, "source_files", value, sizeof(value));
	fprintf(file, "set %s\n", value);
	fprintf(file, "map %s.map\n", level);
	fprintf(file, "map_size %llu\n", map_size);
	fprintf(file, "map_sum %08lx\n", map_sum);
	for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
	{
		vita_maps_result_value(result, keys[i], value, sizeof(value));
		fprintf(file, "%s %s\n", keys[i], value);
	}
	/* (the Vita's Halo 2 tag cache: 32 MB on the device build) */
	vita_maps_result_value(result, "tag_cache_room", value, sizeof(value));
	room = strtoul(value, NULL, 10);
	fprintf(file, "tag_cache_device %lu\n", 32UL << 20);
	fprintf(file, "fits_device_tag_cache %s\n", room && room <= (32UL << 20) ? "yes" : "no");
	fprintf(file, "made_on_pc_seconds %.0f\n", seconds);
	for (i = 0; i < sizeof(vita_maps_halo2_settings) / sizeof(vita_maps_halo2_settings[0]); i++)
		fprintf(file, "setting %s=%s (%s)\n", vita_maps_halo2_settings[i][0], vita_maps_halo2_settings[i][1],
			vita_maps_halo2_settings[i][2]);
	/* (a mission's render geometry apart from the tag cache: nothing left out, its place alone) */
	vita_maps_result_value(result, "geometry_models_kb", value, sizeof(value));
	if (strtoul(value, NULL, 10))
		fprintf(file, "apart the models' vertices and strips (%s KB) and each BSP's materials' vertices (the biggest %s KB, read "
			"at its switch) in video memory apart from the tag cache; nothing left out\n", value,
			(vita_maps_result_value(result, "geometry_bsp_kb", path, sizeof(path)), path));
	for (i = 0; i < sizeof(vita_maps_halo2_reductions) / sizeof(vita_maps_halo2_reductions[0]); i++)
		fprintf(file, "reduction %s\n", vita_maps_halo2_reductions[i]);
	fclose(file);
}

/* one pass of a level's make by a copy of this program (pass 0: the make that writes the pixel pack; pass 1: a make
that reads it, as the Vita does, and writes the tag image of what that make leaves; pass 2: a load that takes the image
and writes the level's sound pack, h3_sound.c), its progress shown from `from` to `to` percent; the copy's result
file's text returned (NULL none), why set if it failed */
static char *vita_maps_copy(char const *self, char const *folder, char const *title, char const *level, int pass, int index,
	int count, long timeout, int from_percent, int to_percent, char *why, size_t why_size)
{
	/* (the copy's environment: this program's, with these set - and, a name alone, taken out) */
	static char settings[40][VITA_MAPS_ARGUMENT + 192];
	char const *environment[41], *arguments[2];
	char path[VITA_MAPS_ARGUMENT + 128], line[2048], last_error[600] = "", error[200];
	int status = 0, percent = -1, set_count = 0, ended = 0;
	size_t used = 0, i;
	double started = vita_maps_now();
	void *copy;
	FILE *log;
	char *result;

#define VITA_MAPS_SET(name, value) snprintf(settings[set_count++], sizeof(settings[0]), "%s=%s", name, value)
	snprintf(path, sizeof(path), "%s/%s", folder, pass == 2 ? "sound.result" : "make.result");
	remove(path);
	if (!strcmp(title, "halo2"))
	{
		char const *set = getenv("HALO_PACK_MENUS");

		for (i = 0; i < sizeof(vita_maps_halo2_settings) / sizeof(vita_maps_halo2_settings[0]); i++)
			VITA_MAPS_SET(vita_maps_halo2_settings[i][0], vita_maps_halo2_settings[i][1]);
		VITA_MAPS_SET("HALO_H2_VITA_MAKE_FOLDER", folder);
		/* (Halo 2's files: the set asked for, else the Xbox's) */
		if (!set || strncmp(set, "halo2", 5))
			VITA_MAPS_SET("HALO_PACK_MENUS", "halo2_xbox");
	}
	else
	{
		char const *set = getenv("HALO_PACK_MENUS");

		/* (Halo 3's files: the set asked for, else the Xbox 360's; with none named the copy would start Halo 1) */
		if (!set || strncmp(set, "halo3", 5))
			VITA_MAPS_SET("HALO_PACK_MENUS", "halo3_xbox360");
		for (i = 0; i < sizeof(vita_maps_settings) / sizeof(vita_maps_settings[0]); i++)
		{
			if (pass >= 1 && !strcmp(vita_maps_settings[i][0], "HALO_H3_PIXEL_PACK_WRITE"))
				snprintf(settings[set_count++], sizeof(settings[0]), "%s", vita_maps_settings[i][0]);
			else
				VITA_MAPS_SET(vita_maps_settings[i][0], vita_maps_settings[i][1]);
		}
		if (pass == 1)
		{
			VITA_MAPS_SET("HALO_H3_PIXEL_PACK", "1");
			VITA_MAPS_SET("HALO_H3_LEVEL_IMAGE_WRITE", "1");
		}
		if (pass == 2)
		{
			char sound[VITA_MAPS_ARGUMENT + 64];

			snprintf(sound, sizeof(sound), "%s/%s.h3sound", folder, level);
			VITA_MAPS_SET("HALO_H3_PIXEL_PACK", "1");
			VITA_MAPS_SET("HALO_H3_LEVEL_IMAGE", "1");
			VITA_MAPS_SET("HALO_H3_SOUND_PACK_WRITE", sound);
			VITA_MAPS_SET("HALO_H3_SOUND_PACK_LEVEL", level);
			/* (the shared map's sounds: one pack for every level, vitamaps/halo3/sounds/) */
			snprintf(sound, sizeof(sound), "%s/../sounds/shared.h3sound", folder);
			VITA_MAPS_SET("HALO_H3_SOUND_PACK_SHARED", sound);
			VITA_MAPS_SET("HALO_H3_SOUND_PACK_RESULT", path);
		}
		VITA_MAPS_SET("HALO_H3_PIXEL_PACK_FOLDER", folder);
	}
	if (pass == 2)
	{
		/* (the level played on past its make, to its sounds' hook, which ends the copy) */
		snprintf(settings[set_count++], sizeof(settings[0]), "HALO_H3_VITA_MAKE_RESULT");
		snprintf(settings[set_count++], sizeof(settings[0]), "HALO_H3_VITA_MAKE_EXIT");
	}
	else
	{
		VITA_MAPS_SET("HALO_H3_VITA_MAKE_RESULT", path);
		VITA_MAPS_SET("HALO_H3_VITA_MAKE_EXIT", "1");
	}
	snprintf(settings[set_count++], sizeof(settings[0]), "HALO_NETWORK_TEST=local:%s:slayer", level);
	VITA_MAPS_SET("HALO_NETWORK_TEST_START", "3");
	VITA_MAPS_SET("HALO_SOLO_GAME", "true");
	VITA_MAPS_SET("HALO_H2_SHELL", "0");
	/* (no kept level: the keep turns itself off with the pixel pack's and the Vita's settings already - a second guard,
	Milenko's #24) */
	VITA_MAPS_SET("HALO_LEVEL_KEEP", "0");
	VITA_MAPS_SET("HALO_HIDDEN_WINDOW", "true");
	VITA_MAPS_SET("SDL_AUDIO_DRIVER", "dummy");
	VITA_MAPS_SET("HALO_NET_ONLINE", "false");
	VITA_MAPS_SET("HALO_NET_LIST_GAMES", "false");
	VITA_MAPS_SET("HALO_NET_REPORT_GAMES", "false");
	VITA_MAPS_SET("HALO_NET_ALLOW_UPNP", "false");
	VITA_MAPS_SET("HALO_DEDICATED_PUBLIC", "false");
	VITA_MAPS_SET("HALO_NET_ADDRESS", "127.0.0.1");
	VITA_MAPS_SET("HALO_NET_BROADCAST", "127.0.0.1");
	VITA_MAPS_SET("HALO_UPDATE_AUTO", "false");
	VITA_MAPS_SET("HALO_DISCORD_APPLICATION", "");
#undef VITA_MAPS_SET
	for (i = 0; i < (size_t)set_count; i++)
		environment[i] = settings[i];
	environment[set_count] = NULL;
	arguments[0] = self;
	arguments[1] = NULL;
	/* (a maker stopped from Setup takes its copy with it, posix_process_start: none is left writing into a folder the
	next make uses) */
	copy = posix_process_start(arguments, environment, error, sizeof(error));
	if (!copy)
	{
		snprintf(why, why_size, "the copy could not start (%s)", error);
		return NULL;
	}
	snprintf(path, sizeof(path), "%s/make.log", folder);
	log = fopen(path, pass ? "ab" : "wb");
	if (log && pass)
		fprintf(log, "\n---------- %s\n", pass == 2 ? "the load that takes the tag image and writes the sound pack" :
			"the make that reads the pixel pack and writes the tag image");
	for (;;)
	{
		char bytes[1024];
		int got, k, read_any = 0;

		/* (asked before its output is read: what it wrote as it ended is not missed) */
		if (!ended)
			ended = posix_process_ended(copy, &status);
		while ((got = posix_process_read(copy, bytes, sizeof(bytes), read_any || ended ? 0 : 100)) > 0 || (ended && used))
		{
			read_any = 1;
			/* (its last line, if it ended without ending the line) */
			if (got <= 0)
				bytes[0] = '\n', got = 1;
			for (k = 0; k < got; k++)
			{
				int p;

				if (bytes[k] == '\r')
					continue;
				if (bytes[k] != '\n' && used + 2 < sizeof(line))
				{
					line[used++] = bytes[k];
					continue;
				}
				line[used] = 0;
				if (log)
					fprintf(log, "%s\n", line);
				if (bytes[k] != '\n')
					line[0] = bytes[k], used = 1;
				else
					used = 0;
				if (sscanf(line, "vita make progress: %d", &p) == 1 && p != percent)
				{
					int shown = from_percent + (to_percent - from_percent) * (p > 100 ? 100 : p) / 100;

					percent = p;
					printf("level %d/%d %s/%s: %d%%\n", index, count, title, level, shown > 99 ? 99 : shown);
					fflush(stdout);
				}
				/* (the copy's own words for a level it cannot make) */
				else if (strstr(line, "cannot") || strstr(line, "not found") || strstr(line, "FAILED") || strstr(line, "could not"))
					snprintf(last_error, sizeof(last_error), "%s", line);
			}
		}
		if (ended)
			break;
		if (vita_maps_now() - started > (double)timeout)
		{
			status = -1;
			snprintf(why, why_size, "the make took more than %ld s and was stopped", timeout);
			break;
		}
	}
	posix_process_stop(copy);
	if (log)
		fclose(log);
	snprintf(path, sizeof(path), "%s/%s", folder, pass == 2 ? "sound.result" : "make.result");
	result = vita_maps_read_text(path);
	if (result)
	{
		char value[600];

		vita_maps_result_value(result, "made", value, sizeof(value));
		if (strcmp(value, "1") && !why[0])
		{
			vita_maps_result_value(result, "why", value, sizeof(value));
			snprintf(why, why_size, "%s", value[0] ? value : "the level could not be made");
		}
		if (strcmp(value, "1"))
		{
			free(result);
			result = NULL;
		}
	}
	else if (!why[0])
		snprintf(why, why_size, "the copy stopped before the level was made (%s%s%s)", status >= 0 ? "it ended" : "it crashed",
			last_error[0] ? "; its last error: " : "", last_error);
	return result;
}

/* the folder's index of the files the Vita reads (made_delta.h: what a send to the card compares; the make's own log and
result are the PC's, not in it) */
static void vita_maps_delta_index(char const *folder, char const *title, char const *level)
{
	char names[5][300], here[VITA_MAPS_ARGUMENT + 80], path[VITA_MAPS_ARGUMENT + 400];
	char const *list[6];
	unsigned long long size = 0;
	unsigned long sum = 0;
	struct made_delta_index index;
	int n = 0, k;

	if (!strcmp(title, "halo2"))
		snprintf(names[n++], sizeof(names[0]), "%s.map", level);
	else
	{
		snprintf(names[n++], sizeof(names[0]), "%s.h3pixels", level);
		snprintf(names[n++], sizeof(names[0]), "%s.h3level", level);
		snprintf(names[n++], sizeof(names[0]), "%s.h3bind", level);
		/* (its sounds, when made) */
		snprintf(path, sizeof(path), "%s/%s.h3sound", folder, level);
		if (vita_maps_file_sum(path, &size, &sum) && size)
			snprintf(names[n++], sizeof(names[0]), "%s.h3sound", level);
	}
	snprintf(names[n++], sizeof(names[0]), "manifest.txt");
	for (k = 0; k < n; k++)
		list[k] = names[k];
	list[n] = NULL;
	snprintf(here, sizeof(here), "%s/", folder);
	made_delta_host_paths(1);
	if (!made_delta_index_folder(here, list, &index))
		printf("note: %s: the folder's index (delta.idx) could not be written: a send sends every file whole\n", folder);
	made_delta_index_free(&index);
}

/* one level made by two copies of this program (the pack's make, then the image's); 1 made */
static int vita_maps_level(char const *self, char const *out, char const *title, char const *level, int index, int count, long timeout)
{
	char folder[VITA_MAPS_ARGUMENT + 64], path[VITA_MAPS_ARGUMENT + 128], why[600] = "";
	double started = vita_maps_now();
	char *result, *image_result = NULL, *sound_result = NULL;
	int made = 0;

	if (strcmp(title, "halo3") && strcmp(title, "halo2"))
	{
		printf("level %d/%d %s/%s: failed: this game's levels are not made for the Vita\n", index, count, title, level);
		fflush(stdout);
		return 0;
	}
	snprintf(folder, sizeof(folder), "%s/vitamaps/%s/%s", out, title, level);
	if (!vita_maps_folder(folder))
	{
		printf("level %d/%d %s/%s: failed: the folder %s cannot be made\n", index, count, title, level, folder);
		fflush(stdout);
		return 0;
	}
	/* (an image and bind of an earlier make not left beside a new pack; the index made again at the end) */
	snprintf(path, sizeof(path), "%s/delta.idx", folder);
	remove(path);
	snprintf(path, sizeof(path), "%s/%s.h3level", folder, level);
	remove(path);
	snprintf(path, sizeof(path), "%s/%s.h3bind", folder, level);
	remove(path);
	snprintf(path, sizeof(path), "%s/%s.h3sound", folder, level);
	remove(path);
	printf("level %d/%d %s/%s: 0%%\n", index, count, title, level);
	fflush(stdout);
	/* (Halo 2: one make, which writes the level's file) */
	if (!strcmp(title, "halo2"))
	{
		unsigned long long size = 0;
		unsigned long sum = 0;

		snprintf(path, sizeof(path), "%s/%s.map", folder, level);
		remove(path);
		result = vita_maps_copy(self, folder, title, level, 0, index, count, timeout, 0, 100, why, sizeof(why));
		if (result && (!vita_maps_file_sum(path, &size, &sum) || !size))
			snprintf(why, sizeof(why), "the level was made but no level file was written (out of disk space?)");
		else if (result)
		{
			char room[64];

			vita_maps_halo2_manifest(folder, level, result, vita_maps_now() - started);
			vita_maps_delta_index(folder, title, level);
			vita_maps_result_value(result, "tag_cache_room", room, sizeof(room));
			printf("level %d/%d %s/%s: done (%.0f MB, %.0f s; tag cache %.1f MB of the Vita's 32)\n", index, count, title, level,
				(double)size / (1024.0 * 1024.0), vita_maps_now() - started, strtoul(room, NULL, 10) / (1024.0 * 1024.0));
			fflush(stdout);
			free(result);
			return 1;
		}
		printf("level %d/%d %s/%s: failed: %s\n", index, count, title, level, why);
		fflush(stdout);
		vita_maps_free(result);
		return 0;
	}
	result = vita_maps_copy(self, folder, title, level, 0, index, count, timeout, 0, 70, why, sizeof(why));
	if (result)
	{
		unsigned long long size = 0;
		unsigned long sum = 0;

		snprintf(path, sizeof(path), "%s/%s.h3pixels", folder, level);
		if (!vita_maps_file_sum(path, &size, &sum) || !size)
			snprintf(why, sizeof(why), "the level was made but no pixel pack was written (out of disk space?)");
		else if (!(image_result = vita_maps_copy(self, folder, title, level, 1, index, count, timeout, 70, 90, why, sizeof(why))))
			;
		else
		{
			snprintf(path, sizeof(path), "%s/%s.h3level", folder, level);
			if (!vita_maps_file_sum(path, &size, &sum) || !size)
				snprintf(why, sizeof(why), "the level was made but no tag image was written (out of disk space?)");
			else
				made = 1;
		}
	}
	/* (its sounds: a level without them is still made - the Vita keeps the stand-in sounds for it) */
	if (made)
	{
		char sound_why[600] = "", sounds[VITA_MAPS_ARGUMENT + 64];

		/* (the shared map's sounds' folder: its pack grows with each level made into it, and its own index is made again) */
		snprintf(sounds, sizeof(sounds), "%s/vitamaps/%s/sounds", out, title);
		if (!vita_maps_folder(sounds))
			snprintf(sound_why, sizeof(sound_why), "the folder %s cannot be made", sounds);
		else
			sound_result = vita_maps_copy(self, folder, title, level, 2, index, count, timeout, 90, 100, sound_why, sizeof(sound_why));
		snprintf(path, sizeof(path), "%s/%s.h3sound", folder, level);
		if (!sound_result)
		{
			remove(path);
			printf("note: %s/%s: no sound pack (%s): the Vita plays the stand-in sounds on it\n", title, level, sound_why);
		}
		else
		{
			static char const *const names[] = { "shared.h3sound", NULL };
			struct made_delta_index shared_index;
			unsigned long long shared_size = 0;
			unsigned long shared_sum = 0;

			snprintf(path, sizeof(path), "%s/shared.h3sound", sounds);
			if (vita_maps_file_sum(path, &shared_size, &shared_sum) && shared_size)
			{
				snprintf(path, sizeof(path), "%s/", sounds);
				made_delta_host_paths(1);
				if (!made_delta_index_folder(path, names, &shared_index))
					printf("note: %s: the folder's index (delta.idx) could not be written: a send sends every file whole\n", sounds);
				made_delta_index_free(&shared_index);
			}
		}
	}
	if (made)
	{
		unsigned long long size = 0, image_size = 0, bind_size = 0;
		unsigned long sum = 0;

		unsigned long long sound_size = 0;

		vita_maps_manifest(folder, level, result, image_result, sound_result, vita_maps_now() - started);
		vita_maps_delta_index(folder, title, level);
		snprintf(path, sizeof(path), "%s/%s.h3pixels", folder, level);
		vita_maps_file_sum(path, &size, &sum);
		snprintf(path, sizeof(path), "%s/%s.h3level", folder, level);
		vita_maps_file_sum(path, &image_size, &sum);
		snprintf(path, sizeof(path), "%s/%s.h3bind", folder, level);
		vita_maps_file_sum(path, &bind_size, &sum);
		snprintf(path, sizeof(path), "%s/%s.h3sound", folder, level);
		if (sound_result)
			vita_maps_file_sum(path, &sound_size, &sum);
		printf("level %d/%d %s/%s: done (%.0f MB, %.0f s)\n", index, count, title, level,
			(double)(size + image_size + bind_size + sound_size) / (1024.0 * 1024.0),
			vita_maps_now() - started);
	}
	else
		printf("level %d/%d %s/%s: failed: %s\n", index, count, title, level, why);
	fflush(stdout);
	vita_maps_free(result);
	vita_maps_free(image_result);
	vita_maps_free(sound_result);
	return made;
}

int h3_vita_maps_main(void)
{
	static char arguments[2 + VITA_MAPS_LEVELS][VITA_MAPS_ARGUMENT];
	char self[VITA_MAPS_ARGUMENT], levels[VITA_MAPS_LEVELS][256], titles[VITA_MAPS_LEVELS][16];
	int count = vita_maps_arguments(arguments, 2 + VITA_MAPS_LEVELS), level_count = 0, made = 0, k;
	/* (the longest one copy may take, in seconds: read once, not for each level) */
	char const *timeout_setting = getenv("HALO_VITA_MAPS_TIMEOUT");
	long timeout = timeout_setting ? atol(timeout_setting) : 900;

	if (count >= 2 && !strcmp(arguments[1], "--send-vita-maps"))
	{
		char const *list[2 + VITA_MAPS_LEVELS];

		for (k = 0; k < count; k++)
			list[k] = arguments[k];
		return vita_maps_send_main(count, list);
	}
	if (count < 4)
	{
		printf("usage: chupathingy --make-vita-maps OUTDIR [TITLE:]LEVEL...  (halo3:guardian, or guardian; halo2:lockout)\n");
		return 2;
	}
	if (!posix_process_executable(self, sizeof(self)))
	{
		printf("error: this program's own path cannot be read\n");
		return 2;
	}
	if (!vita_maps_folder(arguments[2]))
	{
		printf("error: the output folder %s cannot be made\n", arguments[2]);
		return 2;
	}
	for (k = 3; k < count && level_count < VITA_MAPS_LEVELS; k++)
	{
		char const *colon = strchr(arguments[k], ':'), *name = arguments[k];

		snprintf(titles[level_count], sizeof(titles[0]), "halo3");
		if (colon && colon - arguments[k] < (long)sizeof(titles[0]))
		{
			snprintf(titles[level_count], sizeof(titles[0]), "%.*s", (int)(colon - arguments[k]), arguments[k]);
			name = colon + 1;
		}
		/* (Halo 3's names of its levels, as Setup shows them, are Halo 3's alone) */
		if (!strcmp(titles[level_count], "halo3"))
			vita_maps_level_name(name, levels[level_count], sizeof(levels[0]));
		else
			snprintf(levels[level_count], sizeof(levels[0]), "%s", name);
		level_count++;
	}
	printf("making %d level%s for the Vita into %s\n", level_count, level_count == 1 ? "" : "s", arguments[2]);
	fflush(stdout);
	for (k = 0; k < level_count; k++)
		made += vita_maps_level(self, arguments[2], titles[k], levels[k], k + 1, level_count, timeout);
	printf("%d of %d level%s made\n", made, level_count, level_count == 1 ? "" : "s");
	fflush(stdout);
	return made == level_count ? 0 : 1;
}

#else

int h3_vita_maps_wanted(void)
{
	return 0;
}

int h3_vita_maps_main(void)
{
	return 2;
}

#endif
