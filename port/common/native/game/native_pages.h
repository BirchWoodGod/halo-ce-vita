/*
NATIVE_PAGES.H

A compressed file's bytes inflated where they are first read, for a title's
native tag reader (native_tags.h). Some maps keep their tag section
compressed in pieces (MCC's Halo 2: the whole file after its header, in
deflate chunks of 256 KB). Such a file cannot be mapped in place, so its
inflated image lives in one range of memory of its own, reserved at once and
filled a page at a time: a page is inflated the first time a read touches
it and kept until the end. A pointer into the image stays good for the
image's life, as a mapped file's would.

The title says what the pages are (where each one's bytes are in the file,
stored or deflated, and where they go in the image); the compressed bytes
are read in place from a native_file_map. Pages the reads never touch are
never inflated and never take memory (the range is reserved, not filled).

Reads may come from any thread: a page is inflated under a lock, and once
it is ready it is read without one.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __NATIVE_PAGES_H
#define __NATIVE_PAGES_H

#include "cseries.h"
#include "native_tags.h"

/* ---------- constants */

enum
{
	/* the page's bytes are in the file as they are */
	NATIVE_PAGE_STORED = 0,
	/* a raw deflate stream (no zlib header: the title skips any) */
	NATIVE_PAGE_DEFLATE,
};

/* ---------- structures */

struct native_page
{
	unsigned long long source;      /* (in the file map) */
	unsigned long long source_size;
	unsigned long long image;       /* (in the image) */
	unsigned long long image_size;
	unsigned char kind;
};

struct native_pages
{
	unsigned char *image;
	unsigned long long image_size;
	struct native_file_map const *file;
	long count;
	struct native_page *pages;
	unsigned char *ready;
	/* (what was given: its own memory - FALSE: the caller's) */
	boolean own_image;
	boolean image_mapped;
	void *lock;
	/* (the log and the tests) what has been inflated so far */
	long pages_inflated;
	unsigned long long bytes_inflated;
	boolean failed;
};

/* ---------- prototypes/NATIVE_PAGES.C */

/* an image of image_size bytes over count pages of file (none set yet); the
image's memory the caller's (image) or, if NULL, reserved here (zero where
no page is). FALSE: no memory */
boolean native_pages_begin(
	struct native_pages *pages,
	struct native_file_map const *file,
	unsigned char *image,
	unsigned long long image_size,
	long count);
void native_pages_end(
	struct native_pages *pages);

/* page index: its kind, its bytes in the file, where it goes. Pages are set
in the image's order, none over another. FALSE: not in the file or the image */
boolean native_pages_set(
	struct native_pages *pages,
	long index,
	unsigned char kind,
	unsigned long long source,
	unsigned long long source_size,
	unsigned long long image,
	unsigned long long image_size);

/* size bytes of the image at offset, every page under them inflated (NULL:
not all in the image, or a page would not inflate) */
unsigned char const *native_pages_read(
	struct native_pages *pages,
	unsigned long long offset,
	unsigned long long size);
/* (a title's own words written over its image as it opens: the pages
inflated first, so they are never inflated over them again) */
unsigned char *native_pages_write(
	struct native_pages *pages,
	unsigned long long offset,
	unsigned long long size);

/* reserved image memory of size bytes, zero, filled where touched (NULL:
none); let go by native_pages_image_free with the same size */
unsigned char *native_pages_image_reserve(
	unsigned long long size,
	boolean *mapped);
void native_pages_image_free(
	unsigned char *image,
	unsigned long long size,
	boolean mapped);

#endif
