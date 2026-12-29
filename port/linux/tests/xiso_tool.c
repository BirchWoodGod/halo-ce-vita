/*
XISO_TOOL.C

The disc image reader (port/common/content/host/xiso.c) from the command line, for
tools/test_xiso_import.py, which runs it on images it makes:

	xiso_tool game <image>                  prints the game's number (xiso_game)
	xiso_tool halo <image> <root>           Halo's import (xiso_extract_maps)
	xiso_tool copy <image> <folder> <dest>  xiso_copy_folder

Prints "ok" or "failed: <reason>"; exits 0 or 1.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "../src/posix.h"
#include "../src/xiso.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* (what xiso.c asks of the game's platform layer, as the Switch host's
start-up supplies it: its log, and the data root's assets_halo folders,
game_assets.h, made as the game makes them) */
void platform_log(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	fputs("log: ", stderr);
	vfprintf(stderr, format, arguments);
	fputc('\n', stderr);
	va_end(arguments);
}

int platform_assets_folder(const char *root, const char *name, char *path, unsigned long size)
{
	struct posix_file_information information;

	snprintf(path, size, "%s/assets_halo/%s", root, name);
	return posix_stat(path, &information) == 0;
}

int platform_assets_folder_make(const char *root, const char *name, char *path, unsigned long size)
{
	char assets[1024];

	snprintf(assets, sizeof(assets), "%s/assets_halo", root);
	posix_make_directory(root);
	posix_make_directory(assets);
	snprintf(path, size, "%s/%s", assets, name);
	posix_make_directory(path);
	return 1;
}

static void progress(void *context, const char *file, unsigned long long done, unsigned long long total)
{
	(void)context;
	(void)file;
	if (done > total)
		fprintf(stderr, "progress past the total: %llu of %llu\n", done, total);
}

int main(int count, char **arguments)
{
	char error[512] = "";
	int ok;

	if (count == 3 && !strcmp(arguments[1], "game"))
	{
		printf("%d\n", xiso_game(arguments[2]));
		return 0;
	}
	if (count == 4 && !strcmp(arguments[1], "halo"))
		ok = xiso_extract_maps(arguments[2], arguments[3], progress, NULL, error, sizeof(error));
	else if (count == 5 && !strcmp(arguments[1], "copy"))
		ok = xiso_copy_folder(arguments[2], arguments[3], arguments[4], progress, NULL, error, sizeof(error));
	else
	{
		fprintf(stderr, "usage: xiso_tool game <image> | halo <image> <root> | copy <image> <folder> <dest>\n");
		return 2;
	}
	if (ok)
		printf("ok\n");
	else
		printf("failed: %s\n", error);
	return ok ? 0 : 1;
}
