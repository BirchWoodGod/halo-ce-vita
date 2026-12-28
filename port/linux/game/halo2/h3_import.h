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

/* ---------- exporting for an Xbox 360 */

/* a game type written as an Xbox 360 game variant file at path: an imported one by its "<name>.mpvr" (written back as
it came), or a built-in variant of the level loaded, "<type> <name>" (slayer, oddball, ctf, assault, infection, king,
territories, juggernaut, vip). FALSE, why said */
boolean h3_export_game_variant(
	char const *name,
	char const *path,
	char *why,
	size_t why_size);

/* a bare saved file (a game or map variant, checked whole) put in an Xbox 360 content package at out, under the name
Halo 3 gives its type's file and with its title as the package's: the package's tables and hashes made, not signed (a
360 takes it once the player's own tools have signed it with the console's key; this engine never signs). FALSE, why */
boolean h3_export_package(
	char const *in,
	char const *out,
	char *why,
	size_t why_size);

/* Forge's "export ..." (and the tests' "@equip export ..."): "map [<layout>] <file>" (h3_map_variant_export_x360),
"gametype <type> <name> <file>" or "gametype <name>.mpvr <file>", "package <saved file> <package>". FALSE, why */
boolean h3_export_command(
	char const *rest,
	char *why,
	size_t why_size);

/* ---------- the menus' import and export

Forge's menu rows work in two folders of the player's own, made when first asked for:
<save root>/forge/from_xbox360, where the player puts saved files or save packages copied from a 360 (or the folder
HALO_H3_IMPORT_FOLDER names), and <save root>/forge/for_xbox360, where exports are written. */

void h3_import_inbox_folder(
	char *out,
	size_t size);
void h3_export_outbox_folder(
	char *out,
	size_t size);

struct h3_import_summary
{
	/* files in the folder; of them newly kept, kept before, refused */
	long found, imported, already, refused;
	/* (of the kept ones) */
	long map_variants, game_variants;
	/* the last refused file's name and why */
	char refused_name[64];
	char why[H3_IMPORT_WHY_SIZE];
};

/* every file in the inbox imported (h3_import_file): each read and checked on its own, a refused one logged with its
reason and left where it is. FALSE: the folder can't be read */
boolean h3_import_inbox(
	struct h3_import_summary *summary);

struct h3_export_summary
{
	/* files written: the layout's map variant (0 or 1), packages, game variants; and what could not be */
	long map_variants, packages, game_variants, failed;
	/* the last failure's reason */
	char why[H3_IMPORT_WHY_SIZE];
	char folder[H3_IMPORT_PATH_SIZE];
};

/* the menus' export, into the outbox: the layout (a saved one's name or title; "" the map variant chosen; NULL none)
as an Xbox 360 map variant file <layout>.mvar and a package <layout>.pkg of it, and under gametypes/ every imported
game variant as it came and every built-in variant of the level loaded, each <name>.mpvr. Nothing is signed.
FALSE: nothing written */
boolean h3_export_outbox(
	char const *layout,
	struct h3_export_summary *summary);

/* (the tests: "@equip import ..." and "@equip export ...") TRUE: one of these */
boolean h3_import_test_command(
	char const *command);

#endif
