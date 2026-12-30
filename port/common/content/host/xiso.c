/*
XISO.C

Copies the maps folder, and the Bink movies, out of an Xbox disc image (an "xiso", or a whole
disc's ".iso"), for the desktop ports' first start without game data
(sdl_platform.c). The Android app does the same in Java (XisoExtractor.java
in port/android, a port of this file).

The reader is based on the XISO reader in Milenko's Theseus project
(theseus/desktop/xiso.cpp and theseuslib/src/xiso.c, GPL-3.0-or-later),
which finds default.xbe in an image's root directory. This one walks every
directory below the maps folder instead, and copies the files out.

An Xbox disc's file system (XDVDFS) is made of 2048-byte sectors. Sector 32
(byte 0x10000) holds the volume descriptor: "MICROSOFT*XBOX*MEDIA", then the
root directory's sector and its size in bytes. A directory is a table of
entries, each a 14-byte header and a name:

	0	left subtree offset (16 bits, in 4-byte units; 0: none, since
		offset 0 is the tree's root)
	2	right subtree offset
	4	the file's or directory's first sector (32 bits)
	8	its size in bytes (32 bits)
	12	attributes (0x10: a directory)
	13	the name's length, then the name (not terminated)

Entries are 4-byte aligned and never cross a sector; the rest of a sector is
padding (0xff bytes). Rather than step over the padding, the walk follows
the entries' tree from the table's first entry, which is its root: a
directory's entries form a binary search tree by name (AVL-balanced), so an
in-order walk lists them sorted. A file is one run of sectors. An empty
directory has no table (size 0).

Images made from a whole disc (rather than its game partition, as xiso
tools make) put the partition further in: 0x18300000 bytes on an original
Xbox disc (XGD1), 0x0fd90000 or 0x02080000 on the Xbox 360's XGD2 and XGD3
discs. Each is tried in turn for the volume descriptor. Images are larger
than 2 GB, so every offset is 64-bit.

The maps folder is "maps", or on a European disc with one per language
("maps_en", "maps_fr", ...) the one for the system's language, else
English's, else the first. Every file in it, and in any folders inside it,
is written to <destination>/assets_halo/maps.partial, which becomes
<destination>/assets_halo/maps (in place of an empty maps folder) once all
of them are there, so an interrupted copy never leaves maps/ui.map behind
and the next start asks again. A maps.partial from an earlier copy is
removed first (a link there taken away, never followed), and a copy that
fails removes its own.

The disc's bink folder holds the movies (intro.bik, credits.bik, attract1.bik
to attract3.bik, and one more of each per language on some discs). Each .bik
file the destination's bink folder (assets_halo/bink, or a bink folder
there from before 0.9.3) lacks is copied there, after the maps, under the
disc's name: the game looks for d:\\bink\\<name>.bik, and finds
it whatever the case. A file already there is never replaced. A disc without
a bink folder, or a movie that cannot be copied, does not fail the
extraction: the game skips movies it cannot find.
*/

/* (the desktop ports and iOS's launcher: the Android app imports the game
data itself) */
#if !defined(HALO_ANDROID) || defined(HALO_IOS)

#ifdef HALO_EXTRACTOR_STANDALONE
/* Built for the Switch host, which calls this from its own start-up rather
 * than from inside the game. platform.h is the game's platform layer and
 * brings the SDK's headers with it, which the host build has no business
 * seeing; of everything in it this file uses three functions, declared here and
 * supplied by the host. posix.h and xiso.h are its own and are used as they
 * are. */
void platform_log(const char *format, ...) __attribute__((format(printf, 1, 2)));
/* (and the data root's assets_halo folders, game_assets.h, as platform.h
declares them) */
int platform_assets_folder(const char *root, const char *name, char *path, unsigned long size);
int platform_assets_folder_make(const char *root, const char *name, char *path, unsigned long size);
#else
#include "../../../linux/src/platform.h"
#endif
#include "../../../linux/src/posix.h"
#include "../../../linux/src/xiso.h"
#include "../../../linux/src/halo2_files.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../../linux/game/content_bytes.h"
#include "../../../linux/game/content_map_header.h"

#ifndef O_LARGEFILE
#define O_LARGEFILE 0
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

enum
{
	SECTOR_SIZE = 2048,
	VOLUME_SECTOR = 32,
	ENTRY_HEADER_SIZE = 14,
	ATTRIBUTE_DIRECTORY = 0x10,
	/* directory tables are a few sectors; anything much larger is not one */
	MAXIMUM_DIRECTORY_SIZE = 4 << 20,
	/* an AVL tree of a full table is under 30 deep; deeper is a loop */
	MAXIMUM_TREE_DEPTH = 64,
	MAXIMUM_FOLDER_DEPTH = 16,
	MAXIMUM_FILES = 4096,
	MAXIMUM_PATH = 1024,
	COPY_BUFFER_SIZE = 1 << 20,
};

static const char volume_magic[] = "MICROSOFT*XBOX*MEDIA";

/* where the game partition starts: an xiso, an original Xbox disc (XGD1),
and the Xbox 360's XGD2 and XGD3 discs */
static const unsigned long long partition_offsets[] = { 0, 0x18300000ull, 0x0fd90000ull, 0x02080000ull };

struct xiso_entry
{
	/* the path below the directory listed, '/'-separated */
	char path[MAXIMUM_PATH];
	unsigned int sector;
	unsigned int size;
	int directory;
};

struct xiso_image
{
	int descriptor;
	unsigned long long partition;
	char *error;
	int error_size;
};

/* entries of one directory, or of a directory and everything below it */
struct xiso_list
{
	struct xiso_entry *entries;
	int count;
	int capacity;
	int damaged;
	/* the entries the walk of the table being listed may still visit: a
	sound tree visits each once, and a table holds at most one per 16 bytes
	(a 14-byte header and a name, 4-byte aligned); a damaged one whose
	subtrees point at the same entries would be walked without end */
	unsigned int visits;
};

/* sets the player's reason and returns 0. A file is named without its
folders: the log has the whole path */
static int fail(struct xiso_image *image, const char *format, const char *detail)
{
	const char *name = detail ? detail : "";
	const char *at;

	if (detail && detail[0])
		platform_log("the disc image: %s", detail);
	for (at = name; *at; at++)
	{
		if ((*at == '/' || *at == '\\') && at[1])
			name = at + 1;
	}
	snprintf(image->error, (size_t)image->error_size, format, name);
	return 0;
}

/* reads size bytes at offset in the game partition; 0 if they are not all
there */
static int image_read(struct xiso_image *image, unsigned long long offset, void *buffer, unsigned int size)
{
	unsigned long long position = image->partition + offset;
	posix_ulong low, high;
	unsigned char *at = buffer;

	if (posix_seek(image->descriptor, (posix_long)(position & 0xffffffffull), (posix_long)(position >> 32),
		SEEK_SET, &low, &high) != 0)
	{
		return 0;
	}
	while (size > 0)
	{
		ssize_t count = read(image->descriptor, at, size);

		if (count <= 0)
			return 0;
		at += count;
		size -= (unsigned int)count;
	}
	return 1;
}

/* finds the game partition and its root directory */
static int find_volume(struct xiso_image *image, unsigned int *root_sector, unsigned int *root_size)
{
	unsigned char descriptor[SECTOR_SIZE];
	size_t index;

	for (index = 0; index < sizeof(partition_offsets) / sizeof(partition_offsets[0]); index++)
	{
		image->partition = partition_offsets[index];
		if (image_read(image, (unsigned long long)VOLUME_SECTOR * SECTOR_SIZE, descriptor, sizeof(descriptor)) &&
			!memcmp(descriptor, volume_magic, sizeof(volume_magic) - 1))
		{
			*root_sector = content_u32le(descriptor + 20);
			*root_size = content_u32le(descriptor + 24);
			return 1;
		}
	}
	return fail(image, "This is not an Xbox disc image.%s", NULL);
}

/* a directory's table, or NULL if it cannot be read; an empty directory's
is an empty allocation */
static unsigned char *read_table(struct xiso_image *image, unsigned int sector, unsigned int size)
{
	unsigned char *table;

	if (size > MAXIMUM_DIRECTORY_SIZE)
		return NULL;
	table = malloc(size ? size : 1);
	if (table && size && !image_read(image, (unsigned long long)sector * SECTOR_SIZE, table, size))
	{
		free(table);
		return NULL;
	}
	return table;
}

/* whether a name, before its first '.', is one of Windows's device names
(CON, PRN, AUX, NUL, COM1 to COM9, LPT1 to LPT9), whatever the case: Windows
opens the device for it, with or without an extension */
static int name_is_device(const char *name)
{
	static const char *const devices[] = { "con", "prn", "aux", "nul" };
	char base[5];
	size_t length = strcspn(name, ".");
	size_t index;

	if (length < 3 || length > 4)
		return 0;
	for (index = 0; index < length; index++)
		base[index] = name[index] >= 'A' && name[index] <= 'Z' ? (char)(name[index] - 'A' + 'a') : name[index];
	base[length] = 0;
	if (length == 3)
	{
		for (index = 0; index < sizeof(devices) / sizeof(*devices); index++)
		{
			if (!strcmp(base, devices[index]))
				return 1;
		}
		return 0;
	}
	return (!strncmp(base, "com", 3) || !strncmp(base, "lpt", 3)) && base[3] >= '1' && base[3] <= '9';
}

/* whether a name is one to write as a file or folder name: no path, no "."
or "..", and only printable ASCII that every desktop file system takes as
a plain name (a disc's maps folder holds .map files and loading.tga): not
a Windows device name, nor one ending in a '.' or a space, which Windows
drops (on every build: no disc has one) */
static int name_is_plain(const char *name)
{
	const char *at;
	size_t length = strlen(name);

	if (!length || name[length - 1] == '.' || name[length - 1] == ' ' || name_is_device(name))
		return 0;
	for (at = name; *at; at++)
	{
		unsigned char c = (unsigned char)*at;

		if (c < 0x20 || c > 0x7e || strchr("/\\:*?\"<>|", c))
			return 0;
	}
	return 1;
}

static int same_name(const char *a, const char *b)
{
	for (;; a++, b++)
	{
		int x = *a >= 'A' && *a <= 'Z' ? *a - 'A' + 'a' : *a;
		int y = *b >= 'A' && *b <= 'Z' ? *b - 'A' + 'a' : *b;

		if (x != y)
			return 0;
		if (!x)
			return 1;
	}
}

static int list_add(struct xiso_list *list, const struct xiso_entry *entry)
{
	if (list->count == list->capacity)
	{
		int capacity = list->capacity ? list->capacity * 2 : 64;
		struct xiso_entry *entries;

		if (capacity > MAXIMUM_FILES)
			capacity = MAXIMUM_FILES;
		if (list->count == capacity)
			return 0;
		entries = realloc(list->entries, (size_t)capacity * sizeof(*entries));
		if (!entries)
			return 0;
		list->entries = entries;
		list->capacity = capacity;
	}
	list->entries[list->count++] = *entry;
	return 1;
}

/* adds the entries of the subtree at offset (in 4-byte units) to list, in
order, their paths after prefix; a damaged table (an entry past its end, a
tree that loops) sets list->damaged. Names that cannot be written as they
are (see name_is_plain) are left out */
static void walk_tree(const unsigned char *table, unsigned int size, unsigned int offset, int depth,
	const char *prefix, struct xiso_list *list)
{
	const unsigned char *entry;
	unsigned int position = offset * 4;
	unsigned int length;
	struct xiso_entry found;
	char name[256];

	if (list->damaged)
		return;
	if (!list->visits--)
	{
		list->damaged = 1;
		return;
	}
	if (depth > MAXIMUM_TREE_DEPTH || position + ENTRY_HEADER_SIZE > size)
	{
		list->damaged = 1;
		return;
	}
	entry = table + position;
	length = entry[13];
	if (!length || position + ENTRY_HEADER_SIZE + length > size)
	{
		list->damaged = 1;
		return;
	}

	if (content_u16le(entry))
		walk_tree(table, size, content_u16le(entry), depth + 1, prefix, list);

	memcpy(name, entry + ENTRY_HEADER_SIZE, length);
	name[length] = 0;
	if (!name_is_plain(name))
	{
		platform_log("the disc image has a file whose name cannot be written; leaving it out");
	}
	else if ((size_t)snprintf(found.path, sizeof(found.path), "%s%s%s", prefix, *prefix ? "/" : "", name) >=
		sizeof(found.path))
	{
		list->damaged = 1;
		return;
	}
	else
	{
		found.sector = content_u32le(entry + 4);
		found.size = content_u32le(entry + 8);
		found.directory = (entry[12] & ATTRIBUTE_DIRECTORY) != 0;
		if (!list_add(list, &found))
		{
			list->damaged = 1;
			return;
		}
	}

	if (content_u16le(entry + 2))
		walk_tree(table, size, content_u16le(entry + 2), depth + 1, prefix, list);
}

/* adds a directory's entries to list, and with recurse everything in the
folders in it, after its own entries (so a folder always comes before what
it holds); 0 if a table cannot be read or is damaged */
static int list_directory(struct xiso_image *image, unsigned int sector, unsigned int size, const char *prefix,
	int recurse, int depth, struct xiso_list *list)
{
	unsigned char *table;
	int first = list->count;
	int last;
	int index;

	if (depth > MAXIMUM_FOLDER_DEPTH)
		return 0;
	table = read_table(image, sector, size);
	if (!table)
		return 0;
	if (size)
	{
		list->visits = size / 4 + 1;
		walk_tree(table, size, 0, 0, prefix, list);
	}
	free(table);
	if (list->damaged)
		return 0;
	if (!recurse)
		return 1;

	/* (by index: the list moves as it grows) */
	last = list->count;
	for (index = first; index < last; index++)
	{
		char path[MAXIMUM_PATH];

		if (!list->entries[index].directory)
			continue;
		strcpy(path, list->entries[index].path);
		if (!list_directory(image, list->entries[index].sector, list->entries[index].size, path, 1, depth + 1,
			list))
		{
			return 0;
		}
	}
	return 1;
}

/* the maps folder among the root's entries: "maps", or on a multi-language
European disc (no "maps", a "maps_xx" per language instead) the one for the
language the system is set to, else English's, else the first */
static const struct xiso_entry *find_maps_folder(const struct xiso_list *root)
{
	static const char *const variables[] = { "LC_ALL", "LC_MESSAGES", "LANG" };
	char wanted[8] = "maps_en";
	const struct xiso_entry *english = NULL, *first = NULL;
	size_t variable;
	int index;

	for (variable = 0; variable < sizeof(variables) / sizeof(variables[0]); variable++)
	{
		const char *value = getenv(variables[variable]);

		if (value && value[0] >= 'a' && value[0] <= 'z' && value[1] >= 'a' && value[1] <= 'z')
		{
			wanted[5] = value[0];
			wanted[6] = value[1];
			break;
		}
	}
	for (index = 0; index < root->count; index++)
	{
		if (root->entries[index].directory && same_name(root->entries[index].path, "maps"))
			return &root->entries[index];
	}
	for (index = 0; index < root->count; index++)
	{
		const struct xiso_entry *entry = &root->entries[index];
		char prefix[6];

		if (!entry->directory || strlen(entry->path) != 7)
			continue;
		memcpy(prefix, entry->path, 5);
		prefix[5] = 0;
		if (!same_name(prefix, "maps_"))
			continue;
		if (same_name(entry->path, wanted))
			return entry;
		if (!english && same_name(entry->path, "maps_en"))
			english = entry;
		if (!first)
			first = entry;
	}
	return english ? english : first;
}

/* copies one file's sectors to path */
static int copy_file(struct xiso_image *image, const struct xiso_entry *file, const char *path,
	unsigned char *buffer, unsigned long long *done, unsigned long long total, xiso_progress_proc progress,
	void *context)
{
	int output = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644);
	unsigned long long offset = (unsigned long long)file->sector * SECTOR_SIZE;
	unsigned int remaining = file->size;

	if (output < 0)
		return fail(image, "Could not write %s.", path);
	while (remaining > 0)
	{
		unsigned int count = remaining < COPY_BUFFER_SIZE ? remaining : COPY_BUFFER_SIZE;
		unsigned int written = 0;

		if (!image_read(image, offset, buffer, count))
		{
			close(output);
			return fail(image, "Could not read %s from the disc image. Is it complete?", file->path);
		}
		while (written < count)
		{
			ssize_t result = write(output, buffer + written, count - written);

			if (result <= 0)
			{
				close(output);
				return fail(image, "Could not write %s. Is the disk full?", path);
			}
			written += (unsigned int)result;
		}
		offset += count;
		remaining -= count;
		*done += count;
		if (progress)
			progress(context, file->path, *done, total);
	}
	if (close(output) != 0)
		return fail(image, "Could not write %s. Is the disk full?", path);
	return 1;
}

static int name_has_ending(const char *name, const char *ending)
{
	size_t length = strlen(name), ending_length = strlen(ending);

	return length >= ending_length && same_name(name + length - ending_length, ending);
}

/* whether <directory>/<name> exists, whatever the case of its name */
static int file_exists(const char *directory, const char *name)
{
	char found[256];

	return posix_find_entry_case_insensitive(directory, name, found, sizeof(found)) != 0;
}

/* lists the .bik files of the disc's bink folder that the destination's
bink folder (assets_halo/bink, or bink as before 0.9.3: game_assets.h)
lacks, into movies */
static void list_missing_movies(struct xiso_image *image, const struct xiso_list *root, const char *destination,
	struct xiso_list *movies)
{
	struct xiso_list all = { NULL, 0, 0, 0, 0 };
	char folder[MAXIMUM_PATH];
	int index, movie;

	for (index = 0; index < root->count; index++)
	{
		const struct xiso_entry *entry = &root->entries[index];

		if (!entry->directory || !same_name(entry->path, "bink"))
			continue;
		if (list_directory(image, entry->sector, entry->size, "", 0, 0, &all))
		{
			platform_assets_folder(destination, "bink", folder, sizeof(folder));
			for (movie = 0; movie < all.count; movie++)
			{
				if (!all.entries[movie].directory && name_has_ending(all.entries[movie].path, ".bik") &&
					!file_exists(folder, all.entries[movie].path))
					list_add(movies, &all.entries[movie]);
			}
		}
		break;
	}
	free(all.entries);
}

int xiso_is_image(const char *image_path)
{
	struct xiso_image image;
	unsigned int root_sector, root_size;
	char error[64];
	int result;

	image.error = error;
	image.error_size = sizeof(error);
	image.descriptor = open(image_path, O_RDONLY | O_LARGEFILE | O_CLOEXEC);
	if (image.descriptor < 0)
		return 0;
	result = find_volume(&image, &root_sector, &root_size);
	close(image.descriptor);
	return result;
}

/* removes path, and for a folder everything in it: a link (or on Windows a
junction) is taken away, never followed, so what it reaches is left as it
is. Folders deeper than a disc's are left, and their folder's rmdir fails */
static void remove_tree(const char *path, int depth)
{
	struct posix_file_information information;
	char name[256];
	char child[MAXIMUM_PATH * 2];
	void *folder;

	if (posix_is_link(path))
	{
		posix_remove_link(path);
		return;
	}
	if (posix_stat(path, &information) != 0)
		return;
	if (!(information.flags & _posix_file_is_directory))
	{
		unlink(path);
		return;
	}
	if (depth <= MAXIMUM_FOLDER_DEPTH && (folder = posix_directory_open(path)) != NULL)
	{
		while (posix_directory_next(folder, name, sizeof(name)))
		{
			if (snprintf(child, sizeof(child), "%s/%s", path, name) < (int)sizeof(child))
				remove_tree(child, depth + 1);
		}
		posix_directory_close(folder);
	}
	rmdir(path);
}

/* makes the copy's <folder>.partial new and empty. One left by an earlier
copy that stopped is removed first, so its files never end up in the
folder; one that is a link is taken away, not followed. 0, with the
player's reason, if it cannot be made */
static int partial_begin(struct xiso_image *image, const char *partial)
{
	struct posix_file_information information;

	if (posix_is_link(partial) || posix_stat(partial, &information) == 0)
	{
		platform_log("the disc image: removing %s, left by an earlier copy", partial);
		remove_tree(partial, 0);
	}
	if (posix_make_directory(partial) != 0)
	{
		platform_log("the disc image: could not make %s", partial);
		return fail(image, "Could not make %s. Move it aside, then try again.", partial);
	}
	return 1;
}

/* a copy that failed after partial_begin: its files taken away, so they
neither fill the disk nor count against the next try's free space */
static void partial_abandon(const char *partial)
{
	platform_log("the disc image: the copy stopped; removing %s", partial);
	remove_tree(partial, 0);
}

int xiso_extract_maps(const char *image_path, const char *destination, xiso_progress_proc progress, void *context,
	char *error, int error_size)
{
	struct xiso_image image;
	struct xiso_list root = { NULL, 0, 0, 0, 0 };
	struct xiso_list files = { NULL, 0, 0, 0, 0 };
	struct xiso_list movies = { NULL, 0, 0, 0, 0 };
	const struct xiso_entry *maps;
	unsigned char *buffer = NULL;
	unsigned int root_sector, root_size;
	unsigned long long total = 0, done = 0;
	char partial[MAXIMUM_PATH], final[MAXIMUM_PATH], path[MAXIMUM_PATH * 2];
	int has_ui = 0;
	int made_partial = 0;
	int result = 0;
	int index;

	image.error = error;
	image.error_size = error_size;
	image.descriptor = open(image_path, O_RDONLY | O_LARGEFILE | O_CLOEXEC);
	if (image.descriptor < 0)
		return fail(&image, "Could not open %s.", image_path);
	buffer = malloc(COPY_BUFFER_SIZE);
	if (!buffer)
	{
		fail(&image, "Out of memory.%s", NULL);
		goto done;
	}
	if (!find_volume(&image, &root_sector, &root_size))
		goto done;

	/* the root's maps folder */
	if (!list_directory(&image, root_sector, root_size, "", 0, 0, &root))
	{
		fail(&image, "The disc image's file system is damaged.%s", NULL);
		goto done;
	}
	maps = find_maps_folder(&root);
	if (!maps)
	{
		fail(&image, "The disc image has no maps folder. It isn't a Halo disc.%s", NULL);
		goto done;
	}
	if (!same_name(maps->path, "maps"))
		platform_log("the disc image has no maps folder but one per language; extracting %s", maps->path);

	/* everything in it */
	if (!list_directory(&image, maps->sector, maps->size, "", 1, 0, &files))
	{
		fail(&image, "The disc image's maps folder is damaged.%s", NULL);
		goto done;
	}
	for (index = 0; index < files.count; index++)
	{
		if (files.entries[index].directory)
			continue;
		total += files.entries[index].size;
		has_ui |= same_name(files.entries[index].path, "ui.map");
		/* (the disc's loading picture is kept as xbox_loading.tga: the game
		shows Chupathingy's own unless display.xbox_loading_picture is on,
		port/common/content/game/loading_picture.c) */
		if (same_name(files.entries[index].path, "loading.tga"))
			strcpy(files.entries[index].path, "xbox_loading.tga");
	}
	if (!has_ui)
	{
		fail(&image, "The disc image's maps folder has no ui.map. It isn't a Halo disc.%s", NULL);
		goto done;
	}

	list_missing_movies(&image, &root, destination, &movies);
	for (index = 0; index < movies.count; index++)
		total += movies.entries[index].size;

	/* (the Xbox maps' folder: assets_halo/maps, game_assets.h; made empty
	first, with assets_halo, and the copy put in its place) */
	platform_assets_folder_make(destination, "maps", final, sizeof(final));
	if (snprintf(partial, sizeof(partial), "%s.partial", final) >= (int)sizeof(partial))
	{
		fail(&image, "Could not make the maps folder.%s", NULL);
		goto done;
	}
	if (!partial_begin(&image, partial))
		goto done;
	made_partial = 1;
	for (index = 0; index < files.count; index++)
	{
		const struct xiso_entry *entry = &files.entries[index];

		snprintf(path, sizeof(path), "%s/%s", partial, entry->path);
		if (entry->directory)
		{
			posix_make_directory(path);
			continue;
		}
		platform_log("extracting maps/%s (%u bytes)", entry->path, entry->size);
		if (!copy_file(&image, entry, path, buffer, &done, total, progress, context))
			goto done;
	}
	/* (over an empty maps folder, as the first start's "make the folders"
	leaves: sdl_platform.c) */
	if (rename(partial, final) != 0 && (rmdir(final) != 0 || rename(partial, final) != 0))
	{
		platform_log("the disc image: could not make %s", final);
		fail(&image, "Could not make the maps folder. Move the old one aside.%s", NULL);
		goto done;
	}
	result = 1;

	/* the movies, each as <name>.partial first, so a copy that stops never
	leaves a short file the next start would take for the movie */
	if (movies.count)
		platform_assets_folder_make(destination, "bink", final, sizeof(final));
	for (index = 0; index < movies.count; index++)
	{
		const struct xiso_entry *entry = &movies.entries[index];
		char movie[MAXIMUM_PATH * 2];

		snprintf(path, sizeof(path), "%s/%s.partial", final, entry->path);
		snprintf(movie, sizeof(movie), "%s/%s", final, entry->path);
		platform_log("extracting bink/%s (%u bytes)", entry->path, entry->size);
		if (!copy_file(&image, entry, path, buffer, &done, total, progress, context) || rename(path, movie) != 0)
		{
			/* (the maps are all there: the game plays without movies) */
			platform_log("could not copy bink/%s; the game skips it", entry->path);
			unlink(path);
			break;
		}
	}

done:
	if (made_partial && !result)
		partial_abandon(partial);
	close(image.descriptor);
	free(movies.entries);
	free(root.entries);
	free(files.entries);
	free(buffer);
	return result;
}

/* ---------- Halo 2's and Halo 3's discs

Halo 2's Xbox disc and Halo 3's Xbox 360 disc are told apart by their maps
folder: Halo's has ui.map; Halo 2's and Halo 3's have shared.map and
mainmenu.map, shared.map's header being that game's (content_map_kind_of),
and Halo 3's one of its own levels too (halo2_files.h's
HALO3_FILES_LEVELS). Their maps folder, and all the folders in it (Halo 3's
info, images and fonts), is copied whole into the folder its set of files
is read from (halo2_files.c), never over files there. */

static const char *const halo3_levels[] = { HALO3_FILES_LEVELS };

/* the root's folder of that name */
static const struct xiso_entry *find_folder(const struct xiso_list *root, const char *name)
{
	int index;

	for (index = 0; index < root->count; index++)
	{
		if (root->entries[index].directory && same_name(root->entries[index].path, name))
			return &root->entries[index];
	}
	return NULL;
}

static const struct xiso_entry *find_file(const struct xiso_list *list, const char *name)
{
	int index;

	for (index = 0; index < list->count; index++)
	{
		if (!list->entries[index].directory && same_name(list->entries[index].path, name))
			return &list->entries[index];
	}
	return NULL;
}

/* a cache file's kind (content_map_kind_of) by its header in the image */
static int map_kind(struct xiso_image *image, const struct xiso_entry *map)
{
	unsigned char *header;
	unsigned int size = map->size < CONTENT_MAP_KIND_HEADER_SIZE ? map->size : CONTENT_MAP_KIND_HEADER_SIZE;
	int kind = CONTENT_MAP_KIND_UNKNOWN;

	header = malloc(CONTENT_MAP_KIND_HEADER_SIZE);
	if (header && image_read(image, (unsigned long long)map->sector * SECTOR_SIZE, header, size))
		kind = content_map_kind_of(header, size, NULL);
	free(header);
	return kind;
}

/* the game of an image's maps folder (its entries, not those below it) */
static int game_of_maps(struct xiso_image *image, const struct xiso_list *maps)
{
	const struct xiso_entry *shared = find_file(maps, "shared.map");
	int kind;
	size_t index;

	if (find_file(maps, "ui.map"))
		return XISO_GAME_HALO;
	if (!shared || !find_file(maps, "mainmenu.map"))
		return XISO_GAME_NONE;
	kind = map_kind(image, shared);
	if (kind == CONTENT_MAP_KIND_HALO2_XBOX)
		return XISO_GAME_HALO2;
	if (kind != CONTENT_MAP_KIND_HALO3_X360)
		return XISO_GAME_NONE;
	for (index = 0; index < sizeof(halo3_levels) / sizeof(*halo3_levels); index++)
	{
		if (find_file(maps, halo3_levels[index]))
			return XISO_GAME_HALO3;
	}
	return XISO_GAME_NONE;
}

static int open_image(struct xiso_image *image, const char *image_path, char *error, int error_size)
{
	image->error = error;
	image->error_size = error_size;
	image->descriptor = open(image_path, O_RDONLY | O_LARGEFILE | O_CLOEXEC);
	if (image->descriptor < 0)
		return fail(image, "Could not open %s.", image_path);
	return 1;
}

int xiso_game(const char *image_path)
{
	struct xiso_image image;
	struct xiso_list root = { NULL, 0, 0, 0, 0 };
	struct xiso_list maps = { NULL, 0, 0, 0, 0 };
	const struct xiso_entry *folder;
	unsigned int root_sector, root_size;
	char error[128];
	int game = XISO_GAME_NONE;

	if (!open_image(&image, image_path, error, sizeof(error)))
		return XISO_GAME_NONE;
	if (find_volume(&image, &root_sector, &root_size) &&
		list_directory(&image, root_sector, root_size, "", 0, 0, &root) &&
		(folder = find_folder(&root, "maps")) != NULL &&
		list_directory(&image, folder->sector, folder->size, "", 0, 0, &maps))
	{
		game = game_of_maps(&image, &maps);
	}
	close(image.descriptor);
	free(root.entries);
	free(maps.entries);
	return game;
}

/* whether a folder has anything in it (0 when it is not there) */
static int folder_has_files(const char *path)
{
	void *folder = posix_directory_open(path);
	char name[256];
	int found;

	if (!folder)
		return 0;
	found = posix_directory_next(folder, name, sizeof(name));
	posix_directory_close(folder);
	return found;
}

/* the folder a path is in, for its drive's free space: split at its last
'/' or '\', keeping a root ("/", or "C:\" of "C:\x"); "." for a bare name */
static void parent_folder(const char *path, char *parent, size_t size)
{
	char *at, *slash = NULL;

	snprintf(parent, size, "%s", path);
	for (at = parent; *at; at++)
	{
		if (*at == '/' || *at == '\\')
			slash = at;
	}
	if (!slash)
		snprintf(parent, size, ".");
	else if (slash == parent || (slash == parent + 2 && parent[1] == ':'))
		slash[1] = 0;
	else
		*slash = 0;
}

int xiso_copy_folder(const char *image_path, const char *folder, const char *destination,
	xiso_progress_proc progress, void *context, char *error, int error_size)
{
	struct xiso_image image;
	struct xiso_list root = { NULL, 0, 0, 0, 0 };
	struct xiso_list files = { NULL, 0, 0, 0, 0 };
	const struct xiso_entry *source;
	unsigned char *buffer = NULL;
	unsigned int root_sector, root_size;
	unsigned long long total = 0, done = 0, image_size, end;
	char partial[MAXIMUM_PATH], parent[MAXIMUM_PATH], path[MAXIMUM_PATH * 2];
	posix_ulong free_low, free_high, total_low, total_high, low, high;
	int made_partial = 0;
	int result = 0;
	int index;

	image.error = error;
	image.error_size = error_size;
	if (folder_has_files(destination))
		return fail(&image, "%s already has files. Move them aside, then try again.", destination);
	if (!open_image(&image, image_path, error, error_size))
		return 0;
	if (posix_seek(image.descriptor, 0, 0, SEEK_END, &low, &high) != 0)
	{
		fail(&image, "Could not read the disc image.%s", NULL);
		goto done;
	}
	image_size = ((unsigned long long)high << 32) | low;
	buffer = malloc(COPY_BUFFER_SIZE);
	if (!buffer)
	{
		fail(&image, "Out of memory.%s", NULL);
		goto done;
	}
	if (!find_volume(&image, &root_sector, &root_size))
		goto done;
	if (!list_directory(&image, root_sector, root_size, "", 0, 0, &root))
	{
		fail(&image, "The disc image's file system is damaged.%s", NULL);
		goto done;
	}
	source = find_folder(&root, folder);
	if (!source)
	{
		fail(&image, "The disc image has no %s folder.", folder);
		goto done;
	}
	if (!list_directory(&image, source->sector, source->size, "", 1, 0, &files))
	{
		fail(&image, "The disc image's %s folder is damaged.", folder);
		goto done;
	}
	/* (every file inside the image before anything is written: a cut-short
	image fails now, not part way through) */
	for (index = 0; index < files.count; index++)
	{
		const struct xiso_entry *entry = &files.entries[index];

		if (entry->directory)
			continue;
		end = image.partition + (unsigned long long)entry->sector * SECTOR_SIZE + entry->size;
		if (end > image_size)
		{
			fail(&image, "The disc image stops short of %s. Is it complete?", entry->path);
			goto done;
		}
		total += entry->size;
	}

	/* (room for it all, on the drive the folder goes on) */
	parent_folder(destination, parent, sizeof(parent));
	if (posix_disk_space(parent, &free_low, &free_high, &total_low, &total_high) == 0)
	{
		if ((((unsigned long long)free_high << 32) | free_low) < total + (64ull << 20))
		{
			platform_log("the disc image: %llu MB to copy, %llu MB free", total >> 20,
				(((unsigned long long)free_high << 32) | free_low) >> 20);
			snprintf(error, (size_t)error_size, "There isn't room: this needs %llu MB free.",
				(total >> 20) + 64);
			goto done;
		}
	}
	else if (total > image_size)
	{
		/* (no free space to go by: files more than the image holds are
		entries over one another, which would fill the disk) */
		platform_log("the disc image: %llu MB to copy from a %llu MB image", total >> 20, image_size >> 20);
		fail(&image, "The disc image's %s folder is damaged.", folder);
		goto done;
	}

	if (snprintf(partial, sizeof(partial), "%s.partial", destination) >= (int)sizeof(partial))
	{
		fail(&image, "Could not make %s.", destination);
		goto done;
	}
	if (!partial_begin(&image, partial))
		goto done;
	made_partial = 1;
	for (index = 0; index < files.count; index++)
	{
		const struct xiso_entry *entry = &files.entries[index];

		snprintf(path, sizeof(path), "%s/%s", partial, entry->path);
		if (entry->directory)
		{
			posix_make_directory(path);
			continue;
		}
		platform_log("extracting %s/%s (%u bytes)", folder, entry->path, entry->size);
		if (!copy_file(&image, entry, path, buffer, &done, total, progress, context))
			goto done;
	}
	/* (over an empty folder, or none) */
	if (rename(partial, destination) != 0 && (rmdir(destination) != 0 || rename(partial, destination) != 0))
	{
		platform_log("the disc image: could not make %s", destination);
		fail(&image, "Could not make %s. Move the old one aside.", destination);
		goto done;
	}
	result = 1;

done:
	if (made_partial && !result)
		partial_abandon(partial);
	close(image.descriptor);
	free(root.entries);
	free(files.entries);
	free(buffer);
	return result;
}

#endif
