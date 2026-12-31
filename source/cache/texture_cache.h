/*
TEXTURE_CACHE.H

header included in hcex build.
*/

#ifndef __TEXTURE_CACHE_H
#define __TEXTURE_CACHE_H
#pragma once

/* ---------- constants */

/* ---------- macros */

/* ---------- structures */

struct bitmap_data;

/* ---------- prototypes/TEXTURE_CACHE.C */

void *_texture_cache_bitmap_get_hardware_format(
	struct bitmap_data *bitmap,
	boolean block,
	boolean load);
void *texture_cache_bitmap_load(
	struct bitmap_data *bitmap);
#ifdef HALO_CONSOLE_FAST_PATHS
/* port: _texture_cache_bitmap_get_hardware_format(bitmap, TRUE, TRUE) for
the render, from the bitmap's entry kept from its last ask where it can
(console_fast_paths.h CONSOLE_FAST_PATHS_TEXTURE_LOOKUP); verify: the cache's
own way too, compared (checked_same 1 or 0; -1 when not taken) */
void *texture_cache_bitmap_hardware_format_kept(
	struct bitmap_data *bitmap,
	int verify,
	int *checked_same);
#endif
void texture_cache_bitmap_delete(
	struct bitmap_data *bitmap);
void texture_cache_new(
	void);
void texture_cache_close(
	void);
void texture_cache_delete(
	void);
void texture_cache_open(
	void);
void texture_cache_idle(
	void);
void texture_cache_return_memory(
	void);
void texture_cache_flush(
	void);
void *texture_cache_steal_memory(
	long size);
void texture_cache_debug_render(
	void);
#ifdef HALO_XBOX_CONSOLE
/* port: the original Xbox's: the tag cache's memory a map leaves free, lent
to the texture cache until the map closes (cache_files.c), where that
memory ends (NULL: none lent), and the cache's memory in all (KB) */
void texture_cache_lend(
	void *start,
	long size);
void *texture_cache_lent_end(
	void);
long texture_cache_usable_kilobytes(
	void);
#endif

/* ---------- globals */

/* ---------- public code */

#endif // __TEXTURE_CACHE_H
