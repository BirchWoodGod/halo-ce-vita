/*
XBOX_KERNEL.C

Win32/XAPI kernel services for the Linux build: handles, events, mutexes,
threads, asynchronous procedure calls, time, memory and debug output.
*/

#include "platform.h"
#include "posix.h"
#include "thread_stop.h"
#include "log_paths.h"
#include "port_config.h"
#ifdef HALO_SERVER
#include "server_log_quiet.h"
#endif

#include <errno.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#ifndef HALO_CONSOLE_XBOX_THREAD_MINIMUM_STACK
#define HALO_CONSOLE_XBOX_THREAD_MINIMUM_STACK 0x100000
#endif

#define PLATFORM_HANDLE_SIGNATURE 0x686e646cUL /* 'hndl' */

/* ---------- logging */

/* while on (platform_log_durable), each line is on the disk before
platform_log returns, not only handed to the system: for the lines before a
step that can hang the computer or reset its graphics (bgfx's Vulkan start,
game issue #2206), which a restart would otherwise lose. The desktops' and
Android's (posix_sync); elsewhere the lines are written as always */
#if defined(_WIN32) || defined(__APPLE__) || defined(__linux__) || defined(__FreeBSD__)
#define PLATFORM_LOG_CAN_SYNC 1
#endif
static int platform_log_sync_lines;

void platform_log_durable(int on)
{
	platform_log_sync_lines = on;
}

/* platform_log_stderr_only's: no log file this run */
static int platform_log_no_file;

void platform_log_stderr_only(void)
{
	platform_log_no_file = 1;
}

#ifdef HALO_64BIT
/* the log's file, opened to add a line; one grown past PLATFORM_LOG_ROLL_SIZE
rolled to debug.old.txt beside it first (the one before let go). The
game's own lines roll at 64 MB (errors.c, which counts what it writes); a
dedicated server whose lines are mostly these grew past that for good, so
these roll too, by the file's real size, a little later */
#define PLATFORM_LOG_ROLL_SIZE (96L * 1024 * 1024)

static FILE *platform_log_open(
	const char *path)
{
	FILE *handle = fopen(path, "a");
	long size;
	size_t length = strlen(path);

	if (!handle || length < 9 || strcmp(path + length - 9, "debug.txt") || fseek(handle, 0, SEEK_END) ||
		(size = ftell(handle)) < PLATFORM_LOG_ROLL_SIZE)
	{
		return handle;
	}
	fclose(handle);
	{
		char old_path[1100];

		snprintf(old_path, sizeof(old_path), "%.*sdebug.old.txt", (int)(length - 9), path);
		remove(old_path);
		rename(path, old_path);
	}
	handle = fopen(path, "a");
	if (handle)
		fprintf(handle, PLATFORM_LOG_PREFIX "debug.txt was full: its earlier lines are in debug.old.txt\n");
	return handle;
}
#endif

void platform_log(const char *format, ...)
{
	va_list arguments;
	char buffer[2048];
#ifdef HALO_64BIT
	FILE *handle;
#endif

	va_start(arguments, format);
	vsnprintf(buffer, sizeof(buffer), format, arguments);
	va_end(arguments);
	/* (the home folder as ~, unless debug.log_full_paths: log_paths.h) */
	log_paths_redact_line(buffer, sizeof(buffer));
	/* (a console whose standard error is its debug channel gets the line
	from console_debug_print below: HALO_CONSOLE_DEBUG_CHANNEL) */
#ifndef HALO_CONSOLE_DEBUG_CHANNEL
#ifdef HALO_SERVER
	/* (the client's screen, audio, menu and HUD lines: the log file and the
	control panel only, server_log_quiet.h) */
	if (!server_log_quiet(buffer))
#endif
	{
		fputs(PLATFORM_LOG_PREFIX, stderr);
		fputs(buffer, stderr);
		fputc('\n', stderr);
	}
#endif
#ifdef HALO_CONSOLE_DEBUG_CHANNEL
	{
		/* the console has no standard error: its debug channel and its own
		log (the port's console_debug_print) */
		void console_debug_print(const char *text);
		char line[2048];

		snprintf(line, sizeof(line) - 2, "halo: %s", buffer);
		strcat(line, "\r\n");
		console_debug_print(line);
	}
#endif
#ifdef HALO_SERVER
	{
		/* the dedicated server's recent log, for its control API
		(server/platform/server_control.c) */
		void server_control_log(const char *text);

		server_control_log(buffer);
	}
#endif
#ifdef HALO_64BIT
	if (platform_log_no_file)
		return;
	{
		/* the game's log, in the logs folder once it is known (xbox_files.c,
		platform_folder): an application's working directory is / */
		extern char platform_log_path[];

		char folder[1024], path[1100];
		/* (before then, paths.logs, else a named save root's logs/, as
		platform_folder will have them: from the environment until
		config.toml is read, as reading it logs as it goes, then from the
		settings, so a save root named only in config.toml has the lines from
		there on) */
		const int loaded = !platform_log_path[0] && config_loaded_yet();
		const char *logs = loaded ? config_string("paths.logs") : getenv("HALO_LOG_ROOT");
		const char *saves = !PLATFORM_LOGS_FOLLOW_SAVES ? NULL :
			loaded ? config_string("paths.saves") : getenv("HALO_SAVE_ROOT");

		handle = platform_log_path[0] ? platform_log_open(platform_log_path) : NULL;
		if (!platform_log_path[0] && port_folder_logs_override(logs, saves, folder, sizeof(folder)))
		{
			char *separator;

			/* (each folder along it: the save root may be new) */
			for (separator = strpbrk(folder + 1, "/\\"); separator; separator = strpbrk(separator + 1, "/\\"))
			{
				char kept = *separator;

				*separator = '\0';
				posix_make_directory(folder);
				*separator = kept;
			}
			posix_make_directory(folder);
			snprintf(path, sizeof(path), "%s/debug.txt", folder);
			handle = platform_log_open(path);
		}
		/* (else the logs folder in the application's folder, when it has
		one: the macOS application's, or an AppImage's, port_config.c) */
		else if (!platform_log_path[0] && platform_app_folder(folder, sizeof(folder)))
		{
			snprintf(path, sizeof(path), "%s/logs", folder);
			posix_make_directory(path);
			snprintf(path, sizeof(path), "%s/logs/debug.txt", folder);
			handle = platform_log_open(path);
		}
	}
	/* (else a logs folder there already, else where the log was before
	there were logs folders) */
	if (!handle)
		handle = platform_log_open("assets/logs/debug.txt");
	if (!handle)
		handle = platform_log_open("logs/debug.txt");
	if (!handle)
		handle = platform_log_open("assets/debug.txt");
	if (!handle)
		handle = platform_log_open("debug.txt");
	if (handle)
	{
		fprintf(handle, PLATFORM_LOG_PREFIX "%s\n", buffer);
#ifdef PLATFORM_LOG_CAN_SYNC
		if (platform_log_sync_lines && fflush(handle) == 0)
			posix_sync(fileno(handle));
#endif
		fclose(handle);
	}
#endif
}

void platform_unimplemented(const char *name)
{
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	static const char *reported[512];
	static long reported_count = 0;
	long index;

	pthread_mutex_lock(&lock);
	for (index = 0; index < reported_count; index++)
	{
		if (reported[index] == name)
			break;
	}
	if (index == reported_count && reported_count < (long)(sizeof(reported) / sizeof(reported[0])))
	{
		reported[reported_count++] = name;
		platform_log("%s is not implemented on Linux", name);
	}
	pthread_mutex_unlock(&lock);
}

/* ---------- last error */

#ifdef HALO_CONSOLE_NO_THREAD_LOCAL
PLATFORM_THREAD_LOCAL_SLOT(DWORD, platform_last_error)
#define platform_last_error (*platform_last_error_slot())
#else
static __thread DWORD platform_last_error;
#endif

DWORD WINAPI GetLastError(void)
{
	return platform_last_error;
}

void WINAPI SetLastError(DWORD error)
{
	platform_last_error = error;
}

DWORD platform_set_last_error_from_errno(int error_number)
{
	DWORD error;

	switch (error_number)
	{
	case 0: error = ERROR_SUCCESS; break;
	case ENOENT: error = ERROR_FILE_NOT_FOUND; break;
	case ENOTDIR: error = ERROR_PATH_NOT_FOUND; break;
	case EACCES: case EPERM: case EROFS: error = ERROR_ACCESS_DENIED; break;
	case EEXIST: error = ERROR_ALREADY_EXISTS; break;
	case ENOTEMPTY: error = ERROR_DIR_NOT_EMPTY; break;
	case ENOSPC: error = ERROR_DISK_FULL; break;
	case ENOMEM: error = ERROR_NOT_ENOUGH_MEMORY; break;
	case EBADF: error = ERROR_INVALID_HANDLE; break;
	case EINVAL: error = ERROR_INVALID_PARAMETER; break;
	case EMFILE: case ENFILE: error = ERROR_TOO_MANY_OPEN_FILES; break;
	case EBUSY: error = ERROR_BUSY; break;
	default: error = ERROR_GEN_FAILURE; break;
	}
	platform_last_error = error;
	return error;
}

/* ---------- handles */

struct platform_handle *platform_handle_new(long type, void *data,
	void (*destroy)(struct platform_handle *handle))
{
	struct platform_handle *handle = calloc(1, sizeof(*handle));
	pthread_mutexattr_t attributes;

	if (!handle)
		return NULL;
	handle->signature = PLATFORM_HANDLE_SIGNATURE;
	handle->type = type;
	handle->data = data;
	handle->destroy = destroy;
	pthread_mutexattr_init(&attributes);
	pthread_mutex_init(&handle->lock, &attributes);
	pthread_mutexattr_destroy(&attributes);
	pthread_cond_init(&handle->condition, NULL);
	return handle;
}

struct platform_handle *platform_handle_get(HANDLE handle, long type)
{
	struct platform_handle *result = (struct platform_handle *)handle;

	/* GetCurrentProcess() and GetCurrentThread() are the pseudo handles -1
	and -2; any other value in the top page cannot be a heap pointer */
#ifdef HALO_64BIT
	if (!result || (uintptr_t)handle >= (uintptr_t)-0x1000 ||
#else
	if (!result || (unsigned long)handle >= 0xfffff000UL ||
#endif
		result->signature != PLATFORM_HANDLE_SIGNATURE ||
		(type && result->type != type))
	{
		SetLastError(ERROR_INVALID_HANDLE);
		return NULL;
	}
	return result;
}

void platform_handle_signal(struct platform_handle *handle)
{
	pthread_mutex_lock(&handle->lock);
	handle->signaled = TRUE;
	pthread_cond_broadcast(&handle->condition);
	pthread_mutex_unlock(&handle->lock);
}

BOOL WINAPI CloseHandle(HANDLE object)
{
	struct platform_handle *handle = platform_handle_get(object, 0);

	if (!handle)
		return FALSE;
	if (handle->type == _platform_handle_thread)
	{
		/* the record lives until both the handle is closed and the thread
		has exited; thread_release frees it once both have happened */
		handle->destroy(handle);
		return TRUE;
	}
	if (handle->destroy)
		handle->destroy(handle);
	handle->signature = 0;
	pthread_cond_destroy(&handle->condition);
	pthread_mutex_destroy(&handle->lock);
	free(handle);
	return TRUE;
}

/* ---------- asynchronous procedure calls */

struct platform_apc
{
	struct platform_apc *next;
	platform_apc_routine routine;
	void *context[3];
};

#ifdef HALO_CONSOLE_NO_THREAD_LOCAL
PLATFORM_THREAD_LOCAL_SLOT(struct platform_apc *, platform_apc_head)
PLATFORM_THREAD_LOCAL_SLOT(struct platform_apc *, platform_apc_tail)
#define platform_apc_head (*platform_apc_head_slot())
#define platform_apc_tail (*platform_apc_tail_slot())
#else
static __thread struct platform_apc *platform_apc_head;
static __thread struct platform_apc *platform_apc_tail;
#endif

void platform_queue_apc(platform_apc_routine routine, void *context0, void *context1, void *context2)
{
	struct platform_apc *apc = calloc(1, sizeof(*apc));

	if (!apc)
		return;
	apc->routine = routine;
	apc->context[0] = context0;
	apc->context[1] = context1;
	apc->context[2] = context2;
	if (platform_apc_tail)
		platform_apc_tail->next = apc;
	else
		platform_apc_head = apc;
	platform_apc_tail = apc;
}

long platform_run_apcs(void)
{
	long count = 0;

	while (platform_apc_head)
	{
		struct platform_apc *apc = platform_apc_head;

		platform_apc_head = apc->next;
		if (!platform_apc_head)
			platform_apc_tail = NULL;
		apc->routine(apc->context[0], apc->context[1], apc->context[2]);
		free(apc);
		count++;
	}
	return count;
}

/* ---------- waiting */

static void deadline_from_milliseconds(DWORD milliseconds, struct timespec *deadline)
{
	clock_gettime(CLOCK_REALTIME, deadline);
	deadline->tv_sec += milliseconds / 1000;
	deadline->tv_nsec += (long)(milliseconds % 1000) * 1000000L;
	if (deadline->tv_nsec >= 1000000000L)
	{
		deadline->tv_sec++;
		deadline->tv_nsec -= 1000000000L;
	}
}

static BOOL handle_try_acquire(struct platform_handle *handle)
{
	if (handle->type == _platform_handle_mutex)
	{
		if (handle->recursion == 0 || pthread_equal(handle->owner, pthread_self()))
		{
			handle->owner = pthread_self();
			handle->recursion++;
			return TRUE;
		}
		return FALSE;
	}
	if (!handle->signaled)
		return FALSE;
	if (handle->type == _platform_handle_event && !handle->manual_reset)
		handle->signaled = FALSE;
	return TRUE;
}

DWORD WINAPI WaitForSingleObjectEx(HANDLE object, DWORD milliseconds, BOOL alertable)
{
	struct platform_handle *handle;
	struct timespec deadline;
	DWORD result = WAIT_OBJECT_0;

#ifdef HALO_CONSOLE_WAIT_POLL
	console_wait_poll();
#endif
	if (alertable && platform_run_apcs())
		return WAIT_IO_COMPLETION;

	handle = platform_handle_get(object, 0);
	if (!handle)
		return WAIT_FAILED;
	if (handle->type != _platform_handle_event &&
		handle->type != _platform_handle_mutex &&
		handle->type != _platform_handle_thread)
	{
		/* files and the like are always signaled */
		return WAIT_OBJECT_0;
	}

	if (milliseconds != INFINITE)
		deadline_from_milliseconds(milliseconds, &deadline);

	pthread_mutex_lock(&handle->lock);
	while (!handle_try_acquire(handle))
	{
		if (milliseconds == 0)
		{
			result = WAIT_TIMEOUT;
			break;
		}
#ifdef HALO_CONSOLE_WAIT_POLL
		/* (in slices, the console served between them) */
		if (milliseconds != 0)
		{
			struct timespec slice;

			clock_gettime(CLOCK_REALTIME, &slice);
			slice.tv_nsec += 16000000L;
			if (slice.tv_nsec >= 1000000000L)
			{
				slice.tv_sec++;
				slice.tv_nsec -= 1000000000L;
			}
			if (milliseconds == INFINITE ||
				slice.tv_sec < deadline.tv_sec ||
				(slice.tv_sec == deadline.tv_sec && slice.tv_nsec < deadline.tv_nsec))
			{
				pthread_cond_timedwait(&handle->condition, &handle->lock, &slice);
				pthread_mutex_unlock(&handle->lock);
				console_wait_poll();
				pthread_mutex_lock(&handle->lock);
				continue;
			}
		}
#endif
		if (milliseconds == INFINITE)
		{
			pthread_cond_wait(&handle->condition, &handle->lock);
		}
		else if (pthread_cond_timedwait(&handle->condition, &handle->lock, &deadline) == ETIMEDOUT)
		{
			if (!handle_try_acquire(handle))
				result = WAIT_TIMEOUT;
			break;
		}
	}
	pthread_mutex_unlock(&handle->lock);
	return result;
}

DWORD WINAPI WaitForSingleObject(HANDLE object, DWORD milliseconds)
{
	return WaitForSingleObjectEx(object, milliseconds, FALSE);
}

/* ---------- events */

HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES attributes, BOOL manual_reset,
	BOOL initial_state, LPCSTR name)
{
	struct platform_handle *handle = platform_handle_new(_platform_handle_event, NULL, NULL);

	(void)attributes;
	if (name)
		platform_log("CreateEventA: named event \"%s\" is process-local", name);
	if (!handle)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	handle->manual_reset = manual_reset;
	handle->signaled = initial_state;
	return handle;
}

BOOL WINAPI SetEvent(HANDLE event)
{
	struct platform_handle *handle = platform_handle_get(event, _platform_handle_event);

	if (!handle)
		return FALSE;
	platform_handle_signal(handle);
	return TRUE;
}

BOOL WINAPI ResetEvent(HANDLE event)
{
	struct platform_handle *handle = platform_handle_get(event, _platform_handle_event);

	if (!handle)
		return FALSE;
	pthread_mutex_lock(&handle->lock);
	handle->signaled = FALSE;
	pthread_mutex_unlock(&handle->lock);
	return TRUE;
}

/* ---------- mutexes */

HANDLE WINAPI CreateMutexA(LPSECURITY_ATTRIBUTES attributes, BOOL initial_owner, LPCSTR name)
{
	struct platform_handle *handle = platform_handle_new(_platform_handle_mutex, NULL, NULL);

	(void)attributes;
	(void)name;
	if (!handle)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	if (initial_owner)
	{
		handle->owner = pthread_self();
		handle->recursion = 1;
	}
	return handle;
}

BOOL WINAPI ReleaseMutex(HANDLE mutex)
{
	struct platform_handle *handle = platform_handle_get(mutex, _platform_handle_mutex);
	BOOL result = FALSE;

	if (!handle)
		return FALSE;
	pthread_mutex_lock(&handle->lock);
	if (handle->recursion > 0 && pthread_equal(handle->owner, pthread_self()))
	{
		if (--handle->recursion == 0)
			pthread_cond_broadcast(&handle->condition);
		result = TRUE;
	}
	else
	{
		SetLastError(ERROR_NOT_OWNER);
	}
	pthread_mutex_unlock(&handle->lock);
	return result;
}

/* ---------- critical sections

The XDK maps EnterCriticalSection and friends onto the Rtl* kernel exports;
the structure is large enough to hold a pointer to a recursive mutex. */

static pthread_mutex_t *critical_section_mutex(PRTL_CRITICAL_SECTION section)
{
	static pthread_mutex_t creation_lock = PTHREAD_MUTEX_INITIALIZER;
	pthread_mutex_t **slot = (pthread_mutex_t **)section;

	if (!*slot)
	{
		pthread_mutex_lock(&creation_lock);
		if (!*slot)
		{
			pthread_mutexattr_t attributes;
			pthread_mutex_t *mutex = malloc(sizeof(*mutex));

			pthread_mutexattr_init(&attributes);
			pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE);
			pthread_mutex_init(mutex, &attributes);
			pthread_mutexattr_destroy(&attributes);
			*slot = mutex;
		}
		pthread_mutex_unlock(&creation_lock);
	}
	return *slot;
}

VOID NTAPI RtlInitializeCriticalSection(PRTL_CRITICAL_SECTION section)
{
	memset(section, 0, sizeof(*section));
	critical_section_mutex(section);
}

VOID NTAPI RtlEnterCriticalSection(PRTL_CRITICAL_SECTION section)
{
	pthread_mutex_lock(critical_section_mutex(section));
}

VOID NTAPI RtlLeaveCriticalSection(PRTL_CRITICAL_SECTION section)
{
	pthread_mutex_unlock(critical_section_mutex(section));
}

DWORD NTAPI RtlTryEnterCriticalSection(PRTL_CRITICAL_SECTION section)
{
	return pthread_mutex_trylock(critical_section_mutex(section)) == 0;
}

/* the XDK defines RtlDeleteCriticalSection as a no-op macro */

/* ---------- interlocked operations (see halo_linux_prefix.h) */

LONG WINAPI halo_linux_InterlockedIncrement(LPLONG addend)
{
	return __sync_add_and_fetch(addend, 1);
}

LONG WINAPI halo_linux_InterlockedDecrement(LPLONG addend)
{
	return __sync_sub_and_fetch(addend, 1);
}

LONG WINAPI halo_linux_InterlockedExchange(LPLONG target, LONG value)
{
	return __sync_lock_test_and_set(target, value);
}

LONG WINAPI halo_linux_InterlockedExchangeAdd(LPLONG addend, LONG value)
{
	return __sync_fetch_and_add(addend, value);
}

LONG WINAPI halo_linux_InterlockedCompareExchange(LPLONG destination, LONG exchange, LONG comparand)
{
	return __sync_val_compare_and_swap(destination, comparand, exchange);
}

/* ---------- threads */

struct platform_thread
{
	struct platform_handle *handle;
	LPTHREAD_START_ROUTINE start;
	LPVOID parameter;
	DWORD exit_code;
	BOOL suspended;
	BOOL closed;
	BOOL finished;
	pthread_t thread;
};

static void thread_release(struct platform_handle *handle)
{
	struct platform_thread *thread = handle->data;
	BOOL free_now;

	pthread_mutex_lock(&handle->lock);
	free_now = thread->finished;
	thread->closed = TRUE;
	pthread_mutex_unlock(&handle->lock);
	if (free_now)
	{
		handle->signature = 0;
		free(thread);
		pthread_cond_destroy(&handle->condition);
		pthread_mutex_destroy(&handle->lock);
		free(handle);
	}
}

static void *thread_main(void *context)
{
	struct platform_thread *thread = context;
	struct platform_handle *handle = thread->handle;
	DWORD exit_code;
	BOOL free_now;
	char name[48];
	int stop_slot;

	pthread_mutex_lock(&handle->lock);
	while (thread->suspended)
		pthread_cond_wait(&handle->condition, &handle->lock);
	pthread_mutex_unlock(&handle->lock);

	/* (named in the log at the game's end if it is still there, by where
	it starts: the game's threads do not see thread_stop.h's signal) */
	snprintf(name, sizeof(name), "game thread at %p", (void *)thread->start);
	stop_slot = thread_stop_enter(name, 0);
	thread_stop_started();
	exit_code = thread->start(thread->parameter);
	thread_stop_leave(stop_slot);

	pthread_mutex_lock(&handle->lock);
	thread->exit_code = exit_code;
	thread->finished = TRUE;
	handle->signaled = TRUE;
	pthread_cond_broadcast(&handle->condition);
	free_now = thread->closed;
	pthread_mutex_unlock(&handle->lock);
	if (free_now)
	{
		handle->signature = 0;
		free(thread);
		pthread_cond_destroy(&handle->condition);
		pthread_mutex_destroy(&handle->lock);
		free(handle);
	}
	return NULL;
}

HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES attributes, DWORD stack_size,
	LPTHREAD_START_ROUTINE start, LPVOID parameter, DWORD flags, LPDWORD thread_id)
{
	static LONG next_thread_id = 1;
	struct platform_thread *thread = calloc(1, sizeof(*thread));
	struct platform_handle *handle;
	pthread_attr_t thread_attributes;

	(void)attributes;
	if (!thread)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	handle = platform_handle_new(_platform_handle_thread, thread, thread_release);
	if (!handle)
	{
		free(thread);
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	thread->handle = handle;
	thread->start = start;
	thread->parameter = parameter;
	thread->exit_code = STILL_ACTIVE;
	thread->suspended = (flags & CREATE_SUSPENDED) != 0;

	pthread_attr_init(&thread_attributes);
	pthread_attr_setdetachstate(&thread_attributes, PTHREAD_CREATE_DETACHED);
	/* Xbox stacks are small; give the host a comfortable minimum (a console's
	device build may set a smaller one: HALO_CONSOLE_XBOX_THREAD_MINIMUM_STACK) */
	pthread_attr_setstacksize(&thread_attributes, stack_size > HALO_CONSOLE_XBOX_THREAD_MINIMUM_STACK ? stack_size :
		HALO_CONSOLE_XBOX_THREAD_MINIMUM_STACK);
	if (pthread_create(&thread->thread, &thread_attributes, thread_main, thread) != 0)
	{
		pthread_attr_destroy(&thread_attributes);
		free(thread);
		free(handle);
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	pthread_attr_destroy(&thread_attributes);
	if (thread_id)
		*thread_id = (DWORD)halo_linux_InterlockedIncrement(&next_thread_id);
	return handle;
}

DWORD WINAPI ResumeThread(HANDLE object)
{
	struct platform_handle *handle = platform_handle_get(object, _platform_handle_thread);
	struct platform_thread *thread;
	DWORD previous;

	if (!handle)
		return (DWORD)-1;
	thread = handle->data;
	pthread_mutex_lock(&handle->lock);
	previous = thread->suspended ? 1 : 0;
	thread->suspended = FALSE;
	pthread_cond_broadcast(&handle->condition);
	pthread_mutex_unlock(&handle->lock);
	return previous;
}

BOOL WINAPI SetThreadPriority(HANDLE object, int priority)
{
	/* Linux does not let unprivileged processes raise thread priority;
	the Xbox scheduling hints are not needed for correctness */
	(void)priority;
	return object == GetCurrentThread() || platform_handle_get(object, _platform_handle_thread) != NULL;
}

BOOL WINAPI GetExitCodeThread(HANDLE object, LPDWORD exit_code)
{
	struct platform_handle *handle = platform_handle_get(object, _platform_handle_thread);
	struct platform_thread *thread;

	if (!handle)
		return FALSE;
	thread = handle->data;
	pthread_mutex_lock(&handle->lock);
	*exit_code = thread->exit_code;
	pthread_mutex_unlock(&handle->lock);
	return TRUE;
}

BOOL WINAPI SwitchToThread(void)
{
	sched_yield();
	return TRUE;
}

DWORD WINAPI SleepEx(DWORD milliseconds, BOOL alertable)
{
	struct timespec duration;

#ifdef HALO_CONSOLE_WAIT_POLL
	console_wait_poll();
#endif
	if (alertable && platform_run_apcs())
		return WAIT_IO_COMPLETION;
	if (milliseconds == 0)
	{
		sched_yield();
		return 0;
	}
	if (milliseconds == INFINITE)
	{
		for (;;)
			pause();
	}
#ifdef HALO_CONSOLE_WAIT_POLL
	/* (in slices, the console served between them) */
	while (milliseconds > 16)
	{
		duration.tv_sec = 0;
		duration.tv_nsec = 16000000L;
		while (nanosleep(&duration, &duration) == -1 && errno == EINTR)
			;
		milliseconds -= 16;
		console_wait_poll();
		if (alertable && platform_run_apcs())
			return WAIT_IO_COMPLETION;
	}
#endif
	duration.tv_sec = milliseconds / 1000;
	duration.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	while (nanosleep(&duration, &duration) == -1 && errno == EINTR)
		;
	if (alertable && platform_run_apcs())
		return WAIT_IO_COMPLETION;
	return 0;
}

VOID WINAPI Sleep(DWORD milliseconds)
{
	SleepEx(milliseconds, FALSE);
}

/* ---------- time */

/* The game's clocks count from when it started, as the Xbox's count from
power-on. Its code keeps times in signed 32-bit variables, which a host up
for more than 24.8 days (2^31 ms since boot) overflows: a hosted game then
timed out its own clients. They start at 10 s, about where an Xbox's clock
is by the time the game runs. */
static unsigned long long platform_clock_nanoseconds(void)
{
	static unsigned long long start;
	unsigned long long value, expected = 0;
#ifdef __APPLE__
	/* (macOS's CLOCK_MONOTONIC is read through gettimeofday, at about twice
	the cost of its raw clock; the game reads the clock hundreds of times a
	frame) */
	value = clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
#else
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	value = (unsigned long long)now.tv_sec * 1000000000ULL + (unsigned long long)now.tv_nsec;
#endif
	__atomic_compare_exchange_n(&start, &expected, value - 10000000000ULL, 0, __ATOMIC_RELAXED, __ATOMIC_RELAXED);
	return value - __atomic_load_n(&start, __ATOMIC_RELAXED);
}

void platform_sleep_ms(unsigned long milliseconds)
{
	SleepEx(milliseconds, FALSE);
}

unsigned long long platform_microseconds(void)
{
	return platform_clock_nanoseconds() / 1000ULL;
}

DWORD WINAPI GetTickCount(void)
{
	return (DWORD)(platform_clock_nanoseconds() / 1000000ULL);
}

/* The Xbox performance counter runs at the 733 MHz CPU clock. Report a
microsecond counter instead: coarse enough that 32-bit intermediate
arithmetic in the game stays in range, fine enough for frame timing. */
#define PLATFORM_PERFORMANCE_FREQUENCY 1000000ULL

/* debug.fixed_step (HALO_FIXED_STEP): a repeatable run, for the draw hash
(debug.draw_hash, tools/draw_hash.py). The performance counter, which the
game times its frames by (main.c's main_update_time_unthrottled, with
display.interpolation on), stands still between frames and moves a
thirtieth of a second at each one presented (platform_fixed_step_frame,
d3d8_gl.c): every frame is one tick of game time however long it took to
draw, so frame n of two runs is the same moment, and what the renderer
keeps from frame to frame (an object's lighting eased toward its new one)
is the same too (each game also starts from the same random numbers:
determinism_check.c). The counter is otherwise used only for the game's
profiling. From Lord BirchWood's Vita port (its HALO_FIXED_DT). A console
has it with its developer tools only (HALO_CONSOLE_NO_DRAW_HASH) */
#ifndef HALO_CONSOLE_NO_DRAW_HASH
static int fixed_step = -1;
/* (a count of frames in a word every build has atomics for: the 32-bit
consoles have none of 64 bits, and the count wraps after 4 years) */
static unsigned long fixed_step_frames;

int platform_fixed_step(void)
{
	if (fixed_step < 0)
		fixed_step = config_boolean("debug.fixed_step") ? 1 : 0;
	return fixed_step;
}

void platform_fixed_step_frame(void)
{
	if (platform_fixed_step())
		__atomic_add_fetch(&fixed_step_frames, 1, __ATOMIC_RELAXED);
}
#endif

BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *count)
{
#ifndef HALO_CONSOLE_NO_DRAW_HASH
	if (platform_fixed_step())
	{
		/* (33334 microseconds a frame, every frame: a thirtieth rounded
		down to whole microseconds came as 33333 or 33334, and the game's
		ticks then fell one, none or two to a frame, in a pattern that
		depended on the frames before the map. A frame a hair longer than
		a tick is one tick, until the extra adds up to a whole one, every
		50,000 frames) */
		count->QuadPart = (LONGLONG)((unsigned long long)__atomic_load_n(&fixed_step_frames, __ATOMIC_RELAXED) * 33334ULL);
		return TRUE;
	}
#endif
	count->QuadPart = (LONGLONG)(platform_clock_nanoseconds() / (1000000000ULL / PLATFORM_PERFORMANCE_FREQUENCY));
	return TRUE;
}

BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *frequency)
{
	frequency->QuadPart = (LONGLONG)PLATFORM_PERFORMANCE_FREQUENCY;
	return TRUE;
}

/* seconds between 1601-01-01 and 1970-01-01 */
#define FILETIME_UNIX_EPOCH_SECONDS 11644473600ULL

void platform_unix_time_to_filetime(unsigned long seconds, unsigned long nanoseconds, FILETIME *file_time)
{
	unsigned long long value = ((unsigned long long)seconds + FILETIME_UNIX_EPOCH_SECONDS) * 10000000ULL +
		nanoseconds / 100;

	file_time->dwLowDateTime = (DWORD)value;
	file_time->dwHighDateTime = (DWORD)(value >> 32);
}

void platform_filetime_to_unix_time(const FILETIME *file_time, unsigned long *seconds, unsigned long *nanoseconds)
{
	unsigned long long value = ((unsigned long long)file_time->dwHighDateTime << 32) | file_time->dwLowDateTime;
	unsigned long long total_seconds = value / 10000000ULL;

	*seconds = total_seconds > FILETIME_UNIX_EPOCH_SECONDS ? (unsigned long)(total_seconds - FILETIME_UNIX_EPOCH_SECONDS) : 0;
	*nanoseconds = (unsigned long)(value % 10000000ULL) * 100;
}

LONG WINAPI CompareFileTime(CONST FILETIME *time1, CONST FILETIME *time2)
{
	unsigned long long value1 = ((unsigned long long)time1->dwHighDateTime << 32) | time1->dwLowDateTime;
	unsigned long long value2 = ((unsigned long long)time2->dwHighDateTime << 32) | time2->dwLowDateTime;

	return value1 < value2 ? -1 : value1 > value2 ? 1 : 0;
}

static const int days_before_month[2][13] =
{
	{ 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365 },
	{ 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335, 366 },
};

static int is_leap_year(int year)
{
	return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

BOOL WINAPI SystemTimeToFileTime(CONST SYSTEMTIME *system_time, LPFILETIME file_time)
{
	unsigned long long days = 0;
	unsigned long long value;
	int year;

	if (system_time->wYear < 1601 || system_time->wMonth < 1 || system_time->wMonth > 12 ||
		system_time->wDay < 1 || system_time->wDay > 31)
	{
		SetLastError(ERROR_INVALID_PARAMETER);
		return FALSE;
	}
	for (year = 1601; year < system_time->wYear; year++)
		days += is_leap_year(year) ? 366 : 365;
	days += days_before_month[is_leap_year(system_time->wYear)][system_time->wMonth - 1];
	days += system_time->wDay - 1;
	value = ((days * 24 + system_time->wHour) * 60 + system_time->wMinute) * 60 + system_time->wSecond;
	value = value * 10000000ULL + (unsigned long long)system_time->wMilliseconds * 10000ULL;
	file_time->dwLowDateTime = (DWORD)value;
	file_time->dwHighDateTime = (DWORD)(value >> 32);
	return TRUE;
}

VOID WINAPI GetSystemTime(LPSYSTEMTIME system_time)
{
	struct timespec now;
	unsigned long long seconds;
	unsigned long days;
	int year = 1970;
	int month = 0;
	int leap;

	clock_gettime(CLOCK_REALTIME, &now);
	seconds = (unsigned long long)now.tv_sec;
	days = (unsigned long)(seconds / 86400);
	system_time->wDayOfWeek = (WORD)((days + 4) % 7); /* 1970-01-01 was a Thursday */
	for (;;)
	{
		unsigned long year_days = is_leap_year(year) ? 366 : 365;

		if (days < year_days)
			break;
		days -= year_days;
		year++;
	}
	leap = is_leap_year(year);
	while (month < 11 && days >= (unsigned long)days_before_month[leap][month + 1])
		month++;
	system_time->wYear = (WORD)year;
	system_time->wMonth = (WORD)(month + 1);
	system_time->wDay = (WORD)(days - days_before_month[leap][month] + 1);
	system_time->wHour = (WORD)((seconds / 3600) % 24);
	system_time->wMinute = (WORD)((seconds / 60) % 60);
	system_time->wSecond = (WORD)(seconds % 60);
	system_time->wMilliseconds = (WORD)(now.tv_nsec / 1000000L);
}

/* ---------- heap memory (GlobalAlloc / LocalAlloc family) */

/* a block's header: the payload after it 16 bytes in, on the 64-bit builds
as on the 32-bit ones, so that it is as aligned as the allocation (the 64-bit
builds' header was 24 bytes, the payload only 8-byte aligned) */
struct global_block
{
	SIZE_T size;
};

#define GLOBAL_BLOCK_HEADER_SIZE 16

typedef char verify_global_block_header_size[
	sizeof(struct global_block) <= GLOBAL_BLOCK_HEADER_SIZE ? 1 : -1];

HGLOBAL WINAPI GlobalAlloc(UINT flags, SIZE_T size)
{
#ifdef HALO_64BIT
	struct global_block *block = xbox_heap_allocate(GLOBAL_BLOCK_HEADER_SIZE + size, (flags & GMEM_ZEROINIT) != 0);
#else
	struct global_block *block = (flags & GMEM_ZEROINIT) ?
		calloc(1, GLOBAL_BLOCK_HEADER_SIZE + size) :
		malloc(GLOBAL_BLOCK_HEADER_SIZE + size);
#endif

	if (!block)
	{
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
	}
	block->size = size;
	return (char *)block + GLOBAL_BLOCK_HEADER_SIZE;
}

static struct global_block *global_block_from_pointer(HGLOBAL memory)
{
	return (struct global_block *)((char *)memory - GLOBAL_BLOCK_HEADER_SIZE);
}

HGLOBAL WINAPI GlobalReAlloc(HGLOBAL memory, SIZE_T size, UINT flags)
{
	struct global_block *block;
#ifdef HALO_64BIT
	struct global_block *new_block;
#endif
	SIZE_T old_size;

	if (!memory)
		return GlobalAlloc(flags, size);
	block = global_block_from_pointer(memory);
	old_size = block->size;
#ifdef HALO_64BIT
	if (xbox_heap_capacity(block) >= GLOBAL_BLOCK_HEADER_SIZE + size)
#else
	block = realloc(block, GLOBAL_BLOCK_HEADER_SIZE + size);
	if (!block)
#endif
	{
#ifdef HALO_64BIT
		new_block = block;
	}
	else
	{
		new_block = xbox_heap_allocate(GLOBAL_BLOCK_HEADER_SIZE + size, FALSE);
		if (!new_block)
		{
			SetLastError(ERROR_NOT_ENOUGH_MEMORY);
			return NULL;
		}
		memcpy(new_block, block, GLOBAL_BLOCK_HEADER_SIZE + (old_size < size ? old_size : size));
		xbox_heap_free(block);
#else
		SetLastError(ERROR_NOT_ENOUGH_MEMORY);
		return NULL;
#endif
	}
	if ((flags & GMEM_ZEROINIT) && size > old_size)
#ifdef HALO_64BIT
		memset((char *)new_block + GLOBAL_BLOCK_HEADER_SIZE + old_size, 0, size - old_size);
	new_block->size = size;
	return (char *)new_block + GLOBAL_BLOCK_HEADER_SIZE;
#else
		memset((char *)block + GLOBAL_BLOCK_HEADER_SIZE + old_size, 0, size - old_size);
	block->size = size;
	return (char *)block + GLOBAL_BLOCK_HEADER_SIZE;
#endif
}

HLOCAL WINAPI LocalFree(HLOCAL memory)
{
	if (memory)
#ifdef HALO_64BIT
		xbox_heap_free(global_block_from_pointer(memory));
#else
		free(global_block_from_pointer(memory));
#endif
	return NULL;
}

SIZE_T WINAPI LocalSize(HLOCAL memory)
{
	return memory ? global_block_from_pointer(memory)->size : 0;
}

VOID WINAPI GlobalMemoryStatus(LPMEMORYSTATUS status)
{
#ifdef HALO_64BIT
	int pages = sysconf(_SC_PHYS_PAGES);
#ifdef _SC_AVPHYS_PAGES
	int available = sysconf(_SC_AVPHYS_PAGES);
#else
	/* macOS has no free page count here; the report is capped at 64 MB anyway */
	int available = pages;
#endif
	int page_size = sysconf(_SC_PAGESIZE);
#else
	long pages = sysconf(_SC_PHYS_PAGES);
	long available = sysconf(_SC_AVPHYS_PAGES);
	long page_size = sysconf(_SC_PAGESIZE);
#endif
	/* report at most an Xbox-sized 64 MB so size arithmetic in the game
	cannot overflow 32 bits */
	SIZE_T total = (SIZE_T)64 * 1024 * 1024;
	SIZE_T free_bytes = total;

	if (pages > 0 && available > 0 && page_size > 0 &&
		(unsigned long long)available * page_size < total)
	{
		free_bytes = (SIZE_T)((unsigned long long)available * page_size);
	}
	memset(status, 0, sizeof(*status));
	status->dwLength = sizeof(*status);
	status->dwTotalPhys = total;
	status->dwAvailPhys = free_bytes;
	status->dwTotalVirtual = 0x7ffe0000;
	status->dwAvailVirtual = 0x7ffe0000;
	status->dwMemoryLoad = (DWORD)(100 - (unsigned long long)free_bytes * 100 / total);
}

/* ---------- debug output */

VOID WINAPI OutputDebugStringA(LPCSTR string)
{
#ifdef HALO_CONSOLE_DEBUG_CHANNEL
	void console_debug_print(const char *text);

	if (string)
		console_debug_print(string);
#else
	if (string)
		fputs(string, stderr);
#endif
}
