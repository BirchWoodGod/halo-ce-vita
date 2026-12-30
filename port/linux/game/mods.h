/*
MODS.H

The mods' tags played over a map's (mods.c), and the files they come from
(port/common/content/host/port_mods.c).
*/

#ifndef __MODS_H
#define __MODS_H
#pragma once

/* ---------- headers */

#include "cseries.h"

/* ---------- constants */

/* a tag file's header (Halo PC's, big-endian, as the Halo Editing Kit and
Invader write it): its group, its header's size, its group's version and
its signature, then its tag's root */
#define MOD_TAG_FILE_HEADER_SIZE 0x40
#define MOD_TAG_FILE_GROUP_OFFSET 0x24
#define MOD_TAG_FILE_HEADER_SIZE_OFFSET 0x2C
#define MOD_TAG_FILE_VERSION_OFFSET 0x38
#define MOD_TAG_FILE_SIGNATURE_OFFSET 0x3C

/* the largest tag file read whole (the largest of Halo PC's sounds is a few
MB; a bitmap's pixels are read as they are drawn) */
#define MAXIMUM_MOD_TAG_FILE_SIZE (64UL * 1024 * 1024)

/* ---------- structures */

struct sound_permutation;
struct vertex_buffer;

/* ---------- prototypes/PORT_MODS.C (the platform layer's: port_mods.h) */

long port_mods_scan(void);
unsigned long port_mods_scans(void);
long port_mods_played(void);
long port_mods_file_find(char const *tag_file, char const *map_name);
int port_mods_file_stamp(long file, unsigned long *size, unsigned long stamp[2]);
int port_mods_file_read(long file, unsigned long offset, void *buffer, unsigned long size);
long port_mods_file_order(long file);
char const *port_mods_file_mod(long file);
char const *port_mods_file_path(long file);
long port_mods_count(void);
long port_mods_at(long position);
char const *port_mods_folder(long index);
int port_mods_describe(long index, char *text, unsigned long size, char const *map_name);

/* ---------- prototypes/MODS.C */

/* the game's (cache_files.c, scenario_tags_load and scenario_tags_unload) */
void mods_tags_loaded(char const *map_name);
void mods_tags_unloaded(void);
/* the console's (hs.c) */
void mods_reload(void);
void mods_enable(boolean enabled);
void mods_list(void);
/* the Mods menu's (menu_functions.c): the mods played again as it left them */
void mods_apply(void);
/* for each group's: whether its update is the console's, to say what it did
there */
boolean mods_say(void);

/* for each group's: a tag file's bytes */
unsigned long mods_read_be16(byte const *bytes);
unsigned long mods_read_be32(byte const *bytes);
short mods_read_short(byte const *bytes);
real mods_read_real(byte const *bytes);
boolean mods_in_file(unsigned long offset, unsigned long size, unsigned long file_size);
boolean mods_finite_real(real value);
/* whether the first bytes of a tag file are a header of the group's, of
its version */
boolean mods_tag_file_header_valid(byte const *file, unsigned long group_tag, short version);
/* the file of the mods played that is the tag `tag_index`'s with its
group's `extension` (".sound"), or NONE */
long mods_tag_file_find(long tag_index, char const *extension);
/* the whole file, in a buffer of the game's allocator (free() it); NULL
with *reason saying why not */
byte *mods_tag_file_read(long file, unsigned long *size, char const **reason);
/* what the mods' tags keep in memory, of all their groups: FALSE when
`size` more would be too much */
boolean mods_memory_take(unsigned long size);
void mods_memory_give(unsigned long size);
unsigned long mods_memory_left(void);
/* whether the map loaded's tags are loaded */
boolean mods_map_loaded(void);

/* ---------- prototypes/MOD_SOUNDS.C */

/* every one of a group's: the map's tags played from the mods' files (or,
remove_all, none); as the map loads (at_load) nothing plays yet, and
nothing is said at the console. How many of its tags the mods play */
long mod_sounds_update(boolean remove_all, boolean at_load);
void mod_sounds_tags_unloaded(void);
/* (sound_cache_start_loading_sound) whether a permutation is a mod's,
read at once into buffer */
boolean mod_sounds_read(struct sound_permutation const *permutation, void *buffer);

/* ---------- prototypes/MOD_HUD_PICTURES.C */

/* the map's HUD bitmaps a mod has a high-res picture of (name.hires.png),
found again (or, remove_all, none): how many */
long mod_hud_pictures_update(boolean remove_all);
/* (the platform layer's: port/linux/src/hud_hires.c) the mods' file of the
picture of the HUD bitmap whose pixels are at address (as the texture cache
has them) with this size, or NONE */
long mod_hud_picture_at(unsigned long address, long width, long height);

#endif
