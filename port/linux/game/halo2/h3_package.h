/*
H3_PACKAGE.H

The Xbox 360's content packages, as far as a player's own Halo 3 saved file needs (h3_package.c): a game variant or
a map variant comes off a 360 inside one, a package the console made (its header begins "CON "). The package's own
tables are read to take the file out of its blocks, every block checked against its hash; a package that is
damaged, made by Xbox LIVE, another game's or anything but a saved game is refused whole, with the reason.

A package is also written (h3pkg_write), for a player's file going back to a 360: the same layout and hashes, but
not signed. A 360 takes a package only once the console's own key has signed it, which the player's own tools do;
this engine has no key and never signs anything, for a console or for Xbox LIVE.

Plain C with no other of this engine's headers, so the reader can be tested and fuzzed alone.
*/

#ifndef __H3_PACKAGE_H
#define __H3_PACKAGE_H

#include <stddef.h>
#include <stdint.h>

enum
{
	H3PKG_BLOCK_SIZE = 0x1000,
	/* the games whose packages are read: Halo 3, Halo 3: ODST */
	H3PKG_TITLE_HALO3 = 0x4D5307E6,
	H3PKG_TITLE_ODST = 0x4D530877,
	/* the content type of a saved game */
	H3PKG_CONTENT_SAVED_GAME = 1,
	/* the header a package written here has (the first metadata version's, as the console writes it) */
	H3PKG_HEADER_SIZE = 0x971A,
	H3PKG_FILE_NAME_SIZE = 41,
	H3PKG_DISPLAY_NAME_LENGTH = 64,
	H3PKG_WHY_SIZE = 200,
};

/* what a package read says of itself and of the file taken out of it */
struct h3pkg_info
{
	uint32_t title_id, content_type, header_size;
	/* its name on the console (its first language's, UTF-16) */
	uint16_t display_name[H3PKG_DISPLAY_NAME_LENGTH + 1];
	/* one hash table a level (else two, one of them live); the tables' levels above the data (0 or 1) */
	int one_table, top_level;
	uint32_t allocated_blocks;
	long file_count;
	/* the file taken out: its name in the package, size, first block and whether its blocks follow one another */
	char file_name[H3PKG_FILE_NAME_SIZE];
	uint32_t file_size, file_first_block;
	int file_consecutive;
};

/* whether data begins as an Xbox 360 content package (any of its three kinds) */
int h3pkg_is_package(
	uint8_t const *data,
	size_t size);

/* the saved file inside a package read: the header's hash, the hash tables' (from the top one, whose hash the header
keeps) and every block of the file table's and the file's checked, the file's blocks followed through the tables. The
file is the package's one file, or of several the one that begins as a Halo 3 saved file ("_blf"). *out (malloc'd, the
caller frees it) and *out_size; 0 and why when the package is refused */
int h3pkg_read(
	uint8_t const *data,
	size_t size,
	struct h3pkg_info *info,
	uint8_t **out,
	size_t *out_size,
	char *why,
	size_t why_size);

/* how a package is written: a player's is all zeros. The tests' choices lay the file's blocks as a console may have
(after a package was edited): from a later block, across the blocks' hash tables, out of order */
struct h3pkg_layout
{
	/* one hash table a level (else two: the one not live is written stale) */
	int one_table;
	/* (two a level) the second of each pair is the live one */
	int second_live;
	/* the file's first block (0: the one after the file table); the blocks before it are left free */
	uint32_t first_block;
	/* the file's blocks laid last to first, each naming the next in the hash tables */
	int reversed;
	/* (0: Halo 3) the title's id */
	uint32_t title_id;
};

/* a saved file written into a package (not signed): its size, 0 if room is short (out NULL: the size it takes).
name: the file's name in the package; display_name: its name on the console (UTF-16, may be NULL) */
size_t h3pkg_write(
	uint8_t const *file,
	size_t file_size,
	char const *name,
	uint16_t const *display_name,
	struct h3pkg_layout const *layout,
	uint8_t *out,
	size_t room);

/* SHA-1 (the package's block hashes) */
void h3pkg_sha1(
	void const *data,
	size_t size,
	uint8_t digest[20]);

#endif
