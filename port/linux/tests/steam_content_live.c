/*
STEAM_CONTENT_LIVE.C

A hand-run check of the Steam content client (port/linux/src/steam_content)
against Steam itself, outside the game:

	steam_content_live <data folder> signin [qr text file]
	steam_content_live <data folder> get <item id>[,<item id>...] <library folder>
	steam_content_live <data folder> get @<file of item ids> <library folder>
	steam_content_live <data folder> status
	steam_content_live <data folder> signout
	steam_content_live <data folder> appinfo <depot>

appinfo logs on anonymously (no account) and prints MCC's public manifest
id for the depot, as a title download looks it up (sc_cm_depot_manifest).
get fetches the items one after another on one logon (SC_PACE_MS, default
1000, between them), and stops once Steam has refused the logon.
signin draws the QR in the terminal, prints its text (and writes it to the
file, to be drawn as an image) and waits up to five minutes for the scan.

The sign-in is kept in the data folder's file alone, never the system's
secret store, so the tool's signin and signout leave the game's sign-in as
it was. SC_LIVE_STORE=1 tries the store too (the macOS Keychain under the
tool's own service name, "Chupathingy Steam link (test tool)"; elsewhere
the store is the game's: use a test account). Built by
tools/test_steam_content.py --live.

SPDX-FileCopyrightText: Milenko x Horrible Dev
SPDX-License-Identifier: MIT
*/

#include "../src/steam_content/steam_content.h"
#include "../src/steam_content/sc_internal.h"
#include "qrcodegen.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void log_line(const char *format, ...)
{
	va_list arguments;

	va_start(arguments, format);
	fputs("[log] ", stdout);
	vprintf(format, arguments);
	fputc('\n', stdout);
	fflush(stdout);
	va_end(arguments);
}

/* the QR in the terminal, two rows a line (half blocks), dark on light
with its quiet zone */
static void draw_qr(const char *text)
{
	static uint8_t qr[qrcodegen_BUFFER_LEN_MAX], work[qrcodegen_BUFFER_LEN_MAX];
	int size, x, y;

	if (!qrcodegen_encodeText(text, work, qr, qrcodegen_Ecc_LOW, qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX,
		qrcodegen_Mask_AUTO, true))
	{
		printf("(the QR does not fit: draw the text below with qrencode -t ansiutf8)\n");
		return;
	}
	size = qrcodegen_getSize(qr);
	for (y = -2; y < size + 2; y += 2)
	{
		for (x = -2; x < size + 2; x++)
		{
			int top = x >= 0 && x < size && y >= 0 && y < size && qrcodegen_getModule(qr, x, y);
			int bottom = x >= 0 && x < size && y + 1 >= 0 && y + 1 < size && qrcodegen_getModule(qr, x, y + 1);

			/* (light is drawn, dark left as the background: a dark terminal's) */
			fputs(top ? bottom ? " " : "\xE2\x96\x84" : bottom ? "\xE2\x96\x80" : "\xE2\x96\x88", stdout);
		}
		fputc('\n', stdout);
	}
}

int main(int argc, char **argv)
{
	struct steam_content_host host;
	char persona[STEAM_CONTENT_PERSONA_SIZE];

	if (argc < 3)
	{
		fprintf(stderr, "usage: %s <data folder> signin|get|status|signout ...\n", argv[0]);
		return 2;
	}
	memset(&host, 0, sizeof(host));
	snprintf(host.data_folder, sizeof(host.data_folder), "%s", argv[1]);
	host.log = log_line;
	/* (never the game's sign-in: the file alone, unless SC_LIVE_STORE=1) */
	host.file_only = !(getenv("SC_LIVE_STORE") && !strcmp(getenv("SC_LIVE_STORE"), "1"));
	steam_content_init(&host);
	if (!strcmp(argv[2], "appinfo") && argc >= 4)
	{
		struct sc_cm cm;
		uint64_t manifest = 0;
		char why[192] = "";
		int result;

		memset(&cm, 0, sizeof(cm));
		if (sc_cm_connect(&cm, NULL) != STEAM_CONTENT_OK || sc_cm_logon_anonymous(&cm) != 1)
		{
			printf("FAILED: no anonymous logon\n");
			return 1;
		}
		result = sc_cm_depot_manifest(&cm, STEAM_CONTENT_APP, (uint32_t)strtoul(argv[3], NULL, 10), "public",
			&manifest, why, sizeof(why));
		sc_cm_close(&cm);
		printf("result %d manifest %llu %s\n", result, (unsigned long long)manifest, why);
		return result != STEAM_CONTENT_OK;
	}
	if (!strcmp(argv[2], "status"))
	{
		int linked = steam_content_linked(persona, sizeof(persona));

		printf("linked=%d persona=%s\n", linked, persona);
		return 0;
	}
	if (!strcmp(argv[2], "signout"))
	{
		steam_content_sign_out();
		/* (the revoke at Steam waited for) */
		steam_content_shutdown();
		return 0;
	}
	if (!strcmp(argv[2], "signin"))
	{
		char text[STEAM_CONTENT_QR_SIZE], shown[STEAM_CONTENT_QR_SIZE] = "";
		int state, error, scanned = 0;

		steam_content_sign_in_qr();
		for (;;)
		{
			state = steam_content_sign_in_poll(text, sizeof(text), &error);
			if ((state == STEAM_CONTENT_QR_WAITING || state == STEAM_CONTENT_QR_SCANNED) && strcmp(text, shown))
			{
				snprintf(shown, sizeof(shown), "%s", text);
				draw_qr(text);
				printf("QR %s\nSCAN THE QR\n", text);
				fflush(stdout);
				if (argc > 3)
				{
					FILE *file = fopen(argv[3], "w");

					if (file)
					{
						fputs(text, file);
						fclose(file);
					}
				}
			}
			if (state == STEAM_CONTENT_QR_SCANNED && !scanned)
			{
				scanned = 1;
				printf("scanned: approve on the phone\n");
				fflush(stdout);
			}
			if (state == STEAM_CONTENT_QR_DONE)
			{
				steam_content_linked(persona, sizeof(persona));
				printf("SIGNED IN (persona %s)\n", persona[0] ? "known" : "not given");
				return 0;
			}
			if (state == STEAM_CONTENT_QR_FAILED)
			{
				printf("FAILED: %s\n", steam_content_error_text(error));
				return 1;
			}
			usleep(200000);
		}
	}
	if (!strcmp(argv[2], "get") && argc >= 5)
	{
		static unsigned long long ids[4096];
		int count = 0, index, failed = 0, pace = getenv("SC_PACE_MS") ? atoi(getenv("SC_PACE_MS")) : 1000;

		if (argv[3][0] == '@')
		{
			FILE *file = fopen(argv[3] + 1, "r");
			unsigned long long id;

			if (!file)
			{
				printf("FAILED: no list %s\n", argv[3] + 1);
				return 1;
			}
			while (count < (int)(sizeof(ids) / sizeof(ids[0])) && fscanf(file, "%llu", &id) == 1)
				ids[count++] = id;
			fclose(file);
		}
		else
		{
			char *at = argv[3];

			while (*at && count < (int)(sizeof(ids) / sizeof(ids[0])))
			{
				ids[count++] = strtoull(at, &at, 10);
				while (*at == ',')
					at++;
			}
		}
		for (index = 0; index < count; index++)
		{
			unsigned long long id = ids[index];
			struct steam_content_progress progress;
			time_t last = 0;

			if (index && pace > 0)
				usleep((useconds_t)pace * 1000);
			if (!steam_content_get_item(id, argv[4]))
			{
				printf("%llu FAILED: not signed in, or a bad id\n", id);
				failed++;
				break;
			}
			for (;;)
			{
				steam_content_progress(id, &progress);
				if (time(NULL) != last)
				{
					last = time(NULL);
					printf("state %d: %llu / %llu\n", progress.state, progress.done, progress.total);
					fflush(stdout);
				}
				if (progress.state == STEAM_CONTENT_ITEM_INSTALLED || progress.state == STEAM_CONTENT_ITEM_FAILED)
					break;
				usleep(100000);
			}
			if (progress.state == STEAM_CONTENT_ITEM_INSTALLED)
				printf("%llu INSTALLED %llu bytes\n", id, progress.total);
			else
			{
				printf("%llu FAILED: %s\n", id, steam_content_error_text(progress.error));
				failed++;
			}
			fflush(stdout);
			/* (Steam refused the logon: the rest not tried, never a logon each) */
			if (steam_content_logon_rest())
			{
				printf("STOPPED: Steam refused the logon; the next one in %d min; %d items not tried\n",
					steam_content_logon_rest(), count - index - 1);
				break;
			}
		}
		/* (the logon's connection closed, logged off) */
		steam_content_shutdown();
		return failed ? 1 : 0;
	}
	fprintf(stderr, "unknown command\n");
	return 2;
}
