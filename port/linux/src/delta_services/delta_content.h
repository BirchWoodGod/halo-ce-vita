/*
DELTA_CONTENT.H

Service 4, content checks: before a join, whether this machine has the
host's content for the game's title, and the one line the player reads
when it doesn't.

- Halo 2 and Halo 3 (Project Ark): the host sends its map's identity in the
  game record's map version (halo2_mode_map_identity: which files, the
  Xbox's, MCC's or the Xbox 360's, in the top 4 bits, then 16 bits of the
  map file's digest and 12 of shared.map's). delta_content_check compares
  it with this machine's; a host that sends 0 is checked for nothing.
- Halo CE: its joins check the map their own way (the map's name and
  checksum, ce_join.c, map downloads), unchanged: NOT_CHECKED here.

Per-title map sets (a playlist's maps, a party's map status) are next.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef DELTA_CONTENT_H
#define DELTA_CONTENT_H

/* a map identity's parts (Project Ark's) */
enum
{
	DELTA_CONTENT_KIND_SHIFT = 28,
	DELTA_CONTENT_KIND_XBOX = 1,
	DELTA_CONTENT_KIND_MCC = 2,
	DELTA_CONTENT_KIND_XBOX360 = 3,
	DELTA_CONTENT_MAP_SHIFT = 12,
	DELTA_CONTENT_MAP_MASK = 0xFFFF,
	DELTA_CONTENT_SHARED_MASK = 0xFFF,
};

/* what a check came to */
enum
{
	/* the same files: join */
	DELTA_CONTENT_SAME = 0,
	/* nothing to check (an older host, a title checked elsewhere, or this
	machine's identity not known): join, as before */
	DELTA_CONTENT_NOT_CHECKED,
	/* the other kind of files (MCC's and the Xbox's) */
	DELTA_CONTENT_OTHER_FILES,
	/* another version of the map */
	DELTA_CONTENT_OTHER_MAP,
	/* another version of shared.map */
	DELTA_CONTENT_OTHER_SHARED,
};

/* a map identity made of its parts (0 for a kind that is not one) */
unsigned long delta_content_identity(unsigned long kind, unsigned long map_bits, unsigned long shared_bits);
/* the host's identity for its map (host: the game record's map version)
against this machine's (mine: 0 not known), for a game of title */
int delta_content_check(int title, unsigned long host, unsigned long mine);
/* whether a verdict keeps the player out */
int delta_content_refused(int verdict);
/* whether a verdict of the other kind of files (DELTA_CONTENT_OTHER_FILES)
lets the player in all the same: Halo 2's Xbox and MCC files of a map
measured to play the same on both (map_file: the map's file name, as
"lockout"), whose tags the game's messages name by name (Project Ark's
h2_tag_map.c). The level's play is checked again once it is loaded */
int delta_content_other_set_playable(int title, unsigned long host, unsigned long mine, const char *map_file);
/* the line the player reads for a verdict that keeps them out ("This
server uses MCC's Halo 2 files. Yours are the Xbox files."), the map's
name as shown (map_title) for another version of it: its length, 0 for a
verdict that keeps no one out */
int delta_content_refusal(int title, int verdict, unsigned long host, unsigned long mine, const char *map_title,
	char *text, int size);

/* not yet: a title's map sets (the maps a playlist needs, each party
member's status for them); NOT_YET */
int delta_content_map_sets(int title, const char *playlist, char *has, int size);

#endif
