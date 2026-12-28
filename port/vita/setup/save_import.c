/*
SAVE_IMPORT.C

The older Halo apps' saves copied into Warthog's (save_import.h).

What the game keeps, and what of it is copied (the lists below):

	saves/u/UDATA/<id>/        a profile or a game type the player made;
	                           <id> is its name's hash (the game's
	                           port/linux/src/xbox_xapi.c)
	    SaveMeta.xbx           its name (UTF-16)                      copied
	    blam.sav               the profile (48 bytes and their SHA-1
	                           signature): name, colour, controls,
	                           Halo CE's finished levels                copied
	    blam.lst               the game type (104 bytes, signed)       copied
	    campaign_h2.txt, titles.txt, halo3_profile.txt,
	    service_record.txt     its Halo 2 and Halo 3 progress, looks
	                           and record                              copied
	    savegame*.bin, *.chk   the saved game in progress: an image
	                           of the game's memory, another
	                           program's                               never
	    delta_account.txt      the account the profile is linked to    never
	the files outside the profiles: see shared_files. The old apps keep
	their Forge layouts in <data folder>/forge, Warthog in saves/forge.

A copy goes in two steps, so that the saves folder never holds half of it:

	stage    saves/import.tmp/u/<id>/...   each ticked profile's files
	         saves/import.tmp/f/<n>        each file outside the profiles
	         saves/import.tmp/files.txt    where each <n> goes
	         saves/import.tmp/config.toml  the settings with the old app's
	                                       values, when any were converted
	         every file read back against the old one, every profile's
	         checksum checked; then saves/import.tmp/ready is written
	commit   a profile Warthog has by that name moved to
	         <data folder>/saves-replaced/<id>-<day>[-n]; each staged
	         profile renamed into saves/u/UDATA/; each other file renamed
	         to its place unless Warthog has one there; config.toml kept as
	         config.toml.before-import and the staged one renamed in; then
	         import.tmp is emptied and removed

save_import_recover, at every start: import.tmp with "ready" in it is
committed (every step of the commit can be done again); without it, cleared.
*/

#include "save_import.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum
{
	/* a profile file: 48 bytes, their signature, zeros to 512; a game type's:
	104 bytes and theirs */
	PROFILE_SIGNED_BYTES = 48,
	VARIANT_SIGNED_BYTES = 104,
	PROFILE_SIGNATURE_BYTES = 20,
	/* a name's characters (the game's twelve, and room) */
	NAME_CHARACTERS = 20,
	/* the largest file copied (a Forge layout is the largest, tens of KB) */
	MAXIMUM_FILE_BYTES = 4 * 1024 * 1024,
	MAXIMUM_SHARED_FILES = 160,
	/* room on the card beyond the files' own */
	SPARE_BYTES = 256 * 1024,
};

/* ---------- the lists */

/* a profile's files that are copied. Not on it, and so never copied: the
saved games in progress (savegame.bin, savegame_h2.bin, savegame_custom.bin
and their .chk: images of the game's memory, which only the program that
wrote one reads, and whose size differs from Warthog's), the profile's linked
account (delta_account.txt), and the safe save's own spares (blam.sav.tmp,
blam.sav.bak) */
static const char *const profile_files[] =
{
	"SaveMeta.xbx",
	"blam.sav",
	"campaign_h2.txt",
	"titles.txt",
	"halo3_profile.txt",
	"service_record.txt",
};

/* a game type's */
static const char *const variant_files[] = { "SaveMeta.xbx", "blam.lst" };

enum
{
	/* every file of the folder whose name ends with the name given */
	SHARED_EVERY = 1 << 0,
	/* a Forge layout: only a version Warthog reads */
	SHARED_FORGE = 1 << 1,
	/* in the folder's folders too, one deep (forge/<map>/<name>.hmv) */
	SHARED_FOLDERS = 1 << 2,
	/* names a profile's or game type's folder (u:\UDATA\<id>\): only when
	Warthog has that folder once the copy is done */
	SHARED_POINTER = 1 << 3,
};

/* the files outside the profiles that are copied: their folder in the old
app's data folder, their folder below Warthog's saves, their name. Warthog's
own file of that name is never replaced.

Never copied, as none is on the list (and never_copied names them again, for
a list changed without care): what makes a device one player on Delta
(game_list_player.key, delta_device.key, .cert and .out,
game_list_profile.txt, delta_revoked.bin, the signed lists' caches), the old
apps' friend identity, backups and invites (friends/, *.hfb,
host_invite.txt, join_link.txt), and what is no save: the checkpoint and the
map cache (z/savegame.bin, z/cache*.map), the built-in profiles and game
types (z/saved), the logs, the maps */
static const struct shared_file
{
	const char *from, *to, *name;
	int flags;
} shared_files[] =
{
	{ "saves/t", "t", "player_models.txt", 0 },
	{ "saves/z", "z", "lastprof.txt", SHARED_POINTER },
	{ "saves/z", "z", "lastmpvr.txt", SHARED_POINTER },
	{ "saves/z", "z", "lastmpmp.txt", 0 },
	{ "saves/z", "z", "last_solo.txt", 0 },
	{ "saves/gametypes", "gametypes", ".toml", SHARED_EVERY },
	{ "forge", "forge", ".hmv", SHARED_EVERY | SHARED_FORGE | SHARED_FOLDERS },
	{ "saves/forge", "forge", ".hmv", SHARED_EVERY | SHARED_FORGE | SHARED_FOLDERS },
};

static const char *const never_copied[] =
{
	"game_list", "delta_", "savegame", "identity", "friends", "marks.dat", "invite", "join_link", "cache",
	".key", ".cert", ".out", ".signed", ".hfb", ".chk", ".bin", ".map", ".log", ".tmp", ".bak", ".prev", ".bad",
};

/* ---------- small things */

static void say(const struct save_import_system *system, const char *format, ...)
{
	char line[900];
	va_list arguments;

	if (!system || !system->log)
		return;
	va_start(arguments, format);
	vsnprintf(line, sizeof(line), format, arguments);
	va_end(arguments);
	system->log(line);
}

static void note(struct save_import *import, const char *format, ...)
{
	va_list arguments;

	if (!import || import->note_count >= SAVE_IMPORT_NOTES)
		return;
	va_start(arguments, format);
	vsnprintf(import->notes[import->note_count++], SAVE_IMPORT_NOTE_SIZE, format, arguments);
	va_end(arguments);
}

static int cut(const struct save_import_system *system, const char *name)
{
	return system && system->test_point && system->test_point(system->context, name);
}

static int file_exists(const char *path)
{
	struct stat status;

	return stat(path, &status) == 0;
}

static int is_folder(const char *path)
{
	struct stat status;

	return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

/* a file read whole (for reading only): its bytes, malloc'd, or NULL */
static unsigned char *file_read(const char *path, unsigned long *size)
{
	FILE *file = fopen(path, "rb");
	unsigned char *bytes = NULL;
	long length;

	*size = 0;
	if (!file)
		return NULL;
	if (!fseek(file, 0, SEEK_END) && (length = ftell(file)) >= 0 && length <= MAXIMUM_FILE_BYTES &&
		!fseek(file, 0, SEEK_SET) && (bytes = malloc((size_t)length + 1)) != NULL)
	{
		if (fread(bytes, 1, (size_t)length, file) != (size_t)length)
		{
			free(bytes);
			bytes = NULL;
		}
		else
			*size = (unsigned long)length;
	}
	fclose(file);
	return bytes;
}

static int file_write(const char *path, const unsigned char *bytes, unsigned long size)
{
	FILE *file = fopen(path, "wb");
	int written;

	if (!file)
		return 0;
	written = fwrite(bytes, 1, size, file) == size;
	return fclose(file) == 0 && written;
}

static int name_ends(const char *name, const char *ending)
{
	size_t length = strlen(name), ending_length = strlen(ending);

	return length >= ending_length && !strcmp(name + length - ending_length, ending);
}

static int name_never_copied(const char *name)
{
	char lower[128];
	size_t index;

	for (index = 0; name[index] && index + 1 < sizeof(lower); index++)
		lower[index] = name[index] >= 'A' && name[index] <= 'Z' ? (char)(name[index] + 32) : name[index];
	lower[index] = 0;
	for (index = 0; index < sizeof(never_copied) / sizeof(*never_copied); index++)
	{
		if (never_copied[index][0] == '.' ? name_ends(lower, never_copied[index]) : strstr(lower, never_copied[index]) != NULL)
			return 1;
	}
	return 0;
}

/* ---------- the game's rules for a profile */

struct sha1
{
	unsigned int state[5];
	unsigned long long length;
	unsigned char buffer[64];
	unsigned int buffered;
};

static unsigned int rotate(unsigned int value, int bits)
{
	return value << bits | value >> (32 - bits);
}

static void sha1_block(struct sha1 *sha, const unsigned char *block)
{
	unsigned int words[80], a = sha->state[0], b = sha->state[1], c = sha->state[2], d = sha->state[3], e = sha->state[4];
	int index;

	for (index = 0; index < 16; index++)
		words[index] = (unsigned int)block[index * 4] << 24 | (unsigned int)block[index * 4 + 1] << 16 |
			(unsigned int)block[index * 4 + 2] << 8 | block[index * 4 + 3];
	for (; index < 80; index++)
		words[index] = rotate(words[index - 3] ^ words[index - 8] ^ words[index - 14] ^ words[index - 16], 1);
	for (index = 0; index < 80; index++)
	{
		const unsigned int f = index < 20 ? (b & c) | (~b & d) : index < 40 ? b ^ c ^ d : index < 60 ?
			(b & c) | (b & d) | (c & d) : b ^ c ^ d;
		const unsigned int k = index < 20 ? 0x5A827999u : index < 40 ? 0x6ED9EBA1u : index < 60 ? 0x8F1BBCDCu : 0xCA62C1D6u;
		const unsigned int next = rotate(a, 5) + f + e + k + words[index];

		e = d, d = c, c = rotate(b, 30), b = a, a = next;
	}
	sha->state[0] += a, sha->state[1] += b, sha->state[2] += c, sha->state[3] += d, sha->state[4] += e;
}

static void sha1_update(struct sha1 *sha, const unsigned char *data, unsigned long size)
{
	sha->length += (unsigned long long)size * 8;
	while (size--)
	{
		sha->buffer[sha->buffered++] = *data++;
		if (sha->buffered == 64)
		{
			sha1_block(sha, sha->buffer);
			sha->buffered = 0;
		}
	}
}

/* the game's content signature (xbox_xapi.c's XCalculateSignature): SHA-1
of its title key, the closing zero included, then the bytes */
static void profile_signature(const unsigned char *bytes, unsigned long size, unsigned char *digest)
{
	static const unsigned char key[] = "halo-linux content signature";
	static const unsigned char one = 0x80, zero = 0;
	struct sha1 sha = { { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u }, 0, { 0 }, 0 };
	unsigned char length[8];
	unsigned long long bits;
	int index;

	sha1_update(&sha, key, sizeof(key));
	sha1_update(&sha, bytes, size);
	bits = sha.length;
	sha1_update(&sha, &one, 1);
	while (sha.buffered != 56)
		sha1_update(&sha, &zero, 1);
	for (index = 0; index < 8; index++)
		length[index] = (unsigned char)(bits >> (56 - index * 8));
	sha1_update(&sha, length, 8);
	for (index = 0; index < 20; index++)
		digest[index] = (unsigned char)(sha.state[index / 4] >> (24 - index % 4 * 8));
}

/* a signed file by the game's rule (saved_game_files.c): its first bytes'
signature after them; or, for a file from before the signature, their
CRC-32 as the game's crc.c counts it (no final inversion), which the game
still takes and signs anew */
static int signed_file_valid(const unsigned char *bytes, unsigned long size, unsigned long signed_bytes)
{
	unsigned char digest[PROFILE_SIGNATURE_BYTES];
	unsigned int crc = 0xFFFFFFFFu;
	unsigned long index;
	int bit;

	if (size < signed_bytes + PROFILE_SIGNATURE_BYTES)
		return 0;
	profile_signature(bytes, signed_bytes, digest);
	if (!memcmp(digest, bytes + signed_bytes, sizeof(digest)))
		return 1;
	for (index = 0; index < signed_bytes; index++)
	{
		crc ^= bytes[index];
		for (bit = 0; bit < 8; bit++)
			crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0);
	}
	return crc == ((unsigned int)bytes[signed_bytes] | (unsigned int)bytes[signed_bytes + 1] << 8 |
		(unsigned int)bytes[signed_bytes + 2] << 16 | (unsigned int)bytes[signed_bytes + 3] << 24);
}

int save_import_profile_valid(const unsigned char *profile, unsigned long size)
{
	return signed_file_valid(profile, size, PROFILE_SIGNED_BYTES);
}

/* a profile's folder: FNV-1a over its name's UTF-16 code units, the low 48
bits (xbox_xapi.c's save_name_hash) */
void save_import_profile_id(const unsigned short *name, int count, char *id, int size)
{
	unsigned long long hash = 1469598103934665603ULL;
	int index;

	for (index = 0; index < count && name[index]; index++)
	{
		hash ^= name[index];
		hash *= 1099511628211ULL;
	}
	snprintf(id, (size_t)size, "%012llX", hash & 0xFFFFFFFFFFFFULL);
}

/* a name's UTF-16 code units as UTF-8 */
static void name_text(const unsigned short *name, int count, char *text, size_t size)
{
	size_t used = 0;
	int index;

	for (index = 0; index < count && name[index] && used + 4 < size; index++)
	{
		const unsigned int c = name[index];

		if (c < 0x80)
			text[used++] = (char)c;
		else if (c < 0x800)
		{
			text[used++] = (char)(0xC0 | c >> 6);
			text[used++] = (char)(0x80 | (c & 0x3F));
		}
		else
		{
			text[used++] = (char)(0xE0 | c >> 12);
			text[used++] = (char)(0x80 | (c >> 6 & 0x3F));
			text[used++] = (char)(0x80 | (c & 0x3F));
		}
	}
	text[used] = 0;
}

/* ---------- the scan */

/* a profile's folder in a source read: its name from SaveMeta.xbx, and
whether blam.sav (or the safe save's last good one) is a profile by its
checksum */
static void profile_read(const char *folder, struct save_import_profile *profile)
{
	unsigned short name[NAME_CHARACTERS + 1];
	char path[SAVE_IMPORT_PATH_SIZE];
	unsigned char *bytes;
	unsigned long size, index;

	memset(name, 0, sizeof(name));
	snprintf(path, sizeof(path), "%s/SaveMeta.xbx", folder);
	bytes = file_read(path, &size);
	for (index = 0; bytes && index < NAME_CHARACTERS && index * 2 + 1 < size; index++)
		name[index] = (unsigned short)(bytes[index * 2] | bytes[index * 2 + 1] << 8);
	free(bytes);
	name_text(name, NAME_CHARACTERS, profile->name, sizeof(profile->name));
	save_import_profile_id(name, NAME_CHARACTERS, profile->id, (int)sizeof(profile->id));
	snprintf(path, sizeof(path), "%s/blam.sav", folder);
	bytes = file_read(path, &size);
	profile->valid = name[0] && bytes && save_import_profile_valid(bytes, size);
	free(bytes);
}

static int profile_order(const void *a, const void *b)
{
	const struct save_import_profile *first = a, *second = b;

	return first->source != second->source ? first->source - second->source : strcmp(first->name, second->name);
}

int save_import_scan(struct save_import *import, const struct save_import_system *system)
{
	char folder[SAVE_IMPORT_PATH_SIZE], path[SAVE_IMPORT_PATH_SIZE];
	int source, index, other;

	import->profile_count = 0;
	for (source = 0; source < import->source_count; source++)
	{
		DIR *directory;
		struct dirent *entry;

		snprintf(folder, sizeof(folder), "%s/saves", import->sources[source].folder);
		import->source_found[source] = is_folder(folder);
		snprintf(folder, sizeof(folder), "%s/saves/u/UDATA", import->sources[source].folder);
		directory = opendir(folder);
		while (directory && (entry = readdir(directory)) != NULL && import->profile_count < SAVE_IMPORT_MAXIMUM_PROFILES)
		{
			struct save_import_profile *profile = &import->profiles[import->profile_count];

			if (entry->d_name[0] == '.' || strlen(entry->d_name) >= SAVE_IMPORT_ID_SIZE)
				continue;
			/* (a folder without blam.sav is a game type's, or nothing) */
			snprintf(path, sizeof(path), "%s/%s/blam.sav", folder, entry->d_name);
			if (!file_exists(path))
				continue;
			snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
			memset(profile, 0, sizeof(*profile));
			profile->source = source;
			profile->twin = -1;
			snprintf(profile->folder, sizeof(profile->folder), "%s", entry->d_name);
			profile_read(path, profile);
			/* (a folder with no name is no profile) */
			if (!profile->name[0])
				continue;
			import->profile_count++;
		}
		if (directory)
			closedir(directory);
	}
	qsort(import->profiles, (size_t)import->profile_count, sizeof(import->profiles[0]), profile_order);
	for (index = 0; index < import->profile_count; index++)
	{
		struct save_import_profile *profile = &import->profiles[index];

		snprintf(path, sizeof(path), "%s/saves/u/UDATA/%s", import->data_folder, profile->id);
		profile->clash = is_folder(path);
		for (other = 0; other < index && profile->twin < 0; other++)
		{
			if (import->profiles[other].valid && !strcmp(import->profiles[other].id, profile->id))
				profile->twin = other;
		}
		profile->picked = profile->valid && !profile->clash && profile->twin < 0;
		say(system, "saves: %s's profile \"%s\" (%s)%s%s%s", import->sources[profile->source].app, profile->name,
			profile->folder, profile->valid ? "" : ": its checksum is wrong, not offered", profile->clash ?
			": Warthog has one of that name" : "", profile->twin >= 0 ? ": the same name as another app's" : "");
	}
	if (!import->profile_count)
		say(system, "saves: no older app's profiles on the card");
	return import->profile_count;
}

void save_import_pick(struct save_import *import, int index, int picked)
{
	int other;

	if (index < 0 || index >= import->profile_count || !import->profiles[index].valid)
		return;
	import->profiles[index].picked = picked != 0;
	for (other = 0; picked && other < import->profile_count; other++)
	{
		if (other != index && !strcmp(import->profiles[other].id, import->profiles[index].id))
			import->profiles[other].picked = 0;
	}
}

/* ---------- the copy: staging */

struct staging
{
	struct save_import *import;
	const struct save_import_system *system;
	char saves[SAVE_IMPORT_PATH_SIZE];
	char temporary[SAVE_IMPORT_PATH_SIZE];
	int done, total;
	int shared_count;
	FILE *list;
};

static int fail(struct staging *staging, int error, const char *path)
{
	staging->import->error = error;
	snprintf(staging->import->error_path, sizeof(staging->import->error_path), "%s", path);
	say(staging->system, "saves: %s: %s", error == SAVE_IMPORT_READ_FAILED ? "could not be read" :
		error == SAVE_IMPORT_WRITE_FAILED ? "could not be written" : error == SAVE_IMPORT_CHECK_FAILED ?
		"its copy does not match" : error == SAVE_IMPORT_CUT ? "stopped (a test's cut)" : "no room", path);
	return error;
}

/* one file copied into the staging folder and read back: 0, or the error */
static int stage_file(struct staging *staging, const char *from, const char *to, int profile)
{
	unsigned char *bytes, *back;
	unsigned long size, back_size;
	int same;

	if (cut(staging->system, "file"))
		return fail(staging, SAVE_IMPORT_CUT, to);
	bytes = file_read(from, &size);
	if (!bytes)
		return fail(staging, SAVE_IMPORT_READ_FAILED, from);
	if (profile && !save_import_profile_valid(bytes, size))
	{
		free(bytes);
		return fail(staging, SAVE_IMPORT_CHECK_FAILED, from);
	}
	if (!file_write(to, bytes, size))
	{
		free(bytes);
		return fail(staging, SAVE_IMPORT_WRITE_FAILED, to);
	}
	back = file_read(to, &back_size);
	same = back && back_size == size && !memcmp(back, bytes, size) && (!profile || save_import_profile_valid(back, back_size));
	free(back);
	free(bytes);
	if (!same)
		return fail(staging, SAVE_IMPORT_CHECK_FAILED, to);
	staging->import->files++;
	staging->done++;
	if (staging->system && staging->system->progress)
		staging->system->progress(staging->system->context, staging->done, staging->total);
	return SAVE_IMPORT_OK;
}

static int make_folder(struct staging *staging, const char *path)
{
	if (is_folder(path) || mkdir(path, 0777) == 0)
		return SAVE_IMPORT_OK;
	return fail(staging, SAVE_IMPORT_WRITE_FAILED, path);
}

/* a Forge layout Warthog reads (the game's forge_files.c): "HFRG", a
version from 1 to 7 or 11 to 16 (8 to 10 are Project Ark's game-mode
layouts), and no flag but the first and the third */
static int forge_layout_read(const char *path)
{
	unsigned char head[12];
	FILE *file = fopen(path, "rb");
	unsigned int version, flags;
	int read;

	if (!file)
		return 0;
	read = fread(head, 1, sizeof(head), file) == sizeof(head);
	fclose(file);
	if (!read || memcmp(head, "HFRG", 4))
		return 0;
	version = head[4] | (unsigned int)head[5] << 8;
	flags = head[8] | (unsigned int)head[9] << 8 | (unsigned int)head[10] << 16 | (unsigned int)head[11] << 24;
	return ((version >= 1 && version <= 7) || (version >= 11 && version <= 16)) && !(flags & ~5u);
}

/* the profiles: for each ticked one a folder of its listed files. With
count_only, only counted (files and bytes) */
static int stage_profiles(struct staging *staging, int count_only, unsigned long long *bytes)
{
	struct save_import *import = staging->import;
	char from[SAVE_IMPORT_PATH_SIZE], to[SAVE_IMPORT_PATH_SIZE];
	unsigned int file;
	int index, error;

	for (index = 0; index < import->profile_count; index++)
	{
		const struct save_import_profile *profile = &import->profiles[index];

		if (!profile->picked || !profile->valid)
			continue;
		if (!count_only)
		{
			snprintf(to, sizeof(to), "%s/u/%s", staging->temporary, profile->id);
			if ((error = make_folder(staging, to)) != SAVE_IMPORT_OK)
				return error;
		}
		for (file = 0; file < sizeof(profile_files) / sizeof(*profile_files); file++)
		{
			struct stat status;

			snprintf(from, sizeof(from), "%s/saves/u/UDATA/%s/%s", import->sources[profile->source].folder, profile->folder,
				profile_files[file]);
			if (stat(from, &status) != 0 || !S_ISREG(status.st_mode))
				continue;
			if (count_only)
			{
				staging->total++;
				*bytes += (unsigned long long)status.st_size;
				continue;
			}
			snprintf(to, sizeof(to), "%s/u/%s/%s", staging->temporary, profile->id, profile_files[file]);
			if ((error = stage_file(staging, from, to, !strcmp(profile_files[file], "blam.sav"))) != SAVE_IMPORT_OK)
				return error;
		}
	}
	return SAVE_IMPORT_OK;
}

/* the game types the player made: each source's UDATA folders with a
signed blam.lst, when Warthog has none of that name and none is staged */
static int stage_variants(struct staging *staging, int count_only, unsigned long long *bytes)
{
	struct save_import *import = staging->import;
	char folder[SAVE_IMPORT_PATH_SIZE], from[SAVE_IMPORT_PATH_SIZE], to[SAVE_IMPORT_PATH_SIZE];
	int source, error;
	unsigned int file;

	for (source = 0; source < import->source_count; source++)
	{
		DIR *directory;
		struct dirent *entry;

		snprintf(folder, sizeof(folder), "%s/saves/u/UDATA", import->sources[source].folder);
		directory = opendir(folder);
		while (directory && (entry = readdir(directory)) != NULL)
		{
			struct save_import_profile variant;
			unsigned char *list;
			unsigned long size;
			int valid;

			if (entry->d_name[0] == '.' || strlen(entry->d_name) >= SAVE_IMPORT_ID_SIZE)
				continue;
			snprintf(from, sizeof(from), "%s/%s/blam.lst", folder, entry->d_name);
			list = file_read(from, &size);
			valid = list && signed_file_valid(list, size, VARIANT_SIGNED_BYTES);
			free(list);
			if (!valid)
				continue;
			memset(&variant, 0, sizeof(variant));
			snprintf(from, sizeof(from), "%s/%s", folder, entry->d_name);
			profile_read(from, &variant);
			snprintf(to, sizeof(to), "%s/u/UDATA/%s", staging->saves, variant.id);
			if (!variant.name[0] || is_folder(to))
				continue;
			snprintf(to, sizeof(to), "%s/u/%s", staging->temporary, variant.id);
			if (count_only)
			{
				staging->total += 2;
				*bytes += 1024;
				continue;
			}
			if (is_folder(to))
				continue;
			if ((error = make_folder(staging, to)) != SAVE_IMPORT_OK)
			{
				closedir(directory);
				return error;
			}
			for (file = 0; file < sizeof(variant_files) / sizeof(*variant_files); file++)
			{
				snprintf(from, sizeof(from), "%s/%s/%s", folder, entry->d_name, variant_files[file]);
				snprintf(to, sizeof(to), "%s/u/%s/%s", staging->temporary, variant.id, variant_files[file]);
				if ((error = stage_file(staging, from, to, 0)) != SAVE_IMPORT_OK)
				{
					closedir(directory);
					return error;
				}
			}
			import->variants++;
			say(staging->system, "saves: %s's game type \"%s\"", import->sources[source].app, variant.name);
		}
		if (directory)
			closedir(directory);
	}
	return SAVE_IMPORT_OK;
}

/* whether the folder a last-used file names (u:\UDATA\<id>\) is Warthog's
or staged */
static int pointer_stands(const struct staging *staging, const char *path)
{
	char folder[SAVE_IMPORT_PATH_SIZE], id[SAVE_IMPORT_ID_SIZE];
	unsigned long size;
	unsigned char *bytes = file_read(path, &size);
	int stands = 0;

	if (bytes && size > 9 + 12 && !memcmp(bytes + 1, ":\\UDATA\\", 8) && (bytes[0] == 'u' || bytes[0] == 'U'))
	{
		snprintf(id, sizeof(id), "%.12s", (const char *)bytes + 9);
		if (strspn(id, "0123456789ABCDEFabcdef") == 12)
		{
			snprintf(folder, sizeof(folder), "%s/u/UDATA/%s", staging->saves, id);
			stands = is_folder(folder);
			snprintf(folder, sizeof(folder), "%s/u/%s", staging->temporary, id);
			stands |= is_folder(folder);
		}
	}
	free(bytes);
	return stands;
}

/* one file outside the profiles (relative: its folder and name below the
list entry's), if Warthog has none there and no source before this one gave
one */
static int stage_shared(struct staging *staging, int source, const struct shared_file *entry, const char *relative,
	int count_only, unsigned long long *bytes)
{
	struct save_import *import = staging->import;
	char from[SAVE_IMPORT_PATH_SIZE], to[SAVE_IMPORT_PATH_SIZE], place[240];
	const char *name = strrchr(relative, '/') ? strrchr(relative, '/') + 1 : relative;
	struct stat status;
	int error;

	snprintf(place, sizeof(place), "%s/%s", entry->to, relative);
	snprintf(from, sizeof(from), "%s/%s/%s", import->sources[source].folder, entry->from, relative);
	if (name_never_copied(name) || stat(from, &status) != 0 || !S_ISREG(status.st_mode) ||
		status.st_size > MAXIMUM_FILE_BYTES)
		return SAVE_IMPORT_OK;
	snprintf(to, sizeof(to), "%s/%s", staging->saves, place);
	if (file_exists(to))
		return SAVE_IMPORT_OK;
	if ((entry->flags & SHARED_FORGE) && !forge_layout_read(from))
	{
		if (!count_only)
		{
			import->forge_left++;
			note(import, "Forge layout %s", relative);
			say(staging->system, "saves: %s's Forge layout %s is of a version Warthog does not read: not copied",
				import->sources[source].app, relative);
		}
		return SAVE_IMPORT_OK;
	}
	if (count_only)
	{
		staging->total++;
		*bytes += (unsigned long long)status.st_size;
		return SAVE_IMPORT_OK;
	}
	if ((entry->flags & SHARED_POINTER) && !pointer_stands(staging, from))
		return SAVE_IMPORT_OK;
	if (staging->shared_count >= MAXIMUM_SHARED_FILES)
		return SAVE_IMPORT_OK;
	/* (a source before this one staged the same file: the first is kept) */
	{
		char line[300], wanted[260];
		FILE *list;
		int twice = 0;

		snprintf(to, sizeof(to), "%s/files.txt", staging->temporary);
		snprintf(wanted, sizeof(wanted), " %s\n", place);
		fflush(staging->list);
		list = fopen(to, "r");
		while (list && !twice && fgets(line, sizeof(line), list))
			twice = strchr(line, ' ') && !strcmp(strchr(line, ' '), wanted);
		if (list)
			fclose(list);
		if (twice)
			return SAVE_IMPORT_OK;
	}
	snprintf(to, sizeof(to), "%s/f/%d", staging->temporary, staging->shared_count);
	if ((error = stage_file(staging, from, to, 0)) != SAVE_IMPORT_OK)
		return error;
	fprintf(staging->list, "%d %s\n", staging->shared_count, place);
	staging->shared_count++;
	return SAVE_IMPORT_OK;
}

/* a list entry's folder in a source walked (below: a folder inside it, or
"") for the files whose names end as the entry says */
static int stage_shared_folder(struct staging *staging, int source, const struct shared_file *entry, const char *below,
	int count_only, unsigned long long *bytes)
{
	char folder[SAVE_IMPORT_PATH_SIZE], relative[200];
	DIR *directory;
	struct dirent *item;
	int error = SAVE_IMPORT_OK;

	snprintf(folder, sizeof(folder), "%s/%s%s%s", staging->import->sources[source].folder, entry->from, below[0] ? "/" :
		"", below);
	directory = opendir(folder);
	while (directory && error == SAVE_IMPORT_OK && (item = readdir(directory)) != NULL)
	{
		if (item->d_name[0] == '.' || strlen(item->d_name) > 80)
			continue;
		snprintf(relative, sizeof(relative), "%s%s%s", below, below[0] ? "/" : "", item->d_name);
		if (name_ends(item->d_name, entry->name))
			error = stage_shared(staging, source, entry, relative, count_only, bytes);
		else if ((entry->flags & SHARED_FOLDERS) && !below[0])
			error = stage_shared_folder(staging, source, entry, item->d_name, count_only, bytes);
	}
	if (directory)
		closedir(directory);
	return error;
}

static int stage_shared_files(struct staging *staging, int count_only, unsigned long long *bytes)
{
	struct save_import *import = staging->import;
	unsigned int entry;
	int source, error;

	for (source = 0; source < import->source_count; source++)
	{
		if (!import->source_found[source])
			continue;
		for (entry = 0; entry < sizeof(shared_files) / sizeof(*shared_files); entry++)
		{
			error = shared_files[entry].flags & SHARED_EVERY ? stage_shared_folder(staging, source, &shared_files[entry], "",
				count_only, bytes) : stage_shared(staging, source, &shared_files[entry], shared_files[entry].name,
				count_only, bytes);
			if (error != SAVE_IMPORT_OK)
				return error;
		}
	}
	return SAVE_IMPORT_OK;
}

/* ---------- the copy: the commit, and what a cut one left */

/* a folder's files removed, then the folder (a staging folder's: no folder
inside it) */
static void folder_clear(const char *folder)
{
	char path[SAVE_IMPORT_PATH_SIZE];
	DIR *directory = opendir(folder);
	struct dirent *entry;

	while (directory && (entry = readdir(directory)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name);
		remove(path);
	}
	if (directory)
		closedir(directory);
	rmdir(folder);
}

/* the staging folder emptied and removed: its profile folders, its files */
static void staging_clear(const char *temporary)
{
	char path[SAVE_IMPORT_PATH_SIZE], inside[SAVE_IMPORT_PATH_SIZE];
	DIR *directory;
	struct dirent *entry;

	snprintf(path, sizeof(path), "%s/u", temporary);
	directory = opendir(path);
	while (directory && (entry = readdir(directory)) != NULL)
	{
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
			continue;
		snprintf(inside, sizeof(inside), "%s/%s", path, entry->d_name);
		folder_clear(inside);
	}
	if (directory)
		closedir(directory);
	rmdir(path);
	snprintf(path, sizeof(path), "%s/f", temporary);
	folder_clear(path);
	/* ("ready" last of the files: until then a cut clear is taken up again) */
	snprintf(path, sizeof(path), "%s/files.txt", temporary);
	remove(path);
	snprintf(path, sizeof(path), "%s/config.toml", temporary);
	remove(path);
	snprintf(path, sizeof(path), "%s/ready", temporary);
	remove(path);
	rmdir(temporary);
}

/* a path's folders made, below the saves folder (a/b/c: a and a/b) */
static void make_parents(const char *saves, const char *relative)
{
	char path[SAVE_IMPORT_PATH_SIZE];
	const char *slash = relative;

	while ((slash = strchr(slash, '/')) != NULL)
	{
		snprintf(path, sizeof(path), "%s/%.*s", saves, (int)(slash - relative), relative);
		mkdir(path, 0777);
		slash++;
	}
}

/* the staged copy put in place. Every step can be done again: a commit cut
short is finished by the next one. import (may be NULL: a recovery) takes
what became of each profile. 0, or SAVE_IMPORT_CUT / SAVE_IMPORT_WRITE_FAILED */
static int commit(const char *data_folder, const struct save_import_system *system, struct save_import *import)
{
	char saves[SAVE_IMPORT_PATH_SIZE], temporary[SAVE_IMPORT_PATH_SIZE], from[SAVE_IMPORT_PATH_SIZE],
		to[SAVE_IMPORT_PATH_SIZE], aside[SAVE_IMPORT_PATH_SIZE], line[300];
	DIR *directory;
	struct dirent *entry;
	FILE *list;
	int index, result = SAVE_IMPORT_OK;

	snprintf(saves, sizeof(saves), "%s/saves", data_folder);
	snprintf(temporary, sizeof(temporary), "%s/import.tmp", saves);
	snprintf(to, sizeof(to), "%s/u", saves);
	mkdir(to, 0777);
	snprintf(to, sizeof(to), "%s/u/UDATA", saves);
	mkdir(to, 0777);
	snprintf(from, sizeof(from), "%s/u", temporary);
	directory = opendir(from);
	while (directory && result == SAVE_IMPORT_OK && (entry = readdir(directory)) != NULL)
	{
		int replaced = 0;

		if (entry->d_name[0] == '.')
			continue;
		snprintf(from, sizeof(from), "%s/u/%s", temporary, entry->d_name);
		snprintf(to, sizeof(to), "%s/u/UDATA/%s", saves, entry->d_name);
		if (is_folder(to))
		{
			/* (Warthog's own of that name: aside, by a name not taken) */
			if (cut(system, "aside"))
				result = SAVE_IMPORT_CUT;
			snprintf(aside, sizeof(aside), "%s/saves-replaced", data_folder);
			mkdir(aside, 0777);
			for (index = 0; result == SAVE_IMPORT_OK && index < 100; index++)
			{
				if (index)
					snprintf(aside, sizeof(aside), "%s/saves-replaced/%s-%s-%d", data_folder, entry->d_name, system &&
						system->today ? system->today : "0", index);
				else
					snprintf(aside, sizeof(aside), "%s/saves-replaced/%s-%s", data_folder, entry->d_name, system &&
						system->today ? system->today : "0");
				if (!file_exists(aside))
					break;
			}
			if (result == SAVE_IMPORT_OK && rename(to, aside) != 0)
				result = SAVE_IMPORT_WRITE_FAILED;
			if (result == SAVE_IMPORT_OK)
				say(system, "saves: Warthog's own profile %s moved to %s", entry->d_name, aside);
			replaced = 1;
		}
		if (result == SAVE_IMPORT_OK && cut(system, "place"))
			result = SAVE_IMPORT_CUT;
		if (result == SAVE_IMPORT_OK && rename(from, to) != 0)
			result = SAVE_IMPORT_WRITE_FAILED;
		for (index = 0; result == SAVE_IMPORT_OK && import && index < import->profile_count; index++)
		{
			if (import->profiles[index].picked && !strcmp(import->profiles[index].id, entry->d_name))
			{
				import->profiles[index].result = replaced ? SAVE_IMPORT_PROFILE_REPLACED : SAVE_IMPORT_PROFILE_COPIED;
				import->copied++;
				import->replaced += replaced;
			}
		}
		if (result == SAVE_IMPORT_OK)
			say(system, "saves: profile %s in place", entry->d_name);
	}
	if (directory)
		closedir(directory);
	snprintf(from, sizeof(from), "%s/files.txt", temporary);
	list = result == SAVE_IMPORT_OK ? fopen(from, "r") : NULL;
	while (list && result == SAVE_IMPORT_OK && fgets(line, sizeof(line), list))
	{
		char *relative = strchr(line, ' ');

		line[strcspn(line, "\r\n")] = 0;
		if (!relative || strstr(relative, ".."))
			continue;
		*relative++ = 0;
		snprintf(from, sizeof(from), "%s/f/%s", temporary, line);
		snprintf(to, sizeof(to), "%s/%s", saves, relative);
		if (!file_exists(from))
			continue;
		if (cut(system, "shared"))
			result = SAVE_IMPORT_CUT;
		else if (file_exists(to))
			remove(from);
		else
		{
			make_parents(saves, relative);
			if (rename(from, to) != 0)
				result = SAVE_IMPORT_WRITE_FAILED;
			else
				say(system, "saves: %s in place", relative);
		}
	}
	if (list)
		fclose(list);
	/* the settings: Warthog's kept beside them, the staged ones in */
	snprintf(from, sizeof(from), "%s/config.toml", temporary);
	if (result == SAVE_IMPORT_OK && file_exists(from))
	{
		snprintf(to, sizeof(to), "%s/config.toml", data_folder);
		snprintf(aside, sizeof(aside), "%s/config.toml.before-import", data_folder);
		if (cut(system, "settings"))
			result = SAVE_IMPORT_CUT;
		else
		{
			if (file_exists(to))
			{
				remove(aside);
				if (rename(to, aside) != 0)
					result = SAVE_IMPORT_WRITE_FAILED;
			}
			if (result == SAVE_IMPORT_OK && cut(system, "settings in"))
				result = SAVE_IMPORT_CUT;
			if (result == SAVE_IMPORT_OK && rename(from, to) != 0)
				result = SAVE_IMPORT_WRITE_FAILED;
			if (result == SAVE_IMPORT_OK)
				say(system, "saves: the old settings' values in config.toml (Warthog's own kept as config.toml.before-import)");
		}
	}
	if (result == SAVE_IMPORT_OK && cut(system, "clear"))
		result = SAVE_IMPORT_CUT;
	if (result == SAVE_IMPORT_OK)
		staging_clear(temporary);
	return result;
}

int save_import_recover(const char *data_folder, const struct save_import_system *system)
{
	char temporary[SAVE_IMPORT_PATH_SIZE], ready[SAVE_IMPORT_PATH_SIZE];

	snprintf(temporary, sizeof(temporary), "%s/saves/import.tmp", data_folder);
	if (!is_folder(temporary))
		return 0;
	snprintf(ready, sizeof(ready), "%s/ready", temporary);
	if (file_exists(ready))
	{
		say(system, "saves: a copy of old saves was cut short after it was checked: finishing it");
		if (commit(data_folder, system, NULL) != SAVE_IMPORT_OK)
			say(system, "saves: it could not be finished now; the next start tries again");
	}
	else
	{
		say(system, "saves: a copy of old saves was cut short before it was checked: cleared, nothing of it kept");
		staging_clear(temporary);
	}
	return 1;
}

int save_import_copy(struct save_import *import, const struct save_import_system *system)
{
	struct staging staging;
	char path[SAVE_IMPORT_PATH_SIZE];
	unsigned long long bytes = 0;
	long long free_bytes;
	int error;

	memset(&staging, 0, sizeof(staging));
	staging.import = import;
	staging.system = system;
	import->error = SAVE_IMPORT_OK;
	import->error_path[0] = 0;
	import->copied = import->replaced = import->files = import->variants = 0;
	import->settings_converted = import->settings_kept = import->settings_left = import->buttons_left = 0;
	import->forge_left = import->note_count = 0;
	snprintf(staging.saves, sizeof(staging.saves), "%s/saves", import->data_folder);
	snprintf(staging.temporary, sizeof(staging.temporary), "%s/import.tmp", staging.saves);
	save_import_recover(import->data_folder, system);
	stage_profiles(&staging, 1, &bytes);
	stage_variants(&staging, 1, &bytes);
	stage_shared_files(&staging, 1, &bytes);
	if (!staging.total)
	{
		say(system, "saves: nothing to copy");
		return SAVE_IMPORT_OK;
	}
	free_bytes = system && system->free_space ? system->free_space(import->data_folder) : -1;
	if (free_bytes >= 0 && (unsigned long long)free_bytes < bytes + SPARE_BYTES)
		return fail(&staging, SAVE_IMPORT_NO_SPACE, import->data_folder);
	say(system, "saves: copying %d files, %llu bytes", staging.total, bytes);
	mkdir(import->data_folder, 0777);
	if ((error = make_folder(&staging, staging.saves)) != SAVE_IMPORT_OK ||
		(error = make_folder(&staging, staging.temporary)) != SAVE_IMPORT_OK)
		return error;
	snprintf(path, sizeof(path), "%s/u", staging.temporary);
	error = make_folder(&staging, path);
	snprintf(path, sizeof(path), "%s/f", staging.temporary);
	if (error == SAVE_IMPORT_OK)
		error = make_folder(&staging, path);
	snprintf(path, sizeof(path), "%s/files.txt", staging.temporary);
	if (error == SAVE_IMPORT_OK && !(staging.list = fopen(path, "w")))
		error = fail(&staging, SAVE_IMPORT_WRITE_FAILED, path);
	if (error == SAVE_IMPORT_OK)
		error = stage_profiles(&staging, 0, &bytes);
	if (error == SAVE_IMPORT_OK)
		error = stage_variants(&staging, 0, &bytes);
	if (error == SAVE_IMPORT_OK)
		error = stage_shared_files(&staging, 0, &bytes);
	if (staging.list && fclose(staging.list) != 0 && error == SAVE_IMPORT_OK)
		error = fail(&staging, SAVE_IMPORT_WRITE_FAILED, path);
	if (error == SAVE_IMPORT_OK && cut(system, "settings staged"))
		error = fail(&staging, SAVE_IMPORT_CUT, "settings");
	snprintf(path, sizeof(path), "%s/config.toml", staging.temporary);
	if (error == SAVE_IMPORT_OK && !save_import_settings_stage(import, system, path))
		error = fail(&staging, SAVE_IMPORT_WRITE_FAILED, path);
	if (error == SAVE_IMPORT_OK && cut(system, "ready"))
		error = fail(&staging, SAVE_IMPORT_CUT, "ready");
	snprintf(path, sizeof(path), "%s/ready", staging.temporary);
	if (error == SAVE_IMPORT_OK && !file_write(path, (const unsigned char *)"ready\n", 6))
		error = fail(&staging, SAVE_IMPORT_WRITE_FAILED, path);
	if (error == SAVE_IMPORT_OK)
	{
		error = commit(import->data_folder, system, import);
		if (error != SAVE_IMPORT_OK)
			fail(&staging, error, "the copy's last step");
	}
	/* (a copy that failed leaves nothing; a test's cut leaves what a power
	cut would, for save_import_recover) */
	if (error != SAVE_IMPORT_OK && error != SAVE_IMPORT_CUT)
	{
		snprintf(path, sizeof(path), "%s/ready", staging.temporary);
		if (!file_exists(path))
			staging_clear(staging.temporary);
	}
	if (error == SAVE_IMPORT_OK)
		say(system, "saves: %d profiles copied (%d in place of Warthog's own), %d files; settings: %d brought across, %d "
			"left as Warthog has them, %d with no match", import->copied, import->replaced, import->files,
			import->settings_converted, import->settings_kept, import->settings_left);
	return error;
}
