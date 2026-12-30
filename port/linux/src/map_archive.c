/*
MAP_ARCHIVE.C

A Custom Edition map from the community map repositories (map_archive.h,
map_download.c): its name checked before it is asked for, the zip archive
the repositories send it in unpacked, and its cache file's header checked.

Nothing in a download is trusted. The archive is read by its central
directory, every offset and size checked against the archive before it is
read; one entry alone is unpacked, the map's own (<name>.map, at the
archive's top), and its bytes go only where the caller writes them: no
name from the archive is ever a path. An archive naming any entry with a
path that leaves its folder is refused whole (no honest repository sends
one). The entry unpacks to no more than its stated size and
MAP_ARCHIVE_MAXIMUM_SIZE, and to exactly its stated size and CRC-32.

The header is then checked as the game's loader reads it (cache_files.c,
map_families.c): a Custom Edition multiplayer map, its ranges within the
file, named for the map asked for, and the host's version of it. The game's
own checks (port/common/content/game/ce_map_checks.c) still read the whole map
before it is played.
*/

#include "map_archive.h"
#include "../game/game_assets.h"

#include "monocypher.h"
#include "zlib_prefixed.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../game/content_bytes.h"
#include "../game/content_map_header.h"

/* ---------- constants */

enum
{
	ZIP_LOCAL_SIGNATURE = 0x04034b50,
	ZIP_CENTRAL_SIGNATURE = 0x02014b50,
	ZIP_END_SIGNATURE = 0x06054b50,
	ZIP_LOCAL_SIZE = 30,
	ZIP_CENTRAL_SIZE = 46,
	ZIP_END_SIZE = 22,
	/* (the end record's comment, at most) */
	ZIP_MAXIMUM_COMMENT = 0xffff,
	/* entries read, at most (a map's archive holds one, or a few beside it) */
	ZIP_MAXIMUM_ENTRIES = 256,
	/* ... and a tag archive's (a mod's folder of tags: loose_tags.c) */
	ZIP_TAGS_MAXIMUM_ENTRIES = 8192,
	ZIP_MAXIMUM_NAME = 512,
	ZIP_FLAG_ENCRYPTED = 0x0001,
	ZIP_METHOD_STORED = 0,
	ZIP_METHOD_DEFLATED = 8,

	/* what is read and written at a time */
	CHUNK_SIZE = 64 * 1024,

	/* the cache file header's checksum (cache_files.c's struct
	cache_file_header; the rest, content_map_header.h) */
	HEADER_CHECKSUM_OFFSET = 0x64,
};

/* ---------- private code */

static int refuse(char *error, int error_size, const char *format, ...)
{
	va_list arguments;

	if (error && error_size > 0)
	{
		va_start(arguments, format);
		vsnprintf(error, (size_t)error_size, format, arguments);
		va_end(arguments);
	}
	return 0;
}

static int lower(int character)
{
	return character >= 'A' && character <= 'Z' ? character + ('a' - 'A') : character;
}

/* two names the same in any case: length bytes of a against all of b */
static int same_name(const char *a, size_t length, const char *b)
{
	size_t index;

	if (strlen(b) != length)
		return 0;
	for (index = 0; index < length; index++)
	{
		if (lower((unsigned char)a[index]) != lower((unsigned char)b[index]))
			return 0;
	}
	return 1;
}

/* whether [offset, offset + size) lies within [0, limit), without overflow */
static int within(unsigned int offset, unsigned int size, unsigned int limit)
{
	return offset <= limit && size <= limit - offset;
}

/* whether an entry's name (length bytes, not terminated) leaves its folder:
"..", an absolute path, a drive, or a NUL in it */
static int name_escapes(const char *name, unsigned int length)
{
	unsigned int index, start = 0;

	if (!length || name[0] == '/' || name[0] == '\\')
		return 1;
	for (index = 0; index <= length; index++)
	{
		if (index < length && !name[index])
			return 1;
		if (index < length && name[index] == ':')
			return 1;
		if (index == length || name[index] == '/' || name[index] == '\\')
		{
			if (index - start == 2 && name[start] == '.' && name[start + 1] == '.')
				return 1;
			start = index + 1;
		}
	}
	return 0;
}

/* the end of central directory record: the central directory's offset,
size and entry count; 0 if it is not a zip this reads */
static int find_end(const struct map_archive_io *io, unsigned int *directory_offset, unsigned int *directory_size,
	unsigned int *entries, unsigned int maximum_entries, char *error, int error_size)
{
	unsigned int tail_size = io->archive_size < ZIP_END_SIZE + ZIP_MAXIMUM_COMMENT ? io->archive_size :
		ZIP_END_SIZE + ZIP_MAXIMUM_COMMENT;
	unsigned char *tail;
	unsigned int index;
	int found = 0;

	if (io->archive_size < ZIP_END_SIZE)
		return refuse(error, error_size, "the download is not a zip archive");
	tail = (unsigned char *)malloc(tail_size);
	if (!tail)
		return refuse(error, error_size, "out of memory");
	if (!io->read(io->context, io->archive_size - tail_size, tail, tail_size))
	{
		free(tail);
		return refuse(error, error_size, "the download could not be read");
	}
	/* (the last record whose comment ends the archive) */
	for (index = tail_size - ZIP_END_SIZE + 1; index-- > 0 && !found;)
	{
		if (content_u32le(tail + index) == ZIP_END_SIGNATURE &&
			index + ZIP_END_SIZE + content_u16le(tail + index + 20) == tail_size)
		{
			const unsigned char *end = tail + index;

			if (content_u16le(end + 4) || content_u16le(end + 6) || content_u16le(end + 8) != content_u16le(end + 10))
			{
				free(tail);
				return refuse(error, error_size, "the archive is split, which this does not read");
			}
			*entries = content_u16le(end + 10);
			*directory_size = content_u32le(end + 12);
			*directory_offset = content_u32le(end + 16);
			/* (ZIP64's markers: this reads none, and no map needs it) */
			if (*entries == 0xffff || *directory_size == 0xffffffffu || *directory_offset == 0xffffffffu)
			{
				free(tail);
				return refuse(error, error_size, "the archive is ZIP64, which this does not read");
			}
			if (!within(*directory_offset, *directory_size, io->archive_size - tail_size + index))
			{
				free(tail);
				return refuse(error, error_size, "the archive's directory lies outside it");
			}
			found = 1;
		}
	}
	free(tail);
	if (!found)
		return refuse(error, error_size, "the download is not a zip archive");
	if (*entries > maximum_entries)
		return refuse(error, error_size, "the archive has %u entries (at most %u)", *entries, maximum_entries);
	return 1;
}

static int unpack_entry(const struct map_archive_io *io, int method, unsigned int data_offset,
	unsigned int compressed_size, unsigned int size, unsigned int crc, char *error, int error_size);

/* an entry of the central directory, as the walk below gives it */
struct directory_entry
{
	char name[ZIP_MAXIMUM_NAME];
	unsigned int name_length;
	int method;
	unsigned int crc;
	unsigned int compressed_size;
	unsigned int size;
	unsigned int local_offset;
	int encrypted;
};

/* the central directory's entries in turn to proc, which returns 0 to
stop the walk (1 then, the walk ended by it: *stopped says so); 0 with
error when the directory is damaged or any entry names a path outside
its folder */
static int directory_each(const struct map_archive_io *io, unsigned int maximum_entries,
	int (*proc)(void *context, const struct directory_entry *entry), void *context, int *stopped,
	unsigned int *directory_offset_out, char *error, int error_size)
{
	unsigned int directory_offset, directory_size, entries, entry, offset;

	*stopped = 0;
	if (!find_end(io, &directory_offset, &directory_size, &entries, maximum_entries, error, error_size))
		return 0;
	if (directory_offset_out)
		*directory_offset_out = directory_offset;
	offset = directory_offset;
	for (entry = 0; entry < entries; entry++)
	{
		unsigned char header[ZIP_CENTRAL_SIZE];
		struct directory_entry found;
		unsigned int extra_length, comment_length;

		if (!within(offset, ZIP_CENTRAL_SIZE, directory_offset + directory_size) ||
			!io->read(io->context, offset, header, ZIP_CENTRAL_SIZE) || content_u32le(header) != ZIP_CENTRAL_SIGNATURE)
		{
			return refuse(error, error_size, "the archive's directory is damaged");
		}
		memset(&found, 0, sizeof(found));
		found.name_length = content_u16le(header + 28);
		extra_length = content_u16le(header + 30);
		comment_length = content_u16le(header + 32);
		if (found.name_length >= sizeof(found.name) ||
			!within(offset + ZIP_CENTRAL_SIZE, found.name_length + extra_length + comment_length,
				directory_offset + directory_size) ||
			!io->read(io->context, offset + ZIP_CENTRAL_SIZE, found.name, found.name_length))
		{
			return refuse(error, error_size, "the archive's directory is damaged");
		}
		if (name_escapes(found.name, found.name_length))
			return refuse(error, error_size, "the archive names a path outside its folder");
		found.name[found.name_length] = 0;
		found.encrypted = (content_u16le(header + 8) & ZIP_FLAG_ENCRYPTED) != 0;
		found.method = (int)content_u16le(header + 10);
		found.crc = content_u32le(header + 16);
		found.compressed_size = content_u32le(header + 20);
		found.size = content_u32le(header + 24);
		found.local_offset = content_u32le(header + 42);
		if (!proc(context, &found))
		{
			*stopped = 1;
			return 1;
		}
		offset += ZIP_CENTRAL_SIZE + found.name_length + extra_length + comment_length;
	}
	return 1;
}

/* the entry's data unpacked through io's write: its local header checked,
its data within the archive before the directory */
static int unpack_directory_entry(const struct map_archive_io *io, const struct directory_entry *entry,
	unsigned int directory_offset, const char *what, char *error, int error_size)
{
	unsigned char local[ZIP_LOCAL_SIZE];
	unsigned int data_offset;

	if (entry->encrypted)
		return refuse(error, error_size, "the archive's %s is encrypted", what);
	if (entry->method != ZIP_METHOD_STORED && entry->method != ZIP_METHOD_DEFLATED)
	{
		return refuse(error, error_size, "the archive's %s is compressed by method %d, which this does not read",
			what, entry->method);
	}
	if (entry->method == ZIP_METHOD_STORED && entry->compressed_size != entry->size)
		return refuse(error, error_size, "the archive's %s has two sizes", what);
	if (!within(entry->local_offset, ZIP_LOCAL_SIZE, directory_offset) ||
		!io->read(io->context, entry->local_offset, local, ZIP_LOCAL_SIZE) || content_u32le(local) != ZIP_LOCAL_SIGNATURE)
	{
		return refuse(error, error_size, "the archive's %s entry is damaged", what);
	}
	if (!within(entry->local_offset + ZIP_LOCAL_SIZE, content_u16le(local + 26) + content_u16le(local + 28), directory_offset))
		return refuse(error, error_size, "the archive's %s entry is damaged", what);
	data_offset = entry->local_offset + ZIP_LOCAL_SIZE + content_u16le(local + 26) + content_u16le(local + 28);
	if (!within(data_offset, entry->compressed_size, directory_offset))
		return refuse(error, error_size, "the archive's %s lies outside it", what);
	return unpack_entry(io, entry->method, data_offset, entry->compressed_size, entry->size, entry->crc, error,
		error_size);
}

struct entry_walk
{
	map_archive_entry_proc proc;
	void *context;
};

static int entry_walk_proc(void *context, const struct directory_entry *entry)
{
	struct entry_walk *walk = (struct entry_walk *)context;

	return walk->proc(walk->context, entry->name, entry->size);
}

struct entry_search
{
	const char *wanted;
	struct directory_entry found;
	int count;
};

static int entry_search_proc(void *context, const struct directory_entry *entry)
{
	struct entry_search *search = (struct entry_search *)context;

	if (same_name(entry->name, entry->name_length, search->wanted))
	{
		search->found = *entry;
		search->count++;
	}
	return 1;
}

/* the entry (stored or deflated) at data_offset, compressed_size bytes,
unpacked through io's write: exactly size bytes whose CRC-32 is crc */
static int unpack_entry(const struct map_archive_io *io, int method, unsigned int data_offset,
	unsigned int compressed_size, unsigned int size, unsigned int crc, char *error, int error_size)
{
	unsigned char *input = (unsigned char *)malloc(CHUNK_SIZE);
	unsigned char *output = (unsigned char *)malloc(CHUNK_SIZE);
	unsigned int read_offset = 0, written = 0;
	uLong check = z_crc32(0L, Z_NULL, 0);
	z_stream stream;
	int ended = 0;
	int ok = 1;

	if (!input || !output)
	{
		free(input);
		free(output);
		return refuse(error, error_size, "out of memory");
	}
	memset(&stream, 0, sizeof(stream));
	if (method == ZIP_METHOD_DEFLATED && inflateInit2(&stream, -MAX_WBITS) != Z_OK)
	{
		free(input);
		free(output);
		return refuse(error, error_size, "could not start inflating");
	}
	while (ok && !ended)
	{
		unsigned int count = compressed_size - read_offset < CHUNK_SIZE ? compressed_size - read_offset : CHUNK_SIZE;

		if (io->stop && io->stop(io->context))
		{
			ok = refuse(error, error_size, "cancelled");
			break;
		}
		if (count && !io->read(io->context, data_offset + read_offset, input, count))
		{
			ok = refuse(error, error_size, "the download could not be read");
			break;
		}
		read_offset += count;
		if (method == ZIP_METHOD_STORED)
		{
			if (count && !io->write(io->context, input, count))
				ok = refuse(error, error_size, "the map could not be written");
			check = z_crc32(check, input, count);
			written += count;
			ended = read_offset == compressed_size;
			continue;
		}
		/* (all of it read, and the stream not ended: it is cut short) */
		if (!count)
		{
			ok = refuse(error, error_size, "the map's data ends early");
			break;
		}
		stream.next_in = input;
		stream.avail_in = count;
		do
		{
			unsigned int produced;
			int result;

			if (io->stop && io->stop(io->context))
			{
				ok = refuse(error, error_size, "cancelled");
				break;
			}
			stream.next_out = output;
			stream.avail_out = CHUNK_SIZE;
			result = inflate(&stream, Z_NO_FLUSH);
			if (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR)
			{
				ok = refuse(error, error_size, "the map's data is damaged (inflate: %d)", result);
				break;
			}
			produced = CHUNK_SIZE - stream.avail_out;
			/* (never past its stated size: an archive that would unpack to
			more stops here) */
			if (produced > size - written)
			{
				ok = refuse(error, error_size, "the map unpacks to more than its stated %u bytes", size);
				break;
			}
			if (produced && !io->write(io->context, output, produced))
			{
				ok = refuse(error, error_size, "the map could not be written");
				break;
			}
			check = z_crc32(check, output, produced);
			written += produced;
			if (result == Z_STREAM_END)
				ended = 1;
		}
		while (ok && !ended && stream.avail_out == 0);
	}
	if (method == ZIP_METHOD_DEFLATED)
		inflateEnd(&stream);
	free(input);
	free(output);
	if (!ok)
		return 0;
	if (written != size)
		return refuse(error, error_size, "the map unpacked to %u bytes, not its stated %u", written, size);
	if ((unsigned int)check != crc)
		return refuse(error, error_size, "the map's CRC-32 is %08x, not its stated %08x", (unsigned int)check, crc);
	return 1;
}

/* (a Windows device name, in any case, before the first '.': CON, PRN, AUX,
NUL, COM0-COM9, LPT0-LPT9. Refused on every platform, since a map named so
here travels to players on Windows) */
static int device_name(const char *name)
{
	static const char *const devices[] = { "CON", "PRN", "AUX", "NUL" };
	char base[8];
	size_t length = strcspn(name, "."), index;

	if (length < 3 || length > 4)
		return 0;
	for (index = 0; index < length; index++)
	{
		char character = name[index];

		base[index] = (character >= 'a' && character <= 'z') ? (char)(character - 'a' + 'A') : character;
	}
	base[length] = 0;
	if (length == 3)
	{
		for (index = 0; index < sizeof(devices) / sizeof(devices[0]); index++)
		{
			if (!strcmp(base, devices[index]))
				return 1;
		}
		return 0;
	}
	return (!strncmp(base, "COM", 3) || !strncmp(base, "LPT", 3)) && base[3] >= '0' && base[3] <= '9';
}

/* ---------- public code */

int map_archive_name_valid(const char *name)
{
	size_t length, index;

	if (!name)
		return 0;
	length = strlen(name);
	if (!length || length > MAP_ARCHIVE_MAXIMUM_NAME_LENGTH || name[0] == '.' || strstr(name, ".."))
		return 0;
	for (index = 0; index < length; index++)
	{
		char character = name[index];

		if (!((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
			(character >= '0' && character <= '9') || character == '_' || character == '-' || character == '.'))
		{
			return 0;
		}
	}
	return !device_name(name);
}

int map_archive_listing_files(const char *listing, unsigned int size, const char *name,
	char files[][MAP_ARCHIVE_LISTING_NAME_SIZE], int count)
{
	static const char link[] = "href=\"/maps/";
	const unsigned int link_length = (unsigned int)sizeof(link) - 1;
	unsigned int offset = 0;
	int found = 0;

	if (!listing || !name || !files || count <= 0 || !map_archive_name_valid(name))
		return 0;
	while (found < count && offset < size && size - offset > link_length)
	{
		unsigned int start, end, length;
		char file[MAP_ARCHIVE_LISTING_NAME_SIZE];
		int index, again = 0;

		if (memcmp(listing + offset, link, link_length))
		{
			offset++;
			continue;
		}
		start = offset + link_length;
		for (end = start; end < size && end - start <= MAP_ARCHIVE_MAXIMUM_NAME_LENGTH + 4 && listing[end] != '"'; end++)
			;
		offset = end;
		/* (<file>.zip" whole, its name one map_archive_name_valid takes) */
		if (end >= size || listing[end] != '"' || end - start < 5 || memcmp(listing + end - 4, ".zip", 4))
			continue;
		length = end - 4 - start;
		if (length > MAP_ARCHIVE_MAXIMUM_NAME_LENGTH)
			continue;
		memcpy(file, listing + start, length);
		file[length] = 0;
		if (!map_archive_name_valid(file) || !same_name(file, length, name))
			continue;
		for (index = 0; index < found; index++)
			again = again || !strcmp(files[index], file);
		if (!again)
			memcpy(files[found++], file, sizeof(file));
	}
	return found;
}

int map_archive_extract(const struct map_archive_io *io, const char *name, unsigned int *map_size, char *error,
	int error_size)
{
	char wanted[MAP_ARCHIVE_MAXIMUM_NAME_LENGTH + 5];
	unsigned int directory_offset, directory_size, entries, entry, offset;
	unsigned int found_local = 0, found_compressed = 0, found_size = 0, found_crc = 0;
	int found_method = 0, found = 0;

	if (error && error_size > 0)
		error[0] = 0;
	*map_size = 0;
	if (!map_archive_name_valid(name))
		return refuse(error, error_size, "not a map name this asks for");
	if (io->archive_size > MAP_ARCHIVE_MAXIMUM_SIZE)
		return refuse(error, error_size, "the download is over %d MB", MAP_ARCHIVE_MAXIMUM_SIZE >> 20);
	snprintf(wanted, sizeof(wanted), "%s.map", name);
	if (!find_end(io, &directory_offset, &directory_size, &entries, ZIP_MAXIMUM_ENTRIES, error, error_size))
		return 0;
	offset = directory_offset;
	for (entry = 0; entry < entries; entry++)
	{
		unsigned char header[ZIP_CENTRAL_SIZE];
		char entry_name[ZIP_MAXIMUM_NAME];
		unsigned int name_length, extra_length, comment_length;

		if (!within(offset, ZIP_CENTRAL_SIZE, directory_offset + directory_size) ||
			!io->read(io->context, offset, header, ZIP_CENTRAL_SIZE) || content_u32le(header) != ZIP_CENTRAL_SIGNATURE)
		{
			return refuse(error, error_size, "the archive's directory is damaged");
		}
		name_length = content_u16le(header + 28);
		extra_length = content_u16le(header + 30);
		comment_length = content_u16le(header + 32);
		if (name_length >= sizeof(entry_name) ||
			!within(offset + ZIP_CENTRAL_SIZE, name_length + extra_length + comment_length,
				directory_offset + directory_size) ||
			!io->read(io->context, offset + ZIP_CENTRAL_SIZE, entry_name, name_length))
		{
			return refuse(error, error_size, "the archive's directory is damaged");
		}
		/* (any entry's name that leaves its folder: the archive refused,
		though no entry's name is ever written to) */
		if (name_escapes(entry_name, name_length))
			return refuse(error, error_size, "the archive names a path outside its folder");
		if (same_name(entry_name, name_length, wanted))
		{
			if (found)
				return refuse(error, error_size, "the archive holds %s more than once", wanted);
			found = 1;
			if (content_u16le(header + 8) & ZIP_FLAG_ENCRYPTED)
				return refuse(error, error_size, "the archive's map is encrypted");
			found_method = (int)content_u16le(header + 10);
			found_crc = content_u32le(header + 16);
			found_compressed = content_u32le(header + 20);
			found_size = content_u32le(header + 24);
			found_local = content_u32le(header + 42);
		}
		offset += ZIP_CENTRAL_SIZE + name_length + extra_length + comment_length;
	}
	if (!found)
		return refuse(error, error_size, "the archive has no %s", wanted);
	if (found_method != ZIP_METHOD_STORED && found_method != ZIP_METHOD_DEFLATED)
		return refuse(error, error_size, "the archive's map is compressed by method %d, which this does not read",
			found_method);
	if (found_size > MAP_ARCHIVE_MAXIMUM_SIZE)
		return refuse(error, error_size, "the map is %u MB unpacked (at most %d MB)", found_size >> 20,
			MAP_ARCHIVE_MAXIMUM_SIZE >> 20);
	if (found_method == ZIP_METHOD_STORED && found_compressed != found_size)
		return refuse(error, error_size, "the archive's map has two sizes");
	if (found_size < MAP_ARCHIVE_HEADER_SIZE)
		return refuse(error, error_size, "the map is too small to be one (%u bytes)", found_size);
	/* the local header, and the data after it, within the archive before
	its directory */
	{
		unsigned char local[ZIP_LOCAL_SIZE];
		unsigned int data_offset;

		if (!within(found_local, ZIP_LOCAL_SIZE, directory_offset) ||
			!io->read(io->context, found_local, local, ZIP_LOCAL_SIZE) || content_u32le(local) != ZIP_LOCAL_SIGNATURE)
		{
			return refuse(error, error_size, "the archive's map entry is damaged");
		}
		if (!within(found_local + ZIP_LOCAL_SIZE, content_u16le(local + 26) + content_u16le(local + 28), directory_offset))
			return refuse(error, error_size, "the archive's map entry is damaged");
		data_offset = found_local + ZIP_LOCAL_SIZE + content_u16le(local + 26) + content_u16le(local + 28);
		if (!within(data_offset, found_compressed, directory_offset))
			return refuse(error, error_size, "the archive's map lies outside it");
		if (!unpack_entry(io, found_method, data_offset, found_compressed, found_size, found_crc, error, error_size))
			return 0;
	}
	*map_size = found_size;
	return 1;
}

int map_archive_entries(const struct map_archive_io *io, map_archive_entry_proc proc, void *context, char *error,
	int error_size)
{
	struct entry_walk walk;
	int stopped;

	if (error && error_size > 0)
		error[0] = 0;
	walk.proc = proc;
	walk.context = context;
	return directory_each(io, ZIP_TAGS_MAXIMUM_ENTRIES, entry_walk_proc, &walk, &stopped, NULL, error, error_size);
}

int map_archive_extract_entry(const struct map_archive_io *io, const char *name, unsigned int maximum_size,
	unsigned int *size, char *error, int error_size)
{
	struct entry_search search;
	unsigned int directory_offset;
	int stopped;

	if (error && error_size > 0)
		error[0] = 0;
	*size = 0;
	memset(&search, 0, sizeof(search));
	search.wanted = name;
	if (!directory_each(io, ZIP_TAGS_MAXIMUM_ENTRIES, entry_search_proc, &search, &stopped, &directory_offset, error,
		error_size))
	{
		return 0;
	}
	if (search.count == 0)
		return refuse(error, error_size, "the archive has no %s", name);
	if (search.count > 1)
		return refuse(error, error_size, "the archive holds %s more than once", name);
	if (search.found.size > maximum_size)
		return refuse(error, error_size, "%s is %u bytes unpacked (at most %u)", name, search.found.size, maximum_size);
	if (!unpack_directory_entry(io, &search.found, directory_offset, name, error, error_size))
		return 0;
	*size = search.found.size;
	return 1;
}

unsigned int map_archive_header_checksum(const unsigned char *header)
{
	return content_u32le(header + HEADER_CHECKSUM_OFFSET);
}

int map_archive_check_header(const unsigned char *header, unsigned int file_size, const char *name,
	unsigned int version, char *error, int error_size)
{
	struct content_map_info map;
	const char *map_name = (const char *)header + CONTENT_MAP_NAME_OFFSET;
	const char *terminator = (const char *)memchr(map_name, 0, CONTENT_MAP_STRING_SIZE);
	unsigned int file_length, tag_data_offset, tag_data_size;

	if (error && error_size > 0)
		error[0] = 0;
	if (file_size < MAP_ARCHIVE_HEADER_SIZE || file_size > MAP_ARCHIVE_MAXIMUM_SIZE)
		return refuse(error, error_size, "its size (%u bytes) is not a map's", file_size);
	if (!content_map_probe(header, MAP_ARCHIVE_HEADER_SIZE, &map) || map.footer != 1)
		return refuse(error, error_size, "it is not a cache file");
	if (map.compressed || map.family != CONTENT_MAP_FAMILY_CUSTOM_EDITION)
	{
		return refuse(error, error_size, "it is a cache file of version %u, not Custom Edition's %d",
			(unsigned int)map.version, CONTENT_MAP_VERSION_CUSTOM_EDITION);
	}
	file_length = map.file_length;
	tag_data_offset = map.tag_data_offset;
	tag_data_size = map.tag_data_size;
	/* (0 from some of Invader's maps: the loader takes the file's own) */
	if (file_length && (file_length < MAP_ARCHIVE_HEADER_SIZE || file_length > file_size))
		return refuse(error, error_size, "its header says %u bytes, the file has %u", file_length, file_size);
	if (tag_data_offset < MAP_ARCHIVE_HEADER_SIZE || !within(tag_data_offset, tag_data_size, file_size))
		return refuse(error, error_size, "its tag data lies outside the file");
	if (map.type != CONTENT_MAP_TYPE_MULTIPLAYER)
		return refuse(error, error_size, "it is not a multiplayer map");
	if (!terminator)
		return refuse(error, error_size, "its name does not end within its header");
	if (!same_name(map_name, (size_t)(terminator - map_name), name))
		return refuse(error, error_size, "it is named %s inside, not %s", map_name, name);
	if (version && map_archive_header_checksum(header) != version)
	{
		return refuse(error, error_size, "its checksum is %08x, the host's %08x: another version of the map",
			map_archive_header_checksum(header), version);
	}
	return 1;
}

int map_archive_setting(const char *text)
{
	if (text && same_name(text, strlen(text), "always"))
		return MAP_DOWNLOADS_ALWAYS;
	if (text && same_name(text, strlen(text), "never"))
		return MAP_DOWNLOADS_NEVER;
	return MAP_DOWNLOADS_ASK;
}

const char *map_archive_setting_word(int setting)
{
	return setting == MAP_DOWNLOADS_ALWAYS ? "always" : setting == MAP_DOWNLOADS_NEVER ? "never" : "ask";
}

/* ---------- hashed names (the naming other builds use for shared maps) */

int map_archive_hashed_name(const char *name, char *base, int base_size, unsigned int *prefix)
{
	size_t length, index;
	unsigned int value = 0;

	if (!name)
		return 0;
	length = strlen(name);
	if (length < MAP_ARCHIVE_HASHED_NAME_DIGITS + 2 || name[length - MAP_ARCHIVE_HASHED_NAME_DIGITS - 1] != '_')
		return 0;
	for (index = length - MAP_ARCHIVE_HASHED_NAME_DIGITS; index < length; index++)
	{
		int character = lower((unsigned char)name[index]);

		if (character >= '0' && character <= '9')
			value = (value << 4) | (unsigned int)(character - '0');
		else if (character >= 'a' && character <= 'f')
			value = (value << 4) | (unsigned int)(character - 'a' + 10);
		else
			return 0;
	}
	if (base && base_size > 0)
		snprintf(base, (size_t)base_size, "%.*s", (int)(length - MAP_ARCHIVE_HASHED_NAME_DIGITS - 1), name);
	if (prefix)
		*prefix = value;
	return 1;
}

/* Halo PC's own maps and files, by their file names */
static const char *const stock_maps[] =
{
	/* multiplayer */
	"beavercreek", "bloodgulch", "boardingaction", "carousel", "chillout", "damnation", "dangercanyon", "deathisland",
	"gephyrophobia", "hangemhigh", "icefields", "infinity", "longest", "prisoner", "putput", "ratrace", "sidewinder",
	"timberland", "wizard",
	/* the campaign */
	"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40",
};
static const char *const stock_files[] = { "ui", "bitmaps", "sounds", "loc" };

int map_archive_stock_name(const char *name)
{
	char base[64];
	size_t index;

	if (!name || !*name)
		return 0;
	/* (a hashed name's base: map_archive_display_name, lowercase) */
	map_archive_display_name(name, base, (int)sizeof(base));
	for (index = 0; base[index]; index++)
		base[index] = (char)lower((unsigned char)base[index]);
	for (index = 0; index < sizeof(stock_maps) / sizeof(stock_maps[0]); index++)
	{
		if (!strcmp(base, stock_maps[index]))
			return MAP_ARCHIVE_STOCK_MAP;
	}
	for (index = 0; index < sizeof(stock_files) / sizeof(stock_files[0]); index++)
	{
		if (!strcmp(base, stock_files[index]))
			return MAP_ARCHIVE_STOCK_FILE;
	}
	return 0;
}

int map_archive_stock_message(const char *name, char *text, int size)
{
	char base[64];
	int stock = map_archive_stock_name(name);
	size_t index;

	if (!stock || size <= 0)
		return 0;

	map_archive_display_name(name, base, (int)sizeof(base));
	/* (the install's file names, lowercase) */
	for (index = 0; base[index]; index++)
		base[index] = (char)lower((unsigned char)base[index]);
	snprintf(text, (size_t)size, "%s.map comes with Halo PC. "
		"Copy it from Halo PC (" GAME_ASSETS_SHOWN_PC ") or Custom Edition (" GAME_ASSETS_SHOWN_CE "), then join again.", base);
	return 1;
}

void map_archive_display_name(const char *name, char *display, int size)
{
	size_t index;

	if (size <= 0)
		return;
	if (!map_archive_hashed_name(name, display, size, NULL))
	{
		snprintf(display, (size_t)size, "%s", name ? name : "");
		return;
	}
	for (index = 0; display[index]; index++)
		display[index] = (char)lower((unsigned char)display[index]);
}

int map_archive_map_hash(map_archive_read_proc read, map_archive_stop_proc stop, void *context, unsigned int size,
	unsigned char *hash)
{
	enum
	{
		PIECE_SIZE = 0x40000,
		/* (each piece hashed as it's read, a chunk at a time: the same hash, without
		256 KB in one block, which a 64 MB Xbox in the menus hasn't to spare) */
		CHUNK_SIZE = 0x4000,
	};
	static const char tag[] = "OpenCE map 1";
	unsigned char size_bytes[4];
	unsigned char piece_hash[MAP_ARCHIVE_HASH_SIZE];
	crypto_blake2b_ctx whole, piece_context;
	unsigned char piece[CHUNK_SIZE];
	unsigned int offset;
	int ok = 1;

	size_bytes[0] = (unsigned char)size;
	size_bytes[1] = (unsigned char)(size >> 8);
	size_bytes[2] = (unsigned char)(size >> 16);
	size_bytes[3] = (unsigned char)(size >> 24);
	crypto_blake2b_init(&whole, MAP_ARCHIVE_HASH_SIZE);
	crypto_blake2b_update(&whole, (const unsigned char *)tag, sizeof(tag) - 1);
	crypto_blake2b_update(&whole, size_bytes, sizeof(size_bytes));
	for (offset = 0; ok && offset < size; offset += PIECE_SIZE)
	{
		unsigned int count = size - offset < PIECE_SIZE ? size - offset : PIECE_SIZE;
		unsigned int done;

		ok = !stop || !stop(context);
		crypto_blake2b_init(&piece_context, sizeof(piece_hash));
		for (done = 0; ok && done < count; done += CHUNK_SIZE)
		{
			unsigned int chunk = count - done < CHUNK_SIZE ? count - done : CHUNK_SIZE;

			ok = read(context, offset + done, piece, chunk);
			if (ok)
				crypto_blake2b_update(&piece_context, piece, chunk);
		}
		if (ok)
		{
			crypto_blake2b_final(&piece_context, piece_hash);
			crypto_blake2b_update(&whole, piece_hash, sizeof(piece_hash));
		}
	}
	crypto_blake2b_final(&whole, hash);
	return ok;
}

unsigned int map_archive_hash_prefix(const unsigned char *hash)
{
	/* (the digits in the order they are written: the bytes big-endian) */
	return (unsigned int)hash[0] << 24 | (unsigned int)hash[1] << 16 | (unsigned int)hash[2] << 8 |
		(unsigned int)hash[3];
}

unsigned int map_archive_hash_version(const unsigned char *hash)
{
	unsigned int version = map_archive_hash_prefix(hash);

	/* (0 is the version a client checks nothing for) */
	return version ? version : 1;
}

int map_archive_version_matches(unsigned int version, unsigned int checksum, unsigned int hash_version)
{
	return !version || version == hash_version || version == checksum;
}
