/*
POSIX_PROCESS.C

A program run as a child whose output is read while it runs (posix.h's
posix_process_*; the Vita levels' maker, port/linux/game/halo2/h3_vita_maps.c)
on Linux, macOS and the BSDs, built with the C library's own headers as the
other posix_*.c. Windows has its own (port/windows/src/win32_process.c);
Android, iOS and the consoles run no program and build this to nothing.

The child does not outlive this process. Linux's kernel ends it
(PR_SET_PDEATHSIG). The other systems have nothing of the kind, so there the
child is run by a small copy of this process (a fork that never leaves this
file's loop) which waits for it, hands on how it ended, and ends it within a
fifth of a second of this process going, however it went.
*/
#include "../include/halo_port_features.h" /* HALO_MCC: on a console it is 0 before the test below */
#if !defined(HALO_MCC) || HALO_MCC /* (the desktop systems' list, halo_port_features.h: a console builds this to nothing) */

#if !defined(_WIN32) && !defined(__ANDROID__) && !defined(HALO_ANDROID) && !defined(__vita__) /* (HALO_ANDROID: iOS and tvOS too; a Vita with MCC maps) */

#include "posix.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

/* (the kernel ends the child with its parent only on Linux; POSIX_PROCESS_MINDER asks for the other systems' way there
too, for the tests) */
#if !defined(__linux__) || defined(POSIX_PROCESS_MINDER)
#define PROCESS_MINDER 1
#else
#define PROCESS_MINDER 0
#endif

struct process
{
	pid_t child;
	int output;
	int ended;
	int status;
};

int posix_process_executable(char *path, posix_ulong size)
{
#ifdef __APPLE__
	char found[4096], whole[4096];
	uint32_t found_size = sizeof(found);

	if (!size || _NSGetExecutablePath(found, &found_size) != 0 || !realpath(found, whole) || strlen(whole) >= size)
		return 0;
	strcpy(path, whole);
	return 1;
#else
	/* (the other Unix hosts answer for /proc/self/exe their own way: port/unix/include/halo_unix_host.h) */
	ssize_t length = size ? readlink("/proc/self/exe", path, size - 1) : 0;

	if (length <= 0)
		return 0;
	path[length] = '\0';
	return 1;
#endif
}

posix_ulong posix_process_milliseconds(void)
{
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (posix_ulong)((unsigned long long)now.tv_sec * 1000u + (unsigned long long)now.tv_nsec / 1000000u);
}

/* (in the child, before the program replaces it) "NAME=VALUE" set, "NAME" alone taken out */
static void process_environment(const char *const *environment)
{
	int index;

	for (index = 0; environment && environment[index]; index++)
	{
		const char *equals = strchr(environment[index], '=');
		char name[256];

		if (!equals)
			unsetenv(environment[index]);
		else if ((size_t)(equals - environment[index]) < sizeof(name))
		{
			memcpy(name, environment[index], (size_t)(equals - environment[index]));
			name[equals - environment[index]] = '\0';
			setenv(name, equals + 1, 1);
		}
	}
}

#if PROCESS_MINDER
/* (in the copy that runs the child) the program started, waited for, and ended if `parent` goes first; never returns */
static void process_mind(pid_t parent, const char *const *arguments)
{
	pid_t program;
	int status = 0;

	/* (a group of the two, so that posix_process_stop ends both at once) */
	setpgid(0, 0);
	program = fork();
	if (program == 0)
	{
		execv(arguments[0], (char *const *)arguments);
		_exit(127);
	}
	if (program < 0)
		_exit(127);
	for (;;)
	{
		pid_t done = waitpid(program, &status, WNOHANG);

		if (done == program)
			break;
		if (done < 0 && errno != EINTR)
			_exit(127);
		if (getppid() != parent)
		{
			kill(program, SIGKILL);
			waitpid(program, &status, 0);
			_exit(127);
		}
		usleep(200000);
	}
	if (WIFEXITED(status))
		_exit(WEXITSTATUS(status));
	/* (it did not end by itself: neither does this, so the parent is told the same) */
	kill(getpid(), SIGKILL);
	_exit(127);
}
#endif

void *posix_process_start(const char *const *arguments, const char *const *environment, char *error, posix_ulong error_size)
{
	struct process *process = calloc(1, sizeof(*process));
	pid_t parent = getpid();
	int channel[2];

	if (error_size)
		error[0] = '\0';
	if (!process || !arguments || !arguments[0] || pipe(channel) != 0)
	{
		snprintf(error, error_size, "no pipe for it (%s)", strerror(errno));
		free(process);
		return NULL;
	}
	process->child = fork();
	if (process->child == 0)
	{
		close(channel[0]);
		dup2(channel[1], 1);
		dup2(channel[1], 2);
		close(channel[1]);
		process_environment(environment);
#if PROCESS_MINDER
		process_mind(parent, arguments);
#else
		prctl(PR_SET_PDEATHSIG, SIGKILL);
		/* (the parent gone between the fork and the line above) */
		if (getppid() != parent)
			_exit(127);
		execv(arguments[0], (char *const *)arguments);
		_exit(127);
#endif
	}
	close(channel[1]);
	if (process->child < 0)
	{
		snprintf(error, error_size, "%s", strerror(errno));
		close(channel[0]);
		free(process);
		return NULL;
	}
	fcntl(channel[0], F_SETFL, fcntl(channel[0], F_GETFL) | O_NONBLOCK);
	fcntl(channel[0], F_SETFD, FD_CLOEXEC);
	process->output = channel[0];
	return process;
}

int posix_process_read(void *handle, char *buffer, int size, int wait_milliseconds)
{
	struct process *process = handle;
	struct pollfd waited;
	ssize_t got;

	if (!process || size <= 0)
		return 0;
	got = read(process->output, buffer, (size_t)size);
	if (got > 0 || wait_milliseconds <= 0)
		return got > 0 ? (int)got : 0;
	waited.fd = process->output;
	waited.events = POLLIN;
	waited.revents = 0;
	if (poll(&waited, 1, wait_milliseconds) <= 0)
		return 0;
	got = read(process->output, buffer, (size_t)size);
	if (got == 0)
	{
		/* (the pipe's other end closed and the child perhaps not gone yet: no spinning on it) */
		usleep((useconds_t)(wait_milliseconds > 50 ? 50 : wait_milliseconds) * 1000);
	}
	return got > 0 ? (int)got : 0;
}

int posix_process_ended(void *handle, int *status)
{
	struct process *process = handle;

	if (!process)
		return 1;
	if (!process->ended)
	{
		int raw = 0;

		if (waitpid(process->child, &raw, WNOHANG) != process->child)
			return 0;
		process->ended = 1;
		process->status = WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
	}
	if (status)
		*status = process->status;
	return 1;
}

void posix_process_stop(void *handle)
{
	struct process *process = handle;
	int raw = 0;

	if (!process)
		return;
	if (!process->ended)
	{
#if PROCESS_MINDER
		/* (the minding copy and the program: one group, process_mind) */
		if (kill(-process->child, SIGKILL) != 0)
#endif
			kill(process->child, SIGKILL);
		waitpid(process->child, &raw, 0);
	}
	close(process->output);
	free(process);
}

#endif

#endif

/* (a build that runs no program still gets a unit with something in it) */
typedef int posix_process_unit;
