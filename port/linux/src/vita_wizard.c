/*
VITA_WIZARD.C

Setup's Vita page, the parts with no window in them (vita_wizard.h): finding
and checking the player's games and the Vita's memory card, the plan of
what the Vita lacks, the send to a folder or a connection, and what the page
remembers.

A level goes to the Vita as made_delta.h has it: the files the Vita does
not have as patches (or whole, when it has none), then the target index
last. A card in this computer is then settled here by the engine's own
made_delta_settle, the function the Vita runs when it opens a level: every
new file is checked chunk by chunk before it takes the old one's place, and
a patch put in where the file lies is behind a journal. So a card written
here holds the bytes a Vita that took the same send over Wi-Fi would hold,
and a send cut short leaves each level as it was (or pending, which the next
send or the Vita finishes). The sounds every Halo 3 level shares (their own
folder, vitamaps/halo3/sounds/: the engine's h3_sound_pack.h) go the same
way, once, whenever a Halo 3 level is ticked; a level made later adds only
its own sounds to them, and only those are sent.

The player's own game files the Vita reads (the levels' maps and the shared
maps beside them) and the install file go whole: under a name ending .part
first, then put in place, and listed in the Vita's pc-setup-files.txt (name,
size, check) once there, so they are sent once.
*/

#include "vita_wizard.h"

/* (no Setup on Android or iOS, launcher.h: nothing there asks for the page) */
#if (defined(HALO_HALO2) && !defined(HALO_ANDROID)) || defined(VITA_WIZARD_TEST)

#include "posix.h"
#include "../game/content_map_header.h"
#include "../game/halo2/made_delta.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void platform_log(const char *format, ...);

enum
{
	COPY_BUFFER = 256 * 1024,
	SMALL_FILE_MOST = 4 * 1024 * 1024
};

#define FILES_LIST "pc-setup-files.txt"
#define INSTALL_FOLDER "install"
#define INSTALL_FILE "warthog.vpk"
#define PART_SUFFIX ".part"

/* ---------- small things */

static int same_text(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
	{
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
	}
	return !*a && !*b;
}

static int ends_with(const char *name, const char *ending)
{
	size_t length = strlen(name), end = strlen(ending);

	return length >= end && same_text(name + length - end, ending);
}

const char *vw_game_name(int game)
{
	static const char *const names[VW_GAME_COUNT] = { "Halo: Combat Evolved", "Halo 2", "Halo 3" };

	return game >= 0 && game < VW_GAME_COUNT ? names[game] : "";
}

const char *vw_game_title(int game)
{
	return game == VW_GAME_HALO2 ? "halo2" : game == VW_GAME_HALO3 ? "halo3" : NULL;
}

const char *vw_set_word(int set)
{
	return set == VW_SET_XBOX ? "xbox" : set == VW_SET_XBOX360 ? "xbox360" : set == VW_SET_MCC ? "mcc" : "";
}

void vw_join(char *out, int size, const char *folder, const char *name)
{
	size_t length = strlen(folder);
	int slash = length && (folder[length - 1] == '/' || folder[length - 1] == '\\');

	snprintf(out, (size_t)size, "%s%s%s", folder, slash || !length ? "" : "/", name);
}

int vw_is_folder(const char *path)
{
	struct posix_file_information information;

	return path[0] && posix_stat(path, &information) == 0 && (information.flags & _posix_file_is_directory);
}

int vw_is_file(const char *path)
{
	struct posix_file_information information;

	return path[0] && posix_stat(path, &information) == 0 && !(information.flags & _posix_file_is_directory);
}

unsigned long long vw_file_size(const char *path)
{
	struct posix_file_information information;

	if (posix_stat(path, &information) != 0 || (information.flags & _posix_file_is_directory))
		return 0;
	return ((unsigned long long)information.size_high << 32) | information.size_low;
}

void vw_size_text(unsigned long long bytes, char *out, int size)
{
	double megabytes = (double)bytes / (1024.0 * 1024.0);

	if (megabytes >= 1000.0)
		snprintf(out, (size_t)size, "%.1f GB", megabytes / 1024.0);
	else if (megabytes >= 1.0)
		snprintf(out, (size_t)size, "%.0f MB", megabytes);
	else
		snprintf(out, (size_t)size, "less than 1 MB");
}

void vw_time_text(double seconds, char *out, int size)
{
	if (seconds < 50.0)
		snprintf(out, (size_t)size, "less than a minute");
	else if (seconds < 90.0)
		snprintf(out, (size_t)size, "about a minute");
	else if (seconds < 3600.0)
		snprintf(out, (size_t)size, "about %d minutes", (int)((seconds + 30.0) / 60.0));
	else
		snprintf(out, (size_t)size, "about %.1f hours", seconds / 3600.0);
}

/* the folders of a path made, the last one too */
static int make_folders(const char *path)
{
	char part[VW_PATH];
	size_t index;

	snprintf(part, sizeof(part), "%s", path);
	for (index = 1; part[index]; index++)
	{
		if (part[index] == '/' && part[index - 1] != ':' && part[index - 1] != '/')
		{
			part[index] = 0;
			if (!vw_is_folder(part))
				posix_make_directory(part);
			part[index] = '/';
		}
	}
	if (!vw_is_folder(part))
		posix_make_directory(part);
	return vw_is_folder(part);
}

/* a file read whole (malloc'd, a 0 after it); NULL when it is not there or is more than most bytes */
static unsigned char *read_file(const char *path, unsigned int most, unsigned int *size)
{
	unsigned long long length = vw_file_size(path);
	FILE *file;
	unsigned char *bytes;

	*size = 0;
	if (length > most || !(file = fopen(path, "rb")))
		return NULL;
	bytes = malloc((size_t)length + 1);
	if (bytes && fread(bytes, 1, (size_t)length, file) != (size_t)length)
	{
		free(bytes);
		bytes = NULL;
	}
	fclose(file);
	if (bytes)
	{
		bytes[length] = 0;
		*size = (unsigned int)length;
	}
	return bytes;
}

/* a check of a file cheap enough for a 500 MB map: its size and three 64 KB pieces (its start, middle and end) */
static unsigned int quick_check(const char *path)
{
	unsigned long long length = vw_file_size(path);
	unsigned char *buffer = malloc(65536);
	FILE *file = buffer ? fopen(path, "rb") : NULL;
	unsigned int hash = 2166136261u;
	int piece;

	if (file)
	{
		for (piece = 0; piece < 3; piece++)
		{
			unsigned long long at = piece == 0 ? 0 : piece == 1 ? length / 2 : length > 65536 ? length - 65536 : 0;
			posix_ulong low, high;
			size_t got, index;

			fflush(file);
			if (posix_seek(fileno(file), (posix_long)(at & 0xFFFFFFFFu), (posix_long)(at >> 32), 0, &low, &high) != 0)
				break;
			got = fread(buffer, 1, 65536, file);
			for (index = 0; index < got; index++)
				hash = (hash ^ buffer[index]) * 16777619u;
		}
		fclose(file);
	}
	free(buffer);
	return hash ^ (unsigned int)length ^ (unsigned int)(length >> 32);
}

/* ---------- Steam */

int vw_vdf_libraries(const char *text, int length, char (*paths)[VW_PATH], int maximum)
{
	int count = 0, at = 0;

	/* ("path" <white space> "<value>": a backslash before a backslash or a quote, as Steam writes Windows paths) */
	while (at + 6 <= length && count < maximum)
	{
		int used = 0;

		if (memcmp(text + at, "\"path\"", 6))
		{
			at++;
			continue;
		}
		at += 6;
		while (at < length && (text[at] == ' ' || text[at] == '\t'))
			at++;
		if (at >= length || text[at] != '"')
			continue;
		for (at++; at < length && text[at] != '"' && text[at] != '\n' && used + 1 < VW_PATH; at++)
		{
			if (text[at] == '\\' && at + 1 < length && (text[at + 1] == '\\' || text[at + 1] == '"'))
				at++;
			paths[count][used++] = text[at] == '\\' ? '/' : text[at];
		}
		paths[count][used] = 0;
		if (at < length && text[at] == '"' && used)
			count++;
	}
	return count;
}

/* MCC's install folder in a Steam library: Steam's own name for it, else the one its app manifest says */
static int library_mcc(const char *library, char *install, int size)
{
	char common[VW_PATH], manifest[VW_PATH], folder[256];
	unsigned char *text;
	unsigned int length;

	vw_join(common, sizeof(common), library, "steamapps/common");
	vw_join(install, size, common, "Halo The Master Chief Collection");
	if (vw_is_folder(install))
		return 1;
	vw_join(manifest, sizeof(manifest), library, "steamapps/appmanifest_976730.acf");
	if ((text = read_file(manifest, 256 * 1024, &length)) != NULL)
	{
		const char *at = strstr((const char *)text, "\"installdir\"");
		int used = 0;

		if (at)
		{
			for (at += 12; *at == ' ' || *at == '\t'; at++)
				;
			if (*at == '"')
			{
				for (at++; *at && *at != '"' && *at != '\n' && *at != '/' && *at != '\\' && used + 1 < (int)sizeof(folder); at++)
					folder[used++] = *at;
			}
		}
		folder[used] = 0;
		free(text);
		if (used && strspn(folder, ".") != (size_t)used)
		{
			vw_join(install, size, common, folder);
			if (vw_is_folder(install))
				return 1;
		}
	}
	return 0;
}

int vw_steam_mcc_installs(char (*roots)[VW_PATH], int root_count, char (*installs)[VW_PATH], int maximum)
{
	static const char *const lists[] = { "steamapps/libraryfolders.vdf", "config/libraryfolders.vdf" };
	char (*libraries)[VW_PATH] = malloc(sizeof(*libraries) * VW_MAXIMUM_ROOTS * 4);
	int library_count = 0, count = 0, root, list, index, other;

	if (!libraries)
		return 0;
	for (root = 0; root < root_count; root++)
	{
		char (*named)[VW_PATH] = malloc(sizeof(*named) * VW_MAXIMUM_ROOTS);
		int named_count = 0;

		if (!vw_is_folder(roots[root]) || !named)
		{
			free(named);
			continue;
		}
		snprintf(named[named_count++], VW_PATH, "%s", roots[root]);
		for (list = 0; list < 2; list++)
		{
			char path[VW_PATH];
			unsigned char *text;
			unsigned int length;

			vw_join(path, sizeof(path), roots[root], lists[list]);
			if ((text = read_file(path, 1024 * 1024, &length)) != NULL)
			{
				named_count += vw_vdf_libraries((const char *)text, (int)length, named + named_count, VW_MAXIMUM_ROOTS - named_count);
				free(text);
			}
		}
		for (index = 0; index < named_count && library_count < VW_MAXIMUM_ROOTS * 4; index++)
		{
			for (other = 0; other < library_count && strcmp(libraries[other], named[index]); other++)
				;
			if (other == library_count && vw_is_folder(named[index]))
				snprintf(libraries[library_count++], VW_PATH, "%s", named[index]);
		}
		free(named);
	}
	for (index = 0; index < library_count && count < maximum; index++)
	{
		char install[VW_PATH];

		if (!library_mcc(libraries[index], install, sizeof(install)))
			continue;
		for (other = 0; other < count && strcmp(installs[other], install); other++)
			;
		if (other == count)
			snprintf(installs[count++], VW_PATH, "%s", install);
	}
	free(libraries);
	return count;
}

/* ---------- sources */

/* which game's map a file is (content_map_kind) */
static int map_kind(const char *path)
{
	unsigned char *header = malloc(CONTENT_MAP_KIND_HEADER_SIZE);
	FILE *file = header ? fopen(path, "rb") : NULL;
	struct content_map_info info;
	int kind = CONTENT_MAP_KIND_UNKNOWN;

	if (file)
	{
		size_t got = fread(header, 1, CONTENT_MAP_KIND_HEADER_SIZE, file);

		fclose(file);
		memset(&info, 0, sizeof(info));
		kind = content_map_kind_of(header, got, &info);
		/* (Halo 1: the Xbox's maps alone here, the ones the Vita plays; MCC's Halo 1 is its own set) */
		if (kind == CONTENT_MAP_KIND_HALO1 && info.cache_version != CONTENT_MAP_VERSION_XBOX &&
			info.cache_version != CONTENT_MAP_VERSION_MCC)
			kind = CONTENT_MAP_KIND_UNKNOWN;
		if (kind == CONTENT_MAP_KIND_HALO1 && info.cache_version == CONTENT_MAP_VERSION_MCC)
			kind = -1;
	}
	free(header);
	return kind;
}

/* a map that is not a level: the menus' and the shared ones */
static int map_is_shared(const char *name)
{
	static const char *const shared[] = { "shared", "mainmenu", "single_player_shared", "campaign", "ui", "bitmaps", "sounds",
		"loc" };
	size_t index;

	for (index = 0; index < sizeof(shared) / sizeof(*shared); index++)
	{
		if (same_text(name, shared[index]))
			return 1;
	}
	return 0;
}

/* one folder of maps as a source: 1 when it holds a game's maps */
static int folder_source(const char *folder, int from, struct vw_source *source)
{
	void *directory = posix_directory_open(folder);
	char name[256], path[VW_PATH];
	int counts[VW_GAME_COUNT][4], game, set, best_game = -1, best_set = 0, has_shared = 0, has_ui = 0, has_gulch = 0;

	memset(counts, 0, sizeof(counts));
	memset(source, 0, sizeof(*source));
	if (!directory)
		return 0;
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		int kind;

		if (!ends_with(name, ".map"))
			continue;
		vw_join(path, sizeof(path), folder, name);
		kind = map_kind(path);
		game = kind == CONTENT_MAP_KIND_HALO1 || kind == -1 ? VW_GAME_HALO1 : kind == CONTENT_MAP_KIND_HALO2_XBOX ||
			kind == CONTENT_MAP_KIND_HALO2_MCC ? VW_GAME_HALO2 : kind == CONTENT_MAP_KIND_HALO3_MCC ||
			kind == CONTENT_MAP_KIND_HALO3_X360 ? VW_GAME_HALO3 : -1;
		set = kind == CONTENT_MAP_KIND_HALO1 || kind == CONTENT_MAP_KIND_HALO2_XBOX ? VW_SET_XBOX :
			kind == CONTENT_MAP_KIND_HALO3_X360 ? VW_SET_XBOX360 : VW_SET_MCC;
		if (game < 0)
			continue;
		counts[game][set]++;
		has_shared |= same_text(name, "shared.map");
		has_ui |= same_text(name, "ui.map");
		has_gulch |= same_text(name, "bloodgulch.map");
	}
	posix_directory_close(directory);
	for (game = 0; game < VW_GAME_COUNT; game++)
	{
		for (set = 1; set < 4; set++)
		{
			if (counts[game][set] && (best_game < 0 || counts[game][set] > counts[best_game][best_set]))
				best_game = game, best_set = set;
		}
	}
	if (best_game < 0)
		return 0;
	source->game = best_game;
	source->set = best_set;
	source->from = from;
	snprintf(source->folder, sizeof(source->folder), "%s", folder);
	if (best_game == VW_GAME_HALO1)
	{
		if (!has_ui)
			snprintf(source->missing, sizeof(source->missing), "ui.map");
		if (!has_gulch)
			snprintf(source->missing + strlen(source->missing), sizeof(source->missing) - strlen(source->missing), "%sbloodgulch.map",
				source->missing[0] ? ", " : "");
	}
	else if (!has_shared)
		snprintf(source->missing, sizeof(source->missing), "shared.map");
	{
		struct vw_level *levels = malloc(sizeof(*levels) * VW_MAXIMUM_LEVELS);
		int index;

		source->level_count = levels ? vw_source_levels(source, levels, VW_MAXIMUM_LEVELS) : 0;
		for (index = 0; index < source->level_count; index++)
			source->bytes += levels[index].bytes;
		free(levels);
	}
	if (!source->level_count && !source->missing[0])
		snprintf(source->missing, sizeof(source->missing), "its levels");
	return 1;
}

int vw_folder_sources(const char *folder, int from, struct vw_source *sources, int maximum, char *why, int why_size)
{
	static const char *const places[] = { "", "maps", "halo1/maps", "halo2/h2_maps_win64_dx11", "halo3/maps" };
	int count = 0;
	size_t place;

	if (why_size)
		why[0] = 0;
	if (!vw_is_folder(folder))
	{
		snprintf(why, (size_t)why_size, "That folder can't be opened.");
		return 0;
	}
	for (place = 0; place < sizeof(places) / sizeof(*places) && count < maximum; place++)
	{
		char path[VW_PATH];
		int other;

		if (places[place][0])
			vw_join(path, sizeof(path), folder, places[place]);
		else
			snprintf(path, sizeof(path), "%s", folder);
		if (!vw_is_folder(path) || !folder_source(path, from, &sources[count]))
			continue;
		/* (MCC's Halo 1 maps are not the Xbox's: the Vita plays the Xbox's alone) */
		if (sources[count].game == VW_GAME_HALO1 && sources[count].set == VW_SET_MCC)
			continue;
		for (other = 0; other < count && (sources[other].game != sources[count].game || sources[other].set != sources[count].set);
			other++)
			;
		if (other == count)
			count++;
	}
	if (!count)
		snprintf(why, (size_t)why_size, "That folder has no Halo, Halo 2 or Halo 3 map files in it.");
	return count;
}

int vw_install_has_odst(const char *install)
{
	char path[VW_PATH];

	vw_join(path, sizeof(path), install, "halo3odst/maps");
	return vw_is_folder(path);
}

int vw_source_levels(const struct vw_source *source, struct vw_level *levels, int maximum)
{
	void *directory = posix_directory_open(source->folder);
	char name[256], path[VW_PATH];
	int count = 0, index, other;

	while (directory && count < maximum && posix_directory_next(directory, name, sizeof(name)))
	{
		struct vw_level *level = &levels[count];

		if (!ends_with(name, ".map") || strlen(name) >= VW_NAME + 4)
			continue;
		name[strlen(name) - 4] = 0;
		if (source->game != VW_GAME_HALO1 && map_is_shared(name))
			continue;
		vw_join(path, sizeof(path), source->folder, name);
		strcat(path, ".map");
		if (!vw_is_file(path))
			continue;
		memset(level, 0, sizeof(*level));
		level->game = source->game;
		snprintf(level->name, sizeof(level->name), "%s", name);
		level->bytes = vw_file_size(path);
		level->mission = source->game != VW_GAME_HALO1 && isdigit((unsigned char)name[0]);
		count++;
	}
	if (directory)
		posix_directory_close(directory);
	/* (multiplayer levels first, each kind by name) */
	for (index = 0; index < count; index++)
	{
		for (other = index + 1; other < count; other++)
		{
			int after = levels[index].mission != levels[other].mission ? levels[index].mission :
				strcmp(levels[index].name, levels[other].name) > 0;

			if (after)
			{
				struct vw_level swap = levels[index];

				levels[index] = levels[other];
				levels[other] = swap;
			}
		}
	}
	return count;
}

/* ---------- the Vita's memory card as a drive */

int vw_card_check(const char *root, struct vw_card *card)
{
	static const char *const marks[] = { "id.dat", "appmeta", "license", "user", "shell", "app/VITASHELL", "bgdl", "psm", "tai" };
	char path[VW_PATH];
	posix_ulong free_low = 0, free_high = 0, total_low = 0, total_high = 0;
	size_t index;
	int has_app_folder, has_data_folder;

	memset(card, 0, sizeof(*card));
	snprintf(card->root, sizeof(card->root), "%s", root);
	vw_join(path, sizeof(path), root, "app");
	has_app_folder = vw_is_folder(path);
	vw_join(path, sizeof(path), root, "data");
	has_data_folder = vw_is_folder(path);
	if (!has_app_folder || !has_data_folder)
		return 0;
	vw_join(path, sizeof(path), root, "app/WRTV00001");
	card->has_app = vw_is_folder(path);
	vw_join(path, sizeof(path), root, "app/WRTD00001");
	card->has_dev_app = vw_is_folder(path);
	vw_join(path, sizeof(path), root, "data/warthog-vita");
	card->has_data = vw_is_folder(path);
	vw_join(path, sizeof(path), root, "data/warthog-vita-dev");
	card->has_dev_data = vw_is_folder(path);
	for (index = 0; index < sizeof(marks) / sizeof(*marks); index++)
	{
		vw_join(path, sizeof(path), root, marks[index]);
		card->marks += vw_is_folder(path) || vw_is_file(path);
	}
	if (posix_disk_space(root, &free_low, &free_high, &total_low, &total_high) == 0)
	{
		card->free_bytes = ((unsigned long long)free_high << 32) | free_low;
		card->total_bytes = ((unsigned long long)total_high << 32) | total_low;
	}
	return card->marks > 0 || card->has_app || card->has_dev_app || card->has_data || card->has_dev_data;
}

const char *vw_card_data_folder(const struct vw_card *card)
{
	/* (a tester's card with the test build alone keeps to the test build's folder) */
	if (card->has_dev_app && !card->has_app)
		return "data/warthog-vita-dev";
	return "data/warthog-vita";
}

/* ---------- a folder as a target */

/* a path below the target's root; 0 for one that would leave it */
static int target_path(const struct vw_target *target, const char *path, char *out, int size)
{
	if (!path[0] || path[0] == '/' || path[0] == '\\' || strstr(path, "..") || strchr(path, ':') || strchr(path, '\\'))
		return 0;
	return snprintf(out, (size_t)size, "%s%s", target->root, path) < size;
}

static unsigned char *folder_get(struct vw_target *target, const char *path, unsigned int *size)
{
	char full[VW_PATH];

	*size = 0;
	if (!target_path(target, path, full, sizeof(full)))
		return NULL;
	return read_file(full, SMALL_FILE_MOST, size);
}

static void parent_of(char *path)
{
	char *slash = strrchr(path, '/');

	if (slash)
		*slash = 0;
}

static int copy_file(const char *from, const char *to, vw_progress_proc progress, void *context, char *why, int why_size)
{
	FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
	unsigned char *buffer = malloc(COPY_BUFFER);
	size_t got;
	int ok = in && out && buffer;

	if (!in)
		snprintf(why, (size_t)why_size, "%s could not be read", from);
	else if (!out)
		snprintf(why, (size_t)why_size, "%s could not be written", to);
	while (ok && (got = fread(buffer, 1, COPY_BUFFER, in)) > 0)
	{
		if (fwrite(buffer, 1, got, out) != got)
		{
			ok = 0;
			snprintf(why, (size_t)why_size, "%s could not be written (is the card full?)", to);
		}
		else if (progress && !progress(context, got))
		{
			ok = 0;
			snprintf(why, (size_t)why_size, "stopped");
		}
	}
	if (in)
		fclose(in);
	if (out)
	{
		if (ok && (fflush(out) != 0 || posix_sync(fileno(out)) != 0))
		{
			ok = 0;
			snprintf(why, (size_t)why_size, "%s could not be written through to the card", to);
		}
		if (fclose(out) != 0 && ok)
		{
			ok = 0;
			snprintf(why, (size_t)why_size, "%s could not be closed", to);
		}
	}
	free(buffer);
	return ok;
}

static int folder_put(struct vw_target *target, const char *local, const char *path, vw_progress_proc progress, void *context)
{
	char full[VW_PATH], part[VW_PATH + 8], folder[VW_PATH];

	if (!target_path(target, path, full, sizeof(full)))
	{
		snprintf(target->why, sizeof(target->why), "%s is not a place of Warthog's folder", path);
		return 0;
	}
	snprintf(folder, sizeof(folder), "%s", full);
	parent_of(folder);
	if (!make_folders(folder))
	{
		snprintf(target->why, sizeof(target->why), "the folder %s could not be made", folder);
		return 0;
	}
	snprintf(part, sizeof(part), "%s" PART_SUFFIX, full);
	if (!copy_file(local, part, progress, context, target->why, sizeof(target->why)))
	{
		remove(part);
		return 0;
	}
	if (posix_replace_file(part, full) != 0)
	{
		snprintf(target->why, sizeof(target->why), "%s could not be put in place", full);
		remove(part);
		return 0;
	}
	return 1;
}

static int folder_put_bytes(struct vw_target *target, const void *bytes, unsigned int size, const char *path)
{
	char full[VW_PATH], part[VW_PATH + 8], folder[VW_PATH];
	FILE *file;
	int ok;

	if (!target_path(target, path, full, sizeof(full)))
		return 0;
	snprintf(folder, sizeof(folder), "%s", full);
	parent_of(folder);
	if (!make_folders(folder))
		return 0;
	snprintf(part, sizeof(part), "%s" PART_SUFFIX, full);
	file = fopen(part, "wb");
	ok = file && fwrite(bytes, 1, size, file) == size && fflush(file) == 0 && posix_sync(fileno(file)) == 0;
	if (file && fclose(file) != 0)
		ok = 0;
	if (ok && posix_replace_file(part, full) != 0)
		ok = 0;
	if (!ok)
	{
		snprintf(target->why, sizeof(target->why), "%s could not be written", full);
		remove(part);
	}
	return ok;
}

static int folder_make_folder(struct vw_target *target, const char *path)
{
	char full[VW_PATH];

	return target_path(target, path, full, sizeof(full)) && make_folders(full);
}

static int folder_remove(struct vw_target *target, const char *path)
{
	char full[VW_PATH];

	if (!target_path(target, path, full, sizeof(full)))
		return 0;
	return !vw_is_file(full) || remove(full) == 0;
}

static int folder_size(struct vw_target *target, const char *path, unsigned long long *size)
{
	char full[VW_PATH];

	*size = 0;
	if (!target_path(target, path, full, sizeof(full)) || !vw_is_file(full))
		return 0;
	*size = vw_file_size(full);
	return 1;
}

static void folder_close(struct vw_target *target)
{
	(void)target;
}

void vw_folder_target(struct vw_target *target, const char *card_root, const char *data_folder)
{
	memset(target, 0, sizeof(*target));
	target->settles_here = 1;
	target->get = folder_get;
	target->put = folder_put;
	target->put_bytes = folder_put_bytes;
	target->make_folder = folder_make_folder;
	target->remove = folder_remove;
	target->size = folder_size;
	target->close = folder_close;
	vw_join(target->local_root, sizeof(target->local_root), card_root, data_folder);
	snprintf(target->root, sizeof(target->root), "%s/", target->local_root);
}

/* ---------- the plan */

const char *vw_vita_folder(int game, int set)
{
	if (game == VW_GAME_HALO1)
		return set == VW_SET_XBOX ? "maps" : NULL;
	if (game == VW_GAME_HALO2)
		return set == VW_SET_XBOX ? "maps_halo2_xbox" : set == VW_SET_MCC ? "maps_halo2_mcc" : NULL;
	if (game == VW_GAME_HALO3)
		return set == VW_SET_XBOX360 ? "maps_halo3_xbox360" : set == VW_SET_MCC ? "maps_halo3_mcc" : NULL;
	return NULL;
}

static struct vw_item *item_add(struct vw_plan *plan, int kind, int game, const char *name, const char *local,
	unsigned long long bytes)
{
	struct vw_item *item;

	if (plan->count >= VW_MAXIMUM_ITEMS)
		return NULL;
	item = &plan->items[plan->count++];
	memset(item, 0, sizeof(*item));
	item->kind = kind;
	item->game = game;
	snprintf(item->name, sizeof(item->name), "%s", name);
	snprintf(item->local, sizeof(item->local), "%s", local);
	item->bytes = bytes;
	return item;
}

/* whether the Vita's list of game files has this one, as it is here ("<name> <size> <check>" lines) */
static int listed(const char *list, const char *name, unsigned long long size, unsigned int check)
{
	char line[VW_PATH];
	const char *at = list;
	size_t length;

	snprintf(line, sizeof(line), "%s %llu %08x\n", name, size, check);
	length = strlen(line);
	while (at && *at)
	{
		if (!strncmp(at, line, length))
			return 1;
		at = strchr(at, '\n');
		if (at)
			at++;
	}
	return 0;
}

/* a game file of the job: sent unless the Vita's list has it as it is here (and a card really holds it) */
static void game_file_add(struct vw_plan *plan, struct vw_target *target, const char *list, int game, const char *vita_folder,
	const char *folder, const char *name)
{
	char local[VW_PATH], remote[VW_PATH / 4];
	unsigned long long size, there = 0;
	struct vw_item *item;
	int index;

	vw_join(local, sizeof(local), folder, name);
	if (!(size = vw_file_size(local)))
		return;
	snprintf(remote, sizeof(remote), "%s/%s", vita_folder, name);
	for (index = 0; index < plan->count; index++)
	{
		if (plan->items[index].kind == VW_ITEM_GAME_FILE && !strcmp(plan->items[index].name, remote))
			return;
	}
	if (!(item = item_add(plan, VW_ITEM_GAME_FILE, game, remote, local, size)))
		return;
	snprintf(item->shown, sizeof(item->shown), "%s", name);
	item->state = VW_ITEM_NEW;
	if (listed(list, remote, size, quick_check(local)) && (!target->size || (target->size(target, remote, &there) && there == size)))
		item->state = VW_ITEM_SAME;
	/* (a card that holds the file already, put there by hand or by the Vita's own first start: left as it is) */
	else if (target->size && target->size(target, remote, &there) && there == size)
		item->state = VW_ITEM_SAME;
	if (item->state != VW_ITEM_SAME)
		item->send_bytes = size;
}

/* a folder's small files (a game's fonts, its levels' names and pictures): each a game file */
static void game_folder_add(struct vw_plan *plan, struct vw_target *target, const char *list, int game, const char *vita_folder,
	const char *folder, const char *inside)
{
	char path[VW_PATH], name[256], relative[512];
	void *directory;

	vw_join(path, sizeof(path), folder, inside);
	if (!(directory = posix_directory_open(path)))
		return;
	while (posix_directory_next(directory, name, sizeof(name)))
	{
		snprintf(relative, sizeof(relative), "%s/%s", inside, name);
		game_file_add(plan, target, list, game, vita_folder, folder, relative);
	}
	posix_directory_close(directory);
}

/* a made level (or the Halo 3 levels' shared sounds: kind) against the Vita's: the bytes a send would carry, by the two
indexes alone */
static void level_item(const struct vw_job *job, struct vw_target *target, struct vw_plan *plan, const struct vw_level *level,
	int kind)
{
	struct made_delta_index here, card, next;
	char local[VW_PATH], path[VW_PATH];
	unsigned char *bytes;
	unsigned int size;
	struct vw_item *item;
	int file, has_card = 0, has_next = 0, pending = 1;

	snprintf(path, sizeof(path), "%s/vitamaps/%s/%s", job->made, vw_game_title(level->game), level->name);
	vw_join(local, sizeof(local), path, MADE_DELTA_INDEX_NAME);
	if (!made_delta_index_read(local, &here))
		return;
	memset(&card, 0, sizeof(card));
	memset(&next, 0, sizeof(next));
	snprintf(local, sizeof(local), "vitamaps/%s/%s/" MADE_DELTA_INDEX_NAME, vw_game_title(level->game), level->name);
	if ((bytes = target->get(target, local, &size)) != NULL)
	{
		has_card = made_delta_index_parse(bytes, size, &card);
		free(bytes);
	}
	/* (a send the Vita has not put in place yet: when it is this one, there is nothing to send) */
	snprintf(local, sizeof(local), "vitamaps/%s/%s/" MADE_DELTA_NEXT_NAME, vw_game_title(level->game), level->name);
	if ((bytes = target->get(target, local, &size)) != NULL)
	{
		has_next = made_delta_index_parse(bytes, size, &next);
		free(bytes);
	}
	if (!(item = item_add(plan, kind, level->game, level->name, path, 0)))
		return;
	snprintf(item->shown, sizeof(item->shown), "%s", level->shown[0] ? level->shown : level->name);
	for (file = 0; file < here.file_count; file++)
	{
		const struct made_delta_file *to = &here.files[file];
		const struct made_delta_file *from = has_card ? made_delta_index_find(&card, to->name) : NULL;
		const struct made_delta_file *waiting = has_next ? made_delta_index_find(&next, to->name) : NULL;

		item->bytes += to->size;
		if (!waiting || waiting->size != to->size || waiting->hash != to->hash)
			pending = 0;
		if (from && from->size == to->size && from->hash == to->hash)
			continue;
		item->send_bytes += from ? made_delta_literal_bytes(from, to) : to->size;
	}
	if (has_next && pending)
		item->send_bytes = 0;
	item->state = !item->send_bytes ? VW_ITEM_SAME : has_card && card.file_count ? VW_ITEM_CHANGED : VW_ITEM_NEW;
	made_delta_index_free(&here);
	if (has_card)
		made_delta_index_free(&card);
	if (has_next)
		made_delta_index_free(&next);
}

int vw_plan_build(const struct vw_job *job, struct vw_target *target, struct vw_plan *plan, char *why, int why_size)
{
	unsigned char *list;
	unsigned int list_size;
	int game, index;

	memset(plan, 0, sizeof(*plan));
	why[0] = 0;
	target->why[0] = 0;
	list = target->get(target, FILES_LIST, &list_size);
	if (!list && target->why[0])
	{
		/* (no list is a first send; a target that could not be asked is not) */
		snprintf(why, (size_t)why_size, "%s", target->why);
		return 0;
	}
	made_delta_host_paths(1);
	if (job->package[0] && !job->vita_has_app)
	{
		struct vw_item *item = item_add(plan, VW_ITEM_APP, -1, INSTALL_FOLDER "/" INSTALL_FILE, job->package,
			vw_file_size(job->package));

		if (item)
		{
			item->state = listed(list ? (const char *)list : "", item->name, item->bytes, quick_check(job->package)) ?
				VW_ITEM_SAME : VW_ITEM_NEW;
			item->send_bytes = item->state == VW_ITEM_SAME ? 0 : item->bytes;
		}
	}
	for (game = 0; game < VW_GAME_COUNT; game++)
	{
		const struct vw_source *source = &job->sources[game];
		const char *vita_folder = job->has_source[game] ? vw_vita_folder(game, source->set) : NULL;
		const char *text = list ? (const char *)list : "";
		int any = 0, mission = 0;

		if (!vita_folder)
			continue;
		for (index = 0; index < job->level_count; index++)
		{
			char name[VW_NAME + 8];

			if (job->levels[index].game != game || !job->levels[index].ticked)
				continue;
			any = 1;
			mission |= job->levels[index].mission;
			snprintf(name, sizeof(name), "%s.map", job->levels[index].name);
			game_file_add(plan, target, text, game, vita_folder, source->folder, name);
		}
		if (!any || game == VW_GAME_HALO1)
			continue;
		game_file_add(plan, target, text, game, vita_folder, source->folder, "shared.map");
		game_file_add(plan, target, text, game, vita_folder, source->folder, "mainmenu.map");
		if (mission)
		{
			game_file_add(plan, target, text, game, vita_folder, source->folder, "single_player_shared.map");
			game_file_add(plan, target, text, game, vita_folder, source->folder, "campaign.map");
		}
		game_folder_add(plan, target, text, game, vita_folder, source->folder, "fonts");
		game_folder_add(plan, target, text, game, vita_folder, source->folder, "info");
		game_folder_add(plan, target, text, game, vita_folder, source->folder, "images");
	}
	for (index = 0; index < job->level_count; index++)
	{
		if (job->levels[index].ticked && vw_game_title(job->levels[index].game))
			level_item(job, target, plan, &job->levels[index], VW_ITEM_LEVEL);
	}
	/* (the sounds every Halo 3 level shares - most of a level's sound is in the shared map - go with any Halo 3 level,
	once: their own folder, sent as a level is; a make before them has none, and nothing is listed) */
	for (index = 0; index < job->level_count; index++)
	{
		if (job->levels[index].ticked && job->levels[index].game == VW_GAME_HALO3)
		{
			struct vw_level sounds;

			memset(&sounds, 0, sizeof(sounds));
			sounds.game = VW_GAME_HALO3;
			snprintf(sounds.name, sizeof(sounds.name), "sounds");
			snprintf(sounds.shown, sizeof(sounds.shown), "%s", vw_text(VW_TEXT_PLAN_SOUNDS_WORDS));
			level_item(job, target, plan, &sounds, VW_ITEM_SOUNDS);
			break;
		}
	}
	free(list);
	for (index = 0; index < plan->count; index++)
	{
		const struct vw_item *item = &plan->items[index];

		plan->send_bytes += item->send_bytes;
		/* (the room a card needs: a level's new files lie beside the old ones until they are checked) */
		plan->room_bytes += (item->kind == VW_ITEM_LEVEL || item->kind == VW_ITEM_SOUNDS) && item->send_bytes ? item->bytes :
			item->send_bytes;
		if (item->kind == VW_ITEM_LEVEL)
		{
			plan->new_count += item->state == VW_ITEM_NEW;
			plan->changed_count += item->state == VW_ITEM_CHANGED;
			plan->same_count += item->state == VW_ITEM_SAME;
		}
	}
	return 1;
}

/* ---------- the send */

struct send_state
{
	struct vw_send_progress *progress;
	unsigned long long base, item_bytes, item_most;
};

static int send_progress(void *context, unsigned long long bytes)
{
	struct send_state *state = context;

	state->item_bytes += bytes;
	if (state->item_bytes > state->item_most)
		state->item_bytes = state->item_most;
	state->progress->done_bytes = state->base + state->item_bytes;
	return !state->progress->stop;
}

/* a line for the Vita's list of game files, added to the text held here and the list written again */
static int list_add(struct vw_target *target, char **list, const struct vw_item *item)
{
	char line[VW_PATH];
	size_t used = *list ? strlen(*list) : 0, length;
	char *grown;

	snprintf(line, sizeof(line), "%s %llu %08x\n", item->name, item->bytes, quick_check(item->local));
	length = strlen(line);
	if (!(grown = realloc(*list, used + length + 1)))
		return 0;
	memcpy(grown + used, line, length + 1);
	*list = grown;
	return target->put_bytes(target, grown, (unsigned int)(used + length), FILES_LIST);
}

/* a made level sent: the files the target lacks, the target index last; a card's folder then settled here */
static int send_level(struct vw_target *target, const struct vw_item *item, struct send_state *state, char *why, int why_size)
{
	struct made_delta_index here, card, target_index;
	char remote[VW_PATH / 2], path[VW_PATH], scratch[VW_PATH], local[VW_PATH];
	unsigned char *bytes;
	unsigned int size;
	int file, ok = 1, has_card = 0;

	memset(&card, 0, sizeof(card));
	memset(&target_index, 0, sizeof(target_index));
	vw_join(path, sizeof(path), item->local, MADE_DELTA_INDEX_NAME);
	if (!made_delta_index_read(path, &here))
	{
		snprintf(why, (size_t)why_size, "%s was not made whole", item->shown);
		return 0;
	}
	snprintf(remote, sizeof(remote), "vitamaps/%s/%s", vw_game_title(item->game), item->name);
	target->make_folder(target, remote);
	/* (a card: what an earlier send left is put in place first, so the patches are from what is there) */
	if (target->settles_here)
	{
		char folder[VW_PATH], settle_why[MADE_DELTA_WHY];

		snprintf(folder, sizeof(folder), "%s%s/", target->root, remote);
		made_delta_settle(folder, settle_why, sizeof(settle_why));
	}
	snprintf(path, sizeof(path), "%s/" MADE_DELTA_INDEX_NAME, remote);
	if ((bytes = target->get(target, path, &size)) != NULL)
	{
		has_card = made_delta_index_parse(bytes, size, &card);
		free(bytes);
	}
	/* (the files as they are now, chunked again and their index written again: a file changed since its index is
	sent as it is. The index is made_delta's own to build and to free: its memory is not this unit's) */
	{
		const char *names[64];
		char folder[VW_PATH];

		for (file = 0; file < here.file_count && file < 63; file++)
			names[file] = here.files[file].name;
		names[file] = NULL;
		snprintf(folder, sizeof(folder), "%s/", item->local);
		if (!made_delta_index_folder(folder, names, &target_index) || target_index.file_count != here.file_count)
		{
			ok = 0;
			snprintf(why, (size_t)why_size, "%s's files could not be read", item->shown);
		}
	}
	for (file = 0; ok && file < target_index.file_count; file++)
	{
		const struct made_delta_file *to = &target_index.files[file];
		const struct made_delta_file *from = has_card ? made_delta_index_find(&card, to->name) : NULL;
		unsigned long long literal = 0, patch_size = 0;
		FILE *out;

		vw_join(local, sizeof(local), item->local, to->name);
		snprintf(path, sizeof(path), "%s/%s" MADE_DELTA_PATCH_SUFFIX, remote, to->name);
		if (from && from->size == to->size && from->hash == to->hash)
		{
			/* (a patch an earlier send left for it is not wanted) */
			target->remove(target, path);
			continue;
		}
		if (!from && target->settles_here)
		{
			/* (a card with none of it: the file itself, which the settle checks against the index and puts in place) */
			snprintf(path, sizeof(path), "%s/%s" MADE_DELTA_NEW_SUFFIX, remote, to->name);
			ok = target->put(target, local, path, send_progress, state);
		}
		else
		{
			unsigned long long before = state->item_bytes;

			snprintf(scratch, sizeof(scratch), "%s.sending", local);
			out = fopen(scratch, "wb");
			ok = out && made_delta_patch_write(out, from, local, to, &literal, &patch_size);
			if (out && fclose(out) != 0)
				ok = 0;
			if (!ok)
				snprintf(target->why, sizeof(target->why), "the changes to %s could not be worked out", to->name);
			ok = ok && target->put(target, scratch, path, NULL, NULL);
			remove(scratch);
			/* (counted as the bytes the plan said: what is new in the file) */
			state->item_bytes = before;
			if (ok)
				ok = send_progress(state, from ? made_delta_literal_bytes(from, to) : to->size);
		}
		if (!ok)
			snprintf(why, (size_t)why_size, "%s", state->progress->stop ? "stopped" : target->why);
	}
	if (ok)
	{
		/* (the target index last: the folder's own, just written) */
		vw_join(local, sizeof(local), item->local, MADE_DELTA_INDEX_NAME);
		snprintf(path, sizeof(path), "%s/" MADE_DELTA_NEXT_NAME, remote);
		ok = target->put(target, local, path, NULL, NULL);
		if (!ok)
			snprintf(why, (size_t)why_size, "%s", target->why);
	}
	if (ok && target->settles_here)
	{
		char folder[VW_PATH], settle_why[MADE_DELTA_WHY];

		snprintf(folder, sizeof(folder), "%s%s/", target->root, remote);
		if (!made_delta_settle(folder, settle_why, sizeof(settle_why)))
		{
			ok = 0;
			snprintf(why, (size_t)why_size, "%s could not be put in place on the card (%s)", item->shown, settle_why);
		}
	}
	made_delta_index_free(&here);
	if (has_card)
		made_delta_index_free(&card);
	made_delta_index_free(&target_index);
	return ok;
}

int vw_plan_send(const struct vw_job *job, struct vw_target *target, struct vw_plan *plan, struct vw_send_progress *progress,
	char *why, int why_size)
{
	struct send_state state;
	unsigned int list_size;
	char *list = (char *)target->get(target, FILES_LIST, &list_size);
	int index, ok = 1;

	(void)job;
	why[0] = 0;
	memset(&state, 0, sizeof(state));
	state.progress = progress;
	made_delta_host_paths(1);
	/* (a card: what an earlier send left waiting is put in place, whether or not anything more goes to that level) */
	for (index = 0; target->settles_here && index < plan->count; index++)
	{
		const struct vw_item *item = &plan->items[index];
		char folder[VW_PATH], settle_why[MADE_DELTA_WHY];

		if (item->kind != VW_ITEM_LEVEL && item->kind != VW_ITEM_SOUNDS)
			continue;
		snprintf(folder, sizeof(folder), "%svitamaps/%s/%s/", target->root, vw_game_title(item->game), item->name);
		made_delta_settle(folder, settle_why, sizeof(settle_why));
	}
	for (index = 0; ok && index < plan->count; index++)
	{
		struct vw_item *item = &plan->items[index];

		if (!item->send_bytes || item->sent)
			continue;
		progress->item = index;
		state.item_bytes = 0;
		state.item_most = item->send_bytes;
		if (progress->stop)
		{
			ok = 0;
			snprintf(why, (size_t)why_size, "stopped");
			break;
		}
		if (item->kind == VW_ITEM_LEVEL || item->kind == VW_ITEM_SOUNDS)
			ok = send_level(target, item, &state, why, why_size);
		else
		{
			ok = target->put(target, item->local, item->name, send_progress, &state) && list_add(target, &list, item);
			if (!ok)
				snprintf(why, (size_t)why_size, "%s", progress->stop ? "stopped" : target->why);
		}
		item->sent = ok;
		item->failed = !ok;
		state.base += item->send_bytes;
		if (ok)
			progress->done_bytes = state.base;
	}
	free(list);
	if (!ok)
		platform_log("vita wizard: the send stopped: %s", why);
	return ok;
}

/* ---------- what is remembered */

void vw_memory_read(struct vw_memory *memory, const char *path)
{
	unsigned int size;

	memset(memory, 0, sizeof(*memory));
	snprintf(memory->path, sizeof(memory->path), "%s", path);
	memory->text = (char *)read_file(path, SMALL_FILE_MOST, &size);
	if (!memory->text)
		memory->text = calloc(1, 1);
}

/* the line of a key: its start, or NULL */
static char *memory_line(const struct vw_memory *memory, const char *key)
{
	size_t length = strlen(key);
	char *at = memory->text;

	while (at && *at)
	{
		if (!strncmp(at, key, length) && at[length] == ' ')
			return at;
		at = strchr(at, '\n');
		if (at)
			at++;
	}
	return NULL;
}

const char *vw_memory_get(const struct vw_memory *memory, const char *key, char *out, int size)
{
	const char *line = memory->text ? memory_line(memory, key) : NULL;

	out[0] = 0;
	if (line)
	{
		line += strlen(key) + 1;
		snprintf(out, (size_t)size, "%.*s", (int)strcspn(line, "\r\n"), line);
	}
	return out;
}

static void memory_cut(struct vw_memory *memory, char *line)
{
	char *end = strchr(line, '\n');

	end = end ? end + 1 : line + strlen(line);
	memmove(line, end, strlen(end) + 1);
}

void vw_memory_set(struct vw_memory *memory, const char *key, const char *value)
{
	char *line, *grown;
	size_t used;

	if (!memory->text || strchr(key, ' ') || strchr(key, '\n') || strchr(value, '\n'))
		return;
	if ((line = memory_line(memory, key)) != NULL)
		memory_cut(memory, line);
	used = strlen(memory->text);
	if (!(grown = realloc(memory->text, used + strlen(key) + strlen(value) + 3)))
		return;
	memory->text = grown;
	sprintf(grown + used, "%s %s\n", key, value);
}

void vw_memory_forget(struct vw_memory *memory, const char *prefix)
{
	size_t length = strlen(prefix);
	char *at = memory->text;

	while (at && *at)
	{
		if (!strncmp(at, prefix, length))
			memory_cut(memory, at);
		else
		{
			at = strchr(at, '\n');
			if (at)
				at++;
		}
	}
}

int vw_memory_write(const struct vw_memory *memory)
{
	char part[VW_PATH + 8];
	FILE *file;
	int ok;

	if (!memory->text || !memory->path[0])
		return 0;
	snprintf(part, sizeof(part), "%s" PART_SUFFIX, memory->path);
	file = fopen(part, "wb");
	ok = file && fputs(memory->text, file) >= 0;
	if (file && fclose(file) != 0)
		ok = 0;
	if (ok && posix_replace_file(part, memory->path) != 0)
		ok = 0;
	if (!ok)
		remove(part);
	return ok;
}

void vw_memory_free(struct vw_memory *memory)
{
	free(memory->text);
	memory->text = NULL;
}

#endif
