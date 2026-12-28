/*
H2_LEVEL_KEEP.H

A dedicated server's built levels kept for reuse (h2_level_keep.c).

A Halo 2 or Halo 3 level is made from the original map each time it loads
(h2_level.c, h3_level.c: the direct level). For one map and one build the
result is always the same, and a server's maps never change, so a server
makes each level once and keeps it: in a file of its own data folder
(level-keep/), else in memory for the run. The next load of that level
takes the kept one and makes nothing.

What a kept level is made from is its key: the map's files, the kit, the
game's build, every builder's version and the settings the makers read. A
key that differs, or a kept file that is damaged or cut short, is passed
over and the level is made again and kept again.

Dedicated servers only (h2_map_source_headless): a player's machine makes
its levels as before. HALO_LEVEL_KEEP=0 turns it off; HALO_LEVEL_KEEP_DISK=0
keeps levels in memory only.
*/

#ifndef H2_LEVEL_KEEP_H
#define H2_LEVEL_KEEP_H

/* ---------- constants */

enum
{
	H2_LEVEL_KEEP_KEY_SIZE = 32,
	H2_LEVEL_KEEP_WORDS_MAXIMUM = 32,
	H2_LEVEL_KEEP_FILES_MAXIMUM = 12,
	/* (a kept level's format: a change of it makes every kept level again) */
	H2_LEVEL_KEEP_FORMAT = 1
};

/* a kept level's parts (their ids: four letters) */
#define H2_LEVEL_KEEP_PART(a, b, c, d) \
	((unsigned long)(a) << 24 | (unsigned long)(b) << 16 | (unsigned long)(c) << 8 | (unsigned long)(d))

/* ---------- structures */

/* what a level is made from: two levels with the same inputs are the same */
struct h2_level_keep_inputs
{
	int game;                       /* 2 or 3 */
	char name[64];                  /* the level's file name, lower case */
	unsigned long room;             /* the tag cache's room it was made in */
	unsigned long long link;        /* the tag cache's address its tags are linked at */
	/* the builders' versions and the settings they read */
	unsigned long words[H2_LEVEL_KEEP_WORDS_MAXIMUM];
	int word_count;
	/* the files the make reads: each one's name and digest (its size and
	ends, as a map's identity is; all zeros when there is no such file) */
	char file_names[H2_LEVEL_KEEP_FILES_MAXIMUM][32];
	unsigned char files[H2_LEVEL_KEEP_FILES_MAXIMUM][H2_LEVEL_KEEP_KEY_SIZE];
	int file_count;
	unsigned char kit[H2_LEVEL_KEEP_KEY_SIZE];      /* the kit pack's whole digest */
	unsigned char build[H2_LEVEL_KEEP_KEY_SIZE];    /* this game's executable's */
	unsigned char settings[H2_LEVEL_KEEP_KEY_SIZE]; /* the makers' environment settings' */
};

/* a kept level as it is written: its parts one after another */
struct h2_level_keep_writer
{
	unsigned char *bytes;
	unsigned long long size, capacity;
	unsigned long long part_start;  /* (the open part's header's place) */
	int failed;
};

/* a kept level as it is read */
struct h2_level_keep_reader
{
	unsigned char const *bytes;
	unsigned long long size;
};

/* ---------- prototypes (h2_level_keep.c) */

/* whether this machine keeps its levels: a dedicated server's */
int h2_level_keep_on(void);

/* a level's key from what it is made from */
void h2_level_keep_key(struct h2_level_keep_inputs const *inputs, unsigned char key[H2_LEVEL_KEEP_KEY_SIZE]);

/* whether size bytes are a whole, undamaged kept level of this key */
int h2_level_keep_record_check(unsigned char const *bytes, unsigned long long size,
	unsigned char const key[H2_LEVEL_KEEP_KEY_SIZE]);

/* (the makers' keep hooks) a part written whole, or opened, added to and closed */
int h2_level_keep_part(struct h2_level_keep_writer *writer, unsigned long id, void const *data, unsigned long long size);
int h2_level_keep_part_open(struct h2_level_keep_writer *writer, unsigned long id);
int h2_level_keep_part_add(struct h2_level_keep_writer *writer, void const *data, unsigned long long size);
int h2_level_keep_part_close(struct h2_level_keep_writer *writer);
/* a part's bytes and size, NULL if the kept level has none */
void const *h2_level_keep_part_find(struct h2_level_keep_reader const *reader, unsigned long id, unsigned long long *size);

/* (halo2_mode.c, a level to be made) the kept one put in place of a make: TRUE
if it was (the tags in the tag cache, the header in header) */
int h2_level_keep_take(int game, char const *name, unsigned char *tags, unsigned long room, void *header);
/* (halo2_mode.c, a level made) kept for its next load; written is how far
its make wrote in the tag cache */
void h2_level_keep_put(int game, char const *name, unsigned char const *tags, unsigned long room, void const *header,
	unsigned long written);

/* (a test's, HALO_LEVEL_KEEP_AUDIT: tools/level_keep_audit.py) the program's
writable memory after a level load, written to that folder */
void h2_level_keep_audit(char const *map_name);

/* ---------- the makers' hooks (h2_level.c, h3_level.c) */

/* the folder the level's map is made from, the address tags are linked at
and the words its make depends on (their count; 0 if it cannot be kept) */
int h2_level_direct_keep_inputs(char const *name, unsigned char const *tags, char *maps_directory,
	unsigned long maps_directory_size, unsigned long long *link, unsigned long *words, int words_room);
/* the direct level just made, written to a kept level (its tags too: written
bytes of them at tags); FALSE if it cannot be kept */
int h2_level_direct_keep_save(struct h2_level_keep_writer *writer, unsigned char const *tags, unsigned long written);
/* a kept level put in place as the direct level of name: its tags at tags, its header in header */
int h2_level_direct_keep_load(struct h2_level_keep_reader const *reader, char const *name, unsigned char *tags,
	unsigned long room, void *header);
int h3_level_direct_keep_inputs(char const *name, unsigned char const *tags, char *maps_directory,
	unsigned long maps_directory_size, unsigned long long *link, unsigned long *words, int words_room);
int h3_level_direct_keep_save(struct h2_level_keep_writer *writer, unsigned char const *tags, unsigned long written);
int h3_level_direct_keep_load(struct h2_level_keep_reader const *reader, char const *name, unsigned char *tags,
	unsigned long room, void *header);

#endif
