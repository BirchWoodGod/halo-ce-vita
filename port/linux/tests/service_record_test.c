/*
SERVICE_RECORD_TEST.C

The service record's file (port/linux/src/service_record.c): a record
saved and read back, a save over a record that is there, a file cut short
or damaged moved aside so the games after it are counted, and a whole
record a stopped save left beside it taken back. Run by
tools/test_service_record.py in a folder of its own (argv[1]).

Stands in for the platform's two file calls (posix.h): the replace can be
told to behave as a file layer whose rename never replaces a file.
*/

#include "../src/service_record.h"
#include "../src/posix.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int replace_never_replaces;
static int sync_count;
static int failures;

int posix_sync(int descriptor)
{
	sync_count++;
	return fsync(descriptor);
}

int posix_replace_file(const char *from, const char *to)
{
	if (replace_never_replaces && access(to, F_OK) == 0)
		return -1;
	return rename(from, to);
}

static void check(int condition, char const *what)
{
	printf("%s %s\n", condition ? "ok  " : "FAIL", what);
	if (!condition)
		failures++;
}

static void write_text(char const *path, char const *text)
{
	FILE *file = fopen(path, "wb");

	if (file)
	{
		fwrite(text, 1, strlen(text), file);
		fclose(file);
	}
}

static int exists(char const *path)
{
	return access(path, F_OK) == 0;
}

static void add_game(struct service_record *record, int kills)
{
	struct service_record_game game;

	memset(&game, 0, sizeof(game));
	game.map = "bloodgulch";
	game.won = 1;
	game.kills = kills;
	service_record_add_game(record, &game);
}

int main(int argc, char **argv)
{
	static struct service_record record, read;
	char path[512], temporary[520], bad[520];
	int pass;

	if (argc < 2)
		return 2;
	/* each title its own file: Halo 1's as ever */
	{
		char name[64];

		service_record_file_name(NULL, name, (int)sizeof(name));
		check(!strcmp(name, SERVICE_RECORD_FILE_NAME), "Halo 1's record keeps its file");
		service_record_file_name("", name, (int)sizeof(name));
		check(!strcmp(name, SERVICE_RECORD_FILE_NAME), "no title is Halo 1's");
		service_record_file_name("halo2", name, (int)sizeof(name));
		check(!strcmp(name, "service_record_halo2.txt"), "Halo 2's record is its own file");
		service_record_file_name("halo3", name, (int)sizeof(name));
		check(!strcmp(name, "service_record_halo3.txt"), "Halo 3's record is its own file");
		service_record_file_name("../x", name, (int)sizeof(name));
		check(!strcmp(name, SERVICE_RECORD_FILE_NAME), "a title that is no key names no other file");
	}
	snprintf(path, sizeof(path), "%s/service_record.txt", argv[1]);
	snprintf(temporary, sizeof(temporary), "%s.tmp", path);
	snprintf(bad, sizeof(bad), "%s.bad", path);

	for (pass = 0; pass < 2; pass++)
	{
		replace_never_replaces = pass;
		remove(path);
		remove(temporary);
		remove(bad);
		printf("-- %s\n", pass ? "a rename that never replaces" : "a rename that replaces");

		/* no file: an empty record, and the first game saved */
		check(service_record_load_or_start_over(path, &record) == 1 && record.games == 0, "no file reads as an empty record");
		add_game(&record, 5);
		sync_count = 0;
		check(service_record_save(path, &record) && sync_count == 1, "the first game is saved, flushed to the disk");
		check(!exists(temporary), "no temporary file is left");

		/* a second save over the first */
		check(service_record_load_or_start_over(path, &record) == 1 && record.games == 1 && record.kills == 5, "it reads back");
		add_game(&record, 7);
		check(service_record_save(path, &record), "a second game is saved over the first");
		check(service_record_load(path, &read) && read.games == 2 && read.kills == 12 && read.wins == 2,
			"both games are in the record");
		check(!exists(temporary) && !exists(bad), "nothing else is left beside it");

		/* an empty file, as a power cut during a save could leave */
		write_text(path, "");
		check(!service_record_load(path, &read), "an empty file is not a record");
		check(service_record_load_or_start_over(path, &record) == 2 && record.games == 0, "it is moved aside and a new record started");
		check(exists(bad) && !exists(path), "the empty file is kept as .bad");
		add_game(&record, 3);
		check(service_record_save(path, &record), "the next game is saved");
		check(service_record_load_or_start_over(path, &record) == 1 && record.games == 1 && record.kills == 3,
			"and the games after it are counted");

		/* a damaged file, with a .bad already there */
		write_text(path, "\x01\x02 not a record\n");
		check(service_record_load_or_start_over(path, &record) == 2, "a damaged file is moved aside too");
		check(service_record_load(path, &read) && read.games == 0 && exists(bad), "over the .bad kept before");
		remove(bad);

		/* a stop between the old record going and the new one taking its
		name: the whole .tmp is the record */
		remove(path);
		memset(&record, 0, sizeof(record));
		service_record_clear(&record);
		add_game(&record, 9);
		check(service_record_save(temporary, &record), "(a whole record written as the .tmp)");
		check(service_record_load_or_start_over(path, &record) == 1 && record.games == 1 && record.kills == 9,
			"a whole .tmp with no record is taken back");
		check(exists(path) && !exists(temporary) && !exists(bad), "under the record's name");

		/* a .tmp cut short beside a good record is not taken */
		write_text(temporary, "serv");
		check(service_record_load_or_start_over(path, &record) == 1 && record.kills == 9, "a record that is there wins over a .tmp");
		add_game(&record, 1);
		check(service_record_save(path, &record) && service_record_load(path, &read) && read.games == 2,
			"and a save writes over that .tmp");

		/* a .tmp cut short with no record: an empty record, nothing lost */
		remove(path);
		write_text(temporary, "serv");
		check(service_record_load_or_start_over(path, &record) == 1 && record.games == 0, "a .tmp cut short with no record is an empty record");
	}
	printf("%d failed\n", failures);
	return failures ? 1 : 0;
}
