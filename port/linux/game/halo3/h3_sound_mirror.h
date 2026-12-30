/*
H3_SOUND_MIRROR.H

What Halo 3's sound reads of a level's map, kept apart from the map's tag
section so the map can be closed (h3_sound_mirror.c). h3_sound.c and
h3_sound1.c include this after h3_cache.h: their reads of the level's map
go through the mirror's calls, which pass them to h3_cache.c until the mirror
is made and answer from it after.
*/

#ifndef __H3_SOUND_MIRROR_H
#define __H3_SOUND_MIRROR_H

struct h3_cache;
struct h3_cache_tag;
struct h3_resource;

/* (h3_sound.c) the level's map opened for the sound: its reads noted from now
on; h3sm_level_end when the level's sound ends */
void h3sm_level_begin(struct h3_cache *cache);
void h3sm_level_end(void);
/* the mirror made from the reads noted, the tags' table and names, and the
data of the tags of the groups the sound reads (HALO_H3_SOUND_MIRROR_GROUPS):
its KB, -1 if not made. The map's cache may then be closed: reads of the
mirrored cache answer from the mirror */
long h3sm_freeze(void);
void h3sm_rebind(struct h3_cache *cache);
boolean h3sm_frozen(void);
/* the reads the mirror could not answer since it was made */
unsigned long h3sm_misses(void);

boolean h3sm_read(struct h3_cache *cache, unsigned long address, unsigned long size, void *out);
void const *h3sm_at(struct h3_cache *cache, unsigned long address, unsigned long size);
unsigned long h3sm_read32(struct h3_cache *cache, unsigned long address);
short h3sm_read16(struct h3_cache *cache, unsigned long address);
float h3sm_readf(struct h3_cache *cache, unsigned long address);
int h3sm_block(struct h3_cache *cache, unsigned long address, unsigned long element_size, long *count, unsigned long *elements);
long h3sm_reference(struct h3_cache *cache, unsigned long address);
long h3sm_tag_count(struct h3_cache const *cache);
int h3sm_tag_get(struct h3_cache const *cache, long index, struct h3_cache_tag *tag);
char const *h3sm_tag_name(struct h3_cache const *cache, long index);
long h3sm_find_tag(struct h3_cache const *cache, unsigned long group_tag, char const *name);
long h3sm_tag_from_datum(struct h3_cache const *cache, unsigned long datum);
char const *h3sm_string(struct h3_cache const *cache, unsigned long string_id);
int h3sm_resource_get(struct h3_cache *cache, long index, struct h3_resource *resource);

#ifndef H3_SOUND_MIRROR_UNIT
#define h3_cache_read h3sm_read
#define h3_cache_at h3sm_at
#define h3_cache_read32 h3sm_read32
#define h3_cache_read16 h3sm_read16
#define h3_cache_readf h3sm_readf
#define h3_cache_block h3sm_block
#define h3_cache_reference h3sm_reference
#define h3_cache_tag_count h3sm_tag_count
#define h3_cache_tag_get h3sm_tag_get
#define h3_cache_tag_name h3sm_tag_name
#define h3_cache_find_tag h3sm_find_tag
#define h3_cache_tag_from_datum h3sm_tag_from_datum
#define h3_cache_string h3sm_string
#define h3_cache_resource_get h3sm_resource_get
#endif

#endif
