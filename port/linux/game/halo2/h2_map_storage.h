/*
H2_MAP_STORAGE.H

(port) How an MCC Halo 2 map file (version 13) holds its image: the rules
both readers follow (h2_cache.c, h2_tags.c), told apart by the header alone.

- Whole: the header's whole size (+8) is the file's size. The image is the
  file as it is, read in place. A map stored whole may still carry a chunk
  table at +0x310/+0x314 that is not its own: the Workshop's Halo 2 Third
  Person keeps stock's count and sizes that run past the end of its file. A
  whole map's table is never read.
- Chunks: anything else. The header (0x380 bytes) as it is, then chunks of
  0x40000 image bytes, listed (size, offset) by the table at +0x310, its
  count at +0x314. A chunk's size negative: stored as it is, -size bytes.
  Else a 2-byte zlib header and a raw deflate stream. The table must cover
  the whole image, one chunk each 0x40000 bytes, and lie inside the file.
- Neither: refused, never read.

Some Workshop maps' chunks are zlib streams without an end (H2A Third Person,
Spawn Marines and Elites: every chunk of their 26 maps). A chunk is good
when it inflates to the bytes asked for, whether or not its stream ends there.

The sizes come from MCC's own files and 220 Workshop items' (1,957 maps):
the largest stored whole is 1.19 GB, under H2_MAP_STORAGE_MAXIMUM_BYTES.

Static functions only: the readers, the unit test (port/linux/tests/
h2_map_storage_test.c) and the native harness each include it, after the
port's zlib (third_party/zlib/zlib_prefixed.h).

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __H2_MAP_STORAGE_H
#define __H2_MAP_STORAGE_H

#include <string.h>

/* ---------- constants */

enum
{
	H2_MAP_STORAGE_HEADER_SIZE = 0x380,
	H2_MAP_STORAGE_CHUNK_SIZE = 0x40000,
	H2_MAP_STORAGE_SIGNATURE = 0x68656164UL, /* 'head', little-endian */
	H2_MAP_STORAGE_VERSION = 13,
	/* the largest image read (1.5 GB): a map's addresses stay inside 32 bits
	past the reader's base (0x80061000), and its offsets inside a long */
	H2_MAP_STORAGE_MAXIMUM_BYTES = 0x60000000UL,
};

enum
{
	_h2_map_stored_none = 0,
	_h2_map_stored_chunks,
	_h2_map_stored_whole,
};

/* an MCC Workshop item's folders, as the game names them: d:\maps_halo2_workshop\
<item id>\<the item's own path>\ (xbox_files.c finds the item in the Steam
libraries and reads it in place) */
#define H2_MAP_WORKSHOP_FOLDER "maps_halo2_workshop"
#define H2_MAP_WORKSHOP_PATH "d:\\" H2_MAP_WORKSHOP_FOLDER "\\"

/* Halo 3's the same way: d:\maps_halo3_workshop\<item id>\... */
#define H3_MAP_WORKSHOP_FOLDER "maps_halo3_workshop"
#define H3_MAP_WORKSHOP_PATH "d:\\" H3_MAP_WORKSHOP_FOLDER "\\"

/* ---------- code */

/* whether a folder (the game's name for it) starts with prefix (any case,
either separator) and an item's id */
static inline int h2_map_storage_folder_under(char const *folder, char const *prefix)
{
	unsigned long k;

	if (!folder)
		return 0;
	for (k = 0; prefix[k]; k++)
	{
		char a = folder[k], b = prefix[k];

		if (a >= 'A' && a <= 'Z')
			a = (char)(a - 'A' + 'a');
		if (a == '/')
			a = '\\';
		if (a != b)
			return 0;
	}
	return folder[k] >= '0' && folder[k] <= '9';
}

/* whether a folder (the game's name for it) is in a Halo 2 MCC Workshop item */
static inline int h2_map_storage_workshop_folder(char const *folder)
{
	return h2_map_storage_folder_under(folder, H2_MAP_WORKSHOP_PATH);
}

/* whether a folder is in a Halo 3 MCC Workshop item */
static inline int h3_map_storage_workshop_folder(char const *folder)
{
	return h2_map_storage_folder_under(folder, H3_MAP_WORKSHOP_PATH);
}

static inline unsigned long h2_map_storage_le32(unsigned char const *p)
{
	return (unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* how the map whose first bytes are header (size of them) and whose file is
file_size bytes holds its image: _h2_map_stored_whole, _chunks, or _none
(not an MCC Halo 2 map, or not one that can be read) */
static inline int h2_map_storage(unsigned char const *header, unsigned long size, unsigned long long file_size)
{
	unsigned long whole, table, count, chunks;

	if (!header || size < H2_MAP_STORAGE_HEADER_SIZE || h2_map_storage_le32(header) != H2_MAP_STORAGE_SIGNATURE ||
		h2_map_storage_le32(header + 4) != H2_MAP_STORAGE_VERSION)
	{
		return _h2_map_stored_none;
	}
	whole = h2_map_storage_le32(header + 8);
	if (whole < H2_MAP_STORAGE_HEADER_SIZE || whole > H2_MAP_STORAGE_MAXIMUM_BYTES)
		return _h2_map_stored_none;
	if ((unsigned long long)whole == file_size)
		return _h2_map_stored_whole;
	table = h2_map_storage_le32(header + 0x310);
	count = h2_map_storage_le32(header + 0x314);
	chunks = (whole - H2_MAP_STORAGE_HEADER_SIZE + H2_MAP_STORAGE_CHUNK_SIZE - 1) / H2_MAP_STORAGE_CHUNK_SIZE;
	if (!count || count != chunks || table < H2_MAP_STORAGE_HEADER_SIZE || (unsigned long long)table > file_size ||
		(unsigned long long)count * 8 > file_size - table)
	{
		return _h2_map_stored_none;
	}
	return _h2_map_stored_chunks;
}

/* a stored-whole map's chunk k as the chunked reader takes it: stored as it
is (size negative), at its own place in the file. Its bytes: the image's
past the header, 0x40000 a chunk, the last the rest */
static inline void h2_map_storage_whole_chunk(unsigned long whole, unsigned long k, unsigned long *size, unsigned long *offset)
{
	unsigned long start = H2_MAP_STORAGE_HEADER_SIZE + k * H2_MAP_STORAGE_CHUNK_SIZE;
	unsigned long bytes = whole > start ? whole - start : 0;

	if (bytes > H2_MAP_STORAGE_CHUNK_SIZE)
		bytes = H2_MAP_STORAGE_CHUNK_SIZE;
	*size = (unsigned long)-(long)bytes;
	*offset = start;
}

/* the chunks a stored-whole map is read as */
static inline unsigned long h2_map_storage_whole_chunks(unsigned long whole)
{
	return whole > H2_MAP_STORAGE_HEADER_SIZE ?
		(whole - H2_MAP_STORAGE_HEADER_SIZE + H2_MAP_STORAGE_CHUNK_SIZE - 1) / H2_MAP_STORAGE_CHUNK_SIZE : 0;
}

#ifdef ZLIB_H
/* a compressed chunk (bytes of it at in: the 2-byte zlib header, then the
raw deflate stream) inflated into out, room bytes at most: the bytes made,
or -1 when the stream is damaged. A stream with no end is not damaged: the
caller asks for the bytes it needs and checks that it got them */
static inline long h2_map_storage_inflate(unsigned char const *in, unsigned long bytes, unsigned char *out, unsigned long room)
{
	z_stream stream;
	int status;
	long made;

	if (bytes < 2 || !room)
		return bytes < 2 ? -1 : 0;
	memset(&stream, 0, sizeof(stream));
	if (inflateInit2(&stream, -15) != Z_OK)
		return -1;
	stream.next_in = (unsigned char *)in + 2;
	stream.avail_in = (uInt)(bytes - 2);
	stream.next_out = out;
	stream.avail_out = (uInt)room;
	status = inflate(&stream, Z_FINISH);
	made = (long)stream.total_out;
	inflateEnd(&stream);
	/* (Z_BUF_ERROR: the room filled, or the input used up with no end
	marker; Z_DATA_ERROR and the rest: damaged) */
	return status == Z_STREAM_END || status == Z_BUF_ERROR ? made : -1;
}
#endif

#endif
