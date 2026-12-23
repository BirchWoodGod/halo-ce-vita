"""A save's folder is whole or not there (port/linux/src/xbox_xapi.c:
XCreateSaveGame). The folder was made first and the file with the save's
name second; when the second step failed (a full disk, a folder that
cannot be written) the folder stayed. It had no name in the list of saves,
and every later try to make that save found it "already there".

Now a folder whose name file could not be made or written is taken away
again, and the name file is opened shared for reading.

XCreateSaveGame and its helpers are taken from the source and run against
stand-ins for the file calls."""
import re
import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
XAPI = (ROOT / "port/linux/src/xbox_xapi.c").read_text(encoding="utf-8")


def function(source, name):
    match = re.search(r"^(?:static )?[a-zA-Z][^;\n]*\b" + name + r"\((?:[^;{]*?)\)\s*\n\{", source, re.M | re.S)
    assert match, name
    return source[match.start():source.index("\n}\n", match.end()) + 3]


HARNESS = r"""
#include <stdio.h>
#include <string.h>
#include <wchar.h>
typedef unsigned int DWORD, UINT;
typedef int BOOL;
typedef void *HANDLE;
typedef const char *LPCSTR;
typedef char *LPSTR;
typedef wchar_t WCHAR;
typedef const wchar_t *LPCWSTR;
#define WINAPI
#define TRUE 1
#define FALSE 0
#define MAX_PATH 260
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define ERROR_SUCCESS 0
#define ERROR_ACCESS_DENIED 5
#define ERROR_DISK_FULL 112
#define ERROR_INSUFFICIENT_BUFFER 122
#define ERROR_ALREADY_EXISTS 183
#define ERROR_PATH_NOT_FOUND 3
#define SAVE_DATA_DIRECTORY "UDATA"
#define SAVE_META_FILE "SaveMeta.xbx"
/* the disk: the folders and files there are, by path */
static char folders[8][MAX_PATH + 40], files[8][MAX_PATH + 40];
static int fail_create_file, fail_write, short_write, last_error, last_share;
static int find(char (*list)[MAX_PATH + 40], const char *path)
{
	int index;

	for (index = 0; index < 8; index++)
	{
		if (list[index][0] && !strcmp(list[index], path))
			return index;
	}
	return -1;
}
static BOOL add(char (*list)[MAX_PATH + 40], const char *path)
{
	int index;

	if (find(list, path) >= 0)
		return FALSE;
	for (index = 0; index < 8; index++)
	{
		if (!list[index][0])
		{
			strcpy(list[index], path);
			return TRUE;
		}
	}
	return FALSE;
}
static DWORD GetLastError(void) { return (DWORD)last_error; }
static DWORD GetFileAttributesA(LPCSTR path) { return find(folders, path) >= 0 ? 0x10 : (DWORD)-1; }
static BOOL CreateDirectoryA(LPCSTR path, void *security)
{
	(void)security;
	last_error = ERROR_ALREADY_EXISTS;
	return add(folders, path);
}
static BOOL RemoveDirectoryA(LPCSTR path)
{
	int index = find(folders, path), file;
	size_t length = strlen(path);

	if (index < 0)
		return FALSE;
	/* (only an empty one) */
	for (file = 0; file < 8; file++)
	{
		if (files[file][0] && !strncmp(files[file], path, length))
			return FALSE;
	}
	folders[index][0] = 0;
	return TRUE;
}
static BOOL DeleteFileA(LPCSTR path)
{
	int index = find(files, path);

	if (index < 0)
		return FALSE;
	files[index][0] = 0;
	return TRUE;
}
static HANDLE CreateFileA(LPCSTR path, DWORD access, DWORD share, void *security, DWORD disposition, DWORD flags, void *template)
{
	(void)security; (void)flags; (void)template;
	last_share = (int)share;
	if (access == GENERIC_READ)
		return find(files, path) >= 0 ? (HANDLE)1 : INVALID_HANDLE_VALUE;
	(void)disposition;
	if (fail_create_file)
	{
		last_error = ERROR_ACCESS_DENIED;
		return INVALID_HANDLE_VALUE;
	}
	add(files, path);
	return (HANDLE)1;
}
static BOOL WriteFile(HANDLE file, const void *data, DWORD size, DWORD *written, void *overlapped)
{
	(void)file; (void)data; (void)overlapped;
	if (fail_write)
	{
		last_error = ERROR_DISK_FULL;
		*written = 0;
		return FALSE;
	}
	*written = short_write ? size / 2 : size;
	last_error = 0;
	return TRUE;
}
static BOOL ReadFile(HANDLE file, void *data, DWORD size, DWORD *read, void *overlapped)
{
	(void)file; (void)data; (void)size; (void)overlapped;
	*read = 0;
	return TRUE;
}
static BOOL CloseHandle(HANDLE file) { (void)file; return TRUE; }
@FUNCTIONS@
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static int count(char (*list)[MAX_PATH + 40])
{
	int index, total = 0;

	for (index = 0; index < 8; index++)
		total += list[index][0] != 0;
	return total;
}
int main(void)
{
	char path[MAX_PATH];
	WCHAR name[64];

	/* the name file cannot be made: no folder is left, and the next try
	is a first try again */
	fail_create_file = 1;
	CHECK(XCreateSaveGame("U:\\", L"First", OPEN_ALWAYS, 0, path, sizeof(path)) == ERROR_ACCESS_DENIED);
	/* (U:\ and U:\UDATA stay: they are every save's) */
	CHECK(count(folders) == 2 && count(files) == 0);
	CHECK(XCreateSaveGame("U:\\", L"First", CREATE_NEW, 0, path, sizeof(path)) == ERROR_ACCESS_DENIED);
	CHECK(count(folders) == 2);
	fail_create_file = 0;

	/* the name cannot be written, or only half of it: the same */
	fail_write = 1;
	CHECK(XCreateSaveGame("U:\\", L"First", OPEN_ALWAYS, 0, path, sizeof(path)) == ERROR_DISK_FULL);
	CHECK(count(folders) == 2 && count(files) == 0);
	fail_write = 0;
	short_write = 1;
	CHECK(XCreateSaveGame("U:\\", L"First", OPEN_ALWAYS, 0, path, sizeof(path)) == ERROR_DISK_FULL);
	CHECK(count(folders) == 2 && count(files) == 0);
	short_write = 0;

	/* with room again: made, whole */
	CHECK(XCreateSaveGame("U:\\", L"First", CREATE_NEW, 0, path, sizeof(path)) == ERROR_SUCCESS);
	CHECK(count(folders) == 3 && count(files) == 1 && !strncmp(path, "U:\\UDATA\\", 9));
	/* there already: opened, or refused as new; nothing made or removed */
	CHECK(XCreateSaveGame("U:\\", L"First", OPEN_ALWAYS, 0, path, sizeof(path)) == ERROR_SUCCESS);
	CHECK(XCreateSaveGame("U:\\", L"First", CREATE_NEW, 0, path, sizeof(path)) == ERROR_ALREADY_EXISTS);
	fail_create_file = 1;
	CHECK(XCreateSaveGame("U:\\", L"First", OPEN_EXISTING, 0, path, sizeof(path)) == ERROR_SUCCESS);
	CHECK(count(folders) == 3 && count(files) == 1);
	/* one that is not there is not made by OPEN_EXISTING */
	CHECK(XCreateSaveGame("U:\\", L"Second", OPEN_EXISTING, 0, path, sizeof(path)) == ERROR_PATH_NOT_FOUND);
	CHECK(count(folders) == 3);

	/* the name is read with others allowed to read it too */
	CHECK(save_read_name(path, name, 64) && last_share == FILE_SHARE_READ);
	printf("ok\n");
	return 0;
}
"""


def test_a_save_folder_is_whole_or_not_there(tmp_path):
    cc = shutil.which("clang") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        pytest.skip("no C compiler")
    functions = "".join(function(XAPI, name) + "\n" for name in (
        "save_name_hash", "save_directory_for", "save_read_name", "XCreateSaveGame"))
    source = tmp_path / "save.c"
    source.write_text(HARNESS.replace("@FUNCTIONS@", functions))
    binary = tmp_path / "save"
    subprocess.run([cc, "-std=c99", "-Wall", "-Werror", "-Wno-unused-function", "-o", str(binary), str(source)], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0 and result.stdout.strip() == "ok", result.stdout
