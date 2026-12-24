/*
CACHE_FILES.H

header included in hcex build.
*/

#ifndef __CACHE_FILES_H
#define __CACHE_FILES_H
#pragma once

/* ---------- headers */

#include "real_math.h"

/* ---------- constants */

enum cached_map_file_precache_state
{
	_cached_map_file_in_progress,
	_cached_map_file_success,
	_cached_map_file_failed,
	NUMBER_OF_CACHED_MAP_FILE_PRECACHE_STATES,
};

/* port: what a read's completion flag is set to when the read failed or came
up short (cache_file_read): not FALSE, so whatever waits on it stops
waiting, but not TRUE either, so a caller that checks can tell */
enum
{
	_cache_file_read_failed = 2,
};

/* ---------- macros */

/* ---------- structures */

struct tag_block;
struct tag_data;
struct tag_reference;
struct bitmap_data;
struct cache_file_header;
struct cache_file_tag_header;
struct cache_file_structure_bsp_header;

struct tag_iterator
{
	byte reserved0[4];
	/* port: a long, as the tags' count is (a short wrapped on a count past
	0x7FFF, and the walk never ended); the struct keeps its size */
	long absolute_index;
	byte reserved8[8];
	long group_tag;
};

/* ---------- prototypes/CACHE_FILES.C */

void *cache_files_tag_cache(
	unsigned long *size);

const char *cache_files_map_directory(
	void);

boolean cache_file_header_verify(
	struct cache_file_header *header,
	char const *scenario_name,
	boolean fatal);
boolean cache_files_give_time_to_precache(
	char const *map_name);
char const *cache_file_loaded_map_name(
	void);
void const *cache_file_loaded_header(
	void);
char const *cache_files_build_region(
	char const *build);
unsigned long cache_files_build_tag_cache_size(
	char const *build);
char const *cache_files_multiplayer_region(
	char build[0x20]);
boolean cache_files_map_plays_multiplayer(
	char const *map_name,
	char build[0x20]);
boolean cache_files_map_needs_delta(
	char const *map_name);
void cache_files_show_multiplayer_unavailable(
	char const *map_name,
	char const *build);
boolean cache_files_map_host_refused(
	char const *map_name,
	char *message,
	long size);
unsigned long cache_files_map_version(
	char const *map_name);

/* port: whether the loaded map is a Custom Edition or HaloMD map, whose
tags Halo PC's engine let be what the Xbox's asserts against; FALSE in a
build without them */
#ifdef HALO_CUSTOM_EDITION
boolean cache_file_tags_are_ce(void);
#define CACHE_FILE_TAGS_ARE_CE() cache_file_tags_are_ce()
/* port: the loaded Custom Edition map's own tags, as its file has them
(the game adds its menus' after them): 0 for another map */
long cache_file_ce_own_tag_count(void);
#else
#define CACHE_FILE_TAGS_ARE_CE() FALSE
#endif
unsigned long cache_files_map_choose(
	char *map_name,
	long size);
boolean cache_files_map_present(
	char const *map_name,
	unsigned long version);
boolean cache_files_map_installed(
	char const *map_name);

unsigned long cache_files_get_checksum(
	void);
unsigned long tag_groups_checksum(
	void);
void cache_files_enable_writes(
	void);
void cache_files_disable_writes(
	void);
void scenario_structure_bsp_unload(
	struct scenario_structure_bsp_reference *reference);
void scenario_tags_unload(
	void);
long scenario_tags_load(
	char const *scenario_name);
boolean scenario_structure_bsp_load(
	struct scenario_structure_bsp_reference *reference);
void tag_files_close(
	void);
void tag_files_open(
	void);
boolean tag_block_resize(
	struct tag_block *block,
	long count);
boolean tag_data_resize(
	struct tag_data *data,
	long size);
long tag_block_add_element(
	struct tag_block *block);
void tag_block_delete_element(
	struct tag_block *block,
	long element_index);
long tag_load(
	long group_tag,
	char const *name,
	unsigned long flags);
void tag_unload(
	long tag_index);
void tag_file_get_path(
	long group_tag,
	char const *name,
	char *path);
void tag_reference_set(
	struct tag_reference *reference,
	unsigned long group_tag,
	char const *name);
void tag_iterator_new(
	struct tag_iterator *iterator,
	long group_tag);
long tag_iterator_next(
	struct tag_iterator *iterator);

/* ---------- prototypes/CACHE_FILES_WINDOWS.C */

void tags_header_register_vertex_and_index_buffers(
	struct cache_file_tag_header *header);
void tags_header_deregister_vertex_and_index_buffers(
	struct cache_file_tag_header *header);
void structure_bsp_header_register_vertex_buffers(
	struct cache_file_structure_bsp_header *header);
void structure_bsp_header_deregister_vertex_buffers(
	struct cache_file_structure_bsp_header *header);
void cache_files_initialize(
	void);
void cache_files_dispose(
	void);
void cache_files_precache_set_priority(
	boolean blocking);

boolean cache_files_precache_in_progress(
	void);

boolean cache_files_precache_is_copying_map(
	char const *map_name);
boolean cache_files_precache_map_loaded(
	char const *map_name);

short cache_files_precache_map_status(
	real *progress);

void cache_files_precache_map_end(
	void);
void cache_files_precache_map_queue_end(
	void);
/* port: a failed copy ended, its slot left empty (cache_files_windows.c) */
void cache_files_precache_map_abandon(
	void);

boolean cache_files_precache_map_begin(
	char const *map_name,
	boolean copy_map);
/* port: the error for a map that could not be precached (cache_files_windows.c) */
void cache_files_display_map_error(
	char const *map_name);
/* port: whether a map can be loaded, asked before the game it would end is
left (cache_files_windows.c); the reason it can't is logged, and a Custom
Edition map's refusal is written to reason (when it has one) */
boolean cache_files_map_loadable(
	char const *map_name,
	char *reason,
	long reason_size);

void cache_file_promote_read(
	short request_index);
void cache_file_block_until_not_busy(
	void);
void cache_file_close(
	void);
boolean cache_file_open(
	char const *scenario_name,
	struct cache_file_header *header);
short cache_file_read(
	long tag_index,
	long offset,
	long size,
	void *buffer,
	boolean *completion_flag_reference,
	boolean blocking);

/* port: a read's completion flag is set on the cache thread and read on the
game's. On a CPU that orders memory loosely (the PowerPC consoles, ARM) the
flag could be seen set before the data the read put in the buffer: the
thread that sets it makes its data visible first (CACHE_FILE_READ_PUBLISH),
and one that sees it set reads the data after (CACHE_FILE_READ_SEEN). On
x86 both are only the compiler's barriers. */
#if defined(__GNUC__) || defined(__clang__)
#define CACHE_FILE_READ_PUBLISH() __atomic_thread_fence(__ATOMIC_RELEASE)
#define CACHE_FILE_READ_SEEN() __atomic_thread_fence(__ATOMIC_ACQUIRE)
#else
#define CACHE_FILE_READ_PUBLISH() ((void)0)
#define CACHE_FILE_READ_SEEN() ((void)0)
#endif

unsigned long tag_get_group_tag(long tag_index);

/* ---------- prototypes/XBOX_TEXTURE_CACHE.C */

void texture_cache_bitmap_new(
	long bitmap_group_index,
	struct bitmap_data *bitmap);

/* ---------- globals */

/* ---------- public code */

#endif // __CACHE_FILES_H
