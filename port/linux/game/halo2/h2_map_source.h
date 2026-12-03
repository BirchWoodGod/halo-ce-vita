/*
H2_MAP_SOURCE.H

Where a Halo 2 level comes from - the "map source" - and what the Halo 2
side may rely on from it. Two sources today:

- the Xbox's: a retail Xbox Halo 2 map (cache version 8, build
  02.09.27.09809), its tags as the Xbox engine laid them out, its bitmaps'
  pixels and its sounds' samples in the map's own resources or in
  mainmenu.map, shared.map and single_player_shared.map beside it (a
  resource reference's top two bits pick the file);
- MCC's: a PC Halo 2 map of the Master Chief Collection (cache version 13),
  zlib chunks, its tags in MCC's (H2EK) layout, shared tags listed by the
  map and kept in shared.map, its bitmaps' pixels in textures.dat.

h2_cache.c reads both (h2_cache.h: the tag index, the tag data, the
resources). This file is the one place that says how they differ for the
code above it:

- features: what a source has (string ids' text, the globals' language
  packs, every structure BSP readable at once, pixels in textures.dat...);
- layouts: the few tag fields whose offsets or element sizes differ
  between the sources' tag layouts and that the Halo 2 side reads;
- subsystems: which of the Halo 2 side's makers (its HUD, bipeds, weapons,
  effects...) are known to work on a source's tags. A maker written against
  MCC's layouts asks here before it reads an Xbox map, and is skipped (the
  level keeps its stand-ins) where it is not known to - so a new source, or
  another engine's Halo 2 side, is brought up one subsystem at a time.

HALO_H2_SUBSYSTEMS (testing) changes the subsystems table for a run: a
comma-separated list of subsystem names, each "name" (on), "-name" (off),
or "all" / "none" first.
*/

#ifndef __H2_MAP_SOURCE_H
#define __H2_MAP_SOURCE_H

#include "cseries.h"

struct h2_cache;

/* ---------- constants */

enum h2_map_source_kind
{
	_h2_map_source_xbox,
	_h2_map_source_mcc,
	k_h2_map_source_kind_count
};

enum h2_map_feature
{
	/* a bitmap's pixels in textures.dat, linear, mips largest first (MCC);
	else in the map's resources as the Xbox stored them */
	_h2_map_feature_textures_dat,
	/* a resource reference with no file in its top bits is the file the tag
	holding it is in (MCC's shared tags); the Xbox's names its file always */
	_h2_map_feature_resource_file_by_tag,
	/* every structure BSP's tags readable at once (MCC: BSPs are tags as any);
	the Xbox's are loaded one at a time into one room */
	_h2_map_feature_bsps_as_tags,
	/* string ids' text (both: MCC's header at 0x30, the Xbox's at 0x164) */
	_h2_map_feature_string_ids,
	/* the globals' language packs (the unicode string lists' text) */
	_h2_map_feature_localized_strings,
	k_h2_map_feature_count
};

/* the Halo 2 side's makers, each known to work per source (or not yet) */
enum h2_map_subsystem
{
	_h2_map_subsystem_campaign_bsps,  /* a mission's every structure BSP made (h2_level.c bsps_gather) */
	_h2_map_subsystem_world_ahead,    /* the next BSPs read on a thread meanwhile, the world read at load */
	_h2_map_subsystem_hud,            /* Halo 2's HUD (h2_hud_make.c) */
	_h2_map_subsystem_bipeds,         /* Halo 2's bipeds (h2_biped.c) */
	_h2_map_subsystem_weapons,        /* Halo 2's weapons (h2_weapons.c) */
	_h2_map_subsystem_effects,        /* Halo 2's effects (h2_effects.c) */
	_h2_map_subsystem_decorators,     /* the BSP's decorators (h2_level.c) */
	_h2_map_subsystem_loading,        /* the loading screen's picture (h2_loading.c) */
	_h2_map_subsystem_script_text,    /* the scripts' text (h2_script_text.c) */
	_h2_map_subsystem_tag_window,     /* tags read on demand during play (h2_tag_window.c) */
	_h2_map_subsystem_emblems,        /* the players' emblems from shared.map (h2_emblem.c) */
	_h2_map_subsystem_bump_sidecar,   /* bump maps at the PC tier's size (h2_texture_sidecar.c) */
	_h2_map_subsystem_texture_sidecar,/* the PC tier's big textures beside the level */
	_h2_map_subsystem_bands,          /* derived band bitmaps */
	_h2_map_subsystem_described,      /* derived bitmaps described at make, made at load */
	k_h2_map_subsystem_count
};

/* ---------- structures */

/* the tag fields whose layout differs between the sources */
struct h2_map_layout
{
	/* a bitmap's data block (bitm +0x44): an element's size, and in it its
	resource reference and its stored bytes */
	unsigned long bitmap_data_size;
	unsigned long bitmap_data_reference;
	unsigned long bitmap_data_bytes;
	/* the lightmaps' default brightness and saturation (a source's pages are
	stored brighter or darker) */
	float lightmap_scale;
	float lightmap_saturation;
	float lightmap_gamma;
};

/* ---------- prototypes/H2_MAP_SOURCE.C */

enum h2_map_source_kind h2_map_source_kind(
	struct h2_cache const *cache);
char const *h2_map_source_name(
	enum h2_map_source_kind kind);

boolean h2_map_source_has(
	struct h2_cache const *cache,
	enum h2_map_feature feature);

struct h2_map_layout const *h2_map_source_layout(
	struct h2_cache const *cache);

/* whether a maker works on this map's source (HALO_H2_SUBSYSTEMS may say
otherwise for a run) */
boolean h2_map_source_supports(
	struct h2_cache const *cache,
	enum h2_map_subsystem subsystem);

/* (logs) the subsystems on and off for a source, once per source a process */
void h2_map_source_log(
	struct h2_cache const *cache);

#endif
