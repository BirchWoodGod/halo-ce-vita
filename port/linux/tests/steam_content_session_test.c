/*
STEAM_CONTENT_SESSION_TEST.C

Many Workshop items fetched by the Steam content client
(port/linux/src/steam_content) the way the game asks for them
(steam_content_get_item), on a stand-in CM made here (sc_cm_ops) that
counts its connections and logons; the item details, the manifest and
the chunks come from a server on this computer
(tools/test_steam_content_session.py runs it).

	steam_content_session_test make <folder>
		the recorded fixture's manifest and its chunks written to <folder>
		as the server gives them: "manifest", and each chunk by its SHA-1
	steam_content_session_test run <data> <library> <host:port> <count> <mode>
		count items fetched into <library>, the sign-in in <data>; then
		"connects <n> logons <n> renews <n> installed <n> failed <n>",
		"errors <the player's words seen>", "linked <0|1> rest <minutes>",
		"tokens <each logon's token>" and "stored <token in the file>".
		mode: ok; rotate (the renewal gives a new refresh token); drop
		(the kept connection gives no answer once, at item 50); refuse5,
		refuse84 (every logon refused with that EResult); drop-refuse
		(the logon after the drop refused with EResult 5)

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/

#include "../src/steam_content/steam_content.h"
#include "../src/steam_content/sc_internal.h"
#include "../src/steam_content/sc_proto.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mbedtls/sha1.h"

static const unsigned char key[32] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
	21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31 };

static void log_line(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	vfprintf(stderr, format, arguments);
	va_end(arguments);
	fputc('\n', stderr);
	fflush(stderr);
}

static unsigned char *read_file(const char *path, size_t *length)
{
	FILE *file = fopen(path, "rb");
	unsigned char *data;
	long size;

	if (!file)
		return NULL;
	fseek(file, 0, SEEK_END);
	size = ftell(file);
	fseek(file, 0, SEEK_SET);
	data = (unsigned char *)malloc((size_t)size + 1);
	if (data && fread(data, 1, (size_t)size, file) != (size_t)size)
	{
		free(data);
		data = NULL;
	}
	fclose(file);
	*length = (size_t)size;
	return data;
}

static int write_file(const char *path, const unsigned char *data, size_t length)
{
	FILE *file = fopen(path, "wb");
	int ok;

	if (!file)
		return 0;
	ok = fwrite(data, 1, length, file) == length;
	return fclose(file) == 0 && ok;
}

/* the fixture's manifest, and its two chunks under their SHA-1 */
static int make(const char *folder)
{
	static const char *const bodies[] = { "steam_content/chunk_lzma.bin", "steam_content/chunk_zstd.bin" };
	struct sc_manifest manifest;
	unsigned char *data, out[8192];
	size_t length;
	char path[1024], why[128];
	int index, k;

	data = read_file("steam_content/manifest.zip", &length);
	if (!data || !sc_manifest_parse(data, length, key, &manifest, why, sizeof(why)) || manifest.chunk_count != 2)
		return 1;
	snprintf(path, sizeof(path), "%s/manifest", folder);
	if (!write_file(path, data, length))
		return 1;
	free(data);
	for (index = 0; index < 2; index++)
	{
		char hex[41];

		data = read_file(bodies[index], &length);
		/* (the body decodes to its chunk: the names below are right) */
		if (!data || manifest.chunks[index].size > sizeof(out) ||
			!sc_chunk_decode(key, data, length, &manifest.chunks[index], out, why, sizeof(why)))
			return 1;
		for (k = 0; k < 20; k++)
			snprintf(hex + k * 2, 3, "%02x", manifest.chunks[index].sha[k]);
		snprintf(path, sizeof(path), "%s/%s", folder, hex);
		if (!write_file(path, data, length))
			return 1;
		free(data);
	}
	sc_manifest_free(&manifest);
	printf("made\n");
	return 0;
}

/* ---------- the stand-in CM */

static struct
{
	pthread_mutex_t lock;
	const char *mode;
	const char *server;
	int connects, logons, renews, codes, dropped;
	char tokens[512];
} fake = { PTHREAD_MUTEX_INITIALIZER, "ok", "", 0, 0, 0, 0, 0, "" };

static int mode_is(const char *mode)
{
	return !strcmp(fake.mode, mode);
}

static int fake_connect(struct sc_cm *cm, const volatile int *cancel)
{
	memset(cm, 0, sizeof(*cm));
	cm->cancel = cancel;
	/* (never used as one: the stand-in's calls don't touch it) */
	cm->connection = (struct sc_connection *)&fake;
	pthread_mutex_lock(&fake.lock);
	fake.connects++;
	pthread_mutex_unlock(&fake.lock);
	return STEAM_CONTENT_OK;
}

static int fake_logon(struct sc_cm *cm, const char *account, const char *refresh_token, uint32_t login_id)
{
	int refused;

	pthread_mutex_lock(&fake.lock);
	fake.logons++;
	if (strlen(fake.tokens) + strlen(refresh_token) + 2 < sizeof(fake.tokens))
	{
		strcat(fake.tokens, fake.tokens[0] ? " " : "");
		strcat(fake.tokens, refresh_token);
	}
	refused = mode_is("refuse5") || (mode_is("drop-refuse") && fake.logons > 1) ? SC_RESULT_INVALID_PASSWORD :
		mode_is("refuse84") ? SC_RESULT_RATE_LIMIT : 0;
	pthread_mutex_unlock(&fake.lock);
	if (refused)
		return refused;
	if (strcmp(account, "tester") || !login_id)
		return SC_RESULT_FAIL;
	cm->steamid = 76561197960287930ull;
	cm->session = 77;
	cm->cell_id = 1;
	cm->heartbeat_seconds = 9;
	snprintf(cm->persona, sizeof(cm->persona), "Tester");
	return SC_RESULT_OK;
}

static int fake_receive(struct sc_cm *cm, struct sc_message *message, int timeout_ms)
{
	(void)message;
	if (!cm->connection)
		return -1;
	usleep((useconds_t)(timeout_ms < 5 ? timeout_ms : 5) * 1000);
	return 0;
}

static unsigned char *copy_out(struct pb_writer *writer, size_t *length)
{
	unsigned char *out = (unsigned char *)malloc(writer->length + 1);

	if (out)
		memcpy(out, writer->data, writer->length);
	*length = writer->length;
	return out;
}

static int fake_call(struct sc_cm *cm, const char *method, const void *body, size_t length, int authed,
	unsigned char **response, size_t *response_length, int *eresult)
{
	unsigned char buffer[512], server[256];
	struct pb_writer writer, entry;

	(void)body;
	(void)length;
	*response = NULL;
	*response_length = 0;
	*eresult = 0;
	if (!cm->connection || !authed)
		return 0;
	pb_writer_init(&writer, buffer, sizeof(buffer));
	if (!strcmp(method, "Authentication.GenerateAccessTokenForApp#1"))
	{
		pthread_mutex_lock(&fake.lock);
		fake.renews++;
		pthread_mutex_unlock(&fake.lock);
		pb_put_string(&writer, 1, "access-1");
		if (mode_is("rotate") || mode_is("drop"))
			pb_put_string(&writer, 2, "refresh-2");
	}
	else if (!strcmp(method, "ContentServerDirectory.GetManifestRequestCode#1"))
	{
		int drop;

		pthread_mutex_lock(&fake.lock);
		fake.codes++;
		drop = (mode_is("drop") || mode_is("drop-refuse")) && fake.codes == 50 && !fake.dropped;
		fake.dropped |= drop;
		pthread_mutex_unlock(&fake.lock);
		/* (Steam has let the connection go: no answer) */
		if (drop)
			return 0;
		pb_put_varint(&writer, 1, 0);
	}
	else if (!strcmp(method, "ContentServerDirectory.GetServersForSteamPipe#1"))
	{
		pb_writer_init(&entry, server, sizeof(server));
		pb_put_string(&entry, 1, "CDN");
		pb_put_string(&entry, 8, fake.server);
		pb_put_string(&entry, 12, "none");
		pb_put_bytes(&writer, 1, entry.data, entry.length);
	}
	else
		return 0;
	*eresult = SC_RESULT_OK;
	*response = copy_out(&writer, response_length);
	return *response != NULL;
}

static int fake_depot_key(struct sc_cm *cm, uint32_t depot, uint32_t app, unsigned char out[32])
{
	if (!cm->connection || depot != STEAM_CONTENT_APP || app != STEAM_CONTENT_APP)
		return 0;
	memcpy(out, key, 32);
	return SC_RESULT_OK;
}

static int fake_depot_manifest(struct sc_cm *cm, uint32_t app, uint32_t depot, const char *branch,
	uint64_t *manifest, char *why, size_t why_size)
{
	(void)cm;
	(void)app;
	(void)depot;
	(void)branch;
	(void)manifest;
	snprintf(why, why_size, "no depots here");
	return STEAM_CONTENT_FAILED;
}

static void fake_close(struct sc_cm *cm)
{
	cm->connection = NULL;
}

/* ---------- the program's own secret store ("store" modes: Android's, a test stand-in) */

static char program_token[256];
static int program_refuses;

static int program_put(const char *account, const char *token)
{
	(void)account;
	if (program_refuses)
		return 0;
	snprintf(program_token, sizeof(program_token), "%s", token);
	return 1;
}

static int program_get(const char *account, char *token, int size)
{
	(void)account;
	if (!program_token[0])
		return 0;
	snprintf(token, (size_t)size, "%s", program_token);
	return 1;
}

static void program_delete(const char *account)
{
	(void)account;
	program_token[0] = 0;
}

/* ---------- the run */

static int run(const char *data, const char *library, const char *server, int count, const char *mode)
{
	struct steam_content_host host;
	char path[1024], line[256], errors[256] = "", stored[256] = "";
	FILE *file;
	enum { OUTSTANDING = 32 };
	unsigned long long waiting[OUTSTANDING];
	int waiting_count = 0, next = 0, installed = 0, failed = 0, index;

	snprintf(path, sizeof(path), "%s/steam_sign_in.txt", data);
	file = fopen(path, "w");
	if (!file)
		return 1;
	fprintf(file, "account=tester\ntoken=refresh-1\nlogin_id=1234abcd\npersona=Tester\n");
	fclose(file);
	fake.mode = mode;
	fake.server = server;
	sc_cm_ops.connect = fake_connect;
	sc_cm_ops.logon = fake_logon;
	sc_cm_ops.receive = fake_receive;
	sc_cm_ops.call = fake_call;
	sc_cm_ops.depot_key = fake_depot_key;
	sc_cm_ops.depot_manifest = fake_depot_manifest;
	sc_cm_ops.close = fake_close;
	sc_details_host = server;
	sc_details_tls = 0;
	sc_session_linger = 2000;
	memset(&host, 0, sizeof(host));
	snprintf(host.data_folder, sizeof(host.data_folder), "%s", data);
	host.log = log_line;
	host.file_only = 1;
	/* (store-...: the program's own store, the token never in the file,
	as the Android app has it; store-refuse: a store that takes nothing) */
	if (!strncmp(mode, "store-", 6))
	{
		host.file_only = 0;
		host.store_required = 1;
		host.secret_store_name = "the test's store";
		host.secret_put = program_put;
		host.secret_get = program_get;
		host.secret_delete = program_delete;
		program_refuses = !strcmp(mode, "store-refuse");
		fake.mode = "rotate";
	}
	steam_content_init(&host);
	/* (asked for as a player asks: a few at a time, more as they finish) */
	while (next < count || waiting_count)
	{
		while (next < count && waiting_count < OUTSTANDING)
		{
			unsigned long long id = 1000 + (unsigned long long)next++;

			if (!steam_content_get_item(id, library))
			{
				failed++;
				snprintf(errors + strlen(errors), sizeof(errors) - strlen(errors), "%s", strstr(errors, "[not taken]") ?
					"" : "[not taken]");
				continue;
			}
			waiting[waiting_count++] = id;
		}
		for (index = 0; index < waiting_count; index++)
		{
			struct steam_content_progress progress;

			steam_content_progress(waiting[index], &progress);
			if (progress.state != STEAM_CONTENT_ITEM_INSTALLED && progress.state != STEAM_CONTENT_ITEM_FAILED)
				continue;
			if (progress.state == STEAM_CONTENT_ITEM_INSTALLED)
				installed++;
			else
			{
				char word[48];

				failed++;
				snprintf(word, sizeof(word), "[%s]", steam_content_error_text(progress.error));
				if (!strstr(errors, word))
					snprintf(errors + strlen(errors), sizeof(errors) - strlen(errors), "%s", word);
			}
			waiting[index--] = waiting[--waiting_count];
		}
		usleep(2000);
	}
	printf("connects %d logons %d renews %d installed %d failed %d\n", fake.connects, fake.logons, fake.renews,
		installed, failed);
	printf("errors %s\n", errors[0] ? errors : "none");
	printf("linked %d rest %d\n", steam_content_linked(NULL, 0), steam_content_logon_rest());
	printf("tokens %s\n", fake.tokens);
	steam_content_shutdown();
	file = fopen(path, "r");
	while (file && fgets(line, sizeof(line), file))
	{
		if (!strncmp(line, "token=", 6))
			snprintf(stored, sizeof(stored), "%.*s", (int)strcspn(line + 6, "\r\n"), line + 6);
	}
	if (file)
		fclose(file);
	printf("stored %s\n", stored);
	printf("store %s\n", program_token[0] ? program_token : "none");
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 3 && !strcmp(argv[1], "make"))
		return make(argv[2]);
	if (argc == 7 && !strcmp(argv[1], "run"))
		return run(argv[2], argv[3], argv[4], atoi(argv[5]), argv[6]);
	fprintf(stderr, "usage: %s make <folder> | run <data> <library> <host:port> <count> <mode>\n", argv[0]);
	return 2;
}
