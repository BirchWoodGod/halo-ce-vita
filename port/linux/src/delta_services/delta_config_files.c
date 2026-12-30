/*
DELTA_CONFIG_FILES.C

Service 7, game files (delta_config_files.h): the set in use, read by the
game's thread, and its fetching and cache, on the game list's thread,
through the io the adapter gives. A set is only ever taken whole: its
manifest verified (game_files.c), its serial above the one in use, and
every file of a kind this build knows matching its entry.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "delta_services.h"
#include "delta_titles.h"
#include "delta_config_files.h"
#include "../game_files.h"
#include "../game_files_readers.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(DELTA_CONFIG_MOTD == GAME_FILES_KIND_MOTD && DELTA_CONFIG_TIPS == GAME_FILES_KIND_TIPS &&
	DELTA_CONFIG_BAN_TEXTS == GAME_FILES_KIND_BAN_TEXTS, "the kinds' numbers are game_files.h's");

/* ---------- constants */

enum
{
	/* (how often the site is asked, and how soon again after a failure or
	a refresh, in milliseconds) */
	POLL_INTERVAL = 30 * 60 * 1000,
	RETRY_INTERVAL = 10 * 60 * 1000,
	REFRESH_SOONEST = 60 * 1000,
	/* (what a refused file's line says of why) */
	WHY_SIZE = 128,
	LINE_SIZE = 320,
	URL_SIZE = 600,
};

/* ---------- a set */

struct files_set
{
	int title;
	char language[GAME_FILES_LANGUAGE_SIZE];
	/* its channel ("": the main one) */
	char channel[GAME_FILES_CHANNEL_SIZE];
	struct game_files_manifest manifest;
	/* each entry's bytes (NULL for a kind this build doesn't know) */
	char *data[GAME_FILES_MOST];
};

static void set_free(struct files_set *set)
{
	int index;

	if (!set)
		return;
	for (index = 0; index < GAME_FILES_MOST; index++)
		free(set->data[index]);
	free(set);
}

static const struct game_files_entry *set_entry(const struct files_set *set, int kind, int *at)
{
	int index;

	for (index = 0; set && index < set->manifest.count; index++)
	{
		if (set->manifest.files[index].kind == kind && kind && set->data[index])
		{
			if (at)
				*at = index;
			return &set->manifest.files[index];
		}
	}
	return NULL;
}

/* ---------- the set in use (under the lock) */

static pthread_mutex_t files_lock = PTHREAD_MUTEX_INITIALIZER;
static struct
{
	struct files_set *set;
	/* the title whose cache was read (0: none yet), and the channel asked
	for then */
	int title_read;
	char channel_read[GAME_FILES_CHANNEL_SIZE];
	unsigned long next;
	int timed;
	int refresh;
	/* (the last line said: a refusal repeated each poll isn't said again) */
	char said[LINE_SIZE];
	int none_said;
} files;

/* the set to use from now on (NULL: none); the one before it freed */
static void use(struct files_set *set)
{
	struct files_set *old;

	pthread_mutex_lock(&files_lock);
	old = files.set;
	files.set = set;
	pthread_mutex_unlock(&files_lock);
	set_free(old);
}

static void say(const struct delta_config_files_io *io, const char *line)
{
	if (!strcmp(files.said, line))
		return;
	delta_services_copy(files.said, sizeof(files.said), line);
	if (io->note)
		io->note(line);
}

/* ---------- the cache */

/* the channel io asks for first: "" or GAME_FILES_TEST_CHANNEL */
static const char *wanted_channel(const struct delta_config_files_io *io)
{
	const char *channel = io->channel && io->get_granted ? io->channel() : NULL;

	return channel && !strcmp(channel, GAME_FILES_TEST_CHANNEL) ? GAME_FILES_TEST_CHANNEL : "";
}

/* a set's folder in the cache: its language, a channel's after it ("en",
"en-test") */
static const char *cache_folder(const char *language, const char *channel, char *folder, int size)
{
	snprintf(folder, (size_t)size, "%s%s%s", language, channel[0] ? "-" : "", channel);
	return folder;
}

/* the cached set of a title, language and channel, checked as fetched (any
serial): the set, else NULL */
static struct files_set *cache_load(const struct delta_config_files_io *io, int title, const char *language,
	const char *channel)
{
	static char document[GAME_FILES_MANIFEST_SIZE + 1];
	char signature[GAME_FILES_SIGNATURE_TEXT_SIZE + 1], why[WHY_SIZE], line[LINE_SIZE], folder[GAME_FILES_LANGUAGE_SIZE +
		GAME_FILES_CHANNEL_SIZE + 1];
	const char *key = titles_key(title);
	struct files_set *set;
	int size, signature_size, index;

	if (!io->cache_read)
		return NULL;
	cache_folder(language, channel, folder, (int)sizeof(folder));
	size = io->cache_read(key, folder, "manifest.json", document, sizeof(document));
	signature_size = io->cache_read(key, folder, "manifest.json.sig", signature, sizeof(signature));
	if (size < 0 || signature_size < 0)
		return NULL;
	set = calloc(1, sizeof(*set));
	if (!set)
		return NULL;
	set->title = title;
	delta_services_copy(set->language, sizeof(set->language), language);
	if (!game_files_check(document, (size_t)size, signature, (size_t)signature_size, io->keys, key, language,
		&set->manifest, why, sizeof(why)))
	{
		snprintf(line, sizeof(line), "Delta: the cached game files for %s (%s) aren't used: %s", key, folder, why);
		say(io, line);
		set_free(set);
		return NULL;
	}
	/* (a set of another channel than its folder's: not this one's) */
	if (strcmp(set->manifest.channel, channel))
	{
		set_free(set);
		return NULL;
	}
	delta_services_copy(set->channel, sizeof(set->channel), channel);
	for (index = 0; index < set->manifest.count; index++)
	{
		const struct game_files_entry *entry = &set->manifest.files[index];
		int length;

		if (!entry->kind)
			continue;
		set->data[index] = malloc((size_t)entry->size + 1);
		if (!set->data[index])
		{
			set_free(set);
			return NULL;
		}
		length = io->cache_read(key, folder, entry->name, set->data[index], (int)entry->size + 1);
		if (length < 0 || !game_files_file_check(entry, set->data[index], (size_t)length, why, sizeof(why)))
		{
			snprintf(line, sizeof(line), "Delta: the cached game files for %s (%s) aren't used: %s %s", key,
				folder, entry->name, length < 0 ? "is missing" : why);
			say(io, line);
			set_free(set);
			return NULL;
		}
		set->data[index][entry->size] = 0;
	}
	return set;
}

static int cache_save(const struct delta_config_files_io *io, const struct files_set *set, const char *document,
	int size, const char *signature, int signature_size)
{
	const char *key = titles_key(set->title);
	char folder[GAME_FILES_LANGUAGE_SIZE + GAME_FILES_CHANNEL_SIZE + 1];
	int index;

	if (!io->cache_write)
		return 0;
	cache_folder(set->language, set->channel, folder, (int)sizeof(folder));
	/* (the files first, the manifest last: a set half written fails its
	check and isn't used) */
	for (index = 0; index < set->manifest.count; index++)
	{
		const struct game_files_entry *entry = &set->manifest.files[index];

		if (set->data[index] &&
			!io->cache_write(key, folder, entry->name, set->data[index], (int)entry->size))
		{
			return 0;
		}
	}
	return io->cache_write(key, folder, "manifest.json.sig", signature, signature_size) &&
		io->cache_write(key, folder, "manifest.json", document, size);
}

/* the languages asked for, in order: the copy's, then English */
static int languages(const struct delta_config_files_io *io, char list[2][GAME_FILES_LANGUAGE_SIZE])
{
	char own[DELTA_CONFIG_LANGUAGE_SIZE] = "";

	if (io->language)
		io->language(own, sizeof(own));
	if (strlen(own) != 2 || own[0] < 'a' || own[0] > 'z' || own[1] < 'a' || own[1] > 'z' || !strcmp(own, "en"))
	{
		memcpy(list[0], "en", 3);
		return 1;
	}
	memcpy(list[0], own, 3);
	memcpy(list[1], "en", 3);
	return 2;
}

/* the cached set for the title, in the first language that has one: the
channel's, then the main one's */
static void cache_use(const struct delta_config_files_io *io, int title, const char *channel)
{
	char list[2][GAME_FILES_LANGUAGE_SIZE];
	int count = languages(io, list), index;
	struct files_set *set = NULL;

	for (index = 0; index < count && !set; index++)
	{
		if (channel[0])
			set = cache_load(io, title, list[index], channel);
		if (!set)
			set = cache_load(io, title, list[index], "");
	}
	use(set);
	if (set && io->note)
	{
		char line[LINE_SIZE];

		snprintf(line, sizeof(line), "Delta: game files for %s (%s%s%s), serial %u, from the cache", titles_key(title),
			set->language, set->channel[0] ? ", " : "", set->channel, set->manifest.serial);
		io->note(line);
	}
}

/* ---------- fetching */

/* the last serial of the title, language and channel: the set in use's
when it is that channel's (*in_use 1), else that channel's cached set's
(0: none) */
static unsigned int serial_in_use(const struct delta_config_files_io *io, int title, const char *language,
	const char *channel, int *in_use)
{
	unsigned int serial = 0;
	struct files_set *cached;

	*in_use = 0;
	pthread_mutex_lock(&files_lock);
	if (files.set && files.set->title == title && !strcmp(files.set->language, language) &&
		!strcmp(files.set->channel, channel))
	{
		serial = files.set->manifest.serial;
		*in_use = 1;
	}
	pthread_mutex_unlock(&files_lock);
	if (!*in_use && (cached = cache_load(io, title, language, channel)) != NULL)
	{
		serial = cached->manifest.serial;
		set_free(cached);
	}
	return serial;
}

enum
{
	_language_absent = -1,
};

/* a set's address: the main channel's at /v1/files, another's at
/v2/files with ?channel= ("manifest" and "manifest.sig" there) */
static void set_url(char *url, int size, const char *base, size_t base_length, const char *key, const char *language,
	const char *channel, const char *name)
{
	if (!channel[0])
	{
		snprintf(url, (size_t)size, "%.*s/v1/files/%s/%s/%s", (int)base_length, base, key, language, name);
		return;
	}
	if (!strcmp(name, "manifest.json"))
		name = "manifest";
	else if (!strcmp(name, "manifest.json.sig"))
		name = "manifest.sig";
	snprintf(url, (size_t)size, "%.*s/v2/files/%s/%s/%s?channel=%s", (int)base_length, base, key, language, name,
		channel);
}

/* one language's set of a channel fetched: a DELTA_CONFIG_FETCH_ result,
or _language_absent (the site has none in it, or none for this device) */
static int fetch_language(const struct delta_config_files_io *io, int title, const char *base, size_t base_length,
	const char *language, const char *channel)
{
	int (*get)(const char *, char *, int, int *, char *, int) = channel[0] ? io->get_granted : io->get;
	int in_use;
	/* (one byte past each limit shows something too large) */
	static char document[GAME_FILES_MANIFEST_SIZE + 2];
	static char data[GAME_FILES_FILE_SIZE + 2];
	char signature[GAME_FILES_SIGNATURE_TEXT_SIZE + 2], url[URL_SIZE], error[160], why[WHY_SIZE], line[LINE_SIZE];
	const char *key = titles_key(title);
	struct files_set *set;
	unsigned int last;
	int status, size = 0, signature_size = 0, index, total = 0;

	if (!get)
		return _language_absent;
	set_url(url, (int)sizeof(url), base, base_length, key, language, channel, "manifest.json");
	error[0] = 0;
	status = get(url, document, sizeof(document), &size, error, sizeof(error));
	/* (a channel's: not for this device, 401 or 403, is none) */
	if (status == 404 || (channel[0] && (status == 401 || status == 403)))
		return _language_absent;
	if (status != 200)
	{
		snprintf(line, sizeof(line), "Delta: no game files for %s from the site (%s)", key,
			status ? "the server refused" : error[0] ? error : "no answer");
		say(io, line);
		return DELTA_CONFIG_FETCH_FAILED;
	}
	if (size < 0 || size > GAME_FILES_MANIFEST_SIZE)
	{
		snprintf(line, sizeof(line), "Delta: refused the game files for %s (%s): the manifest is too large", key,
			language);
		say(io, line);
		return DELTA_CONFIG_FETCH_FAILED;
	}
	set_url(url, (int)sizeof(url), base, base_length, key, language, channel, "manifest.json.sig");
	status = get(url, signature, sizeof(signature), &signature_size, error, sizeof(error));
	if (status != 200 || signature_size < 0 || signature_size > GAME_FILES_SIGNATURE_TEXT_SIZE)
	{
		snprintf(line, sizeof(line), "Delta: refused the game files for %s (%s): no signature", key, language);
		say(io, line);
		return DELTA_CONFIG_FETCH_FAILED;
	}
	set = calloc(1, sizeof(*set));
	if (!set)
		return DELTA_CONFIG_FETCH_FAILED;
	set->title = title;
	delta_services_copy(set->language, sizeof(set->language), language);
	delta_services_copy(set->channel, sizeof(set->channel), channel);
	if (!game_files_check(document, (size_t)size, signature, (size_t)signature_size, io->keys, key, language,
		&set->manifest, why, sizeof(why)))
	{
		snprintf(line, sizeof(line), "Delta: refused the game files for %s (%s): %s", key, language, why);
		say(io, line);
		set_free(set);
		return DELTA_CONFIG_FETCH_FAILED;
	}
	/* (the signed bytes say the channel: a test set is never the main one's,
	nor the main one a test set) */
	if (strcmp(set->manifest.channel, channel))
	{
		snprintf(line, sizeof(line), "Delta: refused the game files for %s (%s): the set is %s%s's", key, language,
			set->manifest.channel[0] ? "the channel " : "the main channel", set->manifest.channel);
		say(io, line);
		set_free(set);
		return DELTA_CONFIG_FETCH_FAILED;
	}
	/* (a serial only goes up in its channel: an equal one is the set in use,
	or the channel's cached set going back into use; an older one a
	rollback) */
	last = serial_in_use(io, title, language, channel, &in_use);
	if (set->manifest.serial == last && in_use)
	{
		set_free(set);
		return DELTA_CONFIG_FETCH_SAME;
	}
	if (set->manifest.serial < last)
	{
		snprintf(line, sizeof(line), "Delta: refused the game files for %s (%s): serial %u is older than %u", key,
			language, set->manifest.serial, last);
		say(io, line);
		set_free(set);
		return DELTA_CONFIG_FETCH_FAILED;
	}
	for (index = 0; index < set->manifest.count; index++)
	{
		const struct game_files_entry *entry = &set->manifest.files[index];
		int length = 0;

		/* (a kind this build doesn't know: skipped) */
		if (!entry->kind)
			continue;
		set_url(url, (int)sizeof(url), base, base_length, key, language, channel, entry->name);
		status = get(url, data, sizeof(data), &length, error, sizeof(error));
		if (status != 200 || length < 0 ||
			!game_files_file_check(entry, data, (size_t)length, why, sizeof(why)))
		{
			snprintf(line, sizeof(line), "Delta: refused the game files for %s (%s): %s %s", key, language,
				entry->name, status != 200 ? "could not be fetched" : why);
			say(io, line);
			set_free(set);
			return DELTA_CONFIG_FETCH_FAILED;
		}
		set->data[index] = malloc((size_t)length + 1);
		if (!set->data[index])
		{
			set_free(set);
			return DELTA_CONFIG_FETCH_FAILED;
		}
		memcpy(set->data[index], data, (size_t)length);
		set->data[index][length] = 0;
		total++;
	}
	if (!cache_save(io, set, document, size, signature, signature_size))
	{
		snprintf(line, sizeof(line), "Delta: the game files for %s (%s) could not be cached", key, language);
		say(io, line);
	}
	snprintf(line, sizeof(line), "Delta: game files for %s (%s%s%s), serial %u: %d file%s", key, language,
		channel[0] ? ", " : "", channel, set->manifest.serial, total, total == 1 ? "" : "s");
	use(set);
	files.said[0] = 0;
	if (io->note)
		io->note(line);
	return DELTA_CONFIG_FETCH_TAKEN;
}

int delta_config_files_fetch(const struct delta_config_files_io *io)
{
	char list[2][GAME_FILES_LANGUAGE_SIZE];
	const char *base, *channel;
	size_t length;
	int title, count, index;

	if (!io || !io->title || !io->get)
		return DELTA_CONFIG_FETCH_FAILED;
	title = titles_known(io->title());
	channel = wanted_channel(io);
	if (files.title_read != title || strcmp(files.channel_read, channel))
	{
		files.title_read = title;
		delta_services_copy(files.channel_read, sizeof(files.channel_read), channel);
		cache_use(io, title, channel);
	}
	/* (no key, nothing to check a set with; no site, the player's choice) */
	base = io->base ? io->base() : "";
	if (!game_files_keys_set(io->keys) || !base || !base[0])
		return DELTA_CONFIG_FETCH_NONE;
	length = strlen(base);
	while (length && base[length - 1] == '/')
		length--;
	count = languages(io, list);
	for (index = 0; index < count; index++)
	{
		int result = _language_absent;

		/* (the channel's set, else the main one's) */
		if (channel[0])
			result = fetch_language(io, title, base, length, list[index], channel);
		if (result == _language_absent)
			result = fetch_language(io, title, base, length, list[index], "");
		if (result != _language_absent)
		{
			if (result != DELTA_CONFIG_FETCH_FAILED)
				files.none_said = 0;
			return result;
		}
	}
	/* (none published for the title: said once, the cached set kept) */
	if (!files.none_said && io->note)
	{
		char line[LINE_SIZE];

		snprintf(line, sizeof(line), "Delta: the site has no game files for %s", titles_key(title));
		io->note(line);
	}
	files.none_said = 1;
	return DELTA_CONFIG_FETCH_NONE;
}

void delta_config_files_poll(const struct delta_config_files_io *io)
{
	unsigned long now;
	int refresh;

	if (!io || !io->now)
		return;
	now = io->now();
	pthread_mutex_lock(&files_lock);
	refresh = files.refresh;
	files.refresh = 0;
	pthread_mutex_unlock(&files_lock);
	if (refresh && files.timed && (long)(files.next - now) > REFRESH_SOONEST)
		files.next = now + REFRESH_SOONEST;
	if (files.timed && (long)(now - files.next) < 0)
		return;
	files.timed = 1;
	files.next = now + (delta_config_files_fetch(io) == DELTA_CONFIG_FETCH_FAILED ? RETRY_INTERVAL : POLL_INTERVAL);
}

void delta_config_files_reset(void)
{
	use(NULL);
	pthread_mutex_lock(&files_lock);
	files.title_read = 0;
	files.channel_read[0] = 0;
	files.timed = 0;
	files.refresh = 0;
	files.said[0] = 0;
	files.none_said = 0;
	pthread_mutex_unlock(&files_lock);
}

/* ---------- reading (any thread) */

int delta_config_file_get(int title, int kind, const char *language, struct delta_config_file *file)
{
	const struct game_files_entry *entry;
	int result = DELTA_SERVICE_OFFLINE;

	if (file)
		memset(file, 0, sizeof(*file));
	title = titles_known(title);
	pthread_mutex_lock(&files_lock);
	if (files.set && files.set->title == title && (!language || !strcmp(language, files.set->language)) &&
		(entry = set_entry(files.set, kind, NULL)) != NULL)
	{
		result = DELTA_SERVICE_OK;
		if (file)
		{
			file->title = title;
			file->kind = kind;
			delta_services_copy(file->name, sizeof(file->name), entry->name);
			delta_services_copy(file->language, sizeof(file->language), files.set->language);
			file->version = files.set->manifest.serial;
			file->signed_ok = 1;
			file->size = (int)entry->size;
		}
	}
	pthread_mutex_unlock(&files_lock);
	return result;
}

int delta_config_file_copy(int title, int kind, char *data, int size)
{
	const struct game_files_entry *entry;
	int result = DELTA_SERVICE_OFFLINE, at = 0;

	if (data && size > 0)
		data[0] = 0;
	title = titles_known(title);
	pthread_mutex_lock(&files_lock);
	if (files.set && files.set->title == title && (entry = set_entry(files.set, kind, &at)) != NULL)
	{
		if (!data || size <= (int)entry->size)
			result = DELTA_SERVICE_BAD;
		else
		{
			memcpy(data, files.set->data[at], entry->size);
			data[entry->size] = 0;
			result = (int)entry->size;
		}
	}
	pthread_mutex_unlock(&files_lock);
	return result;
}

int delta_config_file_refresh(int title)
{
	(void)title;
	pthread_mutex_lock(&files_lock);
	files.refresh = 1;
	pthread_mutex_unlock(&files_lock);
	return DELTA_SERVICE_OK;
}

/* a line of text (from at to its line feed) into out, tabs as spaces and
any other control character left out; the next line's start */
static const char *line_take(const char *at, char *out, int size)
{
	int used = 0;

	for (; *at && *at != '\n'; at++)
	{
		unsigned char c = (unsigned char)*at;

		if (c == '\t')
			c = ' ';
		if (c < 0x20 || c == 0x7F)
			continue;
		if (used < size - 1)
			out[used++] = (char)c;
	}
	out[used] = 0;
	/* (trailing spaces off) */
	while (used > 0 && out[used - 1] == ' ')
		out[--used] = 0;
	return *at ? at + 1 : at;
}

int delta_config_motd(int title, char *heading, int heading_size, char *line, int line_size, unsigned int *serial)
{
	const struct game_files_entry *entry;
	int result = DELTA_SERVICE_OFFLINE, at = 0;

	if (heading && heading_size > 0)
		heading[0] = 0;
	if (line && line_size > 0)
		line[0] = 0;
	if (serial)
		*serial = 0;
	if (!heading || heading_size <= 0 || !line || line_size <= 0)
		return DELTA_SERVICE_BAD;
	title = titles_known(title);
	pthread_mutex_lock(&files_lock);
	if (files.set && files.set->title == title && (entry = set_entry(files.set, DELTA_CONFIG_MOTD, &at)) != NULL)
	{
		const char *text = files.set->data[at];
		char piece[DELTA_CONFIG_LINE_SIZE * 4], joined[DELTA_CONFIG_LINE_SIZE * 4] = "";

		/* (the first line that has something: the heading) */
		do
			text = line_take(text, piece, sizeof(piece));
		while (!piece[0] && *text);
		if (piece[0])
		{
			delta_services_copy(heading, heading_size, piece);
			while (*text)
			{
				size_t used = strlen(joined);

				text = line_take(text, piece, sizeof(piece));
				if (piece[0] && used + strlen(piece) + 2 < sizeof(joined))
					snprintf(joined + used, sizeof(joined) - used, "%s%s", used ? " " : "", piece);
			}
			delta_services_copy(line, line_size, joined);
			if (serial)
				*serial = files.set->manifest.serial;
			result = DELTA_SERVICE_OK;
		}
	}
	pthread_mutex_unlock(&files_lock);
	return result;
}

int delta_config_tip(int title, unsigned int pick, char *text, int size)
{
	const struct game_files_entry *entry;
	int result = DELTA_SERVICE_OFFLINE, at = 0;

	if (!text || size <= 0)
		return DELTA_SERVICE_BAD;
	text[0] = 0;
	title = titles_known(title);
	pthread_mutex_lock(&files_lock);
	if (files.set && files.set->title == title && (entry = set_entry(files.set, DELTA_CONFIG_TIPS, &at)) != NULL)
	{
		const char *data = files.set->data[at], *walk;
		char piece[DELTA_CONFIG_LINE_SIZE * 4];
		unsigned int count = 0, wanted;

		for (walk = data; *walk;)
		{
			walk = line_take(walk, piece, sizeof(piece));
			count += piece[0] != 0;
		}
		if (count)
		{
			wanted = pick % count;
			count = 0;
			for (walk = data; *walk;)
			{
				walk = line_take(walk, piece, sizeof(piece));
				if (piece[0] && count++ == wanted)
				{
					delta_services_copy(text, size, piece);
					result = DELTA_SERVICE_OK;
					break;
				}
			}
		}
	}
	pthread_mutex_unlock(&files_lock);
	return result;
}

/* ---------- the JSON kinds */

/* the settings a title's network.json may set, with the built-in values
(a title not here has none). Halo 2's search tuning is the original's
(halo2-decompiled, network_tuning_defaults.cpp:
network_configuration_set_defaults), read for the searches and ranks to
come; the events' are ours (port_config.c's network.events_*) */
static const struct game_files_setting halo1_settings[] =
{
	{ "events_positions", 2, 0, 60 },
	{ "events_limit", 40000, 64, 200000 },
};

static const struct game_files_setting halo2_settings[] =
{
	{ "events_positions", 2, 0, 60 },
	{ "events_limit", 40000, 64, 200000 },
	{ "extra_gather_time", 60000, 0, 3600000 },
	{ "base_search_time", 240000, 0, 3600000 },
	{ "extra_search_time", 60000, 0, 3600000 },
	{ "maximum_search_result_count", 150, 1, 1000 },
	{ "initial_search_score", 200, 0, 10000 },
	{ "final_search_score", 100, 0, 10000 },
	{ "rewarded_level_gap", 4, 0, 100 },
	{ "equal_level_bonus", 100, 0, 10000 },
	{ "level_bonus_baseline", 25, 0, 10000 },
	{ "exact_fit_bonus", 50, 0, 10000 },
	{ "partial_results_wait_time", 5000, 0, 600000 },
	{ "missing_player_wait_time", 10000, 0, 600000 },
	{ "maximum_wait_bonus", 100, 0, 10000 },
	{ "party_team_bonus", 100, 0, 10000 },
	{ "rating_gap_penalty", 50, 0, 10000 },
};

static const struct game_files_setting *title_settings(int title, int *count)
{
	switch (titles_known(title))
	{
	case TITLE_HALO1:
		*count = (int)(sizeof(halo1_settings) / sizeof(halo1_settings[0]));
		return halo1_settings;
	case TITLE_HALO2:
		*count = (int)(sizeof(halo2_settings) / sizeof(halo2_settings[0]));
		return halo2_settings;
	default:
		*count = 0;
		return NULL;
	}
}

/* (under the lock) the set's file of a kind for title: its bytes and
length, else NULL */
static const char *kind_data(int title, int kind, size_t *size)
{
	const struct game_files_entry *entry;
	int at = 0;

	if (!files.set || files.set->title != titles_known(title) || !(entry = set_entry(files.set, kind, &at)))
		return NULL;
	*size = entry->size;
	return files.set->data[at];
}

int delta_config_setting(int title, const char *playlist, const char *name, long long *value)
{
	long long values[GAME_FILES_READERS_SETTINGS_MOST];
	const struct game_files_setting *settings;
	const char *data;
	size_t size = 0;
	int count, index, result = DELTA_SERVICE_OFFLINE;

	settings = title_settings(title, &count);
	for (index = 0; index < count && (!name || strcmp(settings[index].name, name)); index++)
		;
	if (!value || index >= count)
		return DELTA_SERVICE_BAD;
	*value = settings[index].fallback;
	pthread_mutex_lock(&files_lock);
	data = kind_data(title, DELTA_CONFIG_NETWORK, &size);
	if (data && game_files_network(data, size, settings, count, playlist, values))
	{
		*value = values[index];
		result = DELTA_SERVICE_OK;
	}
	pthread_mutex_unlock(&files_lock);
	return result;
}

int delta_config_playlist_text(int title, const char *playlist, char *name, int name_size, char *description,
	int description_size)
{
	const char *data;
	size_t size = 0;
	int result = DELTA_SERVICE_OFFLINE;

	if (name && name_size > 0)
		name[0] = 0;
	if (description && description_size > 0)
		description[0] = 0;
	pthread_mutex_lock(&files_lock);
	data = kind_data(title, DELTA_CONFIG_PLAYLISTS, &size);
	if (data && game_files_playlist(data, size, playlist, name, name_size > 0 ? (size_t)name_size : 0,
		description, description_size > 0 ? (size_t)description_size : 0))
	{
		result = DELTA_SERVICE_OK;
	}
	pthread_mutex_unlock(&files_lock);
	return result;
}

int delta_config_game_set(int title, const char *id, struct game_files_game_set *set)
{
	const char *data;
	size_t size = 0;
	int result = DELTA_SERVICE_OFFLINE;

	if (!set)
		return DELTA_SERVICE_BAD;
	memset(set, 0, sizeof(*set));
	pthread_mutex_lock(&files_lock);
	data = kind_data(title, DELTA_CONFIG_GAME_SETS, &size);
	if (data && game_files_game_set(data, size, id, set))
		result = DELTA_SERVICE_OK;
	pthread_mutex_unlock(&files_lock);
	return result;
}

int delta_config_ban_text(int title, int reason, char *text, int size)
{
	const char *data;
	size_t length = 0;
	int result = DELTA_SERVICE_OFFLINE;

	if (!text || size <= 0)
		return DELTA_SERVICE_BAD;
	text[0] = 0;
	pthread_mutex_lock(&files_lock);
	data = kind_data(title, DELTA_CONFIG_BAN_TEXTS, &length);
	if (data && game_files_ban_text(data, length, reason, text, (size_t)size))
		result = DELTA_SERVICE_OK;
	pthread_mutex_unlock(&files_lock);
	return result;
}
