/*
FORGE_X360.INC

Halo 3's Forge menu rows for a player's own Xbox 360 files (included by forge.c, for its statics; the reading, the
checking and the writing are halo2/h3_import.c's and halo2/h3_map_variant.c's):

- IMPORT XBOX 360 FILES: every file in the player's <save root>/forge/from_xbox360 folder - saved game variants and
  Forge maps, bare or in their save packages - read through the validator and kept. A file that fails is refused
  whole, with why, and the rest still go.
- XBOX 360 MAP: the imported map variants of the map played, one chosen at a time (or none). The chosen one is what
  the map's games are played on from their next start; chosen twice in a row, the Forge game starts again on it now.
- EXPORT FOR XBOX 360: the layout as saved, and the game types, written as Xbox 360 files in
  <save root>/forge/for_xbox360. Nothing is signed.

Importing and exporting are each machine's own files: any machine may, and nothing of them is sent. Which map variant
a network game is played on is the host's alone: a joined machine is told so, and plays on the one the host sends it
(halo2/h3_map_variant_net.c). A host's choice counts from its next game, when the joined machines are sent it.

Tests: forge import (no file) | forge export (no words) | forge variant next | forge variant load | forge variant list.

SPDX-FileCopyrightText: 2026 BirchWoodGod
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifdef HALO_HALO2

#define FORGE_X360_MAXIMUM_LISTED 32

/* ---------- globals */

static struct
{
	short count;
	unsigned long listed_time;
	struct h3_map_variant_name names[FORGE_X360_MAXIMUM_LISTED];
} forge_x360;

/* ---------- private code */

/* the imported map variants of the map played, read again; how many */
static short forge_x360_list(
	void)
{
	forge_x360.count = (short)(forge_halo3_active() ? h3_map_variant_imported_list(h3_forge_map(), forge_x360.names,
		FORGE_X360_MAXIMUM_LISTED) : 0);
	forge_x360.listed_time = system_milliseconds();
	return forge_x360.count;
}

/* which of the listed ones is chosen (NONE: none of them) */
static short forge_x360_chosen(
	void)
{
	char const *selected = h3_map_variant_selected();
	short index;

	for (index = 0; selected && selected[0] && index < forge_x360.count; index++)
	{
		if (!_stricmp(selected, forge_x360.names[index].file))
			return index;
	}
	return NONE;
}

/* (the menu's view) whether the session has these rows (a Halo 3 map's), the chosen imported map variant's title,
"" for none; how many there are to choose from */
static short forge_x360_view(
	char *title,
	int title_size,
	boolean *rows)
{
	short chosen;

	title[0] = 0;
	*rows = forge_halo3_active();
	if (!*rows)
		return 0;
	/* (asked every frame the menu is open: the folder is read again a little later, and by every row's action) */
	if (system_milliseconds() - forge_x360.listed_time > 3000)
		forge_x360_list();
	chosen = forge_x360_chosen();
	if (chosen != NONE)
		snprintf(title, (size_t)title_size, "%s", forge_x360.names[chosen].title);
	return forge_x360.count;
}

/* (the tests' "forge variant list") the map's imported map variants in the log */
static void forge_x360_log(
	void)
{
	short count = forge_x360_list(), chosen = forge_x360_chosen(), index;

	for (index = 0; index < count; index++)
	{
		platform_log("forge: imported map variant %d: %s \"%s\"%s", (int)index, forge_x360.names[index].file,
			forge_x360.names[index].title, index == chosen ? " (chosen)" : "");
	}
	platform_log("forge: %d imported map variants of this map", (int)count);
}

static void forge_x360_import(
	void)
{
	struct h3_import_summary summary;
	char folder[H3_IMPORT_PATH_SIZE];

	if (!halo3_mode_active())
	{
		forge_menu_notice("%s", "Xbox 360 files are for Halo 3's maps.");
		return;
	}
	h3_import_inbox_folder(folder, sizeof(folder));
	if (!h3_import_inbox(&summary))
		forge_menu_notice("Import: %s", summary.why);
	else if (!summary.found)
		forge_menu_notice("%s", "Import: no files in the save folder's forge/from_xbox360.");
	else if (summary.refused)
		forge_menu_notice("Import: %ld new, %ld here already, %ld refused (%s: %s)", summary.imported, summary.already,
			summary.refused, summary.refused_name, summary.why);
	else
		forge_menu_notice("Import: %ld new, %ld here already (%ld maps, %ld game types)", summary.imported, summary.already,
			summary.map_variants, summary.game_variants);
	platform_log("forge: IMPORT XBOX 360 FILES: %ld files in %s: %ld new, %ld here already, %ld refused; %d map variants of this map",
		summary.found, folder, summary.imported, summary.already, summary.refused, (int)forge_x360_list());
}

/* the next of the map's imported map variants chosen, after the last none again */
static void forge_x360_next(
	void)
{
	short chosen;

	if (forge_net_host_only("Choosing the map variant"))
	{
		platform_log("forge: XBOX 360 MAP: refused on a joined machine (the host's)");
		return;
	}
	if (!forge_x360_list())
	{
		forge_menu_notice("%s", "No imported Xbox 360 map of this map. IMPORT XBOX 360 FILES reads them.");
		return;
	}
	chosen = forge_x360_chosen();
	chosen = (short)(chosen == NONE ? 0 : chosen + 1 < forge_x360.count ? chosen + 1 : NONE);
	h3_map_variant_select(chosen == NONE ? "" : forge_x360.names[chosen].file);
	if (chosen == NONE)
		forge_menu_notice("%s", "Xbox 360 map: none. The map as it is, from the next game.");
	else
		forge_menu_notice("Xbox 360 map: \"%s\", from the next game. Y starts on it now.", forge_x360.names[chosen].title);
	platform_log("forge: XBOX 360 MAP: %s%s%s chosen (%d of this map imported)", chosen == NONE ? "none" : "\"",
		chosen == NONE ? "" : forge_x360.names[chosen].title, chosen == NONE ? "" : "\"", (int)forge_x360.count);
}

/* the Forge game started again on the chosen map variant (a network host: its next game is) */
static void forge_x360_load(
	void)
{
	char why[FORGE_STORE_WHY_SIZE];
	short chosen;

	if (forge_net_host_only("Loading a map variant"))
	{
		platform_log("forge: XBOX 360 MAP: load refused on a joined machine (the host's)");
		return;
	}
	forge_x360_list();
	chosen = forge_x360_chosen();
	if (forge_net_host())
	{
		forge_menu_notice("%s", "A network game changes map variant with its next game: END GAME, then start it again.");
		platform_log("forge: XBOX 360 MAP: a network host's choice is played from its next game");
		return;
	}
	why[0] = 0;
	if (forge_menu_map() == NONE || !forge_game_start(forge_menu_map(), NULL, why, sizeof(why)))
		forge_menu_notice("%s", why[0] ? why : "The map can't be started again.");
	else
		platform_log("forge: XBOX 360 MAP: the Forge game starts again on %s%s", chosen == NONE ? "the map as it is" : "",
			chosen == NONE ? "" : forge_x360.names[chosen].title);
}

static void forge_x360_export(
	void)
{
	struct h3_export_summary summary;
	char layout[FORGE_FILE_NAME_SIZE];
	boolean saved = forge_halo3_active() && forge_globals.variant_file[0];

	if (!halo3_mode_active())
	{
		forge_menu_notice("%s", "Xbox 360 files are for Halo 3's maps.");
		return;
	}
	snprintf(layout, sizeof(layout), "%.*s", forge_halo3_name_length(forge_globals.variant_file), forge_globals.variant_file);
	h3_export_outbox(saved ? layout : NULL, &summary);
	if (summary.map_variants)
		forge_menu_notice("Exported \"%s\" and %ld game types to forge/for_xbox360 (not signed).", layout, summary.game_variants);
	else if (!saved)
		forge_menu_notice("Exported %ld game types. SAVE the layout first to export the map.", summary.game_variants);
	else
		forge_menu_notice("Map not exported: %s (%ld game types written)", summary.why, summary.game_variants);
	platform_log("forge: EXPORT FOR XBOX 360: layout %s: %ld map variant, %ld package, %ld game variants in %s%s%s",
		saved ? layout : "(not saved)", summary.map_variants, summary.packages, summary.game_variants, summary.folder,
		summary.failed ? "; not written: " : "", summary.failed ? summary.why : "");
}

#else

static short forge_x360_view(char *title, int title_size, boolean *rows) { (void)title_size; title[0] = 0; *rows = FALSE; return 0; }
static void forge_x360_import(void) { }
static void forge_x360_next(void) { }
static void forge_x360_load(void) { }
static void forge_x360_export(void) { }

#endif
