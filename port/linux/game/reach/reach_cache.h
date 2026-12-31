/*
REACH_CACHE.H

Reach's MCC map files, as far as the shared readers need to know them
(header-only). Included only with configure.py --reach (HALO_REACH): without
it the readers are as they were. In that build, Reach's maps are read only
with HALO_REACH=1 too.

The format, measured on the player's own MCC files (read in place), with
the field names of Assembly's published ReachMCC plugins (XboxChaos: their
format facts only, no code):
- the header is 0xA000 bytes: 'head', version 13, 'foot' at 0x9FFC (the
  game's own check, retail MCC haloreach.dll +0xCDB2C, wants both and reads
  0xA000 bytes). Its first 0x4000 bytes hold every field Halo 3's header has,
  at the same places (content_map_header.h, h3_cache.c), and the four bytes
  where Halo 3's 'foot' is, 0x3FFC, are 0;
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
	REACH_HEADER_SIZE = 0xA000,
	REACH_CACHE_VERSION = 13,
	REACH_FOOTER_OFFSET = 0x9FFC,
	/* (where Halo 3's 'foot' is, and Halo 3's header's size: what Halo 3's readers read) */
	REACH_HALO3_FOOTER_OFFSET = 0x3FFC,
	REACH_HALO3_HEADER_SIZE = 0x4000,
	REACH_POINTER_BIAS = 0x50000000,
	REACH_STRING_SET_MAXIMUM = 32,
};

/* whether Reach's maps are read: HALO_REACH=1 */
REACH_INLINE int reach_mode(void)
{
	const char *value = getenv("HALO_REACH");

	return value && value[0] == '1' && !value[1];
}

REACH_INLINE unsigned long reach_u32le(const unsigned char *at)
{
	return at[0] | (at[1] << 8) | ((unsigned long)at[2] << 16) | ((unsigned long)at[3] << 24);
}

/* whether size bytes of a little-endian header are Reach's (always 0 out
of reach_mode): 'head', version 13 and nothing at 0x3FFC; and 'foot' at
0x9FFC where size reaches it (Halo 3's readers read 0x4000 bytes: they ask
reach_footer_is_reach of the four at 0x9FFC as well) */
REACH_INLINE int reach_header_is_reach(const unsigned char *header, size_t size)
{
	if (!reach_mode() || !header || size < REACH_HALO3_HEADER_SIZE)
		return 0;
	if (size >= REACH_HEADER_SIZE && reach_u32le(header + REACH_FOOTER_OFFSET) != 0x666F6F74UL)
		return 0;
	return reach_u32le(header) == 0x68656164UL && reach_u32le(header + 4) == REACH_CACHE_VERSION &&
		!reach_u32le(header + REACH_HALO3_FOOTER_OFFSET);
}

/* whether the four bytes at a header's 0x9FFC are Reach's 'foot' */
REACH_INLINE int reach_footer_is_reach(const unsigned char *foot)
{
	return reach_u32le(foot) == 0x666F6F74UL;
}

#endif
