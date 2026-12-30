/*
GAME_FILES.C

Delta's game files checked and read (game_files.h; docs/delta/services.md,
"Game files"). The size first, then the signature, over GAME_FILES_CONTEXT
and the manifest's exact bytes (never read and written out again), by one
of Delta's keys (delta_key.h), the key allowed the serial's epoch as for
the legacy table (delta.c); only then is the manifest read, by a strict
parser: a known field of the wrong kind or out of its bounds, a name twice,
a known kind under another name or a set past a limit refuses the whole
manifest. Fields it does not know are passed over, and files of kinds it
does not know are kept in the manifest as kind 0, for the service to skip.

SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "game_files.h"
#include "../game/content_sha256.h"
#include "delta_key.h"
#include "json_reader.h"
#include "monocypher-ed25519.h"

#include <stdio.h>
#include <string.h>

/* ---------- constants */

#define GAME_FILES_EPOCH(serial) ((unsigned int)(serial) >> 24)

enum
{
	SIGNATURE_SIZE = 64,
	/* (the site's highest serial: one below 2^32 - 1) */
	MAXIMUM_SERIAL_VALUE = 4294967294u,
};

static const struct
{
	const char *key;
	const char *name;
} kinds[NUMBER_OF_GAME_FILES_KINDS] =
{
	{ "", "" },
	{ "motd", "motd.txt" },
	{ "tips", "tips.txt" },
	{ "network", "network.json" },
	{ "playlists", "playlists.json" },
	{ "playlist_descriptions", "playlist_descriptions.json" },
	{ "game_sets", "game_sets.json" },
	{ "ban_texts", "ban_texts.json" },
};

static const struct game_files_keys delta_keys =
{
	delta_public_keys,
	delta_key_last_epochs,
	(int)(sizeof(delta_public_keys) / sizeof(*delta_public_keys)),
};

/* ---------- private code */

static int fail(char *why, int why_size, const char *text)
{
	if (why && why_size > 0)
		snprintf(why, (size_t)why_size, "%s", text);
	return 0;
}

static int is_lower_or_digit(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

/* a file's name: [a-z0-9][a-z0-9_-]{0,47}, then .[a-z0-9]{1,8} or not; not
the manifest's own names */
static int name_valid(const char *text)
{
	size_t length = strlen(text), index, stem;
	const char *dot = strchr(text, '.');

	if (!length || !is_lower_or_digit(text[0]))
		return 0;
	stem = dot ? (size_t)(dot - text) : length;
	if (stem > 48)
		return 0;
	for (index = 1; index < stem; index++)
	{
		if (!is_lower_or_digit(text[index]) && text[index] != '_' && text[index] != '-')
			return 0;
	}
	if (dot)
	{
		size_t extension = length - stem - 1;

		if (extension < 1 || extension > 8)
			return 0;
		for (index = stem + 1; index < length; index++)
		{
			if (!is_lower_or_digit(text[index]))
				return 0;
		}
	}
	return strcmp(text, "manifest.json") && strcmp(text, "manifest.json.sig") && strcmp(text, "index.json");
}

/* a kind's key: [a-z][a-z0-9_]{0,31} */
static int kind_valid(const char *text)
{
	size_t length = strlen(text), index;

	if (length < 1 || length > 32 || text[0] < 'a' || text[0] > 'z')
		return 0;
	for (index = 1; index < length; index++)
	{
		if (!is_lower_or_digit(text[index]) && text[index] != '_')
			return 0;
	}
	return 1;
}

static int language_valid(const char *text)
{
	return strlen(text) == 2 && text[0] >= 'a' && text[0] <= 'z' && text[1] >= 'a' && text[1] <= 'z';
}

static int channel_valid(const char *text)
{
	size_t length = strlen(text), index;

	if (length < 1 || length >= GAME_FILES_CHANNEL_SIZE)
		return 0;
	for (index = 0; index < length; index++)
	{
		if (text[index] < 'a' || text[index] > 'z')
			return 0;
	}
	return 1;
}

static int title_valid(const char *text)
{
	size_t length = strlen(text), index;

	if (length < 1 || length >= GAME_FILES_TITLE_SIZE)
		return 0;
	for (index = 0; index < length; index++)
	{
		if (!is_lower_or_digit(text[index]))
			return 0;
	}
	return 1;
}

/* 64 lowercase hex digits into digest */
static int sha256_from_hex(const char *text, unsigned char *digest)
{
	size_t index;

	if (strlen(text) != GAME_FILES_SHA256_SIZE * 2)
		return 0;
	for (index = 0; index < GAME_FILES_SHA256_SIZE * 2; index++)
	{
		char c = text[index];

		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
			return 0;
	}
	for (index = 0; index < GAME_FILES_SHA256_SIZE; index++)
		digest[index] = (unsigned char)(hex_digit(text[index * 2]) << 4 | hex_digit(text[index * 2 + 1]));
	return 1;
}

static int read_entry(struct json *json, struct game_files_entry *entry, char *why, int why_size)
{
	enum { HAS_KIND = 1, HAS_NAME = 2, HAS_SIZE = 4, HAS_SHA = 8 };
	char kind[GAME_FILES_KIND_SIZE] = "";
	int seen = 0, index;

	memset(entry, 0, sizeof(*entry));
	if (!take(json, '{'))
		return fail(why, why_size, "a file is not an object");
	if (!peek(json, '}'))
	{
		do
		{
			char key[128], sha[GAME_FILES_SHA256_SIZE * 2 + 2];
			long long value;
			int bit = 0, ok = 1;

			if (!json_string(json, key, sizeof(key)) || !take(json, ':'))
				return fail(why, why_size, "a file is not JSON");
			if (!strcmp(key, "kind"))
				bit = HAS_KIND, ok = json_string(json, kind, sizeof(kind)) && kind_valid(kind);
			else if (!strcmp(key, "name"))
				bit = HAS_NAME, ok = json_string(json, entry->name, sizeof(entry->name)) && name_valid(entry->name);
			else if (!strcmp(key, "size"))
			{
				bit = HAS_SIZE, ok = json_integer(json, 0, GAME_FILES_FILE_SIZE, &value);
				if (ok)
					entry->size = (unsigned int)value;
			}
			else if (!strcmp(key, "sha256"))
				bit = HAS_SHA, ok = json_string(json, sha, sizeof(sha)) && sha256_from_hex(sha, entry->sha256);
			else
				ok = json_skip(json, 1);
			if (!ok)
			{
				if (why && why_size > 0)
					snprintf(why, (size_t)why_size, "a file's %s is wrong", bit ? key : "field");
				return 0;
			}
			if (seen & bit)
				return fail(why, why_size, "a file has a field twice");
			seen |= bit;
		} while (take(json, ','));
	}
	if (!take(json, '}'))
		return fail(why, why_size, "a file is not closed");
	if (seen != (HAS_KIND | HAS_NAME | HAS_SIZE | HAS_SHA))
		return fail(why, why_size, "a file lacks a field it must have");
	for (index = 1; index < NUMBER_OF_GAME_FILES_KINDS; index++)
	{
		if (!strcmp(kind, kinds[index].key))
		{
			/* (each kind has its one name) */
			if (strcmp(entry->name, kinds[index].name))
				return fail(why, why_size, "a file of a known kind has another name");
			entry->kind = index;
		}
	}
	return 1;
}

/* UTF-8, strictly: no overlong forms, no surrogates, nothing past U+10FFFF */
static int utf8_valid(const unsigned char *text, size_t size)
{
	size_t index = 0;

	while (index < size)
	{
		unsigned char c = text[index];
		unsigned int value, minimum;
		int more, k;

		if (c < 0x80)
		{
			index++;
			continue;
		}
		if ((c & 0xE0) == 0xC0)
			more = 1, value = c & 0x1F, minimum = 0x80;
		else if ((c & 0xF0) == 0xE0)
			more = 2, value = c & 0x0F, minimum = 0x800;
		else if ((c & 0xF8) == 0xF0)
			more = 3, value = c & 0x07, minimum = 0x10000;
		else
			return 0;
		if (size - index <= (size_t)more)
			return 0;
		for (k = 1; k <= more; k++)
		{
			if ((text[index + k] & 0xC0) != 0x80)
				return 0;
			value = value << 6 | (text[index + k] & 0x3F);
		}
		if (value < minimum || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF))
			return 0;
		index += (size_t)more + 1;
	}
	return 1;
}

/* ---------- public code */

const struct game_files_keys *game_files_delta_keys(void)
{
	return &delta_keys;
}

int game_files_keys_set(const struct game_files_keys *keys)
{
	int index, byte;

	for (index = 0; keys && index < keys->count; index++)
	{
		for (byte = 0; byte < 32; byte++)
		{
			if (keys->keys[index][byte])
				return 1;
		}
	}
	return 0;
}

const char *game_files_kind_key(int kind)
{
	return kind > 0 && kind < NUMBER_OF_GAME_FILES_KINDS ? kinds[kind].key : "";
}

const char *game_files_kind_name(int kind)
{
	return kind > 0 && kind < NUMBER_OF_GAME_FILES_KINDS ? kinds[kind].name : "";
}

int game_files_parse(const char *document, size_t size, struct game_files_manifest *manifest, char *why, int why_size)
{
	enum { HAS_VERSION = 1, HAS_TITLE = 2, HAS_LANGUAGE = 4, HAS_SERIAL = 8, HAS_FILES = 16, HAS_CHANNEL = 32 };
	struct json json;
	unsigned long total = 0;
	int seen = 0, index, other;

	memset(manifest, 0, sizeof(*manifest));
	if (size > GAME_FILES_MANIFEST_SIZE)
		return fail(why, why_size, "the manifest is too large");
	/* (UTF-8, no byte order mark: what the site writes) */
	if (!utf8_valid((const unsigned char *)document, size))
		return fail(why, why_size, "the manifest is not UTF-8");
	json.at = document;
	json.end = document + size;
	if (!take(&json, '{'))
		return fail(why, why_size, "the manifest is not a JSON object");
	if (!peek(&json, '}'))
	{
		do
		{
			char key[128];
			long long value;
			int bit = 0, ok = 1;

			if (!json_string(&json, key, sizeof(key)) || !take(&json, ':'))
				return fail(why, why_size, "the manifest is not JSON");
			if (!strcmp(key, "version"))
				bit = HAS_VERSION, ok = json_integer(&json, GAME_FILES_FORMAT, GAME_FILES_FORMAT, &value);
			else if (!strcmp(key, "title"))
				bit = HAS_TITLE, ok = json_string(&json, manifest->title, sizeof(manifest->title)) &&
					title_valid(manifest->title);
			else if (!strcmp(key, "language"))
				bit = HAS_LANGUAGE, ok = json_string(&json, manifest->language, sizeof(manifest->language)) &&
					language_valid(manifest->language);
			else if (!strcmp(key, "serial"))
			{
				bit = HAS_SERIAL, ok = json_integer(&json, 1, MAXIMUM_SERIAL_VALUE, &value);
				if (ok)
					manifest->serial = (unsigned int)value;
			}
			else if (!strcmp(key, "channel"))
				bit = HAS_CHANNEL, ok = json_string(&json, manifest->channel, sizeof(manifest->channel)) &&
					channel_valid(manifest->channel);
			else if (!strcmp(key, "files"))
			{
				bit = HAS_FILES;
				if (!take(&json, '['))
					ok = 0;
				else if (!take(&json, ']'))
				{
					do
					{
						if (manifest->count >= GAME_FILES_MOST)
							return fail(why, why_size, "the manifest lists too many files");
						if (!read_entry(&json, &manifest->files[manifest->count], why, why_size))
							return 0;
						total += manifest->files[manifest->count].size;
						manifest->count++;
					} while (take(&json, ','));
					ok = take(&json, ']');
				}
			}
			else
				ok = json_skip(&json, 1);
			if (!ok)
			{
				if (why && why_size > 0)
					snprintf(why, (size_t)why_size, "the manifest's %s is wrong", bit ? key : "field");
				return 0;
			}
			if (seen & bit)
				return fail(why, why_size, "the manifest has a field twice");
			seen |= bit;
		} while (take(&json, ','));
	}
	if (!take(&json, '}'))
		return fail(why, why_size, "the manifest is not closed");
	skip_space(&json);
	if (json.at != json.end)
		return fail(why, why_size, "something follows the manifest");
	if ((seen & ~HAS_CHANNEL) != (HAS_VERSION | HAS_TITLE | HAS_LANGUAGE | HAS_SERIAL | HAS_FILES))
		return fail(why, why_size, "the manifest lacks a field it must have");
	if (total > GAME_FILES_SET_SIZE)
		return fail(why, why_size, "the set is too large");
	for (index = 0; index < manifest->count; index++)
	{
		for (other = 0; other < index; other++)
		{
			if (!strcmp(manifest->files[index].name, manifest->files[other].name))
				return fail(why, why_size, "the manifest lists a file twice");
		}
	}
	return 1;
}

int game_files_check(const char *document, size_t size, const char *signature, size_t signature_length,
	const struct game_files_keys *keys, const char *title, const char *language, struct game_files_manifest *manifest,
	char *why, int why_size)
{
	static unsigned char message[sizeof(GAME_FILES_CONTEXT) - 1 + GAME_FILES_MANIFEST_SIZE];
	unsigned char bytes[SIGNATURE_SIZE];
	size_t context_size = sizeof(GAME_FILES_CONTEXT) - 1;
	size_t index;
	int signer = -1, key;

	memset(manifest, 0, sizeof(*manifest));
	if (size > GAME_FILES_MANIFEST_SIZE)
		return fail(why, why_size, "the manifest is too large");
	if (signature_length > GAME_FILES_SIGNATURE_TEXT_SIZE)
		return fail(why, why_size, "the signature is too long");
	/* (the legacy table's .sig: 128 hex digits, white space after them) */
	while (signature_length > SIGNATURE_SIZE * 2 && (signature[signature_length - 1] == '\n' ||
		signature[signature_length - 1] == '\r' || signature[signature_length - 1] == ' ' ||
		signature[signature_length - 1] == '\t'))
	{
		signature_length--;
	}
	if (signature_length != SIGNATURE_SIZE * 2)
		return fail(why, why_size, "the signature is not 128 hex digits");
	for (index = 0; index < SIGNATURE_SIZE; index++)
	{
		int high = hex_digit(signature[index * 2]), low = hex_digit(signature[index * 2 + 1]);

		if (high < 0 || low < 0)
			return fail(why, why_size, "the signature is not 128 hex digits");
		bytes[index] = (unsigned char)(high << 4 | low);
	}
	/* (the context, then the exact bytes fetched) */
	memcpy(message, GAME_FILES_CONTEXT, context_size);
	memcpy(message + context_size, document, size);
	for (key = 0; keys && key < keys->count && signer < 0; key++)
	{
		unsigned char any = 0;
		int byte;

		for (byte = 0; byte < 32; byte++)
			any |= keys->keys[key][byte];
		/* (Monocypher's check turns away an S past the group's order) */
		if (any && crypto_ed25519_check(bytes, keys->keys[key], message, context_size + size) == 0)
			signer = key;
	}
	if (signer < 0)
		return fail(why, why_size, "the signature does not match");
	if (!game_files_parse(document, size, manifest, why, why_size))
		return 0;
	if (GAME_FILES_EPOCH(manifest->serial) > keys->last_epochs[signer])
		return fail(why, why_size, "the serial's epoch is past its key's last");
	if (title && strcmp(title, manifest->title))
		return fail(why, why_size, "the manifest is another title's");
	if (language && strcmp(language, manifest->language))
		return fail(why, why_size, "the manifest is another language's");
	return 1;
}

int game_files_file_check(const struct game_files_entry *entry, const char *data, size_t size, char *why, int why_size)
{
	unsigned char digest[CONTENT_SHA256_SIZE];
	size_t index;

	if (size != entry->size || size > GAME_FILES_FILE_SIZE)
		return fail(why, why_size, "a file is not the size its manifest says");
	content_sha256(data, size, digest);
	if (memcmp(digest, entry->sha256, sizeof(digest)))
		return fail(why, why_size, "a file's SHA-256 does not match its manifest");
	if (size >= 3 && !memcmp(data, "\xEF\xBB\xBF", 3))
		return fail(why, why_size, "a file starts with a byte order mark");
	if (!utf8_valid((const unsigned char *)data, size))
		return fail(why, why_size, "a file is not UTF-8");
	for (index = 0; index < size; index++)
	{
		if (data[index] == '\r' || data[index] == 0)
			return fail(why, why_size, "a file's lines don't end in line feeds alone");
	}
	return 1;
}
