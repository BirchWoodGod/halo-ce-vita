/* H2_HOST_COMPAT.C
	(port) What Halo 2 mode's units ask of Linux's C library that other hosts
	have no such call for, made here for them (macOS):

	- memfd_create, pread64, pwrite64, ftruncate64, fallocate64 and close:
	  an anonymous memory file (h2_memory_files.c's kept files, h3_level.c's
	  spill) is a block of this process's heap, by a descriptor numbered
	  above any the system gives; close of any other descriptor is the
	  system's own
	- fopencookie: a stream over such a file's functions, by funopen (on
	  Windows, a temporary file written back as it closes)
	- mallinfo2, mallopt, pthread_setattr_default_np: the C heap's figures
	  (none here), its arenas and the threads' default stack (left as they
	  are)

	The units' own declarations name these as Linux has them; h2_port.h
	renames them to the ones here on such a host. Linux builds compile
	none of that.

	And on every 64-bit build, the heap h2_heap.h gives the units in place
	of the C library's: TLSF (port/third_party/tlsf, h2_tlsf.c) over two
	ranges of the Xbox address space no one else maps (xbox_memory.c,
	xbox_heap.c): 0xC0000000 up, above the 1 GB contiguous window, then
	0x01000000 up to the Custom Edition tag cache - mapped as each is first
	needed, backed by the host as it is touched. */

#define H2_HEAP_IMPLEMENTATION

#if defined(__linux__) && (defined(HALO_MUSL) || defined(__BIONIC__))
/* (musl and bionic: their own file calls take 64-bit offsets already (off_t
is 64 bits on the 64-bit builds); no arenas to cap, so mallopt does nothing
and says so) */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
/* (the C library's own names in its headers: bionic declares them) */
#undef pread64
#undef pwrite64
#undef ftruncate64
#undef fallocate64
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>

int fallocate(int fd, int mode, off_t offset, off_t length);

ssize_t h2_host_pread64(int fd, void *buffer, size_t count, long long offset)
{
	return pread(fd, buffer, count, (off_t)offset);
}

ssize_t h2_host_pwrite64(int fd, void const *buffer, size_t count, long long offset)
{
	return pwrite(fd, buffer, count, (off_t)offset);
}

int h2_host_ftruncate64(int fd, long long length)
{
	return ftruncate(fd, (off_t)length);
}

int h2_host_fallocate64(int fd, int mode, long long offset, long long length)
{
	return fallocate(fd, mode, (off_t)offset, (off_t)length);
}

int h2_host_mallopt(int parameter, int value)
{
	(void)parameter;
	(void)value;
	return 0;
}

#ifdef H2_HOST_MEMFD_SYSCALL
#include <sys/syscall.h>

int h2_host_memfd_create(char const *name, unsigned int flags)
{
	return (int)syscall(__NR_memfd_create, name, flags);
}
#endif
#endif

#if !defined(__linux__)

#define H2_HOST_COMPAT_IMPLEMENTATION
/* (no cseries.h: the C library's own allocator, as the units' files are
outside the game's Xbox address space) */

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#ifdef _WIN32
/* (realpath: the C runtime's _fullpath, into a PATH_MAX-sized buffer as
POSIX's, or one of its own) */
char *_fullpath(char *absolute, char const *relative, size_t size);
char *h2_port_realpath(char const *path, char *resolved)
{
	return _fullpath(resolved, path, 4096);
}
#endif

#ifdef _WIN32
#include <unistd.h> /* (ssize_t: the platform layer's POSIX headers) */
#endif

#undef memfd_create
#undef pread64
#undef pwrite64
#undef ftruncate64
#undef fallocate64
#undef close
#undef fopencookie
#undef mallopt
#undef pthread_setattr_default_np
#undef malloc
#undef free
#undef realloc

#ifdef _WIN32
#include <io.h>
#define close _close
#else
int close(int fd);
#endif
#ifndef _WIN32
FILE *funopen(const void *cookie, int (*readfn)(void *, char *, int), int (*writefn)(void *, const char *, int),
	fpos_t (*seekfn)(void *, fpos_t, int), int (*closefn)(void *));
#endif

/* the memory files: descriptors from H2_HOST_FD_BASE up */
#define H2_HOST_FD_BASE 0x40000000
#define H2_HOST_FILE_COUNT 1024

struct host_memory_file
{
	int used;
	unsigned char *data;
	size_t size, capacity;
};

static pthread_mutex_t host_lock = PTHREAD_MUTEX_INITIALIZER;
static struct host_memory_file host_files[H2_HOST_FILE_COUNT];

static struct host_memory_file *host_file(int fd)
{
	if (fd < H2_HOST_FD_BASE || fd >= H2_HOST_FD_BASE + H2_HOST_FILE_COUNT)
		return NULL;
	return host_files[fd - H2_HOST_FD_BASE].used ? &host_files[fd - H2_HOST_FD_BASE] : NULL;
}

/* (the lock held) room for size bytes, the new bytes zero */
static int host_file_reserve(struct host_memory_file *file, size_t size)
{
	unsigned char *data;
	size_t capacity = file->capacity ? file->capacity : 65536;

	if (size <= file->capacity)
		return 1;
	while (capacity < size)
	{
		if (capacity > ((size_t)-1) / 2)
			return 0;
		capacity *= 2;
	}
	if (!(data = realloc(file->data, capacity)))
		return 0;
	memset(data + file->capacity, 0, capacity - file->capacity);
	file->data = data;
	file->capacity = capacity;
	return 1;
}

int h2_host_memfd_create(char const *name, unsigned int flags)
{
	int k;

	(void)name;
	(void)flags;
	pthread_mutex_lock(&host_lock);
	for (k = 0; k < H2_HOST_FILE_COUNT; k++)
	{
		if (!host_files[k].used)
		{
			memset(&host_files[k], 0, sizeof(host_files[k]));
			host_files[k].used = 1;
			pthread_mutex_unlock(&host_lock);
			return H2_HOST_FD_BASE + k;
		}
	}
	pthread_mutex_unlock(&host_lock);
	errno = EMFILE;
	return -1;
}

ssize_t h2_host_pread64(int fd, void *buffer, size_t count, long long offset)
{
	struct host_memory_file *file;
	size_t n = 0;

	pthread_mutex_lock(&host_lock);
	if (!(file = host_file(fd)) || offset < 0)
	{
		pthread_mutex_unlock(&host_lock);
		errno = EBADF;
		return -1;
	}
	if ((unsigned long long)offset < file->size)
	{
		n = file->size - (size_t)offset;
		if (n > count)
			n = count;
		memcpy(buffer, file->data + offset, n);
	}
	pthread_mutex_unlock(&host_lock);
	return (ssize_t)n;
}

ssize_t h2_host_pwrite64(int fd, void const *buffer, size_t count, long long offset)
{
	struct host_memory_file *file;
	size_t end;

	pthread_mutex_lock(&host_lock);
	if (!(file = host_file(fd)) || offset < 0)
	{
		pthread_mutex_unlock(&host_lock);
		errno = EBADF;
		return -1;
	}
	end = (size_t)offset + count;
	if (end < count || !host_file_reserve(file, end))
	{
		pthread_mutex_unlock(&host_lock);
		errno = ENOSPC;
		return -1;
	}
	memcpy(file->data + offset, buffer, count);
	if (end > file->size)
		file->size = end;
	pthread_mutex_unlock(&host_lock);
	return (ssize_t)count;
}

int h2_host_ftruncate64(int fd, long long length)
{
	struct host_memory_file *file;

	pthread_mutex_lock(&host_lock);
	if (!(file = host_file(fd)) || length < 0 || !host_file_reserve(file, (size_t)length))
	{
		pthread_mutex_unlock(&host_lock);
		errno = EINVAL;
		return -1;
	}
	if ((size_t)length < file->size)
		memset(file->data + length, 0, file->size - (size_t)length);
	file->size = (size_t)length;
	pthread_mutex_unlock(&host_lock);
	return 0;
}

/* (only the hole punch h3_level.c asks for, FALLOC_FL_PUNCH_HOLE |
FALLOC_FL_KEEP_SIZE: the range's bytes zero) */
int h2_host_fallocate64(int fd, int mode, long long offset, long long length)
{
	struct host_memory_file *file;

	(void)mode;
	pthread_mutex_lock(&host_lock);
	if (!(file = host_file(fd)) || offset < 0 || length < 0)
	{
		pthread_mutex_unlock(&host_lock);
		errno = EBADF;
		return -1;
	}
	if ((unsigned long long)offset < file->size)
	{
		size_t n = file->size - (size_t)offset;

		if ((unsigned long long)length < n)
			n = (size_t)length;
		memset(file->data + offset, 0, n);
	}
	pthread_mutex_unlock(&host_lock);
	return 0;
}

int h2_host_close(int fd)
{
	struct host_memory_file *file;

	pthread_mutex_lock(&host_lock);
	if ((file = host_file(fd)) != NULL)
	{
		free(file->data);
		memset(file, 0, sizeof(*file));
		pthread_mutex_unlock(&host_lock);
		return 0;
	}
	pthread_mutex_unlock(&host_lock);
	return close(fd);
}
#endif

#if !defined(__linux__) || defined(__BIONIC__)
/* (and bionic, Android's C library: fopencookie only from Android 12L on,
and no pthread_setattr_default_np) */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__BIONIC__)
/* (bionic's, which strict C leaves undeclared) */
FILE *funopen(const void *cookie, int (*readfn)(void *, char *, int), int (*writefn)(void *, const char *, int),
	fpos_t (*seekfn)(void *, fpos_t, int), int (*closefn)(void *));
#endif

/* fopencookie's functions, as glibc declares them (h2_memory_files.c's) */
struct h2_host_cookie_functions
{
	ssize_t (*read)(void *cookie, char *buffer, size_t size);
	ssize_t (*write)(void *cookie, char const *buffer, size_t size);
	int (*seek)(void *cookie, long long *offset, int whence);
	int (*close)(void *cookie);
};

struct host_cookie
{
	void *cookie;
	struct h2_host_cookie_functions functions;
};

#ifdef _WIN32
/* (Windows' C library has no stream of the caller's functions: the stream is
a temporary file of the C library's, which holds the memory file's bytes
from when it opens; h2_host_fclose, the units' fclose (h2_port.h), writes
what it wrote back to the memory file as it closes) */
#define H2_HOST_COOKIE_STREAMS 64
#undef fclose

/* (not host_lock: the memory file's functions take that one) */
static pthread_mutex_t host_stream_lock = PTHREAD_MUTEX_INITIALIZER;
static struct host_cookie_stream
{
	FILE *stream;
	void *cookie;
	struct h2_host_cookie_functions functions;
	long long length; /* the bytes it held when opened */
	int writes, append;
} host_cookie_streams[H2_HOST_COOKIE_STREAMS];

FILE *h2_host_fopencookie(void *cookie, char const *mode, struct h2_host_cookie_functions functions)
{
	static char buffer[1 << 16];
	FILE *stream;
	long long start = 0, length = 0, offset;
	ssize_t got = 0;
	int slot;

	/* (where the caller's stream starts: an appending one at the end) */
	if (functions.seek(cookie, &start, SEEK_CUR) != 0 || !(stream = tmpfile()))
		return NULL;
	pthread_mutex_lock(&host_stream_lock);
	for (slot = 0; slot < H2_HOST_COOKIE_STREAMS && host_cookie_streams[slot].stream; slot++)
		;
	offset = 0;
	if (slot < H2_HOST_COOKIE_STREAMS && functions.seek(cookie, &offset, SEEK_SET) == 0)
	{
		while ((got = functions.read(cookie, buffer, sizeof(buffer))) > 0 &&
			fwrite(buffer, 1, (size_t)got, stream) == (size_t)got)
			length += got;
	}
	offset = start;
	if (slot >= H2_HOST_COOKIE_STREAMS || got < 0 || functions.seek(cookie, &offset, SEEK_SET) != 0 ||
		_fseeki64(stream, start, SEEK_SET) != 0)
	{
		pthread_mutex_unlock(&host_stream_lock);
		fclose(stream);
		errno = EMFILE;
		return NULL;
	}
	host_cookie_streams[slot].stream = stream;
	host_cookie_streams[slot].cookie = cookie;
	host_cookie_streams[slot].functions = functions;
	host_cookie_streams[slot].length = length;
	host_cookie_streams[slot].writes = strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+');
	host_cookie_streams[slot].append = strchr(mode, 'a') != NULL;
	pthread_mutex_unlock(&host_stream_lock);
	return stream;
}

int h2_host_fclose(FILE *stream)
{
	static char buffer[1 << 16];
	struct host_cookie_stream kept;
	long long from;
	size_t got;
	int slot, result = 0;

	pthread_mutex_lock(&host_stream_lock);
	for (slot = 0; slot < H2_HOST_COOKIE_STREAMS && (!stream || host_cookie_streams[slot].stream != stream); slot++)
		;
	if (slot >= H2_HOST_COOKIE_STREAMS)
	{
		pthread_mutex_unlock(&host_stream_lock);
		return fclose(stream);
	}
	kept = host_cookie_streams[slot];
	memset(&host_cookie_streams[slot], 0, sizeof(host_cookie_streams[slot]));
	/* (the buffer is shared: one stream written back at a time) */
	if (kept.writes)
	{
		/* (an appending stream adds only what is past the bytes it held) */
		from = kept.append ? kept.length : 0;
		if (fflush(stream) != 0 || _fseeki64(stream, from, SEEK_SET) != 0 ||
			kept.functions.seek(kept.cookie, &from, SEEK_SET) != 0)
			result = EOF;
		while (!result && (got = fread(buffer, 1, sizeof(buffer), stream)) > 0)
			if (kept.functions.write(kept.cookie, buffer, got) != (ssize_t)got)
				result = EOF;
	}
	pthread_mutex_unlock(&host_stream_lock);
	if (fclose(stream) != 0)
		result = EOF;
	kept.functions.close(kept.cookie);
	return result;
}
#else
static int host_cookie_read(void *context, char *buffer, int size)
{
	struct host_cookie *c = context;

	return c->functions.read ? (int)c->functions.read(c->cookie, buffer, (size_t)size) : 0;
}

static int host_cookie_write(void *context, char const *buffer, int size)
{
	struct host_cookie *c = context;

	if (!c->functions.write)
	{
		errno = EBADF;
		return -1;
	}
	return (int)c->functions.write(c->cookie, buffer, (size_t)size);
}

static fpos_t host_cookie_seek(void *context, fpos_t offset, int whence)
{
	struct host_cookie *c = context;
	long long to = (long long)offset;

	if (!c->functions.seek || c->functions.seek(c->cookie, &to, whence) != 0)
		return (fpos_t)-1;
	return (fpos_t)to;
}

static int host_cookie_close(void *context)
{
	struct host_cookie *c = context;
	int result = c->functions.close ? c->functions.close(c->cookie) : 0;

	free(c);
	return result;
}

FILE *h2_host_fopencookie(void *cookie, char const *mode, struct h2_host_cookie_functions functions)
{
	struct host_cookie *c = malloc(sizeof(*c));
	FILE *stream;

	(void)mode;
	if (!c)
		return NULL;
	c->cookie = cookie;
	c->functions = functions;
	stream = funopen(c, host_cookie_read, host_cookie_write, host_cookie_seek, host_cookie_close);
	if (!stream)
		free(c);
	return stream;
}

#endif

int h2_host_pthread_setattr_default_np(pthread_attr_t const *attributes)
{
	(void)attributes;
	return -1;
}
#endif

#if !defined(__linux__)

/* (the C heap's figures: none kept on this host; the logs read zero) */
struct h2_host_mallinfo2 { size_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost; };
struct h2_host_mallinfo2 h2_host_mallinfo2(void) __asm__("mallinfo2");
struct h2_host_mallinfo2 h2_host_mallinfo2(void)
{
	struct h2_host_mallinfo2 info;

	memset(&info, 0, sizeof(info));
	return info;
}

int h2_host_mallopt(int parameter, int value)
{
	(void)parameter;
	(void)value;
	return 0;
}

#endif

#ifdef HALO_64BIT

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "xbox_address.h"
#include "../../../third_party/tlsf/tlsf.h"

#undef malloc
#undef calloc
#undef realloc
#undef free
#undef strdup

void platform_log(char const *format, ...);

#ifdef HALO_WINDOW_TRANSLATED

/* ---------- a console whose Xbox addresses are a window of its memory
(xbox_address.h's HALO_WINDOW_TRANSLATED: the Vita): the heap is TLSF over
chunks of the game's own heap, the window's part below the contiguous
memory (port/linux/src/xbox_heap.c), which never gives a freed block's
pages to another size nor joins two freed blocks: a buffer grown a quarter
at a time left every size it passed through behind. So the first chunk is
most of what the game's heap has left when the mode starts
(HALO_H2_HEAP_MB, 96 by default; less, 8 MB at a time, if there is not that
much), the later ones 8 MB; a block no chunk has room for is the game's
heap's own. What that has no room for is the C library's, outside the
window */

void *xbox_heap_try_allocate(size_t size);
void xbox_heap_free(void *pointer);
size_t xbox_heap_capacity(void *pointer);
/* (platform.h's, which this unit does not include) */
struct xbox_heap_lender
{
	void *(*take)(size_t size);
	int (*owns)(void const *pointer);
	size_t (*size)(void *pointer);
	void (*give)(void *pointer);
};
void xbox_heap_set_lender(struct xbox_heap_lender const *lender);

enum
{
	H2_HEAP_CHUNK_SIZE = 8 * 1024 * 1024,
	H2_HEAP_CHUNKS_MAXIMUM = 32,
	/* (what a chunk holds in one block, less TLSF's own) */
	H2_HEAP_LARGEST_IN_CHUNK = H2_HEAP_CHUNK_SIZE / 2,
};

static pthread_mutex_t h2_heap_lock = PTHREAD_MUTEX_INITIALIZER;
static tlsf_t h2_heap_tlsf;
static unsigned char *h2_heap_chunks[H2_HEAP_CHUNKS_MAXIMUM];
static size_t h2_heap_chunk_sizes[H2_HEAP_CHUNKS_MAXIMUM];
static int h2_heap_chunk_count;
static size_t h2_heap_in_use, h2_heap_peak, h2_heap_large_in_use;
/* (h2_heap_stage) the most in use since the last stage: the chunks', the blocks outside the window, the scratch */
static size_t h2_heap_stage_peak, h2_heap_stage_outside_peak, h2_heap_stage_scratch_peak;
/* (h2_heap_stage) the chunks' blocks under a megabyte - those that cannot go outside the window - in use, and at most;
the chunks', the outside blocks' and the scratch's bytes together at most */
static size_t h2_heap_small_in_use, h2_heap_stage_small_peak, h2_heap_small_peak, h2_heap_stage_all_peak, h2_heap_all_peak;
static void h2_heap_all_note(void);

/* ---------- (HALO_HEAP_LOG=n) who holds the heap's blocks of n KB or more:
each one's size and the address that asked, listed when the heap first
runs out and when a level's make ends (h2_heap_census) */
enum { H2_HEAP_CENSUS_MAXIMUM = 512 };
static struct
{
	void *pointer;
	size_t size;
	void *asker;
} h2_heap_census_blocks[H2_HEAP_CENSUS_MAXIMUM];
static long h2_heap_census_from = -1;

/* (HALO_HEAP_CENSUS_ALL=1, with HALO_HEAP_LOG) every block, whatever its
size, in a table by its address: the census then adds the bytes each asker
holds and lists the largest holders */
enum { H2_HEAP_CENSUS_ALL_SLOTS = 1 << 19 };
static struct h2_heap_census_slot
{
	void *pointer; /* (NULL: never used; 1: let go) */
	unsigned int size;
	void *asker;
} *h2_heap_census_all;
static int h2_heap_census_all_asked;

static unsigned int h2_heap_census_slot(void const *pointer)
{
	return (unsigned int)(((uintptr_t)pointer >> 3) * 2654435761U) >> 13;
}

static void h2_heap_census_note(void *pointer, size_t size, void *asker)
{
	int k;

	if (h2_heap_census_from < 0)
		h2_heap_census_from = getenv("HALO_HEAP_LOG") ? atol(getenv("HALO_HEAP_LOG")) * 1024 : 0;
	if (pointer && h2_heap_census_from > 0)
	{
		pthread_mutex_lock(&h2_heap_lock);
		if (!h2_heap_census_all_asked)
		{
			h2_heap_census_all_asked = 1;
			if (getenv("HALO_HEAP_CENSUS_ALL") && atoi(getenv("HALO_HEAP_CENSUS_ALL")))
				h2_heap_census_all = (calloc)(H2_HEAP_CENSUS_ALL_SLOTS, sizeof(*h2_heap_census_all));
		}
		if (h2_heap_census_all)
		{
			unsigned int slot = h2_heap_census_slot(pointer), tries;

			for (tries = 0; tries < H2_HEAP_CENSUS_ALL_SLOTS; tries++, slot = (slot + 1) & (H2_HEAP_CENSUS_ALL_SLOTS - 1))
			{
				if ((uintptr_t)h2_heap_census_all[slot].pointer <= 1)
				{
					h2_heap_census_all[slot].pointer = pointer;
					h2_heap_census_all[slot].size = (unsigned int)size;
					h2_heap_census_all[slot].asker = asker;
					break;
				}
			}
		}
		pthread_mutex_unlock(&h2_heap_lock);
	}
	if (!pointer || !h2_heap_census_from || size < (size_t)h2_heap_census_from)
		return;
	pthread_mutex_lock(&h2_heap_lock);
	for (k = 0; k < H2_HEAP_CENSUS_MAXIMUM && h2_heap_census_blocks[k].pointer; k++)
		;
	if (k < H2_HEAP_CENSUS_MAXIMUM)
	{
		h2_heap_census_blocks[k].pointer = pointer;
		h2_heap_census_blocks[k].size = size;
		h2_heap_census_blocks[k].asker = asker;
	}
	pthread_mutex_unlock(&h2_heap_lock);
}

/* (the lock held) */
static void h2_heap_census_forget(void *pointer)
{
	int k;

	if (h2_heap_census_from <= 0)
		return;
	for (k = 0; k < H2_HEAP_CENSUS_MAXIMUM; k++)
		if (h2_heap_census_blocks[k].pointer == pointer)
			h2_heap_census_blocks[k].pointer = NULL;
	if (h2_heap_census_all)
	{
		unsigned int slot = h2_heap_census_slot(pointer), tries;

		for (tries = 0; tries < H2_HEAP_CENSUS_ALL_SLOTS && h2_heap_census_all[slot].pointer;
			tries++, slot = (slot + 1) & (H2_HEAP_CENSUS_ALL_SLOTS - 1))
		{
			if (h2_heap_census_all[slot].pointer == pointer)
			{
				h2_heap_census_all[slot].pointer = (void *)1;
				break;
			}
		}
	}
}

static int h2_heap_in_window(void const *pointer);

void h2_heap_census(char const *why)
{
	size_t total = 0;
	int k, count = 0;

	if (h2_heap_census_from <= 0)
		return;
	pthread_mutex_lock(&h2_heap_lock);
	for (k = 0; k < H2_HEAP_CENSUS_MAXIMUM; k++)
	{
		if (h2_heap_census_blocks[k].pointer)
		{
			platform_log("halo2: heap census (%s): %lu KB at %p (%s) for %p", why,
				(unsigned long)(h2_heap_census_blocks[k].size >> 10), h2_heap_census_blocks[k].pointer,
				h2_heap_in_window(h2_heap_census_blocks[k].pointer) ? "window" : "outside", h2_heap_census_blocks[k].asker);
			total += h2_heap_census_blocks[k].size;
			count++;
		}
	}
	if (h2_heap_census_all)
	{
		enum { ASKERS = 1024, LISTED = 40 };
		static struct { void *asker; size_t window, outside; unsigned int count; } askers[ASKERS];
		unsigned int slot, used = 0, n, listed;

		memset(askers, 0, sizeof(askers));
		for (slot = 0; slot < H2_HEAP_CENSUS_ALL_SLOTS; slot++)
		{
			struct h2_heap_census_slot const *block = &h2_heap_census_all[slot];

			if ((uintptr_t)block->pointer <= 1)
				continue;
			for (n = 0; n < used && askers[n].asker != block->asker; n++)
				;
			if (n == ASKERS)
				continue;
			if (n == used)
				askers[used++].asker = block->asker;
			if (h2_heap_in_window(block->pointer))
				askers[n].window += block->size;
			else
				askers[n].outside += block->size;
			askers[n].count++;
		}
		for (listed = 0; listed < LISTED; listed++)
		{
			unsigned int best = 0;

			for (n = 1; n < used; n++)
				if (askers[n].window + askers[n].outside > askers[best].window + askers[best].outside)
					best = n;
			if (!used || !(askers[best].window + askers[best].outside))
				break;
			platform_log("halo2: heap holders (%s): %lu KB in the window, %lu KB outside, %u blocks for %p", why,
				(unsigned long)(askers[best].window >> 10), (unsigned long)(askers[best].outside >> 10), askers[best].count,
				askers[best].asker);
			askers[best].window = askers[best].outside = 0;
		}
	}
	platform_log("halo2: heap census (%s): %d blocks of %ld KB or more hold %lu KB; the chunks' %lu KB in use, %lu KB in "
		"blocks of the game's heap's own, %lu KB at most", why, count, h2_heap_census_from >> 10, (unsigned long)(total >> 10),
		(unsigned long)(h2_heap_in_use >> 10), (unsigned long)(h2_heap_large_in_use >> 10), (unsigned long)(h2_heap_peak >> 10));
	pthread_mutex_unlock(&h2_heap_lock);
}

#ifdef HALO_VITA
/* ---------- the Vita: a block of 1 MB or more the window has no room for
is a memory block of its own, of video memory (CDRAM, which the game leaves
tens of MB of), else of the contiguous pool, else of user RAM - outside the
window, as the C library's on the other builds: scratch the level's make
decodes into (a 2048 x 2048 source is 16 MB), given back to the system when
freed. A pointer to one has no Xbox address (xbox_address halts, saying so) */
void *vita_host_block_alloc(const char *name, unsigned long size, int *uid);
void vita_host_block_free(int uid);
void *vita_host_phycont_block_alloc(const char *name, unsigned long size, int *uid);
void *vita_host_cdram_block_alloc(const char *name, unsigned long size, int *uid);

enum { H2_HEAP_OUTSIDE_MAXIMUM = 256, H2_HEAP_OUTSIDE_MINIMUM = 1024 * 1024 };
static struct
{
	void *base;
	size_t size;
	int uid;
} h2_heap_outside[H2_HEAP_OUTSIDE_MAXIMUM];
static size_t h2_heap_outside_in_use, h2_heap_outside_peak;

/* (the lock held) */
static int h2_heap_outside_find(void const *pointer)
{
	int k;

	for (k = 0; k < H2_HEAP_OUTSIDE_MAXIMUM; k++)
		if (h2_heap_outside[k].base && h2_heap_outside[k].base == pointer)
			return k;
	return -1;
}

static void *h2_heap_outside_take(size_t size)
{
	void *base = NULL;
	int uid = -1, k;

	if (size < H2_HEAP_OUTSIDE_MINIMUM)
		return NULL;
	pthread_mutex_lock(&h2_heap_lock);
	for (k = 0; k < H2_HEAP_OUTSIDE_MAXIMUM && h2_heap_outside[k].base; k++)
		;
	/* (the physically contiguous memory first: nothing else of a level's
	uses its 26 MB, the CPU reads it cached, and a block that stays - an Xbox
	360 map's translated tags, 20 MB - takes no video memory from the
	level's textures; then video memory, then user RAM) */
	if (k < H2_HEAP_OUTSIDE_MAXIMUM &&
		((base = vita_host_phycont_block_alloc("h2_heap", (unsigned long)size, &uid)) != NULL ||
		(base = vita_host_cdram_block_alloc("h2_heap", (unsigned long)size, &uid)) != NULL ||
		(base = vita_host_block_alloc("h2_heap", (unsigned long)size, &uid)) != NULL))
	{
		h2_heap_outside[k].base = base;
		h2_heap_outside[k].size = size;
		h2_heap_outside[k].uid = uid;
		h2_heap_outside_in_use += size;
		if (h2_heap_outside_in_use > h2_heap_stage_outside_peak)
			h2_heap_stage_outside_peak = h2_heap_outside_in_use;
		h2_heap_all_note();
		if (h2_heap_outside_in_use > h2_heap_outside_peak)
		{
			h2_heap_outside_peak = h2_heap_outside_in_use;
			platform_log("halo2: the heap's blocks outside the window: %lu KB (the last %lu KB)",
				(unsigned long)(h2_heap_outside_peak >> 10), (unsigned long)(size >> 10));
		}
	}
	pthread_mutex_unlock(&h2_heap_lock);
	return base;
}

/* (h2_heap.h) a block kept from level to level that the game never points
at: a memory block of user RAM of its own (the video and the contiguous
memory are the levels' textures' and makes'), the C heap's when there is
none or the table is full */
enum { H2_HEAP_KEPT_MAXIMUM = 16 };
static struct
{
	void *base;
	int uid;
} h2_heap_kept[H2_HEAP_KEPT_MAXIMUM];

void *h2_heap_kept_malloc(size_t size)
{
	void *base = NULL;
	int uid = -1, k;

	size = (size + 0xFFFF) & ~(size_t)0xFFFF;
	pthread_mutex_lock(&h2_heap_lock);
	for (k = 0; k < H2_HEAP_KEPT_MAXIMUM && h2_heap_kept[k].base; k++)
		;
	if (k < H2_HEAP_KEPT_MAXIMUM && (base = vita_host_block_alloc("h2_kept", (unsigned long)size, &uid)) != NULL)
	{
		h2_heap_kept[k].base = base;
		h2_heap_kept[k].uid = uid;
	}
	pthread_mutex_unlock(&h2_heap_lock);
	if (!base)
	{
		base = malloc(size);
		platform_log("halo2: no memory block for a kept %lu KB: the C heap's (%s)", (unsigned long)(size >> 10),
			base ? "taken" : "none either");
	}
	return base;
}

void h2_heap_kept_free(void *pointer)
{
	int k, uid = -1;

	if (!pointer)
		return;
	pthread_mutex_lock(&h2_heap_lock);
	for (k = 0; k < H2_HEAP_KEPT_MAXIMUM && h2_heap_kept[k].base != pointer; k++)
		;
	if (k < H2_HEAP_KEPT_MAXIMUM)
	{
		uid = h2_heap_kept[k].uid;
		h2_heap_kept[k].base = NULL;
	}
	pthread_mutex_unlock(&h2_heap_lock);
	if (k < H2_HEAP_KEPT_MAXIMUM)
		vita_host_block_free(uid);
	else
		free(pointer);
}
#endif

#ifdef HALO_VITA
/* ---------- the Vita: a make's scratch (h2_heap_scratch_malloc) under
4 MB comes from TLSF over 8 MB memory blocks outside the window, made as
they fill and given back together when the last piece of scratch is freed.
A block is video or physically contiguous memory where either has 8 MB
free; where neither has, the block is only as large as the piece asked
for, whole megabytes (a Halo 3 level's map read again in a match - its
pause screen - asks for little, and an 8 MB block of user RAM there left
2-3 MB of it free on the device) */
enum { H2_HEAP_SCRATCH_POOL = 8 * 1024 * 1024, H2_HEAP_SCRATCH_POOLS = 24, H2_HEAP_SCRATCH_LARGEST = 4 * 1024 * 1024,
	H2_HEAP_SCRATCH_STEP = 1024 * 1024 };
static struct
{
	tlsf_t tlsf;
	void *pools[H2_HEAP_SCRATCH_POOLS];
	size_t sizes[H2_HEAP_SCRATCH_POOLS];
	int uids[H2_HEAP_SCRATCH_POOLS];
	int count;
	size_t in_use, peak;
	unsigned long blocks;
} h2_heap_scratch;

/* (the lock held) */
static int h2_heap_scratch_owns(void const *pointer)
{
	int k;

	for (k = 0; k < h2_heap_scratch.count; k++)
		if ((unsigned char const *)pointer >= (unsigned char const *)h2_heap_scratch.pools[k] &&
			(unsigned char const *)pointer < (unsigned char const *)h2_heap_scratch.pools[k] + h2_heap_scratch.sizes[k])
			return 1;
	return 0;
}

static void *h2_heap_scratch_take(size_t size)
{
	void *pointer = NULL;

	if (!size)
		size = 1;
	if (size > H2_HEAP_SCRATCH_LARGEST)
		return NULL;
	pthread_mutex_lock(&h2_heap_lock);
	if (h2_heap_scratch.tlsf)
		pointer = tlsf_malloc(h2_heap_scratch.tlsf, size);
	if (!pointer && h2_heap_scratch.count < H2_HEAP_SCRATCH_POOLS)
	{
		int uid = -1;
		size_t pool_size = H2_HEAP_SCRATCH_POOL;
		void *pool = vita_host_cdram_block_alloc("h2_scratch", H2_HEAP_SCRATCH_POOL, &uid);

		if (!pool)
			pool = vita_host_phycont_block_alloc("h2_scratch", H2_HEAP_SCRATCH_POOL, &uid);
		if (!pool)
		{
			/* (the piece and the pool's own bookkeeping, in whole megabytes) */
			pool_size = (size + tlsf_pool_overhead() + 64 * 1024 + H2_HEAP_SCRATCH_STEP - 1) & ~(size_t)(H2_HEAP_SCRATCH_STEP - 1);
			if (pool_size > H2_HEAP_SCRATCH_POOL)
				pool_size = H2_HEAP_SCRATCH_POOL;
			pool = vita_host_cdram_block_alloc("h2_scratch", (unsigned long)pool_size, &uid);
			if (!pool)
				pool = vita_host_phycont_block_alloc("h2_scratch", (unsigned long)pool_size, &uid);
			if (!pool)
				pool = vita_host_block_alloc("h2_scratch", (unsigned long)pool_size, &uid);
		}
		if (pool)
		{
			if (!h2_heap_scratch.tlsf)
				h2_heap_scratch.tlsf = tlsf_create_with_pool(pool, pool_size);
			else if (!tlsf_add_pool(h2_heap_scratch.tlsf, pool, pool_size))
			{
				vita_host_block_free(uid);
				pool = NULL;
			}
			if (pool && h2_heap_scratch.tlsf)
			{
				h2_heap_scratch.pools[h2_heap_scratch.count] = pool;
				h2_heap_scratch.sizes[h2_heap_scratch.count] = pool_size;
				h2_heap_scratch.uids[h2_heap_scratch.count++] = uid;
				pointer = tlsf_malloc(h2_heap_scratch.tlsf, size);
			}
		}
	}
	if (pointer)
	{
		h2_heap_scratch.in_use += tlsf_block_size(pointer);
		h2_heap_scratch.blocks++;
		if (h2_heap_scratch.in_use > h2_heap_scratch.peak)
			h2_heap_scratch.peak = h2_heap_scratch.in_use;
		if (h2_heap_scratch.in_use > h2_heap_stage_scratch_peak)
			h2_heap_stage_scratch_peak = h2_heap_scratch.in_use;
		h2_heap_all_note();
	}
	pthread_mutex_unlock(&h2_heap_lock);
	return pointer;
}

/* (the lock held) */
static void h2_heap_scratch_give(void *pointer)
{
	h2_heap_scratch.in_use -= tlsf_block_size(pointer);
	tlsf_free(h2_heap_scratch.tlsf, pointer);
	if (!--h2_heap_scratch.blocks)
	{
		int k;
		size_t pools_size = 0;

		for (k = 0; k < h2_heap_scratch.count; k++)
			pools_size += h2_heap_scratch.sizes[k];
		platform_log("halo2: the scratch outside the window given back: %d blocks, %lu KB, %lu KB of them in use at most",
			h2_heap_scratch.count, (unsigned long)(pools_size >> 10), (unsigned long)(h2_heap_scratch.peak >> 10));
		for (k = 0; k < h2_heap_scratch.count; k++)
			vita_host_block_free(h2_heap_scratch.uids[k]);
		h2_heap_scratch.count = 0;
		h2_heap_scratch.tlsf = NULL;
		h2_heap_scratch.in_use = 0;
		/* (each time's own most, in the next line) */
		h2_heap_scratch.peak = 0;
	}
}
#endif

/* (the lock held) the chunks', the outside blocks' and the scratch's bytes in use together: their most noted */
static void h2_heap_all_note(void)
{
	size_t all = h2_heap_in_use + h2_heap_large_in_use;

#ifdef HALO_VITA
	all += h2_heap_outside_in_use + h2_heap_scratch.in_use;
#endif
	if (all > h2_heap_stage_all_peak)
		h2_heap_stage_all_peak = all;
	if (all > h2_heap_all_peak)
		h2_heap_all_peak = all;
}

/* (debug, HALO_HEAP_STAGES=1) a make's stage reached: the chunks' bytes in
use now and at most since the last stage, and the same of the blocks outside
the window and of the scratch - where in a make its most falls */
void h2_heap_stage(char const *what)
{
	static int on = -1;
	size_t peak, outside_peak = 0, scratch_peak = 0, outside = 0, scratch = 0, in_use, small, small_peak, all_peak, small_most, all_most;

	if (on < 0)
		on = getenv("HALO_HEAP_STAGES") && atoi(getenv("HALO_HEAP_STAGES")) != 0;
	if (!on)
		return;
	pthread_mutex_lock(&h2_heap_lock);
	in_use = h2_heap_in_use + h2_heap_large_in_use;
	peak = h2_heap_stage_peak;
	h2_heap_stage_peak = in_use;
#ifdef HALO_VITA
	outside = h2_heap_outside_in_use;
	scratch = h2_heap_scratch.in_use;
	outside_peak = h2_heap_stage_outside_peak;
	scratch_peak = h2_heap_stage_scratch_peak;
	h2_heap_stage_outside_peak = outside;
	h2_heap_stage_scratch_peak = scratch;
#endif
	small = h2_heap_small_in_use;
	small_peak = h2_heap_stage_small_peak;
	h2_heap_stage_small_peak = small;
	all_peak = h2_heap_stage_all_peak;
	h2_heap_stage_all_peak = in_use + outside + scratch;
	small_most = h2_heap_small_peak;
	all_most = h2_heap_all_peak;
	pthread_mutex_unlock(&h2_heap_lock);
	platform_log("halo2: heap stage %s: the chunks %lu KB in use, %lu KB at most since the last stage; outside the window "
		"%lu KB (%lu KB at most), scratch %lu KB (%lu KB at most); the chunks' blocks under 1 MB %lu KB (%lu KB at most, "
		"%lu KB ever); all three %lu KB at most (%lu KB ever)", what, (unsigned long)(in_use >> 10), (unsigned long)(peak >> 10),
		(unsigned long)(outside >> 10), (unsigned long)(outside_peak >> 10), (unsigned long)(scratch >> 10),
		(unsigned long)(scratch_peak >> 10), (unsigned long)(small >> 10), (unsigned long)(small_peak >> 10),
		(unsigned long)(small_most >> 10), (unsigned long)(all_peak >> 10), (unsigned long)(all_most >> 10));
	/* (HALO_HEAP_CENSUS_STAGE=text, with HALO_HEAP_LOG: the census at the stages whose names hold it) */
	{
		char const *census_stage = getenv("HALO_HEAP_CENSUS_STAGE");

		if (census_stage && strstr(what, census_stage))
			h2_heap_census(what);
	}
}

static int h2_heap_in_window(void const *pointer)
{
	unsigned int address = (unsigned int)(uintptr_t)pointer - xbox_address_space_base;

	return pointer && address - XBOX_WINDOW_LOW < XBOX_WINDOW_SIZE;
}

/* (the lock held) whether a chunk has the pointer */
static int h2_heap_owns(void const *pointer)
{
	int k;

	for (k = 0; k < h2_heap_chunk_count; k++)
	{
		if ((unsigned char const *)pointer >= h2_heap_chunks[k] &&
			(unsigned char const *)pointer < h2_heap_chunks[k] + h2_heap_chunk_sizes[k])
		{
			return 1;
		}
	}
	return 0;
}

/* ---------- the chunks lend to the game's own heap when it is full (xbox_heap.c's
lender): the first chunk is most of the game's heap, and once a level is in
most of the chunk is free, while the game's own load of the level - its
culling's scratch of 5 MB - has what the chunk left it and no more. Before
this the game halted there on the second level of a run */
static void *h2_heap_take_from(size_t alignment, size_t size, int chunks_only);

static void *h2_heap_lend_take(size_t size)
{
	return h2_heap_take_from(16, size, 1);
}

/* (no lock: a chunk's range is written once, before it is counted) */
static int h2_heap_lend_owns(void const *pointer)
{
	int k, count = h2_heap_chunk_count;

	for (k = 0; k < count; k++)
	{
		if ((unsigned char const *)pointer >= h2_heap_chunks[k] &&
			(unsigned char const *)pointer < h2_heap_chunks[k] + h2_heap_chunk_sizes[k])
		{
			return 1;
		}
	}
	return 0;
}

static size_t h2_heap_lend_size(void *pointer)
{
	return tlsf_block_size(pointer);
}

static void h2_heap_lend_give(void *pointer)
{
	h2_heap_free(pointer);
}

static struct xbox_heap_lender const h2_heap_lender =
{
	h2_heap_lend_take, h2_heap_lend_owns, h2_heap_lend_size, h2_heap_lend_give
};

/* (the lock held) one more chunk */
static int h2_heap_grow(void)
{
	unsigned char *chunk = NULL;
	size_t size = H2_HEAP_CHUNK_SIZE;

	if (h2_heap_chunk_count >= H2_HEAP_CHUNKS_MAXIMUM)
		return 0;
	if (!h2_heap_chunk_count)
	{
		char const *setting = getenv("HALO_H2_HEAP_MB");
		/* (96 MB of the Vita's 128 MB game heap: 5 MB of it is the game's at
		start-up, and a level's own load after the make takes up to 20 MB;
		of a smaller game heap, all but 16 MB) */
		long heap_megabytes = (long)((0x80000000UL - XBOX_WINDOW_LOW) >> 20);
		long megabytes = setting ? atol(setting) : heap_megabytes - 16 < 96 ? heap_megabytes - 16 : 96;

		for (; megabytes > 8 && !chunk; megabytes -= 8)
		{
			size = (size_t)megabytes << 20;
			chunk = xbox_heap_try_allocate(size);
		}
		if (!chunk)
			size = H2_HEAP_CHUNK_SIZE;
	}
	if (!chunk && !(chunk = xbox_heap_try_allocate(size)))
	{
		platform_log("halo2: no chunk more for the heap: %d chunks (%lu KB of them in use), %lu KB in blocks of the game's "
			"heap's own, %lu KB at most", h2_heap_chunk_count, (unsigned long)(h2_heap_in_use >> 10),
			(unsigned long)(h2_heap_large_in_use >> 10), (unsigned long)(h2_heap_peak >> 10));
		return 0;
	}
	if (!h2_heap_tlsf)
		h2_heap_tlsf = tlsf_create_with_pool(chunk, size);
	else if (!tlsf_add_pool(h2_heap_tlsf, chunk, size))
		return 0;
	if (!h2_heap_tlsf)
		return 0;
	h2_heap_chunks[h2_heap_chunk_count] = chunk;
	h2_heap_chunk_sizes[h2_heap_chunk_count++] = size;
	platform_log("halo2: the heap has %d chunks of the game's heap, the last %lu MB (%lu KB in use)", h2_heap_chunk_count,
		(unsigned long)(size >> 20), (unsigned long)(h2_heap_in_use >> 10));
	if (h2_heap_chunk_count == 1)
		xbox_heap_set_lender(&h2_heap_lender);
	return 1;
}

/* (chunks_only: nothing of the game's heap's own - the caller asks the
memory outside the window before that) */
static void *h2_heap_take_from(size_t alignment, size_t size, int chunks_only)
{
	void *pointer = NULL;
#ifdef HALO_VITA
	/* (the Vita: the first chunk is the heap's all, HALO_H2_HEAP_GROW=1 as
	before - a chunk more, and a block of the game's heap's own once freed,
	are the game's heap's for good, and the level's own load after the make
	found no 5 MB left in it) */
	static int grows = -1;

	if (grows < 0)
		grows = getenv("HALO_H2_HEAP_GROW") && atoi(getenv("HALO_H2_HEAP_GROW")) != 0;
#else
	enum { grows = 1 };
#endif

	if (!size)
		size = 1;
	pthread_mutex_lock(&h2_heap_lock);
	do
	{
		if (h2_heap_tlsf && (pointer = alignment ? tlsf_memalign(h2_heap_tlsf, alignment, size) :
			tlsf_malloc(h2_heap_tlsf, size)) != NULL)
		{
			break;
		}
	}
	while ((!h2_heap_chunk_count || (grows && size <= H2_HEAP_LARGEST_IN_CHUNK)) && h2_heap_grow());
	if (pointer)
	{
		h2_heap_in_use += tlsf_block_size(pointer);
		if (tlsf_block_size(pointer) < (1 << 20))
		{
			h2_heap_small_in_use += tlsf_block_size(pointer);
			if (h2_heap_small_in_use > h2_heap_stage_small_peak)
				h2_heap_stage_small_peak = h2_heap_small_in_use;
			if (h2_heap_small_in_use > h2_heap_small_peak)
				h2_heap_small_peak = h2_heap_small_in_use;
		}
	}
	else if (chunks_only)
	{
		pthread_mutex_unlock(&h2_heap_lock);
		return NULL;
	}
	else if (alignment <= 16 && (pointer = xbox_heap_try_allocate(size)) != NULL)
		h2_heap_large_in_use += xbox_heap_capacity(pointer);
	if (h2_heap_in_use + h2_heap_large_in_use > h2_heap_peak)
		h2_heap_peak = h2_heap_in_use + h2_heap_large_in_use;
	if (h2_heap_in_use + h2_heap_large_in_use > h2_heap_stage_peak)
		h2_heap_stage_peak = h2_heap_in_use + h2_heap_large_in_use;
	h2_heap_all_note();
	if (!pointer)
	{
		static int told;

		if (told++ < 16)
			platform_log("halo2: the heap has no %lu KB: %lu KB of its chunks in use, %lu KB in blocks of the game's "
				"heap's own, %lu KB at most", (unsigned long)(size >> 10), (unsigned long)(h2_heap_in_use >> 10),
				(unsigned long)(h2_heap_large_in_use >> 10), (unsigned long)(h2_heap_peak >> 10));
	}
	{
		/* (debug) HALO_HEAP_CENSUS_PEAK_MB=n, with HALO_HEAP_LOG: the census
		when the chunks' use first passes n MB, and at each 4 MB more - who
		holds the heap at a make's most, where the census at its end finds
		the scratch gone */
		static long census_from = -1;
		static size_t census_next;
		int census = 0;

		if (census_from < 0)
		{
			census_from = getenv("HALO_HEAP_CENSUS_PEAK_MB") ? atol(getenv("HALO_HEAP_CENSUS_PEAK_MB")) : 0;
			census_next = (size_t)census_from << 20;
		}
		if (census_from > 0 && h2_heap_in_use >= census_next)
		{
			census_next = h2_heap_in_use + (4UL << 20);
			census = 1;
		}
		pthread_mutex_unlock(&h2_heap_lock);
		if (census)
			h2_heap_census("the most so far");
	}
	return pointer;
}

static void *h2_heap_take(size_t alignment, size_t size)
{
	return h2_heap_take_from(alignment, size, 0);
}

static void *h2_heap_malloc_for(size_t size, void *asker)
{
	void *pointer = NULL;

#ifdef HALO_VITA
	/* (a block of 1 MB or more the chunks have no room for: outside the
	window before the game's heap's own, which never gives it back) */
	if (size >= H2_HEAP_OUTSIDE_MINIMUM)
	{
		if (!(pointer = h2_heap_take_from(0, size, 1)))
			pointer = h2_heap_outside_take(size);
		if (pointer)
		{
			h2_heap_census_note(pointer, size, asker);
			return pointer;
		}
	}
#endif
	pointer = h2_heap_take(0, size);

	if (!pointer)
	{
		static int told;

		if (!told)
		{
			told = 1;
			platform_log("halo2: the heap is full (%lu KB in use, %lu KB asked): the C library's from here, which a "
				"32-bit field cannot hold", (unsigned long)((h2_heap_in_use + h2_heap_large_in_use) >> 10),
				(unsigned long)(size >> 10));
			h2_heap_census("the heap full");
		}
#ifdef HALO_VITA
		if (!(pointer = h2_heap_outside_take(size)))
#endif
		pointer = malloc(size);
	}
	h2_heap_census_note(pointer, size, asker);
	return pointer;
}

__attribute__((noinline)) void *h2_heap_malloc(size_t size)
{
	return h2_heap_malloc_for(size, __builtin_return_address(0));
}

__attribute__((noinline)) void *h2_heap_aligned_alloc(size_t alignment, size_t size)
{
	void *pointer = h2_heap_take(alignment, size);

	h2_heap_census_note(pointer, size, __builtin_return_address(0));
	return pointer;
}

__attribute__((noinline)) void *h2_heap_calloc(size_t count, size_t size)
{
	void *pointer;

	if (size && count > ((size_t)-1) / size)
		return NULL;
	if ((pointer = h2_heap_malloc_for(count * size, __builtin_return_address(0))) != NULL)
		memset(pointer, 0, count * size);
	return pointer;
}

/* (h2_heap.h) a make's scratch: outside the window first on the Vita
(HALO_H2_HEAP_SCRATCH_OUTSIDE=0: the heap's, as before) */
__attribute__((noinline)) void *h2_heap_scratch_malloc(size_t size)
{
#ifdef HALO_VITA
	static int outside = -1;
	void *pointer;

	if (outside < 0)
		outside = !getenv("HALO_H2_HEAP_SCRATCH_OUTSIDE") || atoi(getenv("HALO_H2_HEAP_SCRATCH_OUTSIDE")) != 0;
	if (outside && ((pointer = h2_heap_scratch_take(size)) != NULL || (pointer = h2_heap_outside_take(size)) != NULL))
	{
		h2_heap_census_note(pointer, size, __builtin_return_address(0));
		return pointer;
	}
#endif
	return h2_heap_malloc_for(size, __builtin_return_address(0));
}

__attribute__((noinline)) void *h2_heap_scratch_calloc(size_t count, size_t size)
{
	void *pointer;

	if (size && count > ((size_t)-1) / size)
		return NULL;
	if ((pointer = h2_heap_scratch_malloc(count * size)) != NULL)
		memset(pointer, 0, count * size);
	return pointer;
}

/* the block's size, and (the lock held) whose it is: 1 a chunk's, 2 the
game's heap's own, 0 the C library's */
static int h2_heap_kind(void *pointer, size_t *had)
{
	if (h2_heap_owns(pointer))
	{
		*had = tlsf_block_size(pointer);
		return 1;
	}
	if (h2_heap_in_window(pointer))
	{
		*had = xbox_heap_capacity(pointer);
		return 2;
	}
#ifdef HALO_VITA
	if (h2_heap_scratch_owns(pointer))
	{
		*had = tlsf_block_size(pointer);
		return 4;
	}
	{
		int k = h2_heap_outside_find(pointer);

		if (k >= 0)
		{
			*had = h2_heap_outside[k].size;
			return 3;
		}
	}
#endif
	*had = 0;
	return 0;
}

void h2_heap_free(void *pointer)
{
	size_t had;
	int kind;

	if (!pointer)
		return;
	pthread_mutex_lock(&h2_heap_lock);
	h2_heap_census_forget(pointer);
	kind = h2_heap_kind(pointer, &had);
	if (kind == 1)
	{
		h2_heap_in_use -= had;
		if (had < (1 << 20))
			h2_heap_small_in_use -= had;
		tlsf_free(h2_heap_tlsf, pointer);
	}
	else if (kind == 2)
	{
		h2_heap_large_in_use -= had < h2_heap_large_in_use ? had : h2_heap_large_in_use;
	}
#ifdef HALO_VITA
	else if (kind == 3)
	{
		int k = h2_heap_outside_find(pointer);

		vita_host_block_free(h2_heap_outside[k].uid);
		h2_heap_outside[k].base = NULL;
		h2_heap_outside_in_use -= had;
	}
	else if (kind == 4)
		h2_heap_scratch_give(pointer);
#endif
	pthread_mutex_unlock(&h2_heap_lock);
	if (kind == 2)
		xbox_heap_free(pointer);
	else if (!kind)
		free(pointer);
}

__attribute__((noinline)) void *h2_heap_realloc(void *pointer, size_t size)
{
	void *moved;
	size_t had;
	int kind;

	if (!pointer)
		return h2_heap_malloc_for(size, __builtin_return_address(0));
	if (!size)
	{
		h2_heap_free(pointer);
		return NULL;
	}
	pthread_mutex_lock(&h2_heap_lock);
	kind = h2_heap_kind(pointer, &had);
	pthread_mutex_unlock(&h2_heap_lock);
	if (!kind)
		return realloc(pointer, size); /* (the C library's block stays the C library's) */
	if (size <= had)
		return pointer;
	/* (a block outside the window - a make's scratch - grows outside it) */
	if (!(moved = kind >= 3 ? h2_heap_scratch_malloc(size) : h2_heap_malloc_for(size, __builtin_return_address(0))))
		return NULL;
	memcpy(moved, pointer, had < size ? had : size);
	h2_heap_free(pointer);
	return moved;
}

unsigned int h2_heap_address_for(void const *data, size_t size, void **copy)
{
	*copy = NULL;
	if (!data)
		return 0;
	if (h2_heap_in_window(data))
		return (unsigned int)(uintptr_t)data - xbox_address_space_base;
	if (!(*copy = h2_heap_malloc(size)) || !h2_heap_in_window(*copy))
	{
		h2_heap_free(*copy);
		*copy = NULL;
		return 0;
	}
	memcpy(*copy, data, size);
	return (unsigned int)(uintptr_t)*copy - xbox_address_space_base;
}

/* ---------- (debug, HALO_HEAP_LEDGER=n) what the memory is at a moment the
log names - a menu shown, a level in, a level gone -, for a ledger of what
each level leaves behind: this heap's chunks (in use, freed, the largest
freed piece), its blocks outside the window, the game's own heap
(xbox_heap.c) and the console's free memory. 2: the holders by line too */
struct h2_heap_ledger_walk
{
	size_t used, free, largest;
	unsigned int used_count, free_count;
};

static void h2_heap_ledger_block(void *pointer, size_t size, int used, void *user)
{
	struct h2_heap_ledger_walk *walk = user;

	(void)pointer;
	if (used)
	{
		walk->used += size;
		walk->used_count++;
	}
	else
	{
		walk->free += size;
		walk->free_count++;
		if (size > walk->largest)
			walk->largest = size;
	}
}

int h2_heap_ledger_on(void)
{
	static int on = -1;

	if (on < 0)
		on = getenv("HALO_HEAP_LEDGER") ? atoi(getenv("HALO_HEAP_LEDGER")) : 0;
	return on;
}

/* (detail: 1 the lines alone - the console's heartbeat asks so -, 0 as HALO_HEAP_LEDGER says) */
void h2_heap_ledger_detail(char const *what, int detail)
{
	void xbox_heap_ledger(char const *what, int detail);
	struct h2_heap_ledger_walk walk;
	size_t outside = 0, scratch = 0;
	unsigned int outside_count = 0, kept_count = 0;
	int k;

	if (!h2_heap_ledger_on())
		return;
	if (!detail)
		detail = h2_heap_ledger_on();
	memset(&walk, 0, sizeof(walk));
	pthread_mutex_lock(&h2_heap_lock);
	if (h2_heap_tlsf)
	{
		/* (the first chunk is the pool TLSF was made with; the later ones follow their own headers) */
		tlsf_walk_pool(tlsf_get_pool(h2_heap_tlsf), h2_heap_ledger_block, &walk);
		for (k = 1; k < h2_heap_chunk_count; k++)
			tlsf_walk_pool(h2_heap_chunks[k], h2_heap_ledger_block, &walk);
	}
#ifdef HALO_VITA
	outside = h2_heap_outside_in_use;
	scratch = h2_heap_scratch.in_use;
	for (k = 0; k < H2_HEAP_OUTSIDE_MAXIMUM; k++)
		outside_count += h2_heap_outside[k].base != NULL;
	for (k = 0; k < H2_HEAP_KEPT_MAXIMUM; k++)
		kept_count += h2_heap_kept[k].base != NULL;
#endif
	platform_log("heap ledger (%s): the modes' heap: %d chunks; in use %lu KB in %u blocks; freed %lu KB in %u pieces (the "
		"largest %lu KB); %lu KB in blocks of the game's heap's own; outside the window %lu KB in %u blocks, scratch %lu KB, "
		"%u kept blocks", what, h2_heap_chunk_count, (unsigned long)(walk.used >> 10), walk.used_count,
		(unsigned long)(walk.free >> 10), walk.free_count, (unsigned long)(walk.largest >> 10),
		(unsigned long)(h2_heap_large_in_use >> 10), (unsigned long)(outside >> 10), outside_count,
		(unsigned long)(scratch >> 10), kept_count);
	pthread_mutex_unlock(&h2_heap_lock);
	xbox_heap_ledger(what, detail);
#ifdef HALO_VITA
	{
		void vita_host_memory_ledger(char const *what);

		vita_host_memory_ledger(what);
	}
#endif
#ifdef HALO_VITA
	{
		void h3_sound_pack_ledger(char const *what);

		h3_sound_pack_ledger(what);
	}
	if (detail >= 2)
	{
		void platform_contiguous_ledger(char const *what);

		platform_contiguous_ledger(what);
	}
#endif
	if (detail >= 3)
		h2_heap_census(what);
}

void h2_heap_ledger(char const *what)
{
	h2_heap_ledger_detail(what, 0);
}

/* (halo2_mode.c, a dedicated server's) nothing given back on a windowed console */
unsigned long h2_heap_trim(void)
{
	return 0;
}

#else

/* the heap's ranges, as Xbox addresses */
static struct
{
	unsigned int base, size;
} const h2_heap_ranges[] =
{
	{ 0xC0000000U, 0x3FF00000U },
	{ 0x01000000U, 0x3F000000U },
};

static pthread_mutex_t h2_heap_lock = PTHREAD_MUTEX_INITIALIZER;
static tlsf_t h2_heap_tlsf;
static int h2_heap_ranges_mapped;
static size_t h2_heap_in_use, h2_heap_peak;

/* (the lock held) the next range mapped and given to the heap; FALSE when
there is none left */
static int h2_heap_grow(void)
{
	void *range;
	unsigned int base, size;

	if (h2_heap_ranges_mapped >= (int)(sizeof(h2_heap_ranges) / sizeof(*h2_heap_ranges)))
		return 0;
	base = h2_heap_ranges[h2_heap_ranges_mapped].base;
	size = h2_heap_ranges[h2_heap_ranges_mapped].size;
	h2_heap_ranges_mapped++;
	range = xbox_pointer(base);
	if (mmap(range, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != range)
	{
		platform_log("halo2: the heap's range 0x%08x to 0x%08x could not be mapped", base, base + size);
		return 0;
	}
	if (!h2_heap_tlsf)
	{
		h2_heap_tlsf = tlsf_create_with_pool(range, size);
		if (!h2_heap_tlsf)
			return 0;
	}
	else if (!tlsf_add_pool(h2_heap_tlsf, range, size))
		return 0;
	platform_log("halo2: the heap has 0x%08x to 0x%08x of the Xbox address space (%u MB)", base, base + size,
		size >> 20);
	return 1;
}

static int h2_heap_owns(void const *pointer)
{
	unsigned long long offset = (unsigned long long)(uintptr_t)pointer - (unsigned long long)XBOX_ADDRESS_SPACE_BASE;
	int k;

	if (!pointer || offset >= XBOX_ADDRESS_SPACE_SIZE)
		return 0;
	for (k = 0; k < h2_heap_ranges_mapped; k++)
	{
		if (offset >= h2_heap_ranges[k].base && offset - h2_heap_ranges[k].base < h2_heap_ranges[k].size)
			return 1;
	}
	return 0;
}

void *h2_heap_malloc(size_t size)
{
	void *pointer = NULL;

	pthread_mutex_lock(&h2_heap_lock);
	do
	{
		if (h2_heap_tlsf && (pointer = tlsf_malloc(h2_heap_tlsf, size ? size : 1)) != NULL)
			break;
	}
	while (h2_heap_grow());
	if (pointer)
	{
		h2_heap_in_use += tlsf_block_size(pointer);
		if (h2_heap_in_use > h2_heap_peak)
			h2_heap_peak = h2_heap_in_use;
	}
	pthread_mutex_unlock(&h2_heap_lock);
	if (!pointer)
	{
		static int told;

		if (!told)
		{
			told = 1;
			platform_log("halo2: the heap is full (%lu MB in use): the C library's from here, which a 32-bit "
				"field cannot hold", (unsigned long)(h2_heap_in_use >> 20));
		}
		pointer = malloc(size);
	}
	return pointer;
}

void *h2_heap_aligned_alloc(size_t alignment, size_t size)
{
	void *pointer = NULL;

	pthread_mutex_lock(&h2_heap_lock);
	do
	{
		if (h2_heap_tlsf && (pointer = tlsf_memalign(h2_heap_tlsf, alignment, size ? size : 1)) != NULL)
			break;
	}
	while (h2_heap_grow());
	if (pointer)
	{
		h2_heap_in_use += tlsf_block_size(pointer);
		if (h2_heap_in_use > h2_heap_peak)
			h2_heap_peak = h2_heap_in_use;
	}
	pthread_mutex_unlock(&h2_heap_lock);
	return pointer;
}

void *h2_heap_calloc(size_t count, size_t size)
{
	void *pointer;

	if (size && count > ((size_t)-1) / size)
		return NULL;
	if ((pointer = h2_heap_malloc(count * size)) != NULL)
		memset(pointer, 0, count * size);
	return pointer;
}

/* (h2_heap.h) a level make's scratch: the heap's own on a computer */
void *h2_heap_scratch_malloc(size_t size)
{
	return h2_heap_malloc(size);
}

void *h2_heap_scratch_calloc(size_t count, size_t size)
{
	return h2_heap_calloc(count, size);
}

void h2_heap_free(void *pointer)
{
	if (!pointer)
		return;
	if (!h2_heap_owns(pointer))
	{
		free(pointer);
		return;
	}
	pthread_mutex_lock(&h2_heap_lock);
	h2_heap_in_use -= tlsf_block_size(pointer);
	tlsf_free(h2_heap_tlsf, pointer);
	pthread_mutex_unlock(&h2_heap_lock);
}

void *h2_heap_realloc(void *pointer, size_t size)
{
	void *moved;
	size_t had = 0;

	if (!pointer)
		return h2_heap_malloc(size);
	if (!size)
	{
		h2_heap_free(pointer);
		return NULL;
	}
	if (h2_heap_owns(pointer))
	{
		pthread_mutex_lock(&h2_heap_lock);
		had = tlsf_block_size(pointer);
		moved = tlsf_realloc(h2_heap_tlsf, pointer, size);
		if (moved)
		{
			h2_heap_in_use = h2_heap_in_use - had + tlsf_block_size(moved);
			if (h2_heap_in_use > h2_heap_peak)
				h2_heap_peak = h2_heap_in_use;
		}
		pthread_mutex_unlock(&h2_heap_lock);
		if (moved)
			return moved;
	}
	else
		return realloc(pointer, size); /* (the C library's block stays the C library's) */
	/* (no room where it is: moved) */
	if (!(moved = h2_heap_malloc(size)))
		return NULL;
	memcpy(moved, pointer, had < size ? had : size);
	h2_heap_free(pointer);
	return moved;
}

unsigned int h2_heap_address_for(void const *data, size_t size, void **copy)
{
	unsigned long long offset = (unsigned long long)(uintptr_t)data - (unsigned long long)XBOX_ADDRESS_SPACE_BASE;

	*copy = NULL;
	if (!data)
		return 0;
	if (offset < XBOX_ADDRESS_SPACE_SIZE)
		return (unsigned int)offset;
	if (!(*copy = h2_heap_malloc(size)) || !h2_heap_owns(*copy))
	{
		h2_heap_free(*copy);
		*copy = NULL;
		return 0;
	}
	memcpy(*copy, data, size);
	return (unsigned int)((uintptr_t)*copy - (uintptr_t)XBOX_ADDRESS_SPACE_BASE);
}


#ifndef _WIN32
#include <unistd.h>
/* (the C library may declare madvise only for _GNU_SOURCE or _BSD_SOURCE;
MADV_DONTNEED is 4 on Linux, the BSDs and macOS) */
int madvise(void *address, size_t length, int advice);
#ifndef MADV_DONTNEED
#define MADV_DONTNEED 4
#endif

/* (h2_heap_trim) a free block's pages given back: those wholly inside it past
its free-list links (its first 16 bytes) and short of the next block's link
to it (its last 8) - TLSF's own words in a free block */
static void h2_heap_trim_block(void *pointer, size_t size, int used, void *user)
{
	uintptr_t page = (uintptr_t)sysconf(_SC_PAGESIZE) - 1;
	uintptr_t start = ((uintptr_t)pointer + 16 + page) & ~page;
	uintptr_t end = ((uintptr_t)pointer + size - 8) & ~page;

	if (used || size < 64 * 1024 || end <= start)
		return;
	if (madvise((void *)start, end - start, MADV_DONTNEED) == 0)
		*(size_t *)user += end - start;
}

/* (a dedicated server, after a level loads: h2_map_source_headless) the heap's
free blocks' memory given back to the system. TLSF keeps what was freed
resident, so a level's make - a Halo 3 level's peaks past a gigabyte - kept
its peak for as long as the server ran. A page given back reads as zeros;
a free block's bytes are nobody's (calloc clears its own). The KB given back */
unsigned long h2_heap_trim(void)
{
	size_t given = 0;
	int k;

	pthread_mutex_lock(&h2_heap_lock);
	for (k = 0; h2_heap_tlsf && k < h2_heap_ranges_mapped; k++)
	{
		pool_t pool = k ? (pool_t)xbox_pointer(h2_heap_ranges[k].base) : tlsf_get_pool(h2_heap_tlsf);

		tlsf_walk_pool(pool, h2_heap_trim_block, &given);
	}
	pthread_mutex_unlock(&h2_heap_lock);
	return (unsigned long)(given >> 10);
}
#else
unsigned long h2_heap_trim(void)
{
	return 0;
}
#endif
#endif

char *h2_heap_strdup(char const *text)
{
	size_t length = strlen(text) + 1;
	char *copy = h2_heap_malloc(length);

	if (copy)
		memcpy(copy, text, length);
	return copy;
}

#endif
