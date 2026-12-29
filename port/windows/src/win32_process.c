/*
WIN32_PROCESS.C

A program run as a child whose output is read while it runs
(port/linux/src/posix.h's posix_process_*; the Vita levels' maker,
port/linux/game/halo2/h3_vita_maps.c) on Windows; the Unix version is
port/linux/src/posix_process.c.

The child gets no window and no input, and its output and errors come back
through one pipe; of this process's handles it inherits those three alone.
It is put in a job object that ends its processes when the job's last
handle closes, and this process holds the only one: however this process
ends, Windows closes the handle and the child goes with it.

Paths and the command line are the process's own code page's, as the game's
other files' on Windows (GetCommandLineA, fopen).
*/

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "posix.h"

struct process
{
	HANDLE process;
	HANDLE job;
	HANDLE output;
};

int posix_process_executable(char *path, posix_ulong size)
{
	DWORD length = size ? GetModuleFileNameA(NULL, path, size) : 0;

	return length > 0 && length < size;
}

posix_ulong posix_process_milliseconds(void)
{
	return (posix_ulong)GetTickCount64();
}

static size_t name_length(const char *entry)
{
	const char *equals = strchr(entry, '=');

	return equals ? (size_t)(equals - entry) : strlen(entry);
}

/* this process's environment with `changes` applied ("NAME=VALUE" set, "NAME" alone taken out), as CreateProcess
takes it: each "NAME=VALUE" with its 0, and one more 0 at the end; NULL when there is no memory for it */
static char *environment_block(const char *const *changes)
{
	char *own = GetEnvironmentStringsA(), *block, *out;
	const char *entry;
	size_t size = 2;
	int index;

	if (!own)
		return NULL;
	for (entry = own; *entry; entry += strlen(entry) + 1)
		size += strlen(entry) + 1;
	for (index = 0; changes && changes[index]; index++)
		size += strlen(changes[index]) + 1;
	block = out = malloc(size);
	for (entry = own; block && *entry; entry += strlen(entry) + 1)
	{
		/* (Windows' own "=C:=C:\..." entries have an empty name: kept as they are) */
		size_t length = entry[0] == '=' ? 0 : name_length(entry);
		int changed = 0;

		for (index = 0; length && changes && changes[index]; index++)
		{
			if (name_length(changes[index]) == length && !_strnicmp(changes[index], entry, length))
				changed = 1;
		}
		if (!changed)
		{
			strcpy(out, entry);
			out += strlen(entry) + 1;
		}
	}
	for (index = 0; block && changes && changes[index]; index++)
	{
		if (strchr(changes[index], '='))
		{
			strcpy(out, changes[index]);
			out += strlen(changes[index]) + 1;
		}
	}
	if (block)
	{
		/* (an empty block is two 0s) */
		if (out == block)
			*out++ = '\0';
		*out = '\0';
	}
	FreeEnvironmentStringsA(own);
	return block;
}

/* the arguments as one command line: each with a space or a tab in it between double quotes (the grouping
posix_command_line_argument reads, win32_p2p.c); NULL for one with a double quote in it, which that cannot say */
static char *command_line(const char *const *arguments)
{
	size_t size = 1;
	char *line, *out;
	int index;

	for (index = 0; arguments[index]; index++)
	{
		if (strchr(arguments[index], '"'))
			return NULL;
		size += strlen(arguments[index]) + 3;
	}
	line = out = malloc(size);
	for (index = 0; line && arguments[index]; index++)
	{
		int quoted = !arguments[index][0] || strpbrk(arguments[index], " \t") != NULL;

		if (index)
			*out++ = ' ';
		if (quoted)
			*out++ = '"';
		strcpy(out, arguments[index]);
		out += strlen(arguments[index]);
		if (quoted)
			*out++ = '"';
	}
	if (line)
		*out = '\0';
	return line;
}

static void error_text(char *error, posix_ulong error_size, const char *what)
{
	if (error_size)
		snprintf(error, error_size, "%s (Windows error %lu)", what, (unsigned long)GetLastError());
}

void *posix_process_start(const char *const *arguments, const char *const *environment, char *error, posix_ulong error_size)
{
	struct process *process = calloc(1, sizeof(*process));
	SECURITY_ATTRIBUTES inherited = { sizeof(inherited), NULL, TRUE };
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
	LPPROC_THREAD_ATTRIBUTE_LIST attributes = NULL;
	HANDLE read_end = NULL, write_end = NULL, nothing = INVALID_HANDLE_VALUE, handles[2];
	STARTUPINFOEXA startup;
	PROCESS_INFORMATION information;
	SIZE_T attributes_size = 0;
	char *line = NULL, *block = NULL;
	BOOL started = FALSE;

	if (error_size)
		error[0] = '\0';
	memset(&information, 0, sizeof(information));
	if (!process || !arguments || !arguments[0] || !(line = command_line(arguments)) || !(block = environment_block(environment)))
	{
		if (error_size)
			snprintf(error, error_size, "its command line or environment could not be made");
		goto done;
	}
	if (!CreatePipe(&read_end, &write_end, &inherited, 0) || !SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0))
	{
		error_text(error, error_size, "no pipe for it");
		goto done;
	}
	nothing = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherited, OPEN_EXISTING, 0, NULL);
	process->job = CreateJobObjectA(NULL, NULL);
	memset(&limits, 0, sizeof(limits));
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	if (nothing == INVALID_HANDLE_VALUE || !process->job ||
		!SetInformationJobObject(process->job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
	{
		error_text(error, error_size, "no job for it");
		goto done;
	}
	/* (the child inherits the pipe's end and the empty input, nothing else of this process's) */
	handles[0] = write_end;
	handles[1] = nothing;
	InitializeProcThreadAttributeList(NULL, 1, 0, &attributes_size);
	attributes = malloc(attributes_size);
	if (!attributes || !InitializeProcThreadAttributeList(attributes, 1, 0, &attributes_size))
	{
		error_text(error, error_size, "no handle list for it");
		free(attributes);
		attributes = NULL;
		goto done;
	}
	memset(&startup, 0, sizeof(startup));
	startup.StartupInfo.cb = sizeof(startup);
	startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	startup.StartupInfo.hStdInput = nothing;
	startup.StartupInfo.hStdOutput = write_end;
	startup.StartupInfo.hStdError = write_end;
	startup.lpAttributeList = attributes;
	/* (started stopped, so that it is in the job before it runs a line) */
	if (UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles), NULL, NULL))
		started = CreateProcessA(arguments[0], line, NULL, NULL, TRUE,
			CREATE_SUSPENDED | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, block, NULL, &startup.StartupInfo, &information);
	if (!started)
	{
		error_text(error, error_size, "it could not start");
		goto done;
	}
	if (!AssignProcessToJobObject(process->job, information.hProcess))
	{
		error_text(error, error_size, "it could not be put in its job");
		TerminateProcess(information.hProcess, 1);
		CloseHandle(information.hProcess);
		started = FALSE;
	}
	else
	{
		ResumeThread(information.hThread);
		process->process = information.hProcess;
		process->output = read_end;
		read_end = NULL;
	}
	CloseHandle(information.hThread);
done:
	if (attributes)
	{
		DeleteProcThreadAttributeList(attributes);
		free(attributes);
	}
	if (write_end)
		CloseHandle(write_end);
	if (read_end)
		CloseHandle(read_end);
	if (nothing != INVALID_HANDLE_VALUE)
		CloseHandle(nothing);
	free(line);
	free(block);
	if (!started && process)
	{
		if (process->job)
			CloseHandle(process->job);
		free(process);
		process = NULL;
	}
	return process;
}

int posix_process_read(void *handle, char *buffer, int size, int wait_milliseconds)
{
	struct process *process = handle;
	ULONGLONG until = GetTickCount64() + (ULONGLONG)(wait_milliseconds > 0 ? wait_milliseconds : 0);

	if (!process || size <= 0)
		return 0;
	for (;;)
	{
		DWORD waiting = 0, got = 0;
		BOOL gone;

		/* (asked before the pipe is looked at: what a child wrote as it ended is still read) */
		gone = WaitForSingleObject(process->process, 0) == WAIT_OBJECT_0;
		if (!PeekNamedPipe(process->output, NULL, 0, NULL, &waiting, NULL))
			return 0;
		if (waiting)
			return ReadFile(process->output, buffer, waiting < (DWORD)size ? waiting : (DWORD)size, &got, NULL) ? (int)got : 0;
		if (gone || GetTickCount64() >= until)
			return 0;
		WaitForSingleObject(process->process, 10);
	}
}

int posix_process_ended(void *handle, int *status)
{
	struct process *process = handle;
	DWORD code = 0;

	if (!process)
		return 1;
	if (WaitForSingleObject(process->process, 0) != WAIT_OBJECT_0)
		return 0;
	/* (a status that is one of Windows' exception codes: it did not end by itself) */
	if (status)
		*status = GetExitCodeProcess(process->process, &code) && code < 0x80000000u ? (int)code : -1;
	return 1;
}

void posix_process_stop(void *handle)
{
	struct process *process = handle;

	if (!process)
		return;
	if (WaitForSingleObject(process->process, 0) != WAIT_OBJECT_0)
	{
		TerminateJobObject(process->job, 1);
		WaitForSingleObject(process->process, 5000);
	}
	CloseHandle(process->process);
	CloseHandle(process->job);
	CloseHandle(process->output);
	free(process);
}
