"""Delta's game files in the game (port/linux/src/game_files.c, the check;
port/linux/src/delta_services/delta_config_files.c, the service;
docs/delta/services.md, "Game files").

A C program builds sets the way the site does (the manifest's bytes, its
signature over "chupathingy-game-files 1" and a line feed then those bytes,
by test keys made from fixed seeds, never the network's), serves them from
a test io, and checks:

- a valid set is taken whole, its message of the day and tips read, and it
  is cached;
- refused, with the set in use kept: a tampered file or manifest, an older
  serial, a signature without the prefix (or over another document), a
  manifest or file or set past its limits, too many files, the primary
  key past its epoch, another title's or language's manifest, text with a
  carriage return or a byte order mark, a known kind under another name;
- an equal serial is the set in use (nothing fetched again), a kind this
  build doesn't know is skipped, never fetched;
- the cache: read at the next start and checked again (a tampered cache is
  not used), kept when the site has none or refuses its set;
- no set anywhere: nothing (Halo CE shows what it shows today);
- the copy's language first, then English.

Needs a C compiler; no game assets, no network.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
"""

import shutil
import subprocess
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "port" / "linux" / "src"
SERVICES = SRC / "delta_services"
INCLUDE = ROOT / "port" / "linux" / "include"
MONOCYPHER = ROOT / "port" / "third_party" / "monocypher"

PROGRAM = r"""
#include "delta_services.h"
#include "delta_config_files.h"
#include "game_files.h"
#include "game_files_readers.h"
#include "titles.h"
#include "monocypher-ed25519.h"
#include "content_sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition, text) do { if (!(condition)) { printf("FAIL: %s\n", text); failures++; } } while (0)

/* ---------- test keys (#278's tests' seeds: bytes 0..31 and 32..63) */

static unsigned char public_keys[2][32];
static unsigned char secret_keys[2][64];
static unsigned char other_secret[64];
static const unsigned char last_epochs[2] = { 0, 255 };
static struct game_files_keys keys = { (const unsigned char (*)[32])public_keys, last_epochs, 2 };

static void make_keys(void)
{
	unsigned char seed[32], other_public[32];
	int index, key;

	for (key = 0; key < 2; key++)
	{
		for (index = 0; index < 32; index++)
			seed[index] = (unsigned char)(key * 32 + index);
		crypto_ed25519_key_pair(secret_keys[key], public_keys[key], seed);
	}
	for (index = 0; index < 32; index++)
		seed[index] = (unsigned char)(64 + index);
	crypto_ed25519_key_pair(other_secret, other_public, seed);
}

/* ---------- a site and a cache, in memory */

enum { MOST = 96, BODY = 300000 };

struct item
{
	char name[300];
	char *data;
	int size;
	int fetched;
};

static struct item site[MOST], cache[MOST];
static int requests;
static char language[8] = "en";
static int title = TITLE_HALO1;
static int site_down;
static char lines[16][400];
static int line_count;

static struct item *find(struct item *list, const char *name, int make)
{
	int index;

	for (index = 0; index < MOST; index++)
	{
		if (list[index].data && !strcmp(list[index].name, name))
			return &list[index];
	}
	if (!make)
		return NULL;
	for (index = 0; index < MOST; index++)
	{
		if (!list[index].data)
		{
			snprintf(list[index].name, sizeof(list[index].name), "%s", name);
			return &list[index];
		}
	}
	return NULL;
}

static void put(struct item *list, const char *name, const char *data, int size)
{
	struct item *item = find(list, name, 1);

	free(item->data);
	item->data = malloc((size_t)size + 1);
	memcpy(item->data, data, (size_t)size);
	item->data[size] = 0;
	item->size = size;
	item->fetched = 0;
}

static void clear(struct item *list)
{
	int index;

	for (index = 0; index < MOST; index++)
	{
		free(list[index].data);
		memset(&list[index], 0, sizeof(list[index]));
	}
}

static int io_title(void) { return title; }
static void io_language(char *text, int size) { snprintf(text, (size_t)size, "%s", language); }
static const char *io_base(void) { return "http://node.test/"; }
static unsigned long now_value = 1000;
static unsigned long io_now(void) { return now_value; }

static int io_get(const char *url, char *response, int size, int *length, char *error, int error_size)
{
	const char *path = url + strlen("http://node.test");
	struct item *item;

	requests++;
	if (site_down)
	{
		snprintf(error, (size_t)error_size, "%s", "no route");
		return 0;
	}
	if (!(item = find(site, path, 0)))
		return 404;
	item->fetched++;
	*length = item->size < size - 1 ? item->size : size - 1;
	memcpy(response, item->data, (size_t)*length);
	response[*length] = 0;
	return 200;
}

static int io_cache_read(const char *title_key, const char *lang, const char *name, char *data, int size)
{
	char path[300];
	struct item *item;

	snprintf(path, sizeof(path), "%s/%s/%s", title_key, lang, name);
	if (!(item = find(cache, path, 0)) || item->size >= size)
		return -1;
	memcpy(data, item->data, (size_t)item->size);
	return item->size;
}

static int io_cache_write(const char *title_key, const char *lang, const char *name, const char *data, int size)
{
	char path[300];

	snprintf(path, sizeof(path), "%s/%s/%s", title_key, lang, name);
	put(cache, path, data, size);
	return 1;
}

static void io_note(const char *line)
{
	if (line_count < 16)
		snprintf(lines[line_count++], sizeof(lines[0]), "%s", line);
}

/* (the test channel: what the tester's setting says, and whether the site
grants this device its sets) */
static const char *channel_value = "";
static int granted;
static const char *io_channel(void) { return channel_value; }

static int io_get_granted(const char *url, char *response, int size, int *length, char *error, int error_size)
{
	if (!granted)
	{
		requests++;
		return 403;
	}
	return io_get(url, response, size, length, error, error_size);
}

static struct delta_config_files_io io = { io_title, io_language, io_base, io_get, io_cache_read, io_cache_write,
	io_note, io_now, &keys, io_channel, io_get_granted };

static int said(const char *text)
{
	int index;

	for (index = 0; index < line_count; index++)
	{
		if (strstr(lines[index], text))
			return 1;
	}
	return 0;
}

/* ---------- sets, built as the site builds them */

struct file
{
	const char *kind;
	const char *name;
	const char *data;
	int size;
	/* what the manifest says instead (0: the truth) */
	int listed_size;
};

static char manifest_text[40000];
/* (a channel's set: its manifest says it) */
static const char *manifest_channel = "";

static int hex_of(const unsigned char *bytes, int count, char *text)
{
	int index;

	for (index = 0; index < count; index++)
		snprintf(text + index * 2, 3, "%02x", bytes[index]);
	return count * 2;
}

/* a manifest's text (json.dumps' look: spaces after ':' and ',') */
static int manifest_of(const char *title_key, const char *lang, unsigned int serial, const struct file *files, int count)
{
	int used = 0, index;

	used += snprintf(manifest_text + used, sizeof(manifest_text) - (size_t)used, "{\"version\": 1, \"title\": \"%s\", \"language\": \"%s\", \"serial\": %u, "
		"%s%s%s\"files\": [", title_key, lang, serial, manifest_channel[0] ? "\"channel\": \"" : "", manifest_channel,
		manifest_channel[0] ? "\", " : "");
	for (index = 0; index < count; index++)
	{
		unsigned char digest[32];
		char hex[65];

		content_sha256(files[index].data, (size_t)files[index].size, digest);
		hex_of(digest, 32, hex);
		used += snprintf(manifest_text + used, sizeof(manifest_text) - (size_t)used, "%s{\"kind\": \"%s\", \"name\": \"%s\", \"size\": %d, \"sha256\": \"%s\"}",
			index ? ", " : "", files[index].kind, files[index].name,
			files[index].listed_size ? files[index].listed_size : files[index].size, hex);
	}
	used += snprintf(manifest_text + used, sizeof(manifest_text) - (size_t)used, "]}");
	return used;
}

/* the .sig's text: 128 lowercase hex digits and a line feed */
static void sign(const unsigned char *secret, const char *prefix, const char *document, int size, char *text)
{
	static unsigned char message[60000];
	unsigned char signature[64];
	size_t length = strlen(prefix);

	memcpy(message, prefix, length);
	memcpy(message + length, document, (size_t)size);
	crypto_ed25519_sign(signature, secret, message, length + (size_t)size);
	hex_of(signature, 64, text);
	text[128] = '\n';
	text[129] = 0;
}

/* the set on the site, as served (and its files, unless tampered later) */
static void publish_with(const char *title_key, const char *lang, unsigned int serial, const struct file *files,
	int count, const unsigned char *secret, const char *prefix)
{
	char path[300], signature[140];
	int size = manifest_of(title_key, lang, serial, files, count), index;

	clear(site);
	sign(secret, prefix, manifest_text, size, signature);
	snprintf(path, sizeof(path), "/v1/files/%s/%s/manifest.json", title_key, lang);
	put(site, path, manifest_text, size);
	snprintf(path, sizeof(path), "/v1/files/%s/%s/manifest.json.sig", title_key, lang);
	put(site, path, signature, 129);
	for (index = 0; index < count; index++)
	{
		snprintf(path, sizeof(path), "/v1/files/%s/%s/%s", title_key, lang, files[index].name);
		put(site, path, files[index].data, files[index].size);
	}
}

/* a test set added to the site (the main set left there), at its /v2
addresses; its manifest says channel (NULL: says none) */
static void publish_test(const char *title_key, const char *lang, unsigned int serial, const struct file *files,
	int count, const char *channel)
{
	char path[300], signature[140];
	int size, index;

	manifest_channel = channel ? channel : "";
	size = manifest_of(title_key, lang, serial, files, count);
	manifest_channel = "";
	sign(secret_keys[0], GAME_FILES_CONTEXT, manifest_text, size, signature);
	snprintf(path, sizeof(path), "/v2/files/%s/%s/manifest?channel=test", title_key, lang);
	put(site, path, manifest_text, size);
	snprintf(path, sizeof(path), "/v2/files/%s/%s/manifest.sig?channel=test", title_key, lang);
	put(site, path, signature, 129);
	for (index = 0; index < count; index++)
	{
		snprintf(path, sizeof(path), "/v2/files/%s/%s/%s?channel=test", title_key, lang, files[index].name);
		put(site, path, files[index].data, files[index].size);
	}
}

static void publish(unsigned int serial, const struct file *files, int count)
{
	publish_with("halo1", "en", serial, files, count, secret_keys[0], GAME_FILES_CONTEXT);
}

static const char motd[] = "Game night Saturday\nBlood Gulch, CTF, all evening.\nBring friends.\n";
static const char tips[] = "Hold the Guide button for Delta.\n\nCrouch to hide your radar dot.\nA third tip.\n";

static const struct file good[] =
{
	{ "motd", "motd.txt", motd, sizeof(motd) - 1, 0 },
	{ "tips", "tips.txt", tips, sizeof(tips) - 1, 0 },
};

static int fetch(void)
{
	line_count = 0;
	return delta_config_files_fetch(&io);
}

/* the start of a run: nothing in memory, the cache as it is */
static void restart(void)
{
	delta_config_files_reset();
}

static int motd_is(const char *heading_wanted, unsigned int serial_wanted)
{
	char heading[96], line[256];
	unsigned int serial;

	return delta_config_motd(TITLE_HALO1, heading, sizeof(heading), line, sizeof(line), &serial) == DELTA_SERVICE_OK &&
		!strcmp(heading, heading_wanted) && serial == serial_wanted;
}

int main(void)
{
	char heading[96], line[256], text[1024];
	unsigned int serial;
	struct delta_config_file file;

	make_keys();

	/* ---------- nothing anywhere: nothing shown (today) */
	restart();
	CHECK(fetch() == DELTA_CONFIG_FETCH_NONE, "no set: none");
	CHECK(said("has no game files for halo1"), "no set: said once");
	CHECK(fetch() == DELTA_CONFIG_FETCH_NONE && line_count == 0, "no set: not said again");
	CHECK(delta_config_motd(TITLE_HALO1, heading, sizeof(heading), line, sizeof(line), &serial) == DELTA_SERVICE_OFFLINE &&
		!heading[0] && !line[0], "no set: no message");
	CHECK(delta_config_tip(TITLE_HALO1, 0, text, sizeof(text)) == DELTA_SERVICE_OFFLINE, "no set: no tip");
	CHECK(delta_config_file_get(TITLE_HALO1, DELTA_CONFIG_MOTD, NULL, &file) == DELTA_SERVICE_OFFLINE && !file.size,
		"no set: no file");

	/* ---------- a valid set: taken, read and cached */
	publish(5, good, 2);
	CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN, "valid: taken");
	CHECK(said("serial 5: 2 files"), "valid: said");
	CHECK(delta_config_motd(TITLE_HALO1, heading, sizeof(heading), line, sizeof(line), &serial) == DELTA_SERVICE_OK &&
		!strcmp(heading, "Game night Saturday") && !strcmp(line, "Blood Gulch, CTF, all evening. Bring friends.") &&
		serial == 5, "valid: the message's heading and line");
	CHECK(delta_config_tip(TITLE_HALO1, 0, text, sizeof(text)) == DELTA_SERVICE_OK &&
		!strcmp(text, "Hold the Guide button for Delta."), "tip 0");
	CHECK(delta_config_tip(TITLE_HALO1, 1, text, sizeof(text)) == DELTA_SERVICE_OK &&
		!strcmp(text, "Crouch to hide your radar dot."), "tip 1: a blank line skipped");
	CHECK(delta_config_tip(TITLE_HALO1, 4, text, sizeof(text)) == DELTA_SERVICE_OK &&
		!strcmp(text, "Crouch to hide your radar dot."), "tips go round");
	CHECK(delta_config_file_get(TITLE_HALO1, DELTA_CONFIG_TIPS, "en", &file) == DELTA_SERVICE_OK &&
		file.version == 5 && file.signed_ok && file.size == (int)sizeof(tips) - 1 && !strcmp(file.name, "tips.txt"),
		"the file's facts");
	CHECK(delta_config_file_copy(TITLE_HALO1, DELTA_CONFIG_MOTD, text, sizeof(text)) == (int)sizeof(motd) - 1 &&
		!strcmp(text, motd), "the file's bytes");
	CHECK(delta_config_file_copy(TITLE_HALO1, DELTA_CONFIG_MOTD, text, 8) == DELTA_SERVICE_BAD, "too small a copy");
	CHECK(delta_config_motd(TITLE_HALO2, heading, sizeof(heading), line, sizeof(line), &serial) == DELTA_SERVICE_OFFLINE,
		"another title's: none");
	CHECK(find(cache, "halo1/en/manifest.json", 0) && find(cache, "halo1/en/manifest.json.sig", 0) &&
		find(cache, "halo1/en/motd.txt", 0) && find(cache, "halo1/en/tips.txt", 0), "valid: cached");

	/* ---------- the same serial: the set in use, its files not fetched */
	requests = 0;
	CHECK(fetch() == DELTA_CONFIG_FETCH_SAME && requests == 2, "same serial: manifest and signature alone");

	/* ---------- refused, the set in use kept */
	{
		char tampered[sizeof(motd)];
		struct file bad[2];
		struct item *item;

		/* (a file changed after its manifest was signed) */
		publish(6, good, 2);
		item = find(site, "/v1/files/halo1/en/motd.txt", 0);
		item->data[0] = 'g';
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("SHA-256 does not match"), "tampered file: refused");
		CHECK(motd_is("Game night Saturday", 5), "tampered file: set 5 kept");
		/* (a file cut short) */
		publish(6, good, 2);
		find(site, "/v1/files/halo1/en/tips.txt", 0)->size -= 3;
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("not the size"), "a short file: refused");
		/* (the manifest changed after it was signed) */
		publish(6, good, 2);
		item = find(site, "/v1/files/halo1/en/manifest.json", 0);
		item->data[strstr(item->data, "\"serial\": 6") - item->data + 10] = '7';
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("signature does not match"), "tampered manifest: refused");
		/* (signed without the prefix; with another document's) */
		publish_with("halo1", "en", 6, good, 2, secret_keys[0], "");
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED, "no prefix: refused (the same line, not said twice)");
		publish_with("halo1", "en", 6, good, 2, secret_keys[0], "chupathingy-playlist-maps 1\n");
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED, "another prefix: refused (its line said once)");
		/* (a key that isn't one of the network's) */
		publish_with("halo1", "en", 6, good, 2, other_secret, GAME_FILES_CONTEXT);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED, "another key: refused");
		/* (an older serial: a rollback) */
		publish(4, good, 2);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("serial 4 is older than 5"), "older: refused");
		/* (the primary key past its last epoch; the recovery key may) */
		publish(1u << 24 | 1, good, 2);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("epoch"), "primary in epoch 1: refused");
		/* (another title's, another language's) */
		publish_with("halo2", "en", 6, good, 2, secret_keys[0], GAME_FILES_CONTEXT);
		put(site, "/v1/files/halo1/en/manifest.json", find(site, "/v1/files/halo2/en/manifest.json", 0)->data,
			find(site, "/v1/files/halo2/en/manifest.json", 0)->size);
		put(site, "/v1/files/halo1/en/manifest.json.sig", find(site, "/v1/files/halo2/en/manifest.json.sig", 0)->data, 129);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("another title's"), "another title's: refused");
		/* (Windows line ends; a byte order mark) */
		memcpy(bad, good, sizeof(bad));
		bad[0].data = "Title\r\nline\r\n";
		bad[0].size = 13;
		publish(6, bad, 2);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("line feeds"), "CR LF: refused");
		bad[0].data = "\xEF\xBB\xBFTitle\n";
		bad[0].size = 9;
		publish(6, bad, 2);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("byte order mark"), "BOM: refused");
		bad[0].data = "Title \xC0\xAF\n";
		bad[0].size = 9;
		publish(6, bad, 2);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("not UTF-8"), "overlong UTF-8: refused");
		/* (a known kind under another name) */
		memcpy(bad, good, sizeof(bad));
		bad[0].name = "news.txt";
		publish(6, bad, 2);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("another name"), "a known kind's other name: refused");
		CHECK(motd_is("Game night Saturday", 5), "after every refusal: set 5 kept");
		(void)tampered;
	}

	/* ---------- the limits */
	{
		static char big[GAME_FILES_FILE_SIZE + 2];
		static struct file many[40];
		static char names[40][32];
		struct file bad[2];
		struct item *item;
		int index;

		memset(big, 'a', sizeof(big));
		/* (a file past 256 KiB, listed as such: the manifest refused) */
		memcpy(bad, good, sizeof(bad));
		bad[1].data = big;
		bad[1].size = GAME_FILES_FILE_SIZE + 1;
		publish(6, bad, 2);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("size is wrong"), "a file past 256 KiB: refused");
		/* (one listed small, served large) */
		bad[1].listed_size = 10;
		publish(6, bad, 2);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("not the size"), "served larger than listed: refused");
		/* (33 files) */
		for (index = 0; index < 33; index++)
		{
			snprintf(names[index], sizeof(names[index]), "extra%d.txt", index);
			many[index].kind = "extra";
			many[index].name = names[index];
			many[index].data = "x\n";
			many[index].size = 2;
		}
		publish(6, many, 33);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("too many files"), "33 files: refused");
		/* (a set past 1 MiB: five files of 256 KiB) */
		for (index = 0; index < 5; index++)
		{
			many[index].data = big;
			many[index].size = GAME_FILES_FILE_SIZE;
		}
		publish(6, many, 5);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("set is too large"), "a set past 1 MiB: refused");
		/* (a manifest past 16 KiB, as served) */
		publish(6, good, 2);
		item = find(site, "/v1/files/halo1/en/manifest.json", 0);
		{
			static char padded[GAME_FILES_MANIFEST_SIZE + 100];

			memcpy(padded, item->data, (size_t)item->size);
			memset(padded + item->size, ' ', sizeof(padded) - (size_t)item->size);
			put(site, "/v1/files/halo1/en/manifest.json", padded, (int)sizeof(padded));
		}
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("manifest is too large"), "a manifest past 16 KiB: refused");
		CHECK(motd_is("Game night Saturday", 5), "after the limits: set 5 kept");
	}

	/* ---------- a kind this build doesn't know: skipped, never fetched */
	{
		struct file with[3] = { good[0], good[1], { "posters", "posters.bin", "\x01\x02", 2, 0 } };
		struct item *item;

		publish(7, with, 3);
		/* (its bytes aren't what the manifest says: it isn't looked at) */
		item = find(site, "/v1/files/halo1/en/posters.bin", 0);
		item->data[0] = 9;
		CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && !item->fetched, "unknown kind: skipped");
		CHECK(motd_is("Game night Saturday", 7), "set 7 taken");
	}

	/* ---------- the recovery key opens a new epoch */
	publish_with("halo1", "en", 1u << 24 | 1, good, 2, secret_keys[1], GAME_FILES_CONTEXT);
	CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && motd_is("Game night Saturday", 1u << 24 | 1), "recovery, epoch 1: taken");

	/* ---------- the cache: the next start */
	restart();
	clear(site);
	CHECK(fetch() == DELTA_CONFIG_FETCH_NONE, "the site has none");
	CHECK(said("from the cache") && motd_is("Game night Saturday", 1u << 24 | 1), "cached set used");
	/* (and an older set from the site isn't taken over it) */
	restart();
	publish(9, good, 2);
	CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && motd_is("Game night Saturday", 1u << 24 | 1),
		"older than the cache: refused, cache kept");
	/* (no answer: the cache kept) */
	restart();
	site_down = 1;
	CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("no game files for halo1 from the site"), "no answer: failed");
	CHECK(motd_is("Game night Saturday", 1u << 24 | 1), "no answer: cache kept");
	site_down = 0;
	/* (a tampered cache: not used, nothing shown) */
	restart();
	clear(site);
	find(cache, "halo1/en/motd.txt", 0)->data[2] = 'X';
	CHECK(fetch() == DELTA_CONFIG_FETCH_NONE && said("cached game files for halo1 (en) aren't used"),
		"tampered cache: said");
	CHECK(delta_config_motd(TITLE_HALO1, heading, sizeof(heading), line, sizeof(line), &serial) == DELTA_SERVICE_OFFLINE,
		"tampered cache: not used");

	/* ---------- the copy's language, then English */
	restart();
	clear(cache);
	snprintf(language, sizeof(language), "%s", "de");
	publish(3, good, 2);
	CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && delta_config_file_get(TITLE_HALO1, DELTA_CONFIG_MOTD, "en", &file) ==
		DELTA_SERVICE_OK, "no German set: English");
	publish_with("halo1", "de", 2, good, 2, secret_keys[0], GAME_FILES_CONTEXT);
	CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && delta_config_file_get(TITLE_HALO1, DELTA_CONFIG_MOTD, "de", &file) ==
		DELTA_SERVICE_OK && file.version == 2, "a German set: taken");
	snprintf(language, sizeof(language), "%s", "en");

	/* ---------- the test channel: a tester's copy, granted, gets the test set
	first, with its own serials and cache */
	{
		static const char test_motd[] = "Test night\nA new playlist to try.\n";
		static const struct file test_files[] =
		{
			{ "motd", "motd.txt", test_motd, sizeof(test_motd) - 1, 0 },
		};

		restart();
		clear(cache);
		publish(5, good, 2);
		publish_test("halo1", "en", 2, test_files, 1, "test");
		CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && motd_is("Game night Saturday", 5), "not a tester: the main set");
		channel_value = GAME_FILES_TEST_CHANNEL;
		granted = 1;
		CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && motd_is("Test night", 2) && find(cache, "halo1/en-test/manifest.json", 0),
			"a tester, granted: the test set, its serial below the main one's, cached apart");
		CHECK(fetch() == DELTA_CONFIG_FETCH_SAME, "the test set again: the same");
		restart();
		CHECK(motd_is("Test night", 2) || (fetch(), motd_is("Test night", 2)), "the next start: the cached test set");
		granted = 0;
		CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && motd_is("Game night Saturday", 5),
			"the grant gone: back to the main set, no rollback");
		granted = 1;
		CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && motd_is("Test night", 2), "granted again: the test set");
		channel_value = "";
		restart();
		CHECK(fetch() == DELTA_CONFIG_FETCH_SAME && motd_is("Game night Saturday", 5),
			"the tester's setting off: the main set from the cache, the same on the site");

		/* (the channel is in the signed bytes: a set of another channel than
		its address says is refused, the set in use kept) */
		channel_value = GAME_FILES_TEST_CHANNEL;
		restart();
		clear(cache);
		publish(5, good, 2);
		publish_test("halo1", "en", 3, test_files, 1, NULL);
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("the main channel"), "a main set at the test address: refused");
		channel_value = "";
		restart();
		clear(cache);
		manifest_channel = "test";
		publish(6, good, 2);
		manifest_channel = "";
		CHECK(fetch() == DELTA_CONFIG_FETCH_FAILED && said("the channel test"), "a test set at the main address: refused");
		granted = 0;
	}

	/* ---------- the title: another title's own set */
	restart();
	clear(cache);
	title = TITLE_HALO2;
	publish_with("halo2", "en", 1, good, 2, secret_keys[0], GAME_FILES_CONTEXT);
	CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN && delta_config_motd(TITLE_HALO2, heading, sizeof(heading), line,
		sizeof(line), &serial) == DELTA_SERVICE_OK && delta_config_motd(TITLE_HALO1, heading, sizeof(heading), line,
		sizeof(line), &serial) == DELTA_SERVICE_OFFLINE, "Halo 2's set is Halo 2's");
	title = TITLE_HALO1;

	/* ---------- the JSON kinds: each title's readers on the set in use */
	{
		static const char network[] = "{\"version\": 1, \"settings\": {\"events_positions\": 5},\n"
			" \"playlists\": {\"team_slayer\": {\"base_search_time\": 120000}}}\n";
		static const char playlists[] = "{\"version\": 1, \"playlists\": [{\"id\": \"team_slayer\", "
			"\"name\": \"Slayer en equipo\"}]}\n";
		static const char game_sets[] = "{\"version\": 1, \"game_sets\": [{\"id\": \"team_slayer\", "
			"\"entries\": [{\"map\": \"lockout\", \"variant\": \"Team Slayer\"}]}]}\n";
		static const char ban_texts[] = "{\"version\": 1, \"texts\": {\"3\": \"Quitting early.\"}}\n";
		static const struct file kinds[] =
		{
			{ "network", "network.json", network, sizeof(network) - 1, 0 },
			{ "playlists", "playlists.json", playlists, sizeof(playlists) - 1, 0 },
			{ "game_sets", "game_sets.json", game_sets, sizeof(game_sets) - 1, 0 },
			{ "ban_texts", "ban_texts.json", ban_texts, sizeof(ban_texts) - 1, 0 },
		};
		struct game_files_game_set set;
		char name[48], description[64];
		long long value = 0;

		restart();
		clear(cache);
		CHECK(delta_config_setting(TITLE_HALO1, NULL, "events_positions", &value) == DELTA_SERVICE_OFFLINE &&
			value == 2, "no set: the built-in setting");
		CHECK(delta_config_setting(TITLE_HALO1, NULL, "base_search_time", &value) == DELTA_SERVICE_BAD,
			"a setting another title's alone");
		title = TITLE_HALO2;
		publish_with("halo2", "en", 1, kinds, 4, secret_keys[0], GAME_FILES_CONTEXT);
		CHECK(fetch() == DELTA_CONFIG_FETCH_TAKEN, "the JSON kinds: taken");
		CHECK(delta_config_setting(TITLE_HALO2, NULL, "events_positions", &value) == DELTA_SERVICE_OK && value == 5,
			"a title's setting");
		CHECK(delta_config_setting(TITLE_HALO2, NULL, "base_search_time", &value) == DELTA_SERVICE_OK &&
			value == 240000, "the original's value where the file has none");
		CHECK(delta_config_setting(TITLE_HALO2, "team_slayer", "base_search_time", &value) == DELTA_SERVICE_OK &&
			value == 120000, "a playlist's setting");
		CHECK(delta_config_setting(TITLE_HALO1, NULL, "events_positions", &value) == DELTA_SERVICE_OFFLINE &&
			value == 2, "Halo 2's file isn't Halo 1's");
		CHECK(delta_config_playlist_text(TITLE_HALO2, "team_slayer", name, sizeof(name), description,
			sizeof(description)) == DELTA_SERVICE_OK && !strcmp(name, "Slayer en equipo") && !description[0],
			"a playlist's name");
		CHECK(delta_config_playlist_text(TITLE_HALO2, "rumble", name, sizeof(name), NULL, 0) ==
			DELTA_SERVICE_OFFLINE && !name[0], "a playlist the file doesn't name");
		CHECK(delta_config_game_set(TITLE_HALO2, "team_slayer", &set) == DELTA_SERVICE_OK && set.count == 1 &&
			!strcmp(set.entries[0].map, "lockout"), "a game set");
		CHECK(delta_config_ban_text(TITLE_HALO2, 3, name, sizeof(name)) == DELTA_SERVICE_OK &&
			!strcmp(name, "Quitting early."), "a ban text");
		CHECK(delta_config_ban_text(TITLE_HALO2, 4, name, sizeof(name)) == DELTA_SERVICE_OFFLINE, "no such ban text");
		title = TITLE_HALO1;
	}

	/* ---------- the timing: at once, then every half hour; a refresh sooner */
	restart();
	clear(cache);
	publish(1, good, 2);
	requests = 0;
	delta_config_files_poll(&io);
	CHECK(requests == 4, "first poll: fetched");
	requests = 0;
	now_value += 60 * 1000;
	delta_config_files_poll(&io);
	CHECK(requests == 0, "a minute later: not asked");
	delta_config_file_refresh(TITLE_HALO1);
	delta_config_files_poll(&io);
	now_value += 61 * 1000;
	delta_config_files_poll(&io);
	CHECK(requests == 2, "after a refresh: asked within a minute");
	requests = 0;
	now_value += 31 * 60 * 1000;
	delta_config_files_poll(&io);
	CHECK(requests == 2, "half an hour on: asked");

	printf("%s\n", failures ? "FAILED" : "PASS");
	return failures != 0;
}
"""


def compiler():
    found = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not found:
        pytest.skip("no C compiler")
    return found


def test_game_files(tmp_path):
    shutil.copy(INCLUDE / "titles.h", tmp_path / "titles.h")
    source = tmp_path / "game_files_check.c"
    source.write_text(PROGRAM)
    binary = tmp_path / "game_files_check"
    sources = [SERVICES / "delta_config_files.c", SERVICES / "delta_services.c",
               SRC / "game_files.c", ROOT / "port" / "common" / "content" / "game" / "content_sha256.c",
               MONOCYPHER / "monocypher.c", MONOCYPHER / "monocypher-ed25519.c"]
    subprocess.run([compiler(), "-std=gnu11", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Werror",
                    "-Wno-unused-const-variable", f"-I{tmp_path}", f"-I{SERVICES}", f"-I{SRC}",
                    f"-I{ROOT / 'port' / 'linux' / 'game'}", f"-I{MONOCYPHER}", "-o", str(binary), str(source)]
                   + [str(path) for path in sources], check=True)
    result = subprocess.run([str(binary)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout
    assert result.stdout.strip().endswith("PASS")


def test_the_game_list_thread_polls_it():
    # (the fetching is on the game list's thread, never the game's)
    browser = (SRC / "browser.c").read_text(encoding="utf-8")
    thread = browser[browser.index("static void *browser_thread("):browser.index("static void withdraw_at_exit(")]
    assert "delta_adapter_game_files_poll();" in thread
    guide = (ROOT / "port" / "common" / "ui" / "game" / "guide.c").read_text(encoding="utf-8")
    assert "delta_config_files_poll" not in guide and "delta_config_files_fetch" not in guide
