/*
FAKE_LIBSECRET.C

A stand-in for libsecret-1.so.0 and libglib-2.0.so.0, for the keyring test
in steam_content_test.c (built by tools/test_steam_content.py on Linux and
BSD, loaded through LD_LIBRARY_PATH). FAKE_SECRET_FILE holds the one
stored password; FAKE_SECRET_ABORT=1 makes every call abort the process,
the way glib does on some desktops (#2469).

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *store_file(void)
{
	const char *abort_now = getenv("FAKE_SECRET_ABORT");

	if (abort_now && !strcmp(abort_now, "1"))
		abort();
	return getenv("FAKE_SECRET_FILE");
}

int secret_password_store_sync(const void *schema, const char *collection, const char *label, const char *password,
	void *cancellable, void **error, ...)
{
	const char *path = store_file();
	FILE *file = path ? fopen(path, "w") : NULL;

	(void)schema, (void)collection, (void)label, (void)cancellable, (void)error;
	if (!file)
		return 0;
	fputs(password, file);
	return fclose(file) == 0;
}

char *secret_password_lookup_sync(const void *schema, void *cancellable, void **error, ...)
{
	const char *path = store_file();
	FILE *file = path ? fopen(path, "r") : NULL;
	char line[1024];
	char *found = NULL;

	(void)schema, (void)cancellable, (void)error;
	if (file)
	{
		if (fgets(line, sizeof(line), file))
			found = strdup(line);
		fclose(file);
	}
	return found;
}

int secret_password_clear_sync(const void *schema, void *cancellable, void **error, ...)
{
	const char *path = store_file();

	(void)schema, (void)cancellable, (void)error;
	return path && remove(path) == 0;
}

void secret_password_free(char *password)
{
	free(password);
}

void g_error_free(void *error)
{
	(void)error;
}
