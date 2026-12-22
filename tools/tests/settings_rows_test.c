/*
SETTINGS_ROWS_TEST.C

Runs port/linux/src/settings_rows.c over port_config.c on their own, for
tools/test_port_config.py: the rows as the Guide's build has them (the setup
screen's resolutions and audio devices left out), each found by its key.

	settings_rows_test value <key>...         prints "<key>.row=<shown>|<index
	                                          of config.toml's>|<index of the
	                                          default's>|<count>" for a row
	                                          shown, "<key>.row=(hidden)" else
	settings_rows_test choose <key> <index>   settings_row_choose (a page's
	                                          value accepted), prints
	                                          "choose=<result>", then as value
	settings_rows_test change <key> <step>    settings_row_change (a step on
	                                          the setup screen), then as value
	settings_rows_test reset <key>            settings_row_reset, then as value
	settings_rows_test note <key>...          "<key>.note=<settings_row_note's,
	                                          or nothing>|<unavailable 0|1>"
	settings_rows_test page <key>:<index>:<defaulted>...
	                                          a page accepted (settings_row_accept
	                                          in settings_row_write_order):
	                                          "<key>.accept=<0|1 written|2 reset>"
	settings_rows_test override <key> <value> <note>
	                                          a title's value for the session
	                                          (config_override), then as value
	settings_rows_test clear <key>            the override taken away
	                                          (config_override_clear), then
	                                          as value
	settings_rows_test restart <key>...       after the other commands given
	                                          before it on the same line:
	                                          "<key>.restart=<0|1>"
	settings_rows_test all                    the setup screen's ALL, each
	                                          setting of the table this build
	                                          has: "<key>.all=listed|<label>|
	                                          <value>|<help>|<shown now 0|1>",
	                                          or "<key>.all=<why it's out>"
	settings_rows_test allstep <key> <step>   ALL's step (settings_all_change),
	                                          then "<key>.allvalue=<value>"
	settings_rows_test allreset <key>         ALL's Y (settings_all_reset),
	                                          then as allstep
	settings_rows_test homes                  each settings row's key and the
	                                          places it shows in the Guide
	                                          (its ALL's too, where it has
	                                          one: Android's) and on the
	                                          setup screen's tabs:
	                                          "<key>.home=<layer>:<place>"
	settings_rows_test valuelists             each setting's values, where it
	                                          has a list: its settings row's
	                                          "<key>.rowvalues=a|b|c" (any
	                                          mode's), ALL's own
	                                          "<key>.allvalues=a|b|c"

Several commands may follow one another on one line, run in order, as the
rows are in one run of the game (a page accepted: PRESET, then LIGHTING).
*/

#include "halo_console_features.h"
#include "halo_port_features.h"
#include "settings_rows.h"
#include "port_config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the platform's, stood in for: a 1920x1080 display, and the window sizes
sdl_platform.c lists on it */
int platform_display_resolutions(long *widths, long *heights, int maximum)
{
	static const long sizes[][2] = { { 1280, 720 }, { 1600, 900 }, { 1920, 1080 } };
	int count;

	for (count = 0; count < maximum && count < 3; count++)
	{
		widths[count] = sizes[count][0];
		heights[count] = sizes[count][1];
	}
	return count;
}

int platform_display_native_size(long *width, long *height)
{
	*width = 1920;
	*height = 1080;
	return 1;
}

int platform_refresh_rates_settable(void)
{
	return 1;
}

int platform_window_sizes(long *widths, long *heights, int maximum)
{
	static const long sizes[][2] = { { 640, 480 }, { 960, 720 }, { 1280, 720 }, { 1280, 960 }, { 1600, 900 },
		{ 1920, 1080 } };
	int count;

	for (count = 0; count < maximum && count < 6; count++)
	{
		widths[count] = sizes[count][0];
		heights[count] = sizes[count][1];
	}
	return count;
}

int platform_audio_device_names(const char **names, int maximum)
{
	(void)names;
	(void)maximum;
	return 0;
}

int platform_audio_input_device_names(const char **names, int maximum)
{
	(void)names;
	(void)maximum;
	return 0;
}

void platform_display_apply(void)
{
}

int steam_link_available(void)
{
	return 0;
}

int steam_link_linked(char *persona, int size)
{
	(void)persona;
	(void)size;
	return 0;
}

int steam_link_poll(char *qr_text, int size, char *error, int error_size)
{
	(void)qr_text;
	(void)size;
	(void)error;
	(void)error_size;
	return 0;
}

#ifdef HALO_PORT_MODERN_LIGHTING
/* (modern_lighting.c's, on the 64-bit Windows and Linux builds: every row
available, with nothing to say) */
int halo_ml_setting_unavailable(const char *key)
{
	(void)key;
	return 0;
}

const char *halo_ml_setting_note(const char *key)
{
	(void)key;
	return NULL;
}
#endif

#ifdef HALO_CAPTURE
/* (capture_clips.c's: no encoder for clips with CLIPS_UNAVAILABLE set, as
on a Linux without a VAAPI H.264 encoder) */
int capture_clips_unavailable(void)
{
	return getenv("CLIPS_UNAVAILABLE") != NULL;
}
#endif

static const struct settings_row *row_any(const char *key)
{
	const struct settings_row *row = settings_row_for_key(key);

	return row ? row : settings_row_for_key_any_mode(key);
}

static void print_value(const char *key)
{
	const struct settings_row *row = settings_row_for_key(key);
	char text[128];

	if (!row)
	{
		printf("%s.row=(hidden)\n", key);
		return;
	}
	settings_row_value(row, text, sizeof(text));
	printf("%s.row=%s|%d|%d|%d\n", key, text, settings_row_choice_now(row), settings_row_choice_default(row),
		settings_row_choice_count(row));
}

/* each settings row's places: the Guide's SETTINGS (its pages' rows, then
those of its group no page lists, at the end of GAME, as guide.c draws
them) and the setup screen's tabs (launcher.c's page_rows and group_rows:
a page's tab, the setup groups' rows no page lists, and the Guide's no page
lists, on GAME) */
static void print_homes(void)
{
	static const int setup_groups[] = { SETTINGS_GROUP_DISPLAY, SETTINGS_GROUP_AUDIO, SETTINGS_GROUP_NETWORK,
		SETTINGS_GROUP_UPDATES };
	const char *const *names = settings_page_names();
	const struct settings_row *row;
	int page, index;
	size_t group;

	for (page = 0; page < NUMBER_OF_SETTINGS_PAGES; page++)
	{
		const char *const *line;

		for (line = settings_page_lines(page); line && *line; line++)
		{
			if ((*line)[0] == '#' || (*line)[0] == '=' || (*line)[0] == '@')
				continue;
			/* (the Guide draws a page's line with no settings row itself:
			voice's) */
			printf("%s.home=guide:%s\n", *line, names[page]);
			if (settings_row_for_key_any_mode(*line))
				printf("%s.home=setup:%s\n", *line, names[page]);
		}
	}
	for (index = 0; (row = settings_row_at(SETTINGS_GROUP_GUIDE, index)) != NULL; index++)
	{
		if (settings_key_page(settings_row_key(row)) < 0)
		{
			int setup = 0;

			printf("%s.home=guide:%s\n", settings_row_key(row), names[SETTINGS_PAGE_OTHER]);
			for (group = 0; group < sizeof(setup_groups) / sizeof(setup_groups[0]); group++)
			{
				const struct settings_row *other;
				int other_index;

				for (other_index = 0; (other = settings_row_at(setup_groups[group], other_index)) != NULL;
					other_index++)
				{
					setup |= other == row;
				}
			}
			if (!setup)
				printf("%s.home=setup:%s\n", settings_row_key(row), names[SETTINGS_PAGE_OTHER]);
		}
	}
#ifdef SETTINGS_ALL_IN_GUIDE
	/* (the Guide's ALL, where it has the setup screen's list) */
	{
		const char *name;
		int setting;

		for (setting = 0; (name = config_setting_name(setting)) != NULL; setting++)
		{
			if (!settings_all_reason(name))
				printf("%s.home=guide:ALL\n", name);
		}
	}
#endif
	for (group = 0; group < sizeof(setup_groups) / sizeof(setup_groups[0]); group++)
	{
		static const char *const tabs[] = { "DISPLAY", "SOUND", "NETWORK", "UPDATES" };

		for (index = 0; (row = settings_row_at(setup_groups[group], index)) != NULL; index++)
		{
			/* (UPDATES lists its group's rows whatever page has them) */
			if (settings_key_page(settings_row_key(row)) < 0 || setup_groups[group] == SETTINGS_GROUP_UPDATES)
				printf("%s.home=setup:%s\n", settings_row_key(row), tabs[group]);
		}
	}
}

/* each setting's value lists: its row's (as a page of the Guide's or the
menus' shows it) and ALL's own (where ALL has no page's row of it), for
tools/test_port_config.py to compare with the menus' other homes */
static void print_value_lists(void)
{
	const char *name;
	int setting;

	for (setting = 0; (name = config_setting_name(setting)) != NULL; setting++)
	{
		const struct settings_row *row;
		char text[2048];

		if (!name[0])
			continue;
		row = row_any(name);
		if (row && settings_row_choice_count(row) > 0)
		{
			int index, count = settings_row_choice_count(row), length = 0;

			for (index = 0; index < count && length < (int)sizeof(text); index++)
			{
				char value[128];

				settings_row_choice(row, index, value, sizeof(value), NULL, 0);
				length += snprintf(text + length, sizeof(text) - (size_t)length, "%s%s", index ? "|" : "", value);
			}
			printf("%s.rowvalues=%s\n", name, text);
		}
		settings_all_value_list(name, text, sizeof(text));
		if (text[0])
			printf("%s.allvalues=%s\n", name, text);
	}
}

int settings_rows_test_main(int argc, char **argv)
{
	int index = 1;

	while (index < argc)
	{
		const char *command = argv[index++];

		if (!strcmp(command, "value"))
		{
			for (; index < argc && strchr(argv[index], '.'); index++)
				print_value(argv[index]);
		}
		else if (!strcmp(command, "choose") && index + 1 < argc)
		{
			const struct settings_row *row = row_any(argv[index]);

			printf("choose=%d\n", row ? settings_row_choose(row, atoi(argv[index + 1])) : -1);
			print_value(argv[index]);
			index += 2;
		}
		else if (!strcmp(command, "change") && index + 1 < argc)
		{
			const struct settings_row *row = row_any(argv[index]);

			if (row)
				settings_row_change(row, atoi(argv[index + 1]));
			print_value(argv[index]);
			index += 2;
		}
		else if (!strcmp(command, "override") && index + 2 < argc)
		{
			config_override(argv[index], argv[index + 1], argv[index + 2]);
			print_value(argv[index]);
			index += 3;
		}
		else if (!strcmp(command, "clear") && index < argc)
		{
			config_override_clear(argv[index]);
			print_value(argv[index]);
			index++;
		}
		else if (!strcmp(command, "reset") && index < argc)
		{
			const struct settings_row *row = row_any(argv[index]);

			if (row)
				settings_row_reset(row);
			print_value(argv[index]);
			index++;
		}
		else if (!strcmp(command, "page"))
		{
			/* (a page accepted, as menu_screens.c's write_all: each
			"<key>:<index>:<1 from DEFAULTS, 0 from a step>" given, PRESET
			first, then LIGHTING, then the rest) */
			int first = index, order;

			while (index < argc && strchr(argv[index], ':'))
				index++;
			for (order = 0; order <= 2; order++)
			{
				int item;

				for (item = first; item < index; item++)
				{
					char key[96];
					int choice = 0, defaulted = 0;
					const struct settings_row *row;
					const char *colon = strchr(argv[item], ':');

					snprintf(key, sizeof(key), "%.*s", (int)(colon - argv[item]), argv[item]);
					sscanf(colon + 1, "%d:%d", &choice, &defaulted);
					row = row_any(key);
					if (!row || settings_row_write_order(row) != order)
						continue;
					printf("%s.accept=%d\n", key, settings_row_accept(row, choice, defaulted));
				}
			}
		}
		else if (!strcmp(command, "note"))
		{
			for (; index < argc && strchr(argv[index], '.'); index++)
			{
				const struct settings_row *row = row_any(argv[index]);
				const char *note = row ? settings_row_note(row) : NULL;

				printf("%s.note=%s|%d\n", argv[index], note ? note : "", row ? settings_row_unavailable(row) : -1);
			}
		}
		else if (!strcmp(command, "restart"))
		{
			for (; index < argc && strchr(argv[index], '.'); index++)
			{
				const struct settings_row *row = row_any(argv[index]);

				printf("%s.restart=%d\n", argv[index], row ? settings_row_restart(row) : -1);
			}
		}
		else if (!strcmp(command, "all"))
		{
			const char *name;
			int setting;

			for (setting = 0; (name = config_setting_name(setting)) != NULL; setting++)
			{
				const char *reason, *help;
				char value[128];

				if (!name[0])
					continue;
				reason = settings_all_reason(name);
				if (reason)
				{
					printf("%s.all=%s\n", name, reason);
					continue;
				}
				settings_all_value(name, value, sizeof(value));
				help = settings_all_help(name);
				printf("%s.all=listed|%s|%s|%s|%d\n", name, settings_all_label(name), value, help ? help : "",
					settings_all_listed(name));
			}
		}
		else if ((!strcmp(command, "allstep") && index + 1 < argc) || (!strcmp(command, "allreset") && index < argc))
		{
			char value[128];
			const char *key = argv[index++];

			if (!strcmp(command, "allstep"))
				printf("allstep=%d\n", settings_all_change(key, atoi(argv[index++])));
			else
				settings_all_reset(key);
			settings_all_value(key, value, sizeof(value));
			printf("%s.allvalue=%s\n", key, value);
		}
		else if (!strcmp(command, "homes"))
			print_homes();
		else if (!strcmp(command, "valuelists"))
			print_value_lists();
		else
		{
			fprintf(stderr, "settings_rows_test: what is %s?\n", command);
			return 2;
		}
	}
	return 0;
}
