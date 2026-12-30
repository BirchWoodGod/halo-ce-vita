/*
SPV3_UPDATES.C

SPV3's news and updated files for the setup screen (spv3_updates.h). SPV3.4's
launcher (github.com/Masterz1337/SPV3.4, MIT, the SPV3 Team; its UPDATES.md)
reads news.json from that repository: "message", the news line;
"update_page", where its released files are got; "files", each released file
as { path, sha256, size, url }; and "packages", zips of several, each listing
its files the same way. A path listed twice is the first listing's, as its
launcher has it.

Here news.json is read from network.spv3_news_url (https://, or http:// on
this computer for tests; network.online on), and each file it lists that SPV3
mode reads is held against the player's: SPV3's maps, resource maps and
movies in its folder, where the installer put them (spv3_installer.c). One
missing, of another size, or of another SHA-256 has an update. A file of the
same size is read whole for its SHA-256, the rest never; the hash is kept
with the file's size and modification time (<cache>/spv3_hashes.txt), so a
file that hasn't changed isn't read again the next session (SPV3's two big
resource maps and two of its movies are 2.9 GB together). Their programs and
libraries, which this game never uses, are left out. Nothing is downloaded
but news.json: the player gets SPV3's files from SPV3's own page.

news.json lists SPV3 3.4's files, and ADD SPV3 installs 3.3.0
(spv3_installer.c). Held against 3.4's list, a whole and correct 3.3.0
install has every level "outdated" and 3.4's new maps "missing", none of
which is a fault of the player's files, and 3.4's zips are not ones ADD SPV3
takes. So when a file that differs from the list is 3.3.0's own (its size is
the installer's for that name), the install is counted as 3.3.0's: no file
count, and the row says the newer release is out (spv3_updates_newer_release).
*/

/* (the builds whose setup screen has SPV3, launcher.c's: not the server's) */
#if defined(HALO_64BIT) && defined(HALO_CUSTOM_EDITION) && !defined(HALO_WINDOW_TRANSLATED) && !defined(HALO_SERVER)

#include "../../../../linux/src/spv3_updates.h"
#include "../../../../linux/src/spv3_installer.h"
#include "../../../../linux/src/platform.h"
#include "../../../../linux/src/port_config.h"
#include "../../../../linux/src/posix.h"
#include "../../../../linux/src/json_reader.h"
#include "../../../../linux/src/http_url_rules.h"
#include "../../../../linux/game/content_sha256.h"
#ifdef HALO_GAME_BROWSER
#include "../../../../linux/src/browser_http.h"
#endif

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- constants */

enum
{
	/* news.json is some 40 KB */
	SPV3_NEWS_MAXIMUM = 1 << 20,
	SPV3_FILES_MAXIMUM = 1024,
	SPV3_PATH_SIZE = 160,
	SPV3_NEWS_SIZE = 2048,
	SPV3_PAGE_SIZE = 512,
};

#define SPV3_UPDATES_REPOSITORY "https://github.com/Masterz1337/SPV3.4"
#define SPV3_UPDATES_DEFAULT_PAGE SPV3_UPDATES_REPOSITORY "/releases"
/* the release that repository's news.json lists, as the player reads it */
#define SPV3_UPDATES_RELEASE_NAME "3.4"

/* ---------- structures */

struct spv3_file
{
	char path[SPV3_PATH_SIZE];
	char sha256[65];
	long long size;
};

/* ---------- globals */

static SDL_AtomicInt spv3_updates_status;
static char spv3_updates_folder[1024];
/* (the thread's, read once spv3_updates_status says done) */
static int spv3_updates_count;
/* (whether the player's files are the release ADD SPV3 installs, and
news.json lists another's) */
static int spv3_updates_newer;
static char spv3_updates_news[SPV3_NEWS_SIZE];
static char spv3_updates_page[SPV3_PAGE_SIZE];

/* ---------- reading news.json */

struct spv3_news
{
	char message[SPV3_NEWS_SIZE];
	char page[SPV3_PAGE_SIZE];
	struct spv3_file *files;
	int file_count;
};

/* a size as a number or a string of digits */
static int spv3_json_size(struct json *json, long long *size)
{
	char text[32];
	long long value = 0;
	int index;

	if (!peek(json, '"'))
		return json_integer(json, 0, (long long)1 << 50, size);
	if (!json_string(json, text, sizeof(text)))
		return 0;
	for (index = 0; text[index]; index++)
	{
		if (text[index] < '0' || text[index] > '9' || index > 15)
			return 1;
		value = value * 10 + (text[index] - '0');
	}
	if (index)
		*size = value;
	return 1;
}

/* one { path, sha256, size, url } into news's files, unless its path is
listed already */
static int spv3_json_file(struct json *json, struct spv3_news *news)
{
	struct spv3_file file;
	int index;

	memset(&file, 0, sizeof(file));
	file.size = -1;
	if (!take(json, '{'))
		return 0;
	if (!take(json, '}'))
	{
		do
		{
			char key[32];

			if (!json_string(json, key, sizeof(key)) || !take(json, ':'))
				return 0;
			if (!strcmp(key, "path"))
			{
				if (!json_string(json, file.path, sizeof(file.path)))
					return 0;
			}
			else if (!strcmp(key, "sha256"))
			{
				char hash[80];

				if (!json_string(json, hash, sizeof(hash)))
					return 0;
				if (strlen(hash) == 64)
				{
					for (index = 0; index < 64; index++)
						file.sha256[index] = (char)(hash[index] >= 'A' && hash[index] <= 'F' ? hash[index] - 'A' + 'a' :
							hash[index]);
				}
			}
			else if (!strcmp(key, "size"))
			{
				if (!spv3_json_size(json, &file.size))
					return 0;
			}
			else if (!json_skip(json, 0))
				return 0;
		} while (take(json, ','));
		if (!take(json, '}'))
			return 0;
	}
	if (!file.path[0] || news->file_count >= SPV3_FILES_MAXIMUM)
		return 1;
	for (index = 0; file.path[index]; index++)
	{
		if (file.path[index] == '\\')
			file.path[index] = '/';
	}
	for (index = 0; index < news->file_count; index++)
	{
		if (!SDL_strcasecmp(news->files[index].path, file.path))
			return 1;
	}
	news->files[news->file_count++] = file;
	return 1;
}

static int spv3_json_files(struct json *json, struct spv3_news *news)
{
	if (!take(json, '['))
		return 0;
	if (take(json, ']'))
		return 1;
	do
	{
		if (!spv3_json_file(json, news))
			return 0;
	} while (take(json, ','));
	return take(json, ']');
}

/* one package: its files, as the files list's */
static int spv3_json_package(struct json *json, struct spv3_news *news)
{
	if (!take(json, '{'))
		return 0;
	if (take(json, '}'))
		return 1;
	do
	{
		char key[32];

		if (!json_string(json, key, sizeof(key)) || !take(json, ':'))
			return 0;
		if (!strcmp(key, "files"))
		{
			if (!spv3_json_files(json, news))
				return 0;
		}
		else if (!json_skip(json, 0))
			return 0;
	} while (take(json, ','));
	return take(json, '}');
}

static int spv3_news_parse(const char *text, size_t length, struct spv3_news *news)
{
	struct json json;
	/* (packages after files, wherever news.json has them: a path in both is
	files's) */
	const char *packages = NULL;

	json.at = text;
	json.end = text + length;
	if (!take(&json, '{'))
		return 0;
	if (!take(&json, '}'))
	{
		do
		{
			char key[32];

			if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
				return 0;
			if (!strcmp(key, "message"))
			{
				if (!json_string(&json, news->message, sizeof(news->message)))
					return 0;
			}
			else if (!strcmp(key, "update_page"))
			{
				if (!json_string(&json, news->page, sizeof(news->page)))
					return 0;
			}
			else if (!strcmp(key, "files"))
			{
				if (!spv3_json_files(&json, news))
					return 0;
			}
			else if (!strcmp(key, "packages"))
			{
				skip_space(&json);
				packages = json.at;
				if (!json_skip(&json, 0))
					return 0;
			}
			else if (!json_skip(&json, 0))
				return 0;
		} while (take(&json, ','));
		if (!take(&json, '}'))
			return 0;
	}
	if (packages)
	{
		json.at = packages;
		if (!take(&json, '['))
			return 0;
		if (!take(&json, ']'))
		{
			do
			{
				if (!spv3_json_package(&json, news))
					return 0;
			} while (take(&json, ','));
		}
	}
	return 1;
}

/* ---------- the player's files */

/* where SPV3 mode reads a released file, under SPV3's folder (the
installer's targets): its maps and resource maps from maps/, its movies into
bink/; NULL for one it doesn't read */
static const char *spv3_local_path(const char *path, char *local, size_t size)
{
	static const char *const movies[] = { "attract.bik", "credits.bik", "credits_xbox.bik" };
	static const char *const resources[] = { "bitmaps.map", "sounds.map", "loc.map" };
	const char *name = path;
	size_t length, index;

	if (!SDL_strncasecmp(path, "maps/", 5))
		name = path + 5;
	length = strlen(name);
	if (!length || length >= 96)
		return NULL;
	for (index = 0; index < length; index++)
	{
		char c = name[index];

		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
			c == '.'))
		{
			return NULL;
		}
	}
	if (name != path)
	{
		int resource = 0;

		for (index = 0; index < SDL_arraysize(resources); index++)
			resource |= !SDL_strcasecmp(name, resources[index]);
		if (!resource && (length < 6 || SDL_strcasecmp(name + length - 5, ".yelo")))
			return NULL;
		snprintf(local, size, "%s", name);
		return local;
	}
	for (index = 0; index < SDL_arraysize(movies); index++)
	{
		if (!SDL_strcasecmp(name, movies[index]))
		{
			snprintf(local, size, "bink/%s", name);
			return local;
		}
	}
	return NULL;
}

/* ---------- the hashes kept between sessions

<cache>/spv3_hashes.txt, a line a file: its SHA-256, its size, its
modification time (seconds, nanoseconds) and its name under SPV3's folder.
A file whose size and time are its line's is the file hashed then, and is
not read again; any other is read and its line replaced. Only the lines of
the files a look held are written back. The file is a cache: deleting it
only costs the reading again. */

enum
{
	SPV3_HASHES_MAXIMUM = 64,
	SPV3_HASH_LINE_SIZE = 384,
};

struct spv3_hash
{
	char name[SPV3_PATH_SIZE];
	char sha256[65];
	long long size;
	unsigned long seconds, nanoseconds;
	/* held by this look: written back */
	int used;
};

static struct spv3_hash spv3_hashes[SPV3_HASHES_MAXIMUM];
static int spv3_hash_count;
static int spv3_hashes_changed;

/* a line of the file into hash: 0 if it isn't one */
static int spv3_hash_line_parse(const char *line, struct spv3_hash *hash)
{
	char sha256[80], name[SPV3_PATH_SIZE + 16];
	long long size = -1;
	unsigned long seconds = 0, nanoseconds = 0;
	int index;

	if (sscanf(line, "%79s %lld %lu %lu %175s", sha256, &size, &seconds, &nanoseconds, name) != 5)
		return 0;
	if (strlen(sha256) != 64 || size < 0 || strlen(name) >= SPV3_PATH_SIZE)
		return 0;
	for (index = 0; index < 64; index++)
	{
		if (!((sha256[index] >= '0' && sha256[index] <= '9') || (sha256[index] >= 'a' && sha256[index] <= 'f')))
			return 0;
	}
	memset(hash, 0, sizeof(*hash));
	snprintf(hash->name, sizeof(hash->name), "%s", name);
	snprintf(hash->sha256, sizeof(hash->sha256), "%s", sha256);
	hash->size = size;
	hash->seconds = seconds;
	hash->nanoseconds = nanoseconds;
	return 1;
}

static void spv3_hash_line_format(const struct spv3_hash *hash, char *line, size_t size)
{
	snprintf(line, size, "%s %lld %lu %lu %s\n", hash->sha256, hash->size, hash->seconds, hash->nanoseconds,
		hash->name);
}

/* the hash kept for a file of that name, size and modification time (marked
held), or NULL: one of the name with another size or time is not it */
static const char *spv3_hash_kept(struct spv3_hash *hashes, int count, const char *name, long long size,
	unsigned long seconds, unsigned long nanoseconds)
{
	int index;

	for (index = 0; index < count; index++)
	{
		if (!strcmp(hashes[index].name, name))
		{
			if (hashes[index].size != size || hashes[index].seconds != seconds ||
				hashes[index].nanoseconds != nanoseconds)
			{
				return NULL;
			}
			hashes[index].used = 1;
			return hashes[index].sha256;
		}
	}
	return NULL;
}

/* a file's hash kept (in place of its name's line, if any): the new count */
static int spv3_hash_keep(struct spv3_hash *hashes, int count, int maximum, const char *name, long long size,
	unsigned long seconds, unsigned long nanoseconds, const char *sha256)
{
	int index;

	if (strlen(name) >= SPV3_PATH_SIZE || strlen(sha256) != 64 || strchr(name, ' '))
		return count;
	for (index = 0; index < count && strcmp(hashes[index].name, name); index++)
		;
	if (index == count)
	{
		if (count >= maximum)
			return count;
		count++;
	}
	memset(&hashes[index], 0, sizeof(hashes[index]));
	snprintf(hashes[index].name, sizeof(hashes[index].name), "%s", name);
	snprintf(hashes[index].sha256, sizeof(hashes[index].sha256), "%s", sha256);
	hashes[index].size = size;
	hashes[index].seconds = seconds;
	hashes[index].nanoseconds = nanoseconds;
	hashes[index].used = 1;
	return count;
}

static void spv3_hashes_path(char *path, size_t size)
{
	snprintf(path, size, "%s/spv3_hashes.txt", platform_folder(_port_folder_cache));
}

static void spv3_hashes_load(void)
{
	char path[1200], line[SPV3_HASH_LINE_SIZE];
	FILE *file;

	spv3_hash_count = 0;
	spv3_hashes_changed = 0;
	spv3_hashes_path(path, sizeof(path));
	file = fopen(path, "r");
	if (!file)
		return;
	while (spv3_hash_count < SPV3_HASHES_MAXIMUM && fgets(line, sizeof(line), file))
	{
		if (spv3_hash_line_parse(line, &spv3_hashes[spv3_hash_count]))
			spv3_hash_count++;
	}
	fclose(file);
}

/* the held lines written back, when any changed or went (to a file beside
it, then renamed) */
static void spv3_hashes_save(void)
{
	char path[1200], part[1216], line[SPV3_HASH_LINE_SIZE];
	FILE *file;
	int index, dropped = 0;

	for (index = 0; index < spv3_hash_count; index++)
		dropped |= !spv3_hashes[index].used;
	if (!spv3_hashes_changed && !dropped)
		return;
	posix_make_directory(platform_folder(_port_folder_cache));
	spv3_hashes_path(path, sizeof(path));
	snprintf(part, sizeof(part), "%s.part", path);
	file = fopen(part, "w");
	if (!file)
		return;
	for (index = 0; index < spv3_hash_count; index++)
	{
		if (!spv3_hashes[index].used)
			continue;
		spv3_hash_line_format(&spv3_hashes[index], line, sizeof(line));
		fputs(line, file);
	}
	if (fclose(file) != 0 || posix_replace_file(part, path) != 0)
		remove(part);
}

/* (how many files a look read whole for their hash, and how many it didn't
have to, for the log) */
static int spv3_files_read, spv3_files_kept;

/* a file's SHA-256 in lower-case hexadecimal; 0 if it can't be read */
static int spv3_file_sha256(const char *path, char hex[65])
{
	static unsigned char buffer[1 << 16];
	struct content_sha256 context;
	unsigned char digest[CONTENT_SHA256_SIZE];
	SDL_IOStream *stream = SDL_IOFromFile(path, "rb");
	size_t read, index;

	if (!stream)
		return 0;
	content_sha256_begin(&context);
	while ((read = SDL_ReadIO(stream, buffer, sizeof(buffer))) > 0)
		content_sha256_add(&context, buffer, read);
	SDL_CloseIO(stream);
	content_sha256_end(&context, digest);
	for (index = 0; index < CONTENT_SHA256_SIZE; index++)
		snprintf(hex + index * 2, 3, "%02x", digest[index]);
	return 1;
}

/* whether the player's copy of a listed file is missing or not the one
listed; installed is set when a copy that isn't the one listed is the file
of the release ADD SPV3 installs (by its size: spv3_installer_known_size) */
static int spv3_file_outdated(const char *folder, const struct spv3_file *file, const char *local, int *installed)
{
	char directory[1200], path[1400], on_disk[256];
	const char *slash = strchr(local, '/');
	const char *name = slash ? slash + 1 : local;
	struct posix_file_information information;
	long long size;
	char hex[65];

	*installed = 0;
	if (slash)
	{
		char sub[32];

		snprintf(sub, sizeof(sub), "%.*s", (int)(slash - local), local);
		if (!posix_find_entry_case_insensitive(folder, sub, on_disk, sizeof(on_disk)))
			return 1;
		snprintf(directory, sizeof(directory), "%s/%s", folder, on_disk);
	}
	else
		snprintf(directory, sizeof(directory), "%s", folder);
	if (!posix_find_entry_case_insensitive(directory, name, on_disk, sizeof(on_disk)))
		return 1;
	snprintf(path, sizeof(path), "%s/%s", directory, on_disk);
	if (posix_stat(path, &information) != 0)
		return 1;
	size = (long long)(((unsigned long long)information.size_high << 32) | (unsigned long long)information.size_low);
	if (file->size >= 0 && size != file->size)
	{
		*installed = spv3_installer_known_size(local, (unsigned long long)size);
		return 1;
	}
	if (!file->sha256[0])
		return 0;
	{
		/* (kept from a session before, for the file as it is now: not
		read again) */
		const char *kept = spv3_hash_kept(spv3_hashes, spv3_hash_count, local, size,
			(unsigned long)information.modification_seconds, (unsigned long)information.modification_nanoseconds);

		if (kept)
		{
			snprintf(hex, sizeof(hex), "%s", kept);
			spv3_files_kept++;
		}
		else
		{
			if (!spv3_file_sha256(path, hex))
				return 1;
			spv3_hash_count = spv3_hash_keep(spv3_hashes, spv3_hash_count, SPV3_HASHES_MAXIMUM, local, size,
				(unsigned long)information.modification_seconds, (unsigned long)information.modification_nanoseconds,
				hex);
			spv3_hashes_changed = 1;
			spv3_files_read++;
		}
	}
	if (!strcmp(hex, file->sha256))
		return 0;
	*installed = spv3_installer_known_size(local, (unsigned long long)size);
	return 1;
}

/* what the row shows of a look: the files with updates, or none and the
newer release when any file that differs is the installed release's own (a
3.3.0 install held against 3.4's list) */
static void spv3_updates_result(int outdated, int installed, int *count, int *newer)
{
	*newer = installed > 0;
	*count = installed > 0 ? 0 : outdated;
}

/* ---------- the look */

/* whether news.json's "update_page" is one the UPDATES row may open: a page
of SPV3's own repository (as its news has it: .../releases/latest), with
nothing in it that could lead elsewhere. Any other is not opened: the
repository's releases are (SPV3_UPDATES_DEFAULT_PAGE) */
static int spv3_update_page_allowed(const char *page)
{
	size_t length = strlen(SPV3_UPDATES_REPOSITORY);
	const char *at;

	if (strncmp(page, SPV3_UPDATES_REPOSITORY, length) || (page[length] && page[length] != '/'))
		return 0;
	for (at = page + length; *at; at++)
	{
		unsigned char character = (unsigned char)*at;

		if (character <= ' ' || character >= 0x7f || character == '@' || character == '\\' || character == '%' ||
			(character == '.' && at[1] == '.'))
		{
			return 0;
		}
	}
	return 1;
}

#ifdef HALO_GAME_BROWSER
static int SDLCALL spv3_updates_thread(void *context)
{
	const char *url = config_string("network.spv3_news_url");
	struct spv3_news *news = SDL_calloc(1, sizeof(*news));
	char *text = SDL_malloc(SPV3_NEWS_MAXIMUM);
	char error[256] = "";
	int status, index, count = 0, checked = 0, installed = 0;

	(void)context;
	if (news)
		news->files = SDL_calloc(SPV3_FILES_MAXIMUM, sizeof(*news->files));
	if (!news || !news->files || !text)
	{
		platform_log("spv3 updates: out of memory");
		goto failed;
	}
	status = posix_browser_request(url, NULL, NULL, text, SPV3_NEWS_MAXIMUM, error, sizeof(error));
	if (status != 200)
	{
		platform_log("spv3 updates: news.json not read (%d%s%s)", status, error[0] ? ", " : "", error);
		goto failed;
	}
	if (!spv3_news_parse(text, strlen(text), news))
	{
		platform_log("spv3 updates: news.json isn't one SPV3's launcher reads");
		goto failed;
	}
	spv3_hashes_load();
	spv3_files_read = spv3_files_kept = 0;
	for (index = 0; index < news->file_count; index++)
	{
		char local[128];
		int from_release = 0;

		if (!spv3_local_path(news->files[index].path, local, sizeof(local)))
			continue;
		checked++;
		if (spv3_file_outdated(spv3_updates_folder, &news->files[index], local, &from_release))
		{
			if (count < 8)
				platform_log("spv3 updates: %s %s", news->files[index].path,
					from_release ? "is the installed release's" : "has an update");
			count++;
			installed += from_release;
		}
	}
	platform_log("spv3 updates: %d of the %d files news.json lists that SPV3 mode reads differ "
		"(%d listed in all, %d of them SPV3 %s's own)", count, checked, news->file_count, installed,
		spv3_installer_release_name());
	spv3_hashes_save();
	platform_log("spv3 updates: %d files read for their SHA-256, %d not read again (hashes kept from before)",
		spv3_files_read, spv3_files_kept);
	spv3_updates_result(count, installed, &spv3_updates_count, &spv3_updates_newer);
	if (spv3_updates_newer)
		platform_log("spv3 updates: the install is SPV3 %s and news.json lists SPV3 " SPV3_UPDATES_RELEASE_NAME
			": no file count shown", spv3_installer_release_name());
	snprintf(spv3_updates_news, sizeof(spv3_updates_news), "%s", news->message);
	/* (SPV3's page, in its own repository only; the repository's releases
	else) */
	snprintf(spv3_updates_page, sizeof(spv3_updates_page), "%s",
		spv3_update_page_allowed(news->page) ? news->page : SPV3_UPDATES_DEFAULT_PAGE);
	SDL_free(news->files);
	SDL_free(news);
	SDL_free(text);
	SDL_SetAtomicInt(&spv3_updates_status, SPV3_UPDATES_DONE);
	return 0;

failed:
	if (news)
		SDL_free(news->files);
	SDL_free(news);
	SDL_free(text);
	SDL_SetAtomicInt(&spv3_updates_status, SPV3_UPDATES_FAILED);
	return 0;
}
#endif

void spv3_updates_check(const char *folder, int again)
{
	int status = SDL_GetAtomicInt(&spv3_updates_status);
#ifdef HALO_GAME_BROWSER
	const char *url = config_string("network.spv3_news_url");
	SDL_Thread *thread;
#endif

	if (status == SPV3_UPDATES_CHECKING || (status != SPV3_UPDATES_IDLE && !again))
		return;
#ifdef HALO_GAME_BROWSER
	/* (the game's requests' rules: network.online, and https:// or this
	computer) */
	if (!config_boolean("network.online") || !url[0] || !http_url_safe_for_secret(url))
	{
		SDL_SetAtomicInt(&spv3_updates_status, SPV3_UPDATES_OFF);
		return;
	}
	snprintf(spv3_updates_folder, sizeof(spv3_updates_folder), "%s", folder);
	SDL_SetAtomicInt(&spv3_updates_status, SPV3_UPDATES_CHECKING);
	thread = SDL_CreateThread(spv3_updates_thread, "spv3 updates", NULL);
	if (thread)
		SDL_DetachThread(thread);
	else
		SDL_SetAtomicInt(&spv3_updates_status, SPV3_UPDATES_FAILED);
#else
	(void)folder;
	SDL_SetAtomicInt(&spv3_updates_status, SPV3_UPDATES_OFF);
#endif
}

int spv3_updates_state(int *count, char *news, int news_size, char *page, int page_size)
{
	int status = SDL_GetAtomicInt(&spv3_updates_status);
	int done = status == SPV3_UPDATES_DONE;

	if (count)
		*count = done ? spv3_updates_count : 0;
	if (news && news_size > 0)
		snprintf(news, (size_t)news_size, "%s", done ? spv3_updates_news : "");
	if (page && page_size > 0)
		snprintf(page, (size_t)page_size, "%s", done ? spv3_updates_page : SPV3_UPDATES_DEFAULT_PAGE);
	return status;
}

const char *spv3_updates_newer_release(void)
{
	return SDL_GetAtomicInt(&spv3_updates_status) == SPV3_UPDATES_DONE && spv3_updates_newer ?
		SPV3_UPDATES_RELEASE_NAME : NULL;
}

#endif
