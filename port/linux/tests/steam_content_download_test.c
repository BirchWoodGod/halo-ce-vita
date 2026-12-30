/*
STEAM_CONTENT_DOWNLOAD_TEST.C

A download of the Steam content client (port/linux/src/steam_content) from
content servers on this computer (tools/test_steam_content_download.py runs
them): an item's chunks made here, packed as Steam's servers give them
(zipped, then encrypted with a test key), and fetched back into a library
folder the way a download does once its logon is done (sc_fetch_content).

	steam_content_download_test make <folder>
		the chunks written to <folder>/<sha-1 in hex>, the bodies the servers give
	steam_content_download_test get [--fast] <library> <host:port>...
		the item fetched into <library>; "result <n>" printed, "files ok"
		once every file is what was made, and "retrying seen" when its
		progress said Retrying on the way. --fast: the waits between tries
		and the servers' rests in tens of milliseconds
	steam_content_download_test make-depot <folder>
		the same for a title's depot of MCC (Halo 2's layout, folders a
		mode reads and others it doesn't): "chunks <all> wanted <n>"
	steam_content_download_test get-depot <library> <host:port>...
		only its wanted folders fetched into MCC's install in <library>;
		"depot files ok" once those are what was made, the others aren't
		there and its put-together folder is gone

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/

#include "../src/steam_content/steam_content.h"
#include "../src/steam_content/sc_internal.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mbedtls/aes.h"
#include "mbedtls/sha1.h"
#include "zlib.h"

enum
{
	ITEM = 777,
	CHUNK = 64 * 1024,
};

static const unsigned char key[32] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
	21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31 };

/* the item: two maps of many chunks, the last one short, and a small file */
static const struct
{
	const char *name;
	uint64_t size;
} files[] = {
	{ "maps/one.map", 40 * CHUNK + 1000 },
	{ "maps/two.map", 24 * CHUNK },
	{ "ModInfo.json", 300 },
};
enum { FILE_COUNT = sizeof(files) / sizeof(files[0]) };

static void log_line(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	vfprintf(stderr, format, arguments);
	va_end(arguments);
	fputc('\n', stderr);
	fflush(stderr);
}

/* a title's depot: Halo 2's folders, the wanted ones and others */
static const struct
{
	const char *name;
	uint64_t size;
	int wanted;
} depot_files[] = {
	{ "halo2/h2_maps_win64_dx11/shared.map", 10 * CHUNK + 77, 1 },
	{ "halo2/h2_maps_win64_dx11/lockout.map", 6 * CHUNK, 1 },
	{ "halo2/h2_fonts/conduit-13", 900, 1 },
	{ "halo2/preload/paks/big.pak", 20 * CHUNK, 0 },
	{ "halo2/halo2.dll", 2 * CHUNK, 0 },
};
enum { DEPOT = 976736, DEPOT_FILE_COUNT = sizeof(depot_files) / sizeof(depot_files[0]) };
static const char *const depot_parts[] = { "halo2/h2_maps_win64_dx11/", "halo2/h2_fonts/" };
#define DEPOT_INSTALL "Halo The Master Chief Collection"

/* a chunk's plain bytes: the same every run, different for each chunk */
static void plain_bytes(int file, uint64_t offset, unsigned char *out, size_t size)
{
	uint32_t state = (uint32_t)(file * 7919 + (int)(offset / CHUNK) * 104729 + 1);
	size_t at;

	for (at = 0; at < size; at++)
	{
		state = state * 1103515245u + 12345u;
		out[at] = (unsigned char)(at % 64 < 40 ? 'a' + (state >> 16) % 26 : (state >> 8));
	}
}

/* a depot's file's seed for its bytes: its place in depot_files, past the item's */
static int depot_seed(const char *name)
{
	int file;

	for (file = 0; file < DEPOT_FILE_COUNT; file++)
	{
		if (!strcmp(depot_files[file].name, name))
			return FILE_COUNT + file;
	}
	return -1;
}

static void manifest_make_of(struct sc_manifest *manifest, int depot)
{
	int file, count = 0, file_count = depot ? DEPOT_FILE_COUNT : FILE_COUNT;
	unsigned char *plain = malloc(CHUNK);

	memset(manifest, 0, sizeof(*manifest));
	manifest->files = calloc((size_t)file_count, sizeof(*manifest->files));
	for (file = 0; file < file_count; file++)
		count += (int)(((depot ? depot_files[file].size : files[file].size) + CHUNK - 1) / CHUNK);
	manifest->chunks = calloc((size_t)count, sizeof(*manifest->chunks));
	manifest->file_count = file_count;
	for (file = 0; file < file_count; file++)
	{
		struct sc_file *entry = &manifest->files[file];
		mbedtls_sha1_context whole;
		uint64_t offset;
		int seed = depot ? FILE_COUNT + file : file;

		snprintf(entry->name, sizeof(entry->name), "%s", depot ? depot_files[file].name : files[file].name);
		entry->size = depot ? depot_files[file].size : files[file].size;
		entry->first_chunk = manifest->chunk_count;
		mbedtls_sha1_init(&whole);
		mbedtls_sha1_starts(&whole);
		for (offset = 0; offset < entry->size; offset += CHUNK)
		{
			struct sc_chunk *chunk = &manifest->chunks[manifest->chunk_count++];
			size_t size = entry->size - offset < CHUNK ? (size_t)(entry->size - offset) : CHUNK;

			plain_bytes(seed, offset, plain, size);
			chunk->offset = offset;
			chunk->size = (uint32_t)size;
			mbedtls_sha1(plain, size, chunk->sha);
			mbedtls_sha1_update(&whole, plain, size);
			entry->chunk_count++;
		}
		mbedtls_sha1_finish(&whole, entry->sha);
		mbedtls_sha1_free(&whole);
		entry->has_sha = 1;
		manifest->total += entry->size;
	}
	free(plain);
}

static void manifest_make(struct sc_manifest *manifest)
{
	manifest_make_of(manifest, 0);
}

static void put16(unsigned char *at, unsigned value)
{
	at[0] = (unsigned char)value;
	at[1] = (unsigned char)(value >> 8);
}

static void put32(unsigned char *at, uint32_t value)
{
	put16(at, value & 0xFFFF);
	put16(at + 2, value >> 16);
}

/* plain bytes as a content server gives them: a zip of one stored file, encrypted */
static unsigned char *chunk_body(const unsigned char *plain, size_t size, size_t *length)
{
	size_t zip_length = 30 + 1 + size + 46 + 1 + 22, padded = (zip_length / 16 + 1) * 16, at;
	unsigned char *zip = calloc(1, padded), *out = malloc(16 + padded), iv[16];
	uint32_t crc = (uint32_t)crc32(0, plain, (uInt)size);
	mbedtls_aes_context aes;

	put32(zip, 0x04034b50u);
	put32(zip + 14, crc);
	put32(zip + 18, (uint32_t)size);
	put32(zip + 22, (uint32_t)size);
	put16(zip + 26, 1);
	zip[30] = 'c';
	memcpy(zip + 31, plain, size);
	at = 31 + size;
	put32(zip + at, 0x02014b50u);
	put32(zip + at + 16, crc);
	put32(zip + at + 20, (uint32_t)size);
	put32(zip + at + 24, (uint32_t)size);
	put16(zip + at + 28, 1);
	zip[at + 46] = 'c';
	put32(zip + at + 47, 0x06054b50u);
	put16(zip + at + 47 + 8, 1);
	put16(zip + at + 47 + 10, 1);
	put32(zip + at + 47 + 12, 47);
	put32(zip + at + 47 + 16, (uint32_t)at);
	/* (PKCS#7, then the IV encrypted on its own and the rest CBC: Steam's) */
	for (at = zip_length; at < padded; at++)
		zip[at] = (unsigned char)(padded - zip_length);
	for (at = 0; at < 16; at++)
		iv[at] = (unsigned char)(100 + at);
	mbedtls_aes_init(&aes);
	mbedtls_aes_setkey_enc(&aes, key, 256);
	mbedtls_aes_crypt_ecb(&aes, MBEDTLS_AES_ENCRYPT, iv, out);
	mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_ENCRYPT, padded, iv, zip, out + 16);
	mbedtls_aes_free(&aes);
	free(zip);
	*length = 16 + padded;
	return out;
}

static int make(const char *folder, const struct sc_manifest *manifest)
{
	unsigned char *plain = malloc(CHUNK);
	int file, chunk, at;

	for (file = 0; file < manifest->file_count; file++)
	{
		const struct sc_file *entry = &manifest->files[file];

		for (chunk = 0; chunk < entry->chunk_count; chunk++)
		{
			const struct sc_chunk *piece = &manifest->chunks[entry->first_chunk + chunk];
			char path[1024], hex[41];
			size_t length;
			unsigned char *body;
			FILE *out;

			for (at = 0; at < 20; at++)
				snprintf(hex + at * 2, 3, "%02x", piece->sha[at]);
			plain_bytes(depot_seed(entry->name) >= 0 ? depot_seed(entry->name) : file, piece->offset, plain, piece->size);
			body = chunk_body(plain, piece->size, &length);
			snprintf(path, sizeof(path), "%s/%s", folder, hex);
			out = fopen(path, "wb");
			if (!out || fwrite(body, 1, length, out) != length || fclose(out) != 0)
			{
				fprintf(stderr, "could not write %s\n", path);
				return 1;
			}
			free(body);
		}
	}
	free(plain);
	printf("chunks %d\n", manifest->chunk_count);
	return 0;
}

/* every file in the library's content folder what was made */
static int files_match(const char *library, const struct sc_manifest *manifest)
{
	unsigned char *want = malloc(CHUNK), *got = malloc(CHUNK);
	int file, chunk, ok = 1;

	for (file = 0; file < manifest->file_count && ok; file++)
	{
		const struct sc_file *entry = &manifest->files[file];
		char path[1024];
		FILE *in;

		snprintf(path, sizeof(path), "%s/steamapps/workshop/content/976730/%d/%s", library, ITEM, entry->name);
		if (!(in = fopen(path, "rb")))
		{
			fprintf(stderr, "missing %s\n", path);
			ok = 0;
			break;
		}
		for (chunk = 0; chunk < entry->chunk_count && ok; chunk++)
		{
			const struct sc_chunk *piece = &manifest->chunks[entry->first_chunk + chunk];

			plain_bytes(file, piece->offset, want, piece->size);
			ok = fread(got, 1, piece->size, in) == piece->size && !memcmp(want, got, piece->size);
		}
		ok = ok && fgetc(in) == EOF;
		fclose(in);
		if (!ok)
			fprintf(stderr, "wrong %s\n", path);
	}
	free(want);
	free(got);
	return ok;
}

/* the depot's wanted files in MCC's install what was made, the others not there, its put-together folder gone */
static int depot_files_match(const char *library)
{
	struct sc_manifest manifest;
	unsigned char *want = malloc(CHUNK), *got = malloc(CHUNK);
	char path[1024];
	int file, chunk, ok = 1;
	FILE *in;

	manifest_make_of(&manifest, 1);
	for (file = 0; file < manifest.file_count && ok; file++)
	{
		const struct sc_file *entry = &manifest.files[file];

		snprintf(path, sizeof(path), "%s/steamapps/common/" DEPOT_INSTALL "/%s", library, entry->name);
		in = fopen(path, "rb");
		if (!depot_files[file].wanted)
		{
			if (in)
			{
				fprintf(stderr, "not wanted, but there: %s\n", path);
				fclose(in);
				ok = 0;
			}
			continue;
		}
		if (!in)
		{
			fprintf(stderr, "missing %s\n", path);
			ok = 0;
			break;
		}
		for (chunk = 0; chunk < entry->chunk_count && ok; chunk++)
		{
			const struct sc_chunk *piece = &manifest.chunks[entry->first_chunk + chunk];

			plain_bytes(FILE_COUNT + file, piece->offset, want, piece->size);
			ok = fread(got, 1, piece->size, in) == piece->size && !memcmp(want, got, piece->size);
		}
		ok = ok && fgetc(in) == EOF;
		fclose(in);
		if (!ok)
			fprintf(stderr, "wrong %s\n", path);
	}
	snprintf(path, sizeof(path), "%s/steamapps/downloading/976730/%d", library, DEPOT);
	if (ok && access(path, F_OK) == 0)
	{
		fprintf(stderr, "still there: %s\n", path);
		ok = 0;
	}
	sc_manifest_free(&manifest);
	free(want);
	free(got);
	return ok;
}

static volatile int watching = 1, retrying_seen;

/* the item's progress watched as the Guide does: Retrying seen on the way? */
static void *watch(void *context)
{
	(void)context;
	while (watching)
	{
		struct steam_content_progress progress;

		if (steam_content_progress(ITEM, &progress) && progress.retrying)
			retrying_seen = 1;
		usleep(2000);
	}
	return NULL;
}

static int keep_but_lockout(const char *name)
{
	return !strstr(name, "lockout.map");
}

int main(int argc, char **argv)
{
	pthread_t watcher;
	int first = 2;
	struct sc_manifest manifest;
	struct steam_content_host host;
	char why[256] = "";
	int result;

	memset(&host, 0, sizeof(host));
	host.log = log_line;
	host.file_only = 1;
	if (argc == 3 && !strcmp(argv[1], "make-depot"))
	{
		int file, wanted = 0;

		manifest_make_of(&manifest, 1);
		for (file = 0; file < manifest.file_count; file++)
			wanted += depot_files[file].wanted ? manifest.files[file].chunk_count : 0;
		result = make(argv[2], &manifest);
		printf("wanted %d\n", wanted);
		return result;
	}
	if (argc > 3 && !strcmp(argv[1], "get-depot"))
	{
		memset(&host, 0, sizeof(host));
		host.log = log_line;
		host.file_only = 1;
		snprintf(host.data_folder, sizeof(host.data_folder), "%s", argv[2]);
		steam_content_init(&host);
		manifest_make_of(&manifest, 1);
		result = sc_fetch_depot(DEPOT, depot_parts, 2, DEPOT_INSTALL, argv[2], key, (const char *const *)argv + 3,
			argc - 3, 0, &manifest, why, sizeof(why));
		printf("result %d %s\n", result, why);
		if (result == STEAM_CONTENT_OK && depot_files_match(argv[2]))
			printf("depot files ok\n");
		fflush(stdout);
		sc_manifest_free(&manifest);
		return 0;
	}
	/* (placed, as the Android app has a title's files: each part into a
	folder of its own, lockout.map left out by keep) */
	if (argc > 3 && !strcmp(argv[1], "get-depot-placed"))
	{
		char maps[1024], fonts[1024], path[1200];
		const char *targets[2] = { maps, fonts };
		struct steam_content_place place = { depot_parts, targets, 2, keep_but_lockout };
		FILE *in;

		memset(&host, 0, sizeof(host));
		host.log = log_line;
		host.file_only = 1;
		snprintf(host.data_folder, sizeof(host.data_folder), "%s", argv[2]);
		steam_content_init(&host);
		snprintf(maps, sizeof(maps), "%s/maps_halo2_mcc", argv[2]);
		snprintf(fonts, sizeof(fonts), "%s/h2_fonts", argv[2]);
		manifest_make_of(&manifest, 1);
		result = sc_fetch_depot_placed(DEPOT, &place, argv[2], key, (const char *const *)argv + 3, argc - 3, 0,
			&manifest, why, sizeof(why));
		printf("result %d %s\n", result, why);
		snprintf(path, sizeof(path), "%s/shared.map", maps);
		if ((in = fopen(path, "rb")) != NULL)
		{
			fseek(in, 0, SEEK_END);
			printf("shared %ld\n", ftell(in));
			fclose(in);
		}
		fflush(stdout);
		sc_manifest_free(&manifest);
		return 0;
	}
	manifest_make(&manifest);
	if (argc == 3 && !strcmp(argv[1], "make"))
		return make(argv[2], &manifest);
	if (argc > 2 && !strcmp(argv[2], "--fast"))
	{
		sc_retry_wait_first = 10;
		sc_retry_wait_most = 80;
		sc_server_rest_first = 20;
		sc_server_rest_most = 200;
		first++;
	}
	if (argc < first + 2 || strcmp(argv[1], "get"))
	{
		fprintf(stderr, "usage: %s make <folder> | get [--fast] <library> <host:port>...\n", argv[0]);
		return 2;
	}
	snprintf(host.data_folder, sizeof(host.data_folder), "%s", argv[first]);
	steam_content_init(&host);
	pthread_create(&watcher, NULL, watch, NULL);
	result = sc_fetch_content(ITEM, argv[first], key, (const char *const *)argv + first + 1, argc - first - 1, 0,
		&manifest, why, sizeof(why));
	watching = 0;
	pthread_join(watcher, NULL);
	printf("result %d %s\n", result, why);
	if (result == STEAM_CONTENT_OK && files_match(argv[first], &manifest))
		printf("files ok\n");
	if (retrying_seen)
		printf("retrying seen\n");
	fflush(stdout);
	sc_manifest_free(&manifest);
	return 0;
}
