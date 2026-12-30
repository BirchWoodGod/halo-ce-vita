/*
H2_MEMORY_FILES.C

(port) Halo 2 mode writes no file. Project Ark's units keep what they make
for later - the kit (h2kit.pack, made from the player's Halo CE map), the
rooms its direct levels came to, the builder's spill, the emblems - in its
levels folder; here everything they write by an Xbox path (x:\...) is kept
in memory for the run instead, and read back from there: each file an
anonymous memory file of Linux's (memfd_create), whose bytes are the
kernel's to hold - in memory, never on disk, and outside the 32-bit game's
crowded address space, where the kit's 32 MB had no room beside a level's
make. Nothing they make
lands in the data or save roots, so no converted level or cache is ever on
disk: each Halo 2 level is made from the player's MCC map as it loads.
A profile's own Halo 2 progress and saved game (u:\...\campaign_h2.txt,
savegame_h2.bin) are the player's, kept on disk as the game keeps them
(player_file).

h2_port.h routes the units' fopen, remove and rename here. A read of a path
nothing was written to goes to the file as before (the player's MCC maps
and .dat files, read in place). A host path (a test tool's dump, given by
an environment switch) is the tool's own, written as asked.
*/

#define H2_MEMORY_FILES_IMPLEMENTATION
/* (no cseries.h: the C library's own allocator and file calls) */

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>

#undef fopen
#undef remove
#undef rename
/* (the C library's heap, on the 64-bit builds too: the files' bytes are
never in a field of the game's, h2_heap.h) */
#undef malloc
#undef calloc
#undef realloc
#undef free
#undef strdup

#ifdef _WIN32
/* (the Windows platform layer's names for the Xbox path calls: windows_crt.c) */
#define halo_linux_fopen halo_windows_fopen
#define halo_linux_remove halo_windows_remove
#endif
FILE *halo_linux_fopen(const char *path, const char *mode);

/* (glibc's fopencookie, which this build's strict headers leave out: its
functions' table and seek offset as glibc declares them) */
typedef long long memory_offset;
struct memory_cookie_functions
{
	ssize_t (*read)(void *cookie, char *buffer, size_t size);
	ssize_t (*write)(void *cookie, char const *buffer, size_t size);
	int (*seek)(void *cookie, memory_offset *offset, int whence);
	int (*close)(void *cookie);
};
FILE *fopencookie(void *cookie, char const *mode, struct memory_cookie_functions functions);
void platform_log(char const *format, ...);

struct memory_file
{
	struct memory_file *next;
	char *name;            /* the path folded: lower case, '\\' */
	int fd;                /* an anonymous memory file's (memfd_create): its
	                          bytes in the kernel's memory, never on disk, and
	                          none of the 32-bit game's address space */
	size_t size;
	long users;            /* the streams open on it */
	int listed;            /* in the folder (FALSE once removed) */
};

struct memory_stream
{
	struct memory_file *file;
	size_t position;
	int append, writes;
};

/* (Linux's, declared here: this build's strict headers leave them out) */
int memfd_create(char const *name, unsigned int flags);
ssize_t pread64(int fd, void *buffer, size_t count, long long offset);
ssize_t pwrite64(int fd, void const *buffer, size_t count, long long offset);
int ftruncate64(int fd, long long length);
int close(int fd);

static pthread_mutex_t memory_lock = PTHREAD_MUTEX_INITIALIZER;
static struct memory_file *memory_files;
static size_t memory_bytes, memory_peak;

static int xbox_path(char const *path)
{
	return path && ((path[0] >= 'a' && path[0] <= 'z') || (path[0] >= 'A' && path[0] <= 'Z')) && path[1] == ':' &&
		(path[2] == '\\' || path[2] == '/');
}

/* a player's own file, which is kept on disk as any game keeps a player's
progress: a profile's (the u: drive) Halo 2 campaign progress and saved
game (h2_progress.c's campaign_h2.txt, h2_port_stubs.c's savegame_h2.bin, and
Halo 3's and ODST's savegame_h3.bin and savegame_odst.bin), and
titles.txt, the player's profile for each game (title_profile.c), and
Halo 3's own settings (h3_menu.c's halo3_profile.txt: brightness, controls,
subtitles, armour) - the game's state, not a made level) */
static int player_file(char const *path)
{
	char const *last = strrchr(path, '\\'), *slash = strrchr(path, '/');

	if (slash > last)
		last = slash;
	last = last ? last + 1 : path;
	return (path[0] == 'u' || path[0] == 'U') && (!strcasecmp(last, "campaign_h2.txt") || !strcasecmp(last, "savegame_h2.bin") ||
		!strcasecmp(last, "savegame_h3.bin") || !strcasecmp(last, "savegame_odst.bin") ||
		!strcasecmp(last, "titles.txt") || !strcasecmp(last, "halo3_profile.txt"));
}

static char *fold(char const *path)
{
	size_t length = strlen(path), i;
	char *name = malloc(length + 1);

	if (!name)
		return NULL;
	for (i = 0; i <= length; i++)
	{
		char c = path[i];

		name[i] = c == '/' ? '\\' : (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
	}
	return name;
}

/* (under memory_lock) */
static struct memory_file *find(char const *name)
{
	struct memory_file *file;

	for (file = memory_files; file; file = file->next)
		if (!strcmp(file->name, name))
			return file;
	return NULL;
}

static void unlist(struct memory_file *file)
{
	struct memory_file **link;

	for (link = &memory_files; *link; link = &(*link)->next)
		if (*link == file)
		{
			*link = file->next;
			break;
		}
	file->listed = 0;
}

static void release(struct memory_file *file)
{
	if (file->listed || file->users > 0)
		return;
	memory_bytes -= file->size;
	if (file->fd >= 0)
		close(file->fd);
	free(file->name);
	free(file);
}

static ssize_t stream_read(void *cookie, char *buffer, size_t size)
{
	struct memory_stream *stream = cookie;
	size_t count = 0;

	pthread_mutex_lock(&memory_lock);
	if (stream->position < stream->file->size)
	{
		ssize_t got;

		count = stream->file->size - stream->position;
		if (count > size)
			count = size;
		got = pread64(stream->file->fd, buffer, count, (long long)stream->position);
		count = got > 0 ? (size_t)got : 0;
		stream->position += count;
	}
	pthread_mutex_unlock(&memory_lock);
	return (ssize_t)count;
}

static ssize_t stream_write(void *cookie, char const *buffer, size_t size)
{
	struct memory_stream *stream = cookie;
	struct memory_file *file = stream->file;
	size_t end;

	if (!stream->writes)
	{
		errno = EBADF;
		return -1;
	}
	pthread_mutex_lock(&memory_lock);
	if (stream->append)
		stream->position = file->size;
	end = stream->position + size;
	{
		size_t done = 0;

		while (done < size)
		{
			ssize_t put = pwrite64(file->fd, buffer + done, size - done, (long long)(stream->position + done));

			if (put <= 0)
			{
				pthread_mutex_unlock(&memory_lock);
				errno = ENOSPC;
				return done ? (ssize_t)done : -1;
			}
			done += (size_t)put;
		}
	}
	if (end > file->size)
	{
		memory_bytes += end - file->size;
		if (memory_bytes > memory_peak)
			memory_peak = memory_bytes;
	}
	stream->position = end;
	if (end > file->size)
		file->size = end;
	pthread_mutex_unlock(&memory_lock);
	return (ssize_t)size;
}

static int stream_seek(void *cookie, memory_offset *offset, int whence)
{
	struct memory_stream *stream = cookie;
	long long base, to;

	pthread_mutex_lock(&memory_lock);
	base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (long long)stream->position : (long long)stream->file->size;
	to = base + (long long)*offset;
	if (to >= 0)
		stream->position = (size_t)to;
	pthread_mutex_unlock(&memory_lock);
	if (to < 0)
	{
		errno = EINVAL;
		return -1;
	}
	*offset = (memory_offset)to;
	return 0;
}

static int stream_close(void *cookie)
{
	struct memory_stream *stream = cookie;

	pthread_mutex_lock(&memory_lock);
	stream->file->users--;
	release(stream->file);
	pthread_mutex_unlock(&memory_lock);
	free(stream);
	return 0;
}

static FILE *memory_open(char const *path, char const *mode)
{
	static struct memory_cookie_functions const functions = { stream_read, stream_write, stream_seek, stream_close };
	int writes = strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, '+');
	char *name = fold(path);
	struct memory_file *file;
	struct memory_stream *stream;
	FILE *result;

	if (!name)
		return NULL;
	pthread_mutex_lock(&memory_lock);
	file = find(name);
	if (!file && !writes)
	{
		/* (never written: the file itself) */
		pthread_mutex_unlock(&memory_lock);
		free(name);
		return halo_linux_fopen(path, mode);
	}
	if (!file && strchr(mode, 'r'))
	{
		/* ("r+" of a file nothing made here: the disk's is not written) */
		pthread_mutex_unlock(&memory_lock);
		free(name);
		errno = ENOENT;
		return NULL;
	}
	if (!file)
	{
		if (!(file = calloc(1, sizeof(*file))))
		{
			pthread_mutex_unlock(&memory_lock);
			free(name);
			return NULL;
		}
		file->name = name;
		name = NULL;
		if ((file->fd = memfd_create("halo2", 1 /* MFD_CLOEXEC */)) < 0)
		{
			pthread_mutex_unlock(&memory_lock);
			platform_log("halo2: %s cannot be kept in memory (memfd_create %d): not written", path, errno);
			free(file->name);
			free(file);
			errno = ENOSPC;
			return NULL;
		}
		file->listed = 1;
		file->next = memory_files;
		memory_files = file;
		platform_log("halo2: %s kept in memory (Halo 2 mode writes no file)", path);
	}
	free(name);
	if (strchr(mode, 'w') && file->size)
	{
		/* (made again from nothing) */
		ftruncate64(file->fd, 0);
		memory_bytes -= file->size;
		file->size = 0;
	}
	if (!(stream = calloc(1, sizeof(*stream))))
	{
		release(file);
		pthread_mutex_unlock(&memory_lock);
		return NULL;
	}
	stream->file = file;
	stream->append = strchr(mode, 'a') != NULL;
	stream->writes = writes;
	stream->position = stream->append ? file->size : 0;
	file->users++;
	pthread_mutex_unlock(&memory_lock);
	result = fopencookie(stream, mode, functions);
	if (!result)
	{
		pthread_mutex_lock(&memory_lock);
		file->users--;
		release(file);
		pthread_mutex_unlock(&memory_lock);
		free(stream);
	}
	return result;
}

FILE *h2_files_fopen(char const *path, char const *mode)
{
#ifdef HALO_VITA
	/* (the Vita has no memory for the mode's files - the kit alone is 32 MB:
	they are files on its card, as Project Ark's Vita builds kept them) */
	return halo_linux_fopen(path, mode);
#endif
	if (!path || !mode || !xbox_path(path) || player_file(path))
		return halo_linux_fopen(path, mode);
	return memory_open(path, mode);
}

int h2_files_remove(char const *path)
{
	char *name;
	struct memory_file *file;

#ifdef HALO_VITA
	{
		int halo_linux_remove(const char *path);

		return path && xbox_path(path) ? halo_linux_remove(path) : remove(path);
	}
#endif

	if (!path || !xbox_path(path))
		return remove(path);
	if (player_file(path))
	{
		int halo_linux_remove(const char *path);

		return halo_linux_remove(path);
	}
	if (!(name = fold(path)))
		return -1;
	pthread_mutex_lock(&memory_lock);
	file = find(name);
	if (file)
	{
		unlist(file);
		release(file);
	}
	pthread_mutex_unlock(&memory_lock);
	free(name);
	/* (a file of the disk's is never removed here) */
	if (!file)
		errno = ENOENT;
	return file ? 0 : -1;
}

int h2_files_rename(char const *old_path, char const *new_path)
{
	char *old_name, *new_name;
	struct memory_file *file, *there;

#ifdef HALO_VITA
	{
		int halo_linux_rename(const char *old_path, const char *new_path);

		return old_path && new_path && xbox_path(old_path) && xbox_path(new_path) ?
			halo_linux_rename(old_path, new_path) : rename(old_path, new_path);
	}
#endif

	if (!old_path || !new_path || !xbox_path(old_path) || !xbox_path(new_path))
		return rename(old_path, new_path);
	old_name = fold(old_path);
	new_name = fold(new_path);
	if (!old_name || !new_name)
	{
		free(old_name);
		free(new_name);
		return -1;
	}
	pthread_mutex_lock(&memory_lock);
	file = find(old_name);
	if (file)
	{
		if ((there = find(new_name)) != NULL && there != file)
		{
			unlist(there);
			release(there);
		}
		free(file->name);
		file->name = new_name;
		new_name = NULL;
	}
	pthread_mutex_unlock(&memory_lock);
	free(old_name);
	free(new_name);
	if (!file)
		errno = ENOENT;
	return file ? 0 : -1;
}

/* (h2_level.c: the levels folder is in memory, made by nothing) */
int h2_files_in_memory(void)
{
	return 1;
}

/* what the run keeps in memory now and at most, for the log */
void h2_files_memory_usage(unsigned long *bytes, unsigned long *peak)
{
	pthread_mutex_lock(&memory_lock);
	*bytes = (unsigned long)memory_bytes;
	*peak = (unsigned long)memory_peak;
	pthread_mutex_unlock(&memory_lock);
}
