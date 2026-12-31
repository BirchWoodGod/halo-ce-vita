/*
REACH_CACHE.H

Reach's MCC map files, as far as the shared readers need to know them
(header-only). Included only with configure.py --reach (HALO_REACH): without
it the readers are as they were. In that build, Reach's maps are read only
with HALO_REACH=1 too.

The format, measured on the player's own MCC files (read in place), with
the field names of Assembly's published ReachMCC plugins (XboxChaos: their
format facts only, no code):
- the header is Halo 3's: 0x4000 bytes, 'head', version 13, every field Halo
  3 has at the same place (content_map_header.h, h3_cache.c). It has no
  'foot': the four bytes at 0x3FFC are 0;
- a tag pointer is the address over four, less REACH_POINTER_BIAS: the
  address is (pointer << 2) + REACH_POINTER_BIAS;
- its maps have 17 string id sets, where Halo 3's have up to 16.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef REACH_CACHE_H
#define REACH_CACHE_H

#include <stdlib.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#define REACH_INLINE static inline
#elif defined(__GNUC__) || defined(__clang__)
#define REACH_INLINE static __inline__
#elif defined(_MSC_VER)
#define REACH_INLINE static __inline
#else
#define REACH_INLINE static
#endif

enum
{
	REACH_HEADER_SIZE = 0x4000,
	REACH_CACHE_VERSION = 13,
	REACH_FOOTER_OFFSET = 0x3FFC,
	REACH_POINTER_BIAS = 0x50000000,
	REACH_STRING_SET_MAXIMUM = 32,
};

/* whether Reach's maps are read: HALO_REACH=1 */
REACH_INLINE int reach_mode(void)
{
	const char *value = getenv("HALO_REACH");

	return value && value[0] == '1' && !value[1];
}

/* whether size bytes of a little-endian header are Reach's: 'head',
version 13, Halo 3's size and nothing at 0x3FFC (always 0 out of
reach_mode) */
REACH_INLINE int reach_header_is_reach(const unsigned char *header, size_t size)
{
	unsigned long signature, version, foot;

	if (!reach_mode() || !header || size < REACH_HEADER_SIZE)
		return 0;
	signature = header[0] | (header[1] << 8) | ((unsigned long)header[2] << 16) | ((unsigned long)header[3] << 24);
	version = header[4] | (header[5] << 8) | ((unsigned long)header[6] << 16) | ((unsigned long)header[7] << 24);
	foot = header[REACH_FOOTER_OFFSET] | header[REACH_FOOTER_OFFSET + 1] | header[REACH_FOOTER_OFFSET + 2] |
		header[REACH_FOOTER_OFFSET + 3];

	return signature == 0x68656164UL && version == REACH_CACHE_VERSION && !foot;
}

#endif
