/*
VITA_UPDATE_CORE.C

The Vita app's self-updater without the Vita (vita_update_core.h): the feed,
the signed list, the slots and the journal. The signature check is the game's
(port/linux/src/update_signature.c, Ed25519 by Monocypher, with the port's
keys: include/halo_port_update_keys.h) and so is the SHA-256
(port/common/content/game/content_sha256.c).
*/

#include "vita_update_core.h"

#include "content_sha256.h"
#include "update_signature.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define JOURNAL_FORMAT "warthog-vita-update-journal 1"
#define FEED_FORMAT "warthog-vita-update-feed 1"
#define JOURNAL_MAXIMUM 6144
#define FEED_MAXIMUM 2048
/* the most of a feed's answer read (the releases asked for, with their notes) */
#define RELEASES_MAXIMUM (256 * 1024)
/* how many releases a beta or nightly check asks for, newest first */
#define RELEASES_ASKED 8
#define SIGNATURE_MAXIMUM 512
/* the most a list's file may be, and the room kept free beyond a download */
#define FILE_MAXIMUM (256ull * 1024 * 1024)
#define SPACE_MARGIN (4ull * 1024 * 1024)
/* a version on trial goes back after this many starts that never said they
started well */
#define TRIAL_STARTS 2
/* the wait after a 403 or 429 that names none, and the longest taken */
#define WAIT_DEFAULT (60 * 60)
#define WAIT_LONGEST (24 * 60 * 60)
#define SLOTS 2
#define NO_SLOT (-1)

struct journal_slot
{
	int used;
	unsigned long build;
	char version[VITA_UPDATE_VERSION_SIZE];
	int save_format;
	int file_count;
	struct
	{
		char name[VITA_UPDATE_NAME_SIZE];
		unsigned long long size;
		char sha256[VITA_UPDATE_SHA256_SIZE];
	} files[VITA_UPDATE_MAXIMUM_FILES];
};

struct journal
{
	unsigned long sequence;
	/* the slot that starts, whether it has said it started well, and how
	many starts it has had without saying so */
	int active, confirmed, trial_starts;
	/* the slot to go back to */
	int previous;
	/* the slot being filled, whether it is whole and checked, and the
	SHA-256 of the list it is filled from */
	int staged, staged_ready;
	char staged_list[VITA_UPDATE_SHA256_SIZE];
	/* a build that failed its trial, and the build that last started well */
	unsigned long bad_build, seen_build;
	/* the newest copy of the saves made before a version that changed their
	format: its folder's name */
	char backup[VITA_UPDATE_NAME_SIZE];
	struct journal_slot slots[SLOTS];
};

struct feed
{
	/* the request the tag was for (its address, and the channel the answer
	was read for: beta and nightly ask the same address), and its ETag */
	char url[VITA_UPDATE_URL_SIZE];
	int channel;
	char etag[160];
	long long wait_until;
	/* the release last looked at, and whether offer.json holds its list */
	char tag[VITA_UPDATE_TAG_SIZE];
	char list_id[24];
	int offer;
	unsigned long declined;
};

static const char *const result_names[NUMBER_OF_VITA_UPDATE_RESULTS] =
{
	"latest", "newer", "unreachable", "wait", "refused", "needs-install", "no-key", "no-space", "interrupted", "ready",
	"card",
};

const char *vita_update_result_name(int result)
{
	return result >= 0 && result < NUMBER_OF_VITA_UPDATE_RESULTS ? result_names[result] : "?";
}

static void say(const struct vita_update_port *port, const char *format, const char *text, unsigned long long number)
{
	char line[400];

	if (!port->log)
		return;
	snprintf(line, sizeof(line), format, text ? text : "", number);
	port->log(line);
}

static void test_point(const struct vita_update_port *port, const char *name)
{
	if (port->test_point)
		port->test_point(name);
}

/* ---------- names: everything the port is asked to touch */

int vita_update_name_valid(const char *name)
{
	int length = 0;

	if (!name || name[0] == '.')
		return 0;
	for (; name[length]; length++)
	{
		char c = name[length];

		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
			c == '-'))
		{
			return 0;
		}
	}
	return length > 0 && length < VITA_UPDATE_NAME_SIZE - 8;
}

/* the one place a path is made: the update folder and a name that names no
folder, or the slot folder, a slot's letter, and such a name with nothing or
".part" after it. 0 when it is not such a path */
static int update_path(const struct vita_update_port *port, char *path, int size, int slot, const char *name,
	const char *suffix)
{
	int length;

	path[0] = 0;
	if (!port->root || !port->root[0] || !port->slot_root || !port->slot_root[0] || slot < NO_SLOT || slot >= SLOTS)
		return 0;
	if (name && !vita_update_name_valid(name))
		return 0;
	if (suffix && strcmp(suffix, ".part"))
		return 0;
	if (slot == NO_SLOT)
		length = snprintf(path, (size_t)size, "%s%s%s", port->root, name ? "/" : "", name ? name : "");
	else
	{
		length = snprintf(path, (size_t)size, "%s/%c%s%s%s", port->slot_root, 'a' + slot, name ? "/" : "",
			name ? name : "", suffix ? suffix : "");
	}
	if (length <= 0 || length >= size)
	{
		path[0] = 0;
		return 0;
	}
	return 1;
}

/* ---------- whole small files */

static long file_read(const struct vita_update_port *port, const char *name, char *buffer, long size)
{
	char path[VITA_UPDATE_PATH_SIZE];
	void *file;
	long have = 0;

	if (!update_path(port, path, sizeof(path), NO_SLOT, name, NULL) || port->size(path) < 0)
		return -1;
	file = port->open(path, _vita_update_open_read);
	if (!file)
		return -1;
	while (have < size - 1)
	{
		long count = port->read(file, buffer + have, (unsigned long)(size - 1 - have));

		if (count <= 0)
			break;
		have += count;
	}
	port->close(file);
	buffer[have] = 0;
	return have;
}

static int file_write(const struct vita_update_port *port, const char *name, const char *data, long size)
{
	char path[VITA_UPDATE_PATH_SIZE];
	void *file;
	int written;

	if (!update_path(port, path, sizeof(path), NO_SLOT, NULL, NULL))
		return 0;
	port->make_folder(path);
	if (!update_path(port, path, sizeof(path), NO_SLOT, name, NULL))
		return 0;
	file = port->open(path, _vita_update_open_write);
	if (!file)
		return 0;
	written = port->write(file, data, (unsigned long)size) == size;
	return port->close(file) && written;
}

static void hex_of(const unsigned char *digest, char hex[VITA_UPDATE_SHA256_SIZE])
{
	static const char digits[] = "0123456789abcdef";
	int index;

	for (index = 0; index < CONTENT_SHA256_SIZE; index++)
	{
		hex[index * 2] = digits[digest[index] >> 4];
		hex[index * 2 + 1] = digits[digest[index] & 15];
	}
	hex[64] = 0;
}

static void sha256_text(const char *data, unsigned long size, char hex[VITA_UPDATE_SHA256_SIZE])
{
	unsigned char digest[CONTENT_SHA256_SIZE];

	content_sha256(data, size, digest);
	hex_of(digest, hex);
}

/* ---------- lines of "key value" (the journal, the feed's notes) */

/* the next line of text (ended in place), NULL at the end */
static char *line_next(char **cursor)
{
	char *line = *cursor, *end;

	if (!line || !*line)
		return NULL;
	end = strchr(line, '\n');
	if (end)
	{
		*end = 0;
		*cursor = end + 1;
	}
	else
		*cursor = line + strlen(line);
	return line;
}

/* line's value if it starts with key and a space */
static const char *line_value(const char *line, const char *key)
{
	size_t length = strlen(key);

	return !strncmp(line, key, length) && line[length] == ' ' ? line + length + 1 : NULL;
}

static int slot_of(const char *text)
{
	return text[0] == 'a' ? 0 : text[0] == 'b' ? 1 : NO_SLOT;
}

static char slot_letter(int slot)
{
	return slot == 0 ? 'a' : slot == 1 ? 'b' : '-';
}

/* ---------- the journal */

static void journal_clear(struct journal *journal)
{
	memset(journal, 0, sizeof(*journal));
	journal->active = journal->previous = journal->staged = NO_SLOT;
}

static int journal_parse(char *text, long size, struct journal *journal)
{
	char *cursor = text, *line, *sum_line;
	char sum[VITA_UPDATE_SHA256_SIZE];
	const char *value;

	journal_clear(journal);
	/* (the last line is the sum of everything before it) */
	sum_line = size > 70 ? strstr(text, "\nsum ") : NULL;
	if (!sum_line)
		return 0;
	sha256_text(text, (unsigned long)(sum_line + 1 - text), sum);
	if (strncmp(sum_line + 5, sum, 64))
		return 0;
	sum_line[1] = 0;
	line = line_next(&cursor);
	if (!line || strcmp(line, JOURNAL_FORMAT))
		return 0;
	while ((line = line_next(&cursor)) != NULL)
	{
		if ((value = line_value(line, "sequence")) != NULL)
			journal->sequence = strtoul(value, NULL, 10);
		else if ((value = line_value(line, "active")) != NULL)
			journal->active = slot_of(value);
		else if ((value = line_value(line, "confirmed")) != NULL)
			journal->confirmed = atoi(value) != 0;
		else if ((value = line_value(line, "trial_starts")) != NULL)
			journal->trial_starts = atoi(value);
		else if ((value = line_value(line, "previous")) != NULL)
			journal->previous = slot_of(value);
		else if ((value = line_value(line, "staged")) != NULL)
			journal->staged = slot_of(value);
		else if ((value = line_value(line, "staged_ready")) != NULL)
			journal->staged_ready = atoi(value) != 0;
		else if ((value = line_value(line, "staged_list")) != NULL)
			snprintf(journal->staged_list, sizeof(journal->staged_list), "%s", value);
		else if ((value = line_value(line, "bad_build")) != NULL)
			journal->bad_build = strtoul(value, NULL, 10);
		else if ((value = line_value(line, "seen_build")) != NULL)
			journal->seen_build = strtoul(value, NULL, 10);
		else if ((value = line_value(line, "backup")) != NULL)
			snprintf(journal->backup, sizeof(journal->backup), "%s", vita_update_name_valid(value) ? value : "");
		else if ((value = line_value(line, "saves")) != NULL)
		{
			/* saves <a|b> <format> */
			if (slot_of(value) == NO_SLOT || value[1] != ' ')
				return 0;
			journal->slots[slot_of(value)].save_format = atoi(value + 2);
		}
		else if ((value = line_value(line, "slot")) != NULL)
		{
			/* slot <a|b> <build> <version> */
			int slot = slot_of(value);
			char *end;

			if (slot == NO_SLOT || value[1] != ' ')
				return 0;
			journal->slots[slot].used = 1;
			journal->slots[slot].build = strtoul(value + 2, &end, 10);
			snprintf(journal->slots[slot].version, sizeof(journal->slots[slot].version), "%s", *end == ' ' ? end + 1 : "");
		}
		else if ((value = line_value(line, "file")) != NULL)
		{
			/* file <a|b> <size> <sha256> <name> */
			int slot = slot_of(value);
			struct journal_slot *into;
			char *end;
			int index;

			if (slot == NO_SLOT || value[1] != ' ')
				return 0;
			into = &journal->slots[slot];
			index = into->file_count;
			if (index >= VITA_UPDATE_MAXIMUM_FILES)
				return 0;
			into->files[index].size = strtoull(value + 2, &end, 10);
			if (*end != ' ' || strlen(end + 1) < 66 || end[65] != ' ' || !vita_update_name_valid(end + 66))
				return 0;
			memcpy(into->files[index].sha256, end + 1, 64);
			into->files[index].sha256[64] = 0;
			snprintf(into->files[index].name, sizeof(into->files[index].name), "%s", end + 66);
			into->file_count++;
		}
	}
	return 1;
}

static const char *const journal_names[2] = { "journal.a", "journal.b" };

/* the journal: the newer of its two files that is whole; which file that
was in *which (NONE: neither). 0 when there is none */
static int journal_read(const struct vita_update_port *port, struct journal *journal, int *which)
{
	static char text[JOURNAL_MAXIMUM];
	struct journal read;
	int index, found = 0;

	journal_clear(journal);
	if (which)
		*which = -1;
	for (index = 0; index < 2; index++)
	{
		long size = file_read(port, journal_names[index], text, sizeof(text));

		if (size > 0 && journal_parse(text, size, &read) && (!found || read.sequence > journal->sequence))
		{
			*journal = read;
			found = 1;
			if (which)
				*which = index;
		}
	}
	return found;
}

/* the journal written as the next in sequence, into the file that does not
hold the newest: 1 when it is on the card */
static int journal_write(const struct vita_update_port *port, struct journal *journal)
{
	static char text[JOURNAL_MAXIMUM];
	struct journal on_card;
	char sum[VITA_UPDATE_SHA256_SIZE];
	int which, length, slot, index;

	journal_read(port, &on_card, &which);
	journal->sequence = on_card.sequence + 1;
	length = snprintf(text, sizeof(text),
		JOURNAL_FORMAT "\nsequence %lu\nactive %c\nconfirmed %d\ntrial_starts %d\nprevious %c\nstaged %c\n"
		"staged_ready %d\nstaged_list %s\nbad_build %lu\nseen_build %lu\n",
		journal->sequence, slot_letter(journal->active), journal->confirmed, journal->trial_starts,
		slot_letter(journal->previous), slot_letter(journal->staged), journal->staged_ready,
		journal->staged_list[0] ? journal->staged_list : "-", journal->bad_build, journal->seen_build);
	if (journal->backup[0])
		length += snprintf(text + length, sizeof(text) - (size_t)length, "backup %s\n", journal->backup);
	for (slot = 0; slot < SLOTS; slot++)
	{
		const struct journal_slot *from = &journal->slots[slot];

		if (!from->used)
			continue;
		length += snprintf(text + length, sizeof(text) - (size_t)length, "slot %c %lu %s\nsaves %c %d\n", slot_letter(slot),
			from->build, from->version, slot_letter(slot), from->save_format);
		for (index = 0; index < from->file_count && length < (int)sizeof(text) - 200; index++)
		{
			length += snprintf(text + length, sizeof(text) - (size_t)length, "file %c %llu %s %s\n", slot_letter(slot),
				from->files[index].size, from->files[index].sha256, from->files[index].name);
		}
	}
	if (length >= (int)sizeof(text) - 80)
		return 0;
	sha256_text(text, (unsigned long)length, sum);
	length += snprintf(text + length, sizeof(text) - (size_t)length, "sum %s\n", sum);
	return file_write(port, journal_names[which == 0 ? 1 : 0], text, length);
}

int vita_update_describe(const struct vita_update_port *port, char *text, int size)
{
	struct journal journal;
	int slot, length;

	if (!journal_read(port, &journal, NULL))
	{
		snprintf(text, (size_t)size, "no journal");
		return 0;
	}
	length = snprintf(text, (size_t)size, "sequence %lu active %c%s trial_starts %d previous %c staged %c%s bad %lu seen %lu",
		journal.sequence, slot_letter(journal.active), journal.active != NO_SLOT && !journal.confirmed ? " (trial)" : "",
		journal.trial_starts, slot_letter(journal.previous), slot_letter(journal.staged),
		journal.staged != NO_SLOT ? (journal.staged_ready ? " (ready)" : " (filling)") : "", journal.bad_build,
		journal.seen_build);
	for (slot = 0; slot < SLOTS && length < size; slot++)
	{
		if (journal.slots[slot].used)
		{
			length += snprintf(text + length, (size_t)(size - length), " %c=build %lu (%d files)", slot_letter(slot),
				journal.slots[slot].build, journal.slots[slot].file_count);
		}
	}
	return 1;
}

/* ---------- a slot's files */

/* a file's SHA-256, read from the card; 0 if it cannot be read */
static int file_sha256(const struct vita_update_port *port, const char *path, char hex[VITA_UPDATE_SHA256_SIZE])
{
	static unsigned char buffer[16 * 1024];
	struct content_sha256 context;
	unsigned char digest[CONTENT_SHA256_SIZE];
	void *file = port->open(path, _vita_update_open_read);
	long count;

	if (!file)
		return 0;
	content_sha256_begin(&context);
	while ((count = port->read(file, buffer, sizeof(buffer))) > 0)
		content_sha256_add(&context, buffer, (size_t)count);
	port->close(file);
	if (count < 0)
		return 0;
	content_sha256_end(&context, digest);
	hex_of(digest, hex);
	return 1;
}

/* whether the slot's files are all there, of the journal's sizes and, with
whole, of its SHA-256s; and it has the program */
static int slot_intact(const struct vita_update_port *port, const struct journal *journal, int slot, int whole)
{
	const struct journal_slot *files = &journal->slots[slot];
	char path[VITA_UPDATE_PATH_SIZE], sum[VITA_UPDATE_SHA256_SIZE];
	int index, program = 0;

	if (!files->used || !files->file_count)
		return 0;
	for (index = 0; index < files->file_count; index++)
	{
		if (!update_path(port, path, sizeof(path), slot, files->files[index].name, NULL) ||
			port->size(path) != (long long)files->files[index].size)
		{
			say(port, "update: slot file %s is missing or not its size", files->files[index].name, 0);
			return 0;
		}
		if (whole && (!file_sha256(port, path, sum) || strcmp(sum, files->files[index].sha256)))
		{
			say(port, "update: slot file %s does not match its SHA-256", files->files[index].name, 0);
			return 0;
		}
		program |= !strcmp(files->files[index].name, VITA_UPDATE_PROGRAM);
	}
	return program;
}

struct name_list
{
	char names[48][VITA_UPDATE_NAME_SIZE + 8];
	int count;
};

static void name_collect(void *context, const char *name)
{
	struct name_list *list = context;

	if (list->count < 48 && strlen(name) < sizeof(list->names[0]))
		strcpy(list->names[list->count++], name);
}

/* every file in a slot's folder removed (the folder is flat) */
static void slot_empty(const struct vita_update_port *port, int slot)
{
	static struct name_list list;
	char folder[VITA_UPDATE_PATH_SIZE], path[VITA_UPDATE_PATH_SIZE];
	int index;

	if (!update_path(port, folder, sizeof(folder), slot, NULL, NULL))
		return;
	list.count = 0;
	port->list(folder, name_collect, &list);
	for (index = 0; index < list.count; index++)
	{
		size_t length = strlen(list.names[index]);
		int part = length > 5 && !strcmp(list.names[index] + length - 5, ".part");

		if (part)
			list.names[index][length - 5] = 0;
		if (update_path(port, path, sizeof(path), slot, list.names[index], part ? ".part" : NULL))
			port->remove(path);
	}
}

/* ---------- starting */

/* seconds since 1970 as a day, YYYYMMDD (00000000 when the clock is not set) */
static void day_text(long long seconds, char text[12])
{
	long long days = seconds / 86400 + 719468, era, day_of_era, year_of_era, day_of_year, month_part;
	int year, month, day;

	if (seconds <= 0)
	{
		snprintf(text, 12, "00000000");
		return;
	}
	era = days / 146097;
	day_of_era = days - era * 146097;
	year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
	day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
	month_part = (5 * day_of_year + 2) / 153;
	day = (int)(day_of_year - (153 * month_part + 2) / 5 + 1);
	month = (int)(month_part < 10 ? month_part + 3 : month_part - 9);
	year = (int)(year_of_era + era * 400 + (month <= 2));
	snprintf(text, 12, "%04d%02d%02d", year % 10000, month, day);
}

/* the saves copied before a version that changes their format takes over:
into saves-backup-<day>-b<the build they were written by>, or that name
with -2 to -9 when it exists. 1 and the folder's name in the journal and
boot; 0 and why in boot */
static int saves_backup(const struct vita_update_port *port, struct journal *journal, unsigned long old_build,
	struct vita_update_boot *boot)
{
	char day[12], name[VITA_UPDATE_NAME_SIZE];
	int attempt, made = 0;

	snprintf(boot->backup_why, sizeof(boot->backup_why), "Your saves could not be copied.");
	day_text(port->unix_seconds ? port->unix_seconds() : 0, day);
	for (attempt = 1; port->saves_backup && attempt <= 9 && !made; attempt++)
	{
		if (attempt == 1)
			snprintf(name, sizeof(name), "saves-backup-%s-b%lu", day, old_build);
		else
			snprintf(name, sizeof(name), "saves-backup-%s-b%lu-%d", day, old_build, attempt);
		if (!vita_update_name_valid(name))
			break;
		made = port->saves_backup(name, boot->backup_why, sizeof(boot->backup_why));
		if (made != 2)
			break;
		made = 0;
	}
	if (made != 1)
	{
		boot->backup_failed = 1;
		say(port, "update: the saves could not be copied before the update: %s", boot->backup_why, 0);
		return 0;
	}
	boot->backup_made = 1;
	boot->backup_why[0] = 0;
	snprintf(journal->backup, sizeof(journal->backup), "%s", name);
	snprintf(boot->backup, sizeof(boot->backup), "%s", name);
	say(port, "update: the saves copied to %s before a version that changes their format", name, 0);
	return 1;
}

void vita_update_boot(const struct vita_update_port *port, unsigned long build, int save_format,
	struct vita_update_boot *boot)
{
	struct journal journal;
	int changed = 0;

	memset(boot, 0, sizeof(*boot));
	boot->action = _vita_update_boot_continue;
	if (!journal_read(port, &journal, NULL))
	{
		boot->first_start = 1;
		return;
	}
	boot->first_start = journal.seen_build != build;
	/* (this program is the slot's that starts: nothing to decide) */
	if (journal.active != NO_SLOT && journal.slots[journal.active].used && journal.slots[journal.active].build == build)
	{
		boot->from_slot = 1;
		update_path(port, boot->folder, sizeof(boot->folder), journal.active, NULL, NULL);
		return;
	}
	/* a downloaded slot, checked once more and made the one that starts */
	if (journal.staged != NO_SLOT && journal.staged_ready)
	{
		int slot = journal.staged;

		if (journal.slots[slot].build <= build)
			say(port, "update: the downloaded build %s%llu is not newer than this one: dropped", "", journal.slots[slot].build);
		else if (!slot_intact(port, &journal, slot, 1))
			say(port, "update: the downloaded build %s%llu did not check: dropped", "", journal.slots[slot].build);
		/* (a version that changes the save format: the saves copied first, as
		the version that runs now wrote them; no copy, no update) */
		else if (journal.slots[slot].save_format > (journal.active != NO_SLOT && journal.confirmed &&
			journal.slots[journal.active].save_format ? journal.slots[journal.active].save_format : save_format) &&
			!saves_backup(port, &journal, journal.active != NO_SLOT && journal.confirmed ?
			journal.slots[journal.active].build : build, boot))
		{
			say(port, "update: build %s%llu is not installed", "", journal.slots[slot].build);
		}
		else
		{
			test_point(port, "boot-before-commit");
			if (journal.active != NO_SLOT && journal.active != slot && journal.confirmed)
				journal.previous = journal.active;
			else if (journal.previous == slot)
				journal.previous = NO_SLOT;
			journal.active = slot;
			journal.confirmed = 0;
			journal.trial_starts = 0;
		}
		journal.staged = NO_SLOT;
		journal.staged_ready = 0;
		journal.staged_list[0] = 0;
		if (!journal_write(port, &journal))
		{
			/* (not written: the card still says "downloaded", and the next
			start tries again) */
			say(port, "update: the journal could not be written%s", "", 0);
			return;
		}
		test_point(port, "boot-after-commit");
	}
	/* the slot that starts: counted while on trial, put back after too many
	starts, passed over when the installed program is as new */
	while (journal.active != NO_SLOT)
	{
		const struct journal_slot *slot = &journal.slots[journal.active];
		int back = 0;

		if (!slot->used || slot->build <= build)
		{
			say(port, "update: the installed program is as new as the slot's (build %s%llu): the slots are left", "",
				slot->build);
			journal.active = journal.previous = NO_SLOT;
			journal.confirmed = 0;
			changed = 1;
			break;
		}
		if (!slot_intact(port, &journal, journal.active, 0))
			back = 1;
		else if (!journal.confirmed && journal.trial_starts >= TRIAL_STARTS)
		{
			say(port, "update: build %s%llu never said it started well: going back", "", slot->build);
			back = 1;
		}
		if (!back)
			break;
		boot->rolled_back = 1;
		boot->rolled_back_build = slot->build;
		snprintf(boot->backup, sizeof(boot->backup), "%s", journal.backup);
		journal.bad_build = slot->build;
		journal.active = journal.previous;
		journal.previous = NO_SLOT;
		journal.confirmed = journal.active != NO_SLOT;
		journal.trial_starts = 0;
		changed = 1;
	}
	if (journal.active != NO_SLOT && !journal.confirmed)
	{
		journal.trial_starts++;
		changed = 1;
	}
	if (changed && !journal_write(port, &journal))
	{
		say(port, "update: the journal could not be written: the installed program goes on%s", "", 0);
		return;
	}
	if (journal.active != NO_SLOT &&
		update_path(port, boot->path, sizeof(boot->path), journal.active, VITA_UPDATE_PROGRAM, NULL))
	{
		boot->action = _vita_update_boot_chain;
		say(port, "update: starting build %s%llu from its slot", "", journal.slots[journal.active].build);
	}
}

int vita_update_boot_ok(const struct vita_update_port *port, unsigned long build)
{
	struct journal journal;
	int found = journal_read(port, &journal, NULL), trial = 0;

	if (found && journal.active != NO_SLOT && journal.slots[journal.active].build == build && !journal.confirmed)
	{
		journal.confirmed = 1;
		journal.trial_starts = 0;
		if (journal.bad_build == build)
			journal.bad_build = 0;
		trial = 1;
	}
	if (!trial && found && journal.seen_build == build)
		return 0;
	journal.seen_build = build;
	if (!journal_write(port, &journal))
		say(port, "update: the journal could not be written%s", "", 0);
	else if (trial)
		say(port, "update: build %s%llu started well: kept", "", build);
	return trial;
}

void vita_update_chain_failed(const struct vita_update_port *port)
{
	struct journal journal;

	/* (a confirmed slot whose program will not start is taken as on trial
	again: two such starts and the installed program stays) */
	if (journal_read(port, &journal, NULL) && journal.active != NO_SLOT && journal.confirmed)
	{
		journal.confirmed = 0;
		journal.trial_starts = 1;
		journal_write(port, &journal);
	}
}

/* ---------- JSON, as much as the feed and the list need */

struct json
{
	const char *text;
	unsigned long size, at;
};

static void json_space(struct json *json)
{
	while (json->at < json->size && (json->text[json->at] == ' ' || json->text[json->at] == '\t' ||
		json->text[json->at] == '\r' || json->text[json->at] == '\n'))
	{
		json->at++;
	}
}

static int json_take(struct json *json, char c)
{
	json_space(json);
	if (json->at < json->size && json->text[json->at] == c)
	{
		json->at++;
		return 1;
	}
	return 0;
}

static int json_peek(struct json *json)
{
	json_space(json);
	return json->at < json->size ? json->text[json->at] : 0;
}

/* a string, into out when it fits there whole (else out is empty); escapes
other than \" \\ \/ become '?' (no name or version this reads has one) */
static int json_string(struct json *json, char *out, int out_size)
{
	int length = 0, fits = 1;

	if (!json_take(json, '"'))
		return 0;
	while (json->at < json->size && json->text[json->at] != '"')
	{
		char c = json->text[json->at++];

		if (c == '\\')
		{
			if (json->at >= json->size)
				return 0;
			c = json->text[json->at++];
			if (c == 'u')
			{
				if (json->size - json->at < 4)
					return 0;
				json->at += 4;
				c = '?';
			}
			else if (c != '"' && c != '\\' && c != '/')
				c = '?';
		}
		if (out && length < out_size - 1)
			out[length++] = c;
		else
			fits = 0;
	}
	if (json->at >= json->size)
		return 0;
	json->at++;
	if (out && out_size > 0)
		out[fits ? length : 0] = 0;
	return 1;
}

static int json_word(struct json *json, const char *word)
{
	unsigned long length = (unsigned long)strlen(word);

	json_space(json);
	if (json->size - json->at >= length && !memcmp(json->text + json->at, word, length))
	{
		json->at += length;
		return 1;
	}
	return 0;
}

/* a whole number that is not negative */
static int json_number(struct json *json, unsigned long long *value)
{
	int digits = 0;

	json_space(json);
	*value = 0;
	while (json->at < json->size && json->text[json->at] >= '0' && json->text[json->at] <= '9' && digits < 18)
	{
		*value = *value * 10 + (unsigned long long)(json->text[json->at++] - '0');
		digits++;
	}
	return digits > 0;
}

static int json_skip(struct json *json, int depth)
{
	int c = json_peek(json);

	if (depth > 24)
		return 0;
	if (c == '"')
		return json_string(json, NULL, 0);
	if (c == '{' || c == '[')
	{
		char close = c == '{' ? '}' : ']';

		json->at++;
		if (json_take(json, close))
			return 1;
		do
		{
			if (c == '{' && (!json_string(json, NULL, 0) || !json_take(json, ':')))
				return 0;
			if (!json_skip(json, depth + 1))
				return 0;
		} while (json_take(json, ','));
		return json_take(json, close);
	}
	if (json_word(json, "true") || json_word(json, "false") || json_word(json, "null"))
		return 1;
	/* (a number, with its sign, fraction and exponent) */
	c = 0;
	while (json->at < json->size && strchr("+-.eE0123456789", json->text[json->at]))
	{
		json->at++;
		c = 1;
	}
	return c;
}

static int json_boolean(struct json *json, int *value)
{
	if (json_word(json, "true"))
		*value = 1;
	else if (json_word(json, "false"))
		*value = 0;
	else
		return 0;
	return 1;
}

/* ---------- the feed */

/* one asset of a release: the list's id taken when it is the list */
static int feed_asset(struct json *json, struct vita_update_release *release)
{
	char key[24], name[VITA_UPDATE_ASSET_SIZE] = "";
	unsigned long long id = 0;

	if (!json_take(json, '{'))
		return 0;
	if (json_take(json, '}'))
		return 1;
	do
	{
		if (!json_string(json, key, sizeof(key)) || !json_take(json, ':'))
			return 0;
		if (!strcmp(key, "name"))
		{
			if (!json_string(json, name, sizeof(name)))
				return 0;
		}
		else if (!strcmp(key, "id"))
		{
			if (!json_number(json, &id))
				return 0;
		}
		else if (!json_skip(json, 0))
			return 0;
	} while (json_take(json, ','));
	if (!strcmp(name, VITA_UPDATE_LIST_NAME))
		snprintf(release->list_id, sizeof(release->list_id), "%llu", id);
	return json_take(json, '}');
}

static const char *const channel_names[NUMBER_OF_VITA_UPDATE_CHANNELS] = { "stable", "beta", "nightly" };

void vita_update_tag_read(struct vita_update_release *release)
{
	size_t length = strlen(release->tag), end, start;
	int channel;

	release->channel = _vita_update_channel_stable;
	release->build = 0;
	for (channel = _vita_update_channel_beta; channel < NUMBER_OF_VITA_UPDATE_CHANNELS; channel++)
	{
		size_t suffix = strlen(channel_names[channel]);

		if (length > suffix + 1 && release->tag[length - suffix - 1] == '-' &&
			!strcmp(release->tag + length - suffix, channel_names[channel]))
		{
			release->channel = channel;
			length -= suffix + 1;
		}
	}
	/* (the digits before that, after a 'b') */
	end = start = length;
	while (start > 0 && release->tag[start - 1] >= '0' && release->tag[start - 1] <= '9' && end - start < 9)
		start--;
	if (start < end && start > 0 && release->tag[start - 1] == 'b')
	{
		char digits[12];

		memcpy(digits, release->tag + start, end - start);
		digits[end - start] = 0;
		release->build = strtoul(digits, NULL, 10);
	}
}

/* one release: 1 when read, and *usable when it is one to take */
static int feed_one(struct json *json, int wanted, struct vita_update_release *release, int *usable)
{
	char key[24];
	int draft = 0;

	memset(release, 0, sizeof(*release));
	*usable = 0;
	if (!json_take(json, '{'))
		return 0;
	if (json_take(json, '}'))
		return 1;
	do
	{
		if (!json_string(json, key, sizeof(key)) || !json_take(json, ':'))
			return 0;
		if (!strcmp(key, "tag_name"))
		{
			if (!json_string(json, release->tag, sizeof(release->tag)))
				return 0;
		}
		else if (!strcmp(key, "prerelease"))
		{
			if (!json_boolean(json, &release->prerelease))
				return 0;
		}
		else if (!strcmp(key, "draft"))
		{
			if (!json_boolean(json, &draft))
				return 0;
		}
		else if (!strcmp(key, "assets") && json_peek(json) == '[')
		{
			json->at++;
			if (!json_take(json, ']'))
			{
				do
				{
					if (!feed_asset(json, release))
						return 0;
				} while (json_take(json, ','));
				if (!json_take(json, ']'))
					return 0;
			}
		}
		else if (!json_skip(json, 0))
			return 0;
	} while (json_take(json, ','));
	if (!json_take(json, '}'))
		return 0;
	vita_update_tag_read(release);
	*usable = !draft && release->tag[0] && release->list_id[0] && release->channel <= wanted &&
		(release->channel != _vita_update_channel_stable || !release->prerelease);
	return 1;
}

/* (a tag or an asset's name: nothing that would change an address) */
static int word_valid(const char *text, int most)
{
	int length = 0;

	for (; text[length]; length++)
	{
		char c = text[length];

		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
			c == '+' || c == '-'))
		{
			return 0;
		}
	}
	return length > 0 && length < most;
}

int vita_update_feed_release(const char *text, unsigned long size, int channel, struct vita_update_release *release)
{
	struct json json = { text, size, 0 };
	struct vita_update_release one;
	int usable = 0, found = 0;

	memset(release, 0, sizeof(*release));
	if (json_peek(&json) == '[')
	{
		json.at++;
		if (json_take(&json, ']'))
			return 0;
		do
		{
			if (!feed_one(&json, channel, &one, &usable))
				return 0;
			/* (the highest build; of two the same, the newer release, which is first) */
			if (usable && word_valid(one.tag, VITA_UPDATE_TAG_SIZE) && (!found || one.build > release->build))
			{
				*release = one;
				found = 1;
			}
		} while (json_take(&json, ','));
		return found;
	}
	if (!feed_one(&json, channel, &one, &usable) || !usable || !word_valid(one.tag, VITA_UPDATE_TAG_SIZE))
		return 0;
	*release = one;
	return 1;
}

/* ---------- the list */

static int list_file(struct json *json, struct vita_update_file *file)
{
	char key[24];
	int index;

	memset(file, 0, sizeof(*file));
	if (!json_take(json, '{'))
		return 0;
	do
	{
		if (!json_string(json, key, sizeof(key)) || !json_take(json, ':'))
			return 0;
		if (!strcmp(key, "name"))
		{
			if (!json_string(json, file->name, sizeof(file->name)))
				return 0;
		}
		else if (!strcmp(key, "asset"))
		{
			if (!json_string(json, file->asset, sizeof(file->asset)))
				return 0;
		}
		else if (!strcmp(key, "sha256"))
		{
			if (!json_string(json, file->sha256, sizeof(file->sha256)))
				return 0;
		}
		else if (!strcmp(key, "size"))
		{
			if (!json_number(json, &file->size))
				return 0;
		}
		else if (!json_skip(json, 0))
			return 0;
	} while (json_take(json, ','));
	if (!json_take(json, '}'))
		return 0;
	if (!vita_update_name_valid(file->name) || !word_valid(file->asset, VITA_UPDATE_ASSET_SIZE) || !file->size ||
		file->size > FILE_MAXIMUM || strlen(file->sha256) != 64)
	{
		return 0;
	}
	for (index = 0; index < 64; index++)
	{
		char c = file->sha256[index];

		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
			return 0;
	}
	return 1;
}

/* (what the screen shows of a version: nothing that is not plain text) */
static int version_valid(const char *text)
{
	int length = 0;

	for (; text[length]; length++)
	{
		char c = text[length];

		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr(" ._+-()", c)))
			return 0;
	}
	return length > 0;
}

int vita_update_list_parse(const char *text, unsigned long size, struct vita_update_list *list, char *error,
	int error_size)
{
	struct json json = { text, size, 0 };
	char key[24], format[40] = "", channel[16] = "";
	unsigned long long number;
	int index, other, program = 0;

	memset(list, 0, sizeof(*list));
	snprintf(error, (size_t)error_size, "the list of files is not one");
	if (!json_take(&json, '{'))
		return 0;
	do
	{
		if (!json_string(&json, key, sizeof(key)) || !json_take(&json, ':'))
			return 0;
		if (!strcmp(key, "format"))
		{
			if (!json_string(&json, format, sizeof(format)))
				return 0;
		}
		else if (!strcmp(key, "version"))
		{
			if (!json_string(&json, list->version, sizeof(list->version)))
				return 0;
		}
		else if (!strcmp(key, "tag"))
		{
			if (!json_string(&json, list->tag, sizeof(list->tag)))
				return 0;
		}
		else if (!strcmp(key, "app"))
		{
			if (!json_string(&json, list->title_id, sizeof(list->title_id)))
				return 0;
		}
		else if (!strcmp(key, "channel"))
		{
			if (!json_string(&json, channel, sizeof(channel)))
				return 0;
		}
		else if (!strcmp(key, "build"))
		{
			if (!json_number(&json, &number) || number > 0x7fffffffull)
				return 0;
			list->build = (unsigned long)number;
		}
		else if (!strcmp(key, "minimum_updater"))
		{
			if (!json_number(&json, &number) || number > 1000000)
				return 0;
			list->minimum_updater = (int)number;
		}
		else if (!strcmp(key, "save_format"))
		{
			if (!json_number(&json, &number) || number > 1000000)
				return 0;
			list->save_format = (int)number;
		}
		else if (!strcmp(key, "files") && json_peek(&json) == '[')
		{
			json.at++;
			do
			{
				if (list->file_count >= VITA_UPDATE_MAXIMUM_FILES || !list_file(&json, &list->files[list->file_count]))
				{
					snprintf(error, (size_t)error_size, "the list of files names a file that is not one");
					return 0;
				}
				list->file_count++;
			} while (json_take(&json, ','));
			if (!json_take(&json, ']'))
				return 0;
		}
		else if (!json_skip(&json, 0))
			return 0;
	} while (json_take(&json, ','));
	if (!json_take(&json, '}'))
		return 0;
	json_space(&json);
	if (json.at != json.size)
		return 0;
	if (strcmp(format, VITA_UPDATE_LIST_FORMAT))
	{
		snprintf(error, (size_t)error_size, "the list of files is of a kind this version does not know");
		return 0;
	}
	for (index = 0; index < NUMBER_OF_VITA_UPDATE_CHANNELS && strcmp(channel, channel_names[index]); index++)
		;
	if (index == NUMBER_OF_VITA_UPDATE_CHANNELS)
		return 0;
	list->channel = index;
	if (!version_valid(list->version) || !word_valid(list->tag, VITA_UPDATE_TAG_SIZE) || !list->build ||
		!word_valid(list->title_id, sizeof(list->title_id)) || list->minimum_updater < 1 || !list->file_count)
	{
		return 0;
	}
	for (index = 0; index < list->file_count; index++)
	{
		for (other = 0; other < index; other++)
		{
			if (!strcmp(list->files[index].name, list->files[other].name))
				return 0;
		}
		program |= !strcmp(list->files[index].name, VITA_UPDATE_PROGRAM);
	}
	if (!program)
	{
		snprintf(error, (size_t)error_size, "the list of files has no program");
		return 0;
	}
	error[0] = 0;
	return 1;
}

int vita_update_list_signed(const char *text, unsigned long size, const char *signature, unsigned long signature_size,
	char *error, int error_size)
{
	if (!update_signature_required())
	{
		snprintf(error, (size_t)error_size, "this build has no release key");
		return 0;
	}
	return update_signature_check_document((const unsigned char *)text, size, signature, signature_size, error,
		(size_t)error_size);
}

/* ---------- the feed's notes */

static void feed_read(const struct vita_update_port *port, struct feed *feed)
{
	static char text[FEED_MAXIMUM];
	char *cursor = text, *line;
	const char *value;

	memset(feed, 0, sizeof(*feed));
	if (file_read(port, "feed.txt", text, sizeof(text)) <= 0)
		return;
	line = line_next(&cursor);
	if (!line || strcmp(line, FEED_FORMAT))
		return;
	while ((line = line_next(&cursor)) != NULL)
	{
		if ((value = line_value(line, "url")) != NULL)
			snprintf(feed->url, sizeof(feed->url), "%s", value);
		else if ((value = line_value(line, "channel")) != NULL)
			feed->channel = atoi(value);
		else if ((value = line_value(line, "etag")) != NULL)
			snprintf(feed->etag, sizeof(feed->etag), "%s", value);
		else if ((value = line_value(line, "wait_until")) != NULL)
			feed->wait_until = strtoll(value, NULL, 10);
		else if ((value = line_value(line, "tag")) != NULL)
			snprintf(feed->tag, sizeof(feed->tag), "%s", value);
		else if ((value = line_value(line, "list_id")) != NULL)
			snprintf(feed->list_id, sizeof(feed->list_id), "%s", value);
		else if ((value = line_value(line, "offer")) != NULL)
			feed->offer = atoi(value) != 0;
		else if ((value = line_value(line, "declined")) != NULL)
			feed->declined = strtoul(value, NULL, 10);
	}
}

static void feed_write(const struct vita_update_port *port, const struct feed *feed)
{
	static char text[FEED_MAXIMUM];
	int length = snprintf(text, sizeof(text), FEED_FORMAT "\n");

#define FEED_LINE(key, format, value, set) \
	if (set) \
		length += snprintf(text + length, sizeof(text) - (size_t)length, key " " format "\n", value)
	FEED_LINE("url", "%s", feed->url, feed->url[0]);
	FEED_LINE("channel", "%d", feed->channel, feed->url[0]);
	FEED_LINE("etag", "%s", feed->etag, feed->etag[0]);
	FEED_LINE("wait_until", "%lld", feed->wait_until, feed->wait_until);
	FEED_LINE("tag", "%s", feed->tag, feed->tag[0]);
	FEED_LINE("list_id", "%s", feed->list_id, feed->list_id[0]);
	FEED_LINE("offer", "%d", feed->offer, 1);
	FEED_LINE("declined", "%lu", feed->declined, feed->declined);
#undef FEED_LINE
	if (length < (int)sizeof(text))
		file_write(port, "feed.txt", text, length);
}

/* ---------- requests */

struct memory_body
{
	char *data;
	unsigned long size, have;
	int overflow;
};

static int memory_body(void *context, const unsigned char *data, unsigned long size)
{
	struct memory_body *body = context;

	if (size > body->size - 1 - body->have)
	{
		body->overflow = 1;
		return 0;
	}
	memcpy(body->data + body->have, data, size);
	body->have += size;
	return 1;
}

static int url_allowed(const struct vita_update_settings *settings, const char *url)
{
	return !strncmp(url, "https://", 8) || (settings->plain_http && !strncmp(url, "http://", 7));
}

/* a small answer whole into data (ended with a 0): 1 when an answer came */
static int fetch_memory(const struct vita_update_port *port, const struct vita_update_settings *settings,
	const char *url, const char *etag, char *data, unsigned long size, unsigned long *have,
	struct vita_update_reply *reply, struct vita_update_result *result)
{
	struct vita_update_request request;
	struct memory_body body = { data, size, 0, 0 };

	memset(&request, 0, sizeof(request));
	memset(reply, 0, sizeof(*reply));
	reply->limit_remaining = -1;
	*have = 0;
	data[0] = 0;
	if (!url_allowed(settings, url))
		return 0;
	request.url = url;
	request.etag = etag;
	request.body = memory_body;
	request.context = &body;
	result->requests++;
	if (!port->fetch(&request, reply) || body.overflow)
		return 0;
	data[body.have] = 0;
	*have = body.have;
	return 1;
}

void vita_update_downloads(const struct vita_update_settings *settings, char *url, int size)
{
	if (settings->downloads && settings->downloads[0])
		snprintf(url, (size_t)size, "%s", settings->downloads);
	else if (!strcmp(settings->api, "https://api.github.com"))
		snprintf(url, (size_t)size, "https://github.com/%s/releases/download", settings->repository);
	else
		snprintf(url, (size_t)size, "%s/%s/releases/download", settings->api, settings->repository);
}

static int asset_url(const struct vita_update_settings *settings, const char *tag, const char *asset, const char *suffix,
	char *url, int size)
{
	char base[VITA_UPDATE_URL_SIZE];
	int length;

	vita_update_downloads(settings, base, sizeof(base));
	length = snprintf(url, (size_t)size, "%s/%s/%s%s", base, tag, asset, suffix);
	return length > 0 && length < size;
}

/* ---------- the offer */

static void result_set(struct vita_update_result *result, int value, const char *line)
{
	result->result = value;
	snprintf(result->line, sizeof(result->line), "%s", line);
}

/* text (a list) and signature taken as this app's update: checked, read,
and whether it is one for this build on this channel */
static int list_accept(const struct vita_update_settings *settings, const char *text, unsigned long size,
	const char *signature, unsigned long signature_size, struct vita_update_list *list,
	struct vita_update_result *result)
{
	char error[160];

	if (!vita_update_list_signed(text, size, signature, signature_size, error, sizeof(error)))
	{
		result_set(result, update_signature_required() ? _vita_update_refused : _vita_update_no_key,
			"The update was refused: its signature is not the release key's.");
		return 0;
	}
	if (!vita_update_list_parse(text, size, list, error, sizeof(error)))
	{
		result_set(result, _vita_update_refused, "The update was refused: its list of files could not be read.");
		return 0;
	}
	if (strcmp(list->title_id, settings->title_id))
	{
		result_set(result, _vita_update_refused, "The update was refused: it is for another app.");
		return 0;
	}
	if (list->channel > settings->channel)
	{
		/* (a beta's or a nightly's list for a steadier channel: not taken) */
		result_set(result, _vita_update_latest, "This is the newest version.");
		return 0;
	}
	snprintf(result->version, sizeof(result->version), "%s", list->version);
	result->build = list->build;
	if (list->minimum_updater > VITA_UPDATE_UPDATER_VERSION)
	{
		result_set(result, _vita_update_needs_install,
			"This update needs a fresh install: get the new VPK and install it with VitaShell.");
		return 0;
	}
	return 1;
}

/* the kept offer read from the card and checked: 1 and the list */
static int offer_load(const struct vita_update_port *port, const struct vita_update_settings *settings,
	struct vita_update_list *list, char list_sum[VITA_UPDATE_SHA256_SIZE], struct vita_update_result *result)
{
	static char text[VITA_UPDATE_LIST_MAXIMUM];
	char signature[SIGNATURE_MAXIMUM];
	long size = file_read(port, "offer.json", text, sizeof(text));
	long signature_size = file_read(port, "offer.json.sig", signature, sizeof(signature));

	if (size <= 0 || signature_size <= 0)
	{
		result_set(result, _vita_update_latest, "This is the newest version.");
		return 0;
	}
	if (list_sum)
		sha256_text(text, (unsigned long)size, list_sum);
	return list_accept(settings, text, (unsigned long)size, signature, (unsigned long)signature_size, list, result);
}

/* the kept offer judged into result, whose count of requests is the caller's */
static int offer_judge(const struct vita_update_port *port, const struct vita_update_settings *settings, int manual,
	struct vita_update_result *result)
{
	struct vita_update_list list;
	struct journal journal;
	struct feed feed;
	char sum[VITA_UPDATE_SHA256_SIZE];
	int requests = result->requests;

	memset(result, 0, sizeof(*result));
	result->requests = requests;
	if (!update_signature_required())
	{
		result_set(result, _vita_update_no_key, "This build cannot update itself: it has no release key.");
		return result->result;
	}
	if (!offer_load(port, settings, &list, sum, result))
		return result->result;
	journal_read(port, &journal, NULL);
	feed_read(port, &feed);
	if (list.build <= settings->build)
		result_set(result, _vita_update_latest, "This is the newest version.");
	else if (journal.staged != NO_SLOT && journal.staged_ready && !strcmp(journal.staged_list, sum))
		result_set(result, _vita_update_ready, "Ready. It starts when you next open Warthog.");
	else if (journal.active != NO_SLOT && journal.slots[journal.active].build == list.build)
		/* (the installed program runs while the slot's has a failed start behind it) */
		result_set(result, _vita_update_ready, "Ready. It starts when you next open Warthog.");
	else if (!manual && journal.bad_build == list.build)
		result_set(result, _vita_update_latest, "The newest version did not start on this Vita. Warthog went back.");
	else if (!manual && feed.declined == list.build)
		result_set(result, _vita_update_latest, "An update is waiting in Settings > Network Setup > Updates.");
	else
	{
		snprintf(result->line, sizeof(result->line), "%s is out.", list.version);
		result->result = _vita_update_newer;
	}
	return result->result;
}

int vita_update_offer(const struct vita_update_port *port, const struct vita_update_settings *settings, int manual,
	struct vita_update_result *result)
{
	result->requests = 0;
	return offer_judge(port, settings, manual, result);
}

void vita_update_decline(const struct vita_update_port *port, const struct vita_update_settings *settings)
{
	struct vita_update_list list;
	struct vita_update_result result;
	struct feed feed;

	memset(&result, 0, sizeof(result));
	if (!offer_load(port, settings, &list, NULL, &result))
		return;
	feed_read(port, &feed);
	feed.declined = list.build;
	feed_write(port, &feed);
}

/* ---------- checking */

int vita_update_check(const struct vita_update_port *port, const struct vita_update_settings *settings, int manual,
	struct vita_update_result *result)
{
	struct vita_update_reply reply;
	struct vita_update_release release;
	struct vita_update_list list;
	struct feed feed;
	char url[VITA_UPDATE_URL_SIZE], asset[VITA_UPDATE_URL_SIZE];
	char *text;
	unsigned long size = 0;
	long long now = port->unix_seconds ? port->unix_seconds() : 0;
	int length, have_offer, fresh;

	(void)have_offer;

	memset(result, 0, sizeof(*result));
	if (!update_signature_required())
	{
		result_set(result, _vita_update_no_key, "This build cannot update itself: it has no release key.");
		return result->result;
	}
	feed_read(port, &feed);
	if (feed.wait_until && now && now < feed.wait_until && feed.wait_until - now <= WAIT_LONGEST)
	{
		result->wait_until = feed.wait_until;
		result_set(result, _vita_update_wait, "The update server asked to wait. Try again later.");
		return result->result;
	}
	/* (stable: GitHub's latest release, never a prerelease. Beta and nightly:
	the newest releases of every kind, whose tags say which they are) */
	if (settings->channel == _vita_update_channel_stable)
		length = snprintf(url, sizeof(url), "%s/repos/%s/releases/latest", settings->api, settings->repository);
	else
	{
		length = snprintf(url, sizeof(url), "%s/repos/%s/releases?per_page=%d", settings->api, settings->repository,
			RELEASES_ASKED);
	}
	if (length <= 0 || length >= (int)sizeof(url) || !url_allowed(settings, url))
	{
		result_set(result, _vita_update_unreachable, "The update address in the settings is not one.");
		return result->result;
	}
	/* (the ETag stands for the release this already has: without its list
	on the card, the answer is asked for whole) */
	{
		struct vita_update_result kept;

		memset(&kept, 0, sizeof(kept));
		have_offer = feed.offer && offer_load(port, settings, &list, NULL, &kept);
		if (feed.offer && !have_offer && !kept.build)
		{
			feed.offer = 0;
			feed.tag[0] = 0;
		}
	}
	text = malloc(RELEASES_MAXIMUM);
	if (!text)
	{
		result_set(result, _vita_update_unreachable, "No memory to check for updates.");
		return result->result;
	}
	if (!fetch_memory(port, settings, url, feed.etag[0] && !strcmp(feed.url, url) && feed.channel == settings->channel &&
		(feed.offer || !feed.tag[0] || !manual) ? feed.etag : NULL, text, RELEASES_MAXIMUM, &size, &reply, result))
	{
		free(text);
		result_set(result, _vita_update_unreachable, "No answer from the update server.");
		return result->result;
	}
	if (reply.status == 403 || reply.status == 429)
	{
		long long wait = reply.retry_after > 0 ? reply.retry_after :
			reply.limit_reset > now && now ? reply.limit_reset - now : WAIT_DEFAULT;

		free(text);
		if (wait > WAIT_LONGEST)
			wait = WAIT_LONGEST;
		if (wait < 60)
			wait = 60;
		feed.wait_until = now ? now + wait : 0;
		feed_write(port, &feed);
		result->wait_until = feed.wait_until;
		result_set(result, _vita_update_wait, "The update server asked to wait. Try again later.");
		say(port, "update: the server answered %s%llu: no more checks for a while", "", (unsigned long long)reply.status);
		return result->result;
	}
	feed.wait_until = 0;
	fresh = 0;
	if (reply.status == 304)
		;
	else if (reply.status == 404)
	{
		/* (no release yet, or none but prereleases) */
		feed.tag[0] = feed.list_id[0] = feed.etag[0] = 0;
		feed.offer = 0;
	}
	else if (reply.status == 200)
	{
		snprintf(feed.url, sizeof(feed.url), "%s", url);
		feed.channel = settings->channel;
		snprintf(feed.etag, sizeof(feed.etag), "%s", reply.etag);
		if (!vita_update_feed_release(text, size, settings->channel, &release))
		{
			feed.tag[0] = feed.list_id[0] = 0;
			feed.offer = 0;
		}
		else if (strcmp(release.tag, feed.tag) || strcmp(release.list_id, feed.list_id) || (!feed.offer && manual))
		{
			snprintf(feed.tag, sizeof(feed.tag), "%s", release.tag);
			snprintf(feed.list_id, sizeof(feed.list_id), "%s", release.list_id);
			feed.offer = 0;
			fresh = 1;
		}
	}
	else
	{
		free(text);
		result_set(result, _vita_update_unreachable, "The update server did not answer as expected.");
		say(port, "update: the server answered %s%llu", "", (unsigned long long)reply.status);
		return result->result;
	}
	if (fresh)
	{
		/* a release not seen before: its list and the list's signature */
		char signature[SIGNATURE_MAXIMUM];
		unsigned long signature_size = 0;
		int got;

		got = asset_url(settings, feed.tag, VITA_UPDATE_LIST_NAME, "", asset, sizeof(asset)) &&
			fetch_memory(port, settings, asset, NULL, text, VITA_UPDATE_LIST_MAXIMUM, &size, &reply, result) &&
			reply.status == 200;
		got = got && asset_url(settings, feed.tag, VITA_UPDATE_LIST_NAME, ".sig", asset, sizeof(asset)) &&
			fetch_memory(port, settings, asset, NULL, signature, sizeof(signature), &signature_size, &reply, result) &&
			reply.status == 200;
		if (!got)
		{
			/* (not kept as seen: the next check asks again) */
			free(text);
			feed.tag[0] = feed.list_id[0] = feed.etag[0] = 0;
			feed_write(port, &feed);
			result_set(result, _vita_update_unreachable, "The update's list of files could not be downloaded.");
			return result->result;
		}
		if (!list_accept(settings, text, size, signature, signature_size, &list, result) &&
			result->result != _vita_update_needs_install && result->result != _vita_update_latest)
		{
			free(text);
			feed_write(port, &feed);
			say(port, "update: %s", result->line, 0);
			return result->result;
		}
		if (file_write(port, "offer.json", text, (long)size) &&
			file_write(port, "offer.json.sig", signature, (long)signature_size))
		{
			feed.offer = 1;
		}
		if (feed.declined != list.build)
			feed.declined = 0;
	}
	free(text);
	feed_write(port, &feed);
	if (!feed.offer)
	{
		if (feed.tag[0] && !fresh)
			result_set(result, _vita_update_refused, "The newest release's list of files was refused before.");
		else
			result_set(result, _vita_update_latest, "This is the newest version.");
		return result->result;
	}
	return offer_judge(port, settings, manual, result);
}

/* ---------- downloading */

struct file_body
{
	const struct vita_update_port *port;
	void *file;
	unsigned long long room;
	/* (more came than the list says the file has) */
	int over;
	unsigned long long *done, total;
	vita_update_progress progress;
	void *context;
	int failed;
};

static int file_body(void *context, const unsigned char *data, unsigned long size)
{
	struct file_body *body = context;

	if (size > body->room)
	{
		body->over = 1;
		return 0;
	}
	if (body->port->write(body->file, data, size) != (long)size)
	{
		body->failed = 1;
		return 0;
	}
	body->room -= size;
	*body->done += size;
	return !body->progress || body->progress(body->context, *body->done, body->total);
}

/* how far a download is, for its progress line: the bytes the slot has of
the update's total */
struct file_pace
{
	unsigned long long done, total;
	vita_update_progress progress;
	void *context;
};

/* a file's SHA-256 as it is read to its end (the file is closed); 0 if it
cannot be read */
static int open_file_sha256(const struct vita_update_port *port, void *file, char hex[VITA_UPDATE_SHA256_SIZE])
{
	static unsigned char buffer[16 * 1024];
	struct content_sha256 context;
	unsigned char digest[CONTENT_SHA256_SIZE];
	long count;

	content_sha256_begin(&context);
	while ((count = port->read(file, buffer, sizeof(buffer))) > 0)
		content_sha256_add(&context, buffer, (size_t)count);
	port->close(file);
	if (count < 0)
		return 0;
	content_sha256_end(&context, digest);
	hex_of(digest, hex);
	return 1;
}

/* a file of the update that the card already has, copied to part in place
of a download: the other slot's, when the journal says it holds that very
file (its name, size and SHA-256), else the installed app's of that name
and size, when its SHA-256 is the list's too (it is read once to know, and
nothing is written until it is: a program of the next build is often the
same size, and what a download left in part stays for it to go on from).
The copy is hashed as it is written and kept only when it matches the
list. 1: part is the file, checked; 0: it has to be downloaded (part is as
it was, or gone); -1: stopped by the progress call */
static int file_reuse(const struct vita_update_port *port, const struct journal *journal, int slot,
	const struct vita_update_file *file, const char *part, struct file_pace *pace)
{
	static unsigned char buffer[16 * 1024];
	const struct journal_slot *other = &journal->slots[slot == 0 ? 1 : 0];
	struct content_sha256 context;
	unsigned char digest[CONTENT_SHA256_SIZE];
	char from[VITA_UPDATE_PATH_SIZE], sum[VITA_UPDATE_SHA256_SIZE];
	const char *where = "the other slot";
	unsigned long long copied = 0;
	void *source = NULL, *copy;
	long long had;
	long count = 0;
	int index, good = 1, stopped = 0;

	for (index = 0; other->used && index < other->file_count && !source; index++)
	{
		if (!strcmp(other->files[index].name, file->name) && other->files[index].size == file->size &&
			!strcmp(other->files[index].sha256, file->sha256) &&
			update_path(port, from, sizeof(from), slot == 0 ? 1 : 0, file->name, NULL) &&
			port->size(from) == (long long)file->size)
		{
			source = port->open(from, _vita_update_open_read);
		}
	}
	if (!source && port->installed_size && port->installed_open && port->installed_size(file->name) == (long long)file->size)
	{
		source = port->installed_open(file->name);
		if (source && (!open_file_sha256(port, source, sum) || strcmp(sum, file->sha256)))
			return 0;
		source = port->installed_open(file->name);
		where = "the installed app";
	}
	if (!source)
		return 0;
	/* (what a download cut off before left of it is written over) */
	had = port->size(part);
	if (had > 0 && (unsigned long long)had <= file->size)
		pace->done -= (unsigned long long)had;
	copy = port->open(part, _vita_update_open_write);
	if (!copy)
	{
		port->close(source);
		return 0;
	}
	content_sha256_begin(&context);
	while (good && (count = port->read(source, buffer, sizeof(buffer))) > 0)
	{
		if (copied + (unsigned long long)count > file->size || port->write(copy, buffer, (unsigned long)count) != count)
			good = 0;
		else
		{
			content_sha256_add(&context, buffer, (size_t)count);
			copied += (unsigned long long)count;
			pace->done += (unsigned long long)count;
			if (pace->progress && !pace->progress(pace->context, pace->done, pace->total))
				good = 0, stopped = 1;
		}
	}
	port->close(source);
	if (!port->close(copy) || count < 0 || copied != file->size)
		good = 0;
	content_sha256_end(&context, digest);
	hex_of(digest, sum);
	if (good && !strcmp(sum, file->sha256))
	{
		if (port->log)
		{
			char line[200];

			snprintf(line, sizeof(line), "update: %s is the same as in %s: copied, not downloaded", file->name, where);
			port->log(line);
		}
		test_point(port, "download-after-copy");
		return 1;
	}
	port->remove(part);
	pace->done -= copied;
	return stopped ? -1 : 0;
}

/* a file of the update downloaded to part, going on from what part has, and
checked against the list. 1: part is the file; 0: it is not, and why is in
result */
static int file_download(const struct vita_update_port *port, const struct vita_update_settings *settings,
	const struct vita_update_list *list, const struct vita_update_file *file, const char *part, struct file_pace *pace,
	struct vita_update_result *result)
{
	struct vita_update_request request;
	struct vita_update_reply reply;
	struct file_body body;
	char url[VITA_UPDATE_URL_SIZE], file_sum[VITA_UPDATE_SHA256_SIZE];
	long long have;
	int attempt;

	if (!asset_url(settings, list->tag, file->asset, "", url, sizeof(url)) || !url_allowed(settings, url))
	{
		result_set(result, _vita_update_refused, "The update was refused: a file's address is not one.");
		return 0;
	}
	memset(&reply, 0, sizeof(reply));
	memset(&body, 0, sizeof(body));
	/* (twice at most: a server that takes no Range answers the whole
	file, which is then asked for from its start) */
	for (attempt = 0; attempt < 2; attempt++)
	{
		have = port->size(part);
		if (have > (long long)file->size)
		{
			port->remove(part);
			have = -1;
		}
		if (have == (long long)file->size)
			break;
		memset(&request, 0, sizeof(request));
		memset(&reply, 0, sizeof(reply));
		memset(&body, 0, sizeof(body));
		body.port = port;
		body.file = port->open(part, have > 0 ? _vita_update_open_append : _vita_update_open_write);
		if (!body.file)
		{
			result_set(result, _vita_update_card, "The memory card could not be written.");
			return 0;
		}
		body.room = file->size - (unsigned long long)(have > 0 ? have : 0);
		body.done = &pace->done;
		body.total = pace->total;
		body.progress = pace->progress;
		body.context = pace->context;
		request.url = url;
		request.offset = (unsigned long long)(have > 0 ? have : 0);
		request.body = file_body;
		request.context = &body;
		result->requests++;
		test_point(port, "download-before-file");
		if (!port->fetch(&request, &reply))
			reply.status = 0;
		if (!port->close(body.file))
			body.failed = 1;
		if (request.offset && reply.status == 200)
		{
			/* (the whole file was the answer: none of it was taken) */
			port->remove(part);
			pace->done -= request.offset;
			continue;
		}
		break;
	}
	test_point(port, "download-after-file");
	have = port->size(part);
	if (have != (long long)file->size)
	{
		if (body.over)
		{
			port->remove(part);
			result_set(result, _vita_update_refused, "The update was refused: a file is not the size its list says.");
			return 0;
		}
		if (body.failed)
		{
			result_set(result, _vita_update_card, "The memory card could not be written.");
			return 0;
		}
		if (reply.status && reply.status != 200 && reply.status != 206)
		{
			say(port, "update: the server answered %s%llu for a file", "", (unsigned long long)reply.status);
			if (reply.status == 416)
				port->remove(part);
		}
		result_set(result, _vita_update_interrupted,
			"The download stopped. Try again: it goes on from where it stopped.");
		return 0;
	}
	if (!file_sha256(port, part, file_sum) || strcmp(file_sum, file->sha256))
	{
		port->remove(part);
		say(port, "update: %s does not match its list's SHA-256: removed", file->name, 0);
		result_set(result, _vita_update_refused, "The update was refused: a downloaded file does not match its list.");
		return 0;
	}
	return 1;
}

int vita_update_download(const struct vita_update_port *port, const struct vita_update_settings *settings,
	vita_update_progress progress, void *context, struct vita_update_result *result)
{
	static struct vita_update_list list;
	struct journal journal;
	char sum[VITA_UPDATE_SHA256_SIZE], path[VITA_UPDATE_PATH_SIZE], part[VITA_UPDATE_PATH_SIZE];
	struct file_pace pace;
	unsigned long long total = 0, done = 0, missing = 0;
	long long free_bytes;
	int slot, index;

	memset(result, 0, sizeof(*result));
	if (!offer_load(port, settings, &list, sum, result))
		return result->result;
	if (list.build <= settings->build)
	{
		result_set(result, _vita_update_latest, "This is the newest version.");
		return result->result;
	}
	journal_read(port, &journal, NULL);
	if (journal.staged != NO_SLOT && journal.staged_ready && !strcmp(journal.staged_list, sum))
	{
		result_set(result, _vita_update_ready, "Ready. It starts when you next open Warthog.");
		return result->result;
	}
	/* the slot this app is not running from; one being filled from this same
	list is gone on with, anything else in it is removed first, once the
	journal says the slot is no longer one to go back to */
	slot = journal.active == 0 ? 1 : 0;
	/* (a copy of the app that may not write its own folder has no slots) */
	if (!port->make_folder(port->slot_root) || !update_path(port, path, sizeof(path), slot, NULL, NULL) ||
		!port->make_folder(path))
	{
		result_set(result, _vita_update_card,
			"This copy of Warthog cannot update itself. Install the new VPK with VitaShell.");
		return result->result;
	}
	if (journal.staged != slot || journal.staged_ready || strcmp(journal.staged_list, sum))
	{
		journal.staged = slot;
		journal.staged_ready = 0;
		snprintf(journal.staged_list, sizeof(journal.staged_list), "%s", sum);
		if (journal.previous == slot)
			journal.previous = NO_SLOT;
		memset(&journal.slots[slot], 0, sizeof(journal.slots[slot]));
		if (!journal_write(port, &journal))
		{
			result_set(result, _vita_update_card, "The memory card could not be written.");
			return result->result;
		}
		slot_empty(port, slot);
	}
	for (index = 0; index < list.file_count; index++)
	{
		long long have;

		total += list.files[index].size;
		update_path(port, path, sizeof(path), slot, list.files[index].name, NULL);
		update_path(port, part, sizeof(part), slot, list.files[index].name, ".part");
		have = port->size(path) == (long long)list.files[index].size ? (long long)list.files[index].size : port->size(part);
		if (have > (long long)list.files[index].size)
			have = 0;
		done += have > 0 ? (unsigned long long)have : 0;
	}
	missing = total - done;
	free_bytes = port->free_space ? port->free_space() : -1;
	if (free_bytes >= 0 && (unsigned long long)free_bytes < missing + SPACE_MARGIN)
	{
		result->needed = missing + SPACE_MARGIN;
		result->free_bytes = (unsigned long long)free_bytes;
		snprintf(result->line, sizeof(result->line), "The memory card is full: the update needs %llu MB free, and there are %llu.",
			(result->needed + 1048575) >> 20, result->free_bytes >> 20);
		return result->result = _vita_update_no_space;
	}
	if (progress)
		progress(context, done, total);
	pace.done = done;
	pace.total = total;
	pace.progress = progress;
	pace.context = context;
	for (index = 0; index < list.file_count; index++)
	{
		const struct vita_update_file *file = &list.files[index];
		int copied;

		update_path(port, path, sizeof(path), slot, file->name, NULL);
		update_path(port, part, sizeof(part), slot, file->name, ".part");
		if (port->size(path) == (long long)file->size)
			continue;
		if (port->size(path) >= 0)
			port->remove(path);
		copied = file_reuse(port, &journal, slot, file, part, &pace);
		if (copied < 0)
		{
			result_set(result, _vita_update_interrupted, "The download stopped. Try again: it goes on from where it stopped.");
			return result->result;
		}
		if (copied)
			result->reused++;
		else if (!file_download(port, settings, &list, file, part, &pace, result))
			return result->result;
		if (!port->rename(part, path))
		{
			result_set(result, _vita_update_card, "The memory card could not be written.");
			return result->result;
		}
	}
	/* every file is there and matched: the slot is whole */
	journal.slots[slot].used = 1;
	journal.slots[slot].build = list.build;
	snprintf(journal.slots[slot].version, sizeof(journal.slots[slot].version), "%s", list.version);
	journal.slots[slot].save_format = list.save_format;
	journal.slots[slot].file_count = list.file_count;
	for (index = 0; index < list.file_count; index++)
	{
		snprintf(journal.slots[slot].files[index].name, VITA_UPDATE_NAME_SIZE, "%s", list.files[index].name);
		journal.slots[slot].files[index].size = list.files[index].size;
		memcpy(journal.slots[slot].files[index].sha256, list.files[index].sha256, VITA_UPDATE_SHA256_SIZE);
	}
	journal.staged_ready = 1;
	test_point(port, "download-before-ready");
	if (!journal_write(port, &journal))
	{
		result_set(result, _vita_update_card, "The memory card could not be written.");
		return result->result;
	}
	snprintf(result->version, sizeof(result->version), "%s", list.version);
	result->build = list.build;
	result_set(result, _vita_update_ready, "Ready. It starts when you next open Warthog.");
	say(port, "update: %s is downloaded and checked", list.version, 0);
	return result->result;
}
