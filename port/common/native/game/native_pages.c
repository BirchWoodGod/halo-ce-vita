/*
NATIVE_PAGES.C

A compressed file's bytes inflated where they are first read (native_pages.h).

The image is one reserved range (an anonymous mapping): the system gives a page of it memory only when it is written, so
an image of 50 MB whose reads touch 3 MB takes 3 MB. A page is found by a
binary search over the pages (set in the image's order), inflated by the
port's zlib (raw deflate) straight from the file map into its place, and
marked ready; a ready page is read without the lock.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

/* ---------- headers */

#include "native_pages.h"
#include "../../../third_party/zlib/zlib_prefixed.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

/* (Windows, as native_tags.c: the game's units see the port's Win32
stand-ins, not the system's headers, so the image is the C heap's there for
now - calloc's large blocks are given pages as they are written too) */
#if defined(HALO_VITA) || defined(HALO_GXM_NULL) || defined(_WIN32)
#define NATIVE_PAGES_RESERVE 0
#else
#define NATIVE_PAGES_RESERVE 1
#include <sys/mman.h>
/* (the game's strict C may leave MAP_ANON undefined: glibc defines it only
for _DEFAULT_SOURCE or _GNU_SOURCE, as native_tags.c's madvise; it is 0x20 on
Linux, and the BSDs' and macOS's headers always define it) */
#if !defined(MAP_ANON) && defined(MAP_ANONYMOUS)
#define MAP_ANON MAP_ANONYMOUS
#endif
#if !defined(MAP_ANON) && defined(__linux__)
#define MAP_ANON 0x20
#endif
#endif

/* (host memory: the C library's, never the Xbox address space's heap) */
#undef malloc
#undef calloc
#undef realloc
#undef free

/* ---------- private code */

static boolean page_is_ready(
	struct native_pages const *pages,
	long index)
{
	return __atomic_load_n(&pages->ready[index], __ATOMIC_ACQUIRE) != 0;
}

/* the first page whose image ends past offset (count: none) */
static long page_find(
	struct native_pages const *pages,
	unsigned long long offset)
{
	long low = 0, high = pages->count;

	while (low < high)
	{
		long middle = low + (high - low) / 2;
		struct native_page const *page = &pages->pages[middle];

		if (page->image + page->image_size <= offset)
			low = middle + 1;
		else
			high = middle;
	}
	return low;
}

/* page index inflated into its place (the lock held) */
static boolean page_inflate(
	struct native_pages *pages,
	long index)
{
	struct native_page const *page = &pages->pages[index];
	unsigned char *out = pages->image + page->image;
	unsigned char const *in;

	if (page->source > pages->file->size || page->source_size > pages->file->size - page->source)
		return FALSE;
	in = pages->file->data + page->source;
	if (page->kind == NATIVE_PAGE_STORED)
	{
		if (page->source_size < page->image_size)
			return FALSE;
		memcpy(out, in, (size_t)page->image_size);
	}
	else
	{
		z_stream stream;
		int status;

		memset(&stream, 0, sizeof(stream));
		if (inflateInit2(&stream, -15) != Z_OK)
			return FALSE;
		stream.next_in = (Bytef *)in;
		stream.avail_in = (uInt)page->source_size;
		stream.next_out = out;
		stream.avail_out = (uInt)page->image_size;
		status = inflate(&stream, Z_FINISH);
		inflateEnd(&stream);
		/* (whole: the stream's end, or the page's room filled) */
		if (stream.total_out != page->image_size || (status != Z_STREAM_END && status != Z_BUF_ERROR && status != Z_OK))
			return FALSE;
	}
	pages->pages_inflated++;
	pages->bytes_inflated += page->image_size;
	return TRUE;
}

/* every page under offset..+size ready (FALSE: one would not inflate);
bytes no page covers are zero */
static boolean pages_ready(
	struct native_pages *pages,
	unsigned long long offset,
	unsigned long long size)
{
	long first = page_find(pages, offset), index;
	unsigned long long end = offset + (size ? size : 1);
	boolean ready = TRUE;

	for (index = first; ready && index < pages->count && pages->pages[index].image < end; index++)
		ready = page_is_ready(pages, index);
	if (ready)
		return TRUE;
	ready = TRUE;
	pthread_mutex_lock((pthread_mutex_t *)pages->lock);
	for (index = first; ready && index < pages->count && pages->pages[index].image < end; index++)
	{
		if (page_is_ready(pages, index))
			continue;
		if (!page_inflate(pages, index))
		{
			pages->failed = TRUE;
			ready = FALSE;
			break;
		}
		__atomic_store_n(&pages->ready[index], 1, __ATOMIC_RELEASE);
	}
	pthread_mutex_unlock((pthread_mutex_t *)pages->lock);
	return ready;
}

/* ---------- public code */

unsigned char *native_pages_image_reserve(
	unsigned long long size,
	boolean *mapped)
{
	*mapped = FALSE;
	if (!size || size > (unsigned long long)((size_t)-1) / 2)
		return NULL;
#if NATIVE_PAGES_RESERVE
	{
		int flags = MAP_PRIVATE | MAP_ANON;
		void *image;

#ifdef MAP_NORESERVE
		flags |= MAP_NORESERVE;
#endif
		image = mmap(NULL, (size_t)size, PROT_READ | PROT_WRITE, flags, -1, 0);
		if (image != MAP_FAILED)
		{
			*mapped = TRUE;
			return image;
		}
	}
#endif
	return calloc(1, (size_t)size);
}

void native_pages_image_free(
	unsigned char *image,
	unsigned long long size,
	boolean mapped)
{
	if (!image)
		return;
	if (!mapped)
	{
		free(image);
		return;
	}
#if NATIVE_PAGES_RESERVE
	munmap(image, (size_t)size);
#endif
}

boolean native_pages_begin(
	struct native_pages *pages,
	struct native_file_map const *file,
	unsigned char *image,
	unsigned long long image_size,
	long count)
{
	pthread_mutex_t *lock;

	memset(pages, 0, sizeof(*pages));
	if (!file || count < 0 || count > 0x100000)
		return FALSE;
	pages->file = file;
	pages->image_size = image_size;
	pages->own_image = image == NULL;
	pages->image = image ? image : native_pages_image_reserve(image_size, &pages->image_mapped);
	pages->pages = calloc((size_t)(count ? count : 1), sizeof(*pages->pages));
	pages->ready = calloc((size_t)(count ? count : 1), 1);
	lock = malloc(sizeof(*lock));
	pages->lock = lock;
	if (!pages->image || !pages->pages || !pages->ready || !lock || pthread_mutex_init(lock, NULL) != 0)
	{
		free(lock);
		pages->lock = NULL;
		native_pages_end(pages);
		return FALSE;
	}
	pages->count = count;
	return TRUE;
}

void native_pages_end(
	struct native_pages *pages)
{
	if (pages->own_image)
		native_pages_image_free(pages->image, pages->image_size, pages->image_mapped);
	if (pages->lock)
	{
		pthread_mutex_destroy((pthread_mutex_t *)pages->lock);
		free(pages->lock);
	}
	free(pages->pages);
	free(pages->ready);
	memset(pages, 0, sizeof(*pages));
}

boolean native_pages_set(
	struct native_pages *pages,
	long index,
	unsigned char kind,
	unsigned long long source,
	unsigned long long source_size,
	unsigned long long image,
	unsigned long long image_size)
{
	struct native_page *page;

	if (index < 0 || index >= pages->count || (kind != NATIVE_PAGE_STORED && kind != NATIVE_PAGE_DEFLATE) ||
		source > pages->file->size || source_size > pages->file->size - source ||
		image > pages->image_size || image_size > pages->image_size - image || !image_size ||
		image_size > 0xFFFFFFFFULL || source_size > 0xFFFFFFFFULL)
	{
		return FALSE;
	}
	/* (in the image's order, none over the one before) */
	if (index > 0 && pages->pages[index - 1].image + pages->pages[index - 1].image_size > image)
		return FALSE;
	page = &pages->pages[index];
	page->kind = kind;
	page->source = source;
	page->source_size = source_size;
	page->image = image;
	page->image_size = image_size;
	return TRUE;
}

unsigned char const *native_pages_read(
	struct native_pages *pages,
	unsigned long long offset,
	unsigned long long size)
{
	if (!pages->image || offset > pages->image_size || size > pages->image_size - offset ||
		!pages_ready(pages, offset, size))
	{
		return NULL;
	}
	return pages->image + offset;
}

unsigned char *native_pages_write(
	struct native_pages *pages,
	unsigned long long offset,
	unsigned long long size)
{
	return (unsigned char *)native_pages_read(pages, offset, size);
}
