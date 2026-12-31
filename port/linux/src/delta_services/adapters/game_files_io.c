/*
GAME_FILES_IO.C

The game files service's io (delta_config_files.h) from today's calls: the
site at network.browser_url, asked by the game list's thread (browser.c,
which calls delta_adapter_game_files_poll each round), the copy's title and
game.language, the cache in the save root (delta_game_files/<title>/
<language>/), the log, and Delta's keys (delta_key.h, the legacy table's).
Only builds with the game list (configure.py --game-browser) fetch.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_adapters.h"

#ifdef HALO_GAME_BROWSER

#include "../delta_config_files.h"
#include "../../game_files.h"
#include "../../platform.h"
#include "../../posix.h"
#include "../../port_config.h"
#include "../../browser_http.h"
#include "../../http_url_rules.h"
#include "../../network_gate.h"
#include "../../browser.h"
#include "titles.h"
#include "network_service.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL_timer.h>

#define CACHE_FOLDER "delta_game_files"

static void live_language(char *text, int size)
{
	const char *language = config_string("game.language");

	snprintf(text, (size_t)size, "%s", language && language[0] ? language : "en");
}

/* (with internet play off, none: the cached set is used and nothing is
fetched, network_gate.h; a test's site on this computer still is) */
static const char *live_base(void)
{
	/* (Delta's title storage, "" where the chosen provider serves none:
	network_service.h) */
	const char *base = NETWORK_SERVICE_SITE(NETWORK_SERVICE_STORAGE);

	return network_online_allowed() || http_url_on_this_computer(base) ? base : "";
}

static int live_get(const char *url, char *response, int size, int *length, char *error, int error_size)
{
	int status = posix_browser_request(url, NULL, NULL, response, size, error, error_size);

	/* (the body's text: the service's files are text, and a NUL in one
	makes it short of its size, so refused) */
	*length = status ? (int)strlen(response) : 0;
	return status;
}

/* (network.game_files_test: a tester's copy asks for the test set first) */
static const char *live_channel(void)
{
	return config_boolean("network.game_files_test") ? GAME_FILES_TEST_CHANNEL : "";
}

static int cache_path(char *path, size_t size, const char *title, const char *language, const char *name)
{
	int length = snprintf(path, size, "%s/%s/%s/%s/%s", platform_save_root(), CACHE_FOLDER, title, language,
		name ? name : "");

	return length > 0 && (size_t)length < size;
}

static int live_cache_read(const char *title, const char *language, const char *name, char *data, int size)
{
	char path[1024];
	FILE *file;
	size_t length;

	if (!cache_path(path, sizeof(path), title, language, name) || !(file = fopen(path, "rb")))
		return -1;
	length = fread(data, 1, (size_t)size, file);
	fclose(file);
	/* (one more than the room: too large, not used) */
	return length < (size_t)size ? (int)length : -1;
}

static int live_cache_write(const char *title, const char *language, const char *name, const char *data, int size)
{
	char path[1024], temporary[1100];
	FILE *file;
	int ok;

	/* (the folders, one at a time: there already is fine) */
	snprintf(path, sizeof(path), "%s/%s", platform_save_root(), CACHE_FOLDER);
	posix_make_directory(path);
	snprintf(path, sizeof(path), "%s/%s/%s", platform_save_root(), CACHE_FOLDER, title);
	posix_make_directory(path);
	snprintf(path, sizeof(path), "%s/%s/%s/%s", platform_save_root(), CACHE_FOLDER, title, language);
	posix_make_directory(path);
	if (!cache_path(path, sizeof(path), title, language, name))
		return 0;
	snprintf(temporary, sizeof(temporary), "%s.new", path);
	if (!(file = fopen(temporary, "wb")))
		return 0;
	ok = fwrite(data, 1, (size_t)size, file) == (size_t)size;
	ok = fclose(file) == 0 && ok;
	/* (Windows does not rename over a file) */
	if (ok && rename(temporary, path) != 0)
	{
		remove(path);
		ok = rename(temporary, path) == 0;
	}
	if (!ok)
		remove(temporary);
	return ok;
}

static void live_log(const char *line)
{
	platform_log("%s", line);
}

static unsigned long live_now(void)
{
	return (unsigned long)SDL_GetTicks();
}

void delta_adapter_game_files_poll(void)
{
	static struct delta_config_files_io io;

	if (!io.get)
	{
		io.title = title_current;
		io.language = live_language;
		io.base = live_base;
		io.get = live_get;
		io.cache_read = live_cache_read;
		io.cache_write = live_cache_write;
		io.note = live_log;
		io.now = live_now;
		io.keys = game_files_delta_keys();
		io.channel = live_channel;
		io.get_granted = browser_granted_get;
	}
	delta_config_files_poll(&io);
}

#else

void delta_adapter_game_files_poll(void)
{
}

#endif
