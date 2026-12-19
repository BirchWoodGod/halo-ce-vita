/* tools/test_title_overrides.py's program: port/linux/src/title_overrides.c
built on its own, its settings and the game's titles stood in for, and
asked as the frames ask it (title_overrides_update).

	title_overrides_test match <titles> <platform> <renderer word>
		the keys of the entries for them, "key=value" each, one line
	title_overrides_test session <renderer word> <titles>,<drawn>...
		each frame's settings after title_overrides_update, one line a
		frame: "anti_aliasing=<value in effect>|<note or ->"; then the
		log's lines

titles: "spv3", "opensauce", "spv3+opensauce" or "none"; platform:
windows, linux, macos, android, freebsd; drawn: whether the map's
post-processing is drawn (0 or 1). */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "title_overrides.h"

/* ---------- stand-ins */

static unsigned titles_now;
static int drawn_now;
/* display.anti_aliasing: the player's, and an override's */
static char player_value[32] = "msaa2x";
static char override_value[32];
static const char *override_note;
static int overridden;
static char log_lines[4096];

unsigned title_overrides_titles_now(void)
{
	return titles_now;
}

int opensauce_postprocess_drawn(void)
{
	return drawn_now;
}

int config_override(const char *name, const char *value, const char *note)
{
	if (strcmp(name, "display.anti_aliasing"))
		return 0;
	snprintf(override_value, sizeof(override_value), "%s", value);
	override_note = note;
	overridden = 1;
	return 1;
}

void config_override_clear(const char *name)
{
	if (!strcmp(name, "display.anti_aliasing"))
		overridden = 0;
}

const char *config_override_note(const char *name)
{
	(void)name;
	return overridden ? override_note : NULL;
}

void platform_log(const char *format, ...)
{
	va_list arguments;
	size_t length = strlen(log_lines);

	va_start(arguments, format);
	vsnprintf(log_lines + length, sizeof(log_lines) - length, format, arguments);
	va_end(arguments);
	length = strlen(log_lines);
	if (length + 1 < sizeof(log_lines))
		strcat(log_lines, "\n");
}

/* ---------- the program */

static unsigned titles_of(const char *text)
{
	unsigned titles = 0;

	if (strstr(text, "spv3"))
		titles |= TITLE_SPV3;
	if (strstr(text, "opensauce"))
		titles |= TITLE_OPENSAUCE;
	return titles;
}

static unsigned platform_of(const char *text)
{
	return !strcmp(text, "windows") ? TITLE_PLATFORM_WINDOWS : !strcmp(text, "linux") ? TITLE_PLATFORM_LINUX :
		!strcmp(text, "macos") ? TITLE_PLATFORM_MACOS : !strcmp(text, "android") ? TITLE_PLATFORM_ANDROID :
		!strcmp(text, "freebsd") ? TITLE_PLATFORM_FREEBSD : 0;
}

int main(int argc, char **argv)
{
	int index;

	if (argc >= 5 && !strcmp(argv[1], "match"))
	{
		const struct title_override *entry;
		int printed = 0;

		for (index = 0; (entry = title_override_at(index)) != NULL; index++)
		{
			if (title_override_matches(entry, titles_of(argv[2]), platform_of(argv[3]),
				title_renderer_of_word(argv[4])))
				printf("%s%s=%s", printed++ ? " " : "", entry->key, entry->value);
		}
		printf("\n");
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "session"))
	{
		for (index = 3; index < argc; index++)
		{
			char titles[64];
			const char *comma = strchr(argv[index], ',');

			snprintf(titles, sizeof(titles), "%.*s", comma ? (int)(comma - argv[index]) : (int)strlen(argv[index]),
				argv[index]);
			titles_now = titles_of(titles);
			drawn_now = comma ? atoi(comma + 1) : 1;
			title_overrides_update(argv[2]);
			printf("anti_aliasing=%s|%s\n", overridden ? override_value : player_value,
				overridden && override_note ? override_note : "-");
		}
		printf("%s", log_lines);
		return 0;
	}
	return 2;
}
