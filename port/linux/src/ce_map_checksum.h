/*
CE_MAP_CHECKSUM.H

A Custom Edition map's checksum, as Custom Edition 1.0.10 works it out: a
CRC32 over each of the scenario's structure BSPs (in its list's order),
the model data and the tag data, inverted. A server answers its join's
challenge with it (ce_join.c), so both sides must have the same file. A
clean map's header holds the same number; a map changed after it was
built does not, which is why it is worked out and not taken from there.

Which parts are covered was learned from Invader's map CRC (Snowy Mouse
and the Invader contributors, GPL-3.0), checked against our captures of
Custom Edition's server (bloodgulch 0x7B309554). Our own code.

The map is anyone's (downloaded maps too): every offset is checked against
the file's size before it is read.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef CE_MAP_CHECKSUM_H
#define CE_MAP_CHECKSUM_H

enum
{
	/* the result's kind */
	CE_MAP_CHECKSUM_NONE = 0,
	/* worked out from the map's parts */
	CE_MAP_CHECKSUM_COMPUTED = 1,
	/* the parts couldn't be followed (a protected map): its header's */
	CE_MAP_CHECKSUM_HEADER = 2,
};

/* reads length bytes at offset into out: 1, else 0 */
typedef int (*ce_map_read_function)(void *context, unsigned long offset, void *out, unsigned long length);

/* the map's checksum (a Custom Edition cache file, engine 609, of size
bytes): its kind (CE_MAP_CHECKSUM_NONE when it is not one) */
int ce_map_checksum(ce_map_read_function read, void *context, unsigned long size, unsigned int *checksum);
/* the same from memory */
int ce_map_checksum_memory(const unsigned char *data, unsigned long size, unsigned int *checksum);
/* the same from a file */
int ce_map_checksum_file(const char *path, unsigned int *checksum);
/* a CRC32 (zlib's) continued over more bytes, from 0 */
unsigned int ce_map_crc32(unsigned int crc, const unsigned char *data, unsigned long length);

#endif
