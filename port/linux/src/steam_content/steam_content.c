/*
STEAM_CONTENT.C

The Steam content client's interface and threads (steam_content.h): the
sign-in file, the QR sign-in, and the download of an item, its chunks
fetched by a few threads of their own.

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/
#if !defined(HALO_MCC) || HALO_MCC /* Halo MCC maps (halo_port_features.h): a console builds this to nothing */

#include "steam_content.h"
#include "sc_internal.h"
#include "sc_net.h"
#include "sc_proto.h"

#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <windows.h>
#define make_folder(path) _mkdir(path)
#define remove_file _unlink
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/statvfs.h>
#include <unistd.h>
#define make_folder(path) mkdir(path, 0755)
#define remove_file unlink
#endif

#include "mbedtls/sha1.h"
#include "mbedtls/rsa.h"
#include "mbedtls/base64.h"
#include "mbedtls/platform_util.h"

#define SIGN_IN_FILE "steam_sign_in.txt"
#define DETAILS_HOST "api.steampowered.com"
#define DETAILS_PATH "/ISteamRemoteStorage/GetPublishedFileDetails/v1/"
#define CONTENT_FOLDER "steamapps/workshop/content/976730"
/* (as Steam does: an item is put together here, then moved to its content folder whole) */
#define DOWNLOADS_FOLDER "steamapps/workshop/downloads/976730"
/* (an MCC title's depot: put together here, its files moved into MCC's install folder once whole) */
#define DEPOT_DOWNLOADS_FOLDER "steamapps/downloading/976730"
#define COMMON_FOLDER "steamapps/common"
#define CLIENT_NAME "Chupathingy"

enum
{
	MAXIMUM_ITEMS = 64,
	MAXIMUM_SERVERS = 16,
	/* each chunk tried this many times, on the next server that isn't
	resting each time, with a wait between that doubles (sc_retry_wait_*):
	about five minutes of trying before the download gives up */
	CHUNK_TRIES = 16,
	MAXIMUM_MANIFEST = 64 * 1024 * 1024,
};

struct steam_content_host sc_host;

/* a chunk's wait before its next try, first and longest; a content server
that failed rests (passed over) this long, doubling with each failure in
a row, up to the longest (sc_internal.h: the tests shorten them) */
int sc_retry_wait_first = 500, sc_retry_wait_most = 30000;
int sc_server_rest_first = 5000, sc_server_rest_most = 120000;

/* a refused logon: no other one for this long, doubling with each refused
in a row, up to the longest (Steam's own rest after many logons lasts
about half an hour to an hour; trying again sooner only lengthens it) */
int sc_logon_rest_first = 15 * 60 * 1000, sc_logon_rest_most = 60 * 60 * 1000;
/* the logged-on connection kept this long once no item is left, so the
next item asked for uses it instead of a logon of its own */
int sc_session_linger = 60 * 1000;
const char *sc_details_host = DETAILS_HOST;
int sc_details_tls = 1;

/* the refresh token offered for renewal (GenerateAccessTokenForApp) once
in a run, and again when the access token it gave is this old */
#define RENEW_EVERY (12LL * 60 * 60 * 1000)

/* an MCC title's depot download: which depot, the files of it wanted, the install folder */
struct depot_want
{
	unsigned depot;
	int part_count;
	char parts[STEAM_CONTENT_MAXIMUM_PARTS][STEAM_CONTENT_PART_SIZE];
	char install[STEAM_CONTENT_INSTALL_SIZE];
	/* placed (steam_content_get_depot_placed): each part's folder, "" for
	MCC's install folder; and the files wanted of them (NULL: all) */
	int placed;
	char targets[STEAM_CONTENT_MAXIMUM_PARTS][STEAM_CONTENT_PATH_SIZE];
	int (*keep)(const char *name);
	/* steam_content_check_depot: looked at, nothing downloaded */
	int check;
};

struct item
{
	unsigned long long id;
	char library[STEAM_CONTENT_PATH_SIZE];
	struct depot_want depot;
	struct steam_content_progress progress;
	int queued;
};

struct sign_in
{
	char account[128];
	char token[2048];
	uint32_t login_id;
	char persona[STEAM_CONTENT_PERSONA_SIZE];
	/* the token is in the system's secret store (sc_secret.c), not the file */
	int in_store;
};

/* (client's lock, apart from it: its initializer is not zeros, and
would put the whole of it in the data segment instead of bss) */
static pthread_mutex_t client_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	int initialised;
	/* the QR sign-in */
	int qr_state;
	int qr_error;
	char qr_text[STEAM_CONTENT_QR_SIZE];
	volatile int qr_cancel;
	int qr_running;
	int qr_generation;
	/* a password sign-in: the name and the password handed to its thread
	(the password wiped once it has it), the code Steam Guard asks for, and
	one sent for it, waiting for the thread */
	char password_account[128];
	char password[256];
	int code_kind;
	char code[16];
	/* the downloads */
	int worker_running;
	volatile int stop;
	volatile int cancel_current;
	unsigned long long current;
	int count;
	struct item items[MAXIMUM_ITEMS];
	/* what the sign-in file says (the lock held to read or change) */
	int linked;
	char persona[STEAM_CONTENT_PERSONA_SIZE];
	/* an unlink's revoke at Steam still under way */
	int revoking;
	/* the stored token is in the system's secret store (0: the private file) */
	int token_in_store;
	/* the logon: refused ones in a row, and none tried again before
	rest_until (meanwhile each item fails with rest_error, no logon made) */
	int logon_refusals;
	long long logon_rest_until;
	int logon_rest_error;
	/* the stored token has logged on in this run: a refusal of it now is
	Steam's rest, not a dead token */
	int token_worked;
	/* the access token the last renewal gave, and when (0: none in this run) */
	char access_token[2048];
	long long renewed_at;
	/* the worker's logged-on connection closed before its next use (signed out, or in again) */
	int session_drop;
} client;

/* the worker's logged-on CM connection, kept from one item to the next
(the worker thread's only) */
static struct sc_cm session;
static int session_open;

/* ---------- small things */

long long sc_milliseconds(void)
{
#ifdef _WIN32
	return (long long)GetTickCount64();
#else
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

void sc_log(const char *format, ...)
{
	char line[512];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(line, sizeof(line), format, arguments);
	va_end(arguments);
	if (sc_host.log)
		sc_host.log("%s", line);
}

static void sleep_milliseconds(int milliseconds)
{
#ifdef _WIN32
	Sleep((DWORD)milliseconds);
#else
	struct timespec wait;

	wait.tv_sec = milliseconds / 1000;
	wait.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
	nanosleep(&wait, NULL);
#endif
}

/* ---------- the sign-in file */

static int sign_in_path(char *path, size_t size)
{
	return sc_host.data_folder[0] && snprintf(path, size, "%s/" SIGN_IN_FILE, sc_host.data_folder) < (int)size;
}

static int sign_in_read(struct sign_in *sign_in)
{
	char path[STEAM_CONTENT_PATH_SIZE + 32], line[2304];
	FILE *file;

	memset(sign_in, 0, sizeof(*sign_in));
	if (!sign_in_path(path, sizeof(path)) || !(file = fopen(path, "r")))
		return 0;
	while (fgets(line, sizeof(line), file))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (!strncmp(line, "account=", 8))
			snprintf(sign_in->account, sizeof(sign_in->account), "%s", line + 8);
		else if (!strncmp(line, "token=", 6))
			snprintf(sign_in->token, sizeof(sign_in->token), "%s", line + 6);
		else if (!strncmp(line, "login_id=", 9))
			sign_in->login_id = (uint32_t)strtoul(line + 9, NULL, 16);
		else if (!strncmp(line, "persona=", 8))
			snprintf(sign_in->persona, sizeof(sign_in->persona), "%s", line + 8);
		else if (!strcmp(line, "store=system"))
			sign_in->in_store = 1;
	}
	memset(line, 0, sizeof(line));
	fclose(file);
	client.token_in_store = sign_in->in_store;
	if (sign_in->in_store && sign_in->account[0] && !sign_in->token[0] &&
		!sc_secret_get(sign_in->account, sign_in->token, sizeof(sign_in->token)))
	{
		sc_log("Steam: the sign-in is missing from %s", sc_secret_store_name() ? sc_secret_store_name() : "its store");
	}
	return sign_in->account[0] && sign_in->token[0] && sign_in->login_id;
}

/* written whole (a new file renamed over the old), readable by the player only */
static int sign_in_write(const struct sign_in *sign_in)
{
	char path[STEAM_CONTENT_PATH_SIZE + 32], fresh[STEAM_CONTENT_PATH_SIZE + 48];
	FILE *file;
	int ok;

	if (!sign_in_path(path, sizeof(path)) || snprintf(fresh, sizeof(fresh), "%s.new", path) >= (int)sizeof(fresh))
		return 0;
	remove_file(fresh);
#ifdef _WIN32
	file = fopen(fresh, "w");
#else
	{
		int descriptor = open(fresh, O_WRONLY | O_CREAT | O_TRUNC, 0600);

		file = descriptor >= 0 ? fdopen(descriptor, "w") : NULL;
		if (!file && descriptor >= 0)
			close(descriptor);
	}
#endif
	if (!file)
		return 0;
	/* (the token in the system's store when it takes it; else in this file
	only, unless the program says never: then no sign-in is kept) */
	client.token_in_store = !sc_host.file_only && sc_secret_store_name() &&
		sc_secret_put(sign_in->account, sign_in->token);
	if (!client.token_in_store && sc_host.store_required)
	{
		fclose(file);
		remove_file(fresh);
		sc_log("Steam: %s refused the sign-in; it isn't kept",
			sc_secret_store_name() ? sc_secret_store_name() : "the secret store");
		return 0;
	}
	if (client.token_in_store)
		ok = fprintf(file, "account=%s\nstore=system\nlogin_id=%08x\npersona=%s\n", sign_in->account,
			(unsigned)sign_in->login_id, sign_in->persona) > 0;
	else
		ok = fprintf(file, "account=%s\ntoken=%s\nlogin_id=%08x\npersona=%s\n", sign_in->account, sign_in->token,
			(unsigned)sign_in->login_id, sign_in->persona) > 0;
	ok &= fclose(file) == 0;
#ifndef _WIN32
	chmod(fresh, 0600);
#else
	remove_file(path);
#endif
	if (!ok || rename(fresh, path) != 0)
	{
		remove_file(fresh);
		return 0;
	}
	return 1;
}

static void persona_clean(char *persona)
{
	/* (one line of printable text: the file's own format) */
	for (; *persona; persona++)
	{
		if ((unsigned char)*persona < 0x20)
			*persona = ' ';
	}
}

/* the persona name (and a renewed token) kept */
static void sign_in_update(const char *persona, const char *token)
{
	struct sign_in sign_in;

	pthread_mutex_lock(&client_lock);
	if (sign_in_read(&sign_in))
	{
		/* (a token still in the file moves to the system's store once it has one) */
		int changed = !sign_in.in_store && !sc_host.file_only && sc_secret_store_name() != NULL;

		if (persona && persona[0] && strcmp(persona, sign_in.persona))
		{
			snprintf(sign_in.persona, sizeof(sign_in.persona), "%s", persona);
			persona_clean(sign_in.persona);
			snprintf(client.persona, sizeof(client.persona), "%s", sign_in.persona);
			changed = 1;
		}
		if (token && token[0] && strcmp(token, sign_in.token) && strlen(token) < sizeof(sign_in.token))
		{
			snprintf(sign_in.token, sizeof(sign_in.token), "%s", token);
			changed = 1;
			sc_log("Steam: the sign-in was renewed");
		}
		if (changed && !sign_in_write(&sign_in))
			sc_log("Steam: the sign-in file could not be written");
	}
	pthread_mutex_unlock(&client_lock);
}

static uint32_t new_login_id(void)
{
	uint32_t id = 0;

	while (!id)
	{
		if (!sc_random(&id, sizeof(id)))
		{
			/* (no generator: the clock, still never zero) */
			id = (uint32_t)sc_milliseconds() ^ (uint32_t)time(NULL) ^ 0x43485500u;
		}
	}
	return id;
}

/* ---------- the CM work both the sign-in and a download start with */

/* first doubled times times, at most most */
static int doubled(int first, int times, int most)
{
	long long value = first;

	while (times-- > 0 && value < most)
		value *= 2;
	return value < most ? (int)value : most;
}

/* minutes (rounded up) until a refused logon's rest ends: 0 when not resting (the lock held) */
static int logon_resting(void)
{
	long long left = client.logon_rest_until - sc_milliseconds();

	return left > 0 ? (int)((left + 59999) / 60000) : 0;
}

/* a refused logon: no other one for a while; the player's word for it */
static int logon_refused(int eresult, int fresh)
{
	int error = steam_content_error_from_result(STEAM_CONTENT_STEP_LOGON, eresult), wait;

	pthread_mutex_lock(&client_lock);
	/* (EResult 5 for a token that has just come from the QR, or has already
	logged on in this run, is Steam's rest after many logons: the sign-in is
	kept, never asked for again) */
	if (error == STEAM_CONTENT_SIGN_IN && eresult == SC_RESULT_INVALID_PASSWORD && (fresh || client.token_worked))
		error = STEAM_CONTENT_SERVERS;
	wait = doubled(sc_logon_rest_first, client.logon_refusals, sc_logon_rest_most);
	client.logon_refusals++;
	client.logon_rest_until = sc_milliseconds() + wait;
	client.logon_rest_error = error;
	pthread_mutex_unlock(&client_lock);
	sc_log("Steam: the logon was refused (EResult %d); the next logon waits %d min", eresult, (wait + 59999) / 60000);
	return error;
}

/* logged on with the stored sign-in: STEAM_CONTENT_OK, else the player's
word. fresh: the token has just come from the QR. While a refused logon's
rest lasts, none is tried */
static int log_on(struct sc_cm *cm, const volatile int *cancel, int fresh)
{
	struct sign_in sign_in;
	int result, eresult, resting, renew;

	memset(cm, 0, sizeof(*cm));
	pthread_mutex_lock(&client_lock);
	result = sign_in_read(&sign_in);
	resting = logon_resting();
	pthread_mutex_unlock(&client_lock);
	if (!result)
		return STEAM_CONTENT_SIGN_IN;
	if (resting)
	{
		memset(&sign_in, 0, sizeof(sign_in));
		sc_log("Steam: no logon for another %d min (Steam refused the last one)", resting);
		pthread_mutex_lock(&client_lock);
		result = client.logon_rest_error;
		pthread_mutex_unlock(&client_lock);
		return result;
	}
	result = sc_cm_ops.connect(cm, cancel);
	if (result != STEAM_CONTENT_OK)
	{
		memset(&sign_in, 0, sizeof(sign_in));
		return result;
	}
	sc_log("Steam: logging on");
	eresult = sc_cm_ops.logon(cm, sign_in.account, sign_in.token, sign_in.login_id);
	if (eresult != SC_RESULT_OK)
	{
		memset(&sign_in, 0, sizeof(sign_in));
		sc_cm_ops.close(cm);
		result = steam_content_error_from_result(STEAM_CONTENT_STEP_LOGON, eresult);
		/* (no answer at all: offline, no rest) */
		if (result == STEAM_CONTENT_OFFLINE)
		{
			sc_log("Steam: the logon had no answer (EResult %d)", eresult);
			return result;
		}
		return logon_refused(eresult, fresh);
	}
	pthread_mutex_lock(&client_lock);
	client.logon_refusals = 0;
	client.logon_rest_until = 0;
	client.token_worked = 1;
	renew = !client.renewed_at || sc_milliseconds() - client.renewed_at >= RENEW_EVERY;
	pthread_mutex_unlock(&client_lock);
	/* (the account's name to show comes just after the logon) */
	{
		struct sc_message message;
		long long end = sc_milliseconds() + 3000;

		while (!cm->persona[0] && sc_milliseconds() < end && sc_cm_ops.receive(cm, &message, 250) >= 0)
			;
	}
	/* (the refresh token renewed when Steam wants: GenerateAccessTokenForApp,
	renewal allowed. Once in a run, not at each logon; Steam's new refresh
	token, when it gives one, replaces the stored one) */
	if (renew)
	{
		unsigned char body[2304], *response;
		struct pb_writer writer;
		size_t length;
		char token[2048] = "", access[2048] = "";

		pb_writer_init(&writer, body, sizeof(body));
		pb_put_string(&writer, 1, sign_in.token);
		pb_put_fixed64(&writer, 2, cm->steamid);
		pb_put_varint(&writer, 3, 1);
		if (!writer.failed && sc_cm_ops.call(cm, "Authentication.GenerateAccessTokenForApp#1", body, writer.length, 1,
			&response, &length, &eresult))
		{
			if (eresult == SC_RESULT_OK)
			{
				pb_get_string(response, length, 1, access, sizeof(access));
				pb_get_string(response, length, 2, token, sizeof(token));
			}
			free(response);
		}
		memset(body, 0, sizeof(body));
		pthread_mutex_lock(&client_lock);
		if (access[0])
		{
			snprintf(client.access_token, sizeof(client.access_token), "%s", access);
			client.renewed_at = sc_milliseconds();
		}
		pthread_mutex_unlock(&client_lock);
		memset(access, 0, sizeof(access));
		sign_in_update(cm->persona, token);
		memset(token, 0, sizeof(token));
	}
	else
		sign_in_update(cm->persona, NULL);
	memset(&sign_in, 0, sizeof(sign_in));
	return STEAM_CONTENT_OK;
}

/* the worker's logged-on connection: the kept one while it lasts, else a
new logon. *reused 1 when it was kept */
static int session_get(int *reused)
{
	int drop;

	pthread_mutex_lock(&client_lock);
	drop = client.session_drop;
	client.session_drop = 0;
	pthread_mutex_unlock(&client_lock);
	if (session_open && (drop || !session.connection || session.logged_off))
	{
		sc_cm_ops.close(&session);
		session_open = 0;
	}
	*reused = session_open;
	if (session_open)
		return STEAM_CONTENT_OK;
	/* (only a shutdown stops it: a cancelled item leaves the connection for the next) */
	{
		int result = log_on(&session, &client.stop, 0);

		session_open = result == STEAM_CONTENT_OK;
		return result;
	}
}

static void session_close(void)
{
	if (session_open)
		sc_cm_ops.close(&session);
	session_open = 0;
}

/* the kept connection's own messages read (heartbeats sent) for up to
milliseconds; closed when Steam has ended it */
static void session_pump(int milliseconds)
{
	struct sc_message message;
	long long end = sc_milliseconds() + milliseconds;

	while (session_open && sc_milliseconds() < end)
	{
		if (sc_cm_ops.receive(&session, &message, (int)(end - sc_milliseconds())) < 0 || session.logged_off)
		{
			sc_log("Steam: the CM connection ended");
			session_close();
		}
	}
}

/* ---------- the QR sign-in */

static void qr_set(int generation, int state, int error, const char *text)
{
	pthread_mutex_lock(&client_lock);
	if (generation == client.qr_generation)
	{
		client.qr_state = state;
		client.qr_error = error;
		if (text)
			snprintf(client.qr_text, sizeof(client.qr_text), "%s", text);
	}
	pthread_mutex_unlock(&client_lock);
}

/* (Steam Guard's code sent, on the thread waiting for the sign-in: 1 taken,
0 wrong (asked again), -1 the sign-in is over) */
static int auth_send_code(int generation, struct sc_cm *cm, uint64_t client_id, uint64_t steamid)
{
	unsigned char body[128], *response = NULL;
	struct pb_writer writer;
	size_t length;
	int eresult, kind;
	char code[16];

	pthread_mutex_lock(&client_lock);
	snprintf(code, sizeof(code), "%s", client.code);
	kind = client.code_kind;
	mbedtls_platform_zeroize(client.code, sizeof(client.code));
	pthread_mutex_unlock(&client_lock);
	if (!code[0])
		return 1;
	pb_writer_init(&writer, body, sizeof(body));
	pb_put_varint(&writer, 1, client_id);
	pb_put_fixed64(&writer, 2, steamid);
	pb_put_string(&writer, 3, code);
	/* (EAuthSessionGuardType: 3 the app's code, 2 the email's) */
	pb_put_varint(&writer, 4, kind == STEAM_CONTENT_CODE_EMAIL ? 2 : 3);
	mbedtls_platform_zeroize(code, sizeof(code));
	if (!sc_cm_ops.call(cm, "Authentication.UpdateAuthSessionWithSteamGuardCode#1", body, writer.length, 0, &response,
		&length, &eresult))
	{
		mbedtls_platform_zeroize(body, sizeof(body));
		qr_set(generation, STEAM_CONTENT_QR_FAILED, STEAM_CONTENT_OFFLINE, NULL);
		return -1;
	}
	mbedtls_platform_zeroize(body, sizeof(body));
	free(response);
	if (eresult == SC_RESULT_OK)
	{
		sc_log("Steam: the Steam Guard code was taken");
		qr_set(generation, STEAM_CONTENT_QR_STARTING, STEAM_CONTENT_OK, NULL);
		return 1;
	}
	sc_log("Steam: the Steam Guard code was refused (EResult %d)", eresult);
	if (eresult == SC_RESULT_INVALID_LOGIN_AUTH_CODE || eresult == SC_RESULT_TWO_FACTOR_MISMATCH ||
		eresult == SC_RESULT_EXPIRED)
	{
		qr_set(generation, STEAM_CONTENT_QR_CODE, STEAM_CONTENT_WRONG_CODE, NULL);
		return 0;
	}
	qr_set(generation, STEAM_CONTENT_QR_FAILED, eresult == SC_RESULT_RATE_LIMIT ||
		eresult == SC_RESULT_LOGON_THROTTLE ? STEAM_CONTENT_TOO_MANY : steam_content_error_from_result(
		STEAM_CONTENT_STEP_LOGON, eresult) == STEAM_CONTENT_OFFLINE ? STEAM_CONTENT_OFFLINE : STEAM_CONTENT_FAILED,
		NULL);
	return -1;
}

/* a sign-in begun (QR or password) waited for: Steam polled every
interval until it gives the refresh token (stored, logged on once), the
time is up, or it is cancelled. steamid: the password's account, for
Steam Guard's code (0 for the QR). The connection is closed here */
static void auth_wait(int generation, struct sc_cm *cm, uint64_t client_id, uint64_t steamid,
	const unsigned char *request_id, size_t request_length, long long interval)
{
	unsigned char body[512], *response = NULL;
	struct pb_writer writer;
	size_t length;
	int result, eresult;
	char url[STEAM_CONTENT_QR_SIZE];
	long long end;
	int reconnects = 0;

	end = sc_milliseconds() + STEAM_CONTENT_SIGN_IN_TIMEOUT;
	while (sc_milliseconds() < end)
	{
		struct sc_message message;
		long long wake = sc_milliseconds() + interval;
		char token[2048], account[128];
		int code_waiting = 0;

		/* (the CM's own messages read while waiting; a code sent cuts it short) */
		while (sc_milliseconds() < wake && !client.qr_cancel)
		{
			pthread_mutex_lock(&client_lock);
			code_waiting = steamid && client.code[0];
			pthread_mutex_unlock(&client_lock);
			if (code_waiting)
				break;
			if (sc_cm_ops.receive(cm, &message, 250) < 0)
				break;
		}
		if (client.qr_cancel)
		{
			qr_set(generation, STEAM_CONTENT_QR_IDLE, STEAM_CONTENT_CANCELLED, NULL);
			goto done;
		}
		if (code_waiting)
		{
			int taken = auth_send_code(generation, cm, client_id, steamid);

			if (taken < 0)
				goto done;
		}
		pb_writer_init(&writer, body, sizeof(body));
		pb_put_varint(&writer, 1, client_id);
		pb_put_bytes(&writer, 2, request_id, request_length);
		if (!sc_cm_ops.call(cm, "Authentication.PollAuthSessionStatus#1", body, writer.length, 0, &response, &length,
			&eresult))
		{
			/* (a CM closes a connection that hasn't logged on after a minute or
			so: the sign-in itself lives on at Steam, polled from another) */
			sc_cm_ops.close(cm);
			result = sc_cm_ops.connect(cm, &client.qr_cancel);
			if (result == STEAM_CONTENT_OK && ++reconnects <= 20)
				continue;
			qr_set(generation, STEAM_CONTENT_QR_FAILED, result == STEAM_CONTENT_OK ? STEAM_CONTENT_FAILED : result,
				NULL);
			goto done;
		}
		if (eresult != SC_RESULT_OK)
		{
			/* (the QR expired or was refused on the phone) */
			qr_set(generation, STEAM_CONTENT_QR_FAILED, steam_content_error_from_result(STEAM_CONTENT_STEP_LOGON,
				eresult) == STEAM_CONTENT_OFFLINE ? STEAM_CONTENT_OFFLINE : STEAM_CONTENT_FAILED, NULL);
			goto done;
		}
		if (pb_get_number(response, length, 1, 0))
			client_id = pb_get_number(response, length, 1, 0);
		if (!steamid && pb_get_string(response, length, 2, url, sizeof(url)) && url[0])
			qr_set(generation, STEAM_CONTENT_QR_WAITING, STEAM_CONTENT_OK, url);
		if (!steamid && pb_get_number(response, length, 5, 0))
		{
			pthread_mutex_lock(&client_lock);
			if (generation == client.qr_generation && client.qr_state == STEAM_CONTENT_QR_WAITING)
				client.qr_state = STEAM_CONTENT_QR_SCANNED;
			pthread_mutex_unlock(&client_lock);
		}
		/* (Steam Guard's new_guard_data, field 7, is never kept: the
		refresh token alone is) */
		if (pb_get_string(response, length, 3, token, sizeof(token)) && token[0] &&
			pb_get_string(response, length, 6, account, sizeof(account)) && account[0])
		{
			struct sign_in sign_in, old;
			int written;

			mbedtls_platform_zeroize(response, length);
			free(response);
			response = NULL;
			memset(&sign_in, 0, sizeof(sign_in));
			snprintf(sign_in.account, sizeof(sign_in.account), "%s", account);
			snprintf(sign_in.token, sizeof(sign_in.token), "%s", token);
			mbedtls_platform_zeroize(token, sizeof(token));
			pthread_mutex_lock(&client_lock);
			/* (the install's LoginID kept when one is stored; else a new one) */
			sign_in_read(&old);
			sign_in.login_id = old.login_id ? old.login_id : new_login_id();
			written = sign_in_write(&sign_in);
			memset(&old, 0, sizeof(old));
			client.linked = written;
			client.persona[0] = 0;
			/* (a new token: the worker's kept connection closed, the renewal
			asked for again; a refused logon's rest still waited out, as the
			new sign-in is fine) */
			client.session_drop = 1;
			client.token_worked = 0;
			client.renewed_at = 0;
			if (logon_resting())
				client.logon_rest_error = STEAM_CONTENT_SERVERS;
			pthread_mutex_unlock(&client_lock);
			memset(&sign_in, 0, sizeof(sign_in));
			sc_cm_ops.close(cm);
			if (!written)
			{
				sc_log("Steam: the sign-in file could not be written");
				qr_set(generation, STEAM_CONTENT_QR_FAILED, STEAM_CONTENT_FAILED, NULL);
				return;
			}
			sc_log(steamid ? "Steam: signed in with a password" : "Steam: signed in by QR");
			/* (logged on once: the name to show, and the sign-in checked. A
			refused logon here is Steam's rest after many logons, the new
			token being good: signed in, the next download waits it out) */
			result = log_on(cm, &client.qr_cancel, 1);
			if (result == STEAM_CONTENT_OK)
				sc_cm_ops.close(cm);
			qr_set(generation, result == STEAM_CONTENT_OK || result == STEAM_CONTENT_OFFLINE ||
				result == STEAM_CONTENT_SERVERS ? STEAM_CONTENT_QR_DONE : STEAM_CONTENT_QR_FAILED,
				result == STEAM_CONTENT_OFFLINE || result == STEAM_CONTENT_SERVERS ? STEAM_CONTENT_OK : result, NULL);
			return;
		}
		free(response);
		response = NULL;
	}
	sc_log("Steam: the sign-in timed out");
	qr_set(generation, STEAM_CONTENT_QR_FAILED, STEAM_CONTENT_SIGN_IN, NULL);
done:
	free(response);
	sc_cm_ops.close(cm);
}

/* (the sign-in's thread done: the next may start) */
static void auth_thread_done(int generation)
{
	pthread_mutex_lock(&client_lock);
	if (generation == client.qr_generation)
		client.qr_running = 0;
	pthread_mutex_unlock(&client_lock);
}

/* the device the sign-in is for, as BeginAuthSessionVia* take it */
static size_t auth_device_details(unsigned char *buffer, size_t capacity)
{
	struct pb_writer details;

	pb_writer_init(&details, buffer, capacity);
	pb_put_string(&details, 1, CLIENT_NAME);
	/* platform type 1, Steam client: the token then logs on to a CM */
	pb_put_varint(&details, 2, 1);
	pb_put_varint(&details, 3, 20);
	return details.length;
}

static void *qr_thread(void *context)
{
	int generation = (int)(intptr_t)context;
	struct sc_cm cm;
	unsigned char body[512], *response = NULL;
	struct pb_writer writer;
	unsigned char details_buffer[128];
	size_t length, details_length;
	int result, eresult;
	uint64_t client_id;
	unsigned char request_id[256];
	size_t request_length;
	const unsigned char *bytes;
	char url[STEAM_CONTENT_QR_SIZE];
	long long interval = 5000;
	float seconds;

	result = sc_cm_ops.connect(&cm, &client.qr_cancel);
	if (result != STEAM_CONTENT_OK)
	{
		qr_set(generation, STEAM_CONTENT_QR_FAILED, result, NULL);
		goto done;
	}
	details_length = auth_device_details(details_buffer, sizeof(details_buffer));
	pb_writer_init(&writer, body, sizeof(body));
	pb_put_string(&writer, 1, CLIENT_NAME);
	pb_put_varint(&writer, 2, 1);
	pb_put_bytes(&writer, 3, details_buffer, details_length);
	pb_put_string(&writer, 4, "Client");
	if (!sc_cm_ops.call(&cm, "Authentication.BeginAuthSessionViaQR#1", body, writer.length, 0, &response, &length,
		&eresult) || eresult != SC_RESULT_OK)
	{
		qr_set(generation, STEAM_CONTENT_QR_FAILED, steam_content_error_from_result(STEAM_CONTENT_STEP_CONNECT,
			eresult == SC_RESULT_OK ? 0 : eresult), NULL);
		goto done;
	}
	client_id = pb_get_number(response, length, 1, 0);
	pb_get_string(response, length, 2, url, sizeof(url));
	if (!pb_get_bytes(response, length, 3, &bytes, &request_length) || request_length > sizeof(request_id) ||
		!url[0])
	{
		qr_set(generation, STEAM_CONTENT_QR_FAILED, STEAM_CONTENT_FAILED, NULL);
		goto done;
	}
	memcpy(request_id, bytes, request_length);
	{
		uint32_t raw = (uint32_t)pb_get_number(response, length, 4, 0);

		memcpy(&seconds, &raw, sizeof(seconds));
		if (seconds >= 1.0f && seconds <= 30.0f)
			interval = (long long)(seconds * 1000.0f);
	}
	free(response);
	response = NULL;
	qr_set(generation, STEAM_CONTENT_QR_WAITING, STEAM_CONTENT_OK, url);
	sc_log("Steam: the sign-in QR is ready");
	auth_wait(generation, &cm, client_id, 0, request_id, request_length, interval);
	auth_thread_done(generation);
	return NULL;
done:
	free(response);
	sc_cm_ops.close(&cm);
	auth_thread_done(generation);
	return NULL;
}

/* (Mbed TLS's random numbers, for the password's padding) */
static int password_random(void *context, unsigned char *out, size_t length)
{
	(void)context;
	return sc_random(out, length) ? 0 : -1;
}

/* the password encrypted with Steam's key (its modulus and exponent in
hex, RSA PKCS#1 v1.5) and put in base64, as BeginAuthSessionViaCredentials
takes it: 1 done. The password itself is wiped by the caller */
int sc_password_encrypt(const char *modulus, const char *exponent, const char *password, char *out, size_t size)
{
	mbedtls_rsa_context rsa;
	mbedtls_mpi n, e;
	unsigned char cipher[1024];
	size_t written = 0, key_length;
	int ok = 0;

	if (!out || size == 0)
		return 0;
	out[0] = 0;
	mbedtls_rsa_init(&rsa);
	mbedtls_mpi_init(&n);
	mbedtls_mpi_init(&e);
	if (mbedtls_mpi_read_string(&n, 16, modulus) == 0 && mbedtls_mpi_read_string(&e, 16, exponent) == 0 &&
		mbedtls_rsa_import(&rsa, &n, NULL, NULL, NULL, &e) == 0 && mbedtls_rsa_complete(&rsa) == 0 &&
		mbedtls_rsa_check_pubkey(&rsa) == 0)
	{
		key_length = mbedtls_rsa_get_len(&rsa);
		if (key_length <= sizeof(cipher) && strlen(password) + 11 <= key_length &&
			mbedtls_rsa_pkcs1_encrypt(&rsa, password_random, NULL, strlen(password),
				(const unsigned char *)password, cipher) == 0 &&
			mbedtls_base64_encode((unsigned char *)out, size, &written, cipher, key_length) == 0)
		{
			ok = 1;
		}
	}
	if (!ok)
		out[0] = 0;
	mbedtls_platform_zeroize(cipher, sizeof(cipher));
	mbedtls_mpi_free(&n);
	mbedtls_mpi_free(&e);
	mbedtls_rsa_free(&rsa);
	return ok;
}

/* the player's word for a refused BeginAuthSessionViaCredentials */
static int password_error(int eresult)
{
	if (eresult == SC_RESULT_INVALID_PASSWORD || eresult == SC_RESULT_ACCOUNT_NOT_FOUND ||
		eresult == SC_RESULT_ACCESS_DENIED)
	{
		return STEAM_CONTENT_WRONG_PASSWORD;
	}
	if (eresult == SC_RESULT_RATE_LIMIT || eresult == SC_RESULT_LOGON_THROTTLE)
		return STEAM_CONTENT_TOO_MANY;
	return steam_content_error_from_result(STEAM_CONTENT_STEP_CONNECT, eresult) == STEAM_CONTENT_OFFLINE &&
		(eresult == 0 || eresult == SC_RESULT_NO_CONNECTION || eresult == SC_RESULT_TIMEOUT ||
		eresult == SC_RESULT_SERVICE_UNAVAILABLE || eresult == SC_RESULT_TRY_ANOTHER_CM) ?
		STEAM_CONTENT_OFFLINE : STEAM_CONTENT_FAILED;
}

static void *password_thread(void *context)
{
	int generation = (int)(intptr_t)context;
	struct sc_cm cm;
	unsigned char body[2048], *response = NULL;
	struct pb_writer writer;
	unsigned char details_buffer[128];
	size_t length = 0, details_length, request_length;
	int result, eresult, kind = STEAM_CONTENT_CODE_NONE, confirm = 0, open_door = 0;
	uint64_t client_id, steamid, timestamp;
	unsigned char request_id[256];
	const unsigned char *bytes;
	char account[128], password[256], modulus[1100], exponent[32], encrypted[1400];
	long long interval = 5000;
	float seconds;

	/* (the password out of the shared place at once, wiped there) */
	pthread_mutex_lock(&client_lock);
	snprintf(account, sizeof(account), "%s", client.password_account);
	snprintf(password, sizeof(password), "%s", client.password);
	mbedtls_platform_zeroize(client.password, sizeof(client.password));
	mbedtls_platform_zeroize(client.password_account, sizeof(client.password_account));
	pthread_mutex_unlock(&client_lock);
	encrypted[0] = 0;
	result = sc_cm_ops.connect(&cm, &client.qr_cancel);
	if (result != STEAM_CONTENT_OK)
	{
		mbedtls_platform_zeroize(password, sizeof(password));
		qr_set(generation, STEAM_CONTENT_QR_FAILED, result, NULL);
		goto done;
	}
	pb_writer_init(&writer, body, sizeof(body));
	pb_put_string(&writer, 1, account);
	if (!sc_cm_ops.call(&cm, "Authentication.GetPasswordRSAPublicKey#1", body, writer.length, 0, &response, &length,
		&eresult) || eresult != SC_RESULT_OK || !pb_get_string(response, length, 1, modulus, sizeof(modulus)) ||
		!pb_get_string(response, length, 2, exponent, sizeof(exponent)))
	{
		mbedtls_platform_zeroize(password, sizeof(password));
		sc_log("Steam: Steam's password key was not given (EResult %d)", response ? eresult : 0);
		qr_set(generation, STEAM_CONTENT_QR_FAILED, response ? password_error(eresult) : STEAM_CONTENT_OFFLINE, NULL);
		goto done;
	}
	timestamp = pb_get_number(response, length, 3, 0);
	free(response);
	response = NULL;
	result = sc_password_encrypt(modulus, exponent, password, encrypted, sizeof(encrypted));
	mbedtls_platform_zeroize(password, sizeof(password));
	if (!result)
	{
		sc_log("Steam: the password could not be encrypted with Steam's key");
		qr_set(generation, STEAM_CONTENT_QR_FAILED, STEAM_CONTENT_FAILED, NULL);
		goto done;
	}
	details_length = auth_device_details(details_buffer, sizeof(details_buffer));
	pb_writer_init(&writer, body, sizeof(body));
	pb_put_string(&writer, 1, CLIENT_NAME);
	pb_put_string(&writer, 2, account);
	pb_put_string(&writer, 3, encrypted);
	pb_put_varint(&writer, 4, timestamp);
	pb_put_varint(&writer, 5, 1);
	pb_put_varint(&writer, 6, 1);
	/* (ESessionPersistence 1: persistent, as the QR's) */
	pb_put_varint(&writer, 7, 1);
	pb_put_string(&writer, 8, "Client");
	pb_put_bytes(&writer, 9, details_buffer, details_length);
	mbedtls_platform_zeroize(encrypted, sizeof(encrypted));
	result = sc_cm_ops.call(&cm, "Authentication.BeginAuthSessionViaCredentials#1", body, writer.length, 0, &response,
		&length, &eresult);
	mbedtls_platform_zeroize(body, sizeof(body));
	if (!result || eresult != SC_RESULT_OK)
	{
		sc_log("Steam: the password sign-in was refused (EResult %d)", result ? eresult : 0);
		qr_set(generation, STEAM_CONTENT_QR_FAILED, result ? password_error(eresult) : STEAM_CONTENT_OFFLINE, NULL);
		goto done;
	}
	client_id = pb_get_number(response, length, 1, 0);
	steamid = pb_get_number(response, length, 5, 0);
	if (!pb_get_bytes(response, length, 2, &bytes, &request_length) || request_length > sizeof(request_id) ||
		!client_id || !steamid)
	{
		qr_set(generation, STEAM_CONTENT_QR_FAILED, STEAM_CONTENT_FAILED, NULL);
		goto done;
	}
	memcpy(request_id, bytes, request_length);
	{
		uint32_t raw = (uint32_t)pb_get_number(response, length, 3, 0);

		memcpy(&seconds, &raw, sizeof(seconds));
		if (seconds >= 1.0f && seconds <= 30.0f)
			interval = (long long)(seconds * 1000.0f);
	}
	/* (what Steam Guard takes: allowed_confirmations' types. The app's code
	ahead of the email's; an approval in the app or an email polled for) */
	{
		struct pb_reader reader;
		struct pb_field field;

		pb_reader_init(&reader, response, length);
		while (pb_next(&reader, &field) > 0)
		{
			uint64_t type;

			if (field.number != 4 || field.wire != PB_BYTES)
				continue;
			type = pb_get_number(field.data, field.length, 1, 0);
			if (type == 3)
				kind = STEAM_CONTENT_CODE_APP;
			else if (type == 2 && kind != STEAM_CONTENT_CODE_APP)
				kind = STEAM_CONTENT_CODE_EMAIL;
			else if (type == 4 || type == 5)
				confirm = 1;
			else if (type == 1)
				open_door = 1;
		}
	}
	free(response);
	response = NULL;
	pthread_mutex_lock(&client_lock);
	if (generation == client.qr_generation)
		client.code_kind = kind;
	pthread_mutex_unlock(&client_lock);
	sc_log("Steam: the password sign-in waits for %s", kind == STEAM_CONTENT_CODE_APP ? "the Steam app's code" :
		kind == STEAM_CONTENT_CODE_EMAIL ? "the emailed code" : confirm ? "an approval" : "Steam");
	qr_set(generation, kind ? STEAM_CONTENT_QR_CODE : confirm && !open_door ? STEAM_CONTENT_QR_SCANNED :
		STEAM_CONTENT_QR_STARTING, STEAM_CONTENT_OK, NULL);
	auth_wait(generation, &cm, client_id, steamid, request_id, request_length, interval);
	auth_thread_done(generation);
	return NULL;
done:
	mbedtls_platform_zeroize(account, sizeof(account));
	free(response);
	sc_cm_ops.close(&cm);
	auth_thread_done(generation);
	return NULL;
}

/* ---------- a download */

struct server
{
	char host[256];
	int tls;
	/* its failures in a row, and until when it rests (download's lock) */
	int failures;
	long long rest_until;
};

struct download
{
	unsigned long long id;
	/* an MCC title's depot (depot.depot 0: a Workshop item) */
	struct depot_want depot;
	/* a depot's: each file already whole in the install folder, left there */
	unsigned char *in_install;
	/* a depot's check: the wanted files' bytes already in place */
	unsigned long long check_have;
	/* where it is put together, and where it goes once whole */
	char folder[STEAM_CONTENT_PATH_SIZE + 64];
	char final_folder[STEAM_CONTENT_PATH_SIZE + 64];
	unsigned char key[32];
	struct server servers[MAXIMUM_SERVERS];
	int server_count;
	struct sc_manifest manifest;
	/* each chunk's job: its file */
	int *chunk_file;
	pthread_mutex_t lock;
	int next_chunk;
	int failed;
	int error;
	char why[192];
	unsigned long long done;
	/* a content server has answered at all (else, at the end: offline) */
	int answered;
	/* the fetchers whose chunk has failed more than once and is being tried again */
	int retrying;
	/* the fetchers still running */
	int running;
	/* the worker's (its kept CM connection looked after while the chunks come) */
	int on_worker;
};

static struct item *item_find(unsigned long long id)
{
	int index;

	for (index = 0; index < client.count; index++)
	{
		if (client.items[index].id == id)
			return &client.items[index];
	}
	return NULL;
}

static void progress_set(unsigned long long id, int state, int error, unsigned long long done,
	unsigned long long total)
{
	struct item *item;

	pthread_mutex_lock(&client_lock);
	if ((item = item_find(id)) != NULL)
	{
		item->progress.state = state;
		item->progress.error = error;
		item->progress.done = done;
		item->progress.total = total;
	}
	pthread_mutex_unlock(&client_lock);
}

/* the folders up to (not including) the last part of path made */
static int make_parents(const char *path)
{
	char copy[STEAM_CONTENT_PATH_SIZE + SC_MAXIMUM_NAME + 64];
	char *at;

	if (snprintf(copy, sizeof(copy), "%s", path) >= (int)sizeof(copy))
		return 0;
	for (at = copy + 1; *at; at++)
	{
		if (*at == '/')
		{
			*at = 0;
			if (make_folder(copy) != 0 && errno != EEXIST)
				return 0;
			*at = '/';
		}
	}
	return 1;
}

/* whether the file there is already whole (size and SHA-1) */
static int file_whole(const char *path, const struct sc_file *file)
{
	unsigned char buffer[65536], digest[20];
	mbedtls_sha1_context sha;
	FILE *handle = fopen(path, "rb");
	unsigned long long size = 0;
	size_t count;

	if (!handle)
		return 0;
	mbedtls_sha1_init(&sha);
	mbedtls_sha1_starts(&sha);
	while ((count = fread(buffer, 1, sizeof(buffer), handle)) > 0)
	{
		mbedtls_sha1_update(&sha, buffer, count);
		size += count;
	}
	fclose(handle);
	mbedtls_sha1_finish(&sha, digest);
	mbedtls_sha1_free(&sha);
	if (size != file->size)
		return 0;
	/* (an empty file has no SHA-1 to match in some manifests) */
	return !file->has_sha || !memcmp(digest, file->sha, 20) || (!file->size);
}

/* whether path is a link (or, on Windows, a reparse point): never written through */
static int is_link(const char *path)
{
#ifdef _WIN32
	DWORD attributes = GetFileAttributesA(path);

	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT);
#else
	struct stat information;

	return lstat(path, &information) == 0 && S_ISLNK(information.st_mode);
#endif
}

/* a file's path under the item's folder: its name safe (sc_name_safe), and
neither the folder nor anything on the way a link, so nothing is written
outside the downloads folder */
static int file_path(const struct download *download, const struct sc_file *file, char *path, size_t size)
{
	size_t at;

	if (!sc_name_safe(file->name) || snprintf(path, size, "%s/%s", download->folder, file->name) >= (int)size)
		return 0;
	if (is_link(download->folder))
		return 0;
	for (at = strlen(download->folder) + 1; path[at]; at++)
	{
		if (path[at] == '/')
		{
			path[at] = 0;
			if (is_link(path))
				return 0;
			path[at] = '/';
		}
	}
	return !is_link(path);
}

static int part_of(const char *name, const char (*parts)[STEAM_CONTENT_PART_SIZE], int part_count);

/* a depot's file's path in the install folder (placed: its part's target,
the part's path left off), checked as file_path's is */
static int install_path(const struct download *download, const struct sc_file *file, char *path, size_t size)
{
	const char *base = download->final_folder, *rest = file->name;
	size_t at;

	if (download->depot.placed)
	{
		int part = part_of(file->name, download->depot.parts, download->depot.part_count);

		if (part < 0)
			return 0;
		base = download->depot.targets[part];
		rest = file->name + strlen(download->depot.parts[part]);
		if (!rest[0])
			return 0;
	}
	if (!sc_name_safe(file->name) || snprintf(path, size, "%s/%s", base, rest) >= (int)size)
		return 0;
	if (is_link(base))
		return 0;
	for (at = strlen(base) + 1; path[at]; at++)
	{
		if (path[at] == '/')
		{
			path[at] = 0;
			if (is_link(path))
				return 0;
			path[at] = '/';
		}
	}
	return !is_link(path);
}

/* whether a manifest's file name is under one of parts ("halo2/h2_fonts/"), any case */
static int name_in_parts(const char *name, const char (*parts)[STEAM_CONTENT_PART_SIZE], int part_count)
{
	int part;

	if (part_count <= 0)
		return 1;
	for (part = 0; part < part_count; part++)
	{
		size_t length = strlen(parts[part]), index;

		for (index = 0; index < length && name[index]; index++)
		{
			char a = name[index], b = parts[part][index];

			if (a >= 'A' && a <= 'Z')
				a = (char)(a + 32);
			if (b >= 'A' && b <= 'Z')
				b = (char)(b + 32);
			if (a != b)
				break;
		}
		/* (the part itself, or a name under it; a folder on the way to it kept too) */
		if (index == length || (!name[index] && parts[part][index] == '/'))
			return 1;
	}
	return 0;
}

/* which of parts a manifest's file is under (any case), the part itself
not counted: its index, else -1 */
static int part_of(const char *name, const char (*parts)[STEAM_CONTENT_PART_SIZE], int part_count)
{
	int part;

	for (part = 0; part < part_count; part++)
	{
		size_t length = strlen(parts[part]), index;

		for (index = 0; index < length && name[index]; index++)
		{
			char a = name[index], b = parts[part][index];

			if (a >= 'A' && a <= 'Z')
				a = (char)(a + 32);
			if (b >= 'A' && b <= 'Z')
				b = (char)(b + 32);
			if (a != b)
				break;
		}
		if (index == length && name[index])
			return part;
	}
	return -1;
}

/* a depot's manifest cut to what its download wants: the files under its
parts, and of those (placed) only the ones its keep takes, a folder
outside the parts never kept */
static void manifest_keep_wanted(struct sc_manifest *manifest, const struct depot_want *want)
{
	int index, kept = 0;

	sc_manifest_keep(manifest, want->parts, want->part_count);
	if (!want->placed)
		return;
	manifest->total = 0;
	for (index = 0; index < manifest->file_count; index++)
	{
		const struct sc_file *file = &manifest->files[index];

		if (part_of(file->name, want->parts, want->part_count) < 0)
			continue;
		if (!(file->flags & SC_FILE_DIRECTORY) && want->keep && !want->keep(file->name))
			continue;
		manifest->files[kept++] = *file;
		if (!(file->flags & SC_FILE_DIRECTORY))
			manifest->total += file->size;
	}
	manifest->file_count = kept;
}

void sc_manifest_keep(struct sc_manifest *manifest, const char (*parts)[STEAM_CONTENT_PART_SIZE], int part_count)
{
	int index, kept = 0;

	manifest->total = 0;
	for (index = 0; index < manifest->file_count; index++)
	{
		if (!name_in_parts(manifest->files[index].name, parts, part_count))
			continue;
		manifest->files[kept++] = manifest->files[index];
		if (!(manifest->files[kept - 1].flags & SC_FILE_DIRECTORY))
			manifest->total += manifest->files[kept - 1].size;
	}
	manifest->file_count = kept;
}

/* the free bytes on the disk that has path; 0 when unknown */
static unsigned long long disk_free(const char *path)
{
#ifdef _WIN32
	ULARGE_INTEGER available;

	if (GetDiskFreeSpaceExA(path, &available, NULL, NULL))
		return available.QuadPart;
	return 0;
#else
	struct statvfs information;

	if (statvfs(path, &information) == 0)
		return (unsigned long long)information.f_bavail * (unsigned long long)information.f_frsize;
	return 0;
#endif
}

static unsigned long long item_limit(void)
{
	return sc_host.item_limit ? sc_host.item_limit : STEAM_CONTENT_DEFAULT_ITEM_LIMIT;
}

static unsigned long long file_limit(void)
{
	return sc_host.file_limit ? sc_host.file_limit : STEAM_CONTENT_DEFAULT_FILE_LIMIT;
}

/* a file's size set (cut or grown, what it holds kept) on an open handle */
static int file_resize(FILE *handle, unsigned long long size)
{
#ifdef _WIN32
	return _chsize_s(_fileno(handle), (long long)size) == 0;
#else
	return ftruncate(fileno(handle), (off_t)size) == 0;
#endif
}

static int file_seek(FILE *handle, unsigned long long offset)
{
#ifdef _WIN32
	return _fseeki64(handle, (long long)offset, SEEK_SET) == 0;
#else
	return fseeko(handle, (off_t)offset, SEEK_SET) == 0;
#endif
}

/* a file made ready for its chunks, at its full size: one a stopped
download began is kept, and each of its chunks already there whole (its
SHA-1 matches in place) is marked done (chunk_file -1), the others the
file's (index). The bytes kept, or -1 when the file couldn't be made */
static long long file_resume(const char *path, const struct sc_manifest *manifest, const struct sc_file *file,
	int index, int *chunk_file)
{
	FILE *handle = fopen(path, "r+b");
	unsigned long long had = 0;
	unsigned char *buffer = NULL, digest[20];
	size_t buffer_size = 0;
	long long kept = 0;
	int chunk, ok = 1;

	if (handle)
	{
#ifdef _WIN32
		ok = _fseeki64(handle, 0, SEEK_END) == 0;
		had = ok ? (unsigned long long)_ftelli64(handle) : 0;
#else
		ok = fseeko(handle, 0, SEEK_END) == 0;
		had = ok ? (unsigned long long)ftello(handle) : 0;
#endif
	}
	else if ((handle = fopen(path, "w+b")) == NULL)
		return -1;
	for (chunk = 0; chunk < file->chunk_count; chunk++)
	{
		const struct sc_chunk *piece = &manifest->chunks[file->first_chunk + chunk];
		int whole = 0;

		chunk_file[file->first_chunk + chunk] = index;
		/* (only what the file had before, inside it) */
		if (!ok || piece->offset > file->size || piece->size > file->size - piece->offset ||
			piece->offset + piece->size > had)
		{
			continue;
		}
		if (piece->size > buffer_size)
		{
			unsigned char *grown = (unsigned char *)realloc(buffer, piece->size ? piece->size : 1);

			if (!grown)
				continue;
			buffer = grown;
			buffer_size = piece->size;
		}
		if (file_seek(handle, piece->offset) && fread(buffer, 1, piece->size, handle) == piece->size)
		{
			mbedtls_sha1(buffer, piece->size, digest);
			whole = !memcmp(digest, piece->sha, 20);
		}
		if (whole)
		{
			chunk_file[file->first_chunk + chunk] = -1;
			kept += piece->size;
		}
	}
	free(buffer);
	ok = had == file->size || file_resize(handle, file->size);
	ok &= fclose(handle) == 0;
	return ok ? kept : -1;
}

/* whether the last write failed because the disk (or the player's quota) is full */
static int disk_full_error(int error)
{
#ifdef EDQUOT
	if (error == EDQUOT)
		return 1;
#endif
	return error == ENOSPC;
}

/* the chunk written into its file; 0 when it couldn't be, *full then set
when the disk filled up (a file made at its size is sparse on most file
systems, so the room checked at the start can still run out) */
static int file_write_at(const char *path, unsigned long long offset, const void *data, size_t length, int *full)
{
	FILE *handle = fopen(path, "r+b");
	int ok, error = 0;

	*full = 0;
	if (!handle)
		return 0;
	errno = 0;
	ok = file_seek(handle, offset) && fwrite(data, 1, length, handle) == length;
	if (!ok)
		error = errno;
	if (fclose(handle) != 0)
	{
		if (ok)
			error = errno;
		ok = 0;
	}
	*full = !ok && disk_full_error(error);
	return ok;
}

/* whether relative is one of the manifest's files or folders (Windows: any case) */
static int manifest_has(const struct sc_manifest *manifest, const char *relative)
{
	int index;

	for (index = 0; index < manifest->file_count; index++)
	{
#ifdef _WIN32
		if (!_stricmp(manifest->files[index].name, relative))
#else
		if (!strcmp(manifest->files[index].name, relative))
#endif
			return 1;
	}
	return 0;
}

/* what an update's new manifest no longer has, deleted from the item's
folder (nothing outside it: links are removed themselves, never followed).
relative is the folder's path inside the item ("" the item's own) */
void sc_prune(const char *folder, const char *relative, const struct sc_manifest *manifest, int depth)
{
	char path[STEAM_CONTENT_PATH_SIZE + SC_MAXIMUM_NAME + 64], inner[SC_MAXIMUM_NAME + 1];

	if (depth > 32)
		return;
#ifdef _WIN32
	{
		WIN32_FIND_DATAA found;
		HANDLE search;
		char pattern[STEAM_CONTENT_PATH_SIZE + SC_MAXIMUM_NAME + 72];

		if (snprintf(pattern, sizeof(pattern), "%s/%s%s*", folder, relative, relative[0] ? "/" : "") >=
			(int)sizeof(pattern) || (search = FindFirstFileA(pattern, &found)) == INVALID_HANDLE_VALUE)
		{
			return;
		}
		do
		{
			int directory = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
				!(found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
			int link = (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
			const char *name = found.cFileName;
#else
	{
		DIR *directory_handle;
		struct dirent *entry;

		if (snprintf(path, sizeof(path), "%s/%s", folder, relative) >= (int)sizeof(path) ||
			(directory_handle = opendir(path)) == NULL)
		{
			return;
		}
		while ((entry = readdir(directory_handle)) != NULL)
		{
			struct stat information;
			int directory, link;
			const char *name = entry->d_name;
#endif
			if (!strcmp(name, ".") || !strcmp(name, ".."))
				continue;
			if (snprintf(inner, sizeof(inner), "%s%s%s", relative, relative[0] ? "/" : "", name) >= (int)sizeof(inner) ||
				snprintf(path, sizeof(path), "%s/%s", folder, inner) >= (int)sizeof(path))
			{
				continue;
			}
#ifndef _WIN32
			if (lstat(path, &information) != 0)
				continue;
			link = S_ISLNK(information.st_mode);
			directory = S_ISDIR(information.st_mode);
#endif
			if (directory)
			{
				sc_prune(folder, inner, manifest, depth + 1);
				/* (a folder the item no longer has: gone once empty) */
				if (!manifest_has(manifest, inner))
#ifdef _WIN32
					_rmdir(path);
#else
					rmdir(path);
#endif
			}
			else if (link || !manifest_has(manifest, inner))
			{
				sc_log("Steam: a file the item no longer has removed");
				remove_file(path);
			}
#ifdef _WIN32
		} while (FindNextFileA(search, &found));
		FindClose(search);
	}
#else
		}
		closedir(directory_handle);
	}
#endif
}

static void download_fail(struct download *download, int error, const char *why)
{
	pthread_mutex_lock(&download->lock);
	if (!download->failed)
	{
		download->failed = 1;
		download->error = error;
		snprintf(download->why, sizeof(download->why), "%s", why);
	}
	pthread_mutex_unlock(&download->lock);
}

struct fetcher
{
	struct download *download;
	int number;
};

/* a wait, cut short when the download is stopped */
static void wait_unless_stopped(int milliseconds)
{
	while (milliseconds > 0 && !client.cancel_current && !client.stop)
	{
		int step = milliseconds < 100 ? milliseconds : 100;

		sleep_milliseconds(step);
		milliseconds -= step;
	}
}

/* the server a try uses: the first from start on that isn't resting, else
the one whose rest ends soonest (download's lock held) */
static int server_pick(struct download *download, int start)
{
	long long now = sc_milliseconds();
	int index, soonest = -1;

	for (index = 0; index < download->server_count; index++)
	{
		int at = (start + index) % download->server_count;

		if (download->servers[at].rest_until <= now)
			return at;
		if (soonest < 0 || download->servers[at].rest_until < download->servers[soonest].rest_until)
			soonest = at;
	}
	return soonest < 0 ? 0 : soonest;
}

/* the player's "Retrying" while any chunk is being tried again */
static void progress_retrying(struct download *download, int change)
{
	struct item *item;
	int retrying;

	pthread_mutex_lock(&download->lock);
	download->retrying += change;
	retrying = download->retrying > 0;
	pthread_mutex_unlock(&download->lock);
	pthread_mutex_lock(&client_lock);
	if ((item = item_find(download->id)) != NULL)
		item->progress.retrying = retrying;
	pthread_mutex_unlock(&client_lock);
}

/* the depot a download's content is in: the title's, or the Workshop's (the app's own) */
static unsigned depot_of(const struct download *download)
{
	return download->depot.depot ? download->depot.depot : (unsigned)STEAM_CONTENT_APP;
}

/* what the log calls a download: "depot 976736", or "item 123" */
static const char *download_what(const struct download *download, char *what, size_t size)
{
	if (download->depot.depot)
		snprintf(what, size, "depot %u", download->depot.depot);
	else
		snprintf(what, size, "item %llu", (unsigned long long)download->id);
	return what;
}

static void *fetch_thread(void *context)
{
	struct fetcher *fetcher = (struct fetcher *)context;
	struct download *download = fetcher->download;
	struct sc_http http;
	unsigned char *plain = NULL;
	size_t plain_size = 0;

	memset(&http, 0, sizeof(http));
	http.cancel = &client.cancel_current;
	for (;;)
	{
		const struct sc_chunk *chunk;
		const struct sc_file *file;
		char path[STEAM_CONTENT_PATH_SIZE + SC_MAXIMUM_NAME + 64], request[128], hex[41], error[192], why[128];
		int index, attempt, done = 0, last_status = 0, at, retrying = 0, full = 0;

		pthread_mutex_lock(&download->lock);
		index = download->failed ? -1 : download->next_chunk < download->manifest.chunk_count ?
			download->next_chunk++ : -1;
		/* (chunks of files already whole: passed over) */
		while (index >= 0 && download->chunk_file[index] < 0)
			index = download->next_chunk < download->manifest.chunk_count ? download->next_chunk++ : -1;
		pthread_mutex_unlock(&download->lock);
		if (index < 0 || client.cancel_current || client.stop)
			break;
		chunk = &download->manifest.chunks[index];
		file = &download->manifest.files[download->chunk_file[index]];
		if (chunk->size > plain_size)
		{
			free(plain);
			plain_size = chunk->size;
			plain = (unsigned char *)malloc(plain_size ? plain_size : 1);
			if (!plain)
			{
				download_fail(download, STEAM_CONTENT_FAILED, "out of memory");
				break;
			}
		}
		for (at = 0; at < 20; at++)
			snprintf(hex + at * 2, 3, "%02x", chunk->sha[at]);
		snprintf(request, sizeof(request), "/depot/%u/chunk/%s", depot_of(download), hex);
		/* (a server each try, starting from this fetcher's own and passing
		over those resting after failures; a growing wait between tries) */
		for (attempt = 0; attempt < CHUNK_TRIES && !done && !client.cancel_current && !client.stop &&
			!download->failed; attempt++)
		{
			struct server *server;
			char host[256];
			unsigned char *body;
			size_t length;
			int status, tls, at, server_fault;

			if (attempt)
				wait_unless_stopped(doubled(sc_retry_wait_first, attempt - 1, sc_retry_wait_most));
			if (client.cancel_current || client.stop)
				break;
			pthread_mutex_lock(&download->lock);
			at = server_pick(download, fetcher->number + attempt);
			snprintf(host, sizeof(host), "%s", download->servers[at].host);
			tls = download->servers[at].tls;
			pthread_mutex_unlock(&download->lock);
			status = sc_http_request(&http, host, tls, "GET", request, NULL, NULL, 0, &body, &length,
				SC_MAXIMUM_CHUNK, error, sizeof(error));
			last_status = status;
			if (status == 200 && sc_chunk_decode(download->key, body, length, chunk, plain, why, sizeof(why)))
				done = 1;
			else if (status == 200)
				sc_log("Steam: chunk %s from %s: %s", hex, host, why);
			else if (status)
				sc_log("Steam: chunk %s from %s: HTTP %d", hex, host, status);
			else
				sc_log("Steam: chunk %s from %s: %s", hex, host, error);
			free(body);
			/* (no answer, the server's own trouble or a bad chunk: the server
			rests, longer each time in a row; an answer about the chunk itself,
			a 404 or 403, says nothing of the server) */
			server_fault = !done && (!status || status >= 500 || status == 429 || status == 200);
			pthread_mutex_lock(&download->lock);
			server = &download->servers[at];
			if (status)
				download->answered = 1;
			if (done)
			{
				server->failures = 0;
				server->rest_until = 0;
			}
			else if (server_fault)
			{
				server->failures++;
				server->rest_until = sc_milliseconds() +
					doubled(sc_server_rest_first, server->failures - 1, sc_server_rest_most);
			}
			pthread_mutex_unlock(&download->lock);
			if (!done)
			{
				sc_http_close(&http);
				/* (a second failure: the player sees "Retrying" until it comes) */
				if (attempt == 1)
				{
					progress_retrying(download, 1);
					retrying = 1;
				}
			}
		}
		if (retrying)
			progress_retrying(download, -1);
		if (!done)
		{
			/* (401 or 403: refused for the account; any answer from a server
			earlier: Steam's servers in trouble, not this computer offline) */
			if (!client.cancel_current && !client.stop && !download->failed)
				download_fail(download, last_status == 401 || last_status == 403 ? STEAM_CONTENT_NOT_OWNED :
					download->answered ? STEAM_CONTENT_SERVERS : STEAM_CONTENT_OFFLINE,
					"a chunk could not be fetched from any content server");
			break;
		}
		/* (inside its file, as the manifest was checked for: never past it) */
		if (chunk->offset > file->size || chunk->size > file->size - chunk->offset ||
			!file_path(download, file, path, sizeof(path)) ||
			!file_write_at(path, chunk->offset, plain, chunk->size, &full))
		{
			download_fail(download, full ? STEAM_CONTENT_DISK_FULL : STEAM_CONTENT_FAILED,
				full ? "the disk filled up" : "a file could not be written");
			break;
		}
		pthread_mutex_lock(&download->lock);
		download->done += chunk->size;
		download->answered = 1;
		pthread_mutex_unlock(&download->lock);
		progress_set(download->id, STEAM_CONTENT_ITEM_DOWNLOADING, 0, download->done, download->manifest.total);
	}
	free(plain);
	sc_http_close(&http);
	pthread_mutex_lock(&download->lock);
	download->running--;
	pthread_mutex_unlock(&download->lock);
	return NULL;
}

/* the item's manifest id from the Web API's GetPublishedFileDetails (hcontent_file) */
static int manifest_id(unsigned long long id, uint64_t *manifest, char *why, size_t why_size)
{
	struct sc_http http;
	char form[96], *at;
	unsigned char *body;
	size_t length;
	char error[160];
	int status;

	memset(&http, 0, sizeof(http));
	http.cancel = &client.cancel_current;
	snprintf(form, sizeof(form), "itemcount=1&publishedfileids%%5B0%%5D=%llu", id);
	status = sc_http_request(&http, sc_details_host, sc_details_tls, "POST", DETAILS_PATH, "application/x-www-form-urlencoded", form,
		strlen(form), &body, &length, 1 << 20, error, sizeof(error));
	sc_http_close(&http);
	if (status != 200)
	{
		if (status)
			snprintf(why, why_size, "the item's details were not given (HTTP %d)", status);
		else
			snprintf(why, why_size, "the item's details were not given (%s)", error);
		free(body);
		return status ? STEAM_CONTENT_FAILED : STEAM_CONTENT_OFFLINE;
	}
	at = strstr((char *)body, "\"hcontent_file\"");
	if (!at || !strstr((char *)body, "\"consumer_app_id\":976730"))
	{
		snprintf(why, why_size, "the item is not an MCC Workshop item with content");
		free(body);
		return STEAM_CONTENT_FAILED;
	}
	at += 15;
	while (*at == ':' || *at == ' ' || *at == '"')
		at++;
	*manifest = strtoull(at, NULL, 10);
	free(body);
	if (!*manifest)
	{
		snprintf(why, why_size, "the item has no content");
		return STEAM_CONTENT_FAILED;
	}
	return STEAM_CONTENT_OK;
}

/* the CM's part on a logged-on connection: request code, depot key,
content servers. *lost 1 when the connection gave no answer */
static int content_access_on(struct sc_cm *cm, struct download *download, uint64_t *manifest, uint64_t *request_code,
	char *why, size_t why_size, int *lost)
{
	unsigned char body[256], *response;
	struct pb_writer writer;
	size_t length;
	int result, eresult;
	struct pb_reader reader;
	struct pb_field field;

	/* (a title's depot: its manifest from the app's info) */
	if (download->depot.depot)
	{
		result = sc_cm_ops.depot_manifest(cm, STEAM_CONTENT_APP, download->depot.depot, "public", manifest, why,
			why_size);
		if (result != STEAM_CONTENT_OK)
		{
			*lost = result == STEAM_CONTENT_OFFLINE;
			return result;
		}
	}
	pb_writer_init(&writer, body, sizeof(body));
	pb_put_varint(&writer, 1, STEAM_CONTENT_APP);
	pb_put_varint(&writer, 2, depot_of(download));
	pb_put_varint(&writer, 3, *manifest);
	pb_put_string(&writer, 4, "public");
	if (!sc_cm_ops.call(cm, "ContentServerDirectory.GetManifestRequestCode#1", body, writer.length, 1, &response,
		&length, &eresult) || eresult != SC_RESULT_OK)
	{
		free(response);
		*lost = !eresult;
		snprintf(why, why_size, "the manifest request code was refused (EResult %d)", eresult);
		return steam_content_error_from_result(STEAM_CONTENT_STEP_MANIFEST, eresult);
	}
	*request_code = pb_get_number(response, length, 1, 0);
	free(response);
	eresult = sc_cm_ops.depot_key(cm, depot_of(download), STEAM_CONTENT_APP, download->key);
	if (eresult != SC_RESULT_OK)
	{
		*lost = !eresult;
		snprintf(why, why_size, "the depot key was refused (EResult %d)", eresult);
		return steam_content_error_from_result(STEAM_CONTENT_STEP_DEPOT_KEY, eresult);
	}
	pb_writer_init(&writer, body, sizeof(body));
	pb_put_varint(&writer, 1, cm->cell_id);
	pb_put_varint(&writer, 2, 20);
	if (!sc_cm_ops.call(cm, "ContentServerDirectory.GetServersForSteamPipe#1", body, writer.length, 1, &response,
		&length, &eresult) || eresult != SC_RESULT_OK)
	{
		free(response);
		*lost = !eresult;
		snprintf(why, why_size, "no content servers were given (EResult %d)", eresult);
		return steam_content_error_from_result(STEAM_CONTENT_STEP_CONNECT, eresult);
	}
	pb_reader_init(&reader, response, length);
	while (pb_next(&reader, &field) == 1 && download->server_count < MAXIMUM_SERVERS)
	{
		char type[32], host[256], https[32];
		struct server *server;

		if (field.number != 1 || field.wire != PB_BYTES)
			continue;
		pb_get_string(field.data, field.length, 1, type, sizeof(type));
		pb_get_string(field.data, field.length, 8, host, sizeof(host));
		https[0] = 0;
		pb_get_string(field.data, field.length, 12, https, sizeof(https));
		if ((strcmp(type, "CDN") && strcmp(type, "SteamCache")) || !host[0])
			continue;
		server = &download->servers[download->server_count++];
		snprintf(server->host, sizeof(server->host), "%s", host);
		server->tls = !strcmp(https, "mandatory") || !strcmp(https, "optional");
	}
	free(response);
	if (!download->server_count)
	{
		snprintf(why, why_size, "no content servers were given");
		return STEAM_CONTENT_FAILED;
	}
	/* (HTTPS servers only, when there are any: plain HTTP only where none
	offers it, and then the chunks' and files' SHA-1 are what is trusted) */
	{
		int index, kept = 0;

		for (index = 0; index < download->server_count; index++)
		{
			if (download->servers[index].tls)
				download->servers[kept++] = download->servers[index];
		}
		if (kept)
			download->server_count = kept;
		else
			sc_log("Steam: no content server offers HTTPS; using HTTP with SHA-1 checks");
	}
	return STEAM_CONTENT_OK;
}

/* the CM's part, on the worker's kept connection (one logon for many
items): when a kept one turns out to be gone, logged on again once */
static int content_access(struct download *download, uint64_t *manifest, uint64_t *request_code, char *why,
	size_t why_size)
{
	int attempt, result = STEAM_CONTENT_FAILED;

	for (attempt = 0; attempt < 2; attempt++)
	{
		int reused, lost = 0;

		result = session_get(&reused);
		if (result != STEAM_CONTENT_OK)
		{
			snprintf(why, why_size, "the logon failed");
			return result;
		}
		download->server_count = 0;
		result = content_access_on(&session, download, manifest, request_code, why, why_size, &lost);
		if (result == STEAM_CONTENT_OK || !lost)
			return result;
		session_close();
		if (!reused)
			return result;
		sc_log("Steam: the kept CM connection gave no answer; logging on again");
	}
	return result;
}

static int download_content(struct download *download, char *why, size_t why_size);

/* where the item is put together, and where it goes once whole: 0 when the paths are too long */
static int download_folders(struct download *download, const char *library)
{
	if (download->depot.depot)
		return snprintf(download->folder, sizeof(download->folder), "%s/" DEPOT_DOWNLOADS_FOLDER "/%u", library,
			download->depot.depot) < (int)sizeof(download->folder) && snprintf(download->final_folder,
			sizeof(download->final_folder), "%s/" COMMON_FOLDER "/%s", library, download->depot.install) <
			(int)sizeof(download->final_folder);
	return snprintf(download->folder, sizeof(download->folder), "%s/" DOWNLOADS_FOLDER "/%llu", library,
		download->id) < (int)sizeof(download->folder) && snprintf(download->final_folder,
		sizeof(download->final_folder), "%s/" CONTENT_FOLDER "/%llu", library, download->id) <
		(int)sizeof(download->final_folder);
}

static int download_item(struct download *download, const char *library, char *why, size_t why_size)
{
	uint64_t manifest = 0, request_code = 0;
	unsigned char *body = NULL;
	size_t length;
	char request[160], error[192];
	int result, status = 0, attempt;
	struct sc_http http;

	if (!download_folders(download, library))
	{
		snprintf(why, why_size, "the folder's path is too long");
		return STEAM_CONTENT_FAILED;
	}
	if (!download->depot.depot)
	{
		result = manifest_id(download->id, &manifest, why, why_size);
		if (result != STEAM_CONTENT_OK)
			return result;
	}
	result = content_access(download, &manifest, &request_code, why, why_size);
	if (result != STEAM_CONTENT_OK)
		return result;
	if (download->depot.depot)
		sc_log("Steam: depot %u: manifest %llu, %d content servers", download->depot.depot,
			(unsigned long long)manifest, download->server_count);
	else
		sc_log("Steam: item %llu: manifest %llu, %d content servers", download->id, (unsigned long long)manifest,
			download->server_count);
	/* the manifest, from the first server that gives it */
	memset(&http, 0, sizeof(http));
	http.cancel = &client.cancel_current;
	if (request_code)
		snprintf(request, sizeof(request), "/depot/%u/manifest/%llu/5/%llu", depot_of(download),
			(unsigned long long)manifest, (unsigned long long)request_code);
	else
		snprintf(request, sizeof(request), "/depot/%u/manifest/%llu/5", depot_of(download), (unsigned long long)manifest);
	for (attempt = 0; attempt < download->server_count && status != 200 && !client.cancel_current; attempt++)
	{
		free(body);
		body = NULL;
		status = sc_http_request(&http, download->servers[attempt].host, download->servers[attempt].tls, "GET",
			request, NULL, NULL, 0, &body, &length, MAXIMUM_MANIFEST, error, sizeof(error));
		if (status != 200 && status)
			sc_log("Steam: the manifest from %s: HTTP %d", download->servers[attempt].host, status);
		else if (status != 200)
			sc_log("Steam: the manifest from %s: %s", download->servers[attempt].host, error);
	}
	sc_http_close(&http);
	if (client.cancel_current)
	{
		free(body);
		return STEAM_CONTENT_CANCELLED;
	}
	if (status != 200)
	{
		free(body);
		snprintf(why, why_size, "no content server gave the manifest");
		return status ? steam_content_error_from_result(STEAM_CONTENT_STEP_CHUNK, status) : STEAM_CONTENT_OFFLINE;
	}
	result = sc_manifest_parse(body, length, download->key, &download->manifest, error, sizeof(error));
	free(body);
	if (!result)
	{
		snprintf(why, why_size, "%s", error);
		return STEAM_CONTENT_FAILED;
	}
	/* (a title's depot: only the files it needs) */
	if (download->depot.depot)
		manifest_keep_wanted(&download->manifest, &download->depot);
	/* (a check: what is wanted, and how much of it is in place at its size; nothing fetched) */
	if (download->depot.check)
	{
		char installed[STEAM_CONTENT_PATH_SIZE + SC_MAXIMUM_NAME + 64];
		struct stat information;
		int index;

		if (!download_folders(download, library))
			return STEAM_CONTENT_FAILED;
		for (index = 0; index < download->manifest.file_count; index++)
		{
			const struct sc_file *file = &download->manifest.files[index];

			if (!(file->flags & SC_FILE_DIRECTORY) && install_path(download, file, installed, sizeof(installed)) &&
				stat(installed, &information) == 0 && (unsigned long long)information.st_size == file->size)
			{
				download->check_have += file->size;
			}
		}
		sc_log("Steam: depot %u: %d files wanted, %llu MB, %llu MB of it here", download->depot.depot,
			download->manifest.file_count, (unsigned long long)(download->manifest.total >> 20),
			download->check_have >> 20);
		return STEAM_CONTENT_OK;
	}
	return download_content(download, why, why_size);
}

/* the manifest's files fetched from the content servers into the item's
folder (what is there already whole kept), checked, and moved in */
static int download_content(struct download *download, char *why, size_t why_size)
{
	char path[STEAM_CONTENT_PATH_SIZE + SC_MAXIMUM_NAME + 64];
	pthread_t threads[STEAM_CONTENT_WORKERS];
	struct fetcher fetchers[STEAM_CONTENT_WORKERS];
	int index, started = 0;

	/* (the limits: an item, and each of its files; a title's depot is Steam's own, none) */
	if (download->depot.depot)
	{
		download->in_install = (unsigned char *)calloc((size_t)download->manifest.file_count + 1, 1);
		if (!download->in_install)
			return STEAM_CONTENT_FAILED;
	}
	else if (download->manifest.total > item_limit())
	{
		snprintf(why, why_size, "the item is %llu MB, over the %llu MB limit",
			(unsigned long long)(download->manifest.total >> 20), item_limit() >> 20);
		return STEAM_CONTENT_TOO_LARGE;
	}
	for (index = 0; index < download->manifest.file_count && !download->depot.depot; index++)
	{
		if (!(download->manifest.files[index].flags & SC_FILE_DIRECTORY) &&
			download->manifest.files[index].size > file_limit())
		{
			snprintf(why, why_size, "a file of the item is over the %llu MB limit", file_limit() >> 20);
			return STEAM_CONTENT_TOO_LARGE;
		}
	}
	download->chunk_file = (int *)malloc(sizeof(int) * (size_t)(download->manifest.chunk_count + 1));
	if (!download->chunk_file)
		return STEAM_CONTENT_FAILED;
	/* (every chunk no file's until its file is made below) */
	for (index = 0; index <= download->manifest.chunk_count; index++)
		download->chunk_file[index] = -1;
	/* the folders, and each file: kept when whole, else made at its size */
	/* (an installed copy, for an update: moved aside to be put together again,
	its whole files kept; the map lists show it as installing meanwhile) */
	if (!download->depot.depot && !is_link(download->final_folder) && !is_link(download->folder) &&
		make_parents(download->folder))
	{
		struct stat information;

		if (stat(download->final_folder, &information) == 0 && stat(download->folder, &information) != 0 &&
			rename(download->final_folder, download->folder) != 0)
		{
			snprintf(why, why_size, "the installed copy could not be moved for the update");
			return STEAM_CONTENT_FAILED;
		}
	}
	if (!make_parents(download->folder) || (make_folder(download->folder) != 0 && errno != EEXIST))
	{
		snprintf(why, why_size, "the item's folder could not be made");
		return STEAM_CONTENT_FAILED;
	}
	/* (before any file is made: a title's depot's install folder checked,
	never a link, and what is already whole there kept; then room on the
	disk for what is still to come, and a little more. A file a stopped
	download made already has its room) */
	{
		unsigned long long needed = 0, room;

		for (index = 0; index < download->manifest.file_count; index++)
		{
			const struct sc_file *file = &download->manifest.files[index];
			struct stat information;
			unsigned long long had = 0;

			if (file->flags & SC_FILE_DIRECTORY)
				continue;
			if (download->depot.depot)
			{
				char installed[STEAM_CONTENT_PATH_SIZE + SC_MAXIMUM_NAME + 64];

				if (!install_path(download, file, installed, sizeof(installed)))
				{
					snprintf(why, why_size, "the install folder could not be used");
					return STEAM_CONTENT_FAILED;
				}
				if (file_whole(installed, file))
				{
					download->in_install[index] = 1;
					continue;
				}
			}
			if (!file_path(download, file, path, sizeof(path)))
			{
				snprintf(why, why_size, "a folder could not be made");
				return STEAM_CONTENT_FAILED;
			}
			if (stat(path, &information) == 0 && information.st_size > 0)
				had = (unsigned long long)information.st_size;
			needed += had < file->size ? file->size - had : 0;
		}
		room = disk_free(download->folder);
		if (room && room < needed + (sc_host.keep_free ? sc_host.keep_free : 64ull << 20))
		{
			snprintf(why, why_size, "%llu MB is needed and the disk has %llu MB free", needed >> 20, room >> 20);
			return STEAM_CONTENT_DISK_FULL;
		}
	}
	{
		unsigned long long kept = 0;
		int kept_files = 0, kept_chunks = 0, chunk;
		char what[48];

		for (index = 0; index < download->manifest.file_count; index++)
		{
			const struct sc_file *file = &download->manifest.files[index];
			long long file_kept;

			if (!file_path(download, file, path, sizeof(path)) || !make_parents(path))
			{
				snprintf(why, why_size, "a folder could not be made");
				return STEAM_CONTENT_FAILED;
			}
			if (file->flags & SC_FILE_DIRECTORY)
			{
				if (make_folder(path) != 0 && errno != EEXIST)
				{
					snprintf(why, why_size, "a folder could not be made");
					return STEAM_CONTENT_FAILED;
				}
				continue;
			}
			/* (a title's depot: a file already whole in the install folder
			left there, none of its chunks fetched) */
			if (download->in_install && download->in_install[index])
			{
				kept += file->size;
				kept_files++;
				continue;
			}
			/* (what a stopped download or the installed copy has: each chunk
			that is already there whole kept, the rest fetched) */
			file_kept = file_resume(path, &download->manifest, file, index, download->chunk_file);
			if (file_kept < 0)
			{
				snprintf(why, why_size, "a file could not be made");
				return STEAM_CONTENT_FAILED;
			}
			kept += (unsigned long long)file_kept;
			if ((unsigned long long)file_kept == file->size)
				kept_files++;
			for (chunk = 0; chunk < file->chunk_count; chunk++)
				kept_chunks += download->chunk_file[file->first_chunk + chunk] < 0;
			progress_set(download->id, STEAM_CONTENT_ITEM_DOWNLOADING, 0, kept, download->manifest.total);
		}
		download->done = kept;
		sc_log("Steam: %s: %d files, %d chunks, %llu bytes; %d files already whole, %d chunks (%llu bytes) kept",
			download_what(download, what, sizeof(what)), download->manifest.file_count, download->manifest.chunk_count,
			(unsigned long long)download->manifest.total, kept_files, kept_chunks, kept);
		progress_set(download->id, STEAM_CONTENT_ITEM_DOWNLOADING, 0, download->done, download->manifest.total);
	}
	for (index = 0; index < STEAM_CONTENT_WORKERS; index++)
	{
		fetchers[index].download = download;
		fetchers[index].number = index;
		pthread_mutex_lock(&download->lock);
		download->running++;
		pthread_mutex_unlock(&download->lock);
		if (pthread_create(&threads[index], NULL, fetch_thread, &fetchers[index]) == 0)
			started++;
		else
		{
			pthread_mutex_lock(&download->lock);
			download->running--;
			pthread_mutex_unlock(&download->lock);
			break;
		}
	}
	if (!started)
		return STEAM_CONTENT_FAILED;
	/* (meanwhile the kept CM connection's heartbeats sent, so the next item
	uses it with no logon of its own) */
	for (;;)
	{
		int running;

		pthread_mutex_lock(&download->lock);
		running = download->running;
		pthread_mutex_unlock(&download->lock);
		if (!running)
			break;
		if (download->on_worker && session_open)
			session_pump(100);
		else
			sleep_milliseconds(20);
	}
	for (index = 0; index < started; index++)
		pthread_join(threads[index], NULL);
	if (client.cancel_current || client.stop)
		return STEAM_CONTENT_CANCELLED;
	if (download->failed)
	{
		snprintf(why, why_size, "%s", download->why);
		return download->error;
	}
	/* every file checked whole */
	for (index = 0; index < download->manifest.file_count; index++)
	{
		const struct sc_file *file = &download->manifest.files[index];

		if ((file->flags & SC_FILE_DIRECTORY) || (download->in_install && download->in_install[index]))
			continue;
		if (!file_path(download, file, path, sizeof(path)) || !file_whole(path, file))
		{
			/* (not kept for the next try: it starts that file again) */
			if (file_path(download, file, path, sizeof(path)))
				remove_file(path);
			snprintf(why, why_size, "a file's SHA-1 is wrong after the download");
			return STEAM_CONTENT_FAILED;
		}
	}
	/* (a title's depot: each new file moved into the install folder, over
	an older copy; nothing else there touched. What is left here, its
	folders, deleted) */
	if (download->depot.depot)
	{
		struct sc_manifest none;
		char installed[STEAM_CONTENT_PATH_SIZE + SC_MAXIMUM_NAME + 64];

		for (index = 0; index < download->manifest.file_count; index++)
		{
			const struct sc_file *file = &download->manifest.files[index];

			if ((file->flags & SC_FILE_DIRECTORY) || download->in_install[index])
				continue;
			if (!file_path(download, file, path, sizeof(path)) || !install_path(download, file, installed,
				sizeof(installed)) || !make_parents(installed))
			{
				snprintf(why, why_size, "a file could not be moved to the install folder");
				return STEAM_CONTENT_FAILED;
			}
			remove_file(installed);
			if (rename(path, installed) != 0)
			{
				snprintf(why, why_size, "a file could not be moved to the install folder");
				return STEAM_CONTENT_FAILED;
			}
		}
		memset(&none, 0, sizeof(none));
		sc_prune(download->folder, "", &none, 0);
		/* (and the downloading folders above it, once empty: another
		depot's part, or Steam's own, keeps them) */
		{
			char folder[sizeof(download->folder)];
			char *slash;
			int up;

			snprintf(folder, sizeof(folder), "%s", download->folder);
			for (up = 0; up < 3; up++)
			{
#ifdef _WIN32
				if (_rmdir(folder) != 0)
#else
				if (rmdir(folder) != 0)
#endif
					break;
				slash = strrchr(folder, '/');
				if (!slash)
					break;
				*slash = 0;
			}
		}
		return STEAM_CONTENT_OK;
	}
	/* (an update: what the item no longer has deleted) */
	sc_prune(download->folder, "", &download->manifest, 0);
	/* (whole: moved to its content folder, where the game reads it) */
	if (!make_parents(download->final_folder) || is_link(download->final_folder) ||
		rename(download->folder, download->final_folder) != 0)
	{
		snprintf(why, why_size, "the item could not be moved to its folder");
		return STEAM_CONTENT_FAILED;
	}
	return STEAM_CONTENT_OK;
}

/* the queue's next item taken: its id (0 none), depot and library (the lock held) */
static unsigned long long queue_take(struct depot_want *depot, char *library, size_t size)
{
	int index;

	for (index = 0; index < client.count; index++)
	{
		if (client.items[index].queued)
		{
			client.items[index].queued = 0;
			*depot = client.items[index].depot;
			snprintf(library, size, "%s", client.items[index].library);
			return client.items[index].id;
		}
	}
	return 0;
}

/* whether an item is queued (the lock held) */
static int queue_has(void)
{
	int index;

	for (index = 0; index < client.count; index++)
	{
		if (client.items[index].queued)
			return 1;
	}
	return 0;
}

/* the downloads, one after another, on one logon: its connection kept
from item to item (and a little while after the last, for the next one
asked), logged on again only when Steam has ended it. After a refused
logon, the items still queued fail at once, with no logon of their own */
static void *worker_thread(void *context)
{
	long long idle_since = sc_milliseconds();

	(void)context;
	for (;;)
	{
		struct download *download;
		char library[STEAM_CONTENT_PATH_SIZE], why[256] = "";
		unsigned long long id = 0;
		struct depot_want depot;
		int result, resting;

		pthread_mutex_lock(&client_lock);
		if (!client.stop)
			id = queue_take(&depot, library, sizeof(library));
		if (!id)
		{
			int linger = !client.stop && !client.session_drop && session_open &&
				sc_milliseconds() - idle_since < sc_session_linger;

			pthread_mutex_unlock(&client_lock);
			if (linger)
			{
				session_pump(100);
				continue;
			}
			/* (closed before the worker is done: a new one makes its own) */
			session_close();
			pthread_mutex_lock(&client_lock);
			if (!client.stop && queue_has())
			{
				/* (one asked meanwhile: taken at the top) */
				pthread_mutex_unlock(&client_lock);
				continue;
			}
			client.worker_running = 0;
			pthread_mutex_unlock(&client_lock);
			return NULL;
		}
		client.current = id;
		client.cancel_current = 0;
		resting = logon_resting();
		result = client.logon_rest_error;
		pthread_mutex_unlock(&client_lock);
		progress_set(id, STEAM_CONTENT_ITEM_DOWNLOADING, 0, 0, 0);
		download = NULL;
		if (resting && !session_open)
		{
			/* (no logon while Steam's rest lasts: the item fails, the next ones too) */
			snprintf(why, sizeof(why), "Steam refused the last logon; the next one in %d min", resting);
			if (depot.depot)
				sc_log("Steam: depot %u: %s (%s)", depot.depot, steam_content_error_text(result), why);
			else
				sc_log("Steam: item %llu: %s (%s)", id, steam_content_error_text(result), why);
		}
		else if (!(download = (struct download *)calloc(1, sizeof(*download))))
			result = STEAM_CONTENT_FAILED;
		else
		{
			long long start = sc_milliseconds();
			char what[48];

			download->id = id;
			download->depot = depot;
			download->on_worker = 1;
			pthread_mutex_init(&download->lock, NULL);
			download_what(download, what, sizeof(what));
			sc_log("Steam: %s: download started", what);
			result = download_item(download, library, why, sizeof(why));
			if (result == STEAM_CONTENT_OK)
				sc_log("Steam: %s: installed (%llu bytes, %lld s)", what,
					(unsigned long long)download->manifest.total, (sc_milliseconds() - start) / 1000);
			else
				sc_log("Steam: %s: %s%s%s%s", what, steam_content_error_text(result), why[0] ? " (" : "", why,
					why[0] ? ")" : "");
		}
		pthread_mutex_lock(&client_lock);
		{
			struct item *item = item_find(id);

			if (item)
			{
				item->progress.retrying = 0;
				item->progress.state = result == STEAM_CONTENT_OK ? STEAM_CONTENT_ITEM_INSTALLED :
					result == STEAM_CONTENT_CANCELLED ? STEAM_CONTENT_ITEM_NONE : STEAM_CONTENT_ITEM_FAILED;
				item->progress.error = result;
				if (download && result == STEAM_CONTENT_OK)
					item->progress.done = item->progress.total = download->manifest.total;
				/* (a check: what is already in place) */
				if (download && result == STEAM_CONTENT_OK && depot.check)
					item->progress.done = download->check_have;
			}
			if (result == STEAM_CONTENT_SIGN_IN)
				client.linked = 0;
			client.current = 0;
		}
		pthread_mutex_unlock(&client_lock);
		idle_since = sc_milliseconds();
		if (download)
		{
			sc_manifest_free(&download->manifest);
			free(download->in_install);
			free(download->chunk_file);
			pthread_mutex_destroy(&download->lock);
			free(download);
		}
	}
}

static int fetch(unsigned long long id, const struct depot_want *depot, const char *library,
	const unsigned char key[32], const char *const *hosts, int host_count, int tls, const struct sc_manifest *manifest,
	char *why, size_t why_size);
static int depot_want_make(struct depot_want *want, unsigned depot, const char *const *parts, int part_count,
	const char *install);

int sc_fetch_depot(unsigned depot, const char *const *parts, int part_count, const char *install,
	const char *library, const unsigned char key[32], const char *const *hosts, int host_count, int tls,
	struct sc_manifest *manifest, char *why, size_t why_size)
{
	struct depot_want want;

	if (!depot_want_make(&want, depot, parts, part_count, install))
		return STEAM_CONTENT_FAILED;
	sc_manifest_keep(manifest, want.parts, want.part_count);
	return fetch(STEAM_CONTENT_DEPOT_ID(depot), &want, library, key, hosts, host_count, tls, manifest, why, why_size);
}

static int depot_place_make(struct depot_want *want, unsigned depot, const struct steam_content_place *place);

int sc_fetch_depot_placed(unsigned depot, const struct steam_content_place *place, const char *library,
	const unsigned char key[32], const char *const *hosts, int host_count, int tls, struct sc_manifest *manifest,
	char *why, size_t why_size)
{
	struct depot_want want;

	if (!depot_place_make(&want, depot, place))
		return STEAM_CONTENT_FAILED;
	manifest_keep_wanted(manifest, &want);
	return fetch(STEAM_CONTENT_DEPOT_ID(depot), &want, library, key, hosts, host_count, tls, manifest, why, why_size);
}

int sc_fetch_content(unsigned long long id, const char *library, const unsigned char key[32],
	const char *const *hosts, int host_count, int tls, const struct sc_manifest *manifest, char *why, size_t why_size)
{
	return fetch(id, NULL, library, key, hosts, host_count, tls, manifest, why, why_size);
}

static int fetch(unsigned long long id, const struct depot_want *depot, const char *library,
	const unsigned char key[32], const char *const *hosts, int host_count, int tls, const struct sc_manifest *manifest,
	char *why, size_t why_size)
{
	struct download *download = (struct download *)calloc(1, sizeof(*download));
	int result, index;

	if (!download)
		return STEAM_CONTENT_FAILED;
	download->id = id;
	if (depot)
		download->depot = *depot;
	pthread_mutex_init(&download->lock, NULL);
	memcpy(download->key, key, 32);
	for (index = 0; index < host_count && index < MAXIMUM_SERVERS; index++)
	{
		snprintf(download->servers[index].host, sizeof(download->servers[index].host), "%s", hosts[index]);
		download->servers[index].tls = tls;
	}
	download->server_count = index;
	download->manifest = *manifest;
	/* (its progress kept, as a GET's: steam_content_progress) */
	pthread_mutex_lock(&client_lock);
	if (!item_find(id) && client.count < MAXIMUM_ITEMS)
	{
		memset(&client.items[client.count], 0, sizeof(client.items[0]));
		client.items[client.count++].id = id;
	}
	pthread_mutex_unlock(&client_lock);
	if (!download_folders(download, library))
		result = STEAM_CONTENT_FAILED;
	else
		result = download_content(download, why, why_size);
	free(download->in_install);
	free(download->chunk_file);
	pthread_mutex_destroy(&download->lock);
	free(download);
	return result;
}

/* ---------- the interface */

void steam_content_init(const struct steam_content_host *host)
{
	struct sign_in sign_in;

	pthread_mutex_lock(&client_lock);
	sc_host = *host;
	client.initialised = 1;
	client.linked = sign_in_read(&sign_in);
	snprintf(client.persona, sizeof(client.persona), "%s", client.linked ? sign_in.persona : "");
	memset(&sign_in, 0, sizeof(sign_in));
	pthread_mutex_unlock(&client_lock);
}

int steam_content_linked(char *persona, int size)
{
	int linked;

	pthread_mutex_lock(&client_lock);
	linked = client.linked;
	if (persona && size > 0)
		snprintf(persona, (size_t)size, "%s", linked ? client.persona : "");
	pthread_mutex_unlock(&client_lock);
	return linked;
}

/* a sign-in's thread started, the one before it ended */
static void sign_in_start(void *(*thread_main)(void *), const char *account, const char *password)
{
	pthread_t thread;
	int generation;

	pthread_mutex_lock(&client_lock);
	/* (a running one told to stop: its results are no longer taken) */
	client.qr_cancel = 1;
	generation = ++client.qr_generation;
	client.qr_state = STEAM_CONTENT_QR_STARTING;
	client.qr_error = STEAM_CONTENT_OK;
	client.qr_text[0] = 0;
	client.code_kind = STEAM_CONTENT_CODE_NONE;
	mbedtls_platform_zeroize(client.code, sizeof(client.code));
	pthread_mutex_unlock(&client_lock);
	/* (the old thread sees the cancel within a quarter second) */
	{
		long long end = sc_milliseconds() + 2000;
		int running = 1;

		while (running && sc_milliseconds() < end)
		{
			pthread_mutex_lock(&client_lock);
			running = client.qr_running;
			pthread_mutex_unlock(&client_lock);
			if (running)
				sleep_milliseconds(20);
		}
	}
	pthread_mutex_lock(&client_lock);
	client.qr_cancel = 0;
	client.qr_running = 1;
	snprintf(client.password_account, sizeof(client.password_account), "%s", account ? account : "");
	snprintf(client.password, sizeof(client.password), "%s", password ? password : "");
	pthread_mutex_unlock(&client_lock);
	if (pthread_create(&thread, NULL, thread_main, (void *)(intptr_t)generation) == 0)
		pthread_detach(thread);
	else
	{
		pthread_mutex_lock(&client_lock);
		mbedtls_platform_zeroize(client.password, sizeof(client.password));
		client.qr_running = 0;
		client.qr_state = STEAM_CONTENT_QR_FAILED;
		client.qr_error = STEAM_CONTENT_FAILED;
		pthread_mutex_unlock(&client_lock);
	}
}

void steam_content_sign_in_qr(void)
{
	sign_in_start(qr_thread, NULL, NULL);
}

void steam_content_sign_in_password(const char *account, const char *password)
{
	if (!account || !account[0] || !password || !password[0] || strlen(account) >= sizeof(client.password_account) ||
		strlen(password) >= sizeof(client.password))
	{
		pthread_mutex_lock(&client_lock);
		client.qr_generation++;
		client.qr_state = STEAM_CONTENT_QR_FAILED;
		client.qr_error = STEAM_CONTENT_WRONG_PASSWORD;
		pthread_mutex_unlock(&client_lock);
		return;
	}
	sc_log("Steam: a sign-in with a password started");
	sign_in_start(password_thread, account, password);
}

int steam_content_sign_in_code_kind(void)
{
	int kind;

	pthread_mutex_lock(&client_lock);
	kind = client.qr_state == STEAM_CONTENT_QR_CODE ? client.code_kind : STEAM_CONTENT_CODE_NONE;
	pthread_mutex_unlock(&client_lock);
	return kind;
}

void steam_content_sign_in_code(const char *code)
{
	char clean[sizeof(client.code)];
	size_t length = 0;

	/* (Steam Guard's codes: letters and digits, five of them; spaces dropped) */
	for (; code && *code && length < sizeof(clean) - 1; code++)
	{
		if ((*code >= '0' && *code <= '9') || (*code >= 'A' && *code <= 'Z') || (*code >= 'a' && *code <= 'z'))
			clean[length++] = (char)(*code >= 'a' && *code <= 'z' ? *code - 32 : *code);
	}
	clean[length] = 0;
	pthread_mutex_lock(&client_lock);
	if (client.qr_state == STEAM_CONTENT_QR_CODE && length)
	{
		snprintf(client.code, sizeof(client.code), "%s", clean);
		client.qr_error = STEAM_CONTENT_OK;
	}
	pthread_mutex_unlock(&client_lock);
	mbedtls_platform_zeroize(clean, sizeof(clean));
}

int steam_content_sign_in_poll(char *qr_text, int size, int *error)
{
	int state;

	pthread_mutex_lock(&client_lock);
	state = client.qr_state;
	if (qr_text && size > 0)
		snprintf(qr_text, (size_t)size, "%s", state == STEAM_CONTENT_QR_WAITING || state == STEAM_CONTENT_QR_SCANNED ?
			client.qr_text : "");
	if (error)
		*error = client.qr_error;
	pthread_mutex_unlock(&client_lock);
	return state;
}

void steam_content_sign_in_cancel(void)
{
	pthread_mutex_lock(&client_lock);
	client.qr_cancel = 1;
	client.qr_generation++;
	client.qr_state = STEAM_CONTENT_QR_IDLE;
	client.qr_text[0] = 0;
	client.code_kind = STEAM_CONTENT_CODE_NONE;
	mbedtls_platform_zeroize(client.code, sizeof(client.code));
	mbedtls_platform_zeroize(client.password, sizeof(client.password));
	pthread_mutex_unlock(&client_lock);
}

static int get(unsigned long long id, const char *library, const struct depot_want *depot)
{
	struct item *item;
	pthread_t thread;
	int start = 0;

	if (!id || !library || !library[0] || strlen(library) >= STEAM_CONTENT_PATH_SIZE)
		return 0;
	pthread_mutex_lock(&client_lock);
	if (!client.linked)
	{
		pthread_mutex_unlock(&client_lock);
		return 0;
	}
	item = item_find(id);
	if (!item)
	{
		if (client.count >= MAXIMUM_ITEMS)
		{
			/* (a finished one's place taken) */
			int index;

			for (index = 0; index < client.count; index++)
			{
				if (!client.items[index].queued && client.items[index].id != client.current)
				{
					item = &client.items[index];
					break;
				}
			}
			if (!item)
			{
				pthread_mutex_unlock(&client_lock);
				return 0;
			}
		}
		else
			item = &client.items[client.count++];
		memset(item, 0, sizeof(*item));
		item->id = id;
	}
	/* (asked again while its stop is still under way: queued, to go on once it has stopped) */
	if (client.current != id || client.cancel_current)
	{
		snprintf(item->library, sizeof(item->library), "%s", library);
		if (depot)
			item->depot = *depot;
		else
			memset(&item->depot, 0, sizeof(item->depot));
		item->queued = 1;
		item->progress.state = STEAM_CONTENT_ITEM_QUEUED;
		item->progress.retrying = 0;
		item->progress.error = STEAM_CONTENT_OK;
	}
	if (!client.worker_running)
	{
		client.worker_running = 1;
		client.stop = 0;
		start = 1;
	}
	pthread_mutex_unlock(&client_lock);
	if (start)
	{
		if (pthread_create(&thread, NULL, worker_thread, NULL) == 0)
			pthread_detach(thread);
		else
		{
			pthread_mutex_lock(&client_lock);
			client.worker_running = 0;
			item->progress.state = STEAM_CONTENT_ITEM_FAILED;
			item->progress.error = STEAM_CONTENT_FAILED;
			item->queued = 0;
			pthread_mutex_unlock(&client_lock);
			return 0;
		}
	}
	return 1;
}

int steam_content_get_item(unsigned long long id, const char *library)
{
	/* (never a depot's id: those are steam_content_get_depot's) */
	if (id & STEAM_CONTENT_DEPOT_BIT)
		return 0;
	return get(id, library, NULL);
}

/* a depot's wish from its parts and install folder: 0 when one is too long or unsafe */
static int depot_want_make(struct depot_want *want, unsigned depot, const char *const *parts, int part_count,
	const char *install)
{
	int index;

	memset(want, 0, sizeof(*want));
	if (!depot || !install || !install[0] || strlen(install) >= sizeof(want->install) || strchr(install, '/') ||
		strchr(install, '\\') || !strcmp(install, ".") || !strcmp(install, "..") || part_count < 0 ||
		part_count > STEAM_CONTENT_MAXIMUM_PARTS)
	{
		return 0;
	}
	want->depot = depot;
	snprintf(want->install, sizeof(want->install), "%s", install);
	for (index = 0; index < part_count; index++)
	{
		if (!parts[index] || !parts[index][0] || strlen(parts[index]) >= STEAM_CONTENT_PART_SIZE ||
			strstr(parts[index], ".."))
			return 0;
		snprintf(want->parts[index], sizeof(want->parts[0]), "%s", parts[index]);
	}
	want->part_count = part_count;
	return 1;
}

int steam_content_get_depot(unsigned depot, const char *const *parts, int part_count, const char *library,
	const char *install)
{
	struct depot_want want;

	if (!depot_want_make(&want, depot, parts, part_count, install))
		return 0;
	return get(STEAM_CONTENT_DEPOT_ID(depot), library, &want);
}

/* a placed depot's wish: 0 when a part or target is bad (a target is a
whole path, with no ".." and no link checked here: install_path checks) */
static int depot_place_make(struct depot_want *want, unsigned depot, const struct steam_content_place *place)
{
	int index;

	if (!place || !place->parts || !place->targets || place->count <= 0 ||
		!depot_want_make(want, depot, place->parts, place->count, "placed"))
	{
		return 0;
	}
	for (index = 0; index < place->count; index++)
	{
		const char *target = place->targets[index];
		size_t length = strlen(want->parts[index]);

		if (!length || want->parts[index][length - 1] != '/' || !target || target[0] != '/' ||
			strlen(target) >= sizeof(want->targets[0]) || strstr(target, "/../") ||
			(strlen(target) >= 3 && !strcmp(target + strlen(target) - 3, "/..")))
		{
			return 0;
		}
		snprintf(want->targets[index], sizeof(want->targets[0]), "%s", target);
	}
	want->placed = 1;
	want->keep = place->keep;
	return 1;
}

int steam_content_get_depot_placed(unsigned depot, const struct steam_content_place *place, const char *library)
{
	struct depot_want want;

	if (!depot_place_make(&want, depot, place))
		return 0;
	return get(STEAM_CONTENT_DEPOT_ID(depot), library, &want);
}

int steam_content_check_depot(unsigned depot, const struct steam_content_place *place, const char *library)
{
	struct depot_want want;

	if (!depot_place_make(&want, depot, place))
		return 0;
	want.check = 1;
	return get(STEAM_CONTENT_CHECK_ID(depot), library, &want);
}

int steam_content_logon_rest(void)
{
	int minutes;

	pthread_mutex_lock(&client_lock);
	minutes = logon_resting();
	pthread_mutex_unlock(&client_lock);
	return minutes;
}

int steam_content_progress(unsigned long long id, struct steam_content_progress *progress)
{
	struct item *item;

	memset(progress, 0, sizeof(*progress));
	pthread_mutex_lock(&client_lock);
	item = item_find(id);
	if (item)
		*progress = item->progress;
	pthread_mutex_unlock(&client_lock);
	return item != NULL;
}

void steam_content_cancel(unsigned long long id)
{
	struct item *item;

	pthread_mutex_lock(&client_lock);
	item = item_find(id);
	if (item)
	{
		if (item->queued)
		{
			item->queued = 0;
			item->progress.state = STEAM_CONTENT_ITEM_NONE;
		}
		if (client.current == id)
			client.cancel_current = 1;
	}
	pthread_mutex_unlock(&client_lock);
}

/* the refresh token revoked at Steam (Authentication.RevokeToken, permanent), on a thread of its own */
static void *revoke_thread(void *context)
{
	struct sign_in *sign_in = (struct sign_in *)context;
	volatile int never = 0;
	struct sc_cm cm;
	unsigned char body[2304], *response;
	struct pb_writer writer;
	size_t length;
	int eresult = 0;

	if (sc_cm_connect(&cm, &never) == STEAM_CONTENT_OK)
	{
		if (sc_cm_logon(&cm, sign_in->account, sign_in->token, sign_in->login_id) == SC_RESULT_OK)
		{
			pb_writer_init(&writer, body, sizeof(body));
			pb_put_string(&writer, 1, sign_in->token);
			pb_put_varint(&writer, 2, 1);
			if (!writer.failed && sc_cm_call(&cm, "Authentication.RevokeToken#1", body, writer.length, 1, &response,
				&length, &eresult))
			{
				free(response);
			}
			memset(body, 0, sizeof(body));
		}
		sc_cm_close(&cm);
	}
	if (eresult == SC_RESULT_OK)
		sc_log("Steam: the link was revoked at Steam");
	else
		sc_log("Steam: the link could not be revoked at Steam (EResult %d); it is deleted here, and Steam lets it "
			"lapse unused", eresult);
	memset(sign_in, 0, sizeof(*sign_in));
	free(sign_in);
	pthread_mutex_lock(&client_lock);
	client.revoking = 0;
	pthread_mutex_unlock(&client_lock);
	return NULL;
}

int steam_content_store_secure(void)
{
	int secure;

	pthread_mutex_lock(&client_lock);
	secure = !client.linked || client.token_in_store;
	pthread_mutex_unlock(&client_lock);
	return secure;
}

void steam_content_sign_out(void)
{
	char path[STEAM_CONTENT_PATH_SIZE + 32];
	int index;
	struct sign_in *old = (struct sign_in *)calloc(1, sizeof(*old));
	pthread_t thread;

	steam_content_sign_in_cancel();
	pthread_mutex_lock(&client_lock);
	for (index = 0; index < client.count; index++)
	{
		if (client.items[index].queued)
		{
			client.items[index].queued = 0;
			client.items[index].progress.state = STEAM_CONTENT_ITEM_NONE;
		}
	}
	client.cancel_current = 1;
	client.linked = 0;
	client.persona[0] = 0;
	/* (the worker's kept connection closed; the renewal's access token forgotten) */
	client.session_drop = 1;
	client.token_worked = 0;
	client.renewed_at = 0;
	memset(client.access_token, 0, sizeof(client.access_token));
	if (old && !sign_in_read(old))
	{
		free(old);
		old = NULL;
	}
	/* (the store's entry only when this sign-in is there: a sign-in kept in
	its file alone - a test tool's, file_only - leaves the store's, which
	may be another program's sign-in to the same account) */
	if (old && old->account[0] && old->in_store)
		sc_secret_delete(old->account);
	if (sign_in_path(path, sizeof(path)))
		remove_file(path);
	pthread_mutex_unlock(&client_lock);
	/* (Steam told to forget the token too: the copy goes with the thread) */
	pthread_mutex_lock(&client_lock);
	client.revoking = old && old->token[0];
	pthread_mutex_unlock(&client_lock);
	if (old && old->token[0] && pthread_create(&thread, NULL, revoke_thread, old) == 0)
		pthread_detach(thread);
	else if (old)
	{
		pthread_mutex_lock(&client_lock);
		client.revoking = 0;
		pthread_mutex_unlock(&client_lock);
		memset(old, 0, sizeof(*old));
		free(old);
	}
	sc_log("Steam: signed out (the sign-in deleted)");
}

void steam_content_shutdown(void)
{
	/* (an unlink's revoke given its time: it is the player's ask of Steam) */
	long long end = sc_milliseconds() + 15000;
	int running = 1;

	pthread_mutex_lock(&client_lock);
	client.stop = 1;
	client.cancel_current = 1;
	client.qr_cancel = 1;
	pthread_mutex_unlock(&client_lock);
	while (running && sc_milliseconds() < end)
	{
		pthread_mutex_lock(&client_lock);
		running = client.worker_running || client.qr_running || client.revoking;
		pthread_mutex_unlock(&client_lock);
		if (running)
			sleep_milliseconds(20);
	}
}
#endif /* HALO_MCC */
