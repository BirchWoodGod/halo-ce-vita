/*
H3_IMPORT.H

A player's own Halo 3 files from an Xbox 360 brought in (h3_import.c): a game variant (a custom game type) and a
map variant (a Forge map), as a bare file or inside a save package. Each is read whole by the file readers
(h3_saved_files.h) and refused whole, with the reason, when any check fails. Nothing is sent anywhere.
*/

#ifndef __H3_IMPORT_H
#define __H3_IMPORT_H

#include "cseries.h"

#include <stddef.h>

struct h3sf_game_variant;

enum
{
	_h3_import_none = 0,
	_h3_import_game_variant,
	_h3_import_map_variant,

	H3_IMPORT_WHY_SIZE = 200,
	H3_IMPORT_PATH_SIZE = 900,
};

struct h3_import_result
{
	short kind;
	/* its name, author and description as the file has them (characters past ASCII as '?') */
	char title[64];
	char author[20];
	char description[129];
	/* a map variant's map; a game variant's game type */
	long map_id;
	char game_type[32];
	/* read from inside a save package (not a bare file); the same file had been imported before */
	boolean from_package;
	boolean already;
	/* where it was put, and the name a game or Forge selects it by */
	char path[H3_IMPORT_PATH_SIZE];
	char name[64];
	/* (refused) why */
	char why[H3_IMPORT_WHY_SIZE];
};

/* the file at path imported: read and checked, then kept in the player's own folder for its kind (game variants:
<save root>/gametypes/halo3; map variants: <save root>/forge/imported, where Forge and a game's map variant are
looked for). FALSE: refused, result->why says why */
boolean h3_import_file(
	char const *path,
	struct h3_import_result *result);

/* the same, of bytes already read: a bare saved file, or an Xbox 360 content package whose saved file is taken out
(h3_package.h). path names the source in the log and the reason */
boolean h3_import_bytes(
	char const *path,
	unsigned char const *data,
	size_t size,
	struct h3_import_result *result);

/* the folder imported game variants are kept in */
void h3_import_game_variant_folder(
	char *out,
	size_t size);

/* an imported game variant by its name: the file's name in the folder with its ".mpvr", its title with ".mpvr" after
it, or a path (never a bare name: those are the stock game types'). Read and checked. FALSE: none (why "") or it
doesn't read (why says). stem: the file's name without ".mpvr" */
boolean h3_import_game_variant_find(
	char const *name,
	struct h3sf_game_variant *file,
	char *stem,
	size_t stem_size,
	char *why,
	size_t why_size);

/* (the tests: "@equip import ...") TRUE: one of these */
boolean h3_import_test_command(
	char const *command);

#endif
