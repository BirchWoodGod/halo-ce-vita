/*
OPENSAUCE_MOD_SETS.H

An OpenSauce map's mod data set (port/common/modes/opensauce/game/opensauce_mod_sets.c): the
bitmaps, sounds and loc files its OpenSauce header names, which OpenSauce
reads in place of Custom Edition's own (data_files\<set>-bitmaps.map and so
on). The game reads no set's files: a map that names one plays with the
resource maps it reads for every Custom Edition map, but only if every
resource it takes from them is the one it was built with there. A set made
with OpenSauce's tools starts as a copy of the stock files (its resources
keep their indexes; new ones go after), and the maps found with one take
nothing past them. Any other is refused, and said: "This map needs its <set>
data files."

The answer comes from the map's file (its header, which Delta Peer's MAP hash
covers) and the resource maps alone, never from whether a set's files are
there, so two machines with the same files can't disagree about it.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef OPENSAUCE_MOD_SETS_H
#define OPENSAUCE_MOD_SETS_H

#include "opensauce_maps.h"

enum
{
	/* a set's name in OpenSauce's header (a tag string at +0x40: 31
	characters and its terminator), and the bytes of the header read for it */
	OPENSAUCE_MOD_SET_NAME_OFFSET = 0x40,
	OPENSAUCE_MOD_SET_NAME_SIZE = 32,
	OPENSAUCE_MOD_SET_HEADER_SIZE = OPENSAUCE_MOD_SET_NAME_OFFSET + OPENSAUCE_MOD_SET_NAME_SIZE,
};

/* what a header's set name is (opensauce_mod_set_name) */
enum
{
	/* empty: OpenSauce reads the stock files for it */
	_opensauce_mod_set_unnamed,
	/* letters, digits, '_' and '-', 1 to 31 of them */
	_opensauce_mod_set_named,
	/* anything else (no terminator, other characters): refused */
	_opensauce_mod_set_invalid,
};

#ifdef OPENSAUCE_MAPS

/* a Custom Edition map's checks start (ce_map_checks.c): no set, until its
header names one */
void opensauce_mod_set_check_started(char const *map_name);

/* the header of the map being checked asks for a mod data set (its flag bit
1): its OpenSauce header's bytes. FALSE, logged, if its name can't be one */
boolean opensauce_mod_set_header(unsigned char const *yelo, unsigned long size);

/* whether the map being checked asks for a set and its name can be one
(opensauce_maps_accepts_header: its flag bit 1) */
boolean opensauce_mod_set_accepted(void);

/* the checks end: passed, the map is the one opened (cache_files_windows.c),
and its set the one its load reads with; the one line said for it. Refused,
the map opened before keeps its own */
void opensauce_mod_set_check_done(boolean passed);

/* the set whose resources must be the resource maps' own (ce_resources.c):
the map being checked's, else the map opened's; NULL for a map that names
none. "" for one that asks for a set and names none */
char const *opensauce_mod_set_stock(void);

#else

static __inline void opensauce_mod_set_check_started(char const *map_name) { (void)map_name; }
static __inline boolean opensauce_mod_set_header(unsigned char const *yelo, unsigned long size)
{
	(void)yelo;
	(void)size;
	return FALSE;
}
static __inline boolean opensauce_mod_set_accepted(void) { return FALSE; }
static __inline void opensauce_mod_set_check_done(boolean passed) { (void)passed; }
static __inline char const *opensauce_mod_set_stock(void) { return NULL; }

#endif

#endif
