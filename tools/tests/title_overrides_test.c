/* tools/test_title_overrides.py's program: port/linux/src/title_overrides.c
built on its own, its settings and the game's titles stood in for, and
asked as the frames ask it (title_overrides_update). Built with STAND_IN,
the table has one entry of the test's (as the first one, game issue #3005's,
was: anti-aliasing off for Halo 1's SPV3 and OpenSauce maps drawing
post-processing on Vulkan, Direct3D and bgfx's OpenGL); without, it is the
game's own.

	title_overrides_test match <title> <content> <platform> <renderer word>
		the keys of the entries for them, "key=value" each, one line
	title_overrides_test session <renderer word> <title>:<content>,<drawn>...
		each frame's settings after title_overrides_update, one line a
		frame: "anti_aliasing=<value in effect>|<note or ->"; then the
		log's lines

title: a titles.h key ("halo1", "stubbs", "shadowrun"...); content:
"spv3", "opensauce", "spv3+opensauce" or "none"; platform: windows, linux,
macos, android, freebsd; drawn: whether the map's post-processing is
drawn (0 or 1). */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "title_overrides.h"
#include "titles.h"

/* ---------- stand-ins */

static int title_now = TITLE_HALO1;
static unsigned content_now;
static int drawn_now;
/* display.anti_aliasing: the player's, and an override's */
static char player_value[32] = "msaa2x";
static char override_value[32];
static const char *override_note;
static int overridden;
static char log_lines[4096];

int title_current(void)
{
	return title_now;
}

unsigned title_overrides_content_now(void)
{
	return content_now;
}

#ifdef STAND_IN
static int stand_in_needed(void)
{
	return drawn_now;
}

#define TITLE_OVERRIDES_TEST_ENTRY \
	{ TITLE_HALO1, TITLE_CONTENT_SPV3 | TITLE_CONTENT_OPENSAUCE, TITLE_PLATFORM_ANY, \
	  TITLE_RENDERER_VULKAN | TITLE_RENDERER_D3D11 | TITLE_RENDERER_D3D12 | TITLE_RENDERER_BGFX_GL, \
	  "display.anti_aliasing", "off", "OFF", "the test's stand-in (#3005)", stand_in_needed }
#endif

#include "title_overrides.c"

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

static unsigned content_of(const char *text)
{
	unsigned content = 0;

	if (strstr(text, "spv3"))
		content |= TITLE_CONTENT_SPV3;
	if (strstr(text, "opensauce"))
		content |= TITLE_CONTENT_OPENSAUCE;
	return content;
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

	if (argc >= 6 && !strcmp(argv[1], "match"))
	{
		const struct title_override *entry;
		int printed = 0;

		for (index = 0; (entry = title_override_at(index)) != NULL; index++)
		{
			if (title_override_matches(entry, titles_from_key(argv[2]), content_of(argv[3]), platform_of(argv[4]),
				title_renderer_of_word(argv[5])))
				printf("%s%s=%s", printed++ ? " " : "", entry->key, entry->value);
		}
		printf("\n");
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "session"))
	{
		for (index = 3; index < argc; index++)
		{
			char title[64];
			const char *colon = strchr(argv[index], ':'), *comma = strchr(argv[index], ',');

			if (!colon || !comma || comma < colon)
				return 2;
			snprintf(title, sizeof(title), "%.*s", (int)(colon - argv[index]), argv[index]);
			title_now = titles_from_key(title);
			content_now = content_of(colon + 1);
			drawn_now = atoi(comma + 1);
			title_overrides_update(argv[2]);
			printf("anti_aliasing=%s|%s\n", overridden ? override_value : player_value,
				overridden && override_note ? override_note : "-");
		}
		printf("%s", log_lines);
		return 0;
	}
	return 2;
}
