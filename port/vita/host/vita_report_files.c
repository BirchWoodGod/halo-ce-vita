/*
VITA_REPORT_FILES.C

Save report's files (vita_report.h): a text file's end copied line by
line with the secrets and the public network addresses taken out, a crash
dump copied whole, and the newest crash dump found. Plain C, so that
tests/vita_report_test.c runs it on a computer.

The copies' start is Halo CE Vita 1.1.3's report_copy and its search for
the newest psp2core dump (its port/vita/host/vita_settings.c).
*/

#include "vita_report.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static const char removed[] = "[removed]";
static const char address[] = "[address]";

/* words whose line says, after them, something that lets someone else in:
an account's or a server's token, a game's password, an invite to a game */
static const char *const secret_words[] = {
	"token", "password", "passwd", "secret", "rcon", "authorization", "bearer", "cookie", "apikey", "api_key",
	"private_key", "invite", "join code",
};

static unsigned char copy_buffer[64 * 1024];

/* the first secret word in text: where it ends, or NULL */
static const char *secret_word_end(const char *text)
{
	const char *first = NULL;
	size_t first_length = 0;
	unsigned index;

	for (index = 0; index < sizeof(secret_words) / sizeof(*secret_words); index++)
	{
		size_t length = strlen(secret_words[index]);
		const char *at;

		for (at = text; *at; at++)
			if (!strncasecmp(at, secret_words[index], length))
			{
				if (!first || at < first)
				{
					first = at;
					first_length = length;
				}
				break;
			}
	}
	return first ? first + first_length : NULL;
}

/* an IPv4 address at text (four numbers of up to three digits, 0 to 255,
with dots, no digit or dot after them): its length, its numbers in bytes; 0
if there is none */
static int ipv4_at(const char *text, unsigned char *bytes)
{
	int used = 0, part;

	for (part = 0; part < 4; part++)
	{
		int digits = 0, value = 0;

		while (isdigit((unsigned char)text[used]) && digits < 3)
		{
			value = value * 10 + (text[used++] - '0');
			digits++;
		}
		if (!digits || value > 255 || isdigit((unsigned char)text[used]))
			return 0;
		bytes[part] = (unsigned char)value;
		if (part < 3 && text[used++] != '.')
			return 0;
	}
	if (text[used] == '.' && isdigit((unsigned char)text[used + 1]))
		return 0;
	return used;
}

/* an address of a home network, this machine, or none at all: said as it
is, since it names nobody (0.x is how a version of four numbers reads) */
static int ipv4_local(const unsigned char *bytes)
{
	return bytes[0] == 0 || bytes[0] == 10 || bytes[0] == 127 || (bytes[0] == 192 && bytes[1] == 168) ||
		(bytes[0] == 172 && bytes[1] >= 16 && bytes[1] <= 31) || (bytes[0] == 169 && bytes[1] == 254) ||
		bytes[0] >= 224;
}

void vita_report_clean_line(const char *line, char *out, int out_size, int *inside)
{
	const char *secret = *inside ? line : NULL;
	int used = 0, written = 0, ends_line;
	size_t length = strlen(line);

	ends_line = length && line[length - 1] == '\n';
	if (out_size <= 0)
		return;
	if (!secret)
	{
		const char *word_end = secret_word_end(line);

		if (word_end)
		{
			/* (the value: after the word's "=" or ":", or after the word) */
			const char *mark = word_end + strcspn(word_end, "=:\n");

			secret = *mark == '=' || *mark == ':' ? mark + 1 : word_end;
		}
	}
	while (line[used] && (!secret || line + used < secret) && written < out_size - (int)sizeof(address) - 1)
	{
		unsigned char bytes[4];
		char before = used ? line[used - 1] : ' ';
		int found = isdigit((unsigned char)line[used]) && !isalnum((unsigned char)before) && before != '.' ?
			ipv4_at(line + used, bytes) : 0;

		if (found && !ipv4_local(bytes))
		{
			memcpy(out + written, address, sizeof(address) - 1);
			written += (int)sizeof(address) - 1;
			used += found;
		}
		else if (found)
		{
			/* (a local address whole, so that its end is not read as one) */
			memcpy(out + written, line + used, (size_t)found);
			written += found;
			used += found;
		}
		else
			out[written++] = line[used++];
	}
	if (secret)
	{
		/* (said once a line, however many parts the line is read in) */
		if (!*inside && written < out_size - (int)sizeof(removed) - 2)
		{
			out[written++] = ' ';
			memcpy(out + written, removed, sizeof(removed) - 1);
			written += (int)sizeof(removed) - 1;
		}
		if (ends_line && written < out_size - 1)
			out[written++] = '\n';
	}
	out[written] = 0;
	*inside = secret && !ends_line;
}

/* a line of config.toml that sets something: a section's name or a value,
not a comment or an empty line */
static int settings_line(const char *line)
{
	while (*line == ' ' || *line == '\t')
		line++;
	return *line && *line != '#' && *line != '\r' && *line != '\n';
}

long vita_report_copy_text(const char *from, const char *to, long most, int settings)
{
	static char line[VITA_REPORT_LINE_SIZE], cleaned[2 * VITA_REPORT_LINE_SIZE];
	FILE *input = fopen(from, "rb"), *output;
	long size, written = 0;
	int inside = 0, line_start = 1, kept = 1, ok = 1;

	if (!input)
		return VITA_REPORT_ABSENT;
	fseek(input, 0, SEEK_END);
	size = ftell(input);
	output = fopen(to, "wb");
	if (!output)
	{
		fclose(input);
		return VITA_REPORT_NOT_WRITTEN;
	}
	if (size > most)
	{
		/* (the end, from the first whole line of it) */
		fseek(input, size - most, SEEK_SET);
		if (fgets(line, sizeof(line), input))
			line_start = line[0] && line[strlen(line) - 1] == '\n';
		written += fprintf(output, "(the last %ld KB of %ld KB)\n", most / 1024, size / 1024);
		kept = line_start;
	}
	else
		fseek(input, 0, SEEK_SET);
	while (ok && fgets(line, sizeof(line), input))
	{
		size_t length = strlen(line);

		if (line_start)
			kept = !settings || settings_line(line);
		line_start = length && line[length - 1] == '\n';
		if (!kept)
			continue;
		vita_report_clean_line(line, cleaned, (int)sizeof(cleaned), &inside);
		length = strlen(cleaned);
		if (fwrite(cleaned, 1, length, output) != length)
			ok = 0;
		written += (long)length;
	}
	fclose(input);
	if (fclose(output) != 0)
		ok = 0;
	return ok ? written : VITA_REPORT_NOT_WRITTEN;
}

long vita_report_copy_whole(const char *from, const char *to, long most)
{
	FILE *input = fopen(from, "rb"), *output;
	long size, written = 0;
	size_t got;
	int ok = 1;

	if (!input)
		return VITA_REPORT_ABSENT;
	fseek(input, 0, SEEK_END);
	size = ftell(input);
	fseek(input, 0, SEEK_SET);
	if (size < 0 || size > most)
	{
		fclose(input);
		return VITA_REPORT_TOO_LARGE;
	}
	output = fopen(to, "wb");
	if (!output)
	{
		fclose(input);
		return VITA_REPORT_NOT_WRITTEN;
	}
	while ((got = fread(copy_buffer, 1, sizeof(copy_buffer), input)) > 0)
	{
		if (fwrite(copy_buffer, 1, got, output) != got)
		{
			ok = 0;
			break;
		}
		written += (long)got;
	}
	fclose(input);
	if (fclose(output) != 0)
		ok = 0;
	if (!ok)
		remove(to);
	return ok ? written : VITA_REPORT_NOT_WRITTEN;
}

int vita_report_newest_dump(const char *folder_path, char *name, int name_size, long long *bytes)
{
	DIR *folder = opendir(folder_path);
	struct dirent *entry;
	long long newest_time = -1;
	char path[512];

	if (name_size > 0)
		name[0] = 0;
	*bytes = 0;
	while (folder && (entry = readdir(folder)) != NULL)
	{
		struct stat status;
		size_t length = strlen(entry->d_name);

		if (length < 16 || length >= (size_t)name_size || strncmp(entry->d_name, "psp2core", 8) != 0 ||
			strcasecmp(entry->d_name + length - 8, ".psp2dmp") != 0)
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder_path, entry->d_name);
		if (stat(path, &status) == 0 && ((long long)status.st_mtime > newest_time ||
			((long long)status.st_mtime == newest_time && strcmp(entry->d_name, name) > 0)))
		{
			newest_time = (long long)status.st_mtime;
			snprintf(name, (size_t)name_size, "%s", entry->d_name);
			*bytes = (long long)status.st_size;
		}
	}
	if (folder)
		closedir(folder);
	return name_size > 0 && name[0] != 0;
}

void vita_report_saved_line(char *out, int size, const char *name, const char *data, int dump)
{
	if (size <= 0)
		return;
	snprintf(out, (size_t)size, "Folder %s in %s. Copy it to a PC.%s%s", name, data, dump ? "\n" : "",
		dump ? VITA_REPORT_DUMP_SAID : "");
}
