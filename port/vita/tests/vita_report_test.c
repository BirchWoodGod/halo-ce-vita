/*
VITA_REPORT_TEST.C

Save report's files (port/vita/host/vita_report_files.c) on the desktop:
what is taken out of a line, a log's end, the settings' lines, a dump's
size limit and the newest dump. It writes into the folder named, which
must be empty. Build and run:

	cc -Iport/vita/include port/vita/tests/vita_report_test.c \
		port/vita/host/vita_report_files.c -o build/vita_report_test && build/vita_report_test <folder>
*/

#include "vita_report.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <utime.h>

static int failures;

static void check(const char *name, int right)
{
	printf("%s: %s\n", right ? "ok" : "FAILED", name);
	failures += !right;
}

static const char *cleaned(const char *line)
{
	static char out[2 * VITA_REPORT_LINE_SIZE];
	int inside = 0;

	vita_report_clean_line(line, out, (int)sizeof(out), &inside);
	return out;
}

static void write_file(const char *path, const char *text)
{
	FILE *file = fopen(path, "wb");

	fputs(text, file);
	fclose(file);
}

static const char *read_file(const char *path)
{
	static char text[64 * 1024];
	FILE *file = fopen(path, "rb");
	size_t got = file ? fread(text, 1, sizeof(text) - 1, file) : 0;

	if (file)
		fclose(file);
	text[got] = 0;
	return text;
}

int main(int argc, char **argv)
{
	char from[512], to[512], name[128];
	long long bytes;
	long written;
	int index;
	FILE *file;

	if (argc < 2)
	{
		fprintf(stderr, "usage: vita_report_test <an empty folder>\n");
		return 2;
	}
	/* a line's secrets and addresses */
	check("a plain line is kept", !strcmp(cleaned("vita: free memory at start: user 30000 KB\n"),
		"vita: free memory at start: user 30000 KB\n"));
	check("a setting's token", !strcmp(cleaned("events_token = \"abc123\"\n"), "events_token = [removed]\n"));
	check("env.txt's password in the log", !strcmp(cleaned("vita: env.txt: HALO_NETWORK_TEST_PASSWORD=hunter2\n"),
		"vita: env.txt: HALO_NETWORK_TEST_PASSWORD= [removed]\n"));
	check("an invite", !strcmp(cleaned("Internet play: stashing invite for startup: 1234-5678\n"),
		"Internet play: stashing invite for startup: [removed]\n"));
	check("a word with no mark after it", !strcmp(cleaned("h2 menu: joining the join code ABCDEF\n"),
		"h2 menu: joining the join code [removed]\n"));
	check("capital letters", !strcmp(cleaned("Authorization: Bearer abc\n"), "Authorization: [removed]\n"));
	check("a public address", !strcmp(cleaned("joined 203.0.113.7:2302 at once\n"), "joined [address]:2302 at once\n"));
	check("a home network's address", !strcmp(cleaned("host 192.168.1.20 and 10.77.0.1, 127.0.0.1\n"),
		"host 192.168.1.20 and 10.77.0.1, 127.0.0.1\n"));
	check("a version is no address", !strcmp(cleaned("version 0.9.3.1 and 1.2.3\n"), "version 0.9.3.1 and 1.2.3\n"));
	check("numbers too large are no address", !strcmp(cleaned("at 300.1.2.3 and 1.2.3.4.5\n"),
		"at 300.1.2.3 and 1.2.3.4.5\n"));
	{
		/* a secret's line read in two parts: nothing of the second is kept */
		char out[2 * VITA_REPORT_LINE_SIZE];
		int inside = 0;

		vita_report_clean_line("password=abc", out, (int)sizeof(out), &inside);
		check("a long line's first part", !strcmp(out, "password= [removed]") && inside);
		vita_report_clean_line("def more\n", out, (int)sizeof(out), &inside);
		check("a long line's second part", !strcmp(out, "\n") && !inside);
	}
	/* a text file whole */
	snprintf(from, sizeof(from), "%s/halo.log", argv[1]);
	snprintf(to, sizeof(to), "%s/out-halo.log", argv[1]);
	write_file(from, "one\nvita: env.txt: HALO_EVENTS_TOKEN=xyz\nserver 8.8.8.8\n");
	written = vita_report_copy_text(from, to, VITA_REPORT_TEXT_MOST, 0);
	check("a log copied", written > 0 && !strcmp(read_file(to),
		"one\nvita: env.txt: HALO_EVENTS_TOKEN= [removed]\nserver [address]\n"));
	/* the settings' lines */
	snprintf(from, sizeof(from), "%s/config.toml", argv[1]);
	snprintf(to, sizeof(to), "%s/out-config.toml", argv[1]);
	write_file(from, "# Chupathingy settings\n\n[display]\n# a note about a password: here\n# mode = \"\"\n"
		"resolution_limit = \"544\"\n\n[network]\n  # events_token = \"\"\nevents_token = \"s3cret\"\n");
	written = vita_report_copy_text(from, to, VITA_REPORT_TEXT_MOST, 1);
	check("the settings that are set", written > 0 && !strcmp(read_file(to),
		"[display]\nresolution_limit = \"544\"\n[network]\nevents_token = [removed]\n"));
	/* a log's end */
	snprintf(from, sizeof(from), "%s/long.log", argv[1]);
	snprintf(to, sizeof(to), "%s/out-long.log", argv[1]);
	file = fopen(from, "wb");
	for (index = 0; index < 1000; index++)
		fprintf(file, "line %04d of the log\n", index);
	fclose(file);
	written = vita_report_copy_text(from, to, 50, 0);
	check("a log's end from a whole line", written > 0 && !strcmp(read_file(to),
		"(the last 0 KB of 20 KB)\nline 0998 of the log\nline 0999 of the log\n"));
	snprintf(from, sizeof(from), "%s/none.log", argv[1]);
	check("a file that is not there", vita_report_copy_text(from, to, 50, 0) == VITA_REPORT_ABSENT);
	/* dumps */
	check("no dump yet", !vita_report_newest_dump(argv[1], name, (int)sizeof(name), &bytes));
	for (index = 0; index < 3; index++)
	{
		static const char *const names[] = { "psp2core-1700000000-0x0001-eboot.bin.psp2dmp",
			"psp2core-1700000500-0x0002-eboot.bin.psp2dmp", "psp2core-old.psp2dmp.tmp" };
		static const long times[] = { 1700000000, 1700000500, 1800000000 };
		struct utimbuf stamp;

		snprintf(from, sizeof(from), "%s/%s", argv[1], names[index]);
		write_file(from, index == 1 ? "the newest dump" : "a dump");
		stamp.actime = stamp.modtime = times[index];
		utime(from, &stamp);
	}
	check("the newest dump", vita_report_newest_dump(argv[1], name, (int)sizeof(name), &bytes) &&
		!strcmp(name, "psp2core-1700000500-0x0002-eboot.bin.psp2dmp") && bytes == 15);
	snprintf(from, sizeof(from), "%s/%s", argv[1], name);
	snprintf(to, sizeof(to), "%s/out-dump", argv[1]);
	check("a dump too large is left", vita_report_copy_whole(from, to, 10) == VITA_REPORT_TOO_LARGE &&
		!read_file(to)[0]);
	check("a dump copied whole", vita_report_copy_whole(from, to, 15) == 15 && !strcmp(read_file(to), "the newest dump"));
	/* what the Guide says of a saved report */
	{
		char said[280];
		const char *second;

		vita_report_saved_line(said, (int)sizeof(said), "report-20261230-120000", "ux0:data/warthog-vita", 0);
		check("a report without a dump: where it is, one sentence", !strcmp(said,
			"Folder report-20261230-120000 in ux0:data/warthog-vita. Copy it to a PC."));
		vita_report_saved_line(said, (int)sizeof(said), "report-20261230-120000", "ux0:data/warthog-vita-dev", 1);
		second = strchr(said, '\n');
		check("a report with a dump: where it is, then that the dump is in it", second && !strncmp(said,
			"Folder report-20261230-120000 in ux0:data/warthog-vita-dev. Copy it to a PC.", (size_t)(second - said)) &&
			!strcmp(second + 1, "It includes the newest crash dump, a raw memory image that is not scrubbed."));
		check("each sentence fits a toast's line", second && second - said <= VITA_REPORT_SAID_MOST &&
			strlen(second + 1) <= VITA_REPORT_SAID_MOST && !strchr(second + 1, '\n'));
		vita_report_saved_line(said, 20, "report-20261230-120000", "ux0:data/warthog-vita-dev", 1);
		check("a short buffer is not overrun", strlen(said) == 19);
	}
	printf("%s\n", failures ? "FAILED" : "all passed");
	return failures != 0;
}
