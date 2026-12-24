/*
FORGE_AI_TAGS.H

AI characters on the multiplayer maps in Forge (forge_ai_tags.c): their tags
brought in from the player's own campaign maps as a Forge game of a
multiplayer map loads, beside the map's.

SPDX-FileCopyrightText: 2026 BirchWoodGod
SPDX-FileCopyrightText: 2026 The Chupathingy contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/

#ifndef __FORGE_AI_TAGS_H
#define __FORGE_AI_TAGS_H

#include "cseries.h"

/* a pack's category in the Forge menu: AI, CAMPAIGN VEHICLES, CAMPAIGN
OBJECTS */
enum
{
	FORGE_AI_PACK_AI = 0,
	FORGE_AI_PACK_VEHICLES,
	FORGE_AI_PACK_OBJECTS,
};

/* (cache_files.c, the end of scenario_tags_load) the characters brought in,
if this is a Forge game of a multiplayer map; (scenario_tags_unload, after
the texture and sound caches close) all of it let go */
void forge_ai_tags_loaded(
	char const *scenario_name);
void forge_ai_tags_unloaded(
	void);
void forge_ai_tags_map_unloaded(
	void);

/* (forge.c, each update before the session starts) the characters noted at
the map's load brought in, once: TRUE if they were this time; whether they
wait */
boolean forge_ai_tags_update(
	void);
boolean forge_ai_tags_pending(
	void);

/* (cache_files_windows.c, cache_file_read) a read of one of the brought-in
tags' pixels or samples, served at once (*read: whether it was kept); FALSE
if the tag is the map's own */
boolean forge_ai_tags_read(
	long tag_index,
	long offset,
	long size,
	void *buffer,
	boolean *read);

/* whether any characters were brought in with this map */
boolean forge_ai_tags_active(
	void);

/* the campaign map a brought-in tag came from ("b30"), NULL for the map's */
char const *forge_ai_tags_source_map(
	long tag_index);

/* the factions: how many, each one's name and the campaign map its
characters came from (NULL: none of its maps is there, or it could not be
read) */
short forge_ai_tags_faction_count(
	void);
boolean forge_ai_tags_faction(
	short faction,
	char const **name,
	char const **map);
/* a faction's (a pack's) category: FORGE_AI_PACK_*; whether the Forge menu
offers a tag (the map's, a character, or a pack's own object) */
short forge_ai_tags_faction_category(
	short faction);
boolean forge_ai_tags_offered(
	long tag_index);
/* the faction an actor variant (or a pack's object) is one of, NONE */
short forge_ai_tags_faction_of(
	long tag_index);

/* the memory the brought-in tags, pixels and samples hold, and how long
bringing them in took */
unsigned long forge_ai_tags_bytes(
	void);
unsigned long forge_ai_tags_data_bytes(
	void);
unsigned long forge_ai_tags_load_milliseconds(
	void);

/* ---------- other maps' objects (game.forge_full_list) */

/* an object another map has, by its group and tag path */
struct forge_ai_catalog_entry
{
	unsigned long group_tag;
	char path[128];
};

/* (the Forge menu's OTHER MAPS) the objects a map in the maps folder has
that Forge could bring in (map: its short name, "b40"), read from its file
the first time and kept until another map's are asked for: how many, and
the entries (NULL with none). Only the Xbox's maps are read */
long forge_ai_tags_catalog(
	char const *map,
	struct forge_ai_catalog_entry const **entries);
void forge_ai_tags_catalog_forget(
	void);
/* whether a map (its short name) is in the maps folder and is one Forge can
read objects from (an Xbox map) */
boolean forge_ai_tags_map_readable(
	char const *map);

/* (forge.c, a Forge game, between ticks) an object of another map brought
into this one now: its tag, and every tag it reaches (models, shaders,
bitmaps, sounds, effects, projectiles...), read from that map's file as the
factions' are, added to the table after the tags already there; its pixels
and samples in a data file of the cache folder. Its tag index, or NONE
(why says why). A tag this map already has of that group and path is the
map's, and nothing is read */
long forge_ai_tags_import(
	char const *map,
	unsigned long group_tag,
	char const *path,
	char *why,
	int why_size);

/* (shadowrun_content.c, as a map loads) objects of another map brought
into this one: roots, each "<group> <path>", and every tag they reach, as
forge_ai_tags_import brings one, Forge or not. forced_groups (ending with
0, or NULL): groups whose tags are brought in even where this map has one
of that group and path, beside it (the map's own keeps its index and is
the one found by path). How many of the roots that map has (0 or NONE:
nothing brought in; why says why) */
long forge_ai_tags_import_pack(
	char const *map,
	char const *const *roots,
	short root_count,
	unsigned long const *forced_groups,
	char *why,
	int why_size);

/* whether a tag is an object brought in from another map by
forge_ai_tags_import (not a faction's or a tag it reaches) */
boolean forge_ai_tags_imported(
	long tag_index);

#endif
