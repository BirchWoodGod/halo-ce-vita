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

/* (h2_level.c) the name a tag's made bitmaps go under: its short name, with
its folders where an earlier tag of its group has the same short name. Good
until the fourth call after it */
#define H2_MADE_TAG_NAME_SIZE 288
char const *h2_made_tag_name(struct h2_cache *cache, long tag);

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
	/* an animation graph's data in the tag, its entries 0x60 bytes (MCC);
	the Xbox's in resource groups' raw data, its entries 0x6C */
	_h2_map_feature_animation_data_in_tag,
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
	_h2_map_subsystem_tag_window,     /* tags read on demand during play (no reader in this tree) */
	_h2_map_subsystem_emblems,        /* the players' emblems from shared.map (h2_emblem.c) */
	_h2_map_subsystem_bump_sidecar,   /* bump maps at the PC tier's size (h2_texture_sidecar.c) */
	_h2_map_subsystem_texture_sidecar,/* the PC tier's big textures beside the level */
	_h2_map_subsystem_bands,          /* derived band bitmaps */
	_h2_map_subsystem_described,      /* derived bitmaps described at make, made at load */
	_h2_map_subsystem_front_end,      /* Halo 2's own main menu and lobby (h2_menu.c) from mainmenu.map */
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
	/* an animation graph's (jmad +0x2C) entry */
	unsigned long animation_size;
	/* the HUD's units (nhdt offsets, its images' size) to MCC's: the Xbox's
	half (640x480 to 1280x960) */
	short hud_units;
	/* the menus' units (the widgets' positions and bounds, their images'
	and fonts' size) to MCC's: the Xbox's screens are 640x480 with fonts of
	that size, MCC's 1280x960 with fonts twice as large - the Xbox's half */
	short menu_units;
	/* a render model section's node map (its section data's resource whose
	primary offset this is: a skinned or rigid boned vertex's node numbers
	the section's own, this map's entries the model's): the Xbox's 0x64,
	MCC's 0x68 (measured: 1050 of zanzibar.map's 1108 Xbox
	sections carry one at 0x64, none at 0x68) */
	unsigned short section_node_map;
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

/* an animation entry's field (MCC's offset: what the makers read) in this
map's source's entry; 0xFFFFFFFF where the source has none (the Xbox's data
reference: h2_animation_entry_data reads either's data) */
unsigned long h2_map_source_animation_field(
	struct h2_cache const *cache,
	unsigned long mcc_offset);

/* whether a maker works on this map's source (HALO_H2_SUBSYSTEMS may say
otherwise for a run) */
boolean h2_map_source_supports(
	struct h2_cache const *cache,
	enum h2_map_subsystem subsystem);

/* a render section's vertex buffers made MCC's formats, which the section
readers decode (h2_level.c, h2_weapons.c, h2_biped.c). raw (size bytes)
holds the section's data, descriptors (count, 32 bytes each: the format at
0, the stride at 1) and buffers[k] (sizes[k] bytes) in it. NULL: nothing
to change (MCC's always); else a new block (malloc's: raw's bytes and the
converted buffers after them) with its descriptors changed and buffers[] and
sizes[] its; the caller moves its other pointers into raw to it and frees
raw; alloc makes the block (the caller's allocator, whose free lets raw
go). The Xbox's formats: 0x02 3 shorts (a compressed position, 6 bytes),
0x04 those and a node (8), 0x06 / 0x08 / 0x0A those and 2 / 3 / 4 nodes and
weights (12, 12, 16), 0x19 2 shorts (texture coordinates, 4), 0x1B the
normal, binormal and tangent packed (12); made 0x02 (a
position as 3 floats and its node, 16), 0x04 (3 floats, 4 nodes, 4
weights, 20), 0x17 (2 floats, 8) and 0x19 (9 floats, 36). The float
buffers are both sources' alike. */
unsigned char *h2_map_source_section_vertices(
	struct h2_cache const *cache,
	unsigned char const *raw,
	unsigned long size,
	unsigned char const *descriptors,
	long count,
	unsigned char const **buffers,
	unsigned long *sizes,
	void *(*alloc)(unsigned long size));

/* a bitmap tag's image (its bitmap data element index): its size, type,
format and flags, and its top level's pixels linear - DXT blocks, or the
texels unswizzled where the source keeps them swizzled (the Xbox's; MCC's
are linear, in textures.dat): malloc's, *bytes their size; NULL if not */
struct h2_map_bitmap_image
{
	unsigned short width, height, depth, type, format, flags, mipmaps;
	unsigned long reference, size;
};
boolean h2_map_source_bitmap_image(
	struct h2_cache *cache,
	unsigned long bitmap_address,
	long index,
	struct h2_map_bitmap_image *image);
unsigned char *h2_map_source_bitmap_top(
	struct h2_cache *cache,
	struct h2_map_bitmap_image const *image,
	unsigned long *bytes);

/* (as h2_map_source_bitmap_top) its top level as B G R A bytes, width x
height of them - DXT1/3/5, 32-bit, 16-bit and 8-bit formats (a8, y8, ay8) decoded -; NULL
if not one of those */
unsigned char *h2_map_source_bitmap_bgra(
	struct h2_cache *cache,
	struct h2_map_bitmap_image const *image);

/* (the fonts: Halo 2's font files and font_table.txt, which names each font
index's file - MCC's h2_fonts folder beside its maps folder, the Xbox disc's
fonts folder inside its maps folder; the same files) */
/* the Xbox's fonts folder in a maps folder (a host path): FALSE if none */
boolean h2_map_source_fonts_folder(
	char const *maps_folder,
	char *out,
	long out_size);
/* a font index's file in a fonts folder (either source's) */
boolean h2_map_source_font_file(
	char const *folder,
	long index,
	char *name,
	long name_size);

/* as h2_map_source_supports, for a map file not open (its header read) */
boolean h2_map_source_file_supports(
	char const *path,
	enum h2_map_subsystem subsystem);

/* (logs) the subsystems on and off for a source, once per source a process */
void h2_map_source_log(
	struct h2_cache const *cache);

/* a dedicated server's levels made without what only a screen needs: no
bitmap's pixels kept, no textures read ahead. Every tag is made as on a
player's machine, at the same index and of the same size, so a joiner's
objects are the server's; only bytes nobody draws are left out.
HALO_H2_HEADLESS=0: made in full */
boolean h2_map_source_headless(void);

/* the Xbox's P8 bump palette (format 17), 256 A8R8G8B8 normals */
unsigned long const *h2_map_source_p8_bump_palette(void);

#endif
