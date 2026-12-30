/*
WIN32_UPDATE.C

The Windows self-updater's system side (port/linux/src/update.h, in place of
posix_update.c): a download over HTTPS with WinHTTP, which checks the
server's certificate against Windows's own certificate store and follows
redirects, and the files of the running game replaced and the game started
again. A running executable and its loaded DLLs can be renamed, not
overwritten: the old files move aside first.

Paths are UTF-8, as SDL gives them.
*/

#include <windows.h>
#include <winhttp.h>
#include <stdio.h>
#include <string.h>

#include "update.h"
#include "build_identity.h"
#include "network_gate.h"

#define TIMEOUT_MILLISECONDS 20000

/* (WinHTTP's TLS 1.3 flag, missing from older SDKs) */
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif

static int wide_from_utf8(const char *text, wchar_t *wide, int size)
{
	return MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, size) > 0;
}

static void set_error(char *error, int error_size, const char *what)
{
	DWORD code = GetLastError();

	if (error && error_size > 0)
		snprintf(error, (size_t)error_size, "%s (error %lu)", what, (unsigned long)code);
}

int update_download(const char *url, const char *path, unsigned long long maximum, update_progress_proc progress,
	void *context, char *error, int error_size)
{
	wchar_t wide_url[2048], wide_path[MAX_PATH * 2], host[256], url_path[2048], user_agent[128];
	URL_COMPONENTS components;
	HINTERNET session = NULL, connection = NULL, request = NULL;
	HANDLE file = INVALID_HANDLE_VALUE;
	DWORD status = 0, status_size = sizeof(status);
	DWORD length = 0, length_size = sizeof(length);
	DWORD protocols;
	unsigned long long received = 0;
	int succeeded = 0;

	/* (internet play off: only the player's own Check Now and the update it
	offers, network_gate.h) */
#ifdef HALO_GAME_BROWSER
	if (!network_request_allowed(url))
#else
	if (!network_online_allowed())
#endif
	{
		if (error && error_size > 0)
			snprintf(error, (size_t)error_size, "%s", NETWORK_GATE_REFUSED);
		return 0;
	}
	if (!wide_from_utf8(url, wide_url, 2048) || !wide_from_utf8(path, wide_path, MAX_PATH * 2) ||
		!wide_from_utf8(build_identity_user_agent(), user_agent, 128))
	{
		snprintf(error, (size_t)error_size, "a bad address or path");
		return 0;
	}
	memset(&components, 0, sizeof(components));
	components.dwStructSize = sizeof(components);
	components.lpszHostName = host;
	components.dwHostNameLength = 256;
	components.lpszUrlPath = url_path;
	components.dwUrlPathLength = 2048;
	if (!WinHttpCrackUrl(wide_url, 0, 0, &components) || components.nScheme != INTERNET_SCHEME_HTTPS)
	{
		snprintf(error, (size_t)error_size, "not an https:// address: %s", url);
		return 0;
	}
	session = WinHttpOpen(user_agent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
		WINHTTP_NO_PROXY_BYPASS, 0);
	if (!session)
	{
		set_error(error, error_size, "could not start WinHTTP");
		goto done;
	}
	/* (TLS 1.2 and 1.3; Windows versions without 1.3 take 1.2) */
	protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
	if (!WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols)))
	{
		protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
		WinHttpSetOption(session, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
	}
	WinHttpSetTimeouts(session, TIMEOUT_MILLISECONDS, TIMEOUT_MILLISECONDS, TIMEOUT_MILLISECONDS,
		TIMEOUT_MILLISECONDS);
	connection = WinHttpConnect(session, host, components.nPort, 0);
	if (connection)
	{
		request = WinHttpOpenRequest(connection, L"GET", url_path, NULL, WINHTTP_NO_REFERER,
			WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
	}
	if (!request || !WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
		!WinHttpReceiveResponse(request, NULL))
	{
		set_error(error, error_size, "could not reach the server");
		goto done;
	}
	if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
		WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX) || status != 200)
	{
		snprintf(error, (size_t)error_size, "the server answered %lu", (unsigned long)status);
		goto done;
	}
	if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
		WINHTTP_HEADER_NAME_BY_INDEX, &length, &length_size, WINHTTP_NO_HEADER_INDEX))
	{
		length = 0;
	}
	if (length > maximum)
	{
		snprintf(error, (size_t)error_size, "the download is larger than expected");
		goto done;
	}
	file = CreateFileW(wide_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
	{
		set_error(error, error_size, "could not write the download");
		goto done;
	}
	for (;;)
	{
		char buffer[16384];
		DWORD count = 0, written = 0;

		if (!WinHttpReadData(request, buffer, sizeof(buffer), &count))
		{
			set_error(error, error_size, "the download broke off");
			goto done;
		}
		if (!count)
			break;
		/* (no more than the caller expects: a body that goes on is refused) */
		if (count > maximum - received)
		{
			snprintf(error, (size_t)error_size, "the download is larger than expected");
			goto done;
		}
		if (!WriteFile(file, buffer, count, &written, NULL) || written != count)
		{
			set_error(error, error_size, "could not write the download");
			goto done;
		}
		received += count;
		if (progress)
			progress(context, received, length);
	}
	if (length && received != length)
	{
		snprintf(error, (size_t)error_size, "the download broke off");
		goto done;
	}
	succeeded = 1;

done:
	if (file != INVALID_HANDLE_VALUE)
	{
		CloseHandle(file);
		if (!succeeded)
			DeleteFileW(wide_path);
	}
	if (request)
		WinHttpCloseHandle(request);
	if (connection)
		WinHttpCloseHandle(connection);
	if (session)
		WinHttpCloseHandle(session);
	return succeeded;
}

/* ---------- files and processes */

int update_executable_path(char *path, int size)
{
	wchar_t wide[MAX_PATH * 2];
	DWORD length = GetModuleFileNameW(NULL, wide, MAX_PATH * 2);

	return length > 0 && length < MAX_PATH * 2 &&
		WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, size, NULL, NULL) > 0;
}

int update_appimage_path(char *path, int size)
{
	/* (AppImages are Linux's) */
	(void)path;
	(void)size;
	return 0;
}

int update_replace_file(const char *path, const char *new_path, const char *old_path)
{
	wchar_t wide_path[MAX_PATH * 2], wide_new[MAX_PATH * 2], wide_old[MAX_PATH * 2];
	int existed;

	if (!wide_from_utf8(path, wide_path, MAX_PATH * 2) || !wide_from_utf8(new_path, wide_new, MAX_PATH * 2) ||
		!wide_from_utf8(old_path, wide_old, MAX_PATH * 2))
	{
		return 0;
	}
	DeleteFileW(wide_old);
	existed = GetFileAttributesW(wide_path) != INVALID_FILE_ATTRIBUTES;
	if (existed && !MoveFileExW(wide_path, wide_old, MOVEFILE_REPLACE_EXISTING))
		return 0;
	if (!MoveFileExW(wide_new, wide_path, MOVEFILE_REPLACE_EXISTING))
	{
		if (existed)
			MoveFileExW(wide_old, wide_path, MOVEFILE_REPLACE_EXISTING);
		return 0;
	}
	return 1;
}

int update_make_executable(const char *path)
{
	/* (a Windows file runs by its name) */
	(void)path;
	return 1;
}

void update_delete_file(const char *path)
{
	wchar_t wide[MAX_PATH * 2];

	if (wide_from_utf8(path, wide, MAX_PATH * 2) && !DeleteFileW(wide))
		RemoveDirectoryW(wide);
}

int update_make_directory(const char *path)
{
	wchar_t wide[MAX_PATH * 2];

	return wide_from_utf8(path, wide, MAX_PATH * 2) &&
		(CreateDirectoryW(wide, NULL) || GetLastError() == ERROR_ALREADY_EXISTS);
}

int update_launch(const char *path)
{
	return update_launch_with(path, NULL);
}

int update_launch_with(const char *path, const char *argument)
{
	wchar_t wide[MAX_PATH * 2], command[MAX_PATH * 2 + 64], directory[MAX_PATH * 2], wide_argument[48];
	wchar_t *slash;
	STARTUPINFOW startup;
	PROCESS_INFORMATION process;

	if (!wide_from_utf8(path, wide, MAX_PATH * 2))
		return 0;
	if (argument && *argument)
	{
		if (!wide_from_utf8(argument, wide_argument, 48))
			return 0;
		_snwprintf(command, MAX_PATH * 2 + 64, L"\"%ls\" %ls", wide, wide_argument);
	}
	else
		_snwprintf(command, MAX_PATH * 2 + 64, L"\"%ls\"", wide);
	wcscpy(directory, wide);
	slash = wcsrchr(directory, L'\\');
	if (slash)
		*slash = 0;
	memset(&startup, 0, sizeof(startup));
	startup.cb = sizeof(startup);
	/* (none of this process's handles: its sockets hold the game's ports) */
	if (!CreateProcessW(wide, command, NULL, NULL, FALSE, 0, NULL, slash ? directory : NULL, &startup, &process))
		return 0;
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return 1;
}

/* (Windows has no noexec: a file put in place runs) */
int update_can_start(const char *path, char *reason, int reason_size)
{
	wchar_t wide[MAX_PATH * 2];

	if (wide_from_utf8(path, wide, MAX_PATH * 2) && GetFileAttributesW(wide) != INVALID_FILE_ATTRIBUTES)
		return 1;
	snprintf(reason, (size_t)reason_size, "it is not there");
	return 0;
}

/* (no execve on Windows: the new game is a process of its own,
update_launch, which Steam follows under Proton as it does any program in
its Wine prefix) */
int update_start_in_place(const char *path)
{
	(void)path;
	return 0;
}

int update_start_in_place_with(const char *path, const char *argument)
{
	(void)path;
	(void)argument;
	return 0;
}

int update_windows_runs_64bit(void)
{
#ifdef _WIN64
	return 1;
#else
	typedef BOOL (WINAPI *is_wow64_process2_proc)(HANDLE process, USHORT *process_machine, USHORT *native_machine);
	typedef BOOL (WINAPI *is_wow64_process_proc)(HANDLE process, BOOL *wow64);
	HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
	is_wow64_process2_proc is_wow64_process2;
	is_wow64_process_proc is_wow64_process;

	if (!kernel)
		return 0;
	/* (Windows 10 1511 and later: the processor's own kind, so ARM64
	Windows, whose x64 emulation not every version has, is left out) */
	is_wow64_process2 = (is_wow64_process2_proc)(void *)GetProcAddress(kernel, "IsWow64Process2");
	if (is_wow64_process2)
	{
		USHORT process_machine = 0, native_machine = 0;

		return is_wow64_process2(GetCurrentProcess(), &process_machine, &native_machine) &&
			native_machine == IMAGE_FILE_MACHINE_AMD64;
	}
	/* (older Windows: a 32-bit program under WOW64 is on x64 Windows) */
	is_wow64_process = (is_wow64_process_proc)(void *)GetProcAddress(kernel, "IsWow64Process");
	{
		BOOL wow64 = FALSE;

		return is_wow64_process && is_wow64_process(GetCurrentProcess(), &wow64) && wow64;
	}
#endif
}
