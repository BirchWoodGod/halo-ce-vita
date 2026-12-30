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
- A custom map (an MCC Workshop item's, or any map that isn't the title's
  stock one) sets the identity's top bit (DELTA_CONTENT_CUSTOM), and its whole
  identity rides in the record's map name, bytes 64 to 127 past the name
  (delta_content_custom_pack): its Workshop item, ModVersion, and a SHA-256
  over the whole .map file and the package's metadata.
  delta_content_custom_check compares it. A game on a custom map is never
  joined unchecked: a host that sends 0, or no custom identity, is refused.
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

/* a custom map's identity (its files' kind in bits 28 to 30 below it) */
#define DELTA_CONTENT_CUSTOM 0x80000000ul

/* a custom map's whole identity in the record's map name (128 bytes): the
name ends before byte 64, and these 64 bytes follow it */
enum
{
	DELTA_CONTENT_CUSTOM_OFFSET = 64,
	DELTA_CONTENT_CUSTOM_SIZE = 64,
	/* (its layout's version, the third byte after "CM") */
	DELTA_CONTENT_CUSTOM_LAYOUT = 1,
	DELTA_CONTENT_CUSTOM_DIGEST_SIZE = 32,
};

struct delta_content_custom
{
	/* 2 (Halo 2) or 3 (Halo 3) */
	int title;
	/* the package's Workshop item, 0 for a map with none */
	unsigned long long workshop_id;
	/* its ModVersion: major, minor, patch (0 for a map with no package) */
	unsigned short version[3];
	/* SHA-256 over the .map file and the package's metadata (mcc_custom_map_digest) */
	unsigned char digest[DELTA_CONTENT_CUSTOM_DIGEST_SIZE];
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
	/* (custom maps, delta_content_custom_check) a game on a custom map whose
	host sent no custom identity (0, or an older build's): never joined */
	DELTA_CONTENT_CUSTOM_UNCHECKED,
	/* the host's map is custom and this machine's of its name stock, or the
	reverse */
	DELTA_CONTENT_CUSTOM_STOCK,
	/* another Workshop item (or a custom map with none) of the same name */
	DELTA_CONTENT_CUSTOM_OTHER_ITEM,
	/* the same item, another ModVersion */
	DELTA_CONTENT_CUSTOM_OTHER_VERSION,
	/* the same item and version, other bytes */
	DELTA_CONTENT_CUSTOM_OTHER_COPY,
};

/* a map identity made of its parts (0 for a kind that is not one) */
unsigned long delta_content_identity(unsigned long kind, unsigned long map_bits, unsigned long shared_bits);
/* the host's identity for its map (host: the game record's map version)
against this machine's (mine: 0 not known), for a game of title */
int delta_content_check(int title, unsigned long host, unsigned long mine);
/* whether a verdict keeps the player out */
int delta_content_refused(int verdict);
/* whether a verdict of the other kind of files (DELTA_CONTENT_OTHER_FILES)
lets the player in all the same: Halo 2's Xbox and MCC files, or Halo 3's
Xbox 360 and MCC files, of a map measured to play the same on both (map_file: the map's file name, as
"lockout"), whose tags the game's messages name by name (Project Ark's
h2_tag_map.c). The level's play is checked again once it is loaded */
int delta_content_other_set_playable(int title, unsigned long host, unsigned long mine, const char *map_file);
/* the line the player reads for a verdict that keeps them out ("This
server uses MCC's Halo 2 files. Yours are the Xbox files."), the map's
name as shown (map_title) for another version of it: its length, 0 for a
verdict that keeps no one out */
int delta_content_refusal(int title, int verdict, unsigned long host, unsigned long mine, const char *map_title,
	char *text, int size);

/* a custom map's identity (custom) into the record's map name (name, 128
bytes; the name itself ends before DELTA_CONTENT_CUSTOM_OFFSET): bytes 64 to
127 cleared, then "CM", the layout, the title, the Workshop item (8 bytes),
the ModVersion (3 x 2 bytes), 2 zeros and the digest (32), every number
little-endian, zeros after. 0 (and nothing written) for a name too long or
no identity (custom NULL: the tail only cleared) */
int delta_content_custom_pack(char *name, const struct delta_content_custom *custom);
/* the identity packed in a record's map name (128 bytes): 1 and custom, or 0
for none */
int delta_content_custom_unpack(const char *name, struct delta_content_custom *custom);
/* a game on a custom map: the host's identity (host: its map version;
host_custom: what its map name carried, NULL for none) against this
machine's (mine, its map version; mine_custom: NULL when its map of that
name is stock). Every other check (delta_content_check) is for stock maps */
int delta_content_custom_check(int title, unsigned long host, const struct delta_content_custom *host_custom,
	unsigned long mine, const struct delta_content_custom *mine_custom);
/* the line for a custom check's verdict that keeps the player out
(map_title: the map's name as shown), its length; 0 for any other */
int delta_content_custom_refusal(int title, int verdict, unsigned long host,
	const struct delta_content_custom *host_custom, unsigned long mine, const struct delta_content_custom *mine_custom,
	const char *map_title, char *text, int size);

/* not yet: a title's map sets (the maps a playlist needs, each party
member's status for them); NOT_YET */
int delta_content_map_sets(int title, const char *playlist, char *has, int size);

#endif
