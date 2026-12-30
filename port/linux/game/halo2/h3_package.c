/*
H3_PACKAGE.C

The Xbox 360's content packages, read as far as a player's own Halo 3 saved file needs, and written for one going
back (h3_package.h).

The header. Its first four bytes say who made the package: "CON " a console (a player's own saves), "LIVE" or "PIRS"
Xbox LIVE or the makers (downloads; refused here). After the console's certificate and signature come, at 0x32C, the
SHA-1 of the header from 0x344 to its end; at 0x340 the header's size, which rounded up to a block (0x1000 bytes) is
where the package's blocks begin; at 0x344 the content type (1: a saved game); at 0x360 the title's id; at 0x379 the
volume descriptor (below); at 0x3A9 the kind of volume (0 the block file system read here; 1 a disc's); at 0x411 the
package's name on the console, 0x80 bytes of UTF-16 (big-endian) for each language.

The volume descriptor: its size (0x24), a spare byte, the table flags (bit 0: one hash table a level, else two; bit 1:
of two, the second at the top is the live one), the file table's block count (16 bits) and first block (24 bits) -
both little-endian, the only such numbers in the header -, the top hash table's SHA-1, and the blocks allocated and
free (big-endian).

The blocks. Every block of data has a number, and every 0xAA of them are preceded by a hash table (two where the
package keeps two a level), which holds for each block of its group an entry of 0x18 bytes: the block's SHA-1, a
status byte and (24 bits, big-endian) the next block of its file. Above 0xAA blocks a table of the second level
precedes the second group, its entries the first level's tables' SHA-1s, the status's bit 0x40 saying which of a pair
is live. The top table's own SHA-1 is in the header, so every block hangs from it. (A package of more than 0x70E4
blocks has a third level; no saved file is near that, and such a package is refused.)

The file table: blocks of 0x40 entries of 0x40 bytes - the name (0x28 bytes), a byte of the name's length (6 bits),
the blocks follow one another (0x40) and a folder (0x80), the file's block count, the same again and its first block
(24 bits each, little-endian), its folder's entry (0xFFFF: the top; big-endian), its size and two times (big-endian).
A name of length 0 ends it. A file's blocks are read in turn from its first: the next by number where they follow
one another, otherwise the one its hash entry names.

The layout is the package format as public documentation of it describes it (the Free60 project's notes on the
console's block file system), checked on packages this file writes; Halo 3's saved files inside them are the
original's (h3_saved_files.c).
*/

#include "h3_package.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	AT_HEADER_HASH = 0x32C,
	AT_HEADER_SIZE = 0x340,
	AT_CONTENT_TYPE = 0x344,
	AT_METADATA_VERSION = 0x348,
	AT_CONTENT_SIZE = 0x34C,
	AT_TITLE_ID = 0x360,
	AT_DESCRIPTOR = 0x379,
	AT_TABLE_FLAGS = 0x37B,
	AT_FILE_TABLE_COUNT = 0x37C,
	AT_FILE_TABLE_BLOCK = 0x37E,
	AT_TOP_HASH = 0x381,
	AT_ALLOCATED = 0x395,
	AT_FREE = 0x399,
	AT_VOLUME_KIND = 0x3A9,
	AT_DISPLAY_NAME = 0x411,
	AT_LICENCE = 0x22C,
	/* (the header's fields read here end before this) */
	HEADER_LEAST = 0x491,
	HEADER_MOST = 0x20000,
	HASHED_FROM = 0x344,
	DESCRIPTOR_SIZE = 0x24,
	PER_TABLE = 0xAA,
	PER_SECOND_LEVEL = 0x70E4,
	ENTRY_SIZE = 0x18,
	FILE_ENTRY_SIZE = 0x40,
	FILE_ENTRIES = H3PKG_BLOCK_SIZE / FILE_ENTRY_SIZE,
	CHAIN_END = 0xFFFFFF,
	STATUS_USED = 0x80,
	STATUS_SECOND = 0x40,
	MAXIMUM_FILES = 256,
};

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

static uint32_t be16(uint8_t const *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t be24(uint8_t const *p) { return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]; }
static uint32_t be32(uint8_t const *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t le16(uint8_t const *p) { return (uint32_t)p[1] << 8 | p[0]; }
static uint32_t le24(uint8_t const *p) { return (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }

static void put_be16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put_be24(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 16); p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)v; }
static void put_be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void put_le16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put_le24(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); }

/* ---------- SHA-1 (FIPS 180-4) */

static uint32_t rotl(uint32_t x, int n)
{
	return x << n | x >> (32 - n);
}

static void sha1_block(uint32_t h[5], uint8_t const *p)
{
	uint32_t w[80], a, b, c, d, e, t;
	int k;

	for (k = 0; k < 16; k++)
		w[k] = be32(p + 4 * k);
	for (k = 16; k < 80; k++)
		w[k] = rotl(w[k - 3] ^ w[k - 8] ^ w[k - 14] ^ w[k - 16], 1);
	a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
	for (k = 0; k < 80; k++)
	{
		uint32_t f, constant;

		if (k < 20)
			f = (b & c) | (~b & d), constant = 0x5A827999u;
		else if (k < 40)
			f = b ^ c ^ d, constant = 0x6ED9EBA1u;
		else if (k < 60)
			f = (b & c) | (b & d) | (c & d), constant = 0x8F1BBCDCu;
		else
			f = b ^ c ^ d, constant = 0xCA62C1D6u;
		t = rotl(a, 5) + f + e + constant + w[k];
		e = d; d = c; c = rotl(b, 30); b = a; a = t;
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void h3pkg_sha1(void const *data, size_t size, uint8_t digest[20])
{
	uint32_t h[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
	uint8_t const *p = data;
	uint8_t last[128];
	size_t whole = size & ~(size_t)63, rest = size - whole, k;
	uint64_t bits = (uint64_t)size * 8;

	for (k = 0; k < whole; k += 64)
		sha1_block(h, p + k);
	memset(last, 0, sizeof(last));
	if (rest)
		memcpy(last, p + whole, rest);
	last[rest] = 0x80;
	k = rest < 56 ? 64 : 128;
	for (int b = 0; b < 8; b++)
		last[k - 1 - b] = (uint8_t)(bits >> (8 * b));
	sha1_block(h, last);
	if (k == 128)
		sha1_block(h, last + 64);
	for (k = 0; k < 5; k++)
		put_be32(digest + 4 * k, h[k]);
}

/* (the fuzz target's build reads past wrong hashes, so its inputs reach the tables behind them) */
static int hash_is(void const *data, size_t size, uint8_t const *expected)
{
	uint8_t digest[20];

	h3pkg_sha1(data, size, digest);
#ifdef H3PKG_FUZZ_HASHES_UNCHECKED
	return 1;
#else
	return !memcmp(digest, expected, 20);
#endif
}

/* ---------- where the blocks are */

struct pkg
{
	uint8_t const *data;
	size_t size;
	/* the first hash table's place (the header rounded up to a block); one table a level (shift 0) or two (1) */
	size_t base;
	int shift;
	uint8_t flags;
	int top_level;
	uint32_t allocated;
	uint8_t const *top;
	/* (the first level's tables checked against the second's, each once) */
	uint8_t table_checked[PER_SECOND_LEVEL / PER_TABLE + 1];
	/* (the blocks a file has read: a chain that comes back to one is refused) */
	uint8_t *seen;
};

/* a data block's place among the package's blocks, its tables counted in */
static uint32_t data_backing(int shift, uint32_t block)
{
	uint32_t backing = (((block + PER_TABLE) / PER_TABLE) << shift) + block;

	if (block < PER_TABLE)
		return backing;
	return backing + (((block + PER_SECOND_LEVEL) / PER_SECOND_LEVEL) << shift);
}

/* the first level's table over a block, its place (the first of a pair) */
static uint32_t table_backing(int shift, uint32_t block)
{
	uint32_t backing;

	if (block < PER_TABLE)
		return 0;
	backing = (block / PER_TABLE) * (shift ? 0xACu : 0xABu);
	return backing + (((block / PER_SECOND_LEVEL) + 1) << shift);
}

/* the second level's table (packages of fewer than 0x70E4 blocks: one), the first of a pair */
static uint32_t second_level_backing(int shift)
{
	return shift ? 0xACu : 0xABu;
}

static uint8_t const *backing_at(struct pkg const *p, uint32_t backing)
{
	size_t at = p->base + (size_t)backing * H3PKG_BLOCK_SIZE;

	if (at < p->base || at + H3PKG_BLOCK_SIZE > p->size)
		return NULL;
	return p->data + at;
}

/* the live hash entry of a block (NULL, why: damaged) */
static uint8_t const *entry_of(struct pkg *p, uint32_t block, char *why, size_t why_size)
{
	uint8_t const *table;

	if (p->top_level == 0)
		table = p->top;
	else
	{
		uint32_t group = block / PER_TABLE;
		uint8_t const *above = p->top + ENTRY_SIZE * group;
		uint32_t backing = table_backing(p->shift, block) + (p->shift && (above[20] & STATUS_SECOND) ? 1 : 0);

		table = backing_at(p, backing);
		if (!table)
		{
			why_set(why, why_size, "the hash table of block %lu lies past the package's end: it is cut short", (unsigned long)block);
			return NULL;
		}
		if (!p->table_checked[group])
		{
			if (!hash_is(table, H3PKG_BLOCK_SIZE, above))
			{
				why_set(why, why_size, "the hash table of blocks %lu to %lu doesn't match its hash: the package is damaged",
					(unsigned long)(group * PER_TABLE), (unsigned long)(group * PER_TABLE + PER_TABLE - 1));
				return NULL;
			}
			p->table_checked[group] = 1;
		}
	}
	return table + ENTRY_SIZE * (block % PER_TABLE);
}

/* a data block, checked against its hash (NULL, why: not there or damaged); *next its hash entry's next block */
static uint8_t const *block_read(struct pkg *p, uint32_t block, uint32_t *next, char const *what, char *why, size_t why_size)
{
	uint8_t const *entry, *bytes;

	if (block >= p->allocated)
	{
		why_set(why, why_size, "%s names block %lu, past the package's %lu", what, (unsigned long)block, (unsigned long)p->allocated);
		return NULL;
	}
	if (!(entry = entry_of(p, block, why, why_size)))
		return NULL;
	if (!(bytes = backing_at(p, data_backing(p->shift, block))))
	{
		why_set(why, why_size, "block %lu of %s lies past the package's end: it is cut short", (unsigned long)block, what);
		return NULL;
	}
	if (!hash_is(bytes, H3PKG_BLOCK_SIZE, entry))
	{
		why_set(why, why_size, "block %lu of %s doesn't match its hash: the package is damaged", (unsigned long)block, what);
		return NULL;
	}
	if (next)
		*next = be24(entry + 21);
	return bytes;
}

/* ---------- reading */

int h3pkg_is_package(uint8_t const *data, size_t size)
{
	return data && size >= 4 && (!memcmp(data, "CON ", 4) || !memcmp(data, "LIVE", 4) || !memcmp(data, "PIRS", 4));
}

struct file_entry
{
	char name[H3PKG_FILE_NAME_SIZE];
	uint32_t blocks, first, size;
	int consecutive;
};

/* (a file's size and block count, against each other and the package's blocks, before any room is made for it) */
static int file_size_check(struct pkg const *p, struct file_entry const *f, char *why, size_t why_size)
{
	uint32_t count = (uint32_t)(((uint64_t)f->size + H3PKG_BLOCK_SIZE - 1) / H3PKG_BLOCK_SIZE);

	if (f->size == 0)
		return why_set(why, why_size, "its file %s is empty", f->name);
	if (count > p->allocated)
		return why_set(why, why_size, "its file %s is %lu bytes, more than the package's blocks hold", f->name, (unsigned long)f->size);
	if (f->blocks != count)
		return why_set(why, why_size, "its file table gives %s %lu blocks for %lu bytes: the package is damaged", f->name,
			(unsigned long)f->blocks, (unsigned long)f->size);
	return 1;
}

/* a file's bytes taken out of its blocks (0, why: not whole) */
static int file_take(struct pkg *p, struct file_entry const *f, uint8_t *out, char *why, size_t why_size)
{
	uint32_t count = (uint32_t)(((uint64_t)f->size + H3PKG_BLOCK_SIZE - 1) / H3PKG_BLOCK_SIZE), block = f->first, k;
	char what[80];

	snprintf(what, sizeof(what), "its file %s", f->name);
	memset(p->seen, 0, (p->allocated + 7) / 8);
	for (k = 0; k < count; k++)
	{
		uint32_t next;
		uint8_t const *bytes;
		size_t length = k + 1 < count ? H3PKG_BLOCK_SIZE : f->size - (size_t)k * H3PKG_BLOCK_SIZE;

		if (block < p->allocated && (p->seen[block / 8] & (1u << (block % 8))))
			return why_set(why, why_size, "its file %s comes back to block %lu: the package is damaged", f->name, (unsigned long)block);
		if (!(bytes = block_read(p, block, &next, what, why, why_size)))
			return 0;
		p->seen[block / 8] |= (uint8_t)(1u << (block % 8));
		memcpy(out + (size_t)k * H3PKG_BLOCK_SIZE, bytes, length);
		if (k + 1 < count)
		{
			block = f->consecutive ? block + 1 : next;
			if (!f->consecutive && next == CHAIN_END)
				return why_set(why, why_size, "its file %s ends after %lu of its %lu blocks: the package is damaged", f->name,
					(unsigned long)(k + 1), (unsigned long)count);
		}
	}
	return 1;
}

int h3pkg_read(uint8_t const *data, size_t size, struct h3pkg_info *info, uint8_t **out, size_t *out_size, char *why, size_t why_size)
{
	struct h3pkg_info scratch;
	struct pkg p;
	struct file_entry *files = NULL;
	uint8_t const *top;
	uint32_t header_size, table_block, table_count, k;
	long file_count = 0, chosen = -1;
	int ok = 0;

	if (!info)
		info = &scratch;
	memset(info, 0, sizeof(*info));
	memset(&p, 0, sizeof(p));
	if (out)
		*out = NULL;
	if (out_size)
		*out_size = 0;
	if (!h3pkg_is_package(data, size))
		return why_set(why, why_size, "it is not an Xbox 360 content package");
	if (memcmp(data, "CON ", 4))
		return why_set(why, why_size, "it is a package made by Xbox LIVE (%.4s), not a player's own saved file", (char const *)data);
	if (size < HEADER_LEAST)
		return why_set(why, why_size, "it is cut short: %lu bytes, less than a package's header", (unsigned long)size);
	header_size = be32(data + AT_HEADER_SIZE);
	info->header_size = header_size;
	if (header_size < HEADER_LEAST || header_size > HEADER_MOST)
		return why_set(why, why_size, "its header's size (%lu) is none a package has: it is damaged", (unsigned long)header_size);
	p.data = data;
	p.size = size;
	p.base = ((size_t)header_size + H3PKG_BLOCK_SIZE - 1) & ~(size_t)(H3PKG_BLOCK_SIZE - 1);
	if (p.base > size)
		return why_set(why, why_size, "it is cut short: %lu bytes, less than its header's %lu", (unsigned long)size, (unsigned long)p.base);
	if (!hash_is(data + HASHED_FROM, p.base - HASHED_FROM, data + AT_HEADER_HASH))
		return why_set(why, why_size, "its header doesn't match its hash: the package is damaged");
	info->content_type = be32(data + AT_CONTENT_TYPE);
	info->title_id = be32(data + AT_TITLE_ID);
	for (k = 0; k < H3PKG_DISPLAY_NAME_LENGTH; k++)
		info->display_name[k] = (uint16_t)be16(data + AT_DISPLAY_NAME + 2 * k);
	if (data[AT_DESCRIPTOR] != DESCRIPTOR_SIZE || be32(data + AT_VOLUME_KIND) != 0)
		return why_set(why, why_size, "it is a package of another kind (a disc's or a game's content), not a saved game");
	if (info->title_id != H3PKG_TITLE_HALO3 && info->title_id != H3PKG_TITLE_ODST)
		return why_set(why, why_size, "it is another game's package (title %08lX), not Halo 3's", (unsigned long)info->title_id);
	if (info->content_type != H3PKG_CONTENT_SAVED_GAME)
		return why_set(why, why_size, "it is not a saved game (its content type is %08lX)", (unsigned long)info->content_type);
	p.flags = data[AT_TABLE_FLAGS];
	p.shift = p.base == 0xB000 ? 1 : (p.flags & 1) ? 0 : 1;
	info->one_table = !p.shift;
	p.allocated = be32(data + AT_ALLOCATED);
	info->allocated_blocks = p.allocated;
	if (p.allocated == 0)
		return why_set(why, why_size, "it holds no blocks");
	if (p.allocated > PER_SECOND_LEVEL)
		return why_set(why, why_size, "it holds %lu blocks, far more than any saved file takes", (unsigned long)p.allocated);
	if (!backing_at(&p, data_backing(p.shift, p.allocated - 1)))
		return why_set(why, why_size, "it is cut short: its %lu blocks end past its %lu bytes", (unsigned long)p.allocated, (unsigned long)size);
	p.top_level = p.allocated > PER_TABLE ? 1 : 0;
	info->top_level = p.top_level;
	top = backing_at(&p, (p.top_level ? second_level_backing(p.shift) : 0) + (p.shift && (p.flags & 2) ? 1 : 0));
	if (!top)
		return why_set(why, why_size, "its top hash table lies past the package's end: it is cut short");
	if (!hash_is(top, H3PKG_BLOCK_SIZE, data + AT_TOP_HASH))
		return why_set(why, why_size, "its top hash table doesn't match the header's hash: the package is damaged");
	p.top = top;
	if (!(p.seen = calloc((p.allocated + 7) / 8, 1)) || !(files = calloc(MAXIMUM_FILES, sizeof(*files))))
	{
		why_set(why, why_size, "out of memory");
		goto done;
	}
	/* the file table, in its blocks' chain */
	table_count = le16(data + AT_FILE_TABLE_COUNT);
	table_block = le24(data + AT_FILE_TABLE_BLOCK);
	if (table_count == 0 || table_count > p.allocated)
	{
		why_set(why, why_size, "its file table's size (%lu blocks) is none it can have: the package is damaged", (unsigned long)table_count);
		goto done;
	}
	for (k = 0; k < table_count; k++)
	{
		uint32_t next, e;
		uint8_t const *bytes = block_read(&p, table_block, &next, "its file table", why, why_size);
		int ended = 0;

		if (!bytes)
			goto done;
		for (e = 0; e < FILE_ENTRIES && !ended; e++)
		{
			uint8_t const *entry = bytes + FILE_ENTRY_SIZE * e;
			unsigned length = entry[0x28] & 0x3F;

			if (!length)
			{
				ended = 1;
				break;
			}
			/* (a file in the top folder: saved files are never in a folder) */
			if ((entry[0x28] & 0x80) || be16(entry + 0x32) != 0xFFFF)
				continue;
			if (file_count >= MAXIMUM_FILES)
			{
				why_set(why, why_size, "it holds more than %d files: no saved game has so many", MAXIMUM_FILES);
				goto done;
			}
			memcpy(files[file_count].name, entry, length < 0x28 ? length : 0x28);
			for (unsigned c = 0; files[file_count].name[c]; c++)
			{
				if ((unsigned char)files[file_count].name[c] < 0x20 || (unsigned char)files[file_count].name[c] > 0x7E)
					files[file_count].name[c] = '?';
			}
			files[file_count].consecutive = (entry[0x28] & 0x40) != 0;
			files[file_count].blocks = le24(entry + 0x29);
			files[file_count].first = le24(entry + 0x2F);
			files[file_count].size = be32(entry + 0x34);
			file_count++;
		}
		if (ended)
			break;
		if (k + 1 < table_count)
		{
			if (next == CHAIN_END)
			{
				why_set(why, why_size, "its file table ends after %lu of its %lu blocks: the package is damaged", (unsigned long)(k + 1),
					(unsigned long)table_count);
				goto done;
			}
			table_block = next;
		}
	}
	info->file_count = file_count;
	if (file_count == 0)
	{
		why_set(why, why_size, "it holds no file");
		goto done;
	}
	/* its one file, or the one of several that begins as a Halo 3 saved file */
	if (file_count == 1)
		chosen = 0;
	for (long f = 0; f < file_count && chosen < 0; f++)
	{
		uint8_t const *bytes;

		if (files[f].size < 4 || !(bytes = block_read(&p, files[f].first, NULL, "a file", why, why_size)))
			continue;
		if (!memcmp(bytes, "_blf", 4) || !memcmp(bytes, "flb_", 4))
			chosen = f;
	}
	if (chosen < 0)
	{
		why_set(why, why_size, "none of its %ld files is a Halo 3 saved file (the first: %s)", file_count, files[0].name);
		goto done;
	}
	{
		struct file_entry const *f = &files[chosen];
		uint8_t *bytes;

		if (!file_size_check(&p, f, why, why_size))
			goto done;
		if (!(bytes = malloc(f->size)))
		{
			why_set(why, why_size, "out of memory");
			goto done;
		}
		if (!file_take(&p, f, bytes, why, why_size))
		{
			free(bytes);
			goto done;
		}
		snprintf(info->file_name, sizeof(info->file_name), "%s", f->name);
		info->file_size = f->size;
		info->file_first_block = f->first;
		info->file_consecutive = f->consecutive;
		if (out)
			*out = bytes;
		else
			free(bytes);
		if (out_size)
			*out_size = f->size;
		ok = 1;
	}
done:
	free(files);
	free(p.seen);
	return ok;
}

/* ---------- writing */

size_t h3pkg_write(uint8_t const *file, size_t file_size, char const *name, uint16_t const *display_name, struct h3pkg_layout const *layout,
	uint8_t *out, size_t room)
{
	struct h3pkg_layout plain;
	uint32_t count, first, allocated, k, groups, g;
	int shift, top_level, second;
	size_t base = ((size_t)H3PKG_HEADER_SIZE + H3PKG_BLOCK_SIZE - 1) & ~(size_t)(H3PKG_BLOCK_SIZE - 1), total;
	uint8_t *entries = NULL, *top;

	if (!layout)
	{
		memset(&plain, 0, sizeof(plain));
		layout = &plain;
	}
	if (!file || !file_size || file_size > 0x1000000 || !name || !name[0] || strlen(name) > 0x28)
		return 0;
	count = (uint32_t)((file_size + H3PKG_BLOCK_SIZE - 1) / H3PKG_BLOCK_SIZE);
	first = layout->first_block ? layout->first_block : 1;
	allocated = first + count;
	if (allocated > PER_SECOND_LEVEL)
		return 0;
	shift = layout->one_table ? 0 : 1;
	second = shift && layout->second_live;
	top_level = allocated > PER_TABLE ? 1 : 0;
	/* (the last data block is the last of the package's: every table comes before the blocks it holds) */
	total = base + ((size_t)data_backing(shift, allocated - 1) + 1) * H3PKG_BLOCK_SIZE;
	if (!out)
		return total;
	if (room < total)
		return 0;
	memset(out, 0, total);

	/* the header: made by a console, not signed */
	memcpy(out, "CON ", 4);
	memset(out + AT_LICENCE, 0xFF, 8);
	put_be32(out + AT_HEADER_SIZE, H3PKG_HEADER_SIZE);
	put_be32(out + AT_CONTENT_TYPE, H3PKG_CONTENT_SAVED_GAME);
	put_be32(out + AT_METADATA_VERSION, 1);
	put_be32(out + AT_CONTENT_SIZE + 4, (uint32_t)(total - base));
	put_be32(out + AT_TITLE_ID, layout->title_id ? layout->title_id : H3PKG_TITLE_HALO3);
	out[AT_DESCRIPTOR] = DESCRIPTOR_SIZE;
	out[AT_TABLE_FLAGS] = (uint8_t)((shift ? 0 : 1) | (second ? 2 : 0));
	put_le16(out + AT_FILE_TABLE_COUNT, 1);
	put_le24(out + AT_FILE_TABLE_BLOCK, 0);
	put_be32(out + AT_ALLOCATED, allocated);
	put_be32(out + AT_FREE, 0);
	for (k = 0; display_name && k < H3PKG_DISPLAY_NAME_LENGTH && display_name[k]; k++)
		put_be16(out + AT_DISPLAY_NAME + 2 * k, display_name[k]);

	/* the hash entries of every block, before they go into the tables */
	groups = (allocated + PER_TABLE - 1) / PER_TABLE;
	if (!(entries = calloc((size_t)groups * PER_TABLE, ENTRY_SIZE)))
		return 0;
	/* the file table, block 0: its one entry */
	{
		uint8_t *table = out + base + (size_t)data_backing(shift, 0) * H3PKG_BLOCK_SIZE;
		uint32_t start = layout->reversed ? first + count - 1 : first;

		memcpy(table, name, strlen(name));
		table[0x28] = (uint8_t)(strlen(name) | (layout->reversed ? 0 : 0x40));
		put_le24(table + 0x29, count);
		put_le24(table + 0x2C, count);
		put_le24(table + 0x2F, start);
		put_be16(table + 0x32, 0xFFFF);
		put_be32(table + 0x34, (uint32_t)file_size);
		h3pkg_sha1(table, H3PKG_BLOCK_SIZE, entries);
		entries[20] = STATUS_USED;
		put_be24(entries + 21, CHAIN_END);
	}
	/* the file's blocks */
	for (k = 0; k < count; k++)
	{
		uint32_t block = layout->reversed ? first + count - 1 - k : first + k;
		uint32_t next = k + 1 < count ? (layout->reversed ? block - 1 : block + 1) : CHAIN_END;
		uint8_t *bytes = out + base + (size_t)data_backing(shift, block) * H3PKG_BLOCK_SIZE;
		uint8_t *entry = entries + (size_t)ENTRY_SIZE * block;
		size_t length = k + 1 < count ? H3PKG_BLOCK_SIZE : file_size - (size_t)k * H3PKG_BLOCK_SIZE;

		memcpy(bytes, file + (size_t)k * H3PKG_BLOCK_SIZE, length);
		h3pkg_sha1(bytes, H3PKG_BLOCK_SIZE, entry);
		entry[20] = STATUS_USED;
		put_be24(entry + 21, next);
	}
	/* the first level's tables: each live one where it belongs, the other of a pair stale (its first entry's hash
	wrong), so only the live one reads */
	for (g = 0; g < groups; g++)
	{
		uint8_t *live = out + base + ((size_t)table_backing(shift, g * PER_TABLE) + (second ? 1 : 0)) * H3PKG_BLOCK_SIZE;

		memcpy(live, entries + (size_t)g * PER_TABLE * ENTRY_SIZE, (size_t)PER_TABLE * ENTRY_SIZE);
		if (shift)
		{
			uint8_t *stale = out + base + ((size_t)table_backing(shift, g * PER_TABLE) + (second ? 0 : 1)) * H3PKG_BLOCK_SIZE;

			memcpy(stale, live, H3PKG_BLOCK_SIZE);
			stale[0] ^= 0xFF;
		}
	}
	/* the second level's, over them */
	if (top_level)
	{
		uint8_t *live = out + base + ((size_t)second_level_backing(shift) + (second ? 1 : 0)) * H3PKG_BLOCK_SIZE;

		for (g = 0; g < groups; g++)
		{
			uint8_t const *table = out + base + ((size_t)table_backing(shift, g * PER_TABLE) + (second ? 1 : 0)) * H3PKG_BLOCK_SIZE;

			h3pkg_sha1(table, H3PKG_BLOCK_SIZE, live + ENTRY_SIZE * g);
			live[ENTRY_SIZE * g + 20] = second ? STATUS_SECOND : 0;
		}
		if (shift)
		{
			uint8_t *stale = out + base + ((size_t)second_level_backing(shift) + (second ? 0 : 1)) * H3PKG_BLOCK_SIZE;

			memcpy(stale, live, H3PKG_BLOCK_SIZE);
			stale[0] ^= 0xFF;
		}
		top = live;
	}
	else
		top = out + base + (size_t)(second ? 1 : 0) * H3PKG_BLOCK_SIZE;
	h3pkg_sha1(top, H3PKG_BLOCK_SIZE, out + AT_TOP_HASH);
	h3pkg_sha1(out + HASHED_FROM, base - HASHED_FROM, out + AT_HEADER_HASH);
	free(entries);
	return total;
}
