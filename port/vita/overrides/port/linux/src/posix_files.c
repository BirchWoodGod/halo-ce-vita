/*
POSIX_FILES.C

glibc file system helpers for the platform layer (see posix.h). Built with
the host ABI and _FILE_OFFSET_BITS=64.
*/

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "posix.h"

static void split64(unsigned long long value, posix_ulong *low, posix_ulong *high)
{
	*low = (posix_ulong)(value & 0xffffffffULL);
	*high = (posix_ulong)(value >> 32);
}

static void fill_information(const struct stat *st, struct posix_file_information *information)
{
	memset(information, 0, sizeof(*information));
	if (S_ISDIR(st->st_mode))
		information->flags |= _posix_file_is_directory;
	if (!(st->st_mode & S_IWUSR))
		information->flags |= _posix_file_is_read_only;
	split64((unsigned long long)st->st_size, &information->size_low, &information->size_high);
#if defined(__vita__)
	/* (VitaSDK's newlib: whole seconds only) */
	information->modification_seconds = (posix_ulong)st->st_mtime;
	information->access_seconds = (posix_ulong)st->st_atime;
	information->creation_seconds = (posix_ulong)st->st_ctime;
#elif defined(__APPLE__)
	information->modification_seconds = (posix_ulong)st->st_mtimespec.tv_sec;
	information->modification_nanoseconds = (posix_ulong)st->st_mtimespec.tv_nsec;
	information->access_seconds = (posix_ulong)st->st_atimespec.tv_sec;
	information->access_nanoseconds = (posix_ulong)st->st_atimespec.tv_nsec;
	information->creation_seconds = (posix_ulong)st->st_birthtimespec.tv_sec;
	information->creation_nanoseconds = (posix_ulong)st->st_birthtimespec.tv_nsec;
#else
	information->modification_seconds = (posix_ulong)st->st_mtim.tv_sec;
	information->modification_nanoseconds = (posix_ulong)st->st_mtim.tv_nsec;
	information->access_seconds = (posix_ulong)st->st_atim.tv_sec;
	information->access_nanoseconds = (posix_ulong)st->st_atim.tv_nsec;
	/* Linux has no portable creation time; the change time is the closest */
	information->creation_seconds = (posix_ulong)st->st_ctim.tv_sec;
	information->creation_nanoseconds = (posix_ulong)st->st_ctim.tv_nsec;
#endif
}

int posix_stat(const char *path, struct posix_file_information *information)
{
	struct stat st;

	if (stat(path, &st) != 0)
		return -1;
	fill_information(&st, information);
	return 0;
}

int posix_fstat(int descriptor, struct posix_file_information *information)
{
	struct stat st;

	if (fstat(descriptor, &st) != 0)
		return -1;
	fill_information(&st, information);
	return 0;
}

int posix_set_file_times(const char *path,
	posix_ulong access_seconds, posix_ulong access_nanoseconds,
	posix_ulong modification_seconds, posix_ulong modification_nanoseconds)
{
	struct timespec times[2];

	times[0].tv_sec = (time_t)access_seconds;
	times[0].tv_nsec = access_seconds ? (int)access_nanoseconds : UTIME_OMIT;
	times[1].tv_sec = (time_t)modification_seconds;
	times[1].tv_nsec = modification_seconds ? (int)modification_nanoseconds : UTIME_OMIT;
	return utimensat(AT_FDCWD, path, times, 0);
}

#ifdef __vita__
/* VitaSDK's newlib has a 32-bit off_t, and its lseek seeks with
sceIoLseek32: a position past 2 GB (a disc image's maps, xiso.c) is set on
the file's own handle instead, which the C library reads and writes from.
Its descriptor table's entry starts with that handle and the entry's kind
(0 a file), as the SDK's newlib lays it out */
struct vita_descriptor
{
	int handle;
	unsigned char kind;
};
struct vita_descriptor *__vita_fd_grab(int descriptor);
int __vita_fd_drop(struct vita_descriptor *entry);
long long sceIoLseek(int handle, long long offset, int whence);
#endif

int posix_seek(int descriptor, posix_long offset_low, posix_long offset_high, int whence,
	posix_ulong *position_low, posix_ulong *position_high)
{
#ifdef __vita__
	long long wide = (long long)(((unsigned long long)(posix_ulong)offset_high << 32) | (posix_ulong)offset_low);
	struct vita_descriptor *entry = __vita_fd_grab(descriptor);
	long long position = -1;

	if (!entry)
		return -1;
	if (entry->kind == 0)
		position = sceIoLseek(entry->handle, wide, whence);
	__vita_fd_drop(entry);
	if (position < 0)
		return -1;
	split64((unsigned long long)position, position_low, position_high);
	return 0;
#else
	off_t offset = (off_t)(((unsigned long long)(posix_ulong)offset_high << 32) | (posix_ulong)offset_low);
	off_t result = lseek(descriptor, offset, whence);

	if (result == (off_t)-1)
		return -1;
	split64((unsigned long long)result, position_low, position_high);
	return 0;
#endif
}

int posix_truncate(int descriptor, posix_ulong size_low, posix_ulong size_high)
{
	return ftruncate(descriptor, (off_t)(((unsigned long long)size_high << 32) | size_low));
}

int posix_disk_space(const char *path,
	posix_ulong *free_low, posix_ulong *free_high,
	posix_ulong *total_low, posix_ulong *total_high)
{
	struct statvfs st;

	if (statvfs(path, &st) != 0)
		return -1;
	split64((unsigned long long)st.f_bavail * st.f_frsize, free_low, free_high);
	split64((unsigned long long)st.f_blocks * st.f_frsize, total_low, total_high);
	return 0;
}

int posix_set_read_only(const char *path, int read_only)
{
	struct stat st;
	mode_t mode;

	if (stat(path, &st) != 0)
		return -1;
	mode = st.st_mode & 07777;
	mode = read_only ? (mode & ~(mode_t)0222) : (mode | S_IWUSR);
	return chmod(path, mode);
}

int posix_is_link(const char *path)
{
	struct stat st;

	return lstat(path, &st) == 0 && S_ISLNK(st.st_mode);
}

int posix_make_directory_at(int directory, const char *name)
{
	return mkdirat(directory, name, 0755);
}

int posix_is_link_at(int directory, const char *name)
{
	struct stat st;

	return fstatat(directory, name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISLNK(st.st_mode);
}

int posix_rename_directory(const char *from, const char *to)
{
	struct stat st;

	/* (rename replaces an empty directory: never one that is there) */
	if (lstat(to, &st) == 0)
		return -1;
	return rename(from, to);
}

int posix_move_link(const char *from, const char *to, int levels)
{
	char target[4096], moved[4100];
	struct stat before, after;
	ssize_t length = readlink(from, target, sizeof(target) - 1);
	int absolute;

	if (length <= 0 || stat(from, &before) != 0)
		return 0;
	target[length] = '\0';
	absolute = target[0] == '/';
	if (absolute)
	{
		if (rename(from, to) != 0)
			return 0;
	}
	else
	{
		if (levels > 0)
			snprintf(moved, sizeof(moved), "../%s", target);
		else if (!strncmp(target, "../", 3))
			snprintf(moved, sizeof(moved), "%s", target + 3);
		else
			return 0;
		if (symlink(moved, to) != 0)
			return 0;
	}
	if (stat(to, &after) != 0 || after.st_dev != before.st_dev || after.st_ino != before.st_ino)
	{
		if (absolute)
			rename(to, from);
		else
			unlink(to);
		return 0;
	}
	if (!absolute)
		unlink(from);
	return 1;
}

int posix_make_directory_link(const char *target, const char *path)
{
	return symlink(target, path);
}

int posix_remove_link(const char *path)
{
	return unlink(path);
}

int posix_sync(int descriptor)
{
#ifdef __APPLE__
	/* (fsync leaves the data in the drive's own cache on macOS; a file
	system that has no F_FULLFSYNC still gets the fsync) */
	if (fcntl(descriptor, F_FULLFSYNC) == 0)
		return 0;
#endif
	return fsync(descriptor);
}

int posix_stream_owner_only(void *stream)
{
	return fchmod(fileno((FILE *)stream), 0600);
}

int posix_replace_file(const char *from, const char *to)
{
	return rename(from, to);
}

int posix_temporary_path(const char *path, char *temporary, posix_ulong size)
{
	int length = snprintf(temporary, size, "%s.%ld.new", path, (long)getpid());

	return length > 0 && (posix_ulong)length < size;
}

int posix_make_directory(const char *path)
{
#ifdef __ANDROID__
	/* readable by the shell user (adb), for managing saves in the app's
	external storage (port/android/host/host_main.c) */
	if (mkdir(path, 0775) != 0)
		return -1;
	chmod(path, 02775);
	return 0;
#else
	return mkdir(path, 0755);
#endif
}

#ifdef __LP64__
/* The Android port calls this file from 32-bit guest code, which cannot
hold a 64-bit DIR pointer: directory streams are small handles there. */
#include <pthread.h>

#define DIRECTORY_HANDLE_COUNT 64

static DIR *directory_handles[DIRECTORY_HANDLE_COUNT];
static pthread_mutex_t directory_handle_lock = PTHREAD_MUTEX_INITIALIZER;

static void *directory_handle_new(DIR *directory)
{
	unsigned long index;

	if (!directory)
		return NULL;
	pthread_mutex_lock(&directory_handle_lock);
	for (index = 0; index < DIRECTORY_HANDLE_COUNT; index++)
	{
		if (!directory_handles[index])
		{
			directory_handles[index] = directory;
			pthread_mutex_unlock(&directory_handle_lock);
			return (void *)(index + 1);
		}
	}
	pthread_mutex_unlock(&directory_handle_lock);
	closedir(directory);
	return NULL;
}

static DIR *directory_from_handle(void *handle, int release)
{
	unsigned long index = (unsigned long)handle - 1;
	DIR *directory = NULL;

	if (index >= DIRECTORY_HANDLE_COUNT)
		return NULL;
	pthread_mutex_lock(&directory_handle_lock);
	directory = directory_handles[index];
	if (release)
		directory_handles[index] = NULL;
	pthread_mutex_unlock(&directory_handle_lock);
	return directory;
}
#else
#define directory_handle_new(directory) ((void *)(directory))
#define directory_from_handle(handle, release) ((DIR *)(handle))
#endif

void *posix_directory_open(const char *path)
{
	return directory_handle_new(opendir(path));
}

int posix_directory_next(void *directory, char *name, posix_ulong name_size)
{
	DIR *stream = directory_from_handle(directory, 0);
	struct dirent *entry;

	if (!stream)
		return 0;
	while ((entry = readdir(stream)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		if (strlen(entry->d_name) + 1 > name_size)
			continue;
		strcpy(name, entry->d_name);
		return 1;
	}
	return 0;
}

void posix_directory_close(void *directory)
{
	DIR *stream = directory_from_handle(directory, 1);

	if (stream)
		closedir(stream);
}

int posix_find_entry_case_insensitive(const char *directory, const char *name,
	char *result, posix_ulong result_size)
{
	DIR *handle = opendir(*directory ? directory : ".");
	struct dirent *entry;
	int found = 0;

	if (!handle)
		return 0;
	while ((entry = readdir(handle)) != NULL)
	{
		if (!strcasecmp(entry->d_name, name) && strlen(entry->d_name) + 1 <= result_size)
		{
			strcpy(result, entry->d_name);
			found = 1;
			break;
		}
	}
	closedir(handle);
	return found;
}

/* ---------- symbols */

#include <stdio.h>

#ifdef __vita__
/* (no dladdr on the Vita: the address alone, which the program's map file
names, build/vita/warthog.map) */
void posix_describe_address(void *address, char *buffer, posix_ulong size)
{
	snprintf(buffer, size, "%p ?????", address);
}
#else
#include <dlfcn.h>

/* Describe a code address as "symbol+offset" without allocating (the game's
stack dump runs inside its own allocator's assertions). */
void posix_describe_address(void *address, char *buffer, posix_ulong size)
{
	Dl_info information;

	if (dladdr(address, &information) && information.dli_sname)
	{
		snprintf(buffer, size, "%p %s+%lu", address, information.dli_sname,
			(unsigned long)((char *)address - (char *)information.dli_saddr));
	}
	else
	{
		snprintf(buffer, size, "%p ?????", address);
	}
}

/* a code address's module (its file name) and the offset in it, which the
build's symbols name whatever address the module was loaded at; 0 if no
module has it (source/bitmaps/bitmaps.c) */
int posix_code_address_offset(void const *address, char *module, unsigned long module_size,
	unsigned long long *offset)
{
	Dl_info information;
	const char *name;

	if (!dladdr(address, &information) || !information.dli_fname || !information.dli_fbase)
		return 0;
	name = strrchr(information.dli_fname, '/');
	snprintf(module, module_size, "%s", name ? name + 1 : information.dli_fname);
	*offset = (unsigned long long)((char const *)address - (char const *)information.dli_fbase);
	return 1;
}

#endif

#ifdef __vita__
/* (no dladdr on the Vita: no module named) */
int posix_code_address_offset(void const *address, char *module, unsigned long module_size,
	unsigned long long *offset)
{
	(void)address;
	(void)module;
	(void)module_size;
	(void)offset;
	return 0;
}
#endif

int posix_thread_processor_microseconds(posix_ulong *microseconds)
{
#ifdef CLOCK_THREAD_CPUTIME_ID
	struct timespec now;

	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now) == 0)
	{
		*microseconds = (posix_ulong)((unsigned long long)now.tv_sec * 1000000u + (unsigned long long)now.tv_nsec / 1000u);
		return 1;
	}
#endif
	*microseconds = 0;
	return 0;
}
