/*
SAVE_SETTINGS.C

The older apps' settings brought into Warthog's, as part of a copy of their
saves (save_import.c).

Halo CE Vita and Project Ark kept the settings panel's rows in
<data folder>/settings.txt: "NAME=value" lines between HALO_SETTINGS_BUILD
and HALO_SETTINGS_END=1 (a file without the last line was cut short: the
one before it, settings.txt.bak, is read instead). Warthog keeps its
settings in <data folder>/config.toml, where a setting the player has not
changed is a commented line at its default ("# brightness = 5") and one the
player chose is a live line.

Only the rows below are brought across: those whose values mean the same in
a Warthog setting. And of those only:

- a value the player had changed: every row is in settings.txt, changed or
  not, so a value at the old app's default is left out, and Warthog's own
  default stands;
- a setting the player has not chosen in Warthog already: a live line in
  config.toml is never rewritten.

The buttons the player moved (HALO_XBOX_*) go to Halo's buttons
([vita_buttons_halo], port/vita/host/vita_controls.c), the crouch and the
sticks' rows to [input]'s. The rows with no match are counted, for the
screen to say.

The result is a whole new config.toml in the copy's staging folder, which
the copy's last step puts in place of Warthog's (kept beside it). With no
config.toml yet (a first start), the file holds the brought values alone:
the game writes the rest around them when it starts.
*/

#include "save_import.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
	SETTINGS_BYTES = 64 * 1024,
	CONFIG_BYTES = 1024 * 1024,
	VALUE_SIZE = 64,
};

enum
{
	/* 1, 0, true, false: true or false */
	KIND_BOOLEAN,
	/* a whole number from least to most */
	KIND_INTEGER,
	/* a number from least to most, written with its point */
	KIND_REAL,
	/* a whole number of hundredths: a number with its point */
	KIND_HUNDREDTHS,
	/* one of words ("a b c"), in quotes; or of "old=new" pairs */
	KIND_WORD,
};

#define TOUCH_WORDS "off a b x y black white lt rt ls rs back"
#define BUTTON_WORDS "cross circle square triangle l r up down left right select none"

static const struct setting
{
	/* the old row, and the value it has untouched */
	const char *old_name, *old_default;
	/* Warthog's setting (port_config.c) */
	const char *section, *key;
	int kind;
	double least, most;
	const char *words;
} settings[] =
{
	{ "HALO_BRIGHTNESS", "5", "display", "brightness", KIND_INTEGER, 0, 10, NULL },
	{ "HALO_FIELD_OF_VIEW", "70", "display", "field_of_view", KIND_REAL, 50, 120, NULL },
	/* (VITA SETUP's rows; the render resolution and the fourth core's helpers, which were tuned to the old
	app's speed, are left for the player to set again) */
	{ "HALO_DISPLAY_WIDTH", "848", "display", "aspect", KIND_WORD, 0, 0, "848=16:9 640=4:3" },
	{ "HALO_UPSCALE_FILTER", "0", "display", "upscale_filter", KIND_WORD, 0, 0, "0=smooth 1=sharp" },
	{ "HALO_DYNAMIC_RES_MIN", "0.625", "display", "dynamic_resolution_minimum", KIND_REAL, 0.5, 0.75, NULL },
	{ "HALO_FRAMERATE_COUNTER", "0", "display", "fps_counter", KIND_WORD, 0, 0, "0=off 1=fps" },
	{ "HALO_VOLUME", "1.0", "audio", "volume", KIND_REAL, 0, 1, NULL },
	{ "HALO_MUSIC_VOLUME", "1.0", "audio", "music_volume", KIND_REAL, 0, 1, NULL },
	{ "HALO_EFFECTS_VOLUME", "1.0", "audio", "effects_volume", KIND_REAL, 0, 1, NULL },
	{ "HALO_DIALOGUE_VOLUME", "1.0", "audio", "dialogue_volume", KIND_REAL, 0, 1, NULL },
	{ "HALO_AMBIENCE_VOLUME", "1.0", "audio", "ambience_volume", KIND_REAL, 0, 1, NULL },
	/* (a percentage there, 30 untouched: the music under the old app's own menus) */
	{ "HALO_MENU_MUSIC", "30", "audio", "menu_music_volume", KIND_HUNDREDTHS, 0, 100, NULL },
	{ "HALO_TOUCH_REAR_GUARD", "normal", "input", "rear_touch_guard", KIND_WORD, 0, 0, "off light normal strong" },
	{ "HALO_TOUCH_TOP_LEFT", "off", "input", "touch_top_left", KIND_WORD, 0, 0, TOUCH_WORDS },
	{ "HALO_TOUCH_TOP_RIGHT", "off", "input", "touch_top_right", KIND_WORD, 0, 0, TOUCH_WORDS },
	{ "HALO_TOUCH_LEFT_EDGE", "off", "input", "touch_left_edge", KIND_WORD, 0, 0, TOUCH_WORDS },
	{ "HALO_TOUCH_RIGHT_EDGE", "off", "input", "touch_right_edge", KIND_WORD, 0, 0, TOUCH_WORDS },
	{ "HALO_TOUCH_REAR_LEFT", "off", "input", "touch_rear_left", KIND_WORD, 0, 0, TOUCH_WORDS },
	{ "HALO_TOUCH_REAR_RIGHT", "off", "input", "touch_rear_right", KIND_WORD, 0, 0, TOUCH_WORDS },
	{ "HALO_GYRO", "off", "input", "gyro_aim", KIND_WORD, 0, 0, "off=false on=true zoomed=zoom hold" },
	{ "HALO_GYRO_SENS", "150", "input", "gyro_sensitivity_horizontal", KIND_HUNDREDTHS, 25, 1000, NULL },
	{ "HALO_GYRO_INVERT_Y", "0", "input", "gyro_invert_vertical", KIND_BOOLEAN, 0, 0, NULL },
	{ "HALO_GYRO_BUTTON", "l", "input", "gyro_button", KIND_WORD, 0, 0, "cross circle square triangle l r up down left right select" },
	{ "HALO_GYRO_TURN", "yaw", "input", "gyro_horizontal_axis", KIND_WORD, 0, 0, "yaw roll" },
	{ "HALO_GYRO_ASSIST", "1", "input", "gyro_aim_assist", KIND_BOOLEAN, 0, 0, NULL },
	{ "HALO_CHAT", "1", "chat", "enabled", KIND_BOOLEAN, 0, 0, NULL },
	{ "HALO_CHAT_FILTER", "1", "chat", "filter", KIND_WORD, 0, 0, "1=mask 0=show" },
	{ "HALO_NET_HOST_PUBLIC", "true", "network", "host_public", KIND_BOOLEAN, 0, 0, NULL },
	{ "HALO_NET_COOP_PUBLIC", "false", "network", "coop_public", KIND_BOOLEAN, 0, 0, NULL },
	{ "HALO_NET_BLOCK_MOUSE_AIM_ASSIST", "false", "network", "block_mouse_aim_assist", KIND_BOOLEAN, 0, 0, NULL },
	/* (the Button layout page's rows: the Vita button of each Xbox button, by what it does in Halo) */
	{ "HALO_XBOX_A", "cross", "vita_buttons_halo", "jump", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_B", "circle", "vita_buttons_halo", "melee", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_X", "square", "vita_buttons_halo", "action", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_Y", "triangle", "vita_buttons_halo", "switch_weapon", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_BLACK", "left", "vita_buttons_halo", "switch_grenade", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_WHITE", "right", "vita_buttons_halo", "flashlight", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_LEFT_TRIGGER", "l", "vita_buttons_halo", "grenade", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_RIGHT_TRIGGER", "r", "vita_buttons_halo", "fire", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_LEFT_STICK", "down", "vita_buttons_halo", "crouch", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_RIGHT_STICK", "up", "vita_buttons_halo", "zoom", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_XBOX_BACK", "select", "vita_buttons_halo", "scoreboard", KIND_WORD, 0, 0, BUTTON_WORDS },
	{ "HALO_CROUCH_TOGGLE", "1", "input", "crouch_toggle", KIND_BOOLEAN, 0, 0, NULL },
	{ "XV_LOOK_SENS", "100", "input", "look_sensitivity", KIND_INTEGER, 50, 200, NULL },
	{ "XV_INVERT_Y", "0", "input", "invert_look", KIND_BOOLEAN, 0, 0, NULL },
	{ "XV_DEADZONE", "0", "input", "stick_dead_zone", KIND_WORD, 0, 0, "5 10 15" },
};

/* rows that are no setting of the player's to carry: the file's own two
lines, and what the old app kept there for itself */
static const char *const not_settings[] =
{
	"HALO_SETTINGS_BUILD", "HALO_SETTINGS_END", "HALO_NET_LOBBY_NAME", "HALO_NET_LOBBY_PASSWORD", "HALO_MAPS_DISABLED",
	"HALO_MODS_DISABLED", "HALO_HUB_START", "HALO_HUB_LAST",
};

static char *text_read(const char *path, unsigned long most)
{
	FILE *file = fopen(path, "rb");
	char *text = NULL;
	long size;

	if (!file)
		return NULL;
	if (!fseek(file, 0, SEEK_END) && (size = ftell(file)) >= 0 && (unsigned long)size <= most && !fseek(file, 0, SEEK_SET) &&
		(text = malloc((size_t)size + 1)) != NULL)
	{
		if (fread(text, 1, (size_t)size, file) != (size_t)size)
		{
			free(text);
			text = NULL;
		}
		else
			text[size] = 0;
	}
	fclose(file);
	return text;
}

/* a row's value in settings.txt's text; 0 if it has none */
static int old_value(const char *text, const char *name, char *value, size_t size)
{
	size_t length = strlen(name);
	const char *line = text;

	while (line && *line)
	{
		if (!strncmp(line, name, length) && line[length] == '=')
		{
			snprintf(value, size, "%.*s", (int)strcspn(line + length + 1, "\r\n"), line + length + 1);
			return 1;
		}
		line = strchr(line, '\n');
		if (line)
			line++;
	}
	return 0;
}

/* an old value as Warthog's setting writes it; 0: no match for it */
static int convert(const struct setting *setting, const char *old, char *value, size_t size)
{
	char *end = NULL;
	double number;

	switch (setting->kind)
	{
	case KIND_BOOLEAN:
		if (!strcmp(old, "1") || !strcmp(old, "true"))
			snprintf(value, size, "true");
		else if (!strcmp(old, "0") || !strcmp(old, "false"))
			snprintf(value, size, "false");
		else
			return 0;
		return 1;
	case KIND_INTEGER:
	case KIND_REAL:
	case KIND_HUNDREDTHS:
		number = strtod(old, &end);
		if (end == old || *end)
			return 0;
		if (setting->kind == KIND_HUNDREDTHS)
		{
			if (number < setting->least || number > setting->most)
				return 0;
			snprintf(value, size, "%.2f", number / 100.0);
		}
		else if (number < setting->least || number > setting->most)
			return 0;
		else if (setting->kind == KIND_INTEGER)
			snprintf(value, size, "%ld", (long)number);
		else
			snprintf(value, size, "%.2f", number);
		return 1;
	default:
		{
			size_t length = strlen(old);
			const char *word = setting->words;

			while (length && *word)
			{
				const size_t word_length = strcspn(word, " ");
				const char *equals = memchr(word, '=', word_length);
				const size_t old_length = equals ? (size_t)(equals - word) : word_length;

				if (old_length == length && !strncmp(word, old, length))
				{
					if (equals)
						snprintf(value, size, "\"%.*s\"", (int)(word_length - old_length - 1), equals + 1);
					else
						snprintf(value, size, "\"%s\"", old);
					return 1;
				}
				word += word_length;
				while (*word == ' ')
					word++;
			}
		}
		return 0;
	}
}

/* config.toml's line for a setting: where the line starts, whether it is
live (0: a commented default), and where its section's first line is
(section_at, or NULL: no such section) */
static const char *config_line(const char *text, const char *section, const char *key, int *live,
	const char **section_at)
{
	const size_t section_length = strlen(section), key_length = strlen(key);
	const char *line = text, *found = NULL;
	int inside = 0;

	*live = 0;
	*section_at = NULL;
	while (line && *line)
	{
		const char *at = line;
		int commented = 0;

		if (*at == '[')
		{
			inside = !strncmp(at + 1, section, section_length) && at[1 + section_length] == ']';
			if (inside && !*section_at)
			{
				const char *next = strchr(at, '\n');

				*section_at = next ? next + 1 : at + strlen(at);
			}
		}
		else if (inside)
		{
			if (at[0] == '#' && at[1] == ' ')
				commented = 1, at += 2;
			/* ("key = ...": a note that starts with the key's word is no line of it) */
			if (!strncmp(at, key, key_length) && at[key_length + strspn(at + key_length, " \t")] == '=')
			{
				/* (a live line counts over a commented one) */
				if (!commented)
				{
					*live = 1;
					return line;
				}
				if (!found)
					found = line;
			}
		}
		line = strchr(line, '\n');
		if (line)
			line++;
	}
	return found;
}

/* the text with the setting's line live at the value: a new text, the old
one freed; NULL without memory */
static char *config_set(char *text, const char *section, const char *key, const char *value)
{
	const char *section_at;
	int live;
	const char *line = config_line(text, section, key, &live, &section_at);
	const size_t length = strlen(text);
	char *out = malloc(length + strlen(section) + strlen(key) + strlen(value) + 16);
	size_t head, skipped = 0;

	if (!out)
	{
		free(text);
		return NULL;
	}
	if (line)
	{
		const char *end = strchr(line, '\n');

		head = (size_t)(line - text);
		skipped = end ? (size_t)(end + 1 - line) : strlen(line);
		memcpy(out, text, head);
		head += (size_t)sprintf(out + head, "%s = %s\n", key, value);
	}
	else if (section_at)
	{
		head = (size_t)(section_at - text);
		memcpy(out, text, head);
		head += (size_t)sprintf(out + head, "%s = %s\n", key, value);
	}
	else
	{
		head = length;
		memcpy(out, text, head);
		head += (size_t)sprintf(out + head, "%s[%s]\n%s = %s\n", length && text[length - 1] != '\n' ? "\n" : "", section,
			key, value);
		skipped = 0;
		line = text + length;
	}
	strcpy(out + head, (line ? line : section_at) + skipped);
	free(text);
	return out;
}

static void settings_log(const struct save_import_system *system, const char *format, const char *a, const char *b,
	const char *c)
{
	char line[400];

	if (!system || !system->log)
		return;
	snprintf(line, sizeof(line), format, a, b, c);
	system->log(line);
}

int save_import_settings_stage(struct save_import *import, const struct save_import_system *system, const char *staged)
{
	char path[SAVE_IMPORT_PATH_SIZE], old[VALUE_SIZE], value[VALUE_SIZE], name[VALUE_SIZE];
	char *old_text = NULL, *config;
	const char *line;
	unsigned int index;
	int source, written = 1;

	for (source = 0; source < import->source_count && !old_text; source++)
	{
		static const char *const names[] = { "settings.txt", "settings.txt.bak" };
		int file;

		for (file = 0; file < 2 && !old_text; file++)
		{
			snprintf(path, sizeof(path), "%s/%s", import->sources[source].folder, names[file]);
			old_text = text_read(path, SETTINGS_BYTES);
			if (old_text && !old_value(old_text, "HALO_SETTINGS_END", value, sizeof(value)))
			{
				free(old_text);
				old_text = NULL;
			}
		}
	}
	if (!old_text)
		return 1;
	settings_log(system, "saves: the old settings in %s%s%s", path, "", "");
	snprintf(path, sizeof(path), "%s/config.toml", import->data_folder);
	config = text_read(path, CONFIG_BYTES);
	if (!config && (config = malloc(1)) != NULL)
		config[0] = 0;
	for (index = 0; config && index < sizeof(settings) / sizeof(*settings); index++)
	{
		const struct setting *setting = &settings[index];
		const char *section_at;
		int live;

		if (!old_value(old_text, setting->old_name, old, sizeof(old)) || !strcmp(old, setting->old_default))
			continue;
		if (!convert(setting, old, value, sizeof(value)))
		{
			import->settings_left++;
			settings_log(system, "saves: old setting %s=%s has no match in Warthog%s", setting->old_name, old, "");
			continue;
		}
		config_line(config, setting->section, setting->key, &live, &section_at);
		if (live)
		{
			import->settings_kept++;
			settings_log(system, "saves: %s.%s is the player's own in Warthog: kept", setting->section, setting->key, "");
			continue;
		}
		config = config_set(config, setting->section, setting->key, value);
		import->settings_converted++;
		snprintf(name, sizeof(name), "%s.%s", setting->section, setting->key);
		settings_log(system, "saves: old setting %s -> %s = %s", setting->old_name, name, value);
	}
	/* (the rows with no setting to go to, for the log's count) */
	for (line = old_text; line && *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : NULL)
	{
		const size_t length = strcspn(line, "=\r\n");
		int known = line[length] != '=';

		for (index = 0; !known && index < sizeof(settings) / sizeof(*settings); index++)
			known = strlen(settings[index].old_name) == length && !strncmp(line, settings[index].old_name, length);
		for (index = 0; !known && index < sizeof(not_settings) / sizeof(*not_settings); index++)
			known = strlen(not_settings[index]) == length && !strncmp(line, not_settings[index], length);
		import->settings_left += !known;
	}
	if (config && import->settings_converted)
	{
		FILE *file = fopen(staged, "wb");
		const size_t length = strlen(config);
		char *back;

		written = file && fwrite(config, 1, length, file) == length;
		if (file && fclose(file) != 0)
			written = 0;
		back = written ? text_read(staged, CONFIG_BYTES) : NULL;
		written = back && !strcmp(back, config);
		free(back);
	}
	else if (!config)
		written = 0;
	free(config);
	free(old_text);
	return written;
}
