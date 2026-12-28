/*
SAVE_IMPORT_TEST.C

The older apps' saves copied into Warthog's (port/vita/setup/save_import.c)
on a PC, for tools/test_vita_saves.py: the same code the Vita runs, over
folders the test makes.

	save_import_test scan DATA SOURCE=APP...
	save_import_test copy DATA [--tick N] [--untick N] [--cut K] [--free BYTES] [--today DAY] SOURCE=APP...
	save_import_test recover DATA [--cut K] [--today DAY]

DATA is Warthog's data folder, each SOURCE an older app's with the name the
player knows it by. copy scans, ticks and unticks profiles by their number
in the scan's list, and copies; --cut K stops the copy at its K-th step, as
a power cut would (the program ends there with status 3, nothing tidied).
What was found and done is printed a line each ("profile 0 ...", "copied
..."), the log to standard error.
*/

#include "save_import.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cut_at, points;
static long long free_bytes = -1;

static void log_line(const char *line)
{
	fprintf(stderr, "%s\n", line);
}

static long long free_space(const char *path)
{
	(void)path;
	return free_bytes;
}

static int test_point(void *context, const char *name)
{
	(void)context;
	points++;
	if (cut_at && points == cut_at)
	{
		fprintf(stderr, "test: cut at step %d (%s)\n", points, name);
		printf("cut %d %s\n", points, name);
		fflush(stdout);
		/* (as a power cut: no buffer flushed by the copy, nothing tidied) */
		_Exit(3);
	}
	return 0;
}

static void profiles_print(const struct save_import *import)
{
	int index;

	for (index = 0; index < import->profile_count; index++)
	{
		const struct save_import_profile *profile = &import->profiles[index];

		printf("profile %d app=%s id=%s folder=%s valid=%d clash=%d twin=%d ticked=%d result=%d name=%s\n", index,
			import->sources[profile->source].app, profile->id, profile->folder, profile->valid, profile->clash,
			profile->twin, profile->picked, profile->result, profile->name);
	}
}

int main(int argc, char **argv)
{
	static struct save_import import;
	struct save_import_system system;
	int ticks[64], tick_count = 0, index, result;

	memset(&system, 0, sizeof(system));
	system.log = log_line;
	system.free_space = free_space;
	system.test_point = test_point;
	system.today = "20261228";
	if (argc < 3)
		return 2;
	import.data_folder = argv[2];
	for (index = 3; index < argc; index++)
	{
		char *equals = strchr(argv[index], '=');

		if (!strcmp(argv[index], "--tick") && index + 1 < argc && tick_count < 64)
			ticks[tick_count++] = atoi(argv[++index]) + 1;
		else if (!strcmp(argv[index], "--untick") && index + 1 < argc && tick_count < 64)
			ticks[tick_count++] = -(atoi(argv[++index]) + 1);
		else if (!strcmp(argv[index], "--cut") && index + 1 < argc)
			cut_at = atoi(argv[++index]);
		else if (!strcmp(argv[index], "--free") && index + 1 < argc)
			free_bytes = atoll(argv[++index]);
		else if (!strcmp(argv[index], "--today") && index + 1 < argc)
			system.today = argv[++index];
		else if (equals && import.source_count < SAVE_IMPORT_MAXIMUM_SOURCES)
		{
			*equals = 0;
			import.sources[import.source_count].folder = argv[index];
			import.sources[import.source_count++].app = equals + 1;
		}
		else
			return 2;
	}
	if (!strcmp(argv[1], "recover"))
	{
		printf("recovered %d\n", save_import_recover(import.data_folder, &system));
		printf("points %d\n", points);
		return 0;
	}
	printf("found %d\n", save_import_scan(&import, &system));
	if (!strcmp(argv[1], "scan"))
	{
		profiles_print(&import);
		return 0;
	}
	if (strcmp(argv[1], "copy"))
		return 2;
	for (index = 0; index < tick_count; index++)
		save_import_pick(&import, abs(ticks[index]) - 1, ticks[index] > 0);
	result = save_import_copy(&import, &system);
	profiles_print(&import);
	printf("result %d\n", result);
	printf("error_path %s\n", import.error_path);
	printf("copied %d\nreplaced %d\nfiles %d\n", import.copied, import.replaced, import.files);
	printf("settings_converted %d\nsettings_kept %d\nsettings_left %d\nbuttons_left %d\nforge_left %d\n",
		import.settings_converted, import.settings_kept, import.settings_left, import.buttons_left, import.forge_left);
	for (index = 0; index < import.note_count; index++)
		printf("note %s\n", import.notes[index]);
	printf("points %d\n", points);
	return result == SAVE_IMPORT_OK ? 0 : 1;
}
