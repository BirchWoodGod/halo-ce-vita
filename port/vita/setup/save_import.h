/*
SAVE_IMPORT.H

The saves of the Halo apps that came before Warthog on this memory card,
copied into Warthog's (save_import.c): Halo CE Vita's (ux0:data/haloce-vita),
Project Ark's (ux0:data/project-ark) and, for the release, a Warthog Dev's
(ux0:data/warthog-vita-dev). Each keeps its saves as Warthog does: a saves
folder with a folder for each profile (u/UDATA/<id>/), the same files in the
same formats.

- Only a copy. The old folders are opened for reading and nothing in them is
  written, renamed or deleted: the old apps go on working.
- Only by a list. A profile's own files (its name, the profile with its
  Halo CE progress, its Halo 2, Halo 3 and per-game settings and records),
  the player's game types, Forge layouts and last-used choices: the names
  and patterns in save_import.c. Anything not on the list is left where it
  is: the saved games in progress (images of another program's memory), the
  files that make a device one player on Delta, the maps, the caches.
- Whole or not at all. Everything is first written under
  <saves>/import.tmp/ and read back: each file against the old one, each
  profile's checksum by the game's own rule. Only then do the folders take
  their places, each by one rename; a copy cut short at any point leaves the
  saves folder as it was, or with whole profiles only, and the next start's
  save_import_recover finishes or clears what is left.
- Nothing of Warthog's is lost. A profile Warthog already has by that name
  is kept unless the player picked the old one; then Warthog's own is moved
  to <data folder>/saves-replaced/, not deleted. A file of Warthog's own
  outside the profiles is never replaced.

Plain C with no Vita in it: tests/save_import_test.c runs it on a PC.
*/

#ifndef WARTHOG_VITA_SAVE_IMPORT_H
#define WARTHOG_VITA_SAVE_IMPORT_H

enum
{
	SAVE_IMPORT_MAXIMUM_SOURCES = 6,
	SAVE_IMPORT_MAXIMUM_PROFILES = 48,
	SAVE_IMPORT_NAME_SIZE = 48,
	SAVE_IMPORT_ID_SIZE = 16,
	SAVE_IMPORT_PATH_SIZE = 512,
	SAVE_IMPORT_NOTES = 24,
	SAVE_IMPORT_NOTE_SIZE = 96,
};

/* why a copy did not happen */
enum
{
	SAVE_IMPORT_OK,
	/* the card has too little room */
	SAVE_IMPORT_NO_SPACE,
	/* an old file could not be read */
	SAVE_IMPORT_READ_FAILED,
	/* a file or folder of the copy could not be written */
	SAVE_IMPORT_WRITE_FAILED,
	/* a copy read back was not the old file, or a profile's checksum wrong */
	SAVE_IMPORT_CHECK_FAILED,
	/* stopped at a test's point, as a power cut would stop it */
	SAVE_IMPORT_CUT,
};

/* what became of a profile */
enum
{
	SAVE_IMPORT_PROFILE_NOT_COPIED,
	SAVE_IMPORT_PROFILE_COPIED,
	/* copied, and Warthog's own of that name moved to saves-replaced */
	SAVE_IMPORT_PROFILE_REPLACED,
};

struct save_import_source
{
	/* the old app's data folder (no closing slash), and the name the player
	knows the app by */
	const char *folder;
	const char *app;
};

struct save_import_profile
{
	int source;
	/* the profile's folder there, and the folder it has in Warthog: the
	name's, by the game's rule */
	char folder[SAVE_IMPORT_ID_SIZE];
	char id[SAVE_IMPORT_ID_SIZE];
	/* its name (UTF-8) */
	char name[SAVE_IMPORT_NAME_SIZE];
	/* its checksum is right: it can be copied */
	int valid;
	/* Warthog has a profile of this name */
	int clash;
	/* a source before this one has a profile of this name: the index */
	int twin;
	/* ticked to copy (the scan ticks every valid one that clashes with
	nothing) */
	int picked;
	int result;
};

struct save_import_system
{
	void (*log)(const char *line);
	/* the free bytes of the device that holds path, or -1; may be NULL */
	long long (*free_space)(const char *path);
	/* (tests) called at each step of a copy, by its name; nonzero stops the
	copy right there, as a power cut would. May be NULL */
	int (*test_point)(void *context, const char *name);
	/* called as the copy goes, done of total files; may be NULL */
	void (*progress)(void *context, int done, int total);
	void *context;
	/* today as YYYYMMDD, for a replaced profile's folder */
	const char *today;
};

struct save_import
{
	/* Warthog's data folder (no closing slash): its saves are saves/, its
	settings config.toml */
	const char *data_folder;
	struct save_import_source sources[SAVE_IMPORT_MAXIMUM_SOURCES];
	int source_count;
	/* whether a source's folder is there, with a saves folder */
	int source_found[SAVE_IMPORT_MAXIMUM_SOURCES];
	struct save_import_profile profiles[SAVE_IMPORT_MAXIMUM_PROFILES];
	int profile_count;

	/* after a copy */
	int error;
	char error_path[SAVE_IMPORT_PATH_SIZE];
	int copied, replaced, files;
	/* the player's own game types brought along */
	int variants;
	/* the old settings brought across, and those with no match */
	int settings_converted, settings_kept, settings_left;
	/* the player's button changes, which have no match */
	int buttons_left;
	/* Forge layouts of versions Warthog does not read */
	int forge_left;
	/* what was not carried over, by name, for the log and the list */
	char notes[SAVE_IMPORT_NOTES][SAVE_IMPORT_NOTE_SIZE];
	int note_count;
};

/* what a copy cut short left under the data folder, finished (every
profile was already checked: they take their places) or cleared; called at
every start, before anything else looks at the saves. 1 if there was
something */
int save_import_recover(const char *data_folder, const struct save_import_system *system);

/* the sources looked at (read only): their profiles, named, checked, and
ticked when nothing in Warthog has their name. The profiles found */
int save_import_scan(struct save_import *import, const struct save_import_system *system);

/* a profile ticked or not; ticking one unticks any other of its name */
void save_import_pick(struct save_import *import, int profile, int picked);

/* the ticked profiles and the files outside the profiles copied, and the old
settings converted: SAVE_IMPORT_OK, or why not (import->error too) */
int save_import_copy(struct save_import *import, const struct save_import_system *system);

/* (save_settings.c, for save_import_copy) the first source's settings.txt
whose values map onto Warthog's settings written into a copy of Warthog's
config.toml at staged, when any does; the counts into import. 0 only when
that file could not be written */
int save_import_settings_stage(struct save_import *import, const struct save_import_system *system, const char *staged);

/* (tests) a profile file's checksum by the game's rule: 1 right */
int save_import_profile_valid(const unsigned char *profile, unsigned long size);
/* (tests) the folder a profile of this name (UTF-16 code units, count of
them) has */
void save_import_profile_id(const unsigned short *name, int count, char *id, int size);

#endif
