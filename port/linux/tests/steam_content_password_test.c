/*
STEAM_CONTENT_PASSWORD_TEST.C

The Steam content client's sign-in with an account name and password
(steam_content_sign_in_password) against a stand-in for Steam's
Authentication service made here (sc_cm_ops): the password encrypted with
the service's own RSA key (made here, so the stand-in decrypts and checks
it), Steam Guard's code from the app or by email, a wrong code asked
again, a refused password and Steam's "too many" (tools/test_steam_content.py
runs it). Never a real account: the name and password are made up.

	steam_content_password_test <data folder> <mode>
		mode: app, email, none, approve, wrong-password, too-many, code-too-many.
		Prints "state <the end>", "error <the player's word>",
		"seen <the states and words on the way>", "password <ok|bad|none>",
		"codes <each code and its type>", "linked <0|1>" and "stored <token>",
		and writes everything logged to <data folder>/log.txt (the test
		then reads the folder for the password)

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

#include "mbedtls/base64.h"
#include "mbedtls/rsa.h"
#include "psa/crypto.h"

/* (made up, never anyone's: the test looks for it in the log and the files) */
#define PASSWORD "Made-Up-Pass-7731"
#define ACCOUNT "tester"
#define TOKEN "refresh-from-password"
#define STEAMID 76561197960287930ull

static FILE *log_file;

static void log_line(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	if (log_file)
	{
		vfprintf(log_file, format, arguments);
		fputc('\n', log_file);
		fflush(log_file);
	}
	va_end(arguments);
}

static struct
{
	pthread_mutex_t lock;
	const char *mode;
	mbedtls_rsa_context rsa;
	char modulus[600], exponent[16];
	/* the password as the stand-in decrypted it, the encryption's timestamp seen */
	char password[64];
	int password_seen, timestamp_ok;
	/* Steam Guard: a code taken; the codes sent ("ABCDE/3 ...") */
	int code_taken;
	char codes[128];
	int polls;
} fake = { PTHREAD_MUTEX_INITIALIZER, "app" };

static int mode_is(const char *mode)
{
	return !strcmp(fake.mode, mode);
}

static int random_bytes(void *context, unsigned char *out, size_t length)
{
	(void)context;
	return psa_generate_random(out, length) == PSA_SUCCESS ? 0 : -1;
}

static int fake_connect(struct sc_cm *cm, const volatile int *cancel)
{
	memset(cm, 0, sizeof(*cm));
	cm->cancel = cancel;
	cm->connection = (struct sc_connection *)&fake;
	return STEAM_CONTENT_OK;
}

static int fake_logon(struct sc_cm *cm, const char *account, const char *refresh_token, uint32_t login_id)
{
	if (strcmp(account, ACCOUNT) || strcmp(refresh_token, TOKEN) || !login_id)
		return SC_RESULT_FAIL;
	cm->steamid = STEAMID;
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

static void fake_close(struct sc_cm *cm)
{
	cm->connection = NULL;
}

static int fake_depot_key(struct sc_cm *cm, uint32_t depot, uint32_t app, unsigned char out[32])
{
	(void)cm; (void)depot; (void)app; (void)out;
	return SC_RESULT_FAIL;
}

static int fake_depot_manifest(struct sc_cm *cm, uint32_t app, uint32_t depot, const char *branch,
	uint64_t *manifest, char *why, size_t why_size)
{
	(void)cm; (void)app; (void)depot; (void)branch; (void)manifest; (void)why; (void)why_size;
	return STEAM_CONTENT_FAILED;
}

/* (BeginAuthSessionViaCredentials' encrypted_password decrypted with the key's private half) */
static void check_password(const void *body, size_t length)
{
	char text[1400];
	unsigned char cipher[1024], plain[256];
	size_t cipher_length = 0, plain_length = 0;

	if (!pb_get_string(body, length, 3, text, sizeof(text)) ||
		mbedtls_base64_decode(cipher, sizeof(cipher), &cipher_length, (const unsigned char *)text, strlen(text)) ||
		cipher_length != mbedtls_rsa_get_len(&fake.rsa) ||
		mbedtls_rsa_pkcs1_decrypt(&fake.rsa, random_bytes, NULL, &plain_length, cipher, plain, sizeof(plain) - 1))
	{
		fake.password_seen = -1;
		return;
	}
	plain[plain_length] = 0;
	snprintf(fake.password, sizeof(fake.password), "%s", (char *)plain);
	fake.password_seen = 1;
	fake.timestamp_ok = pb_get_number(body, length, 4, 0) == 1234567ull;
}

static int fake_call(struct sc_cm *cm, const char *method, const void *body, size_t length, int authed,
	unsigned char **response, size_t *response_length, int *eresult)
{
	unsigned char buffer[1024], entry[64], request_id[4] = { 1, 2, 3, 4 };
	struct pb_writer writer, confirmation;
	float interval = 1.0f;
	uint32_t interval_raw;

	*response = NULL;
	*response_length = 0;
	*eresult = 0;
	if (!cm->connection)
		return 0;
	pb_writer_init(&writer, buffer, sizeof(buffer));
	*eresult = SC_RESULT_OK;
	pthread_mutex_lock(&fake.lock);
	if (!strcmp(method, "Authentication.GetPasswordRSAPublicKey#1") && !authed)
	{
		char account[64];

		if (!pb_get_string(body, length, 1, account, sizeof(account)) || strcmp(account, ACCOUNT))
			*eresult = SC_RESULT_INVALID_PASSWORD;
		pb_put_string(&writer, 1, fake.modulus);
		pb_put_string(&writer, 2, fake.exponent);
		pb_put_varint(&writer, 3, 1234567);
	}
	else if (!strcmp(method, "Authentication.BeginAuthSessionViaCredentials#1") && !authed)
	{
		check_password(body, length);
		if (mode_is("too-many"))
			*eresult = SC_RESULT_RATE_LIMIT;
		else if (mode_is("wrong-password") || fake.password_seen != 1 || strcmp(fake.password, PASSWORD))
			*eresult = SC_RESULT_INVALID_PASSWORD;
		pb_put_varint(&writer, 1, 4444);
		pb_put_bytes(&writer, 2, request_id, sizeof(request_id));
		memcpy(&interval_raw, &interval, sizeof(interval_raw));
		pb_put_fixed32(&writer, 3, interval_raw);
		/* (allowed_confirmations: the mode's kinds) */
		pb_writer_init(&confirmation, entry, sizeof(entry));
		pb_put_varint(&confirmation, 1, mode_is("email") ? 2 : mode_is("none") ? 1 : mode_is("approve") ? 4 : 3);
		pb_put_bytes(&writer, 4, confirmation.data, confirmation.length);
		if (mode_is("app") || mode_is("code-too-many"))
		{
			pb_writer_init(&confirmation, entry, sizeof(entry));
			pb_put_varint(&confirmation, 1, 4);
			pb_put_bytes(&writer, 4, confirmation.data, confirmation.length);
		}
		pb_put_varint(&writer, 5, STEAMID);
	}
	else if (!strcmp(method, "Authentication.UpdateAuthSessionWithSteamGuardCode#1") && !authed)
	{
		char code[16];
		uint64_t type = pb_get_number(body, length, 4, 0);

		pb_get_string(body, length, 3, code, sizeof(code));
		snprintf(fake.codes + strlen(fake.codes), sizeof(fake.codes) - strlen(fake.codes), "%s%s/%d",
			fake.codes[0] ? " " : "", code, (int)type);
		if (pb_get_number(body, length, 1, 0) != 4444 || pb_get_number(body, length, 2, 0) != STEAMID)
			*eresult = SC_RESULT_FAIL;
		else if (mode_is("code-too-many"))
			*eresult = SC_RESULT_RATE_LIMIT;
		else if (strcmp(code, "ABCDE") || type != (mode_is("email") ? 2u : 3u))
			*eresult = SC_RESULT_TWO_FACTOR_MISMATCH;
		else
			fake.code_taken = 1;
	}
	else if (!strcmp(method, "Authentication.PollAuthSessionStatus#1") && !authed)
	{
		fake.polls++;
		/* (the refresh token once Steam Guard is satisfied: a code taken,
		none needed, or an approval after a few polls) */
		if (fake.code_taken || mode_is("none") || (mode_is("approve") && fake.polls >= 2))
		{
			pb_put_string(&writer, 3, TOKEN);
			pb_put_string(&writer, 4, "access-from-password");
			pb_put_string(&writer, 6, ACCOUNT);
			pb_put_string(&writer, 7, "guard-data-never-kept");
		}
	}
	else if (!strcmp(method, "Authentication.GenerateAccessTokenForApp#1") && authed)
		pb_put_string(&writer, 1, "access-1");
	else
	{
		pthread_mutex_unlock(&fake.lock);
		*eresult = 0;
		return 0;
	}
	pthread_mutex_unlock(&fake.lock);
	*response = (unsigned char *)malloc(writer.length + 1);
	if (!*response)
		return 0;
	memcpy(*response, writer.data, writer.length);
	*response_length = writer.length;
	return 1;
}

static const char *state_word(int state)
{
	switch (state)
	{
	case STEAM_CONTENT_QR_IDLE: return "idle";
	case STEAM_CONTENT_QR_STARTING: return "starting";
	case STEAM_CONTENT_QR_WAITING: return "waiting";
	case STEAM_CONTENT_QR_SCANNED: return "approve";
	case STEAM_CONTENT_QR_DONE: return "done";
	case STEAM_CONTENT_QR_FAILED: return "failed";
	case STEAM_CONTENT_QR_CODE: return "code";
	default: return "?";
	}
}

int main(int argc, char **argv)
{
	struct steam_content_host host;
	char path[1024], line[2300], stored[256] = "", seen[512] = "", last[64] = "", password[64];
	FILE *file;
	int state = STEAM_CONTENT_QR_IDLE, error = 0, steps;
	mbedtls_mpi n, e;
	size_t written;

	if (argc != 3)
	{
		fprintf(stderr, "usage: %s <data folder> <mode>\n", argv[0]);
		return 2;
	}
	fake.mode = argv[2];
	if (psa_crypto_init() != PSA_SUCCESS)
		return 1;
	/* (the stand-in's own key, as Steam's: its modulus and exponent in hex) */
	mbedtls_rsa_init(&fake.rsa);
	mbedtls_mpi_init(&n);
	mbedtls_mpi_init(&e);
	if (mbedtls_rsa_gen_key(&fake.rsa, random_bytes, NULL, 2048, 65537) ||
		mbedtls_rsa_export(&fake.rsa, &n, NULL, NULL, NULL, &e) ||
		mbedtls_mpi_write_string(&n, 16, fake.modulus, sizeof(fake.modulus), &written) ||
		mbedtls_mpi_write_string(&e, 16, fake.exponent, sizeof(fake.exponent), &written))
	{
		fprintf(stderr, "no test key\n");
		return 1;
	}
	snprintf(path, sizeof(path), "%s/log.txt", argv[1]);
	log_file = fopen(path, "w");
	sc_cm_ops.connect = fake_connect;
	sc_cm_ops.logon = fake_logon;
	sc_cm_ops.receive = fake_receive;
	sc_cm_ops.call = fake_call;
	sc_cm_ops.depot_key = fake_depot_key;
	sc_cm_ops.depot_manifest = fake_depot_manifest;
	sc_cm_ops.close = fake_close;
	memset(&host, 0, sizeof(host));
	snprintf(host.data_folder, sizeof(host.data_folder), "%s", argv[1]);
	host.log = log_line;
	host.file_only = 1;
	steam_content_init(&host);
	/* (the caller's copy of the password, wiped as the Guide wipes its own) */
	snprintf(password, sizeof(password), "%s", PASSWORD);
	steam_content_sign_in_password(ACCOUNT, password);
	memset(password, 0, sizeof(password));
	for (steps = 0; steps < 3000; steps++)
	{
		char word[64];

		state = steam_content_sign_in_poll(NULL, 0, &error);
		snprintf(word, sizeof(word), "%s%s%s", state_word(state), error ? ":" : "", error ?
			steam_content_error_text(error) : "");
		if (strcmp(word, last))
		{
			snprintf(seen + strlen(seen), sizeof(seen) - strlen(seen), "%s%s", seen[0] ? " " : "", word);
			snprintf(last, sizeof(last), "%s", word);
		}
		if (state == STEAM_CONTENT_QR_DONE || state == STEAM_CONTENT_QR_FAILED)
			break;
		if (state == STEAM_CONTENT_QR_CODE)
		{
			int kind = steam_content_sign_in_code_kind();

			/* (a wrong code first, then the right one: as typed, small letters and a space) */
			pthread_mutex_lock(&fake.lock);
			if (!strchr(fake.codes, '/'))
				steam_content_sign_in_code(kind == STEAM_CONTENT_CODE_EMAIL ? "zzzzz" : "11111");
			else if (error == STEAM_CONTENT_WRONG_CODE && !fake.code_taken && !strstr(fake.codes, "ABCDE"))
				steam_content_sign_in_code("abc de");
			pthread_mutex_unlock(&fake.lock);
		}
		usleep(10000);
	}
	printf("state %s\n", state_word(state));
	printf("error %s\n", error ? steam_content_error_text(error) : "none");
	printf("seen %s\n", seen);
	printf("password %s\n", fake.password_seen == 1 ? (strcmp(fake.password, PASSWORD) ? "bad" : "ok") :
		fake.password_seen ? "bad" : "none");
	printf("timestamp %s\n", fake.timestamp_ok ? "ok" : "bad");
	printf("codes %s\n", fake.codes[0] ? fake.codes : "none");
	printf("linked %d\n", steam_content_linked(NULL, 0));
	steam_content_shutdown();
	snprintf(path, sizeof(path), "%s/steam_sign_in.txt", argv[1]);
	file = fopen(path, "r");
	while (file && fgets(line, sizeof(line), file))
	{
		if (!strncmp(line, "token=", 6))
			snprintf(stored, sizeof(stored), "%.*s", (int)strcspn(line + 6, "\r\n"), line + 6);
	}
	if (file)
		fclose(file);
	printf("stored %s\n", stored[0] ? stored : "none");
	if (log_file)
		fclose(log_file);
	mbedtls_mpi_free(&n);
	mbedtls_mpi_free(&e);
	mbedtls_rsa_free(&fake.rsa);
	return 0;
}
